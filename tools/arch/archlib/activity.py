"""activity.py - Live programming, editing, building, and testing tracker across all git worktrees & OS processes.
Maps active worktrees, modified files, running compilers/test suites, and optional swarm pulse files onto
the architecture modules so the Architecture app shows live solo or swarm activity in real time."""
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

from .tree import NO_WINDOW, GitError, git

# Activity recency thresholds (seconds)
LIVE_EDIT_SECS = 180      # file edited within 3 min -> actively "editing"
RECENT_EDIT_SECS = 1800   # file edited within 30 min -> "recent"
RECENT_COMMIT_SECS = 900  # clean worktree committed within 15 min -> "committed"
REBUILD_WINDOW_SECS = 3600  # built .dll/.asi/.exe within 60 min counts as recently rebuilt
PULSE_TTL_SECS = 60       # explicit heartbeat file expires after 60 s
MAX_EVENTS = 60

PHASE_RANK = {"idle": 0, "committed": 1, "dirty": 2, "recent": 3, "editing": 4, "git": 5, "building": 6, "testing": 7}

# Process classification regexes (case-insensitive)
_TEST_RE = re.compile(
    r"(_test\.exe|\btest_[a-z0-9_]+\.py|\bpytest\b|\bunittest\b|forgecoretests|dotnet\s+test\b|"
    r"run_offline\.py|patterns_test\.py|manifest_test\.py|archive_test\.py|dump_test\.py|link_check\.bat)",
    re.IGNORECASE,
)
_BUILD_RE = re.compile(
    r"(\bziglang\b|\bzig\.exe\b|\bclang(\+\+)?(\.exe)?\b|\bcl\.exe\b|\blink\.exe\b|\blld\b|\bmsbuild\b|"
    r"dotnet\s+(build|run|publish)\b|\bbuild\.bat\b|fastrel\.py|gen_modules\.py|gen_rvas\.py)",
    re.IGNORECASE,
)
_GIT_RE = re.compile(r"\bgit(\.exe)?\"?\s+(?:-c\s+(?:\"[^\"]*\"|\S+)\s+)*(commit|merge|rebase|push|pull|fetch|worktree\s+(?!list)|checkout)\b", re.IGNORECASE)
_IGNORE_RE = re.compile(
    r"(arch\.py\b|arch-ui\.(cmd|sh)|gemini_direct\.py\b|Get-CimInstance\s+Win32_Process)",
    re.IGNORECASE,
)


def norm_path(p):
    return os.path.normcase(os.path.normpath(str(p))).replace("\\", "/")


def map_path_to_module(rel_path, modules):
    """Map a repo-relative file path to an architecture module key (or logical repo area)."""
    rp = rel_path.replace("\\", "/").lstrip("./")
    low = rp.lower()
    best_k, best_len = "", -1
    for k, m in (modules or {}).items():
        folder = (m.get("folder") or "").replace("\\", "/").strip("/")
        if not folder:
            continue
        fl = folder.lower()
        if low == fl or low.startswith(fl + "/"):
            if len(fl) > best_len:
                best_k, best_len = k, len(fl)
    if best_k:
        return best_k
    if low.startswith("mod/tools/"):
        parts = rp.split("/")
        return parts[2] if len(parts) > 2 else "Tools"
    if low.startswith("mod/"):
        parts = rp.split("/")
        return parts[1] if len(parts) > 1 else "Mods"
    if low.startswith("launcher/"):
        return "ModForge"
    if low.startswith("tools/arch/"):
        return "ArchApp"
    if low.startswith("tools/"):
        return "Tools"
    if low.startswith("release/"):
        return "Release"
    if low.startswith("docs/") or low.startswith("notes/"):
        return "Docs"
    return "Repo"


def extract_paths_from_cmd(cmdline, wt_path):
    """Extract repo-relative path fragments mentioned in a process command line."""
    out = []
    wt_norm = norm_path(wt_path)
    # Match quoted or unquoted path-like tokens
    for tok in re.findall(r'"([^"]+)"|(\S+)', cmdline or ""):
        s = (tok[0] or tok[1]).strip()
        if not s or s.startswith("-"):
            continue
        sn = norm_path(s)
        if wt_norm and sn.startswith(wt_norm + "/"):
            out.append(s.replace("\\", "/")[len(wt_norm) + 1 :])
        elif any(seg in s.replace("\\", "/").lower() for seg in ("mod/", "launcher/", "tools/", "release/")):
            m = re.search(r"((?:mod|launcher|tools|release)/[^\s\"']+)", s.replace("\\", "/"), re.IGNORECASE)
            if m:
                out.append(m.group(1))
    return out


def modules_in(cmd, exe, wt_path, modules):
    """the modules whose folders a command line, or the path of its program, names"""
    exe = exe if exe and norm_path(exe).startswith(norm_path(wt_path) + "/") else ""
    found = [map_path_to_module(r, modules) for r in extract_paths_from_cmd(f'{cmd} "{exe}"' if exe else cmd, wt_path)]
    return [m for m in dict.fromkeys(found) if m in (modules or {}) or m in ("ModForge", "ArchApp", "Release")]


