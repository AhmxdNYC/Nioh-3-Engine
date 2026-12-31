"""engine.py - every link between modules, from source. One engine: the CLI, the UI, the watcher, the pre-commit hook and the guards
print what scan() returns.

It runs the guards' own code (tools/fastrel/tests/test_links.py gather, test_isolation.py g1 / g3 / g4, the build planner's
module_inputs, mod/shared/clinc.py's feature rules) over a Tree (tree.py), and adds the kinds they do not look at. Module facts come
from the manifests, owners.json and n3modlist.h; no module is named here.

Link state:
  declared    allowed, and the declaration is where the rules want it
  undeclared  breaks a rule: a problem
  broken      one end is missing (a key read that nobody writes, a service used that nobody publishes): a problem
  blocked     one mod uses another one and the project owner has not said yes to it (modlinks.py): a problem
  odd         no rule broken, worth a look
  unresolved  found, but what it reaches is only known at run time
"""
import collections
import importlib.util
import json
import re
import time
from pathlib import Path

from . import cscan, modlinks
from .cscan import LIT, OWN, PARAM, PAT, UNRES
from .tree import Repo, VPath
from .where import SIG, Where

HERE = Path(__file__).resolve().parent
CODE_ROOT = HERE.parents[2]
PROBLEM = ("undeclared", "blocked", "broken")
KINDS = {
    "dll": "DLL lookup", "export": "DLL export call", "service": "Core service", "ctx": "Core ctx key", "page": "page / section",
    "manifest": "manifest line", "file": "another module's file", "source": "shared source", "feature": "Engine Fix feature edge",
    "switch": "on/off switch", "hook": "same game address", "object": "pipe / shared memory", "guard": "guard rule",
    "approval": "entry in the list of approved links",
}
# what a call does with its key argument: name -> (kind, role, argument index). Every wrapper around these is found by the scan.
OPS = {
    "ctx_set": ("ctx", "write", 0), "ctx_get": ("ctx", "read", 0),
    "svc_publish": ("service", "write", 0), "svc_get": ("service", "read", 0), "svc_acquire": ("service", "read", 0),
    "svc_release": ("service", "read", 0),
    "GetProcAddress": ("export", "read", 1), "mod_flag": ("switch", "read", 0),
}
# inline-hook installers and Core's ledger: which argument is the game address
HOOKS = {"HOOK_SET": 1, "HOOK_IF": 1, "HookChainIf": 1, "HookPatch": 0, "HcChainCall": 0, "HcChainHead": 0, "NfPatchCall": 0,
         "InstallCallRetargetAt": 0, "hook_claim": 0}
SWITCH_RX = re.compile(r"[/-]D(\w+)")
FORCED_RX = re.compile(r'[/-]FI"?([^\s"]+)')
EXPORT_DECL = "dllexport"
OBJECT_RX = re.compile(r'"((?:(?:Local|Global)\\\\|\\\\\\\\\.\\\\pipe\\\\)[^"\n]+)"')  # a Windows name another DLL of the process can open
SHARED = "mod/shared/"


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


class MemoRx:
    """a compiled regex whose findall() remembers its answer per text (the planner asks for the same file once per module)"""

    def __init__(self, rx):
        self.rx, self.memo = rx, {}

    def findall(self, text):
        r = self.memo.get(text)
        if r is None:
            r = self.memo[text] = self.rx.findall(text)
        return r


class _Active:
    """the includes a module really compiles: an #ifdef block of a build switch (/DNAME) that only another module's build.bat sets
    is left out"""

    def __init__(self, rx, off):
        self.rx, self.off, self.memo = rx, off, {}

    def findall(self, text):
        r = self.memo.get(text)
        if r is None:
            r = self.memo[text] = self.rx.findall(self.strip(text) if any(x in text for x in self.off) else text)
        return r

    def strip(self, text):
        out, st = [], []  # st: per open #if, is this branch compiled?
        for ln in text.split("\n"):
            m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b\s*(.*)", ln)
            if m:
                w, x = m.group(1), re.sub(r"/[/*].*", "", m.group(2)).strip()
                d = re.fullmatch(r"(!?)\s*defined\s*\(?\s*(\w+)\s*\)?", x)
                if w in ("ifdef", "ifndef") or (w == "if" and d):
                    neg, name = (w == "ifndef", x) if w != "if" else (d.group(1) == "!", d.group(2))
                    st.append(neg if name in self.off else None)
                elif w == "if":
                    st.append(None)
                elif w == "else" and st and st[-1] is not None:
                    st[-1] = not st[-1]
                elif w == "endif" and st:
                    st.pop()
            out.append("" if False in st else ln)
        return "\n".join(out)


class Link(dict):
    @property
    def key(self):
        return (self["kind"], self["from"], self["to"], self["name"])


def link(kind, src, dst, name, file, line, state, why, fix="", to_file="", to_line=0, via=""):
    return Link(kind=kind, **{"from": src, "to": dst}, name=name, file=file, line=line, state=state, why=why, fix=fix,
                to_file=to_file, to_line=to_line, via=via)


class Snapshot:
    """the result of one scan"""

    def __init__(self, label, links, modules, secs):
        self.label, self.links, self.modules, self.secs = label, links, modules, secs

    def problems(self):
        return [x for x in self.links if x["state"] in PROBLEM]

    def by_key(self):
        out = {}
        for x in self.links:
            o = out.get(x.key)
            if o is None or (x["state"] in PROBLEM and o["state"] not in PROBLEM):
                out[x.key] = x
        return out


