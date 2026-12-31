r"""test_links.py - rule 13 guard: a mod calls into another mod only through a link its manifest.ini declares.

    py -I tools\fastrel\tests\test_links.py            check; exit 1 on any undeclared link (zero tolerance, no allow list)
    py -I tools\fastrel\tests\test_links.py --report   also list every link found, declared or not

A link is a lookup of another module's DLL in shipped source (tests/ folders are skipped): N3ModA/W, N3ModDir*/Ini*/File*
(mod/shared/n3modules.h), GetModuleHandle*/LoadLibrary* on a "Nioh3..." name, and N3ToolGet/Acquire/Release(..., dll)
(mod/common/tool_bind.h). The name must be a string literal, or a #define or string constant that holds one; a lookup by a variable (the loader's and
Engine Fix's manifest-driven rosters) is not a link to one mod and is not checked.

The caller is the module that owns the file (tools/fastrel/owners.json, as test_isolation.py); a lookup in shared infra
(mod/common, mod/shared, ...) belongs to every module whose build reads that file. A link passes when:
  - the target is the caller itself, or the core loader (Core.dll / Nioh3Engine.asi; n3engine itself is never checked);
  - caller and target are parts of ONE mod (PARTS below: Engine Fix and the DLLs split out of it, nothing else);
  - the target is a tool (Tool=1 in its manifest) and the caller's manifest lists it in Uses=;
  - the target is a mod and a Combo= line joins the two, on EITHER manifest (Mod Forge and the in-game Mods page show a combo
    on both cards whichever side declares it: launcher/forge-core/ModDeps.cs ModCombos.LinesFor, mod/shared/n3combo_calc.h).
A module on hold (built and tested, in no release list yet) keeps its manifest as manifest.hold.ini, which the loader, Mod Forge and
the release lists do not read. Its links are judged by that file as if it were manifest.ini (module_manifests below), so the day
it is renamed nothing new turns up. A folder with a manifest.ini is not on hold: only that file counts there.
A lookup of a "Nioh3..." name that is no known module fails too (a typo, or a module that does not exist yet).
"""
import functools
import importlib.util
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("test_isolation", HERE / "test_isolation.py")
iso = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(iso)
ROOT = iso.ROOT
CORE = "core"
# Parts of one mod. Engine Fix was one DLL; these three DLLs were split out of it.
# They are one product ("Nioh 3 Engine Fix" pack, no gameplay of their own), so a lookup between any two of them is a mod calling
# its own code. Only among these four: every other mod looking up one of them is still an undeclared link. Not an allow list: a
# separate mod never belongs here.
PARTS = (frozenset({"enginefix", "framepacing", "fpsshaders", "streaming"}),)
CODE_EXT = (".c", ".cpp", ".h", ".inc", ".hpp")

# call -> index of the argument that names the module
CALLS = {**{f"N3Mod{k}{w}": 0 for k in ("", "Dir", "Ini", "File") for w in "AW"},
         **{f"LoadLibrary{x}": 0 for x in ("A", "W", "ExA", "ExW")},
         **{f"GetModuleHandle{x}": 0 for x in ("A", "W")}, **{f"GetModuleHandleEx{x}": 1 for x in ("A", "W")},
         **{f"N3Tool{x}": 2 for x in ("Get", "Acquire", "Release", "Ref")}}
CALL_RX = re.compile(r"\b(" + "|".join(sorted(CALLS, key=len, reverse=True)) + r")\s*\(")
TOKEN_RX = re.compile(r'//[^\n]*|/\*.*?\*/|L?"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
NAME_RX = re.compile(r"\b(?:" + "|".join(sorted(CALLS, key=len, reverse=True)) + r")\b")
DEFINE_RX = re.compile(r'^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+L?"([^"\n]*)"', re.M)
# const wchar_t* kDll = L"Nioh3X"; / constexpr char kDll[] = "Nioh3X"; (a lookup by such a name is a lookup by the literal)
CONST_RX = re.compile(r'\bconst(?:expr)?\b[^;={}()"\n]*?\b(\w+)[ \t]*(?:\[\w*\][ \t]*)?=[ \t]*L?"([^"\n]*)"[ \t]*;')
LIT_RX = re.compile(r'^L?"([^"]*)"$')


def strip_comments(text: str) -> str:
    """comments -> spaces (newlines kept, so line numbers stay right); strings untouched"""
    return TOKEN_RX.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)) if m.group(0)[0] == "/" else m.group(0), text)


@functools.lru_cache(None)
def views(text: str) -> tuple:
    """(comments blanked, strings blanked too): same length and line numbers as text"""
    code = strip_comments(text)
    return code, TOKEN_RX.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), code)