def classify_process(pid, name, cmdline, worktrees, modules, age_s=0.0, anywhere=False, exe=""):
    """Pure classifier: returns an activity dict for a repo-relevant process, or None. anywhere: it belongs to worktrees[0] though it does not say so.
    exe: the full path of the program, which says more than a relative command line"""
    cmd = (cmdline or "").strip()
    if not cmd or _IGNORE_RE.search(cmd):
        return None
    cmd_norm = norm_path(cmd) + " " + norm_path(exe or ".")
    # Match longest worktree path mentioned in the command line
    wt_hit = worktrees[0] if anywhere else None
    best_len = -1
    for wt in worktrees:
        wp = norm_path(wt["path"])
        if wp and wp in cmd_norm and len(wp) > best_len:
            wt_hit, best_len = wt, len(wp)
    if not wt_hit:
        return None

    if re.fullmatch(r"git(\.exe)?", name or "", re.IGNORECASE):  # a file name behind "git log" is no test run
        if not _GIT_RE.search(cmd):
            return None
        phase = "git"
    elif _TEST_RE.search(cmd) or _TEST_RE.search(name or ""):
        phase = "testing"
    elif _BUILD_RE.search(cmd) or _BUILD_RE.search(name or ""):
        phase = "building"
    elif _GIT_RE.search(cmd):
        phase = "git"
    else:
        return None

    mods = modules_in(cmd, exe, wt_hit["path"], modules)  # none: not known, and not guessed from what else changed there

    short_cmd = re.sub(r"\s+", " ", cmd)
    if len(short_cmd) > 140:
        short_cmd = short_cmd[:137] + "..."
    return {
        "pid": int(pid),
        "name": name or "",
        "phase": phase,
        "module": mods[0] if mods else "",
        "modules": mods,
        "worktree": wt_hit["name"],
        "branch": wt_hit["branch"],
        "path": wt_hit["path"],
        "cmd": short_cmd,
        "age_s": round(max(0.0, float(age_s)), 1),
    }


def parse_worktree_list(text):
    """Parse `git worktree list --porcelain` output into [{path, name, branch, head}]."""
    out, cur = [], {}
    for line in (text or "").splitlines():
        if not line.strip():
            if cur.get("path"):
                cur.setdefault("branch", "(detached)")
                cur["name"] = Path(cur["path"]).name
                out.append(cur)
            cur = {}
            continue
        if line.startswith("worktree "):
            cur["path"] = line[9:].strip()
        elif line.startswith("HEAD "):
            cur["head"] = line[5:].strip()[:9]
        elif line.startswith("branch "):
            b = line[7:].strip()
            cur["branch"] = b[11:] if b.startswith("refs/heads/") else b
        elif line == "detached":
            cur["branch"] = "(detached)"
    if cur.get("path"):
        cur.setdefault("branch", "(detached)")
        cur["name"] = Path(cur["path"]).name
        out.append(cur)
    return out


def parse_porcelain_status(text):
    """Parse `git status --porcelain` lines -> [(code, rel_path)]."""
    out = []
    for line in (text or "").splitlines():
        if len(line) < 4:
            continue
        code = line[:2]
        rp = line[3:].strip()
        if " -> " in rp:
            rp = rp.split(" -> ", 1)[1].strip()
        if rp.startswith('"') and rp.endswith('"'):
            rp = rp[1:-1]
        if rp:
            out.append((code.strip() or "M", rp))
    return out


def _git_dir_mtime(wt_path):
    """Fast stat of worktree's git metadata (index + HEAD) to detect changes in <0.1ms."""
    p = Path(wt_path) / ".git"
    try:
        if p.is_file():
            txt = p.read_text(encoding="utf-8", errors="replace").strip()
            if txt.lower().startswith("gitdir:"):
                gd = Path(txt[7:].strip())
                if not gd.is_absolute():
                    gd = (p.parent / gd).resolve()
                p = gd
        mx = 0.0
        for sub in ("index", "HEAD", "logs/HEAD"):
            f = p / sub
            if f.exists():
                mx = max(mx, f.stat().st_mtime)
        return mx
    except OSError:
        return 0.0


def _scan_windows_processes():
    """Fast single PowerShell CIM query for build/test/git processes (hidden window)."""
    ps = (
        "$ErrorActionPreference='SilentlyContinue';"
        "$now=Get-Date;"
        "$p=Get-CimInstance Win32_Process | Where-Object { "
        "$_.CommandLine -and $_.Name -match '^(zig|clang|cl|link|lld|dotnet|msbuild|python|py|cmd|powershell|pwsh|git|node|cargo|rustc|sh|bash|.*_test)' "
        "} | ForEach-Object { "
        "$age=if($_.CreationDate){[math]::Max(0,($now-$_.CreationDate).TotalSeconds)}else{0};"
        "[PSCustomObject]@{pid=[int]$_.ProcessId;ppid=[int]$_.ParentProcessId;name=$_.Name;exe=$_.ExecutablePath;cmd=$_.CommandLine;age=[math]::Round($age,1)} "
        "};"
        "if($p){$p | ConvertTo-Json -Compress}else{'[]'}"
    )
    try:
        r = subprocess.run(
            ["powershell", "-NoProfile", "-NonInteractive", "-Command", ps],
            capture_output=True, text=True, timeout=4, creationflags=NO_WINDOW,
        )
        if r.returncode != 0 or not r.stdout.strip():
            return []
        raw = json.loads(r.stdout)
        return raw if isinstance(raw, list) else [raw]
    except Exception:
        return []


