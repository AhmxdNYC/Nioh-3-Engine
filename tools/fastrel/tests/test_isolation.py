r"""test_isolation.py - rule 12 guard: changing one mod never rebuilds another (tools plan 4.3, tools/README-tools.md).

    py -I tools\fastrel\tests\test_isolation.py             check; exit 1 on a failure
    ... --fastrel <other checkout>\tools\fastrel\fastrel.py     run the same checks against another checkout's planner

G0  every path under mod/ has an owner in tools/fastrel/owners.json (a module, a tool mod/tools/<name>/, or infra).
G1  for every file a module A owns, fastrel's real planner (fastrel.plan(files=[f])) must not plan a FULL rebuild and must not
    affect any module but A.
G3  an infra file (mod/shared, mod/common) rebuilds exactly the modules whose include closure contains it, never all of them.
G4  a file A owns does not #include a file another module B owns (infra and the tools' ABI headers are fine). Infra (mod/shared,
    mod/common, ...) is checked too: an infra header that includes a module's file (shared/diag_abi.h -> overlay/*, audit 2.1)
    hides that module's files in every reader's build.
Every violation fails: there is no list of exceptions and no way to add one. The way out is to fix the cause: a test lives in the
module whose code it tests, what two modules share is one small header in mod/shared or a tool's service, and a check that needs
two modules at once is a contract test (mod/tests/contracts).
"""
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FR_DIR = HERE.parent
ROOT = FR_DIR.parents[1]
OWNERS = FR_DIR / "owners.json"


def load_fastrel(path=None, prepare=None):
    """prepare(fr): called before the scans; the link engine (tools/arch) points the planner at another tree with it"""
    spec = importlib.util.spec_from_file_location("fastrel", Path(path) if path else FR_DIR / "fastrel.py")
    fr = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fr)
    if prepare:
        prepare(fr)
    # the real planner, with its per-module scans done once for the whole run (they do not depend on the changed file)
    mods = fr.modules()
    ins = {m: fr.module_inputs(m, b) for m, b in mods.items()}
    fr.modules = lambda: mods
    fr.module_inputs = lambda m, b: ins[m]
    if hasattr(fr, "stamp_inputs"):
        st = {m: fr.stamp_inputs(b) for m, b in mods.items()}
        fr.stamp_inputs = lambda b: st[next(m for m, x in mods.items() if x == b)]
    fr.build_jobs = lambda *a, **k: []  # jobs are not under test; affected / full are
    return fr, mods, ins


def mod_files() -> list:
    out = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "mod/"], cwd=ROOT, capture_output=True, text=True,
                         check=True).stdout.split("\n")
    keep = []
    for f in out:
        f = f.strip().replace("\\", "/")
        if not f or not (ROOT / f).is_file():
            continue
        parts = f.split("/")
        if "build" in parts[2:4] or "bin" in parts[2:4]:
            continue
        keep.append(f)
    return sorted(set(keep))


class Owners:
    def __init__(self, data, mods):
        self.pre = []
        for m, ps in data.get("modules", {}).items():
            self.pre += [(p, m) for p in ps]
        self.pre += [(p, "infra") for p in data.get("infra", [])]
        self.pre += [(f"mod/{m}/", m) for m in mods]  # "tools/x" too: a new mod or tool needs no entry
        self.pre.sort(key=lambda x: -len(x[0]))
        self.low, self.memo = [(p.lower(), o) for p, o in self.pre], {}

    def of(self, f: str) -> str:
        if f not in self.memo:
            fl = f.lower()
            self.memo[f] = next((o for p, o in self.low if fl.startswith(p)), "")
        return self.memo[f]


def plan_of(fr, f):
    p, _ = fr.plan("", False, files=[f])
    return set(p["affected"]), p["full"]


def g1(fr, owners, files):
    viol = {}
    for f in files:
        o = owners.of(f)
        if o in ("", "infra"):
            continue
        aff, full = plan_of(fr, f)
        if full:
            viol[f] = "FULL: " + full
        elif aff - {o}:
            viol[f] = sorted(aff)
    return viol


