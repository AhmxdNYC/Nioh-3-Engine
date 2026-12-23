"""Tokoyami Watch: a hidden tool.
python3 -I mod/tokoyamiwatch/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("TokoyamiWatch")
m.check(m.tool and m.internal and not m.rows, "a hidden tool: always on, no rows")
m.done()
