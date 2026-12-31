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
    r"(--selftest\b|[a-z0-9_]+_test\.(?:exe|py|c|cpp)\b|\btest_[a-z0-9_]+\.py|\brun_[a-z0-9_]*tests?\.py|\bpytest\b|\bunittest\b|"
    r"forgecoretests|dotnet\s+test\b|run_offline\.py|patterns_test\.py|manifest_test\.py|archive_test\.py|dump_test\.py|link_check\.bat)",
    re.IGNORECASE,
)
_BUILD_RE = re.compile(
    r"(\bziglang\b|\bzig\.exe\b|\bclang(\+\+)?(\.exe)?\b|\bcl\.exe\b|\bcsc(\.exe)?\b|\blink\.exe\b|\blld\b|\bmsbuild\b|"
    r"dotnet\s+(build|run|publish)\b|\bbuild\.(?:bat|ps1|sh)\b|fastrel\.py|gen_modules\.py|gen_rvas\.py)",
    re.IGNORECASE,
)
_GIT_RE = re.compile(r"\bgit(\.exe)?\"?\s+(?:-c\s+(?:\"[^\"]*\"|\S+)\s+)*(commit|merge|rebase|push|pull|fetch|worktree\s+(?!list)|checkout)\b", re.IGNORECASE)
_IGNORE_RE = re.compile(
    r"(arch\.py\b|arch-ui\.(cmd|sh)|gemini_direct\.py\b|Get-CimInstance\s+Win32_Process)",
    re.IGNORECASE,
)


def norm_path(p):
    return os.path.normcase(os.path.normpath(str(p))).replace("\\", "/")


_TOOLCHAIN_RE = re.compile(r'["\']?[A-Za-z]:[^"\'\r\n]*?[\\/]tools[\\/]msvc[\\/][^"\'\s]+["\']?', re.IGNORECASE)
_AGENT_PATTERNS = (
    ("Gemini", re.compile(r"\b(antigravity|gemini|language_server_windows)\b", re.IGNORECASE)),
    ("Claude", re.compile(r"\bclaude(\.exe|-code)?\b", re.IGNORECASE)),
    ("Codex", re.compile(r"\bcodex(\.exe)?\b", re.IGNORECASE)),
    ("Cursor", re.compile(r"\bcursor(\.exe)?\b", re.IGNORECASE)),
)
_TARGET_SEG_RE = re.compile(r"(?:^|/)(?:mod|launcher|release|tools/(?:arch|fastrel|updater|setup|hooks))/", re.IGNORECASE)
_CODE_BUILD_EXT = (".c", ".cpp", ".h", ".hpp", ".inc", ".asm", ".rc", ".cs", ".xaml", ".axaml", ".csproj", ".bat", ".ps1", ".ini", ".json")


def detect_agent(proc_chain):
    """Identify the AI agent or IDE runner hosting a process chain (Gemini, Claude, Codex, Cursor, or '')."""
    for p in proc_chain or ():
        blob = " ".join(str(p.get(k) or "") for k in ("name", "exe", "cmd"))
        for label, rx in _AGENT_PATTERNS:
            if rx.search(blob):
                return label
    return ""


def _pick_worktree(cmd, exe, worktrees):
    """Choose the worktree a command actually targets, ignoring shared toolchain scripts like tools/msvc/setup_x64.bat."""
    clean_cmd = _TOOLCHAIN_RE.sub(" ", cmd or "")
    exe_norm = norm_path(exe) if exe else ""
    cmd_norm = norm_path(clean_cmd)
    best, best_score = None, (-1, -1)
    for wt in worktrees or ():
        wp = norm_path(wt.get("path") or "")
        if not wp:
            continue
        in_exe = bool(exe_norm and (exe_norm == wp or exe_norm.startswith(wp + "/")))
        pos = cmd_norm.rfind(wp)
        if not in_exe and pos < 0:
            continue
        after = cmd_norm[pos + len(wp) + 1 : pos + len(wp) + 40] if pos >= 0 else ""
        has_target = bool(_TARGET_SEG_RE.search(after))
        score = (2 if in_exe else 1 if has_target else 0, len(wp))
        if score > best_score:
            best, best_score = wt, score
    return best


