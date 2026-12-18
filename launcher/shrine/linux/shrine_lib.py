"""Shrine file rules for the Linux launcher.

Same behavior as launcher/shrine/Library.cs (Windows WPF build). Constants come
from launcher/shrine/rules.json so both launchers share one set of rules.

The filename is the switch: Foo.asi is on, Foo.asi.shrine-off is off. Toggling is
one same-folder rename (atomic on ext4/btrfs/NTFS), so a crash never leaves two
copies. Imports always land parked (off). Nothing already present is replaced.
Names are compared case-insensitively because the game runs under Proton/Wine,
which treats Foo.asi and foo.asi as the same file.
"""
from __future__ import annotations

import datetime
import json
import os
import re
import stat
import struct
import sys
import time
import uuid
import zipfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional
import rdb_skins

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


def load_rules(path: Path = RULES_PATH) -> dict:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


RULES = load_rules()
GAME_EXE: str = RULES["game_exe"]
MOD_EXT: str = RULES["mod_ext"]
PARKED: str = RULES["parked_suffix"]
PLUGIN_PREFIX = "plugins/"  # TASK #197602: plugins/*.dll mods, listed as plugins/<file>.dll (Library.cs PluginPrefix)
ENGINE_ASI: str = RULES.get("engine_asi", "Nioh3Engine.asi")
ENGINE_INI: str = RULES.get("engine_ini", "Nioh3Engine.ini")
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
INTERNAL_HELPER_MODULES = {"darkrealm", "bossinsert", "enemyai", "tokoyamiwatch", "artsproficiency", "playerlog"}
FIRST_PARTY_SIDE_MODS = {
    "weather", "colorfilters", "camki",
    "stylemeter", "dpsmeter", "framemeter",
    "bossrematch", "training", "soulcores", "extraweapons",
}
FIRST_PARTY_SUB_PACKS = {
    "weather": ("subpack:qol", "QoL & Visuals"),
    "colorfilters": ("subpack:qol", "QoL & Visuals"),
    "camki": ("subpack:qol", "QoL & Visuals"),
    "stylemeter": ("subpack:hud", "HUD & Meters"),
    "dpsmeter": ("subpack:hud", "HUD & Meters"),
    "framemeter": ("subpack:hud", "HUD & Meters"),
    "bossrematch": ("subpack:combat", "Combat & Practice"),
    "training": ("subpack:combat", "Combat & Practice"),
    "soulcores": ("subpack:combat", "Combat & Practice"),
    "extraweapons": ("subpack:combat", "Combat & Practice"),
}
BUILTIN_MODULE_NAMES = {
    "enginefix": "Nioh 3 Engine Fix",
    "framepacing": "Frame Pacing & 120 FPS",
    "streaming": "Fast Loading & Asset Streaming",
    "fpsshaders": "Shader Optimizer & VRS",
    "diagnostics": "Performance & Freeze Diagnostics",
    "weather": "Weather & Time of Day",
    "bossrematch": "Boss Rematch",
    "training": "Training & Practice Suite",
    "colorfilters": "Color Filters & Look",
    "soulcores": "Soul Core Forms & Crouch Cancel",
    "framemeter": "Frame Meter",
    "stylemeter": "Style Meter",
    "dpsmeter": "DPS Meter",
    "extraweapons": "Extra Weapons",
    "camki": "Camera Customization",
}
BUILTIN_MODULE_DESCS = {
    "enginefix": "Core CPU/GPU fixes, crash guards & shared hook host for built-in QoL/HUD features",
    "framepacing": "Frame overlap, present pacing, timer resolution & 120 FPS logic",
    "streaming": "Faster level loads, inflate acceleration & stutter-free streaming",
    "fpsshaders": "Variable Rate Shading (VRS) & shader performance swaps",
    "diagnostics": "Telemetry, crash diagnostics & 30s freeze capture",
    "weather": "Live time-of-day & weather control (Clear, Overcast, Rain, Storm, Snow) anywhere in-game",
    "bossrematch": "Replay any boss, custom arenas & encounter presets",
    "training": "Practice lab, boss tools, Beyond Infinity timing trainer & Arts Proficiency HUD",
    "colorfilters": "Custom color grading, tone, warmth & sharpening presets",
    "soulcores": "Soul Core form transformations & crouch-cancel mechanics",
    "framemeter": "Fighting-game startup, active & recovery frame bar",
    "stylemeter": "Live combat style rank & combo grade HUD",
    "dpsmeter": "Real-time damage per second & fight breakdown overlay",
    "extraweapons": "Additional weapon equip slots & quick-swap support",
    "camki": "Camera distance, FOV/lens, angle, floor margin & lock-on speed",
}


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


