"""DPS Meter: its tab and rows.
python3 -I mod/dpsmeter/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("DpsMeter")
m.check(m.tab == "DPS Meter", "the tab")
m.check(m.display == "DPS Meter", "the shown name")
m.check(m.rows and m.rows[0].get("key") == "TimerSec" and m.rows[0].get("max") == "120", "the first row is the timer, up to 120 s")
m.check(all(r.get("section") == "DpsMeter" for r in m.rows), "every row is in [DpsMeter]")
m.check(all(r.get("key") != "On" for r in m.rows), "no on/off row: the Mods page is the only switch")
m.done()