def map_path_to_layer(rel_path, modules):
    """Map a repo-relative path to its architectural independence layer."""
    rp = (rel_path or "").replace("\\", "/").lstrip("./")
    low = rp.lower()
    if low.startswith("tools/setup/") or low.startswith("release/install") or low.startswith("release/stage_layout2") or low.startswith("release/full_install"):
        return "Installer"
    if low.startswith("launcher/"):
        return "Mod Manager"
    if low.startswith("tools/updater/"):
        return "Updater"
    if low.startswith("mod/shared/") or low.startswith("mod/settings/") or low == "release/gen_modules.py":
        return "Contracts"
    if low.startswith("mod/n3engine/"):
        return "Core"
    if low.startswith("mod/tools/"):
        return "Tools"
    if low.startswith("mod/"):
        return "Mods"
    if low.startswith("tools/arch/") or low.startswith("tools/fastrel/") or low.startswith("tools/hooks/"):
        return "Guards"
    if low.startswith("release/"):
        return "Release"
    return "Repo"


def map_path_to_module(rel_path, modules):
    """Map a repo-relative file path to an architecture module key (or logical repo area)."""
    rp = rel_path.replace("\\", "/").lstrip("./")
    low = rp.lower()
    # Historic offline Menu test harnesses living under mod/Nioh3EngineFix/tests/ belong to Menu, not EngineFix
    if low.startswith("mod/nioh3enginefix/tests/") and "menu" in low.rsplit("/", 1)[-1]:
        return "Menu"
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
    if low == "mod/training" or low.startswith("mod/training/"):
        return "Training" if "Training" in (modules or {}) else "Training"
    if low.startswith("mod/tools/"):
        parts = rp.split("/")
        return parts[2] if len(parts) > 2 else "Tools"
    if low.startswith("mod/"):
        parts = rp.split("/")
        if len(parts) > 1:
            seg = parts[1].lower()
            for k in (modules or {}):
                if k.lower() == seg:
                    return k
            return parts[1]
        return "Mods"
    if low.startswith("launcher/"):
        return "ModForge"
    if low.startswith("tools/updater/"):
        return "Updater"
    if low.startswith("tools/setup/"):
        return "Installer"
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


def format_proc_label(name, cmd, phase):
    """Short human-readable label for a running build/test/git command (shown directly in Live UI)."""
    c = (cmd or "").strip()
    if "--selftest" in c.lower():
        return "Nioh3ModForge.exe --selftest"
    m_menu = re.search(r"(?:run_)?(menu_[A-Za-z0-9_]+)\.(?:py|exe|cpp)", c, re.IGNORECASE)
    if m_menu:
        return f"Offline menu test ({m_menu.group(1)})"
    m = re.search(r"([A-Za-z0-9_.-]+(?:_test\.(?:exe|py|c|cpp)|test_[A-Za-z0-9_]+\.py|run_[A-Za-z0-9_]*tests?\.py|manifest_test\.py|patterns_test\.py|link_check\.bat))", c, re.IGNORECASE)
    if m:
        return m.group(1)
    m = re.search(r"([A-Za-z0-9_.-]+[/\\]build\.(?:bat|ps1|sh)|gen_modules\.py|gen_rvas\.py|fastrel\.py)", c, re.IGNORECASE)
    if m:
        return m.group(1).replace("\\", "/")
    if re.search(r"\bcsc(\.exe)?\b", c, re.IGNORECASE) or re.fullmatch(r"csc(\.exe)?", name or "", re.IGNORECASE):
        out_m = re.search(r"/out:[^\s\"]*[/\\]([^\s\"]+)", c, re.IGNORECASE)
        return f"csc.exe → {out_m.group(1)}" if out_m else "csc.exe (C# build)"
    m = re.search(r"\bdotnet\s+(build|test|publish)\b", c, re.IGNORECASE)
    if m:
        return f"dotnet {m.group(1)}"
    m = re.search(r"\bgit(?:\.exe)?\"?\s+(?:-c\s+(?:\"[^\"]*\"|\S+)\s+)*(commit|merge|rebase|push|pull|fetch|checkout)\b", c, re.IGNORECASE)
    if m:
        return f"git {m.group(1)}"
    if phase == "testing":
        m = re.search(r"\b(pytest|unittest)\b(?:\s+[^\s]+){0,2}", c, re.IGNORECASE)
        if m:
            return m.group(0)[:48]
    return (name or phase).strip()


