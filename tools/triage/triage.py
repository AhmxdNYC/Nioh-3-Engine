r"""triage.py - fast report triage for an AI or a human.

  python -I tools/triage/triage.py 302                 # issue number in the private report repo (+ its logs zip, if any)
  python -I tools/triage/triage.py report.zip          # a Mod Forge report zip
  python -I tools/triage/triage.py C:\path\to\report   # an unpacked report folder

Default: a one-screen overview (versions, mods on/loaded, hard facts such as missing patterns, duplicate loaders,
third-party modules and crash sites, and error/warning counts per area and per mod). Then filter:
  --area NAME         every line of that area with context, the report sections and settings for it
  --mod NAME          one mod: loader status, hooks/patterns, its lines everywhere, its settings
  --grep REGEX        matching lines in every file
  --around FILE:LINE  context around one line
  --all               every error/warning line
  --file NAME         one whole file (substring of its path)
  --json              the REPORT_INDEX.json dict (rebuilt for old reports) plus the facts

An issue is downloaded once into a fresh run folder under C:\uo-scratch-c\triage\<n>\ (or --scratch); later calls reuse
the newest run and its parse cache (triage-cache.json), so a filtered view returns in about a second. --fetch downloads
again into a new run folder. Attachments are untrusted: unpacked with path checks and only ever parsed as text. Run with
`python -I`. Output is redacted (home folders, user names, Steam ids).

The area table, line parser, index and line format are launcher/shrine/linux/report_index.py + area_rules.py
(schema: tools/triage/schema.md). This file only fetches, unpacks, caches and prints.
"""
from __future__ import annotations

import argparse
import glob
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import time
from typing import Dict, List, Optional

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
LINUX = os.path.join(REPO, "launcher", "shrine", "linux")
for _p in (LINUX, HERE):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import area_rules  # noqa: E402  (tools/triage shim -> launcher/shrine/linux/area_rules.py)
import report_index as ri  # noqa: E402
import triage_extra as tx  # noqa: E402
import triage_inputs as ti  # noqa: E402

GH_REPO = "AhmxdNYC/nioh3-engine"
RELEASE_TAG = "report-attachments"
DEFAULT_SCRATCH = r"C:\uo-scratch-c\triage"
CACHE = "triage-cache.json"
_STEAMID = re.compile(r"\b7656119\d{10}\b")
_LEVEL_KINDS = ("log", "snapshot", "events", "crash", "activity", "skipped")


def redact(text: str) -> str:
    return _STEAMID.sub("<steamid>", ri.redact(text))


# ---- one report -------------------------------------------------------------------------------------------------------------
class Report:
    def __init__(self):
        self.label = ""
        self.sources: List[ri.Source] = []
        self.listings: Dict[str, str] = {}
        self.meta: dict = {"settings": {}}
        self.index: Optional[dict] = None
        self.index_from = ""
        self.run_dir = ""
        self.cache = ""          # "hit" / "built" / ""
        self.table: Dict[str, dict] = {}   # path -> {"a": area chars, "l": level chars, "m": [mod idx]}, "mods": names