def g3(fr, ins, files):
    errs = []
    samples = [f for f in ("mod/shared/rush_abi.h", "mod/shared/abi/n3svc.h", "mod/common/boss_spawn.h", "mod/shared/hookchain.h")
               if f in files]
    for f in samples:
        aff, full = plan_of(fr, f)
        readers = {m for m, s in ins.items() if f in s}
        if full:
            errs.append(f"G3 {f}: plans a FULL rebuild ({full}); it must rebuild only {sorted(readers)}")
        elif aff != readers:
            errs.append(f"G3 {f}: rebuilds {sorted(aff)}, expected its readers {sorted(readers)}")
    return errs, samples


def g4(fr, owners, files):
    viol = {}
    extra = (ROOT / "mod", ROOT / "mod" / "shared")
    for f in files:
        o = owners.of(f)
        if not o or not f.lower().endswith((".c", ".cpp", ".h", ".inc", ".hpp")):
            continue
        p = ROOT / f
        try:
            names = fr.INC_RX.findall(p.read_text(encoding="utf-8", errors="replace"))
        except OSError:
            continue
        for n in names:
            n = n.replace("\\\\", "/").replace("\\", "/")
            for base in (p.parent, *extra):
                q = base / n
                if q.is_file():
                    r = fr.rel(q)
                    to = owners.of(r) if r else ""
                    if to and to not in ("infra", o):
                        viol[f"{f} -> {r}"] = to
                    break
    return viol


def failures(rb, inc) -> list:
    """one message per violation; there is no list of accepted ones"""
    return [f"G1 {k}: an edit rebuilds {v if isinstance(v, str) else ', '.join(v)}" for k, v in sorted(rb.items())] \
        + [f"G4 {k}: includes a file of {v}" for k, v in sorted(inc.items())]


def main(argv) -> int:
    other = argv[argv.index("--fastrel") + 1] if "--fastrel" in argv else None  # compare another checkout's planner (read only)
    fr, mods, ins = load_fastrel(other)
    owners = Owners(json.loads(OWNERS.read_text(encoding="utf-8")), mods)
    files = mod_files()
    errs = []
    unowned = sorted({"/".join(f.split("/")[:2]) for f in files if not owners.of(f)})
    errs += [f"G0 {u}: no owner in tools/fastrel/owners.json" for u in unowned]
    for m in owners_modules(owners):
        if m not in mods:
            errs.append(f"G0 owners.json names module {m}, but there is no mod/{m}/build.bat")
    rb, inc = g1(fr, owners, files), g4(fr, owners, files)
    e3, samples = g3(fr, ins, files)
    errs += e3
    errs += failures(rb, inc)
    # summary: today's fan-out per owning module
    per = {}
    for f, v in rb.items():
        o = owners.of(f)
        d = per.setdefault(o, [0, 0, set()])
        d[0] += 1
        if isinstance(v, str):
            d[1] += 1
        else:
            d[2] |= set(v) - {o}
    owned = sum(1 for f in files if owners.of(f) not in ("", "infra"))
    print(f"owned files checked: {owned} (of {len(files)} under mod/), modules: {len(mods)}")
    print(f"G1 owned files whose edit rebuilds another module: {len(rb)} ({sum(1 for v in rb.values() if isinstance(v, str))} plan FULL)")
    for o in sorted(per, key=lambda x: -per[x][0]):
        n, full, others = per[o]
        print(f"  {o:18} {n:4} files" + (f", {full} FULL" if full else "") + (f" -> also rebuilds {', '.join(sorted(others))}" if others else ""))
    print(f"G4 cross-owner includes: {len(inc)}")
    for f in samples:
        aff, full = plan_of(fr, f)
        print(f"G3 {f}: {'FULL' if full else sorted(aff)}")
    for e in errs:
        print("FAIL " + e)
    if not other:
        errs += [f"{x['file']}:{x['line']} {x['why']}" for x in new_links(("source", "feature", "guard")) if x["kind"] != "feature"] if not errs else []
    print("test_isolation: " + ("OK" if not errs else f"{len(errs)} failures"))
    return 1 if errs else 0


def new_links(kinds) -> list:
    """prints the links added since the base branch, from the one link engine (tools/arch), in the words the CLI and the UI use;
    returns that engine's problems of these kinds, so a guard can never pass what the tool calls a problem"""
    p = ROOT / "tools" / "arch" / "arch.py"
    if not p.is_file():
        return []
    spec = importlib.util.spec_from_file_location("arch", p)
    arch = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(arch)
    return arch.print_new(ROOT, kinds)


def owners_modules(owners):
    return sorted({o for _, o in owners.pre if o != "infra"})


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
