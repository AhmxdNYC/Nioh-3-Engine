"""Report index: one small JSON + a short SUMMARY.md at the top of every report, so a person or an AI finds what it needs
without reading megabytes of raw logs. Pure logic, stdlib only: no file system, no network (callers hand in the texts).

Used by the Linux Mod Forge (shrine_report.py, inside the report zip), by tools/triage/triage.py (also to rebuild an index
for old reports that have none) and mirrored line for line by launcher/forge-core/ReportIndex.cs (Windows Mod Forge). The rule
tables below are the single source: test_report_index.py checks the C# copy carries the same entries.

Inputs are Source items: the path inside the report ("logs/Mods/Jumpscare/Nioh3Jumpscare.log"), its text (already
privacy-scrubbed by the caller), the original size / mtime on the player's PC and how many bytes were cut (0 = whole file).
Every line reference in the index is "<path inside the report>:<line>" (1-based), so `triage.py --around` and plain
editors can jump straight there.
"""

from __future__ import annotations

import json
import re
from typing import Dict, Iterable, List, Optional, Tuple

import mod_catalog

SCHEMA = 1

# ---- the rule tables live in area_rules.py (one source; schema in tools/triage/schema.md) ----------------------------
try:
    from area_rules import (AREAS, AREA_IDS, FIRST_PARTY, GAME_BUILDS, GPU_VENDORS, LATEST_GAME, LEVEL_ALIASES,
                            MOD_ALIASES, PLAYERLOG_KINDS, SECTION_AREA, TAG_RULES, ENGINEFIX_WORDS, mod_area, settings_for)
except ImportError:  # imported as a package member (tools/triage)
    from .area_rules import (AREAS, AREA_IDS, FIRST_PARTY, GAME_BUILDS, GPU_VENDORS, LATEST_GAME,  # type: ignore
                             LEVEL_ALIASES, MOD_ALIASES, PLAYERLOG_KINDS, SECTION_AREA, TAG_RULES,
                             ENGINEFIX_WORDS, mod_area, settings_for)

_TAG_RX = [(a, re.compile(rx)) for a, rx in TAG_RULES]


# ---- line parsing ---------------------------------------------------------------------------------------------------------
LEVELS = LEVEL_ALIASES
_STAMP = re.compile(r"^\s*(?:\[(\d\d:\d\d:\d\d(?:\.\d+)?)\]|(\d\d:\d\d:\d\d(?:\.\d+)?)(?=\s)|\[(\d{4}-\d\d-\d\d[ T]\d\d:\d\d:\d\d(?:\.\d+)?)\]|"
                    r"(\d{4}-\d\d-\d\d[ T]\d\d:\d\d:\d\d)(?=\s))")
_GROUP = re.compile(r"^\s*\[([^\[\]\s]{1,24})\]")
_TAGWORD = re.compile(r"^([A-Za-z][\w./-]{0,31}?)(?::|=|\s|$)")
# Nioh3PlayerLog.txt after the stamp: "  +1234    PAD  down A" (+ms since the session start, then the KIND)
_PLAYERLOG = re.compile(r"^\s+\+\d+\s+(" + "|".join(PLAYERLOG_KINDS) + r")\b")
# keyword levels for lines without an explicit level. Counters like "failed 0" / "errors=0" are not problems.
_ZERO = re.compile(r"(?i)\b(?:\w*(?:err|fail|fault|miss|drop|skip)\w*)[ =:]+0(?:\.0+)?\b(?![.\d])|"
                   r"\b(?:0|no)(?:\.0+)? (?:\w+ ){0,3}?(?:errors?|error lines|failures?|failed|faults?|misses|missing|crash(?:es)?|"
                   r"dropped|skipped|timeouts?)\b|\berror lines?\b|\bor missing\b|\bmissing (?:=|key)|\(missing = ")
# counter / table lines: neutral unless they carry an explicit level ("stats/s GF: ... skipped 2" is a rate, not a problem)
_COUNTER_TAG = re.compile(r"^(stats\S*|CLOCK|VFX|DXB|PCM|heartbeat)\b")
_HEADER = re.compile(r"^[a-z][a-z /%>-]*$")
# "CRASHREPORT: wrote <file>" / "CRASHUPLOAD: armed": bookkeeping, not problems (the crash itself counts via its crash file)
_CRASH_NOTE = re.compile(r"^CRASH(?:REPORT|UPLOAD):(?!.*\b(?:fail\w*|error)\b)")
_ERR_WORDS = re.compile(r"(?i)\b(error|faulted|fatal|exception|ACCESS_VIOLATION|crash(?:ed)?|load failed|init faulted|nioh3_plugin_initialize false)\b")
_WRN_WORDS = re.compile(r"(?i)\b(fail(?:ed|s|ure)?|not installed|skipped|missing|not found|refused|timed out|timeout|dropped|STALL|"
                        r"unresolved|mismatch|incomplete|stale|cannot|can't|couldn't|unsupported|old \S+\.asi)\b")


class Line:
    __slots__ = ("stamp", "mod", "level", "area", "tag", "msg", "explicit_level", "explicit_area")

    def __init__(self):
        self.stamp = self.mod = self.tag = ""
        self.level = "I"
        self.area = ""
        self.msg = ""
        self.explicit_level = self.explicit_area = False


def norm_mod(name: str) -> str:
    """'Nioh3Jumpscare' / 'Jumpscare' / 'Mods/Jumpscare' -> 'jumpscare'."""
    n = (name or "").strip().replace("\\", "/").split("/")[-1]
    n = re.sub(r"(?i)\.(old\.)?log$|\.skipped\.txt$|\.log\.old$", "", n)
    n = re.sub(r"(?i)^nioh3", "", n)
    n = re.sub(r"(?i)-(prev|report-latest|heartbeat.*|crash.*)$", "", n)
    return n.lower()


def keyword_level(msg: str) -> str:
    t = (msg or "").strip()
    if _COUNTER_TAG.match(t) or _CRASH_NOTE.match(t) or (_HEADER.match(t) and len(t.split()) >= 4):
        return "I"
    m = _ZERO.sub(" ", t)
    if _ERR_WORDS.search(m):
        return "E"
    if _WRN_WORDS.search(m):
        return "W"
    return "I"


def tag_area(text: str) -> Optional[str]:
    """The TAG_RULES area for a line's text, None when no rule matches."""
    t = (text or "").lstrip()
    for a, rx in _TAG_RX:
        if rx.search(t):
            return a
    return None


def enginefix_word_area(text: str) -> Optional[str]:
    m = re.match(r"\s*([A-Za-z0-9_]+)", text or "")
    if not m:
        return None
    w = m.group(1)
    for word, area in ENGINEFIX_WORDS:
        if (word.endswith("*") and w.startswith(word[:-1])) or w == word:
            return area
    return None


def area_of(mod: str, text: str) -> str:
    """The area for an untagged line: TAG_RULES on the text, then EngineFix's own words (EngineFix lines only), then the
    owning mod's default, else core."""
    nm = norm_mod(mod)
    return tag_area(text) or (enginefix_word_area(text) if nm == mod_catalog.MAIN.name.lower() else None) or mod_area(nm) or "core"


