"""Training offline Python tests (no game, no private data): fastrel suite Training:run_py_tests. Run from the repo root:
    py -I mod/Nioh3Training/tests/run_py_tests.py
Each test is a standalone script (exit 0 = pass). Every *.py in this folder must be in TESTS or in NOT_HERE: a new test that is
added to neither fails this runner, so no test file goes unrun again (fix/dead-tests)."""
from pathlib import Path
import os
import subprocess
import sys

TESTS = [
    "arena_old_tool_test.py",
    "arena_safety_runtime_test.py",
    "arena_safety_test.py",
    "boss_match_timer_test.py",
    "dead_despawn_defer_test.py",
    "despawn_ends_session_test.py",
    "entry_cover_test.py",
    "fallback_kill_identity_test.py",
    "fallback_sequence_test.py",
    "field_camera_test.py",
    "fight_resolved_test.py",
    "kill_ends_session_test.py",
    "live_delete_test.py",
    "lost_boss_wiring_test.py",
    "menu_pause_presence_test.py",
    "native_entry_box_data_test.py",
    "native_entry_identity_test.py",
    "native_entry_return_test.py",
    "native_entry_sequence_test.py",
    "native_entry_test.py",
    "native_entry_wave_test.py",
    "native_phase_test.py",
    "native_proceed_test.py",
    "native_roster_sequence_test.py",
    "native_slots_runtime_test.py",
    "post_trace_default_test.py",
    "practice_bystander_test.py",
    "practice_idle_test.py",
    "practice_keys_test.py",
    "summon_save_order_test.py",
    "training_off_test.py",
    "training_pick_route_test.py",
]
NOT_HERE = {
    "manifest_test.py": "build.bat",
    "run_code_ready.py": "own suite Training:run_code_ready",
    "run_owned_registry_tests.py": "own suite Training:run_owned_registry_tests",
    "exports_test.py": "build.bat",
    "chain_repeat_wiring_test.py": "build.bat",
    "test_anybuild_patterns.py": "build.bat + own suite",
    "training_source.py": "library: the tests here import it",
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
print(f"Training py tests: {len(TESTS) - len([b for b in bad if b in TESTS])}/{len(TESTS)} PASS" + (f"; FAILED: {', '.join(bad)}" if bad else ""))
sys.exit(1 if bad else 0)