def classify_process(pid, name, cmdline, worktrees, modules, age_s=0.0, anywhere=False, exe=""):
    """Pure classifier: returns an activity dict for a repo-relevant process, or None. anywhere: it belongs to worktrees[0] though it does not say so.
    exe: the full path of the program, which says more than a relative command line"""
    cmd = (cmdline or "").strip()
    if not cmd or _IGNORE_RE.search(cmd):
        return None
    # Match target worktree (ignoring shared tools/msvc/setup_x64.bat toolchain paths)
    wt_hit = worktrees[0] if anywhere else _pick_worktree(cmd, exe, worktrees)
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
        "label": format_proc_label(name, cmd, phase),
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
        "$_.CommandLine -and $_.Name -match '^(zig|clang|cl|csc|link|lld|dotnet|msbuild|python|py|cmd|powershell|pwsh|git|node|cargo|rustc|sh|bash|Nioh3ModForge|antigravity|gemini|claude|codex|cursor|language_server|.*_test)' "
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
            wt = _pick_worktree(q.get("cmd") or "", q.get("exe") or "", worktrees)
            if wt:
                cl = classify_process(p.get("pid", 0), p.get("name", ""), p.get("cmd", ""), [wt], modules, p.get("age", 0.0), anywhere=True, exe=p.get("exe") or "")
                break
        if cl:
            cl["agent"] = detect_agent([p, *ups])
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
            scan_dirs.append((ent.path, f"mod/{ent.name}"))
            for sub in ("build", "bin", "bin/Common"):
                p = os.path.join(ent.path, sub)
                if os.path.isdir(p):
                    scan_dirs.append((p, f"mod/{ent.name}/{sub}"))
    except OSError:
        return out
    for rel_sub in ("launcher/shrine/out", "tools/updater/dist", "tools/setup/dist", "release/dist/forge-app"):
        p = root / rel_sub
        if p.is_dir():
            scan_dirs.append((str(p), rel_sub))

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


def read_reasons(git_common):
    """Read optional agent-authored plain-English human reasons (<git-common>/arch-reasons.json)."""
    if not git_common:
        return {}
    p = Path(git_common) / "arch-reasons.json"
    if not p.is_file():
        return {}
    try:
        data = json.loads(p.read_text(encoding="utf-8", errors="replace"))
        return data if isinstance(data, dict) else {}
    except Exception:
        return {}


def _reason_from_notes(reasons, wt_name, module):
    """Look up an explicit human-written (why, again) note for (worktree, module)."""
    if not isinstance(reasons, dict):
        return "", ""
    # Support both {worktrees: {wt: {items: {mod: {why, again}}}}} and {items: {mod: {why, again}}}
    wt_block = (reasons.get("worktrees") or {}).get(wt_name) or reasons
    items = wt_block.get("items") if isinstance(wt_block, dict) else None
    if not isinstance(items, dict):
        return "", ""
    hit = items.get(module)
    if not isinstance(hit, dict):
        for k, v in items.items():
            if k.lower() == (module or "").lower() and isinstance(v, dict):
                hit = v
                break
    if isinstance(hit, dict):
        return str(hit.get("why") or "").strip(), str(hit.get("again") or "").strip()
    return "", ""


