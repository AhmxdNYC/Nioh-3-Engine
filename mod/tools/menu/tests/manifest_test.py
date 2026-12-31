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
m.check(f.get("category") == "Overlays", "ControllerDisplay: category")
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
# Invariant: every non-tool mod's [Mod] Category= must agree with its top-level [Row] Type=page Category=,
# so toggling a Mods-tab section can never hide a different sidebar tab (e.g. Outfits/Saves under QoL).
mod_root = Path(__file__).resolve().parents[3]
for mp in sorted(mod_root.rglob("manifest.ini")):
    if "tests" in mp.parts or "build" in mp.parts:
        continue
    sec, is_tool, mod_name, mod_cat, row = "", False, "", "", {}
    page_cats = []
    def _flush():
        if row.get("type") == "page" and not row.get("in") and row.get("category"):
            page_cats.append(row["category"])
    for raw in mp.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        s = raw.strip()
        if not s or s.startswith(";"):
            continue
        if s.startswith("[") and s.endswith("]"):
            _flush(); row = {}; sec = s[1:-1].lower()
            continue
        if "=" not in s:
            continue
        k, v = (x.strip() for x in s.split("=", 1))
        kl = k.lower()
        if sec == "mod":
            if kl == "tool" and v == "1": is_tool = True
            elif kl == "name": mod_name = v
            elif kl == "category": mod_cat = v
        elif sec == "row":
            row[kl] = v
    _flush()
    if is_tool or not mod_cat or not page_cats:
        continue
    for pc in page_cats:
        m.check(pc.lower() == mod_cat.lower(), f"{mod_name}: [Mod] Category={mod_cat!r} disagrees with page Category={pc!r}")
m.done()
