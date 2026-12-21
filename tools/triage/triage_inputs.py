"""triage inputs: turn a GitHub report issue, a report zip or a report folder into report_index Sources + meta.

Pure parsing here (no network, no subprocess); triage.py does the fetching. Everything a report carries is untrusted
data: it is only ever read as text, never executed or imported, and zip members are checked against path escape.

Issue layouts (site/feedback-api/report_api.py and the EngineFix crash uploader):
  * player report: the record JSON is cut into 60000-char slices: the first in the issue body's ```json block, the rest in
    comments "Part i/N" + ```json block. Joined in order they parse as one JSON object (kind=player).
  * crash report: "### Automatic crash report" body with the record in <details> "Full record (JSON)" (event=crash).
  * a "Mod Forge logs bundle" comment names the draft release assets: `report-<n>-<id>-<sha>.zip*` (maybe .partXofY).
"""
from __future__ import annotations

import json
import os
import re
import time
import zipfile
from datetime import datetime, timezone
from typing import Dict, Iterable, List, Optional, Tuple

from report_index import Source

MAX_FILE_BYTES = 40 * 1024 * 1024       # one text file read into memory at most
MAX_ZIP_TOTAL = 400 * 1024 * 1024       # sum of uncompressed member sizes we accept
SKIP_FILES = {"tree.tsv", "dumps.tsv", "manifest.txt"}  # listings, not logs: read separately by triage_extra

_JSON_BLOCK = re.compile(r"```json\r?\n(.*?)\r?\n```", re.S)
_PART = re.compile(r"^\s*Part (\d+)/(\d+)")
_ASSETS = re.compile(r"assets `(report-[\w.-]+?\.zip)\*?`")
_CUT = re.compile(r"\.\.\.\((\d+) bytes cut\)\.\.\.")


# ---- GitHub issue ---------------------------------------------------------------------------------------------------------
def issue_record(issue: dict) -> Tuple[Optional[dict], str]:
    """(record dict or None, kind 'player' | 'crash' | '') from `gh issue view --json body,comments` output."""
    body = issue.get("body") or ""
    comments = [c.get("body") or "" for c in issue.get("comments") or []]
    if "Automatic crash report" in body:
        blocks = _JSON_BLOCK.findall(body)
        for b in reversed(blocks):
            try:
                rec = json.loads(b)
            except ValueError:
                continue
            if isinstance(rec, dict):
                return rec, "crash"
        return None, "crash"
    m = _JSON_BLOCK.search(body)
    if not m:
        return None, ""
    parts = {1: m.group(1)}
    total = 1
    for c in comments:
        pm = _PART.match(c)
        bm = _JSON_BLOCK.search(c)
        if pm and bm:
            parts[int(pm.group(1))] = bm.group(1)
            total = max(total, int(pm.group(2)))
    joined = "".join(parts[i] for i in sorted(parts))
    try:
        rec = json.loads(joined)
    except ValueError:
        return None, "player"   # a part is missing (deleted comment) or GitHub cut the body
    return (rec if isinstance(rec, dict) else None), (rec.get("kind") or "player") if isinstance(rec, dict) else ""


def issue_asset_patterns(issue: dict) -> List[str]:
    """Release asset name prefixes ('report-<n>-<id8>-<sha12>.zip') named by the bundle comment."""
    out: List[str] = []
    for text in [issue.get("body") or ""] + [c.get("body") or "" for c in issue.get("comments") or []]:
        for m in _ASSETS.finditer(text):
            if m.group(1) not in out:
                out.append(m.group(1))
    return out


def _crash_text(rec: dict) -> str:
    """The crash record as a crash-report-shaped text (so 'reason:' / 'Nioh3.exe+0x..' parse like a crash file)."""
    f = rec.get("fields") or {}
    lines = ["Nioh 3 mod crash record (from the GitHub issue)",
             "time:      " + str(rec.get("t", "")),
             "reason:    " + str(f.get("reason", "")),
             "mod:       %s %s" % (rec.get("mod", ""), rec.get("ver", "")),
             "game:      Nioh3.exe stamp %s size %s" % (f.get("game_stamp", ""), f.get("game_size", "")),
             "", "-- exception --",
             "code:      %s %s" % (f.get("code", ""), rec.get("exc_name", "")),
             "address:   %s+%s" % (f.get("module", ""), f.get("offset", "")),
             "access:    " + str(rec.get("access", ""))]
    for k in ("stack", "frames", "stack_modules"):
        if isinstance(rec.get(k), list):
            lines += ["", "-- stack --"] + ["  " + str(x) for x in rec[k][:40]]
    return "\n".join(lines) + "\n"