def _scan_linux_processes():
    """Fast /proc scan on Linux/macOS."""
    out = []
    proc = Path("/proc")
    if not proc.is_dir():
        return out
    now = time.time()
    for ent in proc.iterdir():
        if not ent.name.isdigit():
            continue
        try:
            cmd = (ent / "cmdline").read_bytes().replace(b"\0", b" ").decode("utf-8", "replace").strip()
            if not cmd:
                continue
            name = (ent / "comm").read_text(encoding="utf-8", errors="replace").strip()
            age = max(0.0, now - ent.stat().st_mtime)
            out.append({"pid": int(ent.name), "name": name, "cmd": cmd, "age": round(age, 1)})
        except OSError:
            continue
    return out


_SHELL_RE = re.compile(r"(sh|bash)(\.exe)?", re.IGNORECASE)


def find_jobs(raw, worktrees, modules):
    """The builds, tests and git actions in the process list. A command with only relative paths belongs to the checkout, and if need be the module,
    of what started it. One job is one entry: what a build starts itself is not one more build."""
    by_pid = {p.get("pid"): p for p in raw}

    def above(p):
        seen = {p.get("pid")}
        while True:
            q = by_pid.get(p.get("ppid"))
            if not q or q["pid"] in seen or q.get("age", 0) + 1 < p.get("age", 0):  # the last one: a number used again
                return
            seen.add(q["pid"])
            yield q
            p = q

    out = {}
    for p in raw:
        if _SHELL_RE.fullmatch(p.get("name") or ""):  # says what it will start, which is listed itself
            continue
        ups = list(above(p))
        if any(_IGNORE_RE.search(q.get("cmd") or "") for q in ups if not _SHELL_RE.fullmatch(q.get("name") or "")):  # this app's own look at git
            continue
        if any(_SUITES_RE.search(q.get("cmd") or "") for q in [p, *ups]):  # part of a test suite: read_suites and suites_from_processes
            continue
        cl = classify_process(p.get("pid", 0), p.get("name", ""), p.get("cmd", ""), worktrees, modules, p.get("age", 0.0), exe=p.get("exe") or "")
        for q in ups if not cl else ():
            cmd = norm_path(q.get("cmd") or "")
            wt = max((w for w in worktrees if w["path"] and norm_path(w["path"]) in cmd), key=lambda w: len(w["path"]), default=None)
            if wt:
                cl = classify_process(p.get("pid", 0), p.get("name", ""), p.get("cmd", ""), [wt], modules, p.get("age", 0.0), anywhere=True, exe=p.get("exe") or "")
                break
        if cl:
            for q in ups if not cl["modules"] else ():
                cl["modules"] = modules_in(q.get("cmd") or "", q.get("exe") or "", cl["path"], modules)
                if cl["modules"]:
                    cl["module"] = cl["modules"][0]
                    break
            out[p["pid"]] = (cl, ups)
    return [cl for cl, ups in out.values() if not any(q["pid"] in out and out[q["pid"]][0]["phase"] == cl["phase"] for q in ups)]


# ---------------------------------------------------------------- the test suites of a package
_SUITES_RE = re.compile(r"([A-Za-z]:[^\s\"']*[\\/])suites\.bat\s+(\S.*)", re.IGNORECASE)
SUITE_FAIL_SECS = 2 * 86400  # a failed suite stays until it runs again, at most this long
SUITE_GAP_SECS = 60          # runs of one checkout that start closer to each other belong together
SUITE_DONE_SECS = 7200       # a finished run without a failure


def alive(pid, start):
    """Is this process still the one that wrote its number down at `start`?"""
    if not pid:
        return time.time() - start < 3600
    if os.name != "nt":
        try:
            os.kill(pid, 0)
            return True
        except OSError:
            return False
    import ctypes
    from ctypes import wintypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.OpenProcess.restype = wintypes.HANDLE
    k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k.GetProcessTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
    k.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    h = k.OpenProcess(0x1000, False, pid)  # only its times and exit code
    if not h:
        return ctypes.get_last_error() == 5  # there, but not ours to ask
    try:
        t, code = [wintypes.FILETIME() for _ in range(4)], wintypes.DWORD()
        if not k.GetExitCodeProcess(h, ctypes.byref(code)) or code.value != 259 or not k.GetProcessTimes(h, *map(ctypes.byref, t)):
            return False
        born = ((t[0].dwHighDateTime << 32) + t[0].dwLowDateTime) / 1e7 - 11644473600
        return born <= start + 5  # younger: the number was given to another process
    finally:
        k.CloseHandle(h)


