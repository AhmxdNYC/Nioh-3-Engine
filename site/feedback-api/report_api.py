"""POST /api/report: player reports from the in-game mod menu Report box.

Body (JSON, at most 256 KB):
  {"kind":"player","id":"<32 hex install id>","ver":"1.8.5","via":"keyboard|pad|steam","t":"2026-11-04T12:00:00",
   "player_text":"...", "snapshot":"<the Nioh3EngineFix report text>", "event_count":N, "events":[{...}],
   "input_count":N, "input":[{...}]}

Checks: size cap, schema (unknown fields -> 400), install id shape, player_text 1..1000 chars, at most 200 events and
400 input rows, simple rate limit (20 per 10 minutes per IP, 60 per hour per install id; per function instance).
Every string is scrubbed again (user folders -> <user>, 17-digit Steam ids -> <steamid>) before it is stored.

Storage, first that applies:
  BLOB_READ_WRITE_TOKEN set  -> Vercel Blob  reports/YYYY-MM-DD/<time>-<id8>-<rand>.json
  on Vercel (GITHUB_TOKEN)   -> one GitHub issue (label mod-report), like api/submit.py; the full JSON follows in comments
  this PC (py report_api.py) -> %LOCALAPPDATA%/nioh3-site-inbox/reports/<time>-<id8>.json

Mod Forge reports (via "modforge" / "modforge-linux") also get "attach": {"url":"/api/report-attach","token":...,"max_bytes":..,
"part_bytes":..} so Mod Forge can upload its logs bundle (zip, at most 10 MB) in parts to POST /api/report-attach:
  headers X-Nioh3-Install (same id), X-Attach-Token, X-Attach-Part "<i>/<n>", X-Attach-Sha256 (whole zip), body = raw bytes (<= part_bytes)
Token = "<ref>.<expiry>.<hmac>" (HMAC-SHA256 of ref|install id|expiry, key REPORT_ATTACH_SECRET, else derived from GITHUB_TOKEN; 1 hour).
Storage: on Vercel each part is an asset of the private repo's draft release "report-attachments" (never public, no tag) and the
last part adds a comment to the report issue; on this PC the parts go to <inbox>/attach/.

Reply: 202 {"ok":true,"stored":1,"ref":"..."}; errors {"ok":false,"error":"..."} with 400 / 413 / 429 / 502 / 503.
"""

from __future__ import annotations

import hashlib
import hmac
import json
import os
import re
import secrets
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

MAX_BODY = 256 * 1024
MAX_TEXT = 1000
MAX_SNAPSHOT = 220 * 1024
MAX_EVENTS = 200
MAX_INPUT = 400
FIELDS = {"kind", "id", "ver", "via", "t", "player_text", "snapshot", "event_count", "events", "input_count", "input", "perf"}
SHORT = {"ver": 40, "via": 16, "t": 32}
ID_RE = re.compile(r"^[0-9a-f]{32}$")
PATH_RE = re.compile(r"(?i)([\\/](?:users|home)[\\/])(?!<user>)([^\\/\"'<>|\r\n\t]+)")
STEAM_RE = re.compile(r"(?<!\d)7656119\d{10}(?!\d)")

PRIVATE_REPO = "AhmxdNYC/nioh3-engine"


def public_repo() -> str:
    return os.environ.get("GITHUB_REPO", "AhmxdNYC/Nioh-3-Engine-Mod-Forge")


RATE: dict[str, list[float]] = {}
RATE_LOCK = threading.Lock()


def on_vercel() -> bool:
    return bool(os.environ.get("VERCEL"))


def inbox() -> Path:
    if on_vercel():
        return Path("/tmp/nioh3-site-inbox/reports")
    return Path(os.environ.get("LOCALAPPDATA", str(ROOT))) / "nioh3-site-inbox" / "reports"


def rate_ok(key: str, limit: int, window: float) -> bool:
    now = time.time()
    with RATE_LOCK:
        hits = [t for t in RATE.get(key, []) if now - t < window]
        ok = len(hits) < limit
        if ok:
            hits.append(now)
        RATE[key] = hits
        return ok


