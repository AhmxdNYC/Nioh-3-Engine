"""Update info built live from the newest GitHub release (human #141347: no site deploy per release).

GET /version.json        -> /api/latest?kind=version   in-game update notice {"version","url","notes"}
GET /updates/stable.json -> /api/latest?kind=stable    updater manifest {"schema":1,"version","news","files"}
GET /updates/stable2.json -> /api/latest?kind=stable2  layout-2 updater manifest {"schema":2,...} (Nioh3Updater 2.0+)
GET /updates/stable3.json -> /api/latest?kind=stable3  the same for the updaters after LAST_OLD (needs a route in vercel.json and
  fallback/stable3.json)
  stable2 files = the names in fallback/stable2.json; each is the release asset named by its file name
  (a module's manifest.ini is "<Folder>-manifest.ini"), sha256 from SHA256SUMS.txt; any missing -> fallback.

Source: AhmxdNYC/Nioh-3-Engine-Mod-Forge "Latest" release (drafts and pre-releases are never Latest).
  version  = tag of github.com/<repo>/releases/latest (redirect, no API rate limit)
  files    = the names in fallback/stable.json, sha256 from the release's SHA256SUMS.txt,
             url = the release download URL (HTTPS; the updater re-checks every hash)
  news     = first line of the release notes (API, best effort; a generic line if it fails)
The files are on the release files-vX.Y.Z when there is one (release/publish_github.py --split-files), else on vX.Y.Z itself.
The header X-Nioh3-Files-Release says that this version of the site looks there: publish_github.py asks for it.
The updaters up to LAST_OLD can't install what comes after it: stable.json and stable2.json stay at LAST_OLD, which tells the
player to run Setup once. version.json goes on and names the newest version.
Never older than fallback/*.json (the last hand-deployed files). Any error, a missing asset or
hash -> the fallback files unchanged. Edge-cached 15 min, so a new release shows up within ~15 min.

This is a copy of the live site's file, whose source is not in this repository: change both.

Local check: py api/latest.py version|stable
"""

from __future__ import annotations

import json
import os
import re
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler
from pathlib import Path

REPO = "AhmxdNYC/Nioh-3-Engine-Mod-Forge"
SITE = "https://nioh3-mod-feedback.vercel.app"
ROOT = Path(__file__).resolve().parent.parent
FALLBACK = ROOT / "fallback"
VERSION = re.compile(r"\d{1,3}\.\d{1,3}\.\d{1,4}")
SUMLINE = re.compile(r"^([0-9a-f]{64}) [ *]?(\S.*)$")
LAST_OLD = "2.0.31"  # the last version the updaters in it can install themselves
# The updaters 2.0.0 to 2.0.17 refuse a whole list with these names in it; the others keep the files they have.
NOT_IN_OLD = {"Mods/Jumpscare/Nioh3Jumpscare.dll", "Mods/Jumpscare/manifest.ini"}
VERSION_MAX = 511  # bytes of version.json; the game (all versions up to 2.0.29) drops an answer of more than 512
UA = {"User-Agent": "nioh3-site/1"}


def _vt(v: str) -> tuple[int, ...]:
    return tuple(int(x) for x in v.split("."))


def _get(url: str, limit: int = 262144, headers: dict | None = None) -> tuple[str, bytes]:
    req = urllib.request.Request(url, headers={**UA, **(headers or {})})
    with urllib.request.urlopen(req, timeout=8) as r:
        return r.geturl(), r.read(limit)


def latest_tag() -> str:
    final, _ = _get(f"https://github.com/{REPO}/releases/latest", limit=1)
    tag = urllib.parse.urlsplit(final).path.rstrip("/").rsplit("/", 1)[-1]
    if not re.fullmatch(r"v" + VERSION.pattern, tag):
        raise ValueError(f"latest release is not a vX.Y.Z tag: {tag!r}")
    return tag


def old_tag(tag: str) -> str:
    """The newest release the old updaters can install."""
    return min(tag, "v" + LAST_OLD, key=lambda t: _vt(t[1:]))


def encode(doc: dict) -> bytes:
    return (json.dumps(doc, indent=2) + "\n").encode("utf-8")


def version_doc(ver: str, note: str) -> dict:
    doc = {"version": ver, "url": SITE, "notes": note[:400]}
    while len(encode(doc)) > VERSION_MAX:  # a dash or an accent is six bytes here
        note = doc["notes"].removesuffix("...")
        doc["notes"] = note[:len(note) - 4].rstrip() + "..."
    return doc


def release_sums(tag: str, get=_get) -> tuple[str, dict[str, str]]:
    """(the release that holds the updater's files, their hashes)"""
    for where in ("files-" + tag, tag):
        try:
            _, raw = get(f"https://github.com/{REPO}/releases/download/{where}/SHA256SUMS.txt")
            return where, parse_sums(raw.decode("utf-8", "replace"))
        except urllib.error.HTTPError as e:
            if e.code != 404 or where == tag:
                raise
    raise AssertionError


def parse_sums(text: str) -> dict[str, str]:
    out = {}
    for line in text.splitlines():
        m = SUMLINE.match(line.strip())
        if m:
            out[m.group(2).strip()] = m.group(1)
    return out


def _plain(s: str) -> str:
    s = re.sub(r"^[-*+]\s+", "", s)
    s = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", s)
    s = re.sub(r"[*_`]", "", s)
    return " ".join(s.split())


def clean_note(body: str) -> str:
    """First bullet of the release notes (else the first text line), plain text, one line."""
    lines = [l.strip() for l in body.splitlines()]
    lines = [l for l in lines if l and not l.startswith(("#", "|", "```", ">"))]
    for l in lines:
        if re.match(r"^[-*+]\s+\S", l):
            return _plain(l)
    return _plain(lines[0]) if lines else ""