def args_of(text: str, i: int) -> list:
    """top-level arguments of the call whose '(' is at text[i]"""
    out, depth, cur, j = [], 0, [], i + 1
    while j < len(text):
        c = text[j]
        m = TOKEN_RX.match(text, j) if c in "\"'L" else None
        if m and m.group(0)[0] != "/":
            cur.append(m.group(0))
            j = m.end()
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                out.append("".join(cur).strip())
                return out
            depth -= 1
        elif c == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
            j += 1
            continue
        cur.append(c)
        j += 1
    return out


def stem(name: str) -> str:
    """'Mods\\X\\Nioh3Foo.dll' / L"Nioh3Foo" -> 'nioh3foo'"""
    n = re.split(r"[\\/]", name)[-1]
    return re.sub(r"\.(dll|asi)$", "", n, flags=re.I).lower()


@functools.lru_cache(None)
def iso_inc(text: str) -> list:
    """every quoted #include of a text"""
    return re.findall(r'^\s*#\s*include\s+"([^"]+)"', text, re.M)


@functools.lru_cache(None)
def own_constants(text: str) -> dict:
    own = {}
    for k, v in CONST_RX.findall(text):
        own[k] = v if own.get(k, v) == v else None
    return {k: v for k, v in own.items() if v}


def constants(text: str, defines: dict) -> dict:
    """defines, plus this file's own string constants (a name with two values in it is left out; a #define always wins)"""
    return {**own_constants(text), **defines}


@functools.lru_cache(None)
def defines_of(text: str) -> list:
    return DEFINE_RX.findall(text)


@functools.lru_cache(None)
def raw_lookups(text: str) -> list:
    """[(line, argument that names the module, as written)] for every module lookup; read once per text"""
    if not NAME_RX.search(text):
        return []
    code, bare = views(text)  # strings blanked too: a call inside one is no call
    out = []
    for m in CALL_RX.finditer(bare):
        a = args_of(code, m.end() - 1)
        k = CALLS[m.group(1)]
        if len(a) <= k:
            continue
        out.append((code.count("\n", 0, m.start()) + 1, a[k]))
    return out


def lookups(text: str, defines: dict) -> list:
    """[(line, name as written)] for every module lookup whose name is a literal, or a #define / constant of one"""
    raw, out = raw_lookups(text), []
    known = constants(text, defines) if raw else {}
    for line, arg in raw:
        lit = LIT_RX.match(arg)
        name = lit.group(1) if lit else known.get(arg)
        if name:
            out.append((line, name))
    return out


def read_manifest(p: Path) -> dict:
    info, sec = {"name": "", "dll": "", "tool": False, "uses": set(), "combos": set()}, ""
    for raw in p.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        line = raw.strip()
        if not line or line[0] in ";#":
            continue
        if line.startswith("["):
            sec = line.lower()
            continue
        if sec != "[mod]" or "=" not in line:
            continue
        k, v = (x.strip() for x in line.split("=", 1))
        k = k.lower()
        if k == "name":
            info["name"] = v
        elif k == "dll":
            info["dll"] = v
        elif k == "tool":
            info["tool"] = v == "1" or v.lower() == "true"
        elif k == "uses":
            info["uses"] |= {x.strip().lower() for x in v.split(",") if x.strip()}
        elif k == "combo" and "|" in v:
            info["combos"].add(v.split("|", 1)[0].strip().lower())
    return info


def module_manifests(files) -> list:
    """the manifest of every module in files: <folder>/manifest.ini, or <folder>/manifest.hold.ini while the module is on hold"""
    at = {"manifest.ini": {}, "manifest.hold.ini": {}}
    for f in files:
        folder, _, name = f.rpartition("/")
        if folder and name.lower() in at and not is_test(f):
            at[name.lower()][folder.lower()] = f
    return sorted({**at["manifest.hold.ini"], **at["manifest.ini"]}.values())