# Issues are public: keys and mail addresses that a client let through (the clients take them out first; ForgeReport.cs has the rules).
_SECRET_SHAPE = re.compile(r'''(?:https?://)?(?:[a-z0-9.\-]*discord(?:app)?\.com/api/webhooks|hooks\.slack\.com)/[^\s'<>`,;]+|\b(?:gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|xox[abprs]-[A-Za-z0-9\-]{10,}|AKIA[0-9A-Z]{16}|eyJ[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{5,})''', re.I)
_SECRET_AFTER = re.compile(r'''(?:(\bbearer[ \t]+)[A-Za-z0-9._~+/=\-]{16,}|([a-z]://)[^/\s:@'<>]+:[^/\s@'<>]+(?=@)|([?&](?:key|token|api_?key|access_token|auth|sig|signature|password)=)[^&\s'<>]+|(\b(?:password|passwd|api_?key|access_token|auth_token|client_secret)[ \t]*[=:][ \t]*)(?!\(removed\)|<)[^\s,;]+)''', re.I)
_MAIL = re.compile(r"[A-Za-z0-9._%+\-]+@(?:[A-Za-z0-9\-]+\.)+[A-Za-z]{2,}")


def secrets_out(s: str) -> str:
    s = _SECRET_AFTER.sub(lambda m: (m[1] or m[2] or m[3] or m[4]) + "<secret>", _SECRET_SHAPE.sub("<secret>", s))
    return _MAIL.sub("<mail>", s) if "@" in s else s


def scrub(value):
    if isinstance(value, str):
        value = secrets_out(value)
        return STEAM_RE.sub("<steamid>", PATH_RE.sub(lambda m: m.group(1) + "<user>", value))
    if isinstance(value, list):
        return [scrub(v) for v in value]
    if isinstance(value, dict):
        return {str(k)[:40]: scrub(v) for k, v in value.items()}
    return value


# ---- performance snapshot ("perf"): last ~10 s fps / 1 % low / CPU-GPU bound / hardware / settings ---------------
PERF_MAX = 8192


def check_perf(v, fail) -> None:
    """Bounded JSON tree: object root, depth <= 3, <= 48 keys / 64 items per level, strings <= 300, keys <= 64."""
    if not isinstance(v, dict):
        fail("perf must be an object")
    if len(json.dumps(v)) > PERF_MAX:
        fail(f"perf is larger than {PERF_MAX} bytes")

    def walk(x, depth, path):
        if depth > 3:
            fail(f"{path} is nested too deep")
        if isinstance(x, dict):
            if len(x) > 48:
                fail(f"{path} has too many keys")
            for k, y in x.items():
                if not isinstance(k, str) or len(k) > 64:
                    fail(f"{path} has a bad key")
                walk(y, depth + 1, f"{path}.{k}")
        elif isinstance(x, list):
            if len(x) > 64:
                fail(f"{path} has too many items")
            for i, y in enumerate(x):
                walk(y, depth + 1, f"{path}[{i}]")
        elif isinstance(x, str):
            if len(x) > 300:
                fail(f"{path} is longer than 300")
        elif x is not None and not isinstance(x, (bool, int, float)):
            fail(f"{path} has a bad value")

    walk(v, 0, "perf")


def perf_line(rec: dict) -> str:
    p = rec.get("perf")
    if not isinstance(p, dict):
        return "- Performance: (not in this record)"
    return (f"- Performance (last {p.get('window_s', '?')} s): {p.get('avg_fps', '?')} fps avg, {p.get('low1_fps', '?')} fps 1% low, "
            f"bound {p.get('bound', '?')} ({p.get('bound_why', '')}); CPU {p.get('cpu', '?')}; GPU {p.get('gpu', '?')} driver "
            f"{p.get('driver', '?')}; {p.get('backbuffer', '?')} upscaler {p.get('upscaler', '?')} frame gen {p.get('frame_gen', '?')}")


def validate(raw: bytes) -> dict:
    if not raw or len(raw) > MAX_BODY:
        raise ValueError("empty or larger than 256 KB")
    try:
        body = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ValueError(f"not JSON: {exc}") from exc
    if not isinstance(body, dict):
        raise ValueError("body must be a JSON object")
    extra = set(body) - FIELDS
    if extra:
        raise ValueError("unknown field(s): " + ", ".join(sorted(extra))[:200])
    if body.get("kind", "player") != "player":
        raise ValueError("kind must be player")
    if not isinstance(body.get("id"), str) or not ID_RE.match(body["id"]):
        raise ValueError("id must be 32 lowercase hex characters")
    text = body.get("player_text")
    if not isinstance(text, str) or not text.strip():
        raise ValueError("player_text is empty")
    if len(text) > MAX_TEXT:
        raise ValueError(f"player_text is longer than {MAX_TEXT} characters")
    for key, cap in SHORT.items():
        if key in body and (not isinstance(body[key], str) or len(body[key]) > cap):
            raise ValueError(f"{key} must be a string of at most {cap} characters")
    snap = body.get("snapshot", "")
    if not isinstance(snap, str) or len(snap) > MAX_SNAPSHOT:
        raise ValueError("snapshot must be a string under 220 KB")
    for key, cap in (("events", MAX_EVENTS), ("input", MAX_INPUT)):
        rows = body.get(key, [])
        if not isinstance(rows, list) or len(rows) > cap or not all(isinstance(r, dict) for r in rows):
            raise ValueError(f"{key} must be a list of at most {cap} objects")
    for key in ("event_count", "input_count"):
        if key in body and not isinstance(body[key], int):
            raise ValueError(f"{key} must be a number")
    if "perf" in body:
        # A bad perf block is dropped (and logged), never a reason to lose the report
        class _BadPerf(Exception):
            pass

        def fail(msg):
            raise _BadPerf(msg)
        try:
            check_perf(body["perf"], fail)
        except _BadPerf as e:
            print(f"report: perf block dropped: {e}", file=sys.stderr)
            del body["perf"]
    return scrub(body)


