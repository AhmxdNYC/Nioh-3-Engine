"""Checks that need two modules at once: one's numbers on the other's real rules, or a module's rules on another's shipped table.

No module's build runs them, because then a change to one module would rebuild the other (docs/handoff-228/USER-RULES.md, rule 12).
Each side is compiled from its own files only and the two are linked through mod/shared/tests/contract_seams.h, so nothing is a copy.
The suite "contracts:cross_module" runs this every time.   py -I mod/tests/contracts/run_contract_tests.py [name]
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

MOD = Path(__file__).resolve().parents[2]
CC = [sys.executable, "-m", "ziglang"]
RUSH = MOD / "bossrush"
# name: (the test: a name in Boss Rush's tests, or a path; the other module's side, a list of them or None, arguments, a line that shows the part that needs the other module ran)
CASES = {
    "rush_presets": ("boss_rush_test.cpp", None, [MOD / "bossrush/Nioh3BossRematch_bosses.tsv"], r"^preset .+ \([1-9]\d*\): \w+="),
    "rush_page": ("rush_page_test.cpp", None, [MOD / "bossrush/Nioh3BossRematch_bosses.tsv"], r"^rows seen: [1-9]\d\d"),
    "rl_boss_page": (MOD / "roguelike/tests/rl_boss_page_test.cpp", None, [MOD / "bossrush/Nioh3BossRematch_bosses.tsv"], r"^rows seen: [1-9]\d\d"),
    "rl_acts": (MOD / "roguelike/tests/rl_acts_test.cpp", None, [MOD / "bossrush/Nioh3BossRematch_bosses.tsv"], r"^with the catalogue$"),
    "boss_run_acts": (MOD / "common/tests/boss_run_acts_test.cpp", None, [MOD / "bossrush/Nioh3BossRematch_bosses.tsv"], r"^with the catalogue$"),
    "rush_phases": ("rush_phases_test.cpp", MOD / "tools/combat/tests/rush_step_seam.c", [], r"^phases tier 2: "),
    "rush_style": ("rush_style_test.cpp", MOD / "stylemeter/tests/grade_run_seam.c", [], r"^rush_style: "),
    "soul_damage": (MOD / "soulcores/tests/soul_damage_test.cpp", [MOD / "Nioh3Training/tests/hit_pct_seam.c", MOD / "tools/combat/tests/rush_hit_seam.c"], [],
                    r"^with Training and a Boss Rush$"),
    "run_rooms": (MOD / "roguelike/tests/rl_driver_test.cpp", MOD / "tools/combat/tests/run_room_seam.c", ["short"], r"^rl_driver: "),
    "boot_copies": (MOD / "Nioh3EngineFix/tests/boot_copies_test.cpp", MOD / "streaming/tests/boot_seam.cpp", [], r"^orders: 80$"),
}

# a test that has the whole mod in it is built as that mod's build.bat does it
FLAGS = {"soul_damage": "-target x86_64-windows-gnu -mcx16 -fms-extensions -DWITH_OTHERS".split(),
         "run_rooms": "-target x86_64-windows-gnu -mcx16 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -Wno-unused-function -lgdi32 -luser32 -DWITH_OTHERS".split(),
         "rush_page": "-target x86_64-windows-gnu -mcx16 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -Wno-unused-function -lgdi32 -luser32".split()}
FLAGS["rl_boss_page"] = FLAGS["rush_page"]


def run(cmd):
    r = subprocess.run([str(c) for c in cmd], cwd=RUSH, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return r.returncode, r.stdout + r.stderr


def one(name, tmp):
    """what went wrong ("" = fine), and the test's last line"""
    test, other, args, ran = CASES[name]
    exe, objs = tmp / f"{name}.exe", []
    for side in other if isinstance(other, list) else [other] if other else []:
        objs.append(tmp / f"{name}_{side.stem}.o")
        rc, out = run([*CC, "c++" if side.suffix == ".cpp" else "cc", "-O1", "-UNDEBUG", "-c", side, "-o", objs[-1]])
        if rc:
            return f"{side.relative_to(MOD)} did not build\n{out}", ""
    rc, out = run([*CC, "c++", "-std=c++17", "-O1", "-UNDEBUG", "-I", MOD, RUSH / "tests" / test, *objs, *FLAGS.get(name, []), "-o", exe])
    if rc:
        return f"{test} did not build\n{out}", ""
    rc, out = run([exe, *args])
    last = re.findall(r"^.*: \d+ checks, \d+ failed", out, re.M)
    if rc or not last or not last[-1].endswith(" 0 failed"):
        return f"{test} failed (exit {rc})\n{out[-3000:]}", ""
    if not re.search(ran, out, re.M):
        return f"{test}: the part that needs the other module did not run\n{out[-3000:]}", ""
    return "", last[-1]


def main(argv):
    names, bad = argv or list(CASES), 0
    if set(names) - set(CASES):
        print("names: " + ", ".join(CASES))
        return 2
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        for n in names:
            err, last = one(n, Path(tmp))
            print(f"FAIL {n}: {err}" if err else f"OK   {n}: {last}", flush=True)
            bad += bool(err)
    print("contract tests: " + (f"{bad} of {len(names)} FAILED" if bad else f"OK ({len(names)})"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