class Registry:
    """module keys (manifest Name= / n3modlist.h key), their DLL stems, owners and manifests"""

    def __init__(self, manifests: dict, modlist: list, bats: dict, owner_of):
        self.by_stem = {"core": CORE, "nioh3engine": CORE}  # the loader: Core.dll, Nioh3Engine.asi
        self.key_of_owner, self.info = {"n3engine": CORE}, {}
        for path, info in manifests.items():
            if not info["name"]:
                continue
            key = info["name"]
            self.info[key.lower()] = info
            if info["dll"]:
                self.by_stem[stem(info["dll"])] = key
            o = owner_of(path)
            if o and o != "infra":
                self.key_of_owner.setdefault(o, key)
        for key, dll in modlist:
            self.by_stem.setdefault(stem(dll), key)
        for o, bat_text in bats.items():  # a module with no manifest: the n3modlist.h DLL its build.bat makes
            if o in self.key_of_owner:
                continue
            made = {stem(x) for x in re.findall(r"[\w\\/.-]+\.(?:dll|asi)\b", bat_text, re.I)}
            keys = {self.by_stem[s] for s in made if s in self.by_stem and self.by_stem[s] != CORE}
            if len(keys) == 1:
                self.key_of_owner[o] = keys.pop()

    def target(self, name: str):
        s = stem(name)
        if s in self.by_stem:
            return self.by_stem[s]
        return "?" if re.fullmatch(r"nioh3\w+", s) else None  # Nioh3.exe is the game, kernel32 etc. are Windows

    def allowed(self, caller: str, target: str) -> bool:
        if target in (CORE, caller) or caller == CORE:
            return True
        if any(caller.lower() in g and target.lower() in g for g in PARTS):
            return True
        if target == "?":
            return False
        mine, theirs = self.info.get(caller.lower()), self.info.get(target.lower())
        if theirs and theirs["tool"]:
            return bool(mine) and target.lower() in mine["uses"]
        return bool(mine and target.lower() in mine["combos"]) or bool(theirs and caller.lower() in theirs["combos"])

    def why(self, caller: str, target: str) -> str:
        if target == "?":
            return "which is no known module (no manifest.ini Dll= or n3modlist.h entry)"
        mine, theirs = self.info.get(caller.lower()), self.info.get(target.lower())
        kind = "Uses=" if theirs and theirs["tool"] else "Combo="
        if not mine:
            return f"but {caller} ships no manifest.ini to declare a {kind} for it"
        if kind == "Uses=":
            return f"but {caller}'s manifest lists no Uses={target} (it is a tool)"
        return f"but {caller}'s manifest declares no Combo=/Uses= for it (and {target}'s declares no Combo={caller})"


def is_test(f: str) -> bool:
    parts = f.lower().split("/")
    return any(p in ("tests", "test") for p in parts[:-1])


def collect(files, owner_of, readers_of, defines, registry, read):
    """[(file, line, written name, caller key, target key, ok)], one per file:line + caller + target"""
    out, seen = [], set()
    for f in files:
        if is_test(f) or not f.lower().endswith(CODE_EXT):
            continue
        o = owner_of(f)
        callers = [o] if o not in ("", "infra") else sorted(readers_of(f))
        found = lookups(read(f), defines)
        for line, name in found:
            t = registry.target(name)
            if t is None:
                continue
            for c in callers:
                ck = registry.key_of_owner.get(c, c)
                if (f, line, ck, t) in seen:
                    continue
                seen.add((f, line, ck, t))
                out.append((f, line, name, ck, t, registry.allowed(ck, t)))
    return out


def gather(root, fr, mods, ins, owners, files, read):
    """(links as collect() returns them, registry, readers(f)) of one tree. The guard below and the link engine (tools/arch) both
    call this, so they see the same lookups and reach the same verdict."""
    manifests = {f: read_manifest(root / f) for f in module_manifests(files)}
    listed = "mod/shared/n3modlist.h"
    modlist = re.findall(r'\{L"(\w+)",\s*L"([^"]+)"\}', read(listed)) if listed in files else []
    reg = Registry(manifests, modlist, {m: b.read_text(encoding="utf-8", errors="replace") for m, b in mods.items()}, owners.of)
    defines = {}
    for f in files:
        if f.lower().endswith(CODE_EXT) and not is_test(f):
            for k, v in defines_of(read(f)):
                defines[k] = v if defines.get(k, v) == v else None  # two different values: not resolvable
    incs = {f: {Path(n.replace("\\", "/")).name.lower() for n in fr.INC_RX.findall(read(f))}
            for f in files if f.lower().endswith(CODE_EXT) and not is_test(f)}

    def readers(f):  # modules whose build reads f AND one of whose shipped (non-test) inputs #includes it
        base = Path(f).name.lower()
        return {m for m, s in ins.items() if f in s and any(base in incs.get(g, ()) for g in s if g != f)}
    return collect(files, owners.of, readers, {k: v for k, v in defines.items() if v}, reg, read), reg, readers


def main(argv) -> int:
    report = "--report" in argv
    fr, mods, ins = iso.load_fastrel()
    owners = iso.Owners(json.loads(iso.OWNERS.read_text(encoding="utf-8")), mods)
    read = lambda f: (ROOT / f).read_text(encoding="utf-8", errors="replace")
    links, reg, _ = gather(ROOT, fr, mods, ins, owners, iso.mod_files(), read)
    bad = [x for x in links if not x[5]]
    print(f"module lookups checked: {len(links)} in shipped source, {len(bad)} undeclared")
    if report:
        for f, line, name, c, t, ok in links:
            print(f"  {'ok  ' if ok else 'FAIL'} {f}:{line} {c} -> {t} ({name})")
    for f, line, name, c, t, ok in bad:
        via = "" if iso.Owners.of(owners, f) not in ("", "infra") else f" (built into {c})"
        print(f"FAIL {f}:{line}{via} looks up {stem(name) if t == '?' else name} {reg.why(c, t)}")
    iso.new_links(None)
    print("test_links: " + ("OK" if not bad else f"{len(bad)} failures"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
