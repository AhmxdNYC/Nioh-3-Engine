using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

// Report index (REPORT_INDEX.json + SUMMARY.md) for the Windows Mod Forge report bundle: a line-for-line port of
// launcher/shrine/linux/report_index.py + area_rules.py (the reference; schema in tools/triage/schema.md). Pure logic: the
// caller hands in the scrubbed texts exactly as they go into the zip. The tables below must stay equal to area_rules.py:
// launcher/shrine/linux/test_reportindex_parity.py parses them out of this file and compares (and, on Windows, runs both
// builders over one fixture). Self-contained (System + System.Web.Extensions only) so tests/reportindex_cli.cs can build it alone.
namespace Shrine {
    // An ordered JSON object (Python dict order = insertion order; the index keeps the reference's key order).
    public sealed class JObj : IEnumerable<KeyValuePair<string, object>> {
        readonly List<KeyValuePair<string, object>> items = new List<KeyValuePair<string, object>>();
        public object this[string key] {
            get { foreach (var kv in items) if (kv.Key == key) return kv.Value; return null; }
            set {
                for (int i = 0; i < items.Count; i++) if (items[i].Key == key) { items[i] = new KeyValuePair<string, object>(key, value); return; }
                items.Add(new KeyValuePair<string, object>(key, value));
            }
        }
        public bool Has(string key) { return items.Any(kv => kv.Key == key); }
        public int Count { get { return items.Count; } }
        public IEnumerator<KeyValuePair<string, object>> GetEnumerator() { return items.GetEnumerator(); }
        IEnumerator IEnumerable.GetEnumerator() { return items.GetEnumerator(); }
    }

    public sealed class IndexSource {
        public string Path, Text, Mtime, Kind;
        public long Size, Trimmed;
        List<string> lines;
        public IndexSource(string path, string text, long size = -1, string mtime = "", long trimmed = 0, string kind = "") {
            Path = (path ?? "").Replace('\\', '/');
            Text = text ?? "";
            Size = size >= 0 ? size : Encoding.UTF8.GetByteCount(Text);
            Mtime = mtime ?? "";
            Trimmed = Math.Max(0, trimmed);
            Kind = string.IsNullOrEmpty(kind) ? ReportIndex.GuessKind(Path) : kind;
        }
        public List<string> Lines {
            get {
                if (lines == null) {
                    lines = Text.Replace("\r\n", "\n").Replace("\r", "\n").Split('\n').ToList();
                    if (lines.Count > 0 && lines[lines.Count - 1] == "") lines.RemoveAt(lines.Count - 1);
                }
                return lines;
            }
        }
        public string Mod { get { return ReportIndex.ModOfPath(Path); } }
    }

    public sealed class IndexLine {
        public string Stamp = "", Mod = "", Level = "I", Area = "", Tag = "", Msg = "";
        public bool ExplicitLevel, ExplicitArea;
    }

    public static class ReportIndex {
        public const int Schema = 1;

        // ---- tables: keep equal to launcher/shrine/linux/area_rules.py (test_reportindex_parity.py checks) ----
        public static readonly string[][] Areas = {
            new[] { "stream", "Asset streaming / pop-in (FileLinger, StreamAhead, P12, PFG, loader/request stats)" },
            new[] { "fps", "FPS / stutter / frame pacing / 120 fps timers" },
            new[] { "load", "Load times, boot, stalls" },
            new[] { "crash", "Crashes and crash reports" },
            new[] { "meters", "Style / DPS / Frame meters" },
            new[] { "rush", "Boss Rush / Boss Rematch / soul core forms" },
            new[] { "training", "Training, practice, Ki break" },
            new[] { "outfit", "Outfits / skins / body masks" },
            new[] { "menu", "Mod menu, settings, input, overlay" },
            new[] { "update", "Install / update / mod loader / old files" },
            new[] { "core", "Everything else (Engine Fix core, diagnostics)" },
        };
        public static readonly string[] AreaIds = Areas.Select(a => a[0]).ToArray();

        public static readonly Dictionary<string, string> LevelAliases = new Dictionary<string, string> {
            { "err", "E" }, { "error", "E" }, { "e", "E" }, { "fatal", "E" }, { "crit", "E" },
            { "warn", "W" }, { "wrn", "W" }, { "warning", "W" }, { "w", "W" },
            { "info", "I" }, { "inf", "I" }, { "i", "I" },
            { "dbg", "D" }, { "debug", "D" }, { "d", "D" }, { "trace", "D" },
        };

        public static readonly Dictionary<string, string> ModArea = new Dictionary<string, string> {
            { "streaming", "stream" }, { "loading", "load" }, { "framepacing", "fps" }, { "fpsshaders", "fps" }, { "fpsshader", "fps" }, { "fps120", "fps" },
            { "stylemeter", "meters" }, { "dpsmeter", "meters" }, { "framemeter", "meters" }, { "meterhost", "meters" }, { "negkimeter", "meters" },
            { "bossrematch", "rush" }, { "bossrush", "rush" }, { "bossinsert", "rush" }, { "darkrealm", "rush" }, { "jumpscare", "rush" }, { "soulcores", "rush" },
            { "training", "training" }, { "practice", "training" }, { "playerlog", "training" }, { "tokoyamiwatch", "training" },
            { "artsproficiency", "training" }, { "extraweapons", "training" },
            { "outfits", "outfit" }, { "skins", "outfit" }, { "bodypartmask", "outfit" }, { "colorfilters", "outfit" },
            { "loader", "update" }, { "modforge", "update" }, { "updater", "update" },
            { "enginefix", "core" }, { "diagnostics", "core" }, { "enemyai", "core" }, { "camki", "core" }, { "camkiprobe", "core" }, { "weather", "core" },
        };

        // Nioh3PlayerLog.txt KIND -> area (area_rules.py PLAYERLOG_KINDS): "12:00:00.000  +1234    PAD  down A  | 61 fps 16.4 ms".
        // A timeline, not problems: owner "playerlog", level I, area by KIND (the "| fps" tail does not make a press an fps line).
        public static readonly Dictionary<string, string> PlayerlogKinds = new Dictionary<string, string> {
            { "LOG", "training" }, { "SET", "training" }, { "PAD", "training" }, { "ACT", "training" }, { "WPN", "training" },
            { "HITSTOP", "fps" }, { "SPD", "fps" }, { "SPDW", "fps" }, { "CLK", "fps" },
        };

        public static readonly string[][] TagRules = {
            new[] { "crash", @"\b(CRASHREPORT|CRASHUPLOAD|ACCESS_VIOLATION|unhandled exception|EXCEPTION_\w+|0xC0000005|crash(?:ed)?\b)" },
            new[] { "load", @"^(STALL|LOADTIME|LOAD|BOOT|TITLEGATE|SaveFilesGate|AutoContinueLoad|loading|PL|PJ|PSO\w*)\b|\bSTALL\b" },
            new[] { "stream", @"^(FileLinger|StreamAhead|P12|PFG|ASSETS|ASSETLOG|Inflate|zinflate|POOLOPT|ResRequest|TSQ|TSM|UTM|MLM|FPW|" +
                              @"stats/s TSQ|stats/s TSM|stats/s UTM|stats/s MLM|stats FPW|OBJN|LRL|OPF)\b|\bstreaming\b|\bpop-?in\b" },
            new[] { "fps", @"^(FPS|CLOCK|FULLRATE120|AITIMER120|AICLOCK120|AISTEPREAL|GROUPTIMER120|GROUPTHINK120|GPUOPT|GPUUP|DXB|VRS|VRR|" +
                           @"HITCH|FRAMEPROBE|DS|F1|TG|WG|GF|NS|stats/s|stats|VFX|EXTRA|PCM|CBU)\b|\bframe ?gen\b|\bfps\b" },
            new[] { "rush", @"^(BossRush|RUSH\w*|Rematch|REMATCH|BOSS\w*|SOULCORE|SoulCore\w*|Form\w+|SealCover|ARENA\w*|JUMPSCARE|DARKREALM|" +
                            @"FIGHT|KeepGear|FastSummon)\b" },
            new[] { "training", @"^(TRAIN\w*|Practice|PRACTICE|KISTART|KIBRK|KIBREAK|KiBreak\w*|TOKOYAMI\w*|AGGR\w*|DEATHBLOW|" +
                                @"GOLDKI|ACTLOG|MOVE|MOVES|ActionLog|ACTIONRECORD|STONE|ARTS|PLAYERLOG)\b" },
            new[] { "meters", @"^(STYLE|DPS|FRAMEMETER|METER\w*|OSD)\b" },
            new[] { "outfit", @"^(SKIN\w*|OUTFIT\w*|BODYMASK|BodyPartMask|RDB|LOOK|Look)\b" },
            new[] { "menu", @"^(MENU|Menu|OVERLAY|Overlay|HOTKEY|PAD\w*|INPUT|HOLDKEYGAP|HOLDPRESS|InvLog|TABS?)\b" },
            new[] { "update", @"^(INSTALL|UPDATE\w*|Loader|manifest)\b|\bold \S+\.asi\b|Nioh3-old-asi-backup|\bdelete it\b" },
        };