def _crash_stack_from_body(body: str) -> List[str]:
    m = re.search(r"Top of stack:\s*```\r?\n(.*?)```", body or "", re.S)
    return [l.strip() for l in m.group(1).splitlines() if l.strip()] if m else []


def record_settings(rec: dict) -> Dict[str, Dict[str, Dict[str, str]]]:
    """Crash records carry settings.values [{mod, section, key, value}] -> {'issue/<mod>.ini': {section: {key: value}}}."""
    out: Dict[str, Dict[str, Dict[str, str]]] = {}
    vals = ((rec.get("settings") or {}).get("values")) if isinstance(rec.get("settings"), dict) else None
    for v in vals or []:
        if not isinstance(v, dict) or not v.get("key"):
            continue
        path = "crash-settings/%s.ini" % (v.get("mod") or "mod")
        out.setdefault(path, {}).setdefault(str(v.get("section", "")), {})[str(v["key"])] = str(v.get("value", ""))
    return out


_SET_HDR = re.compile(r"^-- (?:mod settings|[\w ]+ settings) \(([^,)]+?\.ini)(?:, [^)]*)?\)")


def snapshot_settings(text: str, prefix: str = "snapshot") -> Dict[str, Dict[str, Dict[str, str]]]:
    """Settings quoted inside a snapshot / crash file:
      '-- mod settings (Nioh3EngineFix.ini), comments removed --' then '  [Section]' / '  Key = value' lines, and the
      performance block's '  mod: Perf: A=1 B=2' / '    VRR: ...' one-line sections."""
    out: Dict[str, Dict[str, Dict[str, str]]] = {}
    cur_file = ""
    cur_sec = ""
    in_mod_line = False
    for raw in (text or "").replace("\r\n", "\n").split("\n"):
        h = _SET_HDR.match(raw)
        if h:
            cur_file = "%s/%s" % (prefix, h.group(1).replace("\\", "/").rsplit("/", 1)[-1])
            cur_sec = ""
            out.setdefault(cur_file, {})
            in_mod_line = False
            continue
        if raw.startswith("-- "):
            cur_file = ""
            in_mod_line = False
        if cur_file:
            t = raw.strip()
            if t.startswith("[") and t.endswith("]"):
                cur_sec = t[1:-1].strip()
                out[cur_file].setdefault(cur_sec, {})
            elif "=" in t and cur_sec and not t.startswith(";"):
                k, v = t.split("=", 1)
                out[cur_file][cur_sec][k.strip()] = v.strip()
            continue
        mm = re.match(r"^\s+mod: (\w+): (.*)$", raw)
        cont = re.match(r"^    (\w+): (\w+=.*)$", raw) if in_mod_line else None
        if mm or cont:
            in_mod_line = True
            sec, body = (mm or cont).group(1), (mm or cont).group(2)
            path = "%s/Nioh3EngineFix.ini(perf line)" % prefix
            d = out.setdefault(path, {}).setdefault(sec, {})
            for kv in re.finditer(r"(\w+)=(\S*)", body):
                d[kv.group(1)] = kv.group(2)
        elif in_mod_line and not raw.startswith("    "):
            in_mod_line = False
    return {k: v for k, v in out.items() if any(v.values())}