class Engine:
    def __init__(self, root):
        self.repo = Repo(root)
        self.tl = load(CODE_ROOT / "tools/fastrel/tests/test_links.py", "arch_test_links")
        self.iso = self.tl.iso
        self.clinc = load(CODE_ROOT / "mod/shared/clinc.py", "arch_clinc")
        self.units = {}
        self._eval = {}
        self._plan = {}
        self._stamps = None
        self._inc = {}
        self._first = {}

    # ------------------------------------------------------------ inputs
    def unit(self, text):
        u = self.units.get(text)
        if u is None:
            u = self.units[text] = cscan.Unit(text, self.tl)
        return u

    def stamps(self):
        """what the compiler really opened, where this checkout has been built (fastrel.stamp_inputs); the same for every tree"""
        if self._stamps is None:
            fr = load(CODE_ROOT / "tools/fastrel/fastrel.py", "arch_fastrel_disk")
            fr.ROOT = self.repo.root
            self._stamps = {m: fr.stamp_inputs(b) for m, b in fr.modules().items()}
        return self._stamps

    def planner(self, tree):
        """the guards' planner on this tree. Rebuilt only when something it depends on changed: the file list, an #include, a build.bat"""
        sig = [tree.label == "working tree", tuple(tree.files)]
        for f in tree.files:
            low = f.lower()
            if low.endswith((".bat", ".asm", ".rc", ".json")):
                sig.append(hash(tree.read(f)))
            elif low.endswith(self.tl.CODE_EXT):
                t = tree.read(f)
                i = self._inc.get(t)
                if i is None:
                    i = self._inc[t] = hash(tuple(self.tl.iso_inc(t)))
                sig.append(i)
        sig = hash(tuple(sig))
        if sig in self._plan:
            return self._plan[sig]
        root, iso = tree.root(), self.iso
        disk = self.stamps()

        def prepare(fr):
            fr.ROOT, fr.Path = root, lambda s: s if isinstance(s, VPath) else VPath(tree, str(s))
            fr.INC_RX = MemoRx(fr.INC_RX)
            fr.stamp_inputs = lambda bat: {f for f in disk.get(self._module_of_bat(bat), ()) if tree.has(f)}
            real, memo = fr.load_json, {}
            fr.load_json = lambda n: memo[n] if n in memo else memo.setdefault(n, real(n))
        old = iso.ROOT
        iso.ROOT = root
        try:
            fr, mods, ins = iso.load_fastrel(CODE_ROOT / "tools/fastrel/fastrel.py", prepare)
            by_bat = {b.p: fr.stamp_inputs(b) for b in mods.values()}
            fr.stamp_inputs = lambda b: by_bat[b.p]
            owners = iso.Owners(self.json(tree, "tools/fastrel/owners.json"), mods)
            files = tree.files_mod = [f for f in tree.files if f.startswith("mod/")]
            unowned = sorted({"/".join(f.split("/")[:2]) for f in files if not owners.of(f)})
            res = dict(fr=fr, mods=mods, ins=ins, owners=owners, rb=iso.g1(fr, owners, files), inc=iso.g4(fr, owners, files),
                       g3=iso.g3(fr, ins, files)[0], unowned=unowned,
                       ghosts=[m for m in iso.owners_modules(owners) if m not in mods])
            res["feature"] = self.feature_edges(tree, res)
        finally:
            iso.ROOT = old
        if len(self._plan) > 6:
            self._plan.pop(next(iter(self._plan)))
        self._plan[sig] = res
        return res

    @staticmethod
    def _module_of_bat(bat):
        d = bat.parent
        return ("tools/" if d.parent.name == "tools" else "") + d.name

    def json(self, tree, f):
        """a table of this tree; a commit from before the table existed is read with today's"""
        try:
            return json.loads(tree.read(tree.real(f))) if tree.has(f) else json.loads(self.repo.disk_text(f) or "{}")
        except ValueError as e:
            raise ValueError(f"{f}: {e}")

    # ------------------------------------------------------------ Engine Fix's inside
    def feature_edges(self, tree, pl):
        """{(feature, header): (file, line)} for the modules built through clinc.py's feature gate: which feature reaches whose header"""
        fr, root, cl = pl["fr"], tree.root(), self.clinc
        feat = {}

        def feature_of(f):
            if f not in feat:
                feat[f] = cl.feature_of(str(Path(cl.MOD_ROOT).parent / f))
            return feat[f]
        out = {}
        sw = {m: self.switches(bat) for m, bat in pl["mods"].items()}
        switches = set().union(*sw.values())
        for m, bat in pl["mods"].items():
            if "clinc.py" not in bat.read_text():
                continue
            extra = (bat.parent, root / "mod", root / "mod" / "shared")
            active = _Active(fr.INC_RX, frozenset(switches - sw[m]))
            named = {f for f in pl["ins"][m] if f.lower().endswith((".cpp", ".c")) and f.startswith("mod/")
                     and "/tests/" not in f and "/test/" not in f}
            for f in sorted(named):
                src = feature_of(f)
                if src is None:  # the open groups too: the gate (clinc.feature_check) looks at every source file's own folder
                    continue
                seen = set()
                rx, fr.INC_RX = fr.INC_RX, active
                try:
                    fr.includes(root / f, seen, extra)
                finally:
                    fr.INC_RX = rx
                for d in seen:
                    df = feature_of(d)
                    if df is None or df == src or df in cl.OPEN_GROUPS:
                        continue
                    out.setdefault((src, tree.real(d)), []).append(f)
        ends = {}
        for (src, hdr), tus in out.items():
            was = self._first.get((src, hdr))
            if was and tree.has(was[0]) and tree.read(was[0]) is was[2]:
                ends[(src, hdr)] = was[:2]  # the include that made the edge is still there, unchanged
                continue
            f, n = self.includer(tree, tus, hdr, pl)
            ends[(src, hdr)] = (f, n) if f else (tus[0], 1)
            if f:
                self._first[(src, hdr)] = (f, n, tree.read(f))
        return ends

    @staticmethod
    def switches(bat):
        """names this build sets: /DNAME, and the #defines of a header it forces in with /FI"""
        t = bat.read_text()
        out = set(SWITCH_RX.findall(t))
        for h in FORCED_RX.findall(t):
            p = bat.parent / h.replace("%~dp0", "").replace("\\", "/")
            if p.is_file():
                out |= set(re.findall(r"^\s*#\s*define\s+(\w+)", p.read_text(), re.M))
        return out

    def includer(self, tree, files, target, pl):
        """(file, line) of the #include of target, in one of these files or the headers they pull in"""
        base = target.rsplit("/", 1)[-1].lower()
        rx = re.compile(r'^\s*#\s*include\s+"([^"]*)"', re.M)
        extra = (tree.root() / "mod", tree.root() / "mod" / "shared")
        seen = set()
        for f in files:
            pl["fr"].includes(tree.root() / f, seen, extra)
        for f in [*files, *sorted(tree.real(s) for s in seen)]:
            t = tree.read(tree.real(f))
            if base not in t.lower():
                continue
            for m in rx.finditer(t):
                if m.group(1).replace("\\", "/").rsplit("/", 1)[-1].lower() == base:
                    return f, t.count("\n", 0, m.start(1)) + 1
        return "", 0

    # ------------------------------------------------------------ the scan
    def scan(self, tree, want=None, approvals=None):
        """want: only these kinds (a guard needs few of them); None = everything. approvals: the text of another mod_links.json (tests)"""
        t0 = time.time()
        if len(self._eval) > 6000:
            self._eval.clear()
        S = _Scan(self, tree)
        S.run()
        modules = S.modules()
        text = approvals if approvals is not None else tree.read(modlinks.FILE) if tree.has(modlinks.FILE) else ""
        if text or not tree.old:  # a commit from before this rule has no list, and nothing in it was blocked then
            S.links += modlinks.gate(S.links, modules, text, link)
        links = [x for x in S.links if not want or x["kind"] in want]
        links.sort(key=lambda x: (x["kind"], x["from"].lower(), x["to"].lower(), x["name"], x["file"], x["line"]))
        return Snapshot(tree.label, links, modules, time.time() - t0)

    def worktree(self, files=None):
        return self.scan(self.repo.worktree(files))