def _why_touched(rel_paths, module, reasons=None, wt_name=""):
    """Plain-English human reason (why, again) for why a module was touched."""
    n_why, n_again = _reason_from_notes(reasons, wt_name, module)
    if n_why:
        return n_why, n_again
    if not rel_paths:
        return "", ""
    lows = [p.replace("\\", "/").lower() for p in rel_paths]
    is_test = lambda l: "/tests/" in l or "/test/" in l or l.endswith(("tests.cs", "test.py", "_test.c", "_test.cpp")) or "/test_" in l
    is_manifest = lambda l: l.endswith("manifest.ini")
    is_src = lambda l: l.endswith((".c", ".cpp", ".h", ".hpp", ".cs", ".xaml", ".axaml", ".py", ".html", ".js")) and not is_test(l)
    has_man = any(is_manifest(l) for l in lows)
    has_tst = any(is_test(l) for l in lows)
    has_src = any(is_src(l) for l in lows)
    if all(is_manifest(l) for l in lows):
        return "Updated its menu name or order only", "No rebuild needed — instant next launch"
    if all(is_test(l) for l in lows):
        return "Updated automated checks to match the changes", "No game or mod rebuild needed"
    if any(l.startswith(("mod/shared/", "mod/settings/")) for l in lows):
        return "Changed a shared contract that multiple mods talk through", "Rare — only when adding a new shared tool ability"
    if module == "ModForge":
        if has_src:
            return "Changed Mod Forge's own UI or sorting behavior", "Only when Mod Forge itself gets a feature or fix"
        return "Updated Mod Forge's tests or settings data", "No launcher code change needed"
    if module == "ArchApp":
        return "Improved the Architecture App Live View", "Doesn't touch the game or any mods"
    if has_src and has_man:
        return "Updated this mod's in-game menu text or code", "Isolated — only this mod rebuilds, never touches others"
    if has_src:
        return "Changed this mod's own in-game behavior or text", "Isolated — only this mod rebuilds"
    if has_man:
        return "Updated this mod's manifest and config", "No C++ rebuild needed"
    return "Updated config or supporting files", "Isolated to this folder"


def _why_rebuilt(mod, by_mod, committed_by_mod, any_manifest, reasons=None, wt_name=""):
    """Plain-English human reason (why, again) for why a binary was rebuilt."""
    n_why, n_again = _reason_from_notes(reasons, wt_name, mod)
    if n_why:
        return n_why, n_again
    slot = by_mod.get(mod) or committed_by_mod.get(mod)
    if slot and slot.get("why"):
        return slot.get("why", ""), slot.get("again", "")
    if mod == "ModForge" and any_manifest:
        return "Refreshed Mod Forge's built-in fallback list for renamed mods", "Only when a mod is renamed or added"
    return "Rebuilt from an earlier task in the last hour", "Only rebuilds when its own code changes"


def _why_proc(proc, by_mod, committed_by_mod, reasons=None, wt_name=""):
    """Plain-English human reason (why, again) for why a build or test is running."""
    phase = proc.get("phase") or ""
    mod = proc.get("module") or ""
    n_why, n_again = _reason_from_notes(reasons, wt_name, mod)
    slot = by_mod.get(mod) or committed_by_mod.get(mod)
    w = n_why or (slot or {}).get("why") or ""
    if phase == "testing":
        return (f"Making sure nothing broke after: {w}" if w else f"Running safety checks for {mod or 'the repo'}"), n_again
    if phase == "building":
        return (f"Compiling updated binary because: {w}" if w else f"Compiling {mod or 'target'}"), n_again
    if phase == "git":
        return "Saving and syncing the verified changes", ""
    return "", ""


