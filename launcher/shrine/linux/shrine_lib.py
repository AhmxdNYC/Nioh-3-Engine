"""Shrine file rules for the Linux launcher.

Same behavior as launcher/forge-core/Library.cs (Windows WPF build). Constants come
from launcher/shrine/rules.json so both launchers share one set of rules.

The filename is the switch: Foo.asi is on, Foo.asi.shrine-off is off. Toggling is
one same-folder rename (atomic on ext4/btrfs/NTFS), so a crash never leaves two
copies. Imports always land parked (off). Nothing already present is replaced.
Names are compared case-insensitively because the game runs under Proton/Wine,
which treats Foo.asi and foo.asi as the same file.
"""
from __future__ import annotations

import datetime
import filecmp
import hashlib
import json
import os
import re
import shutil
import stat
import struct
import sys
import threading
import time
import uuid
import zipfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Tuple
import area_rules
import forge_layout
import mod_catalog
import outfit_origin
import outfit_overlay
import rdb_skins
import trial_files

def _resource_dir() -> Path:
    """Folder holding rules.json / catalog.json (Nioh3ModForge/ beside linux/)."""
    if getattr(sys, "frozen", False):  # self-contained native build (PyInstaller): linux/nioh3-mod-forge
        beside = Path(sys.executable).resolve().parent.parent
        if (beside / "rules.json").is_file():
            return beside
        return Path(getattr(sys, "_MEIPASS", beside))
    return Path(__file__).resolve().parent.parent


RESOURCE_DIR = _resource_dir()
RULES_PATH = RESOURCE_DIR / "rules.json"
# the mods' settings catalog: beside rules.json in a package, in the source tree where it is written
CATALOG_PATHS = (RESOURCE_DIR / "catalog.json", RESOURCE_DIR.parents[1] / "mod" / "settings" / "catalog.json")


def load_rules(path: Path = RULES_PATH) -> dict:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


RULES = load_rules()
SKILL = mod_catalog.SKILL_MOD  # somebody else's mod, which Mod Forge can install and check
GAME_EXE: str = RULES["game_exe"]
MOD_EXT: str = RULES["mod_ext"]
PARKED: str = RULES["parked_suffix"]
PLUGIN_PREFIX = "plugins/"  # TASK #197602: plugins/*.dll mods, listed as plugins/<file>.dll (Library.cs PluginPrefix)
ENGINE_ASI: str = RULES.get("engine_asi", "Nioh3Engine.asi")
ENGINE_INI: str = RULES.get("engine_ini", "Nioh3Engine.ini")
TOOLS_DIR = "Mods/Tools"  # modules that are always loaded; one with [Feature] switches is shown, as a group with those switches
MODULE_DIRS = tuple(RULES.get("module_dirs", ["Mods", "Performance", "UI"]))
MANIFEST_FILE: str = RULES.get("manifest_file", "manifest.ini")
LAYOUT_FILE: str = RULES.get("layout_file", "shrine-layout.json")
UNGROUPED: str = "Uncategorized"
TEMP_PREFIX: str = RULES["temp_prefix"]
MAX_BYTES: int = int(RULES["max_bytes"])
NAMES_FILE: str = RULES["names_file"]
RESERVED = re.compile(RULES["reserved_names"], re.IGNORECASE)
STEAM_APP_ID: str = RULES["steam_app_id"]
MODULE_KEY_RE = re.compile(r"^[A-Za-z0-9_-]{1,64}$")

BAD_CHARS = set('<>:"/\\|?*') | {chr(c) for c in range(32)}


class ShrineError(IOError):
    """A user-facing refusal. The message is shown as-is in the status line."""


CUSTOM_PACKS_FILE = ".shrine-packs.json"
# Earlier mods of ours that another one took the place of (ship.ini Replaces=): a leftover copy is never a card. By file name ("Nioh3" + name): somebody
# else's mod may be called "Cancel" too.
RETIRED_FILES = {"nioh3" + old.lower() for old in mod_catalog.REPLACED}
# Report #304: mods that need another mod loaded declare it with Requires= in manifest.ini (the one source of truth, also read
# by the loader and the in-game Mods page). Built-in modules without a manifest.ini are listed here (same list as
# mod/shared/n3requires.h and ModDeps.cs BuiltInRequires; mod/n3engine/tests/test_mod_requires.py keeps them equal).
BUILTIN_REQUIRES: Dict[str, List[str]] = {
    # Empty since 2.0.28: Enemy AI and Boss Insert work with Training off and ship their own manifest.ini.
}


# Mod combos: optional bonuses two mods give when both are on (not a need: that is Requires=). A mod declares one with
# Combo=Partner|text in its manifest.ini (mod/shared/n3manifest.h, the same parse as the loader and the in-game menu). Built-in
# modules without a manifest.ini: this list (same list as mod/shared/n3combo_calc.h Builtin() and ModDeps.cs BuiltInCombos;
# mod/n3engine/tests/test_mod_combos.py keeps them equal).
# Boss Rematch + Training: Boss Rematch's Training trip rows and Return-gate jumps to Training's tab, only while both are on.
BUILTIN_COMBOS: List[Tuple[str, str, str]] = [
    # 2.0.28: Boss Rematch ships a manifest.ini (Combo=Training there); no built-in combo left
]
MAX_COMBOS = 4
MAX_COMBO_TEXT = 64
COMBO_HIDDEN, COMBO_DIM, COMBO_LIT = 0, 1, 2


def parse_combo(mod: str, value: str) -> Optional[Tuple[str, str, str]]:
    """'BossRematch|style rank ...' -> (mod, partner, text); None = not a valid combo (the line is dropped)."""
    partner, sep, text = (value or "").partition("|")
    partner, text = partner.strip(), text.strip()
    if not sep or not re.match(r"^[A-Za-z0-9_]{1,32}$", partner) or not text or len(text) > MAX_COMBO_TEXT:
        return None
    if any(c < " " or c > "~" or c == "|" for c in text):  # plain ASCII: the in-game font draws nothing else
        return None
    if partner.lower() == (mod or "").lower():
        return None
    return (mod, partner, text)


def combos_for(key: str, has_manifest: bool, manifest_combos) -> List[Tuple[str, str, str]]:
    """A manifest.ini is the truth when there is one (even when it lists none); otherwise the built-in list."""
    if has_manifest:
        return [c for c in (manifest_combos or []) if c][:MAX_COMBOS]
    return [c for c in BUILTIN_COMBOS if c[0].lower() == (key or "").lower()]


def combo_state(other_installed: bool, other_on: bool) -> int:
    return COMBO_HIDDEN if not other_installed else COMBO_LIT if other_on else COMBO_DIM


def combo_text(other: str, text: str, state: int) -> str:
    if state == COMBO_HIDDEN:
        return ""
    return f"With {other}: {text}" + (f" (turn on {other})" if state == COMBO_DIM else "")


def combo_lines(mod, mods) -> List[dict]:
    """The combo lines one mod's row shows: every combo it declares and every combo that names it, each with the other mod.
    Lit when the other mod is installed and on, dim when installed but off, none when it is not installed (n3combo_calc.h)."""
    if mod is None or not mod.is_module:
        return []
    by_key = {}
    for m in mods:
        if m.is_module and not m.is_feature:
            by_key.setdefault(m.module_key.lower(), m)
    me = mod.module_key.lower()
    out = []
    for owner in by_key.values():
        for (cm, partner, text) in owner.combos:
            other = partner if cm.lower() == me else cm if partner.lower() == me else None
            if other is None:
                continue
            om = by_key.get(other.lower())
            state = combo_state(om is not None and not om.conflict, om is not None and om.enabled)
            if state == COMBO_HIDDEN:
                continue
            shown = om.shown_name if om is not None else other
            out.append({"other": other, "other_name": shown, "text": text, "state": state,
                        "lit": state == COMBO_LIT, "line": combo_text(shown, text, state)})
    return out


# The keys mod/shared/n3manifest.h knows (the loader / in-game menu parser), per block.
# Anything else is from a newer release: skipped and logged (MANIFEST_KEY_IGNORED), never a reason to hide the mod.
# The guard tools/fastrel/tests/test_manifest_keys.py fails when this, n3manifest.h and Library.cs differ.
MANIFEST_KNOWN_KEYS = {
    "mod": {"name", "version", "dll", "displayname", "description", "tab", "ini", "iniin", "internal", "category", "card", "pack", "subpack", "tool", "uses", "requires", "combo",
            "order", "livetoggle", "loadwhenoff", "loadfirst", "beforegame", "tell", "tellwhen", "overlay", "defaulton", "reportarea", "inipollms", "profilegroup",
            "log", "login", "reportfile", "reportloglines", "reportini", "settingsheading", "groups", "textgroups", "oldgroups", "oldtabs", "hudparts", "codes", "showsonly", "configgroups", "resetkeeps", "icon", "groupicons"},
    "feature": {"id", "displayname", "description", "category", "pack", "subpack", "section", "key", "default", "onvalue", "offvalue", "live", "ini", "iniin"},
    "row": {"type", "label", "section", "key", "default", "min", "max", "step", "items", "hue", "sets", "forcombo", "when", "help", "offwhile",
            "short", "note", "category", "order", "fold", "in", "always", "else", "session", "home"},
    "hotkey": {"kind", "label", "section", "key", "default", "pad", "when", "whenoff", "shift", "help"},
}
_LOGGED_IGNORED = set()  # (root, file + line) logged once per run


def parse_requires(value: str) -> List[str]:
    out: List[str] = []
    for raw in (value or "").split(","):
        k = raw.strip()
        if re.match(r"^[A-Za-z0-9_]{1,32}$", k) and k.lower() not in [x.lower() for x in out]:
            out.append(k)
        if len(out) >= 8:
            break
    return out


def requires_for(key: str, has_manifest: bool, manifest_requires: List[str]) -> List[str]:
    if has_manifest:
        lst = list(manifest_requires or [])
    else:
        lst = next((list(v) for k, v in BUILTIN_REQUIRES.items() if k.lower() == (key or "").lower()), [])
    return [r for r in lst if r.lower() != (key or "").lower()]


def _deps_table(mods) -> Dict[str, List[str]]:
    t: Dict[str, List[str]] = {}
    for m in mods:
        if m.is_module and m.requires and m.module_key.lower() not in t:
            t[m.module_key.lower()] = list(m.requires)
    return t


def deps_to_turn_on(table: Dict[str, List[str]], key: str, on: List[str]) -> List[str]:
    """Turning `key` on: what it needs (transitively) that is not on yet, nearest first."""
    onl = {x.lower() for x in on}
    out: List[str] = []
    todo, seen = [key], {key.lower()}
    i = 0
    while i < len(todo) and i < 64:
        for r in table.get(todo[i].lower(), []):
            if r.lower() in seen:
                continue
            seen.add(r.lower())
            todo.append(r)
            if r.lower() not in onl:
                out.append(r)
        i += 1
    return out


def deps_to_turn_off(table: Dict[str, List[str]], key: str, on: List[str]) -> List[str]:
    """Turning `key` off: the mods in `on` that need it, directly or through another mod in `on`."""
    out: List[str] = []
    todo = [key]
    i = 0
    while i < len(todo) and i < 64:
        for m in on:
            if m.lower() == key.lower() or m.lower() in [x.lower() for x in out]:
                continue
            if todo[i].lower() in [r.lower() for r in table.get(m.lower(), [])]:
                out.append(m)
                todo.append(m)
        i += 1
    return out


def unmet_requires(mods) -> List[Tuple["Mod", str, Optional["Mod"]]]:
    """Enabled modules whose Requires= target is off (need = that Mod) or not installed (need = None)."""
    modules = [m for m in mods if m.is_module]
    by_key = {}
    for m in modules:
        by_key.setdefault(m.module_key.lower(), m)
    on = {m.module_key.lower() for m in modules if m.enabled}
    out = []
    for m in modules:
        if not m.enabled:
            continue
        for r in m.requires:
            if r.lower() not in on:
                out.append((m, r, by_key.get(r.lower())))
    return out
def module_display_name(key: str) -> str:
    """Display name of a module folder (enginefix -> "Nioh 3 Engine Fix"), or ""."""
    m = mod_catalog.find(key)
    return m.display_name if m is not None else ""


def _humanize_module_path(name: str) -> str:
    if not name:
        return name
    low = name.lower()
    stem = None
    for prefix in ("mods/", "performance/", "ui/"):
        if low.startswith(prefix):
            stem = name[len(prefix):]
            break
    if not stem or "/" in stem:
        return name
    stem = re.sub(r"[_-]+", " ", stem)
    stem = re.sub(r"(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", " ", stem).strip()
    return stem or name


_pack_slug = mod_catalog.pack_id


@dataclass
class Mod:
    name: str                 # active filename, e.g. StyleMeter.asi, plugins/X.dll, or Mods/StyleMeter
    enabled: bool
    size: int
    conflict: bool = False
    files: List[str] = field(default_factory=list)  # every real filename behind this mod
    title: str = ""          # custom display name from shrine-names.json ("" = none)
    display_name: str = ""   # DisplayName from Layout-2 manifest.ini or built-in name ("" = none)
    description: str = ""    # short 1-line description for built-in modules
    module_key: str = ""     # [Mods] key in Nioh3Engine.ini for Layout-2 modules ("" = Layout-1/plugin)
    opt_in: bool = False     # DefaultOn=0 in its manifest: off until the player turns it on by itself
    pack_id: str = ""        # collapsible Mod Pack id ("" = standalone card)
    pack_name: str = ""      # collapsible Mod Pack display name
    sub_pack_id: str = ""    # nested sub-pack id inside a parent Mod Pack
    sub_pack_name: str = ""  # nested sub-pack display name
    is_skin: bool = False    # managed RDB / loose outfit mod (skins/<slug>)
    skin_meta: str = ""      # asset count & summary for outfit cards
    outfit_game: str = ""    # outfits: the heading they are under (outfit_origin.HEADINGS)
    why_off: str = ""        # why it cannot be turned on

    @property
    def can_switch(self) -> bool:
        return not self.conflict and not self.why_off
    is_feature: bool = False
    parent_module_key: str = ""
    parent_module_name: str = ""
    parent_title: str = ""  # as the player knows it: "Nioh 3 Engine Fix"
    parent_enabled: bool = True
    feature_ini_path: str = ""
    feature_section: str = ""
    feature_key: str = ""
    feature_on_value: str = "1"
    feature_off_value: str = "0"
    feature_default: bool = False
    feature_live: bool = False
    requires: List[str] = field(default_factory=list)  # report #304: module keys this module needs loaded
    combos: List[Tuple[str, str, str]] = field(default_factory=list)  # (mod, partner, text): Combo= or BUILTIN_COMBOS

    @property
    def is_module(self) -> bool:
        return bool(self.module_key)

    @property
    def shown_name(self) -> str:
        return self.title or self.display_name or _humanize_module_path(self.name)

    @property
    def clash_text(self) -> str:
        if not self.conflict:
            return ""
        if len(self.files) >= 2:
            return " and ".join(self.files)
        return (self.files[0] if self.files else self.name) + " is a link"


@dataclass
class Category:
    name: str
    mods: List[str] = field(default_factory=list)


def matches_query(mod: Mod, query: str) -> bool:
    """True when query is empty, or every whitespace word is found (case-insensitive)
    in the real filename/module id, manifest DisplayName, or custom nickname."""
    if not query or not query.strip():
        return True
    hay = f"{mod.name}|{mod.shown_name}|{mod.display_name}|{mod.title}".lower()
    return all(word in hay for word in query.lower().split())


def filter_mods(mods: List[Mod], query: str) -> List[Mod]:
    if not query or not query.strip():
        return list(mods)
    return [m for m in mods if matches_query(m, query)]


def filter_categories(categories: List[Category], by_name: Dict[str, Mod], query: str) -> List[Category]:
    """Filter category mod lists against query; while searching, hide categories with 0 matches."""
    searching = bool(query and query.strip())
    out: List[Category] = []
    for cat in categories:
        present = [n for n in cat.mods if n.lower() in by_name]
        if searching:
            present = [n for n in present if matches_query(by_name[n.lower()], query)]
            if not present:
                continue
        out.append(Category(name=cat.name, mods=present))
    return out


def is_valid_module_key(key: str) -> bool:
    return bool(key and MODULE_KEY_RE.match(key))


def has_module_prefix(name: str) -> bool:
    if not name:
        return False
    low = name.lower()
    return any(low.startswith(g.lower() + "/") for g in MODULE_DIRS)


def parse_module_name(name: str) -> Optional[str]:
    if not name:
        return None
    low = name.lower()
    for g in MODULE_DIRS:
        prefix = g.lower() + "/"
        if low.startswith(prefix):
            rest = name[len(prefix):]
            return rest if is_valid_module_key(rest) else None
    return None


def _group_dir(root: str, group: str) -> Optional[str]:
    d: Optional[str] = root
    for part in group.split("/"):
        d = _named(d, part) if d and os.path.isdir(d) else None
    return d


def _is_text_file_name(name: str) -> bool:
    return len(name) > 4 and ".." not in name and not any(c in name for c in '/\\:*?"<>|') and name.lower().endswith((".log", ".txt"))


def before_move(name: str) -> str:
    """Switches that were in Engine Fix before are in a module of their own now. What the player saved under the old name (a pack, a place
    in the list, a nickname) still counts. "" = not such a switch."""
    part = (name or "").split("/")
    return f"Feature/{mod_catalog.MAIN.name}/{part[2]}" if len(part) == 3 and part[0] == "Feature" and part[1].lower() != mod_catalog.MAIN.name.lower() else ""


def _is_retired(name: str, dll: str) -> bool:
    """An earlier mod of ours that another one took the place of: by name and file, somebody else's mod may be called the same."""
    return "nioh3" + name in RETIRED_FILES and os.path.splitext(os.path.basename(dll))[0].lower() == "nioh3" + name


def _manifests(root: str, groups):
    """Every installed module with a manifest: its folder ("Mods/X"), full path, manifest and DLL."""
    for group in groups:
        d = _group_dir(root, group)
        if not d or not os.path.isdir(d) or _is_link(d):
            continue
        for folder in sorted(os.listdir(d), key=str.lower):
            sub = os.path.join(d, folder)
            if folder.startswith(".") or not os.path.isdir(sub) or _is_link(sub):
                continue
            mf = Library._read_manifest_info(sub)
            dll = Library._find_module_dll(sub, folder, mf["dll"]) if mf["exists"] else None
            if dll:
                yield group + "/" + folder, sub, mf, dll


def shown_tools(root: str) -> List[Tuple[str, str, str]]:
    """The tools with switches of their own: name, folder, and what the player knows them as."""
    return [(mf["name"] or os.path.basename(sub), sub, mf["display"] or mf["name"] or os.path.basename(sub))
            for _, sub, mf, _ in _manifests(root, (TOOLS_DIR,)) if mf["features"] and not mf["internal"]]


def module_logs(root: str) -> List[Tuple[str, int]]:
    """The log files of the installed modules, as their manifests name them, and how many of the newest lines a report takes."""
    out = []
    for _, sub, mf, dll in _manifests(root, MODULE_DIRS + (TOOLS_DIR,)):
        lines = mf["report_log_lines"] or 25
        log = mf["log"] or os.path.splitext(os.path.basename(dll))[0] + ".log"
        if log.lower() != "none":
            p = _named(root, log) if mf["log_root"] else _named(sub, log)
            if p:
                out.append((p, lines))
        p = _named(root, mf["report_file"]) if mf["report_file"] else None
        if p:
            out.append((p, lines))
    return out


def _is_safe_dll_name(file: str) -> bool:
    return bool(
        file and len(file) <= 64 and file == os.path.basename(file)
        and ".." not in file and not any(c in BAD_CHARS for c in file)
        and _ends(file, ".dll") and len(file) > 4 and not RESERVED.match(file)
    )


def _clean_display_name(raw: str) -> str:
    if not raw or not raw.strip():
        return ""
    cleaned = "".join(c for c in raw if ord(c) >= 32)
    return " ".join(cleaned.split())[:80]


def _decode_ini_bytes(raw: bytes) -> tuple:
    if raw.startswith(b"\xff\xfe"):
        return raw[2:].decode("utf-16-le", errors="replace"), "utf-16-le-bom"
    if raw.startswith(b"\xfe\xff"):
        return raw[2:].decode("utf-16-be", errors="replace"), "utf-16-be-bom"
    if raw.startswith(b"\xef\xbb\xbf"):
        return raw[3:].decode("utf-8", errors="replace"), "utf-8-sig"
    return raw.decode("utf-8", errors="replace"), "utf-8"


def _encode_ini_text(text: str, enc: str) -> bytes:
    if enc == "utf-16-le-bom":
        return b"\xff\xfe" + text.encode("utf-16-le")
    if enc == "utf-16-be-bom":
        return b"\xfe\xff" + text.encode("utf-16-be")
    if enc == "utf-8-sig":
        return b"\xef\xbb\xbf" + text.encode("utf-8")
    return text.encode("utf-8")


def _parse_ini_enabled(raw_value: str) -> bool:
    s = (raw_value or "").lstrip()
    m = re.match(r"^[+-]?[0-9]+", s)
    if not m:
        return False
    try:
        return int(m.group(0)) != 0
    except ValueError:
        return True


def _replace_ini_line_value(line: str, new_value: str) -> str:
    eq = line.find("=")
    if eq < 0:
        return line
    prefix = line[: eq + 1]
    rest = line[eq + 1 :]
    lead = 0
    while lead < len(rest) and rest[lead] in (" ", "\t"):
        lead += 1
    comment = -1
    for i in range(lead, len(rest)):
        if rest[i] in (";", "#"):
            comment = i
            break
    tail = ""
    if comment >= 0:
        ws = comment
        while ws > lead and rest[ws - 1] in (" ", "\t"):
            ws -= 1
        tail = rest[ws:]
    return prefix + rest[:lead] + new_value + tail


