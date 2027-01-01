"""Mod Forge (Linux) reports: same JSON body / endpoint / install id as the Windows Mod Forge and the in-game Report box,
plus the last-launch "what loaded" results and the zip bundle (whole game-folder picture). Mirrors launcher/forge-core/ReportSender.cs
and ForgeReport.cs; the shared spec is in the commit message of fix/forge-report-logs.

Reads files only; never touches the running game. Everything that leaves the PC goes through scrub().
"""

from __future__ import annotations

import getpass
import hashlib
import io
import json
import os
import platform
import errno
import http.client
import re
import socket
import ssl
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
import zipfile
from typing import Callable, Dict, Iterable, List, Optional

import forge_layout
import mod_catalog
import shrine_lib as lib
import report_index as rindex

FORGE_VERSION = "3.0.3"            # = ForgeAppVersion in launcher/forge-core/UpdateCheck.cs
VIA = "modforge-linux"
DEFAULT_BASE = "https://nioh3-mod-feedback.vercel.app"
TEXT_CAP = 1000
SNAPSHOT_CAP = 220 * 1024
BODY_CAP = 256 * 1024
CATEGORIES = ["Something else", "Bug", "Game crash or freeze", "A mod is not working",
              "Outfit / skin mod", "Performance / FPS", "Feature idea", "Mod Forge app"]

# "How to report": once at the start of Mod Forge, and behind the button in the report window. The same text as ReportTip in ViewReport.cs.
TIP_TITLE = "How to report"


def tip_text(where: str) -> str:
    return "\n\n".join((
        "Found a bug or a performance drop, or have an idea? Tell us. Anything helps.",
        "Report it right after it happens. The sooner, the better. After a crash, report it here before you start the game again.",
        "1. Go to " + where + " and pick Bug, Performance / FPS or Feature idea.",
        "2. Tick 'Attach logs and diagnostics' (needed to send). The logs show us what you were doing, so we can find the cause faster.",
        "3. Write what happened and what you were doing, then Send.",
        "Mods, settings, PC details, file list and logs are sent. Your user name, PC name and Steam id are removed."))


MAX_ZIP = 10 * 1024 * 1024
MAX_TREE_ROWS = 30000
HASH_BUDGET = 1536 * 1024 * 1024
HASH_MAX_FILE = 64 * 1024 * 1024
GAME_DATA_DIRS = {"archive", "package", "shader_dx12", "movie", "sound", mod_catalog.NAMES["shaderStore"].lower()}
CONFIG_EXT = {".ini", ".yaml", ".yml", ".json", ".toml", ".cfg", ".lua"}
MOD_TEXT_EXT = {".asi", ".dll", ".ini", ".yaml", ".yml", ".lua", ".json", ".toml", ".cfg", ".txt"}
BACKUP_RE = re.compile(r"(?i)^Backup/|(^|/)(Nioh3Reports|n3bak|nioh3-update-backups|Nioh3-old-asi-backup|shrine-(?:import|settings)-backup-[^/]*)/")
_CRASH_TEXT = re.compile("(?i)^" + re.escape(mod_catalog.MAIN.stem) + r"-crash-.*\.txt$")
SKIP_PREFIX = "skipped, pattern not found: "

# selftest overrides
USER_OVERRIDE: Optional[str] = None
PC_OVERRIDE: Optional[str] = None
HOME_OVERRIDE: Optional[str] = None


# ---- privacy -------------------------------------------------------------------------------------------------------------
def _user() -> str:
    if USER_OVERRIDE is not None:
        return USER_OVERRIDE
    try:
        return getpass.getuser() or ""
    except Exception:  # noqa: BLE001
        return os.environ.get("USER", "")


# The rules are the ones of the Reports DLL (mod/tools/reports/src/scrub_calc.h says them) and of ForgeScrub (Windows);
# mod/tools/reports/tests/scrub_cases.json runs through all of them: change that file first. After the mail addresses all rules are one
# pattern, so the first that fits at a place wins and nothing is looked at twice.
# Our own replacements stay as they are: with an account named "user", text scrubbed twice read "<<user>>".
PLACEHOLDERS = r"<user>|<pc>|<steamid>|<mail>|<game>|<redacted>|%USERPROFILE%|\$HOME(?![A-Za-z0-9_])"
_WORD_END = r"(?![A-Za-z0-9_])"
# a word starts here, also behind "\n" or "\u00e9" of JSON text
_WORD_START = (r"(?:(?<![A-Za-z0-9_])|(?<=(?<!\\)\\[nrtbf])|(?<=(?<!\\)\\\\\\[nrtbf])|(?<=(?<!\\)\\u[0-9A-Fa-f]{4}))")
_LOCAL = r"A-Za-z0-9._%+\-'\u0080-\U0010ffff"
_MAIL = (r"(?<![" + _LOCAL + r"])(?P<k1>(?:(?<=(?<!\\)\\)(?:u[0-9A-Fa-f]{4}|[nrtbf]))?)(?P<mail>[" + _LOCAL
         + r"]+@(?![.\-])(?:[A-Za-z0-9\-\u0080-\U0010ffff]*\.)+[A-Za-z\u0080-\U0010ffff]{2,})")
_ROOT = r"(?<![A-Za-z0-9_.\-)\\/\u0080-\U0010ffff])"  # before a /media/ that is the one of the system
_FOLDERS = (r"(?P<k2>(?:(?<![\\/])[\\/]+(?:users|home)|(?:(?<![\\/])[\\/]+|" + _WORD_START + r")run[\\/]+media|" + _ROOT
            + r"[\\/]+media)[\\/]+)(?P<name>(?:\\u[0-9A-Fa-f]{4}|[^\\/\"<>|:*\r\n\t])+)")
_STEAM = r"(?P<k3>(?<![\\/])[\\/]+userdata[\\/]+)(?P<sid1>[0-9]{5,})|(?<![0-9])(?P<sid2>7656119[0-9]{10})(?![0-9])"
GAME = ""  # the game folder of the report that is being made
_scrub_cache: tuple = (None, None)


def _scrub_value(value: str) -> str:
    """Any slashes, any number of them (JSON text); a letter outside ASCII also fits what a log makes of it."""
    lossy = sum(c.isascii() and c.isalnum() for c in value) >= 3
    out = []
    for part in re.findall(r"[\\/]+|[^\x00-\x7f]+|[^\\/\x80-\U0010ffff]+", value):
        if part[0] in "\\/":
            out.append(r"[\\/]+")
        elif part.isascii():
            out.append(re.escape(part))
        else:
            out.append(r"(?:%s|(?:[?\ufffd]|\\u[0-9A-Fa-f]{4}){1,%d})" % (part, len(part) * 4) if lossy else part)
    return "".join(out)


def _scrub_pattern(game: str, profiles: tuple, users: tuple, pc: str) -> "re.Pattern":
    paths: Dict[str, str] = {}
    names: Dict[str, str] = {}

    def add(to: Dict[str, str], value: str, kind: str) -> None:
        value = (value or "").rstrip("\\/")
        if len(value.encode("utf-8", "replace")) >= 3:
            to.setdefault(value, kind)

    def path(value: str, kind: str) -> None:
        value = (value or "").rstrip("\\/")
        owned = False
        for m in re.finditer(_FOLDERS, value, re.IGNORECASE):  # its owner may have another name than the account
            owned = True
            if m["name"].lower() != "public":
                add(names, m["name"], "user")
        if (kind == "home" and owned) or len(value) < 4 or not re.search(r"[\\/]", value):
            return
        add(paths, value, kind)
        if re.match(r"[zZ]:[\\/]", value):  # Proton's drive for "/"
            add(paths, value[2:], kind)

    path(game, "game")
    for p in profiles:
        path(p, "home")
    for u in users:
        add(names, u, "user")
    add(names, pc, "pc")
    parts = ["(?P<own>" + PLACEHOLDERS + ")"]
    for value, kind in sorted(paths.items(), key=lambda x: -len(x[0])):
        parts.append((r"(?<![A-Za-z0-9_\\/])" if value[0] in "\\/" else "") + "(?P<%s%d>%s)%s" % (kind, len(parts), _scrub_value(value), _WORD_END))
    parts.append(_FOLDERS)
    for value, kind in sorted(names.items(), key=lambda x: -len(x[0])):
        parts.append(_WORD_START + "(?P<%s%d>%s)%s" % (kind, len(parts), _scrub_value(value), _WORD_END))
    parts.append(_STEAM)
    first = "".join(sorted({re.escape(v[0]) for v in [*paths, *names]}))  # most places of a text need no look at all these
    return re.compile(r"(?=[<%$\\/r7?\ufffd" + first + "])(?:" + "|".join(parts) + ")", re.IGNORECASE)


def _scrub_put(m: "re.Match") -> str:
    kind = re.sub(r"\d+$", "", m.lastgroup)
    if kind == "own":
        return m[0]
    keep = m["k2"] or m["k3"] or ""
    return keep + {"game": "<game>", "sid": "<steamid>", "pc": "<pc>"}.get(kind, "<user>")


def scrub_as(text: str, game: str, profiles: Iterable[str], users: Iterable[str], pc: str) -> str:
    global _scrub_cache
    key = (game, tuple(profiles), tuple(users), pc)
    known, pattern = _scrub_cache
    if known != key:
        pattern = _scrub_pattern(*key)
        _scrub_cache = (key, pattern)
    if "@" in text:
        text = re.sub(_MAIL, r"\g<k1><mail>", text, flags=re.IGNORECASE)
    return pattern.sub(_scrub_put, text)


