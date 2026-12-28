"""runtime.py - real, zero-prediction runtime capture for Nioh 3 (Core.dll + Nioh3Engine.log) and Mod Forge.

Nothing here predicts or fakes links:
- Game runtime reads `<Nioh3Engine>/Nioh3Runtime.json` written by Core.dll (triggered on demand via
  `Nioh3Runtime.trigger` while Nioh3.exe is running), enriched with real boot timestamps & warnings from
  `<Nioh3Engine>/Nioh3Engine.log`. If `Nioh3Runtime.json` has not been written yet, falls back strictly to
  parsing the final real session in `Nioh3Engine.log`.
- Mod Forge runtime reads the live `Nioh3ModForge.exe` process, `<Nioh3Engine>/Nioh3Engine.ini` ([Mods]
  switches), `<Nioh3Engine>/shrine-activity.log`, and the real installed Layout 2 folder inventory.
- Static vs Runtime diff compares captured runtime modules & edges against the static `arch.py` graph.
"""
import configparser
import datetime
import json
import os
import re
import subprocess
import time
from pathlib import Path

from .tree import NO_WINDOW

_TS_RE = re.compile(r"^\[(\d{2}):(\d{2}):(\d{2})\.(\d{3})\]\s+\[([^\]]+)\]\[([^\]]+)\]\[([^\]]+)\]\s+(.*)$")
_SVC_PUB_RE = re.compile(r"^Core:\s+service\s+'([^']+)'\s+v(\d+)\s+\((\d+)\s+bytes\)\s+published\s+by\s+(\S+)")
_SVC_REF_RE = re.compile(r"^Core:\s+service\s+'([^']+)'\s+(acquired|released)\s+by\s+(\S+)\s+->\s+(\d+)")
_TICK_ADD_RE = re.compile(r"^Core:\s+tick:\s+(\S+)\s+order\s+(-?\d+)\s+->\s+handle\s+(\d+)")
_TICK_PUMP_RE = re.compile(r"^Core:\s+tick:\s+pump\s+call\s+\+([0-9A-Fa-f]+)\s+chained")
_HOOK_OWN_RE = re.compile(r"^Core:\s+hook\s+site\s+\+([0-9A-Fa-f]+)\s+\((\d+)\s+bytes\)\s+owned\s+by\s+(\S+)")
_LIVE_FLIP_RE = re.compile(r"^Core:\s+live:\s+\[Mods\]\s+([^=]+)=([01])\s*\(([^)]*)\)")
_LOAD_TOOL_RE = re.compile(r"^Loader:\s+tool\s+(\S+)\s+loaded(?:\s+\+\s+init\s+\((-?\d+)\))?")
_LOAD_MOD_RE = re.compile(r"^Loader:\s+([A-Za-z0-9_.-]+)\s+loaded(?:\s+\+\s+init)?\s*\((-?\d+)\)")
_LOAD_PLUG_RE = re.compile(r"^Loader:\s+plugins\\([^:]+):\s+(.*)$")
_PID_RE = re.compile(r"\(pid\s+(\d+)\)")


def _ts_to_ms(h, m, s, ms):
    return ((int(h) * 60 + int(m)) * 60 + int(s)) * 1000 + int(ms)


def _scrub_home(text):
    """Avoid leaking local OS usernames in UI/log snippets."""
    if not text:
        return text
    home = str(Path.home())
    if home and len(home) > 4:
        text = re.sub(re.escape(home), "~", text, flags=re.IGNORECASE)
    return text


def find_engine_dir(explicit=None):
    """Locate the real installed Nioh3Engine directory on this machine (or None)."""
    candidates = []
    if explicit:
        candidates.append(Path(explicit))
    env = os.environ.get("NIOH3_ENGINE_DIR")
    if env:
        candidates.append(Path(env))
    if os.name == "nt":
        pf86 = os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
        pf = os.environ.get("ProgramFiles", r"C:\Program Files")
        steam_roots = [Path(pf86) / "Steam", Path(pf) / "Steam"]
        # Also inspect Steam's libraryfolders.vdf for secondary drives
        for sr in list(steam_roots):
            vdf = sr / "steamapps" / "libraryfolders.vdf"
            if vdf.is_file():
                try:
                    for m in re.finditer(r'"path"\s+"([^"]+)"', vdf.read_text(encoding="utf-8", errors="replace")):
                        lib = Path(m.group(1).replace("\\\\", "\\"))
                        if lib not in steam_roots:
                            steam_roots.append(lib)
                except OSError:
                    pass
        for sr in steam_roots:
            game = sr / "steamapps" / "common" / "Nioh3"
            candidates.append(game / "Nioh3Engine")
            candidates.append(game)
    for c in candidates:
        if c.is_dir() and (
            (c / "Nioh3Runtime.json").is_file()
            or (c / "Nioh3Engine.log").is_file()
            or (c / "Nioh3Engine.ini").is_file()
            or (c / "Mods").is_dir()
        ):
            return c
    return None


