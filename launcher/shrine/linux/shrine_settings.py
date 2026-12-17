"""Shrine settings catalog, atomic comment-preserving INI engine, and live-reload bridge (Linux/Proton).

Mirrors launcher/shrine/Settings.cs so Windows WPF and Linux Tk share identical
Layout-2/Layout-1 INI resolution, catalog metadata, manifest rows, atomic INI
writes, and mid-game live-reload signaling (.shrine-reload trigger file).
"""
from __future__ import annotations

from dataclasses import dataclass, field
import json
import math
import os
from pathlib import Path
import time
from typing import Callable, Dict, List, Optional, Tuple
import uuid

import shrine_lib as lib

RELOAD_TRIGGER_FILE = ".shrine-reload"

CATALOG_CANDIDATES = (
    Path(__file__).resolve().parent.parent / "catalog.json",
    Path(__file__).resolve().parents[3] / "mod" / "settings" / "catalog.json",
)

LIVE_LEGACY_IDS = {
    "kvrr", "kframewarp", "khitstop", "kw3", "kw3mode", "kr1", "kl1", "kf1", "kwk", "klat",
    "kfps", "kframetime", "kspeed", "kpos", "kscale", "koffx", "koffy",
    "kautocont", "khint", "kfreeze",
    "kgpu", "kgr2a", "kgr2b", "kgr1",
    "keppre", "kep0", "kep1", "kep2", "kep3", "kep4", "kep5", "kep6", "kep7", "kep8", "kep9", "kep10", "kep11",
    "krd", "kpam", "ksharp", "kvrs",
    "kxw6", "kxb", "kxpp", "kxfpc", "kxaabb", "kxm1", "kxx1", "kxe1", "kxik", "kxts", "kxws",
    "kxed", "kxgf", "kxwl", "kxwg", "kxtg", "kxds", "kxcp", "kxspf", "kxmq", "kxpt1", "kxdl",
    "kxdq", "kxp1e7", "kxbpo", "kxw1b", "kxrpa", "kxas", "kxpjh", "kxtr",
    "kxvsma", "kxlpvr", "kxskyr", "kxfogt", "kxcldr", "kxrtp", "kxpcm",
}

BUILTIN_INI_FOLDERS = {
    "nioh3enginefix": os.path.join("Performance", "EngineFix"),
    "nioh3bossrematch": os.path.join("Mods", "BossRematch"),
    "nioh3training": os.path.join("Mods", "Training"),
    "nioh3camkiprobe": os.path.join("Mods", "CamKi"),
    "nioh3colorfilters": os.path.join("Mods", "ColorFilters"),
    "nioh3diagnostics": os.path.join("Performance", "Diagnostics"),
    "nioh3framepacing": os.path.join("Performance", "FramePacing"),
    "nioh3streaming": os.path.join("Performance", "Streaming"),
    "nioh3fpsshaders": os.path.join("Performance", "FpsShaders"),
    "nioh3soulcores": os.path.join("Mods", "SoulCores"),
    "nioh3darkrealm": os.path.join("Mods", "DarkRealm"),
    "nioh3bossinsert": os.path.join("Mods", "BossInsert"),
    "nioh3enemyai": os.path.join("Mods", "EnemyAI"),
    "nioh3stylemeter": os.path.join("Mods", "StyleMeter"),
    "nioh3framemeter": os.path.join("Mods", "FrameMeter"),
    "nioh3dpsmeter": os.path.join("Mods", "DpsMeter"),
    "nioh3extraweapons": os.path.join("Mods", "ExtraWeapons"),
    "nioh3artsproficiency": os.path.join("Mods", "ArtsProficiency"),
    "nioh3playerlog": os.path.join("Mods", "PlayerLog"),
    "nioh3tokoyamiwatch": os.path.join("Mods", "TokoyamiWatch"),
}

MANIFEST_KEYS = [
    ("0", "Off"),
    ("112", "F1"), ("113", "F2"), ("114", "F3"), ("115", "F4"),
    ("116", "F5"), ("117", "F6"), ("118", "F7"), ("119", "F8"),
    ("120", "F9"), ("121", "F10"), ("122", "F11"), ("123", "F12"),
    ("48", "0"), ("49", "1"), ("50", "2"), ("51", "3"), ("52", "4"),
    ("53", "5"), ("54", "6"), ("55", "7"), ("56", "8"), ("57", "9"),
    ("45", "Insert"), ("46", "Delete"), ("36", "Home"),
    ("35", "End"), ("33", "Page Up"), ("34", "Page Down"),
]