        // EngineFix's own first words (n3lt_enginefix_words in mod/common/n3logtag.h). Tried after TagRules, EngineFix lines only; "X*" = prefix.
        public static readonly string[][] EngineFixWords = {
            new[] { @"AS0", @"stream" }, new[] { @"AS", @"stream" }, new[] { @"ASYNC", @"stream" }, new[] { @"AW", @"stream" },
            new[] { @"AX", @"stream" }, new[] { @"LC", @"stream" }, new[] { @"ReadFix", @"stream" }, new[] { @"ReadProbe", @"stream" },
            new[] { @"Prefetch", @"stream" }, new[] { @"SR", @"stream" }, new[] { @"SH", @"stream" }, new[] { @"EP", @"stream" },
            new[] { @"FLP", @"stream" }, new[] { @"RPF", @"stream" }, new[] { @"LoadStats", @"load" }, new[] { @"LoadSeq", @"load" },
            new[] { @"LoadGates", @"load" }, new[] { @"LoadMem", @"load" }, new[] { @"LoadOnlyCpuFixes", @"load" }, new[] { @"LO", @"load" },
            new[] { @"AutoContinue", @"load" }, new[] { @"FnProbe", @"load" }, new[] { @"PTS", @"load" }, new[] { @"TSY", @"load" },
            new[] { @"BootNotice", @"load" }, new[] { @"HEARTBEAT", @"load" }, new[] { @"boot", @"load" }, new[] { @"prewarm", @"load" },
            new[] { @"journal", @"load" }, new[] { @"PADGUARD", @"crash" }, new[] { @"DEVRESETGUARD", @"crash" }, new[] { @"BANNERGUARD", @"crash" },
            new[] { @"ASSERTGUARD", @"crash" }, new[] { @"MOTIONGUARD", @"crash" }, new[] { @"RESINFOGUARD", @"crash" }, new[] { @"DXGI", @"crash" },
            new[] { @"RESET", @"crash" }, new[] { @"RS", @"crash" }, new[] { @"REPORT", @"crash" }, new[] { @"LIVE", @"menu" },
            new[] { @"live", @"menu" }, new[] { @"Tour", @"menu" }, new[] { @"HidPoll*", @"menu" }, new[] { @"SonyPad", @"menu" },
            new[] { @"HKG*", @"menu" }, new[] { @"IK", @"menu" }, new[] { @"X1", @"menu" }, new[] { @"WC", @"fps" }, new[] { @"LW", @"fps" },
            new[] { @"W1", @"fps" }, new[] { @"W1B", @"fps" }, new[] { @"W2", @"fps" }, new[] { @"W3", @"fps" }, new[] { @"W6", @"fps" },
            new[] { @"WS", @"fps" }, new[] { @"WL", @"fps" }, new[] { @"WF", @"fps" }, new[] { @"RD", @"fps" }, new[] { @"PD", @"fps" },
            new[] { @"MPCS", @"fps" }, new[] { @"MPCK", @"fps" }, new[] { @"HV", @"fps" }, new[] { @"GL1", @"fps" }, new[] { @"TS", @"fps" },
            new[] { @"PT1", @"fps" }, new[] { @"MW", @"fps" }, new[] { @"MQ", @"fps" }, new[] { @"M2S", @"fps" }, new[] { @"L1", @"fps" },
            new[] { @"SPR", @"fps" }, new[] { @"SPF", @"fps" }, new[] { @"SFA", @"fps" }, new[] { @"SFB", @"fps" }, new[] { @"J2", @"fps" },
            new[] { @"IATS", @"fps" }, new[] { @"IAT", @"fps" }, new[] { @"ED", @"fps" }, new[] { @"DL", @"fps" }, new[] { @"AABB", @"fps" },
            new[] { @"AWK", @"fps" }, new[] { @"BPO", @"fps" }, new[] { @"GOV", @"fps" }, new[] { @"KC", @"fps" }, new[] { @"RCO", @"fps" },
            new[] { @"Fg*", @"fps" }, new[] { @"FGS*", @"fps" }, new[] { @"FGVO", @"fps" }, new[] { @"FGC", @"fps" }, new[] { @"FPC", @"fps" },
            new[] { @"FWP", @"fps" }, new[] { @"FrameWarp", @"fps" }, new[] { @"PresentMode", @"fps" }, new[] { @"X*", @"fps" },
            new[] { @"RPA", @"fps" }, new[] { @"DQ", @"fps" }, new[] { @"JT", @"fps" }, new[] { @"GQ", @"fps" }, new[] { @"GP", @"fps" },
            new[] { @"GP2", @"fps" }, new[] { @"SRT", @"fps" }, new[] { @"RTP", @"fps" }, new[] { @"ShaderHot", @"fps" },
            new[] { @"SkipFx", @"fps" }, new[] { @"RenderDistance", @"fps" }, new[] { @"RDD", @"fps" }, new[] { @"RDP", @"fps" },
            new[] { @"RDC", @"fps" }, new[] { @"RDF", @"fps" }, new[] { @"GIMERGE", @"fps" }, new[] { @"GIProbe", @"fps" },
            new[] { @"MLPC", @"fps" }, new[] { @"TSTATE", @"fps" }, new[] { @"OSS", @"fps" }, new[] { @"HitchLog", @"fps" },
            new[] { @"PERFSNAP", @"fps" }, new[] { @"BKS", @"fps" }, new[] { @"UQ", @"fps" }, new[] { @"PTCL", @"fps" }, new[] { @"RNT", @"fps" },
            new[] { @"PollFix", @"fps" }, new[] { @"VSMA", @"fps" }, new[] { @"PCM", @"fps" }, new[] { @"ResourceBarrier", @"fps" },
            new[] { @"Barriers", @"fps" }, new[] { @"COMPUTE", @"fps" }, new[] { @"FewCoresOnly", @"fps" }, new[] { @"WG", @"fps" },
        };

        // triage --mod lookup (players' names for mods). Kept equal to area_rules.MOD_ALIASES; nothing here ranks by it.
        public static readonly Dictionary<string, string> ModAliases = new Dictionary<string, string> {
            { @"soulcores", @"\bsoul ?cores?\b" }, { @"stylemeter", @"\bstyle ?meter\b|\bstyle rank\b" }, { @"dpsmeter", @"\bdps ?meter\b|\bdps\b" },
            { @"framemeter", @"\bframe ?meter\b|\bframe data\b" }, { @"jumpscare", @"\bjump ?scares?\b" }, { @"weather", @"\bweather\b" },
            { @"colorfilters", @"\bcolou?r ?filters?\b" }, { @"bossrematch", @"\bboss ?rematch\b|\brematch\b" }, { @"bossrush", @"\bboss ?rush\b" },
            { @"bossinsert", @"\bboss ?insert\b" }, { @"darkrealm", @"\bdark ?realm\b" }, { @"training", @"\btraining\b|\bpractice\b" },
            { @"tokoyamiwatch", @"\btokoyami\b" }, { @"artsproficiency", @"\barts? proficiency\b" }, { @"extraweapons", @"\bextra weapons?\b" },
            { @"playerlog", @"\bplayer ?log\b" }, { @"enemyai", @"\benemy ?ai\b" }, { @"camki", @"\bcam ?ki\b" },
            { @"framepacing", @"\bframe ?pacing\b" }, { @"streaming", @"\bstreaming\b" }, { @"fpsshaders", @"\bfps ?shaders?\b" },
            { @"enginefix", @"\bengine ?fix\b" },
        };

        // In-game snapshot sections ("-- loading times --", case-insensitive prefix) -> area for their untagged rows.
        public static readonly string[][] SectionArea = {
            new[] { @"loading times", @"load" }, new[] { @"asset loading", @"stream" }, new[] { @"performance", @"fps" },
            new[] { @"heartbeat", @"fps" }, new[] { @"exception", @"crash" }, new[] { @"stack", @"crash" }, new[] { @"who crashed", @"crash" },
            new[] { @"newest access violation", @"crash" }, new[] { @"last launch", @"update" }, new[] { @"installed mods", @"update" },
            new[] { @"clash / loader state", @"update" }, new[] { @"health + mods", @"update" }, new[] { @"training session", @"training" },
            new[] { @"fights", @"training" }, new[] { @"ai decision lines", @"fps" },
        };

        // First-party module stems (lower case, no extension). Any other .asi/.dll in the mod folders is third-party.
        public static readonly string[] FirstParty = {
            @"nioh3engine", @"nioh3enginefix", @"nioh3bossrematch", @"nioh3training", @"nioh3camkiprobe", @"nioh3stylemeter", @"nioh3framemeter",
            @"nioh3dpsmeter", @"nioh3colorfilters", @"nioh3soulcores", @"nioh3extraweapons", @"nioh3artsproficiency", @"nioh3playerlog",
            @"nioh3jumpscare", @"nioh3darkrealm", @"nioh3weather", @"nioh3bossinsert", @"nioh3enemyai", @"nioh3tokoyamiwatch", @"nioh3meterhost",
            @"nioh3diagnostics", @"nioh3framepacing", @"nioh3streaming", @"nioh3fpsshaders", @"core", @"dinput8",
        };

        public static readonly Dictionary<string, string[]> AreaSettings = new Dictionary<string, string[]> {
            { "stream", new[] { "FileLinger", "StreamAhead", "P12", "PFG", "AssetLog", "Debug.AssetLog", "Inflate", "FileLoadPrio_Stream",
                                "FileLoadPoll_MaxCpus", "AS_Slots", "PoolConsolidate", "LoadOnlyCpuFixes", "RenderDistance", "XLOD" } },
            { "load", new[] { "PL", "PJ", "AutoContinueLoad", "LoadOnlyCpuFixes", "Inflate", "FileLinger", "SaveFilesGate", "StallSeconds" } },
            { "fps", new[] { "VRR.*", "Latency.*", "MaxFps", "FullRate120", "AiTimer120", "AiClock120", "AiStepReal", "GroupTimer120", "GpuOpt.*",
                             "VrsCeiling", "VrsRate", "XHALF", "FgAsync", "FGC" } },
            { "crash", new[] { "Debug.CrashReport", "DeviceResetGuard", "AssertGuard", "ResInfoGuard", "PadListGuard", "MotionGuard" } },
            { "meters", new[] { "Mods.StyleMeter", "Mods.DpsMeter", "Mods.FrameMeter", "StyleMeter.*", "DpsMeter.*", "FrameMeter.*" } },
            { "rush", new[] { "Mods.BossRematch", "Mods.BossInsert", "Mods.DarkRealm", "Mods.Jumpscare", "Rematch.*", "Rush.*", "Spirit.SoulCoreForms" } },
            { "training", new[] { "Mods.Training", "Training.*", "Summon.*", "Practice.*" } },
            { "outfit", new[] { "Look.*", "Outfits.*", "Mods.ColorFilters" } },
            { "menu", new[] { "Menu.*", "Overlay.*", "ControllerFeatures", "HoldKeyGap" } },
            { "update", new[] { "Mods.*", "General.Enabled", "AllowUnknownBuild" } },
            { "core", new[] { "General.*" } },
        };

        public static readonly Dictionary<uint, string> GameBuilds = new Dictionary<uint, string> {
            { 0x6AA7C106, "v2.02" }, { 0x6B1FC343, "3.00.01" }, { 0x6B223E95, "3.00.02" },
        };
        public const string LatestGame = "3.00.02";
        public static readonly Dictionary<string, string> GpuVendors = new Dictionary<string, string> {
            { "10DE", "NVIDIA" }, { "1002", "AMD" }, { "1022", "AMD" }, { "8086", "Intel" },
        };

        // ---- line parsing ----
        const RegexOptions Hot = RegexOptions.Compiled | RegexOptions.CultureInvariant;  // per-line regexes: compiled (a 60 MB log is ~400k lines)
        static readonly Regex[] TagRx = TagRules.Select(r => new Regex(r[1], Hot)).ToArray();
        static readonly Regex StampRx = new Regex(@"^\s*(?:\[(\d\d:\d\d:\d\d(?:\.\d+)?)\]|(\d\d:\d\d:\d\d(?:\.\d+)?)(?=\s)|\[(\d{4}-\d\d-\d\d[ T]\d\d:\d\d:\d\d(?:\.\d+)?)\]|" +
                                                  @"(\d{4}-\d\d-\d\d[ T]\d\d:\d\d:\d\d)(?=\s))", Hot);
        static readonly Regex GroupRx = new Regex(@"^\s*\[([^\[\]\s]{1,24})\]", Hot);
        static readonly Regex TagWordRx = new Regex(@"^([A-Za-z][\w./-]{0,31}?)(?::|=|\s|$)", Hot);
        // Nioh3PlayerLog.txt after the stamp: "  +1234    PAD  down A" (+ms since the session start, then the KIND)
        static readonly Regex PlayerlogRx = new Regex(@"^\s+\+\d+\s+(" + string.Join("|", PlayerlogKinds.Keys.ToArray()) + @")\b", Hot);
        static readonly Regex ZeroRx = new Regex(@"(?i)\b(?:\w*(?:err|fail|fault|miss|drop|skip)\w*)[ =:]+0(?:\.0+)?\b(?![.\d])|" +
                                                 @"\b(?:0|no)(?:\.0+)? (?:\w+ ){0,3}?(?:errors?|error lines|failures?|failed|faults?|misses|missing|crash(?:es)?|" +
                                                 @"dropped|skipped|timeouts?)\b|\berror lines?\b|\bor missing\b|\bmissing (?:=|key)|\(missing = ", Hot);
        // counter / table lines: neutral unless they carry an explicit level
        static readonly Regex CounterTagRx = new Regex(@"^(stats\S*|CLOCK|VFX|DXB|PCM|heartbeat)\b", Hot);
        static readonly Regex HeaderRx = new Regex(@"^[a-z][a-z /%>-]*$", Hot);
        // "CRASHREPORT: wrote <file>" / "CRASHUPLOAD: armed": bookkeeping, not problems (the crash counts via its crash file)
        static readonly Regex CrashNoteRx = new Regex(@"^CRASH(?:REPORT|UPLOAD):(?!.*\b(?:fail\w*|error)\b)", Hot);
        static readonly Regex EfWordRx = new Regex(@"^\s*([A-Za-z0-9_]+)", Hot);
        static readonly Regex SectionRx = new Regex(@"^-- (.+?)(?: --)?\s*$", Hot);
        static readonly Regex RuleLineRx = new Regex(@"^\s*=+\s*$", Hot);
        static readonly Regex StallRx = new Regex(@"^STALL\b", Hot);
        static readonly Regex ErrWordsRx = new Regex(@"(?i)\b(error|faulted|fatal|exception|ACCESS_VIOLATION|crash(?:ed)?|load failed|init faulted|nioh3_plugin_initialize false)\b", Hot);
        static readonly Regex WrnWordsRx = new Regex(@"(?i)\b(fail(?:ed|s|ure)?|not installed|skipped|missing|not found|refused|timed out|timeout|dropped|STALL|" +
                                                     @"unresolved|mismatch|incomplete|stale|cannot|can't|couldn't|unsupported|old \S+\.asi)\b", Hot);