def _gh(args: List[str]) -> str:
    r = subprocess.run(["gh"] + args, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
    if r.returncode != 0:
        raise SystemExit("gh %s failed: %s" % (" ".join(args[:3]), (r.stderr or r.stdout).strip()[:400]))
    return r.stdout


def fresh_dir(scratch: str, name: str) -> str:
    base = os.path.join(scratch, name)
    os.makedirs(base, exist_ok=True)
    d = os.path.join(base, "run-" + time.strftime("%Y%m%d-%H%M%S"))
    n = 1
    while os.path.exists(d + ("" if n == 1 else "-%d" % n)):
        n += 1
    d = d + ("" if n == 1 else "-%d" % n)
    os.makedirs(d)
    return d


def add_folder(rep: Report, root: str) -> None:
    srcs, listings = ti.folder_sources(root)
    if any(s.path.lower() == "report.txt" for s in srcs):  # the issue snapshot is the bundle's report.txt: keep that copy
        rep.sources = [s for s in rep.sources if s.path != "snapshot.txt"]
        rep.meta["settings"] = {k: v for k, v in rep.meta["settings"].items() if not k.startswith("snapshot/")}
    idx_src = next((s for s in srcs if s.path.lower() == "report_index.json"), None)
    if idx_src is not None:
        try:
            rep.index = json.loads(idx_src.text)
            rep.index_from = idx_src.path
        except ValueError:
            pass
    rep.sources += [s for s in srcs if s.path.lower() not in ("report_index.json", "summary.md", CACHE)]
    rep.listings.update(listings)
    for k, v in ti.folder_meta(srcs, listings).items():
        if k == "settings":
            for p, ini in v.items():
                rep.meta["settings"].setdefault(p, ini)
        elif v and not rep.meta.get(k):
            rep.meta[k] = v


def download_issue(n: int, scratch: str, fetch_zip: bool = True) -> str:
    """gh -> a fresh run folder: issue.json, dl/ (release assets), x<k>/ (unpacked zips). Returns the run folder."""
    d = fresh_dir(scratch, str(n))
    raw = _gh(["issue", "view", str(n), "-R", GH_REPO, "--json", "title,body,comments"])
    with open(os.path.join(d, "issue.json"), "w", encoding="utf-8") as f:
        f.write(raw)
    pats = ti.issue_asset_patterns(json.loads(raw))
    if fetch_zip and pats:
        dl = os.path.join(d, "dl")
        os.makedirs(dl)
        for k, pat in enumerate(pats):
            _gh(["release", "download", RELEASE_TAG, "-R", GH_REPO, "-p", pat + "*", "-D", dl])
            parts = sorted(glob.glob(os.path.join(dl, glob.escape(pat) + "*")))
            if not parts:
                continue
            z = parts[0] if len(parts) == 1 and parts[0].endswith(".zip") else \
                ti.join_parts(parts, os.path.join(d, "joined-%d.zip" % k))
            ti.safe_extract(z, os.path.join(d, "x%d" % k))
            with open(os.path.join(d, "x%d.name" % k), "w", encoding="utf-8") as f:
                f.write(os.path.basename(pat))
    return d


def report_from_run(d: str, n: int) -> Report:
    """A downloaded run folder -> Report (no network)."""
    rep = Report()
    rep.run_dir = d
    with open(os.path.join(d, "issue.json"), encoding="utf-8") as f:
        issue = json.load(f)
    srcs, meta = ti.issue_sources(issue, n, issue.get("title", ""))
    rep.label = "#%d %s" % (n, issue.get("title", ""))
    rep.sources = srcs
    rep.meta.update(meta)
    for x in sorted(glob.glob(os.path.join(d, "x[0-9]*"))):
        if os.path.isdir(x):
            add_folder(rep, x)
            nm = x + ".name"
            if os.path.isfile(nm):
                with open(nm, encoding="utf-8") as f:
                    rep.meta["zip"] = f.read().strip()
    return rep


def newest_run(scratch: str, n: int) -> Optional[str]:
    runs = [r for r in glob.glob(os.path.join(scratch, str(n), "run-*")) if os.path.isfile(os.path.join(r, "issue.json"))]
    return max(runs, key=os.path.getmtime) if runs else None


# ---- parse cache ------------------------------------------------------------------------------------------------------------
def code_sig() -> str:
    """Changes when the parser, rules or this tool change: the cache is then rebuilt."""
    h = hashlib.sha1()
    for p in (os.path.join(LINUX, "report_index.py"), os.path.join(LINUX, "area_rules.py"),
              os.path.join(HERE, "triage.py"), os.path.join(HERE, "triage_extra.py"), os.path.join(HERE, "triage_inputs.py")):
        try:
            st = os.stat(p)
            h.update(("%s|%d|%d;" % (p, st.st_size, int(st.st_mtime))).encode())
        except OSError:
            h.update(p.encode())
    return h.hexdigest()[:16]


def line_table(sources: List[ri.Source]) -> Dict[str, object]:
    """Per line: area (one char, index into AREA_IDS), level (E/W/I, '.' = empty) and owner mod (index into 'mods')."""
    mods: List[str] = [""]
    mod_ix: Dict[str, int] = {"": 0}
    out: Dict[str, object] = {}
    for s in sources:
        if s.kind not in _LEVEL_KINDS:
            continue
        n = len(s.lines)
        a = ["."] * n
        lv = ["."] * n
        m = [0] * n
        for i, ln in ri.iter_lines(s):
            a[i - 1] = chr(48 + area_rules.AREA_IDS.index(ln.area)) if ln.area in area_rules.AREA_IDS else "."
            lv[i - 1] = ln.level
            k = ri.norm_mod(ln.mod or "")
            if k not in mod_ix:
                mod_ix[k] = len(mods)
                mods.append(k)
            m[i - 1] = mod_ix[k]
        out[s.path] = {"a": "".join(a), "l": "".join(lv), "m": m}
    out["\0mods"] = mods
    return out


def save_cache(rep: Report, idx: dict, path: str) -> None:
    data = {"sig": code_sig(), "label": rep.label, "meta": rep.meta, "listings": rep.listings, "index": idx,
            "index_from": rep.index_from,
            "sources": [{"path": s.path, "kind": s.kind, "mtime": s.mtime, "trimmed": s.trimmed, "size": s.size,
                         "text": s.text} for s in rep.sources],
            "table": rep.table}
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, separators=(",", ":"))
    os.replace(tmp, path)


