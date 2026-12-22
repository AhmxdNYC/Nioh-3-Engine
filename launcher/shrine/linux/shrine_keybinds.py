"""Shrine keybind discovery, conflict detection, rebinding, and auto-resolution (Linux/Proton).

Mirrors launcher/forge-core/Keybinds.cs feature-for-feature using Python stdlib only
(zero external dependencies):
- Formats: KeyName, VkDecimal, VkHexOrAuto, ReshadeTuple, Gamepad, SkillModYaml.
- Sources: EngineFix, BossRematch, Training, Manifest Type=key rows, OptiScaler.ini,
  ReShade.ini, Nioh3SkillMod/SkillMod.yaml (fallback SkillMod.default.yaml),
  plugins/YokaiMorphRevival.ini, nioh3fps.ini, and generic 3rd-party .asi /
  plugins/*.dll companion .ini files (fail-soft, skips symlinks and >256 KB).
- Dynamic mod-aware conflict grouping ONLY among active enabled mods & features.
- Atomic comment-preserving writes for both INI and SkillMod.yaml, plus 1-click
  priority-ordered Auto-Resolve.
"""
from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
import os
from typing import Dict, List, Optional, Set, Tuple
import uuid

import forge_layout
import mod_catalog
import shrine_lib as lib
import shrine_settings as settings_mod
import ini_defaults

MAX_THIRD_PARTY_INI_BYTES = 262144  # 256 KB fail-soft cap


class KeybindFormat(str, Enum):
    KEY_NAME = "KeyName"            # EngineFix / BossRematch / YokaiMorphRevival / Nioh3fps
    VK_DECIMAL = "VkDecimal"        # Training / manifest.ini / FrameGenToggle
    VK_HEX_OR_AUTO = "VkHexOrAuto"  # OptiScaler: 0x2D, auto, 0
    RESHADE_TUPLE = "ReshadeTuple"  # ReShade: 36,0,0,0 (vk,ctrl,shift,alt)
    GAMEPAD = "Gamepad"             # EngineFix HoldButton / BossRematch PadGesture / Training ReturnGate
    SKILL_MOD_YAML = "SkillModYaml" # Nioh3SkillMod/SkillMod.yaml: general -> menu_key: F5


@dataclass
class KeybindEntry:
    id: str
    mod_key: str
    mod_display_name: str
    is_mod_enabled: bool
    is_feature_enabled: bool = True
    priority: int = 5  # Lower keeps its binding during Auto-Resolve (1=EngineFix .. 5=Overlays/3rd-party)
    label: str = ""
    help: str = ""
    ini_path: str = ""
    ini_display: str = ""
    section: str = ""
    key: str = ""
    raw_value: str = ""
    default_value: str = ""
    format: KeybindFormat = KeybindFormat.KEY_NAME
    requires_shift: bool = False
    is_triple_tap: bool = False
    menu_gesture: Optional[str] = None  # the mod menu's controller row: [Menu] Gesture, "TripleTap" or "Hold"
    supports_modifiers: bool = False
    editable: bool = True
    keys: Optional[Tuple[int, ...]] = None  # the key codes its mod reads; None = every key with a code, see takes()
    never_off: bool = False  # the mod has no "no key": it takes its default instead
    needs_engine_signal: bool = False
    auto_default_name: str = ""

    # Parsed normalized state
    vk_code: int = 0
    ctrl: bool = False
    shift: bool = False
    alt: bool = False
    canonical_key: str = ""
    display_key: str = "Off"
    conflict_group: int = 0
    conflicts_with: List[str] = field(default_factory=list)

    @property
    def keys_text(self) -> str:
        """What the player can press: "F1–F12, Insert, or Home"."""
        if self.keys is None:
            text = "any key except the arrow keys"
        elif all(k in self.keys for k in KeyMap.F_KEYS):
            rest = [KeyMap.vk_to_display(k) for k in self.keys if k not in KeyMap.F_KEYS]
            text = "F1–F12" + "".join(f", {r}" for r in rest[:-1]) + (f", or {rest[-1]}" if rest else "")
        else:
            text = " or ".join(KeyMap.vk_to_display(k) for k in self.keys)
        return text + (" (optionally with Ctrl, Shift, or Alt)" if self.supports_modifiers else "")

    def takes(self, vk: int) -> bool:
        """The same rules as KeybindEntry.Takes in forge-core/Keybinds.cs: a key goes into an ini only when its mod reads it."""
        if vk <= 0:
            return not self.never_off
        if self.keys is not None:
            return vk in self.keys
        if self.format == KeybindFormat.KEY_NAME and vk not in KeyMap.BY_VK:
            return False  # these mods read a name
        return not 0x25 <= vk <= 0x28  # a controller layout that sends the arrow keys would press it

    @property
    def is_active(self) -> bool:
        return bool(self.is_mod_enabled and self.is_feature_enabled and self.canonical_key)

    @property
    def is_modified(self) -> bool:
        return (self.raw_value or "").strip().lower() != (self.default_value or "").strip().lower()

    def matches(self, query: str) -> bool:
        if not query or not query.strip():
            return True
        hay = "|".join([
            self.mod_display_name or "",
            self.label or "",
            self.display_key or "",
            self.canonical_key or "",
            self.section or "",
            self.key or "",
            self.ini_display or "",
            self.help or "",
            "conflict clash duplicate" if self.conflict_group > 0 else "",
        ]).lower()
        return all(w in hay for w in query.lower().split())


@dataclass
class KeybindConflict:
    group_id: int
    canonical_key: str
    display_key: str
    entries: List[KeybindEntry] = field(default_factory=list)


@dataclass
class ResolveOutcome:
    resolved_count: int = 0
    remaining_conflicts: int = 0
    changes: List[str] = field(default_factory=list)
    message: str = ""


@dataclass(frozen=True)
class _KeyDef:
    vk: int
    name: str
    display: str
    aliases: Tuple[str, ...]
    safe_for_engine_name: bool


def _build_key_defs() -> Tuple[_KeyDef, ...]:
    defs: List[_KeyDef] = []
    for i in range(1, 13):
        fn = f"F{i}"
        defs.append(_KeyDef(0x6F + i, fn, fn, (fn,), True))
    for d in range(0, 10):
        ds = str(d)
        defs.append(_KeyDef(0x30 + d, ds, ds, (ds, f"D{ds}"), False))
    for c in range(ord("A"), ord("Z") + 1):
        cs = chr(c)
        defs.append(_KeyDef(c, cs, cs, (cs,), False))
    for n in range(0, 10):
        ns = f"Numpad{n}"
        defs.append(_KeyDef(0x60 + n, ns, f"Num {n}", (ns, f"NumPad{n}", f"Num{n}", f"NP{n}"), False))
    defs.extend([
        _KeyDef(0x2D, "Insert", "Insert", ("Insert", "Ins"), True),
        _KeyDef(0x2E, "Delete", "Delete", ("Delete", "Del"), False),
        _KeyDef(0x24, "Home", "Home", ("Home",), True),
        _KeyDef(0x23, "End", "End", ("End",), True),
        _KeyDef(0x21, "PageUp", "Page Up", ("PageUp", "PgUp", "Prior", "Page Up"), True),
        _KeyDef(0x22, "PageDown", "Page Down", ("PageDown", "PgDn", "Next", "Page Down"), True),
        _KeyDef(0x13, "Pause", "Pause", ("Pause", "Break"), True),
        _KeyDef(0x91, "ScrollLock", "Scroll Lock", ("ScrollLock", "Scroll", "ScrLk"), True),
        _KeyDef(0x1B, "Escape", "Esc", ("Escape", "Esc"), False),
        _KeyDef(0x09, "Tab", "Tab", ("Tab",), False),
        _KeyDef(0x20, "Space", "Space", ("Space", "Spacebar"), False),
        _KeyDef(0x08, "Backspace", "Backspace", ("Backspace", "Back"), False),
        _KeyDef(0x0D, "Enter", "Enter", ("Enter", "Return"), False),
        _KeyDef(0xC0, "Tilde", "~", ("Tilde", "Grave", "Oem3", "OemTilde", "`", "~"), False),
        _KeyDef(0xBD, "Minus", "-", ("Minus", "OemMinus", "-"), False),
        _KeyDef(0xBB, "Equals", "=", ("Equals", "Plus", "OemPlus", "="), False),
        _KeyDef(0x6A, "Multiply", "Num *", ("Multiply", "Num*"), False),
        _KeyDef(0x6B, "Add", "Num +", ("Add", "Num+"), False),
        _KeyDef(0x6D, "Subtract", "Num -", ("Subtract", "Num-"), False),
        _KeyDef(0x6F, "Divide", "Num /", ("Divide", "Num/"), False),
        _KeyDef(0xA4, "LAlt", "Left Alt", ("LAlt", "LeftAlt", "LMENU"), False),
        _KeyDef(0xA5, "RAlt", "Right Alt", ("RAlt", "RightAlt", "RMENU"), False),
        _KeyDef(0xA2, "LCtrl", "Left Ctrl", ("LCtrl", "LeftCtrl", "LCONTROL"), False),
        _KeyDef(0xA3, "RCtrl", "Right Ctrl", ("RCtrl", "RightCtrl", "RCONTROL"), False),
        _KeyDef(0xA0, "LShift", "Left Shift", ("LShift", "LeftShift"), False),
        _KeyDef(0xA1, "RShift", "Right Shift", ("RShift", "RightShift"), False),
        _KeyDef(0x05, "M4", "Mouse 4", ("M4", "Mouse4", "XButton1", "MB4"), False),
        _KeyDef(0x06, "M5", "Mouse 5", ("M5", "Mouse5", "XButton2", "MB5"), False),
    ])
    return tuple(defs)