        static string Cut(string s, int n) { s = s ?? ""; return s.Length > n ? s.Substring(0, n) : s; }
        static string FirstGroup(Match m) { for (int i = 1; i < m.Groups.Count; i++) if (m.Groups[i].Success && m.Groups[i].Value != "") return m.Groups[i].Value; return ""; }

        static readonly Dictionary<string, string> normModMemo = new Dictionary<string, string>();
        public static string NormMod(string name) {  // called per line: memoized (few distinct names)
            string key = name ?? "", hit;
            lock (normModMemo) if (normModMemo.TryGetValue(key, out hit)) return hit;
            string r = NormModUncached(key);
            lock (normModMemo) { if (normModMemo.Count > 4096) normModMemo.Clear(); normModMemo[key] = r; }
            return r;
        }
        static string NormModUncached(string name) {
            string n = (name ?? "").Trim().Replace('\\', '/');
            n = n.Substring(n.LastIndexOf('/') + 1);
            n = Regex.Replace(n, @"(?i)\.(old\.)?log$|\.skipped\.txt$|\.log\.old$", "");
            n = Regex.Replace(n, @"(?i)^nioh3", "");
            n = Regex.Replace(n, @"(?i)-(prev|report-latest|heartbeat.*|crash.*)$", "");
            return n.ToLowerInvariant();
        }

        // Every ErrWords / WrnWords match contains one of these (lower case): a line with none of them is "I" without regexes.
        static readonly string[] LevelHints = { "err", "fail", "fault", "fatal", "exception", "violation", "crash", "nioh3_plugin_initialize",
            "not installed", "skipped", "missing", "not found", "refused", "timed out", "timeout", "dropped", "stall", "unresolved", "mismatch",
            "incomplete", "stale", "cannot", "can't", "couldn't", "unsupported", ".asi" };

        public static string KeywordLevel(string msg) {
            string t = PyStrip(msg ?? "");
            string low = t.ToLowerInvariant();
            bool hint = false;
            foreach (string h in LevelHints) if (low.IndexOf(h, StringComparison.Ordinal) >= 0) { hint = true; break; }
            if (!hint) return "I";
            if (CounterTagRx.IsMatch(t) || CrashNoteRx.IsMatch(t) || (HeaderRx.IsMatch(t) && t.Split((char[])null, StringSplitOptions.RemoveEmptyEntries).Length >= 4)) return "I";
            string m = ZeroRx.Replace(t, " ");
            if (ErrWordsRx.IsMatch(m)) return "E";
            if (WrnWordsRx.IsMatch(m)) return "W";
            return "I";
        }
        static string PyStrip(string s) { return s.Trim(); }

        // The TagRules area for a line's text, null when no rule matches.
        public static string TagArea(string text) {
            string t = (text ?? "").TrimStart();
            for (int i = 0; i < TagRx.Length; i++) if (TagRx[i].IsMatch(t)) return TagRules[i][0];
            return null;
        }

        public static string EngineFixWordArea(string text) {
            Match m = EfWordRx.Match(text ?? "");
            if (!m.Success) return null;
            string w = m.Groups[1].Value;
            foreach (var e in EngineFixWords) {  // table order: first hit wins (a prefix entry can come before an exact one)
                string word = e[0];
                int k = word.Length - 1;
                if (k >= 0 && word[k] == '*' ? string.CompareOrdinal(w, 0, word, 0, k) == 0 && w.Length >= k : w == word) return e[1];
            }
            return null;
        }

        // Untagged line: TagRules on the text, then EngineFix's own words (EngineFix lines only), then the mod's default, else core.
        public static string AreaOf(string mod, string text) {
            string nm = NormMod(mod);
            string a = TagArea(text) ?? (nm == "enginefix" ? EngineFixWordArea(text) : null);
            if (a != null) return a;
            return ModArea.TryGetValue(nm, out a) ? a : "core";
        }

        static bool IsStall(IndexLine ln) { return StallRx.IsMatch(ln.Msg) || ln.Tag == "STALL"; }

        public static IndexLine ParseLine(string raw, string fileMod = "") {
            var ln = new IndexLine();
            string s = (raw ?? "").TrimEnd('\r', '\n');
            var groups = new List<string>();
            Match m = StampRx.Match(s);
            string rest = s;
            if (!m.Success) {  // in-game snapshots: "  [Training] [01:15:34.067] FIGHT start" (owner group before the stamp)
                Match g0 = GroupRx.Match(s);
                if (g0.Success && StampRx.IsMatch(s.Substring(g0.Length))) {
                    ln.Mod = g0.Groups[1].Value;
                    rest = s.Substring(g0.Length);
                    m = StampRx.Match(rest);
                }
            }
            if (m.Success) {
                ln.Stamp = FirstGroup(m);
                rest = rest.Substring(m.Length);
                Match p = PlayerlogRx.Match(rest);
                if (p.Success) {  // player log line: owner playerlog (unless an owner group came first), level I, area by KIND
                    if (ln.Mod == "") ln.Mod = "playerlog";
                    ln.Tag = p.Groups[1].Value;
                    ln.Msg = rest.Substring(p.Groups[1].Index).Trim();
                    ln.Level = "I"; ln.ExplicitLevel = true;
                    ln.Area = PlayerlogKinds[ln.Tag]; ln.ExplicitArea = true;
                    return ln;
                }
            }
            while (true) {
                Match g = GroupRx.Match(rest);
                if (!g.Success) break;
                groups.Add(g.Groups[1].Value);
                rest = rest.Substring(g.Length);
            }
            rest = rest.Trim();
            if (string.IsNullOrEmpty(ln.Stamp) && rest == "" && groups.Count > 0) { groups.Clear(); rest = s.Trim(); }  // a bare "[General]" ini header
            foreach (string g in groups) {
                string gl = g.ToLowerInvariant();
                string lv;
                if (LevelAliases.TryGetValue(gl, out lv) && !ln.ExplicitLevel) { ln.Level = lv; ln.ExplicitLevel = true; }
                else if (AreaIds.Contains(gl) && !ln.ExplicitArea) { ln.Area = gl; ln.ExplicitArea = true; }
                else if (ln.Mod == "") ln.Mod = g;
            }
            rest = rest.Trim();
            ln.Msg = rest;
            Match t = TagWordRx.Match(rest);
            ln.Tag = t.Success ? t.Groups[1].Value : "";
            if (ln.Mod == "") {
                if (ln.Tag != "" && ModArea.ContainsKey(NormMod(ln.Tag)) && char.IsUpper(ln.Tag[0]) && rest.Length > ln.Tag.Length && rest[ln.Tag.Length] == ':')
                    ln.Mod = ln.Tag;  // Nioh3Engine.log: "[INF] StyleMeter: ..." / "Loader: ..."
                else ln.Mod = fileMod ?? "";
            }
            if (!ln.ExplicitLevel) ln.Level = KeywordLevel(rest);
            if (ln.Level == "D") ln.Level = "I";
            if (!ln.ExplicitArea) ln.Area = AreaOf(ln.Mod, rest);
            return ln;
        }

        public static string NormMessage(string msg) {
            string s = Regex.Replace(msg ?? "", @"0x[0-9A-Fa-f]+|\b[0-9A-Fa-f]{8,}\b", "#");
            s = Regex.Replace(s, @"\d+(?:\.\d+)?", "#");
            s = Regex.Replace(s, @"\s+", " ").Trim();
            return Cut(s, 160);
        }

        // ---- privacy ----
        static readonly Regex HomeRx = new Regex(@"(?i)([\\/](?:users|home)[\\/])(?!<user>)(?!public[\\/])(?!default[\\/])(?!all users)[^\\/""'<>|\r\n\t]+");
        static readonly Regex EmailRx = new Regex(@"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}");
        static readonly Regex Ipv4Rx = new Regex(@"(?<![\w.])(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?![\w.])");

        public static string Redact(string text) {
            if (string.IsNullOrEmpty(text)) return text ?? "";
            string s = HomeRx.Replace(text, "$1<user>");
            s = EmailRx.Replace(s, "<email>");
            return Ipv4Rx.Replace(s, mm => {
                var parts = new[] { mm.Groups[1].Value, mm.Groups[2].Value, mm.Groups[3].Value, mm.Groups[4].Value };
                if (parts.All(p => int.Parse(p, CultureInfo.InvariantCulture) <= 255) && parts.Count(p => p.Length >= 2) >= 2) return "<ip>";
                return mm.Value;
            });
        }

        public static object RedactObj(object o) {
            var s = o as string;
            if (s != null) return Redact(s);
            var j = o as JObj;
            if (j != null) { var r = new JObj(); foreach (var kv in j) r[Redact(kv.Key)] = RedactObj(kv.Value); return r; }
            var l = o as IList;
            if (l != null) { var r = new List<object>(); foreach (var v in l) r.Add(RedactObj(v)); return r; }
            return o;
        }

        // ---- sources ----
        public static string GuessKind(string path) {
            string p = (path ?? "").ToLowerInvariant();
            string n = p.Substring(p.LastIndexOf('/') + 1);
            if (n.EndsWith(".skipped.txt")) return "skipped";
            if (n.Contains("crash") && (n.EndsWith(".txt") || n.EndsWith(".json"))) return "crash";
            if (n.StartsWith("shrine-activity")) return "activity";
            if (new[] { ".ini", ".json", ".yaml", ".yml", ".toml", ".cfg" }.Any(e => n.EndsWith(e))) return "config";
            if (n == "report.txt" || n == "snapshot.txt") return "snapshot";
            if (new[] { "manifest.txt", "logs.tsv", "tree.tsv", "dumps.tsv", "summary.md", "report_index.json" }.Contains(n)) return "meta";
            if (n.StartsWith("events")) return "events";
            return "log";
        }

        public static string ModOfPath(string path) {
            string[] parts = (path ?? "").Replace('\\', '/').Split('/');
            string name = parts[parts.Length - 1];
            string low = name.ToLowerInvariant();
            if (low.StartsWith("nioh3engine.log") || low.StartsWith("nioh3engine.old")) return "Loader";
            if (low.StartsWith("shrine-activity")) return "ModForge";
            if (low.StartsWith("nioh3playerlog.")) return "playerlog";  // Nioh3PlayerLog.txt / .txt.old, wherever the ASI sits
            for (int i = 0; i < parts.Length - 1; i++) {
                string p = parts[i].ToLowerInvariant();
                if ((p == "mods" || p == "performance" || p == "feature") && i + 1 < parts.Length - 1) return parts[i + 1];
            }
            string stem = Regex.Replace(name, @"(?i)(\.old)?\.log(\.old)?$|\.skipped\.txt$|\.txt$", "");
            stem = Regex.Replace(stem, @"(?i)-(prev|report-latest|heartbeat.*|crash.*)$", "");
            string r = Regex.Replace(stem, @"(?i)^nioh3(?=[A-Z])", "");
            return r != "" ? r : stem;
        }