def store_blob(record: dict, name: str) -> str:
    token = os.environ["BLOB_READ_WRITE_TOKEN"]
    path = f"reports/{time.strftime('%Y-%m-%d')}/{name}"
    req = urllib.request.Request(f"https://blob.vercel-storage.com/{path}", data=json.dumps(record).encode("utf-8"), method="PUT")
    req.add_header("Authorization", f"Bearer {token}")
    req.add_header("x-api-version", "7")
    req.add_header("x-content-type", "application/json")
    req.add_header("x-add-random-suffix", "0")
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            json.loads(resp.read().decode("utf-8", "replace") or "{}")
    except urllib.error.HTTPError as exc:
        raise RuntimeError(f"blob {exc.code}") from exc
    return path


def store_github(record: dict) -> str:
    # Self-contained in the unified site deployment; no unshipped server.py.
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
    repo = public_repo()
    if not token:
        raise RuntimeError("GitHub token unavailable")

    def post(path, payload):
        req = urllib.request.Request(
            f"https://api.github.com/repos/{repo}/{path}",
            data=json.dumps(payload).encode("utf-8"), method="POST",
            headers={"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json",
                     "Content-Type": "application/json", "X-GitHub-Api-Version": "2022-11-28"})
        with urllib.request.urlopen(req, timeout=20) as response:
            return json.load(response)

    def create_issue(title, body, labels):
        issue = post("issues", {"title": title, "body": body, "labels": labels})
        return issue["number"], issue.get("html_url", "")

    def comment(number, body):
        return post(f"issues/{number}/comments", {"body": body})

    text = record["player_text"].strip()
    first = text.splitlines()[0] if text else "report"
    title = f"Mod report: {first[:80]}"
    full = json.dumps(record, indent=1)
    head = [
        "### Player report (mod menu Report box)",
        "",
        "> " + text.replace("\n", "\n> "),
        "",
        f"- Mod version: `{record.get('ver', '')}`  typed with: `{record.get('via', '')}`  at: `{record.get('t', '')}`",
        f"- Install id: `{record['id'][:8]}...`",
        perf_line(record),
        f"- Snapshot: {len(record.get('snapshot', ''))} characters, events: {len(record.get('events', []))}, input rows: {len(record.get('input', []))}",
        "",
        "The full JSON record follows in this issue and its comments.",
        "",
    ]
    chunks = [full[i:i + 60000] for i in range(0, len(full), 60000)] or [""]
    body = "\n".join(head) + "```json\n" + chunks[0] + "\n```\n"
    number, url = create_issue(title, body, ["site-feedback", "mod-report"])
    for i, chunk in enumerate(chunks[1:], start=2):
        comment(number, f"Part {i}/{len(chunks)}\n```json\n{chunk}\n```")
    return f"#{number}"


def store_file(record: dict, name: str) -> str:
    folder = inbox()
    folder.mkdir(parents=True, exist_ok=True)
    (folder / name).write_text(json.dumps(record, indent=1), encoding="utf-8")
    return str(folder / name)