def probe_processes():
    """Real OS process snapshot for Nioh3.exe and Nioh3ModForge.exe (or Linux Shrine). Zero subprocesses on Windows."""
    out = {"game": None, "forge": None}
    if os.name == "nt":
        try:
            import ctypes
            from ctypes import wintypes

            TH32CS_SNAPPROCESS = 0x00000002
            PROCESS_QUERY_LIMITED_INFORMATION = 0x1000

            class PROCESSENTRY32W(ctypes.Structure):
                _fields_ = [
                    ("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD),
                    ("th32ProcessID", wintypes.DWORD), ("th32DefaultHeapID", ctypes.c_size_t),
                    ("th32ModuleID", wintypes.DWORD), ("cntThreads", wintypes.DWORD),
                    ("th32ParentProcessID", wintypes.DWORD), ("pcPriClassBase", wintypes.LONG),
                    ("dwFlags", wintypes.DWORD), ("szExeFile", wintypes.WCHAR * 260),
                ]

            class PROCESS_MEMORY_COUNTERS(ctypes.Structure):
                _fields_ = [
                    ("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD),
                    ("PeakWorkingSetSize", ctypes.c_size_t), ("WorkingSetSize", ctypes.c_size_t),
                    ("QuotaPeakPagedPoolUsage", ctypes.c_size_t), ("QuotaPagedPoolUsage", ctypes.c_size_t),
                    ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t), ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                    ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t),
                ]

            k32 = ctypes.windll.kernel32
            psapi = ctypes.windll.psapi
            snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
            if snap and snap != wintypes.HANDLE(-1).value:
                try:
                    pe = PROCESSENTRY32W()
                    pe.dwSize = ctypes.sizeof(pe)
                    ok = k32.Process32FirstW(snap, ctypes.byref(pe))
                    while ok:
                        name = pe.szExeFile
                        low = name.lower()
                        if low in ("nioh3.exe", "nioh3modforge.exe", "nioh3modforge.avalonia.exe"):
                            pid = int(pe.th32ProcessID)
                            ram_mb, cpu_s, exe = 0.0, 0.0, ""
                            h = k32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
                            if h:
                                try:
                                    pmc = PROCESS_MEMORY_COUNTERS()
                                    pmc.cb = ctypes.sizeof(pmc)
                                    if psapi.GetProcessMemoryInfo(h, ctypes.byref(pmc), pmc.cb):
                                        ram_mb = round(pmc.WorkingSetSize / (1024 * 1024), 1)
                                    ft_c, ft_e, ft_k, ft_u = wintypes.FILETIME(), wintypes.FILETIME(), wintypes.FILETIME(), wintypes.FILETIME()
                                    if k32.GetProcessTimes(h, ctypes.byref(ft_c), ctypes.byref(ft_e), ctypes.byref(ft_k), ctypes.byref(ft_u)):
                                        kt = (ft_k.dwHighDateTime << 32) | ft_k.dwLowDateTime
                                        ut = (ft_u.dwHighDateTime << 32) | ft_u.dwLowDateTime
                                        cpu_s = round((kt + ut) / 1e7, 2)
                                    buf = ctypes.create_unicode_buffer(512)
                                    sz = wintypes.DWORD(512)
                                    if k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(sz)):
                                        exe = _scrub_home(buf.value)
                                finally:
                                    k32.CloseHandle(h)
                            info = {"running": True, "pid": pid, "name": name, "exe": exe, "ram_mb": ram_mb, "cpu_s": cpu_s}
                            if low == "nioh3.exe":
                                out["game"] = info
                            else:
                                out["forge"] = info
                        ok = k32.Process32NextW(snap, ctypes.byref(pe))
                finally:
                    k32.CloseHandle(snap)
        except Exception:
            pass
    else:
        proc = Path("/proc")
        if proc.is_dir():
            for d in proc.iterdir():
                if not d.name.isdigit():
                    continue
                try:
                    cmd = (d / "cmdline").read_bytes().replace(b"\x00", b" ").decode("utf-8", "replace")
                except OSError:
                    continue
                low = cmd.lower()
                if "nioh3.exe" in low and out["game"] is None:
                    out["game"] = {"running": True, "pid": int(d.name), "name": "Nioh3.exe", "exe": "", "ram_mb": 0.0, "cpu_s": 0.0}
                elif ("shrine_web.py" in low or "nioh3modforge" in low) and out["forge"] is None:
                    out["forge"] = {"running": True, "pid": int(d.name), "name": "ModForge/Shrine", "exe": "", "ram_mb": 0.0, "cpu_s": 0.0}
    return out