def _update_mods_ini_text(text: str, key: str, enabled: bool, nl: str) -> str:
    val = "1" if enabled else "0"
    if not text:
        return f"[Mods]{nl}{key}={val}{nl}"
    lines = text.splitlines()
    in_mods = False
    saw_mods_key = False
    saw_blank_in_mods = False
    mods_header = -1
    mods_insert_at = -1
    matched: List[int] = []
    key_low = key.lower()
    for i, raw in enumerate(lines):
        trimmed = raw.strip()
        if not trimmed:
            if in_mods:
                saw_blank_in_mods = True
            continue
        if trimmed[0] in (";", "#"):
            if in_mods and not saw_blank_in_mods and not saw_mods_key:
                mods_insert_at = i + 1
            continue
        if trimmed[0] == "[" and "]" in trimmed:
            sec = trimmed[1 : trimmed.index("]")].strip()
            is_mods = sec.lower() == "mods"
            if is_mods and mods_header < 0:
                mods_header = i
                mods_insert_at = i + 1
                saw_mods_key = False
                saw_blank_in_mods = False
            in_mods = is_mods
            continue
        if not in_mods:
            continue
        saw_mods_key = True
        saw_blank_in_mods = False
        mods_insert_at = i + 1
        eq = trimmed.find("=")
        if eq > 0 and trimmed[:eq].strip().lower() == key_low:
            matched.append(i)
    if matched:
        for idx in matched:
            lines[idx] = _replace_ini_line_value(lines[idx], val)
    elif mods_header >= 0:
        lines.insert(mods_insert_at, f"{key}={val}")
    else:
        if lines and lines[-1].strip():
            lines.append("")
        lines.append("[Mods]")
        lines.append(f"{key}={val}")
    return nl.join(lines) + nl


def _is_link(path: str) -> bool:
    try:
        return stat.S_ISLNK(os.lstat(path).st_mode)
    except OSError:
        return False


def _ends(name: str, suffix: str) -> bool:
    return name.lower().endswith(suffix.lower())


def validate_name(name: str) -> None:
    if (not name or name != os.path.basename(name) or name != Path(name).name
            or any(c in BAD_CHARS for c in name) or not _ends(name, MOD_EXT)
            or len(name) <= len(MOD_EXT) or name.endswith(".") or name.endswith(" ")
            or RESERVED.match(name)):
        raise ShrineError("Choose a mod with a valid .asi filename.")


_UAL = (
    b"Ultimate-ASI-Loader",
    b"IsUltimateASILoader",
    b"ThirteenAG",
    "Ultimate ASI Loader".encode("utf-16-le"),
)


_GRAPHICS_PROXIES = (
    b"OptiScaler",
    b"reshade.me",
    b"crosire",
    b"ReShade64",
    "ReShade".encode("utf-16-le"),
    b"SpecialK",
    b"Special K",
    b"dxvk",
    b"vkd3d",
)


def _vk_label(vk: int) -> str:
    if 112 <= vk <= 135:
        return f"F{vk - 111}"
    if 65 <= vk <= 90 or 48 <= vk <= 57:
        return chr(vk)
    return f"VK_{vk}" if vk > 0 else "its hotkey"


def read_disarmed_at_start_from_ini(ini_path: str):
    """Return dict(ini_path, ini_name, section, hotkey_label) if ini starts disarmed (e.g. cancel.ini enabled_at_start=0)."""
    if not ini_path or not os.path.isfile(ini_path) or _is_link(ini_path):
        return None
    try:
        with open(ini_path, "r", encoding="utf-8", errors="replace") as fh:
            lines = fh.readlines()
    except OSError:
        return None
    cur_section = ""
    saw_enabled = False
    enabled_at_start = False
    saw_its_section = False
    target_section = ""
    known = mod_catalog.NAMES["startsOff"]  # a mod whose ini starts it off without saying so
    hotkey_vk = known["vk"]
    saw_hotkey = False
    for raw in lines:
        s = raw.strip()
        if not s:
            continue
        commented = s.startswith(";") or s.startswith("#")
        inner = s.lstrip(";# \t") if commented else s
        if not commented and inner.startswith("[") and inner.endswith("]"):
            cur_section = inner[1:-1].strip()
            if cur_section.lower() == known["section"]:
                saw_its_section = True
            continue
        if "=" not in inner:
            continue
        k, v = inner.split("=", 1)
        k = k.strip()
        v = v.split(";", 1)[0].split("#", 1)[0].strip()
        if k.lower() == "enabled_at_start":
            if not commented:
                saw_enabled = True
                target_section = cur_section
                enabled_at_start = v.lower() in ("1", "true", "yes")
            elif not saw_enabled:
                saw_enabled = True
                target_section = cur_section
                enabled_at_start = False
        elif k.lower() == "hotkey_vk":
            try:
                parsed = int(v)
                if not commented or not saw_hotkey:
                    hotkey_vk = parsed
                    saw_hotkey = True
            except ValueError:
                pass
    is_its_ini = os.path.basename(ini_path).lower() == known["ini"]
    if not saw_enabled and not (is_its_ini and saw_its_section):
        return None
    if enabled_at_start:
        return None
    if saw_its_section and hotkey_vk == 0:
        return None
    return {
        "ini_path": ini_path,
        "ini_name": os.path.basename(ini_path),
        "section": target_section or (known["section"] if saw_its_section else ""),
        "hotkey_label": _vk_label(hotkey_vk),
    }