def compute_worker_impact(worker, modules, links=None, reasons=None):
    """Auto-calculate Task vs Impact summary for one worktree/worker:
    files touched (by module & layer), compiled/rebuilt vs pending rebuild, and downstream architectural blast radius."""
    files = worker.get("files") or []
    committed_files = worker.get("committed_files") or []
    recent_commit_files = worker.get("recent_commit_files") or committed_files
    rebuilt = worker.get("rebuilt") or []
    procs = worker.get("processes") or []
    agents = worker.get("agents") or []
    wt_name = worker.get("name") or ""

    # Stated Task (intent)
    agent_name = worker.get("agent") or (agents[0].get("worker") if agents else "") or ""
    pulse_detail = worker.get("detail") or (agents[0].get("detail") if agents else "") or ""
    branch = worker.get("branch") or wt_name
    commit = worker.get("last_commit") or ""
    task_title = pulse_detail or (f"{branch}: {commit}" if commit and branch and branch != "(detached)" else commit or branch)

    # Files touched grouped by module & layer (uncommitted; or latest HEAD commit when clean & recently committed)
    by_mod = {}
    by_mod_paths = {}
    touched_layers = []
    min_code_age_by_mod = {}
    for f in files:
        rp = f.get("file") or ""
        mk = f.get("module") or map_path_to_module(rp, modules)
        lay = map_path_to_layer(rp, modules)
        if lay not in touched_layers:
            touched_layers.append(lay)
        slot = by_mod.setdefault(mk, {"module": mk, "layer": lay, "count": 0, "files": [], "why": "", "again": ""})
        slot["count"] += 1
        by_mod_paths.setdefault(mk, []).append(rp)
        if len(slot["files"]) < 6:
            slot["files"].append(rp.rsplit("/", 1)[-1])
        low = rp.lower()
        if low.endswith(_CODE_BUILD_EXT) and "/tests/" not in low and "/test/" not in low:
            age = float(f.get("age_s", 1e9))
            if age < min_code_age_by_mod.get(mk, 1e9):
                min_code_age_by_mod[mk] = age
    for mk, slot in by_mod.items():
        slot["why"], slot["again"] = _why_touched(by_mod_paths.get(mk, []), mk, reasons, wt_name)

    committed_by_mod = {}
    committed_paths = {}
    for rp in committed_files:
        mk = map_path_to_module(rp, modules)
        lay = map_path_to_layer(rp, modules)
        slot = committed_by_mod.setdefault(mk, {"module": mk, "layer": lay, "count": 0, "files": [], "why": "", "again": ""})
        slot["count"] += 1
        committed_paths.setdefault(mk, []).append(rp)
        if len(slot["files"]) < 6:
            slot["files"].append(rp.rsplit("/", 1)[-1])
    for mk, slot in committed_by_mod.items():
        slot["why"], slot["again"] = _why_touched(committed_paths.get(mk, []), mk, reasons, wt_name)

    recent_by_mod = {}
    recent_paths = {}
    for rp in recent_commit_files:
        mk = map_path_to_module(rp, modules)
        lay = map_path_to_layer(rp, modules)
        slot = recent_by_mod.setdefault(mk, {"module": mk, "layer": lay, "count": 0, "files": [], "why": "", "again": ""})
        slot["count"] += 1
        recent_paths.setdefault(mk, []).append(rp)
        if len(slot["files"]) < 6:
            slot["files"].append(rp.rsplit("/", 1)[-1])
    for mk, slot in recent_by_mod.items():
        slot["why"], slot["again"] = _why_touched(recent_paths.get(mk, []), mk, reasons, wt_name)
    any_manifest = any(p.lower().endswith("manifest.ini") for ps in list(by_mod_paths.values()) + list(recent_paths.values()) for p in ps)

    # Compiled / Rebuilt vs Needs Rebuild
    rebuilt_by_mod = {}
    for r in rebuilt:
        mk = r.get("module") or map_path_to_module(r.get("file", ""), modules)
        age = float(r.get("age_s", 1e9))
        if age < rebuilt_by_mod.get(mk, 1e9):
            rebuilt_by_mod[mk] = age
        lay = map_path_to_layer(r.get("file", ""), modules)
        if lay not in touched_layers:
            touched_layers.append(lay)

    running_mods = []
    for pr in procs:
        for m in pr.get("modules") or ():
            if m not in running_mods:
                running_mods.append(m)

    needs_rebuild = []
    for mk, src_age in min_code_age_by_mod.items():
        if mk in ("Docs", "Repo", "ArchApp", "Tools", "Release"):
            continue
        rb_age = rebuilt_by_mod.get(mk)
        # Source edited more recently than the last build output (or never built in this worktree)
        if rb_age is None or src_age + 2.0 < rb_age:
            needs_rebuild.append(mk)

    # Affected downstream modules & layers via live architecture link graph
    touched_set = set(by_mod.keys()) | set(worker.get("modules") or ())
    downstream = []
    affected_layers = list(touched_layers)
    shared_touched = any((f.get("file") or "").replace("\\", "/").lower().startswith(("mod/shared/", "mod/settings/")) for f in files)
    if links:
        for lk in links:
            dst, src = lk.get("to") or "", lk.get("from") or ""
            if dst in touched_set and src and src not in touched_set and src != "(shared code)":
                if src not in downstream:
                    downstream.append(src)
                    m_info = (modules or {}).get(src) or {}
                    rl = {"core": "Core", "tool": "Tools", "mod": "Mods"}.get(m_info.get("role"), "Mods")
                    if rl not in affected_layers:
                        affected_layers.append(rl)

    # Architectural scope classification
    mod_count = len(by_mod) or len(worker.get("modules") or ())
    if shared_touched or len(affected_layers) >= 2 or (downstream and any(l in ("Core", "Tools", "Contracts") for l in touched_layers)):
        scope = "Cross-layer"
    elif mod_count >= 2 or downstream:
        scope = "Multi-module"
    else:
        scope = "Focused"

    # Concise plain-English verdict
    bits = []
    if files:
        bits.append(f"{worker.get('file_count', len(files))} file{'s' if worker.get('file_count', len(files)) != 1 else ''} in {', '.join(list(by_mod)[:3])}")
    if rebuilt:
        bits.append(f"{len(rebuilt)} rebuilt ({', '.join(r['name'] for r in rebuilt[:2])})")
    if needs_rebuild:
        bits.append(f"needs rebuild: {', '.join(needs_rebuild[:3])}")
    if shared_touched:
        bits.append("shared contract touched")
    if downstream:
        bits.append(f"affects {len(downstream)} downstream ({', '.join(downstream[:3])}{'...' if len(downstream) > 3 else ''})")
    verdict = f"{scope}: " + ("; ".join(bits) if bits else "no uncommitted edits")

    rebuilt_out = []
    for r in rebuilt[:6]:
        rw, ra = _why_rebuilt(r["module"], by_mod, recent_by_mod, any_manifest, reasons, wt_name)
        rebuilt_out.append({
            "name": r["name"], "module": r["module"], "kb": r.get("kb", 0),
            "at": r.get("at", ""), "age_s": r.get("age_s", 0),
            "why": rw, "again": ra,
        })
    running_why = {}
    for pr in procs:
        pw, pa = _why_proc(pr, by_mod, recent_by_mod, reasons, wt_name)
        running_why[str(pr.get("pid", ""))] = {"why": pw, "again": pa}

    return {
        "task": {"title": task_title, "agent": agent_name, "branch": branch, "commit": commit},
        "touched": {
            "count": worker.get("file_count", len(files)),
            "by_module": list(by_mod.values()),
            "committed_by_module": list(committed_by_mod.values()),
            "layers": touched_layers,
        },
        "compiled": {
            "rebuilt": rebuilt_out,
            "needs_rebuild": needs_rebuild[:8],
            "running": running_mods[:6],
            "running_why": running_why,
        },
        "affected": {
            "downstream": downstream[:12],
            "downstream_count": len(downstream),
            "shared_contract": shared_touched,
            "layers": affected_layers,
            "scope": scope,
            "verdict": verdict,
        },
    }


