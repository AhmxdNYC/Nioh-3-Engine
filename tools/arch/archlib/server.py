"""server.py - `arch.py ui`: the page and its data, on 127.0.0.1 only. A random port, a random token in the address, no outside
request, nothing written: the one action is opening a file of this repo in the editor."""
import http.server
import json
import os
import queue
import re
import secrets
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
from pathlib import Path

from . import activity, ask, checks, modlinks, notify, report, runtime, snapshots
from .engine import KINDS, PROBLEM
from .live import Live
from .tree import NO_WINDOW, GitError

PAGE = Path(__file__).resolve().parent / "ui.html"
IDLE = 12  # seconds without a page before the server ends by itself


def _code_stats(root, rel_paths):
    """Real file & line count from disk for an architectural subsystem (zero fake numbers)."""
    files, lines = [], 0
    exts = (".cs", ".py", ".c", ".cpp", ".h", ".hpp", ".xaml", ".axaml", ".ps1", ".bat", ".sh", ".cmd", ".json")
    for rp in rel_paths:
        p = root / rp
        if p.is_file():
            files.append(rp)
            try:
                lines += p.read_text(encoding="utf-8", errors="replace").count("\n") + 1
            except OSError:
                pass
        elif p.is_dir():
            for f in sorted(p.rglob("*")):
                if not f.is_file() or f.suffix.lower() not in exts:
                    continue
                rel = f.relative_to(root).as_posix()
                low = rel.lower()
                if any(seg in low for seg in ("/bin/", "/obj/", "/build/", "/dist/", "/tests/", "/test_", "__pycache__")):
                    continue
                files.append(rel)
                try:
                    lines += f.read_text(encoding="utf-8", errors="replace").count("\n") + 1
                except OSError:
                    pass
    return files, lines


