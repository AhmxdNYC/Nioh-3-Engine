"""Shrine settings catalog, atomic comment-preserving INI engine, and live-reload bridge (Linux/Proton).

Mirrors launcher/forge-core/Settings.cs so Windows WPF and Linux Tk share identical
Layout-2/Layout-1 INI resolution, catalog metadata, manifest rows, atomic INI
writes, and mid-game live-reload signaling (.shrine-reload trigger file).
"""
from __future__ import annotations

from dataclasses import dataclass, field
import json
import math
import os
from pathlib import Path
import re
import time
from typing import Callable, Dict, List, Optional, Tuple
import uuid

import color_list
import forge_layout
import mod_catalog
import shrine_lib as lib
import ini_defaults

RELOAD_TRIGGER_FILE = ".shrine-reload"

_HERE_PARENTS = Path(__file__).resolve().parents
CATALOG_CANDIDATES = (
    lib.RESOURCE_DIR / "catalog.json",
    *((_HERE_PARENTS[3] / "mod" / "settings" / "catalog.json",) if len(_HERE_PARENTS) > 3 else ()),
)

# B8: Boss Rematch applies its live flags when it re-reads its ini: at every menu open, and once a second while the menu is open
BOSS_REMATCH_LIVE_NOTE = "Applies live (when the One boss page opens)"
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
_game_pids_override: Optional[Callable[[], List[int]]] = None

GAME_EXE_NAME = "nioh3.exe"
# Processes whose command line names Nioh3.exe without being the game: Steam's reaper / SteamLaunch, Proton's python
# script, pressure-vessel / bwrap, the wine loaders and wineserver (#292).
WRAPPER_NAMES = frozenset((
    "reaper", "steam", "steam.sh", "steamlaunch", "steamwebhelper", "python", "python3", "proton",
    "pressure-vessel-wrap", "pressure-vessel-adverb", "pressure-vessel-launcher", "srt-bwrap", "bwrap",
    "wine", "wine64", "wine-preloader", "wine64-preloader", "wineserver", "sh", "bash", "env",
))
WINE_LOADERS = frozenset(("wine", "wine64", "wine-preloader", "wine64-preloader"))


def set_game_running_override(fn: Optional[Callable[[], bool]]) -> None:
    global _game_running_override
    _game_running_override = fn


def set_game_pids_override(fn: Optional[Callable[[], List[int]]]) -> None:
    global _game_pids_override
    _game_pids_override = fn


def _basename_any(path: str) -> str:
    """Last path component for both / and \\ separators (Wine shows Z:\\...\\Nioh3.exe)."""
    return path.replace("\\", "/").rstrip("/").rsplit("/", 1)[-1]


def proc_state(stat_text: str) -> str:
    """Process state letter from /proc/<pid>/stat ("pid (comm) S ..."); comm may hold spaces or parens."""
    tail = stat_text.rsplit(")", 1)[-1].split()
    return tail[0] if tail else ""


def is_game_process(pid: int, cmdline: bytes, stat_text: str = "", comm: str = "", self_pid: int = -1) -> bool:
    """True only for the game itself: argv[0] (or Wine's comm) is Nioh3.exe, not a zombie, not a wrapper, not us."""
    if pid == self_pid or pid <= 0:
        return False
    if proc_state(stat_text) in ("Z", "X", "x"):
        return False
    argv = [a for a in (cmdline or b"").split(b"\0") if a]
    if not argv:
        return False  # zombies and kernel threads have no command line
    arg0 = argv[0].decode("utf-8", errors="ignore").strip()
    base = _basename_any(arg0).lower()
    if base in WRAPPER_NAMES and base not in WINE_LOADERS:
        return False
    if base == GAME_EXE_NAME:
        return True
    # A Wine process whose argv was not rewritten yet still names itself through comm.
    comm_l = (comm or "").strip().lower()
    return base in WINE_LOADERS and comm_l == GAME_EXE_NAME


def _read(path: str, binary: bool = False, limit: int = 8192):
    with open(path, "rb") as f:
        data = f.read(limit)
    return data if binary else data.decode("utf-8", errors="ignore")


def scan_game_pids(proc_root: str = "/proc", self_pid: Optional[int] = None) -> List[int]:
    """PIDs under proc_root that are the running game (see is_game_process)."""
    if self_pid is None:
        self_pid = os.getpid()
    found: List[int] = []
    try:
        names = os.listdir(proc_root)
    except OSError:
        return found
    for name in names:
        if not name.isdigit():
            continue
        base = os.path.join(proc_root, name)
        try:
            cmd = _read(os.path.join(base, "cmdline"), binary=True)
        except OSError:
            continue
        try:
            stat = _read(os.path.join(base, "stat"))
        except OSError:
            stat = ""
        try:
            comm = _read(os.path.join(base, "comm"), limit=256)
        except OSError:
            comm = ""
        if is_game_process(int(name), cmd, stat, comm, self_pid):
            found.append(int(name))
    return sorted(found)


def game_pids() -> List[int]:
    """PIDs of the running Nioh3.exe. Empty when the game is not running (or a running-override is set)."""
    if _game_pids_override is not None:
        return sorted(int(p) for p in (_game_pids_override() or []))
    if _game_running_override is not None:
        return []
    if os.path.isdir("/proc"):
        return scan_game_pids("/proc")
    return []


def is_game_running() -> bool:
    if _game_running_override is not None:
        return bool(_game_running_override())
    return bool(game_pids())


def describe_pids(pids: List[int]) -> str:
    pids = list(pids)
    if not pids:
        return ""
    return ("PID " if len(pids) == 1 else "PIDs ") + ", ".join(str(p) for p in pids)


