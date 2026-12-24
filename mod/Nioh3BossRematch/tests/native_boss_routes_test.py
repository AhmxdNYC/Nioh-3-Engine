"""native_boss_routes_test.py - human 2026-12-23 NativeBossRoutes wiring + the per-boss native route catalogue.

python3 -I mod/Nioh3BossRematch/tests/native_boss_routes_test.py  (exit 0 = pass)
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
fails = []


def check(cond, what):
    if not cond:
        fails.append(what)


rem = (ROOT / "mod/boss_rematch/rematch.cpp").read_text(encoding="utf-8", errors="replace")
core = (ROOT / "mod/boss_rematch/rematch_core.h").read_text(encoding="utf-8", errors="replace")
ini = (ROOT / "mod/Nioh3BossRematch/Nioh3BossRematch.ini").read_text(encoding="latin-1")
arena = (ROOT / "mod/training/training_arena.h").read_text(encoding="utf-8", errors="replace")
fnow = (ROOT / "mod/training/training_fightnow.h").read_text(encoding="utf-8", errors="replace")
nf = (ROOT / "mod/training/native_field.h").read_text(encoding="utf-8", errors="replace")

# Boss Rematch: the field route asks Training for the native route BEFORE FightNowChr, and clears it when the trip is refused
m = re.search(r"if \(r\.reach == 1\) \{(.*?)\n    \}\n", rem, re.S)
check(m, "ExecField reach == 1 block found")
if m:
    b = m.group(1)
    check("Nioh3Training_SetNativeFieldNext" in b and b.index("nf(native ? 1 : 0)") < b.index("go(r.summonChr)"), "native flag set before FightNowChr")
    check("if (nf && !rc) nf(0);" in b, "native flag cleared on a refused trip")
    check('IniInt(L"Rematch", L"NativeBossRoutes", 0)' in b, "NativeBossRoutes read from the ini, default 0")
check("inline bool NativeFieldRoute(int iniValue, bool trainingHasExport) { return iniValue != 0 && trainingHasExport; }" in core, "rcore::NativeFieldRoute")
check(re.search(r"^NativeBossRoutes = 0\s*$", ini, re.M), "shipped ini: NativeBossRoutes = 0 (new feature off by default)")

# Training: noBoss 2 never deletes the game's own placement; FightNowPlace tries the native route first; the tick runs every frame
check("if ((g_ar.active && g_ar.noBoss != 2) || (g_tr.active && g_tr.arena)) duplicate = FallbackDedupe();" in arena, "no dedupe (delete) on the native field route")
check(arena.index("NativeFieldTick();") < arena.index("if (!g_ar.active) return;", arena.index("static void ArenaTick(void) {")), "NativeFieldTick before ArenaTick's early return")
check(re.search(r"static int FightNowPlace\(ArenaRow\* r\) \{\n    \{ const int nf = NativeFieldPlace\(r\); if \(nf\) return nf > 0; \}", fnow), "FightNowPlace: native route first")
check('#include "native_field.h"' in fnow, "native_field.h included in the FightNow body")
check("StartArenaEx(r->chr, r->p, r->b, r->p[3] + 180.0f, r->placement, 2)" in nf, "native route = StartArenaEx noBoss 2 (player only)")
check("ActorDelete" not in nf and "Wr" not in re.sub(r"Write|Wrapper", "", nf), "native_field.h deletes / writes nothing in the game")
check("!g_rf.sessionNext" in nf, "never consumed by a Boss Rush placement")

# the catalogue: every boss has a native route or a stated reason, and the generated file is current
r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/re/native_routes.py"), "--check"], capture_output=True, text=True)
print(r.stdout.strip())
check(r.returncode == 0, "notes/native-boss-routes.tsv current, every field row has a placement or a mission row")
tsv = (ROOT / "notes/native-boss-routes.tsv").read_text(encoding="utf-8").splitlines()[2:]
cols = [l.split("\t") for l in tsv if l]
check(all(c[4] in ("yes", "fallback", "via-mission", "no") and c[6] for c in cols), "every row has a native value and a note")
check(sum(c[4] == "yes" for c in cols) >= 150, "at least 150 rows native")
check(any(c[0] == "R4A21" and c[4] == "fallback" for c in cols), "R4A21 gauntlet stated as fallback")
check(all(c[4] == "no" for c in cols if c[3] == "summon"), "summon-only bosses stated as not native")

if fails:
    print("native_boss_routes_test: FAIL", *fails, sep="\n  ")
    sys.exit(1)
print(f"native_boss_routes_test: all checks passed ({len(cols)} catalogue rows)")
