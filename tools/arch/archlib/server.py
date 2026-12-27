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

from . import activity, ask, checks, modlinks, notify, report, snapshots
from .engine import KINDS, PROBLEM
from .live import Live
from .tree import NO_WINDOW, GitError

PAGE = Path(__file__).resolve().parent / "ui.html"
IDLE = 12  # seconds without a page before the server ends by itself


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

    def activity_run(self):
        """Background thread: polls live worktrees, builds, tests, and swarm pulses every 2s immediately on startup."""
        self.tracker = activity.Tracker(self.root)
        while not self.stop.is_set():
            try:
                mods = self.live.cur.modules if self.live else {}
                snap = self.tracker.poll(mods)
                self.activity_body = json.dumps(snap).encode()
                sig = (
                    snap["mode"],
                    tuple(sorted(snap["counts"].items())),
                    tuple((p["pid"], p["phase"], p["module"]) for p in snap["processes"]),
                    tuple(sorted((m, v["phase"], tuple(v["workers"])) for m, v in snap["by_module"].items())),
                    snap["events"][0]["ts"] if snap["events"] else 0,
                    tuple((w["name"], w.get("detail"), len(w.get("agents", [])), tuple((r["id"], r["state"]) for r in (w.get("tests") or {}).get("rows", []))) for w in snap["workers"] if w["active"] or w.get("tests")),
                )
                if sig != self._act_sig:
                    self._act_sig = sig
                    self.send("activity", {"mode": snap["mode"], "counts": snap["counts"]})
            except Exception:
                pass
            self.stop.wait(2.0)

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


def start(root, base=None, port=0, toast=True):
    """(server, state, address); the caller runs serve_forever"""
    st, token = State(root, base, toast), secrets.token_urlsafe(24)
    srv = Server(("127.0.0.1", port), http.server.BaseHTTPRequestHandler)
    srv.RequestHandlerClass = handler(st, token, lambda: srv.server_address[1])
    st.watcher = threading.Thread(target=st.run, daemon=True)
    st.watcher.start()
    st.act_watcher = threading.Thread(target=st.activity_run, daemon=True)
    st.act_watcher.start()
    return srv, st, f"http://127.0.0.1:{srv.server_address[1]}/?t={token}"


def run(root, base=None, open_window=True, port=0, keep=False, toast=True):
    srv, st, url = start(root, base, port, toast)
    print(f"[arch] {url}\n[arch] Ends when the window is closed; Ctrl+C stops it now.", flush=True)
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