class KeyMap:
    ALL_KEYS: Tuple[_KeyDef, ...] = _build_key_defs()
    BY_VK: Dict[int, _KeyDef] = {}
    BY_NAME: Dict[str, _KeyDef] = {}

    # Curated safe auto-resolve order: uncommon function/navigation/numpad keys
    SAFE_AUTO_RESOLVE_POOL: Tuple[int, ...] = (
        0x7A,  # F11
        0x7B,  # F12
        0x75,  # F6
        0x74,  # F5
        0x73,  # F4
        0x72,  # F3
        0x71,  # F2
        0x70,  # F1
        0x2D,  # Insert
        0x23,  # End
        0x21,  # PageUp
        0x22,  # PageDown
        0x24,  # Home
        0x13,  # Pause
        0x91,  # ScrollLock
        0x2E,  # Delete
        0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,  # Numpad 0..9
    )

    GAMEPAD_CHOICES: Tuple[str, ...] = (
        "Start", "Back", "L3", "R3", "LB", "RB", "Back+Start", "L3+R3", "LB+RB", "None",
    )

    _TK_KEYSYM_TO_VK: Dict[str, int] = {
        **{f"f{i}": 0x6F + i for i in range(1, 13)},
        **{str(d): 0x30 + d for d in range(0, 10)},
        **{chr(c).lower(): c for c in range(ord("A"), ord("Z") + 1)},
        **{f"kp_{n}": 0x60 + n for n in range(0, 10)},
        "insert": 0x2D,
        "delete": 0x2E,
        "home": 0x24,
        "end": 0x23,
        "prior": 0x21,
        "page_up": 0x21,
        "next": 0x22,
        "page_down": 0x22,
        "pause": 0x13,
        "break": 0x13,
        "scroll_lock": 0x91,
        "escape": 0x1B,
        "tab": 0x09,
        "space": 0x20,
        "backspace": 0x08,
        "return": 0x0D,
        "kp_enter": 0x0D,
        "grave": 0xC0,
        "asciitilde": 0xC0,
        "minus": 0xBD,
        "underscore": 0xBD,
        "equal": 0xBB,
        "plus": 0xBB,
        "kp_multiply": 0x6A,
        "kp_add": 0x6B,
        "kp_subtract": 0x6D,
        "kp_divide": 0x6F,
    }

    _TK_MOD_KEYSYM_TO_VK: Dict[str, int] = {
        "alt_l": 0xA4,
        "alt_r": 0xA5,
        "control_l": 0xA2,
        "control_r": 0xA3,
        "shift_l": 0xA0,
        "shift_r": 0xA1,
    }

    MENU_KEYS: Tuple[int, ...] = tuple(k.vk for k in ALL_KEYS if k.safe_for_engine_name)
    F_KEYS: Tuple[int, ...] = tuple(range(0x70, 0x7C))

    @classmethod
    def vk_to_ini_name(cls, vk: int) -> str:
        if vk <= 0:
            return "None"
        d = cls.BY_VK.get(vk)
        if d is not None:
            return d.name
        return f"0x{vk:02X}"

    # Keys that are only shown. No _KeyDef: a name for them would go into the inis of mods that may not know it.
    OTHER_KEYS = {
        0x01: "Left mouse button", 0x02: "Right mouse button", 0x04: "Middle mouse button", 0x10: "Shift", 0x11: "Ctrl", 0x12: "Alt",
        0x14: "Caps Lock", 0x25: "Left arrow", 0x26: "Up arrow", 0x27: "Right arrow", 0x28: "Down arrow", 0x2C: "Print Screen",
        0x5B: "Left Windows", 0x5C: "Right Windows", 0x5D: "Menu key", 0x6E: "Num .", 0x90: "Num Lock", 0xBA: ";",
        0xBC: ",", 0xBE: ".", 0xBF: "/", 0xDB: "[", 0xDC: "\\", 0xDD: "]",
        0xDE: "'", 0xE2: "< >"
    }

    @classmethod
    def vk_to_display(cls, vk: int) -> str:
        if vk <= 0:
            return "Off"
        d = cls.BY_VK.get(vk)
        if d is not None:
            return d.display
        if vk in cls.OTHER_KEYS:
            return cls.OTHER_KEYS[vk]
        return f"VK 0x{vk:02X}"

    @classmethod
    def tk_keysym_to_vk(cls, keysym: str, allow_modifiers: bool = False) -> int:
        if not keysym:
            return 0
        low = keysym.lower()
        if low in cls._TK_MOD_KEYSYM_TO_VK:
            return cls._TK_MOD_KEYSYM_TO_VK[low] if allow_modifiers else 0
        if low in ("super_l", "super_r", "meta_l", "meta_r", "win_l", "win_r"):
            return 0
        return cls._TK_KEYSYM_TO_VK.get(low, 0)

    @classmethod
    def try_parse_vk_token(cls, raw: str) -> Tuple[bool, int]:
        if not raw or not raw.strip():
            return False, 0
        s = raw.strip()
        low = s.lower()
        if low in ("none", "off", "disabled", "0", "0x0", "0x00"):
            return True, 0
        d = cls.BY_NAME.get(low)
        if d is not None:
            return True, d.vk
        if low.startswith("0x"):
            try:
                parsed = int(s[2:], 16)
            except ValueError:
                return False, 0
            if 0 < parsed <= 254:
                return True, parsed
            return False, 0
        try:
            parsed = int(s, 10)
        except ValueError:
            return False, 0
        if 0 < parsed <= 254:
            return True, parsed
        return False, 0

    @classmethod
    def try_parse_generic_key_expression(cls, raw: str) -> Tuple[bool, int, bool, bool, bool]:
        if not raw or not raw.strip():
            return False, 0, False, False, False
        s = raw.strip()
        low = s.lower()
        if low in ("none", "off", "0"):
            return True, 0, False, False, False

        # ReShade-like "vk,ctrl,shift,alt"
        comma = s.split(",")
        if len(comma) == 4:
            try:
                v = int(comma[0].strip(), 10)
                c = int(comma[1].strip(), 10)
                sh = int(comma[2].strip(), 10)
                al = int(comma[3].strip(), 10)
            except ValueError:
                pass
            else:
                if 0 <= v <= 254:
                    return True, v, c != 0, sh != 0, al != 0

        # "Ctrl+Shift+F9" style
        parts = [p.strip() for p in s.split("+") if p.strip()]
        if len(parts) > 1:
            ctrl = shift = alt = False
            for p in parts[:-1]:
                pl = p.lower()
                if pl in ("ctrl", "control"):
                    ctrl = True
                elif pl == "shift":
                    shift = True
                elif pl == "alt":
                    alt = True
                else:
                    return False, 0, False, False, False
            ok, vk = cls.try_parse_vk_token(parts[-1])
            return ok, vk, ctrl, shift, alt

        ok, vk = cls.try_parse_vk_token(s)
        return ok, vk, False, False, False

    @classmethod
    def build_canonical_keyboard(cls, vk: int, ctrl: bool, shift: bool, alt: bool, triple_tap: bool) -> str:
        if vk <= 0:
            return ""
        parts: List[str] = []
        if triple_tap:
            parts.append("TRIPLE")
        if ctrl:
            parts.append("CTRL")
        if shift:
            parts.append("SHIFT")
        if alt:
            parts.append("ALT")
        parts.append(cls.vk_to_ini_name(vk).upper())
        return "KB:" + "+".join(parts)

    @classmethod
    def build_display_keyboard(cls, vk: int, ctrl: bool, shift: bool, alt: bool, triple_tap: bool, is_auto: bool) -> str:
        if vk <= 0:
            return "Off"
        parts: List[str] = []
        if ctrl:
            parts.append("Ctrl")
        if shift:
            parts.append("Shift")
        if alt:
            parts.append("Alt")
        parts.append(cls.vk_to_display(vk))
        joined = " + ".join(parts)
        if triple_tap:
            joined += " ×3"
        if is_auto:
            joined += " (auto)"
        return joined

    @classmethod
    def normalize_gamepad(cls, raw: str) -> str:
        if not raw or not raw.strip():
            return ""
        s = raw.strip()
        if s.lower() in ("none", "off", "0"):
            return ""
        parts = [p.strip() for p in s.split("+") if p.strip()]
        norm: List[str] = []
        for p in parts:
            t = p.upper()
            if t in ("VIEW", "SELECT"):
                t = "BACK"
            elif t in ("OPTIONS", "MENU"):
                t = "START"
            elif t == "L1":
                t = "LB"
            elif t == "R1":
                t = "RB"
            norm.append(t)
        norm.sort()
        return "PAD:" + "+".join(norm)

    @classmethod
    def format_gamepad_xinput_mask(cls, raw: str) -> str:
        try:
            mask = int((raw or "").strip(), 10)
        except ValueError:
            return "Off"
        if mask <= 0:
            return "Off"
        names: List[str] = []
        for bit, lbl in (
            (0x0001, "D-Up"),
            (0x0002, "D-Down"),
            (0x0004, "D-Left"),
            (0x0008, "D-Right"),
            (0x0010, "Start"),
            (0x0020, "Back"),
            (0x0040, "L3"),
            (0x0080, "R3"),
            (0x0100, "LB"),
            (0x0200, "RB"),
            (0x1000, "A / Cross"),
            (0x2000, "B / Circle"),
            (0x4000, "X / Square"),
            (0x8000, "Y / Triangle"),
        ):
            if mask & bit:
                names.append(lbl)
        return " + ".join(names) if names else f"0x{mask:04X}"

    @classmethod
    def format_value_for_ini(cls, entry: KeybindEntry, vk: int, ctrl: bool, shift: bool, alt: bool) -> str:
        fmt = entry.format
        if fmt in (KeybindFormat.KEY_NAME, KeybindFormat.SKILL_MOD_YAML):
            if vk <= 0:
                return "None"
            if entry.supports_modifiers and (ctrl or shift or alt):
                parts: List[str] = []
                low_mod = fmt == KeybindFormat.SKILL_MOD_YAML
                if ctrl:
                    parts.append("ctrl" if low_mod else "Ctrl")
                if shift:
                    parts.append("shift" if low_mod else "Shift")
                if alt:
                    parts.append("alt" if low_mod else "Alt")
                parts.append(cls.vk_to_ini_name(vk))
                return "+".join(parts)
            return cls.vk_to_ini_name(vk)
        if fmt == KeybindFormat.VK_DECIMAL:
            return "0" if vk <= 0 else str(vk)
        if fmt == KeybindFormat.VK_HEX_OR_AUTO:
            return "0" if vk <= 0 else f"0x{vk:02X}"
        if fmt == KeybindFormat.RESHADE_TUPLE:
            if vk <= 0:
                return "0,0,0,0"
            return f"{vk},{1 if ctrl else 0},{1 if shift else 0},{1 if alt else 0}"
        return "None" if vk <= 0 else cls.vk_to_ini_name(vk)