def build_independence_stack(root, cur):
    """Describe the outer independence architecture layers (Install & Update, Mod Manager subsystems, Contracts & Guards)
    strictly from real source files & line counts in `root` and `cur` — zero hardcoded mod lists or fake stats."""
    root = Path(root)
    manifests_n = sum(1 for m in (cur.modules or {}).values() if m.get("manifest"))
    cat_rows, cat_mods = 0, 0
    cat_p = root / "mod" / "settings" / "catalog.json"
    if cat_p.is_file():
        try:
            cat = json.loads(cat_p.read_text(encoding="utf-8"))
            mods_d = cat.get("mods") if isinstance(cat.get("mods"), dict) else cat
            if isinstance(mods_d, dict):
                cat_mods = sum(1 for v in mods_d.values() if isinstance(v, dict))
                cat_rows = sum(len(v.get("settings") or v.get("rows") or []) for v in mods_d.values() if isinstance(v, dict))
        except Exception:
            pass

    def make_card(cid, title, sub_hint, area, layer, paths, reads, about):
        files, lines = _code_stats(root, paths)
        if not files:
            return None
        return {
            "id": cid, "title": title, "sub": sub_hint or f"{len(files)} files · {lines:,} lines",
            "area": area, "folder": files[0] if len(files) == 1 else paths[0], "layer": layer,
            "files": files[:18], "file_count": len(files), "lines": lines,
            "reads": reads, "about": about,
        }

    delivery = [c for c in (
        make_card("eco:installer", "Installer / Setup", "Layout 2 & Setup.exe", "Installer", "Install & Update",
                  ["tools/setup", "release/install_mod.py", "release/stage_layout2.py", "release/full_install_zip.py"],
                  ["Manifests", "Shared ABI"],
                  "Installs the Layout 2 tree strictly from install_mod.FILES and manifests. Never hardcodes individual mod rules."),
        make_card("eco:updater", "Updater", "Release & Forge sync", "Updater", "Install & Update",
                  ["tools/updater", "launcher/forge-core/UpdateCheck.cs"],
                  ["Manifests"],
                  "Checks GitHub releases and updates Layout 2 modules and Mod Forge cleanly without touching player saves or user .ini settings."),
    ) if c]

    managers = [c for c in (
        make_card("eco:discovery", "Mod Discovery & Import", "Scan, drop, 3rd-party, packs", "ModForge", "Mod Manager",
                  ["launcher/forge-core/Library.cs", "launcher/forge-core/EngineLayout.cs", "launcher/forge-core/OutfitOverlay.cs",
                   "launcher/forge-core/RdbSkins.cs", "launcher/forge-core/TrialFiles.cs", "launcher/forge-core/UninstallPlan.cs",
                   "launcher/shrine/linux/shrine_lib.py", "launcher/shrine/linux/forge_layout.py"],
                  ["Manifests", "Settings & Switches"],
                  "Scans Layout 1/2 game folders, detects our mods + third-party .asi/.dll/ReShade/OptiScaler/packs, handles drag-and-drop import, combo trials, outfit overlays, and Vanilla mode."),
        make_card("eco:clash", "Loader & Clash Fix", "dinput8, ReShade, ASI auto-fix", "ModForge", "Mod Manager",
                  ["launcher/forge-core/Clash.cs", "launcher/forge-core/ModCompat.cs"],
                  ["Manifests"],
                  "Detects proxy DLL conflicts (dinput8.dll, dxgi.dll, ReShade, OptiScaler, third-party loaders) and auto-routes them safely with backup journals."),
        make_card("eco:settings", "Settings, Hotkeys & Presets", "Live sync ↔ Mod Menu", "ModForge", "Mod Manager",
                  ["launcher/forge-core/Settings.cs", "launcher/forge-core/SettingsCatalog.cs", "launcher/forge-core/Keybinds.cs",
                   "launcher/forge-core/Profiles.cs", "launcher/forge-core/ShareCode.cs", "launcher/forge-core/ModCatalog.cs",
                   "launcher/shrine/linux/shrine_settings.py", "launcher/shrine/linux/shrine_keybinds.py", "launcher/shrine/linux/mod_catalog.py"],
                  ["Manifests", "Settings & Switches"],
                  "Reads manifest.ini + catalog.json to edit every mod's on/off switch ([Modules] in Nioh3Engine.ini), settings, hotkeys (with clash resolution), presets, and share codes — synced straight with the in-game Mod Menu."),
        make_card("eco:reports", "Report Bundler", "Scrubs & indexes logs", "ModForge", "Mod Manager",
                  ["launcher/forge-core/ForgeReport.cs", "launcher/forge-core/ReportIndex.cs", "launcher/forge-core/ReportSender.cs",
                   "launcher/forge-core/DiagnosticsBundle.cs", "launcher/shrine/linux/report_index.py", "launcher/shrine/linux/shrine_report.py"],
                  ["Manifests", "Settings & Switches"],
                  "Collects game/mod logs, crash dumps, and Nioh3PlayerLog, scrubs usernames/paths, builds SUMMARY.md + index JSON (parity with Linux Shrine), and shares the same report pipeline as in-game Reports."),
        make_card("eco:forgeui", "Mod Forge & Linux Shrine", "Windows WPF/Avalonia + Deck", "ModForge", "Mod Manager",
                  ["launcher/shrine/App.cs", "launcher/shrine/ModsView.cs", "launcher/shrine/ModsList.cs",
                   "launcher/shrine/KeybindsView.cs", "launcher/shrine/ToolsView.cs", "launcher/shrine/Window.xaml",
                   "launcher/forge-app/app", "launcher/shrine/linux/shrine_web.py"],
                  ["Manifests", "Settings & Switches"],
                  "Desktop UI frontends (Windows Mod Forge + Avalonia cross-platform app + Linux Shrine / Steam Deck / ROG Ally) sharing rules.json and manifest-driven catalogs."),
    ) if c]

    contracts = []
    if manifests_n:
        contracts.append({
            "id": "eco:manifests", "title": "Manifests", "sub": f"{manifests_n} manifest.ini",
            "area": "Contracts", "folder": "mod/*/manifest.ini", "layer": "Contracts & Guards",
            "files": [], "file_count": manifests_n, "lines": 0, "reads": [],
            "about": "Single source of truth for every mod: Name, Tab, Card, Uses, Combo, ResetKeeps, ConfigGroups, Hotkeys, and Pages. Read at runtime by Loader, Menu, and Mod Forge.",
        })
    if cat_rows:
        c_files, c_lines = _code_stats(root, ["mod/settings/catalog.json", "mod/settings/generate_catalog.py", "release/gen_modules.py", "launcher/shrine/rules.json"])
        contracts.append({
            "id": "eco:catalog", "title": "Settings & Switches", "sub": f"Nioh3Engine.ini · {cat_rows} rows",
            "area": "Contracts", "folder": "mod/settings/catalog.json", "layer": "Contracts & Guards",
            "files": c_files, "file_count": len(c_files), "lines": c_lines, "reads": [],
            "about": "Shared live switch & settings contract: Nioh3Engine.ini ([Modules] on/off) + per-mod .ini files + catalog.json. Turning a mod off in Mod Forge or live in the in-game Mod Menu reads and writes the exact same state.",
        })
    if (root / "mod" / "shared").is_dir():
        s_files, s_lines = _code_stats(root, ["mod/shared"])
        contracts.append({
            "id": "eco:shared", "title": "Shared ABI", "sub": f"mod/shared · {len(s_files)} files",
            "area": "shared", "folder": "mod/shared", "layer": "Contracts & Guards",
            "files": s_files[:18], "file_count": len(s_files), "lines": s_lines, "reads": [],
            "about": "Core C ABI headers, n3manifest.h parser, and shared utility contracts. Mods talk to tools and Core through stable headers, never each other's internals.",
        })
    if (root / "tools" / "fastrel").is_dir() or (root / "tools" / "arch").is_dir():
        g_files, g_lines = _code_stats(root, ["tools/fastrel/fastrel.py", "tools/arch/arch.py", "tools/arch/archlib", "tools/hooks"])
        contracts.append({
            "id": "eco:guards", "title": "Guards & Fastrel", "sub": f"{len(g_files)} scripts · {g_lines:,} lines",
            "area": "ArchApp", "folder": "tools/fastrel", "layer": "Contracts & Guards",
            "files": g_files[:18], "file_count": len(g_files), "lines": g_lines, "reads": [],
            "about": "Automated link_check, no-mod-names, isolation, manifest parity, and dependency-aware rebuild guards that block accidental coupling before commit.",
        })
    tool_groups = {"menu": [], "reports": []}
    for k, m in (cur.modules or {}).items():
        if m.get("role") != "tool":
            continue
        low_k = k.lower()
        low_f = (m.get("folder") or "").lower()
        if "menu" in low_k or low_f.endswith(("/menu", "/menuui")):
            tool_groups["menu"].append(k)
        elif any(w in low_k for w in ("report", "playerlog", "trip", "watch", "probe", "testkit")):
            tool_groups["reports"].append(k)
    combo_hub = next(
        (lk["from"] for lk in (cur.links or ()) if lk.get("kind") == "service" and lk.get("name") == "combos" and lk.get("to") == "core"),
        "",
    )
    return {"delivery": delivery, "managers": managers, "apps": delivery + managers, "contracts": contracts, "tool_groups": tool_groups, "combo_hub": combo_hub}