def load_cache(path: str) -> Optional[tuple]:
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError):
        return None
    if data.get("sig") != code_sig():
        return None
    rep = Report()
    rep.label, rep.meta, rep.listings = data["label"], data["meta"], data["listings"]
    rep.index_from = data.get("index_from", "")
    rep.sources = [ri.Source(x["path"], x["text"], size=x["size"], mtime=x["mtime"], trimmed=x["trimmed"], kind=x["kind"])
                   for x in data["sources"]]
    rep.table = data["table"]
    rep.cache = "hit"
    return rep, data["index"]


def build(rep: Report, rebuild: bool = False) -> dict:
    """The index: the bundle's own REPORT_INDEX.json when present (unless --rebuild), else rebuilt from the raw files."""
    if rep.index and not rebuild:
        idx = rep.index
        if rep.meta.get("player_text") and not idx.get("player_text"):
            idx["player_text"] = rep.meta["player_text"]
    else:
        meta = dict(rep.meta)
        meta.setdefault("via", "rebuilt")
        idx = ri.build_index(rep.sources, meta, tx.shipped_defaults(REPO))
        rep.index_from = "rebuilt by triage.py from %d files" % len(rep.sources)
    if not rep.table:
        rep.table = line_table(rep.sources)
    rep.meta["_facts"] = tx.facts(idx, rep.sources, rep.listings)
    rep.meta["_crash_groups"] = tx.crash_groups(rep.sources)
    return idx