for _k in KeyMap.ALL_KEYS:
    KeyMap.BY_VK.setdefault(_k.vk, _k)
    KeyMap.BY_NAME[_k.name.lower()] = _k
    KeyMap.BY_NAME[_k.display.lower()] = _k
    for _alias in _k.aliases:
        KeyMap.BY_NAME.setdefault(_alias.lower(), _k)


NON_KEY_GENERIC_NAMES: Set[str] = {
    n.lower() for n in (
        "PadListGuard", "PadMapLock", "HoldKeyGap", "ButtonStyle", "PadDebug", "PadLatency",
        "PadLatencyReportSec", "SteamKeyboard",
        "BindFlushProbe", "MergeAcrossBinds", "IK_PadWaitCapMs", "PadPollFast", "KeyScanFast",
        "ComboMs", "ComboStep", "ComboBonus", "ComboBonusStep", "ComboBonusMax",
        "OverlayMenu", "FormKey", "FormSizeTriggerX", "FormHugeTriggerX", "Hotkeys",
        "BossHotkeys", "BossHotkeysShift", "PadGesture", "ReturnGateOpenButtons",
    )
}


def looks_like_keybind_name(key: str) -> bool:
    if not key or not key.strip():
        return False
    low = key.strip().lower()
    if low in NON_KEY_GENERIC_NAMES:
        return False
    for bad in ("delay", "ms", "sec", "count", "scale", "opacity", "color", "size", "enable", "show", "log", "probe"):
        if bad in low:
            return False
    return (
        low.endswith("key")
        or low.endswith("hotkey")
        or low.endswith("shortcut")
        or low.endswith("bind")
        or "hotkey" in low
        or "shortcut" in low
        or "keybind" in low
        or low == "key"
    )


def guess_format(raw: str) -> KeybindFormat:
    s = (raw or "").strip()
    if len(s.split(",")) == 4:
        return KeybindFormat.RESHADE_TUPLE
    if s.lower().startswith("0x"):
        return KeybindFormat.VK_HEX_OR_AUTO
    try:
        int(s, 10)
        return KeybindFormat.VK_DECIMAL
    except ValueError:
        return KeybindFormat.KEY_NAME


def _norm_path(path: str) -> str:
    return os.path.normcase(os.path.abspath(path))


def _find_regular_file(directory: str, name: str) -> Optional[str]:
    if not directory or not os.path.isdir(directory) or lib._is_link(directory):
        return None
    found = lib._named(directory, name)
    if found and os.path.isfile(found) and not lib._is_link(found):
        return found
    return None


def _file_exists_ci(directory: str, name: str) -> bool:
    found = lib._named(directory, name)
    return bool(found and os.path.isfile(found))


def _read_ini_preserving_case(path: str, max_bytes: Optional[int] = None) -> List[Tuple[str, List[Tuple[str, str]]]]:
    """Read INI file returning [(section_name, [(key, val), ...])] preserving original case.
    Fail-soft: returns [] for missing, symlink, oversized, or unreadable files."""
    if not path or not os.path.isfile(path) or lib._is_link(path):
        return []
    try:
        if max_bytes is not None and os.lstat(path).st_size > max_bytes:
            return []
        with open(path, "rb") as f:
            raw_bytes = f.read()
        text, _ = lib._decode_ini_bytes(raw_bytes)
    except OSError:
        return []

    sections_order: List[str] = []
    sec_case_map: Dict[str, str] = {}
    sec_keys: Dict[str, List[Tuple[str, str]]] = {}
    sec_seen_keys: Dict[str, Set[str]] = {}

    cur_sec = ""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line[0] in (";", "#"):
            continue
        if line[0] == "[" and "]" in line:
            sec_raw = line[1 : line.index("]")].strip()
            sl = sec_raw.lower()
            if sl not in sec_case_map:
                sec_case_map[sl] = sec_raw
                sections_order.append(sl)
                sec_keys[sl] = []
                sec_seen_keys[sl] = set()
            cur_sec = sl
            continue
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        k_clean = k.strip()
        kl = k_clean.lower()
        if not kl:
            continue
        if cur_sec not in sec_case_map:
            sec_case_map[cur_sec] = cur_sec
            sections_order.append(cur_sec)
            sec_keys[cur_sec] = []
            sec_seen_keys[cur_sec] = set()
        if kl not in sec_seen_keys[cur_sec]:
            sec_seen_keys[cur_sec].add(kl)
            sec_keys[cur_sec].append((k_clean, settings_mod._strip_inline_comment(v)))

    return [(sec_case_map[sl], sec_keys[sl]) for sl in sections_order]


def read_skill_mod_yaml_menu_key(yaml_path: str) -> Optional[str]:
    """Read general.menu_key from Nioh3SkillMod/SkillMod.yaml without external YAML libs."""
    if not yaml_path or not os.path.isfile(yaml_path) or lib._is_link(yaml_path):
        return None
    try:
        if os.lstat(yaml_path).st_size > 2 * 1024 * 1024:
            return None
        with open(yaml_path, "rb") as f:
            text, _ = lib._decode_ini_bytes(f.read())
    except OSError:
        return None

    in_general = False
    for raw_line in text.splitlines():
        if not raw_line:
            continue
        trimmed = raw_line.strip()
        if not trimmed or trimmed.startswith("#"):
            continue
        if not raw_line[0].isspace():
            in_general = trimmed.lower().startswith("general:")
            continue
        if not in_general:
            continue
        if trimmed.lower().startswith("menu_key:"):
            rest = trimmed[len("menu_key:") :].strip()
            hash_idx = rest.find("#")
            if hash_idx >= 0:
                rest = rest[:hash_idx].strip()
            return rest.strip("\"'")
    return None