def read_suites(git_common_dir, now, alive=alive):
    """The runs that suites.sh writes to <git-common-dir>/arch-pulse/tests, as {worktree name: {live, start, end, done, total, failed, rows}}.
    Of two runs the later one counts for a suite, so a failure stays until that suite runs again."""
    runs = {}
    for f in (Path(git_common_dir) / "arch-pulse" / "tests").glob("*.json") if git_common_dir else ():
        try:
            d = json.loads(f.read_text(encoding="utf-8"))
            d["live"] = any(s["state"] in ("running", "waiting") for s in d["suites"]) and alive(int(d.get("pid") or 0), float(d["start"]))
            rows = []
            for s in d["suites"]:
                r = {k: s.get(k) for k in ("id", "name", "script", "state", "start", "end", "exit")}
                r["state"] = r["state"] if d["live"] else {"running": "stopped", "waiting": "not run"}.get(r["state"], r["state"])
                rows.append(r)
            d["suites"] = rows
            d["end"] = None if d["live"] else max([r["end"] or r["start"] or 0 for r in rows] + [float(d["start"])])
            runs.setdefault(str(d["worktree"]), []).append(d)
        except (OSError, ValueError, TypeError, KeyError, AttributeError):
            continue
    out = {}
    for wt, ds in runs.items():
        ds.sort(key=lambda d: d["start"])
        now_on, until = [], 0.0  # the last batch: runs that go on beside each other, or right after each other, are one
        for d in ds:
            if d["start"] > until + SUITE_GAP_SECS:
                now_on = []
            now_on.append(d)
            until = max(until, d["end"] or now)
        rows = {}
        for d in ds:
            for r in d["suites"]:
                was = rows.get(r["id"])
                if was and was["state"] == "failed" and r["state"] == "not run":  # it never came to run again
                    continue
                rows[r["id"]] = dict(r, now=any(d is x for x in now_on))
        end = None if any(d["live"] for d in now_on) else until
        rows = [r for r in rows.values() if r["now"] and (end is None or now - end < SUITE_DONE_SECS) or r["state"] == "failed" and now - (r["end"] or 0) < SUITE_FAIL_SECS]
        if rows:
            out[wt] = suite_sum(rows, now_on[0]["start"], end)
    return out


def suite_sum(rows, start, end):
    mine = [r for r in rows if r.get("now", True)]
    return dict(live=end is None, start=start, end=end, done=sum(r["state"] in ("passed", "failed") for r in mine), total=len(mine),
                failed=sum(r["state"] == "failed" for r in rows), rows=rows)


def suites_from_processes(raw, now, known):
    """For a run that writes no status: the suites.bat commands in the process list, named by the suites.sh beside it. Only what runs is known then."""
    out = {}
    for p in raw:
        m = _SUITES_RE.search(p.get("cmd") or "")
        if not m or not (p.get("name") or "").lower().startswith("cmd"):
            continue
        try:
            bat = Path(m[1] + "suites.bat").read_text(encoding="utf-8", errors="replace")
            wt = re.findall(r"^\s*cd /d \"?([^\"\r\n]+)", bat, re.IGNORECASE | re.MULTILINE)[-1].strip().replace("\\", "/").rstrip("/").rsplit("/", 1)[-1]
            sh = Path(m[1] + "suites.sh").read_text(encoding="utf-8", errors="replace")
        except (OSError, IndexError):
            continue
        if (known.get(wt) or {}).get("live"):
            continue
        same = lambda s: re.sub(r"[\"'\\/\s]+", " ", s).strip().lower()
        sid = next((i for i, s in re.findall(r"^c (\S+) (.+?) *$", sh, re.MULTILINE) if same(s) == same(m[2])), "")
        name = dict(re.findall(r"^#: *(\S+) *\| *(.+?) *$", sh, re.MULTILINE)).get(sid) or sid or Path(m[2].split()[-1]).name
        start = now - float(p.get("age") or 0)
        out.setdefault(wt, []).append(dict(id=sid or name, name=name, script=m[2].strip(), state="running", start=start, end=None, exit=None))
    done = {}
    for wt, rows in out.items():
        rows += [r for r in (known.get(wt) or {"rows": []})["rows"] if r["state"] == "failed" and r["id"] not in {x["id"] for x in rows}]
        done[wt] = dict(suite_sum(rows, min(r["start"] for r in rows if r["state"] == "running"), None), done=None, total=None)
    return done


def scan_os_processes():
    return _scan_windows_processes() if os.name == "nt" else _scan_linux_processes()


def read_pulses(git_common_dir, now):
    """Read optional explicit swarm/agent pulse JSON files in <git-common-dir>/arch-pulse/*.json."""
    out = []
    if not git_common_dir:
        return out
    d = Path(git_common_dir) / "arch-pulse"
    if not d.is_dir():
        return out
    for f in d.glob("*.json"):
        try:
            data = json.loads(f.read_text(encoding="utf-8"))
            ts = float(data.get("ts") or f.stat().st_mtime)
            if now - ts > PULSE_TTL_SECS:
                continue
            out.append({
                "worker": str(data.get("worker") or f.stem)[:48],
                "role": str(data.get("role") or "")[:48],
                "phase": str(data.get("phase") or "editing").lower(),
                "module": str(data.get("module") or ""),
                "worktree": str(data.get("worktree") or ""),
                "branch": str(data.get("branch") or ""),
                "detail": str(data.get("detail") or "")[:140],
                "age_s": round(max(0.0, now - ts), 1),
            })
        except (OSError, ValueError, TypeError):
            continue
    return out