def end_game(pids: List[int], wait: float = 3.0, *, kill: Optional[Callable[[int, int], None]] = None,
             sleep: Optional[Callable[[float], None]] = None,
             current: Optional[Callable[[], List[int]]] = None) -> List[int]:
    """SIGTERM, then SIGKILL after `wait` seconds, the given PIDs that the detector still reports as the game.
    PIDs the detector does not return are never signalled. Returns the game PIDs still alive afterwards."""
    import signal
    kill = kill or os.kill
    sleep = sleep or time.sleep
    current = current or game_pids
    targets = [p for p in pids if p in set(current())]

    def alive() -> List[int]:
        now = set(current())
        return [p for p in targets if p in now]

    for sig, budget in ((signal.SIGTERM, wait), (getattr(signal, "SIGKILL", signal.SIGTERM), 2.0)):
        left = alive()
        if not left:
            return []
        for p in left:
            try:
                kill(p, sig)
            except (ProcessLookupError, PermissionError, OSError):
                pass
        steps = max(1, int(budget / 0.1))
        for _ in range(steps):
            if not alive():
                return []
            sleep(0.1)
    return alive()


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
    kind: str  # "toggle", "choice", "number", "text", "manual" (read-only)
    lo: float = 0.0
    hi: float = 0.0
    step: float = 1.0
    choices: List[Tuple[str, str]] = field(default_factory=list)
    live: bool = False
    apply_note: str = "Applies on next launch"
    experimental: bool = False
    needs_engine_signal: bool = False
    toggle_true: str = "1"
    toggle_false: str = "0"
    is_yaml: bool = False
    yaml_path_key: str = ""
    yaml_fallback_path: str = ""
    color_parts: Optional[list] = field(default=None, repr=False, compare=False)  # a colour: its hue, saturation, brightness (color_list)
    color_of: Optional["SettingItem"] = field(default=None, repr=False, compare=False)  # one of those three: its colour
    sets_all: bool = False  # the row for every colour of its mod at once (Sets=all)
    color_sets: Optional[list] = field(default=None, repr=False, compare=False)  # those colours
    color_all: Optional["SettingItem"] = field(default=None, repr=False, compare=False)  # a colour: that row
    third_party: bool = False  # no shipped default: the first seen value is the default (ini_defaults)

    @property
    def tucked(self) -> bool:  # the three sliders of a colour are there for "My own colour" only
        return self.color_of is not None and self.color_of.display_value() != color_list.OWN

    def shown(self, advanced: bool) -> bool:
        return (advanced or not self.experimental) and not self.tucked

    @property
    def is_modified(self) -> bool:
        return (self.value or "").strip().lower() != (self.default or "").strip().lower()

    def matches(self, query: str) -> bool:
        if not query or not query.strip():
            return True
        hay = f"{self.label}|{self.section}|{self.key}|{self.help}|{self.source}|{self.ini_display}".lower()
        return all(w in hay for w in query.lower().split())

    def display_value(self) -> str:
        cur = (self.value or "").strip()
        if self.kind == "toggle":
            return "On" if cur.lower() in ("1", "true", "on", "yes", self.toggle_true.lower()) else "Off"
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
    chart_files: List[Tuple[str, str]] = field(default_factory=list)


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


def strip_restart_hint(text: str) -> str:
    """A live row's help must not tell the player to restart (RenderDistance: "Save and restart if you edit it here.")."""
    s = text or ""
    for phrase in ("Save and restart if you edit it here.", "Save and restart if you edit it here"):
        i = s.lower().find(phrase.lower())
        if i >= 0:
            s = (s[:i] + s[i + len(phrase):]).strip()
    return s.strip()


LOOK_NOT_ARMED_NOTE = ('Applies live only if a filter was on at launch; turn on "Arm live color filter at boot" '
                       "to make it always live. Otherwise next launch")


def look_armed(raw: str) -> bool:
    try:
        return int((raw or "").split(";")[0].split("#")[0].strip()) != 0
    except ValueError:
        return False


LOOSE_HEADING = "Installed Mods"


def _poll_text(ms: int) -> str:
    """IniPollMs= in a manifest: the mod re-reads its rows' ini keys about that often while the game runs. "~0.5 s", or "" (the rows
    then say "Applies on next launch")."""
    return f"~{ms / 1000:g} s" if ms > 0 else ""


# Training reads its ini once at startup, except these [Practice] keys (mod/practice/practice_stats_game.h kPstKey,
# re-read by PstIniPoll about every second). Same list as "live" of Nioh3Training in catalog.json (the new Mod Forge reads that one).
# 2.0.28 (tools batch B): the Frame Meter's keys live in its own Mods/FrameMeter/Nioh3FrameMeter.ini [FrameMeter] (FRAME_METER_OWN_INI,
# re-read by the meter about every second); the Style / DPS meters' in Nioh3StyleMeter.ini / Nioh3DpsMeter.ini (their manifests' Ini=).
TRAINING_PRACTICE_POLLED = {k.lower() for k in (
    "PlayerInfiniteKi DamageDealtPct DamageTakenPct BossKiDrainPerSec BossSpeedPct PlayerInfiniteNinjutsu PlayerSpeedPct "
    "KiDamageDealtPct OneHitKiBreak HoldKiBreak KiLog HoldKiBreakV2 KiFloorDepth PlayerInfiniteSoulCore "
    "DarkRealm BossNumbers").split()}
FRAME_METER_OWN_INI = ("Mods", "FrameMeter", "Nioh3FrameMeter.ini")


def fm_live(stem: str, section: str) -> bool:
    """A [FrameMeter] key of the Frame Meter's own ini: the meter re-reads it about every second."""
    return (stem or "").lower() == "nioh3framemeter" and (section or "").lower() == "framemeter"


def training_key_live(section: str, key: str) -> bool:
    return (section or "").lower() == "practice" and (key or "").lower() in TRAINING_PRACTICE_POLLED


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


# The mod menu listens for the reload signal beside its own ini; the other modules re-read theirs, or read it at start only.
RELOAD_OWNER = "menu"

# Catalog groups of the mod menu and its overlay, shown under the heading "Mod Menu"
MENU_GROUPS = ("Overlay", "Menu")