class _Scan:
    def __init__(self, eng, tree):
        self.e, self.tree, self.tl = eng, tree, eng.tl
        self.links = []

    # ---- setup
    def run(self):
        e, tree = self.e, self.tree
        self.pl = pl = e.planner(tree)
        self.owners = pl["owners"]
        self.files = [f for f in tree.files if f.startswith("mod/")]
        raw, self.reg, self.readers = self.tl.gather(tree.root(), pl["fr"], pl["mods"], pl["ins"], self.owners, self.files, tree.read)
        self.manifests = {}
        for f in self.tl.module_manifests(self.files):  # a module on hold: its manifest.hold.ini
            k = self.tl.read_manifest(tree.root() / f)["name"]
            if k:
                self.manifests.setdefault(k.lower(), f)
        self.stems = {}
        for s, k in self.reg.by_stem.items():
            self.stems.setdefault(k, s)
        self.code = [f for f in self.files if f.lower().endswith(self.tl.CODE_EXT) and not self.tl.is_test(f) and "/third_party/" not in f]
        self.u = {f: e.unit(tree.read(f)) for f in self.code}
        self.shared = [f for f in self.code if not self.owner(f)]
        self._reach, self._mentions = {}, {}
        self.res = cscan.Resolver(cscan.Env(self.defs(), [self.u[f] for f in self.shared], list(self.u.values())))
        self.where = Where(self.res)
        self.known_sites()
        self.lost = {}  # (kind, role, helper) -> the places whose name only the running game knows
        self.dlls(raw)
        self.resolve()
        self.exports()
        self.pairs()
        self.dll_calls()
        self.export_names()
        self.dll_names()
        self.other_files()
        self.objects()
        self.sources()
        self.features()
        self.hooks()
        self.unknown()
        self.manifest_lines()

    def key(self, owner):
        return self.reg.key_of_owner.get(owner, owner)

    def owner(self, f):
        o = self.owners.of(f)
        return "" if o in ("", "infra") else o

    def home(self, key):
        """(file, line) that stands for a module: its manifest, else its build.bat"""
        f = self.manifests.get(key.lower())
        if f:
            return f, self.line_of(f, "Name=")
        for m, b in self.pl["mods"].items():
            if self.key(m) == key:
                return b.as_posix(), 1
        return "", 0

    def line_of(self, f, what):
        i = self.tree.read(f).lower().find(what.lower())
        return self.tree.read(f).count("\n", 0, i) + 1 if i >= 0 else 1

    def add(self, *a, **k):
        self.links.append(link(*a, **k))

    def same(self, a, b):
        """parts of one mod (test_links.PARTS)"""
        return any(a.lower() in g and b.lower() in g for g in self.tl.PARTS)

    def how(self, a, b):
        """(allowed?, why, fix): the guard's own rule for one module using another's capability"""
        ok = self.reg.allowed(a, b)
        if not ok:
            why = self.reg.why(a, b)
            t = self.reg.info.get(b.lower())
            man = self.manifests.get(a.lower(), "a manifest.ini of its own")
            if t and t["tool"]:
                fix = f"add {b} to Uses= under [Mod] in {man}, or drop the link"
            else:
                fix = (f"if it is a real bonus between the two mods, add Combo={b}|<what the player gets> to {man}; "
                       "otherwise remove the link and let the user work without it")
            return False, why[4:] if why.startswith("but ") else why, fix
        if b == self.tl.CORE:
            return True, "the core loader; every module may use it", ""
        if a == self.tl.CORE:
            return True, "the core loader loads every module", ""
        if self.same(a, b):
            return True, "both are parts of one mod (test_links.py PARTS)", ""
        t = self.reg.info.get(b.lower())
        if t and t["tool"]:
            return True, f"Uses={b} in {self.manifests.get(a.lower(), a)}", ""
        me = self.reg.info.get(a.lower())
        who = a if me and b.lower() in me["combos"] else b
        return True, f"Combo= in {self.manifests.get(who.lower(), who)}", ""

    # ---- DLL lookups: the guard's list as it is
    def dlls(self, raw):
        for f, line, name, a, b, ok in raw:
            if a == b:
                continue
            good, why, fix = self.how(a, b) if b != "?" else (False, self.reg.why(a, b), "correct the name")
            assert good == ok, "how() must say what test_links says"
            hf, hl = self.home(b) if b != "?" else ("", 0)
            self.add("dll", a, b, self.tl.stem(name) if b == "?" else b, f, line, "declared" if ok else "undeclared", why, fix, hf, hl,
                     via="" if self.owner(f) else "shared code")

    def dll_calls(self):
        """the lookups the guard's list does not have: a name handed to a helper, taken from a table or built from pieces"""
        for kind, role, f, line, fn, v, helper in self.uses:
            if kind != "dll" or v[0] == OWN or (self.owner(f) == "" and re.search(r"/(n3modules|tool_bind)\.h$", f)):
                continue  # the lookup helpers themselves
            if v[0] == UNRES:
                self.unresolved(kind, role, f, line, fn, v[1], helper)
                continue
            t = self.reg.target(v[1])
            if not t and cscan.wild(v[1]) and any(cscan.meets(v[1].rpartition("\\")[2], n) for n in self.our_dlls()):
                self.unresolved(kind, role, f, line, fn, v[1], helper)
                continue
            for m in self.modules_for(f, fn) if t else ():
                if t != m and not any(x["file"] == f and x["line"] == line and x["to"] == t for x in self.links):
                    good, why, fix = self.how(m, t) if t != "?" else (False, self.reg.why(m, t), "correct the name")
                    self.add("dll", m, t, v[1] if t == "?" else t, f, line, "declared" if good else "undeclared", why, fix, *self.home(t),
                             via="" if self.owner(f) else "shared code")

    def our_dlls(self):
        if not hasattr(self, "_dlls"):
            self._dlls = [s + e for s in self.reg.by_stem for e in (".dll", ".asi")]
        return self._dlls

    def known_sites(self):
        """script functions and byte patterns whose address in the known game version a generated table holds"""
        self.sigs = {}
        for f in self.code:
            for _, native, rva, pat, off in Where.table_rows(self.u[f]):
                if native:
                    self.res.env.natives.setdefault(native, rva)
                if pat:
                    self.sigs.setdefault(pat, rva - off if "rvas" in f else rva)

    def sig(self, o):
        """changes when any text a value of module o can come from changes"""
        if not hasattr(self, "_sig"):
            self._sig = {}
            self._shared_sig = hash(tuple(id(self.u[f]) for f in self.shared)) ^ hash(tuple(sorted(self.gdef.items())))
        if o not in self._sig:
            fs = [f for f in self.code if self.owner(f) == o]
            self._sig[o] = hash((o, self._shared_sig, tuple(fs), tuple(id(self.u[f]) for f in fs)))
        return self._sig[o]

    def mates(self, f):
        o = self.owner(f)
        if not hasattr(self, "_mates"):
            self._mates = collections.defaultdict(list)
            for g in self.code:
                self._mates[self.owner(g)].append(self.u[g])
        return self._mates[o] if o else []

    def defs(self):
        d = {}
        for f in self.code:
            for k, v in self.u[f].defines.items():
                d[k] = v if d.get(k, v) == v else None
        self.gdef = {k: v for k, v in d.items() if v is not None}
        return self.gdef

    # ---- which modules a line of code belongs to
    def modules_for(self, f, fn):
        """the owner; for shared code every module that builds the file and can reach function fn"""
        o = self.owner(f)
        if o:
            return [self.key(o)]
        rs = sorted(self.readers(f))
        if fn:
            rs = [m for m in rs if self.reaches(m, fn, frozenset())]
        return [self.key(m) for m in rs]

    def mentions(self, m):
        """every word in the files module m owns and builds"""
        if m not in self._mentions:
            s = set()
            for f in self.pl["ins"].get(m, ()):
                if f in self.u and self.owner(f) == m:
                    s |= self.u[f].idents
            self._mentions[m] = s
        return self._mentions[m]

    def reaches(self, m, fn, seen):
        k = (m, fn)
        if k in self._reach:
            return self._reach[k]
        if fn in seen:
            return False
        if fn in self.mentions(m) and self.renamed(m, fn):
            r = False
            self._reach[k] = r
            return r
        r = fn in self.mentions(m)
        if not r:
            for g in self.shared_callers(fn):
                if g[0] in self.pl["ins"].get(m, ()) and self.reaches(m, g[1], seen | {fn}):
                    r = True
                    break
        if not seen or r:
            self._reach[k] = r
        return r

    def renamed(self, m, fn):
        """module m puts its own function in place of the shared one (#define TrIniPath TpIniPath)"""
        return any(fn in self.u[f].renames for f in self.pl["ins"].get(m, ()) if f in self.u and self.owner(f) == m)

    def shared_callers(self, fn):
        """[(shared file, function)] that mention fn"""
        k = ("callers", fn)
        if k not in self._reach:
            self._reach[k] = sorted((f, n) for f in self.shared for n in self.u[f].users_of(fn))
        return self._reach[k]

    # ---- ctx keys, services, exports: who passes which name to Core
    def resolve(self):
        by_owner = collections.defaultdict(list)
        for f in self.code:
            by_owner[self.owner(f)].append(f)
        ops_shared = {n: {(*op, "")} for n, op in OPS.items()}
        ops_shared.update({n: {("hook", "patch", i, "")} for n, i in HOOKS.items()})
        ops_shared.update({n: {("dll", "read", i, "")} for n, i in self.tl.CALLS.items()})
        self.first = dict(ops_shared)
        self.made = {}      # (wrapper, op) -> [(unit, from, to)]: where it is defined; a lambda is only known inside its function
        self.root = {}      # (wrapper, op) -> the innermost helper of its chain, "name (file)"
        self.uses = []      # (kind, role, file, line, function, value, helper)
        order = [""] + sorted(o for o in by_owner if o)
        self.wrap = {}
        for o in order:
            files = by_owner[o]
            mates = [self.u[f] for f in files] if o else []
            sig = ("uses", self.sig(o))
            got = self.e._eval.get(sig)
            made, root = dict(self.made), dict(self.root)
            if got is None:
                got = (*self.owner_uses(o, files, mates, ops_shared), self.made, self.root)
                self.e._eval[sig] = got
            rows, wraps, self.made, self.root = got
            if o:
                self.made, self.root = made, root  # another module's helpers are its own
            self.uses += rows
            if not o:
                for n, s in wraps.items():
                    ops_shared[n] = ops_shared.get(n, set()) | s

    def owner_uses(self, o, files, mates, base):
        ops = {n: set(s) for n, s in base.items()}
        wraps, rows, done, called = {}, [], set(), set()
        todo = set(ops)
        params = {}
        for _ in range(6):
            new = {}
            for f in files:
                u = self.u[f]
                for fn, pos, args in u.calls(todo):
                    frames = u.frames(pos)
                    for op in ops[fn]:
                        kind, role, idx, field = op
                        if (f, pos, op) in done or not self.same_helper(fn, op, u, pos, o):
                            continue
                        done.add((f, pos, op))
                        called.add((fn, op))
                        if len(args) <= idx or not args[idx].strip():
                            self.left_out(op, fn, u, pos, mates, frames, f, rows)
                            continue
                        if (kind == "dll" and "FROM_ADDRESS" in " ".join(args)) or (fn == "GetProcAddress" and self.windows(args[0], u, pos)):
                            continue
                        here = self.root.get((fn, op)) or (f"{frames[-1].name} ({f})" if frames else f)
                        for v in self.value(kind, field, args[idx], u, pos, mates):
                            if v[0] == PARAM:
                                self.param(v, u, f, op, new, rows, mates, args[idx], pos, params, here)
                            else:
                                rows.append((kind, role, f, u.line(pos), frames[-1].name if frames else None, v, here))
                if _ == 0:
                    self.passed(u, f, mates, rows, new)
            fresh = {n: s - ops.get(n, set()) for n, s in new.items()}
            fresh = {n: s for n, s in fresh.items() if s}
            if not fresh:
                break
            for n, s in fresh.items():
                ops[n] = ops.get(n, set()) | s
                wraps[n] = wraps.get(n, set()) | s
            todo = set(fresh)
        for (n, op), (f, line, expr) in params.items():
            if o and (n, op) not in called:  # a wrapper nobody calls by name: a table or a callback does
                rows.append((op[0], op[1], f, line, n, self.around(op[3]) or (UNRES, expr), self.root.get((n, op), f)))
        return rows, wraps

    def left_out(self, op, fn, u, pos, mates, frames, f, rows):
        """an argument the call leaves out: the helper's own default"""
        kind, role, idx, field = op
        for x, _, _ in self.made.get((fn, op), ()):
            for g in x.functions:
                t = self.where.types(x, g) if g.name == fn else []
                if idx < len(t) and "=" in t[idx]:
                    for v in self.value(kind, field, t[idx].split("=", 1)[1], x, g.head, mates):
                        if v[0] != PARAM:
                            rows.append((kind, role, f, u.line(pos), frames[-1].name if frames else None, v, self.root.get((fn, op), fn)))
                    return

    def value(self, kind, field, e, u, pos, mates):
        if kind != "hook":
            got = self.res.take(e, field, u, pos, mates)
            if kind == "dll":  # any folder + "Nioh3Alpha.dll": the name is known, whatever the caller puts before it
                got = [w if w and self.reg.target(w[1]) else v for v in got for w in [self.around(v[4]) if v[0] == PARAM else None]]
            return got
        got = self.where.at(e, u, pos, mates, 0, field) or [(UNRES, e)]
        if all(v[0] == UNRES for v in got) and not field:
            old = self.res.address(e, u, pos, mates)
            return old if old and old[0][0] == LIT else got
        return got

    @staticmethod
    def around(field):
        """the text round a parameter as a pattern, None when there is none"""
        _, _, rest = field.partition("\1")
        return (PAT, re.sub(r"\*+", "*", rest.replace("\1", "*"))) if rest.strip("\1*") else None

    def windows(self, h, u, pos):
        """is this module handle the one of a DLL that is not ours, fetched by its name just before?"""
        m = re.fullmatch(r"\w+", h.strip())
        for fr in u.frames(pos) if m else ():
            got = re.findall(r"\b" + m.group(0) + r"\s*=\s*(?:GetModuleHandle|LoadLibrary)\w*\s*\(\s*L?\"([^\"]*)\"", u.code[fr.start:pos])
            if got:
                return not self.reg.target(got[-1]) and len(re.findall(r"\b" + m.group(0) + r"\s*=(?!=)", u.code[fr.start:pos])) == 1
        return False

    def same_helper(self, fn, op, u, pos, o):
        """does fn at this place mean the helper that hands its argument on, and not another function of the same name?"""
        made = self.made.get((fn, op))
        if not made:
            return True
        pre = u.bare[max(0, pos - 120):pos]
        if re.search(r"(?:\.|->)\s*$", pre):
            return any(x.is_method(fn) for x, _, _ in made)
        q = re.search(r"(\w+)\s*::\s*$", pre)
        for x, lo, hi in made:
            if hi:
                if x is u and lo < pos < hi:
                    return True
                continue
            if o and self.file_of(x) not in self.pl["ins"].get(o, ()) and x not in self.mates_of(o):
                continue  # a shared header this module does not build
            if q and not x.in_space(q.group(1), fn, (u, *self.mates_of(o))):
                continue
            if x is u or q or fn not in u.defined:
                return True
        return False

    def file_of(self, x):
        if not hasattr(self, "_file"):
            self._file = {id(u): f for f, u in self.u.items()}
        return self._file.get(id(x), "")

    def mates_of(self, o):
        f = next((f for f in self.code if self.owner(f) == o), None) if o else None
        return self.mates(f) if f else []

    def wrapper(self, name, op, new, u, here, lo=0, hi=0):
        new.setdefault(name, set()).add(op)
        if op in self.first.get(name, ()):
            return
        at = self.made.setdefault((name, op), [])
        if (u, lo, hi) not in at:
            at.append((u, lo, hi))
        self.root.setdefault((name, op), here)

    def param(self, v, u, f, op, new, rows, mates, expr, pos, params, here):
        _, name, idx, start, field = v
        to = (op[0], op[1], idx, field)
        if name:
            self.wrapper(name, to, new, u, here)
            params.setdefault((name, to), (f, u.line(pos), expr))
            return
        # a lambda's parameter: named (auto get = [..](..)) or handed straight to a function
        fr = next((x for x in u.functions if x.start == start), None)
        i = u.bare.rfind("[", 0, fr.head)
        pre = u.bare[max(0, i - 120):i].rstrip()
        m = re.search(r"\b(\w+)\s*=$", pre)
        if m:
            out = next((x for x in u.functions if x.start < fr.start and x.end > fr.end), None)
            self.wrapper(m.group(1), to, new, u, here, out.start if out else 0, out.end if out else len(u.bare))
            return
        depth, k, n = 0, i - 1, 0
        while k > 0:
            c = u.bare[k]
            if c in ")]}":
                depth += 1
            elif c in "([{":
                if depth == 0:
                    break
                depth -= 1
            elif c == "," and depth == 0:
                n += 1
            k -= 1
        m = re.search(r"(\w+)\s*$", u.bare[max(0, k - 80):k])
        if m:
            self.through(m.group(1), n, op[0], op[1], idx, u, f, mates, rows, field)

    def passed(self, u, f, mates, rows, new):
        """Core's own function handed to a helper: AbHumanPublish(c->ctx_set)"""
        for kind_fn in ("ctx_set", "ctx_get", "svc_get"):
            if kind_fn not in u.idents:
                continue
            for m in re.finditer(r"\b(\w+)\s*\(", u.bare):
                seg = u.bare[m.end():m.end() + 160]
                if kind_fn not in seg or m.group(1) in cscan.CTL:
                    continue
                args = self.tl.args_of(u.code, m.end() - 1)
                for k, a in enumerate(args):
                    if re.fullmatch(r"[\w.()]+(?:->[\w.()]+)*(?:->|\.)" + kind_fn, a.strip()):
                        kind, role, idx = OPS[kind_fn][:3]
                        self.through(m.group(1), k, kind, role, idx, u, f, mates, rows)

    def through(self, fn, k, kind, role, idx, u, f, mates, rows, field=""):
        """function fn gets a Core call as its parameter k: read the keys it passes to it"""
        d = fr = None
        for x in (u, *mates, *self.res.env.shared):
            if fn in x.idents and fr is None:
                for y in x.functions:
                    if y.name == fn and k < len(y.params) and re.search(r"\b" + re.escape(y.params[k] or "?") + r"\s*\(", x.bare[y.start:y.end]):
                        d, fr = x, y
                        break
        if not fr:
            if fn not in ("NIOH3_CORE_HAS_V4", "NIOH3_CORE_HAS_V3"):
                rows.append((kind, role, f, 1, None, (UNRES, f"{fn}(...)"), f"{fn} ({f})"))
            return
        file = next((x for x, y in self.u.items() if y is d and (x == f or self.owner(x) in ("", self.owner(f)))), f)
        for m in re.finditer(r"\b" + re.escape(fr.params[k]) + r"\s*\(", d.bare[fr.start:fr.end]):
            pos = fr.start + m.start()
            args = self.tl.args_of(d.code, fr.start + m.end() - 1)
            if len(args) <= idx:
                continue
            for v in self.value(kind, field, args[idx], d, pos, mates):
                rows.append((kind, role, file, d.line(pos), fn, v if v[0] != PARAM else (UNRES, args[idx]), f"{fn} ({file})"))

    # ---- exports
    def exports(self):
        self.exp = collections.defaultdict(list)
        macros = collections.defaultdict(set)  # {a name for __declspec(dllexport): the files that define it so}
        for f in self.code:
            u = self.u[f]
            if EXPORT_DECL in u.idents:
                for name in re.findall(r"#[ \t]*define[ \t]+(\w+)[ \t]+__declspec\(dllexport\)", u.code):
                    macros[name].add(f)
        rx = re.compile(r"(__declspec\(dllexport\)" + "".join(rf"|\b{re.escape(n)}\b" for n in sorted(macros)) + r")([^;{}()]*?)\b(\w+)\s*\(")
        names = {EXPORT_DECL, *macros}
        for f in self.code:
            u = self.u[f]
            if not (names & u.idents):
                continue
            for m in rx.finditer(u.bare):
                if m.group(3).startswith("__"):
                    continue
                by = macros.get(m.group(1))
                for k in [self.owner(f)] if self.owner(f) else sorted(self.readers(f)):
                    # a file two mods build: the name is an export only in the one that compiles that definition of the macro. In the
                    # other the same name says "static"
                    if by and not (by & set(self.pl["ins"].get(k, ()))):
                        continue
                    k = self.key(k)
                    if not any(x[0] == k for x in self.exp[m.group(3)]):
                        self.exp[m.group(3)].append((k, f, u.line(m.start(3))))
        self.exp = collections.defaultdict(list, {n: w for n, w in self.exp.items() if w})

    # ---- both ends of every key
    def pairs(self):
        ends = collections.defaultdict(lambda: {"read": [], "write": []})
        self.open, switches = [], []
        for kind, role, f, line, fn, v, helper in self.uses:
            if kind in ("hook", "dll"):
                continue
            if v[0] == OWN:  # its own switch, its own key: no link
                continue
            text = v[1]
            if kind == "export":
                self.export_use(f, line, fn, v, helper)
                continue
            if v[0] == UNRES or (v[0] == PAT and len(re.sub(r"[*#]", "", text)) < 3):
                self.unresolved(kind, role, f, line, fn, text, helper)
                continue
            if kind == "switch":
                switches.append((f, line, fn, text))
                continue
            for m in self.modules_for(f, fn):
                ends[kind][role].append((m, text, v[0], f, line))
        for kind in ends:
            self.match(kind, ends[kind]["read"], ends[kind]["write"])
        for x in switches:
            self.switch_use(*x)

    def unresolved(self, kind, role, f, line, fn, text, helper=""):
        core = self.key("n3engine")
        for m in self.modules_for(f, fn) or ["(shared code)"]:
            if m == core and kind != "dll":
                continue  # Core's own tables: it carries every name and means none
            self.lost.setdefault((kind, role, helper or f"{fn or 'file'} ({f})"), []).append((m, text, f, line))
            self.open.append((kind, role, m))

    def unknown(self):
        """one line per helper whose argument only the running game knows, with the modules that build it and every place"""
        verb = {("ctx", "read"): "reads a ctx key whose name", ("ctx", "write"): "writes a ctx key whose name",
                ("service", "read"): "uses a service whose name", ("service", "write"): "publishes a service whose name",
                ("export", "read"): "calls an export whose name", ("switch", "read"): "reads a mod's on/off switch whose name",
                ("dll", "read"): "looks up a module whose name", ("hook", "patch"): "hooks a game address that"}
        for (kind, role, helper), rows in sorted(self.lost.items()):
            mods = sorted({r[0] for r in rows}, key=str.lower)
            at = sorted({(r[2], r[3], r[1][:90] or "?") for r in rows})
            self.add(kind, mods[0] if len(mods) == 1 else "(shared code)", "", helper.split(" (")[0], *at[0][:2], "unresolved",
                     verb[kind, role] + " is only known at run time" + (f" ({len(at)} places)" if len(at) > 1 else "") + f": {at[0][2]}",
                     via="" if self.owner(at[0][0]) else "shared code")
            self.links[-1].update(mods=mods, places=[dict(file=f, line=n, expr=x) for f, n, x in at])

    meets = staticmethod(cscan.meets)

    def owns_page(self, m, name):
        """a page name built from the publisher's own Name=: page.<Mod> or page.<Mod>.<Tab> (abi/pages_abi.h)"""
        p = name.split(".")
        return len(p) > 1 and p[1].lower() == m.lower()

    def match(self, kind, reads, writes):
        core = self.key("n3engine")
        by_core = [w for w in writes if w[0] == core and not cscan.wild(w[1])]  # a key Core itself writes under a fixed name: loader.done
        to_core = [r for r in dict.fromkeys(reads) if r[0] == core and len(r[1].split("*")[0]) > 2]  # a key Core itself reads: loader.ready.<Mod>
        reads = [r for r in dict.fromkeys(reads) if r[0] != core]
        # Core's tables pass every name through and mean none, but a service it publishes under a name of its own is a real one
        writes = [w for w in dict.fromkeys(writes) if w[0] != core or (kind == "service" and not cscan.wild(w[1]))]
        page = lambda n: kind == "service" and n.split(".")[0] in ("page", "section") and "." in n
        read_hit, seen = set(), set()
        for r in reads:
            m, name, sort, f, line = r
            mine = []
            for w in writes:
                if not self.meets(name, w[1]):
                    continue
                if w[1] == "page.*" and not (name == "page.*" or self.owns_page(w[0], name)):
                    continue
                mine.append(w)
                read_hit.add(w)
            if not mine:
                k = (m, name)
                if k in seen:
                    continue
                seen.add(k)
                w = next((w for w in by_core if self.meets(name, w[1])), None)
                if w:
                    ok, why, fix = self.ctx_declared(name, w[1]) if kind == "ctx" else (True, "published by the core loader itself", "")
                    self.add(kind, m, core, name, f, line, "declared" if ok else "undeclared", why, fix, w[3], w[4])
                    continue
                left = sum(1 for x in self.open if x[0] == kind and x[1] == "write")
                tail = f" ({left} write(s) could not be resolved, see unresolved)" if left else ""
                if kind == "ctx":
                    self.add("ctx", m, "", name, f, line, "broken", "reads a key that no module writes" + tail,
                             "publish the key in the module that knows the value (one name in a mod/shared/abi header), or remove the read")
                else:
                    self.add("page" if page(name) else "service", m, "", name, f, line, "broken",
                             "uses a service that no module publishes" + tail, "publish it, correct the name, or remove the use")
                continue
            for w in mine:
                if w[0] == m:
                    continue
                shown = w[1] if cscan.wild(name) and not cscan.wild(w[1]) else name
                if w[1] == "page.*":
                    shown = name if name != "page.*" else f"page.{w[0]}"
                k = (m, w[0], shown)
                if k in seen:
                    continue
                seen.add(k)
                if kind == "ctx":
                    ok, why, fix = self.ctx_declared(name, w[1])
                    self.add("ctx", m, w[0], shown, f, line, "declared" if ok else "undeclared", why, fix, w[3], w[4])
                elif page(shown):
                    ok, why = self.page_declared(shown)
                    self.add("page", m, w[0], shown, f, line, "declared" if ok else "undeclared", why,
                             "" if ok else "use the page / section ABI (mod/shared/abi)", w[3], w[4])
                else:
                    ok, why, fix = self.how(m, w[0])
                    self.add("service", m, w[0], shown, f, line, "declared" if ok else "undeclared", why, fix, w[3], w[4])
        once = set()
        for w in writes:
            if w in read_hit or (w[0], w[1]) in once or any(self.meets(w[1], r[1]) and r[0] == w[0] for r in reads):
                continue
            once.add((w[0], w[1]))
            r = next((r for r in to_core if kind == "ctx" and self.meets(w[1], r[1])), None)
            if r:
                ok, why, fix = self.ctx_declared(w[1], r[1])
                self.add("ctx", core, w[0], w[1], r[3], r[4], "declared" if ok else "undeclared", why, fix, w[3], w[4])
                continue
            left = sum(1 for x in self.open if x[0] == kind and x[1] == "read")
            tail = f" ({left} read(s) could not be resolved, see unresolved)" if left else ""
            if kind == "ctx":
                self.add("ctx", w[0], "", w[1], w[3], w[4], "odd", "writes a key that no module reads" + tail)
            else:
                why = self.offered(w[1], w[3], w[4])
                self.add("page" if page(w[1]) else "service", w[0], "", w[1], w[3], w[4], "offered" if why else "odd",
                         why or "publishes a service that no module uses" + tail)

    def offered(self, name, f, line):
        """the reason when the declaration itself says so: `// offered to others: <what for>` behind the export, behind the publishing
        call, or behind the line of an ABI header that gives the service its name. "" = it does not"""
        if not hasattr(self, "_offered"):
            self._offered = {}
            for g in self.code:
                if "offered to others:" not in self.u[g].text:
                    continue
                for n, ln in enumerate(self.u[g].text.splitlines(), 1):
                    m = re.search(r"//.*?\boffered to others:[ \t]*(\S.*?)[ \t]*$", ln)
                    if m:
                        self._offered[g, n] = m.group(1)
                        for svc in re.findall(r'#[ \t]*define[ \t]+\w+[ \t]+"([^"]+)"', ln[:m.start()]) if g.startswith(SHARED) else ():
                            self._offered[svc] = m.group(1)
        why = self._offered.get((f, line)) or self._offered.get(name)
        return why and "offered to others: " + why

    def shared_names(self):
        if not hasattr(self, "_sn"):
            d = {}
            for f in self.code:
                if f.startswith(SHARED):
                    u = self.u[f]
                    for k, v in {**u.defines, **u.consts}.items():
                        d.setdefault(v, (f, k))
                    for s in re.findall(r'printf\w*\s*\([^"\n]*"([^"\n]*%[^"\n]*)"', u.code):
                        d.setdefault(cscan.fmt_pattern(s)[1], (f, "its key builder"))
            self._sn = {(cscan.fmt_pattern(v)[1] if "%" in v else v): w for v, w in d.items()}
        return self._sn

    def ctx_declared(self, *names):
        sn = self.shared_names()
        for n in names:
            w = sn.get(n) or (sn.get(n[:-1]) if n.endswith(".*") else None)
            if not w:
                w = next((v for k, v in sn.items() if (cscan.wild(k) or cscan.wild(n)) and "." in k and self.meets(k, n)), None)
            if w:
                note = "" if w[0].startswith(SHARED + "abi/") else " (a shared header, not yet under mod/shared/abi)"
                return True, f"{w[1]} in {w[0]}{note}", ""
        return False, "the key's name is written out in the code; no shared header declares it", \
            "define the key once in a header under mod/shared/abi (who writes it, what it means, what a missing value means) and use that name on both sides"

    def page_declared(self, name):
        pre = name.split(".")[0] + "."
        w = self.shared_names().get(pre)
        return (True, f"the page / section ABI ({w[0]}): the host draws it when it is there") if w else (False, "no ABI header declares this kind of page")

    # ---- calls through GetProcAddress
    def export_use(self, f, line, fn, v, helper=""):
        name = v[1]
        if v[0] != LIT:
            if v[0] == PAT or re.fullmatch(r"\w+", name) or "Nioh3" in name:
                if fn not in self.tl.CALLS:  # N3ToolGet and the like: their callers name the DLL, and are listed as DLL lookups
                    self.unresolved("export", "read", f, line, fn, f"GetProcAddress(..., {name})", helper)
            return
        who = self.exp.get(name, [])
        if not who and not name.startswith("Nioh3"):
            return  # Windows, Steam, XInput
        if fn in self.tl.CALLS:
            return  # a lookup helper (N3ToolGet): its callers name the DLL, and are listed as DLL lookups
        for m in self.modules_for(f, fn):
            other = [w for w in who if w[0] != m]
            if any(w[0] == m for w in who) and len(who) > 1 or (who and not other):
                if not other or name not in ("Nioh3Mod_Init", "Nioh3Mod_SetEnabled"):
                    continue
            if not who:
                self.add("export", m, "", name, f, line, "broken", "calls an export that no module has",
                         "correct the name, or remove the call and what depended on it")
            elif len(other) > 1 and m == self.tl.CORE:
                self.add("export", m, "(every module)", name, f, line, "declared", "the module protocol: the core loader calls it in each module that has it")
            elif len(other) > 1:
                self.add("export", m, "", name, f, line, "unresolved", f"{len(other)} modules export it ({', '.join(sorted(w[0] for w in other)[:4])}, ...); which one is only known at run time",
                         via="" if self.owner(f) else "shared code")
            else:
                w = other[0]
                ok, why, fix = self.how(m, w[0])
                self.add("export", m, w[0], name, f, line, "declared" if ok else "undeclared", why, fix, w[1], w[2])

    def export_names(self):
        """an export's name written as a string anywhere (a wrapper's argument, a table): each place is a link of its own, whatever
        the one GetProcAddress behind it looks like. A module naming its own export is none."""
        have = {(x["name"], x["file"], x["line"]) for x in self.links if x["kind"] == "export"}
        macros = {k: v for k, v in self.gdef.items() if v in self.exp}
        named = set()
        for f in self.code:
            u = self.u[f]
            for name, line, fn in [*u.words, *((v, *at) for k, v in macros.items() for at in u.uses_of(k))]:
                named.add(name)
                if name in self.exp and (name, f, line) not in have:
                    self.export_use(f, line, fn, (LIT, name))
        named |= {x["name"] for x in self.links if x["kind"] == "export"}
        for name, who in sorted(self.exp.items()):
            if name.startswith("Nioh3") and name not in named:
                for m, f, line in who:
                    why = self.offered(name, f, line)
                    self.add("export", m, "", name, f, line, "offered" if why else "odd", why or "an export that no module looks up",
                             "" if why else "drop the export. Is it meant for other modders? Say so behind it: // offered to others: <what for>")

    def dll_names(self):
        """a module's DLL name written as a string anywhere (a roster table, the argument of a helper round GetModuleHandle). The lookup
        itself is then a line without a name, listed as unresolved; the names are the real links"""
        have = {(x["to"], x["file"], x["line"]) for x in self.links if x["kind"] == "dll"}
        macros = {k: v for k, v in self.gdef.items() if cscan.DLL_RX.fullmatch(v)}
        for f in self.code:
            u = self.u[f]
            if f == "mod/shared/n3modlist.h":
                continue  # the list of all modules that test_links.py reads the names from: it is about every module and links none
            for name, line, fn in [*u.dll_words, *((v, *at) for k, v in macros.items() for at in u.uses_of(k))]:
                t = self.reg.target(name)
                if not t or t in ("?", self.tl.CORE):  # "?": a name of ours that is no module (a window class, a mutex)
                    continue
                for m in self.modules_for(f, fn):
                    if m == t or (t, f, line) in have or (m, t, f, line) in have:
                        continue
                    have.add((m, t, f, line))
                    ok, why, fix = self.how(m, t)
                    self.add("dll", m, t, t, f, line, "declared" if ok else "undeclared", why + " (its DLL is named here for a lookup elsewhere)", fix, *self.home(t),
                             via="" if self.owner(f) else "shared code")

    def switch_use(self, f, line, fn, name):
        """Core's mod_flag("X"): is mod X switched on?"""
        if not re.fullmatch(r"\w+", name):
            return self.unresolved("switch", "read", f, line, fn, name)
        to = next((k for k in self.reg.by_stem.values() if k.lower() == name.lower()), None)
        for m in self.modules_for(f, fn):
            if m.lower() == name.lower() or m == self.tl.CORE:
                continue
            if not to:
                self.add("switch", m, "", name, f, line, "broken", "asks for the on/off switch of a module that does not exist", "correct the name, or remove the read")
                continue
            ok, why, fix = self.how(m, to)
            if not ok and any(x["kind"] == "page" and x["state"] == "declared" and (x["from"], x["to"]) == (m, to) for x in self.links):
                ok, why, fix = True, f"the page ABI: {m} draws {to}'s page, and asks whether it is on first", ""
            self.add("switch", m, to, to, f, line, "declared" if ok else "undeclared", why, fix, *self.home(to))

    # ---- another module's ini, log or data files
    def replaced(self):
        """{the file name of an earlier mod of ours: the module that took its place (Replaces= in its ship.ini)}: its old files are that module's"""
        if not hasattr(self, "_replaced"):
            self._replaced = {}
            for m, bat in self.pl["mods"].items():
                f = (bat.parent / "ship.ini").as_posix()
                if f in self.files:
                    for line in re.findall(r"(?im)^[ \t]*Replaces[ \t]*=(.*)$", self.tree.read(f)):
                        for old in filter(None, map(str.strip, line.split(","))):
                            self._replaced["nioh3" + old.lower()] = self.key(m)
        return self._replaced

    def own_shared(self, f, shown):
        """a file that only this one piece of shared code names"""
        return f.startswith(SHARED) and all(shown not in {x[1] for x in self.u[g].our_files} for g in self.code if g != f)

    def other_files(self):
        core = self.tl.CORE
        for f in self.code:
            for name, shown, line, fn in self.u[f].our_files:
                t = self.reg.by_stem.get(name.lower()) or self.replaced().get(name.lower().split("_")[0])
                for a in self.modules_for(f, fn):
                    if t is None and self.own_shared(f, shown):
                        self.add("file", a, "", shown, f, line, "declared", f"the shared code's own file: only {f} names it, no module writes or reads it by itself")
                    elif t is None:
                        self.add("file", a, "", shown, f, line, "odd", "a file named like ours that belongs to no module")
                    elif a != t:
                        hf, hl = self.home(t)
                        ok = t == core or a == core or self.same(a, t)
                        why = ("the core loader's own file" if t == core else "the core loader" if a == core else "both are parts of one mod (test_links.py PARTS)") \
                            if ok else f"each mod reads only its own ini and files; this one is {t}'s"
                        self.add("file", a, t, shown, f, line, "declared" if ok else "undeclared", why,
                                 "" if ok else f"ask {t} for the value: its Core service, or a ctx key it publishes", hf, hl,
                                 via="" if self.owner(f) else "shared code")

    # ---- a pipe, shared memory, event or mutex that two modules name
    def objects(self):
        use = collections.defaultdict(list)
        for f in self.code:
            u = self.u[f]
            if "pipe\\\\" in u.code or "Local\\\\" in u.code or "Global\\\\" in u.code:
                for m in OBJECT_RX.finditer(u.code):
                    fr = u.frames(m.start())
                    made = "Create" in re.split(r"[;{}]", u.code[:m.start()])[-1] and "CreateFile" not in re.split(r"[;{}]", u.code[:m.start()])[-1]
                    use[m.group(1).replace("\\\\", "\\")].append((made, f, u.line(m.start()), fr[-1].name if fr else None))
        for name, at in sorted(use.items()):
            if len({f for _, f, _, _ in at}) < 2:
                continue  # one file: one module's own, or a shared header every module builds
            made, tf, tl, tfn = max(at, key=lambda x: x[0])
            for b in self.modules_for(tf, tfn):
                for _, f, line, fn in at:
                    for a in self.modules_for(f, fn):
                        if a != b:
                            ok, why, fix = self.how(a, b)
                            self.add("object", a, b, name, f, line, "declared" if ok else "undeclared", why, fix, tf, tl)

    # ---- rule 12: one module's file inside another module's build
    def sources(self):
        pl = self.pl
        fix = "move the part both need to mod/shared or a tool; a test belongs to the module it tests (two at once: mod/tests/contracts)"
        for f, v in sorted(pl["rb"].items()):
            a = self.key(self.owners.of(f))
            if isinstance(v, str):
                self.add("source", "(every module)", a, f[4:], f, 1, "undeclared", "an edit rebuilds everything: " + v, fix, f, 1)
                continue
            for m in v:
                if m == self.owners.of(f):
                    continue
                w = self.built_by(m, f)
                self.add("source", self.key(m), a, f[4:], *w, "undeclared", f"{a}'s file is compiled into {self.key(m)}, so a change to it rebuilds {self.key(m)}", fix, f, 1)
        for k, to in sorted(pl["inc"].items()):
            f, h = k.split(" -> ")
            o = self.owner(f)
            self.add("source", self.key(o) if o else "(shared code)", self.key(to), "#include " + h[4:], f, self.include_line(f, h),
                     "undeclared", ("a shared header" if not o else self.key(o) + "'s file") + f" includes {self.key(to)}'s {h[4:]}", fix, h, 1)
        for m in pl["g3"]:
            self.add("guard", "(shared code)", "", "G3", "tools/fastrel/fastrel.py", 1, "undeclared", m, "fix the planner")
        for x in pl["unowned"]:
            self.add("guard", "(shared code)", "", x, "tools/fastrel/owners.json", 1, "undeclared", f"{x} has no owner", "add it to its module in tools/fastrel/owners.json")
        for x in pl["ghosts"]:
            self.add("guard", x, "", "owners.json", "tools/fastrel/owners.json", 1, "undeclared", f"owners.json names module {x}, but there is no mod/{x}/build.bat", "remove or correct the entry")

    def include_line(self, f, h):
        base = h.rsplit("/", 1)[-1].lower()
        t = self.tree.read(self.tree.real(f))
        for m in re.finditer(r'^\s*#\s*include\s+"([^"]*)"', t, re.M):
            if m.group(1).replace("\\", "/").rsplit("/", 1)[-1].lower() == base:
                return t.count("\n", 0, m.start(1)) + 1
        return 1

    def built_by(self, m, f):
        """(file, line) in module m that pulls f in: an #include in its sources, or its build.bat"""
        base = f.rsplit("/", 1)[-1].lower()
        hits = []
        for g in sorted(self.pl["ins"].get(m, ())):
            if g != f and g in self.u and base in self.tree.read(g).lower():
                n = self.include_line(g, f)
                if n > 1 or re.search(r'include\s+"[^"]*' + re.escape(base), self.tree.read(g).split("\n", 1)[0], re.I):
                    hits.append((self.owner(g) != m, g, n))
        if hits:
            return min(hits)[1:]
        b = self.pl["mods"][m].as_posix()
        return b, self.line_of(b, base)

    # ---- Engine Fix's features
    def features(self):
        table = "mod/shared/feature_deps.json"
        if not self.tree.has(table) and not self.pl["feature"]:
            return
        allowed = self.e.json(self.tree, table).get("allowed", {})
        used = set()
        for (src, hdr), (f, line) in sorted(self.pl["feature"].items()):
            h = hdr[4:].lower()
            dst = self.e.clinc.feature_of(str(Path(self.e.clinc.MOD_ROOT).parent / hdr))
            ok = h in allowed.get(src, [])
            used.add((src, h))
            self.add("feature", "feature:" + src, "feature:" + dst, h, f, line, "declared" if ok else "undeclared",
                     f"listed for {src} in {table}" if ok else f"feature {src} reaches {dst}'s header; {table} does not list it",
                     "" if ok else "move the shared part to mod/shared, or have the edge reviewed and listed in " + table, hdr, 1)
        for src, hs in sorted(allowed.items()):
            for h in hs:
                if (src, h) not in used and self.tree.has(table):
                    self.add("feature", "feature:" + src, "", h, table, self.line_of(table, f'"{h}"'), "odd",
                             "listed, but " + ("no source of that feature reaches it any more" if self.tree.has("mod/" + h) else "the header does not exist any more"),
                             "delete the entry")

    # ---- two modules at one game address
    def place(self, v):
        """one name for one place: its address, also of a byte pattern that a generated table has (or that holds a table's pattern,
        or is part of one: each is found exactly once in the game, so both are the same code); else the pattern itself"""
        if v[0] == LIT:
            return v[1]
        _, pat, off = v
        if off is None:
            return pat
        got = self.sigs.get(pat)
        if got is not None:
            return got + off
        for p, rva in self.sigs.items():
            a, b = (p, pat) if len(p) > len(pat) else (pat, p)
            i = a.find(b)
            if i >= 0 and len(b) >= 35 and not i % 3:
                return rva + off + (i // 3 if a is p else -(i // 3))
        return f"{pat} +{off:X}"

    def hooks(self):
        at = collections.defaultdict(list)
        for kind, role, f, line, fn, v, helper in self.uses:
            if kind != "hook":
                continue
            if v[0] not in (LIT, SIG):
                self.unresolved(kind, role, f, line, fn, v[1], helper)
                continue
            for m in self.modules_for(f, fn):
                at[self.place(v)].append((m, f, line))
        for rva, ws in sorted(at.items(), key=str):
            first = {}
            for w in ws:
                first.setdefault(w[0], w)
            ms = [first[k] for k in sorted(first)]
            for i, a in enumerate(ms):
                for b in ms[i + 1:]:
                    self.add("hook", a[0], b[0], f"+{rva:X}" if isinstance(rva, int) else rva, a[1], a[2], "odd", "both patch this game address; both must chain (mod/shared/hookchain.h) and claim it (hook_claim)",
                             "one tool should own the hook and serve both", b[1], b[2])

    def combos_asked(self):
        """{(mod, partner): "file:line"}: the code that asks a combo's switch (mod/common/combo_bind.h: both names stand there as text). A combo can
        go through a tool both use (Roguelike tells the Combat tool, Enemy AI reads it there): then this is its only trace in the mod's own code"""
        out = {}
        for f, u in self.u.items():
            for fn, pos, args in u.calls({"N3ComboIsOn", "N3ComboBind", "N3ComboSwitch"}):
                i = 1 if fn == "N3ComboSwitch" else 2
                names = [re.fullmatch(r'\s*"(\w+)"\s*', a) for a in args[i:i + 2]]
                if len(names) == 2 and all(names):
                    out.setdefault(tuple(m.group(1).lower() for m in names), f"{f}:{u.line(pos)}")
        return out

    # ---- Uses= / Combo= / Requires=
    def manifest_lines(self):
        asked = self.combos_asked()
        linked = {(x["from"].lower(), x["to"].lower()) for x in self.links if x["kind"] in ("dll", "export", "switch", "service", "ctx", "page", "file", "source")}
        for f in self.manifests.values():
            sec, me = "", ""
            text = self.tree.read(f)
            info = self.tl.read_manifest(self.tree.root() / f)
            me = info["name"]
            for n, raw in enumerate(text.splitlines(), 1):
                s = raw.strip().lstrip("\ufeff")
                if s.startswith("["):
                    sec = s.lower()
                m = re.match(r"(Uses|Combo|Requires)\s*=\s*(.+)", s, re.I)
                if not m or sec != "[mod]":
                    continue
                k = m.group(1).capitalize()
                names = [m.group(2).split("|", 1)[0]] if k == "Combo" else m.group(2).split(",")
                for t in (x.strip() for x in names):
                    if not t:
                        continue
                    ti = self.reg.info.get(t.lower())
                    real = ti["name"] if ti else next((x for x in self.reg.by_stem.values() if x.lower() == t.lower()), None)
                    if not real:
                        self.add("manifest", me, "", f"{k}={t}", f, n, "undeclared", f"{k}= names {t}, which is no module", "correct the name or delete the line")
                        continue
                    hf, hl = self.home(real)
                    if k == "Uses" and ti and not ti["tool"]:
                        self.add("manifest", me, real, f"{k}={t}", f, n, "odd", f"Uses= is for tools; {real} is a mod (Combo= is what the guards read)", "", hf, hl)
                        continue
                    a, b = me.lower(), real.lower()
                    code = (a, b) in linked or (k == "Combo" and ((b, a) in linked or (a, b) in asked))
                    note = m.group(2).split("|", 1)[1].strip() if k == "Combo" and "|" in m.group(2) else ""
                    self.add("manifest", me, real, f"{k}={t}", f, n, "declared" if code else "odd",
                             (note or f"declared {k}=") if code else "declared, but no link in the code was found for it", "" if code else "delete the line if nothing needs it", hf, hl)
                    if note:
                        self.links[-1]["gives"] = note

    # ---- module list for the UI and explain
    def modules(self):
        out = {}
        for m in self.pl["mods"]:
            k = self.key(m)
            i = self.reg.info.get(k.lower(), {})
            f = self.manifests.get(k.lower(), "")
            text = self.tree.read(f) if f else ""
            get = lambda n: (re.search(r"^" + n + r"=(.*)$", text, re.M | re.I) or [None, ""])[1].strip()
            out[k] = dict(name=k, title=get("DisplayName") or ("Core loader" if k == self.tl.CORE else k), folder=self.pl["mods"][m].parent.as_posix(), manifest=f,
                          role="core" if k == self.tl.CORE else "tool" if i.get("tool") else "mod", category=get("Category"), about=get("Description"), part_of="")
        for k in out:  # test_links.py PARTS: one product in several DLLs; the one with a manifest is the mod the player sees
            g = next((g for g in self.tl.PARTS if k.lower() in g), ())
            head = [x for x in out if x.lower() in g and out[x]["manifest"]]
            if len(head) == 1 and head[0] != k:
                out[k]["part_of"] = head[0]
        return out