def scan_rebuilds(wt_path, modules, now):
    """Fast os.scandir check for recently built DLL/ASI/EXE outputs inside a worktree (<3ms)."""
    out = []
    root = Path(wt_path)
    mod_dir = root / "mod"
    if not mod_dir.is_dir():
        return out
    scan_dirs = []
    try:
        for ent in os.scandir(mod_dir):
            if not ent.is_dir():
                continue
            if ent.name.lower() == "tools":
                try:
                    for tent in os.scandir(ent.path):
                        if tent.is_dir():
                            for sub in ("build", "bin"):
                                p = os.path.join(tent.path, sub)
                                if os.path.isdir(p):
                                    scan_dirs.append((p, f"mod/tools/{tent.name}/{sub}"))
                except OSError:
                    pass
                continue
            for sub in ("build", "bin"):
                p = os.path.join(ent.path, sub)
                if os.path.isdir(p):
                    scan_dirs.append((p, f"mod/{ent.name}/{sub}"))
    except OSError:
        return out

    for dpath, rel_dir in scan_dirs:
        try:
            for f in os.scandir(dpath):
                if not f.is_file():
                    continue
                low = f.name.lower()
                if not low.endswith((".dll", ".asi", ".exe")):
                    continue
                if low.endswith("_test.exe") or "harness" in low:
                    continue
                st = f.stat()
                age = max(0.0, now - st.st_mtime)
                if age <= REBUILD_WINDOW_SECS:
                    rel = f"{rel_dir}/{f.name}"
                    out.append({
                        "name": f.name,
                        "file": rel,
                        "module": map_path_to_module(rel, modules),
                        "at": time.strftime("%H:%M:%S", time.localtime(st.st_mtime)),
                        "age_s": round(age, 1),
                        "kb": round(st.st_size / 1024.0, 1),
                        "_mtime": st.st_mtime,
                    })
        except OSError:
            continue
    out.sort(key=lambda r: r["age_s"])
    return out[:12]


def build_auto_summary(mode, workers, processes, rebuilt, counts):
    """Generate a concise automated plain-English summary of files changed, rebuilt binaries, and touch times."""
    active = [w for w in workers if w.get("active")]
    dirty = [w for w in workers if w.get("files")]
    total_files = sum(w.get("file_count", len(w.get("files", []))) for w in dirty)
    latest_at = ""
    latest_age = 1e9
    for w in workers:
        for f in w.get("files", []):
            if f.get("age_s", 1e9) < latest_age:
                latest_age = f["age_s"]
                latest_at = f.get("at", "")
    for r in rebuilt:
        if r.get("age_s", 1e9) < latest_age:
            latest_age = r["age_s"]
            latest_at = r.get("at", "")

    lines = []
    for w in (active or dirty)[:6]:
        mods = ", ".join(w.get("modules", [])[:3]) or "Repo"
        fc = w.get("file_count", len(w.get("files", [])))
        rb = [r["name"] for r in w.get("rebuilt", [])[:2]]
        last_f = w["files"][0] if w.get("files") else None
        parts = [f"{w['branch']} ({w['phase']} in {mods})"]
        if fc:
            t_str = f"last touched {last_f['at']}" if last_f and last_f.get("at") else ""
            parts.append(f"{fc} file{'s' if fc != 1 else ''} changed" + (f", {t_str}" if t_str else ""))
        if rb:
            parts.append("rebuilt " + ", ".join(rb))
        if w.get("processes"):
            parts.append(f"{len(w['processes'])} running")
        lines.append(" — ".join(parts))

    if mode == "swarm":
        head = f"Swarm ({counts['active_workers']} active): {total_files} changed file{'s' if total_files != 1 else ''}, {len(rebuilt)} recently rebuilt bin{'s' if len(rebuilt) != 1 else ''}"
    elif mode == "solo":
        head = f"Solo (1 active): {total_files} changed file{'s' if total_files != 1 else ''}, {len(rebuilt)} recently rebuilt bin{'s' if len(rebuilt) != 1 else ''}"
    else:
        head = f"Idle: {total_files} uncommitted file{'s' if total_files != 1 else ''} across {len(dirty)} worktree{'s' if len(dirty) != 1 else ''}, {len(rebuilt)} recently rebuilt bin{'s' if len(rebuilt) != 1 else ''}"
    if latest_at:
        head += f" (last touched {latest_at})"
    return {
        "headline": head,
        "lines": lines,
        "changed_files": total_files,
        "rebuilt_count": len(rebuilt),
        "last_touch_at": latest_at,
        "last_touch_age_s": round(latest_age, 1) if latest_age < 1e8 else None,
    }


def one_per_name(workers):
    """Two checkouts of one job can have the same folder name on two drives: one entry, with the work of both"""
    out = {}
    for w in workers:
        was = out.get(w["name"])
        if not was:
            out[w["name"]] = dict(w)
            continue
        a, b = sorted((was, w), key=lambda x: (x["branch"] == "(detached)", x.get("latest_age_s", 1e9)))
        m = dict(a, files=sorted(a.get("files", []) + b.get("files", []), key=lambda f: f["age_s"]), rebuilt=sorted(a.get("rebuilt", []) + b.get("rebuilt", []), key=lambda r: r["age_s"]),
                 file_count=a.get("file_count", 0) + b.get("file_count", 0), modules=list(dict.fromkeys(a.get("modules", []) + b.get("modules", []))),
                 latest_age_s=min(a.get("latest_age_s", 1e9), b.get("latest_age_s", 1e9)), is_self=bool(a.get("is_self") or b.get("is_self")))
        m["phase"] = max(a.get("phase", "idle"), b.get("phase", "idle"), key=lambda p: PHASE_RANK.get(p, 0))
        out[w["name"]] = m
    return list(out.values())


