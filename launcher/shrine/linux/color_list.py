"""The colours every colour row offers (Type=color of a mod's manifest.ini, and the controller display's pressed colour), for Mod Forge on Linux.
What is between the marks is written by tools/gen_colors.py from mod/common/color_calc.h. How to add a colour: mod/common/COLORS.md."""

from typing import Dict, List, Optional

OWN = "My own colour"
PARTS = ("Hue", "Saturation", "Brightness")

# <colors>
COLORS = [
    ("Red", "#FF0000"),
    ("Orange", "#FF6A00"),
    ("Gold", "#FFC619"),
    ("Green", "#26FF26"),
    ("Cyan", "#19ECFF"),
    ("Blue", "#1966FF"),
    ("Purple", "#A526FF"),
    ("Pink", "#FF4CB4"),
    ("White", "#FFFFFF"),
    ("My own colour", None),
    ("RGB", None),
]
PRESS = {"White": "#FFFFFF", "Red": "#FF3B3B", "Orange": "#FF9A2E", "Yellow": "#FFE74A", "Green": "#4CE86A", "Cyan": "#3FE0F0", "Blue": "#4C8CFF", "Purple": "#A960FF", "Pink": "#FF6EC7"}  # the controller display's own shades
SLIDERS = [  # help, at first, up to, step
    ("0 red, 60 yellow, 120 green, 180 cyan, 240 blue, 300 pink.", "200", "355", "5"),
    ("0 white, 100 the full colour.", "80", "100", "5"),
    ("100 = as bright as usual, 0 = black.", "100", "100", "5"),
]
# </colors>


def stem(key: str) -> str:
    """The sliders of a colour are saved as <this>Hue, <this>Saturation, <this>Brightness (ColorKeyStem in color_calc.h)."""
    return "" if key in ("Preset", "Color") else key


def rgb(hue: int, sat: int, bri: int) -> str:
    """ColorPack and ColorRgb of color_calc.h, as "#RRGGBB"."""
    h, s, v = hue % 360, min(100, max(0, sat)), min(100, max(0, bri))
    lo, f = 255 - (255 * s + 50) // 100, h % 60
    up, down = lo + ((255 - lo) * f + 30) // 60, lo + ((255 - lo) * (60 - f) + 30) // 60
    parts = [(255, up, lo), (down, 255, lo), (lo, 255, up), (lo, down, 255), (up, lo, 255), (255, lo, down)][h // 60]
    return "#" + "".join(f"{(c * v + 50) // 100:02X}" for c in parts)


def rows(r: Dict[str, str]) -> List[Dict[str, str]]:
    """A [Row] of a manifest: a colour becomes its list and the three sliders under it."""
    if r.get("type", "").lower() != "color":
        return [r]
    pick = dict(r, type="list", items=",".join([r.get("items") or "The mod's own", *(n for n, _ in COLORS)]))
    first = [r.get("hue") or SLIDERS[0][1], SLIDERS[1][1], SLIDERS[2][1]]
    return [pick] + [
        {"type": "slider", "label": PARTS[i], "section": r.get("section", ""), "key": stem(r.get("key", "")) + PARTS[i],
         "default": first[i], "min": "0", "max": SLIDERS[i][2], "step": SLIDERS[i][3], "help": SLIDERS[i][0]} for i in range(3)]


def link(items) -> None:
    """Ties the three sliders of every colour on a page to it."""
    by_key = {(i.ini_path, i.section.lower(), i.key.lower()): i for i in items}
    for pick in items:
        if pick.kind != "choice" or not any(OWN in c for c in pick.choices):
            continue
        parts = [by_key.get((pick.ini_path, pick.section.lower(), (stem(pick.key) + p).lower())) for p in PARTS]
        if all(parts):
            pick.color_parts = parts
            for p in parts:
                p.color_of = pick
    for every in items:
        if every.sets_all and every.color_parts:
            every.color_sets = [i for i in items if i is not every and i.color_parts and i.ini_path == every.ini_path]
            for one in every.color_sets:
                one.color_all = every


def _front(pick) -> int:
    """How many choices of its own a mod has before the shared colours."""
    return next(i for i, c in enumerate(pick.choices) if c[1] == OWN) - [n for n, _ in COLORS].index(OWN)


def together(item, value: str) -> list:
    """What else changes with a setting (Together in n3manifest.h), as (setting, value): the row for all colours of a mod goes into each of
    them, and one of them that is changed puts that row back to its first choice."""
    pick = item.color_of or item
    more = [(pick.color_all, pick.color_all.default)] if pick.color_all and pick.color_all.is_modified else []
    text = value if item is pick else pick.value
    if not pick.color_sets or not text.isdigit() or text == "0":
        return more
    now, front = int(text), _front(pick)
    for one in pick.color_sets:
        more.append((one, str(_front(one) + now - front if now >= front else 0)))
        if now == front + [n for n, _ in COLORS].index(OWN):
            more += [(o, value if p is item else p.value) for o, p in zip(one.color_parts, pick.color_parts)]
    return more


def swatch(pick) -> Optional[str]:
    """What a colour looks like now: "#RRGGBB", or None when it is the mod's own."""
    if not pick.color_parts:
        return None
    value = (pick.value or "").strip()
    raws = [raw.lower() for raw, _ in pick.choices]
    own = next(i for i, c in enumerate(pick.choices) if OWN in c)
    named = pick.choices[own][0] == OWN  # saved by name, not by number (the controller display)
    at = raws.index(value.lower()) if value.lower() in raws else -1
    if at < 0:
        text = value.lstrip("#")
        return "#" + text.upper() if named and len(text) == 6 and all(c in "0123456789abcdefABCDEF" for c in text) else None
    name = pick.choices[at][0 if named else 1]
    if named and name in PRESS:
        return PRESS[name]
    if name == OWN:
        nums = []
        for p in pick.color_parts:
            try:
                nums.append(int(float(p.value)))
            except ValueError:
                nums.append(int(float(p.default)))
        return rgb(*nums)
    front = own - [n for n, _ in COLORS].index(OWN)
    return dict(COLORS).get(name) if named or at >= front else None
