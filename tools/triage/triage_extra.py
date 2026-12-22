"""triage extras on top of report_index: shipped defaults, module inventory, crash grouping, hard facts, one-mod view.

Pure logic (the only file reads are the repo's own shipped .ini files in shipped_defaults). The area tables, the line
parser, the index and the line format all live in launcher/shrine/linux (report_index.py / area_rules.py): nothing here
re-decides which area a line belongs to.
"""
from __future__ import annotations

import os
import re
import sys
from typing import Dict, List, Optional, Tuple

from area_rules import LATEST_GAME, MOD_AREA
from report_index import Source, norm_mod, parse_ini

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import modlist  # noqa: E402

# ---- shipped defaults -----------------------------------------------------------------------------------------------------
# Whose settings file is which comes from the manifests (Ini=), so a setting that moves to another mod is still found. When another mod's ini has the same Section.Key with a different default, the key is dropped (we
# cannot tell which file a flat "Section.Key" default means, and a wrong default would print a false "changed").

def defaults_from_texts(texts: List[Tuple[str, str]]) -> Dict[str, str]:
    """[(path, ini text)] -> {'Section.Key': default}. Manifest [Row] Section/Key/Default rows count as defaults too."""
    out: Dict[str, str] = {}
    bad = set()

    def put(k: str, v: str) -> None:
        kl = k.lower()
        if kl in bad:
            return
        have = next((ok for ok in out if ok.lower() == kl), None)
        if have is None:
            out[k] = v
        elif _norm_val(out[have]) != _norm_val(v):
            bad.add(kl)
            del out[have]
    for path, text in texts:
        if path.lower().endswith("manifest.ini"):
            for row in re.split(r"(?m)^\s*\[Row\]\s*$", text)[1:]:
                kv = dict((m.group(1).lower(), m.group(2).strip()) for m in re.finditer(r"(?m)^\s*(\w+)\s*=\s*(.*?)\s*$", row))
                if kv.get("section") and kv.get("key") and "default" in kv:
                    put(kv["section"] + "." + kv["key"], kv["default"].split(";", 1)[0].strip())
            continue
        for sec, kv in parse_ini(text).items():
            for k, v in kv.items():
                put(sec + "." + k, v)
    return out


def _norm_val(v: str) -> str:
    v = (v or "").strip().strip('"').lower()
    try:
        f = float(v)
        return repr(f)
    except ValueError:
        return v


_DEFAULTS_CACHE: Dict[str, Dict[str, str]] = {}


def shipped_defaults(repo: str) -> Dict[str, str]:
    if repo in _DEFAULTS_CACHE:
        return _DEFAULTS_CACHE[repo]
    _DEFAULTS_CACHE[repo] = _shipped_defaults(repo)
    return _DEFAULTS_CACHE[repo]


def _shipped_defaults(repo: str) -> Dict[str, str]:
    mods = modlist.mods(repo)
    paths = [m.ini for m in mods if m.ini and m.ini.is_file()] + [m.path / "manifest.ini" for m in mods if (m.path / "manifest.ini").is_file()]
    return defaults_from_texts([(str(p), p.read_text(encoding="utf-8-sig", errors="replace")) for p in paths])


_BY_FILE_CACHE: Dict[str, Dict[str, Dict[str, str]]] = {}


def shipped_default(repo: str, setting: str, file: str) -> Optional[str]:
    """The default of "Section.Key" seen in `file`: from the shipped file of that name, else from whichever mod has the key now (a
    report of an older version). None = not known."""
    if repo not in _BY_FILE_CACHE:
        _BY_FILE_CACHE[repo] = {m.ini.name.lower(): {("%s.%s" % (sec, k)).lower(): v for sec, kv in parse_ini(m.ini.read_text(
            encoding="utf-8-sig", errors="replace")).items() for k, v in kv.items()} for m in modlist.mods(repo) if m.ini and m.ini.is_file()}
    own = _BY_FILE_CACHE[repo].get(file.replace("\\", "/").rsplit("/", 1)[-1].lower(), {}).get(setting.lower())
    if own is not None:
        return own
    return next((v for k, v in shipped_defaults(repo).items() if k.lower() == setting.lower()), None)


# ---- module inventory -----------------------------------------------------------------------------------------------------
# Files the game itself or the GPU/launcher stack ship next to Nioh3.exe: not mods.
_GAME_FILES = re.compile(r"(?i)^(steam_api64|amd_ags_x64|sl\.\w+|nvngx\w*|libxe(ss|ll)\w*|dxcompiler|dxil|ffx\w*|"
                         r"amd_fidelityfx\w*|d3d12core|d3d12sdklayers|winmm|dinput8|version|dxgi)\.dll$")