def build_snapshot(workers, processes, pulses, modules, now, events=None, suites=None):
    """Pure aggregation: combine worktrees, running processes, pulses and test suites into the live UI payload."""
    by_wt = {w["name"]: dict(w, processes=[], agents=[], active=False, phase=w.get("phase", "idle")) for w in one_per_name(workers)}
    for pr in processes:
        w = by_wt.get(pr["worktree"])
        if w is not None:
            w["processes"].append(pr)
            if PHASE_RANK.get(pr["phase"], 0) > PHASE_RANK.get(w["phase"], 0):
                w["phase"] = pr["phase"]
            for m in pr.get("modules", []):
                if m not in w["modules"]:
                    w["modules"].append(m)

    # Fold optional explicit pulses into matching worktree (or standalone synthetic worker)
    for pu in pulses:
        w = by_wt.get(pu["worktree"]) if pu.get("worktree") else None
        if w is None:
            key = pu["worker"]
            w = by_wt.setdefault(key, {
                "name": key, "branch": pu.get("branch") or pu.get("role") or "swarm",
                "path": "", "head": "", "phase": "idle", "modules": [], "files": [],
                "processes": [], "last_commit": pu.get("detail", ""), "last_commit_age_s": pu["age_s"],
                "latest_age_s": pu["age_s"], "active": False, "pulse": True,
            })
        if PHASE_RANK.get(pu["phase"], 0) > PHASE_RANK.get(w["phase"], 0):
            w["phase"] = pu["phase"]
        if pu.get("module") and pu["module"] not in w["modules"]:
            w["modules"].append(pu["module"])
        if pu.get("detail"):
            w["detail"] = pu["detail"]
        w.setdefault("agents", []).append({k: pu.get(k, "") for k in ("worker", "role", "phase", "module", "detail", "age_s")})
        w["latest_age_s"] = min(w.get("latest_age_s", 1e9), pu["age_s"])

    for name, t in (suites or {}).items():
        w = by_wt.get(name)
        if w is None:
            if not t["live"]:  # its folder is gone
                continue
            w = by_wt[name] = {"name": name, "branch": "", "path": "", "head": "", "phase": "idle", "modules": [], "files": [], "processes": [],
                               "agents": [], "last_commit": "", "last_commit_age_s": 1e9, "latest_age_s": 0.0}
        w["tests"] = t
        if any(r["state"] == "running" for r in t["rows"]):
            w["phase"] = "testing"
            w["latest_age_s"] = 0.0

    # Determine active flag per worker and aggregate by_module
    by_mod = {}
    counts = {"active_workers": 0, "editing": 0, "building": 0, "testing": 0, "dirty_worktrees": 0, "hotspots": 0, "total_worktrees": len(by_wt)}
    for w in by_wt.values():
        ph = w["phase"]
        is_live = ph in ("testing", "building", "git", "editing") or bool(w["processes"]) or bool(w.get("pulse"))
        w["active"] = is_live
        if is_live:
            counts["active_workers"] += 1
        if ph == "testing":
            counts["testing"] += 1
        elif ph == "building":
            counts["building"] += 1
        elif ph == "editing":
            counts["editing"] += 1
        if w.get("files"):
            counts["dirty_worktrees"] += 1

        # Only project active or recently-dirty worktrees onto the architecture map overlay
        if not is_live and ph not in ("recent", "committed"):
            continue
        for m in w.get("modules", []):
            slot = by_mod.setdefault(m, {"module": m, "phase": "idle", "phases": [], "workers": [], "files": [], "processes": [], "collision": False})
            if PHASE_RANK.get(ph, 0) > PHASE_RANK.get(slot["phase"], 0):
                slot["phase"] = ph
            if ph not in slot["phases"]:
                slot["phases"].append(ph)
            if w["name"] not in slot["workers"]:
                slot["workers"].append(w["name"])
            for f in w.get("files", []):
                if f.get("module") == m and len(slot["files"]) < 8:
                    slot["files"].append({"file": f["file"], "code": f["code"], "age_s": f["age_s"], "worktree": w["name"]})
            for pr in w.get("processes", []):
                if m in pr.get("modules", []) and len(slot["processes"]) < 6:
                    slot["processes"].append({"pid": pr["pid"], "phase": pr["phase"], "cmd": pr["cmd"], "worktree": w["name"]})

    hotspots = []
    for m, slot in by_mod.items():
        # an agent that names no checkout may be the one in a checkout nobody has named: those two are one
        at = [by_wt[n] for n in slot["workers"]]
        loose = sum(not w.get("path") for w in at)
        named = sum(bool(w.get("path") and w.get("agents")) for w in at)
        if named + max(loose, len(at) - loose - named) >= 2 and slot["phase"] in ("editing", "building", "testing", "recent"):
            slot["collision"] = True
            hotspots.append({"module": m, "workers": list(slot["workers"]), "phase": slot["phase"]})
    counts["hotspots"] = len(hotspots)

    mode = "swarm" if counts["active_workers"] >= 2 else "solo" if counts["active_workers"] == 1 else "idle"
    ranked = sorted(
        by_wt.values(),
        key=lambda w: (-int(w["active"]), -PHASE_RANK.get(w["phase"], 0), w.get("latest_age_s", 1e9), w["name"]),
    )
    all_rebuilt = []
    for w in ranked:
        for r in w.get("rebuilt", []):
            all_rebuilt.append(dict(r, worktree=w["name"], branch=w["branch"]))
    all_rebuilt.sort(key=lambda r: r["age_s"])
    all_rebuilt = all_rebuilt[:20]
    counts["rebuilt"] = len(all_rebuilt)
    summary = build_auto_summary(mode, ranked, processes, all_rebuilt, counts)
    return {
        "at": time.strftime("%H:%M:%S", time.localtime(now)),
        "ts": round(now, 1),
        "mode": mode,
        "counts": counts,
        "summary": summary,
        "rebuilt": all_rebuilt,
        "hotspots": hotspots,
        "by_module": by_mod,
        "processes": sorted(processes, key=lambda p: (-PHASE_RANK.get(p["phase"], 0), p["age_s"])),
        "workers": ranked,
        "events": list(events or [])[:MAX_EVENTS],
    }


