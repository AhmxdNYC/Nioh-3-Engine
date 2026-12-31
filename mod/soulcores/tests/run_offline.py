"""Every Soul Cores offline test that cuts production code out of mod/soulcores (forms.cpp + forms_*.inc) and builds it with stubs
(MSVC cl / zig; never the game). fastrel suite SoulCores:run_offline. Run from the repo root (the tests call tools\\msvc\\setup_x64.bat).
Nothing is quarantined: every test here must pass (2.0.28)."""
from pathlib import Path
import os
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parent.parent.parent
tests = sorted(p for p in here.glob("*.py") if (p.name.endswith("_offline.py") or p.name == "item29_hooks.py") and p.name != Path(__file__).name)
env = dict(os.environ)
env.setdefault("MSVC_SETUP", str(root / "tools" / "msvc" / "setup_x64.bat"))  # press_queue / queued_snapshot / form_block_pad read it
bad = []
for t in tests:
    r = subprocess.run([sys.executable, "-I", str(t)], cwd=root, env=env, capture_output=True, text=True, errors="replace", timeout=900)
    last = ([l for l in (r.stdout + r.stderr).strip().splitlines() if l.strip()] or [""])[-1]
    print(("PASS " if r.returncode == 0 else "FAIL ") + t.name + " | " + last[:160], flush=True)
    if r.returncode:
        bad.append(t.name)
        print((r.stdout + r.stderr)[-3000:])
print(f"soulcores offline: {len(tests) - len(bad)}/{len(tests)} PASS" + (f"; FAILED: {', '.join(bad)}" if bad else ""))
sys.exit(1 if bad else 0)
