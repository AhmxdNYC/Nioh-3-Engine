"""Camera Customization: its card; its settings are on its own pages.
python3 -I mod/Nioh3CamKiProbe/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.check(m.name == "CamKi" and m.display == "Camera Customization", "the names")
m.check(m.mod.get("category") == "QoL & Visuals", "the category")
m.check(not m.rows, "no rows: the settings are on its own pages")
m.done()
