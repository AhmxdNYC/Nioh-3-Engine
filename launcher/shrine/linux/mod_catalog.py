"""What Mod Forge knows about our modules (Windows twin: launcher/forge-core/ModCatalog.cs).

The mods' own manifest.ini files are the source: shrine_lib reads the installed ones and hands them to set_installed, and SHIPPED
is the same data put in at build time, for a mod that is not installed or whose manifest cannot be read (an old install,
a report from another PC). Adding a mod needs no edit here. Data and look-ups only (stdlib, no I/O): tools/triage uses it too.
"""
from typing import Dict, Iterable, List, NamedTuple, Optional, Tuple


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


def dir_of_stem(stem: str) -> Optional[str]:
    """The folder of a module of ours by its file name without extension ("Nioh3Training" -> "Mods/Training"), or None."""
    return next((m.dir for m in SHIPPED if m.stem == (stem or "").lower()), None)


def area_of(mod: str) -> Optional[str]:
    """Report area of a module by its name or file name (areas()), or None."""
    return _areas.get((mod or "").lower())


def switches_of(area: str) -> List[str]:
    """"Mods.StyleMeter": the on / off switches that matter for a report area."""
    return [f"Mods.{m.name}" for m in _all if not m.hidden and m.report_area == area and area != "core"]