def _pack_slug(name: str) -> str:
    clean = (name or "").strip()
    if clean.lower() == "nioh 3 engine fix":
        return "pack:engine-fix"
    if clean.lower() == "engine fix side mods":
        return "pack:side-mods"
    s = re.sub(r"[^a-z0-9]+", "-", clean.lower()).strip("-")
    return f"pack:{s}" if s else ""


def _subpack_slug(name: str) -> str:
    clean = (name or "").strip()
    if clean.lower() == "qol & visuals":
        return "subpack:qol"
    if clean.lower() == "hud & meters":
        return "subpack:hud"
    if clean.lower() == "combat & practice":
        return "subpack:combat"
    s = re.sub(r"[^a-z0-9]+", "-", clean.lower()).strip("-")
    return f"subpack:{s}" if s else ""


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
    pack_id: str = ""        # collapsible Mod Pack id ("" = standalone card)
    pack_name: str = ""      # collapsible Mod Pack display name
    sub_pack_id: str = ""    # nested sub-pack id inside a parent Mod Pack
    sub_pack_name: str = ""  # nested sub-pack display name
    is_skin: bool = False    # managed RDB / loose outfit mod (skins/<slug>)
    skin_meta: str = ""      # asset count & summary for outfit cards
    is_feature: bool = False
    parent_module_key: str = ""
    parent_module_name: str = ""
    parent_enabled: bool = True
    feature_ini_path: str = ""
    feature_section: str = ""
    feature_key: str = ""
    feature_on_value: str = "1"
    feature_off_value: str = "0"
    feature_default: bool = False
    feature_live: bool = False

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
    saw_cancel_section = False
    target_section = ""
    hotkey_vk = 118
    saw_hotkey = False
    for raw in lines:
        s = raw.strip()
        if not s:
            continue
        commented = s.startswith(";") or s.startswith("#")
        inner = s.lstrip(";# \t") if commented else s
        if not commented and inner.startswith("[") and inner.endswith("]"):
            cur_section = inner[1:-1].strip()
            if cur_section.lower() == "cancel":
                saw_cancel_section = True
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
    is_cancel = os.path.basename(ini_path).lower() == "cancel.ini"
    if not saw_enabled and not (is_cancel and saw_cancel_section):
        return None
    if enabled_at_start:
        return None
    if saw_cancel_section and hotkey_vk == 0:
        return None
    return {
        "ini_path": ini_path,
        "ini_name": os.path.basename(ini_path),
        "section": target_section or ("cancel" if saw_cancel_section else ""),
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
    for cand in (os.path.join(path, "payload", "plugins"), os.path.join(path, "plugins"), path):
        if _folder_has_plugin_dlls(cand):
            return cand
    try:
        for n in os.listdir(path):
            sub = os.path.join(path, n)
            if os.path.isdir(sub) and not _is_link(sub):
                for cand in (os.path.join(sub, "payload", "plugins"), os.path.join(sub, "plugins")):
                    if _folder_has_plugin_dlls(cand):
                        return cand
    except OSError:
        pass
    return None


def derive_standalone_proxy_asi_name(root: str, dll_bytes: bytes) -> Optional[str]:
    stem = None
    if root and os.path.isdir(root):
        if _named(root, "cancel.ini") or any(k in dll_bytes for k in (b"cancel.ini", b"CANCEL-MOD", b"cancel_mod")):
            stem = "cancel"
        elif _named(root, "nioh3fps.ini") or b"nioh3fps" in dll_bytes:
            stem = "nioh3fps"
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
    return f"Preserved existing standalone proxy dinput8.dll as {asi_name} so it loads alongside Engine Fix."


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
            hint = "Cancel Mod" if _named(root, "cancel.ini") else ("nioh3fps" if _named(root, "nioh3fps.ini") else "a standalone proxy mod")
            clashes.append((
                "dinput8.dll", asis[0],
                f"dinput8.dll is {hint} (not Ultimate ASI Loader), so {len(asis)} .asi mod(s) cannot load. "
                f"Re-run setup or install an ASI loader — {hint} will be preserved as an .asi."
            ))
    return clashes


def _named(directory: str, name: str) -> Optional[str]:
    low = name.lower()
    try:
        names = os.listdir(directory)
    except OSError:
        return None
    for entry in names:
        if entry.lower() == low:
            return os.path.join(directory, entry)
    return None


def _folder_has_loader(path: str) -> bool:
    asi = _named(path, "Nioh3SkillMod.asi")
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


class Library:
    def __init__(self, path: str):
        if not path or not str(path).strip():
            raise ShrineError("Choose the folder containing Nioh3.exe.")
        self.root = os.path.abspath(os.path.expanduser(str(path)))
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
        return existing if existing else os.path.join(self.root, ENGINE_INI)

    @staticmethod
    def _read_manifest_info(mod_dir: str) -> dict:
        info = {
            "name": "", "display": "", "desc": "", "dll": "", "ini": "",
            "ini_root": False, "pack": "", "subpack": "", "internal": False,
            "features": [],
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
        sec_kind = 0  # 1 = Mod, 2 = Feature
        cur_feat = None
        for raw in text.splitlines():
            line = raw.strip()
            if not line or line[0] in (";", "#"):
                continue
            if line[0] == "[" and "]" in line:
                sec = line[1 : line.index("]")].strip().lower()
                if sec == "mod":
                    sec_kind = 1
                    cur_feat = None
                elif sec == "feature":
                    sec_kind = 2
                    cur_feat = {
                        "id": "", "display": "", "desc": "", "pack": "", "subpack": "",
                        "section": "", "key": "", "ini": "", "ini_root": False,
                        "on_value": "1", "off_value": "0",
                        "default": False, "live": False,
                    }
                    info["features"].append(cur_feat)
                else:
                    sec_kind = 0
                    cur_feat = None
                continue
            if "=" not in line:
                continue
            k, v = line.split("=", 1)
            kl, v = k.strip().lower(), v.strip()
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
                    info["pack"] = _clean_display_name(v)
                elif kl == "subpack":
                    info["subpack"] = _clean_display_name(v)
                elif kl == "internal":
                    info["internal"] = v.lower() in ("1", "true", "yes")
            elif sec_kind == 2 and cur_feat is not None:
                if kl == "id" and is_valid_module_key(v):
                    cur_feat["id"] = v
                elif kl == "displayname":
                    cur_feat["display"] = _clean_display_name(v)
                elif kl == "description":
                    cur_feat["desc"] = re.sub(r"\s+", " ", v)[:200].strip()
                elif kl == "pack":
                    cur_feat["pack"] = _clean_display_name(v)
                elif kl == "subpack":
                    cur_feat["subpack"] = _clean_display_name(v)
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
        info["features"] = [f for f in info["features"] if f["id"] and f["section"] and f["key"]]
        return info

    @staticmethod
    def _read_ini_section_key(ini_path: str, section: str, key: str, default: bool,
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

    def _write_feature_ini_key(self, ini_path: str, section: str, key: str, enabled: bool,
                               on_value: str = "1", off_value: str = "0") -> None:
        full_root = os.path.realpath(self.root)
        full_ini = os.path.realpath(os.path.abspath(ini_path))
        if not (full_ini == full_root or full_ini.startswith(full_root + os.sep)):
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
        path = os.path.join(self.root, CUSTOM_PACKS_FILE)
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
        tmp = os.path.join(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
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
            ini_mods = self._read_engine_ini_mods()
            seen_keys: Dict[str, Mod] = {}
            for group in MODULE_DIRS:
                gdir = _named(self.root, group)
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
                    dll_path = self._find_module_dll(sdir, folder, mf["dll"])
                    if not dll_path:
                        continue
                    mod_key = mf["name"] if mf["name"] else (folder if is_valid_module_key(folder) else "")
                    if not mod_key:
                        continue
                    klow = mod_key.lower()
                    if mf["internal"] or klow in INTERNAL_HELPER_MODULES:
                        continue
                    if group.lower() == "ui" and klow == "menu" and not mf["display"]:
                        continue
                    rel_dll = f"{group}/{folder}/{os.path.basename(dll_path)}"
                    if klow in seen_keys:
                        seen_keys[klow].conflict = True
                        seen_keys[klow].files.append(rel_dll)
                        continue
                    mod_name = f"{group}/{mod_key}"
                    mkey = mod_name.lower()
                    m_display = mf["display"]
                    if not m_display and klow in BUILTIN_MODULE_NAMES:
                        m_display = BUILTIN_MODULE_NAMES[klow]
                    mod_desc = mf["desc"] or BUILTIN_MODULE_DESCS.get(klow, "")
                    enabled = ini_mods.get(klow, True)
                    try:
                        size = os.lstat(dll_path).st_size
                    except OSError:
                        size = 0
                    sub_pack_id, sub_pack_name = "", ""
                    if mkey in custom_packs:
                        pack_name = custom_packs[mkey]
                        pack_id = _pack_slug(pack_name)
                    elif mf["pack"]:
                        pack_name, pack_id = mf["pack"], _pack_slug(mf["pack"])
                        if mf["subpack"]:
                            sub_pack_name = mf["subpack"]
                            sub_pack_id = _subpack_slug(mf["subpack"])
                    elif group.lower() == "performance":
                        pack_name, pack_id = "Nioh 3 Engine Fix", "pack:engine-fix"
                    elif group.lower() == "mods" and klow in FIRST_PARTY_SIDE_MODS:
                        pack_name, pack_id = "Engine Fix Side Mods", "pack:side-mods"
                        sub_pack_id, sub_pack_name = FIRST_PARTY_SUB_PACKS.get(klow, ("", ""))
                    else:
                        pack_name, pack_id = "", ""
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
                        pack_id=pack_id,
                        pack_name=pack_name,
                        sub_pack_id=sub_pack_id,
                        sub_pack_name=sub_pack_name,
                    )
                    seen_keys[klow] = mod
                    mods[mkey] = mod
                    for feat in mf["features"]:
                        fname = f"Feature/{mod_key}/{feat['id']}"
                        fkey = fname.lower()
                        if fkey in mods:
                            continue
                        ini_file = feat["ini"] or mf["ini"] or f"{mod_key}.ini"
                        ini_root = feat["ini_root"] if feat["ini"] else mf["ini_root"]
                        fini_path = os.path.join(self.root if ini_root else sdir, ini_file)
                        fenabled = self._read_ini_section_key(
                            fini_path, feat["section"], feat["key"], feat["default"],
                            feat["on_value"], feat["off_value"],
                        )
                        if fkey in custom_packs:
                            f_pack_name = custom_packs[fkey]
                            f_pack_id = _pack_slug(f_pack_name)
                            f_sub_name, f_sub_id = "", ""
                        else:
                            f_pack_name = feat["pack"] or pack_name
                            f_pack_id = _pack_slug(f_pack_name) if f_pack_name else ""
                            f_sub_name = feat["subpack"] or sub_pack_name
                            f_sub_id = _subpack_slug(f_sub_name) if f_sub_name else ""
                        mods[fkey] = Mod(
                            name=fname,
                            enabled=fenabled,
                            size=0,
                            conflict=_is_link(fini_path),
                            files=[rel_dll],
                            title=titles.get(fkey, ""),
                            display_name=feat["display"] or feat["id"],
                            description=feat["desc"],
                            pack_id=f_pack_id,
                            pack_name=f_pack_name,
                            sub_pack_id=f_sub_id,
                            sub_pack_name=f_sub_name,
                            is_feature=True,
                            parent_module_key=mod_key,
                            parent_module_name=mod_name,
                            parent_enabled=enabled,
                            feature_ini_path=fini_path,
                            feature_section=feat["section"],
                            feature_key=feat["key"],
                            feature_on_value=feat["on_value"],
                            feature_off_value=feat["off_value"],
                            feature_default=feat["default"],
                            feature_live=feat["live"],
                        )
        for sk in rdb_skins.read_all(self.root):
            sname = rdb_skins.SKIN_PREFIX + sk.slug
            skey = sname.lower()
            if skey in mods:
                continue
            p_name = custom_packs.get(skey, "")
            meta = f"{sk.asset_count} asset" + ("" if sk.asset_count == 1 else "s") + (
                " · RDB" if sk.kind == "yumia" else " · Loose→RDB"
            ) + (f" · {sk.description}" if sk.description else "")
            mods[skey] = Mod(
                name=sname,
                enabled=sk.enabled,
                size=sk.size,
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

    def _sync_training_helpers(self, enabled: bool) -> None:
        mods_dir = _named(self.root, "Mods")
        if not mods_dir or not os.path.isdir(mods_dir) or _is_link(mods_dir):
            return
        for name in ("DarkRealm", "BossInsert", "EnemyAI", "TokoyamiWatch"):
            sub = _named(mods_dir, name)
            if sub and os.path.isdir(sub) and not _is_link(sub):
                try:
                    self._write_engine_ini_mod(name, enabled)
                except OSError:
                    pass

    # ---- toggle ------------------------------------------------------------
    def toggle(self, mod: Mod) -> bool:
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
            try:
                return rdb_skins.toggle_skin(self.root, slug)
            except IOError as exc:
                raise ShrineError(str(exc)) from exc
        if mod.is_module or has_module_prefix(mod.name):
            key = mod.module_key or parse_module_name(mod.name) or ""
            if not is_valid_module_key(key):
                raise ShrineError("Choose a module with a valid name.")
            if mod.conflict:
                raise ShrineError("Resolve the conflict in the game folder.")
            nxt = not mod.enabled
            self._write_engine_ini_mod(key, nxt)
            if key.lower() == "training":
                self._sync_training_helpers(nxt)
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
            os.unlink(src)
        except (OSError, NotImplementedError):
            if os.path.lexists(dst):
                raise ShrineError("Both filenames are occupied. Resolve the conflict in the game folder.")
            os.rename(src, dst)
        return not mod.enabled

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
            try:
                return rdb_skins.delete_skin(self.root, slug)
            except IOError as exc:
                raise ShrineError(str(exc)) from exc
        removed: List[str] = []
        root_abs = os.path.abspath(self.root).rstrip("\\/") + os.sep

        if mod.is_module or has_module_prefix(mod.name):
            key = mod.module_key or parse_module_name(mod.name) or ""
            if not is_valid_module_key(key) or not mod.files:
                raise ShrineError("Choose a module with a valid name.")
            dll_full = os.path.abspath(os.path.join(self.root, mod.files[0]))
            mod_dir = os.path.dirname(dll_full)
            if not mod_dir.startswith(root_abs) or os.path.abspath(mod_dir) == os.path.abspath(self.root):
                raise ShrineError("Refused unsafe module delete path.")
            if not os.path.isdir(mod_dir) or _is_link(mod_dir):
                raise ShrineError("Module folder is missing or is a link.")
            for cur, dirs, files in os.walk(mod_dir, followlinks=False):
                for n in dirs + files:
                    if _is_link(os.path.join(cur, n)):
                        raise ShrineError("Module folder contains a link and was left alone.")
            import shutil as _shutil
            _shutil.rmtree(mod_dir)
            removed.append(mod.name)
            try:
                self._write_engine_ini_mod(key, False)
            except Exception:
                pass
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
            if full_cfg.startswith(root_abs):
                os.unlink(full_cfg)
                removed.append(os.path.relpath(full_cfg, self.root).replace("\\", "/"))
        try:
            self.set_title(mod.name, "")
        except Exception:
            pass
        return removed

    # ---- custom names --------------------------------------------------------
    def _names_path(self) -> str:
        return os.path.join(self.root, NAMES_FILE)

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
        names = {k: v for k, v in names.items() if str(k).lower() != mod_name.lower()}
        if title:
            names[mod_name] = title
        tmp = os.path.join(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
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
            return "Nioh3SkillMod.asi"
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
            return "Nioh3SkillMod.asi"
        raise ShrineError("This ZIP needs manual setup. Install its files using the mod "
                          "author's instructions, then refresh the library.")

    def import_skill_pack(self, source: str, limit: int = MAX_BYTES) -> str:
        """Copy a Skill Mod v1.9 drop. Never overwrites a file. Returns the status sentence."""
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
                raise ShrineError("That folder is not the Skill Mod loader drop.")
            outside = os.path.abspath(pack)
            game = os.path.abspath(self.root)
            if outside == game or outside.startswith(game + os.sep) or game.startswith(outside + os.sep):
                raise ShrineError("Drop the mod from outside the game folder.")
            asi = _named(pack, "Nioh3SkillMod.asi")
            loader = _named(pack, "dinput8.dll")
            data = _named(pack, "Nioh3SkillMod")
            if not asi or not loader:
                raise ShrineError("That folder is not the Skill Mod loader drop.")
            if (os.path.getsize(asi) > limit or os.path.getsize(loader) > limit
                    or os.path.getsize(asi) == 0 or os.path.getsize(loader) == 0):
                raise ShrineError("Choose a mod between 1 byte and 256 MB.")
            if not _is_ual(_read_limited(loader)):
                raise ShrineError("That folder is not the Skill Mod loader drop.")
            dest_name = self._loader_dest()
            if self._occupied("Nioh3SkillMod.asi") or self._occupied("Nioh3SkillMod.asi" + PARKED):
                raise ShrineError("Nioh3SkillMod.asi already exists. The existing mod was kept.")
            created: List[str] = []
            try:
                if data and os.path.isdir(data) and not _is_link(data) and not self._occupied("Nioh3SkillMod") and not os.path.isdir(os.path.join(self.root, "Nioh3SkillMod")):
                    copied = _copy_tree(data, os.path.join(self.root, "Nioh3SkillMod"), limit)
                    created.extend(copied)
                with open(asi, "rb") as handle:
                    self._store("Nioh3SkillMod.asi", handle, os.path.getsize(asi), limit)
                created.append(os.path.join(self.root, "Nioh3SkillMod.asi" + PARKED))
                if dest_name:
                    target = os.path.join(self.root, dest_name)
                    if os.path.lexists(target):
                        raise ShrineError(dest_name + " already exists. The existing file was kept.")
                    with open(loader, "rb") as handle:
                        blob = handle.read()
                    _write_new(target, blob)
                    created.append(target)
            except Exception:
                for path in reversed(created):
                    _delete_created(path)
                raise
            if dest_name is None:
                kept = scan_ual_loaders(self.root)
                return ("Nioh3SkillMod brought in, off until you turn it on. Kept the ASI loader already named "
                        + (kept[0] if kept else "dinput8.dll") + ".")
            if dest_name.lower() == "dinput8.dll":
                return "Nioh3SkillMod brought in, off until you turn it on. The loader is dinput8.dll."
            return "Nioh3SkillMod brought in, off until you turn it on. The loader is " + dest_name + ". The existing dinput8.dll was kept."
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
        tmp = os.path.join(self.root, TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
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

    def import_paths(self, paths: List[str], auto_fix_loader: bool = True):
        """Drop handler core: returns (imported names, error strings)."""
        self.pack_notes = []
        ok, errors, files = [], [], []
        handled_dirs = set()
        for p in paths:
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
                if proxy_mod_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_proxy_mod_pack(p, MAX_BYTES)):
                    if not auto_fix_loader:
                        errors.append(os.path.basename(p) + " - Auto-fix ASI / dinput8 is Off (turn it On to convert standalone dinput8.dll to .asi).")
                        continue
                    asi_name, note = self.import_proxy_mod_pack(p)
                    ok.append(asi_name)
                    self.pack_notes.append(note)
                    if os.path.isfile(p):
                        handled_dirs.add(os.path.dirname(os.path.abspath(p)))
                    continue
                if graphics_overlay_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_graphics_overlay_pack(p, MAX_BYTES)):
                    installed, note = self.import_graphics_overlay_pack(p, auto_fix_loader=auto_fix_loader)
                    ok.extend(installed)
                    self.pack_notes.append(note)
                    if os.path.isfile(p):
                        handled_dirs.add(os.path.dirname(os.path.abspath(p)))
                    continue
                if plugin_pack_dir(p) is not None or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_plugin_pack(p, MAX_BYTES)):
                    installed, note = self.import_plugin_pack(p)
                    ok.extend(installed)
                    self.pack_notes.append(note)
                    continue
                if skill_pack_dir(p) or (os.path.isfile(p) and _ends(p, ".zip") and self._zip_is_skill_pack(p, MAX_BYTES)):
                    if not auto_fix_loader:
                        errors.append(os.path.basename(p) + " - Auto-fix ASI / dinput8 is Off (turn it On to auto-configure Skill Mod loader DLLs).")
                        continue
                files.extend(expand(p))
            except (ShrineError, OSError) as e:
                errors.append(os.path.basename(p) + " - " + str(e))
        for f in files:
            try:
                ok.append(self.import_mod(f))
                if getattr(self, "last_note", ""):
                    self.pack_notes.append(self.last_note)
            except (ShrineError, OSError) as e:
                errors.append(os.path.basename(f) + " - " + str(e))
        return ok, errors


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
    home = os.path.expanduser("~")
    roots = [
        os.path.join(home, ".steam", "steam"),
        os.path.join(home, ".local", "share", "Steam"),
        os.path.join(home, ".var", "app", "com.valvesoftware.Steam", ".local", "share", "Steam"),
        os.path.join(home, "snap", "steam", "common", ".local", "share", "Steam"),
    ]
    if os.name == "nt":
        roots.insert(0, os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Steam"))
    return [os.path.join(r, "steamapps", "common", "Nioh3") for r in roots]


def settings_path() -> str:
    base = os.environ.get("XDG_CONFIG_HOME") or os.path.join(os.path.expanduser("~"), ".config")
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA", base)
        return os.path.join(base, "Nioh3Shrine", "game-folder.txt")
    return os.path.join(base, "nioh3-shrine", "game-folder.txt")


DLC2_TIMESTAMP = 0x6B1FC343
_MIN_VALID_PE_TIMESTAMP = 0x58000000
_MAX_SCRIPT_BYTES = 1024 * 1024
_LOADER_CANDIDATES = ("dinput8.dll", "winmm.dll", "version.dll")
_FIRST_PARTY_STEMS = {
    "nioh3engine", "nioh3enginefix", "nioh3bossrematch", "nioh3training", "nioh3camkiprobe",
    "nioh3stylemeter", "nioh3framemeter", "nioh3dpsmeter", "nioh3colorfilters", "nioh3soulcores",
    "nioh3extraweapons", "nioh3artsproficiency", "nioh3playerlog",
}
_VERIFIED_PATCH_PROOF_STEMS = {"cancel", "cancelmod", "cancel_mod", "nioh3-cancel-mod"}
_OVERLAY_STEMS = {
    "dxgi", "d3d12", "d3d11", "d3d9", "reshade", "reshade64", "optiscaler", "specialk", "specialk64",
}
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
    active = os.path.join(root, rel)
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
    t318 = _read_small_text(os.path.join(root, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"))
    if t318 and _SKILL_318_OLD.search(t318) and not _SKILL_318_NEW.search(t318):
        reasons.append("scripts/items/318.enable.lua writes pre-DLC2 offset +0xB440 (corrupts live Character memory on DLC2)")
    t1 = _read_small_text(os.path.join(root, "Nioh3SkillMod", "scripts", "items", "1.enable.lua"))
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
        badge="⚠ OUTDATED FOR DLC2",
        short_reason="Pre-DLC2 Skill Mod — crashes / corrupts memory on DLC2",
        detail="Nioh3SkillMod is built for an older Nioh 3 patch (" + "; ".join(reasons)
        + "). Disable it until a DLC2 update is released.",
        mod_timestamp=ts or 0,
    )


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
        if stem == "nioh3skillmod":
            issue = _inspect_skill_mod(root, mod)
            if issue is not None:
                report.per_mod[mod.name.lower()] = issue
                if mod.enabled and not mod.conflict:
                    report.enabled_outdated.append(issue)
            continue
        if stem in _FIRST_PARTY_STEMS or stem in _VERIFIED_PATCH_PROOF_STEMS or stem in _OVERLAY_STEMS:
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
                "If you hit freezes or crashes, toggle it Off to test.",
                mod_timestamp=ts,
            )
            report.per_mod[mod.name.lower()] = warn
            if mod.enabled and not mod.conflict:
                report.enabled_pre_patch.append(warn)
    return report


def log_activity(root: str, action: str, detail: str) -> None:
    """Append one line to <game>/shrine-activity.log (same file and format as the Windows Mod Forge). Fail-soft."""
    try:
        path = os.path.join(root, "shrine-activity.log")
        if not os.path.isdir(root) or _is_link(path):
            return
        if os.path.isfile(path) and os.path.getsize(path) >= 512 * 1024:
            os.replace(path, path + ".old")
        line = (time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime()) + " [" + (action or "EVENT").strip().upper() + "] "
                + " ".join((detail or "").split())[:500] + "\n")
        with open(path, "a", encoding="utf-8") as fh:
            fh.write(line)
    except OSError:
        pass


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
            "Categories=Game;Utility;\n"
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


def engine_fix_dir(root: str) -> str:
    """Folder of Nioh3EngineFix.dll: Performance/EngineFix (layout 2) or the game folder (layout 1)."""
    ef = _ci_join(root, "Performance", "EngineFix")
    if os.path.isdir(ef):
        return ef
    return root if _named(root, "Nioh3EngineFix.asi") else ef


def crash_reports_dir(root: str) -> str:
    primary = _ci_join(engine_fix_dir(root), "Nioh3CrashReports")
    legacy = _ci_join(root, "Nioh3CrashReports")
    if os.path.isdir(primary):
        return primary
    if os.path.isdir(legacy):
        return legacy
    return primary


def latest_update_backup(root: str) -> Optional[str]:
    try:
        names = [n for n in os.listdir(root) if n.lower().startswith("shrine-update-backup-")
                 and os.path.isdir(os.path.join(root, n)) and not _is_link(os.path.join(root, n))]
    except OSError:
        return None
    return os.path.join(root, max(names, key=str.lower)) if names else None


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

    add(root)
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
    rel = os.path.relpath(d, root)
    return "" if rel == "." else rel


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
    shown = BUILTIN_MODULE_NAMES.get(module)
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

    add(GROUP_GAME, "Nioh 3 game folder", "Where Nioh3.exe lives. The mod folders below are all inside it.", g())
    add(GROUP_GAME, "Mods", "Gameplay mods (Boss Rematch, Training, meters...). One subfolder per mod.", g("Mods"))
    add(GROUP_GAME, "Performance", "Engine Fix performance modules. One subfolder per module.", g("Performance"))
    add(GROUP_GAME, "Performance/EngineFix", "Engine Fix: its DLL, Nioh3EngineFix.ini, log and crash files.",
        g("Performance", "EngineFix"))
    add(GROUP_GAME, "Performance/FpsShaders", "Shader Optimizer & VRS module and its settings.", g("Performance", "FpsShaders"))
    add(GROUP_GAME, "UI", "UI and HUD modules.", g("UI"))
    add(GROUP_GAME, f"Outfit mods ({rdb_skins.SKINS_FOLDER})", "Outfit and skin mods Mod Forge manages, one folder per outfit.",
        g(rdb_skins.SKINS_FOLDER))
    add(GROUP_GAME, "Loose File Loader folder (mods)",
        "Kassent's Loose File Loader reads replacement game files from <game>/mods (Wine matches it to Mods).", g("mods"))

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
    add(GROUP_LOGS, "Crash reports (Nioh3CrashReports)", "Game crash reports Engine Fix writes beside its DLL.",
        crash_reports_dir(root) if game else None)
    add(GROUP_LOGS, "Sent reports (Nioh3Reports)", "Copies of the bug reports sent from the in-game menu, and reports.log.",
        _ci_join(engine_fix_dir(root), "Nioh3Reports") if game else None)

    add(GROUP_BACKUPS, "Latest mod update backup", "Old files the mod updater replaced (shrine-update-backup-<date>).",
        latest_update_backup(root) if game else None)
    add(GROUP_BACKUPS, "Old .asi backups", "Stale .asi copies moved out of update, scripts and plugins.", g("Nioh3-old-asi-backup"))
    add(GROUP_BACKUPS, "Loader fix backup", "Loader files saved before Mod Forge fixed an ASI loader clash.", g("shrine-coexist-backup"))
    add(GROUP_BACKUPS, "Original root.rdb", "Untouched copy of the game's root.rdb, kept while outfit mods are baked in.",
        g("package", "root.rdb" + rdb_skins.ORIG_SUFFIX), True)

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