def scrub(text: str) -> str:
    """Names, the game folder, users / home / run/media folders, mail addresses and Steam ids out of any text."""
    if not text:
        return text or ""
    text = secrets_out(text)
    homes = (HOME_OVERRIDE,) if HOME_OVERRIDE is not None else (os.path.expanduser("~"), os.environ.get("USERPROFILE", ""))
    return scrub_as(text, GAME, homes, (_user(),), PC_OVERRIDE if PC_OVERRIDE is not None else socket.gethostname())


def drop_secrets(text: str) -> str:
    text = re.sub(r"(?im)^[ \t]*\"?(InstallId|ReportBypass|CrashBypass)\"?[ \t]*[=:].*$", r"\1 = (removed)", text or "")
    text = _SECRET_JSON.sub(r'\1"(removed)"', text)
    return _SECRET_LINE.sub(lambda m: m[1] + " = (removed)" + ("\r" if m[0].endswith("\r") else ""), text)


# Reports are public. Settings of any mod whose name says that they are a key, a password or somebody's name; a plain switch stays.
# The same patterns are in ForgeReport.cs; mod/tools/reports/tests/secret_cases.json runs through both.
_SECRET_KEY = r'''[A-Za-z0-9_.\-]*?(?:token|secret|passw(?:or)?d|passphrase|api[_\-]?key|(?:access|auth|private|license)[_\-]?key|webhook|cookie|credential|session[_\-]?(?:id|key)|user[_\-]?name|account[_\-]?(?:name|id)|nick[_\-]?name|(?:player|persona|character|char)[_\-]?name|steam[_\-]?id|e[_\-]?mail)[A-Za-z0-9_.\-]*'''
_SECRET_JSON = re.compile(r'''("KEY"\s*:\s*)(?!(?:[01]|true|false|on|off|yes|no|null)?\s*(?:[,}\]\r\n]|$)|"\(removed\)")(?:"(?:[^"\\\r\n]|\\.)*"|[^,}\]\s]+)'''.replace("KEY", _SECRET_KEY), re.IGNORECASE)
_SECRET_LINE = re.compile(r'''^[ \t;#\-]*(?:local[ \t]+)?"?(KEY)"?[ \t]*[=:](?![ \t]*(?:(?:[01]|true|false|on|off|yes|no|null)?[ \t]*(?:[;#,].*)?\r?$|"\(removed\)")).*$'''.replace("KEY", _SECRET_KEY), re.IGNORECASE | re.MULTILINE)
# The same in any text, a log line too: only what looks like nothing else.
_SECRET_SHAPE = re.compile(r'''(?:https?://)?(?:[a-z0-9.\-]*discord(?:app)?\.com/api/webhooks|hooks\.slack\.com)/[^\s'<>`,;]+|\b(?:gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|xox[abprs]-[A-Za-z0-9\-]{10,}|AKIA[0-9A-Z]{16}|eyJ[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{5,})''', re.IGNORECASE)
_SECRET_AFTER = re.compile(r'''(?:(\bbearer[ \t]+)[A-Za-z0-9._~+/=\-]{16,}|([a-z]://)[^/\s:@'<>]+:[^/\s@'<>]+(?=@)|([?&](?:key|token|api_?key|access_token|auth|sig|signature|password)=)[^&\s'<>]+|(\b(?:password|passwd|api_?key|access_token|auth_token|client_secret)[ \t]*[=:][ \t]*)(?!\(removed\)|<)[^\s,;]+)''', re.IGNORECASE)


def secrets_out(text: str) -> str:
    return _SECRET_AFTER.sub(lambda m: (m[1] or m[2] or m[3] or m[4]) + "<secret>", _SECRET_SHAPE.sub("<secret>", text))


# ---- small file helpers --------------------------------------------------------------------------------------------------
def read_from(path: str, offset: int, max_bytes: int) -> Optional[str]:
    try:
        if not os.path.isfile(path) or os.path.islink(path):
            return None
        size = os.path.getsize(path)
        if offset > size:
            offset = 0
        if size - offset > max_bytes:
            offset = size - max_bytes
        with open(path, "rb") as fh:
            fh.seek(offset)
            return fh.read(size - offset).decode("utf-8", "replace")
    except OSError:
        return None


def read_tail(path: str, max_bytes: int) -> str:
    try:
        return read_from(path, max(0, os.path.getsize(path) - max_bytes), max_bytes) or ""
    except OSError:
        return ""


def head_tail(path: str, head: int, tail: int) -> str:
    size = os.path.getsize(path)
    if size <= head + tail:
        return read_from(path, 0, head + tail) or ""
    h = _read_head(path, head)
    return h + "\n...(" + str(size - head - tail) + " bytes cut)...\n" + (read_from(path, size - tail, tail) or "")


def _read_head(path: str, n: int) -> str:
    with open(path, "rb") as fh:
        return fh.read(n).decode("utf-8", "replace")


def rel_to(root: str, p: str) -> str:
    try:
        return forge_layout.rel(root, p) or p
    except ValueError:
        return os.path.basename(p)


def _mtime(p: str) -> float:
    try:
        return os.path.getmtime(p)
    except OSError:
        return 0.0


def _ci(root: str, *parts: str) -> str:
    return lib._ci_join(root, *parts)  # noqa: SLF001 (shared helper)


# ---- activity log --------------------------------------------------------------------------------------------------------
def log(root: Optional[str], action: str, detail: str) -> None:
    if root:
        lib.log_activity(root, action, detail)


def read_matching(root: str, pattern: str, max_lines: int) -> List[str]:
    out: List[str] = []
    rx = re.compile(pattern)
    for name in (lib.ACTIVITY_LOG + ".old", lib.ACTIVITY_LOG):
        p = forge_layout.at(root or "", name)
        t = read_from(p, 0, 2 * 1024 * 1024)
        if t:
            out.extend(l for l in t.splitlines() if l and rx.search(l))
    return out[-max_lines:]


# ---- game facts ----------------------------------------------------------------------------------------------------------
def game_build(root: str) -> str:
    exe = _ci(root, lib.GAME_EXE)
    if not os.path.isfile(exe):
        return "Nioh3.exe not found"
    ts = lib.read_pe_timestamp(exe)
    known = lib.game_build_label(ts)
    return ("PE stamp 0x%08X" % ts if ts else "PE stamp ?") + " (" + known + "), file date " + time.strftime("%Y-%m-%d", time.gmtime(_mtime(exe)))


def folder_layout(root: str) -> str:
    if not root or not os.path.isdir(root):
        return "no game folder chosen"
    parts = []
    l2 = os.path.isdir(_ci(root, *mod_catalog.MAIN.dir.split("/")))
    parts.append(f"layout 2 ({mod_catalog.MAIN.dir})" if l2 else ("layout 1 (root .asi)" if os.path.isfile(_ci(root, mod_catalog.MAIN.stem + ".asi")) else "no " + mod_catalog.MAIN.shown))
    lay = forge_layout.of(root)
    parts.append("tidy (all in " + forge_layout.FOLDER + "/" + (", own Mods folder" if lay.moved_mods else "")
                 + (", ModsFolder NOT FOUND" if lay.missing_mods else "") + ")" if lay.tidy else "classic (game folder)")
    loaders = [n for n in ("dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll", "Nioh3Engine.asi") if os.path.isfile(_ci(root, n))]
    parts.append("loader files: " + (", ".join(loaders) if loaders else "none"))
    for d in ("plugins", "Mods", "Performance", "Feature", "scripts", "update", "shrine-skins"):
        p = _ci(root, d)
        if os.path.isdir(p) and not os.path.islink(p):
            try:
                parts.append(d + "/ " + str(len(os.listdir(p))) + " entries")
            except OSError:
                pass
    try:
        parts.append(str(sum(1 for n in os.listdir(root) if n.lower().endswith(".asi"))) + " root .asi")
    except OSError:
        pass
    return "; ".join(parts)


def os_line() -> str:
    distro = ""
    try:
        with open("/etc/os-release", encoding="utf-8") as fh:
            for l in fh:
                if l.startswith("PRETTY_NAME="):
                    distro = l.split("=", 1)[1].strip().strip('"')
    except OSError:
        pass
    proton = os.environ.get("STEAM_COMPAT_TOOL_PATHS") or os.environ.get("PROTON_VERSION") or ""
    return (distro or platform.system()) + ", kernel " + platform.release() + ", Python " + platform.python_version() + \
        (", Proton " + os.path.basename(proton.split(":")[0]) if proton else "")


def mod_version(root: str, m) -> str:
    try:
        p = _ci(root, *m.name.split("/"))
        if os.path.isdir(p):
            man = os.path.join(p, "manifest.ini")
            if os.path.isfile(man):
                with open(man, encoding="utf-8", errors="replace") as fh:
                    for l in fh:
                        mm = re.match(r"(?i)^\s*version\s*=\s*(.+)$", l)
                        if mm:
                            return "v" + mm.group(1).strip()
            dlls = [f for f in os.listdir(p) if f.lower().endswith(".dll")]
            if not dlls:
                return ""
            p = os.path.join(p, dlls[0])
        if not os.path.isfile(p) and os.path.isfile(p + ".shrine-off"):
            p += ".shrine-off"
        ts = lib.read_pe_timestamp(p)
        return "built " + time.strftime("%Y-%m-%d", time.gmtime(ts)) if ts else ""
    except Exception:  # noqa: BLE001
        return ""