_game_running_override: Optional[Callable[[], bool]] = None


def set_game_running_override(fn: Optional[Callable[[], bool]]) -> None:
    global _game_running_override
    _game_running_override = fn


def is_game_running() -> bool:
    if _game_running_override is not None:
        return bool(_game_running_override())
    if os.path.isdir("/proc"):
        try:
            for pid in os.listdir("/proc"):
                if not pid.isdigit():
                    continue
                try:
                    with open(f"/proc/{pid}/cmdline", "rb") as f:
                        cmd = f.read(4096).decode("utf-8", errors="ignore").lower()
                    if "nioh3.exe" in cmd:
                        return True
                except OSError:
                    continue
        except OSError:
            pass
    return False


@dataclass
class SettingItem:
    id: str
    source: str
    ini_path: str
    ini_display: str
    section: str
    key: str
    label: str
    help: str
    default: str
    value: str
    kind: str  # "toggle", "choice", "number", "manual"
    lo: float = 0.0
    hi: float = 0.0
    step: float = 1.0
    choices: List[Tuple[str, str]] = field(default_factory=list)
    live: bool = False
    apply_note: str = "Applies on next launch"
    experimental: bool = False
    needs_engine_signal: bool = False

    @property
    def is_modified(self) -> bool:
        return (self.value or "").strip().lower() != (self.default or "").strip().lower()

    def matches(self, query: str) -> bool:
        if not query or not query.strip():
            return True
        hay = f"{self.label}|{self.section}|{self.key}|{self.help}|{self.source}|{self.ini_display}".lower()
        return all(w in hay for w in query.lower().split())

    def display_value(self) -> str:
        cur = self.value or ""
        if self.kind == "toggle":
            return "On" if cur in ("1", "true", "True") else "Off"
        if self.kind == "choice":
            for raw, lbl in self.choices:
                if raw.lower() == cur.lower():
                    return lbl
        return cur if cur else "(empty)"


@dataclass
class SettingCategory:
    id: str
    name: str
    group: str
    ini_path: str
    ini_display: str
    needs_engine_signal: bool = False
    items: List[SettingItem] = field(default_factory=list)


@dataclass
class SaveOutcome:
    game_running: bool
    applied_live: bool
    wrote_trigger: bool
    message: str


def _strip_inline_comment(raw: str) -> str:
    s = (raw or "").strip()
    for i, ch in enumerate(s):
        if ch in (";", "#") and (i == 0 or s[i - 1] in (" ", "\t")):
            return s[:i].rstrip()
    return s


def read_ini(path: str) -> Dict[str, Dict[str, str]]:
    out: Dict[str, Dict[str, str]] = {}
    if not path or not os.path.isfile(path) or lib._is_link(path):
        return out
    try:
        with open(path, "rb") as f:
            text, _ = lib._decode_ini_bytes(f.read())
    except OSError:
        return out
    sec = ""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line[0] in (";", "#"):
            continue
        if line[0] == "[" and "]" in line:
            sec = line[1 : line.index("]")].strip().lower()
            continue
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        kl = k.strip().lower()
        if not kl:
            continue
        smap = out.setdefault(sec, {})
        if kl not in smap:
            smap[kl] = _strip_inline_comment(v)
    return out


def _replace_ini_line_value_safe(line: str, new_value: str) -> str:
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
        if rest[i] in (";", "#") and (i == lead or rest[i - 1] in (" ", "\t")):
            comment = i
            break
    tail = ""
    if comment >= 0:
        ws = comment
        while ws > lead and rest[ws - 1] in (" ", "\t"):
            ws -= 1
        tail = rest[ws:]
    return prefix + rest[:lead] + new_value + tail


