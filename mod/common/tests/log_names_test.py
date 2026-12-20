"""log_names_test.py - every DLL built on mod/common/mod_base.h writes its own log (2.0.28).

mod_base.h's Log() appends to <g_dir>\\N3_LOG_NAME.log (default Nioh3Training). Most side mods set g_dir to the game folder, so
without their own N3_LOG_NAME they all appended to one shared Nioh3Training.log from several writer threads. Checks:
  1. every mod_base.h includer except Training defines N3_LOG_NAME before the include;
  2. one name per shipped DLL (soulcores.cpp + crouchcancel.c share Nioh3SoulCores);
  3. no two DLLs share a name, and none uses Nioh3Training.
Run: py -I mod/common/tests/log_names_test.py (fastrel suite common:log_names_test).
"""
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[2]
INC = re.compile(r'^\s*#\s*include\s+"(?:\.\./)+common/mod_base\.h"', re.M)
NAME = re.compile(r'^\s*#\s*define\s+N3_LOG_NAME\s+"([^"]+)"', re.M)

# the DLL each includer is linked into (a new includer must be added here, with its DLL)
DLL = {
    "Nioh3Training/src/training.c": "Nioh3Training",
    "artsproficiency/artsproficiency.c": "Nioh3ArtsProficiency",
    "bossinsert/bossinsert.c": "Nioh3BossInsert",
    "dpsmeter/dpsmeter.c": "Nioh3DpsMeter",
    "enemyai/enemyai.c": "Nioh3EnemyAI",
    "extraweapons/extraweapons.c": "Nioh3ExtraWeapons",
    "framemeter/framemeter.c": "Nioh3FrameMeter",
    "jumpscare/jumpscare.c": "Nioh3Jumpscare",
    "bossrush/bossrush.cpp": "Nioh3BossRush",
    "carnage/carnage.cpp": "Nioh3Carnage",
    "playerlog/playerlog.c": "Nioh3PlayerLog",
    "soulcores/crouchcancel.c": "Nioh3SoulCores",
    "soulcores/soulcores.cpp": "Nioh3SoulCores",
    "stylemeter/stylemeter.c": "Nioh3StyleMeter",
    "tokoyamiwatch/tokoyamiwatch.c": "Nioh3TokoyamiWatch",
    "tools/bosses/bosses.c": "Nioh3Bosses",
    "tools/combat/combat.c": "Nioh3Combat",
    "tools/trips/trips.c": "Nioh3Trips",
    "tools/frames/frames.c": "Nioh3Frames",
    "weather/weather.c": "Nioh3Weather",
}

bad = []
def check(ok, msg):
    if not ok:
        bad.append(msg)

found = sorted(p.relative_to(MOD).as_posix() for p in MOD.rglob("*.c*")
               if p.suffix in (".c", ".cpp") and "tests" not in p.parts and INC.search(p.read_text(encoding="utf-8", errors="replace")))
check(sorted(DLL) == found, "mod_base.h includers changed: %s (add each to DLL with its log name)" % sorted(set(found) ^ set(DLL)))

for rel, dll in DLL.items():
    p = MOD / rel
    if not p.exists():
        continue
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

for line in bad:
    print("FAIL", line)
print("log_names_test: %d includers, %d failed" % (len(DLL), len(bad)))
sys.exit(1 if bad else 0)