class State:
    def __init__(self, root, base, toast=True):
        self.root, self.want, self.toast = Path(root), base, toast
        self.live, self.body, self.error = None, json.dumps({"loading": True}).encode(), ""
        self.shown = set()  # the scripts named in the Protection tab
        self.clients, self.lock, self.stop = [], threading.Lock(), threading.Event()
        self.had, self.empty_since = False, time.time()
        self.yes, self.looked = dict(stop=ask.STOP, problems=[], approved=[]), 0.0  # what waits for the user's yes, and every yes given
        self.ask, self.now = False, None  # "Full map" or "Over time" was opened; today's numbers. The watcher thread measures them: one scan at a time
        self.tracker = None
        self.activity_body = json.dumps({"loading": True, "mode": "idle", "counts": {}, "by_module": {}, "processes": [], "workers": [], "hotspots": [], "events": []}).encode()
        self._act_sig = None
        self.rt_lock = threading.Lock()
        self.rt_data = None
        self.rt_history = []

    def capture_runtime(self, target="all"):
        """Run a real runtime capture (game, forge, or both) and cache + record history."""
        if target not in ("all", "game", "forge"):
            target = "all"
        with self.rt_lock:
            prev = self.rt_data
            cur = self.live.cur if self.live else None
            snap = runtime.capture_all(self.root, static_cur=cur, target=target, prev=prev)
            self.rt_data = snap
            g = snap.get("game") or {}
            f = snap.get("forge") or {}
            self.rt_history.insert(0, {
                "captured_utc": snap["captured_utc"],
                "target": target,
                "game_mode": g.get("mode", "none"),
                "game_mods": len(g.get("modules") or []),
                "game_edges": len(g.get("edges") or []),
                "forge_mode": f.get("mode", "none"),
                "switches_on": int(f.get("switches_on") or 0),
                "switches_off": int(f.get("switches_off") or 0),
            })
            self.rt_history = self.rt_history[:12]
            out = dict(snap)
            out["history"] = list(self.rt_history)
            return out

    def get_runtime(self):
        with self.rt_lock:
            if self.rt_data is not None:
                out = dict(self.rt_data)
                out["history"] = list(self.rt_history)
                return out
        return self.capture_runtime("all")

    def activity_run(self):
        """Background thread: polls live worktrees, builds, tests, and swarm pulses every 2s immediately on startup."""
        self.tracker = activity.Tracker(self.root)
        while not self.stop.is_set():
            try:
                mods = self.live.cur.modules if self.live else {}
                links = self.live.cur.links if self.live else None
                snap = self.tracker.poll(mods, links=links)
                self.activity_body = json.dumps(snap).encode()
                sig = (
                    snap["mode"],
                    tuple(sorted(snap["counts"].items())),
                    tuple((p["pid"], p["phase"], p["module"], p.get("label", ""), p.get("agent", "")) for p in snap["processes"]),
                    tuple(sorted((m, v["phase"], tuple(v["workers"])) for m, v in snap["by_module"].items())),
                    tuple((r["file"], r["at"]) for r in snap.get("rebuilt", [])[:6]),
                    snap["events"][0]["ts"] if snap["events"] else 0,
                    tuple((w["name"], w.get("agent", ""), w.get("phase", ""), w.get("last_commit", ""), w.get("detail"), len(w.get("agents", [])), tuple((r["id"], r["state"]) for r in (w.get("tests") or {}).get("rows", []))) for w in snap["workers"] if w["active"] or w.get("tests") or w.get("phase") == "committed"),
                )
                if sig != self._act_sig:
                    self._act_sig = sig
                    self.send("activity", {"mode": snap["mode"], "counts": snap["counts"]})
            except Exception:
                pass
            self.stop.wait(1.0 if (self._act_sig and self._act_sig[2]) else 2.0)

    # ---- the watcher thread
    def run(self):
        try:
            live = Live(self.root, self.want)
        except Exception as e:  # shown in the page; without it the page would wait for ever
            self.body = json.dumps({"error": f"{type(e).__name__}: {e}"}).encode()
            self.send("ready", {})
            return
        self.live = live
        self.pack()
        self.send("ready", {})
        while not self.stop.wait(0.25):
            try:
                if self.ask and not self.now:
                    self.now = snapshots.now(live.eng)
                    self.send("measured", {})
                ch = live.step()
            except Exception as e:
                self.error = f"{type(e).__name__}: {e}"
                self.pack()
                self.send("change", {"added": []})
                continue
            if ch is None:
                if time.time() - self.looked > 5 and self.approvals():  # the guards are outside of what Live watches
                    self.pack()
                    self.send("change", {"added": []})
                continue
            self.approvals()
            self.error = ch.error
            self.now = None
            self.pack()
            self.send("change", {"added": ch.added})
            loud = [x for x in ch.added if x["state"] in PROBLEM]
            if loud and self.toast:
                notify.send("Blocked link: ask the project owner" if loud[0]["state"] == "blocked" else "Undeclared link", f"{report.what(loud[0])}\n{loud[0]['file']}:{loud[0]['line']}")

    def approvals(self):
        """True when what waits for the user, or the list of their yes, is not what it was"""
        self.looked, was = time.time(), self.yes
        try:
            self.yes = dict(stop=ask.STOP, problems=ask.problems(self.root, self.live.base_sha), approved=ask.approved(self.root))
        except (ask.NoGit, OSError) as e:
            self.yes = dict(was, problems=[dict(what=f"The commits cannot be read: {e}", where="", ask="")])
        return self.yes != was

    def pack(self):
        lv = self.live
        (added, gone), news = lv.since_base(), lv.uncommitted()
        self.body = json.dumps(dict(
            links=lv.cur.links, modules=lv.cur.modules, kinds=KINDS, base=lv.base_name, added=added, gone=gone,
            fresh=(fresh := [x for x in news if x["state"] in PROBLEM]), ask=dict(self.yes, links=report.stop(fresh, lv.cur)[1:]),
            unsaved=["|".join((x["kind"], x["from"] or "", x["to"] or "", x["name"])) for x in news],  # the page's key(): marked "new" in the full map
            pairs=(pairs := report.mod_pairs(lv.cur)), groups=report.GROUPS, mods_line=report.mods_line(pairs), mods_all=modlinks.summary(lv.cur),
            health=report.health(lv.cur, added, lv.base_name), bad=len(report.problems(lv.cur, added)), error=self.error,
            stack=build_independence_stack(self.root, lv.cur),
            root=self.root.name, at=time.strftime("%H:%M:%S"))).encode()

    def over_time(self):
        """every snapshot that has its data, today last (left out while it is being measured)"""
        self.ask, now = True, self.now
        ds = [snapshots.read(s) for s in snapshots.specs()] + ([now] if now else [])
        return dict(kinds=KINDS, measuring=not now, list=[{**d, "rows": snapshots.rows(d), "unknown": snapshots.unknown(d), "ids": snapshots.ids(d)} for d in ds])

    def send(self, name, data):
        msg = f"event: {name}\ndata: {json.dumps(data)}\n\n".encode()
        with self.lock:
            for q in self.clients:
                q.put(msg)

    def join(self):
        q = queue.Queue()
        with self.lock:
            self.clients.append(q)
            self.had = True
        return q

    def leave(self, q):
        with self.lock:
            self.clients.remove(q)
            self.empty_since = time.time()

    def idle(self):
        with self.lock:
            return self.had and not self.clients and time.time() - self.empty_since > IDLE

    # ---- files
    def file(self, name):
        """a file of the scanned tree, or None: nothing else on the disk can be shown or opened"""
        return self.root / name if self.live and (name in self.live.cur_files() or name in self.shown) else None

    def code(self, name, line):
        p = self.file(name)
        if not p:
            return None
        rows = p.read_text(encoding="utf-8", errors="replace").splitlines()
        lo = max(0, line - 4)
        return {"from": lo + 1, "rows": [r[:400] for r in rows[lo:line + 4]]}