class Tracker:
    """Stateful live activity watcher with fast caching across 100+ worktrees and event feed generation."""

    def __init__(self, root):
        self.root = Path(root).resolve()
        self.git_common = self._find_git_common()
        self._wt_cache = {}   # path -> {mtime, checked, info}
        self._wt_list = []
        self._modules = set()
        self._wt_list_at = 0.0
        self._prev_proc = {}  # pid -> proc dict
        self._prev_files = {} # (wt_name, rel_path) -> mtime_bucket
        self.events = []      # newest first

    def _find_git_common(self):
        try:
            p = git(self.root, "rev-parse", "--git-common-dir").strip()
            gd = Path(p)
            return gd if gd.is_absolute() else (self.root / gd).resolve()
        except GitError:
            return None

    def _push_event(self, now, phase, text, module="", worktree=""):
        self.events.insert(0, {
            "at": time.strftime("%H:%M:%S", time.localtime(now)),
            "ts": round(now, 1),
            "phase": phase,
            "module": module,
            "worktree": worktree,
            "text": text,
        })
        if len(self.events) > MAX_EVENTS:
            del self.events[MAX_EVENTS:]

    def _refresh_worktree_list(self, now):
        if self._wt_list and now - self._wt_list_at < 8.0:
            return self._wt_list
        try:
            raw = git(self.root, "worktree", "list", "--porcelain")
            self._wt_list = [w for w in parse_worktree_list(raw) if Path(w["path"]).is_dir()]
        except GitError:
            self._wt_list = [{"path": str(self.root), "name": self.root.name, "branch": "HEAD", "head": ""}]
        self._wt_list_at = now
        return self._wt_list

    def _inspect_worktree(self, wt, modules, now, force=False):
        wp = wt["path"]
        gm = _git_dir_mtime(wp)
        cached = self._wt_cache.get(wp)
        is_self = norm_path(wp) == norm_path(self.root)
        # Re-scan if forced, never scanned, git metadata changed, or periodically for active/self worktrees
        ttl = 3.0 if (is_self or (cached and cached["info"].get("phase") in ("editing", "recent", "dirty", "committed"))) else 45.0
        if cached and not force and cached["mtime"] == gm and now - cached["checked"] < ttl:
            # Refresh relative ages cleanly without shelling out to git
            info = dict(cached["info"])
            info["files"] = [dict(f, age_s=round(max(0.0, now - f["_mtime"]), 1)) for f in info.get("_raw_files", [])]
            info["rebuilt"] = [dict(r, age_s=round(max(0.0, now - r["_mtime"]), 1)) for r in info.get("_raw_rebuilt", [])]
            if info.get("_commit_ts"):
                info["last_commit_age_s"] = round(max(0.0, now - info["_commit_ts"]), 1)
            return self._recompute_wt_phase(info)

        files_raw = []
        mods = []
        try:
            st = git(wp, "status", "--porcelain", "--untracked-files=normal")
            for code, rp in parse_porcelain_status(st):
                fp = Path(wp) / rp
                try:
                    at = fp
                    while not at.exists() and at != at.parent:  # deleted: the time its folder changed, not "now" at every look
                        at = at.parent
                    mt = at.stat().st_mtime
                except OSError:
                    mt = 0.0
                mk = map_path_to_module(rp, modules)
                files_raw.append({
                    "file": rp, "code": code, "module": mk, "_mtime": mt,
                    "at": time.strftime("%H:%M:%S", time.localtime(mt)),
                    "age_s": round(max(0.0, now - mt), 1),
                })
                if mk not in mods:
                    mods.append(mk)
        except GitError:
            pass

        rebuilt_raw = scan_rebuilds(wp, modules, now)
        for r in rebuilt_raw:
            if r["module"] not in mods:
                mods.append(r["module"])

        commit_ts, commit_msg = 0.0, ""
        try:
            lg = git(wp, "log", "-1", "--format=%ct|%s").strip()
            if "|" in lg:
                ts_s, commit_msg = lg.split("|", 1)
                commit_ts = float(ts_s) if ts_s.isdigit() else 0.0
        except GitError:
            pass

        # If clean but committed recently, grab changed modules from HEAD commit so recent work lights up too!
        if not mods and commit_ts and now - commit_ts <= RECENT_COMMIT_SECS:
            try:
                cf = git(wp, "diff-tree", "--no-commit-id", "--name-only", "-r", "HEAD")
                for rp in cf.splitlines():
                    mk = map_path_to_module(rp.strip(), modules)
                    if mk not in mods:
                        mods.append(mk)
            except GitError:
                pass

        files_raw.sort(key=lambda f: f["age_s"])
        info = {
            "name": wt["name"],
            "branch": wt["branch"],
            "path": wp,
            "head": wt.get("head", ""),
            "is_self": is_self,
            "modules": mods[:8],
            "files": [{k: v for k, v in f.items() if k != "_mtime"} for f in files_raw[:16]],
            "rebuilt": [{k: v for k, v in r.items() if k != "_mtime"} for r in rebuilt_raw[:8]],
            "file_count": len(files_raw),
            "last_commit": commit_msg[:96],
            "last_commit_at": time.strftime("%H:%M:%S", time.localtime(commit_ts)) if commit_ts else "",
            "last_commit_age_s": round(max(0.0, now - commit_ts), 1) if commit_ts else 1e9,
            "_commit_ts": commit_ts,
            "_raw_files": files_raw[:16],
            "_raw_rebuilt": rebuilt_raw[:8],
        }
        info = self._recompute_wt_phase(info)
        self._wt_cache[wp] = {"mtime": gm, "checked": now, "info": info}
        return info

    @staticmethod
    def _recompute_wt_phase(info):
        files = info.get("files", [])
        min_file_age = min((f["age_s"] for f in files), default=1e9)
        commit_age = info.get("last_commit_age_s", 1e9)
        if files and min_file_age <= LIVE_EDIT_SECS:
            phase = "editing"
        elif files and min_file_age <= RECENT_EDIT_SECS:
            phase = "recent"
        elif files:
            phase = "dirty"
        elif commit_age <= RECENT_COMMIT_SECS:
            phase = "committed"
        else:
            phase = "idle"
        info["phase"] = phase
        info["latest_age_s"] = round(min(min_file_age, commit_age), 1)
        return info

    def poll(self, modules):
        now = time.time()
        if set(modules) != self._modules:  # the first look can come before the sources are read
            self._modules = set(modules)
            self._wt_cache.clear()
        wts = self._refresh_worktree_list(now)
        raw_procs = scan_os_processes()

        # First quick pass: know which worktrees have live processes pointing into them
        proc_wt_paths = set()
        for p in raw_procs:
            cn = norm_path(p.get("cmd", ""))
            for wt in wts:
                if norm_path(wt["path"]) in cn:
                    proc_wt_paths.add(wt["path"])

        # Inspect worktrees (prioritizing self, process-active, recently modified git metadata)
        wt_order = sorted(
            wts,
            key=lambda w: (
                norm_path(w["path"]) != norm_path(self.root),
                w["path"] not in proc_wt_paths,
                -_git_dir_mtime(w["path"]),
            ),
        )
        # Inspect top 10 most-recently-touched worktrees in parallel (<1.5s even with 200+ historical worktrees!)
        hot_wts = []
        cold_wts = []
        for i, wt in enumerate(wt_order):
            force = wt["path"] in proc_wt_paths
            if i < 10 or force or wt["path"] in self._wt_cache:
                hot_wts.append((wt, force))
            else:
                cold_wts.append(wt)

        workers = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            futs = [pool.submit(self._inspect_worktree, wt, modules, now, force) for wt, force in hot_wts]
            for fut in futs:
                info = fut.result()
                workers.append({k: v for k, v in info.items() if not k.startswith("_")})
        for wt in cold_wts:
            workers.append({
                "name": wt["name"], "branch": wt["branch"], "path": wt["path"], "head": wt.get("head", ""),
                "is_self": False, "phase": "idle", "modules": [], "files": [], "rebuilt": [], "file_count": 0,
                "last_commit": "", "last_commit_at": "", "last_commit_age_s": 1e9, "latest_age_s": 1e9,
            })

        # Classify running OS processes against enriched worktrees
        procs = find_jobs(raw_procs, workers, modules)

        # Record live process start/finish events
        cur_pids = {p["pid"]: p for p in procs}
        for pid, p in cur_pids.items():
            if pid not in self._prev_proc:
                verb = "Tests started" if p["phase"] == "testing" else "Build started" if p["phase"] == "building" else "Git action"
                self._push_event(now, p["phase"], f"{verb}: {p['module'] or 'whole package'} ({p['worktree']})", p["module"], p["worktree"])
        for pid, old in self._prev_proc.items():
            if pid not in cur_pids:
                verb = "Tests finished" if old["phase"] == "testing" else "Build finished" if old["phase"] == "building" else "Git finished"
                self._push_event(now, old["phase"], f"{verb}: {old['module'] or 'whole package'} ({old['worktree']})", old["module"], old["worktree"])
        self._prev_proc = cur_pids

        # Record newly edited files (within LIVE_EDIT_SECS)
        for w in workers:
            if w["phase"] != "editing":
                continue
            for f in w.get("files", [])[:6]:
                if f["age_s"] > LIVE_EDIT_SECS:
                    continue
                fkey = (w["name"], f["file"])
                bucket = int(now - f["age_s"]) // 10
                if self._prev_files.get(fkey) != bucket:
                    if fkey in self._prev_files or self._prev_files:
                        self._push_event(now, "editing", f"Edited {f['file']} ({w['branch']})", f["module"], w["name"])
                    self._prev_files[fkey] = bucket

        pulses = read_pulses(self.git_common, now)
        suites = read_suites(self.git_common, now)
        suites.update(suites_from_processes(raw_procs, now, suites))
        return build_snapshot(workers, procs, pulses, modules, now, self.events, suites)
