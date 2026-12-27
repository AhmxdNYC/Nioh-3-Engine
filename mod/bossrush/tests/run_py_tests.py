"""BossRematch offline Python tests (no game, no private data): fastrel suite BossRematch:run_py_tests. Run from the repo root:
    py -I mod/bossrush/tests/run_py_tests.py
Each test is a standalone script (exit 0 = pass). Every *.py in this folder must be in TESTS or in NOT_HERE: a new test that is
added to neither fails this runner, so no test file goes unrun again (fix/dead-tests)."""
from pathlib import Path
import os
import subprocess
import sys

TESTS = [
    "arena_train_rows_offline.py",
    "favorites_offline.py",
    "form_core_equipment_offline.py",
    "hook_patchable_offline.py",
    "bosses_without_mission_offline.py",
    "page_defaults_offline.py",
    "pst_label_offline.py",
    "run_rematch_harness.py",
    "run_transition_cover_tests.py",
    "scroll_pick_offline.py",
    "selftest_scroll_offline.py",
    "sub_pages_offline.py",
    "test_fight_result.py",
    "test_native_attempt.py",
    "test_native_gate_retry.py",
    "test_pump_lifecycle.py",
    "test_request_read_gates.py",
    "test_retired_gate_again.py",
    "test_save_hook.py",
    "test_fight_events.py",
    "test_selftest_hold.py",
    "test_spawn_restore.py",
    "test_verify_identity.py",
    "test_white_dot.py",
    "unbeaten_menu_test.py",
]
NOT_HERE = {
    "rematch_src.py": "not a test: the tests' way to the engine's source",
    "manifest_test.py": "build.bat",
    "amrita_keep_dumps.py": "build.bat",
    "boss_realm_offline.py": "own suite BossRematch:boss_realm_offline",
    "all_rows_test.py": "own suite bossrush:all_rows",
    "run_one_code_ready.py": "own suite BossRematch:run_code_ready",
    "run_code_ready.py": "own suite BossRush:run_code_ready",
    "test_older_build_sites.py": "own suite anybuild:BossRematch:test_older_build_sites",
}

here = Path(__file__).resolve().parent
root = here.parents[2]
env = dict(os.environ)
setup = str(root / "tools" / "msvc" / "setup_x64.bat")
env.setdefault("MSVC_SETUP", setup)
env.setdefault("N3_MSVC_SETUP", setup)
bad = []
stray = sorted(p.name for p in here.glob("*.py") if p.name not in TESTS and p.name not in NOT_HERE and p.name != Path(__file__).name)
for name in stray:
    print("FAIL " + name + " | not listed in run_py_tests.py (add it to TESTS, or to NOT_HERE with its runner)")
    bad.append(name)
for name in TESTS:
    t = here / name
    if not t.is_file():
        print("FAIL " + name + " | missing")
        bad.append(name)
        continue
    try:
        r = subprocess.run([sys.executable, "-I", str(t)], cwd=root, env=env, capture_output=True, text=True, errors="replace", timeout=300)
        rc, out = r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        rc, out = "timeout", ""
    last = ([l for l in out.strip().splitlines() if l.strip()] or [""])[-1]
    print(("PASS " if rc == 0 else "FAIL ") + name + " | " + last[:160], flush=True)
    if rc != 0:
        bad.append(name)
        print(out[-3000:])
print(f"BossRematch py tests: {len(TESTS) - len([b for b in bad if b in TESTS])}/{len(TESTS)} PASS" + (f"; FAILED: {', '.join(bad)}" if bad else ""))
sys.exit(1 if bad else 0)