def mod_for_words(text: str) -> List[str]:
    """Mods a player's words name ("soul cores" -> soulcores), MOD_ALIASES order. A lookup only (triage --mod)."""
    return [m for m, rx in MOD_ALIASES.items() if re.search(rx, text or "", re.I)]


def parse_line(raw: str, file_mod: str = "") -> Line:
    """Split '[12:00:00.123][Jumpscare][W][rush] TAG: msg', '12:00:00.123 [WRN] Loader: msg', '[2026-12-20 02:57:03] [info] x'
    or a bare line into stamp / mod / level / area / tag / msg. Unknown pieces fall back to the keyword rules."""
    ln = Line()
    s = raw.rstrip("\r\n")
    groups: List[str] = []
    m = _STAMP.match(s)
    rest = s
    if not m:  # in-game snapshots: "  [Training] [01:15:34.067] FIGHT start" (owner group before the stamp)
        g = _GROUP.match(s)
        if g and _STAMP.match(s[g.end():]):
            ln.mod = g.group(1)  # always the owner here, even "Training" (also an area id)
            rest = s[g.end():]
            m = _STAMP.match(rest)
    if m:
        ln.stamp = next(x for x in m.groups() if x)
        rest = rest[m.end():]
        p = _PLAYERLOG.match(rest)
        if p:  # player log line: owner playerlog (unless an owner group came first), level I, area by KIND
            ln.mod = ln.mod or "playerlog"
            ln.tag = p.group(1)
            ln.msg = rest[p.start(1):].strip()
            ln.level, ln.explicit_level = "I", True
            ln.area, ln.explicit_area = PLAYERLOG_KINDS[ln.tag], True
            return ln
    while True:
        g = _GROUP.match(rest)
        if not g:
            break
        groups.append(g.group(1))
        rest = rest[g.end():]
    rest = rest.strip()
    if not ln.stamp and not rest and groups:  # a bare "[General]" ini header, not an owner tag
        groups, rest = [], s.strip()
    for g in groups:
        gl = g.lower()
        if gl in LEVELS and not ln.explicit_level:
            ln.level, ln.explicit_level = LEVELS[gl], True
        elif gl in AREA_IDS and not ln.explicit_area:
            ln.area, ln.explicit_area = gl, True
        elif not ln.mod:
            ln.mod = g
    ln.msg = rest
    t = _TAGWORD.match(rest)
    ln.tag = t.group(1) if t else ""
    if not ln.mod:
        if ln.tag and mod_area(norm_mod(ln.tag)) and ln.tag[:1].isupper() and rest[len(ln.tag):len(ln.tag) + 1] == ":":
            ln.mod = ln.tag  # Nioh3Engine.log: "[INF] StyleMeter: ..." / "Loader: ..."
        else:
            ln.mod = file_mod
    kw = keyword_level(rest)
    if not ln.explicit_level or (ln.level == "I" and kw == "E" and "[INF]" not in s):
        ln.level = kw if not ln.explicit_level else ln.level
    if ln.level == "D":
        ln.level = "I"
    if not ln.explicit_area:
        ln.area = area_of(ln.mod, rest)
    return ln


def norm_message(msg: str) -> str:
    """Dedup key: numbers, hex, addresses and quoted names folded so repeats of one problem count together."""
    s = re.sub(r"0x[0-9A-Fa-f]+|\b[0-9A-Fa-f]{8,}\b", "#", msg or "")
    s = re.sub(r"\d+(?:\.\d+)?", "#", s)
    s = re.sub(r"\s+", " ", s).strip()
    return s[:160]


# ---- privacy --------------------------------------------------------------------------------------------------------------
_HOME = re.compile(r"(?i)([\\/](?:users|home)[\\/])(?!<user>)(?!public[\\/])(?!default[\\/])(?!all users)[^\\/\"'<>|\r\n\t]+")
_EMAIL = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
_IPV4 = re.compile(r"(?<![\w.])(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?![\w.])")


def redact(text: str) -> str:
    """Last line of defence on everything the index writes: home folders -> <user>, e-mails -> <email>, IPv4 -> <ip>.
    Version strings ("3.0.2.0", "32.0.16.2147") are not addresses: an address needs every part <= 255 and two parts with
    two or more digits."""
    if not text:
        return text or ""
    s = _HOME.sub(r"\1<user>", text)
    s = _EMAIL.sub("<email>", s)

    def ip(m):
        parts = m.groups()
        if all(int(p) <= 255 for p in parts) and sum(1 for p in parts if len(p) >= 2) >= 2:
            return "<ip>"
        return m.group(0)
    return _IPV4.sub(ip, s)


# ---- sources --------------------------------------------------------------------------------------------------------------
class Source:
    """One text in the report. kind: log | crash | config | snapshot | events | activity | skipped."""

    def __init__(self, path: str, text: str, size: int = -1, mtime: str = "", trimmed: int = 0, kind: str = ""):
        self.path = path.replace("\\", "/")
        self.text = text or ""
        self.size = size if size >= 0 else len(self.text.encode("utf-8", "replace"))
        self.mtime = mtime
        self.trimmed = max(0, int(trimmed or 0))
        self.kind = kind or guess_kind(self.path)
        self._lines: Optional[List[str]] = None

    @property
    def lines(self) -> List[str]:
        if self._lines is None:
            self._lines = self.text.replace("\r\n", "\n").replace("\r", "\n").split("\n")
            if self._lines and self._lines[-1] == "":
                self._lines.pop()
        return self._lines

    @property
    def mod(self) -> str:
        return mod_of_path(self.path)


def guess_kind(path: str) -> str:
    p = path.lower()
    n = p.rsplit("/", 1)[-1]
    if n.endswith(".skipped.txt"):
        return "skipped"
    if "crash" in n and (n.endswith(".txt") or n.endswith(".json")):
        return "crash"
    if n.startswith("shrine-activity"):
        return "activity"
    if n.endswith((".ini", ".json", ".yaml", ".yml", ".toml", ".cfg")):
        return "config"
    if n in ("report.txt", "snapshot.txt"):
        return "snapshot"
    if n in ("manifest.txt", "logs.tsv", "tree.tsv", "dumps.tsv", "summary.md", "report_index.json"):
        return "meta"
    if n.startswith("events"):
        return "events"
    return "log"


def mod_of_path(path: str) -> str:
    """logs/Mods/Jumpscare/Nioh3Jumpscare.log -> Jumpscare; logs/Nioh3Engine.log -> Loader; logs/nioh3fps.log -> nioh3fps;
    logs/Nioh3PlayerLog.txt(.old) -> playerlog."""
    parts = path.replace("\\", "/").split("/")
    name = parts[-1]
    low = name.lower()
    if low.startswith("nioh3engine.log") or low.startswith("nioh3engine.old"):
        return "Loader"
    if low.startswith("shrine-activity"):
        return "ModForge"
    plog_stem = mod_catalog.NAMES["playerLog"].rsplit(".", 1)[0].lower()
    if low.startswith(plog_stem + "."):
        return plog_stem[5:] if plog_stem.startswith("nioh3") else plog_stem
    for i, p in enumerate(parts[:-1]):
        if p.lower() in ("mods", "performance", "feature") and i + 1 < len(parts) - 1:
            return parts[i + 1]
    stem = re.sub(r"(?i)(\.old)?\.log(\.old)?$|\.skipped\.txt$|\.txt$", "", name)
    stem = re.sub(r"(?i)-(prev|report-latest|heartbeat.*|crash.*)$", "", stem)
    return re.sub(r"(?i)^nioh3(?=[A-Z])", "", stem) or stem


