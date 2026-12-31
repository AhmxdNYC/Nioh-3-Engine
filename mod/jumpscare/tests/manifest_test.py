"""Jumpscare: the Mods page is the only on/off switch, the test key is off.
python3 -I mod/jumpscare/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("Jumpscare")
m.check(m.mod.get("category") == "Combat & Gameplay", "the category")
m.check(m.rows and m.rows[0].get("key") == "ChancePct", "the first row is the chance")
m.check(m.one(m.hotkeys, "key", "DebugKey").get("default") == "0", "the test key is off")
m.check(all(r.get("key") != "Enabled" for r in m.rows), "no on/off row: the Mods page is the only switch")
m.done()