def open_report(target: str, scratch: str, fetch: bool = False, fetch_zip: bool = True, rebuild: bool = False) -> tuple:
    """(Report, index) for an issue number / zip / folder, from the run's cache when it is current."""
    t = target.lstrip("#")
    if t.isdigit():
        n = int(t)
        d = None if fetch else newest_run(scratch, n)
        if d is None:
            d = download_issue(n, scratch, fetch_zip)
        cpath = os.path.join(d, CACHE)
        if not rebuild:
            hit = load_cache(cpath)
            if hit:
                hit[0].run_dir = d
                return hit
        rep = report_from_run(d, n)
    elif os.path.isfile(target) and target.lower().endswith(".zip"):
        with open(target, "rb") as f:
            zh = hashlib.sha1(f.read()).hexdigest()[:10]
        base = os.path.join(scratch, "zip-%s-%s" % (re.sub(r"\W+", "-", os.path.splitext(os.path.basename(target))[0])[:50], zh))
        cpath = os.path.join(base, CACHE)
        if not rebuild and not fetch:
            hit = load_cache(cpath)
            if hit:
                hit[0].run_dir = base
                return hit
        if os.path.isdir(os.path.join(base, "x")):
            base = base + "-" + time.strftime("%Y%m%d-%H%M%S")
            cpath = os.path.join(base, CACHE)
        ti.safe_extract(target, os.path.join(base, "x"))
        rep = Report()
        rep.label = os.path.basename(target)
        rep.run_dir = base
        add_folder(rep, os.path.join(base, "x"))
    elif os.path.isdir(target):
        full = os.path.realpath(target)
        base = os.path.join(scratch, "folder-" + hashlib.sha1(full.lower().encode()).hexdigest()[:10])
        os.makedirs(base, exist_ok=True)
        cpath = os.path.join(base, CACHE)
        stamp = _tree_stamp(full)
        if not rebuild:
            hit = load_cache(cpath)
            if hit and hit[0].meta.get("_tree") == stamp:
                hit[0].run_dir = base
                return hit
        rep = Report()
        rep.label = os.path.basename(os.path.normpath(target))
        rep.run_dir = base
        add_folder(rep, full)
        rep.meta["_tree"] = stamp
    else:
        raise SystemExit("not an issue number, a .zip or a folder: %s" % target)
    idx = build(rep, rebuild)
    try:
        save_cache(rep, idx, cpath)
        rep.cache = "built"
    except OSError:
        pass
    return rep, idx


def _tree_stamp(root: str) -> str:
    n, size, newest = 0, 0, 0.0
    for dp, _, fns in os.walk(root):
        for fn in fns:
            try:
                st = os.stat(os.path.join(dp, fn))
            except OSError:
                continue
            n, size, newest = n + 1, size + st.st_size, max(newest, st.st_mtime)
    return "%d/%d/%d" % (n, size, int(newest))


# ---- line views (cached parse) ------------------------------------------------------------------------------------------------
def hits_where(rep: Report, area: Optional[str] = None, levels: str = "", mod: Optional[str] = None,
               grep: Optional[str] = None, file: Optional[str] = None) -> Dict[str, List[int]]:
    rx = re.compile(grep, re.I) if grep else None
    ach = chr(48 + area_rules.AREA_IDS.index(area)) if area else None
    mods = rep.table.get("\0mods", [""])
    ok_mod = tx.mod_matcher(mod) if mod else None
    out: Dict[str, List[int]] = {}
    for s in rep.sources:
        if file and file.lower() not in s.path.lower():
            continue
        if mod and s.kind == "config":
            continue
        t = rep.table.get(s.path)
        if t is None and (area or levels):
            continue
        cand = None
        if ok_mod is not None and not ach and not levels and not rx:
            cand = _mod_candidates(s, t, mods, mod)
        hl = []
        for i, raw in (enumerate(s.lines, 1) if cand is None else ((i, s.lines[i - 1]) for i in cand)):
            if t is not None and i - 1 < len(t["a"]):
                a, lv, mi = t["a"][i - 1], t["l"][i - 1], t["m"][i - 1]
            else:
                a, lv, mi = ".", ".", 0
            if ach and a != ach:
                continue
            if levels and lv not in levels:
                continue
            if ok_mod and not ok_mod(raw, mods[mi], s):
                continue
            if rx and not rx.search(raw):
                continue
            if ach or levels or ok_mod or rx:
                hl.append(i)
        if hl:
            out[s.path] = hl
    return out


def _mod_candidates(s: ri.Source, t: Optional[dict], mods: List[str], mod: str) -> List[int]:
    """Line numbers that can belong to one mod: owned by it in the line table, or naming it / its alias words (one regex
    pass over the whole text instead of one per line)."""
    import bisect
    owned = set()
    if t is not None:
        want = {i for i, m in enumerate(mods) if m and ri.norm_mod(m) == mod}
        owned = {k + 1 for k, mi in enumerate(t["m"]) if mi in want}
    if s.kind not in ("snapshot", "config") and ri.norm_mod(s.mod or "") == mod:
        return list(range(1, len(s.lines) + 1))
    alias = tx.mod_aliases().get(mod)
    rx = re.compile(r"(?i)\b(?:nioh3)?%s\b%s" % (re.escape(mod), ("|" + alias) if alias else ""))
    text = "\n".join(s.lines)
    starts = [0]
    for ln in s.lines[:-1]:
        starts.append(starts[-1] + len(ln) + 1)
    for m in rx.finditer(text):
        owned.add(bisect.bisect_right(starts, m.start()))
    return sorted(owned)