def ref(src: Source, line_no: int, end: int = 0) -> str:
    return src.path + ":" + str(line_no) + ("-" + str(end) if end and end != line_no else "")


# ---- ini helpers ----------------------------------------------------------------------------------------------------------
def parse_ini(text: str) -> Dict[str, Dict[str, str]]:
    out: Dict[str, Dict[str, str]] = {}
    cur = ""
    for raw in (text or "").splitlines():
        t = raw.strip()
        if not t or t[0] in ";#":
            continue
        if t.startswith("[") and t.endswith("]"):
            cur = t[1:-1].strip()
            out.setdefault(cur, {})
        elif "=" in t and cur:
            k, v = t.split("=", 1)
            out[cur][k.strip()] = v.split(";", 1)[0].strip() if not v.strip().startswith('"') else v.strip()
    return out


def setting_matches(pattern: str, section: str, key: str) -> bool:
    if "." in pattern:
        ps, pk = pattern.split(".", 1)
        return ps.lower() == section.lower() and (pk == "*" or pk.lower() == key.lower())
    return pattern.lower() == key.lower()


# ---- the index ------------------------------------------------------------------------------------------------------------
def _game_label(stamp: int) -> str:
    if not stamp:
        return "unknown"
    if stamp in GAME_BUILDS:
        return GAME_BUILDS[stamp]
    return ("newer build 0x%08X" if stamp > max(GAME_BUILDS) else "build 0x%08X") % stamp


def _counts() -> dict:
    return {"errors": 0, "warnings": 0, "stalls": 0, "crashes": 0, "lines": 0, "refs": [], "stall_refs": [], "crash_refs": []}


def is_stall(ln: "Line") -> bool:
    return bool(re.match(r"STALL\b", ln.msg)) or ln.tag == "STALL"


class _Acc:
    def __init__(self):
        self.groups: Dict[tuple, dict] = {}
        self.areas: Dict[str, dict] = {a: _counts() for a in AREA_IDS}
        self.mods: Dict[str, dict] = {}
        self.order = 0

    def mod(self, name: str) -> dict:
        k = norm_mod(name) or "unknown"
        if k not in self.mods:
            self.mods[k] = _counts()
            self.mods[k]["name"] = name or "unknown"
        return self.mods[k]

    def add(self, src: Source, i: int, ln: Line) -> None:
        a = self.areas[ln.area]
        a["lines"] += 1
        if is_stall(ln):
            for d in (a if ln.area == "load" else self.areas["load"], self.mod(ln.mod)):
                d["stalls"] += 1
                if len(d["stall_refs"]) < 8:
                    d["stall_refs"].append(ref(src, i))
        if ln.level not in ("E", "W"):
            return
        md = self.mod(ln.mod)
        for d in (a, md):
            d["errors" if ln.level == "E" else "warnings"] += 1
            if len(d["refs"]) < 8:
                d["refs"].append(ref(src, i))
        key = (ln.level, ln.area, norm_mod(ln.mod), norm_message(ln.msg))
        g = self.groups.get(key)
        if g is None:
            self.order += 1
            g = self.groups[key] = {"level": ln.level, "area": ln.area, "mod": ln.mod, "text": ln.msg[:240], "count": 0,
                                    "first": ref(src, i), "last": ref(src, i), "files": [], "_o": self.order}
        g["count"] += 1
        g["last"] = ref(src, i)
        if src.path not in g["files"] and len(g["files"]) < 6:
            g["files"].append(src.path)


def _first(rx: str, texts: Iterable[str], flags=re.I) -> Optional[re.Match]:
    c = re.compile(rx, flags)
    for t in texts:
        m = c.search(t)
        if m:
            return m
    return None


def _facts(sources: List[Source], meta: dict) -> dict:
    texts = [s.text for s in sources if s.kind != "config"]
    v: Dict[str, object] = {}
    v["mod_pack"] = meta.get("mod_version") or ""
    m = _first(mod_catalog.MAIN.stem + r"[ ,]+v?(\d+\.\d+\.\d+)\b", texts) or _first(r"\b" + mod_catalog.MAIN.name + r" (\d+\.\d+\.\d+)\b", texts)
    v["engine_fix"] = m.group(1) if m else (meta.get("engine_fix") or "")
    if not v["mod_pack"]:
        v["mod_pack"] = v["engine_fix"]
    m = _first(r"Mod Forge:? v?(\d+\.\d+\.\d+)", texts)
    v["mod_forge"] = meta.get("forge_version") or (m.group(1) if m else "")
    stamp = 0
    m = _first(r"PE stamp 0x([0-9A-F]{8})|TimeDateStamp ([0-9A-F]{8})|game_stamp\"?:? ?\"?0x([0-9A-F]{8})|stamp `?0x([0-9A-F]{8})", texts)
    if m:
        stamp = int(next(g for g in m.groups() if g), 16)
    elif meta.get("game_stamp"):
        stamp = int(str(meta["game_stamp"]), 16) if isinstance(meta["game_stamp"], str) else int(meta["game_stamp"])
    v["game_exe_stamp"] = ("%08X" % stamp) if stamp else ""
    v["game_version"] = _game_label(stamp)
    v["game_up_to_date"] = (v["game_version"] == LATEST_GAME) if stamp else None
    os_m = _first(r"^OS: (.+)$|^\s*Product:\s+(.+)$|^- OS: (.+)$", texts, re.M)
    v["os"] = meta.get("os") or (next(g for g in os_m.groups() if g).strip()[:80] if os_m else "")
    if not v["os"] and _first(r"Proton|Wine\b|kernel \d", texts):
        v["os"] = "Linux (Proton)"
    gpu = meta.get("gpu") or ""
    vend = ""
    m = _first(r"vendor 0x([0-9A-F]{4})|\[([0-9A-F]{4}):[0-9A-F]{4}\]|\"gpu_ids\": \"([0-9A-F]{4}):", texts)
    if m:
        vend = GPU_VENDORS.get(next(g for g in m.groups() if g).upper(), "")
    if not vend:
        m = _first(r"\b(NVIDIA|GeForce|Radeon|AMD Radeon|Intel\(R\) Arc|Arc A\d+)", texts)
        if m:
            w = m.group(1).lower()
            vend = "NVIDIA" if ("nvidia" in w or "geforce" in w) else "AMD" if "radeon" in w else "Intel"
    v["gpu_vendor"] = meta.get("gpu_vendor") or vend or ("NVIDIA" if "nvidia" in gpu.lower() else "")
    return v