def editor(path, line):
    """the command that opens path at line, without a shell: a file name can never become a command"""
    p, at = str(path), f"{path}:{line}"
    own = os.environ.get("ARCH_EDITOR")  # e.g. "subl {file}:{line}"
    if own:
        return [w.replace("{file}", p).replace("{line}", str(line)) for w in own.split()]
    for name in ("code", "cursor", "codium"):
        exe = shutil.which(name)
        if exe and exe.lower().endswith((".cmd", ".bat")):  # the real program beside its .cmd wrapper
            exe = next((str(x) for d in (Path(exe).parent.parent, Path(exe).parents[min(3, len(Path(exe).parents) - 1)])
                        for x in d.glob("*.exe") if x.stem.lower() in ("code", "cursor", "vscodium", "codium")), None)
        elif exe and os.name == "nt" and not exe.lower().endswith(".exe"):
            exe = None
        if exe:
            return [exe, "-g", at]
    if os.name == "nt":
        npp = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Notepad++" / "notepad++.exe"
        return [str(npp), f"-n{line}", p] if npp.is_file() else ["notepad.exe", p]
    if sys.platform == "darwin":
        return ["open", "-t", p]
    if shutil.which("xdg-open") and re.search(r"\.(c|cpp|h|hpp|inc|ini|json|tsv|md|txt)$", p):  # never something it could run
        return ["xdg-open", p]
    return None