_OUR_LOADER = {"nioh3engine.asi", "core.dll", "dinput8.dll", "winmm.dll"}


def is_ours(filename: str) -> bool:
    n = filename.replace("\\", "/").rsplit("/", 1)[-1].lower()
    if n in _OUR_LOADER:
        return True
    m = re.match(r"^nioh3(\w+)\.(dll|asi)$", n)
    return bool(m and norm_mod(m.group(1)) in MOD_AREA) or n in {x.dll.lower() for x in modlist.mods()}


_MOD_PATH = re.compile(r"(?i)([A-Z]:\\[^\r\n\t|]*?\\([\w .()+-]+\.(?:asi|dll)))\b")


_LOADER_DIRS = ("", "scripts", "plugins", "update")   # folders an ASI loader scans


def game_modules(sources: List[Source], listings: Dict[str, str]) -> List[Tuple[str, str]]:
    """(game-relative path, where seen) for each .asi/.dll seen LOADED from inside the game folder (snapshot / crash
    'loaded modules' lists, crash-issue Mods: line), plus .asi/.dll files tree.tsv lists where an ASI loader picks them
    up (game root, scripts/, plugins/, update/). Backup folders and the game's own files are not mods."""
    roots = set()
    seen: Dict[str, str] = {}
    for s in sources:
        for m in re.finditer(r"(?im)^\s*Game folder:\s*(.+?)\s*$", s.text):
            roots.add(m.group(1).rstrip("\\").lower())
        for m in re.finditer(r"(?i)([A-Z]:\\[^\r\n\t|]*?)\\Nioh3(?:\.exe|Engine\.asi)\b", s.text):
            roots.add(m.group(1).lower())
    roots = {r for r in roots if not re.search(r"\\(scripts|update|plugins|mods|performance)$", r)}
    for s in sources:
        if s.kind not in ("snapshot", "crash"):
            continue
        sec = ""
        for i, line in enumerate(s.lines, 1):
            if line.startswith("-- "):
                sec = line.lower()
                continue
            if "loaded modules" not in sec:
                continue
            for m in _MOD_PATH.finditer(line):
                full = m.group(1).lower()
                root = next((r for r in sorted(roots, key=len, reverse=True) if full.startswith(r + "\\")), None)
                if root is None:
                    continue
                rel = m.group(1)[len(root) + 1:].replace("\\", "/")
                seen.setdefault(rel, "%s:%d" % (s.path, i))
        if s.path.endswith("crash.txt"):
            for m in re.finditer(r"(?m)^  ([\w.+-]+\.asi)\b", s.text):
                seen.setdefault(m.group(1), s.path)
    for line in listings.get("tree.tsv", "").splitlines():
        p = line.split("\t", 1)[0].replace("\\", "/")
        if re.search(r"(?i)\.asi$", p) and p.rsplit("/", 1)[0].lower() in _LOADER_DIRS or \
                (re.search(r"(?i)\.asi$", p) and "/" not in p):
            seen.setdefault(p, "tree.tsv")
    return sorted(seen.items())


def module_findings(mods: List[Tuple[str, str]]) -> Tuple[List[Tuple[str, str]], Dict[str, List[str]]]:
    """(third-party (path, ref)), {filename: [paths]} for an .asi present in more than one loader folder."""
    third = []
    by_name: Dict[str, List[str]] = {}
    for path, where in mods:
        name = path.rsplit("/", 1)[-1]
        if re.search(r"(?i)backup|nioh3-old-asi", path) or _GAME_FILES.match(name):
            continue
        if not is_ours(name):
            third.append((path, where))
        if name.lower().endswith(".asi"):
            by_name.setdefault(name.lower(), []).append(path)
    dups = {n: ps for n, ps in by_name.items() if len(ps) > 1}
    return third, dups


def enginefix_sha(sources: List[Source]) -> str:
    """First 8 hex of the running Nioh3EngineFix module's sha256 (snapshots / crash files list it under '-- mod build --'),
    newest crash file or snapshot first. Lets two reports be compared when no version string was written."""
    best = ("", "")
    for s in sources:
        if s.kind not in ("snapshot", "crash"):
            continue
        m = re.search(r"Nioh3EngineFix\.(?:dll|asi)\s+sha256 ([0-9a-f]{8})", s.text)
        if m and (s.mtime or "") >= best[0]:
            best = (s.mtime or "", m.group(1))
    return best[1]