def _loader_session(sources: List[Source]) -> Tuple[Optional[Source], int, int]:
    """The last loader run: (Nioh3Engine.log source, first line index, end index)."""
    best = None
    for s in sources:
        if s.mod != "Loader" or s.kind != "log" or "old" in s.path.lower().rsplit("/", 1)[-1]:
            continue
        start = -1
        for i, l in enumerate(s.lines):
            if "Loader: Nioh3Engine loader, Core API" in l:
                start = i
        if start >= 0 or best is None:
            best = (s, max(0, start), len(s.lines))
    return best if best else (None, 0, 0)


_LOADED = re.compile(r"^(.+?) (loaded(?: from manifest)?(?: \+ (?:plugin )?init)?(?: \(.*\))?)$")


def _mods(sources: List[Source], ini: Dict[str, Dict[str, str]]) -> Tuple[Dict[str, dict], List[str]]:
    mods: Dict[str, dict] = {}

    def get(name: str) -> dict:
        k = name.strip()
        for n in mods:
            if n.lower() == k.lower():
                return mods[n]
        mods[k] = {"enabled": None, "loaded": None, "status": "", "requires": [], "hooks_found": 0, "hooks_missing": 0,
                   "missing": [], "log": ""}
        return mods[k]
    for k, val in ini.get("Mods", {}).items():
        if re.match(r"^\w+$", k):
            get(k)["enabled"] = val.strip() not in ("0", "", "false", "off")
    src, a, b = _loader_session(sources)
    refs: List[str] = []
    if src is not None:
        refs.append(ref(src, a + 1, b))
        for l in src.lines[a:b]:
            k = l.find("Loader: ")
            if k < 0:
                continue
            msg = l[k + 8:].strip()
            mm = re.match(r"^(\S+) off \((.+)\)$", msg)
            if mm:
                d = get(mm.group(1))
                d.update(enabled=False if d["enabled"] is None else d["enabled"], loaded=False, status="off (" + mm.group(2) + ")")
                continue
            mm = re.match(r"^(\S+) needs (\S+), which (.+?)(?::|$)", msg)
            if mm:
                d = get(mm.group(1))
                d["requires"].append({"mod": mm.group(2), "ok": False, "why": mm.group(3)[:120]})
                d.update(loaded=False, status="does nothing: needs " + mm.group(2) + ", which " + mm.group(3)[:80])
                if d["enabled"] is None:
                    d["enabled"] = True
                continue
            mm = re.match(r"^(.+?) (load failed, error .+|load faulted .+|Nioh3Mod_Init faulted.*)$", msg) or \
                re.match(r"^(.+?): (nioh3_plugin_initialize (?:false|faulted).*)$", msg)
            if mm:
                d = get(mm.group(1))
                d.update(loaded=False, status="FAILED: " + mm.group(2)[:120])
                continue
            mm = re.match(r"^(\S+) (missing \(.*\), skipped|skipped.*)$", msg)
            if mm and not msg.startswith("manifest "):
                d = get(mm.group(1))
                d.update(loaded=False, status=mm.group(2)[:140])
                if d["enabled"] is None:
                    d["enabled"] = True
                continue
            mm = _LOADED.match(msg)
            if mm and not msg.startswith(("done:", "plugins:", "manifest ")):
                d = get(mm.group(1))
                d.update(loaded=True, status=mm.group(2)[:80])
                if d["enabled"] is None:
                    d["enabled"] = True
    for s in sources:  # Requires= lines elsewhere ("X needs Y")
        for l in s.lines:
            mm = re.search(r"\bRequires=(\S+)", l)
            if mm and s.kind == "config":
                owner = s.mod
                if owner and owner.lower() != mod_catalog.MAIN.name.lower():
                    for r in mm.group(1).split(","):
                        r = r.strip()
                        if r and not any(x["mod"].lower() == r.lower() for x in get(owner)["requires"]):
                            get(owner)["requires"].append({"mod": r, "ok": None, "why": ""})
    for name, d in mods.items():  # Requires= satisfied when the needed mod loaded
        for r in d["requires"]:
            if r["ok"] is None:
                other = next((mods[n] for n in mods if n.lower() == r["mod"].lower()), None)
                r["ok"] = bool(other and other.get("loaded"))
    return mods, refs


def _health(sources: List[Source], mods: Dict[str, dict]) -> List[str]:
    refs: List[str] = []

    def get(name: str) -> dict:
        for n in mods:
            if n.lower() == name.lower():
                return mods[n]
        mods[name] = {"enabled": None, "loaded": None, "status": "", "requires": [], "hooks_found": 0, "hooks_missing": 0,
                      "missing": [], "log": ""}
        return mods[name]
    seen_skip = set()
    for s in sources:
        if s.kind == "skipped":
            last_pid = 0
            for i, l in enumerate(s.lines):
                if l.startswith("pid="):
                    last_pid = i
            for i, l in enumerate(s.lines[last_pid:], last_pid + 1):
                p = l.find("pattern not found: ")
                if p < 0:
                    continue
                feat = l[p + 19:].strip()
                owner = feat.split(" ", 1)[0] if feat else s.mod
                key = (owner.lower(), feat)
                if key in seen_skip:
                    continue
                seen_skip.add(key)
                d = get(owner)
                d["hooks_missing"] += 1
                if len(d["missing"]) < 12:
                    d["missing"].append(feat[:120])
            refs.append(ref(s, 1, len(s.lines)))
        elif s.kind == "log":
            owner = s.mod
            for l in s.lines[-20000:]:
                mm = re.search(r"\bSites\s+(\S+)\s+(\d+)/(\d+) resolved", l)
                if mm:
                    d = get(owner)
                    d["hooks_found"] += int(mm.group(2))
                    d["hooks_missing"] += int(mm.group(3)) - int(mm.group(2))
                    continue
                mm = re.search(r"\]\s+hook (\S+) \S+ (ok|failed|not found|refused)", l, re.I)
                if mm:
                    d = get(owner)
                    if mm.group(2).lower() == "ok":
                        d["hooks_found"] += 1
                    else:
                        d["hooks_missing"] += 1
                        if len(d["missing"]) < 12:
                            d["missing"].append(mm.group(1))
            if owner and s.kind == "log" and not get(owner)["log"]:
                get(owner)["log"] = s.path
    return refs


def _crash(sources: List[Source], meta: dict) -> dict:
    files = []
    for s in sources:
        if s.kind != "crash":
            continue
        reason = _first(r"^reason:\s+(.+)$", [s.text], re.M)
        where = (_first(r"^\s*address:\s+\S+\s+=\s+(\S+\+0x[0-9A-Fa-f]+)", [s.text], re.M)
                 or _first(r"^\s*(?:at|where|faulting module|crash at):?\s+(\S+\+0x[0-9A-Fa-f]+)", [s.text], re.M | re.I)
                 or _first(r"((?:Nioh3\.exe|\b[\w.-]+\.(?:dll|asi))\+0x[0-9A-Fa-f]+)(?! /)", [s.text]))
        files.append({"file": s.path, "mtime": s.mtime, "reason": reason.group(1)[:120] if reason else "",
                      "at": where.group(1) if where else ""})
    files.sort(key=lambda f: ("-latest" not in f["file"].lower(), f["mtime"] or "", f["file"]), reverse=True)
    out = {"count": len(files), "latest": files[0] if files else None, "files": [f["file"] for f in files[:30]]}
    if meta.get("crash"):
        out["record"] = meta["crash"]
    return out