def enable_mod_at_start(ini_path: str, section: str = "") -> None:
    if not ini_path or not os.path.isfile(ini_path) or _is_link(ini_path):
        raise ShrineError("Config file not found.")
    with open(ini_path, "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().splitlines()
    out = []
    cur_section = ""
    replaced = False
    insert_idx = -1
    for raw in lines:
        s = raw.strip()
        commented = s.startswith(";") or s.startswith("#")
        inner = s.lstrip(";# \t") if commented else s
        if not commented and inner.startswith("[") and inner.endswith("]"):
            cur_section = inner[1:-1].strip()
            out.append(raw)
            if section and cur_section.lower() == section.lower():
                insert_idx = len(out)
            continue
        if "=" in inner and not replaced:
            k = inner.split("=", 1)[0].strip()
            sec_ok = (not section) or (cur_section.lower() == section.lower())
            if sec_ok and k.lower() == "enabled_at_start":
                out.append("enabled_at_start=1")
                replaced = True
                continue
        out.append(raw)
    if not replaced:
        if insert_idx >= 0:
            out.insert(insert_idx, "enabled_at_start=1")
        else:
            if section:
                out.append(f"[{section}]")
            out.append("enabled_at_start=1")
    tmp = ini_path + ".shrine-tmp-" + uuid.uuid4().hex
    with open(tmp, "wb") as fh:
        fh.write(("\n".join(out) + "\n").encode("utf-8"))
    os.replace(tmp, ini_path)


def _is_ual(data: bytes) -> bool:
    return any(needle in data for needle in _UAL)


def _is_graphics_proxy(data: bytes) -> bool:
    return any(needle in data for needle in _GRAPHICS_PROXIES)


def _is_microsoft_dll(data: bytes) -> bool:
    return "Microsoft Corporation".encode("utf-16-le") in data


def _folder_has_standalone_proxy(path: str) -> bool:
    if not path or not os.path.isdir(path) or _is_link(path):
        return False
    dll = _named(path, "dinput8.dll")
    if not dll or not os.path.isfile(dll) or _is_link(dll):
        return False
    try:
        if any(_ends(n, MOD_EXT) for n in os.listdir(path)):
            return False
        sz = os.path.getsize(dll)
        if sz == 0 or sz > MAX_BYTES:
            return False
        data = _read_limited(dll)
    except OSError:
        return False
    return not _is_ual(data) and not _is_graphics_proxy(data) and not _is_microsoft_dll(data)


def proxy_mod_pack_dir(path: str) -> Optional[str]:
    """Return folder holding a standalone non-UAL dinput8.dll proxy mod (e.g. Cancel Mod, nioh3fps), or None."""
    if not path or _is_link(path):
        return None
    if os.path.isfile(path) and os.path.basename(path).lower() == "dinput8.dll":
        parent = os.path.dirname(os.path.abspath(path))
        return parent if _folder_has_standalone_proxy(parent) else None
    if not os.path.isdir(path):
        return None
    if _folder_has_standalone_proxy(path):
        return path
    try:
        subs = [os.path.join(path, n) for n in os.listdir(path)
                if os.path.isdir(os.path.join(path, n)) and not _is_link(os.path.join(path, n))]
    except OSError:
        return None
    if len(subs) == 1 and _folder_has_standalone_proxy(subs[0]):
        return subs[0]
    return None


def _folder_has_plugin_dlls(path: str) -> bool:
    if not path or not os.path.isdir(path) or _is_link(path):
        return False
    try:
        names = os.listdir(path)
    except OSError:
        return False
    if any(_ends(n, MOD_EXT) for n in names):
        return False
    if any(n.lower() in ("dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll") for n in names):
        return False
    return any(_ends(n, ".dll") and os.path.isfile(os.path.join(path, n)) and not _is_link(os.path.join(path, n)) for n in names)


def _folder_has_graphics_overlay(path: str) -> bool:
    if not path or not os.path.isdir(path) or _is_link(path):
        return False
    try:
        names = os.listdir(path)
    except OSError:
        return False
    if any(_ends(n, ".addon") or _ends(n, ".addon64") for n in names):
        return True
    for dll_name in ("dxgi.dll", "d3d12.dll", "ReShade64.dll", "OptiScaler.dll"):
        p = _named(path, dll_name)
        if p and os.path.isfile(p) and not _is_link(p):
            try:
                if _is_graphics_proxy(_read_limited(p)):
                    return True
            except OSError:
                pass
    return False


def graphics_overlay_pack_dir(path: str) -> Optional[str]:
    if not path or _is_link(path):
        return None
    if os.path.isfile(path):
        bn = os.path.basename(path)
        if _ends(bn, ".addon") or _ends(bn, ".addon64"):
            return os.path.dirname(os.path.abspath(path))
        if bn.lower() in ("dxgi.dll", "d3d12.dll", "reshade64.dll", "optiscaler.dll"):
            try:
                if _is_graphics_proxy(_read_limited(path)):
                    return os.path.dirname(os.path.abspath(path))
            except OSError:
                pass
        return None
    if not os.path.isdir(path):
        return None
    if _folder_has_graphics_overlay(path):
        return path
    try:
        subs = [os.path.join(path, n) for n in os.listdir(path)
                if os.path.isdir(os.path.join(path, n)) and not _is_link(os.path.join(path, n))]
    except OSError:
        return None
    if len(subs) == 1 and _folder_has_graphics_overlay(subs[0]):
        return subs[0]
    return None


def plugin_pack_dir(path: str) -> Optional[str]:
    """Return folder holding plugins/*.dll (e.g. ModSuite payload/plugins), or None."""
    if not path or not os.path.isdir(path) or _is_link(path):
        return None
    def owner_has_asi(cand: str) -> bool:
        # A plugins/ folder next to .asi mods is part of a mixed pack: the generic mirror keeps all of it.
        if os.path.abspath(cand) == os.path.abspath(path):
            return False
        owner = os.path.dirname(os.path.abspath(cand))
        try:
            return any(_ends(n, MOD_EXT) and not _is_link(os.path.join(owner, n)) for n in os.listdir(owner))
        except OSError:
            return False

    for cand in (os.path.join(path, "payload", "plugins"), os.path.join(path, "plugins"), path):
        if _folder_has_plugin_dlls(cand) and not owner_has_asi(cand):
            return cand
    try:
        for n in os.listdir(path):
            sub = os.path.join(path, n)
            if os.path.isdir(sub) and not _is_link(sub):
                for cand in (os.path.join(sub, "payload", "plugins"), os.path.join(sub, "plugins")):
                    if _folder_has_plugin_dlls(cand) and not owner_has_asi(cand):
                        return cand
    except OSError:
        pass
    return None


def derive_standalone_proxy_asi_name(root: str, dll_bytes: bytes) -> Optional[str]:
    stem = None
    if root and os.path.isdir(root):
        stem = next((p["stem"] for p in mod_catalog.NAMES["standaloneProxies"]
                     if _named(root, p["ini"]) or any(w.encode("ascii") in dll_bytes for w in p["says"])), None)
    if not stem:
        stem = "dinput8Proxy"
    for n in range(1, 100):
        cand = f"{stem}.asi" if n == 1 else f"{stem}-{n}.asi"
        active = _named(root, cand)
        parked = _named(root, cand + PARKED)
        if active and os.path.isfile(active):
            try:
                if open(active, "rb").read() == dll_bytes:
                    return None
            except OSError:
                pass
            continue
        if parked and os.path.isfile(parked):
            try:
                if open(parked, "rb").read() == dll_bytes:
                    return None
            except OSError:
                pass
            continue
        return cand
    return None


def preserve_standalone_proxy_before_ual(root: str, incoming_ual: bytes) -> Optional[str]:
    """Before UAL replaces root/dinput8.dll, preserve any existing standalone proxy mod (e.g. Cancel Mod -> cancel.asi)."""
    if not root or not os.path.isdir(root) or not _is_ual(incoming_ual):
        return None
    dinput = _named(root, "dinput8.dll")
    if not dinput or not os.path.isfile(dinput) or _is_link(dinput):
        return None
    try:
        sz = os.path.getsize(dinput)
        if sz == 0 or sz > MAX_BYTES:
            return None
        with open(dinput, "rb") as fh:
            existing = fh.read()
    except OSError:
        return None
    if _is_ual(existing) or _is_microsoft_dll(existing):
        return None
    if _is_graphics_proxy(existing):
        hooked = os.path.join(root, "dinput8Hooked.dll")
        if not os.path.lexists(hooked):
            _write_new(hooked, existing)
            return "Preserved existing graphics proxy dinput8.dll as dinput8Hooked.dll."
        return None
    asi_name = derive_standalone_proxy_asi_name(root, existing)
    if not asi_name:
        return None
    _write_new(os.path.join(root, asi_name), existing)
    return f"Preserved existing standalone proxy dinput8.dll as {asi_name} so it loads alongside {mod_catalog.MAIN.shown}."


# Someone else's mod that changes the same thing in the game as one of ours: its file, our mod. Ours does nothing while both are on.
SAME_JOB = tuple(mod_catalog.NAMES["sameJob"].items())


def _same_job_clashes(root: str) -> List[tuple]:
    out: List[tuple] = []
    for file, name in SAME_JOB:
        theirs = None
        for sub in ("", "scripts", "plugins", "update"):
            folder = os.path.join(root, sub) if sub else root
            hit = _named(folder, file) if os.path.isdir(folder) and not _is_link(folder) else None
            if hit and os.path.isfile(hit) and not _is_link(hit):
                theirs = (sub + "/" if sub else "") + os.path.basename(hit)
                break
        ours = mod_catalog.shipped_find(name)
        if not theirs or not ours or not os.path.isfile(forge_layout.at(root, *ours.dir.split("/"), ours.dll)):
            continue
        try:
            on = Library(root)._read_engine_ini_mods().get(ours.name.lower(), ours.default_on)
        except ShrineError:
            on = False
        if on:
            out.append((ours.display_name, theirs, f"Both do the same. While both are on, only {theirs} works and our {ours.display_name} "
                                                  "does nothing. Turn one of them off."))
    return out


def scan_loader_clashes(root: str) -> List[tuple]:
    """Return list of (left, right, why) loader/proxy clashes, including Scenario B standalone proxy blocking .asi mods."""
    clashes: List[tuple] = []
    if not root or not os.path.isdir(root):
        return clashes
    proxies = {}
    for pname in ("dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll"):
        p = _named(root, pname)
        if not p or not os.path.isfile(p) or _is_link(p):
            continue
        try:
            data = _read_limited(p)
        except OSError:
            continue
        if _is_ual(data):
            kind = "ual"
        elif _is_graphics_proxy(data):
            kind = "graphics"
        elif _is_microsoft_dll(data):
            kind = "microsoft"
        else:
            kind = "unknown"
        proxies[pname] = kind

    if "dxgi.dll" in proxies and "d3d12.dll" in proxies:
        clashes.append(("dxgi.dll", "d3d12.dll", "Both dxgi.dll and d3d12.dll are present in the game folder."))
    uals = sorted(k for k, v in proxies.items() if v == "ual")
    if len(uals) >= 2:
        clashes.append((uals[0], uals[1], f"Two ASI loaders ({', '.join(uals)}). Every .asi can load twice."))
    if not uals and proxies.get("dinput8.dll") == "unknown":
        asis = sorted(n for n in os.listdir(root)
                      if _ends(n, MOD_EXT) and os.path.isfile(os.path.join(root, n)) and not _is_link(os.path.join(root, n)))
        if asis:
            hint = next((p["shown"] for p in mod_catalog.NAMES["standaloneProxies"] if _named(root, p["ini"])), "a standalone proxy mod")
            clashes.append((
                "dinput8.dll", asis[0],
                f"dinput8.dll is {hint} (not Ultimate ASI Loader), so {len(asis)} .asi mod(s) cannot load. "
                f"Re-run setup or install an ASI loader — {hint} will be preserved as an .asi."
            ))
    return clashes + _same_job_clashes(root)


def _ensure_inside_root(root: str, path: str, message: str) -> None:
    """Raise ShrineError(message) when path (links resolved) is not inside the game folder."""
    if not forge_layout.inside(root, path):
        raise ShrineError(message)


def _write_bytes_atomic(root: str, path: str, payload: bytes, link_message: str) -> None:
    """Write payload to path inside the game folder: temp file in the same folder, fsync, one rename."""
    _ensure_inside_root(root, path, "The path leaves the game folder.")
    if _is_link(path) or os.path.isdir(path):
        raise ShrineError(link_message)
    parent = os.path.dirname(os.path.abspath(path))
    if _is_link(parent):
        raise ShrineError(link_message)
    tmp = os.path.join(parent, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
    try:
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
        with os.fdopen(fd, "wb") as fout:
            fout.write(payload)
            fout.flush()
            os.fsync(fout.fileno())
        if _is_link(path):
            raise ShrineError(link_message)
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


_SKILL_MANIFEST_VER = re.compile(r'\{\s*id\s*=\s*1\s*,\s*description\s*=\s*"' + re.escape(SKILL.shown) + r' (\S+?)"')
_SKILL_VERSIONED = re.compile("^" + SKILL.settings + r"_v(\d+(?:\.\d+)*)\.yaml$", re.IGNORECASE)


def skill_mod_pack_version(skill_dir: str) -> Optional[str]:
    """The file version Nioh3SkillMod's runtime.lua uses for its settings file, read statically (never run):
    YAML = dir .. "SkillMod_" .. fileVer(packVersion()) .. ".yaml"; packVersion = manifest entry id 1
    "Nioh 3 Skill Mod <ver>"; fileVer strips a dev patch (dv1.9.10 -> dv1.9). Same rule as Settings.cs SkillModFiles."""
    man = _named(os.path.join(skill_dir, "scripts"), "manifest.lua") if os.path.isdir(os.path.join(skill_dir, "scripts")) else None
    try:
        if not man or _is_link(man) or not os.path.isfile(man) or os.path.getsize(man) > 4 * 1024 * 1024:
            return None
        with open(man, "r", encoding="utf-8", errors="replace") as fh:
            m = _SKILL_MANIFEST_VER.search(fh.read())
    except OSError:
        return None
    if not m:
        return None
    fv = re.sub(r"^(dv\d+\.\d+)\.\d+$", r"\1", m.group(1))
    return fv if re.match(r"^d?v\d+(?:\.\d+)*$", fv) else None


def skill_mod_settings_yaml(skill_dir: str) -> str:
    """Path of the Skill Mod settings file the mod reads: SkillMod_<pack version>.yaml when the manifest names one,
    else the newest existing SkillMod_v*.yaml by version number, else SkillMod.yaml. Never a versioned name the mod won't read."""
    pv = skill_mod_pack_version(skill_dir)
    if pv:
        return _named(skill_dir, SKILL.settings + "_" + pv + ".yaml") or os.path.join(skill_dir, SKILL.settings + "_" + pv + ".yaml")
    best, best_ver = None, None
    try:
        names = os.listdir(skill_dir)
    except OSError:
        names = []
    for fn in names:
        m = _SKILL_VERSIONED.match(fn)
        if not m:
            continue
        ver = tuple(int(x) for x in m.group(1).split("."))
        if best_ver is None or _ver_key(ver) > _ver_key(best_ver):
            best, best_ver = os.path.join(skill_dir, fn), ver
    return best or _named(skill_dir, SKILL.settings + ".yaml") or os.path.join(skill_dir, SKILL.settings + ".yaml")


def _ver_key(v: tuple) -> tuple:
    v = list(v)
    while v and v[-1] == 0:
        v.pop()
    return tuple(v)


def is_stale_skill_mod_settings(path: str, active: str) -> bool:
    """SkillMod.yaml / SkillMod_*.yaml that is not the file the mod reads now."""
    fn = os.path.basename(path).lower()
    base = SKILL.settings.lower()
    named = fn == base + ".yaml" or (fn.startswith(base + "_") and fn.endswith(".yaml"))
    return named and os.path.normcase(os.path.abspath(path)) != os.path.normcase(os.path.abspath(active))


# 2.0.28: Training's switch moves no other mod (rule 13). Arts Proficiency, Enemy AI and Boss Insert are their own mods; Tokoyami
# Watch and Player Log are hidden tools. The Training add-on sync (TRAINING_HELPER_NAMES) is gone, as on Windows and in the game.

# [ExtraPerf] XPRT levels 0..4 and the legacy ParticleAmount percent they match (extraperf.cpp kPamPctLv).
PARTICLE_PCT_BY_LEVEL = ("100", "75", "50", "25", "10")


def is_particle_level_key(section: str, key: str) -> bool:
    return (section or "").lower() == "extraperf" and (key or "").lower() == "xprt"


def particle_amount_for_level(level: str) -> str:
    try:
        lv = int((level or "").strip())
    except ValueError:
        lv = 0
    return PARTICLE_PCT_BY_LEVEL[min(max(lv, 0), len(PARTICLE_PCT_BY_LEVEL) - 1)]


def particle_amount_pct(ini_path: str) -> int:
    if not ini_path or not os.path.isfile(ini_path) or _is_link(ini_path):
        return 100
    try:
        with open(ini_path, "rb") as fh:
            text, _ = _decode_ini_bytes(fh.read())
    except OSError:
        return 100
    sec = ""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line[0] in (";", "#"):
            continue
        if line[0] == "[" and "]" in line:
            sec = line[1:line.index("]")].strip().lower()
            continue
        if sec == "extraperf" and "=" in line:
            k, v = line.split("=", 1)
            if k.strip().lower() == "particleamount":
                try:
                    pct = int(re.split(r"[;#]", v, maxsplit=1)[0].strip())
                except ValueError:
                    return 100
                return pct if pct > 0 else 100
    return 100


def _entry(directory: str, name: str) -> Optional[str]:
    """The entry of this very folder with this name in any case (the game folder's own, whatever the install layout)."""
    low = name.lower()
    try:
        names = os.listdir(directory)
    except OSError:
        return None
    for entry in names:
        if entry.lower() == low:
            return os.path.join(directory, entry)
    return None


def _named(directory: str, name: str) -> Optional[str]:
    """_entry, but one of our own names in the game folder is looked up where the install layout keeps it."""
    return _entry(*forge_layout.place(directory, name))


def own_ini(root: str, ini_name: str) -> str:
    """Where the ini of one of our modules is, by its file name (a manifest says IniIn=root): in that module's folder, or beside the
    engine in an old layout. The settings, the hotkeys and the switches on the mod cards all ask here."""
    stem = os.path.splitext(ini_name)[0]
    root_path = _named(root, ini_name) or forge_layout.at(root, ini_name)
    sub = mod_catalog.dir_of_stem(stem)
    if sub:
        mod_dir = forge_layout.at(root, sub)
        there = os.path.isdir(mod_dir)
        mod_path = (_named(mod_dir, ini_name) if there else None) or os.path.join(mod_dir, ini_name)
        if os.path.isfile(mod_path):
            return mod_path
        if os.path.isfile(root_path):
            return root_path
        if (there and _named(mod_dir, stem + ".dll")) or _named(root, ENGINE_ASI) or _named(root, ENGINE_ASI + PARKED) \
                or os.path.isdir(forge_layout.at(root, mod_catalog.MAIN.dir)):
            return mod_path
    return root_path


def _folder_has_loader(path: str) -> bool:
    asi = _named(path, SKILL.stem + ".asi")
    dll = _named(path, "dinput8.dll")
    if not asi or not dll or _is_link(asi) or _is_link(dll):
        return False
    if not os.path.isfile(asi) or not os.path.isfile(dll):
        return False
    try:
        with open(dll, "rb") as handle:
            data = handle.read()
    except OSError:
        return False
    return _is_ual(data)


def skill_pack_dir(path: str) -> bool:
    """True when path is a Skill Mod v1.9 folder, or wraps exactly one."""
    if not path or not os.path.isdir(path) or _is_link(path):
        return False
    if _folder_has_loader(path):
        return True
    try:
        names = os.listdir(path)
    except OSError:
        return False
    dirs = [n for n in names if os.path.isdir(os.path.join(path, n)) and not _is_link(os.path.join(path, n))]
    files = [n for n in names if os.path.isfile(os.path.join(path, n)) and not _is_link(os.path.join(path, n))]
    return len(dirs) == 1 and not files and _folder_has_loader(os.path.join(path, dirs[0]))


def expand(path: str) -> List[str]:
    """A dropped path -> the files to import. A folder gives its top-level .asi files."""
    if not path or not path.strip():
        raise ShrineError("Drop a mod file.")
    path = os.path.abspath(path)
    if os.path.isdir(path):
        if _is_link(path):
            raise ShrineError("Links are not imported.")
        if skill_pack_dir(path) or proxy_mod_pack_dir(path) or graphics_overlay_pack_dir(path) or plugin_pack_dir(path):
            return [path]
        found = sorted(os.path.join(path, n) for n in os.listdir(path)
                       if _ends(n, MOD_EXT) and os.path.isfile(os.path.join(path, n))
                       and not _is_link(os.path.join(path, n)))
        if not found:
            raise ShrineError("That folder has no .asi mods.")
        return found
    return [path]


def parse_drop(tk_data: str, splitlist) -> List[str]:
    """Turn a tkdnd drop payload ('{/a b/x.asi} /c/y.zip') or file:// URIs into paths."""
    out = []
    for item in splitlist(tk_data):
        item = str(item)
        if item.startswith("file://"):
            from urllib.parse import unquote, urlparse
            item = unquote(urlparse(item).path)
        if item:
            out.append(item)
    return out


TRIALS_FOLDER = trial_files.FOLDER  # the combos a player recorded or got from others (Combo Trials)


def _delete_mod_folder(mod_dir: str) -> None:
    """The trials stay when the mod is deleted: a later install finds them again (Library.cs DeleteModFolder: the same)."""
    names = os.listdir(mod_dir)
    own = [n for n in names if n.lower() == TRIALS_FOLDER and os.path.isdir(os.path.join(mod_dir, n)) and os.listdir(os.path.join(mod_dir, n))]
    if not own:
        shutil.rmtree(mod_dir)
        return
    for n in names:
        if n in own:
            continue
        p = os.path.join(mod_dir, n)
        shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)


class Library:
    def __init__(self, path: str):
        if not path or not str(path).strip():
            raise ShrineError("Choose the folder containing Nioh3.exe.")
        self.root = os.path.abspath(os.path.expanduser(str(path)))
        self.root = forge_layout.find_game(self.root) or self.root  # picking Nioh3Engine means the game above it
        if not self._find_exe():
            raise ShrineError("Choose the folder containing Nioh3.exe.")

    def _find_exe(self) -> bool:
        try:
            return any(n.lower() == GAME_EXE.lower() and os.path.isfile(os.path.join(self.root, n))
                       for n in os.listdir(self.root))
        except OSError:
            return False

    # ---- paths -------------------------------------------------------------
    def _inside(self, name: str) -> str:
        if name.lower().startswith(PLUGIN_PREFIX):
            # TASK #197602: plugins/<file>.dll (NIOH3-Plugin-Loader mods, hosted by Nioh3Engine.asi)
            file = name[len(PLUGIN_PREFIX):]
            if (not file or file != os.path.basename(file) or any(c in BAD_CHARS for c in file)
                    or not _ends(file, ".dll") or len(file) <= 4 or RESERVED.match(file)):
                raise ShrineError("Choose a plugin with a valid .dll filename.")
            pdir = os.path.join(self.root, "plugins")
            full = os.path.abspath(os.path.join(pdir, file))
            if os.path.dirname(full) != os.path.abspath(pdir):
                raise ShrineError("The mod path leaves the plugins folder.")
            return full
        validate_name(name)
        full = os.path.abspath(os.path.join(self.root, name))
        if os.path.dirname(full) != self.root:
            raise ShrineError("The mod path leaves the game folder.")
        return full

    def _occupied(self, name: str, directory: Optional[str] = None) -> Optional[str]:
        """Return the real filename that already uses this name (any case), if any."""
        low = name.lower()
        for n in os.listdir(directory or self.root):
            if n.lower() == low:
                return n
        return None

    @staticmethod
    def _regular(path: str) -> None:
        if _is_link(path) or not os.path.isfile(path):
            raise ShrineError("Choose a regular file. Links and folders are protected.")

    # ---- layout 2 ----------------------------------------------------------
    def _has_layout2(self) -> bool:
        return bool(_named(self.root, ENGINE_ASI) or _named(self.root, ENGINE_ASI + PARKED))

    def _engine_ini_path(self) -> str:
        existing = _named(self.root, ENGINE_INI)
        return existing if existing else forge_layout.at(self.root, ENGINE_INI)

    @staticmethod
    def _read_manifest_info(mod_dir: str) -> dict:
        info = {
            "name": "", "display": "", "desc": "", "dll": "", "ini": "",
            "ini_root": False, "pack_hint": "", "category": "", "internal": False,
            "features": [], "exists": False, "requires": [], "combos": [], "ignored": [],
            "groups": [], "oldgroups": [],  # Groups= and OldGroups= (mod_catalog.ModGroups)
            "tool": False, "log": "", "log_root": False, "report_file": "", "report_log_lines": 0,
            "said": {},  # the ModInfo fields this manifest gives (order, default_on, report_area, ini_poll_ms, profile_group)
        }
        path = _named(mod_dir, MANIFEST_FILE)
        if not path or _is_link(path) or not os.path.isfile(path):
            return info
        try:
            if os.lstat(path).st_size > 65536:
                return info
            with open(path, "rb") as f:
                text, _ = _decode_ini_bytes(f.read())
        except OSError:
            return info
        info["exists"] = True
        sec_kind = 0  # 1 = Mod, 2 = Feature, 0 = any other (the in-game menu's [Row] and [Hotkey]: keys checked only)
        sec = ""
        cur_feat = None
        row: dict = {}
        page_category = ""  # the heading of its first page in the menu: its own while it says no Category=
        for line_no, raw in enumerate(text.splitlines(), 1):
            line = raw.strip()
            if not line or line[0] in (";", "#"):
                continue
            if line[0] == "[" and "]" in line:
                sec = line[1 : line.index("]")].strip().lower()
                if sec not in MANIFEST_KNOWN_KEYS and len(info["ignored"]) < 16:
                    info["ignored"].append(f"line {line_no}: unknown block [{line[1 : line.index(']')].strip()}]")
                if sec == "mod":
                    sec_kind = 1
                    cur_feat = None
                elif sec == "feature":
                    sec_kind = 2
                    cur_feat = {
                        "id": "", "display": "", "desc": "", "pack_hint": "", "category": "",
                        "section": "", "key": "", "ini": "", "ini_root": False,
                        "on_value": "1", "off_value": "0",
                        "default": False, "live": False,
                    }
                    info["features"].append(cur_feat)
                else:
                    sec_kind = 0
                    cur_feat = None
                    row = {}
                continue
            if "=" not in line:
                continue
            k, v = line.split("=", 1)
            kl, v = k.strip().lower(), v.strip()
            known = MANIFEST_KNOWN_KEYS.get(sec)
            if known is not None and kl not in known and len(info["ignored"]) < 16:
                info["ignored"].append(f"line {line_no}: unknown [{sec.capitalize()}] key {k.strip()}")
            if sec == "row" and kl in ("type", "category"):
                row[kl] = v
                if row.get("type", "").lower() == "page":
                    page_category = page_category or _clean_display_name(row.get("category", ""))
            if sec_kind == 1:
                if kl == "name" and is_valid_module_key(v):
                    info["name"] = v
                elif kl == "displayname":
                    info["display"] = _clean_display_name(v)
                elif kl == "description":
                    info["desc"] = re.sub(r"\s+", " ", v)[:200].strip()
                elif kl == "dll" and _is_safe_dll_name(v):
                    info["dll"] = v
                elif kl == "ini" and v.lower().endswith(".ini") and "/" not in v and "\\" not in v and ".." not in v:
                    info["ini"] = v
                elif kl == "iniin":
                    info["ini_root"] = v.lower() == "root"
                elif kl == "pack":
                    info["pack_hint"] = _clean_display_name(v)  # an older mod by someone else (ours have none)
                elif kl in ("category", "subpack"):
                    info["category"] = _clean_display_name(v)
                elif kl in ("groups", "oldgroups"):
                    info[kl].append(v)
                elif kl == "internal":
                    info["internal"] = v.lower() in ("1", "true", "yes")
                elif kl == "tool":
                    info["tool"] = v.lower() in ("1", "true")
                elif kl == "log" and (v.lower() == "none" or _is_text_file_name(v)):
                    info["log"] = v
                elif kl == "login":
                    info["log_root"] = v.lower() == "root"
                elif kl == "reportfile" and _is_text_file_name(v):
                    info["report_file"] = v
                elif kl == "reportloglines" and v.isdigit() and 1 <= int(v) <= 100:
                    info["report_log_lines"] = int(v)
                elif kl == "order" and v.isdigit() and int(v) < 10000:
                    info["said"]["order"] = int(v)
                elif kl == "defaulton":
                    info["said"]["default_on"] = v.lower() not in ("0", "false")
                elif kl == "reportarea" and v.lower() in area_rules.AREA_IDS:
                    info["said"]["report_area"] = v.lower()
                elif kl == "inipollms" and v.isdigit():
                    info["said"]["ini_poll_ms"] = int(v)
                elif kl == "profilegroup":
                    info["said"]["profile_group"] = v.lower()
                elif kl == "requires":
                    for r in parse_requires(v):
                        if r.lower() not in [x.lower() for x in info["requires"]]:
                            info["requires"].append(r)
                elif kl == "combo":
                    info["combos"].append(v)  # parsed once Name is known (combos_for / parse_combo)
            elif sec_kind == 2 and cur_feat is not None:
                if kl == "id" and is_valid_module_key(v):
                    cur_feat["id"] = v
                elif kl == "displayname":
                    cur_feat["display"] = _clean_display_name(v)
                elif kl == "description":
                    cur_feat["desc"] = re.sub(r"\s+", " ", v)[:200].strip()
                elif kl == "pack":
                    cur_feat["pack_hint"] = _clean_display_name(v)
                elif kl in ("category", "subpack"):
                    cur_feat["category"] = _clean_display_name(v)
                elif kl == "section":
                    cur_feat["section"] = v
                elif kl == "key":
                    cur_feat["key"] = v
                elif kl == "ini" and v.lower().endswith(".ini") and "/" not in v and "\\" not in v and ".." not in v:
                    cur_feat["ini"] = v
                elif kl == "iniin":
                    cur_feat["ini_root"] = v.lower() == "root"
                elif kl == "default":
                    cur_feat["default"] = v.lower() in ("1", "true", "yes")
                elif kl == "onvalue" and v and len(v) <= 32:
                    cur_feat["on_value"] = v
                elif kl == "offvalue" and v and len(v) <= 32:
                    cur_feat["off_value"] = v
                elif kl == "live":
                    cur_feat["live"] = v.lower() in ("1", "true", "yes")
        info["category"] = info["category"] or page_category
        info["features"] = [f for f in info["features"] if f["id"] and f["section"] and f["key"]]
        return info

    @staticmethod
    def _read_ini_section_key(ini_path: str, section: str, key: str, default: bool,
                              on_value: str = "1", off_value: str = "0") -> bool:
        on = Library._read_ini_section_key_raw(ini_path, section, key, default, on_value, off_value)
        # audit M13: the legacy ParticleAmount sets the same Particles level as XPRT and the stronger wins, so a
        # feature on XPRT is on while either one reduces particles.
        if not on and is_particle_level_key(section, key) and particle_amount_pct(ini_path) < 100:
            return True
        return on

    @staticmethod
    def _read_ini_section_key_raw(ini_path: str, section: str, key: str, default: bool,
                                  on_value: str = "1", off_value: str = "0") -> bool:
        if not ini_path or not os.path.isfile(ini_path) or _is_link(ini_path):
            return default
        try:
            with open(ini_path, "rb") as fh:
                text, _ = _decode_ini_bytes(fh.read())
        except OSError:
            return default
        cur_sec = ""
        sec_low, key_low = section.lower(), key.lower()
        custom_vals = (on_value != "1" or off_value != "0")
        for raw in text.splitlines():
            line = raw.strip()
            if not line or line[0] in (";", "#"):
                continue
            if line[0] == "[" and "]" in line:
                cur_sec = line[1 : line.index("]")].strip().lower()
                continue
            if cur_sec != sec_low or "=" not in line:
                continue
            k, v = line.split("=", 1)
            if k.strip().lower() == key_low:
                if custom_vals:
                    clean = re.split(r"[;#]", v, 1)[0].strip()
                    return bool(clean) and clean.lower() != off_value.lower()
                return _parse_ini_enabled(v)
        return default

    def refresh_state(self, mod: Mod) -> None:
        """Re-read a feature's or module's on/off state from disk (audit M14: the list may be stale)."""
        if mod is None or mod.conflict:
            return
        if mod.is_feature:
            if mod.feature_ini_path and mod.feature_section and mod.feature_key:
                mod.enabled = self._read_ini_section_key(
                    mod.feature_ini_path, mod.feature_section, mod.feature_key, mod.feature_default,
                    mod.feature_on_value or "1", mod.feature_off_value or "0")
        elif mod.is_skin:  # another outfit on the same armor may have turned it off
            now = next((s for s in rdb_skins.read_all(self.root) if (rdb_skins.SKIN_PREFIX + s.slug).lower() == mod.name.lower()), None)
            if now is not None:
                mod.enabled = now.enabled
        elif mod.is_module and is_valid_module_key(mod.module_key or ""):
            mod.enabled = self._read_engine_ini_mods().get(mod.module_key.lower(), not mod.opt_in)

    def _write_feature_ini_key(self, ini_path: str, section: str, key: str, enabled: bool,
                               on_value: str = "1", off_value: str = "0") -> None:
        if not forge_layout.inside(self.root, ini_path):
            raise ShrineError("The INI path leaves the game folder.")
        if os.path.isdir(ini_path) or _is_link(ini_path):
            raise ShrineError(os.path.basename(ini_path) + " is a link. It was left alone.")
        enc = "utf-8"
        nl = "\r\n" if os.name == "nt" else "\n"
        existing = ""
        if os.path.isfile(ini_path):
            with open(ini_path, "rb") as f:
                existing, enc = _decode_ini_bytes(f.read())
            if "\r\n" in existing:
                nl = "\r\n"
            elif "\n" in existing:
                nl = "\n"
        val = (on_value or "1") if enabled else (off_value or "0")
        lines = existing.splitlines() if existing else []
        in_sec = False
        sec_hdr = -1
        insert_at = -1
        matched = []
        for idx, raw in enumerate(lines):
            t = raw.strip()
            if not t:
                continue
            if t[0] in (";", "#"):
                continue
            if t[0] == "[" and "]" in t:
                sec = t[1 : t.index("]")].strip()
                is_target = sec.lower() == section.lower()
                if is_target and sec_hdr < 0:
                    sec_hdr = idx
                    insert_at = idx + 1
                in_sec = is_target
                continue
            if not in_sec:
                continue
            insert_at = idx + 1
            if "=" in t and t.split("=", 1)[0].strip().lower() == key.lower():
                matched.append(idx)
        if matched:
            for idx in matched:
                lines[idx] = _replace_ini_line_value(lines[idx], val)
        elif sec_hdr >= 0:
            lines.insert(insert_at, f"{key}={val}")
        else:
            if lines and lines[-1].strip():
                lines.append("")
            lines.append(f"[{section}]")
            lines.append(f"{key}={val}")
        updated = nl.join(lines) + nl
        payload = _encode_ini_text(updated, enc)
        os.makedirs(os.path.dirname(ini_path), exist_ok=True)
        tmp = os.path.join(os.path.dirname(ini_path), TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
        try:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
            with os.fdopen(fd, "wb") as fout:
                fout.write(payload)
                fout.flush()
                os.fsync(fout.fileno())
            os.replace(tmp, ini_path)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)

    def _read_custom_packs_grouped(self) -> Dict[str, List[str]]:
        grouped: Dict[str, List[str]] = {}
        path = _named(self.root, CUSTOM_PACKS_FILE)
        if not path or _is_link(path) or not os.path.isfile(path):
            return grouped
        try:
            with open(path, "r", encoding="utf-8") as fh:
                raw = json.load(fh)
            if isinstance(raw, dict):
                for pname, items in raw.items():
                    if isinstance(pname, str) and pname.strip() and isinstance(items, list):
                        clean = [x.strip() for x in items if isinstance(x, str) and x.strip()]
                        if clean:
                            grouped[pname.strip()] = clean
        except (OSError, ValueError):
            pass
        return grouped

    def _read_custom_packs(self) -> Dict[str, str]:
        out: Dict[str, str] = {}
        for pname, items in self._read_custom_packs_grouped().items():
            for item in items:
                out[item.lower()] = pname
        return out

    def _write_custom_packs(self, grouped: Dict[str, List[str]]) -> None:
        cleaned = {k: v for k, v in sorted(grouped.items(), key=lambda kv: kv[0].lower()) if v}
        path = forge_layout.at(self.root, CUSTOM_PACKS_FILE)
        if _is_link(path):
            raise ShrineError(CUSTOM_PACKS_FILE + " is a link.")
        tmp = path + ".shrine-tmp-" + uuid.uuid4().hex
        with open(tmp, "wb") as fh:
            fh.write((json.dumps(cleaned, indent=2) + "\n").encode("utf-8"))
        os.replace(tmp, path)

    def is_custom_pack(self, pack_name: str) -> bool:
        if not pack_name or not pack_name.strip():
            return False
        want = pack_name.strip().lower()
        return any(k.lower() == want for k in self._read_custom_packs_grouped())

    def save_custom_pack_exact(self, old_name: Optional[str], new_name: str, mod_names: List[str]) -> None:
        clean = _clean_display_name(new_name)
        if not clean:
            raise ShrineError("Enter a name for the Mod Pack.")
        chosen = []
        seen = set()
        for m in mod_names:
            ms = (m or "").strip()
            if ms and ms.lower() not in seen:
                seen.add(ms.lower())
                chosen.append(ms)
        if len(chosen) < 2:
            raise ShrineError("Choose at least 2 mods to form a Mod Pack.")
        grouped = self._read_custom_packs_grouped()
        if old_name:
            for k in list(grouped.keys()):
                if k.lower() == old_name.strip().lower():
                    del grouped[k]
        for k in list(grouped.keys()):
            if k.lower() == clean.lower():
                del grouped[k]
        chosen_low = {x.lower() for x in chosen}
        for k in list(grouped.keys()):
            grouped[k] = [x for x in grouped[k] if x.lower() not in chosen_low]
        grouped[clean] = chosen
        self._write_custom_packs(grouped)

    def ungroup_custom_pack(self, pack_name: str) -> None:
        if not pack_name or not pack_name.strip():
            return
        grouped = self._read_custom_packs_grouped()
        want = pack_name.strip().lower()
        removed = False
        for k in list(grouped.keys()):
            if k.lower() == want:
                del grouped[k]
                removed = True
        if removed:
            self._write_custom_packs(grouped)

    @staticmethod
    def _find_module_dll(mod_dir: str, folder: str, manifest_dll: str) -> Optional[str]:
        if manifest_dll:
            exact = _named(mod_dir, manifest_dll)
            if exact and (os.path.isfile(exact) or _is_link(exact)):
                return exact
        try:
            entries = sorted(os.listdir(mod_dir), key=str.lower)
        except OSError:
            return None
        dlls = []
        for entry in entries:
            full = os.path.join(mod_dir, entry)
            if _ends(entry, ".dll") and (os.path.isfile(full) or _is_link(full)):
                dlls.append((entry, full))
        if not dlls:
            return None
        direct = (folder + ".dll").lower()
        prefixed = ("nioh3" + folder + ".dll").lower()
        for entry, full in dlls:
            if entry.lower() == direct:
                return full
        for entry, full in dlls:
            if entry.lower() == prefixed:
                return full
        return dlls[0][1]

    def _read_engine_ini_mods(self) -> Dict[str, bool]:
        result: Dict[str, bool] = {}
        path = self._engine_ini_path()
        if not os.path.isfile(path) or _is_link(path):
            return result
        try:
            with open(path, "rb") as f:
                text, _ = _decode_ini_bytes(f.read())
        except OSError:
            return result
        in_mods = False
        for raw in text.splitlines():
            line = raw.strip()
            if not line or line[0] in (";", "#"):
                continue
            if line[0] == "[" and "]" in line:
                in_mods = line[1 : line.index("]")].strip().lower() == "mods"
                continue
            if not in_mods or "=" not in line:
                continue
            k, v = line.split("=", 1)
            kl = k.strip().lower()
            if kl and kl not in result:
                result[kl] = _parse_ini_enabled(v)
        return result

    def _write_engine_ini_mod(self, key: str, enabled: bool) -> None:
        if not is_valid_module_key(key):
            raise ShrineError("Choose a module with a valid name.")
        path = self._engine_ini_path()
        if os.path.isdir(path) or _is_link(path):
            raise ShrineError("Nioh3Engine.ini is a link. It was left alone.")
        enc = "utf-8"
        nl = "\r\n" if os.name == "nt" else "\n"
        existing = ""
        if os.path.isfile(path):
            with open(path, "rb") as f:
                existing, enc = _decode_ini_bytes(f.read())
            if "\r\n" in existing:
                nl = "\r\n"
            elif "\n" in existing:
                nl = "\n"
        updated = _update_mods_ini_text(existing, key, enabled, nl)
        payload = _encode_ini_text(updated, enc)
        tmp = forge_layout.at(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
        try:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
            with os.fdopen(fd, "wb") as fout:
                fout.write(payload)
                fout.flush()
                os.fsync(fout.fileno())
            if _is_link(path):
                raise ShrineError("Nioh3Engine.ini is a link. It was left alone.")
            os.replace(tmp, path)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)

    # ---- read --------------------------------------------------------------
    def read(self) -> List[Mod]:
        mods: Dict[str, Mod] = {}
        titles = self.titles()
        layout2 = self._has_layout2()
        custom_packs = self._read_custom_packs()
        for n in sorted(os.listdir(self.root), key=str.lower):
            full = os.path.join(self.root, n)
            off = _ends(n, MOD_EXT + PARKED)
            if not off and not _ends(n, MOD_EXT):
                continue
            if os.path.isdir(full) and not _is_link(full):
                continue
            name = n[: -len(PARKED)] if off else n
            key = name.lower()
            if layout2 and key == ENGINE_ASI.lower():
                continue
            if key in mods:
                other = mods[key]
                other.conflict = True
                other.files.append(n)
                continue
            try:
                size = os.lstat(full).st_size
            except OSError:
                size = 0
            cp = custom_packs.get(key, "")
            mods[key] = Mod(name=name, enabled=not off, size=size, conflict=_is_link(full),
                            files=[n], title=titles.get(key, ""),
                            pack_id=_pack_slug(cp) if cp else "", pack_name=cp)
        pdir = os.path.join(self.root, "plugins")
        if os.path.isdir(pdir) and not _is_link(pdir):
            for n in sorted(os.listdir(pdir), key=str.lower):
                full = os.path.join(pdir, n)
                off = _ends(n, ".dll" + PARKED)
                if (not off and not _ends(n, ".dll")) or (os.path.isdir(full) and not _is_link(full)):
                    continue
                name = PLUGIN_PREFIX + (n[: -len(PARKED)] if off else n)
                key = name.lower()
                if key in mods:
                    mods[key].conflict = True
                    mods[key].files.append(PLUGIN_PREFIX + n)
                    continue
                try:
                    size = os.lstat(full).st_size
                except OSError:
                    size = 0
                cp = custom_packs.get(key, "")
                mods[key] = Mod(name=name, enabled=not off, size=size, conflict=_is_link(full),
                                files=[PLUGIN_PREFIX + n], title=titles.get(key, ""),
                                pack_id=_pack_slug(cp) if cp else "", pack_name=cp)
        if layout2:
            groups = mod_catalog.ModGroups(mf for _, _, mf, dll in _manifests(self.root, (TOOLS_DIR,) + tuple(MODULE_DIRS))
                                           if not _is_retired(mf["name"].lower(), dll))  # the tools first, as in the game
            ini_mods = self._read_engine_ini_mods()
            seen_keys: Dict[str, Mod] = {}
            installed: List[mod_catalog.ModInfo] = []
            for group in MODULE_DIRS + (TOOLS_DIR,):
                gdir = _group_dir(self.root, group)
                if not gdir or not os.path.isdir(gdir) or _is_link(gdir):
                    continue
                try:
                    subdirs = sorted(os.listdir(gdir), key=str.lower)
                except OSError:
                    continue
                for folder in subdirs:
                    if not folder or folder.startswith("."):
                        continue
                    sdir = os.path.join(gdir, folder)
                    if not os.path.isdir(sdir) or _is_link(sdir):
                        continue
                    mf = self._read_manifest_info(sdir)
                    for ig in mf["ignored"]:  # a key from a newer release: skipped, the mod and its settings stay
                        what = f"{group}/{folder}/manifest.ini: {ig}"
                        if (self.root, what) not in _LOGGED_IGNORED:
                            _LOGGED_IGNORED.add((self.root, what))
                            log_activity(self.root, "MANIFEST_KEY_IGNORED", what + " (not known to this Mod Forge version)")
                    dll_path = self._find_module_dll(sdir, folder, mf["dll"])
                    if not dll_path:
                        continue
                    mod_key = mf["name"] if mf["name"] else (folder if is_valid_module_key(folder) else "")
                    if not mod_key:
                        continue
                    klow = mod_key.lower()
                    # what we shipped it with, for whatever its manifest does not say (missing, damaged or older)
                    known = mod_catalog.shipped_find(mod_key) or mod_catalog.ModInfo(mod_key, os.path.basename(dll_path), "")
                    tool = group == TOOLS_DIR or mf["tool"] or known.hidden
                    if mf["internal"] or (tool and not mf["features"]) or _is_retired(klow, dll_path):
                        continue
                    if group.lower() == "ui" and klow == mod_catalog.MENU.name.lower() and not mf["display"]:
                        continue
                    rel_dll = f"{group}/{folder}/{os.path.basename(dll_path)}"
                    if klow in seen_keys:
                        if tool:
                            continue
                        seen_keys[klow].conflict = True
                        seen_keys[klow].files.append(rel_dll)
                        continue
                    mod_name = f"{group}/{mod_key}"
                    mkey = mod_name.lower()
                    m_display = mf["display"] or known.display_name
                    mod_desc = mf["desc"] or known.description
                    default_on = mf["said"].get("default_on", known.default_on)
                    enabled = True if tool else ini_mods.get(klow, default_on)
                    if mf["exists"]:
                        installed.append(known._replace(name=mod_key, dll=os.path.basename(dll_path), dir=f"{group}/{folder}", display_name=m_display,
                                                        description=mod_desc, category=mf["category"], hidden=tool, **mf["said"]))
                    try:
                        size = os.lstat(dll_path).st_size
                    except OSError:
                        size = 0
                    sub_pack_id, sub_pack_name = "", ""
                    if mkey in custom_packs:
                        pack_name = custom_packs[mkey]
                        pack_id = _pack_slug(pack_name)
                    else:
                        pack_name = mod_catalog.default_pack_of(mod_key) or mf["pack_hint"] or ((m_display or mod_key) if tool else "")  # a tool is a group of its own switches
                        pack_id = _pack_slug(pack_name)
                        sub_pack_name = mf["category"] or known.category
                        sub_pack_name = groups.under(pack_name, sub_pack_name)
                        sub_pack_id = groups.id_of(sub_pack_name)
                    mod = Mod(
                        name=mod_name,
                        enabled=enabled,
                        size=size,
                        conflict=_is_link(dll_path),
                        files=[rel_dll],
                        title=titles.get(mkey, ""),
                        display_name=m_display,
                        description=mod_desc,
                        module_key=mod_key,
                        opt_in=not default_on,
                        pack_id=pack_id,
                        pack_name=pack_name,
                        sub_pack_id=sub_pack_id,
                        sub_pack_name=sub_pack_name,
                        requires=requires_for(mod_key, mf["exists"], mf["requires"]),
                        combos=combos_for(mod_key, mf["exists"], [parse_combo(mod_key, v) for v in mf["combos"]]),
                    )
                    if not tool:
                        seen_keys[klow] = mod
                        mods[mkey] = mod
                    for feat in mf["features"]:
                        fname = f"Feature/{mod_key}/{feat['id']}"
                        fkey = fname.lower()
                        if fkey in mods:
                            continue
                        ini_file = feat["ini"] or mf["ini"] or f"{mod_key}.ini"
                        ini_root = feat["ini_root"] if feat["ini"] else mf["ini_root"]
                        fini_path = own_ini(self.root, ini_file) if ini_root else os.path.join(sdir, ini_file)
                        fenabled = self._read_ini_section_key(
                            fini_path, feat["section"], feat["key"], feat["default"],
                            feat["on_value"], feat["off_value"],
                        )
                        old = before_move(fname).lower()
                        if fkey in custom_packs or old in custom_packs:
                            f_pack_name = custom_packs.get(fkey) or custom_packs[old]
                            f_pack_id = _pack_slug(f_pack_name)
                            f_sub_name, f_sub_id = "", ""
                        else:
                            f_pack_name = mod_catalog.default_pack_of(f"{mod_key}/{feat['id']}") or feat["pack_hint"] or pack_name
                            f_pack_id = _pack_slug(f_pack_name) if f_pack_name else ""
                            f_sub_name = groups.under(f_pack_name, feat["category"]) if feat["category"] else sub_pack_name
                            f_sub_id = groups.id_of(f_sub_name)
                        mods[fkey] = Mod(
                            name=fname,
                            enabled=fenabled,
                            size=0,
                            conflict=_is_link(fini_path),
                            files=[rel_dll],
                            title=titles.get(fkey) or titles.get(old, ""),
                            display_name=feat["display"] or feat["id"],
                            description=feat["desc"],
                            pack_id=f_pack_id,
                            pack_name=f_pack_name,
                            sub_pack_id=f_sub_id,
                            sub_pack_name=f_sub_name,
                            is_feature=True,
                            parent_module_key=mod_key,
                            parent_module_name=mod_name,
                            parent_title=m_display or mod_key,
                            parent_enabled=enabled,
                            feature_ini_path=fini_path,
                            feature_section=feat["section"],
                            feature_key=feat["key"],
                            feature_on_value=feat["on_value"],
                            feature_off_value=feat["off_value"],
                            feature_default=feat["default"],
                            feature_live=feat["live"],
                        )
            mod_catalog.set_installed(installed)
        outfits = rdb_skins.read_all(self.root)
        outfit_origin.fill(self.root, outfits)
        for sk in outfits:
            sname = rdb_skins.SKIN_PREFIX + sk.slug
            skey = sname.lower()
            if skey in mods:
                continue
            p_name = custom_packs.get(skey, "")
            why_off = outfit_origin.why_off(sk.kind) or ""
            meta = "Kept as downloaded" if why_off else f"{sk.asset_count} asset" + ("" if sk.asset_count == 1 else "s") + (
                " · RDB" if sk.kind == "yumia" else " · Loose→RDB"
            ) + (f" · {sk.description}" if sk.description else "")
            mods[skey] = Mod(
                name=sname,
                enabled=sk.enabled and not why_off,
                size=sk.size,
                outfit_game=sk.game,
                why_off=why_off,
                files=[f"{rdb_skins.SKINS_FOLDER}/{sk.slug}"],
                title=titles.get(skey, ""),
                display_name=sk.display_name,
                pack_id=_pack_slug(p_name) if p_name else "",
                pack_name=p_name,
                is_skin=True,
                skin_meta=meta,
            )
        return sorted(mods.values(), key=lambda m: m.name.lower())

    def read_categories(self, mods: Optional[List[Mod]] = None) -> tuple:
        """Read shrine-layout.json categories (shared with Windows Arrangement.cs).
        Returns (categories, has_layout_file)."""
        if mods is None:
            mods = self.read()
        mod_names = [m.name for m in mods]
        path = _named(self.root, LAYOUT_FILE)
        groups: List[Category] = []
        has_layout = False
        if path and os.path.isfile(path) and not _is_link(path):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    raw = json.load(f)
                if isinstance(raw, list):
                    assigned = set()
                    titles = set()
                    valid = True
                    parsed: List[Category] = []
                    for item in raw:
                        if not isinstance(item, dict):
                            valid = False
                            break
                        cname = item.get("Name")
                        cmods = item.get("Mods")
                        if (not isinstance(cname, str) or not cname.strip()
                                or cname.lower() in titles or not isinstance(cmods, list)):
                            valid = False
                            break
                        titles.add(cname.lower())
                        entries: List[str] = []
                        for fn in cmods:
                            if not isinstance(fn, str) or not fn.strip() or fn.lower() in assigned:
                                valid = False
                                break
                            assigned.add(fn.lower())
                            entries.append(fn)
                        if not valid:
                            break
                        parsed.append(Category(name=cname, mods=entries))
                    if valid:
                        groups = parsed
                        has_layout = True
            except (OSError, ValueError):
                pass
        assigned = {fn.lower() for g in groups for fn in g.mods}
        here = {n.lower() for n in mod_names}
        moved = {before_move(n).lower(): n for n in mod_names if n.lower() not in assigned}
        for g in groups:
            g.mods = [moved.get(fn.lower(), fn) if fn.lower() not in here else fn for fn in g.mods]
        assigned = {fn.lower() for g in groups for fn in g.mods}
        other = next((g for g in groups if g.name.lower() == UNGROUPED.lower()), None)
        if other is None:
            other = Category(name=UNGROUPED, mods=[])
            groups.append(other)
        skins_cat = next((g for g in groups if g.name.lower() == "skins"), None)
        has_any_skins = any(rdb_skins.is_skin_mod_name(n) for n in mod_names)
        if skins_cat is None and has_any_skins:
            skins_cat = Category(name="Skins", mods=[])
            idx = groups.index(other)
            groups.insert(idx, skins_cat)
        for name in mod_names:
            if name.lower() not in assigned:
                assigned.add(name.lower())
                if rdb_skins.is_skin_mod_name(name) and skins_cat is not None:
                    skins_cat.mods.append(name)
                else:
                    other.mods.append(name)
        return groups, has_layout

    def clashes(self) -> List[Mod]:
        return [m for m in self.read() if m.conflict]

    # ---- Requires= (report #304) ------------------------------------------
    last_dep_changes: List[str] = []

    def _set_module_raw(self, key: str, on: bool) -> bool:
        info = mod_catalog.find(key)
        cur = self._read_engine_ini_mods().get(key.lower(), info is None or info.default_on)
        self._write_engine_ini_mod(key, on)  # 2.0.28: Training's switch no longer moves any other mod (rule 13)
        return cur != on

    def _modules(self) -> List[Mod]:
        return [m for m in self.read() if m.is_module and not m.conflict]

    @staticmethod
    def _shown_key(by_key: Dict[str, Mod], key: str) -> str:
        m = by_key.get(key.lower())
        if m is not None:
            return m.display_name or m.shown_name
        return module_display_name(key) or key

    def apply_requires(self, key: str, on: bool) -> List[str]:
        """After `key` was set: turn on what it needs, or turn off what needs it. One line per extra change."""
        mods = self._modules()
        by_key: Dict[str, Mod] = {}
        for m in mods:
            by_key.setdefault(m.module_key.lower(), m)
        table = _deps_table(mods)
        enabled = [m.module_key for m in mods if m.enabled]
        me = self._shown_key(by_key, key)
        notes: List[str] = []
        if on:
            for r in deps_to_turn_on(table, key, enabled):
                if r.lower() in by_key:
                    self._set_module_raw(by_key[r.lower()].module_key, True)
                    notes.append(f"{self._shown_key(by_key, r)} turned on ({me} needs it)")
                else:
                    notes.append(f"{me} needs {self._shown_key(by_key, r)}, which is not installed")
        else:
            for d in deps_to_turn_off(table, key, enabled):
                self._set_module_raw(d, False)
                notes.append(f"{self._shown_key(by_key, d)} turned off (it needs {me})")
        return notes

    def dependents_turned_off_by(self, turning_off: List[Mod]) -> List[Mod]:
        mods = self._modules()
        table = _deps_table(mods)
        enabled = [m.module_key for m in mods if m.enabled]
        leaving = [m.module_key for m in turning_off if m is not None and m.is_module]
        out: List[str] = []
        for k in leaving:
            for d in deps_to_turn_off(table, k, enabled):
                if d.lower() not in [x.lower() for x in leaving] and d.lower() not in [x.lower() for x in out]:
                    out.append(d)
        return [next(m for m in mods if m.module_key.lower() == k.lower()) for k in out]

    def set_enabled(self, mod: Mod, on: bool) -> bool:
        """Set a mod to a given state without the Requires rules (bulk paths; True = changed)."""
        if mod is None or not mod.can_switch:
            return False
        if mod.is_module:
            return self._set_module_raw(mod.module_key, on)
        if mod.enabled == on:
            return False
        self.toggle(mod)
        return True

    def bulk_mods(self) -> List[Mod]:
        """What "Disable / Enable all mods" switches. Outfits stay as they are while the game runs (it has their files open)."""
        import shrine_settings  # it imports this module
        running = shrine_settings.is_game_running()
        return [m for m in self.read() if m.can_switch and not (running and m.is_skin)]

    def toggle_pack(self, members: List[Mod], target: bool) -> int:
        """Pack switch with the same Requires rules as one switch; last_dep_changes lists the extras."""
        if any(m is not None and m.is_skin and not m.conflict and m.enabled != target for m in members):
            refuse_while_game_runs("toggling outfit/skin mods")  # before anything else in the pack is switched
        changed = 0
        keys: List[str] = []
        deps: List[str] = []
        for m in [x for x in members if x is not None and x.can_switch]:
            if m.is_module:
                if target and m.opt_in:
                    continue  # B11: opt-in only (a pack switch turned off still turns it off)
                keys.append(m.module_key)
                if self._set_module_raw(m.module_key, target):
                    changed += 1
            elif m.enabled != target:
                self.last_dep_changes = []
                self.toggle(m)
                deps.extend(self.last_dep_changes)
                changed += 1
        for k in keys:
            for d in self.apply_requires(k, target):
                if d not in deps:
                    deps.append(d)
        self.last_dep_changes = deps
        return changed

    def switch_pack(self, pack_id: str, on: bool) -> Tuple[str, str]:
        """The switch of a pack card in both UIs. Returns (activity log line, message)."""
        members = [m for m in self.read() if m.pack_id == pack_id and not m.conflict]
        if not members:
            raise ShrineError("Mod Pack not found.")
        name = members[0].pack_name
        changed = self.toggle_pack(members, on)
        extras = "; ".join(self.last_dep_changes or [])
        return (f"{name} -> {'ON' if on else 'OFF'} ({changed})" + (f"; {extras}" if extras else ""),
                f"{name} turned {'On' if on else 'Off'} ({changed} module{'' if changed == 1 else 's'})." + (f" {extras}." if extras else ""))

    def disarmed_at_start(self, mod: Mod) -> Optional[dict]:
        """A mod that is on but stays off in game until its key is pressed (enabled_at_start=0 in its ini)."""
        if not mod.enabled or mod.conflict:
            return None
        return read_disarmed_at_start_from_ini(self.companion_config_path(mod))

    def enable_at_start(self, mod: Mod) -> str:
        info = self.disarmed_at_start(mod)
        if not info:
            return f"{mod.shown_name} already starts enabled."
        enable_mod_at_start(info["ini_path"], info["section"])
        return f"Set enabled_at_start=1 in {info['ini_name']} — {mod.shown_name} will start active in-game."

    def fix_unmet_requires(self) -> List[str]:
        """Turn on whatever an enabled module still needs ("on wins")."""
        notes: List[str] = []
        for _ in range(8):
            any_change = False
            mods = self._modules()
            by_key: Dict[str, Mod] = {}
            for m in mods:
                by_key.setdefault(m.module_key.lower(), m)
            for m, r, need in unmet_requires(mods):
                if need is None or need.enabled:
                    continue
                if self._set_module_raw(need.module_key, True):
                    any_change = True
                    notes.append(f"{self._shown_key(by_key, r)} turned on ({self._shown_key(by_key, m.module_key)} needs it)")
            if not any_change:
                break
        return notes

    # ---- toggle ------------------------------------------------------------
    def toggle(self, mod: Mod) -> bool:
        # Audit M14: a click asks for the opposite of what the player saw. Re-read the real state first; if the file already
        # holds what was asked (changed in game since the list was read) there is nothing to write.
        seen = mod.enabled
        self.refresh_state(mod)
        if mod.enabled != seen:
            return mod.enabled
        if mod.is_feature:
            if mod.conflict:
                raise ShrineError("Resolve the conflict in the game folder.")
            if not mod.feature_ini_path or not mod.feature_section or not mod.feature_key:
                raise ShrineError("Built-in feature is missing its config mapping.")
            nxt = not mod.enabled
            self._write_feature_ini_key(
                mod.feature_ini_path, mod.feature_section, mod.feature_key, nxt,
                mod.feature_on_value, mod.feature_off_value,
            )
            if is_particle_level_key(mod.feature_section, mod.feature_key):
                pct = particle_amount_for_level(mod.feature_on_value if nxt else mod.feature_off_value)
                self._write_feature_ini_key(mod.feature_ini_path, "ExtraPerf", "ParticleAmount", True, pct, pct)
            if mod.feature_live:
                try:
                    trig = os.path.join(os.path.dirname(mod.feature_ini_path), ".shrine-reload")
                    if not _is_link(trig):
                        tmp = trig + ".tmp-" + uuid.uuid4().hex
                        with open(tmp, "wb") as fh:
                            fh.write(f"section={mod.feature_section}\nkey={mod.feature_key}\n".encode("utf-8"))
                        os.replace(tmp, trig)
                except OSError:
                    pass
            return nxt
        if mod.is_skin or rdb_skins.is_skin_mod_name(mod.name):
            slug = rdb_skins.parse_skin_slug(mod.name)
            if not slug:
                raise ShrineError("Choose a skin with a valid name.")
            refuse_while_game_runs("toggling outfit/skin mods")
            try:
                covered: List[str] = []
                lit = rdb_skins.toggle_skin(self.root, slug, covered)
                self.last_dep_changes = [n + " turned off (same armor)" for n in covered]
                return lit
            except IOError as exc:
                raise ShrineError(str(exc)) from exc
        if mod.is_module or has_module_prefix(mod.name):
            key = mod.module_key or parse_module_name(mod.name) or ""
            if not is_valid_module_key(key):
                raise ShrineError("Choose a module with a valid name.")
            if mod.conflict:
                raise ShrineError("Resolve the conflict in the game folder.")
            nxt = not mod.enabled
            self._set_module_raw(key, nxt)
            # report #304: on = what it needs comes on too; off = what needs it goes off too
            self.last_dep_changes = self.apply_requires(key, nxt)
            return nxt
        active = self._inside(mod.name)
        parked = active + PARKED
        src, dst = (active, parked) if mod.enabled else (parked, active)
        self._regular(src)
        if os.path.lexists(dst) or self._occupied(os.path.basename(dst), os.path.dirname(dst)):
            raise ShrineError("Both filenames are occupied. Resolve the conflict in the game folder.")
        # os.rename would replace on POSIX; the check above plus link() keeps it non-destructive.
        try:
            os.link(src, dst)
        except (OSError, NotImplementedError):
            if os.path.lexists(dst):
                raise ShrineError("Both filenames are occupied. Resolve the conflict in the game folder.")
            os.rename(src, dst)
            return not mod.enabled
        self._unlink_or_undo(src, dst)
        return not mod.enabled

    @staticmethod
    def _unlink_or_undo(src: str, dst: str):
        """Second half of a rename by link(): drop the old name. Another program can hold it for a moment (a virus scanner); if it
        never lets go, the new name is taken back so the mod is never left with both names."""
        for i in range(10):
            try:
                os.unlink(src)
                return
            except OSError as exc:
                last = exc
                time.sleep(0.05 * (i + 1))
        os.unlink(dst)
        raise ShrineError("The file is in use by another program, nothing was changed: " + str(last))

    def companion_config_path(self, mod: Mod) -> Optional[str]:
        if not mod or not mod.name or mod.is_module or has_module_prefix(mod.name):
            return None
        if mod.name.lower().startswith(PLUGIN_PREFIX):
            rel = mod.name[len(PLUGIN_PREFIX):]
            pdir = _named(self.root, "plugins")
            if pdir and os.path.isdir(pdir):
                ini = _named(pdir, os.path.splitext(rel)[0] + ".ini")
                if ini and os.path.isfile(ini) and not _is_link(ini):
                    return ini
            return None
        ini = _named(self.root, os.path.splitext(mod.name)[0] + ".ini")
        if ini and os.path.isfile(ini) and not _is_link(ini):
            return ini
        return None

    def delete(self, mod: Mod, delete_config: bool = False) -> List[str]:
        """Safely remove a mod's binary file(s) from the game folder (never touches links or Nioh3.exe)."""
        if not mod or not mod.name:
            raise ShrineError("Choose a mod to delete.")
        if mod.is_skin or rdb_skins.is_skin_mod_name(mod.name):
            slug = rdb_skins.parse_skin_slug(mod.name)
            if not slug:
                raise ShrineError("Choose a skin with a valid name.")
            refuse_while_game_runs("deleting outfit/skin mods")
            try:
                return rdb_skins.delete_skin(self.root, slug)
            except IOError as exc:
                raise ShrineError(str(exc)) from exc
        removed: List[str] = []

        if mod.is_module or has_module_prefix(mod.name):
            key = mod.module_key or parse_module_name(mod.name) or ""
            if not is_valid_module_key(key) or not mod.files:
                raise ShrineError("Choose a module with a valid name.")
            dll_full = os.path.abspath(forge_layout.at(self.root, mod.files[0]))
            mod_dir = os.path.dirname(dll_full)
            if os.sep not in (forge_layout.rel(self.root, mod_dir) or ""):
                raise ShrineError("Refused unsafe module delete path.")
            if not os.path.isdir(mod_dir) or _is_link(mod_dir):
                raise ShrineError("Module folder is missing or is a link.")
            for cur, dirs, files in os.walk(mod_dir, followlinks=False):
                for n in dirs + files:
                    if _is_link(os.path.join(cur, n)):
                        raise ShrineError("Module folder contains a link and was left alone.")
            _delete_mod_folder(mod_dir)
            removed.append(mod.name)
            try:
                self._write_engine_ini_mod(key, False)
            except Exception:
                pass
            put_back_shader_files(self.root)
            return removed

        active = self._inside(mod.name)
        parked = active + PARKED
        cfg_path = self.companion_config_path(mod) if delete_config else None
        for path, label in ((active, mod.name), (parked, mod.name + PARKED)):
            if os.path.lexists(path):
                if _is_link(path):
                    raise ShrineError("Links are protected and cannot be deleted here.")
                os.unlink(path)
                removed.append(label)
        if not removed:
            raise ShrineError("That mod file was already removed.")
        if cfg_path and os.path.isfile(cfg_path) and not _is_link(cfg_path):
            full_cfg = os.path.abspath(cfg_path)
            cfg_rel = forge_layout.rel(self.root, full_cfg)
            if cfg_rel:
                os.unlink(full_cfg)
                removed.append(cfg_rel.replace("\\", "/"))
        try:
            self.set_title(mod.name, "")
        except Exception:
            pass
        return removed

    # ---- custom names --------------------------------------------------------
    def _names_path(self) -> str:
        return forge_layout.at(self.root, NAMES_FILE)

    def titles(self) -> Dict[str, str]:
        """Custom names keyed by lower-case active filename. Survives on/off renames."""
        p = self._names_path()
        if not os.path.isfile(p) or _is_link(p):
            return {}
        try:
            with open(p, "r", encoding="utf-8") as f:
                raw = json.load(f)
        except (OSError, ValueError):
            return {}
        if not isinstance(raw, dict):
            return {}
        return {str(k).lower(): str(v) for k, v in raw.items() if isinstance(v, str) and v.strip()}

    def set_title(self, mod_name: str, title: str) -> None:
        if has_module_prefix(mod_name):
            if not parse_module_name(mod_name):
                raise ShrineError("Choose a module with a valid name.")
        else:
            self._inside(mod_name)  # .asi names and plugins/<file>.dll names (TASK #197602)
        title = " ".join((title or "").split())[:80]
        p = self._names_path()
        if _is_link(p):
            raise ShrineError("The names file is a link. It was left alone.")
        names = {}
        if os.path.isfile(p):
            try:
                with open(p, "r", encoding="utf-8") as f:
                    names = json.load(f)
                if not isinstance(names, dict):
                    names = {}
            except (OSError, ValueError):
                names = {}
        gone = {mod_name.lower(), before_move(mod_name).lower()}
        names = {k: v for k, v in names.items() if str(k).lower() not in gone}
        if title:
            names[mod_name] = title
        tmp = forge_layout.at(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
        try:
            with open(tmp, "w", encoding="utf-8") as f:
                json.dump(dict(sorted(names.items(), key=lambda kv: kv[0].lower())), f,
                          ensure_ascii=False, indent=2)
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, p)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)

    # ---- import ------------------------------------------------------------
    def import_mod(self, source: str, limit: int = MAX_BYTES) -> str:
        self.last_note = ""
        if os.path.isdir(source):
            if _is_link(source):
                raise ShrineError("Links are not imported.")
            if not skill_pack_dir(source):
                raise ShrineError("Choose a regular file. Links and folders are protected.")
            self.last_note = self.import_skill_pack(source, limit)
            return SKILL.stem + ".asi"
        self._regular(source)
        with open(source, "rb") as fin:
            if not _ends(source, ".zip"):
                return self._store(os.path.basename(source), fin, os.fstat(fin.fileno()).st_size, limit)
            try:
                zf = zipfile.ZipFile(fin)
            except zipfile.BadZipFile:
                raise ShrineError("That ZIP could not be read.")
            with zf:
                files = [i for i in zf.infolist() if not i.is_dir() and os.path.basename(i.filename)]
                if len(files) == 1 and _ends(files[0].filename, MOD_EXT):
                    only = files[0]
                    with zf.open(only) as stream:
                        return self._store(os.path.basename(only.filename.replace("\\", "/")),
                                           stream, only.file_size, limit)
        if self._zip_is_skill_pack(source, limit):
            self.last_note = self.import_skill_pack(source, limit)
            return SKILL.stem + ".asi"
        raise ShrineError("This ZIP needs manual setup. Install its files using the mod "
                          "author's instructions, then refresh the library.")

    def import_skill_pack(self, source: str, limit: int = MAX_BYTES, soft: Optional[List[str]] = None) -> str:
        """Fresh install or update of the Skill Mod drop (same rules as Library.cs ImportSkillPack).

        Every file of the drop is mirrored next to Nioh3.exe: an existing Nioh3SkillMod.asi is updated in place
        keeping its on/off state, replaced files go to shrine-import-backup-<time>/, the player's own
        SkillMod*.yaml / .ini edits are kept, and only one ASI loader is ever kept. Returns the status sentence."""
        if soft is None:
            soft = []
        owned = None
        try:
            root = source
            if os.path.isfile(source):
                # Keep the extract beside the game folder, not inside it.
                owned = os.path.join(os.path.dirname(self.root), ".shrine-pack-" + uuid.uuid4().hex)
                os.makedirs(owned)
                _extract_zip(source, owned, limit)
                root = owned
            pack = _skill_root(root)
            if pack is None:
                raise ShrineError(mod_catalog.NAMES["texts"]["noSkillDrop"])
            outside = os.path.abspath(pack)
            game = os.path.abspath(self.root)
            if outside == game or outside.startswith(game + os.sep) or game.startswith(outside + os.sep):
                raise ShrineError("Drop the mod from outside the game folder.")
            asi = _named(pack, SKILL.stem + ".asi")
            loader = _named(pack, "dinput8.dll")
            data = _named(pack, SKILL.dir)
            if not asi or not loader:
                raise ShrineError(mod_catalog.NAMES["texts"]["noSkillDrop"])
            if (os.path.getsize(asi) > limit or os.path.getsize(loader) > limit
                    or os.path.getsize(asi) == 0 or os.path.getsize(loader) == 0):
                raise ShrineError("Choose a mod between 1 byte and 256 MB.")
            if not _is_ual(_read_limited(loader)):
                raise ShrineError(mod_catalog.NAMES["texts"]["noSkillDrop"])
            had_skill = bool(self._occupied(SKILL.stem + ".asi") or self._occupied(SKILL.stem + ".asi" + PARKED))
            was_on = bool(self._occupied(SKILL.stem + ".asi"))
            dest_name = self._loader_dest()  # None = an ASI loader is already there and is kept
            mirrored = self._mirror(pack, _list_files(pack), "", SKILL.dir, soft, [])
            if had_skill:
                return (f"{SKILL.name} updated in place (still {'on' if was_on else 'off'}). {mirrored}"
                        + (" Kept your ASI loader." if dest_name is None else f" The loader is {dest_name}."))
            if dest_name is None:
                kept = scan_ual_loaders(self.root)
                return (SKILL.name + " brought in, off until you turn it on. Kept the ASI loader already named "
                        + (kept[0] if kept else "dinput8.dll") + ".")
            if dest_name.lower() == "dinput8.dll":
                return SKILL.name + " brought in, off until you turn it on. The loader is dinput8.dll."
            return SKILL.name + " brought in, off until you turn it on. The loader is " + dest_name + ". The existing dinput8.dll was kept."
        finally:
            if owned:
                _delete_created(owned)

    def _loader_dest(self) -> Optional[str]:
        # One Ultimate ASI Loader only: any copy already at dinput8/winmm/version (any version) loads the new .asi too.
        # A second copy loads every .asi twice (the "Two ASI loaders" clash).
        if scan_ual_loaders(self.root):
            return None
        dinput = self._root_file("dinput8.dll")
        if dinput is None:
            return "dinput8.dll"
        for name in ("winmm.dll", "version.dll"):
            if self._root_file(name) is None:
                return name
        raise ShrineError("dinput8.dll, winmm.dll, and version.dll are already in the folder. The existing files were kept.")

    def _root_file(self, name: str) -> Optional[str]:
        found = _named(self.root, name)
        if found and os.path.isdir(found):
            return found
        return found

    def _zip_is_skill_pack(self, source: str, limit: int) -> bool:
        probe = os.path.join(os.path.dirname(self.root), ".shrine-probe-" + uuid.uuid4().hex)
        try:
            os.makedirs(probe)
            _extract_zip(source, probe, limit)
            return _skill_root(probe) is not None
        except (OSError, zipfile.BadZipFile, ShrineError):
            return False
        finally:
            _delete_created(probe)

    def _taken(self, name: str) -> bool:
        return bool(self._occupied(name) or self._occupied(name + PARKED))

    def _store(self, name: str, fin, length: int, limit: int) -> str:
        active = self._inside(name)
        parked = active + PARKED
        if self._taken(name):
            raise ShrineError(name + " already exists. The existing mod was kept.")
        if limit <= 0 or limit > MAX_BYTES or length > limit or length == 0:
            raise ShrineError("Choose a mod between 1 byte and 256 MB.")
        tmp = forge_layout.at(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
        try:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
            with os.fdopen(fd, "wb") as fout:
                got = 0
                while True:
                    chunk = fin.read(81920)
                    if not chunk:
                        break
                    got += len(chunk)
                    if got > limit or (length >= 0 and got > length):
                        raise ShrineError("The mod is larger than it claimed.")
                    fout.write(chunk)
                if got == 0:
                    raise ShrineError("Choose a mod between 1 byte and 256 MB.")
                if length >= 0 and got != length:
                    raise ShrineError("Incomplete mod file.")
                fout.flush()
                os.fsync(fout.fileno())
            if self._taken(name):
                raise ShrineError(name + " already exists. The existing mod was kept.")
            try:
                os.link(tmp, parked)  # fails instead of replacing if something appeared
            except FileExistsError:
                raise ShrineError(name + " already exists. The existing mod was kept.")
            except (OSError, NotImplementedError):
                os.rename(tmp, parked)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)
        return name

    def import_proxy_mod_pack(self, source: str, limit: int = MAX_BYTES) -> tuple:
        """Auto-convert standalone non-UAL dinput8.dll proxy mod (e.g. Cancel Mod, nioh3fps) to <name>.asi.shrine-off."""
        owned = None
        try:
            root = source
            if os.path.isfile(source) and _ends(source, ".zip"):
                owned = os.path.join(os.path.dirname(self.root), ".shrine-proxy-" + uuid.uuid4().hex)
                os.makedirs(owned)
                _extract_zip(source, owned, limit)
                root = owned
            pack = proxy_mod_pack_dir(root)
            if pack is None:
                raise ShrineError("That folder or zip is not a standalone dinput8 proxy mod.")
            outside = os.path.abspath(pack)
            game = os.path.abspath(self.root)
            if outside == game or outside.startswith(game + os.sep):
                raise ShrineError("Drop the mod from outside the game folder.")
            dll = _named(pack, "dinput8.dll")
            if not dll:
                raise ShrineError("That folder or zip is not a standalone dinput8 proxy mod.")
            with open(dll, "rb") as fh:
                dll_bytes = fh.read()
            if not dll_bytes or len(dll_bytes) > limit:
                raise ShrineError("Choose a mod between 1 byte and 256 MB.")
            if _is_ual(dll_bytes) or _is_graphics_proxy(dll_bytes):
                raise ShrineError("That dinput8.dll is a loader or graphics overlay, not a standalone proxy mod.")
            inis = sorted(
                os.path.join(pack, n) for n in os.listdir(pack)
                if _ends(n, ".ini") and n.lower() != "dinput8.ini"
                and os.path.isfile(os.path.join(pack, n)) and not _is_link(os.path.join(pack, n))
            )
            if len(inis) == 1:
                raw_stem = os.path.splitext(os.path.basename(inis[0]))[0]
            else:
                raw_stem = os.path.splitext(os.path.basename(source.rstrip("\\/")))[0]
            if not raw_stem or raw_stem.lower() in ("dist", "dinput8"):
                raw_stem = os.path.splitext(os.path.basename(inis[0]))[0] if inis else "ProxyMod"
            clean_stem = re.sub(r"[^A-Za-z0-9._-]+", "_", raw_stem).strip("_. ") or "ProxyMod"
            asi_name = clean_stem + ".asi"
            validate_name(asi_name)
            if self._taken(asi_name):
                raise ShrineError(asi_name + " already exists. The existing mod was kept.")
            _write_new(os.path.join(self.root, asi_name + PARKED), dll_bytes)
            copied = 0
            disarmed_hint = None
            for ini in inis:
                ini_name = os.path.basename(ini)
                dst = os.path.join(self.root, ini_name)
                if not os.path.lexists(dst) and not self._occupied(ini_name):
                    with open(ini, "rb") as fh:
                        _write_new(dst, fh.read())
                    copied += 1
                if disarmed_hint is None and os.path.isfile(dst):
                    disarmed_hint = read_disarmed_at_start_from_ini(dst)
            extra = f", copied {copied} config file{'s' if copied != 1 else ''}" if copied else ""
            dis_note = (
                f" Note: {disarmed_hint['ini_name']} starts disarmed in-game (enabled_at_start=0) "
                f"until you press {disarmed_hint['hotkey_label']} — flip it on the mod card or in Settings."
                if disarmed_hint else ""
            )
            note = (f"Auto-converted standalone dinput8.dll into {asi_name} "
                    f"(off until you turn it on; your dinput8.dll loader stayed untouched{extra}).{dis_note}")
            return asi_name, note
        finally:
            if owned:
                _delete_created(owned)

    def import_plugin_pack(self, source: str, limit: int = MAX_BYTES) -> tuple:
        """Auto-route plugins/*.dll pack (e.g. ModSuite) into plugins/ parked .shrine-off."""
        owned = None
        try:
            root = source
            if os.path.isfile(source) and _ends(source, ".zip"):
                owned = os.path.join(os.path.dirname(self.root), ".shrine-plug-" + uuid.uuid4().hex)
                os.makedirs(owned)
                _extract_zip(source, owned, limit)
                root = owned
            plug_src = plugin_pack_dir(root)
            if plug_src is None:
                raise ShrineError("That folder or zip does not contain plugin DLLs.")
            dst_plug = os.path.join(self.root, "plugins")
            os.makedirs(dst_plug, exist_ok=True)
            installed: List[str] = []
            copied = 0
            for name in sorted(os.listdir(plug_src), key=str.lower):
                src = os.path.join(plug_src, name)
                if not os.path.isfile(src) or _is_link(src):
                    continue
                if _ends(name, ".dll"):
                    if not _is_safe_dll_name(name):
                        continue
                    with open(src, "rb") as fh:
                        blob = fh.read()
                    if not blob or len(blob) > limit or _is_ual(blob) or _is_graphics_proxy(blob):
                        continue
                    if _named(dst_plug, name) or _named(dst_plug, name + PARKED):
                        continue
                    _write_new(os.path.join(dst_plug, name + PARKED), blob)
                    installed.append(PLUGIN_PREFIX + name)
                elif _ends(name, ".ini") or _ends(name, ".json"):
                    if not _named(dst_plug, name):
                        with open(src, "rb") as fh:
                            _write_new(os.path.join(dst_plug, name), fh.read())
                        copied += 1
            if not installed:
                raise ShrineError("All plugins in this pack are already installed (existing files kept).")
            note = (f"Installed {len(installed)} plugin{'s' if len(installed) != 1 else ''} into plugins/ "
                    f"({', '.join(installed)}; off until you turn them on).")
            return installed, note
        finally:
            if owned:
                _delete_created(owned)

    def _zip_is_proxy_mod_pack(self, source: str, limit: int) -> bool:
        probe = os.path.join(os.path.dirname(self.root), ".shrine-pprobe-" + uuid.uuid4().hex)
        try:
            os.makedirs(probe)
            _extract_zip(source, probe, limit)
            return proxy_mod_pack_dir(probe) is not None
        except (OSError, zipfile.BadZipFile, ShrineError):
            return False
        finally:
            _delete_created(probe)

    def _zip_is_plugin_pack(self, source: str, limit: int) -> bool:
        probe = os.path.join(os.path.dirname(self.root), ".shrine-plprobe-" + uuid.uuid4().hex)
        try:
            os.makedirs(probe)
            _extract_zip(source, probe, limit)
            return plugin_pack_dir(probe) is not None
        except (OSError, zipfile.BadZipFile, ShrineError):
            return False
        finally:
            _delete_created(probe)

    def import_graphics_overlay_pack(self, source: str, auto_fix_loader: bool = True, limit: int = MAX_BYTES) -> tuple:
        """Auto-import ReShade / OptiScaler / RenoDX overlays, chaining ReShade -> ReShade64.dll when OptiScaler owns dxgi.dll."""
        owned = None
        try:
            root = source
            if os.path.isfile(source) and _ends(source, ".zip"):
                owned = os.path.join(os.path.dirname(self.root), ".shrine-gfx-" + uuid.uuid4().hex)
                os.makedirs(owned)
                _extract_zip(source, owned, limit)
                root = owned
            pack = graphics_overlay_pack_dir(root)
            if pack is None:
                raise ShrineError("That item is not a ReShade, OptiScaler, or RenoDX overlay.")
            single = owned is None and os.path.isfile(source)
            src_files = [os.path.abspath(source)] if single else [os.path.join(pack, n) for n in sorted(os.listdir(pack), key=str.lower)]
            installed, notes = [], []
            for f in src_files:
                if not os.path.isfile(f) or _is_link(f):
                    continue
                name = os.path.basename(f)
                if name.lower() == "dinput8.dll":
                    continue
                if _ends(name, ".dll"):
                    with open(f, "rb") as fh:
                        blob = fh.read()
                    if not blob or len(blob) > limit or _is_ual(blob):
                        continue
                    is_rs = any(k in blob for k in (b"reshade.me", b"ReShade64", "ReShade".encode("utf-16-le")))
                    is_op = b"OptiScaler" in blob
                    target_name = name
                    ex_dxgi = _named(self.root, "dxgi.dll")
                    if name.lower() == "dxgi.dll" and ex_dxgi and os.path.isfile(ex_dxgi) and not _is_link(ex_dxgi):
                        ex_b = _read_limited(ex_dxgi)
                        ex_op = b"OptiScaler" in ex_b
                        ex_rs = any(k in ex_b for k in (b"reshade.me", b"ReShade64", "ReShade".encode("utf-16-le")))
                        if is_rs and ex_op and auto_fix_loader:
                            target_name = "ReShade64.dll"
                            notes.append("OptiScaler owns dxgi.dll — auto-chained ReShade as ReShade64.dll")
                        elif is_op and ex_rs and auto_fix_loader and not _named(self.root, "ReShade64.dll"):
                            os.replace(ex_dxgi, os.path.join(self.root, "ReShade64.dll"))
                            target_name = "dxgi.dll"
                            notes.append("Moved existing ReShade dxgi.dll -> ReShade64.dll so OptiScaler can own dxgi.dll")
                    dst = os.path.join(self.root, target_name)
                    if not os.path.lexists(dst) and not self._occupied(target_name):
                        _write_new(dst, blob)
                        installed.append(target_name)
                elif _ends(name, ".addon") or _ends(name, ".addon64") or _ends(name, ".ini"):
                    dst = os.path.join(self.root, name)
                    if not os.path.lexists(dst) and not self._occupied(name):
                        with open(f, "rb") as fh:
                            _write_new(dst, fh.read())
                        installed.append(name)
            if not installed:
                raise ShrineError("Those overlay files are already installed (existing files kept).")
            note = ("; ".join(notes) + f" ({len(installed)} file(s)).") if notes else f"Installed overlay ({', '.join(installed)})."
            return installed, note
        finally:
            if owned:
                _delete_created(owned)

    def _zip_is_graphics_overlay_pack(self, source: str, limit: int) -> bool:
        probe = os.path.join(os.path.dirname(self.root), ".shrine-gprobe-" + uuid.uuid4().hex)
        try:
            os.makedirs(probe)
            _extract_zip(source, probe, limit)
            return graphics_overlay_pack_dir(probe) is not None
        except (OSError, zipfile.BadZipFile, ShrineError):
            return False
        finally:
            _delete_created(probe)

    # ---- drop of any layout (same rules as DropImport.cs) -------------------
    def import_paths(self, paths: List[str], auto_fix_loader: bool = True):
        """Drop handler core: returns (imported names, error strings).

        Same routing as Library.ImportDrop (DropImport.cs): skins, Skill Mod, proxy, overlay and plugin packs keep
        their importers; a lone .asi (or a zip holding just one) is parked; ANY other file type or layout is
        mirrored into the game folder. Errors are only safety refusals; soft notes go to self.soft_notes. Combo trials are
        no mods: they are in self.trials_added, and with_trials() has the words about them."""
        self.pack_notes = []
        self.soft_notes = []
        ok, errors = [], []
        handled_dirs = set()
        items, staged = self._group_selection(self._take_trials(list(paths), errors))
        try:
            for p in items:
                try:
                    if os.path.isfile(p) and _ends(p, ".ini") and os.path.dirname(os.path.abspath(p)) in handled_dirs:
                        continue
                    if rdb_skins.is_yumia_injector_tool(p):
                        self.pack_notes.append("You don't need yumia_mod_insert_into_rdb.exe — Mod Forge patches Nioh 3's RDB natively! Drop the outfit .zip/.rar/.7z or folder instead.")
                        continue
                    if rdb_skins.looks_like_skin_pack(p):
                        rec, note = rdb_skins.import_skin(self.root, p)
                        ok.append(rdb_skins.SKIN_PREFIX + rec.slug)
                        self.pack_notes.append(note)
                        if os.path.isfile(p):
                            handled_dirs.add(os.path.dirname(os.path.abspath(p)))
                        continue
                    kept = rdb_skins.take_older_outfit(self.root, p)
                    if kept:
                        ok.append(rdb_skins.SKIN_PREFIX + kept.slug)
                        self.pack_notes.append(f"{kept.display_name} (Nioh 1 outfit): {outfit_origin.WHY_KEPT}")
                        continue
                    if skill_pack_dir(p) or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_skill_pack(p, MAX_BYTES)):
                        if not auto_fix_loader:
                            errors.append(os.path.basename(p) + " - Auto-fix ASI / dinput8 is Off (turn it On to auto-configure Skill Mod loader DLLs).")
                            continue
                        self.pack_notes.append(self.import_skill_pack(p, MAX_BYTES, self.soft_notes))
                        ok.append(SKILL.stem + ".asi")
                        continue
                    if self._import_known_pack(p, auto_fix_loader, ok, errors, handled_dirs):
                        continue
                    if _is_single_asi_drop(p):
                        ok.append(self.import_mod(p))
                        continue
                    added: List[str] = []
                    self.pack_notes.append(self.import_loose(p, self.soft_notes, added))
                    ok.extend(added or [os.path.basename(p.rstrip("\\/"))])
                except (ShrineError, OSError) as e:
                    errors.append(os.path.basename(p.rstrip("\\/")) + " - " + str(e))
        finally:
            if staged:
                _delete_created(staged)
        return ok, errors

    # ---- combo trials (TrialFiles.cs: the same) -----------------------------
    def _take_trials(self, paths: List[str], errors: List[str]) -> List[str]:
        """The trials of a drop go to the mod that plays them; returns the rest of the drop."""
        self.trials_added, self.trial_note = [], ""
        rest, mod, title = [], None, ""
        for p in paths:
            data = trial_files.read(p)
            if data is None:
                rest.append(p)
                continue
            try:
                trial = trial_files.check(data)
                mod = mod or next((m for m in self.read() if is_trials_mod(m)), None)
                if mod is None:
                    raise ShrineError("This is a combo trial, but " + trial_files.SHOWN + " is not installed. Install that mod first, then add the file again.")
                self.trials_added.append(trial_files.add(self.trials_dir(mod), p, data, trial))
                title = trial.title
            except OSError as e:
                errors.append(os.path.basename(p) + " - " + str(e))
        n = len(self.trials_added)
        if n:
            self.trial_note = (f'Added the combo "{title}" to {trial_files.SHOWN} ({self.trials_added[0]}).' if n == 1 else
                               f"Added {n} combos to {trial_files.SHOWN}: " + ", ".join(self.trials_added[:10]) + (", ..." if n > 10 else "") + ".") \
                + (f" In the game: {trial_files.SHOWN} tab, page Trials. No restart needed." if mod.enabled else
                   f" {trial_files.SHOWN} is off: turn it on to play " + ("it." if n == 1 else "them."))
        if rest and all(p and _ends(p, ".txt") and os.path.isfile(p) for p in rest):
            self.soft_notes.append(os.path.basename(rest[0]) + " is not a combo trial, so it is treated like any other file." if len(rest) == 1 else
                                   f"None of the other {len(rest)} text files is a combo trial, so they are treated like any other files.")
        return rest

    def with_trials(self, about_mods: str, mods: int) -> str:
        """The sentence about the mods of the last drop, with the one about its trials."""
        note = getattr(self, "trial_note", "")
        return about_mods if not note else note if not mods else about_mods + " " + note

    def trials_dir(self, mod: Mod) -> str:
        """Beside the mod's DLL, where it looks for them. Made when it is not there yet, as the mod does with its first recording."""
        folder = os.path.join(forge_layout.at(self.root, mod.name), TRIALS_FOLDER)
        _ensure_inside_root(self.root, folder, "The path leaves the game folder.")
        os.makedirs(folder, exist_ok=True)
        return folder

    def _group_selection(self, paths: List[str]):
        """Several items picked from one extracted folder are one mod: stage them together (DropImport.cs GroupSelection)."""
        if len(paths) < 2:
            return paths, None
        try:
            full = [os.path.abspath(p.rstrip("\\/")) for p in paths]
        except (TypeError, ValueError):
            return paths, None
        parent = os.path.dirname(full[0])
        if not parent or any(os.path.normcase(os.path.dirname(p)) != os.path.normcase(parent) for p in full):
            return paths, None
        if _at_or_under(parent, self.root) or _at_or_under(self.root, parent) or _at_or_under(parent, str(forge_layout.of(self.root).mods)):
            return paths, None
        if any(_is_link(p) or not os.path.exists(p) for p in full):
            return paths, None
        loose = any(os.path.isfile(p) and not _ends(p, MOD_EXT) and not rdb_skins.is_supported_archive(p)
                    and not rdb_skins.is_yumia_injector_tool(p) for p in full)
        if not loose:
            return paths, None
        staged = os.path.join(os.path.dirname(self.root), ".shrine-sel-" + uuid.uuid4().hex)
        folder = os.path.basename(parent) or "Selection"
        if any(c in BAD_CHARS for c in folder):
            folder = "Selection"
        inner = os.path.join(staged, folder)
        try:
            os.makedirs(inner)
            for p in full:
                dest = os.path.join(inner, os.path.basename(p))
                if os.path.isdir(p):
                    _copy_tree(p, dest, MAX_BYTES)
                    continue
                if os.path.getsize(p) > MAX_BYTES:
                    raise ShrineError("Choose a mod between 1 byte and 256 MB.")
                with open(p, "rb") as fh:
                    _write_new(dest, fh.read())
        except (OSError, ShrineError):
            _delete_created(staged)
            return paths, None
        return [inner], staged

    def import_loose(self, source: str, soft: Optional[List[str]] = None, added: Optional[List[str]] = None) -> str:
        """Mirror any drop into the game folder (DropImport.cs ImportLoose). Returns the summary sentence.

        An archive's top level is the game folder (lone wrapper folders around game-root files are stripped).
        A dropped folder holding game-root files is the game folder too; any other folder lands as itself.
        A lone file goes to the game folder."""
        if soft is None:
            soft = []
        if not source or not str(source).strip():
            raise ShrineError("Drop a mod file.")
        path = os.path.abspath(str(source).rstrip("\\/"))
        if _is_link(path):
            raise ShrineError("Links are not imported.")
        if _at_or_under(path, self.root) or _at_or_under(self.root, path) or _at_or_under(path, str(forge_layout.of(self.root).mods)):
            raise ShrineError("Drop the mod from outside the game folder.")
        label = os.path.basename(path)
        owned = None
        try:
            prefix = ""
            if os.path.isfile(path):
                if rdb_skins.is_supported_archive(path):
                    owned = os.path.join(os.path.dirname(self.root), ".shrine-loose-" + uuid.uuid4().hex)
                    try:
                        rdb_skins.extract_archive_safe(path, owned)
                    except (OSError, zipfile.BadZipFile) as error:
                        raise ShrineError(str(error)) from error
                    base = _unwrap_to_game_root(owned)
                    files = _list_files(base)
                else:
                    base = os.path.dirname(path)
                    files = [path]
            elif os.path.isdir(path):
                unwrapped = _unwrap_to_game_root(path)
                if _has_game_root_marker(unwrapped):
                    base = unwrapped
                else:
                    base, prefix = path, os.path.basename(path)
                files = _list_files(base)
            else:
                raise ShrineError("Drop a mod file.")
            return self._mirror(base, files, prefix, label, soft, added if added is not None else [])
        finally:
            if owned:
                _delete_created(owned)

    # A drop whose mods/ folder holds no module (manifest.ini / .dll) is for the Loose File Loader, which reads <game>/mods itself.
    _loose_mods = False

    def _ci_dest(self, dest_rel: str) -> Optional[str]:
        """Pack-relative path -> real path under the game folder (case-insensitive like Proton), or None if unsafe."""
        parts = dest_rel.split("/")
        for part in parts:
            if (not part or part in (".", "..") or any(c in BAD_CHARS for c in part)
                    or part.endswith(".") or part.endswith(" ") or _RESERVED_PART.match(part)):
                return None
        cur = self.root
        for i, part in enumerate(parts):
            if i == 0 and not (self._loose_mods and part.lower() == "mods"):
                where = forge_layout.top(self.root, part, len(parts) == 1)
                nxt = _entry(*where) or os.path.join(*where)
            else:
                nxt = (_entry(cur, part) if os.path.isdir(cur) else None) or os.path.join(cur, part)
            if i < len(parts) - 1 and _is_link(nxt):
                return None
            cur = nxt
        full = os.path.abspath(cur)
        return full if forge_layout.rel(self.root, full) not in (None, ".") else None

    def _mirror(self, base: str, files: List[str], prefix: str, label: str, soft: List[str], added_switchable: List[str]) -> str:
        rels = [(prefix + "/" if prefix else "") + os.path.relpath(f, base).replace("\\", "/").lower() for f in files]
        self._loose_mods = not any(r.lower().startswith("mods/") and r.endswith(("/" + MANIFEST_FILE.lower(), ".dll")) for r in rels)
        j = _MirrorJournal(forge_layout.at(self.root, IMPORT_BACKUP_PREFIX + time.strftime("%Y%m%d-%H%M%S")))
        if os.path.exists(j.backup_dir):
            j.backup_dir += "-" + uuid.uuid4().hex[:6]
        counts = {"added": 0, "updated": 0, "same": 0, "kept": 0}
        skipped: List[str] = []
        kept_names: List[str] = []
        unknown: Dict[str, int] = {}
        programs = set()
        moved_up: List[str] = []
        total = 0
        try:
            for f in files:
                rel = os.path.relpath(f, base).replace("\\", "/")
                if rel.startswith("../") or rel == ".." or _is_junk_rel(rel):
                    continue
                if _is_link(f):
                    skipped.append(rel + " (link)")
                    continue
                size = os.path.getsize(f)
                if size > MAX_BYTES:
                    skipped.append(rel + " (over 256 MB)")
                    continue
                total += size
                if total > MAX_DROP_BYTES:
                    raise ShrineError("That drop is larger than 4 GB. It does not look like one mod.")
                dest_rel = rel if not prefix else prefix + "/" + rel
                res, why = self._place_file(f, dest_rel, j, soft, added_switchable, moved_up)
                if res in counts:
                    counts[res] += 1
                    if res == "kept":
                        kept_names.append(dest_rel)
                else:
                    skipped.append(f"{dest_rel} ({why})")
                if res in ("added", "updated"):
                    ext = os.path.splitext(f)[1].lower()
                    if ext in PROGRAM_TYPES:
                        programs.add(ext)
                    elif ext not in KNOWN_TYPES:
                        key = ext or "(no extension)"
                        unknown[key] = unknown.get(key, 0) + 1
            if not any(counts.values()):
                raise ShrineError(("Nothing in it could be placed safely: " + skipped[0] + ".") if skipped else "It has no files.")
        except BaseException:
            j.rollback()
            raise
        if unknown:
            soft.append(f"{label}: copied file types Mod Forge has no special handling for, laid out as in the pack ("
                        + ", ".join(k + (f" ×{v}" if v > 1 else "") for k, v in sorted(unknown.items())) + ").")
        if programs:
            soft.append(f"{label}: includes program/script files ({', '.join(sorted(programs))}). They were copied only; Mod Forge never runs them.")
        if moved_up:
            soft.append(f"{label}: {', '.join(moved_up)} placed next to Nioh3.exe so it can be switched on here.")
        if kept_names:
            soft.append(f"{label}: kept your existing {_shorten(kept_names)} (the pack's copy was not applied).")
        if skipped:
            soft.append(f"{label}: left out {_shorten(skipped)}.")
        parts = []
        if counts["added"]:
            parts.append(f"{counts['added']} new file{'s' if counts['added'] != 1 else ''}")
        if counts["updated"]:
            parts.append(f"{counts['updated']} updated (old copies in {os.path.basename(j.backup_dir)})")
        if counts["same"]:
            parts.append(f"{counts['same']} already up to date")
        if counts["kept"]:
            parts.append(f"{counts['kept']} of your own kept")
        sentence = "Placed in the game folder: " + ", ".join(parts) + "."
        if added_switchable:
            sentence += " New mods start off until you turn them on."
        return sentence

    def _place_file(self, src: str, dest_rel: str, j: "_MirrorJournal", soft: List[str],
                    added_switchable: List[str], moved_up: List[str]):
        name = dest_rel.rsplit("/", 1)[-1]
        dir_rel = dest_rel[: -len(name) - 1] if len(dest_rel) > len(name) else ""
        ext = os.path.splitext(name)[1].lower()
        if ext == MOD_EXT.lower():
            try:
                validate_name(name)
            except ShrineError:
                return "skipped", "not a valid .asi name"
            res, why = self._place_switchable(src, self.root, name, name, j)
            if res == "added":
                added_switchable.append(name)
            if res in ("added", "updated") and dir_rel:
                moved_up.append(dest_rel)
            return res, why
        dest = self._ci_dest(dest_rel)
        if dest is None:
            return "skipped", "path leaves the game folder"
        if not dir_rel and ext == ".dll" and name.lower() in UAL_NAMES:
            blob = _read_limited(src, MAX_BYTES)
            if _is_ual(blob):
                return self._place_loader(blob, j, soft)
        if dir_rel.lower() == "plugins" and ext == ".dll":
            if not _is_safe_dll_name(name):
                return "skipped", "not a valid plugin name"
            if _is_ual(_read_limited(src, MAX_BYTES)):
                return "skipped", "a second ASI loader is not needed"
            pdir = os.path.dirname(dest)
            res, why = self._place_switchable(src, pdir, name, dest_rel, j)
            if res == "added":
                added_switchable.append(PLUGIN_PREFIX + name)
            return res, why
        return self._place_generic(src, dest, dest_rel, j)

    def _place_loader(self, blob: bytes, j: "_MirrorJournal", soft: List[str]):
        if j.loader_placed:
            return "same", None
        if scan_ual_loaders(self.root):
            j.loader_placed = "kept"
            return "same", None  # any UAL version loads the new .asi; a second copy would load every .asi twice
        try:
            dest_name = self._loader_dest()
        except ShrineError as e:
            return "skipped", str(e)
        if dest_name is None:
            return "same", None
        target = os.path.join(self.root, dest_name)
        _write_new(target, blob)
        j.created.append(target)
        j.loader_placed = dest_name
        if dest_name.lower() != "dinput8.dll":
            soft.append(f"The pack's ASI loader was placed as {dest_name} because dinput8.dll belongs to another mod (kept as is).")
        return "added", None

    def _place_switchable(self, src: str, directory: str, name: str, dest_rel: str, j: "_MirrorJournal"):
        """.asi / plugins/*.dll: new ones land off; an existing one is updated in place and keeps its on/off state."""
        on = _named(directory, name) if os.path.isdir(directory) else None
        off = _named(directory, name + PARKED) if os.path.isdir(directory) else None
        if (on and os.path.isdir(on)) or (off and os.path.isdir(off)):
            return "skipped", "a folder has that name"
        if on and off:
            return "skipped", "both the on and off copies exist; resolve that conflict first"
        if not on and not off:
            parked = os.path.join(directory, name + PARKED)
            j.ensure_dir(directory)
            with open(src, "rb") as fh:
                _write_new(parked, fh.read())
            j.created.append(parked)
            return "added", None
        target = on or off
        if _is_link(target):
            return "skipped", "link left alone"
        if filecmp.cmp(src, target, shallow=False):
            return "same", None
        j.backup(target, dest_rel + ("" if on else PARKED))
        with open(src, "rb") as fh:
            _write_new(target, fh.read())
        j.created.append(target)
        return "updated", None

    def _place_generic(self, src: str, dest: str, dest_rel: str, j: "_MirrorJournal"):
        name = os.path.basename(dest)
        ext = os.path.splitext(name)[1].lower()
        if os.path.isdir(dest):
            return "skipped", "a folder has that name"
        if not os.path.lexists(dest):
            if name.lower() == GAME_EXE.lower():
                return "skipped", f"the game's {GAME_EXE} is never replaced"
            j.ensure_dir(os.path.dirname(dest))
            with open(src, "rb") as fh:
                _write_new(dest, fh.read())
            j.created.append(dest)
            return "added", None
        if _is_link(dest):
            return "skipped", "link left alone"
        if filecmp.cmp(src, dest, shallow=False):
            return "same", None
        root_level = os.path.normcase(os.path.dirname(dest)) == os.path.normcase(os.path.abspath(self.root))
        if name.lower() == GAME_EXE.lower() or (root_level and ext == ".exe"):
            return "skipped", f"the game's {name} is never replaced"
        if root_level and name.lower() in ROOT_LOADER_NAMES:
            return "kept", None  # another mod's loader/proxy stays
        if ext in KEEP_EXISTING_TYPES and "default" not in name.lower():
            return "kept", None
        j.backup(dest, dest_rel)
        with open(src, "rb") as fh:
            _write_new(dest, fh.read())
        j.created.append(dest)
        return "updated", None

    def _import_known_pack(self, p: str, auto_fix_loader: bool, ok: List[str], errors: List[str], handled_dirs: set) -> bool:
        """Proxy / overlay / plugin packs. True when p was one of them (handled or refused)."""
        if proxy_mod_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_proxy_mod_pack(p, MAX_BYTES)):
            if not auto_fix_loader:
                errors.append(os.path.basename(p) + " - Auto-fix ASI / dinput8 is Off (turn it On to convert standalone dinput8.dll to .asi).")
                return True
            asi_name, note = self.import_proxy_mod_pack(p)
            ok.append(asi_name)
            self.pack_notes.append(note)
            if os.path.isfile(p):
                handled_dirs.add(os.path.dirname(os.path.abspath(p)))
            return True
        if graphics_overlay_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_graphics_overlay_pack(p, MAX_BYTES)):
            installed, note = self.import_graphics_overlay_pack(p, auto_fix_loader=auto_fix_loader)
            ok.extend(installed)
            self.pack_notes.append(note)
            if os.path.isfile(p):
                handled_dirs.add(os.path.dirname(os.path.abspath(p)))
            return True
        if plugin_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_plugin_pack(p, MAX_BYTES)):
            installed, note = self.import_plugin_pack(p)
            ok.extend(installed)
            self.pack_notes.append(note)
            return True
        return False


