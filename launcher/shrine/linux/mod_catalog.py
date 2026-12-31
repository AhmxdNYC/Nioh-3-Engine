"""What Mod Forge knows about our modules (Windows twin: launcher/forge-core/ModCatalog.cs).

The mods' own manifest.ini files are the source: shrine_lib reads the installed ones and hands them to set_installed, and SHIPPED
is the same data put in at build time, for a mod that is not installed or whose manifest cannot be read (an old install,
a report from another PC). Adding a mod needs no edit here. NAMES is every other name Mod Forge needs ("names" in ../rules.json, ForgeNames in the
Windows twin): the code asks for them by what they are for, and launcher/shrine/tests/test_setting_names.py refuses a name in the code.
Data and look-ups only (stdlib): tools/triage uses it too.
"""
import json
import re
import sys
from pathlib import Path
from types import SimpleNamespace
from typing import Dict, Iterable, List, NamedTuple, Optional, Tuple


def _data_file(name: str) -> dict:
    """rules.json / catalog.json: inside the native build, beside linux/ in a package; the source tree has the catalog where the mods write it."""
    here = Path(__file__).resolve()
    beside = Path(getattr(sys, "_MEIPASS", here.parent.parent)) / name
    with open(beside if beside.is_file() else here.parents[3] / "mod" / "settings" / name, encoding="utf-8") as f:
        return json.load(f)


NAMES: dict = _data_file("rules.json")["names"]
# The modules Mod Forge does something with: .name = its [Mods] key, .stem = its file name, .shown = how a sentence calls it, .dir = its folder.
MAIN, MENU, REPORTS, TRIALS, OUTFITS, SHADERS, COMBOS, SECTIONS, SKILL_MOD = (
    SimpleNamespace(**NAMES[r]) for r in ("main", "menu", "reports", "trials", "outfits", "shaders", "combos", "sections", "skillMod"))


def declared(what: str) -> List[Tuple[str, dict]]:
    """[(file name of a mod, what it says)] for a block of the mods' settings catalog, e.g. "reportAreas"."""
    return [(stem, d[what]) for stem, d in _data_file("catalog.json").items() if isinstance(d, dict) and what in d]


class ModInfo(NamedTuple):
    name: str                 # [Mods] key
    dll: str
    dir: str                  # "Mods/X", "Performance/X" or "Mods/Tools/X"
    order: int = 10000        # the loader's order (10000 = none given)
    hidden: bool = False      # a tool or helper: no card
    display_name: str = ""
    description: str = ""
    category: str = ""
    report_area: str = ""
    ini_poll_ms: int = 0      # the mod re-reads its ini about this often (0 = at start only)
    profile_group: str = ""   # "gameplay", "performance" or ""
    default_on: bool = True   # False: off until the player turns it on, pack switches leave it off

    @property
    def stem(self) -> str:
        return self.dll.rsplit(".", 1)[0].lower()


def _shipped():
    """The same data for every mod we ship: shipped_mods.py, which release/gen_modules.py makes from the mods' manifests when Mod Forge is
    packed (--forge-py). It is in no commit; the source tree has the manifests themselves, so there they are read."""
    try:
        import shipped_mods
        return vars(shipped_mods)
    except ImportError:
        import importlib.util
        from pathlib import Path
        spec = importlib.util.spec_from_file_location("gen_modules", Path(__file__).resolve().parents[3] / "release" / "gen_modules.py")
        gen = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(gen)
        data: dict = {}
        exec(gen.forge_text("py", gen.ROOT), data)
        return data


_data = _shipped()
SHIPPED: Tuple[ModInfo, ...] = tuple(ModInfo(**m) for m in _data["SHIPPED"])
# launcher/forge-core/default_packs.ini: a pack's name -> what is in it (name of a mod, name/id of one of its features, name/* of all)
DEFAULT_PACKS: Dict[str, Tuple[str, ...]] = _data["DEFAULT_PACKS"]
# Earlier mods of ours that another one took the place of (ship.ini Replaces=): old -> new
REPLACED: Dict[str, str] = _data["REPLACED"]
DEFAULT_GROUPS: str = _data.get("DEFAULT_GROUPS", "")
DEFAULT_OLD_GROUPS: str = _data.get("DEFAULT_OLD_GROUPS", "")
DEFAULT_CODES: str = _data.get("DEFAULT_CODES", "")
DEFAULT_RESET_KEEPS: Tuple[Tuple[str, str], ...] = tuple(_data.get("DEFAULT_RESET_KEEPS", ()))


def default_pack_of(name: str) -> str:
    """The pack Mod Forge shows one of our mods, or one of its features (name/id), in while the player has made no other; "" = none."""
    names = [name.lower()] + ([name.lower().split("/")[0] + "/*"] if "/" in name else [])
    return next((p for n in names for p, items in DEFAULT_PACKS.items() if n in (i.lower() for i in items)), "")


