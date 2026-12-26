"""Arts Proficiency: a mod of its own with its own ini.
python3 -I mod/artsproficiency/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("ArtsProficiency")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.check(all(r.get("section") == "ArtsProficiency" for r in m.rows), "only the panel: the colours are Combat Colors'")
m.done()