def _stalls(sources: List[Source]) -> List[dict]:
    out = []
    for s in sources:
        if s.kind not in ("log", "snapshot", "events"):
            continue
        for i, ln in iter_lines(s):
            if is_stall(ln):
                out.append({"ref": ref(s, i), "text": s.lines[i - 1].strip()[:200]})
                if len(out) >= 40:
                    return out
    return out


def _settings_diff(ini_all: Dict[str, Dict[str, Dict[str, str]]], defaults: Optional[Dict[str, str]]) -> List[dict]:
    out = []
    if not defaults:
        return out
    low = {k.lower(): (k, v) for k, v in defaults.items()}
    for path, ini in ini_all.items():
        for sec, kv in ini.items():
            for k, val in kv.items():
                d = low.get((sec + "." + k).lower())
                if d is None:
                    continue
                dv = d[1]
                try:
                    same = float(val) == float(dv)
                except ValueError:
                    same = val.strip().lower() == dv.strip().lower()
                if not same:
                    out.append({"setting": sec + "." + k, "value": val[:60], "default": dv[:60], "file": path})
    return out[:200]


def _noisy(src: Source) -> List[dict]:
    c: Dict[str, int] = {}
    for l in src.lines:
        m = _STAMP.match(l)
        if not m:
            continue
        rest = l[m.end():]
        while True:
            g = _GROUP.match(rest)
            if not g:
                break
            rest = rest[g.end():]
        t = _TAGWORD.match(rest.strip())
        if t:
            c[t.group(1)] = c.get(t.group(1), 0) + 1
    n = max(1, len(src.lines))
    return [{"tag": k, "lines": v, "pct": round(100.0 * v / n, 1)} for k, v in sorted(c.items(), key=lambda kv: -kv[1])[:3]
            if v * 4 >= n and v >= 1000]


_SECTION = re.compile(r"^-- (.+?)(?: --)?\s*$")


def iter_lines(src: Source):
    """(1-based line number, Line) for every non-empty line; events lines carry their mod."""
    fm = src.mod
    sec_area = None
    for i, raw in enumerate(src.lines, 1):
        if not raw.strip():
            continue
        if src.kind in ("snapshot", "crash"):
            h = _SECTION.match(raw)
            if h:  # "-- loading times --" headers are structure, not log lines
                head = h.group(1).lower()
                sec_area = next((a for p, a in SECTION_AREA if head.startswith(p)), None)
                continue
            if re.match(r"^\s*=+\s*$", raw):
                continue
        if src.kind == "events" and raw.startswith("{"):
            continue
        mod = fm
        text = raw
        if src.kind == "events":
            mm = re.match(r"^(\w+)\t(.*)$", raw)
            if mm:
                mod, text = mm.group(1), mm.group(2)
        elif src.kind == "snapshot":
            text = raw[2:] if raw.startswith("  ") else raw
            mod = ""
        ln = parse_line(text, mod)
        if src.kind == "activity":  # "2026-12-20 01:57:22 [LAUNCH_RESULT] ...": the group is the Forge action, not a mod
            ln.tag, ln.mod = ln.mod or ln.tag, "ModForge"
            ln.level = "W" if re.search(r"FAIL|ERROR", ln.tag) else "I"  # LAUNCH_CRASH etc. only point at crash files
            ln.area = tag_area(ln.msg) if ln.level == "W" and tag_area(ln.msg) else "update"
        if sec_area and not ln.explicit_area and tag_area(ln.msg) is None:
            ln.area = sec_area
        yield i, ln


_MOD_DIRS = ("mods", "performance", "feature", "scripts", "plugins", "update")
_LOADER_PROXIES = ("dinput8", "winmm", "version", "dxgi", "d3d12")


def modules(paths: Iterable[str]) -> dict:
    """Third-party and duplicate modules from game-folder relative paths (tree.tsv rows, or paths seen in the texts).
    Counted: every .asi; a .dll inside Mods/ Performance/ Feature/ scripts/ plugins/ update/; root loader proxies.
    third_party = not a first-party stem; duplicates = one stem in two or more folders (e.g. Nioh3Engine.asi in root,
    scripts/ and update/ = three copies loaded)."""
    seen: Dict[str, List[str]] = {}
    third: List[str] = []
    for raw in paths:
        p = raw.replace("\\", "/").strip().lstrip("./")
        low = p.lower()
        name = low.rsplit("/", 1)[-1]
        if name.endswith(".shrine-off") or "/nioh3-old-asi-backup/" in "/" + low or "/n3bak/" in "/" + low or "backup" in low.split("/")[0]:
            continue
        stem, _, ext = name.rpartition(".")
        top = low.split("/", 1)[0] if "/" in low else ""
        if ext == "asi" or (ext == "dll" and (top in _MOD_DIRS or (not top and stem in _LOADER_PROXIES))):
            seen.setdefault(stem, [])
            if p not in seen[stem]:
                seen[stem].append(p)
            if stem not in FIRST_PARTY and stem not in _LOADER_PROXIES and not stem.startswith("nioh3") and p not in third:
                third.append(p)
            elif stem.startswith("nioh3") and stem not in FIRST_PARTY and p not in third:
                third.append(p)  # Nioh3Fix.asi and friends: third-party despite the prefix
    dups = [{"module": v[0].rsplit("/", 1)[-1], "copies": v} for k, v in sorted(seen.items())
            if len({x.lower().rsplit("/", 1)[0] if "/" in x else "" for x in v}) >= 2]
    return {"third_party": third[:60], "duplicates": dups[:30]}


def _module_paths(sources: List[Source], meta: dict) -> List[str]:
    if meta.get("tree"):
        return list(meta["tree"])
    out: List[str] = []
    game = ""
    for s in sources:
        if s.kind not in ("snapshot", "crash", "log"):
            continue
        for l in s.lines:
            m = re.search(r"([A-Za-z]:[\\/][^\r\n\t\"<>|]*?)[\\/]Nioh3\.exe\b", l)
            if m and not game:
                game = m.group(1).replace("\\", "/").lower().rstrip("/") + "/"
            for mm in re.finditer(r"([A-Za-z]:[\\/][^\r\n\t\"<>|]*?\.(?:asi|dll))\b", l, re.I):
                q = mm.group(1).replace("\\", "/")
                if game and q.lower().startswith(game):
                    out.append(q[len(game):])
            for mm in re.finditer(r"(?:^|[\s,(])([\w.-]+\.asi)\b", l):
                out.append(mm.group(1))
    return out


