"""Area rules: the ONE table of report areas, how log lines map to them, and which settings matter per area.

Data and look-ups only (stdlib, no I/O). Used by report_index.py (Linux Mod Forge + tools/triage), mirrored by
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
AREAS: List[Tuple[str, str]] = [
    ("stream", "Asset streaming / pop-in (FileLinger, StreamAhead, P12, PFG, loader/request stats)"),
    ("fps", "FPS / stutter / frame pacing / 120 fps timers"),
    ("load", "Load times, boot, stalls"),
    ("crash", "Crashes and crash reports"),
    ("meters", "Style / DPS / Frame meters"),
    ("rush", "Boss Rush / Boss Rematch / soul core forms"),
    ("training", "Training, practice, Ki break"),
    ("outfit", "Outfits / skins / body masks"),
    ("menu", "Mod menu, settings, input, overlay"),
    ("update", "Install / update / mod loader / old files"),
    ("core", "Everything else (Engine Fix core, diagnostics)"),
]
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
OTHER_MOD_AREA: Dict[str, str] = {
    "loading": "load", "fpsshader": "fps", "fps120": "fps", "meterhost": "meters", "negkimeter": "meters",
    "darkrealm": "rush", "bossrematch": "rush", "practice": "training", "skins": "outfit", "bodypartmask": "outfit",
    "loader": "update", "modforge": "update", "updater": "update",
}
MOD_AREA: Dict[str, str] = {**OTHER_MOD_AREA, **mod_catalog.areas(mod_catalog.SHIPPED)}


def mod_area(name: str) -> Optional[str]:
    """Report area of a mod name (norm_mod form), or None when nothing says so. Knows the installed mods too, not just ours."""
    return mod_catalog.area_of(name) or OTHER_MOD_AREA.get(name)


# (area, regex on the line text after the stamp and tags). First match wins and overrides the mod default.
# Order matters: crash words beat everything, then specific subsystems.
TAG_RULES: List[Tuple[str, str]] = [
    ("crash", r"\b(CRASHREPORT|CRASHUPLOAD|ACCESS_VIOLATION|unhandled exception|EXCEPTION_\w+|0xC0000005|crash(?:ed)?\b)"),
    ("load", r"^(STALL|LOADTIME|LOAD|BOOT|TITLEGATE|SaveFilesGate|AutoContinueLoad|loading|PL|PJ|PSO\w*)\b|\bSTALL\b"),
    ("stream", r"^(FileLinger|StreamAhead|P12|PFG|ASSETS|ASSETLOG|Inflate|zinflate|POOLOPT|ResRequest|TSQ|TSM|UTM|MLM|FPW|"
               r"stats/s TSQ|stats/s TSM|stats/s UTM|stats/s MLM|stats FPW|OBJN|LRL|OPF)\b|\bstreaming\b|\bpop-?in\b"),
    ("fps", r"^(FPS|CLOCK|FULLRATE120|AITIMER120|AICLOCK120|AISTEPREAL|GROUPTIMER120|GROUPTHINK120|GPUOPT|GPUUP|DXB|VRS|VRR|"
            r"HITCH|FRAMEPROBE|DS|F1|TG|WG|GF|NS|stats/s|stats|VFX|EXTRA|PCM|CBU)\b|\bframe ?gen\b|\bfps\b"),
    ("rush", r"^(BossRush|RUSH\w*|Rematch|REMATCH|BOSS\w*|SOULCORE|SoulCore\w*|Form\w+|SealCover|ARENA\w*|JUMPSCARE|DARKREALM|"
             r"FIGHT|KeepGear|FastSummon)\b"),
    ("training", r"^(TRAIN\w*|Practice|PRACTICE|KISTART|KIBRK|KIBREAK|KiBreak\w*|TOKOYAMI\w*|AGGR\w*|DEATHBLOW|"
                 r"GOLDKI|ACTLOG|MOVE|MOVES|ActionLog|ACTIONRECORD|STONE|ARTS|PLAYERLOG)\b"),
    ("meters", r"^(STYLE|DPS|FRAMEMETER|METER\w*|OSD)\b"),
    ("outfit", r"^(SKIN\w*|OUTFIT\w*|BODYMASK|BodyPartMask|RDB|LOOK|Look)\b"),
    ("menu", r"^(MENU|Menu|OVERLAY|Overlay|HOTKEY|PAD\w*|INPUT|HOLDKEYGAP|HOLDPRESS|InvLog|TABS?)\b"),
    ("update", r"^(INSTALL|UPDATE\w*|Loader|manifest)\b|\bold \S+\.asi\b|Nioh3-old-asi-backup|\bdelete it\b"),
]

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
ENGINEFIX_WORDS: List[Tuple[str, str]] = [
    ("AS0", "stream"), ("AS", "stream"), ("ASYNC", "stream"), ("AW", "stream"), ("AX", "stream"), ("LC", "stream"),
    ("ReadFix", "stream"), ("ReadProbe", "stream"), ("Prefetch", "stream"), ("SR", "stream"), ("SH", "stream"),
    ("EP", "stream"), ("FLP", "stream"), ("RPF", "stream"), ("LoadStats", "load"), ("LoadSeq", "load"),
    ("LoadGates", "load"), ("LoadMem", "load"), ("LoadOnlyCpuFixes", "load"), ("LO", "load"), ("AutoContinue", "load"),
    ("FnProbe", "load"), ("PTS", "load"), ("TSY", "load"), ("BootNotice", "load"), ("HEARTBEAT", "load"), ("boot", "load"),
    ("prewarm", "load"), ("journal", "load"), ("PADGUARD", "crash"), ("DEVRESETGUARD", "crash"), ("BANNERGUARD", "crash"),
    ("ASSERTGUARD", "crash"), ("MOTIONGUARD", "crash"), ("RESINFOGUARD", "crash"), ("DXGI", "crash"), ("RESET", "crash"),
    ("RS", "crash"), ("REPORT", "crash"), ("LIVE", "menu"), ("live", "menu"), ("Tour", "menu"), ("HidPoll*", "menu"),
    ("SonyPad", "menu"), ("HKG*", "menu"), ("IK", "menu"), ("X1", "menu"), ("WC", "fps"), ("LW", "fps"), ("W1", "fps"),
    ("W1B", "fps"), ("W2", "fps"), ("W3", "fps"), ("W6", "fps"), ("WS", "fps"), ("WL", "fps"), ("WF", "fps"),
    ("RD", "fps"), ("PD", "fps"), ("MPCS", "fps"), ("MPCK", "fps"), ("HV", "fps"), ("GL1", "fps"), ("TS", "fps"),
    ("PT1", "fps"), ("MW", "fps"), ("MQ", "fps"), ("M2S", "fps"), ("L1", "fps"), ("SPR", "fps"), ("SPF", "fps"),
    ("SFA", "fps"), ("SFB", "fps"), ("J2", "fps"), ("IATS", "fps"), ("IAT", "fps"), ("ED", "fps"), ("DL", "fps"),
    ("AABB", "fps"), ("AWK", "fps"), ("BPO", "fps"), ("GOV", "fps"), ("KC", "fps"), ("RCO", "fps"), ("Fg*", "fps"),
    ("FGS*", "fps"), ("FGVO", "fps"), ("FGC", "fps"), ("FPC", "fps"), ("FWP", "fps"), ("FrameWarp", "fps"),
    ("PresentMode", "fps"), ("X*", "fps"), ("RPA", "fps"), ("DQ", "fps"), ("JT", "fps"), ("GQ", "fps"), ("GP", "fps"),
    ("GP2", "fps"), ("SRT", "fps"), ("RTP", "fps"), ("ShaderHot", "fps"), ("SkipFx", "fps"), ("RenderDistance", "fps"),
    ("RDD", "fps"), ("RDP", "fps"), ("RDC", "fps"), ("RDF", "fps"), ("GIMERGE", "fps"), ("GIProbe", "fps"),
    ("MLPC", "fps"), ("TSTATE", "fps"), ("OSS", "fps"), ("HitchLog", "fps"), ("PERFSNAP", "fps"), ("BKS", "fps"),
    ("UQ", "fps"), ("PTCL", "fps"), ("RNT", "fps"), ("PollFix", "fps"), ("VSMA", "fps"), ("PCM", "fps"),
    ("ResourceBarrier", "fps"), ("Barriers", "fps"), ("COMPUTE", "fps"), ("FewCoresOnly", "fps"), ("WG", "fps"),
]

# A module that is not in it is named by its own name: "Outfits" -> outfit / outfits, "FramePacing" -> frame pacing.
# --mod lookup: mod (norm_mod form, same keys as MOD_AREA) -> case-insensitive regex for the names players use.
# A plain name lookup for triage --mod; it ranks nothing.
OTHER_MOD_ALIASES: Dict[str, str] = {
    "soulcores": r"\bsoul ?cores?\b", "stylemeter": r"\bstyle ?meter\b|\bstyle rank\b", "dpsmeter": r"\bdps ?meter\b|\bdps\b",
    "framemeter": r"\bframe ?meter\b|\bframe data\b", "jumpscare": r"\bjump ?scares?\b", "weather": r"\bweather\b",
    "colorfilters": r"\bcolou?r ?filters?\b", "bossrematch": r"\bboss ?rematch\b|\brematch\b", "bossrush": r"\bboss ?rush\b", "carnage": r"\bcarnage\b",
    "bossinsert": r"\bboss ?insert\b", "darkrealm": r"\bdark ?realm\b", "training": r"\btraining\b|\bpractice\b",
    "tokoyamiwatch": r"\btokoyami\b", "artsproficiency": r"\barts? proficiency\b", "extraweapons": r"\bextra weapons?\b",
    "playerlog": r"\bplayer ?log\b", "enemyai": r"\benemy ?ai\b", "camki": r"\bcam ?ki\b", "framepacing": r"\bframe ?pacing\b",
    "streaming": r"\bstreaming\b", "fpsshaders": r"\bfps ?shaders?\b", "enginefix": r"\bengine ?fix\b",
}
MOD_ALIASES: Dict[str, str] = {**OTHER_MOD_ALIASES, **{
    m.name.lower(): r"\b" + re.sub(r"(?<=[a-z])(?=[A-Z])", " ?", re.sub(r"s$", "s?", m.name)) + r"\b"
    for m in mod_catalog.SHIPPED if not m.hidden and m.name.lower() not in OTHER_MOD_ALIASES}}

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
OTHER_FIRST_PARTY: List[str] = ["nioh3engine", "nioh3darkrealm", "nioh3meterhost", "core", "dinput8"]
FIRST_PARTY: List[str] = OTHER_FIRST_PARTY + [m.stem for m in mod_catalog.SHIPPED]

# Settings that matter per area (printed by triage --area, listed in the index).
# "Key" = that key in any section, "Section.Key" = exact, "Section.*" = the whole section.
# The on / off switch of each module ("Mods.StyleMeter") is added to its own area by settings_for.
OTHER_AREA_SETTINGS: Dict[str, List[str]] = {
    "stream": ["FileLinger", "StreamAhead", "P12", "PFG", "AssetLog", "Debug.AssetLog", "Inflate", "FileLoadPrio_Stream",
               "FileLoadPoll_MaxCpus", "AS_Slots", "PoolConsolidate", "LoadOnlyCpuFixes", "RenderDistance", "XLOD"],
    "load": ["PL", "PJ", "AutoContinueLoad", "SkipStartLogos", "ShortDeath", "LoadOnlyCpuFixes", "Inflate", "FileLinger", "SaveFilesGate", "StallSeconds"],
    "fps": ["VRR.*", "Latency.*", "MaxFps", "FullRate120", "AiTimer120", "AiClock120", "AiStepReal", "GroupTimer120", "GpuOpt.*",
            "VrsCeiling", "VrsRate", "XHALF", "FgAsync", "FGC"],
    "crash": ["Debug.CrashReport", "DeviceResetGuard", "AssertGuard", "ResInfoGuard", "PadListGuard", "MotionGuard", "BitFlipGuard", "UiNodeGuard", "GadgetListGuard"],
    "meters": ["StyleMeter.*", "DpsMeter.*", "FrameMeter.*"],
    "rush": ["Mods.DarkRealm", "Rematch.*", "Rush.*", "Spirit.SoulCoreForms"],
    "training": ["Training.*", "Summon.*", "Practice.*"],
    "outfit": ["Look.*", "Outfits.*"],
    "menu": ["Menu.*", "Overlay.*", "ControllerFeatures", "HoldKeyGap"],
    "update": ["Mods.*", "General.Enabled", "AllowUnknownBuild"],
    "core": ["General.*"],
}


def settings_for(area: str) -> List[str]:
    return OTHER_AREA_SETTINGS.get(area, []) + mod_catalog.switches_of(area)


AREA_SETTINGS: Dict[str, List[str]] = {a: settings_for(a) for a in OTHER_AREA_SETTINGS}

# Game builds by Nioh3.exe PE stamp (same table as shrine_lib.KNOWN_GAME_BUILDS / GameFacts in ForgeReport.cs).
GAME_BUILDS: Dict[int, str] = {0x6AA7C106: "v2.02", 0x6B1FC343: "3.00.01", 0x6B223E95: "3.00.02"}
LATEST_GAME = "3.00.02"
GPU_VENDORS: Dict[str, str] = {"10DE": "NVIDIA", "1002": "AMD", "1022": "AMD", "8086": "Intel"}