        static string Ref(IndexSource src, int lineNo, int end = 0) {
            return src.Path + ":" + lineNo + (end != 0 && end != lineNo ? "-" + end : "");
        }

        // ---- ini ----
        public static JObj ParseIni(string text) {  // section -> JObj(key -> value)
            var o = new JObj();
            string cur = "";
            foreach (string raw in (text ?? "").Replace("\r\n", "\n").Replace('\r', '\n').Split('\n')) {
                string t = raw.Trim();
                if (t == "" || t[0] == ';' || t[0] == '#') continue;
                if (t.StartsWith("[") && t.EndsWith("]")) {
                    cur = t.Substring(1, t.Length - 2).Trim();
                    if (!o.Has(cur)) o[cur] = new JObj();
                } else if (t.Contains("=") && cur != "") {
                    int k = t.IndexOf('=');
                    string key = t.Substring(0, k).Trim(), v = t.Substring(k + 1);
                    ((JObj)o[cur])[key] = !v.Trim().StartsWith("\"") ? v.Split(new[] { ';' }, 2)[0].Trim() : v.Trim();
                }
            }
            return o;
        }

        static bool SettingMatches(string pattern, string section, string key) {
            int d = pattern.IndexOf('.');
            if (d >= 0) {
                string ps = pattern.Substring(0, d), pk = pattern.Substring(d + 1);
                return ps.ToLowerInvariant() == section.ToLowerInvariant() && (pk == "*" || pk.ToLowerInvariant() == key.ToLowerInvariant());
            }
            return pattern.ToLowerInvariant() == key.ToLowerInvariant();
        }

        // catalog.json (embedded in Mod Forge = mod/settings/catalog.json): "Section.Key" -> shipped default
        public static Dictionary<string, string> DefaultsFromCatalog(string json) {
            var d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var clash = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try {
                var root = new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(json) as Dictionary<string, object>;
                if (root == null) return d;
                foreach (var mod in root.Values) {
                    var mb = mod as Dictionary<string, object>;
                    object st;
                    if (mb == null || !mb.TryGetValue("settings", out st) || !(st is object[])) continue;
                    foreach (var it in (object[])st) {
                        var s = it as Dictionary<string, object>;
                        object sec, key, def;
                        if (s == null || !s.TryGetValue("section", out sec) || !s.TryGetValue("key", out key) || !s.TryGetValue("default", out def) || def == null) continue;
                        string k = sec + "." + key, v = Convert.ToString(def, CultureInfo.InvariantCulture), had;
                        if (d.TryGetValue(k, out had) && had != v) clash.Add(k);  // two mods, two defaults: leave the key out
                        d[k] = v;
                    }
                }
            } catch { }
            foreach (string k in clash) d.Remove(k);
            return d;
        }

        // ---- the index ----
        static string GameLabel(uint stamp) {
            if (stamp == 0) return "unknown";
            string l;
            if (GameBuilds.TryGetValue(stamp, out l)) return l;
            return (stamp > GameBuilds.Keys.Max() ? "newer build 0x" : "build 0x") + stamp.ToString("X8");
        }

        sealed class AreaAcc {
            public string Name = "";
            public int Errors, Warnings, Stalls, Crashes, Lines;
            public List<string> Refs = new List<string>(), StallRefs = new List<string>(), CrashRefs = new List<string>();
        }
        sealed class Group { public string Level, Area, Mod, Text, First, Last; public int Count, Order; public List<string> Files = new List<string>(); }

        sealed class Acc {
            public Dictionary<string, Group> Groups = new Dictionary<string, Group>();
            public Dictionary<string, AreaAcc> AreaMap = AreaIds.ToDictionary(a => a, a => new AreaAcc());
            public Dictionary<string, AreaAcc> Mods = new Dictionary<string, AreaAcc>();
            int order;
            public AreaAcc Mod(string name) {
                string k = NormMod(name);
                if (k == "") k = "unknown";
                AreaAcc d;
                if (!Mods.TryGetValue(k, out d)) Mods[k] = d = new AreaAcc { Name = string.IsNullOrEmpty(name) ? "unknown" : name };
                return d;
            }
            public void Add(IndexSource src, int i, IndexLine ln) {
                var a = AreaMap[ln.Area];
                a.Lines++;
                if (IsStall(ln))
                    foreach (var d in new[] { AreaMap["load"], Mod(ln.Mod) }) {
                        d.Stalls++;
                        if (d.StallRefs.Count < 8) d.StallRefs.Add(Ref(src, i));
                    }
                if (ln.Level != "E" && ln.Level != "W") return;
                foreach (var d in new[] { a, Mod(ln.Mod) }) {
                    if (ln.Level == "E") d.Errors++; else d.Warnings++;
                    if (d.Refs.Count < 8) d.Refs.Add(Ref(src, i));
                }
                string key = ln.Level + "\u0001" + ln.Area + "\u0001" + NormMod(ln.Mod) + "\u0001" + NormMessage(ln.Msg);
                Group g;
                if (!Groups.TryGetValue(key, out g)) {
                    order++;
                    g = Groups[key] = new Group { Level = ln.Level, Area = ln.Area, Mod = ln.Mod, Text = Cut(ln.Msg, 240), First = Ref(src, i), Last = Ref(src, i), Order = order };
                }
                g.Count++;
                g.Last = Ref(src, i);
                if (!g.Files.Contains(src.Path) && g.Files.Count < 6) g.Files.Add(src.Path);
            }
        }

        static Match First(string rx, IEnumerable<string> texts, RegexOptions opts) {
            var c = new Regex(rx, opts | RegexOptions.CultureInvariant | RegexOptions.Compiled);  // runs over every log text
            foreach (string t in texts) { Match m = c.Match(t); if (m.Success) return m; }
            return null;
        }

        static string Meta(IDictionary<string, string> meta, string k) { string v; return meta != null && meta.TryGetValue(k, out v) && v != null ? v : ""; }