def ini_all(rep: Report) -> Dict[str, Dict[str, Dict[str, str]]]:
    out = {s.path: ri.parse_ini(s.text) for s in rep.sources if s.kind == "config" and s.path.lower().endswith(".ini")}
    for p, ini in rep.meta.get("settings", {}).items():
        out.setdefault(p, ini)
    return out


# ---- printing ---------------------------------------------------------------------------------------------------------------
def header_lines(rep: Report, idx: dict) -> List[str]:
    m = rep.meta
    out = ["Report %s" % rep.label]
    bits = [m.get("kind") or "", ("via " + m["via"]) if m.get("via") else "", m.get("made_utc") or idx.get("made_utc", "")]
    if m.get("zip"):
        bits.append("logs zip " + m["zip"])
    out.append("  " + ", ".join(b for b in bits if b) + "; index: " + (rep.index_from or "-") +
               ("; cache " + rep.cache if rep.cache else ""))
    if rep.run_dir:
        out.append("  run folder: " + rep.run_dir)
    if idx.get("player_text"):
        out.append('  Player: "%s"' % idx["player_text"].replace("\n", " ")[:200])
        named = tx.mods_named(idx["player_text"], idx)
        if named:
            out.append("  Player names: %s (--mod %s)" % (", ".join(named), named[0]))
    return out


def overview(rep: Report, idx: dict) -> List[str]:
    v = idx.get("versions", {})
    out = header_lines(rep, idx)
    sha = tx.enginefix_sha(rep.sources)
    out.append("Versions: mod pack %s | EngineFix %s | Mod Forge %s | game %s (exe stamp %s)" % (
        v.get("mod_pack") or "?", v.get("engine_fix") or (("? (sha256 %s)" % sha) if sha else "?"), v.get("mod_forge") or "-",
        v.get("game_version") or "unknown", v.get("game_exe_stamp") or "?"))
    if v.get("os") or v.get("gpu_vendor"):
        out.append("System: %s, GPU %s" % ((v.get("os") or "?")[:70], v.get("gpu_vendor") or "?"))
    mods = idx.get("mods", {})
    if mods:
        loaded = sorted(n for n, d in mods.items() if d.get("loaded"))
        off = sorted(n for n, d in mods.items() if d.get("enabled") is False or str(d.get("status", "")).startswith("off"))
        out.append("Mods loaded (%d): %s" % (len(loaded), ", ".join(loaded) or "-"))
        out.append("Mods off (%d): %s" % (len(off), ", ".join(off) or "-"))
    else:
        out.append("Mods: no loader log; running modules (snapshot): " + (", ".join(tx.snapshot_modules(rep.sources)) or "-"))
    out += rep.meta.get("_facts") or tx.facts(idx, rep.sources, rep.listings)
    st = idx.get("stalls", [])
    if st:
        out.append("STALL lines: %d, first %s" % (len(st), st[0]["ref"]))
    ch = idx.get("settings_changed", [])
    if ch:
        out.append("Settings changed from shipped defaults: %d (%s%s)" % (
            len(ch), ", ".join("%s=%s" % (c["setting"], c["value"]) for c in ch[:6]), ", ..." if len(ch) > 6 else ""))
    # counts are report_index's own area_table / mod_table (schema.md), not recounted here
    at = {r["area"]: r for r in idx.get("area_table", [])}
    mt = [r for r in idx.get("mod_table", []) if r["errors"] or r["warnings"] or r["stalls"] or r["crashes"]]
    out.append("%-9s %5s %5s %5s %5s %6s   %-14s %5s %5s %5s %5s" % ("area", "err", "warn", "stall", "crash", "lines",
                                                                   "mod", "err", "warn", "stall", "crash"))
    for i in range(max(len(area_rules.AREA_IDS), len(mt))):
        left = " " * 40
        if i < len(area_rules.AREA_IDS):
            a_ = area_rules.AREA_IDS[i]
            r = at.get(a_, {})
            left = "%-9s %5d %5d %5d %5d %6d" % (a_, r.get("errors", 0), r.get("warnings", 0), r.get("stalls", 0),
                                                 r.get("crashes", 0), r.get("lines", 0))
        right = ""
        if i < len(mt):
            m_ = mt[i]
            right = "   %-14s %5d %5d %5d %5d" % (m_["mod"][:14], m_["errors"], m_["warnings"], m_["stalls"], m_["crashes"])
        out.append(left + right)
    out.append("Filters: --area <%s> | --mod <name> | --grep RE | --around FILE:LINE | --all | --file NAME | --json" %
               "|".join(area_rules.AREA_IDS))
    return out


