#!/usr/bin/env python3
"""Nioh 3 standalone updater. Python 3.10+, standard library only."""
import argparse
import contextlib
import configparser
import csv
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import ssl
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import uuid
import time

# Name lists the mods read at startup. They are data, not player settings, so an update may replace them.
# .ini files stay out of that set on purpose: update() never overwrites an existing ini.
NAME_LISTS = (
    "Nioh3BossRematch_bosses.tsv",
    "Nioh3Training_actionsets.tsv",
    "Nioh3Training_action_records.tsv",
    "Nioh3Training_arenas.tsv",
    "Nioh3Training_bgm.tsv",
)
# Shipped 1.8.1 updater.exe allow-list. A manifest that names any other file makes that build
# raise "Unapproved or duplicate filename" inside validate(), before it downloads or writes anything.
SHIPPED_181_ALLOWED = {f"Nioh3{x}.{ext}" for x in
                       ("EngineFix", "BossRematch", "Training", "CamKiProbe")
                       for ext in ("asi", "ini")} | {"Nioh3 Mod Website.url", "Nioh3Training_action_records.tsv"}
ALLOWED = SHIPPED_181_ALLOWED | set(NAME_LISTS) | {"Nioh3CamKiProbe.dll"}


def _load_layout():
    """install_mod.py holds the layout-2 tables (one source for Setup.exe, Install-Mod.cmd and this updater)."""
    try:
        import install_mod  # Setup.exe / Nioh3Updater.exe bundles (--hidden-import install_mod)
        return install_mod
    except ImportError:
        pass
    import importlib.util
    here = Path(__file__).resolve().parent
    for cand in (here / "install_mod.py", here.parent.parent / "release" / "install_mod.py"):
        if cand.is_file():
            spec = importlib.util.spec_from_file_location("install_mod", cand)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            return module
    raise RuntimeError("install_mod.py is missing next to the updater")


layout = _load_layout()
engine_layout = layout.engine_layout


class Install:
    """Where this game folder's mod files are (classic: beside Nioh3.exe; tidy: Nioh3Engine/, release/engine_layout.py)."""

    def __init__(self, game):
        self.game = Path(game)
        self.lay = engine_layout.detect(self.game)
        self.engine = self.lay.engine  # backups, lock, result file and scratch go here too
        if self.lay.missing_mods:
            raise RuntimeError(self.lay.missing_text())

    def at(self, name):
        root, below = layout.locate(self.lay, name)
        return root / below

    def regular(self, name):
        root, below = layout.locate(self.lay, name)
        if root != self.game and root.is_symlink():
            raise ValueError(f"Unsafe folder: {root.name}")
        regular(root / below, root)
        return root / below


def put(staged, target):
    """replace_in_use, also when target is on another disk (a Mods folder elsewhere) than the staged file."""
    target.parent.mkdir(parents=True, exist_ok=True)
    near = target.with_name(f".nioh3-update-{uuid.uuid4().hex}.tmp")
    try:
        shutil.copy2(staged, near)
        if digest(near.read_bytes()) != digest(Path(staged).read_bytes()):
            raise OSError(f"Copy check failed: {target.name}")
        replace_in_use(near, target)
    finally:
        near.unlink(missing_ok=True)


# Schema 2 (rewrite, layout 2): file names are paths under the game folder from install_mod.FILES.
# Shipped updaters (schema 1 only) refuse a schema 2 manifest before they download or write anything.
# The running Nioh3Updater.exe cannot replace itself, so it is never in a manifest.
ALLOWED_2 = set(layout.FILES) - {"Nioh3Updater.exe"}
RESTORABLE = (ALLOWED | ALLOWED_2 | set(layout.LEGACY) | set(layout.RETIRED) | set(layout.RELOCATED)
              | {layout.FAVORITES, *layout.OLD_FAVORITES}
              | {layout.module_path(mod, n) for n, (mod, kind) in layout.LEGACY.items() if kind == "player"})


# 1.8.2 and 1.8.3 shipped Boss Rematch a32e9ae4, built without soul-core forms. Since 2.0.28 (tools plan S25) the forms live in
# Nioh3SoulCores.dll, so the release check looks at that DLL, never at Boss Rematch.
SOULCORE_MARKER = b"SoulCoreForms"


def soul_cores_module(data):
    """Raise unless these Nioh3SoulCores.dll bytes include soul-core forms (layout 2; tools plan S25 moved the forms out of
    Boss Rematch). data is the DLL bytes, or a path whose file is the DLL."""
    blob = bytes(data) if isinstance(data, (bytes, bytearray, memoryview)) else Path(data).read_bytes()
    if SOULCORE_MARKER not in blob:
        raise ValueError("package refused: Nioh3SoulCores.dll has no SoulCoreForms (stale build, soul cores missing)")