def write_skill_mod_yaml_menu_key(root: str, yaml_path: str, new_value: str) -> None:
    """Atomically update general.menu_key in SkillMod.yaml while preserving comments and other YAML items."""
    settings_mod._ensure_inside(root, yaml_path)
    full_target = os.path.abspath(yaml_path)
    parent = os.path.dirname(full_target)
    os.makedirs(parent, exist_ok=True)
    if lib._is_link(parent):
        raise lib.ShrineError("Target SkillMod folder is a link. It was left alone.")
    if os.path.lexists(full_target) and (os.path.isdir(full_target) or lib._is_link(full_target)):
        raise lib.ShrineError("SkillMod.yaml is a link. It was left alone.")

    default_yaml = _find_regular_file(parent, "SkillMod.default.yaml")
    enc = "utf-8"
    nl = "\r\n" if os.name == "nt" else "\n"
    if os.path.isfile(full_target):
        with open(full_target, "rb") as f:
            text, enc = lib._decode_ini_bytes(f.read())
        nl = "\r\n" if "\r\n" in text else "\n"
    elif default_yaml:
        with open(default_yaml, "rb") as f:
            text, enc = lib._decode_ini_bytes(f.read())
        nl = "\r\n" if "\r\n" in text else "\n"
    else:
        text = f"general:{nl}  menu_key: {new_value}{nl}"

    lines = text.splitlines()
    in_general = False
    general_line = -1
    replaced = False
    for i, raw in enumerate(lines):
        trimmed = raw.strip()
        if not trimmed or trimmed.startswith("#"):
            continue
        if not raw[0].isspace():
            in_general = trimmed.lower().startswith("general:")
            if in_general and general_line < 0:
                general_line = i
            continue
        if in_general and trimmed.lower().startswith("menu_key:"):
            colon = raw.find(":")
            prefix = raw[: colon + 1]
            rest = raw[colon + 1 :]
            hash_idx = rest.find("#")
            tail = ("  " + rest[hash_idx:]) if hash_idx >= 0 else ""
            lines[i] = f"{prefix} {new_value}{tail}"
            replaced = True
            break

    if not replaced:
        if general_line >= 0:
            lines.insert(general_line + 1, f"  menu_key: {new_value}")
        else:
            lines.append("general:")
            lines.append(f"  menu_key: {new_value}")

    payload = lib._encode_ini_text(nl.join(lines) + nl, enc)
    tmp = os.path.join(parent, lib.TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
    try:
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
        with os.fdopen(fd, "wb") as fout:
            fout.write(payload)
            fout.flush()
            os.fsync(fout.fileno())
        if lib._is_link(full_target):
            raise lib.ShrineError("SkillMod.yaml is a link. It was left alone.")
        os.replace(tmp, full_target)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def parse_entry(entry: KeybindEntry) -> None:
    entry.vk_code = 0
    entry.ctrl = False
    entry.shift = entry.requires_shift
    entry.alt = False
    entry.canonical_key = ""
    entry.display_key = "Off"

    raw = (entry.raw_value or "").strip()
    if entry.format == KeybindFormat.GAMEPAD:
        try:
            mask = int(raw, 10)
        except ValueError:
            entry.canonical_key = KeyMap.normalize_gamepad(raw)
            entry.display_key = raw if entry.canonical_key else "Off"
            if entry.menu_gesture is not None:
                _show_gesture(entry, raw)
        else:
            entry.display_key = KeyMap.format_gamepad_xinput_mask(raw)
            entry.canonical_key = f"PADMASK:{mask:04X}" if mask > 0 else ""
        return

    is_auto = False
    vk = 0
    ctrl = shift = alt = False

    if entry.format == KeybindFormat.VK_HEX_OR_AUTO and raw.lower() == "auto":
        is_auto = True
        _, vk = KeyMap.try_parse_vk_token(entry.auto_default_name)
    else:
        _, vk, ctrl, shift, alt = KeyMap.try_parse_generic_key_expression(raw)

    if entry.requires_shift and vk > 0:
        shift = True
    entry.vk_code = vk
    entry.ctrl = ctrl
    entry.shift = shift
    entry.alt = alt
    entry.canonical_key = KeyMap.build_canonical_keyboard(vk, ctrl, shift, alt, entry.is_triple_tap)
    entry.display_key = KeyMap.build_display_keyboard(vk, ctrl, shift, alt, entry.is_triple_tap, is_auto)


def _show_gesture(entry: KeybindEntry, button: str) -> None:
    """"Start ×3" or "Hold Start": the button and what to do with it. Only shown; the ini keeps the button alone."""
    if not entry.canonical_key:
        entry.help = "No controller button opens the mod menu. Pick one here, for example Start."
        return
    hold = (entry.menu_gesture or "").strip().lower() == "hold"
    entry.display_key = f"Hold {button}" if hold else f"{button} ×3"
    entry.help = (f"Hold {button}" if hold else f"Press {button} 3 times quickly") + " on the controller to open or close the mod menu."


class KeybindStore:
    def __init__(self, game_root: str):
        self.root = os.path.abspath(game_root)
        self.entries: List[KeybindEntry] = []
        self.conflicts: List[KeybindConflict] = []

    def _rel(self, full_path: str) -> str:
        try:
            return (forge_layout.rel(self.root, full_path) or os.path.relpath(full_path, self.root)).replace("\\", "/")
        except ValueError:
            return os.path.basename(full_path)

    def _add_entry(self, entry: KeybindEntry) -> None:
        parse_entry(entry)
        self.entries.append(entry)

    def reload(self, library: Optional[lib.Library], settings_store: Optional[settings_mod.SettingsStore]) -> None:
        self.entries.clear()
        self.conflicts.clear()
        if library is None or settings_store is None:
            return

        try:
            mods = library.read()
        except Exception:
            mods = []

        enabled_mods: Dict[str, bool] = {}
        any_layout2 = _file_exists_ci(self.root, lib.ENGINE_ASI) or _file_exists_ci(
            self.root, lib.ENGINE_ASI + lib.PARKED
        )
        engine_asi_on = _file_exists_ci(self.root, lib.ENGINE_ASI)

        for m in mods:
            if m.module_key:
                enabled_mods[m.module_key.lower()] = bool(m.enabled and engine_asi_on)
            else:
                stem = os.path.splitext(os.path.basename(m.name))[0]
                enabled_mods[m.name.lower()] = bool(m.enabled)
                enabled_mods.setdefault(stem.lower(), bool(m.enabled))

        def is_mod_on(module_key: str, legacy_asi: str) -> bool:
            mk = module_key.lower()
            la = legacy_asi.lower()
            if any_layout2 and mk in enabled_mods:
                return enabled_mods[mk]
            if la in enabled_mods:
                return enabled_mods[la]
            return False

        ini_cache: Dict[str, Dict[str, Dict[str, str]]] = {}

        def read_ini(ini_path: str, sec: str, key: str, def_val: str) -> str:
            low = _norm_path(ini_path)
            if low not in ini_cache:
                ini_cache[low] = settings_mod.read_ini(ini_path)
            return ini_cache[low].get(sec.lower(), {}).get(key.lower(), def_val)

        covered_inis: Set[str] = set()

        # 1. Engine Fix
        try:
            ef_ini = settings_store.resolve_module_ini("Nioh3EngineFix")
            ef_exists = os.path.isfile(ef_ini) or is_mod_on("EngineFix", "Nioh3EngineFix.asi")
            ef_on = is_mod_on("EngineFix", "Nioh3EngineFix.asi")
            # the mod menu: in Engine Fix's ini, or a module with its own
            menu_ini = settings_store.ini_of("Nioh3EngineFix", "Menu", "Key")
            own_menu = _norm_path(menu_ini) != _norm_path(ef_ini)
            tool = next((t for t in lib.shown_tools(self.root) if _norm_path(t[1]) == _norm_path(os.path.dirname(menu_ini))), None) if own_menu else None
            menu_dll = bool(tool) or (own_menu and os.path.isfile(os.path.splitext(menu_ini)[0] + ".dll"))
            # no Menu module: Engine Fix runs the menu
            ef_runs_menu = not own_menu or (not menu_dll and mod_catalog.dir_of_stem(mod_catalog.MENU_STEM) is None)
            menu_mod, menu_name = ("EngineFix" if ef_runs_menu else tool[0] if tool else "Menu"), "Mod Menu"
            menu_on = ef_on if ef_runs_menu else (menu_dll and engine_asi_on)
            menu_enabled = read_ini(menu_ini, "Menu", "Enabled", "1") != "0"
            if ef_exists:
                covered_inis.add(_norm_path(ef_ini))
            if ef_exists if ef_runs_menu else (menu_dll or os.path.isfile(menu_ini)):
                covered_inis.add(_norm_path(menu_ini))
                menu_disp = self._rel(menu_ini)
                self._add_entry(KeybindEntry(
                    id="EngineFix:Menu.Key", mod_key=menu_mod, mod_display_name=menu_name,
                    is_mod_enabled=menu_on, is_feature_enabled=menu_enabled, priority=1,
                    label="Open in-game Mod Menu", help="Opens and closes the main in-game overlay menu.",
                    ini_path=menu_ini, ini_display=menu_disp, section="Menu", key="Key",
                    default_value="F10", raw_value=read_ini(menu_ini, "Menu", "Key", "F10"),
                    format=KeybindFormat.KEY_NAME, keys=KeyMap.MENU_KEYS, needs_engine_signal=True,
                ))
                self._add_entry(KeybindEntry(
                    id="EngineFix:Menu.HoldButton", mod_key=menu_mod, mod_display_name=menu_name,
                    is_mod_enabled=menu_on, is_feature_enabled=menu_enabled, priority=1,
                    label="Open Mod Menu (controller)", help="",  # parse_entry writes it
                    menu_gesture=read_ini(menu_ini, "Menu", "Gesture", "TripleTap"),
                    ini_path=menu_ini, ini_display=menu_disp, section="Menu", key="HoldButton",
                    default_value="Start", raw_value=read_ini(menu_ini, "Menu", "HoldButton", "Start"),
                    format=KeybindFormat.GAMEPAD, needs_engine_signal=False,
                ))
                self._add_entry(KeybindEntry(
                    id="EngineFix:Menu.KeyTripleTap", mod_key=menu_mod, mod_display_name=menu_name,
                    is_mod_enabled=menu_on, is_feature_enabled=menu_enabled, priority=1,
                    label="Open Mod Menu (second keyboard key)", help="Press 3 times quickly to open or close the mod menu.",
                    ini_path=menu_ini, ini_display=menu_disp, section="Menu", key="KeyTripleTap",
                    default_value="Escape", raw_value=read_ini(menu_ini, "Menu", "KeyTripleTap", "Escape"),
                    format=KeybindFormat.KEY_NAME, keys=(0x1B,), is_triple_tap=True, needs_engine_signal=False,  # Escape or None
                ))
            # No row for [Menu] FrameGenToggle: no value of it is a key any more.
        except Exception:
            pass

        # 2. Boss Rematch
        try:
            br_ini = settings_store.resolve_module_ini("Nioh3BossRematch")
            br_exists = os.path.isfile(br_ini) or is_mod_on("BossRematch", "Nioh3BossRematch.asi")
            if br_exists:
                covered_inis.add(_norm_path(br_ini))
                br_on = is_mod_on("BossRematch", "Nioh3BossRematch.asi")
                overlay_on = True  # B8: [Menu] Overlay is gone (the Mods page entry is the only on/off)
                br_disp = self._rel(br_ini)
                self._add_entry(KeybindEntry(
                    id="BossRematch:Menu.Hotkey", mod_key="BossRematch", mod_display_name="Boss Rematch",
                    is_mod_enabled=br_on, is_feature_enabled=overlay_on, priority=2,
                    label="Boss Rematch menu hotkey", help="Opens the standalone Boss Rematch overlay when active.",
                    ini_path=br_ini, ini_display=br_disp, section="Menu", key="Hotkey",
                    default_value="F7", raw_value=read_ini(br_ini, "Menu", "Hotkey", "F7"),
                    format=KeybindFormat.KEY_NAME, keys=KeyMap.F_KEYS, never_off=True,  # it reads "None" as F7
                ))
                pad_gest = read_ini(br_ini, "Menu", "PadGesture", "1") != "0"
                self._add_entry(KeybindEntry(
                    id="BossRematch:Menu.PadGesture", mod_key="BossRematch", mod_display_name="Boss Rematch",
                    is_mod_enabled=br_on, is_feature_enabled=overlay_on and pad_gest, priority=2,
                    label="Boss Rematch gamepad gesture",
                    help="Hold Back/View + D-pad Up for 1 s to open Boss Rematch.",
                    ini_path=br_ini, ini_display=br_disp, section="Menu", key="PadGesture",
                    default_value="1", raw_value="Back+DpadUp" if pad_gest else "None",
                    format=KeybindFormat.GAMEPAD, editable=False,
                ))
        except Exception:
            pass

        # 3. Training
        try:
            tr_ini = settings_store.resolve_module_ini("Nioh3Training")
            tr_exists = os.path.isfile(tr_ini) or is_mod_on("Training", "Nioh3Training.asi")
            if tr_exists:
                covered_inis.add(_norm_path(tr_ini))
                tr_on = is_mod_on("Training", "Nioh3Training.asi")
                dbg_keys_on = read_ini(tr_ini, "Debug", "Hotkeys", "1") != "0"
                prac_keys_on = read_ini(tr_ini, "Practice", "BossHotkeys", "1") != "0"
                prac_shift = read_ini(tr_ini, "Practice", "BossHotkeysShift", "1") != "0"
                tr_disp = self._rel(tr_ini)

                self._add_entry(KeybindEntry(
                    id="Training:Debug.FreezeKey", mod_key="Training", mod_display_name="Training",
                    is_mod_enabled=tr_on, is_feature_enabled=dbg_keys_on, priority=3,
                    label="Practice Freeze toggle",
                    help="Freezes the fight and logs boss action state + screenshot.",
                    ini_path=tr_ini, ini_display=tr_disp, section="Debug", key="FreezeKey",
                    default_value="120", raw_value=read_ini(tr_ini, "Debug", "FreezeKey", "120"),
                    format=KeybindFormat.VK_DECIMAL,
                ))
                self._add_entry(KeybindEntry(
                    id="Training:Debug.BugKey", mod_key="Training", mod_display_name="Training",
                    is_mod_enabled=tr_on, is_feature_enabled=dbg_keys_on, priority=3,
                    label="Diagnostic bug mark",
                    help="Writes a BUG HERE marker and screenshot for debugging.",
                    ini_path=tr_ini, ini_display=tr_disp, section="Debug", key="BugKey",
                    default_value="119", raw_value=read_ini(tr_ini, "Debug", "BugKey", "119"),
                    format=KeybindFormat.VK_DECIMAL,
                ))

                practice_keys = (
                    ("BossKeyStill", "49", "Boss stand still"),
                    ("BossKeyRepeat", "50", "Boss repeat current move"),
                    ("BossKeyThirdHp", "51", "Set boss to 1/3 HP"),
                    ("BossKeyKiBreak", "52", "Break boss Ki"),
                    ("BossKeyInfHp", "53", "Boss infinite HP"),
                    ("BossKeyInfKi", "54", "Boss infinite Ki"),
                    ("BossKeyDarkNow", "55", "Trigger Dark Realm now"),
                    ("BossKeyDarkKeep", "56", "Keep Dark Realm active"),
                    ("PlayerKeyCantDie", "57", "Player cannot die"),
                    ("BossKeyKill", "48", "Kill active boss"),
                )
                for pkey, pdef, plbl in practice_keys:
                    self._add_entry(KeybindEntry(
                        id=f"Training:Practice.{pkey}", mod_key="Training", mod_display_name="Training",
                        is_mod_enabled=tr_on, is_feature_enabled=prac_keys_on, priority=3,
                        label=plbl,
                        help="Practice hotkey (requires Shift while BossHotkeysShift=1)." if prac_shift else "Practice hotkey.",
                        ini_path=tr_ini, ini_display=tr_disp, section="Practice", key=pkey,
                        default_value=pdef, raw_value=read_ini(tr_ini, "Practice", pkey, pdef),
                        format=KeybindFormat.VK_DECIMAL, requires_shift=prac_shift,
                    ))

                gate_raw = read_ini(tr_ini, "Return", "ReturnGateOpenButtons", "4096")
                self._add_entry(KeybindEntry(
                    id="Training:Return.ReturnGateOpenButtons", mod_key="Training", mod_display_name="Training",
                    is_mod_enabled=tr_on, is_feature_enabled=True, priority=3,
                    label="Return Gate open button",
                    help="Gamepad XInput button bitmask used at the arena Return Gate.",
                    ini_path=tr_ini, ini_display=tr_disp, section="Return", key="ReturnGateOpenButtons",
                    default_value="4096", raw_value=gate_raw,
                    format=KeybindFormat.GAMEPAD, editable=False,
                ))
        except Exception:
            pass

        # 4. Manifest-defined key rows (Type=key in Mods/<Folder>/manifest.ini)
        try:
            for cat in settings_store.categories:
                if not cat.id.lower().startswith("manifest:"):
                    continue
                mod_name = cat.id[len("Manifest:") :]
                mod_on = is_mod_on(mod_name, mod_name + ".asi")
                for it in cat.items:
                    if it.kind != "choice" or not it.choices or len(it.choices) < 15:
                        continue
                    looks_key = any(r == "112" and l == "F1" for r, l in it.choices) and any(
                        r == "121" and l == "F10" for r, l in it.choices
                    )
                    if not looks_key:
                        continue
                    covered_inis.add(_norm_path(it.ini_path))
                    self._add_entry(KeybindEntry(
                        id=f"ManifestKey:{mod_name}:{it.section}.{it.key}",
                        mod_key=mod_name, mod_display_name=cat.name,
                        is_mod_enabled=mod_on, is_feature_enabled=True, priority=4,
                        label=it.label, help=it.help,
                        ini_path=it.ini_path, ini_display=it.ini_display,
                        section=it.section, key=it.key,
                        default_value=it.default, raw_value=it.value,
                        format=KeybindFormat.VK_DECIMAL, keys=tuple(int(r) for r, _ in it.choices if int(r) > 0),
                    ))
        except Exception:
            pass

        # 5. OptiScaler (when OptiScaler.ini is present in game root)
        try:
            opti_ini = _find_regular_file(self.root, "OptiScaler.ini")
            if opti_ini:
                covered_inis.add(_norm_path(opti_ini))
                opti_menu_on = read_ini(opti_ini, "Menu", "OverlayMenu", "auto").lower() != "false"
                opti_on = any(
                    _file_exists_ci(self.root, f) for f in ("dxgi.dll", "winmm.dll", "version.dll", "OptiScaler.asi")
                )
                opti_keys = (
                    ("ShortcutKey", "Insert", "OptiScaler overlay menu"),
                    ("FpsShortcutKey", "PageUp", "OptiScaler FPS overlay"),
                    ("FpsCycleShortcutKey", "PageDown", "OptiScaler FPS cycle"),
                    ("FGShortcutKey", "Home", "OptiScaler Frame Gen toggle"),
                )
                for okey, odef, olbl in opti_keys:
                    self._add_entry(KeybindEntry(
                        id=f"OptiScaler:Menu.{okey}", mod_key="OptiScaler", mod_display_name="OptiScaler",
                        is_mod_enabled=opti_on, is_feature_enabled=opti_menu_on, priority=5,
                        label=olbl, help=f"OptiScaler shortcut key (auto = {odef}).",
                        ini_path=opti_ini, ini_display="OptiScaler.ini", section="Menu", key=okey,
                        default_value="auto", raw_value=read_ini(opti_ini, "Menu", okey, "auto"),
                        format=KeybindFormat.VK_HEX_OR_AUTO, auto_default_name=odef,
                    ))
        except Exception:
            pass

        # 6. ReShade (when ReShade.ini is present in game root)
        try:
            reshade_ini = _find_regular_file(self.root, "ReShade.ini")
            if reshade_ini:
                covered_inis.add(_norm_path(reshade_ini))
                reshade_on = any(
                    _file_exists_ci(self.root, f) for f in ("dxgi.dll", "d3d12.dll", "ReShade64.dll", "ReShade.asi")
                )
                self._add_entry(KeybindEntry(
                    id="ReShade:INPUT.KeyOverlay", mod_key="ReShade", mod_display_name="ReShade",
                    is_mod_enabled=reshade_on, is_feature_enabled=True, priority=5,
                    label="ReShade overlay menu", help="Opens the ReShade shader overlay (default Home = 36,0,0,0).",
                    ini_path=reshade_ini, ini_display="ReShade.ini", section="INPUT", key="KeyOverlay",
                    default_value="36,0,0,0", raw_value=read_ini(reshade_ini, "INPUT", "KeyOverlay", "36,0,0,0"),
                    format=KeybindFormat.RESHADE_TUPLE, supports_modifiers=True,
                ))
                self._add_entry(KeybindEntry(
                    id="ReShade:INPUT.KeyEffects", mod_key="ReShade", mod_display_name="ReShade",
                    is_mod_enabled=reshade_on, is_feature_enabled=True, priority=5,
                    label="ReShade toggle effects", help="Toggles all active ReShade effects on/off.",
                    ini_path=reshade_ini, ini_display="ReShade.ini", section="INPUT", key="KeyEffects",
                    default_value="0,0,0,0", raw_value=read_ini(reshade_ini, "INPUT", "KeyEffects", "0,0,0,0"),
                    format=KeybindFormat.RESHADE_TUPLE, supports_modifiers=True,
                ))
                self._add_entry(KeybindEntry(
                    id="ReShade:INPUT.KeyScreenshot", mod_key="ReShade", mod_display_name="ReShade",
                    is_mod_enabled=reshade_on, is_feature_enabled=True, priority=5,
                    label="ReShade screenshot",
                    help="Captures a ReShade screenshot (default PrintScreen = 44,0,0,0).",
                    ini_path=reshade_ini, ini_display="ReShade.ini", section="INPUT", key="KeyScreenshot",
                    default_value="44,0,0,0", raw_value=read_ini(reshade_ini, "INPUT", "KeyScreenshot", "44,0,0,0"),
                    format=KeybindFormat.RESHADE_TUPLE, supports_modifiers=True,
                ))
        except Exception:
            pass

        # 7a. Nioh3SkillMod (the mod's settings file: SkillMod_<ver>.yaml / SkillMod.yaml, fallback SkillMod.default.yaml)
        try:
            skill_mod_installed = any(m.name.lower() == "nioh3skillmod.asi" for m in mods)
            skill_dir = lib._named(self.root, "Nioh3SkillMod") or os.path.join(self.root, "Nioh3SkillMod")
            skill_yaml = lib.skill_mod_settings_yaml(skill_dir)
            skill_yaml_display = "Nioh3SkillMod/" + os.path.basename(skill_yaml)
            skill_default_yaml = _find_regular_file(skill_dir, "SkillMod.default.yaml")
            if skill_mod_installed or os.path.isfile(skill_yaml) or (skill_default_yaml is not None):
                skill_on = is_mod_on("Nioh3SkillMod", "Nioh3SkillMod.asi")
                read_yaml_path = skill_yaml if (os.path.isfile(skill_yaml) and not lib._is_link(skill_yaml)) else (skill_default_yaml or "")
                raw_menu_key = read_skill_mod_yaml_menu_key(read_yaml_path) or "F5"
                self._add_entry(KeybindEntry(
                    id="Nioh3SkillMod:general.menu_key", mod_key="Nioh3SkillMod.asi",
                    mod_display_name="Nioh 3 Skill Mod",
                    is_mod_enabled=skill_on, is_feature_enabled=True, priority=4,
                    label="Open Skill Mod options window",
                    help="Configured in " + skill_yaml_display + " under general.menu_key (F1..F12, ctrl+F5, shift+F9).",
                    ini_path=skill_yaml, ini_display=skill_yaml_display,
                    section="general", key="menu_key",
                    default_value="F5", raw_value=raw_menu_key,
                    format=KeybindFormat.SKILL_MOD_YAML, keys=KeyMap.F_KEYS, supports_modifiers=True, editable=True,
                ))
        except Exception:
            pass

        # 7b. YokaiMorphRevival (plugins/YokaiMorphRevival.ini)
        try:
            plugins_dir = lib._named(self.root, "plugins") or os.path.join(self.root, "plugins")
            yokai_ini = _find_regular_file(plugins_dir, "YokaiMorphRevival.ini")
            yokai_installed = bool(yokai_ini) or any(
                m.name.lower() == "plugins/yokaimorphrevival.dll" for m in mods
            )
            if yokai_installed and yokai_ini:
                covered_inis.add(_norm_path(yokai_ini))
                yokai_on = is_mod_on("YokaiMorphRevival", "plugins/YokaiMorphRevival.dll")
                yokai_feat_on = read_ini(yokai_ini, "General", "Enabled", "1") != "0"
                mod_key_raw = read_ini(yokai_ini, "General", "KbmYokaiModKey", "LAlt")
                yokai_keys = (
                    ("KbmYokaiModKey", "LAlt", "Yokai Ability modifier key", "Held with Slot 1/2/3, Burst, and Ult GS keys on KB/M."),
                    ("KbmSlot1Key", "Q", "Yokai Ability Slot 1 (with modifier)", f"Used as {mod_key_raw} + key on keyboard/mouse."),
                    ("KbmSlot2Key", "E", "Yokai Ability Slot 2 (with modifier)", f"Used as {mod_key_raw} + key on keyboard/mouse."),
                    ("KbmSlot3Key", "M4", "Yokai Ability Slot 3 (with modifier)", f"Used as {mod_key_raw} + key on keyboard/mouse."),
                    ("KbmBurstKey", "F", "Yokai Burst Counter (with modifier)", f"Used as {mod_key_raw} + key on keyboard/mouse."),
                    ("KbmUltGsKey", "M5", "Ame-no-Mitori Ultimate GS (with modifier)", f"Used as {mod_key_raw} + key on keyboard/mouse."),
                    ("KbmShrineMenuKey", "L", "Yokai Shrine Attunement menu", "Standalone KB/M hotkey to open the Yokai Morph attunement menu."),
                )
                for ykey, ydef, ylbl, yhelp in yokai_keys:
                    self._add_entry(KeybindEntry(
                        id=f"YokaiMorphRevival:General.{ykey}", mod_key="plugins/YokaiMorphRevival.dll",
                        mod_display_name="Yokai Morph Revival",
                        is_mod_enabled=yokai_on, is_feature_enabled=yokai_feat_on, priority=4,
                        label=ylbl, help=yhelp,
                        ini_path=yokai_ini, ini_display="plugins/YokaiMorphRevival.ini",
                        section="General", key=ykey,
                        default_value=ydef, raw_value=read_ini(yokai_ini, "General", ykey, ydef),
                        format=KeybindFormat.KEY_NAME,
                    ))
        except Exception:
            pass

        # 7c. Nioh3fps (nioh3fps.ini)
        try:
            nioh_fps_ini = _find_regular_file(self.root, "nioh3fps.ini")
            if nioh_fps_ini:
                covered_inis.add(_norm_path(nioh_fps_ini))
                fps_on = _file_exists_ci(self.root, "dinput8.dll") or _file_exists_ci(self.root, "nioh3fps.asi")
                fps_feat_on = read_ini(nioh_fps_ini, "nioh3fps", "Enabled", "1") != "0"
                fps_keys = (
                    ("ToggleKey", "F10", "Nioh3fps toggle smoothing"),
                    ("DumpKey", "Ctrl+F10", "Nioh3fps log dump"),
                    ("MarkerKey", "F9", "Nioh3fps log marker"),
                )
                for fkey, fdef, flbl in fps_keys:
                    self._add_entry(KeybindEntry(
                        id=f"Nioh3fps:nioh3fps.{fkey}", mod_key="nioh3fps.ini",
                        mod_display_name="Nioh3fps",
                        is_mod_enabled=fps_on, is_feature_enabled=fps_feat_on, priority=5,
                        label=flbl, help="Shortcut from nioh3fps.ini (supports Ctrl+/Shift+/Alt+ combinations).",
                        ini_path=nioh_fps_ini, ini_display="nioh3fps.ini",
                        section="nioh3fps", key=fkey,
                        default_value=fdef, raw_value=read_ini(nioh_fps_ini, "nioh3fps", fkey, fdef),
                        format=KeybindFormat.KEY_NAME, supports_modifiers=True,
                    ))
        except Exception:
            pass

        # 7d. Cancel Mod (cancel.ini: [cancel] hotkey_vk, default 118 = F7, even when commented out)
        try:
            cancel_ini = _find_regular_file(self.root, "cancel.ini")
            if cancel_ini:
                covered_inis.add(_norm_path(cancel_ini))
                cancel_mod = next((m for m in mods if m.name.lower() == "cancel.asi"), None)
                if cancel_mod is not None:
                    cancel_on = cancel_mod.enabled
                else:
                    dinput = lib._named(self.root, "dinput8.dll")
                    cancel_on = bool(dinput and os.path.isfile(dinput) and not lib._is_ual(lib._read_limited(dinput)))
                raw_vk = read_ini(cancel_ini, "cancel", "hotkey_vk", "118")
                self._add_entry(KeybindEntry(
                    id="CancelMod:cancel.hotkey_vk", mod_key="cancel.asi",
                    mod_display_name="Cancel Mod",
                    is_mod_enabled=cancel_on, is_feature_enabled=True, priority=5,
                    label="Toggle cancels",
                    help="In-game hotkey from cancel.ini (Windows virtual-key code; default 118 = F7, 0 = always on).",
                    ini_path=cancel_ini, ini_display="cancel.ini",
                    section="cancel", key="hotkey_vk",
                    default_value="118", raw_value=raw_vk,
                    format=KeybindFormat.VK_DECIMAL, supports_modifiers=False,
                ))
        except Exception:
            pass

        # 8. Auto-discovered installed .asi / plugins/*.dll companion INIs
        self._scan_third_party_mod_inis(mods, covered_inis)

        self.recompute_conflicts()

    def _scan_third_party_mod_inis(self, mods: List[lib.Mod], covered_inis: Set[str]) -> None:
        first_seen = ini_defaults.load(self.root)
        for m in mods:
            if m.is_module:
                continue
            if m.name.lower() == lib.ENGINE_ASI.lower():
                continue
            try:
                if m.name.lower().startswith(lib.PLUGIN_PREFIX):
                    rel = m.name[len(lib.PLUGIN_PREFIX) :]
                    base_dir = lib._named(self.root, "plugins") or os.path.join(self.root, "plugins")
                    ini_name = os.path.splitext(rel)[0] + ".ini"
                else:
                    base_dir = self.root
                    ini_name = os.path.splitext(m.name)[0] + ".ini"
                ini_path = _find_regular_file(base_dir, ini_name)
                if not ini_path:
                    continue
                if lib._is_link(ini_path):
                    continue
                if os.lstat(ini_path).st_size > MAX_THIRD_PARTY_INI_BYTES:
                    continue
                full_ini = _norm_path(ini_path)
                if full_ini in covered_inis:
                    continue
                covered_inis.add(full_ini)

                parsed = _read_ini_preserving_case(ini_path, max_bytes=MAX_THIRD_PARTY_INI_BYTES)
                mod_title = os.path.splitext(os.path.basename(m.name))[0]
                rel_disp = self._rel(ini_path)
                for sec_name, kv_list in parsed:
                    for key_name, val_str in kv_list:
                        if not looks_like_keybind_name(key_name):
                            continue
                        ok, _vk, _ctrl, _shift, _alt = KeyMap.try_parse_generic_key_expression(val_str)
                        if not ok:
                            continue
                        fmt = guess_format(val_str)
                        self._add_entry(KeybindEntry(
                            id=f"ThirdParty:{m.name}:{sec_name}.{key_name}",
                            mod_key=m.name, mod_display_name=mod_title,
                            is_mod_enabled=m.enabled, is_feature_enabled=True, priority=5,
                            label=f"{key_name} [{sec_name}]" if sec_name else key_name,
                            help=f"Auto-detected shortcut from {rel_disp}.",
                            ini_path=ini_path, ini_display=rel_disp,
                            section=sec_name, key=key_name,
                            default_value=ini_defaults.lookup(first_seen, rel_disp, sec_name, key_name, val_str), raw_value=val_str,
                            format=fmt, supports_modifiers=(fmt == KeybindFormat.RESHADE_TUPLE),
                        ))
            except Exception:
                # Fail-soft: an unreadable or unusual 3rd-party INI never blocks mod management or other keybinds.
                continue

    def recompute_conflicts(self) -> None:
        self.conflicts.clear()
        for e in self.entries:
            e.conflict_group = 0
            e.conflicts_with.clear()

        buckets: Dict[str, List[KeybindEntry]] = {}
        bucket_canon: Dict[str, str] = {}
        for e in self.entries:
            if not e.is_active:
                continue
            k = e.canonical_key.lower()
            buckets.setdefault(k, []).append(e)
            bucket_canon.setdefault(k, e.canonical_key)

        group_id = 1
        for k in sorted(buckets.keys()):
            items = buckets[k]
            if len(items) < 2:
                continue
            conflict = KeybindConflict(
                group_id=group_id,
                canonical_key=bucket_canon[k],
                display_key=items[0].display_key,
                entries=list(items),
            )
            for entry in items:
                entry.conflict_group = group_id
                for other in items:
                    if other is entry:
                        continue
                    entry.conflicts_with.append(f"{other.mod_display_name} ({other.label})")
            self.conflicts.append(conflict)
            group_id += 1

    def _write_keybind_value(self, entry: KeybindEntry, formatted: str) -> None:
        if entry.id.startswith("ThirdParty:"):
            ini_defaults.record_if_missing(self.root, entry.ini_display, entry.section, entry.key, entry.default_value)
        if entry.format == KeybindFormat.SKILL_MOD_YAML:
            write_skill_mod_yaml_menu_key(self.root, entry.ini_path, formatted)
        else:
            settings_mod.write_ini_atomic(self.root, entry.ini_path, [(entry.section, entry.key, formatted)])

    def rebind_keyboard(
        self, entry: KeybindEntry, vk: int, ctrl: bool = False, shift: bool = False, alt: bool = False
    ) -> settings_mod.SaveOutcome:
        if entry is None:
            raise lib.ShrineError("No keybind selected.")
        if not entry.editable:
            raise lib.ShrineError(f"{entry.label} is read-only.")
        if entry.format == KeybindFormat.GAMEPAD:
            raise lib.ShrineError(f"Use the gamepad selector for {entry.label}.")
        if not entry.supports_modifiers:
            ctrl = False
            alt = False
            shift = bool(entry.requires_shift and vk > 0)
        if not entry.takes(vk):
            if vk <= 0:
                raise lib.ShrineError(f"{entry.label} cannot be turned off here: its mod uses {entry.default_value} when no key is set.")
            raise lib.ShrineError(f"{entry.label} supports {entry.keys_text}.")

        formatted = KeyMap.format_value_for_ini(entry, vk, ctrl, shift, alt)
        self._write_keybind_value(entry, formatted)
        entry.raw_value = formatted
        parse_entry(entry)
        self.recompute_conflicts()

        running = settings_mod.is_game_running()
        wrote_trigger = False
        if running and entry.needs_engine_signal:
            wrote_trigger = settings_mod.write_reload_trigger(self.root, entry.ini_path, entry.section, entry.key)

        suffix = (
            f" (conflicts with {', '.join(entry.conflicts_with)})"
            if entry.conflict_group > 0
            else f" — saved to {entry.ini_display}."
        )
        return settings_mod.SaveOutcome(
            game_running=running,
            applied_live=running and entry.needs_engine_signal,
            wrote_trigger=wrote_trigger,
            message=f"{entry.mod_display_name} · {entry.label} → {entry.display_key}{suffix}",
        )

    def rebind_gamepad(self, entry: KeybindEntry, raw_value: str) -> settings_mod.SaveOutcome:
        if entry is None:
            raise lib.ShrineError("No keybind selected.")
        if not entry.editable or entry.format != KeybindFormat.GAMEPAD:
            raise lib.ShrineError(f"{entry.label} is not an editable gamepad binding.")
        clean = raw_value.strip() if (raw_value and raw_value.strip()) else "None"
        settings_mod.write_ini_atomic(self.root, entry.ini_path, [(entry.section, entry.key, clean)])
        entry.raw_value = clean
        parse_entry(entry)
        self.recompute_conflicts()
        running = settings_mod.is_game_running()
        return settings_mod.SaveOutcome(
            game_running=running,
            applied_live=False,
            wrote_trigger=False,
            message=f"{entry.mod_display_name} · {entry.label} → {entry.display_key} — saved to {entry.ini_display}.",
        )

    def reset_entry(self, entry: KeybindEntry) -> settings_mod.SaveOutcome:
        if entry is None or not entry.editable:
            raise lib.ShrineError("Cannot reset this keybind.")
        self._write_keybind_value(entry, entry.default_value)
        entry.raw_value = entry.default_value
        parse_entry(entry)
        self.recompute_conflicts()
        running = settings_mod.is_game_running()
        wrote_trigger = False
        if running and entry.needs_engine_signal:
            wrote_trigger = settings_mod.write_reload_trigger(self.root, entry.ini_path, entry.section, entry.key)
        return settings_mod.SaveOutcome(
            game_running=running,
            applied_live=running and entry.needs_engine_signal,
            wrote_trigger=wrote_trigger,
            message=f"{entry.mod_display_name} · {entry.label} reset to {entry.display_key}.",
        )

    def disable_entry(self, entry: KeybindEntry) -> settings_mod.SaveOutcome:
        if entry is not None and entry.format == KeybindFormat.GAMEPAD:
            return self.rebind_gamepad(entry, "None")
        return self.rebind_keyboard(entry, 0)

    def reset_all(self, mod_display_name: str = "") -> settings_mod.SaveOutcome:
        """Every changed keybind back to its default, or only those of one mod."""
        want = mod_display_name.lower()
        targets = [e for e in self.entries if e.editable and e.is_modified and (not want or e.mod_display_name.lower() == want)]
        label = f"{mod_display_name} keybinds" if want else "All mod keybinds"
        running = settings_mod.is_game_running()
        if not targets:
            return settings_mod.SaveOutcome(running, False, False, f"{label} are already at defaults.")
        live = wrote_trigger = False
        for e in targets:
            res = self.reset_entry(e)
            live, wrote_trigger = live or res.applied_live, wrote_trigger or res.wrote_trigger
        return settings_mod.SaveOutcome(running, live, wrote_trigger, f"{label} reset to defaults ({len(targets)} changed).")

    def auto_resolve_conflicts(self) -> ResolveOutcome:
        outcome = ResolveOutcome()
        self.recompute_conflicts()
        if not self.conflicts:
            outcome.message = "No active shortcut conflicts to resolve."
            return outcome

        used: Set[str] = {e.canonical_key.lower() for e in self.entries if e.is_active}
        pending_by_ini: Dict[str, List[Tuple[str, str, str]]] = {}
        ini_real_path: Dict[str, str] = {}
        touched_signal: List[KeybindEntry] = []

        for conflict in list(self.conflicts):
            # Keep highest-priority (non-editable wins first, then lowest priority number, then Id)
            ordered = sorted(
                conflict.entries,
                key=lambda e: (0 if not e.editable else 1, e.priority, e.id.lower()),
            )
            for victim in ordered[1:]:
                if not victim.editable:
                    continue
                if victim.format == KeybindFormat.GAMEPAD:
                    free_pad = next(
                        (
                            g for g in KeyMap.GAMEPAD_CHOICES
                            if g.lower() != "none" and KeyMap.normalize_gamepad(g).lower() not in used
                        ),
                        None,
                    )
                    if free_pad is None:
                        continue
                    ikey = _norm_path(victim.ini_path)
                    ini_real_path.setdefault(ikey, victim.ini_path)
                    pending_by_ini.setdefault(ikey, []).append((victim.section, victim.key, free_pad))
                    victim.raw_value = free_pad
                    parse_entry(victim)
                    used.add(victim.canonical_key.lower())
                    outcome.resolved_count += 1
                    outcome.changes.append(f"{victim.mod_display_name} ({victim.label}) → {victim.display_key}")
                    continue

                chosen_vk = 0
                shift = victim.requires_shift
                for cand_vk in KeyMap.SAFE_AUTO_RESOLVE_POOL:
                    if not victim.takes(cand_vk):
                        continue
                    cand_canon = KeyMap.build_canonical_keyboard(cand_vk, False, shift, False, victim.is_triple_tap)
                    if cand_canon.lower() not in used:
                        chosen_vk = cand_vk
                        used.add(cand_canon.lower())
                        break
                if chosen_vk == 0:
                    continue

                formatted = KeyMap.format_value_for_ini(victim, chosen_vk, False, shift, False)
                if victim.format == KeybindFormat.SKILL_MOD_YAML:
                    self._write_keybind_value(victim, formatted)
                else:
                    ikey = _norm_path(victim.ini_path)
                    ini_real_path.setdefault(ikey, victim.ini_path)
                    pending_by_ini.setdefault(ikey, []).append((victim.section, victim.key, formatted))
                victim.raw_value = formatted
                parse_entry(victim)
                if victim.needs_engine_signal:
                    touched_signal.append(victim)
                outcome.resolved_count += 1
                outcome.changes.append(f"{victim.mod_display_name} ({victim.label}) → {victim.display_key}")

        for ikey, edits in pending_by_ini.items():
            settings_mod.write_ini_atomic(self.root, ini_real_path[ikey], edits)

        if settings_mod.is_game_running() and touched_signal:
            for e in touched_signal:
                settings_mod.write_reload_trigger(self.root, e.ini_path, e.section, e.key)

        self.recompute_conflicts()
        outcome.remaining_conflicts = len(self.conflicts)
        if outcome.resolved_count == 0:
            outcome.message = "Could not automatically resolve remaining conflicts (read-only bindings)."
        else:
            plural = "" if outcome.resolved_count == 1 else "s"
            outcome.message = f"Resolved {outcome.resolved_count} conflict{plural}: {'; '.join(outcome.changes)}."
        return outcome