def _default_of(defaults: Dict[str, str], pat: str) -> str:
    pl = pat.lower()
    hits = sorted({v for k, v in defaults.items() if k.lower() == pl or k.lower().split(".", 1)[-1] == pl})
    return "/".join(hits) if hits else "?"


def _settings_rows(sets: List[dict]) -> List[str]:
    defaults = {k.lower(): v for k, v in tx.shipped_defaults(REPO).items()}
    out = []
    for s in sets:
        d = defaults.get(s["setting"].lower())
        mark = "" if d is None else ("  (default)" if tx._norm_val(d) == tx._norm_val(s["value"]) else "  (default %s)" % d)
        out.append("  %s = %s%s  [%s]" % (s["setting"], s["value"], mark, s["file"]))
    return out


def area_view(rep: Report, idx: dict, area: str, context: int, limit: int) -> List[str]:
    if area not in area_rules.AREA_IDS:
        raise SystemExit("unknown area %r; areas: %s" % (area, ", ".join(area_rules.AREA_IDS)))
    out = header_lines(rep, idx) + ["", "== area %s: %s ==" % (area, dict(area_rules.AREAS)[area])]
    secs = tx.AREA_SECTIONS.get(area, [])
    if secs:
        for s in rep.sources:
            if s.kind in ("snapshot", "crash") and (area == "crash" or s.kind == "snapshot"):
                rows = tx.sections(s, secs)
                if rows:
                    out.append("-- report sections (%s) --" % ", ".join(secs))
                    out += rows
                    if area == "crash":
                        break
    out.append("-- %s lines (±%d context; 'path:N:' hit, 'path-N-' context) --" % (area, context))
    out += tx.render_hits(rep.sources, hits_where(rep, area=area), context, limit) or ["  (no %s lines)" % area]
    sets, seen = [], set()
    for x in ri.area_settings(ini_all(rep), area):
        if (x["setting"].lower(), x["value"]) not in seen:
            seen.add((x["setting"].lower(), x["value"]))
            sets.append(x)
    out.append("-- %s settings (%d) --" % (area, len(sets)))
    out += _settings_rows(sets)
    have = {x["setting"].lower().split(".", 1)[-1] for x in sets} | {x["setting"].lower() for x in sets}
    absent = [p for p in area_rules.AREA_SETTINGS.get(area, []) if "*" not in p and p.lower() not in have]
    if absent:
        defaults = tx.shipped_defaults(REPO)
        out.append("  not in this report's settings (shipped default): " + ", ".join(
            "%s (%s)" % (p, _default_of(defaults, p)) for p in absent))
    out += ["", ri.other_areas_note(idx, area)]
    return out