# ---- last launch ---------------------------------------------------------------------------------------------------------
STATE_FILE = "last-launch.json"
SETTLE = 20
LOADER_TIMEOUT = 240
CRASH_WATCH = 600


def state_dir(settings: Optional[str]) -> str:
    return os.path.dirname(settings or lib.settings_path())


def state_path(settings: Optional[str]) -> str:
    return os.path.join(state_dir(settings), STATE_FILE)


def load_state(settings: Optional[str]) -> Optional[dict]:
    try:
        with open(state_path(settings), encoding="utf-8") as fh:
            d = json.load(fh)
        return d if isinstance(d, dict) else None
    except (OSError, ValueError):
        return None


def save_state(settings: Optional[str], st: dict) -> None:
    try:
        p = state_path(settings)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        tmp = p + ".tmp"
        with open(tmp, "w", encoding="utf-8") as fh:
            json.dump(st, fh, indent=1)
        os.replace(tmp, p)
    except OSError:
        pass


def _iso(t: float) -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t))


def _parse_iso(s: str) -> float:
    try:
        import calendar
        return float(calendar.timegm(time.strptime(s, "%Y-%m-%dT%H:%M:%SZ")))
    except (ValueError, TypeError):
        return 0.0


def begin_launch(settings: Optional[str], root: str, method: str, vanilla: bool, enabled: List[str], now: Optional[float] = None) -> dict:
    now = time.time() if now is None else now
    log_size = 0
    try:
        log_size = os.path.getsize(_ci(root, "Nioh3Engine.log"))
    except OSError:
        pass
    st = {"v": 1, "platform": "linux", "started_utc": _iso(now), "started_local": time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(now)),
          "method": method, "vanilla": bool(vanilla), "enabled": list(enabled), "engine_log_size": log_size,
          "status": "vanilla" if vanilla else "waiting", "summary": "", "details": [], "loaded": -1, "total": -1, "failed": [],
          "skipped_features": [], "mod_logs": [], "crashes": [], "result_logged": False, "crashes_logged": []}
    st["summary"] = "Last launch (" + method + ", " + time.strftime("%H:%M", time.localtime(now)) + "): waiting for the mod loader..."
    save_state(settings, st)
    log(root, "LAUNCH", method + (" vanilla" if vanilla else "") + "; enabled " + str(len(enabled)) + ": " + ", ".join(enabled))
    return st


def feature_id(feature: str) -> str:
    f = (feature or "").split(" (", 1)[0].strip()
    words = f.split()
    if len(words) >= 2 and re.match(mod_catalog.NAMES["logOwner"], words[0]):
        f = " ".join(words[1:])
    return f[:40]


def _sub_dirs(root: str):
    yield from forge_layout.roots(root)
    for d in ("Performance", "Mods", "Feature"):
        p = _ci(root, d)
        if os.path.isdir(p) and not os.path.islink(p):
            yield p
            try:
                for s in sorted(os.listdir(p)):
                    sp = os.path.join(p, s)
                    if os.path.isdir(sp) and not os.path.islink(sp):
                        yield sp
            except OSError:
                pass
    for d in ("scripts", "plugins", "update"):
        p = _ci(root, d)
        if os.path.isdir(p) and not os.path.islink(p):
            yield p


def _files_in(dirs, pred):
    for d in dirs:
        try:
            names = sorted(os.listdir(d))
        except OSError:
            continue
        for n in names:
            p = os.path.join(d, n)
            if pred(n) and os.path.isfile(p) and not os.path.islink(p):
                yield p


def crash_files(root: str) -> List[str]:
    out = []
    for d in forge_layout.roots(root):
        out.extend(_files_in([d], lambda n: (_CRASH_TEXT.match(n) and not n.lower().endswith("-latest.txt"))
                             or n.lower().endswith(".dmp")))
    out.extend(_files_in([_ci(root, "Nioh3CrashReports")], lambda n: n.lower().endswith((".txt", ".dmp"))))
    seen, res = set(), []
    for p in out:
        if p not in seen:
            seen.add(p)
            res.append(p)
    return res


