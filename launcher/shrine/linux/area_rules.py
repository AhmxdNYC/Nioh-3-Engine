"""Area rules: the ONE table of report areas, how log lines map to them, and which settings matter per area.

Look-ups only; the names are data ("names" in ../rules.json, and "reportAreas" in the mods' settings catalog). Used by report_index.py (Linux Mod Forge + tools/triage), mirrored by
launcher/forge-core/ReportIndex.cs (Windows Mod Forge; test_report_index.py checks the copies agree) and by the log tags
written by mod/common/mod_base.h and Core ("[HH:MM:SS.mmm] [mod][level][area] message"). Schema: tools/triage/schema.md.

Mapping order for one line:
  1. an explicit [area] tag on the line (new logs) wins;
  2. else the first TAG_RULES regex that matches the text after the stamp/tags;
  3. else the owning mod's mod_area default (mod = the log file's owner, or the "Name:" source in Nioh3Engine.log);
  4. else "core".
"""

import re
from typing import Dict, List, Optional, Tuple

import mod_catalog

AREA_RULES_VERSION = 2

# (area id, what it covers). Ids are lower case and stable: log tags, REPORT_INDEX.json keys and triage --area use them.
_SAYS: List[Tuple[str, str, dict]] = [(stem, area, d) for stem, areas in mod_catalog.declared("reportAreas") for area, d in areas.items()]


def _declared(area: str, what: str) -> List[str]:
    return [w for _, a, d in _SAYS if a == area for w in d.get(what, [])]


AREAS: List[Tuple[str, str]] = [(a, text.replace("{says}", _declared(a, "says")[0]) if "{says}" in text else text) for a, text in mod_catalog.NAMES["areas"].items()]
AREA_IDS: List[str] = [a for a, _ in AREAS]

# Log level tags: canonical ids written by the log helpers, plus the aliases older logs use ([ERR] [WRN] [INF] [DBG] in
# Nioh3Engine.log, [info] in third-party logs). Index level letters: E, W, I (D counts as I).
LEVEL_IDS: List[str] = ["err", "warn", "info", "dbg"]
LEVEL_ALIASES: Dict[str, str] = {
    "err": "E", "error": "E", "e": "E", "fatal": "E", "crit": "E",
    "warn": "W", "wrn": "W", "warning": "W", "w": "W",
    "info": "I", "inf": "I", "i": "I",
    "dbg": "D", "debug": "D", "d": "D", "trace": "D",
}

# Names that are no module with a manifest (old names, parts of a module, Mod Forge itself): name (log owner, lower case, "Nioh3"
# prefix dropped) -> default area for its untagged lines. A module's own area is ReportArea= in its manifest.ini (mod_catalog.py).
OTHER_MOD_AREA: Dict[str, str] = mod_catalog.NAMES["modArea"]
MOD_AREA: Dict[str, str] = {**OTHER_MOD_AREA, **mod_catalog.areas(mod_catalog.SHIPPED)}


def mod_area(name: str) -> Optional[str]:
    """Report area of a mod name (norm_mod form), or None when nothing says so. Knows the installed mods too, not just ours."""
    return mod_catalog.area_of(name) or OTHER_MOD_AREA.get(name)


# (area, regex on the line text after the stamp and tags). First match wins and overrides the mod default.
# Order matters: crash words beat everything, then specific subsystems.
# The words that stand first in a line begin with "^(": the ones that the mods declare ("tags") are put in there.
TAG_RULES: List[Tuple[str, str]] = [
    (a, rx[:2] + "".join(re.escape(w).replace(r"\*", r"\w*") + "|" for w in _declared(a, "tags")) + rx[2:]) for a, rx in mod_catalog.NAMES["tagRules"].items()]

# Nioh3PlayerLog.txt (mod/playerlog, always on since 2.0.28): "12:00:00.000  +1234    PAD  down A  | 61 fps 16.4 ms" =
# stamp, +ms since the session start, KIND, text, and on PAD / ACT lines the fps + frame ms of that moment. A timeline of
# what the player did, not problems: its lines are owner "playerlog", level I, area by KIND (the "| fps" tail does not
# make a button press an fps line).
PLAYERLOG_KINDS: Dict[str, str] = {
    "LOG": "training", "SET": "training", "PAD": "training", "ACT": "training", "WPN": "training",
    "HITSTOP": "fps", "SPD": "fps", "SPDW": "fps", "CLK": "fps",
}