_LOADER_LINE = re.compile(r"^loader:\s+(\d+) cop(?:y|ies) of Nioh3Engine\.asi (registered \((\d+) mapped\)|mapped, no single-instance guard)(.*)$")
_INERT_LOG = re.compile(r"\binert duplicate (.+?): Nioh3Engine\.asi already runs from (.+?) in this process")
_MOVED_LOG = re.compile(r"\bduplicate (.+?) moved to Nioh3-old-asi-backup\\")
UNGUARDED_NOTE = ("copies mapped without the single-instance guard (loader before report #303): a copy outside the game folder "
                  "only runs if its own folder has Common\\Core.dll; otherwise it loads nothing")


def _loader_copies(sources: List[Source]) -> Optional[dict]:
    """Every Nioh3Engine.asi copy (report #303), from the snapshot / newest crash 'loader:' line, the '-- loaded modules --'
    list and the loader's Nioh3Engine.log lines. None when nothing mentions a copy."""
    out = {"mapped": None, "registered": None, "active": None, "inert": [], "unguarded": 0, "moved": [], "copies": [], "note": "",
           "refs": []}
    seen = False
    texts = sorted((s for s in sources if s.kind in ("snapshot", "crash")), key=lambda s: (s.mtime or "", s.path), reverse=True)
    texts.sort(key=lambda s: (s.kind != "snapshot", "-latest" in s.path.lower()))
    for s in texts:  # the snapshot first, else the newest crash report
        line_hit = False
        mods_n, in_mods = 0, False
        for i, l in enumerate(s.lines):
            t = l.strip()
            if t.startswith("-- "):
                in_mods = t.startswith("-- loaded modules")
                continue
            if in_mods and re.search(r"[\\/]Nioh3Engine\.asi$", t, re.I):  # "0x<base> <size>  <path>"
                mods_n += 1
                if mods_n == 1:
                    out["refs"].append(ref(s, i + 1))
                if len(out["copies"]) < 8:
                    out["copies"].append(re.split(r"\s{2,}", t)[-1])
            m = _LOADER_LINE.match(t)
            if m and not line_hit:
                line_hit = True
                out["refs"].append(ref(s, i + 1))
                n = int(m.group(1))
                if m.group(3) is not None:
                    out["registered"], out["mapped"] = n, int(m.group(3))
                    for part in m.group(4).split(";"):
                        part = part.strip().lstrip(",").strip()
                        if part.startswith("active "):
                            out["active"] = part[7:].strip()
                        elif part.startswith("inert duplicate "):
                            out["inert"].append(part[16:].strip())
                        else:
                            mm = re.match(r"(\d+) older cop(?:y|ies) without the guard", part)
                            if mm:
                                out["unguarded"] = int(mm.group(1))
                else:
                    out["mapped"], out["unguarded"] = n, n
        if line_hit or mods_n:
            if mods_n and (not out["mapped"]):  # the module list is what the process really had mapped
                out["mapped"] = mods_n
            seen = True
            break
    ls, start, end = _loader_session(sources)
    if ls is not None:
        for i in range(start, end):
            l = ls.lines[i]
            m = _INERT_LOG.search(l)
            if m:
                seen = True
                if m.group(1) not in out["inert"]:
                    out["inert"].append(m.group(1))
                out["active"] = out["active"] or m.group(2)
                out["refs"].append(ref(ls, i + 1))
                continue
            m = _MOVED_LOG.search(l)
            if m:
                seen = True
                out["moved"].append(m.group(1))
                out["refs"].append(ref(ls, i + 1))
            elif "no single-instance guard" in l:
                seen = True
                out["unguarded"] = max(out["unguarded"], 1)
                out["refs"].append(ref(ls, i + 1))
    if not seen:
        return None
    if (out["mapped"] or 0) > 1 and out["registered"] is None and not out["inert"] and not out["active"]:
        out["unguarded"] = out["mapped"]  # several copies mapped and no single-instance page or log line: a loader before #303
    if out["unguarded"]:
        out["note"] = UNGUARDED_NOTE
    out["refs"] = out["refs"][:8]
    return out


def build_index(sources: List[Source], meta: Optional[dict] = None, defaults: Optional[Dict[str, str]] = None) -> dict:
    """The REPORT_INDEX.json dict. meta (all optional): mod_version, forge_version, engine_fix, game_stamp, os, gpu,
    gpu_vendor, via, made_utc, crash (dict), player_text, limit_note, settings {path: ini dict}, tree [game-relative paths]."""
    meta = dict(meta or {})
    ini_all: Dict[str, Dict[str, Dict[str, str]]] = {}
    ini_main: Dict[str, Dict[str, str]] = {}
    for s in sources:
        if s.kind == "config" and s.path.lower().endswith(".ini"):
            ini_all[s.path] = parse_ini(s.text)
            if s.path.lower().endswith(mod_catalog.MAIN.stem.lower() + ".ini") and (mod_catalog.MAIN.dir.lower() in s.path.lower() or not ini_main):
                ini_main = ini_all[s.path]
    for path, ini in list(meta.get("settings", {}).items()):
        ini_all[path] = ini
        if not ini_main:
            ini_main = ini
    acc = _Acc()
    files = []
    # a Forge report.txt quotes log tails that the bundle also ships whole under logs/: count those once (from logs/)
    has_logs = any(s.kind == "log" for s in sources)
    for s in sources:
        entry = {"path": s.path, "kind": s.kind, "mod": s.mod, "size": s.size, "mtime": s.mtime, "lines": len(s.lines),
                 "trimmed_bytes": s.trimmed}
        if s.kind in ("log", "events", "activity") or (s.kind == "snapshot" and not has_logs):  # crash reports: listed, not scanned
            errs = warns = 0
            for i, ln in iter_lines(s):
                acc.add(s, i, ln)
                errs += ln.level == "E"
                warns += ln.level == "W"
            entry.update(errors=errs, warnings=warns)
            noisy = _noisy(s) if s.kind == "log" else []
            if noisy:
                entry["noisy"] = noisy
        files.append(entry)
    mods, loader_refs = _mods(sources, ini_main)
    health_refs = _health(sources, mods)
    crash = _crash(sources, meta)
    stalls = _stalls(sources)
    groups = sorted(acc.groups.values(), key=lambda g: (g["level"] != "E", -g["count"], g["_o"]))
    for g in groups:
        g.pop("_o", None)
    lc = crash.get("latest") or {}
    if crash.get("count"):
        ca = acc.areas["crash"]
        ca["crashes"] = crash["count"]
        ca["crash_refs"] = [f + ":1" for f in crash["files"][:8]]
        at = (lc.get("at") or "").split("+", 1)[0]
        stem = re.sub(r"(?i)\.(asi|dll|exe)$", "", at)
        owner = "game" if at.lower() == "nioh3.exe" else (mod_of_path(stem + ".log") if stem else "")
        if owner:
            md = acc.mod(owner)
            md["crashes"] += 1
            md["crash_refs"].append(lc["file"] + ":1")
    area_table = sorted(({"area": a, **{k: acc.areas[a][k] for k in ("errors", "warnings", "stalls", "crashes", "lines")},
                          "first": (acc.areas[a]["refs"] + acc.areas[a]["stall_refs"] + acc.areas[a]["crash_refs"] + [""])[0]}
                         for a in AREA_IDS), key=lambda r: (-r["errors"], -r["crashes"], -r["stalls"], -r["warnings"], AREA_IDS.index(r["area"])))
    mod_table = sorted(({"mod": d["name"], **{k: d[k] for k in ("errors", "warnings", "stalls", "crashes")},
                         "refs": (d["refs"] + d["stall_refs"] + d["crash_refs"])[:8]}
                        for d in acc.mods.values() if d["errors"] or d["warnings"] or d["stalls"] or d["crashes"]),
                       key=lambda r: (-r["errors"], -r["crashes"], -r["stalls"], -r["warnings"], r["mod"].lower()))
    top_area = next((r["area"] for r in area_table if r["area"] != "core" and (r["errors"] or r["crashes"] or r["stalls"])), None)
    where = []
    if lc:
        where.append({"ref": lc["file"] + ":1-60", "why": "newest crash report: " + (lc.get("reason") or "") + " " + (lc.get("at") or "")})
    if loader_refs:
        where.append({"ref": loader_refs[0], "why": "last mod loader run (what loaded, what was off or skipped)"})
    for g in groups[:8]:
        if not any(w["ref"] == g["first"] for w in where):
            where.append({"ref": g["first"], "why": "%s x%d [%s/%s]: %s" % (g["level"], g["count"], g["area"], g["mod"], g["text"][:90])})
    for st in stalls[:3]:
        where.append({"ref": st["ref"], "why": "load stall"})
    for r in health_refs[:4]:
        where.append({"ref": r, "why": "features skipped (pattern not found on this game build)"})
    trimmed = [f["path"] for f in files if f["trimmed_bytes"]]
    areas = {}
    for a in AREA_IDS:
        d = acc.areas[a]
        top = [g for g in groups if g["area"] == a][:3]
        areas[a] = {k: d[k] for k in ("errors", "warnings", "stalls", "crashes", "lines", "refs", "stall_refs", "crash_refs")}
        areas[a]["top"] = [{"level": g["level"], "count": g["count"], "text": g["text"][:140], "first": g["first"]} for g in top]
    idx = {
        "schema": SCHEMA,
        "made_utc": meta.get("made_utc", ""),
        "via": meta.get("via", ""),
        "player_text": (meta.get("player_text") or "")[:300],
        "versions": _facts(sources, meta),
        "area_table": area_table,
        "mod_table": mod_table,
        "mods": mods,
        "modules": modules(_module_paths(sources, meta)),
        "loader_copies": _loader_copies(sources),
        "areas": areas,
        "errors": groups[:60],
        "error_groups_total": len(groups),
        "crash": crash,
        "stalls": stalls,
        "settings_changed": _settings_diff(ini_all, defaults),
        "area_settings": {top_area: area_settings(ini_all, top_area)} if top_area else {},
        "files": files,
        "trimmed": {"any": bool(trimmed), "files": trimmed, "note": meta.get("limit_note", "")},
        "where_to_look": where[:16],
    }
    return redact_obj(idx)