# ---- crashes --------------------------------------------------------------------------------------------------------------
def crash_groups(sources: List[Source]) -> List[dict]:
    """Crash files grouped by fault address: [{at, count, verdict, reason, files}] most frequent first."""
    groups: Dict[str, dict] = {}
    seen_text = set()
    for s in sources:
        if s.kind != "crash":
            continue
        t = s.text
        h = hash(t)
        if h in seen_text:   # "-crash-latest.txt" is a copy of the newest dated file; root + Performance copies too
            continue
        seen_text.add(h)
        m = re.search(r"(?m)^address:\s+\S+ = (\S+)|^address:\s+(\S+\+0x[0-9A-Fa-f]+)", t)
        at = (m.group(1) or m.group(2)) if m else ""
        if not at:
            m = re.search(r"((?:Nioh3\.exe|[\w.]+\.(?:dll|asi))\+0x[0-9A-Fa-f]+)", t)
            at = m.group(1) if m else "?"
        v = re.search(r"(?m)^verdict:\s+(.+)$", t)
        r = re.search(r"(?m)^reason:\s+(.+)$", t)
        g = groups.setdefault(at, {"at": at, "count": 0, "verdict": "", "reason": "", "files": [], "newest": ""})
        g["count"] += 1
        if (s.mtime or "") >= g["newest"]:
            g["newest"], g["newest_file"] = s.mtime or "", s.path
        g["verdict"] = g["verdict"] or (v.group(1).strip()[:120] if v else "")
        g["reason"] = g["reason"] or (r.group(1).strip()[:100] if r else "")
        g["files"].append(s.path)
    out = sorted(groups.values(), key=lambda g: g["newest"], reverse=True)  # ties: the newest crash site first
    return sorted(out, key=lambda g: -g["count"])


# ---- area-specific facts printed with --area ------------------------------------------------------------------------------
# Snapshot / crash-file sections that hold the numbers for an area (these sections are tables, not tagged log lines).
AREA_SECTIONS: Dict[str, List[str]] = {
    "stream": ["loading times", "asset loading"],
    "load": ["loading times", "previous session key log lines"],
    "fps": ["performance (last ~10 s)"],
    "crash": ["exception", "stack", "who crashed", "newest access violation"],
    "update": ["last launch", "installed mods", "clash / loader state", "health + mods"],
    "training": ["Training session / summoned bosses", "Fights"],
    "rush": ["Training session / summoned bosses", "Fights"],
}


def sections(src: Source, names: List[str], max_lines: int = 40) -> List[str]:
    """'path:N: line' rows of the '-- <name> ... --' sections of one snapshot / crash text."""
    out: List[str] = []
    lines = src.lines
    i = 0
    while i < len(lines):
        h = lines[i]
        if h.startswith("-- ") and any(h[3:].lower().startswith(n.lower()) for n in names):
            out.append("%s:%d: %s" % (src.path, i + 1, h))
            j = i + 1
            n = 0
            while j < len(lines) and not lines[j].startswith("-- "):
                if n < max_lines:
                    out.append("%s-%d- %s" % (src.path, j + 1, lines[j][:300]))
                n += 1
                j += 1
            if n > max_lines:
                out.append("   ...(%d more lines: --around %s:%d)" % (n - max_lines, src.path, i + 1 + max_lines))
            i = j
            continue
        i += 1
    return out


# ---- loader copies --------------------------------------------------------------------------------------------------------
def _folder(path: str) -> str:
    return path.rsplit("/", 1)[0] if "/" in path else "(game folder)"


def loader_copy_facts(idx: dict, dups: Dict[str, List[str]], seen: List[str]) -> List[str]:
    """Nioh3Engine.asi copies. With the index's loader_copies (report_index, schema.md): count, the active copy, inert
    copies, copies moved aside, and unguarded copies with the index's note. A copy outside the game folder only does
    anything when <its folder>/Common/Core.dll exists. Without loader_copies (older index): the duplicate list, marking
    the folder where Common\\Core.dll was seen."""
    lc = idx.get("loader_copies") if "loader_copies" in idx else False
    if isinstance(lc, dict):
        n = max(lc.get("mapped") or 0, lc.get("registered") or 0, len(lc.get("inert") or []) + (1 if lc.get("active") else 0))
        if n <= 1 and not lc.get("moved") and not lc.get("unguarded"):
            return []
        out = ["%d copies of Nioh3Engine.asi%s" % (n, (" (" + ", ".join(lc["refs"][:2]) + ")") if lc.get("refs") else "")]
        if lc.get("active"):
            out.append("  active " + lc["active"])
        out += ["  inert  " + p for p in lc.get("inert") or []]
        if not lc.get("active") and not lc.get("inert"):
            out += ["  copy   %s (folder %s)" % (p, _folder(p.replace("\\", "/"))) for p in lc.get("copies") or []]
        out += ["  moved  " + p for p in lc.get("moved") or []]
        if lc.get("unguarded"):
            out.append("  unguarded %d: %s" % (lc["unguarded"], lc.get("note") or ""))
        return out
    if lc is None:   # the index looked and nothing mentions a copy
        return []
    paths = dups.get("nioh3engine.asi")
    if not paths:
        return []
    low = {p.lower().replace("\\", "/") for p in seen}
    rows = []
    for p in paths:
        d = _folder(p)
        core = ("common/core.dll" if d == "(game folder)" else d.lower() + "/common/core.dll") in low
        rows.append("%s (folder %s%s)" % (p, d, ", has Common\\Core.dll" if core else ""))
    return ["%d copies of Nioh3Engine.asi (only the one whose folder has Common\\Core.dll is active): %s" % (
        len(paths), "; ".join(rows))]