def evaluate(root: str, st: dict, now: Optional[float] = None) -> bool:
    """Re-read the loader log, mod logs, *.skipped.txt and crash folders. Returns True when the summary changed."""
    now = time.time() if now is None else now
    if not st or not root or not os.path.isdir(root):
        return False
    start = _parse_iso(st.get("started_utc", ""))
    if not start:
        return False
    since = start - 5
    before = (st.get("summary"), st.get("status"), len(st.get("crashes", [])))
    details = ["Launched " + st.get("started_local", "") + " (local) via " + st.get("method", "") + (", vanilla mode" if st.get("vanilla") else "")
               + "; " + str(len(st.get("enabled", []))) + " mods enabled"]
    done_line = loader_seen = False
    loaded = total = off_count = 0
    failed: List[str] = []
    unmet: List[str] = []
    mod_lines: List[str] = []
    done_text = plugins_text = None
    if not st.get("vanilla"):
        text = read_from(_ci(root, "Nioh3Engine.log"), int(st.get("engine_log_size", 0) or 0), 1024 * 1024) or ""
        lines = text.replace("\r", "").split("\n")
        start_idx = 0
        for i, l in enumerate(lines):
            if "Loader: Nioh3Engine loader, Core API" in l:
                start_idx, loader_seen = i, True
        for l in lines[start_idx:]:
            if "Nioh3Engine Loader ERROR:" in l:
                loader_seen = True
                failed.append("loader: " + l.split("ERROR:", 1)[1].strip())
                mod_lines.append("  FAILED  " + l.strip())
                continue
            k = l.find("] Loader: ")
            if k < 0:
                continue
            loader_seen = True
            msg = l[k + 10:].strip()
            m = re.match(r"^done: (\d+) of (\d+) modules loaded", msg)
            if m:
                done_line, done_text, loaded, total = True, msg, int(m.group(1)), int(m.group(2))
                continue
            if re.match(r"^plugins: (\d+) of (\d+) loaded", msg):
                plugins_text = msg
                continue
            m = re.match(r"^(\S+) needs (\S+), which (.+?): ", msg)
            if m:  # report #304: loaded without a mod it Requires= (it does nothing this launch)
                u = m.group(1) + " needs " + m.group(2)
                if u not in unmet:
                    unmet.append(u)
                mod_lines.append("  NEEDS   " + m.group(1) + " - needs " + m.group(2) + ", which " + m.group(3) + " (it did nothing)")
                continue
            m = re.match(r"^(.+?) (load failed, error .+|load faulted .+|Nioh3Mod_Init faulted.*)$", msg) or \
                re.match(r"^(.+?): (nioh3_plugin_initialize (?:false|faulted).*)$", msg)
            if m:
                failed.append(m.group(1) + ": " + m.group(2))
                mod_lines.append("  FAILED  " + m.group(1) + " - " + m.group(2))
                continue
            m = re.match(r"^(\S+) (missing \(.*\), skipped|skipped.*)$", msg)
            if m and not msg.startswith("manifest "):
                failed.append(m.group(1) + ": " + m.group(2))
                mod_lines.append("  SKIPPED " + m.group(1) + " - " + m.group(2))
                continue
            if msg.startswith("manifest ") and "skipped" in msg:
                failed.append(msg)
                mod_lines.append("  SKIPPED " + msg)
                continue
            m = re.match(r"^(\S+) off \((.+)\)$", msg)
            if m:
                off_count += 1
                mod_lines.append("  OFF     " + m.group(1) + " (" + m.group(2) + ")")
                continue
            m = re.match(r"^(.+?) (loaded(?: from manifest)?(?: \+ (?:plugin )?init)?(?: \(.*\))?)$", msg)
            if m:
                mod_lines.append("  OK      " + m.group(1) + " (" + m.group(2) + ")")
            elif "[ERR]" in l or "[WRN]" in l or "][err][" in l or "][warn][" in l:
                mod_lines.append("  NOTE    " + msg)

    skipped: List[str] = []
    skip_detail: List[str] = []
    for f in _files_in(_sub_dirs(root), lambda n: n.lower().endswith(".skipped.txt")):
        if _mtime(f) < since:
            continue
        for raw in (read_from(f, 0, 64 * 1024) or "").splitlines():
            p = raw.find(SKIP_PREFIX)
            if p < 0:
                continue
            feat = raw[p + len(SKIP_PREFIX):].strip()
            fid = feature_id(feat)
            if fid not in skipped:
                skipped.append(fid)
            skip_detail.append("  " + rel_to(root, f) + ": " + feat)
    mod_logs: List[str] = []
    for f in _files_in(_sub_dirs(root), lambda n: n.lower().startswith("nioh3") and n.lower().endswith(".log") and n.lower() != "nioh3engine.log"):
        if _mtime(f) < since:
            continue
        ls = read_tail(f, 512 * 1024).replace("\r", "").split("\n")
        head = -1
        for i in range(len(ls) - 1, -1, -1):
            if re.search(r"Nioh3\w*\s+v?\d+\.\d+(\.\d+)?\b", ls[i]) or "(built " in ls[i]:
                head = i
                break
        sk = 0
        for l in ls[max(0, head):]:
            tm = re.match(r"^\[[\d:.]+\]\s+(?:\[[^\]\[\s]{1,24}\]){0,3}\s*([A-Z][A-Z0-9_]{1,15}):.*\bnot installed\b", l)
            if tm:
                sk += 1
                if tm.group(1) not in skipped:
                    skipped.append(tm.group(1))
                    skip_detail.append("  " + rel_to(root, f) + ": " + l.strip())
            elif SKIP_PREFIX in l:
                sk += 1
        head_text = re.sub(r"^\[[\d:.]+\]\s*(?:\[[^\]\[\s]{1,24}\]){0,3}\s*", "", ls[head]) if head >= 0 else (ls[0] if ls else "")
        if len(head_text) > 160:
            head_text = head_text[:160] + "..."
        mod_logs.append(rel_to(root, f) + ": " + head_text + (" (" + str(sk) + " not installed/skipped)" if sk else ""))
    crashes = []
    for f in crash_files(root):
        if _mtime(f) >= since:
            crashes.append(rel_to(root, f) + (" (dump, " + str(os.path.getsize(f) // 1024) + " KB)" if f.lower().endswith(".dmp") else ""))

    age = now - start
    if st.get("vanilla"):
        status = "vanilla"
    elif done_line:
        status = "done" if age >= SETTLE else "waiting"
    elif age >= LOADER_TIMEOUT:
        status = "incomplete" if loader_seen else "no-loader-log"
    else:
        status = "waiting"
    st.update({"loaded": loaded if done_line else -1, "total": total if done_line else -1, "failed": failed, "unmet": unmet, "skipped_features": skipped,
               "mod_logs": mod_logs, "crashes": crashes, "status": status})
    st["summary"] = summarize(st)
    if st.get("vanilla"):
        details.append("Vanilla launch: the mod loader is set aside, so no module results are expected.")
    elif done_text:
        details.append("Loader: " + done_text + ("; " + plugins_text if plugins_text else "") + ("; " + str(off_count) + " switched off in settings" if off_count else ""))
    elif loader_seen:
        details.append("Loader: started but has not written its 'done' line" + (" (the game may have closed or hung during start-up)" if status == "incomplete" else " yet"))
    else:
        details.append("Loader: Nioh3Engine.log got no new lines after the launch - the mod loader did not run (missing dinput8.dll / Nioh3Engine.asi, "
                       "WINEDLLOVERRIDES without dinput8=n,b, or the game did not start)" if status == "no-loader-log" else "Loader: no new lines in Nioh3Engine.log yet")
    details.extend(mod_lines)
    details.append("Features skipped: none" if not skipped else "Features skipped (" + str(len(skipped)) + "):")
    details.extend(skip_detail[:80])
    details.append("Mod logs written since the launch: none" if not mod_logs else "Mod logs written since the launch:")
    details.extend("  " + m for m in mod_logs)
    details.append("Crash files since the launch: none" if not crashes else "Crash files since the launch (" + str(len(crashes)) + "):")
    details.extend("  " + c for c in crashes)
    st["details"] = details
    return before != (st["summary"], st["status"], len(crashes))


def summarize(st: dict) -> str:
    start = _parse_iso(st.get("started_utc", ""))
    when = time.strftime("%H:%M", time.localtime(start)) if start else ""
    n = len(st.get("crashes", []))
    crashes = str(n) + (" crash" if n == 1 else " crashes")
    method = st.get("method", "")
    if st.get("vanilla"):
        return "Last launch (vanilla, " + when + ") · " + crashes
    if st.get("status") == "no-loader-log":
        return "Last launch (" + method + ", " + when + "): the mod loader did not write its log - mods did not load · " + crashes
    if st.get("loaded", -1) < 0:
        if st.get("status") == "incomplete":
            return "Last launch (" + method + ", " + when + "): the mod loader started but never finished (" + str(len(st.get("failed", []))) + " failed) · " + crashes
        return "Last launch (" + method + ", " + when + "): waiting for the mod loader..." + (" · " + crashes if n else "")
    out = "Last launch: " + str(st["loaded"]) + "/" + str(st["total"]) + " loaded"
    failed = st.get("failed", [])
    if failed:
        names: List[str] = []
        for f in failed:
            nm = f.split(": ", 1)[0]
            if nm not in names:
                names.append(nm)
        out += " (" + str(len(failed)) + " failed: " + ", ".join(names[:3]) + (", ..." if len(names) > 3 else "") + ")"
    um = st.get("unmet", [])
    if um:
        out += " · " + ", ".join(um[:3]) + (", ..." if len(um) > 3 else "") + " (off)"
    sk = st.get("skipped_features", [])
    out += " · " + str(len(sk)) + (" feature" if len(sk) == 1 else " features") + " skipped"
    if sk:
        out += " (" + ", ".join(sk[:4]) + (", ..." if len(sk) > 4 else "") + ")"
    return out + " · " + crashes


def is_final(st: Optional[dict]) -> bool:
    return bool(st) and st.get("status") != "waiting"


def tick(settings: Optional[str], root: str, st: dict, now: Optional[float] = None) -> bool:
    """Evaluate + save; LAUNCH_RESULT once and LAUNCH_CRASH per new crash file. Returns False when nothing is left to watch."""
    now = time.time() if now is None else now
    if not st:
        return False
    changed = evaluate(root, st, now)
    if is_final(st) and not st.get("result_logged"):
        st["result_logged"] = True
        changed = True
        log(root, "LAUNCH_RESULT", st["summary"] + ("; failed: " + "; ".join(st["failed"][:8]) if st.get("failed") else ""))
    for c in st.get("crashes", []):
        if c not in st.setdefault("crashes_logged", []):
            st["crashes_logged"].append(c)
            changed = True
            log(root, "LAUNCH_CRASH", c)
    if changed:
        save_state(settings, st)
    return not is_final(st) or now - _parse_iso(st.get("started_utc", "")) < CRASH_WATCH


# ---- report text ---------------------------------------------------------------------------------------------------------
def engine_fix_ini(root: str) -> Optional[str]:
    if not root:
        return None
    for p in (_ci(root, *mod_catalog.MAIN.dir.split("/"), mod_catalog.MAIN.stem + ".ini"), _ci(root, mod_catalog.MAIN.stem + ".ini")):
        if os.path.isfile(p) and not os.path.islink(p):
            return p
    return None


def reports_ini(root: str) -> Optional[str]:
    """The ini of the game's Reports tool (Share data, site address, install id), or None: then the defaults, and nothing is stored."""
    p = _ci(root, *mod_catalog.REPORTS.dir.split("/"), mod_catalog.REPORTS.stem + ".ini") if root else ""
    return p if os.path.isfile(p) and not os.path.islink(p) else None


def _ini_section(path: str, section: str) -> Dict[str, str]:
    out: Dict[str, str] = {}
    cur = None
    try:
        with open(path, encoding="utf-8-sig", errors="replace") as fh:
            for l in fh:
                t = l.strip()
                if t.startswith("[") and t.endswith("]"):
                    cur = t[1:-1].strip().lower()
                elif cur == section.lower() and "=" in t and not t.startswith((";", "#")):
                    k, v = t.split("=", 1)
                    out[k.strip().lower()] = v.strip()
    except OSError:
        pass
    return out


def read_config(root: str) -> dict:
    ini = reports_ini(root)
    cfg = {"ini": ini, "url": "", "bypass": "", "install_id": None}
    base = DEFAULT_BASE
    if ini:
        rep = _ini_section(ini, "Report")
        if rep.get("url"):
            base = rep["url"]
        cfg["url"] = rep.get("reporturl", "")
        cfg["bypass"] = rep.get("reportbypass") or rep.get("crashbypass") or ""
        iid = rep.get("installid", "").lower()
        if re.match(r"^[0-9a-f]{32}$", iid):
            cfg["install_id"] = iid
    if any(ord(c) < 32 or c == ":" for c in cfg["bypass"]):
        cfg["bypass"] = ""
    if not cfg["url"]:
        cfg["url"] = base.rstrip("/") + "/api/report"
    return cfg


def ensure_install_id(cfg: dict) -> str:
    if cfg.get("install_id"):
        return cfg["install_id"]
    iid = uuid.uuid4().hex
    cfg["install_id"] = iid
    ini = cfg.get("ini")
    if ini:
        try:
            with open(ini, encoding="utf-8-sig", errors="replace") as fh:
                text = fh.read()
            if re.search(r"(?im)^\s*\[Report\]\s*$", text):
                text = re.sub(r"(?im)^(\s*\[Report\]\s*)$", lambda m: m.group(1) + "\nInstallId=" + iid, text, count=1)
            else:
                text = text.rstrip("\n") + "\n\n[Report]\nInstallId=" + iid + "\n"
            tmp = ini + ".tmp"
            with open(tmp, "w", encoding="utf-8", newline="") as fh:
                fh.write(text)
            os.replace(tmp, ini)
        except OSError:
            pass
    return iid


def own_inis_active(root: str) -> List[str]:
    """The settings in force of every module of ours (never another author's), without comments and secrets.
    = DiagnosticsBundle.OwnInisActive (Windows)."""
    def is_ini(n: str) -> bool:
        return n.lower().startswith("nioh3") and n.lower().endswith(".ini")
    dirs = [_ci(root, *m.dir.split("/")) for m in sorted(mod_catalog.SHIPPED, key=lambda m: m.name != mod_catalog.MAIN.name)]
    files = list(_files_in([d for d in dirs if not os.path.islink(d)], is_ini))
    files += _files_in(forge_layout.roots(root), lambda n: is_ini(n) and mod_catalog.dir_of_stem(n[:-4]) is not None)
    out: List[str] = []
    size = 0
    for p in files:
        try:
            with open(p, encoding="utf-8-sig", errors="replace") as fh:
                active = [t for t in (l.strip() for l in fh) if t and not t.startswith((";", "#"))]
        except OSError:
            continue
        text = drop_secrets("\n".join(active))
        if size + len(text) > 40000:
            text = "(left out: too long; it is in the logs bundle)"
        size += len(text)
        out += ["", "-- mod settings (" + rel_to(root, p) + ", active keys) --", text]
    return out


def compose_text(category: str, text: str, contact: str) -> str:
    t = (text or "").replace("\r\n", "\n").strip()
    s = ("[" + category.strip() + "] " if category and category != CATEGORIES[0] else "") + t
    if contact and contact.strip():
        s += "\nContact: " + contact.strip()
    return s[:TEXT_CAP]


def build_snapshot(root: Optional[str], library=None, category: str = "", origin: str = "Report a problem window",
                   preview: Optional[str] = None, settings: Optional[str] = None) -> str:
    global GAME
    GAME = root or ""
    out: List[str] = []
    a = out.append
    a("Nioh 3 Mod Forge report")
    a("Mod Forge: " + FORGE_VERSION + "   category: " + (category or CATEGORIES[0]))
    a("Source: Mod Forge Linux - " + origin)
    a("OS: " + os_line())
    a("Local time: " + time.strftime("%Y-%m-%d %H:%M:%S") + " (UTC " + time.strftime("%H:%M", time.gmtime()) + ")")
    mods = []
    have_root = bool(root) and os.path.isdir(root)
    if not have_root:
        a("Game folder: not chosen yet")
    else:
        a("Game folder: " + root)
        a("Game build: Nioh3.exe " + game_build(root))
        a("Folder layout: " + folder_layout(root))
    if preview:
        a("")
        a("-- included (what the player saw before sending) --")
        a(preview)
    a("")
    a("-- last launch --")
    st = load_state(settings)
    if not st:
        a("(no launch from Mod Forge recorded yet)")
    else:
        if have_root:
            evaluate(root, st)
        a(st.get("summary", ""))
        out.extend(st.get("details", []))
    if library is not None and have_root:
        a("")
        a("-- installed mods --")
        try:
            mods = library.read()
            for m in mods:
                v = "" if (m.is_skin or m.is_feature) else mod_version(root, m)
                a("  [" + ("ON " if m.enabled else "OFF") + "] " + m.name + ("  " + v if v else "") + (" (CONFLICT: " + m.clash_text + ")" if m.conflict else ""))
        except Exception as e:  # noqa: BLE001
            a("(mod list failed: " + str(e) + ")")
        a("-- clash / loader state --")
        try:
            comp = lib.inspect_mod_compat(root, mods)
            a("  ASI loaders: " + (", ".join(comp.all_ual_loaders) or "none") + ("; primary " + comp.primary_loader if comp.primary_loader else "")
              + ("; DUPLICATES " + ", ".join(comp.duplicate_loaders) if comp.duplicate_loaders else ""))
            cl = lib.scan_loader_clashes(root)
            a("  clashes: " + ("none" if not cl else ""))
            for c in cl:
                a("    " + " <-> ".join(str(x) for x in c[:2]) + ": " + str(c[2] if len(c) > 2 else ""))
            for o in comp.enabled_outdated:
                a("  outdated: " + o.mod_name + " - " + getattr(o, "short_reason", ""))
            for o in comp.enabled_pre_patch:
                a("  built before the game patch: " + o.mod_name + " - " + getattr(o, "short_reason", ""))
        except Exception as e:  # noqa: BLE001
            a("(clash check failed: " + str(e) + ")")
    if have_root:
        a("")
        a("-- last import attempts (UTC) --")
        imp = read_matching(root, r"\[(DROP|IMPORT_[A-Z]+|MOD_IMPORT|SKIN_IMPORT|OVERLAY_IMPORT)\]", 40)
        out.extend(imp or ["(none recorded)"])
    cd = os.path.join(state_dir(settings), "crashes")
    cl_files = sorted((f for f in _files_in([cd], lambda n: n.startswith("shrine-crash-"))), reverse=True) if os.path.isdir(cd) else []
    a("")
    a("-- Mod Forge crash logs (" + str(len(cl_files)) + ", newest 3) --")
    for f in cl_files[:3]:
        a("[" + os.path.basename(f) + "]")
        a(read_tail(f, 4000))
    if have_root:
        out.extend(own_inis_active(root))  # before the logs: a report that is too long loses its end
        ini = engine_fix_ini(root)
        files = [(forge_layout.at(root, lib.ACTIVITY_LOG), 16000), (_ci(root, "Nioh3Engine.log"), 24000), (_ci(root, mod_catalog.MAIN.stem + ".log"), 40000),
                 (_ci(root, mod_catalog.MAIN.stem + "-prev.log"), 20000),  # #292: the session before (a hang + Alt+F4 no longer loses it)
                 (_ci(root, mod_catalog.MAIN.stem + "-report-latest.txt"), 30000), (_ci(root, mod_catalog.MAIN.stem + "-crash-latest.txt"), 18000)]
        if ini and os.path.dirname(ini) != root:
            d = os.path.dirname(ini)
            files += [(os.path.join(d, mod_catalog.MAIN.stem + ".log"), 40000), (os.path.join(d, mod_catalog.MAIN.stem + "-prev.log"), 20000)]
        # The newest lines of every installed module, tools included. First: a report that is too long loses its end.
        have = {os.path.normcase(p) for p, _ in files if p}
        logs = [(p, 6000, lines) for p, lines in lib.module_logs(root) if os.path.normcase(p) not in have]
        for p, cap, lines in logs + [(p, cap, 0) for p, cap in files]:
            if not os.path.isfile(p) or os.path.islink(p):
                continue
            t = read_tail(p, cap)
            if lines:
                t = "\n".join(t.rstrip().splitlines()[-lines:])
            a("")
            a("-- " + rel_to(root, p) + (" (Mod Forge activity, UTC, last part) --" if p.endswith(lib.ACTIVITY_LOG) else " (last part) --"))
            a(t)
    snap = scrub("\n".join(out) + "\n")
    while len(snap.encode("utf-8")) > SNAPSHOT_CAP - 64:
        snap = snap[: len(snap) * 9 // 10]
        if len(snap.encode("utf-8")) <= SNAPSHOT_CAP - 64:
            snap += "\n...(cut to fit 220 KB)"
            break
    return snap


SUMMARY_HEAD = "-- report summary (REPORT_INDEX.json in the logs bundle) --"
SUMMARY_CAP = 6000


def with_summary(snapshot: str, summary: str) -> str:
    """The posted text = SUMMARY.md (capped) + the report text, so the issue shows the summary even without its zip."""
    if not summary:
        return snapshot
    s = summary if len(summary) <= SUMMARY_CAP else summary[:SUMMARY_CAP].rsplit("\n", 1)[0] + "\n...(cut; whole SUMMARY.md in the zip)\n"
    out = SUMMARY_HEAD + "\n" + s.rstrip("\n") + "\n\n" + snapshot
    while len(out.encode("utf-8")) > SNAPSHOT_CAP - 64:
        out = out[: len(out) * 9 // 10]
    return out


def build_body(install_id: str, text: str, snapshot: str) -> str:
    d = {"kind": "player", "id": install_id, "ver": FORGE_VERSION, "via": VIA, "t": time.strftime("%Y-%m-%dT%H:%M:%S"),
         "player_text": text, "snapshot": snapshot, "event_count": 0, "events": [], "input_count": 0, "input": []}
    body = json.dumps(d)
    while len(body.encode("utf-8")) > BODY_CAP and len(d["snapshot"]) > 1000:
        d["snapshot"] = d["snapshot"][: len(d["snapshot"]) * 8 // 10] + "\n...(cut to fit 256 KB)"
        body = json.dumps(d)
    return body


# ---- bundle --------------------------------------------------------------------------------------------------------------
_hash_cache: Dict[tuple, str] = {}


def _in_game_data(rel: str) -> bool:
    parts = rel.replace("\\", "/").split("/")
    return len(parts) > 1 and parts[0].lower() in GAME_DATA_DIRS


def _want_hash(rel: str, size: int) -> bool:
    if size > HASH_MAX_FILE:
        return False
    if not _in_game_data(rel):
        return True
    n = os.path.basename(rel).lower()
    return os.path.splitext(n)[1] in MOD_TEXT_EXT or n.startswith(("shrine", "lfm_order_")) or n.endswith(".shrine-off") or ".bak" in n


def _sha256(path: str, size: int, mtime: float) -> str:
    key = (path, size, mtime)
    if key in _hash_cache:
        return _hash_cache[key]
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    if len(_hash_cache) > 50000:
        _hash_cache.clear()
    _hash_cache[key] = h.hexdigest()
    return _hash_cache[key]


# Logs ship whole; only a zip over MAX_ZIP cuts the biggest logs to head + tail, in these steps (bytes; None = whole).
CUT_STEPS = [(None, None), (256 * 1024, 2 * 1024 * 1024), (8 * 1024, 64 * 1024), (4 * 1024, 24 * 1024), (2048, 8192)]
# Nioh3PlayerLog.txt (always on, up to 20 MB per part): never whole. Its newest bytes per CUT_STEPS attempt; the .txt.old
# (the session / part before) gets half. Same in ForgeReport.cs PlayerLogTail.
PLAYER_LOG = mod_catalog.NAMES["playerLog"]
PLAYER_LOG_TAIL = [2048 * 1024, 1024 * 1024, 256 * 1024, 64 * 1024, 16 * 1024]
WHOLE_LOGS_MAX = 512 * 1024 * 1024  # more raw log bytes than this: start at the first cut step (memory / time)


def build_bundle(root: Optional[str], settings: Optional[str], snapshot: str, mod_count: int, player_text: str = "") -> dict:
    global GAME
    GAME = root or ""
    res = None
    first = 0
    try:
        if root and os.path.isdir(root) and _raw_log_bytes(root) > WHOLE_LOGS_MAX:
            first = 1
    except OSError:
        pass
    for attempt in range(first, len(CUT_STEPS)):
        head, tail = CUT_STEPS[attempt]
        res = _bundle_once(root, settings, snapshot, head, tail, attempt, player_text)
        res["cut"] = head is not None  # (the old code set this on a result it then threw away)
        if len(res["zip"]) <= MAX_ZIP:
            break
    if len(res["zip"]) > MAX_ZIP:
        bio = io.BytesIO()
        with zipfile.ZipFile(bio, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("SUMMARY.md", res.get("summary", ""))
            z.writestr("REPORT_INDEX.json", res.get("index_json", "{}"))
            z.writestr("report.txt", scrub(snapshot))
            z.writestr("manifest.txt", scrub(res["manifest"]) + "\nbundle cut to the report text only: still over 10 MB\n")
        res["zip"] = bio.getvalue()
    mb = len(res["zip"]) / (1024.0 * 1024.0)
    size = ("%.1f MB" % mb) if mb >= 0.1 else (str(max(1, len(res["zip"]) // 1024)) + " KB")
    res["preview"] = ("Included: system + game build, " + str(mod_count) + " mods (versions), last launch, activity log (UTC), "
                      + str(res["crash_logs"]) + " crash logs, " + str(res["dumps"]) + " dump names, " + format(res["tree_files"], ",")
                      + "-file list (" + format(res["hashed"], ",") + " hashed), " + str(res["configs"]) + " config files, "
                      + str(res["logs"]) + " logs" + (" (the biggest cut to fit 10 MB)" if res.get("cut") else " (whole)")
                      + " + a summary - about " + size + " zip. Your user name, PC name and Steam id are removed.")
    return res


def is_player_log_name(name: str) -> bool:
    return name.lower() in (PLAYER_LOG.lower(), PLAYER_LOG.lower() + ".old")


def player_log_files(root: str) -> List[str]:
    """Nioh3PlayerLog.txt + .txt.old next to the playerlog ASI (game root, Mods/<mod>/, scripts/ ...): found by name in the
    mod folders, not by the file walk, so the report always carries them."""
    if not root or not os.path.isdir(root):
        return []
    out: List[str] = []
    for f in _files_in(_sub_dirs(root), is_player_log_name):
        if os.path.normcase(f) not in {os.path.normcase(x) for x in out}:
            out.append(f)
    return out


def read_player_log(path: str, tail: int) -> tuple:
    """(text, size, included bytes): the newest tail bytes from the first whole line on, under a note on what was left out."""
    size = os.path.getsize(path)
    if size <= tail:
        return read_from(path, 0, size + 1) or "", size, size
    t = read_from(path, size - tail, tail) or ""
    nl = t.find("\n")
    if nl >= 0:
        t = t[nl + 1:]
    inc = min(size, len(t.encode("utf-8")))
    return ("...(" + str(size - inc) + " older bytes left out: the report carries the newest " + str(tail // 1024)
            + " KB of the player log; whole file on the player's PC)...\n" + t), size, inc


def _raw_log_bytes(root: str) -> int:
    total = 0
    for d, dirs, files in forge_layout.walk(root):
        rel = rel_to(root, d)
        dirs[:] = [x for x in dirs if not os.path.islink(os.path.join(d, x)) and not _in_game_data(os.path.normpath(os.path.join(rel, x, "f")))]
        for fn in files:
            low = fn.lower()
            if low.endswith((".log", ".log.old", ".skipped.txt")):
                try:
                    total += os.path.getsize(os.path.join(d, fn))
                except OSError:
                    pass
    return total


def catalog_defaults() -> Dict[str, str]:
    """Shipped defaults ("Section.Key" -> value) from the catalog Mod Forge ships (catalog.json); {} when missing."""
    for p in lib.CATALOG_PATHS:
        try:
            with open(p, encoding="utf-8") as fh:
                return rindex.defaults_from_catalog(json.load(fh))
        except (OSError, ValueError):
            continue
    return {}


def _bundle_once(root, settings, snapshot, log_head, log_tail, attempt, player_text: str = "") -> dict:
    """One zip. log_head/log_tail None = every log whole. SUMMARY.md + REPORT_INDEX.json (built from exactly the scrubbed
    texts in the zip) go first, then report.txt, logs.tsv and the rest."""
    r = {"tree_files": 0, "hashed": 0, "configs": 0, "logs": 0, "crash_logs": 0, "dumps": 0, "cut": False, "manifest": ""}
    notes: List[str] = []
    have_root = bool(root) and os.path.isdir(root)
    bio = io.BytesIO()
    entries: List[tuple] = []          # (zip name, scrubbed text) in write order
    sources: List[rindex.Source] = []  # what the index reads (same texts)
    meta_rows: Dict[str, tuple] = {}   # zip name -> (size on the PC, mtime utc, trimmed bytes)
    with zipfile.ZipFile(bio, "w", zipfile.ZIP_DEFLATED) as z:
        def add(name: str, text: str, kind: str = "", size: int = -1, mtime: str = "", trimmed: int = 0) -> None:
            name = name.replace("\\", "/")
            t = scrub(text or "")
            entries.append((name, t))
            if kind != "skip":
                sources.append(rindex.Source(name, t, size=size, mtime=mtime, trimmed=trimmed, kind=kind))
        add("report.txt", snapshot)
        tree = ["path\tsize\tmodified_utc\tsha256"]
        dumps = ["path\tsize\tmodified_utc"]
        configs, logs, crashes = [], [], []
        hashed_bytes = 0
        budget_hit = False
        if have_root:
            stop = False
            for d, dirs, files in forge_layout.walk(root):
                dirs.sort(key=str.lower)
                for dn in list(dirs):
                    if os.path.islink(os.path.join(d, dn)):
                        notes.append("link not followed: " + rel_to(root, os.path.join(d, dn)))
                        dirs.remove(dn)
                for fn in sorted(files, key=str.lower):
                    if r["tree_files"] >= MAX_TREE_ROWS:
                        notes.append("file list stopped at " + str(MAX_TREE_ROWS) + " rows")
                        stop = True
                        break
                    f = os.path.join(d, fn)
                    rel = rel_to(root, f)
                    if os.path.islink(f):
                        notes.append("link skipped: " + rel)
                        continue
                    try:
                        stt = os.stat(f)
                    except OSError:
                        continue
                    h = ""
                    if _want_hash(rel, stt.st_size):
                        if hashed_bytes + stt.st_size > HASH_BUDGET:
                            h, budget_hit = "-", True
                        else:
                            try:
                                h = _sha256(f, stt.st_size, stt.st_mtime)
                                hashed_bytes += stt.st_size
                                r["hashed"] += 1
                            except OSError:
                                h = "(locked)"
                    when = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(stt.st_mtime))
                    tree.append(rel + "\t" + str(stt.st_size) + "\t" + when + "\t" + h)
                    r["tree_files"] += 1
                    low = fn.lower()
                    ext = os.path.splitext(low)[1]
                    game_data = _in_game_data(rel) or bool(BACKUP_RE.search(rel.replace("\\", "/")))
                    if ext == ".dmp":
                        dumps.append(rel + "\t" + str(stt.st_size) + "\t" + when)
                        r["dumps"] += 1
                    elif ext in CONFIG_EXT and stt.st_size <= 512 * 1024 and (not game_data or low.startswith("shrine")):
                        configs.append(f)
                    elif (ext == ".log" or low.endswith(".skipped.txt") or low.endswith(".log.old")) and not game_data:
                        logs.append(f)
                    elif not game_data and ext == ".txt" and (_CRASH_TEXT.match(fn) or "nioh3crashreports/" in rel.replace("\\", "/").lower()):
                        crashes.append(f)
                if stop:
                    break
            if budget_hit:
                notes.append("hash budget (1.5 GB) used up: later files show '-' instead of a hash")
            for f in player_log_files(root):
                if os.path.normcase(f) not in {os.path.normcase(x) for x in logs}:
                    logs.append(f)
        add("tree.tsv", "\n".join(tree) + "\n", "skip")
        add("dumps.tsv", "\n".join(dumps) + "\n", "skip")
        for f in configs:
            add("configs/" + rel_to(root, f), drop_secrets(read_from(f, 0, 512 * 1024) or ""), "config")
            r["configs"] += 1
        sd = state_dir(settings)
        for f in (os.path.join(sd, "launch-with.json"), state_path(settings), os.path.join(sd, "forge-prefs.json"), settings or lib.settings_path()):
            if os.path.isfile(f) and not os.path.islink(f) and os.path.getsize(f) <= 512 * 1024:
                add("configs/forge-state/" + os.path.basename(f), drop_secrets(read_from(f, 0, 512 * 1024) or ""))
                r["configs"] += 1
        logrows = ["path\tsize\tmodified_utc\tincluded_bytes\ttrimmed_bytes"]
        for f in sorted(logs, key=_mtime, reverse=True):
            if os.path.basename(f).lower().startswith("shrine-activity"):
                continue
            player = is_player_log_name(os.path.basename(f))
            try:
                size = os.path.getsize(f)
                if player:
                    t, size, inc = read_player_log(f, PLAYER_LOG_TAIL[attempt] // (2 if f.lower().endswith(".old") else 1))
                    cut = size - inc
                elif log_head is None:
                    t = read_from(f, 0, size + 1) or ""
                    cut = 0
                else:
                    t = head_tail(f, log_head, log_tail)
                    cut = max(0, size - log_head - log_tail)
            except OSError:
                continue
            when = _iso(_mtime(f))
            name = ("logs/" + rel_to(root, f)).replace("\\", "/")
            add(name, t, size=size, mtime=when, trimmed=cut)
            logrows.append(name + "\t" + str(size) + "\t" + when + "\t" + str(size - cut) + "\t" + str(cut))
            if cut and not player:
                notes.append("log cut to fit the upload limit (first %d KB + last %d KB kept): %s" % (log_head // 1024, log_tail // 1024, name))
            r["logs"] += 1
        add("logs.tsv", "\n".join(logrows) + "\n", "skip")
        for f in sorted(crashes, key=_mtime, reverse=True)[: 200 if attempt == 0 else 40]:
            try:
                add("crashes/" + rel_to(root, f), head_tail(f, 128 * 1024, 128 * 1024), "crash", os.path.getsize(f), _iso(_mtime(f)))
                r["crash_logs"] += 1
            except OSError:
                pass
        cd = os.path.join(sd, "crashes")
        for f in sorted(_files_in([cd], lambda n: n.startswith("shrine-crash-")), reverse=True)[:20] if os.path.isdir(cd) else []:
            add("crashes/mod-forge/" + os.path.basename(f), head_tail(f, 64 * 1024, 64 * 1024))
            r["crash_logs"] += 1
        if have_root:
            for n in (lib.ACTIVITY_LOG + ".old", lib.ACTIVITY_LOG):
                p = forge_layout.at(root, n)
                if os.path.isfile(p) and not os.path.islink(p):
                    add("activity/" + n, read_tail(p, 600 * 1024), "activity")
        man = ["Nioh 3 Mod Forge report bundle (Linux)",
               "Mod Forge " + FORGE_VERSION + ", made " + time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime()) + " UTC",
               "report.txt      the report text (same as the JSON snapshot)",
               "tree.tsv        " + str(r["tree_files"]) + " files under the game folder: path, size, modified (UTC), sha256 (" + str(r["hashed"]) + " hashed; the game's own package files have no hash)",
               "dumps.tsv       " + str(r["dumps"]) + " crash dump names and sizes (never their contents)",
               "configs/        " + str(r["configs"]) + " config files (.ini .yaml .json .toml .cfg .lua) + Mod Forge state (InstallId / bypass keys removed)",
               "SUMMARY.md      short summary for a person or an AI (made from REPORT_INDEX.json)",
               "REPORT_INDEX.json  versions, mods, counts per area and per mod with file:line refs (tools/triage/schema.md)",
               "logs/           " + str(r["logs"]) + " logs and *.skipped.txt, " + ("whole" if log_head is None else
                   "the biggest cut to first " + str(log_head // 1024) + " KB + last " + str(log_tail // 1024) + " KB to fit 10 MB") + "; logs.tsv lists each",
               "                " + PLAYER_LOG + " (+ .old): the player log (always on; button presses, actions, fps on one timeline), always its newest "
               + str(PLAYER_LOG_TAIL[attempt] // 1024) + " KB (.old " + str(PLAYER_LOG_TAIL[attempt] // 2048) + " KB); REPORT_INDEX tags its lines [playerlog]",
               "crashes/        " + str(r["crash_logs"]) + " crash reports (game + Mod Forge)",
               "activity/       Mod Forge activity log (UTC)",
               "Privacy: home folder -> $HOME, other user folders -> <user>, user/PC names -> <user>/<pc>, Steam ids -> <steamid>."]
        man += ["note: " + n for n in notes[:200]]
        r["manifest"] = "\n".join(man) + "\n"
        add("manifest.txt", r["manifest"], "skip")
        meta = {"forge_version": FORGE_VERSION, "via": VIA, "made_utc": _iso(time.time()), "player_text": scrub(player_text or ""),
                "tree": [row.split("\t", 1)[0] for row in tree[1:]],
                "limit_note": "" if log_head is None else "logs over the 10 MB upload limit: the biggest kept their first %d KB + last %d KB"
                % (log_head // 1024, log_tail // 1024)}
        try:
            idx = rindex.build_index(sources, meta, catalog_defaults())
            r["index_json"] = json.dumps(idx, indent=1)
            r["summary"] = rindex.render_summary(idx)
        except Exception as e:  # noqa: BLE001 (a report without an index beats no report)
            r["index_json"] = json.dumps({"schema": rindex.SCHEMA, "error": "index failed: " + type(e).__name__})
            r["summary"] = "# Report summary\n\n(index failed: " + type(e).__name__ + ")\n"
        z.writestr("SUMMARY.md", r["summary"])
        z.writestr("REPORT_INDEX.json", r["index_json"])
        for name, t in entries:
            z.writestr(name, t)
    r["zip"] = bio.getvalue()
    return r


# ---- send ----------------------------------------------------------------------------------------------------------------
Opener = Callable[[urllib.request.Request, float], tuple]


def describe_failure(exc: BaseException) -> tuple:
    """Why a request got no HTTP answer -> (kind, plain reason, transient, detail). Mirrors ForgeNet.Describe (ReportSender.cs).
    Shown as "couldn't reach the report site: " + reason; detail (exception chain) goes to the activity log."""
    chain = []
    e: Optional[BaseException] = exc
    while e is not None and len(chain) < 6:
        chain.append(e)
        nxt = getattr(e, "reason", None) if isinstance(e, urllib.error.URLError) else None
        e = nxt if isinstance(nxt, BaseException) else (e.__cause__ or e.__context__)
    detail = " | ".join(type(x).__name__ + (("(" + errno.errorcode.get(x.errno, str(x.errno)) + ")") if isinstance(x, OSError) and isinstance(x.errno, int) else "")
                        + ": " + " ".join(str(x).split()) for x in chain)[:600]

    def has(t) -> Optional[BaseException]:
        return next((x for x in chain if isinstance(x, t)), None)

    if has(ssl.SSLCertVerificationError) or any("CERTIFICATE_VERIFY_FAILED" in str(x) for x in chain):
        return "cert", "the site's certificate was not trusted (proxy HTTPS scanning, missing CA certificates, or a wrong clock?)", False, detail
    if has(ssl.SSLError):
        return "tls", "secure connection failed (proxy HTTPS scanning?)", False, detail
    if has(socket.gaierror):
        return "dns", "DNS lookup failed (no internet, or DNS blocked)", False, detail
    if has(socket.timeout) or has(TimeoutError):
        return "timeout", "timed out (slow or unstable connection?)", True, detail
    if has(ConnectionRefusedError):
        return "refused", "connection refused (a firewall or proxy blocked it?)", False, detail
    if has(http.client.RemoteDisconnected):
        return "dropped", "connection dropped (network, firewall or proxy?)", True, detail
    if has(ConnectionResetError) or has(ConnectionAbortedError) or has(BrokenPipeError):
        return "reset", "connection was reset (network, firewall or proxy?)", True, detail
    if any("Tunnel connection failed" in str(x) for x in chain):
        return "proxy", "the proxy server refused the connection (check proxy settings / HTTPS_PROXY)", False, detail
    if has(http.client.HTTPException):
        return "badreply", "the reply was not a valid web reply (a proxy in the way?)", False, detail
    o = next((x for x in chain if isinstance(x, OSError) and not isinstance(x, urllib.error.URLError)), None)
    if o is not None and getattr(o, "errno", None) in (errno.ENETUNREACH, errno.EHOSTUNREACH, errno.ENETDOWN):
        return "noroute", "no route to the site (no internet?)", False, detail
    if o is not None:
        return "net", "could not connect (" + errno.errorcode.get(getattr(o, "errno", None) or 0, type(o).__name__) + ")", False, detail
    return "bug", "unexpected error (" + type(exc).__name__ + ": " + " ".join(str(exc).split())[:200] + ")", False, detail


def _tls12_context() -> ssl.SSLContext:
    ctx = ssl.create_default_context()
    ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    return ctx


def _may_send(url: str) -> bool:
    """No test may reach the real report site: in a test run (unittest loaded, or N3_NO_REAL_SEND in the environment) only this PC
    may be reached, so an address that was not set or not read is refused here. Same rule as mod/shared/send_gate.h."""
    if "unittest" not in sys.modules and "N3_NO_REAL_SEND" not in os.environ:
        return True
    host = urllib.parse.urlparse(url).hostname or ""
    return host in ("localhost", "::1") or bool(re.match(r"^127\.\d+\.\d+\.\d+$", host))


def _http(req: urllib.request.Request, timeout: float = 60, context: Optional[ssl.SSLContext] = None) -> tuple:
    """(status, reply text) or, with no HTTP answer, (-1, "", describe_failure(...))."""
    if not _may_send(req.full_url):
        return -1, "", ("test", "a test run may only reach this PC", False, "TestRun: a test run may only reach this PC")
    try:
        with urllib.request.urlopen(req, timeout=timeout, context=context) as resp:  # noqa: S310 (https endpoint from the ini)
            return resp.status, resp.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        try:
            return e.code, e.read().decode("utf-8", "replace")
        except Exception:  # noqa: BLE001
            return e.code, ""
    except Exception as e:  # noqa: BLE001
        return -1, "", describe_failure(e)


HTTP = _http   # tests swap this (may return plain (status, reply))
RETRY_DELAY = 2.0
SLEEP = time.sleep


def _call(req: urllib.request.Request, tls12: bool) -> tuple:
    r = HTTP(req, 60, _tls12_context()) if tls12 else HTTP(req, 60)
    code, reply = r[0], r[1]
    fail = r[2] if len(r) > 2 and r[2] else (("net", "no connection", False, "") if code == -1 else None)
    return code, reply, fail


def _post(url: str, data: bytes, ctype: str, headers: Dict[str, str]) -> tuple:
    """(status, reply, fail); fail = describe_failure tuple when status is -1. One automatic retry: after RETRY_DELAY on
    a transient failure (timeout / reset / dropped), at once with TLS 1.2 only on a TLS failure."""
    req = urllib.request.Request(url, data=data, method="POST")
    req.add_header("Content-Type", ctype)
    req.add_header("User-Agent", "Nioh3ModForge-Linux/report")
    for k, v in headers.items():
        req.add_header(k, v)
    code, reply, fail = _call(req, False)
    if code != -1 or not (fail[2] or fail[0] == "tls"):
        return code, reply, fail
    first = fail[0]
    if fail[0] != "tls" and RETRY_DELAY > 0:
        SLEEP(RETRY_DELAY)
    code, reply, fail = _call(req, first == "tls")
    if code == -1:
        fail = (fail[0], fail[1], fail[2], fail[3] + "; retried" + (" with TLS 1.2 only" if first == "tls" else "") + " after " + first)
    return code, reply, fail


def upload_bundle(url: str, attach: dict, bypass: str, install_id: str, zip_bytes: bytes) -> str:
    if not attach or not attach.get("url") or not attach.get("token"):
        return "the report site does not take attachments yet"
    au = urllib.parse.urljoin(url, str(attach["url"]))
    if urllib.parse.urlparse(au).netloc != urllib.parse.urlparse(url).netloc or urllib.parse.urlparse(au).scheme not in ("http", "https"):
        return "attachment url is on another site"
    if len(zip_bytes) > int(attach.get("max_bytes", MAX_ZIP) or MAX_ZIP):
        return "bundle is larger than the site allows"
    part = min(4 * 1024 * 1024, max(64 * 1024, int(attach.get("part_bytes", 3000000) or 3000000)))
    sha = hashlib.sha256(zip_bytes).hexdigest()
    n = max(1, (len(zip_bytes) + part - 1) // part)
    for i in range(n):
        h = {"X-Nioh3-Install": install_id, "X-Attach-Token": str(attach["token"]), "X-Attach-Part": str(i + 1) + "/" + str(n), "X-Attach-Sha256": sha}
        if bypass:
            h["x-vercel-protection-bypass"] = bypass
        code, reply, fail = -1, "", None
        for _ in range(2):
            code, reply, fail = _post(au, zip_bytes[i * part:(i + 1) * part], "application/zip", h)
            if 200 <= code < 300:
                break
        if not 200 <= code < 300:
            err = ""
            try:
                err = ": " + str(json.loads(reply).get("error", ""))
            except (ValueError, AttributeError):
                pass
            if code == -1 and fail:
                return "couldn't reach the report site while uploading part " + str(i + 1) + "/" + str(n) + ": " + fail[1]
            return "site answered " + str(code) + err + " on part " + str(i + 1) + "/" + str(n)
    return ""


def _reports_dir(root: str) -> Optional[str]:
    d = _ci(root, "Nioh3Reports")
    if os.path.islink(d):
        return None
    os.makedirs(d, exist_ok=True)
    return d


def save_local(root: Optional[str], name: str, data: bytes) -> Optional[str]:
    try:
        if not root or not os.path.isdir(root):
            return None
        d = _reports_dir(root)
        if not d:
            return None
        p = os.path.join(d, name)
        tmp = p + ".tmp"
        with open(tmp, "wb") as fh:
            fh.write(data)
        os.replace(tmp, p)
        if name.endswith(".zip"):
            zips = sorted((f for f in os.listdir(d) if f.startswith("report-") and f.endswith("-modforge.zip")), reverse=True)
            for old in zips[5:]:
                try:
                    os.remove(os.path.join(d, old))
                except OSError:
                    pass
        return rel_to(root, p)
    except OSError:
        return None


def prepare(root, library, category: str = "", origin: str = "Report a problem window", settings: Optional[str] = None) -> dict:
    snap = build_snapshot(root, library, category, origin, None, settings)
    n = 0
    try:
        n = len(library.read()) if library is not None else 0
    except Exception:  # noqa: BLE001
        pass
    return build_bundle(root, settings, snap, n)


def send(root, library, category: str, text: str, contact: str, share: bool, origin: str = "Report a problem window",
         preview: Optional[str] = None, settings: Optional[str] = None) -> dict:
    """The whole flow (call off the UI thread). Returns {"ok", "status", "code", "ref", "copy", "bundle_copy", "bundle_sent", "bundle_bytes"}."""
    if not (text or "").strip():
        return {"ok": False, "status": "Type what went wrong first."}
    if not share:
        return {"ok": False, "status": "Not sent: tick 'Attach logs and diagnostics' first (needed to send, like 'Share data' in the game menu)."}
    cfg = read_config(root or "")
    iid = ensure_install_id(cfg)
    log(root, "REPORT_SEND_START", origin + "; category " + (category or CATEGORIES[0]) + "; text " + str(len(text.strip())) + " chars")
    snap = build_snapshot(root, library, category, origin, preview, settings)
    bundle = None
    try:
        n = len(library.read()) if library is not None else 0
    except Exception:  # noqa: BLE001
        n = 0
    bundle_error = ""
    try:  # built before the post: its SUMMARY.md goes at the top of the posted text (report.txt in the zip stays as is)
        bundle = build_bundle(root, settings, snap, n, text)
    except Exception as e:  # noqa: BLE001
        bundle_error = "bundle failed: " + str(e)
    body = build_body(iid, scrub(compose_text(category, text, contact)), with_summary(snap, bundle.get("summary", "") if bundle else ""))
    stamp = time.strftime("%Y%m%d-%H%M%S")
    copy = save_local(root, "report-" + stamp + "-modforge.json", body.encode("utf-8"))
    res = {"ok": False, "code": 0, "ref": "", "copy": copy, "bundle_copy": None, "bundle_sent": False,
           "bundle_bytes": len(bundle["zip"]) if bundle else 0, "bundle_error": bundle_error}
    url = cfg["url"]
    pu = urllib.parse.urlparse(url)
    fail = None
    if pu.scheme not in ("http", "https") or not pu.netloc:
        code, reply = -2, ""
    elif len(body.encode("utf-8")) > BODY_CAP:
        code, reply = -3, ""
    else:
        h = {"X-Nioh3-Install": iid}
        if cfg["bypass"]:
            h["x-vercel-protection-bypass"] = cfg["bypass"]
        code, reply, fail = _post(url, body.encode("utf-8"), "application/json", h)
    res["net_reason"], res["net_detail"] = (fail[1], fail[3]) if code == -1 and fail else ("", "")
    obj = {}
    try:
        obj = json.loads(reply) if reply else {}
    except ValueError:
        obj = {}
    if not isinstance(obj, dict):
        obj = {}
    res["code"], res["ref"] = code, str(obj.get("ref", "") or "")
    res["ok"] = 200 <= code < 300
    size = ("%.1f MB" % (res["bundle_bytes"] / 1048576.0)) if res["bundle_bytes"] >= 1048576 else (str(max(1, res["bundle_bytes"] // 1024)) + " KB")
    if res["ok"]:
        if bundle:
            res["bundle_error"] = upload_bundle(url, obj.get("attach") if isinstance(obj.get("attach"), dict) else {}, cfg["bypass"], iid, bundle["zip"])
            res["bundle_sent"] = res["bundle_error"] == ""
            if not res["bundle_sent"]:
                res["bundle_copy"] = save_local(root, "report-" + stamp + "-modforge.zip", bundle["zip"])
        tailtxt = (" (+ logs bundle " + size + ")" if res["bundle_sent"]
                   else " (logs bundle saved locally: " + res["bundle_copy"] + "; " + res["bundle_error"] + ")" if res["bundle_copy"]
                   else " (logs bundle not sent: " + res["bundle_error"] + ")" if res["bundle_error"] else "")
        res["status"] = "Sent. Thank you!" + (" Reference " + res["ref"] if res["ref"] else "") + tailtxt + ("" if copy or not root else " (local copy failed)")
    else:
        if bundle:
            res["bundle_copy"] = save_local(root, "report-" + stamp + "-modforge.zip", bundle["zip"])
        why = {-1: "couldn't reach the report site: " + (res["net_reason"] or "no connection"), -2: "bad [Report] ReportUrl", -3: "report too large",
               429: "too many reports, try again in a few minutes"}.get(code) or ("site answered " + str(code) + (": " + str(obj.get("error")) if obj.get("error") else ""))
        res["status"] = "Not sent: " + why + ". " + ("Saved a copy: " + copy if copy else "Copy not saved") + (" (+ logs bundle " + res["bundle_copy"] + ")" if res["bundle_copy"] else "")
    log(root, "REPORT_SEND", "http=" + str(code) + " ref=" + res["ref"] + " bytes=" + str(len(body.encode("utf-8"))) + (" copy=" + copy if copy else "")
        + " bundle=" + size + (" uploaded" if res["bundle_sent"] else (" kept " + res["bundle_copy"] if res["bundle_copy"] else ""))
        + (" (" + res["bundle_error"] + ")" if res["bundle_error"] else "") + " from " + origin
        + (" net=" + res["net_detail"] if res["net_detail"] else ""))
    return res