def areas(mods: Iterable[ModInfo]) -> Dict[str, str]:
    """module name and file name, with and without "nioh3" (CamKi: camki, nioh3camkiprobe, camkiprobe) -> report area"""
    out: Dict[str, str] = {}
    for m in mods:
        for n in (m.name.lower(), m.stem, m.stem[5:] if m.stem.startswith("nioh3") else m.stem) if m.report_area else ():
            out.setdefault(n, m.report_area)
    for old, new in REPLACED.items():  # an earlier mod of ours: the area of the one that took its place
        for n in (old.lower(), "nioh3" + old.lower()):
            out.setdefault(n, out.get(new.lower(), "core"))
    return out


_all: Tuple[ModInfo, ...] = SHIPPED
_areas: Dict[str, str] = areas(SHIPPED)


def all_mods() -> Tuple[ModInfo, ...]:
    """Shipped modules with the installed manifests laid over them, in load order."""
    return _all


def set_installed(installed: Iterable[ModInfo]) -> None:
    global _all, _areas
    by_name: Dict[str, ModInfo] = {m.name.lower(): m for m in SHIPPED}
    by_name.update({m.name.lower(): m for m in installed if m.name})
    _all = tuple(sorted(by_name.values(), key=lambda m: (m.order, m.name.lower())))
    _areas = areas(_all)


def find(name: str) -> Optional[ModInfo]:
    return next((m for m in _all if m.name.lower() == (name or "").lower()), None)


def shipped_find(name: str) -> Optional[ModInfo]:
    return next((m for m in SHIPPED if m.name.lower() == (name or "").lower()), None)


def shipped_by_stem(stem: str) -> Optional[ModInfo]:
    return next((m for m in SHIPPED if m.stem == (stem or "").lower()), None)


def dir_of_stem(stem: str) -> Optional[str]:
    """The folder of a module of ours by its file name without extension ("Nioh3Training" -> "Mods/Training"), or None."""
    return next((m.dir for m in SHIPPED if m.stem == (stem or "").lower()), None)


def area_of(mod: str) -> Optional[str]:
    """Report area of a module by its name or file name (areas()), or None."""
    return _areas.get((mod or "").lower())


def switches_of(area: str) -> List[str]:
    """"Mods.StyleMeter": the on / off switches that matter for a report area."""
    return [f"Mods.{m.name}" for m in _all if not m.hidden and m.report_area == area and area != "core"]


def slug(kind: str, name: str) -> str:
    s = re.sub(r"[^a-z0-9]+", "-", (name or "").strip().lower()).strip("-")
    return f"{kind}:{s}" if s else ""


def own_pack(pack_id: str) -> dict:
    """What Mod Forge itself says about a pack of ours (help), by its id; {} = not one of them."""
    return next((p for p in NAMES["packs"] if p["id"] == pack_id), {})


def pack_id(name: str) -> str:
    return next((p["id"] for p in NAMES["packs"] if p["name"].lower() == (name or "").strip().lower()), "") or slug("pack", name)


class ModGroups:
    """The headings our mods stand under by the names they have now, as the installed manifests say it: OldGroups= in [Mod] (ModCatalog.cs ModGroups;
    the order in Groups= is not needed here, this window shows no headings inside a pack). `says`: one {"groups": [values], "oldgroups": [values]}
    per manifest, the tools first. While no installed mod has the whole list ('*' in it), the copy in rules.json says it."""

    def __init__(self, says: Iterable[dict] = ()):
        says = list(says)
        whole = any(h.split("|")[0].strip() == "*" for m in says for v in m["groups"] for h in v.split(","))
        self.old: List[Tuple[str, str]] = []
        for v in [v for m in says for v in m["oldgroups"]] + ([] if whole else [DEFAULT_OLD_GROUPS]):
            for pair in v.split(","):
                a, _, b = (x.strip() for x in pair.partition(">"))
                if a and b:
                    self.old.append((a, b))

    def now(self, name: str) -> str:
        return next((b for a, b in self.old if a.lower() == name.lower()), name)

    def id_of(self, name: str) -> str:
        """What the lists call a heading, whatever its name is now: "subpack:..." by the first name it had."""
        if not (name or "").strip():
            return ""
        now, ids = self.now(name.strip()).lower(), NAMES["groups"]["ids"]
        return next((i for n, i in ids.items() if n.lower() == now), "") or next((i for n, i in ids.items() if self.now(n).lower() == now), "") \
            or slug("subpack", now) or "subpack"

    def under(self, pack: str, group: str) -> str:
        """The heading in a pack, by the name it has now; "" = none, also where the pack itself is called so."""
        now = self.now(group) if group else ""
        return "" if now.lower() == (pack or "").lower() else now