# ---- hard facts -------------------------------------------------------------------------------------------------------------
def facts(idx: dict, sources: List[Source], listings: Dict[str, str]) -> List[str]:
    """Only things the report states outright: old game build, Requires= not met, enabled-but-not-loaded, missing
    patterns, one loader in several folders, third-party modules, crash sites with the crash file's own verdict."""
    out: List[str] = []
    v = idx.get("versions", {})
    mods = idx.get("mods", {})
    if v.get("game_up_to_date") is False:
        out.append("Game exe %s (stamp %s), not the latest %s." % (v.get("game_version"), v.get("game_exe_stamp"), LATEST_GAME))
    unmet = ["%s needs %s%s" % (n, r["mod"], (" (" + r["why"] + ")") if r.get("why") else "") for n, d in mods.items()
             for r in d.get("requires", []) if r.get("ok") is False and (d.get("enabled") or d.get("loaded"))]
    if unmet:
        out.append("Requires= not met: " + "; ".join(unmet[:6]))
    failed = ["%s (%s)" % (n, str(d.get("status", ""))[:60]) for n, d in mods.items()
              if d.get("enabled") and d.get("loaded") is False and not str(d.get("status", "")).startswith("off")]
    if failed:
        out.append("Enabled, not loaded: " + ", ".join(failed[:6]))
    for n, d in mods.items():
        if d.get("hooks_missing"):
            out.append("Missing patterns: %s %d%s - %s" % (n, d["hooks_missing"], (" (%d found)" % d["hooks_found"]) if
                                                          d.get("hooks_found") else "", "; ".join(d.get("missing", [])[:4])))
    md = idx.get("modules")
    if isinstance(md, dict):   # report_index's own module inventory (third_party, duplicates)
        third = [(p, "") for p in md.get("third_party", [])]
        dups = {d["module"].lower(): list(d.get("copies", [])) for d in md.get("duplicates", []) if d.get("module")}
        seen: List[str] = []
    else:                      # an older bundled index: our own scan
        mods_seen = game_modules(sources, listings)
        third, dups = module_findings(mods_seen)
        seen = [p for p, _ in mods_seen]
    out += loader_copy_facts(idx, dups, seen)
    for name, paths in sorted(dups.items()):
        if name != "nioh3engine.asi":
            out.append("%d copies of %s: %s" % (len(paths), paths[0].rsplit("/", 1)[-1], ", ".join(paths)))
    if third:
        out.append("Third-party modules: " + ", ".join(p for p, _ in third[:8]) + (" (+%d)" % (len(third) - 8) if len(third) > 8 else ""))
    rec = idx.get("crash", {}).get("record")
    if rec:
        out.append("Crash record: %s %s at %s" % (rec.get("code", ""), rec.get("access", ""), rec.get("at", "")))
    groups = crash_groups(sources)
    if groups:
        out.append("Crash sites (%d distinct files):" % sum(g["count"] for g in groups))
        for g in groups[:5]:
            out.append("  %s x%d  %s  [newest %s]" % (g["at"], g["count"], g["verdict"] or g["reason"], g.get("newest_file", "")))
        if len(groups) > 5:
            out.append("  +%d more sites: %s" % (len(groups) - 5, ", ".join("%s x%d" % (g["at"], g["count"]) for g in groups[5:10])))
    return out