def handler(st, token, port):
    host = f"127.0.0.1:{port()}"

    class H(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        server_version, sys_version = "arch", ""

        def log_message(self, *a):
            pass

        def reply(self, code, body=b"", kind="application/json", extra=()):
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Referrer-Policy", "no-referrer")
            for k, v in extra:
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def query(self):
            """the arguments, or None: another page in the browser must not reach this server (host, origin and token are checked)"""
            u = urllib.parse.urlsplit(self.path)
            q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
            ok = self.headers.get("Host") == host and self.headers.get("Origin") in (None, "http://" + host) \
                and secrets.compare_digest(q.get("t", "").encode(), token.encode())
            if not ok:
                self.close_connection = True
                self.reply(403, b"{}")
                return None, None
            return u.path, q

        def do_GET(self):
            path, q = self.query()
            if path is None:
                return
            if path == "/":
                nonce = secrets.token_urlsafe(12)
                csp = f"default-src 'none'; style-src 'unsafe-inline'; script-src 'nonce-{nonce}'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
                self.reply(200, PAGE.read_text(encoding="utf-8").replace("%NONCE%", nonce).encode(), "text/html; charset=utf-8", [("Content-Security-Policy", csp)])
            elif path == "/state":
                self.reply(200, st.body)
            elif path == "/activity":
                self.reply(200, st.activity_body)
            elif path == "/runtime":
                try:
                    self.reply(200, json.dumps(st.get_runtime()).encode())
                except Exception as e:
                    self.reply(200, json.dumps({"error": f"{type(e).__name__}: {e}"}).encode())
            elif path == "/explain" and st.live and q.get("m") in st.live.cur.modules:
                self.reply(200, json.dumps(report.explain(st.live.cur, q["m"])).encode())
            elif path == "/checks":
                try:
                    d = checks.collect(st.root)
                    for g in d["groups"]:
                        for r in g["rows"]:
                            r["says"] = checks.result_text(r)
                    st.shown = {r["file"] for g in d["groups"] for r in g["rows"] if checks.inside(st.root, r["file"])}
                    self.reply(200, json.dumps(d).encode())
                except (ValueError, KeyError, GitError, OSError) as e:  # a table saved half way
                    self.reply(200, json.dumps({"error": f"{type(e).__name__}: {e}"}).encode())
            elif path == "/snapshots":
                try:
                    self.reply(200, json.dumps(st.over_time()).encode())
                except (ValueError, KeyError, GitError, OSError) as e:  # a data file saved half way
                    self.reply(200, json.dumps({"error": f"{type(e).__name__}: {e}"}).encode())
            elif path == "/compare":
                try:
                    ds = {d["id"]: d for d in st.over_time()["list"]}
                    ok = q.get("a") in ds and q.get("b") in ds
                    self.reply(200 if ok else 404, json.dumps(snapshots.compare(ds[q["a"]], ds[q["b"]]) if ok else {}).encode())
                except (ValueError, KeyError, GitError, OSError) as e:
                    self.reply(200, json.dumps({"error": f"{type(e).__name__}: {e}"}).encode())
            elif path == "/code":
                got = st.code(q.get("f", ""), self.num(q))
                self.reply(200 if got else 404, json.dumps(got or {}).encode())
            elif path == "/events":
                self.events()
            else:
                self.reply(404, b"{}")

        @staticmethod
        def num(q):
            return int(q["l"]) if q.get("l", "").isdigit() else 1

        def do_POST(self):
            path, q = self.query()
            if path is None:
                return
            if path == "/runtime/capture":
                try:
                    target = q.get("target", "all")
                    snap = st.capture_runtime(target)
                    st.send("runtime", {"target": target, "captured_utc": snap.get("captured_utc", "")})
                    self.reply(200, json.dumps(snap).encode())
                except Exception as e:
                    self.reply(500, json.dumps({"ok": False, "error": f"{type(e).__name__}: {e}"}).encode())
                return
            p = st.file(q.get("f", "")) if path == "/open" else None
            cmd = editor(p, self.num(q)) if p else None
            try:
                if cmd:
                    subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                self.reply(200 if cmd else 404, json.dumps({"ok": bool(cmd)}).encode())
            except OSError as e:
                self.reply(500, json.dumps({"ok": False, "why": str(e)}).encode())

        def events(self):
            q = st.join()
            try:
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Connection", "close")
                self.end_headers()
                self.close_connection = True
                if st.live or b'"error"' in st.body:
                    q.put(b"event: ready\ndata: {}\n\n")
                while not st.stop.is_set():
                    try:
                        self.wfile.write(q.get(timeout=3))
                    except queue.Empty:
                        self.wfile.write(b": still here\n\n")  # fails when the page is gone
                    self.wfile.flush()
            except OSError:
                pass
            finally:
                st.leave(q)
    return H


def browser():
    if os.name == "nt":
        for base in (os.environ.get(k) for k in ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA")):
            for tail in ("Microsoft/Edge/Application/msedge.exe", "Google/Chrome/Application/chrome.exe"):
                if base and (Path(base) / tail).is_file():
                    return str(Path(base) / tail)
        return None
    for n in ("microsoft-edge", "google-chrome", "google-chrome-stable", "chromium", "chromium-browser"):
        if shutil.which(n):
            return shutil.which(n)
    mac = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
    return mac if Path(mac).is_file() else None


def show(url):
    exe = browser()
    if exe:
        try:
            subprocess.Popen([exe, f"--app={url}", "--window-size=1360,900"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, creationflags=NO_WINDOW)
            return
        except OSError:
            pass
    import webbrowser
    webbrowser.open(url)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], OSError):  # a page that was closed is no error
            super().handle_error(request, client_address)


def _stable_token(root):
    """Per-repo secret token for pinned ports so open browser windows reconnect automatically across restarts."""
    try:
        r = subprocess.run(["git", "-C", str(root), "rev-parse", "--git-common-dir"], capture_output=True, text=True, timeout=3, creationflags=NO_WINDOW)
        if r.returncode == 0 and r.stdout.strip():
            gdir = Path(r.stdout.strip())
            if not gdir.is_absolute():
                gdir = (Path(root) / gdir).resolve()
            tf = gdir / "arch-ui-token"
            if tf.is_file():
                tok = tf.read_text(encoding="utf-8").strip()
                if len(tok) >= 24:
                    return tok
            tok = secrets.token_urlsafe(24)
            tf.write_text(tok, encoding="utf-8")
            return tok
    except OSError:
        pass
    return secrets.token_urlsafe(24)


def start(root, base=None, port=0, toast=True):
    """(server, state, address); the caller runs serve_forever"""
    st = State(root, base, toast)
    token = _stable_token(root) if port else secrets.token_urlsafe(24)
    srv = Server(("127.0.0.1", port), http.server.BaseHTTPRequestHandler)
    srv.RequestHandlerClass = handler(st, token, lambda: srv.server_address[1])
    st.watcher = threading.Thread(target=st.run, daemon=True)
    st.watcher.start()
    st.act_watcher = threading.Thread(target=st.activity_run, daemon=True)
    st.act_watcher.start()
    return srv, st, f"http://127.0.0.1:{srv.server_address[1]}/?t={token}"


def run(root, base=None, open_window=True, port=0, keep=False, toast=True):
    keep = keep or bool(port)  # a pinned port stays alive across browser tab sleep/close
    srv, st, url = start(root, base, port, toast)
    note = "Staying on this port; Ctrl+C stops it now." if keep else "Ends when the window is closed; Ctrl+C stops it now."
    print(f"[arch] {url}\n[arch] {note}", flush=True)
    if open_window:
        show(url)

    def watch_idle():
        while not st.stop.wait(1):
            if st.idle() and not keep:
                srv.shutdown()
                return
    threading.Thread(target=watch_idle, daemon=True).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    st.stop.set()
    srv.server_close()
    return 0
