"""Its three switches: each card writes its own ini, nothing in Engine Fix's.
python3 -I mod/skiploadprompt/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("SkipLoadPrompt")
f = m.one(m.features, "id", "AutoContinueLoad")
m.check(f.get("section") == "General", "AutoContinueLoad: section")
m.check(f.get("key") == "AutoContinueLoad", "AutoContinueLoad: key")
m.check(not m.on(f, "default"), "AutoContinueLoad: default off")
m.check(m.on(f, "live"), "AutoContinueLoad: live on")
for key in ("SkipStartLogos", "ShortDeath"):  # read once, at the start of the game
    f = m.one(m.features, "id", key)
    m.check(f.get("section") == "General", key + ": section")
    m.check(f.get("key") == key, key + ": key")
    m.check(not m.on(f, "default"), key + ": default off")
    m.check(not m.on(f, "live"), key + ": not live")
m.done()