def redact_obj(o):
    """redact() on every string (keys too) of a JSON-like object."""
    if isinstance(o, str):
        return redact(o)
    if isinstance(o, dict):
        return {redact_obj(k): redact_obj(v) for k, v in o.items()}
    if isinstance(o, list):
        return [redact_obj(v) for v in o]
    return o


def defaults_from_catalog(catalog: dict) -> Dict[str, str]:
    """Shipped defaults "Section.Key" -> value from Mod Forge's catalog.json ({mod: {"settings": [{section, key, default}]}}).
    A key that two mods ship with different defaults is left out (the index compares settings by Section.Key)."""
    out: Dict[str, str] = {}
    clash = set()
    for block in (catalog or {}).values():
        for it in (block.get("settings", []) if isinstance(block, dict) else []):
            if not isinstance(it, dict) or "section" not in it or "key" not in it or "default" not in it:
                continue
            k = str(it["section"]) + "." + str(it["key"])
            v = str(it["default"])
            if k in out and out[k] != v:
                clash.add(k)
            out[k] = v
    for k in clash:
        out.pop(k, None)
    return out


def area_settings(ini_all: Dict[str, Dict[str, Dict[str, str]]], area: str) -> List[dict]:
    pats = settings_for(area)
    out = []
    for path, ini in ini_all.items():
        for sec, kv in ini.items():
            for k, v in kv.items():
                if any(setting_matches(p, sec, k) for p in pats):
                    out.append({"setting": sec + "." + k, "value": v[:80], "file": path})
    return out[:80]