def update_ini_text(text: str, section: str, key: str, value: str, nl: str) -> str:
    if not text:
        return f"[{section}]{nl}{key}={value}{nl}"
    lines = text.splitlines()
    in_sec = False
    saw_key = False
    saw_blank = False
    sec_header = -1
    sec_insert = -1
    matched: List[int] = []
    sec_low = section.lower()
    key_low = key.lower()
    for i, raw in enumerate(lines):
        trimmed = raw.strip()
        if not trimmed:
            if in_sec:
                saw_blank = True
            continue
        if trimmed[0] in (";", "#"):
            if in_sec and not saw_blank and not saw_key:
                sec_insert = i + 1
            continue
        if trimmed[0] == "[" and "]" in trimmed:
            sec = trimmed[1 : trimmed.index("]")].strip()
            is_target = sec.lower() == sec_low
            if is_target and sec_header < 0:
                sec_header = i
                sec_insert = i + 1
                saw_key = False
                saw_blank = False
            in_sec = is_target
            continue
        if not in_sec:
            continue
        saw_key = True
        saw_blank = False
        sec_insert = i + 1
        eq = trimmed.find("=")
        if eq > 0 and trimmed[:eq].strip().lower() == key_low:
            matched.append(i)
    if matched:
        for idx in matched:
            lines[idx] = _replace_ini_line_value_safe(lines[idx], value)
    elif sec_header >= 0:
        lines.insert(sec_insert, f"{key}={value}")
    else:
        if lines and lines[-1].strip():
            lines.append("")
        lines.append(f"[{section}]")
        lines.append(f"{key}={value}")
    return nl.join(lines) + nl


def _ensure_inside(root: str, target: str) -> None:
    full_root = os.path.abspath(root).rstrip(os.sep) + os.sep
    full_target = os.path.abspath(target)
    if not full_target.lower().startswith(full_root.lower()):
        raise lib.ShrineError("The INI path leaves the game folder.")


def write_ini_atomic(root: str, path: str, edits: List[Tuple[str, str, str]]) -> None:
    if not edits:
        return
    _ensure_inside(root, path)
    if os.path.isdir(path) or lib._is_link(path):
        raise lib.ShrineError(os.path.basename(path) + " is a link. It was left alone.")
    parent = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent, exist_ok=True)
    if lib._is_link(parent):
        raise lib.ShrineError("Target settings folder is a link. It was left alone.")
    enc = "utf-8"
    nl = "\r\n" if os.name == "nt" else "\n"
    text = ""
    if os.path.isfile(path):
        with open(path, "rb") as f:
            text, enc = lib._decode_ini_bytes(f.read())
        if "\r\n" in text:
            nl = "\r\n"
        elif "\n" in text:
            nl = "\n"
    for section, key, val in edits:
        if section and key:
            text = update_ini_text(text, section.strip(), key.strip(), val, nl)
    payload = lib._encode_ini_text(text, enc)
    tmp = os.path.join(parent, lib.TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
    try:
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
        with os.fdopen(fd, "wb") as fout:
            fout.write(payload)
            fout.flush()
            os.fsync(fout.fileno())
        if lib._is_link(path):
            raise lib.ShrineError(os.path.basename(path) + " is a link. It was left alone.")
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def write_reload_trigger(root: str, ini_path: str, section: str, key: str) -> bool:
    parent = os.path.dirname(os.path.abspath(ini_path))
    trig = os.path.join(parent, RELOAD_TRIGGER_FILE)
    _ensure_inside(root, trig)
    os.makedirs(parent, exist_ok=True)
    if lib._is_link(parent) or lib._is_link(trig):
        return False
    payload = f"seq={int(time.time() * 1000)}\nsection={section}\nkey={key}\n".encode("utf-8")
    tmp = os.path.join(parent, lib.TEMP_PREFIX + uuid.uuid4().hex + ".tmp")
    try:
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o644)
        with os.fdopen(fd, "wb") as fout:
            fout.write(payload)
            fout.flush()
            os.fsync(fout.fileno())
        os.replace(tmp, trig)
        return True
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def friendly_choice_label(section: str, key: str, val: str) -> str:
    sl, kl = section.lower(), key.lower()
    if sl == "extraperf" and kl == "preset":
        return {
            "0": "0 — Game (Off)", "1": "1 — Effect visuals", "2": "2 — Optimized",
            "3": "3 — Risky", "4": "4 — Extreme", "5": "5 — Extreme HQ",
            "6": "6 — Handheld Performance", "7": "7 — Handheld Balanced", "8": "8 — Handheld 60",
        }.get(val, val)
    if sl == "extraperf" and kl == "xsharp":
        return {"0": "0 — Game", "1": "1 — 0.00", "2": "2 — 0.25", "3": "3 — 0.50", "4": "4 — 0.75", "5": "5 — 1.00"}.get(val, val)
    if sl == "menu" and kl == "pausehint":
        return {"0": "0 — Off", "1": "1 — In game menus", "2": "2 — Always"}.get(val, val)
    if sl == "latency" and kl == "maxframelatency":
        return {"-1": "-1 — Auto", "0": "0 — Off (game)"}.get(val, val)
    if sl == "patches" and kl in ("poolconsolidate", "priofix", "rd"):
        return {"-1": "-1 — Auto (<= 4 cores)", "0": "0 — Off (stock)", "1": "1 — Force on"}.get(val, val)
    if sl == "patches" and val == "-1":
        return "-1 — Auto (by OS)"
    return val


