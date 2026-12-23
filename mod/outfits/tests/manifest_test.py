"""Outfits: a mod of its own, its settings are on its own tabs.
python3 -I mod/outfits/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.check(m.name == "Outfits" and m.mod.get("dll") == "Nioh3Outfits.dll", "Name and Dll")
m.check(m.tab == "Outfits", "the tab")
m.check(not m.tool, "a mod with a card, no tool")
m.check(not m.mod.get("requires"), "needs no other mod")
m.check(not m.rows, "no rows: the settings are on its own tab")
m.check(m.mod.get("category") == "QoL & Visuals", "the category")
m.done()