# EngineFix's own first words (copied from n3lt_enginefix_words in mod/common/n3logtag.h, fix/log-tags 413bb6676, so old
# untagged EngineFix logs map exactly like the new tags). Tried after TAG_RULES, only for EngineFix lines, on the first
# word; "X*" = prefix.
ENGINEFIX_WORDS: List[Tuple[str, str]] = [(w, a) for stem, a, d in _SAYS if stem == mod_catalog.MAIN.stem for w in d.get("words", [])]

# A module that is not in it is named by its own name: "Outfits" -> outfit / outfits, "FramePacing" -> frame pacing.
# --mod lookup: mod (norm_mod form, same keys as MOD_AREA) -> case-insensitive regex for the names players use.
# A plain name lookup for triage --mod; it ranks nothing.
OTHER_MOD_ALIASES: Dict[str, str] = mod_catalog.NAMES["modAliases"]
MOD_ALIASES: Dict[str, str] = {**OTHER_MOD_ALIASES, **{
    n.lower(): r"\b" + re.sub(r"(?<=[a-z])(?=[A-Z])", " ?", re.sub(r"s$", "s?", n)) + r"\b"
    for n in [m.name for m in mod_catalog.SHIPPED if not m.hidden] + list(mod_catalog.REPLACED) if n.lower() not in OTHER_MOD_ALIASES}}

# In-game snapshot sections (header text after "-- ", case-insensitive prefix) -> area for their untagged lines.
# Table sections ("-- loading times --") have no tags of their own; without this their rows fall to "core".
SECTION_AREA: List[Tuple[str, str]] = [
    ("loading times", "load"), ("asset loading", "stream"), ("performance", "fps"), ("heartbeat", "fps"),
    ("exception", "crash"), ("stack", "crash"), ("who crashed", "crash"), ("newest access violation", "crash"),
    ("last launch", "update"), ("installed mods", "update"), ("clash / loader state", "update"), ("health + mods", "update"),
    ("training session", "training"), ("fights", "training"), ("ai decision lines", "fps"),
]

# Our files that are no module (lower case, no extension). A shipped module is known by its manifest (mod_catalog.py); any other
# .asi/.dll in the game's mod folders is third-party.
OTHER_FIRST_PARTY: List[str] = mod_catalog.NAMES["firstParty"]
FIRST_PARTY: List[str] = OTHER_FIRST_PARTY + [m.stem for m in mod_catalog.SHIPPED] + ["nioh3" + old.lower() for old in mod_catalog.REPLACED]

# Settings that matter per area (printed by triage --area, listed in the index).
# "Key" = that key in any section, "Section.Key" = exact, "Section.*" = the whole section.
# The on / off switch of each module ("Mods.StyleMeter") is added to its own area by settings_for.
OTHER_AREA_SETTINGS: Dict[str, List[str]] = {a: _declared(a, "settings") + (["Mods.*"] if a == "update" else []) for a in AREA_IDS}  # the switches are Mod Forge's own


def settings_for(area: str) -> List[str]:
    return OTHER_AREA_SETTINGS.get(area, []) + mod_catalog.switches_of(area)


AREA_SETTINGS: Dict[str, List[str]] = {a: settings_for(a) for a in OTHER_AREA_SETTINGS}

# Game builds by Nioh3.exe PE stamp (same table as shrine_lib.KNOWN_GAME_BUILDS / GameFacts in ForgeReport.cs).
GAME_BUILDS: Dict[int, str] = {0x6AA7C106: "v2.02", 0x6B1FC343: "3.00.01", 0x6B223E95: "3.00.02", 0x6B2D0427: "3.01.01"}
LATEST_GAME = "3.01.01"
GPU_VENDORS: Dict[str, str] = {"10DE": "NVIDIA", "1002": "AMD", "1022": "AMD", "8086": "Intel"}