class SettingsStore:
    def __init__(self, game_root: str):
        self.root = os.path.abspath(game_root)
        # (ini name, section, key), lower case -> the ini of the module that owns the key now (catalog.json: "owner", "ownerIniOnly")
        self._moved_keys: Dict[Tuple[str, str, str], str] = {}
        self.categories: List[SettingCategory] = []
        self.reload()

    def resolve_module_ini(self, base_name: str) -> str:
        return lib.own_ini(self.root, base_name + ".ini")

    def ini_of(self, base_name: str, section: str, key: str) -> str:
        """The ini one setting lives in; base_name is the file it was in before its module got its own."""
        return self._moved_keys.get((base_name.lower(), section.lower(), key.lower())) or self.resolve_module_ini(base_name)

    def _resolve_manifest_ini(self, group: str, folder: str, ini_name: str, ini_root: bool) -> str:
        return lib.own_ini(self.root, ini_name) if ini_root else forge_layout.at(self.root, group, folder, ini_name)

    def _rel(self, full: str) -> str:
        try:
            return (forge_layout.rel(self.root, full) or os.path.relpath(full, self.root)).replace("\\", "/")
        except ValueError:
            return os.path.basename(full)

    def _load_catalog(self) -> Optional[dict]:
        candidates = [
            Path(forge_layout.at(self.root, "Common", "catalog.json")),
            Path(forge_layout.at(self.root, "catalog.json")),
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
        self._moved_keys.clear()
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
            cf_ini = self.resolve_module_ini("Nioh3ColorFilters")  # [Look] is Color Filters' own
            self._add_look_category(cf_ini, self._rel(cf_ini), get_val)
            cam_ini = self.resolve_module_ini("Nioh3CamKiProbe")
            self._add_cam_category(cam_ini, self._rel(cam_ini), get_val)
            for stem, mod in cat.items():
                for page in mod.get("pages", ()):
                    if page["source"] not in ("Look", "CamKi"):  # these two have their own lists here
                        self._add_page(stem, page, get_val)
            br_ini = self.resolve_module_ini("Nioh3BossRush")
            self._load_catalog_mod(cat, "Nioh3BossRush", "Boss Rush", br_ini, self._rel(br_ini), False, get_val)
        self._combo_rows, self._manifest_titles = [], {}
        self._load_manifests(get_val)
        self._add_combo_rows()
        self._load_training_categories()
        self._load_installed_mod_inis()
        self._load_community_yaml_and_charts()
        for c in self.categories:
            color_list.link(c.items)

    def _load_community_yaml_and_charts(self) -> None:
        """Generic community YAML (including hex-catalog SkillConfig) + PNG reference chart discovery."""
        import re as _re

        def is_hex4(s: str) -> bool:
            return len(s) == 4 and all(c in "0123456789abcdefABCDEF" for c in s)

        def humanize(raw: str) -> str:
            s = _re.sub(r"[_\-]+", " ", raw or "").strip()
            s = _re.sub(r"([a-z0-9])([A-Z])", r"\1 \2", s)
            return " ".join(w[:1].upper() + w[1:] for w in s.split()) if s else ""

        def parse_catalog_line(comment: str) -> Optional[Tuple[str, str]]:
            c = (comment or "").strip()
            if len(c) < 7 or not is_hex4(c[:4]) or c[4:6] != "  ":
                return None
            rest = c[4:].lstrip(" ")
            nm = rest.split("  ", 1)[0].strip()
            if not nm:
                return None
            if nm == "?":
                nm = f"Move {c[:4]}"
            return (c[:4], nm)

        def parse_inline_hex(comment: str) -> List[Tuple[str, str]]:
            res: List[Tuple[str, str]] = []
            low = (comment or "").lower()
            for tag in ("default:", "also:"):
                pos = 0
                while True:
                    p = low.find(tag, pos)
                    if p < 0:
                        break
                    a = p + len(tag)
                    while a < len(comment) and comment[a] == " ":
                        a += 1
                    if a + 4 <= len(comment) and is_hex4(comment[a : a + 4]) and (a + 4 == len(comment) or comment[a + 4] == " "):
                        cid = comment[a : a + 4]
                        na = a + 4
                        while na < len(comment) and comment[na] == " ":
                            na += 1
                        ne = len(comment)
                        for stop in ("   ", "  also:", "  default:", " [L2_RENAME"):
                            sp = comment.find(stop, na)
                            if 0 <= sp < ne:
                                ne = sp
                        nm = comment[na:ne].strip()
                        par = nm.find(" (")
                        if par >= 3:
                            nm = nm[:par].strip()
                        if nm:
                            res.append((cid, nm))
                    pos = a
            return res

        def clean_slot_label(comment: str) -> str:
            cut = len(comment or "")
            for stop in ("   ", " default:", " also:", " [L2_RENAME"):
                sp = (comment or "").find(stop)
                if 0 <= sp < cut:
                    cut = sp
            return (comment or "")[:cut].strip()

        def find_comment_idx(rest: str) -> int:
            in_s = in_d = False
            for i, ch in enumerate(rest):
                if ch == "'" and not in_d:
                    in_s = not in_s
                elif ch == '"' and not in_s:
                    in_d = not in_d
                elif ch == "#" and not in_s and not in_d and (i == 0 or rest[i - 1] in (" ", "\t")):
                    return i
            return -1

        def parse_yaml_cat(full: str, mod_name: str, tab_name: str, is_secondary: bool, target: Optional[str] = None) -> Optional[SettingCategory]:
            # full = the file read; target = the file written (the Skill Mod's settings file not made yet: read its defaults)
            tgt = target or full
            try:
                if os.lstat(full).st_size <= 0 or os.lstat(full).st_size > 524288:
                    return None
                with open(full, "rb") as fh:
                    text, _ = lib._decode_ini_bytes(fh.read())
            except OSError:
                return None
            rel = self._rel(tgt)
            cat = SettingCategory(f"Yaml:{rel}", tab_name, "Installed Mods", tgt, rel + ("" if tgt == full else " (from default)"), False)
            stack: List[Tuple[int, str]] = []
            group_cat: List[Tuple[str, str]] = []
            seen_secs = set()
            for raw in text.splitlines():
                ind = len(raw) - len(raw.lstrip(" "))
                tr = raw[ind:].rstrip()
                if not tr:
                    continue
                if tr.startswith("#"):
                    if stack:
                        pair = parse_catalog_line(tr[1:])
                        if pair:
                            group_cat.append(pair)
                    continue
                if tr[0] in ("-", "\t", "{", "[") or ":" not in tr:
                    continue
                colon = tr.index(":")
                key = tr[:colon].strip()
                if not key:
                    continue
                prev_d = len(stack)
                while stack and stack[-1][0] >= ind:
                    stack.pop()
                if len(stack) < prev_d and not stack:
                    group_cat.clear()
                rest = tr[colon + 1 :]
                ci = find_comment_idx(rest)
                val = (rest[:ci] if ci >= 0 else rest).strip()
                cmt = rest[ci + 1 :].strip() if ci >= 0 else ""
                if not val:
                    if not stack:
                        group_cat.clear()
                    stack.append((ind, key))
                    seen_secs.add(key)
                    continue
                if val in ("|", ">") or val.startswith(("{", "[")):
                    continue
                ypath = ".".join([s[1] for s in stack] + [key])
                sec_lbl = " › ".join(humanize(s[1]) for s in stack) if stack else "General"
                item = SettingItem(
                    id=f"Yaml:{rel}:{ypath}", source=mod_name, ini_path=tgt, ini_display=rel,
                    section=sec_lbl, key=key, label=humanize(key), help=cmt,
                    default=val, value=val, kind="text", live=False,
                    apply_note=f"Saved to {rel}", is_yaml=True, yaml_path_key=ypath, yaml_fallback_path=full,
                )
                inl_pairs = parse_inline_hex(cmt)
                if (val == "0" or is_hex4(val)) and (group_cat or inl_pairs):
                    seen_ids: Dict[str, int] = {}
                    choices: List[Tuple[str, str]] = []
                    def add_opt(oid: str, olbl: str) -> None:
                        k = oid.lower()
                        if k in seen_ids:
                            idx = seen_ids[k]
                            if choices[idx][1].lower() == choices[idx][0].lower() and olbl:
                                choices[idx] = (choices[idx][0], olbl)
                            return
                        seen_ids[k] = len(choices)
                        choices.append((oid, olbl or oid))
                    add_opt("0", "Off")
                    for oid, olbl in inl_pairs:
                        add_opt(oid, olbl)
                    for oid, olbl in group_cat:
                        add_opt(oid, olbl)
                    if val != "0":
                        add_opt(val, val)
                    if inl_pairs and "default:" in cmt.lower():
                        item.default = inl_pairs[0][0]
                    sl = clean_slot_label(cmt)
                    if sl:
                        item.label = sl
                    item.kind = "choice"
                    item.choices = choices
                elif val.lower() in ("on", "off"):
                    item.kind, item.toggle_true, item.toggle_false = "toggle", "on", "off"
                elif val.lower() in ("yes", "no"):
                    item.kind, item.toggle_true, item.toggle_false = "toggle", "yes", "no"
                elif val.lower() in ("true", "false"):
                    item.kind, item.toggle_true, item.toggle_false = "toggle", "true", "false"
                else:
                    try:
                        iv = int(val)
                        item.kind, item.lo, item.hi, item.step = "number", min(0, iv - 100), max(1000, iv + 100), 1
                    except ValueError:
                        pass
                cat.items.append(item)

            # Cross-sibling hex choice label enrichment
            sec_names: Dict[str, Dict[str, str]] = {}
            for it in cat.items:
                if it.kind != "choice":
                    continue
                sm = sec_names.setdefault(it.section.lower(), {})
                for oid, olbl in it.choices:
                    if olbl and olbl.lower() != oid.lower():
                        sm[oid.lower()] = olbl
            for it in cat.items:
                if it.kind != "choice":
                    continue
                sm = sec_names.get(it.section.lower(), {})
                it.choices = [(oid, sm.get(oid.lower(), olbl) if olbl.lower() == oid.lower() else olbl) for oid, olbl in it.choices]

            if is_secondary and (len(seen_secs) < 2 or len(cat.items) < 4):
                return None
            return cat if cat.items else None

        folders: List[Tuple[str, str]] = []
        seen_dirs = set()
        def add_dir(disp: str, dpath: str) -> None:
            if dpath and os.path.isdir(dpath) and not lib._is_link(dpath):
                norm = os.path.normcase(os.path.abspath(dpath))
                if norm not in seen_dirs:
                    seen_dirs.add(norm)
                    folders.append((disp, os.path.abspath(dpath)))

        add_dir("Nioh 3 Skill Mod", os.path.join(self.root, "Nioh3SkillMod"))
        for fn in sorted(os.listdir(self.root), key=str.lower):
            if not fn.lower().endswith(".asi"):
                continue
            stem = os.path.splitext(fn)[0]
            if stem.lower().startswith("nioh3engine") or stem.lower() in ("nioh3training", "nioh3bossrematch", "nioh3camkiprobe"):
                continue
            disp = "Nioh 3 Skill Mod" if stem.lower() == "nioh3skillmod" else humanize(stem)
            add_dir(disp, os.path.join(self.root, stem))

        for mod_name, dpath in folders:
            mod_cats: List[SettingCategory] = []
            try:
                entries = sorted(os.listdir(dpath), key=str.lower)
            except OSError:
                continue
            yamls = [fn for fn in entries if fn.lower().endswith((".yaml", ".yml")) and "default" not in fn.lower()]
            skill_target = skill_src = None
            if mod_name == "Nioh 3 Skill Mod":
                # only the settings file the mod reads now (SkillMod_<ver>.yaml / SkillMod.yaml); older ones are left alone
                skill_target = lib.skill_mod_settings_yaml(dpath)
                yamls = [fn for fn in yamls if not lib.is_stale_skill_mod_settings(os.path.join(dpath, fn), skill_target)]
                if not os.path.isfile(skill_target):
                    skill_src = lib._named(dpath, "SkillMod.default.yaml")
                    if skill_src and (lib._is_link(skill_src) or not os.path.isfile(skill_src)):
                        skill_src = None
            # Primary config matching folder name first
            yamls.sort(key=lambda fn: (0 if os.path.splitext(fn)[0].lower() in os.path.basename(dpath).lower() else 1, fn.lower()))
            if skill_src:
                c = parse_yaml_cat(skill_src, mod_name, "Options", False, target=skill_target)
                if c:
                    mod_cats.append(c)
            for fn in yamls:
                full = os.path.join(dpath, fn)
                if not os.path.isfile(full) or lib._is_link(full):
                    continue
                tname = "Options" if not mod_cats else humanize(_re.sub(r"[_\-][vV]\d+(?:\.\d+)*$", "", os.path.splitext(fn)[0]))
                c = parse_yaml_cat(full, mod_name, tname, bool(mod_cats))
                if c:
                    mod_cats.append(c)
            pngs = [fn for fn in entries if fn.lower().endswith(".png") and os.path.isfile(os.path.join(dpath, fn)) and not lib._is_link(os.path.join(dpath, fn))]
            pngs.sort(key=lambda fn: (0 if "samurai" in fn.lower() else 1, fn.lower()))
            if pngs:
                rel_d = self._rel(dpath)
                cc = SettingCategory(
                    f"Charts:{rel_d}", "Charts", mod_name, os.path.join(dpath, pngs[0]),
                    f"{rel_d} ({len(pngs)} PNG chart{'' if len(pngs) == 1 else 's'})", False,
                    chart_files=[(_re.sub(r"^[vV]\d+(?:\.\d+)*[_\-\s]+", "", os.path.splitext(fn)[0]).replace("_", " ").replace("-", " ").strip() or "Chart", os.path.join(dpath, fn)) for fn in pngs],
                )
                mod_cats.append(cc)
            if len(mod_cats) >= 2:
                for c in mod_cats:
                    c.group = mod_name
            elif len(mod_cats) == 1 and not mod_cats[0].chart_files:
                mod_cats[0].name = mod_name
            self.categories.extend(mod_cats)

    def _load_training_categories(self) -> None:
        """Audit M5: Nioh3Training.ini sections as Training categories, minus keys a manifest row already shows."""
        ini_path = self.resolve_module_ini("Nioh3Training")
        if not os.path.isfile(ini_path) or lib._is_link(ini_path):
            return
        try:
            if os.lstat(ini_path).st_size > 512 * 1024:
                return
            with open(ini_path, "rb") as fh:
                text, _ = lib._decode_ini_bytes(fh.read())
        except OSError:
            return
        norm = os.path.normcase(os.path.abspath(ini_path))
        shown = {(it.section.lower(), it.key.lower()) for it in [i for c in self.categories for i in c.items] + [r[0] for r in self._combo_rows]
                 if it.ini_path and os.path.normcase(os.path.abspath(it.ini_path)) == norm}
        disp = self._rel(ini_path)
        by_sec: Dict[str, SettingCategory] = {}
        seen = set()
        sec, comments = "", []
        for raw in text.splitlines():
            line = raw.strip()
            if not line:
                comments = []
                continue
            if line[0] in (";", "#"):
                if not re.fullmatch(r"type:\s*(number|switch|text)", line[1:].strip(), re.I):  # for Mod Forge, not for the reader
                    comments.append(line[1:].strip())
                continue
            if line[0] == "[" and "]" in line:
                sec, comments = line[1:line.index("]")].strip(), []
                continue
            if "=" not in line:
                continue
            k, rest = line.split("=", 1)
            k = k.strip()
            sig = (sec.lower(), k.lower())
            if not k or sig in seen or sig in shown:
                comments = []
                continue
            seen.add(sig)
            val = _strip_inline_comment(rest)
            help_txt = " ".join(comments).strip()
            comments = []
            if len(help_txt) > 220:
                help_txt = help_txt[:217].rstrip() + "..."
            low_v = val.lower()
            kind = "toggle" if low_v in ("0", "1") else "text"  # same controls as the other generic inis
            live = training_key_live(sec, k)
            cat = by_sec.get(sec.lower())
            if cat is None:
                cat = SettingCategory(f"Training:{sec or 'General'}", sec or "General", "Training", ini_path, disp, False)
                by_sec[sec.lower()] = cat
            item = SettingItem(
                id=f"Training:{sec}.{k}", source="Nioh3Training", ini_path=ini_path, ini_display=disp,
                section=sec, key=k, label=k, help=help_txt or f"Setting from {disp}.",
                default=val, value=val, kind=kind,
                live=live, apply_note="Applies live (~1 s)" if live else "Applies on next launch",
            )
            cat.items.append(item)
        self.categories.extend(c for c in by_sec.values() if c.items)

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
        # 2.0.28 (tools batch B): the Frame Meter's own settings file (no manifest rows: the game menu draws its page)
        fm_dir = lib._named(self.root, FRAME_METER_OWN_INI[0])
        fm_dir = lib._named(fm_dir, FRAME_METER_OWN_INI[1]) if fm_dir and os.path.isdir(fm_dir) else None
        fm_ini = lib._named(fm_dir, FRAME_METER_OWN_INI[2]) if fm_dir and os.path.isdir(fm_dir) and not lib._is_link(fm_dir) else None
        if fm_ini and os.path.isfile(fm_ini) and not lib._is_link(fm_ini):
            candidates.append((os.path.splitext(FRAME_METER_OWN_INI[2])[0], fm_ini))

        friendly = {"cancel": "Cancel Mod", "nioh3fps": "Nioh3fps", "optiscaler": "OptiScaler", "reshade": "ReShade",
                    "nioh3framemeter": "Frame Meter"}
        first_seen = ini_defaults.load(self.root)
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
                kind = "toggle" if low_v in ("0", "1", "true", "false") else "text"
                words = ("1", "0") if low_v in ("0", "1") else ("True", "False") if val[:1].isupper() else ("true", "false")
                cat.items.append(SettingItem(
                    id=f"Installed:{stem}:{sec}.{k}", source=stem, ini_path=ini_path, ini_display=disp,
                    section=sec, key=k, label=k,
                    help=help_txt or (f"Default setting from {disp}." if commented else f"Setting from {disp}."),
                    default=ini_defaults.lookup(first_seen, disp, sec, k, val), value=val, kind=kind,
                    toggle_true=words[0], toggle_false=words[1], third_party=True,
                    live=fm_live(stem, sec), apply_note="Applies live (~1 s)" if fm_live(stem, sec) else "Applies on next launch",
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
        for owner, names in (mod.get("ownerIniOnly") or {}).items():
            for full in names:
                sec, _, key = str(full).partition(".")
                self._moved_keys[(mod_key.lower(), sec.lower(), key.lower())] = self.resolve_module_ini("Nioh3" + owner)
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
            # audit M2: Reset writes the shipped ini value where it differs from the code default
            shipped = str(row.get("shipped", "") or "")
            # audit M27: applied live by the reload signal (shrine_reload.h Pass 5) though the in-game row is NextLaunch
            forge_live = bool(row.get("forgeLive", False))
            # audit #1: a row another mod owns ("owner": "Streaming") lives in that mod's own ini (Nioh3Streaming.ini)
            owner = str(row.get("owner", "") or "")
            row_ini = self.resolve_module_ini("Nioh3" + owner) if owner else ini_path
            row_disp = self._rel(row_ini) if owner else ini_disp
            if owner:
                self._moved_keys[(mod_key.lower(), sec.lower(), key.lower())] = row_ini
            grp = int(row.get("group", 0))
            if is_ef and owner.lower() == RELOAD_OWNER and grp < len(groups) and groups[grp] not in MENU_GROUPS:
                grp = groups.index("Menu")  # the menu's rows on a page of Engine Fix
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
            # B8: Boss Rematch's plain flags (forgeLive there) are applied by Boss Rematch when it re-reads its ini; no engine signal
            live = (is_ef and (mode.lower() != "nextlaunch" or bool(legacy and legacy.lower() in LIVE_LEGACY_IDS) or forge_live)) or (not is_ef and forge_live)
            if live:
                help_txt = strip_restart_hint(help_txt)
            step = float(row.get("step", 1) or 1)
            item = SettingItem(
                id=f"{mod_key}:{sec}.{key}", source=mod_key, ini_path=row_ini, ini_display=row_disp,
                section=sec, key=key, label=label, help=help_txt, default=shipped or default,
                value=get_val(row_ini, sec, key, default), kind=kind,
                lo=float(row.get("lo", 0)), hi=float(row.get("hi", 0)), step=step,
                choices=choices, live=live,
                apply_note=("Applies live" if is_ef else BOSS_REMATCH_LIVE_NOTE) if live else "Applies on next launch",
                experimental=exp, needs_engine_signal=is_ef and live and owner.lower() in ("", RELOAD_OWNER),
            )
            cat = cats.setdefault(grp, SettingCategory(
                id=f"{mod_key}:{sec}", name=sec, group=group,
                ini_path=ini_path, ini_display=ini_disp, needs_engine_signal=is_ef,
            ))
            cat.items.append(item)
        # the mod menu's own settings come last, under their own heading; the ids stay as they were
        for i in cats:
            if is_ef and cats[i].id.partition(":")[2] in MENU_GROUPS:
                cats[i].group = "Mod Menu"
                own = cats[i].id.partition(":")[2]
                cats[i].items.sort(key=lambda item: item.section != own)  # the rows that came from another page go after its own
        for i in sorted(cats, key=lambda i: (cats[i].group != group, i)):
            if cats[i].items:
                self.categories.append(cats[i])

    def _add_look_category(self, cf_ini: str, cf_disp: str, get_val) -> None:
        cat = SettingCategory("Look:ColorFilter", "Color filter (Look)", "Camera & Look", cf_ini, cf_disp, False)
        cat.items.append(SettingItem(
            id="Look:Look.Filter", source="Look", ini_path=cf_ini, ini_display=cf_disp,
            section="Look", key="Filter", label="Color filter preset",
            help="LUT color grade applied to the game's composite pass.",
            default="0", value=get_val(cf_ini, "Look", "Filter", "0"), kind="choice",
            choices=[("0", "0 — Off"), ("1", "1 — Vivid"), ("2", "2 — Cinematic"),
                     ("3", "3 — Warm"), ("4", "4 — Cold"), ("5", "5 — Custom")],
            live=True, apply_note="Applies live", needs_engine_signal=False,
        ))
        for k, lbl, help_s, lo, hi, step in (
            ("Saturation", "Filter saturation (%)", "Saturation adjustment (-50..50).", -50, 50, 5),
            ("Contrast", "Filter contrast (%)", "Contrast adjustment (-30..30).", -30, 30, 3),
            ("Brightness", "Filter brightness", "Brightness offset (-10..10).", -10, 10, 1),
            ("Warmth", "Filter warmth", "Warmth shift (-10..10).", -10, 10, 1),
            ("Sharpen", "Sharpening (%)", "CAS-style sharpening strength (0..100).", 0, 100, 10),
        ):
            cat.items.append(SettingItem(
                id=f"Look:Look.{k}", source="Look", ini_path=cf_ini, ini_display=cf_disp,
                section="Look", key=k, label=lbl, help=help_s, default="0",
                value=get_val(cf_ini, "Look", k, "0"), kind="number",
                lo=lo, hi=hi, step=step, live=True, apply_note="Applies live", needs_engine_signal=False,
            ))
        cat.items.append(SettingItem(
            id="Look:Look.Live", source="Look", ini_path=cf_ini, ini_display=cf_disp,
            section="Look", key="Live", label="Arm live color filter at boot",
            help="Watches the color pass from startup so filter changes apply immediately.",
            default="0", value=get_val(cf_ini, "Look", "Live", "0"), kind="toggle",
            live=False, apply_note="Applies on next launch", needs_engine_signal=False,
        ))
        # The filter rows are live only when the color pass is watched: [Look] Live=1, or a filter was on at launch.
        # Without Live=1 say so instead of "Applies live". Color Filters re-reads its ini itself: no engine signal.
        if not look_armed(get_val(cf_ini, "Look", "Live", "0")):
            for it in cat.items:
                if it.key.lower() != "live":
                    it.live = False
                    it.apply_note = LOOK_NOT_ARMED_NOTE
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
            ("LockOnPull", "Lock-on strength", "Turn to the enemy: 0 = the game's own, -100 = none, 100 = three times as fast.", "0", -100, 100, 10),
            ("LockOnStrength", "Camera in grabs / finishers (%)", "Grabs and finishers only: 0 = the camera does not follow, 100 = the game's own.", "100", 0, 100, 10),
        ):
            cat.items.append(SettingItem(
                id=f"CamKi:CamKiProbe.{k}", source="CamKi", ini_path=cam_ini, ini_display=cam_disp,
                section="CamKiProbe", key=k, label=lbl, help=help_s, default=default,
                value=get_val(cam_ini, "CamKiProbe", k, default), kind="number",
                lo=lo, hi=hi, step=step, live=True, apply_note="Applies live (~2 s)", needs_engine_signal=False,
            ))
        self.categories.append(cat)

    def _add_page(self, stem: str, page: dict, get_val) -> None:
        """A page of switches that a mod describes whole in its catalog entry ("pages", = AddPage in Settings.cs)."""
        ini, source, every = self.resolve_module_ini(stem), page["source"], page["everyMs"] / 1000
        cat = SettingCategory(f"{source}:{page['id']}", page["name"], page["group"], ini, self._rel(ini), False)
        for r in page["rows"]:
            sec, key = r["section"], r["key"]
            cat.items.append(SettingItem(
                id=f"{source}:{sec}.{key}", source=source, ini_path=ini, ini_display=cat.ini_display, section=sec, key=key,
                label=r["label"], help=r["help"], default=r["default"], value=get_val(ini, sec, key, r["default"]), kind=r["kind"],
                live=bool(r.get("live")), apply_note=f"Applies live (~{every:g} s)" if r.get("live") else "Applies on next launch",
                needs_engine_signal=False,
            ))
        self.categories.append(cat)

    def _load_manifests(self, get_val) -> None:
        for group in ("Mods", "Performance"):
            self._load_manifests_in(group, get_val)

    def _add_combo_rows(self) -> None:
        """The rows with ForCombo= (n3manifest.h) stand on Mod Combos' page only (= AddComboRows in Settings.cs)."""
        page = next((c for c in self.categories if c.id.lower() == "manifest:modcombos"), None)
        for item, mod, partner in self._combo_rows if page else ():
            names = [self._manifest_titles.get(n.lower()) or re.sub(r"(?<=[a-z])(?=[A-Z])", " ", n) for n in (mod, partner)]
            item.label = f"{names[0]} + {names[1]}: {item.label}"
            page.items.append(item)

    def _load_manifests_in(self, group: str, get_val) -> None:
        mdir = lib._named(self.root, group)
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
            cat = self._parse_manifest(group, folder, mf, get_val)
            if not cat or not cat.items:
                continue
            # below the last page of its heading, which keeps its spelling; a new heading stands before the pages that have none
            same = [i for i, c in enumerate(self.categories) if c.group.lower() == cat.group.lower()]
            loose = [i for i, c in enumerate(self.categories) if c.group == LOOSE_HEADING]
            if same:
                cat.group = self.categories[same[-1]].group
            self.categories.insert(same[-1] + 1 if same else loose[0] if loose else len(self.categories), cat)

    def _parse_manifest(self, group: str, folder: str, mf_path: str, get_val) -> Optional[SettingCategory]:
        try:
            if os.lstat(mf_path).st_size > 65536:
                return None
            with open(mf_path, "rb") as f:
                text, _ = lib._decode_ini_bytes(f.read())
        except OSError:
            return None
        mod_name, display, tab, ini_name, ini_root, heading = folder, "", "", "", False, ""
        poll_ms = -1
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
                elif kl == "settingsheading":
                    heading = v if len(v) <= 40 and v.lower() != LOOSE_HEADING.lower() else ""
                elif kl == "inipollms" and v.isdigit():
                    poll_ms = int(v)
            elif block == 2 and cur is not None:
                cur[kl] = v
        self._manifest_titles[mod_name.lower()] = display or tab or mod_name
        if not rows:
            return None
        if not ini_name:
            ini_name = mod_name + ".ini"
        if any(c in ini_name for c in '\\/:*?"<>|') or ".." in ini_name:
            return None
        ini_path = self._resolve_manifest_ini(group, folder, ini_name, ini_root)
        ini_disp = self._rel(ini_path)
        title = display or tab or mod_name
        cat = SettingCategory(f"Manifest:{mod_name}", title, heading or LOOSE_HEADING, ini_path, ini_disp, False)
        known = mod_catalog.shipped_find(mod_name)  # an older manifest of ours does not say it yet
        poll = _poll_text(poll_ms if poll_ms >= 0 else known.ini_poll_ms if known else 0)
        for r in (part for row in rows for part in color_list.rows(row)):
            rtype = r.get("type", "").lower()
            label = r.get("label", "")
            sec = r.get("section", "")
            key = r.get("key", "")
            texty = rtype in ("text", "copy")
            default = r.get("default", "" if texty else "0")
            help_s = r.get("help", "")
            if not (rtype and label and sec and key):
                continue
            item = SettingItem(
                id=f"Manifest:{mod_name}:{sec}.{key}", source=mod_name, ini_path=ini_path, ini_display=ini_disp,
                section=sec, key=key, label=label, help=help_s, default=default,
                value=get_val(ini_path, sec, key, default), kind="toggle",
                live=bool(poll), apply_note=f"Applies live ({poll})" if poll else "Applies on next launch",
                needs_engine_signal=False,
            )
            item.sets_all = r.get("sets", "").lower() == "all"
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
            elif texty:
                item.kind = "text"  # copy rows too: a box is where text can be selected and copied
            else:
                continue
            if r.get("forcombo"):
                self._combo_rows.append((item, mod_name, r["forcombo"]))
            else:
                cat.items.append(item)
        return cat

    def _write_yaml_atomic(self, target_path: str, fallback_path: str, edits: List[Tuple[str, str]]) -> None:
        lib._ensure_inside_root(self.root, target_path, "The YAML path leaves the game folder.")
        src = target_path if os.path.isfile(target_path) else fallback_path
        if not src or not os.path.isfile(src) or lib._is_link(src):
            raise lib.ShrineError("Cannot locate YAML file to update.")
        with open(src, "rb") as fh:
            text, enc = lib._decode_ini_bytes(fh.read())
        nl = "\r\n" if "\r\n" in text else "\n"
        emap = {k.lower(): v for k, v in edits if k}
        lines = text.splitlines()
        stack: List[Tuple[int, str]] = []
        for i, raw in enumerate(lines):
            ind = len(raw) - len(raw.lstrip(" "))
            tr = raw[ind:].rstrip()
            if not tr or tr.startswith("#") or ":" not in tr:
                continue
            colon = tr.index(":")
            key = tr[:colon].strip()
            if not key:
                continue
            while stack and stack[-1][0] >= ind:
                stack.pop()
            raw_colon = ind + colon
            after = raw_colon + 1
            in_s = in_d = False
            cidx = -1
            for j in range(after, len(raw)):
                ch = raw[j]
                if ch == "'" and not in_d:
                    in_s = not in_s
                elif ch == '"' and not in_s:
                    in_d = not in_d
                elif ch == "#" and not in_s and not in_d and (j == after or raw[j - 1] in (" ", "\t")):
                    cidx = j
                    break
            vslice = (raw[after:cidx] if cidx >= 0 else raw[after:]).strip()
            if not vslice:
                stack.append((ind, key))
                continue
            pkey = ".".join([s[1] for s in stack] + [key]).lower()
            if pkey in emap:
                nv = emap[pkey]
                vstart = after
                while vstart < len(raw) and raw[vstart] in (" ", "\t"):
                    vstart += 1
                prefix = (raw[:after] + " ") if vstart == after else raw[:vstart]
                tail = ""
                if cidx >= 0:
                    vend = cidx
                    while vend > vstart and raw[vend - 1] in (" ", "\t"):
                        vend -= 1
                    pad = max(2, (cidx - vend) + (max(0, vend - vstart) - len(nv)))
                    tail = (" " * pad) + raw[cidx:]
                lines[i] = prefix + nv + tail
        out_text = nl.join(lines) + nl
        lib._write_bytes_atomic(self.root, target_path, lib._encode_ini_text(out_text, enc), "YAML path is a link.")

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
            turn_on = val.lower() in ("1", "true", "on", "yes", item.toggle_true.lower())
            val = item.toggle_true if turn_on else item.toggle_false
        elif item.kind == "text":
            val = val.replace("\r", "").replace("\n", "").strip()
        if item.third_party:
            ini_defaults.record_if_missing(self.root, item.ini_display, item.section, item.key, item.default)
        if item.is_yaml:
            self._write_yaml_atomic(item.ini_path, item.yaml_fallback_path, [(item.yaml_path_key, val)])
        else:
            more = color_list.together(item, val)
            write_ini_atomic(self.root, item.ini_path, [(item.section, item.key, val)] + [(o.section, o.key, v) for o, v in more])
            for other, v in more:
                other.value = v
        item.value = val
        running = is_game_running()
        wrote_trigger = False
        if running and item.needs_engine_signal:
            wrote_trigger = write_reload_trigger(self.root, item.ini_path, item.section, item.key)
        if running and item.live:
            msg = f"{item.label} = {item.display_value()} — saved and applied live."
        elif running:
            msg = f"{item.label} = {item.display_value()} — saved. Applies on next launch."
        else:
            msg = f"{item.label} = {item.display_value()} — saved to {item.ini_display}."
        return SaveOutcome(running, running and item.live, wrote_trigger, msg)

    def reset_item(self, item: SettingItem) -> SaveOutcome:
        if item.kind == "manual":
            raise lib.ShrineError("Cannot reset this setting.")
        res = self.set_value(item, item.default)
        res.message = f"{item.label} reset to default ({item.display_value()})."
        return res

    def reset_category(self, category: SettingCategory) -> SaveOutcome:
        is_yaml = any(it.is_yaml for it in category.items)
        if is_yaml:
            yedits = [(it.yaml_path_key, it.default) for it in category.items if it.kind != "manual" and it.is_yaml]
            if not yedits:
                return SaveOutcome(is_game_running(), False, False, f"{category.name} has no editable settings.")
            fb = next((it.yaml_fallback_path for it in category.items if it.yaml_fallback_path), category.ini_path)
            self._write_yaml_atomic(category.ini_path, fb, yedits)
        else:
            edits: Dict[str, List[Tuple[str, str, str]]] = {}  # a page can hold rows of several modules' inis
            for it in category.items:
                if it.kind != "manual":
                    edits.setdefault(it.ini_path, []).append((it.section, it.key, it.default))
            if not edits:
                return SaveOutcome(is_game_running(), False, False, f"{category.name} has no editable settings.")
            for path, its in edits.items():
                write_ini_atomic(self.root, path, its)
        any_live = False
        signal_inis: List[str] = []
        for it in category.items:
            if it.kind != "manual":
                it.value = it.default
                if it.live:
                    any_live = True
                if it.needs_engine_signal and it.ini_path not in signal_inis:
                    signal_inis.append(it.ini_path)
        running = is_game_running()
        wrote_trigger = False
        if running:
            for path in signal_inis:
                wrote_trigger = write_reload_trigger(self.root, path, category.name, "*") or wrote_trigger
        msg = (
            f"{category.name} reset to defaults (live settings applied; restart-only settings apply on next launch)."
            if (running and any_live)
            else f"{category.name} reset to defaults in {category.ini_display}."
        )
        return SaveOutcome(running, running and any_live, wrote_trigger, msg)