def issue_sources(issue: dict, number: int = 0, title: str = "") -> Tuple[List[Source], dict]:
    """Sources + meta (for report_index.build_index) from one issue."""
    rec, kind = issue_record(issue)
    meta: dict = {"issue": number, "title": title, "kind": kind, "settings": {}}
    sources: List[Source] = []
    body = issue.get("body") or ""
    if rec is None:
        sources.append(Source("issue.md", body, kind="log"))
        m = re.search(r"^> (.+)$", body, re.M)
        meta["player_text"] = m.group(1).strip() if m else ""
        return sources, meta
    meta["made_utc"] = rec.get("t", "")
    meta["via"] = rec.get("via", "")
    if kind == "crash":
        f = rec.get("fields") or {}
        meta["mod_version"] = rec.get("ver", "")
        if (rec.get("mod") or "").lower() == "enginefix":
            meta["engine_fix"] = rec.get("ver", "")
        if f.get("game_stamp"):
            meta["game_stamp"] = f["game_stamp"]
        meta["crash"] = {"at": "%s+%s" % (f.get("module", ""), f.get("offset", "")), "code": f.get("code", ""),
                         "reason": f.get("reason", ""), "access": rec.get("access", ""),
                         "stack": _crash_stack_from_body(body)[:12]}
        txt = _crash_text(rec)
        st = _crash_stack_from_body(body)
        if st and "\n-- stack --\n" not in txt:
            txt += "\n-- stack (issue body) --\n" + "\n".join("  " + s for s in st) + "\n"
        mods = re.search(r"^- Mods: (.+)$", body, re.M)
        if mods:
            txt += "\n-- mods (issue body) --\n" + "\n".join("  " + m.strip() for m in mods.group(1).split(",")) + "\n"
        loaded = re.search(r"^- Loaded modules at crash[^:]*: (.+)$", body, re.M)
        if loaded:
            txt += "\n-- loaded modules (issue body) --\n" + "\n".join(
                "  " + m.strip() for m in loaded.group(1).split(";")[0].split(",")) + "\n"
        sources.append(Source("crash.txt", txt, kind="crash"))
        meta["settings"].update(record_settings(rec))
        return sources, meta
    meta["player_text"] = (rec.get("player_text") or "").strip()
    ver = rec.get("ver", "")
    if (rec.get("via") or "").lower().startswith("modforge"):
        meta["forge_version"] = ver
    else:  # the in-game Report box is EngineFix's: its "ver" is the EngineFix / mod pack version
        meta["mod_version"] = ver
        meta["engine_fix"] = ver
    if rec.get("perf"):
        meta["perf"] = rec["perf"]
    snap = rec.get("snapshot") or ""
    if snap:
        sources.append(Source("snapshot.txt", snap, kind="snapshot"))
        meta["settings"].update(snapshot_settings(snap, "snapshot"))
    ev = []
    for e in rec.get("events") or []:
        if not isinstance(e, dict):
            continue
        f = e.get("fields") or {}
        line = f.get("line") if isinstance(f, dict) else None
        if line is None:
            line = "%s %s" % (e.get("event", ""), json.dumps(f, sort_keys=True)[:300])
        ev.append("%s\t%s" % (re.sub(r"\W", "", str(e.get("mod") or "event")) or "event", str(line).replace("\n", " ")))
    if ev:
        sources.append(Source("events.log", "\n".join(ev) + "\n", kind="events"))
    return sources, meta


# ---- zip / folder ---------------------------------------------------------------------------------------------------------
def join_parts(paths: Iterable[str], out_path: str) -> str:
    """'x.zip.part1of2', 'x.zip.part2of2' -> out_path (bytes concatenated in part order). A single plain .zip is copied."""
    def order(p: str) -> int:
        m = re.search(r"\.part(\d+)of\d+$", p)
        return int(m.group(1)) if m else 0
    with open(out_path, "wb") as out:
        for p in sorted(paths, key=order):
            with open(p, "rb") as f:
                while True:
                    b = f.read(1 << 20)
                    if not b:
                        break
                    out.write(b)
    return out_path


def safe_extract(zip_path: str, dest: str) -> List[str]:
    """Extract every regular member under dest; refuse absolute paths, '..', drive letters, links and zip bombs."""
    dest_real = os.path.realpath(dest)
    os.makedirs(dest_real, exist_ok=True)
    written: List[str] = []
    with zipfile.ZipFile(zip_path) as z:
        total = 0
        for info in z.infolist():
            total += info.file_size
            if total > MAX_ZIP_TOTAL:
                raise ValueError("zip expands past %d MB" % (MAX_ZIP_TOTAL >> 20))
        for info in z.infolist():
            name = info.filename.replace("\\", "/")
            if info.is_dir() or not name.strip("/"):
                continue
            if name.startswith("/") or re.match(r"^[A-Za-z]:", name) or ".." in name.split("/"):
                raise ValueError("unsafe member path: %r" % info.filename)
            if (info.external_attr >> 16) & 0o170000 == 0o120000:
                raise ValueError("symlink member: %r" % info.filename)
            target = os.path.realpath(os.path.join(dest_real, *name.split("/")))
            if not target.startswith(dest_real + os.sep):
                raise ValueError("member escapes dest: %r" % info.filename)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(info) as src, open(target, "wb") as out:
                left = MAX_FILE_BYTES * 4
                while True:
                    b = src.read(1 << 20)
                    if not b:
                        break
                    left -= len(b)
                    if left < 0:
                        raise ValueError("member too large: %r" % info.filename)
                    out.write(b)
            try:  # keep the player's file time: report_index sorts crash files by it
                ts = time.mktime(info.date_time + (0, 0, -1))
                os.utime(target, (ts, ts))
            except (OverflowError, ValueError, OSError):
                pass
            written.append(name)
    return written


