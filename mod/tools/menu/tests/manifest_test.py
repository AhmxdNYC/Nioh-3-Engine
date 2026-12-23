"""The menu: a tool with switches that are in its own ini, and what the player loses without it.
python3 -I mod/tools/menu/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("Menu")
f = m.one(m.features, "id", "GameMenuRepeat")
m.check(f.get("category") == "QoL & Visuals", "GameMenuRepeat: category")
m.check(m.on(f, "default"), "GameMenuRepeat: default on")
m.check(m.on(f, "live"), "GameMenuRepeat: live on")
f = m.one(m.features, "id", "ControllerDisplay")
m.check(f.get("category") == "HUD & Meters", "ControllerDisplay: category")
m.check(not m.on(f, "default"), "ControllerDisplay: default off")
m.check(m.tool and m.mod.get("tell"), "says what the player loses when it cannot start")
when = [w.strip() for w in m.mod.get("tellwhen", "").split(",") if w.strip()]
m.check(when, "TellWhen= names its switches")
shipped, section = set(), ""
for line in (m.path.parent / "Nioh3Menu.ini").read_text(encoding="utf-8-sig").splitlines():
    if line.startswith("[") and "]" in line:
        section = line[1:line.index("]")]
    elif "=" in line and line[:1].isalnum():
        shipped.add(section + "." + line.split("=", 1)[0].strip())
for w in when:
    m.check(w in shipped, f"TellWhen={w} is a setting of Nioh3Menu.ini")
m.done()
