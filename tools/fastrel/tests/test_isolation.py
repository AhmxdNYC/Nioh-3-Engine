r"""test_isolation.py - rule 12 guard: changing one mod never rebuilds another (tools plan 4.3, tools/README-tools.md).

    py -I tools\fastrel\tests\test_isolation.py             check; exit 1 on a failure
    py -I tools\fastrel\tests\test_isolation.py --update    rewrite isolation_allow.json from the code as it is now
    py -I tools\fastrel\tests\test_isolation.py --report    also list every violation
    ... --fastrel <other checkout>\tools\fastrel\fastrel.py     run the same checks against another checkout's planner

G0  every path under mod/ has an owner in tools/fastrel/owners.json (a module, a tool mod/tools/<name>/, or infra).
G1  for every file a module A owns, fastrel's real planner (fastrel.plan(files=[f])) must not plan a FULL rebuild and must not
    affect any module but A.
G3  an infra file (mod/shared, mod/common) rebuilds exactly the modules whose include closure contains it, never all of them.
G4  a file A owns does not #include a file another module B owns (infra and the tools' ABI headers are fine). Infra (mod/shared,
    mod/common, ...) is checked too: an infra header that includes a module's file (shared/diag_abi.h -> overlay/*, audit 2.1)
    hides that module's files in every reader's build, so it is listed the same way (value = the included file's owner).
Today's G1 / G4 violations are listed in tools/fastrel/isolation_allow.json. It is a ratchet: a new violation fails, and so
does a listed one that changed or went away (delete it, or run --update after a fix). Every tools batch shrinks it.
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
ALLOW = FR_DIR / "isolation_allow.json"


def load_fastrel(path=None):
    spec = importlib.util.spec_from_file_location("fastrel", Path(path) if path else FR_DIR / "fastrel.py")
    fr = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fr)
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
        self.pre += [(f"mod/tools/{m[len('tools/'):]}/", m) for m in mods if m.startswith("tools/")]
        self.pre.sort(key=lambda x: -len(x[0]))

    def of(self, f: str) -> str:
        fl = f.lower()
        for p, o in self.pre:
            if fl.startswith(p.lower()):
                return o
        return ""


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


def main(argv) -> int:
    update, report = "--update" in argv, "--report" in argv
    other = argv[argv.index("--fastrel") + 1] if "--fastrel" in argv else None  # compare another checkout's planner (read only)
    if other and update:
        print("--update with --fastrel is refused")
        return 2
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
    if update:
        ALLOW.write_text(json.dumps({
            "_comment": "Ratchet of today's rule-12 violations (tools/fastrel/tests/test_isolation.py). rebuild: an owned file "
                        "whose edit rebuilds other modules (value = what it rebuilds). include: an owned file that includes another "
                        "module's file (value = that owner). Only ever delete entries; regenerate with --update after a fix.",
            "rebuild": rb, "include": inc}, indent=1, sort_keys=True) + "\n", encoding="utf-8", newline="\n")
        print(f"isolation_allow.json written: {len(rb)} rebuild, {len(inc)} include entries")
    allow = json.loads(ALLOW.read_text(encoding="utf-8")) if ALLOW.is_file() else {}
    for kind, cur in (("rebuild", rb), ("include", inc)):
        old = allow.get(kind, {})
        for k in sorted(set(cur) | set(old)):
            if k not in old:
                errs.append(f"G{'1' if kind == 'rebuild' else '4'} NEW {k}: {cur[k]}")
            elif k not in cur:
                errs.append(f"G{'1' if kind == 'rebuild' else '4'} FIXED {k}: delete it from isolation_allow.json")
            elif cur[k] != old[k]:
                errs.append(f"G{'1' if kind == 'rebuild' else '4'} CHANGED {k}: now {cur[k]}, listed {old[k]}")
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
    if report:
        for k, v in sorted(rb.items()):
            print(f"  rebuild {k}: {v}")
        for k, v in sorted(inc.items()):
            print(f"  include {k} ({v})")
    for e in errs:
        print("FAIL " + e)
    print("test_isolation: " + ("OK" if not errs else f"{len(errs)} failures"))
    return 1 if errs else 0


def owners_modules(owners):
    return sorted({o for _, o in owners.pre if o != "infra"})


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