def handle(raw: bytes, ip: str) -> tuple[int, dict]:
    if not rate_ok("ip:" + ip, 20, 600):
        return 429, {"ok": False, "error": "too many reports from this address, try again in a few minutes"}
    try:
        record = validate(raw)
    except ValueError as exc:
        return 400, {"ok": False, "error": str(exc)}
    if not rate_ok("id:" + record["id"], 60, 3600):
        return 429, {"ok": False, "error": "too many reports from this install, try again later"}
    record["received"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    name = f"{time.strftime('%Y%m%d-%H%M%S')}-{record['id'][:8]}-{secrets.token_hex(3)}.json"
    try:
        if os.environ.get("BLOB_READ_WRITE_TOKEN"):
            ref = store_blob(record, name)
        elif on_vercel():
            ref = store_github(record)
        else:
            ref = store_file(record, name)
    except Exception as exc:  # storage down: the mod keeps its local copy
        return 502, {"ok": False, "error": f"storage failed: {str(exc)[:200]}"}
    reply = {"ok": True, "stored": 1, "ref": ref}
    if str(record.get("via", "")).startswith("modforge"):
        token = attach_token(ref, record["id"])
        if token:
            reply["attach"] = {"url": "/api/report-attach", "token": token, "max_bytes": ATTACH_MAX, "part_bytes": ATTACH_PART}
    return 202, reply


# ---- Mod Forge logs bundle upload (POST /api/report-attach) ---------------------------------------------------------------
ATTACH_MAX = 10 * 1024 * 1024
ATTACH_PART = 3_000_000            # under Vercel's 4.5 MB request body limit
ATTACH_TTL = 3600
ATTACH_RELEASE = "report-attachments"
REF_SAFE = re.compile(r"[^A-Za-z0-9_-]")
_LOCAL_KEY = secrets.token_bytes(32)


def attach_key() -> bytes | None:
    secret = os.environ.get("REPORT_ATTACH_SECRET", "").strip()
    if secret:
        return secret.encode("utf-8")
    gh = (os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN") or "").strip()
    if gh:
        return hashlib.sha256(b"nioh3-report-attach|" + gh.encode("utf-8")).digest()
    return None if on_vercel() else _LOCAL_KEY


def _ref_id(ref: str) -> str:
    return REF_SAFE.sub("", re.split(r"[\\/]", str(ref))[-1].replace(".json", ""))[:64]


def _mac(key: bytes, rid: str, install: str, exp: int) -> str:
    return hmac.new(key, f"{rid}|{install}|{exp}".encode("utf-8"), hashlib.sha256).hexdigest()[:40]


def attach_token(ref: str, install: str, now: float | None = None) -> str | None:
    key = attach_key()
    rid = _ref_id(ref)
    if not key or not rid:
        return None
    exp = int((now or time.time()) + ATTACH_TTL)
    return f"{rid}.{exp}.{_mac(key, rid, install, exp)}"


def check_token(token: str, install: str, now: float | None = None) -> str:
    """Returns the ref id, raises ValueError when the token is bad or expired."""
    key = attach_key()
    parts = (token or "").split(".")
    if not key or len(parts) != 3 or not parts[1].isdigit():
        raise ValueError("bad attach token")
    rid, exp = parts[0], int(parts[1])
    if not hmac.compare_digest(parts[2], _mac(key, rid, install, exp)):
        raise ValueError("bad attach token")
    if (now or time.time()) > exp:
        raise ValueError("attach token expired, send the report again")
    return rid


def _github(method: str, url: str, data: bytes | None = None, content_type: str = "application/json"):
    token = (os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN") or "").strip()
    if not token:
        raise RuntimeError("GitHub token unavailable")
    req = urllib.request.Request(url, data=data, method=method, headers={
        "Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json", "Content-Type": content_type,
        "X-GitHub-Api-Version": "2022-11-28"})
    with urllib.request.urlopen(req, timeout=50) as response:
        return json.load(response)


def _release_id() -> int:
    """The draft release in the private repo, never in the public one."""
    rels = _github("GET", f"https://api.github.com/repos/{PRIVATE_REPO}/releases?per_page=100")
    for r in rels if isinstance(rels, list) else []:
        if r.get("name") == ATTACH_RELEASE and r.get("draft"):
            return int(r["id"])
    made = _github("POST", f"https://api.github.com/repos/{PRIVATE_REPO}/releases", json.dumps(
        {"tag_name": ATTACH_RELEASE, "name": ATTACH_RELEASE, "draft": True,
         "body": "Mod Forge report bundles (private draft, never published). Parts: cat name.zip.part* > name.zip"}).encode("utf-8"))
    return int(made["id"])


def store_attach_github(name: str, data: bytes) -> None:
    q = urllib.parse.urlencode({"name": name})
    _github("POST", f"https://uploads.github.com/repos/{PRIVATE_REPO}/releases/{_release_id()}/assets?{q}", data, "application/zip")


def handle_attach(headers, body: bytes, ip: str, now: float | None = None) -> tuple[int, dict]:
    install = (headers.get("X-Nioh3-Install") or "").strip().lower()
    if not ID_RE.match(install):
        return 400, {"ok": False, "error": "X-Nioh3-Install must be 32 lowercase hex characters"}
    try:
        rid = check_token(headers.get("X-Attach-Token") or "", install, now)
    except ValueError as exc:
        return 403, {"ok": False, "error": str(exc)}
    m = re.match(r"^(\d{1,3})/(\d{1,3})$", (headers.get("X-Attach-Part") or "").strip())
    sha = (headers.get("X-Attach-Sha256") or "").strip().lower()
    if not m or not re.match(r"^[0-9a-f]{64}$", sha):
        return 400, {"ok": False, "error": "X-Attach-Part i/n and X-Attach-Sha256 are required"}
    i, n = int(m.group(1)), int(m.group(2))
    if not (1 <= i <= n) or n > -(-ATTACH_MAX // ATTACH_PART):
        return 400, {"ok": False, "error": "bad part number"}
    if not body or len(body) > ATTACH_PART or (i < n and len(body) != ATTACH_PART and len(body) < 64 * 1024):
        return 413, {"ok": False, "error": f"each part must be 1..{ATTACH_PART} bytes"}
    if i == 1 and not body.startswith(b"PK\x03\x04"):
        return 400, {"ok": False, "error": "the bundle must be a zip"}
    if not rate_ok("attach-ip:" + ip, 40, 600) or not rate_ok("attach-id:" + install, 40, 3600):
        return 429, {"ok": False, "error": "too many uploads, try again later"}
    name = f"report-{rid}-{install[:8]}-{sha[:12]}.zip" + (f".part{i}of{n}" if n > 1 else "")
    try:
        if on_vercel():
            store_attach_github(name, body)
            if i == n and rid.isdigit():  # says only that there is one: the zip itself stays private
                _github("POST", f"https://api.github.com/repos/{public_repo()}/issues/{rid}/comments",
                        json.dumps({"body": f"Mod Forge logs bundle received ({n} part(s), private): `report-{rid}-{install[:8]}-{sha[:12]}.zip`."}).encode("utf-8"))
        else:
            d = inbox() / "attach"
            d.mkdir(parents=True, exist_ok=True)
            (d / name).write_bytes(body)
    except Exception as exc:  # noqa: BLE001
        return 502, {"ok": False, "error": f"storage failed: {str(exc)[:200]}"}
    reply = {"ok": True, "part": i, "of": n}
    if i == n:
        reply.update({"done": True, "ref": rid})
    return 200, reply


class AttachHandler(BaseHTTPRequestHandler):
    server_version = "nioh3-mod-report-attach/1.0"

    def log_message(self, fmt: str, *args) -> None:
        return

    def send_json(self, code: int, payload: dict) -> None:
        raw = json.dumps(payload).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self) -> None:  # noqa: N802
        self.send_json(405, {"ok": False, "error": "POST a Mod Forge logs bundle part"})

    def do_POST(self) -> None:  # noqa: N802
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0 or length > ATTACH_PART:
            self.send_json(413, {"ok": False, "error": f"each part must be 1..{ATTACH_PART} bytes"})
            return
        raw = self.rfile.read(length)
        ip = (self.headers.get("x-forwarded-for") or self.client_address[0]).split(",")[0].strip()
        code, payload = handle_attach(self.headers, raw, ip)
        self.send_json(code, payload)


class ReportHandler(BaseHTTPRequestHandler):
    server_version = "nioh3-mod-report/1.0"

    def log_message(self, fmt: str, *args) -> None:
        return

    def send_json(self, code: int, payload: dict) -> None:
        raw = json.dumps(payload).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self) -> None:  # noqa: N802
        self.send_json(405, {"ok": False, "error": "POST a report from the mod menu"})

    def do_POST(self) -> None:  # noqa: N802
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0 or length > MAX_BODY:
            self.send_json(413, {"ok": False, "error": "report is empty or larger than 256 KB"})
            return
        raw = self.rfile.read(length)
        ip = (self.headers.get("x-forwarded-for") or self.client_address[0]).split(",")[0].strip()
        code, payload = handle(raw, ip)
        self.send_json(code, payload)


def main() -> None:
    port = int(os.environ.get("REPORT_PORT", "8792"))

    class Both(ReportHandler):
        def do_POST(self) -> None:  # noqa: N802
            (AttachHandler if self.path.split("?", 1)[0] == "/api/report-attach" else ReportHandler).do_POST(self)
    httpd = ThreadingHTTPServer(("127.0.0.1", port), Both)
    print(f"report api http://127.0.0.1:{port}/api/report -> {inbox()}", flush=True)
    httpd.serve_forever()


if __name__ == "__main__":
    main()