def read_text(path: str) -> Optional[str]:
    """File as text, or None for binaries / oversize files."""
    try:
        if os.path.getsize(path) > MAX_FILE_BYTES:
            return None
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return None
    if b"\x00" in data[:4096] and not data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return None
    for enc in ("utf-8-sig", "utf-16") if data.startswith((b"\xff\xfe", b"\xfe\xff")) else ("utf-8-sig",):
        try:
            return data.decode(enc)
        except UnicodeDecodeError:
            pass
    return data.decode("utf-8", "replace")


def crash_time(path: str, text: str) -> str:
    """'2026-12-20T03:18:29' from a crash file's 'time:' line, else from its '-crash-YYYYMMDD-HHMMSS' name ('' if none).
    Player-local time, so only good for ordering crash files of one report."""
    m = re.search(r"(?m)^time:\s+(\d{4}-\d\d-\d\d)[ T](\d\d:\d\d:\d\d)", text[:2000])
    if m:
        return m.group(1) + "T" + m.group(2)
    m = re.search(r"-(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d)(\d\d)\.", path)
    return "%s-%s-%sT%s:%s:%s" % m.groups() if m else ""


def folder_sources(root: str, prefix: str = "") -> Tuple[List[Source], Dict[str, str]]:
    """Every text file under root as a Source (path relative to root, '/'), plus the listing files (tree.tsv ...) apart."""
    sources: List[Source] = []
    listings: Dict[str, str] = {}
    root = os.path.realpath(root)
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for fn in sorted(filenames):
            full = os.path.join(dirpath, fn)
            if os.path.islink(full):
                continue
            rel = os.path.relpath(full, root).replace("\\", "/")
            text = read_text(full)
            if text is None:
                continue
            if fn.lower() in SKIP_FILES:
                listings[rel] = text
                continue
            cut = sum(int(m.group(1)) for m in _CUT.finditer(text))
            mtime = datetime.fromtimestamp(os.path.getmtime(full), timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
            src = Source(prefix + rel, text, size=len(text.encode("utf-8", "replace")) + cut, mtime=mtime, trimmed=cut)
            if src.kind == "crash":  # bundles stamp every member with the zip time: the crash's own time orders them
                mtime = crash_time(rel, text)
                if mtime:
                    src.mtime = mtime
            sources.append(src)
    return sources, listings


def folder_meta(sources: List[Source], listings: Dict[str, str]) -> dict:
    """Meta a Mod Forge bundle tells about itself (report.txt header, forge-state/last-launch.json)."""
    meta: dict = {"settings": {}}
    for s in sources:
        n = s.path.lower().rsplit("/", 1)[-1]
        if n == "report.txt":
            m = re.search(r"^Mod Forge: v?(\d+\.\d+\.\d+)", s.text, re.M)
            if m:
                meta["forge_version"] = m.group(1)
            m = re.search(r"category: (.+)$", s.text, re.M)
            if m:
                meta["category"] = m.group(1).strip()
        if s.kind == "snapshot" or s.kind == "crash":
            for k, v in snapshot_settings(s.text, s.path.rsplit(".", 1)[0]).items():
                if not k.endswith("(perf line)") or s.kind == "snapshot":
                    meta["settings"].setdefault(k, v)
    for s in sources:
        if s.path.lower().endswith("nioh3-update-result.json"):
            try:
                ur = json.loads(s.text)
            except ValueError:
                ur = {}
            if isinstance(ur, dict) and ur.get("ok") and ur.get("version"):
                meta["mod_version"] = str(ur["version"])
    if "manifest.txt" in listings:
        m = re.search(r"made (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) UTC", listings["manifest.txt"])
        if m:
            meta["made_utc"] = m.group(1).replace(" ", "T") + "Z"
    return meta