def format_number(item: SettingItem, val: float) -> str:
    clamped = max(item.lo, min(item.hi, val))
    step = item.step if item.step > 0 else 1.0
    snapped = round((clamped - item.lo) / step) * step + item.lo
    snapped = max(item.lo, min(item.hi, round(snapped * 1_000_000.0) / 1_000_000.0))
    integral = (math.floor(item.lo) == item.lo and math.floor(item.hi) == item.hi and math.floor(step) == step)
    if integral:
        return str(int(round(snapped)))
    s = f"{snapped:.6f}".rstrip("0").rstrip(".")
    return s if s else "0"


class SettingsStore:
    def __init__(self, game_root: str):
        self.root = os.path.abspath(game_root)
        self.categories: List[SettingCategory] = []
        self.reload()

    def _is_layout2(self) -> bool:
        return bool(
            lib._named(self.root, lib.ENGINE_ASI)
            or lib._named(self.root, lib.ENGINE_ASI + lib.PARKED)
            or os.path.isdir(os.path.join(self.root, "Performance", "EngineFix"))
        )

    def resolve_module_ini(self, base_name: str) -> str:
        ini_file = base_name + ".ini"
        root_path = lib._named(self.root, ini_file) or os.path.join(self.root, ini_file)
        sub = BUILTIN_INI_FOLDERS.get(base_name.lower())
        if sub:
            mod_dir = os.path.join(self.root, sub)
            mod_path = (lib._named(mod_dir, ini_file) if os.path.isdir(mod_dir) else None) or os.path.join(mod_dir, ini_file)
            if os.path.isfile(mod_path):
                return mod_path
            if os.path.isfile(root_path):
                return root_path
            if (os.path.isdir(mod_dir) and lib._named(mod_dir, base_name + ".dll")) or self._is_layout2():
                return mod_path
        return root_path

    def _resolve_manifest_ini(self, folder: str, ini_name: str, ini_root: bool) -> str:
        if not ini_root:
            return os.path.join(self.root, "Mods", folder, ini_name)
        stem = os.path.splitext(ini_name)[0].lower()
        root_path = lib._named(self.root, ini_name) or os.path.join(self.root, ini_name)
        sub = BUILTIN_INI_FOLDERS.get(stem)
        if sub:
            mod_dir = os.path.join(self.root, sub)
            mod_path = os.path.join(mod_dir, ini_name)
            if os.path.isfile(mod_path):
                return mod_path
            if os.path.isfile(root_path):
                return root_path
            if os.path.isdir(mod_dir) or self._is_layout2():
                return mod_path
        return root_path

    def _rel(self, full: str) -> str:
        try:
            return os.path.relpath(full, self.root).replace("\\", "/")
        except ValueError:
            return os.path.basename(full)

    def _load_catalog(self) -> Optional[dict]:
        candidates = [
            Path(self.root) / "Common" / "catalog.json",
            Path(self.root) / "catalog.json",
            *CATALOG_CANDIDATES,
        ]
        for p in candidates:
            try:
                if p.is_file() and not lib._is_link(str(p)):
                    return json.loads(p.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
        return None

    def reload(self) -> None:
        self.categories.clear()
        cache: Dict[str, Dict[str, Dict[str, str]]] = {}

        def get_val(ini_path: str, sec: str, key: str, default: str) -> str:
            low = ini_path.lower()
            if low not in cache:
                cache[low] = read_ini(ini_path)
            return cache[low].get(sec.lower(), {}).get(key.lower(), default)

        cat = self._load_catalog()
        ef_ini = self.resolve_module_ini("Nioh3EngineFix")
        ef_disp = self._rel(ef_ini)
        if cat:
            self._load_catalog_mod(cat, "Nioh3EngineFix", "Engine Fix", ef_ini, ef_disp, True, get_val)
            self._add_look_category(ef_ini, ef_disp, get_val)
            cam_ini = self.resolve_module_ini("Nioh3CamKiProbe")
            self._add_cam_category(cam_ini, self._rel(cam_ini), get_val)
            br_ini = self.resolve_module_ini("Nioh3BossRematch")
            self._load_catalog_mod(cat, "Nioh3BossRematch", "Boss Rematch", br_ini, self._rel(br_ini), False, get_val)
        self._load_manifests(get_val)
        self._load_installed_mod_inis()

    def _load_installed_mod_inis(self) -> None:
        """Auto-discover installed mod INIs (cancel.ini, nioh3fps.ini, plugins/*.ini) under Installed Mods."""
        covered = {os.path.normcase(os.path.abspath(c.ini_path)) for c in self.categories if c.ini_path}
        skip_names = {"dinput8.ini", "global.ini", "nioh3engine.ini", "nioh3updater.ini", "manifest.ini"}
        candidates: List[Tuple[str, str]] = []
        for fn in sorted(os.listdir(self.root), key=str.lower):
            if not fn.lower().endswith(".ini") or fn.lower() in skip_names:
                continue
            full = os.path.join(self.root, fn)
            if os.path.isfile(full) and not lib._is_link(full):
                candidates.append((os.path.splitext(fn)[0], full))
        pdir = lib._named(self.root, "plugins")
        if pdir and os.path.isdir(pdir) and not lib._is_link(pdir):
            for fn in sorted(os.listdir(pdir), key=str.lower):
                if not fn.lower().endswith(".ini"):
                    continue
                full = os.path.join(pdir, fn)
                if os.path.isfile(full) and not lib._is_link(full):
                    candidates.append((os.path.splitext(fn)[0], full))

        friendly = {"cancel": "Cancel Mod", "nioh3fps": "Nioh3fps", "optiscaler": "OptiScaler", "reshade": "ReShade"}
        for stem, ini_path in candidates:
            norm = os.path.normcase(os.path.abspath(ini_path))
            if norm in covered:
                continue
            try:
                if os.lstat(ini_path).st_size > 256 * 1024:
                    continue
                with open(ini_path, "rb") as fh:
                    text, _ = lib._decode_ini_bytes(fh.read())
            except OSError:
                continue
            covered.add(norm)
            title = friendly.get(stem.lower(), stem)
            disp = self._rel(ini_path)
            grp_name = "Graphics & Overlays" if stem.lower() in ("optiscaler", "reshade") else "Installed Mods"
            cat = SettingCategory(f"Installed:{stem}", title, grp_name, ini_path, disp, False)
            sec = ""
            seen_keys = set()
            for raw in text.splitlines():
                line = raw.strip()
                if not line:
                    continue
                if line[0] == "[" and "]" in line:
                    sec = line[1:line.index("]")].strip()
                    continue
                commented = False
                if line[0] in (";", "#"):
                    body = line[1:].strip()
                    # Recognize commented-out default INI keys like `; block=0 ; help`
                    if "=" in body and not body.startswith(("http", "www")):
                        lhs = body.split("=", 1)[0].strip()
                        if lhs and all(ch.isalnum() or ch in ("_", "-") for ch in lhs):
                            line = body
                            commented = True
                        else:
                            continue
                    else:
                        continue
                if "=" not in line:
                    continue
                k, rest = line.split("=", 1)
                k = k.strip()
                if not k or (sec.lower(), k.lower()) in seen_keys:
                    continue
                seen_keys.add((sec.lower(), k.lower()))
                val = _strip_inline_comment(rest)
                help_txt = ""
                if ";" in rest:
                    help_txt = rest.split(";", 1)[1].strip()
                low_v = val.lower()
                if low_v in ("0", "1", "true", "false"):
                    kind = "toggle"
                    val_norm = "1" if low_v in ("1", "true") else "0"
                else:
                    kind = "manual"
                    val_norm = val
                cat.items.append(SettingItem(
                    id=f"Installed:{stem}:{sec}.{k}", source=stem, ini_path=ini_path, ini_display=disp,
                    section=sec, key=k, label=k,
                    help=help_txt or (f"Default setting from {disp}." if commented else f"Setting from {disp}."),
                    default=val_norm, value=val_norm, kind=kind,
                    live=False, apply_note="Applies on next launch",
                ))
            if cat.items:
                self.categories.append(cat)

    def _load_catalog_mod(self, root_obj: dict, mod_key: str, group: str,
                          ini_path: str, ini_disp: str, is_ef: bool, get_val) -> None:
        mod = root_obj.get(mod_key)
        if not isinstance(mod, dict):
            return
        groups = mod.get("groups", [])
        labels = mod.get("groupLabels", groups)
        cats: Dict[int, SettingCategory] = {}
        for i, gname in enumerate(groups):
            lbl = labels[i] if i < len(labels) else gname
            cats[i] = SettingCategory(
                id=f"{mod_key}:{gname}", name=lbl, group=group,
                ini_path=ini_path, ini_display=ini_disp, needs_engine_signal=is_ef,
            )
        for row in mod.get("settings", []):
            sec = str(row.get("section", ""))
            key = str(row.get("key", ""))
            label = str(row.get("label", "") or key)
            default = str(row.get("default", ""))
            kind_raw = str(row.get("kind", "choice")).lower()
            choices_raw = str(row.get("choices", ""))
            mode = str(row.get("mode", "NextLaunch"))
            legacy = str(row.get("legacy", ""))
            help_txt = str(row.get("help", ""))
            grp = int(row.get("group", 0))
            exp = bool(row.get("experimental", False))
            if sec.lower() == "extraperf" and key.lower() == "preset":
                exp = False

            if kind_raw == "manual":
                kind = "manual"
            elif kind_raw == "number":
                kind = "number"
            elif choices_raw == "0|1":
                kind = "toggle"
            else:
                kind = "choice"

            choices = [(p, friendly_choice_label(sec, key, p)) for p in choices_raw.split("|")] if (kind == "choice" and choices_raw) else []
            live = is_ef and (mode.lower() != "nextlaunch" or (legacy and legacy.lower() in LIVE_LEGACY_IDS))
            step = float(row.get("step", 1) or 1)
            item = SettingItem(
                id=f"{mod_key}:{sec}.{key}", source=mod_key, ini_path=ini_path, ini_display=ini_disp,
                section=sec, key=key, label=label, help=help_txt, default=default,
                value=get_val(ini_path, sec, key, default), kind=kind,
                lo=float(row.get("lo", 0)), hi=float(row.get("hi", 0)), step=step,
                choices=choices, live=live,
                apply_note="Applies live" if live else "Applies on next launch",
                experimental=exp, needs_engine_signal=is_ef and live,
            )
            cat = cats.setdefault(grp, SettingCategory(
                id=f"{mod_key}:{sec}", name=sec, group=group,
                ini_path=ini_path, ini_display=ini_disp, needs_engine_signal=is_ef,
            ))
            cat.items.append(item)
        for i in sorted(cats):
            if cats[i].items:
                self.categories.append(cats[i])

    def _add_look_category(self, ef_ini: str, ef_disp: str, get_val) -> None:
        cat = SettingCategory("Look:ColorFilter", "Color filter (Look)", "Camera & Look", ef_ini, ef_disp, True)
        cat.items.append(SettingItem(
            id="Look:Look.Filter", source="Look", ini_path=ef_ini, ini_display=ef_disp,
            section="Look", key="Filter", label="Color filter preset",
            help="LUT color grade applied to the game's composite pass.",
            default="0", value=get_val(ef_ini, "Look", "Filter", "0"), kind="choice",
            choices=[("0", "0 — Off"), ("1", "1 — Vivid"), ("2", "2 — Cinematic"),
                     ("3", "3 — Warm"), ("4", "4 — Cold"), ("5", "5 — Custom")],
            live=True, apply_note="Applies live", needs_engine_signal=True,
        ))
        for k, lbl, help_s, lo, hi, step in (
            ("Saturation", "Filter saturation (%)", "Saturation adjustment (-50..50).", -50, 50, 5),
            ("Contrast", "Filter contrast (%)", "Contrast adjustment (-30..30).", -30, 30, 3),
            ("Brightness", "Filter brightness", "Brightness offset (-10..10).", -10, 10, 1),
            ("Warmth", "Filter warmth", "Warmth shift (-10..10).", -10, 10, 1),
            ("Sharpen", "Sharpening (%)", "CAS-style sharpening strength (0..100).", 0, 100, 10),
        ):
            cat.items.append(SettingItem(
                id=f"Look:Look.{k}", source="Look", ini_path=ef_ini, ini_display=ef_disp,
                section="Look", key=k, label=lbl, help=help_s, default="0",
                value=get_val(ef_ini, "Look", k, "0"), kind="number",
                lo=lo, hi=hi, step=step, live=True, apply_note="Applies live", needs_engine_signal=True,
            ))
        cat.items.append(SettingItem(
            id="Look:Look.Live", source="Look", ini_path=ef_ini, ini_display=ef_disp,
            section="Look", key="Live", label="Arm live color filter at boot",
            help="Watches the color pass from startup so filter changes apply immediately.",
            default="0", value=get_val(ef_ini, "Look", "Live", "0"), kind="toggle",
            live=False, apply_note="Applies on next launch", needs_engine_signal=False,
        ))
        self.categories.append(cat)

    def _add_cam_category(self, cam_ini: str, cam_disp: str, get_val) -> None:
        cat = SettingCategory("CamKi:Camera", "Camera (CamKi)", "Camera & Look", cam_ini, cam_disp, False)
        for k, lbl, help_s, default, lo, hi, step in (
            ("CamDist", "Camera distance", "Follow distance (0 = native, 50..4000).", "0", 0, 4000, 60),
            ("CamFovDeg", "Camera FOV (degrees)", "Field of view (0 = native, 20..90).", "0", 0, 90, 5),
            ("CamOffsetRight", "Camera left / right", "Horizontal offset (-400..400).", "0", -400, 400, 20),
            ("CamOffsetUp", "Camera down / up", "Vertical offset (-400..400).", "0", -400, 400, 20),
            ("CamYawDeg", "Rotate camera (degrees)", "Yaw offset (-180..180).", "0", -180, 180, 5),
            ("CamPitchDeg", "Tilt camera (degrees)", "Pitch offset (-80..80).", "0", -80, 80, 5),
            ("CamFloorMargin", "Camera floor gap", "Floor/wall clearance (0..100).", "15", 0, 100, 5),
            ("LockOnStrength", "Lock-on camera (%)", "0 = static, 100 = game default snap.", "100", 0, 100, 10),
        ):
            cat.items.append(SettingItem(
                id=f"CamKi:CamKiProbe.{k}", source="CamKi", ini_path=cam_ini, ini_display=cam_disp,
                section="CamKiProbe", key=k, label=lbl, help=help_s, default=default,
                value=get_val(cam_ini, "CamKiProbe", k, default), kind="number",
                lo=lo, hi=hi, step=step, live=True, apply_note="Applies live (~2 s)", needs_engine_signal=False,
            ))
        self.categories.append(cat)

    def _load_manifests(self, get_val) -> None:
        mdir = lib._named(self.root, "Mods")
        if not mdir or not os.path.isdir(mdir) or lib._is_link(mdir):
            return
        for folder in sorted(os.listdir(mdir), key=str.lower):
            if not folder or folder.startswith("."):
                continue
            sdir = os.path.join(mdir, folder)
            if not os.path.isdir(sdir) or lib._is_link(sdir):
                continue
            mf = lib._named(sdir, lib.MANIFEST_FILE)
            if not mf or not os.path.isfile(mf) or lib._is_link(mf):
                continue
            cat = self._parse_manifest(folder, mf, get_val)
            if cat and cat.items:
                self.categories.append(cat)

    def _parse_manifest(self, folder: str, mf_path: str, get_val) -> Optional[SettingCategory]:
        try:
            if os.lstat(mf_path).st_size > 65536:
                return None
            with open(mf_path, "rb") as f:
                text, _ = lib._decode_ini_bytes(f.read())
        except OSError:
            return None
        mod_name, display, tab, ini_name, ini_root = folder, "", "", "", False
        rows: List[Dict[str, str]] = []
        cur: Optional[Dict[str, str]] = None
        block = 0
        for raw in text.splitlines():
            line = raw.strip()
            if not line or line[0] in (";", "#"):
                continue
            if line[0] == "[" and "]" in line:
                sec = line[1 : line.index("]")].strip().lower()
                if sec == "mod":
                    block, cur = 1, None
                elif sec == "row":
                    block = 2
                    cur = {}
                    rows.append(cur)
                else:
                    block, cur = 0, None
                continue
            if "=" not in line:
                continue
            k, v = line.split("=", 1)
            kl, v = k.strip().lower(), v.strip()
            if block == 1:
                if kl == "name":
                    mod_name = v
                elif kl == "displayname":
                    display = v
                elif kl == "tab":
                    tab = v
                elif kl == "ini":
                    ini_name = v
                elif kl == "iniin":
                    ini_root = v.lower() == "root"
            elif block == 2 and cur is not None:
                cur[kl] = v
        if not rows:
            return None
        if not ini_name:
            ini_name = mod_name + ".ini"
        if any(c in ini_name for c in '\\/:*?"<>|') or ".." in ini_name:
            return None
        ini_path = self._resolve_manifest_ini(folder, ini_name, ini_root)
        ini_disp = self._rel(ini_path)
        title = display or tab or mod_name
        cat = SettingCategory(f"Manifest:{mod_name}", title, "Installed Mods", ini_path, ini_disp, False)
        for r in rows:
            rtype = r.get("type", "").lower()
            label = r.get("label", "")
            sec = r.get("section", "")
            key = r.get("key", "")
            default = r.get("default", "0")
            help_s = r.get("help", "")
            if not (rtype and label and sec and key):
                continue
            item = SettingItem(
                id=f"Manifest:{mod_name}:{sec}.{key}", source=mod_name, ini_path=ini_path, ini_display=ini_disp,
                section=sec, key=key, label=label, help=help_s, default=default,
                value=get_val(ini_path, sec, key, default), kind="toggle",
                live=True, apply_note="Applies live (~1 s)", needs_engine_signal=False,
            )
            if rtype == "toggle":
                item.kind = "toggle"
            elif rtype == "slider":
                item.kind = "number"
                item.lo = float(r.get("min", 0))
                item.hi = float(r.get("max", 100))
                item.step = max(0.0001, float(r.get("step", 1) or 1))
            elif rtype == "list" and r.get("items"):
                item.kind = "choice"
                item.choices = [(str(i), p.strip()) for i, p in enumerate(r["items"].split(","))]
            elif rtype == "key":
                item.kind = "choice"
                item.choices = list(MANIFEST_KEYS)
            else:
                continue
            cat.items.append(item)
        return cat

    def set_value(self, item: SettingItem, new_value: str) -> SaveOutcome:
        if item.kind == "manual":
            raise lib.ShrineError(f"{item.label} is a manual INI setting.")
        val = str(new_value)
        if item.kind == "number":
            try:
                num = float(val)
            except ValueError:
                raise lib.ShrineError(f"Invalid numeric value for {item.label}.")
            val = format_number(item, num)
        elif item.kind == "toggle":
            val = "1" if val.lower() in ("1", "true", "on") else "0"
        write_ini_atomic(self.root, item.ini_path, [(item.section, item.key, val)])
        item.value = val
        running = is_game_running()
        wrote_trigger = False
        if running and item.live and item.needs_engine_signal:
            wrote_trigger = write_reload_trigger(self.root, item.ini_path, item.section, item.key)
        if running and item.live:
            msg = f"{item.label} = {item.display_value()} — saved and applied live."
        elif running:
            msg = f"{item.label} = {item.display_value()} — saved. Applies on next launch."
        else:
            msg = f"{item.label} = {item.display_value()} — saved to {item.ini_display}."
        return SaveOutcome(running, running and item.live, wrote_trigger, msg)

    def reset_category(self, category: SettingCategory) -> SaveOutcome:
        edits = [(it.section, it.key, it.default) for it in category.items if it.kind != "manual"]
        if not edits:
            return SaveOutcome(is_game_running(), False, False, f"{category.name} has no editable settings.")
        write_ini_atomic(self.root, category.ini_path, edits)
        any_live = False
        needs_sig = False
        for it in category.items:
            if it.kind != "manual":
                it.value = it.default
                if it.live:
                    any_live = True
                if it.needs_engine_signal:
                    needs_sig = True
        running = is_game_running()
        wrote_trigger = False
        if running and any_live and needs_sig:
            wrote_trigger = write_reload_trigger(self.root, category.ini_path, category.name, "*")
        msg = (
            f"{category.name} reset to defaults (live settings applied; restart-only settings apply on next launch)."
            if (running and any_live)
            else f"{category.name} reset to defaults in {category.ini_display}."
        )
        return SaveOutcome(running, running and any_live, wrote_trigger, msg)