MANIFEST_URL = "https://nioh3-mod-feedback.vercel.app/updates/stable3.json"  # schema 2. The updaters up to 2.0.30 read stable2.json, the 1.x ones stable.json: both stay at 2.0.30 (site/api/latest.py)
MAX_FILE = 128 * 1024 * 1024
# #121461 updates badge: after an update that changed files, one POST of the two version numbers
# (no install id, machine id, path or account). Only for the official manifest, and only when the
# player opted in with the in-game 'Share data' row (Nioh3Reports.ini [Report] ShareData = 1, off by
# default); --no-count or [Update] CountUpdate = 0 also turns it off. Never blocks or fails an update.
COUNT_URL = "https://nioh3-mod-feedback.vercel.app/api/updates"


def https(url):
    p = urllib.parse.urlsplit(url)
    if p.scheme != "https" or not p.hostname or p.username or p.password or p.fragment:
        raise ValueError("Only HTTPS URLs without credentials/fragments are allowed")
    return url


class SecureRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        https(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def count_update(old, new, url=COUNT_URL, opener=None):
    """Best effort; returns True when the counter answered 2xx."""
    if opener is None and ("unittest" in sys.modules or "N3_NO_REAL_SEND" in os.environ):
        return False  # a test run never adds to the real update count (same rule as mod/shared/send_gate.h)
    try:
        body = json.dumps({"schema": 1, "from": old, "to": new}).encode("utf-8")
        req = urllib.request.Request(https(url), data=body, method="POST",
                                     headers={"User-Agent": "Nioh3Updater/1", "Content-Type": "application/json"})
        with (opener or urllib.request.build_opener(SecureRedirect())).open(req, timeout=5) as r:
            return 200 <= r.status < 300
    except Exception:
        return False


# Download transports, tried in this order (player report "[SSL: INVALID_SESSION_ID] invalid session id").
# That error comes from OpenSSL when the TLS 1.3 ServerHello does not echo the session id the client sent,
# which is what an HTTPS-scanning antivirus, firewall or proxy does when it rewrites the handshake. It never
# happens on a clean connection, so retrying the same way rarely helps:
#   "python"      : bundled OpenSSL, fresh SSLContext + connection per attempt (no session reuse), retried once
#   "python-tls12": bundled OpenSSL capped at TLS 1.2 (no 1.3 session-id echo check; old scanners speak 1.2)
#   "system"      : Windows' own TLS stack via %SystemRoot%\System32\curl.exe (Schannel), else PowerShell;
#                   the same stack browsers and Mod Forge use, which AV scanners are built to work with.
# Whichever transport works first is used for every later file of this run. SHA256 checks are unchanged:
# update() still verifies every downloaded file against the manifest, whatever transport fetched it.
TRANSPORTS = ("python", "python", "python-tls12", "system")
RETRY_DELAYS = (0, 1, 2, 3)  # seconds before each transport attempt
_preferred = 0  # index into TRANSPORTS of the last transport that worked
_sleep = time.sleep


def _ssl_context(tls12=False):
    ctx = ssl.create_default_context()  # new context per attempt: nothing (sessions, tickets) carries over
    if tls12:
        ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    return ctx


def _fetch_python(url, limit, tls12=False):
    # GET only; no cookies, machine identifiers or uploads (the one update count is count_update).
    req = urllib.request.Request(https(url), headers={"User-Agent": "Nioh3Updater/1", "Connection": "close"})
    opener = urllib.request.build_opener(SecureRedirect(), urllib.request.HTTPSHandler(context=_ssl_context(tls12)))
    with opener.open(req, timeout=30) as r:
        https(r.geturl())
        data = r.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Download exceeds size limit")
    return data


def _system_downloaders():
    if os.name == "nt":
        root = Path(os.environ.get("SystemRoot") or r"C:\Windows") / "System32"
        curl = root / "curl.exe"
        if curl.is_file():
            yield "curl", str(curl)
        ps = root / "WindowsPowerShell/v1.0/powershell.exe"
        if ps.is_file():
            yield "powershell", str(ps)
    else:
        curl = shutil.which("curl")
        if curl:
            yield "curl", curl


_PS_DOWNLOAD = ("$ErrorActionPreference='Stop';$ProgressPreference='SilentlyContinue';"
                "[Net.ServicePointManager]::SecurityProtocol=[Net.ServicePointManager]::SecurityProtocol -bor 3072;"
                "Invoke-WebRequest -UseBasicParsing -MaximumRedirection 10 -TimeoutSec 300 "
                "-UserAgent 'Nioh3Updater/1' -Uri $env:NIOH3_UPDATER_URL -OutFile $env:NIOH3_UPDATER_OUT")


def _fetch_system(url, limit, run=subprocess.run):
    url = https(url)
    errors = []
    for kind, exe in _system_downloaders():
        fd, out = tempfile.mkstemp(prefix="nioh3-dl-")
        os.close(fd)
        try:
            env = dict(os.environ)
            if kind == "curl":
                # https only, also on redirects; Schannel on Windows (revocation best-effort: some AV
                # scanners block the CRL/OCSP lookup Schannel would otherwise insist on).
                cmd = [exe, "--silent", "--show-error", "--fail", "--location", "--max-redirs", "10",
                       "--proto", "=https", "--proto-redir", "=https", "--max-filesize", str(limit),
                       "--connect-timeout", "30", "--max-time", "600", "--user-agent", "Nioh3Updater/1",
                       "--output", out, url]
                if os.name == "nt":
                    cmd[1:1] = ["--ssl-revoke-best-effort"]
            else:
                env.update(NIOH3_UPDATER_URL=url, NIOH3_UPDATER_OUT=out)  # passed by env: never parsed as code
                cmd = [exe, "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", _PS_DOWNLOAD]
            flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
            r = run(cmd, capture_output=True, text=True, timeout=900, env=env, creationflags=flags)
            if r.returncode != 0:
                errors.append(f"{kind}: {(r.stderr or r.stdout or '').strip()[-300:] or 'exit ' + str(r.returncode)}")
                continue
            with open(out, "rb") as f:
                data = f.read(limit + 1)
            if len(data) > limit:
                raise ValueError("Download exceeds size limit")
            return data
        except (OSError, subprocess.SubprocessError) as e:
            errors.append(f"{kind}: {e}")
        finally:
            with contextlib.suppress(OSError):
                os.unlink(out)
    raise OSError("system downloader failed: " + ("; ".join(errors) or "no curl.exe or PowerShell found"))


def _retryable(e):
    """Network/TLS trouble worth another transport. HTTP 4xx, bad URLs and size limits are not."""
    if isinstance(e, urllib.error.HTTPError):
        return e.code >= 500 or e.code in (408, 429)
    if isinstance(e, urllib.error.URLError):
        return isinstance(e.reason, (OSError, ssl.SSLError)) or "ssl" in str(e.reason).lower()
    return isinstance(e, (OSError, ssl.SSLError, TimeoutError, ConnectionError, EOFError)) or \
        type(e).__module__ == "http.client"


def _attempt(transport, url, limit):
    if transport == "system":
        return _fetch_system(url, limit)
    return _fetch_python(url, limit, tls12=transport == "python-tls12")


def fetch(url, limit=MAX_FILE):
    global _preferred
    https(url)
    first = None
    order = list(range(_preferred, len(TRANSPORTS))) + list(range(_preferred))  # last good one first
    for n, i in enumerate(order):
        if n:
            _sleep(RETRY_DELAYS[min(n, len(RETRY_DELAYS) - 1)])
        try:
            data = _attempt(TRANSPORTS[i], url, limit)
        except Exception as e:
            if not _retryable(e):
                raise
            first = first or e
            continue
        _preferred = i  # later files start with the transport that worked
        return data
    raise OSError(
        f"{first} (also failed with TLS 1.2 and with Windows' own downloader). Something on this PC or network "
        "is blocking secure downloads, often an antivirus 'HTTPS scanning' / 'web shield' feature or a proxy. "
        "Turn that off for a minute and run the updater again, or download the manual-setup zip from "
        "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest in your browser and extract it into the "
        "game folder (skip replacing your existing .ini files to keep your settings)")


def validate(m):
    if not isinstance(m, dict) or m.get("schema") not in (1, 2):
        raise ValueError("Unsupported manifest schema")
    allowed = ALLOWED if m["schema"] == 1 else ALLOWED_2
    if not isinstance(m.get("version"), str) or not re.fullmatch(r"\d+\.\d+\.\d+", m["version"]):
        raise ValueError("version must be major.minor.patch")
    if not isinstance(m.get("news"), str) or len(m["news"]) > 240 or any(c in m["news"] for c in "\r\n"):
        raise ValueError("news must be a single line of at most 240 characters")
    files = m.get("files")
    if not isinstance(files, list) or not 1 <= len(files) <= len(allowed):
        raise ValueError("Invalid file list")
    seen = set()
    for f in files:
        if not isinstance(f, dict) or f.get("name") not in allowed or f["name"] in seen:
            raise ValueError("Unapproved or duplicate filename")
        seen.add(f["name"])
        if not isinstance(f.get("sha256"), str) or not re.fullmatch(r"[0-9a-f]{64}", f["sha256"]):
            raise ValueError("Invalid SHA256")
        https(f.get("url", ""))
    return m


def on_linux():
    """Also as a Windows program in Wine or Proton (update-linux.sh)."""
    if os.name != "nt":
        return True
    try:
        import ctypes
        return hasattr(ctypes.WinDLL("ntdll"), "wine_get_version")
    except OSError:
        return False


def for_this_system(entry):
    """A file of the list with "os" is for that system only (tools/fastrel/sitefeed.py): "windows" or "linux"."""
    return entry.get("os") in (None, "linux" if on_linux() else "windows")


def game_running():
    if os.name == "nt":
        result = subprocess.run(["tasklist", "/FO", "CSV", "/NH"], check=True,
                                capture_output=True, text=True)
        names = [r[0].lower() for r in csv.reader(io.StringIO(result.stdout)) if r]
        return any(n in ("nioh3.exe", "nioh3") for n in names)
    return proc_game_running(Path("/proc"))


def proc_game_running(proc):
    # Match only a process argument whose basename is Nioh3.exe (Wine/Proton
    # keeps the Windows path in argv). A bare "nioh3" word in another
    # program's arguments (shell, editor, file manager) is not the game.
    if not proc.is_dir():
        raise RuntimeError("Cannot verify game is closed on this platform")
    for entry in proc.iterdir():
        if not entry.name.isdigit():
            continue
        try:
            args = (entry / "cmdline").read_bytes().split(b"\0")
        except (FileNotFoundError, ProcessLookupError):
            continue  # process exited
        except PermissionError:
            raise RuntimeError("Cannot inspect all processes; cannot verify game is closed")
        if any(a.replace(b"\\", b"/").rsplit(b"/", 1)[-1].lower() == b"nioh3.exe" for a in args):
            return True
    return False


def ensure_stopped():
    if game_running():
        raise RuntimeError("Close Nioh 3 before updating or rolling back")


def regular(path, root=None):
    if path.is_symlink() or (path.exists() and not path.is_file()):
        raise ValueError(f"Unsafe file: {path.name}")
    if root is not None:
        parent = path.parent
        while parent != root and root in parent.parents:
            if parent.is_symlink() or (parent.exists() and not parent.is_dir()):
                raise ValueError(f"Unsafe folder: {parent.name}")
            parent = parent.parent


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write_json(path, value):
    temp = path.with_suffix(".tmp")
    with temp.open("w", encoding="utf-8") as f:
        json.dump(value, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.replace(temp, path)


def lock_left_behind(path):
    """True when the updater that made this lock is gone (closed or killed halfway, PC switched off): it cannot take it away itself,
    and every later update would be refused."""
    if os.name == "nt":  # the one that runs has it open, and Windows deletes no open file
        try:
            path.unlink()
            return True
        except OSError:
            return False
    try:
        pid = int(path.read_text())
    except (OSError, ValueError):
        return False
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return True
    except OSError:
        pass
    return False


def removed_by_player(inst):
    """Mods the player deleted in Mod Forge: the DLL is gone and the mod is off in Nioh3Engine.ini ([Mods] Name=0, which Mod Forge
    writes with the deletion). {name: its folder}. A mod that is only missing, or new, is not one of them."""
    ini = inst.regular(layout.ENGINE_INI)
    if not ini.is_file():
        return {}
    off, section = set(), ""
    for line in ini.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        line = line.strip()
        if line.startswith("["):
            section = line.strip("[] \t").lower()
        elif section == "mods" and "=" in line and not line.startswith((";", "#")):
            key, value = (x.strip().lower() for x in line.split("=", 1))
            (off.add if value.split(";")[0].strip() == "0" else off.discard)(key)
    return {mod: dll.rsplit("/", 1)[0] + "/" for mod, dll in layout.MODULES if mod.lower() in off and not inst.regular(dll).exists()}


@contextlib.contextmanager
def locked(root):
    path = root / ".nioh3-updater.lock"
    if path.exists() and lock_left_behind(path):
        path.unlink(missing_ok=True)
    try:
        fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    except FileExistsError:
        raise RuntimeError("Another update is already running. Wait until it is done, then try again.") from None
    try:
        os.write(fd, str(os.getpid()).encode())
        yield
    finally:
        os.close(fd)
        path.unlink()


def backup_root(root):
    folder = root / "nioh3-update-backups"
    if folder.is_symlink():
        raise ValueError("Backup directory cannot be a symlink")
    folder.mkdir(exist_ok=True)
    return folder


def restore(root, backup):
    """Verify every backup before touching installed files. Repeatable after interruption."""
    inst = Install(root)
    journal = json.loads((backup / "journal.json").read_text(encoding="utf-8"))
    entries = journal["entries"]
    seen = set()
    for e in entries:
        if e["name"] not in RESTORABLE or e["name"] in seen:
            raise ValueError("Invalid backup filename")
        seen.add(e["name"])
        inst.regular(e["name"])
        if e["existed"]:
            regular(backup / e["name"])
            if digest((backup / e["name"]).read_bytes()) != e["sha256"]:
                raise ValueError("Backup integrity check failed")
    ensure_stopped()
    for e in entries:
        ensure_stopped()
        target = inst.at(e["name"])
        if e["existed"]:
            # #287: a file that already holds the backed-up bytes is left alone. The update may have stopped
            # before writing it, and it can be locked (Nioh3ModForge.exe while Mod Forge runs): replacing it
            # anyway failed the rollback too and left the journal "prepared", so every later run refused.
            if target.is_file() and digest(target.read_bytes()) == e["sha256"]:
                continue
            put(backup / e["name"], target)
        else:
            target.unlink(missing_ok=True)
    journal["state"] = "rolled-back"
    write_json(backup / "journal.json", journal)


NO_LIST = "No update list is online yet. Nothing was changed."
NO_LIST_UNDONE = "No update list is online yet. An earlier update that had stopped halfway was undone; nothing else was changed."
RESULT_FILE = "nioh3-update-result.json"  # #287: Mod Forge reads this after it ran the updater
ASIDE_GLOB = ".*.exe.*.old"


def write_result(root, result=None, error=None):
    """Leave the outcome of this run beside the mod files for Mod Forge's activity log. Never raises."""
    try:
        root = engine_layout.detect(root).engine
        value = {"ok": error is None, "time": int(time.time())}
        if result:
            value.update({k: result.get(k) for k in ("version", "changed", "from", "backup", "already_newer")})
            if result.get("no_list"):
                value.update(no_list=True, message=result["message"])
        if error is not None:
            value["error"] = str(error) or type(error).__name__
        write_json(Path(root) / RESULT_FILE, value)
    except Exception:
        pass


def replace_in_use(staged, target):
    """os.replace, but an .exe that is running (Nioh3ModForge.exe opened from the game folder) is first renamed
    aside: Windows refuses to overwrite a running image, yet allows renaming it (#287)."""
    try:
        os.replace(staged, target)
        return None
    except PermissionError:
        if target.suffix.lower() != ".exe" or not target.is_file():
            raise
    aside = target.with_name(f".{target.name}.{uuid.uuid4().hex[:8]}.old")
    os.replace(target, aside)
    try:
        os.replace(staged, target)
    except Exception:
        os.replace(aside, target)
        raise
    return aside


def clean_aside(root):
    for old in root.glob(ASIDE_GLOB):
        with contextlib.suppress(OSError):
            old.unlink()  # still running: removed on a later run
    for left in root.glob(".nioh3-update-*"):  # downloads of a run that was stopped; only called under the lock
        if left.is_dir() and not left.is_symlink():
            shutil.rmtree(left, ignore_errors=True)


def installed_version(root):
    """Read the build banner from the installed binary, never a stale log/INI."""
    inst = Install(root)
    binary = root / "Nioh3EngineFix.asi"
    if not binary.exists() and not binary.is_symlink():
        binary = inst.regular(layout.MODULE_DLL["EngineFix"])  # layout 2
    regular(binary)
    if not binary.exists():
        return None
    data = binary.read_bytes()
    versions = set(re.findall(rb"Nioh3EngineFix (\d+\.\d+\.\d+)(?:-[^\x00 ]+)? \(built ", data))
    if len(versions) > 1:
        raise ValueError("Ambiguous installed EngineFix version; update stopped")
    return next(iter(versions)).decode("ascii") if versions else None


def version_tuple(value):
    return tuple(int(part) for part in value.split("."))


def legacy_moves(root, names):
    """Layout-1 root files to move into module folders / retire, plus relocated files and retired modules, for a schema 2 update
    (same rules as install_mod).

    names: the manifest's file names. Returns (moves [(root name, module rel)], retires [root name]).
    """
    at = Install(root).at
    checked = Install(root).regular
    modules = {mod for mod, dll in layout.MODULES if dll in names or at(dll).is_file()}
    moves, retires = [], []
    for name, (module, kind) in layout.LEGACY.items():
        if module not in modules:
            continue
        old = checked(name)
        if not old.exists():
            continue
        new_rel = None if name.endswith(".asi") or name == "Nioh3CamKiProbe.dll" else layout.module_path(module, name)
        if kind == "shipped" and new_rel and new_rel not in names and not at(new_rel).is_file():
            continue  # the module still reads this root copy (DataPath falls back to the game root)
        if kind == "player" and not at(new_rel).exists():
            moves.append((name, new_rel))
        else:
            retires.append(name)
    for old_rel, new_rel in layout.RELOCATED.items():  # files that moved folder (install_mod.RELOCATED, 2.0.28: Tokoyami Watch and
        # Player Log became hidden tools in Mods/Tools): the old copy is backed up and removed once the new one is offered or present
        old = checked(old_rel)
        if (new_rel in names or at(new_rel).is_file()) and old.is_file() and old_rel not in retires:
            retires.append(old_rel)
    for rel in layout.RETIRED:  # retired modules (install_mod.RETIRED, 2.0.28: Nioh3DarkRealm): backed up, then removed
        old = checked(rel)
        if old.is_file() and rel not in retires:
            retires.append(rel)
    return moves, retires


def update(root, manifest_url=MANIFEST_URL, progress=print):
    root = Path(root).resolve(strict=True)
    inst = Install(root)
    with locked(inst.engine):
        ensure_stopped()
        backups = backup_root(inst.engine)
        clean_aside(inst.engine)
        undone = False
        for j in backups.glob("*/journal.json"):
            if json.loads(j.read_text(encoding="utf-8"))["state"] == "prepared":
                # #287: roll an interrupted update back here instead of refusing every later run.
                progress(f"Undoing an interrupted update (backup {j.parent.name})...")
                try:
                    restore(root, j.parent)
                    undone = True
                except Exception as e:
                    raise RuntimeError(f"Interrupted update {j.parent.name} could not be rolled back: {e}") from e
        progress("Checking for updates...")
        try:
            listed = fetch(manifest_url, 65536)
        except urllib.error.HTTPError as e:
            if e.code != 404:
                raise
            # Only this: the list itself is not there (before the first release that uses its address). Everything else stays an error.
            return {"version": None, "changed": 0, "backup": None, "no_list": True, "message": NO_LIST_UNDONE if undone else NO_LIST}
        m = validate(json.loads(listed))
        current = installed_version(root)
        if current and version_tuple(current) > version_tuple(m["version"]):
            progress(f"Already newer: installed {current}; public stable {m['version']}. No files changed.")
            return {"version": current, "changed": 0, "backup": None, "already_newer": True}
        progress(f"Version {m['version']}: {m['news']}")
        names = {f["name"] for f in m["files"]}
        moves, retires = legacy_moves(root, names) if m["schema"] == 2 else ([], [])
        moved_into = {dst for _, dst in moves}
        favs, old_favs = layout.carry_favorites(inst.regular, names) if m["schema"] == 2 else (None, [])
        retires += [n for n in old_favs if n not in retires]
        with tempfile.TemporaryDirectory(prefix=".nioh3-update-", dir=inst.engine) as td:
            stage = Path(td)
            changed = []
            gone = removed_by_player(inst) if m["schema"] == 2 else {}
            if gone:
                progress("Left out, because you removed them: " + ", ".join(sorted(gone)))
            for f in filter(for_this_system, m["files"]):
                if f["name"].startswith(tuple(gone.values())):
                    continue
                target = inst.regular(f["name"])
                # Existing player settings are never replaced by release defaults (nor the ones moved in below).
                # Shipped module manifest.ini files ARE updated when their bytes change.
                if layout.is_player_ini(f["name"]) and (target.exists() or f["name"] in moved_into):
                    continue
                if target.exists() and digest(target.read_bytes()) == f["sha256"]:
                    continue
                progress(f"Downloading and checking {f['name']}...")
                data = fetch(f["url"])
                if digest(data) != f["sha256"]:
                    raise ValueError(f"SHA256 mismatch: {f['name']}")
                f["staged"] = stage / uuid.uuid4().hex
                f["staged"].write_bytes(data)
                changed.append(f)
            if not changed and not moves and not retires:
                return {"version": m["version"], "changed": 0, "backup": None}
            ensure_stopped()
            progress("Backing up your current files and settings...")
            backup = backups / uuid.uuid4().hex
            backup.mkdir()
            entries = []
            # Also snapshot existing player INIs, even though we preserve them on update.
            inis = ALLOWED if m["schema"] == 1 else ALLOWED_2 | set(layout.LEGACY)
            touched = sorted({f["name"] for f in changed} | {n for n in inis if layout.is_player_ini(n) and inst.at(n).exists()}
                             | {src for src, _ in moves} | moved_into | set(retires)
                             | ({layout.FAVORITES} if favs is not None else set()))
            for name in touched:
                target = inst.regular(name)
                existed = target.exists()
                if existed:
                    (backup / name).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(target, backup / name)
                entries.append({"name": name, "existed": existed,
                                "sha256": digest((backup / name).read_bytes()) if existed else None})
            journal = {"state": "prepared", "version": m["version"], "entries": entries}
            write_json(backup / "journal.json", journal)
            try:
                progress("Installing verified files...")
                for f in changed:
                    ensure_stopped()
                    put(f["staged"], inst.at(f["name"]))
                # Writes first, removals last: a stop in between never loses a player's settings.
                for src, dst in moves:
                    ensure_stopped()
                    put(inst.at(src), inst.at(dst))
                    inst.at(src).unlink()  # moved, not copied (regression #197332)
                if favs is not None:
                    ensure_stopped()
                    (stage / "favorites").write_bytes(favs)
                    put(stage / "favorites", inst.at(layout.FAVORITES))
                for name in retires:
                    ensure_stopped()
                    inst.at(name).unlink()  # the copy stays in this backup
                journal["state"] = "installed"
                write_json(backup / "journal.json", journal)
            except Exception:
                restore(root, backup)
                raise
            return {"version": m["version"], "changed": len(changed) + len(moves) + len(retires) + (favs is not None),
                    "backup": backup.name, "from": current}


def rollback(root, backup_id):
    root = Path(root).resolve(strict=True)
    if not re.fullmatch(r"[a-f0-9]{32}", backup_id):
        raise ValueError("Invalid backup ID")
    engine = Install(root).engine
    with locked(engine):
        ensure_stopped()
        backup = backup_root(engine) / backup_id
        if backup.is_symlink():
            raise ValueError("Unsafe backup directory")
        restore(root, backup)


def steam_roots():
    roots = []
    if os.name == "nt":
        import winreg
        for hive, key, value in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"),
                                 (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    roots.append(Path(winreg.QueryValueEx(k, value)[0]))
            except OSError:
                pass
        roots.append(Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Steam")
    else:
        roots.extend((Path.home()/".steam/steam", Path.home()/".local/share/Steam"))
    return roots


def detect_game(roots=None):
    libraries = list(steam_roots() if roots is None else roots)
    for root in list(libraries):
        vdf = root / "steamapps/libraryfolders.vdf"
        if vdf.is_file():
            for value in re.findall(r'"path"\s*"([^"\r\n]+)"', vdf.read_text(encoding="utf-8", errors="replace")):
                libraries.append(Path(value.replace("\\\\", "\\")))
    found = []
    for library in libraries:
        game = library / "steamapps/common/Nioh3"
        if (game / "Nioh3.exe").is_file() and game.resolve() not in found:
            found.append(game.resolve())
    return found[0] if len(found) == 1 else None


def choose_game(explicit=None):
    # A packaged updater shipped beside the game must target that installation first.
    adjacent = Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent
    # 2.0.28: the updater lies in <game>/Nioh3Engine; that folder is also accepted where a game folder is asked for.
    game = explicit or engine_layout.find_game(adjacent) or detect_game()
    game = (engine_layout.find_game(game) or game) if game else None
    while game is None:
        answer = input("Paste the Nioh3 folder (Steam > Manage > Browse local files): ").strip().strip('"')
        if not answer:
            raise ValueError("No game folder selected")
        game = engine_layout.find_game(answer) or Path(answer)
        if not (game / "Nioh3.exe").is_file():
            print("That folder does not contain Nioh3.exe. Please try again.")
            game = None
    if not (game / "Nioh3.exe").is_file():
        raise ValueError("Selected folder does not contain Nioh3.exe")
    return game.resolve(strict=True)


def wait_stopped():
    announced = False
    while game_running():
        if not announced:
            print("Please close Nioh 3. Waiting here; the updater will continue automatically...", flush=True)
            announced = True
        time.sleep(2)


def pause():
    print("Press a key to close.", flush=True)
    if os.name == "nt" and sys.stdin.isatty():
        import msvcrt
        msvcrt.getwch()
    elif sys.stdin.isatty():
        input()


def share_data_on(dirs=()):
    """True only when the Reports tool's own ini (Mods/Tools/Reports/Nioh3Reports.ini) of a game folder in dirs says
    [Report] ShareData = 1 (the in-game 'Share data' row; off by default). Missing file, key or a bad value = off. Never raises."""
    for d in dirs:
        try:
            f = Path(engine_layout.detect(d).mods) / "Tools" / "Reports" / "Nioh3Reports.ini"
            if not f.is_file():
                continue
            section = ""
            for line in f.read_text(encoding="utf-8-sig", errors="replace").splitlines():
                t = line.split(";", 1)[0].strip()
                if t.startswith("[") and t.endswith("]"):
                    section = t[1:-1].strip().lower()
                elif section == "report" and "=" in t:
                    k, v = (x.strip() for x in t.split("=", 1))
                    if k.lower() == "sharedata":
                        return v == "1"
        except Exception:
            continue
    return False


def count_enabled(no_count=False, config=None, dirs=()):
    """Opt-in (1.8.41): counts only when the player turned on 'Share data' in the mod menu
    ([Report] ShareData = 1 in the Reports tool's ini, share_data_on).
    Then still off with --no-count or [Update] CountUpdate = 0 in the given config, else in a
    Nioh3Updater.ini next to the updater or in the game folder (any file saying 0 wins).
    Never raises: an unreadable file or a bad value means do not count."""
    if no_count or not share_data_on(dirs):
        return False
    try:
        if config is not None:
            files = [Path(config)]
        else:
            files = [Path(d) / "Nioh3Updater.ini" for d in dirs]
        for f in files:
            if f.is_file():
                settings = configparser.ConfigParser(interpolation=None)
                with f.open(encoding="utf-8-sig") as fh:
                    settings.read_file(fh)
                if not settings.getboolean("Update", "CountUpdate", fallback=True):
                    return False
        return True
    except Exception:
        return False


def manifest_url(explicit=None, config=None):
    """Explicit URL wins; an explicitly requested config must exist and be valid."""
    if explicit:
        return https(explicit)
    if config is not None:
        settings = configparser.ConfigParser(interpolation=None)
        with Path(config).open(encoding="utf-8-sig") as f:
            settings.read_file(f)
        return https(settings.get("Update", "ManifestUrl").strip())
    return MANIFEST_URL


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game-dir", type=Path)
    p.add_argument("--rollback", metavar="BACKUP_ID")
    p.add_argument("--manifest", metavar="HTTPS_URL", help="Use this HTTPS release manifest")
    p.add_argument("--config", type=Path, help="Read [Update] ManifestUrl from this INI")
    p.add_argument("--no-pause", action="store_true", help="For scripted use")
    p.add_argument("--no-count", action="store_true", help="Do not add this update to the public update count")
    p.add_argument("--self-test", action="store_true", help="Test update/rollback on generated temporary files only")
    args = p.parse_args(argv)
    try:
        if args.self_test:
            from updater_selftest import run
            run(sys.modules[__name__])
            return 0
        print("Nioh 3 Mod Updater")
        endpoint = manifest_url(args.manifest, args.config) if not args.rollback else None
        game = choose_game(args.game_dir)
        print(f"Game folder: {game}")
        wait_stopped()
        if args.rollback:
            rollback(game, args.rollback)
            print("Rollback complete. You can launch Nioh 3.")
        else:
            try:
                result = update(game, endpoint)
            except (Exception, KeyboardInterrupt) as e:
                write_result(game, error=e or "Cancelled")
                raise
            write_result(game, result)
            if result.get("no_list"):
                print(result["message"])
                return 0
            print(f"Ready: version {result['version']}; {result['changed']} files updated. You can launch Nioh 3.")
            if result['backup']:
                print(f"Backup ID: {result['backup']}")
                adjacent = Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent
                if endpoint == MANIFEST_URL and count_enabled(args.no_count, args.config, (adjacent, game)):
                    count_update(result.get("from"), result["version"])
        return 0
    except (Exception, KeyboardInterrupt) as e:
        print(f"Update stopped: {e or 'Cancelled'}", file=sys.stderr)
        return 1
    finally:
        if not args.no_pause and not args.self_test:
            pause()


if __name__ == "__main__":
    sys.exit(main())