def snapshot_modules(sources: List[Source]) -> List[str]:
    """Our modules a snapshot / crash text names under '-- mod build --' (in-game reports have no loader log)."""
    out: List[str] = []
    for s in sources:
        if s.kind not in ("snapshot", "crash"):
            continue
        sec = ""
        for line in s.lines:
            if line.startswith("-- "):
                sec = line
                continue
            if sec.startswith("-- mod build"):
                m = re.match(r"^\s+(Nioh3\w+)\.(?:dll|asi)\s+sha256 ([0-9a-f]{8})", line)
                if m:
                    item = "%s (%s)" % (re.sub(r"^Nioh3", "", m.group(1)), m.group(2))
                    if item not in out:
                        out.append(item)
        if out:
            break
    return out


# ---- one mod ----------------------------------------------------------------------------------------------------------------
def mod_aliases() -> Dict[str, str]:
    """area_rules.MOD_ALIASES (mod -> player-words regex), the one table; {} on an older area_rules."""
    import area_rules
    return dict(getattr(area_rules, "MOD_ALIASES", {}) or {})


def mods_named(text: str, idx: Optional[dict] = None) -> List[str]:
    """Mods the player's text names, in the order they appear ('soul cores' -> 'soulcores')."""
    if idx and idx.get("mods_named"):
        return [norm_mod(m) for m in idx["mods_named"]]
    hits = []
    for mod, rx in mod_aliases().items():
        m = re.search(rx, text or "", re.I)
        if m:
            hits.append((m.start(), norm_mod(mod)))
    return [m for _, m in sorted(hits)]


def resolve_mod(name: str, idx: dict) -> str:
    """User input ('SoulCores', 'soul cores', 'Nioh3SoulCores') -> norm_mod key; aliases and index mod names count."""
    n = norm_mod(name)
    known = set(MOD_AREA) | {norm_mod(m) for m in idx.get("mods", {})}
    if n in known:
        return n
    named = mods_named(name)
    if named:
        return named[0]
    squashed = re.sub(r"\W", "", name).lower()
    return next((k for k in sorted(known) if k == squashed or k.startswith(squashed)), n)


def mod_matcher(mod: str):
    """(raw line, the line's parsed owner mod, source) -> bool for one mod: the owner, its name, or its alias words."""
    alias = mod_aliases().get(mod)
    word = re.compile(r"(?i)\b(?:nioh3)?%s\b" % re.escape(mod))
    arx = re.compile(alias, re.I) if alias else None

    def ok(raw: str, line_mod: str, src: Source) -> bool:
        if line_mod and norm_mod(line_mod) == mod:
            return True
        if src.kind not in ("snapshot", "config") and norm_mod(src.mod or "") == mod:
            return True
        return bool(word.search(raw) or (arx and arx.search(raw)))
    return ok


def render_hits(sources: List[Source], hits: Dict[str, List[int]], context: int = 2, limit: int = 400) -> List[str]:
    """report_index.filter_lines' format: 'path:N: hit', 'path-N- context', '--' between blocks."""
    out: List[str] = []
    for s in sources:
        hl = hits.get(s.path)
        if not hl:
            continue
        hs = set(hl)
        show = sorted({j for h in hl for j in range(max(1, h - context), min(len(s.lines), h + context) + 1)})
        prev = 0
        for i in show:
            if prev and i != prev + 1:
                out.append("--")
            out.append("%s%s%d%s %s" % (s.path, ":" if i in hs else "-", i, ":" if i in hs else "-", s.lines[i - 1][:400]))
            prev = i
            if len(out) >= limit:
                out.append("...(output cut at %d lines; narrow with --file/--grep or raise --limit)" % limit)
                return out
    return out


def mod_settings(ini_all: Dict[str, Dict[str, Dict[str, str]]], mod: str) -> List[dict]:
    """Settings of one mod: its [Mods] on/off key, sections named after it, and every key of an ini file named after it."""
    out = []
    seen = set()
    for path, ini in ini_all.items():
        if path.lower().endswith("manifest.ini"):   # menu rows, not settings
            continue
        own_file = norm_mod(path.replace("\\", "/").rsplit("/", 1)[-1].split(".", 1)[0]) == mod or \
            ("/%s/" % mod) in path.lower().replace("\\", "/")
        for sec, kv in ini.items():
            for k, v in kv.items():
                if own_file or norm_mod(sec) == mod or (sec.lower() == "mods" and norm_mod(k) == mod):
                    key = ((sec + "." + k).lower(), v)
                    if key not in seen:
                        seen.add(key)
                        out.append({"setting": sec + "." + k, "value": v[:80], "file": path})
    return out


def mod_status(idx: dict, mod: str) -> Optional[Tuple[str, dict]]:
    return next(((n, d) for n, d in idx.get("mods", {}).items() if norm_mod(n) == mod), None)