def trigger_game_recapture(engine_dir, timeout=1.6):
    """Ask a running Core.dll to write a fresh Nioh3Runtime.json immediately via Nioh3Runtime.trigger."""
    if not engine_dir:
        return False
    snap = Path(engine_dir) / "Nioh3Runtime.json"
    trig = Path(engine_dir) / "Nioh3Runtime.trigger"
    before = snap.stat().st_mtime_ns if snap.is_file() else 0
    try:
        trig.write_text(str(time.time()), encoding="utf-8")
    except OSError:
        return False
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if snap.is_file():
            try:
                if snap.stat().st_mtime_ns > before:
                    return True
            except OSError:
                pass
        time.sleep(0.08)
    try:
        if trig.is_file():
            trig.unlink()
    except OSError:
        pass
    return False


def parse_engine_log(log_path, max_bytes=2 * 1024 * 1024):
    """Parse ONLY the final real session from Nioh3Engine.log (from the last 'Core v4: services ready')."""
    p = Path(log_path)
    if not p.is_file():
        return None
    try:
        size = p.stat().st_size
        mtime = p.stat().st_mtime
        with p.open("rb") as f:
            if size > max_bytes:
                f.seek(size - max_bytes)
                f.readline()
            data = f.read().decode("utf-8", errors="replace")
    except OSError:
        return None

    lines = data.splitlines()
    start_idx = 0
    for i, ln in enumerate(lines):
        if "Core v4: services ready" in ln:
            start_idx = i
    session = lines[start_idx:]
    if not session:
        return None

    t0_ms = None
    pid = 0
    modules = {}
    services = {}
    ticks = {}
    hooks = []
    seen_hooks = set()
    live_flips = []
    timeline = []
    warnings = []
    tick_state = 0

    for ln in session:
        m = _TS_RE.match(ln)
        if not m:
            continue
        hh, mm, ss, ms, mod_tag, lvl, area, body = m.groups()
        cur_ms = _ts_to_ms(hh, mm, ss, ms)
        if t0_ms is None:
            t0_ms = cur_ms
        rel_ms = cur_ms - t0_ms
        if rel_ms < 0:
            rel_ms += 24 * 3600 * 1000
        ts_str = f"{hh}:{mm}:{ss}.{ms}"

        if not pid:
            pm = _PID_RE.search(body)
            if pm:
                pid = int(pm.group(1))

        if lvl in ("warn", "err", "error") and len(warnings) < 80:
            warnings.append({"at": ts_str, "ms": rel_ms, "level": lvl, "mod": mod_tag, "text": _scrub_home(body)})

        if "Core v4: services ready" in body:
            timeline.append({"ms": rel_ms, "at": ts_str, "kind": "core", "name": "Core", "detail": "Core v4 services ready"})
            modules.setdefault("Core", {"name": "Core", "kind": "core", "state": "loaded", "version": "", "file": "Common\\Core.dll", "live_flag": -1, "fault_code": 0})
            continue

        sm = _SVC_PUB_RE.match(body)
        if sm:
            sname, ver, sz, owner = sm.groups()
            key = sname.lower()
            srow = services.setdefault(key, {"name": sname, "owner": owner, "version": int(ver), "size": int(sz), "watched": False, "acquired_by": [], "called_by": []})
            srow["owner"] = owner
            srow["version"] = int(ver)
            srow["size"] = int(sz)
            continue

        rm = _SVC_REF_RE.match(body)
        if rm:
            sname, action, user, _refs = rm.groups()
            key = sname.lower()
            srow = services.setdefault(key, {"name": sname, "owner": "", "version": 0, "size": 0, "watched": False, "acquired_by": [], "called_by": []})
            if action == "acquired":
                if user not in srow["acquired_by"]:
                    srow["acquired_by"].append(user)
            elif action == "released" and user in srow["acquired_by"]:
                srow["acquired_by"].remove(user)
            continue

        tm = _TICK_ADD_RE.match(body)
        if tm:
            owner, order, handle = tm.groups()
            ticks[int(handle)] = {"handle": int(handle), "order": int(order), "owner": owner, "active": True, "faulted": False, "calls": 0}
            continue

        if _TICK_PUMP_RE.match(body):
            tick_state = 1
            rva = _TICK_PUMP_RE.match(body).group(1).upper()
            timeline.append({"ms": rel_ms, "at": ts_str, "kind": "hook", "name": "Core.Tick", "detail": f"Game pump chained at +0x{rva}"})
            continue

        hm = _HOOK_OWN_RE.match(body)
        if hm:
            rva, hlen, owner = hm.groups()
            hk = (rva.upper(), int(hlen), owner)
            if hk not in seen_hooks:
                seen_hooks.add(hk)
                hooks.append({"rva": f"+0x{rva.upper()}", "len": int(hlen), "owner": owner})
            continue

        fm = _LIVE_FLIP_RE.match(body)
        if fm:
            mod_name, val, why = fm.groups()
            live_flips.append({"at": ts_str, "ms": rel_ms, "mod": mod_name.strip(), "value": int(val), "why": why.strip()})
            continue

        lt = _LOAD_TOOL_RE.match(body)
        if lt:
            name, rc = lt.groups()
            modules[name] = {"name": name, "kind": "tool", "state": "loaded", "version": "", "file": "", "live_flag": -1, "fault_code": 0}
            timeline.append({"ms": rel_ms, "at": ts_str, "kind": "tool", "name": name, "detail": f"Tool loaded (init={rc or 'ok'})"})
            continue

        lm = _LOAD_MOD_RE.match(body)
        if lm:
            name, rc = lm.groups()
            if name.lower() not in ("plugins", "manifest", "layout", "single", "tool"):
                modules[name] = {"name": name, "kind": "mod", "state": "loaded", "version": "", "file": "", "live_flag": 1, "fault_code": 0}
                timeline.append({"ms": rel_ms, "at": ts_str, "kind": "mod", "name": name, "detail": f"Mod loaded (init={rc})"})
            continue

        lp = _LOAD_PLUG_RE.match(body)
        if lp:
            pname, detail = lp.groups()
            st = "failed" if ("false" in detail.lower() or "unload" in detail.lower() or "fail" in detail.lower()) else "loaded"
            modules[pname] = {"name": pname, "kind": "plugin", "state": st, "version": "", "file": f"plugins\\{pname}", "live_flag": -1, "fault_code": 0}
            timeline.append({"ms": rel_ms, "at": ts_str, "kind": "plugin", "name": pname, "detail": _scrub_home(detail)})

    return {
        "log_mtime": mtime,
        "log_size": size,
        "pid": pid,
        "tick_state": tick_state,
        "modules": list(modules.values()),
        "services": sorted(services.values(), key=lambda s: s["name"]),
        "ticks": sorted(ticks.values(), key=lambda t: (t["order"], t["owner"], t["handle"])),
        "hooks": hooks,
        "live_flips": live_flips[-40:],
        "timeline": timeline[:120],
        "warnings": warnings,
    }