# ---- drop of any layout: helpers (DropImport.cs) ------------------------------
IMPORT_BACKUP_PREFIX = "shrine-import-backup-"
MAX_DROP_FILES = 20000
MAX_DROP_BYTES = 4 * 1024 ** 3
KNOWN_TYPES = {
    ".asi", ".dll", ".ini", ".txt", ".md", ".json", ".yaml", ".yml", ".toml", ".cfg", ".conf", ".xml", ".csv", ".log",
    ".lua", ".py", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".dds", ".tga", ".pdf", ".html", ".htm", ".url",
    ".fx", ".fxh", ".addon", ".addon64", ".g1m", ".g1t", ".g1ts", ".g1a", ".g2a", ".fdata", ".rdb", ".ktid", ".kidsobjdb",
    ".wav", ".ogg", ".mp3",
}
PROGRAM_TYPES = {".exe", ".bat", ".cmd", ".ps1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".msi", ".scr", ".com", ".reg", ".lnk", ".sh", ".jar"}
KEEP_EXISTING_TYPES = {".ini", ".yaml", ".yml", ".toml", ".cfg", ".conf", ".txt", ".md"}
JUNK_NAMES = {".ds_store", "thumbs.db", "desktop.ini"}
ROOT_LOADER_NAMES = ("dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll")
UAL_NAMES = ("dinput8.dll", "winmm.dll", "version.dll")
_RESERVED_PART = re.compile(r"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\..*)?$", re.IGNORECASE)


class _MirrorJournal:
    def __init__(self, backup_dir: str):
        self.backup_dir = backup_dir
        self.created: List[str] = []
        self.created_dirs: List[str] = []
        self.moved: List[tuple] = []  # (original, backup)
        self.loader_placed: Optional[str] = None

    def ensure_dir(self, directory: str) -> None:
        chain = []
        d = directory
        while d and not os.path.isdir(d):
            chain.append(d)
            parent = os.path.dirname(d)
            if parent == d:
                break
            d = parent
        os.makedirs(directory, exist_ok=True)
        self.created_dirs.extend(reversed(chain))

    def backup(self, path: str, backup_rel: str) -> None:
        target = os.path.join(self.backup_dir, *backup_rel.split("/"))
        os.makedirs(os.path.dirname(target), exist_ok=True)
        os.replace(path, target)
        self.moved.append((path, target))

    def rollback(self) -> None:
        for path in reversed(self.created):
            _delete_created(path)
        for original, saved in reversed(self.moved):
            try:
                if not os.path.lexists(original):
                    os.replace(saved, original)
            except OSError:
                pass
        for d in reversed(self.created_dirs):
            try:
                if os.path.isdir(d) and not os.listdir(d):
                    os.rmdir(d)
            except OSError:
                pass


def is_trials_mod(mod: "Mod") -> bool:
    return bool(mod.is_module and not mod.is_feature and (mod.module_key or "").lower() == trial_files.MODULE.lower())


def soft_note_suffix(library) -> str:
    """Status-line tail for the soft notes of the last drop (unknown types, kept files); never an error."""
    soft = list(getattr(library, "soft_notes", None) or [])
    if not soft:
        return ""
    more = f" (+{len(soft) - 1} more note{'s' if len(soft) > 2 else ''})" if len(soft) > 1 else ""
    return " Note: " + soft[0] + more


def _at_or_under(path: str, base: str) -> bool:
    p = os.path.normcase(os.path.abspath(path)).rstrip("\\/")
    b = os.path.normcase(os.path.abspath(base)).rstrip("\\/")
    return p == b or p.startswith(b + os.sep)


def _is_junk_rel(rel: str) -> bool:
    parts = rel.split("/")
    return any(p.lower() == "__macosx" for p in parts) or parts[-1].lower() in JUNK_NAMES


def _shorten(items: List[str]) -> str:
    if len(items) <= 3:
        return ", ".join(items)
    return ", ".join(items[:3]) + f" and {len(items) - 3} more"


def _is_single_asi_drop(path: str) -> bool:
    if not os.path.isfile(path):
        return False
    if _ends(path, MOD_EXT):
        return True
    if not _ends(path, ".zip"):
        return False
    try:
        with zipfile.ZipFile(path) as zf:
            files = [i for i in zf.infolist() if not i.is_dir() and os.path.basename(i.filename)
                     and not _is_junk_rel(i.filename.replace("\\", "/"))]
    except (OSError, zipfile.BadZipFile):
        return False
    return len(files) == 1 and _ends(files[0].filename, MOD_EXT)


def _list_files(directory: str) -> List[str]:
    out: List[str] = []
    for dirpath, dirnames, filenames in os.walk(directory):
        for d in list(dirnames):
            full = os.path.join(dirpath, d)
            if _is_link(full):
                out.append(full)  # reported as a skipped link
                dirnames.remove(d)
        for f in filenames:
            out.append(os.path.join(dirpath, f))
            if len(out) > MAX_DROP_FILES:
                raise ShrineError(f"That drop has more than {MAX_DROP_FILES} files. It does not look like one mod.")
    return sorted(out, key=str.lower)


def _has_game_root_marker(directory: str) -> bool:
    """Game-root content: an .asi, an ASI/proxy loader dll, Nioh3.exe, plugins/ scripts/ update/ holding .asi/.dll,
    Mods/ Performance/ UI/ holding module dlls, or reshade-shaders/ (DropImport.cs HasGameRootMarker)."""
    try:
        names = os.listdir(directory)
    except OSError:
        return False
    for n in names:
        full = os.path.join(directory, n)
        low = n.lower()
        if os.path.isfile(full) and not _is_link(full):
            if low.endswith(MOD_EXT.lower()) or low == GAME_EXE.lower() or low in ROOT_LOADER_NAMES:
                return True
    for n in names:
        full = os.path.join(directory, n)
        low = n.lower()
        if not os.path.isdir(full) or _is_link(full):
            continue
        if low == "reshade-shaders":
            return True
        try:
            if low in ("plugins", "scripts", "update"):
                if any(_ends(x, MOD_EXT) or _ends(x, ".dll") for x in os.listdir(full)):
                    return True
            if low in (m.lower() for m in MODULE_DIRS):
                for mod in os.listdir(full):
                    md = os.path.join(full, mod)
                    if os.path.isdir(md) and not _is_link(md) and any(_ends(x, ".dll") for x in os.listdir(md)):
                        return True
        except OSError:
            continue
    return False


def _unwrap_to_game_root(directory: str) -> str:
    """Strip lone wrapper folders (up to 4 deep) when they lead to game-root content; else keep the layout as is."""
    cur = directory
    for _ in range(5):
        if _has_game_root_marker(cur):
            return cur
        try:
            names = os.listdir(cur)
        except OSError:
            break
        files = [n for n in names if os.path.isfile(os.path.join(cur, n)) and n.lower() not in JUNK_NAMES]
        subs = [n for n in names if os.path.isdir(os.path.join(cur, n)) and not _is_link(os.path.join(cur, n))
                and n.lower() != "__macosx"]
        if files or len(subs) != 1:
            break
        cur = os.path.join(cur, subs[0])
    return cur if _has_game_root_marker(cur) else directory


def _skill_root(path: str) -> Optional[str]:
    if _folder_has_loader(path):
        return path
    try:
        names = os.listdir(path)
    except OSError:
        return None
    dirs = [n for n in names if os.path.isdir(os.path.join(path, n)) and not _is_link(os.path.join(path, n))]
    files = [n for n in names if not os.path.isdir(os.path.join(path, n))]
    if len(dirs) == 1 and not files and _folder_has_loader(os.path.join(path, dirs[0])):
        return os.path.join(path, dirs[0])
    return None


def _read_limited(path: str, limit: int = 16 * 1024 * 1024) -> bytes:
    with open(path, "rb") as handle:
        return handle.read(limit)


def _extract_zip(path: str, dest: str, limit: int) -> None:
    try:
        handle = zipfile.ZipFile(path)
    except zipfile.BadZipFile as error:
        raise ShrineError("That ZIP could not be read.") from error
    prefix = os.path.abspath(dest).rstrip("\\/") + os.sep
    with handle:
        for info in handle.infolist():
            name = info.filename.replace("\\", "/").lstrip("/")
            if not name or name.endswith("/"):
                continue
            parts = [part for part in name.split("/") if part != ""]
            if not parts or any(part in (".", "..") for part in parts):
                raise ShrineError("A pack path leaves the folder. Nothing was copied.")
            if info.file_size > limit:
                raise ShrineError("Choose a mod between 1 byte and 256 MB.")
            target = os.path.abspath(os.path.join(dest, *parts))
            if not target.startswith(prefix):
                raise ShrineError("A pack path leaves the folder. Nothing was copied.")
            os.makedirs(os.path.dirname(target), exist_ok=True)
            data = handle.read(info)
            if len(data) != info.file_size or len(data) > limit:
                raise ShrineError("Choose a mod between 1 byte and 256 MB.")
            _write_new(target, data)


def _copy_tree(source: str, dest: str, limit: int) -> List[str]:
    if _is_link(source):
        raise ShrineError("Links are not imported.")
    os.makedirs(dest)
    created = [dest]
    for name in os.listdir(source):
        src = os.path.join(source, name)
        if _is_link(src):
            continue
        target = os.path.join(dest, name)
        if os.path.isdir(src):
            created.extend(_copy_tree(src, target, limit))
            continue
        if os.path.getsize(src) > limit:
            raise ShrineError("Choose a mod between 1 byte and 256 MB.")
        with open(src, "rb") as handle:
            _write_new(target, handle.read())
        created.append(target)
    return created


def _write_new(path: str, data: bytes) -> None:
    flags = os.O_CREAT | os.O_EXCL | os.O_WRONLY
    if hasattr(os, "O_BINARY"):
        flags |= os.O_BINARY
    fd = os.open(path, flags, 0o644)
    try:
        os.write(fd, data)
        os.fsync(fd)
    except OSError:
        os.close(fd)
        try:
            os.unlink(path)
        except OSError:
            pass
        raise
    os.close(fd)


def _delete_created(path: str) -> None:
    if os.path.isdir(path) and not os.path.islink(path):
        for name in os.listdir(path):
            _delete_created(os.path.join(path, name))
        try:
            os.rmdir(path)
        except OSError:
            pass
        return
    try:
        if os.path.isfile(path) and not os.path.islink(path):
            os.unlink(path)
    except OSError:
        pass


def default_game_dirs() -> List[str]:
    """Where to look for the game: the folder this Mod Forge lies in, then Steam's own folders."""
    home = os.path.expanduser("~")
    roots = [
        os.path.join(home, ".steam", "steam"),
        os.path.join(home, ".local", "share", "Steam"),
        os.path.join(home, ".var", "app", "com.valvesoftware.Steam", ".local", "share", "Steam"),
        os.path.join(home, "snap", "steam", "common", ".local", "share", "Steam"),
    ]
    if os.name == "nt":
        roots.insert(0, os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Steam"))
    return forge_layout.own_game_dirs() + [os.path.join(r, "steamapps", "common", "Nioh3") for r in roots]


def settings_path() -> str:
    base = os.environ.get("XDG_CONFIG_HOME") or os.path.join(os.path.expanduser("~"), ".config")
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA", base)
        return os.path.join(base, "Nioh3Shrine", "game-folder.txt")
    return os.path.join(base, "nioh3-shrine", "game-folder.txt")


# The one table of Nioh3.exe builds (PE TimeDateStamp -> label). Labels only, never a gate: every mod finds
# its game code by byte pattern, so an unknown (newer) build is just named by its stamp. The DRM-stripped
# 3.00.01 variant (no .bind section) keeps the 3.00.01 stamp.
V202_TIMESTAMP = 0x6AA7C106
DLC2_TIMESTAMP = 0x6B1FC343  # first DLC2-era layout (v3.00.01); 3.00.02 and newer are above it
V30002_TIMESTAMP = 0x6B223E95
KNOWN_GAME_BUILDS = {
    V202_TIMESTAMP: "v2.02",
    DLC2_TIMESTAMP: "DLC2 v3.00.01",
    V30002_TIMESTAMP: "DLC2 v3.00.02",
}


def game_build_label(ts):
    """'DLC2 v3.00.02', 'v2.02', 'newer build 0x6B300000', 'build 0x12345678' or 'unknown' (no stamp)."""
    if not ts:
        return "unknown"
    if ts in KNOWN_GAME_BUILDS:
        return KNOWN_GAME_BUILDS[ts]
    return ("newer build 0x%08X" if ts > max(KNOWN_GAME_BUILDS) else "build 0x%08X") % ts


_MIN_VALID_PE_TIMESTAMP = 0x58000000
_MAX_SCRIPT_BYTES = 1024 * 1024
_LOADER_CANDIDATES = ("dinput8.dll", "winmm.dll", "version.dll")
_VERIFIED_PATCH_PROOF_STEMS = set(mod_catalog.NAMES["worksOnAnyPatch"])
_OVERLAY_STEMS = set(mod_catalog.NAMES["overlayStems"])
_SKILL_318_OLD = re.compile(r"\b0xB440\b", re.IGNORECASE)
_SKILL_318_NEW = re.compile(r"\b0xB450\b", re.IGNORECASE)
_SKILL_1_OLD = re.compile(r"\b(?:0xA0B28|0x11720|0x10F08|0x45BA228)\b", re.IGNORECASE)


@dataclass
class CompatIssue:
    mod_name: str
    kind: str  # "outdated_broken" or "pre_patch"
    badge: str
    short_reason: str
    detail: str
    mod_timestamp: int = 0


@dataclass
class CompatReport:
    game_timestamp: int = 0
    is_dlc2_or_newer: bool = False
    per_mod: Dict[str, CompatIssue] = field(default_factory=dict)
    enabled_outdated: List[CompatIssue] = field(default_factory=list)
    enabled_pre_patch: List[CompatIssue] = field(default_factory=list)
    primary_loader: str = ""
    all_ual_loaders: List[str] = field(default_factory=list)
    duplicate_loaders: List[str] = field(default_factory=list)

    def for_mod(self, mod_name: str) -> Optional[CompatIssue]:
        if not mod_name:
            return None
        return self.per_mod.get(mod_name.lower())


def read_pe_timestamp(path: Optional[str]) -> Optional[int]:
    if not path or not os.path.isfile(path) or _is_link(path):
        return None
    try:
        with open(path, "rb") as fh:
            head = fh.read(64)
            if len(head) < 64 or head[:2] != b"MZ":
                return None
            pe_off = struct.unpack_from("<I", head, 0x3C)[0]
            fh.seek(pe_off)
            pe_hdr = fh.read(12)
            if len(pe_hdr) < 12 or pe_hdr[:4] != b"PE\x00\x00":
                return None
            return struct.unpack_from("<I", pe_hdr, 8)[0]
    except OSError:
        return None


def format_utc_date(ts: int) -> str:
    try:
        dt = datetime.datetime.fromtimestamp(ts, tz=datetime.timezone.utc)
        return dt.strftime("%Y-%m-%d")
    except (OSError, OverflowError, ValueError):
        return f"0x{ts:08X}"


def scan_ual_loaders(root: str) -> List[str]:
    uals: List[str] = []
    if not root or not os.path.isdir(root):
        return uals
    for cand in _LOADER_CANDIDATES:
        full = _named(root, cand)
        if not full or not os.path.isfile(full) or _is_link(full):
            continue
        try:
            sz = os.path.getsize(full)
            if sz <= 0 or sz > MAX_BYTES:
                continue
            if _is_ual(_read_limited(full)):
                uals.append(os.path.basename(full))
        except OSError:
            pass
    return uals


def _resolve_mod_binary(root: str, mod: Mod) -> Optional[str]:
    if not root or not mod or not mod.name:
        return None
    rel = mod.name.replace("/", os.sep)
    active = forge_layout.at(root, rel)
    if os.path.isfile(active) and not _is_link(active):
        return active
    parked = active + PARKED
    if os.path.isfile(parked) and not _is_link(parked):
        return parked
    return None


def _read_small_text(path: str) -> str:
    if not path or not os.path.isfile(path) or _is_link(path):
        return ""
    try:
        sz = os.path.getsize(path)
        if sz <= 0 or sz > _MAX_SCRIPT_BYTES:
            return ""
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            return fh.read()
    except OSError:
        return ""


def _inspect_skill_mod(root: str, mod: Mod) -> Optional[CompatIssue]:
    reasons: List[str] = []
    t318 = _read_small_text(os.path.join(root, SKILL.dir, "scripts", "items", "318.enable.lua"))
    if t318 and _SKILL_318_OLD.search(t318) and not _SKILL_318_NEW.search(t318):
        reasons.append("scripts/items/318.enable.lua writes pre-DLC2 offset +0xB440")
    t1 = _read_small_text(os.path.join(root, SKILL.dir, "scripts", "items", "1.enable.lua"))
    if t1 and _SKILL_1_OLD.search(t1):
        reasons.append("scripts/items/1.enable.lua uses pre-DLC2 memory offsets")
    ts = read_pe_timestamp(_resolve_mod_binary(root, mod))
    if ts is not None and _MIN_VALID_PE_TIMESTAMP <= ts < DLC2_TIMESTAMP:
        reasons.append(f"binary built {format_utc_date(ts)} (before DLC2)")
    if not reasons:
        return None
    return CompatIssue(
        mod_name=mod.name,
        kind="outdated_broken",
        badge="⚠ MAY NEED AN UPDATE",
        short_reason="Made for an older game version, so it may not be fully compatible with yours",
        detail="This version was made for an older Nioh 3 version (" + "; ".join(reasons)
        + "), so it may not be fully compatible with yours. Check its page for a newer version. If something acts up, try turning it off.",
        mod_timestamp=ts or 0,
    )


def outfit_problem(root: str, mods: List["Mod"]) -> str:
    """One plain sentence when outfits that are on will not show in the game, else ""."""
    on = next((m.enabled for m in mods if m.is_module and (m.module_key or "").lower() == "outfits"), True)
    said = outfit_overlay.problem(root, on)
    if not said and any(m.is_skin and m.enabled for m in mods) and outfit_overlay.PACKAGE not in (outfit_overlay.read(root) or {}):
        return "Outfits do not show in the game: they were not built since the last install. Close Nioh 3, then close and open Mod Forge."
    return said


def inspect_mod_compat(root: str, mods: List[Mod]) -> CompatReport:
    report = CompatReport()
    if not root or not os.path.isdir(root):
        return report

    exe = _named(root, GAME_EXE) or os.path.join(root, GAME_EXE)
    game_ts = read_pe_timestamp(exe)
    if game_ts is not None:
        report.game_timestamp = game_ts
        report.is_dlc2_or_newer = game_ts >= DLC2_TIMESTAMP

    uals = scan_ual_loaders(root)
    report.all_ual_loaders = list(uals)
    if len(uals) >= 2:
        primary = next((u for u in uals if u.lower() == "dinput8.dll"), uals[0])
        report.primary_loader = primary
        report.duplicate_loaders = [u for u in uals if u.lower() != primary.lower()]

    if not report.is_dlc2_or_newer or not mods:
        return report

    for mod in mods:
        if not mod or not mod.name or mod.is_module or mod.is_skin:
            continue
        fname = os.path.basename(mod.name.replace("/", os.sep))
        stem = os.path.splitext(fname)[0].lower()
        if not stem:
            continue
        if stem == mod_catalog.SKILL_MOD.stem.lower():
            issue = _inspect_skill_mod(root, mod)
            if issue is not None:
                report.per_mod[mod.name.lower()] = issue
                if mod.enabled and not mod.conflict:
                    report.enabled_outdated.append(issue)
            continue
        if stem == "nioh3engine" or mod_catalog.dir_of_stem(stem) or stem in _VERIFIED_PATCH_PROOF_STEMS or stem in _OVERLAY_STEMS:
            continue
        ts = read_pe_timestamp(_resolve_mod_binary(root, mod))
        if ts is not None and _MIN_VALID_PE_TIMESTAMP <= ts < report.game_timestamp:
            built = format_utc_date(ts)
            warn = CompatIssue(
                mod_name=mod.name,
                kind="pre_patch",
                badge="⚠ PRE-DLC2 BUILD",
                short_reason=f"Built {built} (before Nioh 3's current DLC2 patch)",
                detail=f"{mod.name} was compiled on {built}, before Nioh 3's current DLC2 patch. "
                "It may work fine. If something acts up, try turning it off.",
                mod_timestamp=ts,
            )
            report.per_mod[mod.name.lower()] = warn
            if mod.enabled and not mod.conflict:
                report.enabled_pre_patch.append(warn)
    return report


ACTIVITY_LOG = "shrine-activity.log"
ACTIVITY_MAX_BYTES = 512 * 1024
ACTIVITY_SAME_PER_MIN = 3      # the same ACTION + detail at most 3 times a minute
ACTIVITY_LINES_PER_MIN = 120   # and at most 120 lines a minute in all
_activity_clock = time.monotonic
_activity_recent: List[tuple] = []        # (t, key) of the lines written in the last minute
_activity_dropped = [0]
_activity_lock = threading.Lock()


def _activity_allowed(key: str) -> bool:
    now = _activity_clock()
    while _activity_recent and now - _activity_recent[0][0] >= 60.0:
        _activity_recent.pop(0)
    if len(_activity_recent) >= ACTIVITY_LINES_PER_MIN:
        return False
    if sum(1 for _t, k in _activity_recent if k == key) >= ACTIVITY_SAME_PER_MIN:
        return False
    _activity_recent.append((now, key))
    return True


def refuse_while_game_runs(action: str) -> None:
    """The game has its mod and package files open; swapping them under it can crash it (RdbSkins.cs ToggleSkin)."""
    import shrine_settings  # it imports this module
    if shrine_settings.is_game_running():
        raise ShrineError(f"Close Nioh 3 before {action}.")


def put_back_shader_files(root: str) -> int:
    """The Shader Optimizer swaps whole shader files of the game and puts them back itself when it is off (LoadWhenOff=1). With its
    DLL deleted nobody would, so Mod Forge does it, after a delete here and when it opens a game folder. Same rules as
    restore-vanilla.sh: only a file that is exactly the mod's, only from an original that is exactly the game's (shaders.txt has
    both hashes). UpdateCheck.cs ShaderFiles is the same. Never while the game runs: the next start does it. Returns the number of
    files put back."""
    import shrine_settings  # it imports this module
    if shrine_settings.is_game_running():
        return 0

    def sha(path: str) -> str:
        if not os.path.isfile(path) or _is_link(path):
            return ""
        h = hashlib.sha256()
        with open(path, "rb") as f:
            for block in iter(lambda: f.read(1 << 20), b""):
                h.update(block)
        return h.hexdigest()

    put = 0
    try:
        mod_dir = forge_layout.at(root, mod_catalog.SHADERS.dir)
        if os.path.isdir(mod_dir) and _named(mod_dir, mod_catalog.SHADERS.stem + ".dll"):
            return 0
        for keep in dict.fromkeys((os.path.join(root, mod_catalog.NAMES["shaderStore"]), forge_layout.at(root, mod_catalog.NAMES["shaderStore"]))):
            table = os.path.join(keep, "shaders.txt")
            if not os.path.isfile(table) or _is_link(keep) or _is_link(table):
                continue
            with open(table, encoding="utf-8", errors="replace") as f:
                lines = [ln.split() for ln in f]
            done = True
            for w in lines:
                if not w or w[0].startswith("#"):
                    continue
                if len(w) < 3 or not re.fullmatch(r"0x[0-9a-fA-F]+\.file", w[0]):
                    done = False
                    continue
                base, ours = w[1].lower(), w[2].lower()
                game, orig = os.path.join(root, "shader_dx12", w[0]), os.path.join(keep, "original", w[0])
                now = sha(game)
                if now == base:  # the game's own already
                    if os.path.isfile(orig):
                        os.unlink(orig)
                    continue
                if now != ours or sha(orig) != base:
                    done = False
                    continue
                tmp = game + ".nioh3-restore"
                shutil.copyfile(orig, tmp)
                if sha(tmp) != base:
                    os.unlink(tmp)
                    done = False
                    continue
                os.replace(tmp, game)
                os.unlink(orig)
                put += 1
                log_activity(root, "SHADER_FILE_RESTORED", f"shader_dx12/{w[0]}: the game's own file is back (the {mod_catalog.SHADERS.shown} is not installed)")
            if done:
                os.unlink(table)
                for d in (os.path.join(keep, "original"), keep):
                    if os.path.isdir(d) and not os.listdir(d):
                        os.rmdir(d)
    except OSError:
        pass
    return put


def log_activity(root: str, action: str, detail: str) -> None:
    """Append one line to <game>/shrine-activity.log (same file and format as the Windows Mod Forge: UTC time, [ACTION],
    scrubbed one-line detail). Size-capped (512 KB, then .old) and rate-limited; dropped lines are counted in one
    [LOG_THROTTLED] line. Fail-soft."""
    try:
        if not root or not os.path.isdir(root):
            return
        path = forge_layout.at(root, ACTIVITY_LOG)
        if _is_link(path) or _is_link(root):
            return
        act = (action or "EVENT").strip().upper() or "EVENT"
        text = " ".join(_scrub_line(detail or "").split())
        if len(text) > 500:
            text = text[:500] + "..."
        with _activity_lock:
            if not _activity_allowed(act + "|" + text):
                _activity_dropped[0] += 1
                return
            stamp = time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime())
            lines = ""
            if _activity_dropped[0]:
                lines += stamp + " [LOG_THROTTLED] " + str(_activity_dropped[0]) + " lines dropped\n"
                _activity_dropped[0] = 0
            lines += stamp + " [" + act + "] " + text + "\n"
            if os.path.isfile(path) and os.path.getsize(path) >= ACTIVITY_MAX_BYTES:
                old = path + ".old"
                if not _is_link(old):
                    os.replace(path, old)
            with open(path, "a", encoding="utf-8") as fh:
                fh.write(lines)
    except OSError:
        pass


def _scrub_line(text: str) -> str:
    """Activity-log scrub (shrine_report.scrub when importable; it removes user and PC names and home paths)."""
    try:
        import shrine_report  # noqa: WPS433 (late import: shrine_report imports this module)
        return shrine_report.scrub(text)
    except Exception:  # noqa: BLE001
        return text


def fix_duplicate_loaders(root: str) -> tuple:
    """Safely park redundant secondary Ultimate ASI Loader DLLs as *.shrine-off; returns (parked_list, primary_kept)."""
    if not root or not os.path.isdir(root):
        return [], ""
    uals = scan_ual_loaders(root)
    if len(uals) < 2:
        return [], (uals[0] if uals else "")
    primary = next((u for u in uals if u.lower() == "dinput8.dll"), uals[0])
    parked: List[str] = []
    for extra in uals:
        if extra.lower() == primary.lower():
            continue
        src = os.path.join(root, extra)
        if not os.path.isfile(src) or _is_link(src):
            continue
        dst = src + PARKED
        if os.path.lexists(dst):
            n = 2
            while os.path.lexists(f"{dst}.{n}"):
                n += 1
            dst = f"{dst}.{n}"
        os.replace(src, dst)
        parked.append(extra)
    if parked:
        log_activity(root, "CLEAN_DUP_LOADER", "parked " + ", ".join(parked) + " as *" + PARKED + "; kept " + primary)
    return parked, primary


def ensure_linux_desktop_entry(launcher_script: str) -> None:
    """Register ~/.local/share/applications/nioh3-mod-forge.desktop so Linux app search finds Nioh 3 Mod Forge."""
    if os.name == "nt":
        return
    try:
        if getattr(sys, "frozen", False):  # native build: register the binary, not the temp-extracted module
            launcher_script = sys.executable
        full = os.path.abspath(launcher_script)
        if not os.path.isfile(full) or full.startswith("/tmp/") or "/tmp/" in full:
            return
        sh_path = os.path.join(os.path.dirname(full), "shrine.sh")
        exec_line = f'sh "{sh_path}"' if os.path.isfile(sh_path) else f'python3 "{full}"'
        apps_dir = os.path.join(os.environ.get("XDG_DATA_HOME") or os.path.join(os.path.expanduser("~"), ".local", "share"), "applications")
        if not os.path.isdir(apps_dir):
            return
        desktop_path = os.path.join(apps_dir, "nioh3-mod-forge.desktop")
        content = (
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Nioh 3 Mod Forge\n"
            "Comment=Manage Nioh 3 mods, settings, and keybinds cleanly with automatic coexistence\n"
            f"Exec={exec_line}\n"
            "Terminal=false\n"
            "Categories=Game;\n"
        )
        if os.path.isfile(desktop_path):
            try:
                if open(desktop_path, "r", encoding="utf-8").read() == content:
                    return
            except OSError:
                pass
        with open(desktop_path, "w", encoding="utf-8") as fh:
            fh.write(content)
        os.chmod(desktop_path, 0o755)
    except OSError:
        pass


# ---- Folders & files (mirror of ForgeFolders.cs) ---------------------------------------------------------------
# Every place the mod suite and Mod Forge read or write, resolved the same way as the Windows Mod Forge. Game folder
# names are matched case-insensitively (Wine does the same), so <game>/mods finds Mods. Nothing is created here.
GROUP_GAME = "Game & mods"
GROUP_LOADERS = "Loader folders"
GROUP_INIS = "Mod settings (.ini)"
GROUP_LOGS = "Logs & crash reports"
GROUP_BACKUPS = "Backups"
GROUP_FORGE = "Mod Forge"
LOCATION_GROUPS = (GROUP_GAME, GROUP_LOADERS, GROUP_INIS, GROUP_LOGS, GROUP_BACKUPS, GROUP_FORGE)
_MAX_LISTED_FILES = 80


@dataclass
class ForgeLocation:
    group: str
    label: str
    description: str
    path: Optional[str]
    is_file: bool = False
    exists: bool = False

    def as_dict(self) -> dict:
        return {"group": self.group, "label": self.label, "description": self.description,
                "path": self.path, "is_file": self.is_file, "exists": self.exists}


def _ci_join(root: str, *parts: str) -> str:
    """root/parts..., each part matched case-insensitively when it exists; the plain join otherwise."""
    cur = root
    for i, part in enumerate(parts):
        hit = _named(cur, part)
        if hit is None:
            return os.path.join(cur, *parts[i:])
        cur = hit
    return cur


def crash_reports_dir(root: str) -> str:
    """The game's Reports tool keeps its crash records and sent reports in the engine folder."""
    return _ci_join(root, "Nioh3CrashReports")


def latest_update_backup(root: str) -> Optional[str]:
    try:
        found = [os.path.join(top, n) for top in forge_layout.roots(root) for n in os.listdir(top)
                 if n.lower().startswith("shrine-update-backup-")
                 and os.path.isdir(os.path.join(top, n)) and not _is_link(os.path.join(top, n))]
    except OSError:
        return None
    return max(found, key=lambda p: os.path.basename(p).lower()) if found else None


def _scan_files(root: str, ext: str) -> List[str]:
    """<game>/*ext, then <game>/{Mods,Performance,UI}/<module>/*ext, then <game>/plugins/*ext."""
    found: List[str] = []

    def add(d: Optional[str]) -> None:
        if not d or not os.path.isdir(d) or _is_link(d):
            return
        try:
            for n in sorted(os.listdir(d), key=str.lower):
                p = os.path.join(d, n)
                if n.lower().endswith(ext) and os.path.isfile(p) and not _is_link(p):
                    found.append(p)
        except OSError:
            pass

    for top in forge_layout.roots(root):
        add(top)
    for group in MODULE_DIRS:
        gd = _named(root, group)
        if not gd or not os.path.isdir(gd) or _is_link(gd):
            continue
        try:
            subs = sorted(os.listdir(gd), key=str.lower)
        except OSError:
            continue
        for n in subs:
            sub = os.path.join(gd, n)
            if n.startswith(".") or not os.path.isdir(sub) or _is_link(sub):
                continue
            add(sub)
    add(_named(root, "plugins"))
    return found[:_MAX_LISTED_FILES]


def _rel_dir(root: str, path: str) -> str:
    d = os.path.dirname(path)
    rel = forge_layout.rel(root, d) or os.path.relpath(d, root)
    if rel == ".":
        return "" if os.path.normcase(os.path.abspath(d)) == os.path.normcase(os.path.abspath(root)) else forge_layout.FOLDER
    return rel


def _file_description(root: str, path: str, kind: str) -> str:
    name = os.path.basename(path)
    rel = _rel_dir(root, path)
    where = rel or "the game folder"
    low = name.lower()
    if kind == "ini" and low == ENGINE_INI.lower():
        return f"Mod loader: which modules are on or off ([Mods]). In {where}."
    if kind == "log" and low == "shrine-activity.log":
        return "Mod Forge activity: installs, toggles, updates and errors."
    if kind == "log" and low == "nioh3engine.log":
        return "Mod loader log: which modules loaded at game start."
    module = os.path.basename(rel).lower() if rel else ""
    shown = module_display_name(module)
    if shown:
        return f"{shown} {'settings' if kind == 'ini' else 'log'}. In {where}."
    return f"{'Settings' if kind == 'ini' else 'Log'} file in {where}."


def forge_locations(root: Optional[str], settings_file: Optional[str] = None) -> List[ForgeLocation]:
    out: List[ForgeLocation] = []
    game = bool(root) and os.path.isdir(root)
    if game:
        root = os.path.abspath(root)

    def add(group: str, label: str, desc: str, path: Optional[str], is_file: bool = False) -> None:
        ok = bool(path) and (os.path.isfile(path) if is_file else os.path.isdir(path))
        out.append(ForgeLocation(group, label, desc, path, is_file, ok))

    def g(*parts: str) -> Optional[str]:
        return (_ci_join(root, *parts) if parts else root) if game else None

    lay = forge_layout.of(root) if game else None
    tidy = bool(lay and lay.tidy)
    add(GROUP_GAME, "Nioh 3 game folder",
        "Where Nioh3.exe lives. Of this mod only dinput8.dll and Nioh3Engine.asi are here: the ASI loader needs them beside the game."
        if tidy else "Where Nioh3.exe lives. The mod folders below are all inside it.", g())
    add(GROUP_GAME, "Mod folder", f"Install layout: tidy. Everything of this mod is in {forge_layout.FOLDER}/." if tidy else
        f"Install layout: classic. The mod files are in the game folder; the clean install in Nioh3-Setup moves them into {forge_layout.FOLDER}/.",
        str(lay.engine) if lay else None)
    add(GROUP_GAME, "Mods", f"The Mods folder named in Nioh3Engine.ini is not there: {lay.missing_mods}. The game uses this one instead."
        if lay and lay.missing_mods else mod_catalog.NAMES["texts"]["modsFolder"]
        + " To use another folder: [Paths] ModsFolder in Nioh3Engine.ini.", g("Mods"))
    add(GROUP_GAME, "Performance", mod_catalog.MAIN.shown + " performance modules. One subfolder per module.", g("Performance"))
    add(GROUP_GAME, mod_catalog.MAIN.dir, f"{mod_catalog.MAIN.shown}: its DLL, {mod_catalog.MAIN.stem}.ini and log.",
        g(*mod_catalog.MAIN.dir.split("/")))
    for m in mod_catalog.all_mods():
        if m.dir.startswith("Performance/") and m.name != mod_catalog.MAIN.name:
            add(GROUP_GAME, m.dir, m.display_name + ": its DLL, settings and log.", g(*m.dir.split("/")))
    add(GROUP_GAME, "UI", "UI and HUD modules.", g("UI"))
    add(GROUP_GAME, f"Outfit mods ({rdb_skins.SKINS_FOLDER})", "Outfit and skin mods Mod Forge manages, one folder per outfit.",
        g(rdb_skins.SKINS_FOLDER))
    add(GROUP_GAME, "Outfit files for the game (overlay)", "What the game reads instead of its own files while outfits are on. Made by Mod Forge; the game's package folder is not changed.",
        outfit_overlay.directory(root) if game else None)
    add(GROUP_GAME, "Loose File Loader folder (mods)",
        "Kassent's Loose File Loader reads replacement game files from <game>/mods (Wine matches it to Mods).",
        (_entry(root, "mods") or os.path.join(root, "mods")) if game else None)

    add(GROUP_LOADERS, "plugins", "Plugin Loader mods (*.dll) that Nioh3Engine.asi loads. The ASI loader also looks here for .asi files.",
        g("plugins"))
    add(GROUP_LOADERS, "scripts", "The ASI loader also loads .asi mods from here.", g("scripts"))
    add(GROUP_LOADERS, "update", "ASI loader override folder: an .asi here wins over the game folder copy.", g("update"))

    if game:
        for p in _scan_files(root, ".ini"):
            if os.path.basename(p).lower() != MANIFEST_FILE.lower():
                add(GROUP_INIS, os.path.basename(p), _file_description(root, p, "ini"), p, True)
        for p in _scan_files(root, ".log"):
            add(GROUP_LOGS, os.path.basename(p), _file_description(root, p, "log"), p, True)
    add(GROUP_LOGS, "Crash reports (Nioh3CrashReports)", "Crash records the game's Reports tool keeps. The crash texts are the " + mod_catalog.MAIN.stem + "-crash files beside this folder.",
        crash_reports_dir(root) if game else None)
    add(GROUP_LOGS, "Sent reports (Nioh3Reports)", "Copies of the bug reports sent from the in-game menu, and reports.log.",
        _ci_join(root, "Nioh3Reports") if game else None)

    add(GROUP_BACKUPS, "Latest mod update backup", "Old files the mod updater replaced (shrine-update-backup-<date>).",
        latest_update_backup(root) if game else None)
    add(GROUP_BACKUPS, "Old mod files (clean install)", "Everything the clean install in Nioh3-Setup moved out of the game folder, by date.",
        os.path.join(root, forge_layout.FOLDER, "Backup") if game else None)
    add(GROUP_BACKUPS, "Old .asi backups", "Stale .asi copies moved out of update, scripts and plugins.", g("Nioh3-old-asi-backup"))
    add(GROUP_BACKUPS, "Loader fix backup", "Loader files saved before Mod Forge fixed an ASI loader clash.", g("shrine-coexist-backup"))
    if settings_file:
        add(GROUP_FORGE, "Mod Forge settings folder", "Where Mod Forge remembers your game folder.",
            os.path.dirname(os.path.abspath(settings_file)))
    return out


def open_location_command(path: str, is_file: bool, windows: Optional[bool] = None):
    """xdg-open on the folder (the file's folder for files: xdg-open cannot select a file) as an argv list; on Windows
    the explorer.exe command line with /select, for files (a string: explorer wants the quotes after "/select,")."""
    win = (os.name == "nt") if windows is None else windows
    full = path if windows is not None else os.path.abspath(path)
    if win:
        if '"' in full:
            raise ShrineError("That path cannot be opened.")
        return ('explorer.exe /select,"' + full + '"') if is_file else ('explorer.exe "' + full + '"')
    return ["xdg-open", os.path.dirname(full) if is_file else full]


def open_location(loc: ForgeLocation) -> str:
    """Open one listed place; re-checks it first. Returns a status line; raises ShrineError when it cannot."""
    import subprocess
    if not loc.path:
        raise ShrineError("Choose the Nioh 3 folder first.")
    if not (os.path.isfile(loc.path) if loc.is_file else os.path.isdir(loc.path)):
        raise ShrineError(f"{loc.label} was not found: {loc.path}")
    cmd = open_location_command(loc.path, loc.is_file)
    try:
        subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=(os.name != "nt"))
    except OSError as e:
        raise ShrineError(f"Could not open {loc.label}: {e}")
    return f"Opened {loc.label}."