def mod_view(rep: Report, idx: dict, mod: str, context: int, limit: int) -> List[str]:
    """--mod: one mod's loader status, hooks/patterns, lines across every file and its settings."""
    area = area_rules.MOD_AREA.get(mod, "core")
    st = tx.mod_status(idx, mod)
    label = st[0] if st else mod
    out = header_lines(rep, idx) + ["", "== mod %s (area %s) ==" % (label, area)]
    if st:
        d = st[1]
        out.append("  enabled %s, loaded %s, status: %s" % (d.get("enabled"), d.get("loaded"), d.get("status") or "-"))
        out.append("  hooks found %d, missing %d%s" % (d.get("hooks_found", 0), d.get("hooks_missing", 0),
                                                     (": " + "; ".join(d.get("missing", []))) if d.get("missing") else ""))
        for r in d.get("requires", []):
            out.append("  requires %s: %s%s" % (r["mod"], "ok" if r.get("ok") else "NOT MET", (" (" + r["why"] + ")") if r.get("why") else ""))
    else:
        out.append("  not in the loader log of this report")
    lines = tx.render_hits(rep.sources, hits_where(rep, mod=mod), context, limit)
    out.append("-- %s lines ('path:N:' hit, 'path-N-' context) --" % label)
    out += lines or ["  (no lines name %s)" % label]
    sets = tx.mod_settings(ini_all(rep), mod)
    out.append("-- %s settings (%d) --" % (label, len(sets)))
    out += _settings_rows(sets[:120])
    out += ["", ri.other_areas_note(idx, area)]
    return out


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(prog="triage.py", description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("target", help="issue number, report .zip or report folder")
    ap.add_argument("--area", help="area id: " + ", ".join(area_rules.AREA_IDS))
    ap.add_argument("--mod", help="one mod's lines, settings and hook/pattern status (e.g. SoulCores, 'soul cores')")
    ap.add_argument("--grep", help="regex over every file")
    ap.add_argument("--around", help="FILE:LINE context")
    ap.add_argument("--all", action="store_true", help="every error/warning line")
    ap.add_argument("--file", help="print one file (substring of its path); with --grep, only that file")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--context", "-C", type=int, default=2)
    ap.add_argument("--limit", type=int, default=400, help="max output lines for line views")
    ap.add_argument("--fetch", action="store_true", help="download the issue again into a new run folder")
    ap.add_argument("--rebuild", action="store_true", help="ignore the cache and a bundled REPORT_INDEX.json")
    ap.add_argument("--no-zip", action="store_true", help="issue only, do not download the logs zip")
    ap.add_argument("--scratch", default=DEFAULT_SCRATCH)
    a = ap.parse_args(argv)

    rep, idx = open_report(a.target, a.scratch, a.fetch, not a.no_zip, a.rebuild)
    if a.json:
        out = [json.dumps(dict(idx, triage={"facts": rep.meta.get("_facts"), "crash_groups": rep.meta.get("_crash_groups"),
                                             "index_from": rep.index_from,
                                             "run_dir": rep.run_dir}), indent=1)]
    elif a.around:
        out = ri.around(rep.sources, a.around, 15 if a.context == 2 else a.context)
    elif a.grep:
        out = tx.render_hits(rep.sources, hits_where(rep, grep=a.grep, file=a.file), a.context, a.limit)
    elif a.file:
        src = [s for s in rep.sources if a.file.lower() in s.path.lower()]
        out = ["%s:%d: %s" % (s.path, i, l) for s in src for i, l in enumerate(s.lines, 1)][:max(a.limit, 5000)]
        out = out or ["(no file matching %s; files: %s)" % (a.file, ", ".join(s.path for s in rep.sources[:40]))]
    elif a.all:
        out = header_lines(rep, idx) + [""] + tx.render_hits(rep.sources, hits_where(rep, levels="EW"), a.context, max(a.limit, 2000))
    elif a.area:
        out = area_view(rep, idx, a.area, a.context, a.limit)
    elif a.mod:
        out = mod_view(rep, idx, tx.resolve_mod(a.mod, idx), a.context, a.limit)
    else:
        out = overview(rep, idx)
    text = redact("\n".join(out)) + "\n"
    stream = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace", newline="\n")
    stream.write(text)
    stream.flush()
    stream.detach()
    return 0


if __name__ == "__main__":
    sys.exit(main())
