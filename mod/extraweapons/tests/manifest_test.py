"""Extra Weapons: a mod of its own with its own ini.
python3 -I mod/extraweapons/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("ExtraWeapons")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.done()
