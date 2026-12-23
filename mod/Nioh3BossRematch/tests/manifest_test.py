"""Boss Rematch: no rows, only its shortcuts.
python3 -I mod/Nioh3BossRematch/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.check(not m.rows, "no rows: its settings are on its own pages")
m.check(m.hotkeys, "its shortcuts are listed")
m.done()