def _extract_edges(services):
    """Build real captured runtime edges from service owner + acquired_by + called_by."""
    edges = []
    seen = set()
    for sv in services:
        owner = sv.get("owner") or ""
        sname = sv.get("name") or ""
        if not owner or not sname:
            continue
        for u in sv.get("acquired_by") or []:
            if not u or u.lower() == owner.lower():
                continue
            k = (u.lower(), owner.lower(), sname.lower(), "acquire")
            if k not in seen:
                seen.add(k)
                edges.append({"from": u, "to": owner, "service": sname, "mode": "acquire"})
        for u in sv.get("called_by") or []:
            if not u or u.lower() == owner.lower():
                continue
            k = (u.lower(), owner.lower(), sname.lower(), "get")
            if k not in seen:
                seen.add(k)
                edges.append({"from": u, "to": owner, "service": sname, "mode": "get"})
    return edges


def capture_game(engine_dir, procs, force=False):
    """Capture real game runtime from Core's Nioh3Runtime.json + Nioh3Engine.log."""
    game_proc = (procs or {}).get("game")
    triggered = False
    if force and game_proc and engine_dir:
        triggered = trigger_game_recapture(engine_dir)

    snap_path = Path(engine_dir) / "Nioh3Runtime.json" if engine_dir else None
    log_path = Path(engine_dir) / "Nioh3Engine.log" if engine_dir else None
    log_data = parse_engine_log(log_path) if log_path else None

    snap = None
    snap_mtime = 0.0
    if snap_path and snap_path.is_file():
        try:
            snap = json.loads(snap_path.read_text(encoding="utf-8", errors="replace"))
            snap_mtime = snap_path.stat().st_mtime
        except (OSError, ValueError):
            snap = None

    if snap:
        live = bool(game_proc and int(snap.get("pid") or 0) == int(game_proc.get("pid") or -1) and not snap.get("exiting"))
        services = snap.get("services") or []
        return {
            "mode": "live" if live else "snapshot",
            "label": f"Live engine capture (PID {snap.get('pid')})" if live else "Last engine capture (Nioh3Runtime.json)",
            "triggered_live": triggered,
            "process": game_proc,
            "captured_utc": snap.get("captured_utc") or datetime.datetime.fromtimestamp(snap_mtime, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "captured_at": snap_mtime,
            "pid": int(snap.get("pid") or 0),
            "uptime_ms": int(snap.get("uptime_ms") or 0),
            "ini_generation": int(snap.get("ini_generation") or 0),
            "tick_state": int(snap.get("tick_state") or 0),
            "exiting": bool(snap.get("exiting")),
            "modules": snap.get("modules") or [],
            "services": services,
            "edges": _extract_edges(services),
            "hooks": snap.get("hooks") or [],
            "ticks": snap.get("ticks") or [],
            "combos": snap.get("combos") or [],
            "ctx": snap.get("ctx") or {},
            "live_flags": snap.get("live_flags") or {},
            "timeline": (log_data or {}).get("timeline") or [],
            "live_flips": (log_data or {}).get("live_flips") or [],
            "warnings": (log_data or {}).get("warnings") or [],
            "source_file": _scrub_home(str(snap_path)),
        }

    if log_data:
        services = log_data["services"]
        return {
            "mode": "log",
            "label": "Last session log capture (Nioh3Engine.log)",
            "triggered_live": False,
            "process": game_proc,
            "captured_utc": datetime.datetime.fromtimestamp(log_data["log_mtime"], datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "captured_at": log_data["log_mtime"],
            "pid": log_data["pid"],
            "uptime_ms": log_data["timeline"][-1]["ms"] if log_data["timeline"] else 0,
            "ini_generation": len(log_data["live_flips"]),
            "tick_state": log_data["tick_state"],
            "exiting": not bool(game_proc),
            "modules": log_data["modules"],
            "services": services,
            "edges": _extract_edges(services),
            "hooks": log_data["hooks"],
            "ticks": log_data["ticks"],
            "combos": [],
            "ctx": {},
            "live_flags": {},
            "timeline": log_data["timeline"],
            "live_flips": log_data["live_flips"],
            "warnings": log_data["warnings"],
            "source_file": _scrub_home(str(log_path)),
        }

    return {
        "mode": "none",
        "label": "No game runtime capture found yet",
        "triggered_live": False,
        "process": game_proc,
        "captured_utc": "",
        "captured_at": 0,
        "pid": 0,
        "uptime_ms": 0,
        "ini_generation": 0,
        "tick_state": 0,
        "exiting": False,
        "modules": [],
        "services": [],
        "edges": [],
        "hooks": [],
        "ticks": [],
        "combos": [],
        "ctx": {},
        "live_flags": {},
        "timeline": [],
        "live_flips": [],
        "warnings": [],
        "source_file": "",
    }


def _scan_dir_modules(base_dir, kind):
    rows = []
    if not base_dir.is_dir():
        return rows
    for sub in sorted(base_dir.iterdir(), key=lambda p: p.name.lower()):
        if not sub.is_dir():
            continue
        if kind == "mod" and sub.name.lower() == "tools":
            continue
        dlls = [f for f in sub.iterdir() if f.is_file() and f.suffix.lower() in (".dll", ".asi")]
        mani = sub / "manifest.ini"
        if not dlls and not mani.is_file():
            continue
        main_bin = dlls[0] if dlls else None
        rows.append({
            "name": sub.name,
            "kind": kind,
            "dll": main_bin.name if main_bin else "",
            "size": main_bin.stat().st_size if main_bin else 0,
            "mtime": main_bin.stat().st_mtime if main_bin else (mani.stat().st_mtime if mani.is_file() else 0),
            "has_manifest": mani.is_file(),
        })
    return rows


def capture_forge(engine_dir, procs):
    """Capture real Mod Forge runtime: process, live Nioh3Engine.ini [Mods] switches, installed Layout 2 tree, and activity log."""
    forge_proc = (procs or {}).get("forge")
    switches = []
    ini_mtime = 0.0
    ini_path = Path(engine_dir) / "Nioh3Engine.ini" if engine_dir else None
    if ini_path and ini_path.is_file():
        try:
            ini_mtime = ini_path.stat().st_mtime
            cp = configparser.ConfigParser(interpolation=None, strict=False)
            cp.optionxform = str
            cp.read_string(ini_path.read_text(encoding="utf-8-sig", errors="replace"))
            if cp.has_section("Mods"):
                for k, v in cp.items("Mods"):
                    val = 1 if str(v).strip().lower() in ("1", "true", "on", "yes") else 0
                    switches.append({"name": k.strip(), "on": bool(val), "raw": str(v).strip()})
            switches.sort(key=lambda x: x["name"].lower())
        except (OSError, configparser.Error):
            pass

    installed = {"tools": [], "mods": [], "performance": [], "plugins": [], "proxies": []}
    if engine_dir:
        ed = Path(engine_dir)
        installed["tools"] = _scan_dir_modules(ed / "Mods" / "Tools", "tool")
        installed["mods"] = _scan_dir_modules(ed / "Mods", "mod")
        installed["performance"] = _scan_dir_modules(ed / "Performance", "performance")
        plug_dir = ed / "plugins"
        if plug_dir.is_dir():
            for f in sorted(plug_dir.iterdir(), key=lambda p: p.name.lower()):
                if f.is_file() and f.suffix.lower() in (".dll", ".asi"):
                    installed["plugins"].append({"name": f.stem, "kind": "plugin", "dll": f.name, "size": f.stat().st_size, "mtime": f.stat().st_mtime, "has_manifest": False})
        game_root = ed.parent if ed.name.lower() == "nioh3engine" else ed
        for proxy in ("dinput8.dll", "dxgi.dll", "version.dll", "Nioh3Engine.asi"):
            pf = game_root / proxy
            if pf.is_file():
                installed["proxies"].append({"name": proxy, "size": pf.stat().st_size, "mtime": pf.stat().st_mtime})

    activity_lines = []
    act_mtime = 0.0
    if engine_dir:
        act = Path(engine_dir) / "shrine-activity.log"
        if act.is_file():
            try:
                act_mtime = act.stat().st_mtime
                raw_lines = act.read_text(encoding="utf-8", errors="replace").splitlines()
                activity_lines = [_scrub_home(x) for x in raw_lines[-40:] if x.strip()]
            except OSError:
                pass

    return {
        "mode": "live" if forge_proc else ("disk" if engine_dir else "none"),
        "label": f"Mod Forge LIVE (PID {forge_proc['pid']})" if forge_proc else ("Mod Forge idle · live install & switches captured" if engine_dir else "No Nioh 3 install folder found"),
        "process": forge_proc,
        "engine_dir": _scrub_home(str(engine_dir)) if engine_dir else "",
        "ini_mtime": ini_mtime,
        "switches": switches,
        "switches_on": sum(1 for s in switches if s["on"]),
        "switches_off": sum(1 for s in switches if not s["on"]),
        "installed": installed,
        "activity_mtime": act_mtime,
        "activity_log": activity_lines,
    }


def compute_diff(static_cur, game_cap):
    """Compare real captured runtime modules & service edges against the static arch.py graph (zero guesses)."""
    out = {"verified": [], "dormant": [], "runtime_only": [], "third_party": [], "faults": []}
    if not game_cap or game_cap.get("mode") == "none":
        return out

    # Real runtime faults & warnings
    for m in game_cap.get("modules") or []:
        if m.get("state") in ("failed", "faulted"):
            out["faults"].append({
                "kind": "module",
                "name": m.get("name") or "?",
                "detail": f"State: {m.get('state')} (code 0x{int(m.get('fault_code') or 0):X})",
            })
    for t in game_cap.get("ticks") or []:
        if t.get("faulted"):
            out["faults"].append({
                "kind": "tick",
                "name": t.get("owner") or "?",
                "detail": f"Tick handle {t.get('handle')} (order {t.get('order')}) faulted and was disabled",
            })

    if not static_cur:
        return out

    # Map lower-case module name -> canonical static name
    static_mods = {}
    for mk, m in (static_cur.modules or {}).items():
        static_mods[mk.lower()] = mk
        if m.get("name"):
            static_mods[str(m["name"]).lower()] = mk

    # Identify runtime-loaded modules not present in the static repo (e.g. third-party DLL/ASI plugins)
    loaded_canonical = set()
    for rm in game_cap.get("modules") or []:
        rn = str(rm.get("name") or "")
        low = rn.lower()
        stem = Path(rn).stem.lower()
        canon = static_mods.get(low) or static_mods.get(stem)
        if canon:
            if rm.get("state") == "loaded":
                loaded_canonical.add(canon)
        elif rn:
            out["third_party"].append({
                "name": rn,
                "kind": rm.get("kind") or "plugin",
                "state": rm.get("state") or "unknown",
                "file": rm.get("file") or "",
            })

    # Static service edges: (from_canon, to_canon, svc_lower)
    static_svc_edges = {}
    for l in (static_cur.links or []):
        if l.get("kind") != "service":
            continue
        a, b, nm = l.get("from"), l.get("to"), str(l.get("name") or "").lower()
        if a and b and nm and a != b:
            static_svc_edges[(a.lower(), b.lower(), nm)] = {"from": a, "to": b, "service": l.get("name")}

    # Runtime captured edges
    rt_keys = set()
    for e in game_cap.get("edges") or []:
        fa = static_mods.get(str(e["from"]).lower()) or e["from"]
        tb = static_mods.get(str(e["to"]).lower()) or e["to"]
        svc = str(e["service"]).lower()
        k = (fa.lower(), tb.lower(), svc)
        rt_keys.add(k)
        row = {"from": fa, "to": tb, "service": e["service"], "mode": e["mode"]}
        if k in static_svc_edges:
            out["verified"].append(row)
        else:
            out["runtime_only"].append(row)

    for k, row in sorted(static_svc_edges.items()):
        if k not in rt_keys and row["from"] in loaded_canonical and row["to"] in loaded_canonical:
            out["dormant"].append(row)

    out["verified"].sort(key=lambda r: (r["from"].lower(), r["to"].lower(), r["service"].lower()))
    out["runtime_only"].sort(key=lambda r: (r["from"].lower(), r["to"].lower(), r["service"].lower()))
    return out


def capture_all(root, static_cur=None, target="all", engine_dir=None, prev=None):
    """Run a real runtime capture for target ('all' | 'game' | 'forge') and return the full JSON payload."""
    ed = find_engine_dir(engine_dir)
    procs = probe_processes()
    prev = prev or {}
    game = capture_game(ed, procs, force=(target in ("all", "game"))) if target in ("all", "game") or not prev.get("game") else prev["game"]
    forge = capture_forge(ed, procs) if target in ("all", "forge") or not prev.get("forge") else prev["forge"]
    diff = compute_diff(static_cur, game)
    return {
        "captured_at": time.time(),
        "captured_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "target": target,
        "engine_dir": _scrub_home(str(ed)) if ed else "",
        "game": game,
        "forge": forge,
        "diff": diff,
    }