def build_snapshot(workers, processes, pulses, modules, now, events=None, suites=None, links=None, reasons=None):
    """Pure aggregation: combine worktrees, running processes, pulses and test suites into the live UI payload."""
    by_wt = {w["name"]: dict(w, processes=[], agents=[], active=False, agent=w.get("agent", ""), phase=w.get("phase", "idle")) for w in one_per_name(workers)}
    for pr in processes:
        w = by_wt.get(pr["worktree"])
        if w is not None:
            w["processes"].append(pr)
            if pr.get("agent") and not w.get("agent"):
                w["agent"] = pr["agent"]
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
        # clean already-committed worktrees (e.g. try173 after ff-merge) cannot collide with active edits
        at = [by_wt[n] for n in slot["workers"] if by_wt[n].get("active") or by_wt[n].get("phase") == "recent"]
        loose = sum(not w.get("path") for w in at)
        named = sum(bool(w.get("path") and w.get("agents")) for w in at)
        if named + max(loose, len(at) - loose - named) >= 2 and slot["phase"] in ("editing", "building", "testing", "recent"):
            slot["collision"] = True
            hotspots.append({"module": m, "workers": [w["name"] for w in at], "phase": slot["phase"]})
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
    for w in ranked:
        if w["active"] or w.get("files") or w.get("rebuilt") or w.get("phase") in ("recent", "committed"):
            w["impact"] = compute_worker_impact(w, modules, links, reasons=reasons)
    summary = build_auto_summary(mode, ranked, processes, all_rebuilt, counts)
    summary["impacts"] = [dict(name=w["name"], phase=w["phase"], active=w["active"], **w["impact"]) for w in ranked if w.get("impact")][:8]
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

        # Grab changed files from latest HEAD commit + all commits in the rebuild window so every rebuilt binary shows its real reason
        committed_files = []
        recent_commit_files = []
        if commit_ts and now - commit_ts <= REBUILD_WINDOW_SECS:
            try:
                cf = git(wp, "diff-tree", "--no-commit-id", "--name-only", "-r", "HEAD")
                for rp in cf.splitlines():
                    rp = rp.strip()
                    if not rp:
                        continue
                    committed_files.append(rp)
                    if not files_raw:
                        mk = map_path_to_module(rp, modules)
                        if mk not in mods:
                            mods.append(mk)
            except GitError:
                pass
            try:
                since_s = str(int(max(0, now - REBUILD_WINDOW_SECS - 300)))
                rf = git(wp, "log", f"--since=@{since_s}", "--name-only", "--pretty=format:")
                seen_r = set()
                for rp in rf.splitlines():
                    rp = rp.strip()
                    if rp and rp not in seen_r:
                        seen_r.add(rp)
                        recent_commit_files.append(rp)
            except GitError:
                recent_commit_files = list(committed_files)

        files_raw.sort(key=lambda f: f["age_s"])
        info = {
            "name": wt["name"],
            "branch": wt["branch"],
            "path": wp,
            "head": wt.get("head", ""),
            "is_self": is_self,
            "modules": mods[:8],
            "files": [{k: v for k, v in f.items() if k != "_mtime"} for f in files_raw[:16]],
            "committed_files": committed_files[:24],
            "recent_commit_files": recent_commit_files[:80],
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

    def poll(self, modules, links=None):
        now = time.time()
        if set(modules) != self._modules:  # the first look can come before the sources are read
            self._modules = set(modules)
            self._wt_cache.clear()
        wts = self._refresh_worktree_list(now)
        raw_procs = scan_os_processes()

        # First quick pass: know which worktrees have live processes pointing into them
        proc_wt_paths = set()
        for p in raw_procs:
            wt = _pick_worktree(p.get("cmd", ""), p.get("exe", ""), wts)
            if wt:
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
                lbl = p.get("label") or p["module"] or "whole package"
                self._push_event(now, p["phase"], f"{verb}: {lbl} ({p['module'] or p['worktree']})", p["module"], p["worktree"])
        for pid, old in self._prev_proc.items():
            if pid not in cur_pids:
                verb = "Tests finished" if old["phase"] == "testing" else "Build finished" if old["phase"] == "building" else "Git finished"
                lbl = old.get("label") or old["module"] or "whole package"
                self._push_event(now, old["phase"], f"{verb}: {lbl} ({old['module'] or old['worktree']})", old["module"], old["worktree"])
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
        reasons = read_reasons(self.git_common)
        suites = read_suites(self.git_common, now)
        suites.update(suites_from_processes(raw_procs, now, suites))
        return build_snapshot(workers, procs, pulses, modules, now, self.events, suites, links=links, reasons=reasons)