# ---- SUMMARY.md -----------------------------------------------------------------------------------------------------------
def render_summary(idx: dict, max_lines: int = 110) -> str:
    v = idx["versions"]
    out = ["# Report summary", ""]
    if idx.get("player_text"):
        out.append("- Player wrote: \"%s\"" % idx["player_text"][:160].replace("\n", " "))
    out.append("- Mod pack %s, %s %s, Mod Forge %s" % (v.get("mod_pack") or "?", mod_catalog.MAIN.shown, v.get("engine_fix") or "?", v.get("mod_forge") or "?"))
    gv = v.get("game_version") or "unknown"
    out.append("- Game %s (exe stamp %s)%s" % (gv, v.get("game_exe_stamp") or "?",
                                              "" if v.get("game_up_to_date") in (True, None) else " - not the latest " + LATEST_GAME))
    out.append("- OS %s, GPU %s" % (v.get("os") or "?", v.get("gpu_vendor") or "?"))
    mods = idx.get("mods", {})
    on = [n for n, d in mods.items() if d.get("enabled")]
    loaded = [n for n, d in mods.items() if d.get("loaded")]
    notl = [n + " (" + d.get("status", "")[:60] + ")" for n, d in mods.items() if d.get("enabled") and d.get("loaded") is False]
    if mods:
        out.append("- Mods: %d on, %d loaded%s" % (len(on), len(loaded), ("; NOT loaded: " + ", ".join(notl[:6])) if notl else ""))
    unmet = [n + " needs " + r["mod"] for n, d in mods.items() for r in d.get("requires", []) if r.get("ok") is False]
    if unmet:
        out.append("- Requires= not met: " + ", ".join(unmet[:6]))
    miss = [n + " " + str(d["hooks_missing"]) for n, d in mods.items() if d.get("hooks_missing")]
    if miss:
        out.append("- Hooks/patterns missing: " + ", ".join(miss[:8]))
    c = idx.get("crash", {})
    if c.get("count"):
        lt = c.get("latest") or {}
        out.append("- Crash reports: %d, newest `%s` %s %s" % (c["count"], lt.get("file", ""), lt.get("reason", ""), lt.get("at", "")))
    if idx.get("stalls"):
        out.append("- Load stalls: %d (first `%s`)" % (len(idx["stalls"]), idx["stalls"][0]["ref"]))
    md_ = idx.get("modules", {})
    if md_.get("third_party"):
        out.append("- Third-party modules: " + ", ".join(md_["third_party"][:8]))
    lc_ = idx.get("loader_copies") or {}
    n_ = max(lc_.get("mapped") or 0, lc_.get("registered") or 0, len(lc_.get("inert", [])) + (1 if lc_.get("active") else 0))
    if n_ > 1 or lc_.get("moved") or lc_.get("unguarded"):
        bits = []
        if lc_.get("active"):
            bits.append("active " + lc_["active"])
        bits += ["inert " + p for p in lc_.get("inert", [])[:4]]
        if not bits and lc_.get("copies"):
            bits.append("mapped " + ", ".join(lc_["copies"][:4]))
        if lc_.get("moved"):
            bits.append("moved to Nioh3-old-asi-backup: " + ", ".join(lc_["moved"][:4]))
        if lc_.get("unguarded"):
            bits.append("%d without the single-instance guard (a copy outside the game folder only runs if its own folder "
                        "has Common\\Core.dll)" % lc_["unguarded"])
        out.append("- Nioh3Engine.asi copies: %d; %s" % (n_, "; ".join(bits)))
    for d in md_.get("duplicates", [])[:4]:
        out.append("- DUPLICATE %s: %s" % (d["module"], ", ".join(d["copies"][:5])))
    if idx.get("trimmed", {}).get("any"):
        out.append("- TRIMMED to fit the upload limit: " + ", ".join(idx["trimmed"]["files"][:6]) +
                   (" (+%d more)" % (len(idx["trimmed"]["files"]) - 6) if len(idx["trimmed"]["files"]) > 6 else ""))
    out += ["", "## Counts by area (sorted by errors)", "", "| area | err | warn | stall | crash | first |", "|---|---|---|---|---|---|"]
    rows = [r for r in idx.get("area_table", []) if r["errors"] or r["warnings"] or r["stalls"] or r["crashes"]]
    for r in rows:
        out.append("| %s | %d | %d | %d | %d | `%s` |" % (r["area"], r["errors"], r["warnings"], r["stalls"], r["crashes"], r["first"] or "-"))
    if not rows:
        out.append("| none | 0 | 0 | 0 | 0 | - |")
    mt = idx.get("mod_table", [])
    if mt:
        out += ["", "## Counts by mod (sorted by errors)", "", "| mod | err | warn | stall | crash | first |", "|---|---|---|---|---|---|"]
        for r in mt[:12]:
            out.append("| %s | %d | %d | %d | %d | `%s` |" % (r["mod"], r["errors"], r["warnings"], r["stalls"], r["crashes"],
                                                            r["refs"][0] if r["refs"] else "-"))
    out += ["", "## Top errors and warnings", ""]
    for g in idx.get("errors", [])[:12]:
        out.append("- %s x%d [%s/%s] %s (`%s`..`%s`)" % (g["level"], g["count"], g["area"], g["mod"], g["text"][:110], g["first"], g["last"]))
    if idx.get("settings_changed"):
        out += ["", "## Settings changed from shipped defaults", ""]
        for s in idx["settings_changed"][:20]:
            out.append("- %s = %s (default %s)" % (s["setting"], s["value"], s["default"]))
    out += ["", "## Where to look", ""]
    for w in idx.get("where_to_look", []):
        out.append("- `%s` %s" % (w["ref"], w["why"][:120]))
    noisy = [(f["path"], n) for f in idx.get("files", []) for n in f.get("noisy", [])]
    if noisy:
        out += ["", "## Log spam", ""]
        for p, n in noisy[:6]:
            out.append("- `%s`: %s is %s%% of %d lines" % (p, n["tag"], n["pct"], n["lines"]))
    if len(out) > max_lines:
        out = out[:max_lines] + ["...(cut)"]
    return redact("\n".join(out) + "\n")


# ---- filtering (triage.py) ------------------------------------------------------------------------------------------------
def filter_lines(sources: List[Source], area: Optional[str] = None, grep: Optional[str] = None, context: int = 2,
                 file: Optional[str] = None, all_lines: bool = False, level: Optional[str] = None, limit: int = 400) -> List[str]:
    """grep-style output: 'path:N: text' for a hit, 'path-N- text' for context, '--' between blocks."""
    rx = re.compile(grep, re.I) if grep else None
    out: List[str] = []
    n_hits = 0
    for s in sources:
        if file and file.lower() not in s.path.lower():
            continue
        if s.kind == "config" and not (all_lines or rx or file):
            continue
        hits = []
        parsed = dict(iter_lines(s)) if (area or level) else {}
        for i, raw in enumerate(s.lines, 1):
            if all_lines:
                hits.append(i)
                continue
            ok = True
            if area:
                ln = parsed.get(i)
                ok = ln is not None and ln.area == area
            if ok and level:
                ln = parsed.get(i)
                ok = ln is not None and ln.level in level
            if ok and rx:
                ok = bool(rx.search(raw))
            if ok and (area or rx or level):
                hits.append(i)
        if not hits:
            continue
        hs = set(hits)
        show = set()
        for h in hits:
            show.update(range(max(1, h - context), min(len(s.lines), h + context) + 1))
        prev = 0
        for i in sorted(show):
            if prev and i != prev + 1:
                out.append("--")
            out.append("%s%s%d%s %s" % (s.path, ":" if i in hs else "-", i, ":" if i in hs else "-", s.lines[i - 1][:400]))
            prev = i
            if i in hs:
                n_hits += 1
            if len(out) >= limit:
                out.append("...(output cut at %d lines; narrow with --file/--grep or raise --limit)" % limit)
                return out
    return out


def around(sources: List[Source], spec: str, context: int = 15) -> List[str]:
    """'logs/Nioh3Engine.log:120' -> that line with context lines (path may be a unique suffix)."""
    path, _, num = spec.rpartition(":")
    if not path:
        path, num = spec, "1"
    n = int(num.split("-")[0]) if num.split("-")[0].isdigit() else 1
    for s in sources:
        if s.path == path or s.path.lower().endswith(path.lower().replace("\\", "/")):
            lo, hi = max(1, n - context), min(len(s.lines), n + context)
            return ["%s%s%d%s %s" % (s.path, ":" if i == n else "-", i, ":" if i == n else "-", s.lines[i - 1][:400])
                    for i in range(lo, hi + 1)]
    return ["(no file matching " + path + ")"]


def other_areas_note(idx: dict, shown: Optional[str]) -> str:
    # areas with a crash count too: a crash file is not an error line, but the reader must not miss it
    rest = [(a, d) for a, d in idx["areas"].items() if a != shown and (d["errors"] or d.get("crashes"))]
    if not rest:
        return "No other area has errors."
    rest.sort(key=lambda r: (-r[1]["errors"], -r[1].get("crashes", 0)))

    def one(a, d):
        return "%s %d" % (a, d["errors"]) + (" (+%d crash)" % d["crashes"] if d.get("crashes") else "")
    return "%d other area%s ha%s errors: %s (see --area <name>, or --all)" % (
        len(rest), "" if len(rest) == 1 else "s", "s" if len(rest) == 1 else "ve",
        ", ".join(one(a, d) for a, d in rest))
