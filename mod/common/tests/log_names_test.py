"""log_names_test.py - every DLL built on mod/common/mod_base.h writes its own log (2.0.28).

mod_base.h's Log() appends to <g_dir>\\N3_LOG_NAME.log (default Nioh3Training). Most side mods set g_dir to the game folder, so
without their own N3_LOG_NAME they all appended to one shared Nioh3Training.log from several writer threads. Checks:
  1. every mod_base.h includer except Training defines N3_LOG_NAME before the include;
  2. one name per shipped DLL (soulcores.cpp + crouchcancel.c share Nioh3SoulCores);
  3. no two DLLs share a name, and none uses Nioh3Training;
  4. the manifest says where the log is (Log= / LogIn=): Core's "modules" table gives that path to the player report.
Run: py -I mod/common/tests/log_names_test.py (fastrel suite common:log_names_test).
"""
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[2]
INC = re.compile(r'^\s*#\s*include\s+"(?:\.\./)+common/mod_base\.h"', re.M)
NAME = re.compile(r'^\s*#\s*define\s+N3_LOG_NAME\s+"([^"]+)"', re.M)

bad = []
def check(ok, msg):
    if not ok:
        bad.append(msg)

found = sorted(p.relative_to(MOD).as_posix() for p in MOD.rglob("*.c*")
               if p.suffix in (".c", ".cpp") and "tests" not in p.parts and INC.search(p.read_text(encoding="utf-8", errors="replace")))
# the DLL each includer is linked into: Dll= of the manifest.ini in its module's folder (Training's is one folder up, beside src)
def dll_of(rel):
    for d in (MOD / rel).parents:
        if d == MOD:
            return None
        if (d / "manifest.ini").is_file():
            m = re.search(r"^Dll=(\w+)\.dll\s*$", (d / "manifest.ini").read_text(encoding="utf-8-sig"), re.M | re.I)
            return m[1] if m else None
DLL = {rel: dll_of(rel) for rel in found}
check(len(found) >= 20, "only %d mod_base.h includers found" % len(found))
for rel in found:
    check(DLL[rel] is not None, rel + ": no manifest.ini with Dll= in its module folder")

for rel, dll in DLL.items():
    p = MOD / rel
    s = p.read_text(encoding="utf-8", errors="replace")
    inc = INC.search(s)
    names = [(m.start(), m.group(1)) for m in NAME.finditer(s)]
    if dll == "Nioh3Training":
        check(not names, rel + ": Training keeps the default name")
        continue
    check(len(names) == 1 and names[0][0] < inc.start(), rel + ": one #define N3_LOG_NAME before the mod_base.h include")
    check(bool(names) and names[0][1] == dll, "%s: N3_LOG_NAME %r, want %r (its DLL)" % (rel, names[0][1] if names else None, dll))

# no meter DLL hosts another (tools batch B: the meter host election is gone, each meter uses the Frames / Combat tools)
for d in ("stylemeter", "dpsmeter", "framemeter"):
    b = (MOD / d / "build.bat").read_text(encoding="utf-8", errors="replace")
    check("meterhost" not in b and "-DN3_MH_" not in b, "%s/build.bat: no meter host linked in" % d)

# where the code puts the log against what the manifest says (n3manifest.h: default = the DLL's name, in the mod's folder)
def mod_block(path):
    keys = {}
    for ln in path.read_text(encoding="utf-8-sig").split("[Row]")[0].split("[Feature]")[0].split("[Hotkey]")[0].splitlines():
        k, eq, v = ln.strip().partition("=")
        if eq and not ln.lstrip().startswith((";", "#")):
            keys[k.strip().lower()] = v.strip()
    return keys

for man in [*MOD.glob("*/manifest.ini"), *MOD.glob("tools/*/manifest.ini")]:
    keys, rel = mod_block(man), man.relative_to(MOD).as_posix()
    srcs = [r for r, dll in DLL.items() if keys.get("dll") == dll + ".dll"]
    for r in srcs:
        s = (MOD / r).read_text(encoding="utf-8", errors="replace")
        root = "N3P_EngineExeA(g_dir" in s
        if r == "soulcores/crouchcancel.c" or "g_dir, sizeof g_dir" not in s:
            continue  # same DLL as soulcores.cpp; a module that gets g_dir elsewhere keeps the default
        check((keys.get("login", "mod").lower() == "root") == root, "%s: LogIn=%s, but %s writes its log in the %s folder" % (rel, keys.get("login", "mod"), r, "engine" if root else "mod's own"))
    if srcs:
        check(keys.get("log", "").lower() != "none", rel + ": Log=none, but it writes a log")
    else:
        src = "".join(p.read_text(encoding="utf-8", errors="replace") for p in man.parent.rglob("*") if p.suffix in (".c", ".cpp", ".h") and "tests" not in p.parts)
        if keys.get("log", "").lower() == "none":
            check(keys["dll"][:-4] + ".log" not in src, rel + ": Log=none, but its code names " + keys["dll"][:-4] + ".log")

for line in bad:
    print("FAIL", line)
print("log_names_test: %d includers, %d failed" % (len(DLL), len(bad)))
sys.exit(1 if bad else 0)