        static JObj Facts(List<IndexSource> sources, IDictionary<string, string> meta) {
            var texts = sources.Where(s => s.Kind != "config").Select(s => s.Text).ToList();
            var v = new JObj();
            v["mod_pack"] = Meta(meta, "mod_version");
            Match m = First(@"Nioh3EngineFix[ ,]+v?(\d+\.\d+\.\d+)\b", texts, RegexOptions.IgnoreCase) ?? First(@"\bEngineFix (\d+\.\d+\.\d+)\b", texts, RegexOptions.IgnoreCase);
            v["engine_fix"] = m != null ? m.Groups[1].Value : Meta(meta, "engine_fix");
            if ((string)v["mod_pack"] == "") v["mod_pack"] = v["engine_fix"];
            m = First(@"Mod Forge:? v?(\d+\.\d+\.\d+)", texts, RegexOptions.IgnoreCase);
            v["mod_forge"] = Meta(meta, "forge_version") != "" ? Meta(meta, "forge_version") : (m != null ? m.Groups[1].Value : "");
            uint stamp = 0;
            m = First(@"PE stamp 0x([0-9A-F]{8})|TimeDateStamp ([0-9A-F]{8})|game_stamp""?:? ?""?0x([0-9A-F]{8})|stamp `?0x([0-9A-F]{8})", texts, RegexOptions.IgnoreCase);
            if (m != null) stamp = uint.Parse(FirstGroup(m), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            else if (Meta(meta, "game_stamp") != "") uint.TryParse(Meta(meta, "game_stamp").Replace("0x", ""), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out stamp);
            v["game_exe_stamp"] = stamp != 0 ? stamp.ToString("X8") : "";
            v["game_version"] = GameLabel(stamp);
            v["game_up_to_date"] = stamp != 0 ? (object)((string)v["game_version"] == LatestGame) : null;
            Match os = First(@"^OS: (.+)$|^\s*Product:\s+(.+)$|^- OS: (.+)$", texts, RegexOptions.Multiline);
            v["os"] = Meta(meta, "os") != "" ? Meta(meta, "os") : (os != null ? Cut(FirstGroup(os).Trim(), 80) : "");
            if ((string)v["os"] == "" && First(@"Proton|Wine\b|kernel \d", texts, RegexOptions.IgnoreCase) != null) v["os"] = "Linux (Proton)";
            string gpu = Meta(meta, "gpu");
            string vend = "";
            m = First(@"vendor 0x([0-9A-F]{4})|\[([0-9A-F]{4}):[0-9A-F]{4}\]|""gpu_ids"": ""([0-9A-F]{4}):", texts, RegexOptions.IgnoreCase);
            if (m != null) { string vv; vend = GpuVendors.TryGetValue(FirstGroup(m).ToUpperInvariant(), out vv) ? vv : ""; }
            if (vend == "") {
                m = First(@"\b(NVIDIA|GeForce|Radeon|AMD Radeon|Intel\(R\) Arc|Arc A\d+)", texts, RegexOptions.IgnoreCase);
                if (m != null) {
                    string w = m.Groups[1].Value.ToLowerInvariant();
                    vend = (w.Contains("nvidia") || w.Contains("geforce")) ? "NVIDIA" : w.Contains("radeon") ? "AMD" : "Intel";
                }
            }
            v["gpu_vendor"] = Meta(meta, "gpu_vendor") != "" ? Meta(meta, "gpu_vendor") : (vend != "" ? vend : (gpu.ToLowerInvariant().Contains("nvidia") ? "NVIDIA" : ""));
            return v;
        }

        static void LoaderSession(List<IndexSource> sources, out IndexSource src, out int a, out int b) {
            src = null; a = b = 0;
            bool any = false;
            foreach (var s in sources) {
                string fn = s.Path.ToLowerInvariant(); fn = fn.Substring(fn.LastIndexOf('/') + 1);
                if (s.Mod != "Loader" || s.Kind != "log" || fn.Contains("old")) continue;
                int start = -1;
                for (int i = 0; i < s.Lines.Count; i++) if (s.Lines[i].Contains("Loader: Nioh3Engine loader, Core API")) start = i;
                if (start >= 0 || !any) { src = s; a = Math.Max(0, start); b = s.Lines.Count; any = true; }
            }
        }

        static readonly Regex LoadedRx = new Regex(@"^(.+?) (loaded(?: from manifest)?(?: \+ (?:plugin )?init)?(?: \(.*\))?)$");

        static JObj NewMod() {
            var d = new JObj();
            d["enabled"] = null; d["loaded"] = null; d["status"] = ""; d["requires"] = new List<object>(); d["hooks_found"] = 0; d["hooks_missing"] = 0;
            d["missing"] = new List<object>(); d["log"] = "";
            return d;
        }
        static JObj GetMod(JObj mods, string name) {
            string k = name.Trim();
            foreach (var kv in mods) if (kv.Key.ToLowerInvariant() == k.ToLowerInvariant()) return (JObj)kv.Value;
            var d = NewMod(); mods[k] = d; return d;
        }
        static JObj Req(string mod, object ok, string why) { var r = new JObj(); r["mod"] = mod; r["ok"] = ok; r["why"] = why; return r; }

        static JObj Mods(List<IndexSource> sources, JObj ini, List<string> refs) {
            var mods = new JObj();
            var modsSec = ini != null ? ini["Mods"] as JObj : null;
            if (modsSec != null)
                foreach (var kv in modsSec)
                    if (Regex.IsMatch(kv.Key, @"^\w+$")) { string val = ((string)kv.Value).Trim(); GetMod(mods, kv.Key)["enabled"] = !(val == "0" || val == "" || val == "false" || val == "off"); }
            IndexSource src; int a, b;
            LoaderSession(sources, out src, out a, out b);
            if (src != null) {
                refs.Add(Ref(src, a + 1, b));
                for (int li = a; li < b; li++) {
                    string l = src.Lines[li];
                    int k = l.IndexOf("Loader: ", StringComparison.Ordinal);
                    if (k < 0) continue;
                    string msg = l.Substring(k + 8).Trim();
                    Match mm = Regex.Match(msg, @"^(\S+) off \((.+)\)$");
                    if (mm.Success) {
                        var d = GetMod(mods, mm.Groups[1].Value);
                        if (d["enabled"] == null) d["enabled"] = false;
                        d["loaded"] = false; d["status"] = "off (" + mm.Groups[2].Value + ")";
                        continue;
                    }
                    mm = Regex.Match(msg, @"^(\S+) needs (\S+), which (.+?)(?::|$)");
                    if (mm.Success) {
                        var d = GetMod(mods, mm.Groups[1].Value);
                        ((List<object>)d["requires"]).Add(Req(mm.Groups[2].Value, false, Cut(mm.Groups[3].Value, 120)));
                        d["loaded"] = false; d["status"] = "does nothing: needs " + mm.Groups[2].Value + ", which " + Cut(mm.Groups[3].Value, 80);
                        if (d["enabled"] == null) d["enabled"] = true;
                        continue;
                    }
                    mm = Regex.Match(msg, @"^(.+?) (load failed, error .+|load faulted .+|Nioh3Mod_Init faulted.*)$");
                    if (!mm.Success) mm = Regex.Match(msg, @"^(.+?): (nioh3_plugin_initialize (?:false|faulted).*)$");
                    if (mm.Success) {
                        var d = GetMod(mods, mm.Groups[1].Value);
                        d["loaded"] = false; d["status"] = "FAILED: " + Cut(mm.Groups[2].Value, 120);
                        continue;
                    }
                    mm = Regex.Match(msg, @"^(\S+) (missing \(.*\), skipped|skipped.*)$");
                    if (mm.Success && !msg.StartsWith("manifest ")) {
                        var d = GetMod(mods, mm.Groups[1].Value);
                        d["loaded"] = false; d["status"] = Cut(mm.Groups[2].Value, 140);
                        if (d["enabled"] == null) d["enabled"] = true;
                        continue;
                    }
                    mm = LoadedRx.Match(msg);
                    if (mm.Success && !msg.StartsWith("done:") && !msg.StartsWith("plugins:") && !msg.StartsWith("manifest ")) {
                        var d = GetMod(mods, mm.Groups[1].Value);
                        d["loaded"] = true; d["status"] = Cut(mm.Groups[2].Value, 80);
                        if (d["enabled"] == null) d["enabled"] = true;
                    }
                }
            }
            foreach (var s in sources) {  // Requires= lines in manifests / mod configs
                if (s.Kind != "config") continue;
                foreach (string l in s.Lines) {
                    Match mm = Regex.Match(l, @"\bRequires=(\S+)");
                    if (!mm.Success) continue;
                    string owner = s.Mod;
                    if (owner == "" || owner.ToLowerInvariant() == "enginefix") continue;
                    foreach (string r0 in mm.Groups[1].Value.Split(',')) {
                        string r = r0.Trim();
                        var reqs = (List<object>)GetMod(mods, owner)["requires"];
                        if (r != "" && !reqs.Any(x => ((string)((JObj)x)["mod"]).ToLowerInvariant() == r.ToLowerInvariant())) reqs.Add(Req(r, null, ""));
                    }
                }
            }
            foreach (var kv in mods)
                foreach (JObj r in (List<object>)((JObj)kv.Value)["requires"])
                    if (r["ok"] == null) {
                        JObj other = null;
                        foreach (var kv2 in mods) if (kv2.Key.ToLowerInvariant() == ((string)r["mod"]).ToLowerInvariant()) { other = (JObj)kv2.Value; break; }
                        r["ok"] = other != null && Equals(other["loaded"], true);
                    }
            return mods;
        }

        static List<string> Health(List<IndexSource> sources, JObj mods) {
            var refs = new List<string>();
            var seen = new HashSet<string>();
            foreach (var s in sources) {
                if (s.Kind == "skipped") {
                    int lastPid = 0;
                    for (int i = 0; i < s.Lines.Count; i++) if (s.Lines[i].StartsWith("pid=")) lastPid = i;
                    for (int i = lastPid; i < s.Lines.Count; i++) {
                        string l = s.Lines[i];
                        int p = l.IndexOf("pattern not found: ", StringComparison.Ordinal);
                        if (p < 0) continue;
                        string feat = l.Substring(p + 19).Trim();
                        string owner = feat != "" ? feat.Split(new[] { ' ' }, 2)[0] : s.Mod;
                        string key = owner.ToLowerInvariant() + "\u0001" + feat;
                        if (!seen.Add(key)) continue;
                        var d = GetMod(mods, owner);
                        d["hooks_missing"] = (int)d["hooks_missing"] + 1;
                        var miss = (List<object>)d["missing"];
                        if (miss.Count < 12) miss.Add(Cut(feat, 120));
                    }
                    refs.Add(Ref(s, 1, s.Lines.Count));
                } else if (s.Kind == "log") {
                    string owner = s.Mod;
                    int from = Math.Max(0, s.Lines.Count - 20000);
                    for (int i = from; i < s.Lines.Count; i++) {
                        string l = s.Lines[i];
                        Match mm = Regex.Match(l, @"\bSites\s+(\S+)\s+(\d+)/(\d+) resolved");
                        if (mm.Success) {
                            var d = GetMod(mods, owner);
                            int f = int.Parse(mm.Groups[2].Value), t = int.Parse(mm.Groups[3].Value);
                            d["hooks_found"] = (int)d["hooks_found"] + f;
                            d["hooks_missing"] = (int)d["hooks_missing"] + t - f;
                            continue;
                        }
                        mm = Regex.Match(l, @"\]\s+hook (\S+) \S+ (ok|failed|not found|refused)", RegexOptions.IgnoreCase);
                        if (mm.Success) {
                            var d = GetMod(mods, owner);
                            if (mm.Groups[2].Value.ToLowerInvariant() == "ok") d["hooks_found"] = (int)d["hooks_found"] + 1;
                            else {
                                d["hooks_missing"] = (int)d["hooks_missing"] + 1;
                                var miss = (List<object>)d["missing"];
                                if (miss.Count < 12) miss.Add(mm.Groups[1].Value);
                            }
                        }
                    }
                    if (owner != "" && (string)GetMod(mods, owner)["log"] == "") GetMod(mods, owner)["log"] = s.Path;
                }
            }
            return refs;
        }

        static JObj Crash(List<IndexSource> sources) {
            var files = new List<JObj>();
            foreach (var s in sources) {
                if (s.Kind != "crash") continue;
                Match reason = First(@"^reason:\s+(.+)$", new[] { s.Text }, RegexOptions.Multiline);
                Match where = First(@"^\s*address:\s+\S+\s+=\s+(\S+\+0x[0-9A-Fa-f]+)", new[] { s.Text }, RegexOptions.Multiline)
                              ?? First(@"^\s*(?:at|where|faulting module|crash at):?\s+(\S+\+0x[0-9A-Fa-f]+)", new[] { s.Text }, RegexOptions.Multiline | RegexOptions.IgnoreCase)
                              ?? First(@"((?:Nioh3\.exe|\b[\w.-]+\.(?:dll|asi))\+0x[0-9A-Fa-f]+)(?! /)", new[] { s.Text }, RegexOptions.IgnoreCase);
                var f = new JObj();
                f["file"] = s.Path; f["mtime"] = s.Mtime; f["reason"] = reason != null ? Cut(reason.Groups[1].Value, 120) : ""; f["at"] = where != null ? where.Groups[1].Value : "";
                files.Add(f);
            }
            files = files.OrderByDescending(f => ((string)f["file"]).ToLowerInvariant().IndexOf("-latest", StringComparison.Ordinal) < 0)
                         .ThenByDescending(f => (string)f["mtime"], StringComparer.Ordinal)
                         .ThenByDescending(f => (string)f["file"], StringComparer.Ordinal).ToList();
            var o = new JObj();
            o["count"] = files.Count;
            o["latest"] = files.Count > 0 ? files[0] : null;
            o["files"] = files.Take(30).Select(f => (object)f["file"]).ToList();
            return o;
        }

        static JObj StallRow(IndexSource s, int i) {
            var st = new JObj(); st["ref"] = Ref(s, i); st["text"] = Cut(s.Lines[i - 1].Trim(), 200); return st;
        }

        // stalls: first 40 STALL lines over log/snapshot/events sources in order. scanned = stall rows already found while
        // counting (same IterLines), so big logs are parsed once.
        static List<object> Stalls(List<IndexSource> sources, Dictionary<IndexSource, List<JObj>> scanned) {
            var o = new List<object>();
            foreach (var s in sources) {
                if (s.Kind != "log" && s.Kind != "snapshot" && s.Kind != "events") continue;
                List<JObj> rows;
                if (scanned.TryGetValue(s, out rows)) {
                    foreach (var r in rows) { o.Add(r); if (o.Count >= 40) return o; }
                    continue;
                }
                foreach (var kv in IterLines(s)) {
                    if (!IsStall(kv.Value)) continue;
                    o.Add(StallRow(s, kv.Key));
                    if (o.Count >= 40) return o;
                }
            }
            return o;
        }

        static bool SameValue(string a, string b) {
            double x, y;
            if (PyFloat(a, out x) && PyFloat(b, out y)) return x == y;
            return a.Trim().ToLowerInvariant() == b.Trim().ToLowerInvariant();
        }
        static bool PyFloat(string s, out double v) {
            return double.TryParse((s ?? "").Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out v);
        }

        static List<object> SettingsDiff(List<KeyValuePair<string, JObj>> iniAll, IDictionary<string, string> defaults) {
            var o = new List<object>();
            if (defaults == null || defaults.Count == 0) return o;
            var low = new Dictionary<string, string>();
            foreach (var kv in defaults) low[kv.Key.ToLowerInvariant()] = kv.Value;
            foreach (var p in iniAll)
                foreach (var sec in p.Value)
                    foreach (var kv in (JObj)sec.Value) {
                        string dv;
                        if (!low.TryGetValue((sec.Key + "." + kv.Key).ToLowerInvariant(), out dv)) continue;
                        string val = (string)kv.Value;
                        if (!SameValue(val, dv)) {
                            var e = new JObj(); e["setting"] = sec.Key + "." + kv.Key; e["value"] = Cut(val, 60); e["default"] = Cut(dv, 60); e["file"] = p.Key;
                            o.Add(e);
                        }
                    }
            return o.Take(200).ToList();
        }

        static List<object> AreaSettingsOf(List<KeyValuePair<string, JObj>> iniAll, string area) {
            string[] pats;
            if (!AreaSettings.TryGetValue(area, out pats)) pats = new string[0];
            var o = new List<object>();
            foreach (var p in iniAll)
                foreach (var sec in p.Value)
                    foreach (var kv in (JObj)sec.Value)
                        if (pats.Any(pt => SettingMatches(pt, sec.Key, kv.Key))) {
                            var e = new JObj(); e["setting"] = sec.Key + "." + kv.Key; e["value"] = Cut((string)kv.Value, 80); e["file"] = p.Key;
                            o.Add(e);
                        }
            return o.Take(80).ToList();
        }

        static List<object> Noisy(IndexSource src) {
            var counts = new Dictionary<string, int>();
            var order = new List<string>();
            foreach (string l in src.Lines) {
                Match m = StampRx.Match(l);
                if (!m.Success) continue;
                string rest = l.Substring(m.Length);
                while (true) { Match g = GroupRx.Match(rest); if (!g.Success) break; rest = rest.Substring(g.Length); }
                Match t = TagWordRx.Match(rest.Trim());
                if (t.Success) {
                    string k = t.Groups[1].Value;
                    if (!counts.ContainsKey(k)) { counts[k] = 0; order.Add(k); }
                    counts[k]++;
                }
            }
            int n = Math.Max(1, src.Lines.Count);
            var o = new List<object>();
            foreach (string k in order.OrderBy(x => -counts[x]).Take(3)) {
                int v = counts[k];
                if (v * 4 >= n && v >= 1000) {
                    var e = new JObj(); e["tag"] = k; e["lines"] = v; e["pct"] = Math.Round(100.0 * v / n, 1, MidpointRounding.ToEven);
                    o.Add(e);
                }
            }
            return o;
        }

        static IEnumerable<KeyValuePair<int, IndexLine>> IterLines(IndexSource src) {
            string fm = src.Mod;
            string secArea = null;
            bool sectioned = src.Kind == "snapshot" || src.Kind == "crash";
            var evRx = new Regex(@"^(\w+)\t(.*)$");
            for (int i = 0; i < src.Lines.Count; i++) {
                string raw = src.Lines[i];
                if (raw.Trim() == "") continue;
                if (sectioned) {
                    Match h = SectionRx.Match(raw);
                    if (h.Success) {  // "-- loading times --" headers are structure, not log lines
                        string head = h.Groups[1].Value.ToLowerInvariant();
                        secArea = SectionArea.Where(p => head.StartsWith(p[0], StringComparison.Ordinal)).Select(p => p[1]).FirstOrDefault();
                        continue;
                    }
                    if (RuleLineRx.IsMatch(raw)) continue;
                }
                if (src.Kind == "events" && raw.StartsWith("{")) continue;
                string mod = fm, text = raw;
                if (src.Kind == "events") {
                    Match mm = evRx.Match(raw);
                    if (mm.Success) { mod = mm.Groups[1].Value; text = mm.Groups[2].Value; }
                } else if (src.Kind == "snapshot") {
                    text = raw.StartsWith("  ") ? raw.Substring(2) : raw;
                    mod = "";
                }
                var ln = ParseLine(text, mod);
                if (src.Kind == "activity") {  // "2026-12-20 01:57:22 [LAUNCH_RESULT] ...": the group is the Forge action, not a mod
                    ln.Tag = ln.Mod != "" ? ln.Mod : ln.Tag;
                    ln.Mod = "ModForge";
                    ln.Level = Regex.IsMatch(ln.Tag, "FAIL|ERROR") ? "W" : "I";
                    string ta = ln.Level == "W" ? TagArea(ln.Msg) : null;
                    ln.Area = ta ?? "update";
                }
                if (secArea != null && !ln.ExplicitArea && TagArea(ln.Msg) == null) ln.Area = secArea;
                yield return new KeyValuePair<int, IndexLine>(i + 1, ln);
            }
        }

        static readonly string[] ModDirs = { "mods", "performance", "feature", "scripts", "plugins", "update" };
        static readonly string[] LoaderProxies = { "dinput8", "winmm", "version", "dxgi", "d3d12" };

        static string PyLstrip(string s, string chars) { int i = 0; while (i < s.Length && chars.IndexOf(s[i]) >= 0) i++; return s.Substring(i); }
        static string Tail(string p) { int k = p.LastIndexOf('/'); return k >= 0 ? p.Substring(k + 1) : p; }

        // Third-party and duplicate modules from game-folder relative paths (tree.tsv rows, or paths seen in the texts).
        public static JObj Modules(IEnumerable<string> paths) {
            var seen = new Dictionary<string, List<string>>();
            var third = new List<string>();
            foreach (string raw in paths) {
                string p = PyLstrip((raw ?? "").Replace('\\', '/').Trim(), "./");
                string low = p.ToLowerInvariant();
                string name = Tail(low);
                string top0 = low.Split('/')[0];
                if (name.EndsWith(".shrine-off") || ("/" + low).Contains("/nioh3-old-asi-backup/") || ("/" + low).Contains("/n3bak/") || top0.Contains("backup")) continue;
                int dot = name.LastIndexOf('.');
                string stem = dot >= 0 ? name.Substring(0, dot) : "", ext = dot >= 0 ? name.Substring(dot + 1) : name;
                string top = low.Contains("/") ? top0 : "";
                if (ext == "asi" || (ext == "dll" && (ModDirs.Contains(top) || (top == "" && LoaderProxies.Contains(stem))))) {
                    List<string> v;
                    if (!seen.TryGetValue(stem, out v)) seen[stem] = v = new List<string>();
                    if (!v.Contains(p)) v.Add(p);
                    if (!FirstParty.Contains(stem) && !LoaderProxies.Contains(stem) && !stem.StartsWith("nioh3", StringComparison.Ordinal) && !third.Contains(p)) third.Add(p);
                    else if (stem.StartsWith("nioh3", StringComparison.Ordinal) && !FirstParty.Contains(stem) && !third.Contains(p)) third.Add(p);  // Nioh3Fix.asi: third-party
                }
            }
            var dups = new List<object>();
            foreach (var kv in seen.OrderBy(x => x.Key, StringComparer.Ordinal)) {
                var v = kv.Value;
                if (v.Select(x => x.Contains("/") ? x.ToLowerInvariant().Substring(0, x.LastIndexOf('/')) : "").Distinct().Count() < 2) continue;
                var d = new JObj(); d["module"] = Tail(v[0]); d["copies"] = v.Select(x => (object)x).ToList();
                dups.Add(d);
            }
            var o = new JObj();
            o["third_party"] = third.Take(60).Select(x => (object)x).ToList();
            o["duplicates"] = dups.Take(30).ToList();
            return o;
        }

        static readonly Regex GameExeRx = new Regex(@"([A-Za-z]:[\\/][^\r\n\t""<>|]*?)[\\/]Nioh3\.exe\b", RegexOptions.CultureInvariant);
        static readonly Regex AbsModRx = new Regex(@"([A-Za-z]:[\\/][^\r\n\t""<>|]*?\.(?:asi|dll))\b", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly Regex BareAsiRx = new Regex(@"(?:^|[\s,(])([\w.-]+\.asi)\b", RegexOptions.CultureInvariant);

        static List<string> ModulePaths(List<IndexSource> sources, IList<string> tree) {
            if (tree != null && tree.Count > 0) return tree.ToList();
            var o = new List<string>();
            string game = "";
            foreach (var s in sources) {
                if (s.Kind != "snapshot" && s.Kind != "crash" && s.Kind != "log") continue;
                foreach (string l in s.Lines) {
                    bool exe = l.IndexOf("Nioh3.exe", StringComparison.Ordinal) >= 0;
                    string ll = l.ToLowerInvariant();
                    bool mod = ll.IndexOf(".asi", StringComparison.Ordinal) >= 0 || ll.IndexOf(".dll", StringComparison.Ordinal) >= 0;
                    if (!exe && !mod) continue;
                    if (exe && game == "") {
                        Match m = GameExeRx.Match(l);
                        if (m.Success) game = m.Groups[1].Value.Replace('\\', '/').ToLowerInvariant().TrimEnd('/') + "/";
                    }
                    if (!mod) continue;
                    foreach (Match mm in AbsModRx.Matches(l)) {
                        string q = mm.Groups[1].Value.Replace('\\', '/');
                        if (game != "" && q.ToLowerInvariant().StartsWith(game, StringComparison.Ordinal)) o.Add(q.Substring(game.Length));
                    }
                    foreach (Match mm in BareAsiRx.Matches(l)) o.Add(mm.Groups[1].Value);
                }
            }
            return o;
        }

        static readonly Regex LoaderLineRx = new Regex(@"^loader:\s+(\d+) cop(?:y|ies) of Nioh3Engine\.asi (registered \((\d+) mapped\)|mapped, no single-instance guard)(.*)$");
        static readonly Regex InertLogRx = new Regex(@"\binert duplicate (.+?): Nioh3Engine\.asi already runs from (.+?) in this process");
        static readonly Regex MovedLogRx = new Regex(@"\bduplicate (.+?) moved to Nioh3-old-asi-backup\\");
        public const string UnguardedNote = "copies mapped without the single-instance guard (loader before report #303): a copy outside the game folder " +
                                            "only runs if its own folder has Common\\Core.dll; otherwise it loads nothing";

        // Every Nioh3Engine.asi copy (report #303), from the snapshot / newest crash "loader:" line, the "-- loaded modules --" list and
        // the loader's Nioh3Engine.log lines. null when nothing mentions a copy. (Refs use the 0-based line index, like report_index.py.)
        static JObj LoaderCopies(List<IndexSource> sources) {
            object mapped = null, registered = null; string active = null;
            var inert = new List<string>(); var moved = new List<string>(); var copies = new List<string>(); var refs = new List<string>();
            int unguarded = 0;
            bool seen = false;
            var texts = sources.Where(x => x.Kind == "snapshot" || x.Kind == "crash")
                .OrderBy(x => x.Kind != "snapshot").ThenBy(x => x.Path.ToLowerInvariant().Contains("-latest"))
                .ThenByDescending(x => x.Mtime ?? "", StringComparer.Ordinal).ThenByDescending(x => x.Path, StringComparer.Ordinal).ToList();
            foreach (var s in texts) {  // the snapshot first, else the newest crash report
                bool lineHit = false, inMods = false;
                int modsN = 0;
                for (int i = 0; i < s.Lines.Count; i++) {
                    string t = s.Lines[i].Trim();
                    if (t.StartsWith("-- ", StringComparison.Ordinal)) { inMods = t.StartsWith("-- loaded modules", StringComparison.Ordinal); continue; }
                    if (inMods && Regex.IsMatch(t, @"[\\/]Nioh3Engine\.asi$", RegexOptions.IgnoreCase)) {
                        modsN++;
                        if (modsN == 1) refs.Add(Ref(s, i + 1));
                        if (copies.Count < 8) { var sp = Regex.Split(t, @"\s{2,}"); copies.Add(sp[sp.Length - 1]); }
                    }
                    Match m = LoaderLineRx.Match(t);
                    if (m.Success && !lineHit) {
                        lineHit = true;
                        refs.Add(Ref(s, i + 1));
                        int n = int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture);
                        if (m.Groups[3].Success) {
                            registered = n; mapped = int.Parse(m.Groups[3].Value, CultureInfo.InvariantCulture);
                            foreach (string part0 in m.Groups[4].Value.Split(';')) {
                                string part = part0.Trim().TrimStart(',').Trim();
                                if (part.StartsWith("active ", StringComparison.Ordinal)) active = part.Substring(7).Trim();
                                else if (part.StartsWith("inert duplicate ", StringComparison.Ordinal)) inert.Add(part.Substring(16).Trim());
                                else {
                                    Match mm = Regex.Match(part, @"^(\d+) older cop(?:y|ies) without the guard");
                                    if (mm.Success) unguarded = int.Parse(mm.Groups[1].Value, CultureInfo.InvariantCulture);
                                }
                            }
                        } else { mapped = n; unguarded = n; }
                    }
                }
                if (lineHit || modsN > 0) {
                    if (modsN > 0 && (mapped == null || (int)mapped == 0)) mapped = modsN;
                    seen = true;
                    break;
                }
            }
            IndexSource ls; int start, end;
            LoaderSession(sources, out ls, out start, out end);
            if (ls != null) {
                for (int i = start; i < end; i++) {
                    string l = ls.Lines[i];
                    Match m = InertLogRx.Match(l);
                    if (m.Success) {
                        seen = true;
                        if (!inert.Contains(m.Groups[1].Value)) inert.Add(m.Groups[1].Value);
                        if (string.IsNullOrEmpty(active)) active = m.Groups[2].Value;
                        refs.Add(Ref(ls, i + 1));
                        continue;
                    }
                    m = MovedLogRx.Match(l);
                    if (m.Success) { seen = true; moved.Add(m.Groups[1].Value); refs.Add(Ref(ls, i + 1)); }
                    else if (l.Contains("no single-instance guard")) { seen = true; unguarded = Math.Max(unguarded, 1); refs.Add(Ref(ls, i + 1)); }
                }
            }
            if (!seen) return null;
            int mappedN = mapped == null ? 0 : (int)mapped;
            if (mappedN > 1 && registered == null && inert.Count == 0 && string.IsNullOrEmpty(active)) unguarded = mappedN;
            var o = new JObj();
            o["mapped"] = mapped; o["registered"] = registered; o["active"] = active; o["inert"] = Strs(inert); o["unguarded"] = unguarded;
            o["moved"] = Strs(moved); o["copies"] = Strs(copies); o["note"] = unguarded != 0 ? UnguardedNote : ""; o["refs"] = Strs(refs.Take(8));
            return o;
        }

        static List<object> Strs(IEnumerable<string> x) { return x.Select(v => (object)v).ToList(); }

        // The REPORT_INDEX.json object. meta keys (all optional): mod_version, forge_version, engine_fix, game_stamp, os, gpu,
        // gpu_vendor, via, made_utc, player_text, limit_note. tree = game-folder relative paths (tree.tsv rows) for "modules".
        public static JObj Build(List<IndexSource> sources, IDictionary<string, string> meta = null, IDictionary<string, string> defaults = null,
                                 IList<string> tree = null) {
            var iniAll = new List<KeyValuePair<string, JObj>>();
            JObj iniMain = null;
            foreach (var s in sources) {
                if (s.Kind == "config" && s.Path.ToLowerInvariant().EndsWith(".ini")) {
                    var ini = ParseIni(s.Text);
                    int at = iniAll.FindIndex(p => p.Key == s.Path);  // dict semantics: a repeat replaces in place
                    if (at >= 0) iniAll[at] = new KeyValuePair<string, JObj>(s.Path, ini); else iniAll.Add(new KeyValuePair<string, JObj>(s.Path, ini));
                    if (s.Path.ToLowerInvariant().EndsWith("nioh3enginefix.ini") && (s.Path.ToLowerInvariant().Contains("performance/enginefix") || iniMain == null))
                        iniMain = ini;
                }
            }
            var acc = new Acc();
            var files = new List<object>();
            var stallRows = new Dictionary<IndexSource, List<JObj>>();
            // a Forge report.txt quotes log tails that the bundle also ships whole under logs/: count those once (from logs/)
            bool hasLogs = sources.Any(s => s.Kind == "log");
            foreach (var s in sources) {
                var e = new JObj();
                e["path"] = s.Path; e["kind"] = s.Kind; e["mod"] = s.Mod; e["size"] = s.Size; e["mtime"] = s.Mtime; e["lines"] = s.Lines.Count; e["trimmed_bytes"] = s.Trimmed;
                if (s.Kind == "log" || s.Kind == "events" || s.Kind == "activity" || (s.Kind == "snapshot" && !hasLogs)) {  // crash reports: listed, not scanned
                    int errs = 0, warns = 0;
                    var st = new List<JObj>();
                    foreach (var kv in IterLines(s)) {
                        acc.Add(s, kv.Key, kv.Value);
                        if (kv.Value.Level == "E") errs++;
                        if (kv.Value.Level == "W") warns++;
                        if (st.Count < 40 && IsStall(kv.Value)) st.Add(StallRow(s, kv.Key));
                    }
                    if (s.Kind != "activity") stallRows[s] = st;
                    e["errors"] = errs; e["warnings"] = warns;
                    var noisy = s.Kind == "log" ? Noisy(s) : new List<object>();
                    if (noisy.Count > 0) e["noisy"] = noisy;
                }
                files.Add(e);
            }
            var loaderRefs = new List<string>();
            var mods = Mods(sources, iniMain ?? new JObj(), loaderRefs);
            var healthRefs = Health(sources, mods);
            var crash = Crash(sources);
            var stalls = Stalls(sources, stallRows);
            var groups = acc.Groups.Values.OrderBy(g => g.Level != "E").ThenBy(g => -g.Count).ThenBy(g => g.Order).ToList();
            string playerText = Meta(meta, "player_text");
            var lc = crash["latest"] as JObj;
            if ((int)crash["count"] > 0) {
                var ca = acc.AreaMap["crash"];
                ca.Crashes = (int)crash["count"];
                ca.CrashRefs = ((IList)crash["files"]).Cast<object>().Take(8).Select(f => S(f) + ":1").ToList();
                string at = lc != null ? S(lc["at"]) : "";
                at = at.Split(new[] { '+' }, 2)[0];
                string stem = Regex.Replace(at, @"(?i)\.(asi|dll|exe)$", "");
                string owner = at.ToLowerInvariant() == "nioh3.exe" ? "game" : (stem != "" ? ModOfPath(stem + ".log") : "");
                if (owner != "") {
                    var md = acc.Mod(owner);
                    md.Crashes++;
                    md.CrashRefs.Add(S(lc["file"]) + ":1");
                }
            }
            var areaTable = AreaIds.Select((a, i) => new { a, i, d = acc.AreaMap[a] })
                .OrderBy(x => -x.d.Errors).ThenBy(x => -x.d.Crashes).ThenBy(x => -x.d.Stalls).ThenBy(x => -x.d.Warnings).ThenBy(x => x.i)
                .Select(x => {
                    var r = new JObj(); r["area"] = x.a; r["errors"] = x.d.Errors; r["warnings"] = x.d.Warnings; r["stalls"] = x.d.Stalls;
                    r["crashes"] = x.d.Crashes; r["lines"] = x.d.Lines; r["first"] = x.d.Refs.Concat(x.d.StallRefs).Concat(x.d.CrashRefs).FirstOrDefault() ?? "";
                    return r;
                }).ToList();
            var modTable = acc.Mods.Values.Where(d => d.Errors != 0 || d.Warnings != 0 || d.Stalls != 0 || d.Crashes != 0)
                .OrderBy(d => -d.Errors).ThenBy(d => -d.Crashes).ThenBy(d => -d.Stalls).ThenBy(d => -d.Warnings).ThenBy(d => d.Name.ToLowerInvariant(), StringComparer.Ordinal)
                .Select(d => {
                    var r = new JObj(); r["mod"] = d.Name; r["errors"] = d.Errors; r["warnings"] = d.Warnings; r["stalls"] = d.Stalls; r["crashes"] = d.Crashes;
                    r["refs"] = Strs(d.Refs.Concat(d.StallRefs).Concat(d.CrashRefs).Take(8));
                    return (object)r;
                }).ToList();
            string topArea = areaTable.Where(r => (string)r["area"] != "core" && ((int)r["errors"] != 0 || (int)r["crashes"] != 0 || (int)r["stalls"] != 0))
                                      .Select(r => (string)r["area"]).FirstOrDefault();
            var where = new List<JObj>();
            Action<string, string> W = (r, why) => { var x = new JObj(); x["ref"] = r; x["why"] = why; where.Add(x); };
            if (lc != null && lc.Count > 0) W(S(lc["file"]) + ":1-60", "newest crash report: " + S(lc["reason"]) + " " + S(lc["at"]));
            if (loaderRefs.Count > 0) W(loaderRefs[0], "last mod loader run (what loaded, what was off or skipped)");
            foreach (var g in groups.Take(8))
                if (!where.Any(x => (string)x["ref"] == g.First))
                    W(g.First, g.Level + " x" + g.Count + " [" + g.Area + "/" + g.Mod + "]: " + Cut(g.Text, 90));
            foreach (JObj st in stalls.Take(3)) W((string)st["ref"], "load stall");
            foreach (string r in healthRefs.Take(4)) W(r, "features skipped (pattern not found on this game build)");
            var trimmed = files.Cast<JObj>().Where(f => Convert.ToInt64(f["trimmed_bytes"]) != 0).Select(f => (object)f["path"]).ToList();
            var areas = new JObj();
            foreach (string a in AreaIds) {
                var d = acc.AreaMap[a];
                var x = new JObj();
                x["errors"] = d.Errors; x["warnings"] = d.Warnings; x["stalls"] = d.Stalls; x["crashes"] = d.Crashes; x["lines"] = d.Lines;
                x["refs"] = Strs(d.Refs); x["stall_refs"] = Strs(d.StallRefs); x["crash_refs"] = Strs(d.CrashRefs);
                x["top"] = groups.Where(g => g.Area == a).Take(3).Select(g => {
                    var t = new JObj(); t["level"] = g.Level; t["count"] = g.Count; t["text"] = Cut(g.Text, 140); t["first"] = g.First; return (object)t;
                }).ToList();
                areas[a] = x;
            }
            var errorList = groups.Take(60).Select(g => {
                var x = new JObj();
                x["level"] = g.Level; x["area"] = g.Area; x["mod"] = g.Mod; x["text"] = g.Text; x["count"] = g.Count; x["first"] = g.First; x["last"] = g.Last;
                x["files"] = Strs(g.Files);
                return (object)x;
            }).ToList();
            var areaSet = new JObj();
            if (topArea != null) areaSet[topArea] = AreaSettingsOf(iniAll, topArea);
            var tr = new JObj(); tr["any"] = trimmed.Count > 0; tr["files"] = trimmed; tr["note"] = Meta(meta, "limit_note");
            var idx = new JObj();
            idx["schema"] = Schema;
            idx["made_utc"] = Meta(meta, "made_utc");
            idx["via"] = Meta(meta, "via");
            idx["player_text"] = Cut(playerText, 300);
            idx["versions"] = Facts(sources, meta);
            idx["area_table"] = areaTable.Cast<object>().ToList();
            idx["mod_table"] = modTable;
            idx["mods"] = mods;
            idx["modules"] = Modules(ModulePaths(sources, tree));
            idx["loader_copies"] = LoaderCopies(sources);
            idx["areas"] = areas;
            idx["errors"] = errorList;
            idx["error_groups_total"] = groups.Count;
            idx["crash"] = crash;
            idx["stalls"] = stalls;
            idx["settings_changed"] = SettingsDiff(iniAll, defaults);
            idx["area_settings"] = areaSet;
            idx["files"] = files;
            idx["trimmed"] = tr;
            idx["where_to_look"] = where.Take(16).Select(x => (object)x).ToList();
            return (JObj)RedactObj(idx);
        }

        // ---- SUMMARY.md ----
        static string S(object o) { return o == null ? "" : Convert.ToString(o, CultureInfo.InvariantCulture); }
        static bool Truthy(object o) {
            if (o == null) return false;
            if (o is bool) return (bool)o;
            if (o is int) return (int)o != 0;
            if (o is long) return (long)o != 0;
            var s = o as string; if (s != null) return s != "";
            var l = o as IList; if (l != null) return l.Count > 0;
            var j = o as JObj; if (j != null) return j.Count > 0;
            return true;
        }
        static string Or(object o, string dflt) { return Truthy(o) ? S(o) : dflt; }
        static string PyNum(object o) {
            if (o is double) { double d = (double)o; return d == Math.Floor(d) && Math.Abs(d) < 1e15 ? d.ToString("0.0", CultureInfo.InvariantCulture) : d.ToString("R", CultureInfo.InvariantCulture); }
            return S(o);
        }

        public static string RenderSummary(JObj idx, int maxLines = 110) {
            var v = (JObj)idx["versions"];
            var o = new List<string> { "# Report summary", "" };
            if (Truthy(idx["player_text"])) o.Add("- Player wrote: \"" + Cut(S(idx["player_text"]), 160).Replace("\n", " ") + "\"");
            o.Add("- Mod pack " + Or(v["mod_pack"], "?") + ", Engine Fix " + Or(v["engine_fix"], "?") + ", Mod Forge " + Or(v["mod_forge"], "?"));
            string gv = Or(v["game_version"], "unknown");
            object up = v["game_up_to_date"];
            o.Add("- Game " + gv + " (exe stamp " + Or(v["game_exe_stamp"], "?") + ")" + (up == null || Equals(up, true) ? "" : " - not the latest " + LatestGame));
            o.Add("- OS " + Or(v["os"], "?") + ", GPU " + Or(v["gpu_vendor"], "?"));
            var mods = (idx["mods"] as JObj) ?? new JObj();
            var on = mods.Where(kv => Truthy(((JObj)kv.Value)["enabled"])).Select(kv => kv.Key).ToList();
            var loaded = mods.Where(kv => Truthy(((JObj)kv.Value)["loaded"])).Select(kv => kv.Key).ToList();
            var notl = mods.Where(kv => Truthy(((JObj)kv.Value)["enabled"]) && Equals(((JObj)kv.Value)["loaded"], false))
                           .Select(kv => kv.Key + " (" + Cut(S(((JObj)kv.Value)["status"]), 60) + ")").ToList();
            if (mods.Count > 0) o.Add("- Mods: " + on.Count + " on, " + loaded.Count + " loaded" + (notl.Count > 0 ? "; NOT loaded: " + string.Join(", ", notl.Take(6).ToArray()) : ""));
            var unmet = new List<string>();
            foreach (var kv in mods) foreach (JObj r in (IList)((JObj)kv.Value)["requires"]) if (Equals(r["ok"], false)) unmet.Add(kv.Key + " needs " + S(r["mod"]));
            if (unmet.Count > 0) o.Add("- Requires= not met: " + string.Join(", ", unmet.Take(6).ToArray()));
            var miss = mods.Where(kv => Truthy(((JObj)kv.Value)["hooks_missing"])).Select(kv => kv.Key + " " + S(((JObj)kv.Value)["hooks_missing"])).ToList();
            if (miss.Count > 0) o.Add("- Hooks/patterns missing: " + string.Join(", ", miss.Take(8).ToArray()));
            var c = (idx["crash"] as JObj) ?? new JObj();
            if (Truthy(c["count"])) {
                var lt = (c["latest"] as JObj) ?? new JObj();
                o.Add("- Crash reports: " + S(c["count"]) + ", newest `" + S(lt["file"]) + "` " + S(lt["reason"]) + " " + S(lt["at"]));
            }
            var stalls = (idx["stalls"] as IList) ?? new List<object>();
            if (stalls.Count > 0) o.Add("- Load stalls: " + stalls.Count + " (first `" + S(((JObj)stalls[0])["ref"]) + "`)");
            var md_ = (idx.Has("modules") ? idx["modules"] as JObj : null) ?? new JObj();
            var tp = (md_.Has("third_party") ? md_["third_party"] as IList : null) ?? new List<object>();
            if (tp.Count > 0) o.Add("- Third-party modules: " + string.Join(", ", tp.Cast<object>().Take(8).Select(S).ToArray()));
            var lc_ = (idx.Has("loader_copies") ? idx["loader_copies"] as JObj : null) ?? new JObj();
            var lcInert = (lc_["inert"] as IList) ?? new List<object>();
            int nCopies = Math.Max(Math.Max(lc_["mapped"] == null ? 0 : Convert.ToInt32(lc_["mapped"]), lc_["registered"] == null ? 0 : Convert.ToInt32(lc_["registered"])),
                                   lcInert.Count + (Truthy(lc_["active"]) ? 1 : 0));
            if (nCopies > 1 || Truthy(lc_["moved"]) || Truthy(lc_["unguarded"])) {
                var bits = new List<string>();
                if (Truthy(lc_["active"])) bits.Add("active " + S(lc_["active"]));
                bits.AddRange(lcInert.Cast<object>().Take(4).Select(p => "inert " + S(p)));
                if (bits.Count == 0 && Truthy(lc_["copies"])) bits.Add("mapped " + string.Join(", ", ((IList)lc_["copies"]).Cast<object>().Take(4).Select(S).ToArray()));
                if (Truthy(lc_["moved"])) bits.Add("moved to Nioh3-old-asi-backup: " + string.Join(", ", ((IList)lc_["moved"]).Cast<object>().Take(4).Select(S).ToArray()));
                if (Truthy(lc_["unguarded"]))
                    bits.Add(S(lc_["unguarded"]) + " without the single-instance guard (a copy outside the game folder only runs if its own folder has Common\\Core.dll)");
                o.Add("- Nioh3Engine.asi copies: " + nCopies + "; " + string.Join("; ", bits.ToArray()));
            }
            var dp = (md_.Has("duplicates") ? md_["duplicates"] as IList : null) ?? new List<object>();
            foreach (JObj d in dp.Cast<JObj>().Take(4))
                o.Add("- DUPLICATE " + S(d["module"]) + ": " + string.Join(", ", ((IList)d["copies"]).Cast<object>().Take(5).Select(S).ToArray()));
            var tr = (idx["trimmed"] as JObj) ?? new JObj();
            if (Truthy(tr["any"])) {
                var tf = ((IList)tr["files"]).Cast<object>().Select(S).ToList();
                o.Add("- TRIMMED to fit the upload limit: " + string.Join(", ", tf.Take(6).ToArray()) + (tf.Count > 6 ? " (+" + (tf.Count - 6) + " more)" : ""));
            }
            o.AddRange(new[] { "", "## Counts by area (sorted by errors)", "", "| area | err | warn | stall | crash | first |", "|---|---|---|---|---|---|" });
            var at = (idx.Has("area_table") ? idx["area_table"] as IList : null) ?? new List<object>();
            var rows = at.Cast<JObj>().Where(r => Truthy(r["errors"]) || Truthy(r["warnings"]) || Truthy(r["stalls"]) || Truthy(r["crashes"])).ToList();
            foreach (var r in rows)
                o.Add("| " + S(r["area"]) + " | " + S(r["errors"]) + " | " + S(r["warnings"]) + " | " + S(r["stalls"]) + " | " + S(r["crashes"]) + " | `" + Or(r["first"], "-") + "` |");
            if (rows.Count == 0) o.Add("| none | 0 | 0 | 0 | 0 | - |");
            var mt = (idx.Has("mod_table") ? idx["mod_table"] as IList : null) ?? new List<object>();
            if (mt.Count > 0) {
                o.AddRange(new[] { "", "## Counts by mod (sorted by errors)", "", "| mod | err | warn | stall | crash | first |", "|---|---|---|---|---|---|" });
                foreach (JObj r in mt.Cast<JObj>().Take(12)) {
                    var refs = (IList)r["refs"];
                    o.Add("| " + S(r["mod"]) + " | " + S(r["errors"]) + " | " + S(r["warnings"]) + " | " + S(r["stalls"]) + " | " + S(r["crashes"]) + " | `" + (refs.Count > 0 ? S(refs[0]) : "-") + "` |");
                }
            }
            o.AddRange(new[] { "", "## Top errors and warnings", "" });
            foreach (JObj g in ((IList)idx["errors"]).Cast<JObj>().Take(12))
                o.Add("- " + S(g["level"]) + " x" + S(g["count"]) + " [" + S(g["area"]) + "/" + S(g["mod"]) + "] " + Cut(S(g["text"]), 110) + " (`" + S(g["first"]) + "`..`" + S(g["last"]) + "`)");
            var sc = (IList)idx["settings_changed"];
            if (sc != null && sc.Count > 0) {
                o.AddRange(new[] { "", "## Settings changed from shipped defaults", "" });
                foreach (JObj s in sc.Cast<JObj>().Take(20)) o.Add("- " + S(s["setting"]) + " = " + S(s["value"]) + " (default " + S(s["default"]) + ")");
            }
            o.AddRange(new[] { "", "## Where to look", "" });
            foreach (JObj w in ((IList)idx["where_to_look"]).Cast<JObj>()) o.Add("- `" + S(w["ref"]) + "` " + Cut(S(w["why"]), 120));
            var noisy = new List<string>();
            foreach (JObj f in ((IList)idx["files"]).Cast<JObj>()) {
                var nl = f["noisy"] as IList;
                if (nl == null) continue;
                foreach (JObj n in nl) noisy.Add("- `" + S(f["path"]) + "`: " + S(n["tag"]) + " is " + PyNum(n["pct"]) + "% of " + S(n["lines"]) + " lines");
            }
            if (noisy.Count > 0) { o.AddRange(new[] { "", "## Log spam", "" }); o.AddRange(noisy.Take(6)); }
            if (o.Count > maxLines) { o = o.Take(maxLines).ToList(); o.Add("...(cut)"); }
            return Redact(string.Join("\n", o.ToArray()) + "\n");
        }

        // ---- JSON writer (ordered, indent 1 like json.dumps(indent=1)) ----
        public static string ToJson(object o) { var sb = new StringBuilder(); Write(sb, o, 0); sb.Append('\n'); return sb.ToString(); }
        static void Write(StringBuilder sb, object o, int ind) {
            if (o == null) { sb.Append("null"); return; }
            if (o is bool) { sb.Append((bool)o ? "true" : "false"); return; }
            if (o is int || o is long || o is uint) { sb.Append(Convert.ToString(o, CultureInfo.InvariantCulture)); return; }
            if (o is double) { sb.Append(PyNum(o)); return; }
            var s = o as string;
            if (s != null) { Str(sb, s); return; }
            var j = o as JObj;
            if (j != null) {
                if (j.Count == 0) { sb.Append("{}"); return; }
                sb.Append("{\n"); int i = 0;
                foreach (var kv in j) {
                    sb.Append(' ', ind + 1); Str(sb, kv.Key); sb.Append(": "); Write(sb, kv.Value, ind + 1);
                    sb.Append(++i < j.Count ? ",\n" : "\n");
                }
                sb.Append(' ', ind).Append('}'); return;
            }
            var l = o as IList;
            if (l != null) {
                if (l.Count == 0) { sb.Append("[]"); return; }
                sb.Append("[\n");
                for (int i = 0; i < l.Count; i++) { sb.Append(' ', ind + 1); Write(sb, l[i], ind + 1); sb.Append(i + 1 < l.Count ? ",\n" : "\n"); }
                sb.Append(' ', ind).Append(']'); return;
            }
            Str(sb, Convert.ToString(o, CultureInfo.InvariantCulture));
        }
        static void Str(StringBuilder sb, string s) {
            sb.Append('"');
            foreach (char ch in s) {
                switch (ch) {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (ch < 0x20 || ch > 0x7e) sb.Append("\\u").Append(((int)ch).ToString("x4")); else sb.Append(ch);
                        break;
                }
            }
            sb.Append('"');
        }
    }
}
