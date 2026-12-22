"""Lines both Linux UIs show about a mod or a settings page. No UI code here.
module_off_note = SettingsView.cs ModuleOffNote; mod_notes = parts of ModsView.cs ModDetails and ModsList.cs ProblemsOf."""
from __future__ import annotations

import os
from typing import Dict, List, Optional

import mod_catalog
import rdb_skins
import shrine_lib as lib


def _category_module_key(cat) -> Optional[str]:
    """The module a settings page belongs to: a manifest's rows, or rows that are all in one module's own ini."""
    if cat.id.startswith("Manifest:"):
        return cat.id[len("Manifest:"):].split(":")[0]
    stem = os.path.splitext(os.path.basename(cat.ini_path or ""))[0].lower()
    m = next((m for m in mod_catalog.SHIPPED if m.stem and m.stem == stem), None)
    if m is None or any(it.ini_path.lower() != cat.ini_path.lower() for it in cat.items):
        return None
    return m.name


def module_off_note(cat, mods: List[lib.Mod]) -> str:
    """"" when the page's module is on and has what it needs, else why its settings do nothing in game."""
    key = (_category_module_key(cat) or "").lower()
    m = next((m for m in mods if key and m.is_module and m.module_key.lower() == key), None)
    if m is None:
        return ""
    if not m.enabled:
        return (f"{m.shown_name} is off, so these settings do nothing in game. They are saved and apply once you turn "
                f"{m.shown_name} on (Mods tab) and restart the game.")
    for mod, need_key, need in lib.unmet_requires(mods):
        if mod is m:
            name = need.shown_name if need else (lib.module_display_name(need_key) or need_key)
            return (f"{m.shown_name} needs {name}, which is {'off' if need else 'not installed'}, so these settings do nothing "
                    f"in game. Turn {name} on (Mods tab) and restart the game.")
    return ""


def skin_overlaps(root: str, mods: List[lib.Mod]) -> Dict[str, list]:
    """Outfits that are on and change the same game files, by mod name in lower case."""
    if sum(1 for m in mods if m.is_skin and m.enabled) < 2:
        return {}
    return rdb_skins.detect_overlaps(rdb_skins.read_all(root))


def mod_notes(mod: lib.Mod, mods: List[lib.Mod], overlaps: Dict[str, list]) -> Dict[str, object]:
    """{"about": what the mod is, "warnings": [why it may not work as expected]}."""
    warnings: List[str] = []
    if mod.is_feature and mod.enabled and not mod.parent_enabled:
        host = lib.module_display_name(mod.parent_module_key) or mod.parent_module_key
        warnings.append(f"Needs {host} on")
    if not mod.conflict:
        for m, need_key, need in lib.unmet_requires(mods):
            if m is mod:
                name = need.shown_name if need else (lib.module_display_name(need_key) or need_key)
                warnings.append(f"Needs {name}, which is {'off' if need else 'not installed'}")
    for other, shared, wins in overlaps.get(mod.name.lower(), []):
        warnings.append(f"Shares {shared} file(s) with {other}. {'This outfit' if wins else other} was turned on later, so its "
                        "parts are used. Turn one off if the mix looks wrong.")
    return {"about": mod.skin_meta if mod.is_skin else mod.description, "warnings": warnings}


def turn_off_question(mods: List[lib.Mod], what: str, library: lib.Library) -> str:
    """Report #304: turning off a mod others need asks first and names them (they go off with it). "" = nothing to ask."""
    leaving = [m for m in mods if m.is_module and m.enabled]
    deps = library.dependents_turned_off_by(leaving) if leaving else []
    if not deps:
        return ""
    names = ", ".join(d.shown_name for d in deps)
    one = len(deps) == 1
    return (f"{names} {'needs' if one else 'need'} {what} to work.\n\n"
            f"Turning {what} off also turns off {names}.\n\nTurn {'it' if one else 'them'} off too?")
