"""Carnage Select: a mod of its own, its settings are on its own tab.
python3 -I mod/carnage/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("Carnage")
m.check(m.tab == "Carnage Select", "the tab")
m.check(not m.mod.get("requires"), "needs no other mod")
m.check(not m.rows, "no rows: the settings are on its own tab")
m.check(m.mod.get("category") == "Combat & Gameplay", "the category")
m.done()