def release_note(tag: str) -> str:
    try:
        h = {"Accept": "application/vnd.github+json"}
        if os.environ.get("GITHUB_TOKEN"):
            h["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
        _, raw = _get(f"https://api.github.com/repos/{REPO}/releases/tags/{tag}", headers=h, limit=1 << 20)
        return clean_note(json.loads(raw).get("body") or "")
    except Exception:
        return ""


def fallback(kind: str) -> dict:
    name = {"version": "version.json", "stable2": "stable2.json", "stable3": "stable3.json"}.get(kind, "stable.json")
    if kind == "stable3" and not (FALLBACK / name).is_file():
        kind, name = "stable2", "stable2.json"  # before the first version after LAST_OLD: nothing newer for its updater
    doc = json.loads((FALLBACK / name).read_text(encoding="utf-8"))
    if kind == "stable2":
        doc["files"] = [f for f in doc["files"] if f["name"] not in NOT_IN_OLD]
    return doc


def build(kind: str, fetch_tag=latest_tag, fetch_sums=None, fetch_note=release_note) -> tuple[dict, bool]:
    """Returns (document, live). live=False means the fallback file was served."""
    base = fallback("stable")
    try:
        tag = fetch_tag()
        ver = tag[1:]
        if _vt(ver) <= _vt(base["version"]):
            return fallback(kind), False
        if kind == "version" and _vt(ver) > _vt(LAST_OLD):  # its release has no files for the old lists
            return version_doc(ver, fetch_note(tag) or f"New version {ver}; see the release notes."), True
        tag = old_tag(tag)
        ver = tag[1:]
        if fetch_sums is None:
            where, sums = release_sums(tag)
        else:
            where, sums = fetch_sums(tag)
        files = []
        for f in base["files"]:
            h = sums.get(f["name"])
            if not h:
                raise ValueError(f"{f['name']} missing from {tag} SHA256SUMS.txt")
            files.append({"name": f["name"], "sha256": h,
                          "url": f"https://github.com/{REPO}/releases/download/{where}/{f['name']}"})
        note = fetch_note(tag) or f"New version {ver}; see the release notes."
        if kind == "version":
            return version_doc(ver, note), True
        news = f"{ver}: {note}"
        if len(news) > 240:
            news = news[:237].rstrip() + "..."
        doc = {"schema": 1, "version": ver, "news": news, "files": files}
        # extras: 1.9.25+ updaters also install the new Mod Forge from here (older ones ignore the key). The new Mod
        # Forge then cleans stale old .asi copies in update\ / scripts\ / plugins\ at its next start (v2.0.6).
        extras = [{"name": n, "sha256": sums[n], "url": f"https://github.com/{REPO}/releases/download/{where}/{n}"}
                  for n in ("Nioh3ModForge.exe", "Nioh3-Mod-Forge-Linux.tar.gz") if sums.get(n)]
        if extras:
            doc["extras"] = extras
        return doc, True
    except Exception:
        return fallback(kind), False


def asset_name(rel: str) -> str:
    parts = rel.rsplit("/", 2)
    if parts[-1] == "manifest.ini" and len(parts) >= 2:
        return f"{parts[-2]}-manifest.ini"
    return parts[-1]


def build2(fetch_tag=latest_tag, fetch_sums=None, fetch_note=release_note, kind="stable2") -> tuple[dict, bool]:
    """Schema 2 (layout 2) manifest from the Latest release; the fallback file on any error or missing asset."""
    base = fallback(kind)
    try:
        tag = fetch_tag() if kind == "stable3" else old_tag(fetch_tag())
        ver = tag[1:]
        if _vt(ver) <= _vt(base["version"]):
            return base, False
        if fetch_sums is None:
            where, sums = release_sums(tag)
        else:
            where, sums = fetch_sums(tag)
        files = []
        for f in base["files"]:
            a = asset_name(f["name"])
            h = sums.get(a)
            if not h:
                raise ValueError(f"{a} missing from {tag} SHA256SUMS.txt")
            files.append({"name": f["name"], "sha256": h,
                          "url": f"https://github.com/{REPO}/releases/download/{where}/{urllib.parse.quote(a)}"})
        note = fetch_note(tag) or f"New version {ver}; see the release notes."
        news = f"{ver}: {note}"
        if len(news) > 240:
            news = news[:237].rstrip() + "..."
        return {"schema": 2, "version": ver, "news": news, "files": files}, True
    except Exception:
        return base, False


class handler(BaseHTTPRequestHandler):
    def do_GET(self) -> None:  # noqa: N802
        q = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        k = q.get("kind", ["version"])[0]
        kind = k if k in ("stable", "stable2", "stable3") else "version"
        doc, live = build2(kind=kind) if kind in ("stable2", "stable3") else build(kind)
        raw = encode(doc)
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "public, max-age=0, must-revalidate")
        cdn = "s-maxage=900, stale-while-revalidate=86400" if live else "s-maxage=60"
        self.send_header("CDN-Cache-Control", cdn)
        self.send_header("X-Nioh3-Source", "github-release" if live else "fallback")
        self.send_header("X-Nioh3-Files-Release", "1")
        self.end_headers()
        self.wfile.write(raw)


if __name__ == "__main__":
    import sys
    k = sys.argv[1] if len(sys.argv) > 1 else "version"
    print(json.dumps((build2(kind=k) if k in ("stable2", "stable3") else build(k))[0], indent=2))
