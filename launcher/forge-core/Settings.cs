using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // Which file Nioh3SkillMod reads its options from. v2.2+ runtime.lua (read statically, never run):
    //   YAML = dir .. "SkillMod_" .. fileVer(packVersion()) .. ".yaml"
    //   packVersion = manifest entry id 1 description "Nioh 3 Skill Mod <ver>"; fileVer strips a dev patch (dv1.9.10 -> dv1.9).
    // Same rule as linux shrine_lib.skill_mod_settings_yaml. Without a readable manifest: the newest SkillMod_v*.yaml
    // by version number, else SkillMod.yaml (never a versioned name the mod would not read).
    public static class SkillModFiles {
        static readonly System.Text.RegularExpressions.Regex ManifestVer = new System.Text.RegularExpressions.Regex(
            @"\{\s*id\s*=\s*1\s*,\s*description\s*=\s*""Nioh 3 Skill Mod (\S+?)""");
        static readonly System.Text.RegularExpressions.Regex FileVerRx = new System.Text.RegularExpressions.Regex(@"^(dv\d+\.\d+)\.\d+$");
        static readonly System.Text.RegularExpressions.Regex VersionedName = new System.Text.RegularExpressions.Regex(
            @"^SkillMod_v(\d+(?:\.\d+)*)\.yaml$", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
        static readonly System.Text.RegularExpressions.Regex SafeVer = new System.Text.RegularExpressions.Regex(@"^d?v\d+(?:\.\d+)*$");

        public static string PackVersion(string skillDir) {
            try {
                string man = Path.Combine(skillDir, "scripts", "manifest.lua");
                var fi = new FileInfo(man);
                if (!fi.Exists || fi.Length > 4 * 1024 * 1024 || AtomicIo.IsLink(man)) return null;
                var m = ManifestVer.Match(File.ReadAllText(man));
                if (!m.Success) return null;
                string fv = FileVerRx.Replace(m.Groups[1].Value, "$1");
                return SafeVer.IsMatch(fv) ? fv : null;
            } catch { return null; }
        }

        static int[] VerParts(string v) {
            return v.Split('.').Select(s => { int n; return int.TryParse(s, out n) ? n : 0; }).ToArray();
        }

        static int CompareVer(int[] a, int[] b) {
            for (int i = 0; i < Math.Max(a.Length, b.Length); i++) {
                int x = i < a.Length ? a[i] : 0, y = i < b.Length ? b[i] : 0;
                if (x != y) return x.CompareTo(y);
            }
            return 0;
        }

        public static string ActiveSettingsYaml(string skillDir) {
            string pv = PackVersion(skillDir);
            if (pv != null) return Path.Combine(skillDir, "SkillMod_" + pv + ".yaml");
            string best = null; int[] bestVer = null;
            try {
                if (Directory.Exists(skillDir)) {
                    foreach (string f in ForgePath.Files(skillDir, "SkillMod_*.yaml")) {
                        var m = VersionedName.Match(Path.GetFileName(f));
                        if (!m.Success) continue;
                        int[] v = VerParts(m.Groups[1].Value);
                        if (best == null || CompareVer(v, bestVer) > 0) { best = f; bestVer = v; }
                    }
                }
            } catch { }
            return best ?? Path.Combine(skillDir, "SkillMod.yaml");
        }

        // An inactive Skill Mod settings file (SkillMod.yaml / SkillMod_*.yaml that the mod won't read now).
        public static bool IsStaleSettingsFile(string path, string activePath) {
            string fn = Path.GetFileName(path);
            bool settingsName = fn.Equals("SkillMod.yaml", StringComparison.OrdinalIgnoreCase)
                || (fn.StartsWith("SkillMod_", StringComparison.OrdinalIgnoreCase) && fn.EndsWith(".yaml", StringComparison.OrdinalIgnoreCase));
            return settingsName && !Path.GetFullPath(path).Equals(Path.GetFullPath(activePath), StringComparison.OrdinalIgnoreCase);
        }
    }

    public enum SettingKind { Toggle, Choice, Number, Text, Manual }
    public enum ApplyMode { Live, NextLaunch }

    public sealed class SettingChoice {
        public string Raw;
        public string Label;
        public override string ToString() { return Label; }
    }

    public sealed class SettingItem {
        public string Id;
        public string Source;
        public string IniPath;
        public string IniDisplay;
        public string Section;
        public string Key;
        public string Label;
        public string Help;
        public string DefaultValue;
        public string Value;
        public SettingKind Kind;
        public double Lo;
        public double Hi;
        public double Step;
        public bool KindGuessed;           // from its value alone: nobody says that it is a number, so any text may be right
        public string ShippedValue, ShippedType;  // what the mod's own .ini.default says (SettingKinds.cs); null: nothing
        public bool LoGuessed, HiGuessed;  // nobody states this end of the range: a value may be beyond it
        public List<SettingChoice> Choices = new List<SettingChoice>();
        public ApplyMode Apply;
        public string ApplyNote;
        public bool Experimental;
        public bool NeedsEngineSignal;
        public string ToggleTrueRaw = "1";
        public string ToggleFalseRaw = "0";
        public bool IsSkillModYaml;
        public string YamlPathKey;
        public string YamlFallbackPath;

        // A guessed end of the range moves out to a value beyond it, by whole steps. A stated one stays.
        internal void Reach(double value) {
            if (double.IsNaN(value) || Math.Abs(value) > 1e12) return;
            double step = Step > 0 ? Step : 1;
            if (LoGuessed && value < Lo) Lo = Math.Round(Math.Floor(value / step) * step, 6);
            if (HiGuessed && value > Hi) Hi = Math.Round(Math.Ceiling(value / step) * step, 6);
        }

        public bool IsToggleOn() {
            string cur = (Value ?? "").Trim();
            if (!string.IsNullOrEmpty(ToggleTrueRaw) && cur.Equals(ToggleTrueRaw, StringComparison.OrdinalIgnoreCase))
                return true;
            return cur == "1"
                || cur.Equals("true", StringComparison.OrdinalIgnoreCase)
                || cur.Equals("on", StringComparison.OrdinalIgnoreCase)
                || cur.Equals("yes", StringComparison.OrdinalIgnoreCase);
        }

        public bool IsModified {
            get {
                return !string.Equals((Value ?? "").Trim(), (DefaultValue ?? "").Trim(), StringComparison.OrdinalIgnoreCase);
            }
        }

        public bool Matches(string query) {
            if (string.IsNullOrWhiteSpace(query)) return true;
            string hay = string.Join("|", new[] {
                Label ?? "", Section ?? "", Key ?? "", Help ?? "", Source ?? "", IniDisplay ?? "",
                (Help ?? "").Contains("Hotkeys page") ? "keybinds" : ""
            });
            foreach (string word in query.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries))
                if (hay.IndexOf(word, StringComparison.OrdinalIgnoreCase) < 0) return false;
            return true;
        }

        public string DisplayValue() {
            string cur = Value ?? "";
            if (Kind == SettingKind.Toggle)
                return IsToggleOn() ? "On" : "Off";
            if (Kind == SettingKind.Choice) {
                var hit = Choices.FirstOrDefault(c => string.Equals(c.Raw, cur, StringComparison.OrdinalIgnoreCase));
                if (hit != null) return hit.Label;
            }
            return string.IsNullOrEmpty(cur) ? "(empty)" : cur;
        }
    }

    public sealed class SettingCategory {
        public string Id;
        public string Name;
        public string Group;
        public string IniPath;
        public string IniDisplay;
        public bool NeedsEngineSignal;
        public List<SettingItem> Items = new List<SettingItem>();
        public List<Tuple<string, string>> ChartFiles = new List<Tuple<string, string>>();
    }

    public sealed class ResetPlan {
        public SettingCategory Page;
        public IList<SettingItem> Items;
        public string Name, Title, Text, NothingText;
    }

    public sealed class SettingsStore {
        public readonly string Root;
        public readonly List<SettingCategory> Categories = new List<SettingCategory>();

        // Legacy EngineFix menu IDs that apply live in-game (matching menu/actions.h + menu/shrine_reload.h).
        static readonly HashSet<string> LiveLegacyIds = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "kVrr", "kFrameWarp", "kHitStop", "kW3", "kW3Mode", "kR1", "kL1", "kF1", "kWk", "kLat",
            "kFps", "kFrameTime", "kSpeed", "kPos", "kScale", "kOffX", "kOffY",
            "kAutoCont", "kHint", "kFreeze",
            "kGpu", "kGR2a", "kGR2b", "kGR1",
            "kEpPre", "kEp0", "kEp1", "kEp2", "kEp3", "kEp4", "kEp5", "kEp6", "kEp7", "kEp8", "kEp10", "kEp11",
            "kRd", "kPam", "kSharp", "kVrs",
            "kXW6", "kXB", "kXPP", "kXFPC", "kXAABB", "kXM1", "kXX1", "kXE1", "kXIK", "kXTS", "kXWS",
            "kXED", "kXGF", "kXWL", "kXWG", "kXTG", "kXDS", "kXCP", "kXSPF", "kXMQ", "kXPT1", "kXDL",
            "kXDQ", "kXP1E7", "kXBPO", "kXW1B", "kXRPA", "kXAS", "kXPJH", "kXTR",
            "kXVSMA", "kXLPVR", "kXSKYR", "kXFOGT", "kXCLDR", "kXRTP", "kXPCM"
        };

        // n3manifest.h Keys() table for manifest key rows.
        static readonly SettingChoice[] ManifestKeyChoices = new[] {
            Choice("0", "Off"),
            Choice("112", "F1"), Choice("113", "F2"), Choice("114", "F3"), Choice("115", "F4"),
            Choice("116", "F5"), Choice("117", "F6"), Choice("118", "F7"), Choice("119", "F8"),
            Choice("120", "F9"), Choice("121", "F10"), Choice("122", "F11"), Choice("123", "F12"),
            Choice("48", "0"), Choice("49", "1"), Choice("50", "2"), Choice("51", "3"), Choice("52", "4"),
            Choice("53", "5"), Choice("54", "6"), Choice("55", "7"), Choice("56", "8"), Choice("57", "9"),
            Choice("45", "Insert"), Choice("46", "Delete"), Choice("36", "Home"),
            Choice("35", "End"), Choice("33", "Page Up"), Choice("34", "Page Down")
        };

        static SettingChoice Choice(string raw, string label) {
            return new SettingChoice { Raw = raw, Label = label };
        }

        public SettingsStore(string gameRoot) {
            Root = Path.GetFullPath(gameRoot);
            Reload();
        }

        static bool IsLayout2(string root) {
            return File.Exists(EngineLayout.At(root, Library.EngineAsi))
                || File.Exists(EngineLayout.At(root, Library.EngineAsi + Library.Parked))
                || Directory.Exists(EngineLayout.At(root, "Performance", "EngineFix"));
        }

        public string ResolveModuleIni(string baseName) { return OwnIni(Root, baseName + ".ini"); }

        // Where the ini of one of our modules is, by its file name (a manifest says IniIn=root): in that module's folder, or beside
        // the engine in an old layout. Library uses it for the switches on the mod cards.
        public static string OwnIni(string root, string iniName) {
            string stem = Path.GetFileNameWithoutExtension(iniName), rootPath = EngineLayout.At(root, iniName);
            string subRel = ModCatalog.DirOfStem(stem);
            if (subRel != null) {
                string modDir = EngineLayout.At(root, subRel);
                string modPath = Path.Combine(modDir, iniName);
                if (File.Exists(modPath)) return modPath;
                if (File.Exists(rootPath)) return rootPath;
                if (File.Exists(Path.Combine(modDir, stem + ".dll")) || IsLayout2(root)) return modPath;
            }
            return rootPath;
        }

        // The mod menu listens for the reload signal beside its own ini; the other modules re-read theirs, or read it at start only.
        const string ReloadOwner = "Menu";

        // The pages of the mod menu and its overlay have a heading of their own, after Engine Fix's. Their ids stay as they were.
        public const string MenuHeading = "Mod Menu";
        static readonly string[] MenuGroups = { "Overlay", "Menu" };

        // "Nioh3EngineFix\nPatches\nRC" -> the ini of the module that owns the key now (catalog.json: "owner" of a row, "ownerIniOnly").
        readonly Dictionary<string, string> movedKeys = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        static string MovedKey(string baseName, string section, string key) { return baseName + "\n" + section + "\n" + key; }

        // The ini one setting lives in. `baseName` is the file it was in when the caller learned of it: an older profile still names
        // Nioh3EngineFix for a key that is in its own module's ini now.
        public string IniOf(string baseName, string section, string key) {
            string moved;
            return movedKeys.TryGetValue(MovedKey(baseName, section, key), out moved) ? moved : ResolveModuleIni(baseName);
        }

        string ResolveManifestIni(string group, string folder, string iniName, bool iniRoot) {
            return iniRoot ? OwnIni(Root, iniName) : EngineLayout.At(Root, group, folder, iniName);
        }

        string RelPath(string fullPath) {
            string rel = EngineLayout.Rel(Root, fullPath);
            return rel != null ? rel.Replace('\\', '/') : Path.GetFileName(fullPath);
        }

        string LoadCatalogJson() {
            string[] diskCandidates = new[] {
                EngineLayout.At(Root, "Common", "catalog.json"),
                EngineLayout.At(Root, "catalog.json"),
                Path.Combine(ForgePlatform.ExeDir() ?? "", "catalog.json")
            };
            foreach (string candidate in diskCandidates) {
                try {
                    if (!string.IsNullOrEmpty(candidate) && File.Exists(candidate)
                        && (File.GetAttributes(candidate) & FileAttributes.ReparsePoint) == 0)
                        return File.ReadAllText(candidate, Encoding.UTF8);
                } catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
            using (var stream = typeof(SettingsStore).Assembly.GetManifestResourceStream("Shrine.catalog.json")) {
                if (stream == null) return null;
                using (var reader = new StreamReader(stream, Encoding.UTF8))
                    return reader.ReadToEnd();
            }
        }

        public void Reload() {
            Categories.Clear();
            movedKeys.Clear();
            featurePages.Clear();
            var iniCache = new Dictionary<string, Dictionary<string, Dictionary<string, string>>>(StringComparer.OrdinalIgnoreCase);
            Func<string, string, string, string, string> readVal = (iniPath, sec, key, defVal) => {
                Dictionary<string, Dictionary<string, string>> parsed;
                if (!iniCache.TryGetValue(iniPath, out parsed)) {
                    parsed = IniFile.Read(iniPath);
                    iniCache[iniPath] = parsed;
                }
                Dictionary<string, string> secMap;
                string found;
                if (parsed.TryGetValue(sec, out secMap) && secMap.TryGetValue(key, out found))
                    return found;
                return defVal;
            };

            string json = LoadCatalogJson();
            string efIni = ResolveModuleIni("Nioh3EngineFix");
            string efDisplay = RelPath(efIni);

            if (!string.IsNullOrEmpty(json)) {
                var ser = new JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 };
                var rootObj = ser.DeserializeObject(json) as Dictionary<string, object>;
                if (rootObj != null) {
                    LoadCatalogMod(rootObj, "Nioh3EngineFix", "Engine Fix", efIni, efDisplay, true, readVal);
                    // Add Color Filter ([Look]) category right after Engine Fix categories. 2.0.28 (audit #7): [Look] lives in Color
                    // Filters' own Nioh3ColorFilters.ini.
                    string cfIni = ResolveModuleIni("Nioh3ColorFilters");
                    AddLookCategory(cfIni, RelPath(cfIni), readVal);
                    // Add Camera ([CamKiProbe]) category
                    string camIni = ResolveModuleIni("Nioh3CamKiProbe");
                    AddCamCategory(camIni, RelPath(camIni), readVal);
                    // Add Boss Rematch categories
                    string brIni = ResolveModuleIni("Nioh3BossRematch");
                    LoadCatalogMod(rootObj, "Nioh3BossRematch", "Boss Rematch", brIni, RelPath(brIni), false, readVal);
                }
            }
            LoadManifestCategories(readVal);

            var coveredInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var c in Categories) {
                if (!string.IsNullOrEmpty(c.IniPath)) {
                    try { coveredInis.Add(Path.GetFullPath(c.IniPath)); } catch { }
                }
            }
            LoadThirdPartyCategories(coveredInis);
        }

        static string CleanCatalogHelp(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            string s = raw.Trim();
            foreach (string phrase in new[] {
                "Save and restart the game to apply.",
                "Save and restart the game to apply",
                "Applies now; saved when the menu closes.",
                "Applies now; saved when the menu closes",
                "Restart the game to apply.",
                "Restart the game to apply"
            }) {
                int idx = s.IndexOf(phrase, StringComparison.OrdinalIgnoreCase);
                if (idx >= 0) {
                    s = (s.Substring(0, idx) + s.Substring(idx + phrase.Length)).Trim();
                }
            }
            return s.Trim(' ', '-', '—', ';');
        }

        // A live row's help must not tell the player to restart (RenderDistance: "Save and restart if you edit it here.").
        static string StripRestartHint(string s) {
            if (string.IsNullOrEmpty(s)) return s ?? "";
            foreach (string phrase in new[] { "Save and restart if you edit it here.", "Save and restart if you edit it here" }) {
                int idx = s.IndexOf(phrase, StringComparison.OrdinalIgnoreCase);
                if (idx >= 0) s = (s.Substring(0, idx) + s.Substring(idx + phrase.Length)).Trim();
            }
            return s.Trim();
        }

        static string Str(Dictionary<string, object> d, string key) {
            object v;
            return d != null && d.TryGetValue(key, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : "";
        }

        static double Num(Dictionary<string, object> d, string key) {
            object v;
            if (d == null || !d.TryGetValue(key, out v) || v == null) return 0;
            try { return Convert.ToDouble(v, CultureInfo.InvariantCulture); } catch { return 0; }
        }

        static bool BoolVal(Dictionary<string, object> d, string key) {
            object v;
            if (d == null || !d.TryGetValue(key, out v) || v == null) return false;
            try { return Convert.ToBoolean(v, CultureInfo.InvariantCulture); } catch { return false; }
        }

        static List<SettingChoice> BuildChoices(string section, string key, string rawChoices) {
            var list = new List<SettingChoice>();
            if (string.IsNullOrEmpty(rawChoices)) return list;
            foreach (string part in rawChoices.Split('|')) {
                list.Add(new SettingChoice {
                    Raw = part,
                    Label = FriendlyChoiceLabel(section, key, part)
                });
            }
            return list;
        }

        static string FriendlyChoiceLabel(string section, string key, string val) {
            if (section.Equals("ExtraPerf", StringComparison.OrdinalIgnoreCase) && key.Equals("Preset", StringComparison.OrdinalIgnoreCase)) {
                switch (val) {
                    case "0": return "0 — Game (Off)";
                    case "1": return "1 — Effect visuals";
                    case "2": return "2 — Optimized";
                    case "3": return "3 — Risky";
                    case "4": return "4 — Extreme";
                    case "5": return "5 — Extreme HQ";
                    case "6": return "6 — Handheld Performance";
                    case "7": return "7 — Handheld Balanced";
                    case "8": return "8 — Handheld 60";
                }
            }
            if (section.Equals("ExtraPerf", StringComparison.OrdinalIgnoreCase) && key.Equals("XSHARP", StringComparison.OrdinalIgnoreCase)) {
                switch (val) {
                    case "0": return "0 — Game";
                    case "1": return "1 — 0.00";
                    case "2": return "2 — 0.25";
                    case "3": return "3 — 0.50";
                    case "4": return "4 — 0.75";
                    case "5": return "5 — 1.00";
                }
            }
            if (section.Equals("Menu", StringComparison.OrdinalIgnoreCase) && key.Equals("PauseHint", StringComparison.OrdinalIgnoreCase)) {
                switch (val) {
                    case "0": return "0 — Off";
                    case "1": return "1 — In game menus";
                    case "2": return "2 — Always";
                }
            }
            if (section.Equals("Latency", StringComparison.OrdinalIgnoreCase) && key.Equals("MaxFrameLatency", StringComparison.OrdinalIgnoreCase)) {
                if (val == "-1") return "-1 — Auto";
                if (val == "0") return "0 — Off (game)";
            }
            if (section.Equals("Patches", StringComparison.OrdinalIgnoreCase) &&
                (key.Equals("PoolConsolidate", StringComparison.OrdinalIgnoreCase) ||
                 key.Equals("PrioFix", StringComparison.OrdinalIgnoreCase) ||
                 key.Equals("RD", StringComparison.OrdinalIgnoreCase))) {
                switch (val) {
                    case "-1": return "-1 — Auto (<= 4 cores)";
                    case "0": return "0 — Off (stock)";
                    case "1": return "1 — Force on";
                }
            }
            if (section.Equals("Patches", StringComparison.OrdinalIgnoreCase) && val == "-1")
                return "-1 — Auto (by OS)";
            return val;
        }

        void LoadCatalogMod(Dictionary<string, object> rootObj, string modKey, string groupName,
            string iniPath, string iniDisplay, bool isEngineFix,
            Func<string, string, string, string, string> readVal) {
            object rawMod;
            if (!rootObj.TryGetValue(modKey, out rawMod)) return;
            var mod = rawMod as Dictionary<string, object>;
            if (mod == null) return;

            var groupNames = new List<string>();
            var groupLabels = new List<string>();
            var rawGroups = mod.ContainsKey("groups") ? mod["groups"] as object[] : null;
            var rawLabels = mod.ContainsKey("groupLabels") ? mod["groupLabels"] as object[] : null;
            if (rawGroups != null) foreach (object g in rawGroups) groupNames.Add(Convert.ToString(g, CultureInfo.InvariantCulture));
            if (rawLabels != null) foreach (object l in rawLabels) groupLabels.Add(Convert.ToString(l, CultureInfo.InvariantCulture));
            while (groupLabels.Count < groupNames.Count) groupLabels.Add(groupNames[groupLabels.Count]);

            var catMap = new Dictionary<int, SettingCategory>();
            for (int i = 0; i < groupNames.Count; i++) {
                var cat = new SettingCategory {
                    Id = modKey + ":" + groupNames[i],
                    Name = groupLabels[i],
                    Group = groupName,
                    IniPath = iniPath,
                    IniDisplay = iniDisplay,
                    NeedsEngineSignal = isEngineFix
                };
                catMap[i] = cat;
            }

            object rawOwned;
            var ownedOnly = mod.TryGetValue("ownerIniOnly", out rawOwned) ? rawOwned as Dictionary<string, object> : null;
            if (ownedOnly != null) foreach (var kv in ownedOnly) {
                string ownerIni = ResolveModuleIni("Nioh3" + kv.Key);
                foreach (object full in kv.Value as object[] ?? new object[0]) {
                    string[] parts = Convert.ToString(full, CultureInfo.InvariantCulture).Split(new[] { '.' }, 2);
                    if (parts.Length == 2) movedKeys[MovedKey(modKey, parts[0], parts[1])] = ownerIni;
                }
            }

            var rawSettings = mod.ContainsKey("settings") ? mod["settings"] as object[] : null;
            if (rawSettings != null) {
                foreach (object obj in rawSettings) {
                    var row = obj as Dictionary<string, object>;
                    if (row == null) continue;
                    string section = Str(row, "section");
                    string key = Str(row, "key");
                    string label = Str(row, "label");
                    string def = Str(row, "default");
                    string kindStr = Str(row, "kind");
                    string choicesStr = Str(row, "choices");
                    string modeStr = Str(row, "mode");
                    string legacy = Str(row, "legacy");
                    string help = Str(row, "help");
                    // audit M2: Reset writes the shipped ini value ("shipped") where it differs from the code default
                    string shipped = Str(row, "shipped");
                    // audit M27: applied live by the reload signal (shrine_reload.h Pass 5) although the in-game row is NextLaunch
                    bool forgeLive = BoolVal(row, "forgeLive");
                    int grp = (int)Num(row, "group");
                    bool exp = BoolVal(row, "experimental");
                    // audit #1: a row another mod owns now ("owner": "Streaming") lives in that mod's own ini (Nioh3Streaming.ini).
                    string owner = Str(row, "owner");
                    bool owned = !string.IsNullOrEmpty(owner);
                    string rowIni = owned ? ResolveModuleIni("Nioh3" + owner) : iniPath;
                    string rowDisplay = owned ? RelPath(rowIni) : iniDisplay;
                    if (isEngineFix && owner.Equals(ReloadOwner, StringComparison.OrdinalIgnoreCase) && grp < groupNames.Count && !MenuGroups.Contains(groupNames[grp]))
                        grp = groupNames.IndexOf("Menu");  // the menu's rows on a page of Engine Fix
                    if (owned) movedKeys[MovedKey(modKey, section, key)] = rowIni;
                    if (section.Equals("ExtraPerf", StringComparison.OrdinalIgnoreCase) && key.Equals("Preset", StringComparison.OrdinalIgnoreCase))
                        exp = false;

                    SettingKind kind;
                    if (kindStr.Equals("manual", StringComparison.OrdinalIgnoreCase)) kind = SettingKind.Manual;
                    else if (kindStr.Equals("number", StringComparison.OrdinalIgnoreCase)) kind = SettingKind.Number;
                    else if (choicesStr == "0|1") kind = SettingKind.Toggle;
                    else kind = SettingKind.Choice;

                    // B8: Boss Rematch's plain flags (forgeLive there) are applied by Boss Rematch itself when it re-reads its ini
                    // (menu open / while open); no engine signal.
                    bool isLive = (isEngineFix && (
                        !modeStr.Equals("NextLaunch", StringComparison.OrdinalIgnoreCase)
                        || (!string.IsNullOrEmpty(legacy) && LiveLegacyIds.Contains(legacy))
                        || forgeLive
                    )) || (!isEngineFix && forgeLive);

                    string cleanLabel = string.IsNullOrEmpty(label) ? key : label;
                    if (!owned && cleanLabel.Equals("Enable at next launch", StringComparison.OrdinalIgnoreCase))
                        cleanLabel = "Enable Engine Fix";
                    string cleanHelp = CleanCatalogHelp(help);
                    if (isLive) cleanHelp = StripRestartHint(cleanHelp);

                    var item = new SettingItem {
                        Id = modKey + ":" + section + "." + key,
                        Source = modKey,
                        IniPath = rowIni,
                        IniDisplay = rowDisplay,
                        Section = section,
                        Key = key,
                        Label = cleanLabel,
                        Help = cleanHelp,
                        DefaultValue = string.IsNullOrEmpty(shipped) ? def : shipped,
                        Value = readVal(rowIni, section, key, def),
                        Kind = kind,
                        Lo = Num(row, "lo"),
                        Hi = Num(row, "hi"),
                        Step = Num(row, "step") > 0 ? Num(row, "step") : 1,
                        Choices = kind == SettingKind.Choice ? BuildChoices(section, key, choicesStr) : new List<SettingChoice>(),
                        Apply = isLive ? ApplyMode.Live : ApplyMode.NextLaunch,
                        ApplyNote = isLive ? (isEngineFix ? "Applies live" : BossRematchLiveNote) : "Applies on next launch",
                        Experimental = exp,
                        NeedsEngineSignal = isEngineFix && isLive && (!owned || owner.Equals(ReloadOwner, StringComparison.OrdinalIgnoreCase))
                    };

                    SettingCategory cat;
                    if (!catMap.TryGetValue(grp, out cat)) {
                        cat = new SettingCategory {
                            Id = modKey + ":" + section,
                            Name = section,
                            Group = groupName,
                            IniPath = iniPath,
                            IniDisplay = iniDisplay,
                            NeedsEngineSignal = isEngineFix
                        };
                        catMap[grp] = cat;
                    }
                    cat.Items.Add(item);
                }
            }

            if (isEngineFix) foreach (var cat in catMap.Values.Where(c => MenuGroups.Contains(c.Id.Substring(modKey.Length + 1)))) {
                cat.Group = MenuHeading;
                string first = cat.Id.Substring(modKey.Length + 1);  // the rows that came from another page go after its own
                var rows = cat.Items.OrderBy(i => i.Section.Equals(first, StringComparison.OrdinalIgnoreCase) ? 0 : 1).ToList();
                cat.Items.Clear();
                cat.Items.AddRange(rows);
                var own = cat.Items.FirstOrDefault(i => Path.GetFileNameWithoutExtension(i.IniPath).Equals(ModCatalog.MenuStem, StringComparison.OrdinalIgnoreCase));
                if (own != null) { cat.IniPath = own.IniPath; cat.IniDisplay = own.IniDisplay; }
            }
            foreach (int i in catMap.Keys.OrderBy(x => catMap[x].Group == MenuHeading).ThenBy(x => x)) {
                if (catMap[i].Items.Count > 0) Categories.Add(catMap[i]);
            }
        }

        void AddLookCategory(string cfIni, string cfDisplay, Func<string, string, string, string, string> readVal) {
            var cat = new SettingCategory {
                Id = "Look:ColorFilter",
                Name = "Color filter (Look)",
                Group = "Camera & Look",
                IniPath = cfIni,
                IniDisplay = cfDisplay,
                NeedsEngineSignal = false
            };
            cat.Items.Add(new SettingItem {
                Id = "Look:Look.Filter", Source = "Look", IniPath = cfIni, IniDisplay = cfDisplay,
                Section = "Look", Key = "Filter", Label = "Color filter preset",
                Help = "LUT color grade applied to the game's composite pass. Live when [Look] Live=1 or a filter was active at launch.",
                DefaultValue = "0", Value = readVal(cfIni, "Look", "Filter", "0"),
                Kind = SettingKind.Choice,
                Choices = new List<SettingChoice> {
                    Choice("0", "0 — Off"), Choice("1", "1 — Vivid"), Choice("2", "2 — Cinematic"),
                    Choice("3", "3 — Warm"), Choice("4", "4 — Cold"), Choice("5", "5 — Custom")
                },
                Apply = ApplyMode.Live, ApplyNote = "Applies live (~2 s)", NeedsEngineSignal = false
            });
            cat.Items.Add(NumItem("Look", cfIni, cfDisplay, "Look", "Saturation", "Filter saturation (%)",
                "Saturation adjustment on top of the selected preset (-50..50).", "0", -50, 50, 5, true, false, readVal));
            cat.Items.Add(NumItem("Look", cfIni, cfDisplay, "Look", "Contrast", "Filter contrast (%)",
                "Contrast adjustment (-30..30).", "0", -30, 30, 3, true, false, readVal));
            cat.Items.Add(NumItem("Look", cfIni, cfDisplay, "Look", "Brightness", "Filter brightness",
                "Brightness offset in hundredths (-10..10).", "0", -10, 10, 1, true, false, readVal));
            cat.Items.Add(NumItem("Look", cfIni, cfDisplay, "Look", "Warmth", "Filter warmth",
                "Warmth shift in tenths (-10..10).", "0", -10, 10, 1, true, false, readVal));
            cat.Items.Add(NumItem("Look", cfIni, cfDisplay, "Look", "Sharpen", "Sharpening (%)",
                "CAS-style sharpening strength (0..100).", "0", 0, 100, 10, true, false, readVal));
            cat.Items.Add(new SettingItem {
                Id = "Look:Look.Live", Source = "Look", IniPath = cfIni, IniDisplay = cfDisplay,
                Section = "Look", Key = "Live", Label = "Arm live color filter at boot",
                Help = "Watches the color pass from startup so filter changes apply immediately even if Filter starts at 0.",
                DefaultValue = "0", Value = readVal(cfIni, "Look", "Live", "0"),
                Kind = SettingKind.Toggle, Apply = ApplyMode.NextLaunch, ApplyNote = "Applies on next launch", NeedsEngineSignal = false
            });
            // The filter rows are live only when the color pass is watched: [Look] Live=1, or a filter was on at launch
            // (cf_look.cpp). Forge cannot see the second case, so without Live=1 it says so instead of "Applies live".
            // The reload signal is still sent (it applies in the second case and costs nothing otherwise).
            if (!LookArmed(readVal(cfIni, "Look", "Live", "0"))) {
                foreach (var it in cat.Items) {
                    if (it.Key.Equals("Live", StringComparison.OrdinalIgnoreCase)) continue;
                    it.Apply = ApplyMode.NextLaunch;
                    it.ApplyNote = LookNotArmedNote;
                }
            }
            Categories.Add(cat);
        }

        // B8: Boss Rematch applies its live flags when it re-reads its ini: at every menu open, and once a second while the menu is open
        public const string BossRematchLiveNote = "Applies live (when the Boss Rematch menu opens)";
        public const string LookNotArmedNote = "Applies live only if a filter was on at launch; turn on \"Arm live color filter at boot\" to make it always live. Otherwise next launch";

        public static bool LookArmed(string raw) {
            int v;
            return int.TryParse((raw ?? "").Split(';', '#')[0].Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out v) && v != 0;
        }

        void AddCamCategory(string camIni, string camDisplay, Func<string, string, string, string, string> readVal) {
            var cat = new SettingCategory {
                Id = "CamKi:Camera",
                Name = "Camera Customization",
                Group = "Camera & Look",
                IniPath = camIni,
                IniDisplay = camDisplay,
                NeedsEngineSignal = false
            };
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamDist", "Camera distance",
                "Camera follow distance (0 = native game default, 50..4000).", "0", 0, 4000, 60, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamFovDeg", "Camera FOV (degrees)",
                "Field of view override (0 = native default, 20..90).", "0", 0, 90, 5, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamOffsetRight", "Camera left / right",
                "Horizontal camera offset (-400..400).", "0", -400, 400, 20, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamOffsetUp", "Camera down / up",
                "Vertical camera offset (-400..400).", "0", -400, 400, 20, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamYawDeg", "Rotate camera (degrees)",
                "Yaw rotation offset (-180..180).", "0", -180, 180, 5, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamPitchDeg", "Tilt camera (degrees)",
                "Pitch tilt offset (-80..80).", "0", -80, 80, 5, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "CamFloorMargin", "Camera floor gap",
                "Minimum distance kept from floors and walls (0..100, default 15).", "15", 0, 100, 5, true, false, readVal));
            cat.Items.Add(NumItem("CamKi", camIni, camDisplay, "CamKiProbe", "LockOnStrength", "Lock-on camera (%)",
                "0 = camera does not follow lock-on, 100 = game default snap.", "100", 0, 100, 10, true, false, readVal));
            Categories.Add(cat);
        }

        static SettingItem NumItem(string source, string iniPath, string iniDisplay, string section, string key,
            string label, string help, string def, double lo, double hi, double step, bool live, bool engineSignal,
            Func<string, string, string, string, string> readVal) {
            return new SettingItem {
                Id = source + ":" + section + "." + key,
                Source = source, IniPath = iniPath, IniDisplay = iniDisplay,
                Section = section, Key = key, Label = label, Help = help,
                DefaultValue = def, Value = readVal(iniPath, section, key, def),
                Kind = SettingKind.Number, Lo = lo, Hi = hi, Step = step,
                Apply = live ? ApplyMode.Live : ApplyMode.NextLaunch,
                ApplyNote = live ? (engineSignal ? "Applies live" : "Applies live (~2 s)") : "Applies on next launch",
                NeedsEngineSignal = engineSignal
            };
        }

        // IniPollMs= in a manifest: the mod re-reads its rows' ini keys about that often while the game runs. Without it a row says
        // "Applies on next launch". "~0.5 s", or null.
        static string PollText(int ms) {
            return ms > 0 ? "~" + (ms / 1000.0).ToString("0.##", CultureInfo.InvariantCulture) + " s" : null;
        }

        void LoadManifestCategories(Func<string, string, string, string, string> readVal) {
            foreach (string group in new[] { "Mods", "Performance" }) {
                string dir = EngineLayout.At(Root, group);
                if (!Directory.Exists(dir) || (File.GetAttributes(dir) & FileAttributes.ReparsePoint) != 0) continue;
                foreach (string subDir in Directory.EnumerateDirectories(dir).OrderBy(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)) {
                    string folder = Path.GetFileName(subDir);
                    if (string.IsNullOrEmpty(folder) || folder[0] == '.'
                        || (File.GetAttributes(subDir) & FileAttributes.ReparsePoint) != 0) continue;
                    string mfPath = Path.Combine(subDir, Library.ManifestFile);
                    if (!File.Exists(mfPath) || (File.GetAttributes(mfPath) & FileAttributes.ReparsePoint) != 0) continue;
                    SettingCategory cat = ParseManifestCategory(group, folder, mfPath, readVal);
                    if (cat != null && cat.Items.Count > 0) Categories.Add(cat);
                }
            }
        }

        SettingCategory ParseManifestCategory(string group, string folder, string mfPath, Func<string, string, string, string, string> readVal) {
            try {
                if (new FileInfo(mfPath).Length > 65536) return null;
                Encoding enc;
                string text = IniFile.DecodeBytes(File.ReadAllBytes(mfPath), out enc);
                string modName = folder, displayName = null, tabName = null, iniName = null;
                int n, pollMs = -1;
                bool iniRoot = false;
                var rows = new List<Dictionary<string, string>>();
                Dictionary<string, string> curRow = null;
                int block = 0; // 1 = Mod, 2 = Row, 3 = Feature
                var features = new List<Dictionary<string, string>>();
                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    string line = rawLine.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[') {
                        int close = line.IndexOf(']');
                        if (close <= 0) continue;
                        string sec = line.Substring(1, close - 1).Trim();
                        if (sec.Equals("Mod", StringComparison.OrdinalIgnoreCase)) { block = 1; curRow = null; }
                        else if (sec.Equals("Row", StringComparison.OrdinalIgnoreCase)) {
                            block = 2;
                            curRow = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                            rows.Add(curRow);
                        } else if (sec.Equals("Feature", StringComparison.OrdinalIgnoreCase)) {
                            block = 3;
                            curRow = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                            features.Add(curRow);
                        } else { block = 0; curRow = null; }
                        continue;
                    }
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string k = line.Substring(0, eq).Trim();
                    string v = line.Substring(eq + 1).Trim();
                    if (block == 1) {
                        if (k.Equals("Name", StringComparison.OrdinalIgnoreCase)) modName = v;
                        else if (k.Equals("DisplayName", StringComparison.OrdinalIgnoreCase)) displayName = v;
                        else if (k.Equals("Tab", StringComparison.OrdinalIgnoreCase)) tabName = v;
                        else if (k.Equals("Ini", StringComparison.OrdinalIgnoreCase)) iniName = v;
                        else if (k.Equals("IniIn", StringComparison.OrdinalIgnoreCase)) iniRoot = v.Equals("root", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("IniPollMs", StringComparison.OrdinalIgnoreCase) && int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n)) pollMs = n;
                    } else if (curRow != null) {
                        curRow[k] = v;
                    }
                }
                if (rows.Count == 0 && features.Count == 0) return null;
                var known = ModCatalog.ShippedFind(modName);  // an older manifest of ours does not say it yet
                string livePoll = PollText(pollMs >= 0 ? pollMs : known != null ? known.IniPollMs : 0);
                if (string.IsNullOrEmpty(iniName)) iniName = modName + ".ini";
                if (iniName.IndexOfAny(new[] { '\\', '/', ':', '*', '?', '"', '<', '>', '|' }) >= 0 || iniName.Contains("..")) return null;
                string iniPath = ResolveManifestIni(group, folder, iniName, iniRoot);
                string iniDisplay = RelPath(iniPath);
                string title = !string.IsNullOrEmpty(displayName) ? displayName : (!string.IsNullOrEmpty(tabName) ? tabName : modName);

                var cat = new SettingCategory {
                    Id = "Manifest:" + modName,
                    Name = title,
                    Group = "Installed Mods",
                    IniPath = iniPath,
                    IniDisplay = iniDisplay,
                    NeedsEngineSignal = false
                };
                foreach (var r in rows) {
                    string type, label, section, key, defStr, help, loStr, hiStr, stepStr, itemsStr;
                    r.TryGetValue("Type", out type);
                    r.TryGetValue("Label", out label);
                    r.TryGetValue("Section", out section);
                    r.TryGetValue("Key", out key);
                    r.TryGetValue("Default", out defStr);
                    r.TryGetValue("Help", out help);
                    r.TryGetValue("Min", out loStr);
                    r.TryGetValue("Max", out hiStr);
                    r.TryGetValue("Step", out stepStr);
                    r.TryGetValue("Items", out itemsStr);
                    if (string.IsNullOrEmpty(type) || string.IsNullOrEmpty(label) || string.IsNullOrEmpty(section) || string.IsNullOrEmpty(key))
                        continue;
                    if (defStr == null) defStr = "0";
                    var item = new SettingItem {
                        Id = "Manifest:" + modName + ":" + section + "." + key,
                        Source = modName,
                        IniPath = iniPath,
                        IniDisplay = iniDisplay,
                        Section = section,
                        Key = key,
                        Label = label,
                        Help = help ?? "",
                        DefaultValue = defStr,
                        Value = readVal(iniPath, section, key, defStr),
                        Apply = livePoll != null ? ApplyMode.Live : ApplyMode.NextLaunch,
                        ApplyNote = livePoll != null ? "Applies live (" + livePoll + ")" : "Applies on next launch",
                        NeedsEngineSignal = false
                    };
                    if (type.Equals("toggle", StringComparison.OrdinalIgnoreCase)) {
                        item.Kind = SettingKind.Toggle;
                    } else if (type.Equals("slider", StringComparison.OrdinalIgnoreCase)) {
                        item.Kind = SettingKind.Number;
                        double lo, hi, step;
                        item.LoGuessed = !double.TryParse(loStr, NumberStyles.Float, CultureInfo.InvariantCulture, out lo);
                        item.HiGuessed = !double.TryParse(hiStr, NumberStyles.Float, CultureInfo.InvariantCulture, out hi);
                        if (item.HiGuessed) hi = 100;
                        if (!double.TryParse(stepStr, NumberStyles.Float, CultureInfo.InvariantCulture, out step) || step <= 0) step = 1;
                        item.Lo = lo; item.Hi = hi; item.Step = step;
                    } else if (type.Equals("list", StringComparison.OrdinalIgnoreCase) && !string.IsNullOrEmpty(itemsStr)) {
                        item.Kind = SettingKind.Choice;
                        string[] parts = itemsStr.Split(',');
                        for (int i = 0; i < parts.Length; i++)
                            item.Choices.Add(Choice(i.ToString(CultureInfo.InvariantCulture), parts[i].Trim()));
                    } else if (type.Equals("key", StringComparison.OrdinalIgnoreCase)) {
                        item.Kind = SettingKind.Choice;
                        item.Choices.AddRange(ManifestKeyChoices);
                    } else {
                        continue;
                    }
                    cat.Items.Add(item);
                }
                TakeOwnRows(cat, features);
                if (rows.Count == 0) featurePages[Path.GetFullPath(iniPath)] = cat;
                return cat;
            } catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        // A setting that a mod's manifest names as its own ([Feature] Section, Key) and that the catalog has on another mod's page, from
        // before it was a mod of its own: it moves to the page of the mod, with what the catalog says about it.
        void TakeOwnRows(SettingCategory cat, List<Dictionary<string, string>> features) {
            foreach (var f in features) {
                string section, key, about;
                if (f.ContainsKey("Ini") || !f.TryGetValue("Section", out section) || !f.TryGetValue("Key", out key)) continue;
                foreach (var page in Categories.ToList()) {
                    if (string.IsNullOrEmpty(page.IniPath) || ForgePath.Same(page.IniPath, cat.IniPath)) continue;
                    var item = page.Items.FirstOrDefault(i => i.Section == section && i.Key == key && !string.IsNullOrEmpty(i.IniPath) && ForgePath.Same(i.IniPath, cat.IniPath));
                    if (item == null) continue;
                    if (string.IsNullOrEmpty(item.Help) && f.TryGetValue("Description", out about)) item.Help = about;
                    page.Items.Remove(item);
                    if (page.Items.Count == 0) Categories.Remove(page);
                    if (!cat.Items.Any(i => i.Section == section && i.Key == key)) cat.Items.Add(item);
                }
            }
        }

        // The pages of mods that describe no rows: what else is in the ini is shown there too. By the full path of the ini.
        readonly Dictionary<string, SettingCategory> featurePages = new Dictionary<string, SettingCategory>(StringComparer.OrdinalIgnoreCase);

        static readonly HashSet<string> SkippedThirdPartyInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "dinput8.ini", "winmm.ini", "version.ini", "dxgi.ini", "Nioh3Engine.ini",
            "desktop.ini", "steam_emu.ini", "steam_appid.ini", "ReShadePreset.ini",
            "DefaultPreset.ini", "global.ini", "manifest.ini"
        };

        // section + "\n" + key of every row an earlier category (a manifest) already shows for this ini
        HashSet<string> KeysShownFor(string fullIni) {
            var shown = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var c in Categories)
                foreach (var it in c.Items) {
                    if (string.IsNullOrEmpty(it.IniPath)) continue;
                    try {
                        if (Path.GetFullPath(it.IniPath).Equals(fullIni, StringComparison.OrdinalIgnoreCase))
                            shown.Add((it.Section ?? "") + "\n" + it.Key);
                    } catch { }
                }
            return shown;
        }

        // Training reads its ini once at startup, except these [Practice] keys (mod/practice/practice_stats_game.h kPstKey,
        // re-read by PstIniPoll about every second; TimeOfDayMin / Weather moved to Nioh3Weather.ini). The polled helper keys
        // (DPS, Style, Extra Weapons, AP, PlayerLog, Tokoyami) are shown by their manifests with their own live labels.
        // 2.0.28 (tools batch B): the Frame Meter's keys (FrameMeter*, PlayerFrameMeter, NegKiMeter*, KiWindow*) live in its own
        // Mods\FrameMeter\Nioh3FrameMeter.ini [FrameMeter] (ApplyFrameMeterNote); the Style / DPS meters' in Nioh3StyleMeter.ini /
        // Nioh3DpsMeter.ini (their manifests' Ini=).
        public static readonly HashSet<string> TrainingPracticePolled = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "PlayerInfiniteKi", "DamageDealtPct", "DamageTakenPct", "BossKiDrainPerSec", "BossSpeedPct", "PlayerInfiniteNinjutsu",
            "PlayerSpeedPct", "KiDamageDealtPct", "OneHitKiBreak", "HoldKiBreak", "KiLog",
            "HoldKiBreakV2", "KiFloorDepth", "PlayerInfiniteSoulCore", "SoulCoreDamagePct",
            "SoulCoreTransformDamagePct", "DarkRealm", "BossNumbers"
        };
        // The Frame Meter re-reads its own ini when it changes (framemeter.c FmLoadOwn, about every second).
        public const string FrameMeterOwnIni = "Nioh3FrameMeter";
        public static void ApplyFrameMeterNote(SettingItem it) {
            if (it == null) return;
            if (string.Equals(it.Section, "FrameMeter", StringComparison.OrdinalIgnoreCase)) { it.Apply = ApplyMode.Live; it.ApplyNote = "Applies live (~1 s)"; }
        }

        public static void ApplyTrainingNote(SettingItem it) {
            if (it == null) return;
            if (string.Equals(it.Section, "Practice", StringComparison.OrdinalIgnoreCase) && TrainingPracticePolled.Contains(it.Key ?? "")) {
                it.Apply = ApplyMode.Live;
                it.ApplyNote = "Applies live (~1 s)";
            } else {
                it.Apply = ApplyMode.NextLaunch;
                it.ApplyNote = "Applies on next launch";
            }
        }

        void LoadThirdPartyCategories(HashSet<string> coveredInis) {
            var discovered = new List<SettingCategory>();

            // 1. Nioh3Training.ini (dedicated Training mod with per-section categories). Audit M5: the Training-hosted
            // manifests (Style, DPS, Extra Weapons, AP, PlayerLog, Tokoyami) also point at this ini, so it is always
            // "covered"; show Training's own sections anyway and leave out only the keys a manifest row already shows.
            string trainIni = ResolveModuleIni("Nioh3Training");
            try {
                string trainFull = Path.GetFullPath(trainIni);
                if (File.Exists(trainFull) && !AtomicIo.IsLink(trainFull)) {
                    var trainCat = ParseGenericIniCategory(trainFull, "Training", "Training", "Nioh3Training", false);
                    if (trainCat != null && trainCat.Items.Count > 0) {
                        var shown = KeysShownFor(trainFull);
                        var bySec = new Dictionary<string, SettingCategory>(StringComparer.OrdinalIgnoreCase);
                        var secOrder = new List<string>();
                        foreach (var it in trainCat.Items) {
                            if (shown.Contains((it.Section ?? "") + "\n" + it.Key)) continue;
                            ApplyTrainingNote(it);
                            string sec = string.IsNullOrEmpty(it.Section) ? "General" : it.Section;
                            SettingCategory sc;
                            if (!bySec.TryGetValue(sec, out sc)) {
                                sc = new SettingCategory {
                                    Id = "Training:" + sec,
                                    Name = HumanizeIdentifier(sec),
                                    Group = "Training",
                                    IniPath = trainFull,
                                    IniDisplay = trainCat.IniDisplay,
                                    NeedsEngineSignal = false
                                };
                                bySec[sec] = sc;
                                secOrder.Add(sec);
                            }
                            sc.Items.Add(it);
                        }
                        foreach (string s in secOrder) Categories.Add(bySec[s]);
                        coveredInis.Add(trainFull);
                    }
                }
            } catch { }

            // 2. Community YAML configs (including SkillMod.yaml + secondary hex-catalog YAMLs like SkillConfig_v*.yaml) & PNG reference charts
            var coveredYamls = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            SettingCategory skillCat = null;
            try {
                skillCat = ParseSkillModYamlCategory();
                if (skillCat != null && skillCat.Items.Count > 0) {
                    discovered.Add(skillCat);
                    coveredYamls.Add(Path.GetFullPath(skillCat.IniPath));
                }
            } catch { }
            try {
                LoadCommunityYamlAndCharts(coveredYamls, discovered, skillCat);
            } catch { }

            // 3. Scan root *.ini, plugins\*.ini, and Mods\<folder>\*.ini
            var candidateFiles = new List<string>();
            foreach (string top in EngineLayout.Roots(Root)) CollectIniCandidates(top, candidateFiles);
            CollectIniCandidates(EngineLayout.At(Root, "plugins"), candidateFiles);
            string modsDir = EngineLayout.At(Root, "Mods");
            try {
                if (Directory.Exists(modsDir) && !AtomicIo.IsLink(modsDir)) {
                    foreach (string sub in Directory.EnumerateDirectories(modsDir)) {
                        string fn = Path.GetFileName(sub);
                        if (string.IsNullOrEmpty(fn) || fn[0] == '.' || AtomicIo.IsLink(sub)) continue;
                        CollectIniCandidates(sub, candidateFiles);
                    }
                }
            } catch { }

            foreach (string filePath in candidateFiles) {
                try {
                    string full = Path.GetFullPath(filePath);
                    SettingCategory own;
                    if (coveredInis.Contains(full) && !(featurePages.TryGetValue(full, out own) && Categories.Contains(own))) continue;
                    featurePages.TryGetValue(full, out own);
                    string fileName = Path.GetFileName(full);
                    if (SkippedThirdPartyInis.Contains(fileName)) continue;
                    if (AtomicIo.IsLink(full)) continue;
                    var fi = new FileInfo(full);
                    if (!fi.Exists || fi.Length == 0 || fi.Length > 262144) continue;

                    string stem = Path.GetFileNameWithoutExtension(full);
                    string displayName = FriendlyThirdPartyModName(stem);
                    bool isGfx = stem.Equals("ReShade", StringComparison.OrdinalIgnoreCase)
                        || stem.Equals("OptiScaler", StringComparison.OrdinalIgnoreCase);
                    var cat = ParseGenericIniCategory(full, isGfx ? "Graphics & Overlays" : "Installed Mods", displayName, stem, true);
                    if (cat != null && stem.Equals(FrameMeterOwnIni, StringComparison.OrdinalIgnoreCase)) {
                        cat.Name = "Frame Meter";
                        foreach (var it in cat.Items) ApplyFrameMeterNote(it);
                    }
                    if (cat != null) {
                        var shown = KeysShownFor(full);  // each setting once
                        cat.Items.RemoveAll(i => shown.Contains((i.Section ?? "") + "\n" + i.Key));
                    }
                    if (cat != null && cat.Items.Count > 0) {
                        if (own != null && Categories.Contains(own)) own.Items.AddRange(cat.Items);
                        else discovered.Add(cat);
                        coveredInis.Add(full);
                    }
                } catch { }
            }

            foreach (var cat in discovered)
                Categories.Add(cat);
        }

        static bool IsHex4Token(string s) {
            if (string.IsNullOrEmpty(s) || s.Length != 4) return false;
            for (int i = 0; i < 4; i++) {
                char c = s[i];
                bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (!ok) return false;
            }
            return true;
        }

        static bool TryParseYamlCatalogLine(string comment, out string idOut, out string nameOut) {
            idOut = null; nameOut = null;
            string c = (comment ?? "").Trim();
            if (c.Length < 7 || !IsHex4Token(c.Substring(0, 4)) || c[4] != ' ' || c[5] != ' ') return false;
            int a = 4;
            while (a < c.Length && c[a] == ' ') a++;
            if (a >= c.Length) return false;
            int end = c.IndexOf("  ", a, StringComparison.Ordinal);
            if (end < 0) end = c.Length;
            string nm = c.Substring(a, end - a).Trim();
            if (nm.Length == 0) return false;
            if (nm == "?") nm = "Move " + c.Substring(0, 4);
            idOut = c.Substring(0, 4);
            nameOut = nm;
            return true;
        }

        static List<Tuple<string, string>> ParseInlineHexPairs(string comment) {
            var res = new List<Tuple<string, string>>();
            if (string.IsNullOrEmpty(comment)) return res;
            string low = comment.ToLowerInvariant();
            foreach (string tag in new[] { "default:", "also:" }) {
                int p = 0;
                while ((p = low.IndexOf(tag, p, StringComparison.Ordinal)) >= 0) {
                    int a = p + tag.Length;
                    while (a < comment.Length && comment[a] == ' ') a++;
                    if (a + 4 <= comment.Length && IsHex4Token(comment.Substring(a, 4))
                        && (a + 4 == comment.Length || comment[a + 4] == ' ')) {
                        string id = comment.Substring(a, 4);
                        int na = a + 4;
                        while (na < comment.Length && comment[na] == ' ') na++;
                        int ne = comment.Length;
                        foreach (string stop in new[] { "   ", "  also:", "  default:", " [L2_RENAME" }) {
                            int sp = comment.IndexOf(stop, na, StringComparison.Ordinal);
                            if (sp >= 0 && sp < ne) ne = sp;
                        }
                        string nm = comment.Substring(na, ne - na).Trim();
                        int par = nm.IndexOf(" (", StringComparison.Ordinal);
                        if (par >= 3) nm = nm.Substring(0, par).Trim();
                        if (nm.Length > 0) res.Add(Tuple.Create(id, nm));
                    }
                    p = a;
                }
            }
            return res;
        }

        static string CleanYamlSlotLabel(string comment) {
            if (string.IsNullOrWhiteSpace(comment)) return "";
            int cut = comment.Length;
            foreach (string stop in new[] { "   ", " default:", " also:", " [L2_RENAME" }) {
                int sp = comment.IndexOf(stop, StringComparison.Ordinal);
                if (sp >= 0 && sp < cut) cut = sp;
            }
            return comment.Substring(0, cut).Trim();
        }

        static string HumanizeChartFileName(string fileName) {
            string s = Path.GetFileNameWithoutExtension(fileName ?? "") ?? "";
            s = System.Text.RegularExpressions.Regex.Replace(s, @"^[vV]\d+(?:\.\d+)*[_\-\s]+", "");
            s = s.Replace('_', ' ').Replace('-', ' ').Trim();
            return string.IsNullOrEmpty(s) ? "Chart" : s;
        }

        static string HumanizeYamlTabName(string fileName) {
            string s = Path.GetFileNameWithoutExtension(fileName ?? "") ?? "";
            s = System.Text.RegularExpressions.Regex.Replace(s, @"[_\-][vV]\d+(?:\.\d+)*$", "");
            return HumanizeIdentifier(s);
        }

        void LoadCommunityYamlAndCharts(HashSet<string> coveredYamls, List<SettingCategory> discovered, SettingCategory existingSkillCat) {
            var folders = new List<Tuple<string, string>>(); // (modDisplayName, folderPath)
            var seenDirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Action<string, string> addDir = (name, dir) => {
                try {
                    if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
                    string full = Path.GetFullPath(dir);
                    if (seenDirs.Add(full)) folders.Add(Tuple.Create(name, full));
                } catch { }
            };

            addDir("Nioh 3 Skill Mod", EngineLayout.At(Root, "Nioh3SkillMod"));
            try {
                foreach (string f in ForgePath.Files(Root, "*.asi")) {
                    string stem = Path.GetFileNameWithoutExtension(f);
                    if (string.IsNullOrEmpty(stem) || stem.StartsWith("Nioh3Engine", StringComparison.OrdinalIgnoreCase)
                        || stem.Equals("Nioh3Training", StringComparison.OrdinalIgnoreCase)
                        || stem.Equals("Nioh3BossRematch", StringComparison.OrdinalIgnoreCase)
                        || stem.Equals("Nioh3CamKiProbe", StringComparison.OrdinalIgnoreCase)) continue;
                    string disp = stem.Equals("Nioh3SkillMod", StringComparison.OrdinalIgnoreCase)
                        ? "Nioh 3 Skill Mod" : FriendlyThirdPartyModName(stem);
                    addDir(disp, EngineLayout.At(Root, stem));
                }
            } catch { }
            try {
                string plugDir = EngineLayout.At(Root, "plugins");
                if (Directory.Exists(plugDir) && !AtomicIo.IsLink(plugDir)) {
                    foreach (string f in ForgePath.Files(plugDir, "*.dll")) {
                        string stem = Path.GetFileNameWithoutExtension(f);
                        if (!string.IsNullOrEmpty(stem)) addDir(FriendlyThirdPartyModName(stem), Path.Combine(plugDir, stem));
                    }
                }
            } catch { }

            foreach (var pair in folders) {
                string modName = pair.Item1;
                string dir = pair.Item2;
                var modCats = new List<SettingCategory>();
                bool hasSkillPrimary = existingSkillCat != null
                    && Path.GetDirectoryName(Path.GetFullPath(existingSkillCat.IniPath))
                           .Equals(dir, StringComparison.OrdinalIgnoreCase);
                if (hasSkillPrimary) modCats.Add(existingSkillCat);

                try {
                    var yamls = ForgePath.Files(dir, "*.yaml")
                        .Concat(ForgePath.Files(dir, "*.yml"))
                        .OrderBy(p => Path.GetFileName(p), StringComparer.OrdinalIgnoreCase)
                        .ToList();
                    foreach (string yp in yamls) {
                        string full = Path.GetFullPath(yp);
                        if (coveredYamls.Contains(full) || AtomicIo.IsLink(full)) continue;
                        string fn = Path.GetFileName(full);
                        if (fn.IndexOf("default", StringComparison.OrdinalIgnoreCase) >= 0) continue;
                        if (modName == "Nioh 3 Skill Mod" && SkillModFiles.IsStaleSettingsFile(full, SkillModFiles.ActiveSettingsYaml(dir))) continue;
                        var cat = ParseGenericYamlCategory(full, modName, HumanizeYamlTabName(fn), modCats.Count > 0);
                        if (cat != null && cat.Items.Count > 0) {
                            coveredYamls.Add(full);
                            discovered.Add(cat);
                            modCats.Add(cat);
                        }
                    }
                } catch { }

                try {
                    var pngs = ForgePath.Files(dir, "*.png")
                        .Where(p => !AtomicIo.IsLink(p))
                        .OrderBy(p => Path.GetFileName(p).IndexOf("samurai", StringComparison.OrdinalIgnoreCase) >= 0 ? 0 : 1)
                        .ThenBy(p => Path.GetFileName(p), StringComparer.OrdinalIgnoreCase)
                        .ToList();
                    if (pngs.Count > 0) {
                        var chartCat = new SettingCategory {
                            Id = "Charts:" + RelPath(dir),
                            Name = "Charts",
                            Group = modName,
                            IniPath = pngs[0],
                            IniDisplay = RelPath(dir) + " (" + pngs.Count + " PNG chart" + (pngs.Count == 1 ? "" : "s") + ")",
                            NeedsEngineSignal = false
                        };
                        foreach (string png in pngs)
                            chartCat.ChartFiles.Add(Tuple.Create(HumanizeChartFileName(Path.GetFileName(png)), Path.GetFullPath(png)));
                        discovered.Add(chartCat);
                        modCats.Add(chartCat);
                    }
                } catch { }

                if (modCats.Count >= 2) {
                    foreach (var c in modCats) {
                        c.Group = modName;
                        if (c == existingSkillCat) c.Name = "Options";
                    }
                }
            }
        }

        SettingCategory ParseGenericYamlCategory(string fullPath, string modName, string tabName, bool isSecondary) {
            var fi = new FileInfo(fullPath);
            if (!fi.Exists || fi.Length == 0 || fi.Length > 524288) return null;
            Encoding enc;
            string text = IniFile.DecodeBytes(File.ReadAllBytes(fullPath), out enc);
            string rel = RelPath(fullPath);
            var cat = new SettingCategory {
                Id = "Yaml:" + rel,
                Name = tabName,
                Group = "Installed Mods",
                IniPath = fullPath,
                IniDisplay = rel,
                NeedsEngineSignal = false
            };
            var firstValues = IniDefaultsCache.Load(Root);

            var stack = new List<Tuple<int, string>>();
            var groupCatalog = new List<Tuple<string, string>>();
            var seenSections = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

            foreach (string raw in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                int indent = 0;
                while (indent < raw.Length && raw[indent] == ' ') indent++;
                string trimmed = raw.Substring(indent).TrimEnd();
                if (trimmed.Length == 0) continue;
                if (trimmed[0] == '#') {
                    if (stack.Count > 0) {
                        string cid, cname;
                        if (TryParseYamlCatalogLine(trimmed.Substring(1), out cid, out cname))
                            groupCatalog.Add(Tuple.Create(cid, cname));
                    }
                    continue;
                }
                if (trimmed[0] == '-' || trimmed[0] == '\t' || trimmed[0] == '{' || trimmed[0] == '[') continue;

                int colon = trimmed.IndexOf(':');
                if (colon <= 0) continue;
                string key = trimmed.Substring(0, colon).Trim();
                if (key.Length == 0) continue;

                int prevDepth = stack.Count;
                while (stack.Count > 0 && stack[stack.Count - 1].Item1 >= indent)
                    stack.RemoveAt(stack.Count - 1);
                if (stack.Count < prevDepth && stack.Count == 0) groupCatalog.Clear();

                string rest = trimmed.Substring(colon + 1);
                bool inSingle = false, inDouble = false;
                int commentIdx = -1;
                for (int i = 0; i < rest.Length; i++) {
                    char c = rest[i];
                    if (c == '\'' && !inDouble) inSingle = !inSingle;
                    else if (c == '"' && !inSingle) inDouble = !inDouble;
                    else if (c == '#' && !inSingle && !inDouble && (i == 0 || rest[i - 1] == ' ' || rest[i - 1] == '\t')) {
                        commentIdx = i; break;
                    }
                }
                string val = (commentIdx >= 0 ? rest.Substring(0, commentIdx) : rest).Trim();
                string comment = commentIdx >= 0 ? rest.Substring(commentIdx + 1).Trim() : "";

                if (val.Length == 0) {
                    if (stack.Count == 0) groupCatalog.Clear();
                    stack.Add(Tuple.Create(indent, key));
                    seenSections.Add(key);
                    continue;
                }
                if (val == "|" || val == ">" || val.StartsWith("{") || val.StartsWith("[")) continue;

                string yamlPath = stack.Count > 0
                    ? string.Join(".", stack.Select(s => s.Item2).ToArray()) + "." + key
                    : key;
                string sectionLabel = stack.Count > 0
                    ? string.Join(" › ", stack.Select(s => HumanizeIdentifier(s.Item2)).ToArray())
                    : "General";

                var item = new SettingItem {
                    Id = "Yaml:" + rel + ":" + yamlPath,
                    Source = modName,
                    IniPath = fullPath,
                    IniDisplay = rel,
                    Section = sectionLabel,
                    Key = key,
                    Label = HumanizeIdentifier(key),
                    Help = comment,
                    DefaultValue = IniDefaultsCache.Lookup(firstValues, rel, "", yamlPath, val),
                    Value = val,
                    Apply = ApplyMode.NextLaunch,
                    ApplyNote = "Saved to " + rel,
                    NeedsEngineSignal = false,
                    IsSkillModYaml = true,
                    YamlPathKey = yamlPath,
                    YamlFallbackPath = fullPath
                };

                var inlPairs = ParseInlineHexPairs(comment);
                if ((val == "0" || IsHex4Token(val)) && (groupCatalog.Count > 0 || inlPairs.Count > 0)) {
                    var seenIds = new Dictionary<string, SettingChoice>(StringComparer.OrdinalIgnoreCase);
                    Action<string, string> addOpt = (id, lbl) => {
                        SettingChoice ex;
                        if (seenIds.TryGetValue(id, out ex)) {
                            if (ex.Label == ex.Raw && !string.IsNullOrEmpty(lbl)) ex.Label = lbl;
                            return;
                        }
                        var ch = Choice(id, string.IsNullOrEmpty(lbl) ? id : lbl);
                        seenIds[id] = ch;
                        item.Choices.Add(ch);
                    };
                    addOpt("0", "Off");
                    foreach (var ip in inlPairs) addOpt(ip.Item1, ip.Item2);
                    foreach (var gp in groupCatalog) addOpt(gp.Item1, gp.Item2);
                    if (val != "0") addOpt(val, val);
                    if (inlPairs.Count > 0 && comment.IndexOf("default:", StringComparison.OrdinalIgnoreCase) >= 0)
                        item.DefaultValue = inlPairs[0].Item1;
                    string slotLabel = CleanYamlSlotLabel(comment);
                    if (!string.IsNullOrEmpty(slotLabel)) item.Label = slotLabel;
                    item.Kind = SettingKind.Choice;
                } else if (SettingKinds.Model(item, null, firstValues) != null) {
                    DecideKind(item, null, firstValues);
                } else if (val.Equals("on", StringComparison.OrdinalIgnoreCase) || val.Equals("off", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Toggle; item.ToggleTrueRaw = "on"; item.ToggleFalseRaw = "off";
                } else if (val.Equals("yes", StringComparison.OrdinalIgnoreCase) || val.Equals("no", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Toggle; item.ToggleTrueRaw = "yes"; item.ToggleFalseRaw = "no";
                } else if (val.Equals("true", StringComparison.OrdinalIgnoreCase) || val.Equals("false", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Toggle; item.ToggleTrueRaw = "true"; item.ToggleFalseRaw = "false";
                } else {
                    ConfigureInferredControl(item, key, val);
                }
                cat.Items.Add(item);
            }

            // Enrich unresolved hex choice labels from sibling items in the same section (e.g. 6610 -> Piercing Dragon Fang)
            var secNames = new Dictionary<string, Dictionary<string, string>>(StringComparer.OrdinalIgnoreCase);
            foreach (var it in cat.Items) {
                if (it.Kind != SettingKind.Choice) continue;
                Dictionary<string, string> map;
                if (!secNames.TryGetValue(it.Section, out map)) {
                    map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                    secNames[it.Section] = map;
                }
                foreach (var ch in it.Choices) {
                    if (!string.IsNullOrEmpty(ch.Label) && !ch.Label.Equals(ch.Raw, StringComparison.OrdinalIgnoreCase))
                        map[ch.Raw] = ch.Label;
                }
            }
            foreach (var it in cat.Items) {
                if (it.Kind != SettingKind.Choice) continue;
                Dictionary<string, string> map;
                if (!secNames.TryGetValue(it.Section, out map)) continue;
                foreach (var ch in it.Choices) {
                    string better;
                    if (ch.Label.Equals(ch.Raw, StringComparison.OrdinalIgnoreCase) && map.TryGetValue(ch.Raw, out better))
                        ch.Label = better;
                }
            }

            if (isSecondary && (seenSections.Count < 2 || cat.Items.Count < 4)) return null;
            return cat;
        }

        static void CollectIniCandidates(string dir, List<string> dest) {
            try {
                if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
                foreach (string f in ForgePath.Files(dir, "*.ini"))
                    dest.Add(f);
            } catch { }
        }

        static string FriendlyThirdPartyModName(string stem) {
            if (string.IsNullOrEmpty(stem)) return "Mod";
            if (stem.Equals("cancel", StringComparison.OrdinalIgnoreCase)) return "Cancel Mod";
            if (stem.Equals("nioh3fps", StringComparison.OrdinalIgnoreCase)) return "Nioh3fps";
            if (stem.Equals("OptiScaler", StringComparison.OrdinalIgnoreCase)) return "OptiScaler";
            if (stem.Equals("ReShade", StringComparison.OrdinalIgnoreCase)) return "ReShade";
            return HumanizeIdentifier(stem);
        }

        static string HumanizeIdentifier(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            var sb = new StringBuilder(raw.Length + 8);
            for (int i = 0; i < raw.Length; i++) {
                char c = raw[i];
                if (c == '_' || c == '-') {
                    if (sb.Length > 0 && sb[sb.Length - 1] != ' ') sb.Append(' ');
                    continue;
                }
                if (i > 0 && char.IsUpper(c)) {
                    char prev = raw[i - 1];
                    bool prevLower = char.IsLower(prev) || char.IsDigit(prev);
                    bool nextLower = (i + 1 < raw.Length && char.IsLower(raw[i + 1]));
                    if ((prevLower || (char.IsUpper(prev) && nextLower)) && sb.Length > 0 && sb[sb.Length - 1] != ' ')
                        sb.Append(' ');
                }
                if (sb.Length == 0 || sb[sb.Length - 1] == ' ')
                    sb.Append(char.ToUpperInvariant(c));
                else
                    sb.Append(c);
            }
            string s = sb.ToString().Trim();
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bVk\b", "VK");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bFps\b", "FPS");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bHud\b", "HUD");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bKbm\b", "KBM");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bVfx\b", "VFX");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bSfx\b", "SFX");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bUi\b", "UI");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bDr\b", "DR");
            s = System.Text.RegularExpressions.Regex.Replace(s, @"\bId\b", "ID");
            return s;
        }

        static bool LooksLikeDividerComment(string s) {
            if (string.IsNullOrWhiteSpace(s)) return true;
            string t = s.Trim();
            if (t.StartsWith("---", StringComparison.Ordinal) || t.StartsWith("===", StringComparison.Ordinal)) return true;
            int punct = 0;
            foreach (char c in t) if (c == '-' || c == '=' || c == '*' || c == '_') punct++;
            return t.Length >= 6 && punct * 2 >= t.Length;
        }

        internal static bool LooksLikeKeybindName(string key) {
            if (string.IsNullOrEmpty(key)) return false;
            return key.EndsWith("Key", StringComparison.OrdinalIgnoreCase)
                || key.EndsWith("Hotkey", StringComparison.OrdinalIgnoreCase)
                || key.EndsWith("_vk", StringComparison.OrdinalIgnoreCase)
                || key.EndsWith("Vk", StringComparison.OrdinalIgnoreCase)
                || key.Equals("Key", StringComparison.OrdinalIgnoreCase)
                || key.Equals("Hotkey", StringComparison.OrdinalIgnoreCase);
        }

        static bool LooksLikeNumericKeyName(string key) {
            if (string.IsNullOrEmpty(key)) return false;
            string[] suffixes = {
                "Id", "Count", "Ms", "Sec", "Frames", "FirstN", "Max", "Min", "Pct", "Rate",
                "Distance", "DistanceCm", "Scale", "Multiplier", "OffsetX", "OffsetY",
                "AnchorX", "AnchorY", "Delay", "Window", "Radius", "Cost", "CostInt",
                "DR", "Cap", "Limit", "Size", "Width", "Height", "Fps", "Morphs"
            };
            foreach (string sfx in suffixes) {
                int at = key.Length - sfx.Length;
                // "HitMs" and "hitms", but not "SoulCoreForms": there the ending is a part of another word
                if (key.EndsWith(sfx, StringComparison.OrdinalIgnoreCase) && (at == 0 || !char.IsLower(key[at]) || !char.IsLower(key[at - 1]) || !key.Any(char.IsUpper))) return true;
            }
            return key.IndexOf("OverrideCoreId", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        // The control for a setting that nobody describes. A 0 or 1 of a setting that is a number elsewhere (SettingKinds) keeps the box.
        static void DecideKind(SettingItem item, string inComment, Dictionary<string, string> known) {
            string model = SettingKinds.Model(item, inComment, known);
            ConfigureInferredControl(item, item.Key, model ?? item.Value);
            if (model == null || item.Kind != SettingKind.Number) return;
            double now;
            if (!IsNumber(item.Value, out now)) { item.Kind = SettingKind.Text; return; }
            if (item.Step > 1) item.Step = 1;
            item.Reach(now);
        }

        static void ConfigureInferredControl(SettingItem item, string key, string rawVal) {
            string val = (rawVal ?? "").Trim();
            if (LooksLikeKeybindName(key)) {
                item.Kind = SettingKind.Text;
                if (string.IsNullOrWhiteSpace(item.Help))
                    item.Help = "Hotkey value (also on the Hotkeys page).";
                return;
            }
            if (val.Equals("true", StringComparison.OrdinalIgnoreCase) || val.Equals("false", StringComparison.OrdinalIgnoreCase)) {
                item.Kind = SettingKind.Toggle;
                bool titleCase = val.Length > 0 && char.IsUpper(val[0]);
                item.ToggleTrueRaw = titleCase ? "True" : "true";
                item.ToggleFalseRaw = titleCase ? "False" : "false";
                return;
            }
            if ((val == "0" || val == "1") && !LooksLikeNumericKeyName(key)) {
                item.Kind = SettingKind.Toggle;
                item.ToggleTrueRaw = "1";
                item.ToggleFalseRaw = "0";
                return;
            }
            if (val.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) {
                item.Kind = SettingKind.Text;
                return;
            }
            double num;
            if (val.Length > 0 && double.TryParse(val, NumberStyles.Float, CultureInfo.InvariantCulture, out num)
                && !double.IsNaN(num) && !double.IsInfinity(num)) {
                int dot = val.IndexOf('.');
                int decimals = dot >= 0 ? (val.Length - dot - 1) : 0;
                if (decimals > 2 || Math.Abs(num) > 5000) {
                    item.Kind = SettingKind.Text;
                    return;
                }
                item.Kind = SettingKind.Number;
                item.KindGuessed = item.LoGuessed = item.HiGuessed = true;
                if (dot >= 0) {
                    if (num >= 0 && num <= 1.0) {
                        item.Lo = 0;
                        item.Hi = (key.IndexOf("Pct", StringComparison.OrdinalIgnoreCase) >= 0
                            || key.IndexOf("DR", StringComparison.OrdinalIgnoreCase) >= 0
                            || key.IndexOf("Smooth", StringComparison.OrdinalIgnoreCase) >= 0) ? 1.0 : 2.0;
                        item.Step = decimals >= 2 ? 0.05 : 0.1;
                        if (num > 0 && num < 0.1) item.Step = 0.01;
                    } else if (num >= 0 && num <= 5.0) {
                        item.Lo = 0;
                        item.Hi = Math.Max(4.0, Math.Ceiling(num * 2.0));
                        item.Step = decimals >= 2 ? 0.05 : 0.1;
                    } else if (num < 0) {
                        item.Lo = Math.Min(-100, Math.Floor(num * 2.0));
                        item.Hi = Math.Max(100, Math.Ceiling(Math.Abs(num) * 2.0));
                        item.Step = 0.5;
                    } else {
                        item.Lo = 0;
                        item.Hi = Math.Max(100, Math.Ceiling(num * 2.0));
                        item.Step = num >= 100 ? 10 : (num >= 10 ? 1 : 0.1);
                    }
                } else {
                    if (num < 0) {
                        item.Lo = Math.Min(-1, num * 2);
                        item.Hi = 1000;
                        item.Step = 1;
                    } else if (num <= 10) {
                        item.Lo = 0; item.Hi = 32; item.Step = 1;
                    } else if (num <= 100) {
                        item.Lo = 0; item.Hi = 200; item.Step = 1;
                    } else if (num <= 1000) {
                        item.Lo = 0;
                        item.Hi = Math.Max(1000, Math.Ceiling(num * 2.0 / 50.0) * 50.0);
                        item.Step = 10;
                    } else {
                        item.Lo = 0;
                        item.Hi = Math.Ceiling(num * 2.0 / 100.0) * 100.0;
                        item.Step = 50;
                    }
                }
                return;
            }
            item.Kind = SettingKind.Text;
        }

        static bool TryParseCommentedDefault(string trimmedCommentBody, out string key, out string val, out string inlineHelp) {
            key = null; val = null; inlineHelp = "";
            if (string.IsNullOrWhiteSpace(trimmedCommentBody)) return false;
            int eq = trimmedCommentBody.IndexOf('=');
            if (eq <= 0) return false;
            string k = trimmedCommentBody.Substring(0, eq).Trim();
            if (k.Length < 2 || k.Length > 42 || !char.IsLetter(k[0])) return false;
            for (int i = 1; i < k.Length; i++) {
                char c = k[i];
                if (!char.IsLetterOrDigit(c) && c != '_') return false;
            }
            string rest = trimmedCommentBody.Substring(eq + 1).Trim();
            if (rest.Length == 0) return false;
            int comment = -1;
            for (int i = 0; i < rest.Length; i++) {
                if ((rest[i] == ';' || rest[i] == '#') && (i == 0 || rest[i - 1] == ' ' || rest[i - 1] == '\t')) {
                    comment = i;
                    break;
                }
            }
            string rawVal = (comment >= 0 ? rest.Substring(0, comment) : rest).Trim();
            if (rawVal.Length == 0 || rawVal.IndexOf(' ') >= 0 || rawVal.IndexOf('\t') >= 0) return false;
            // Require scalar default (0/1/true/false/number) so prose comments don't falsely match.
            double unused;
            bool scalar = rawVal == "0" || rawVal == "1"
                || rawVal.Equals("true", StringComparison.OrdinalIgnoreCase)
                || rawVal.Equals("false", StringComparison.OrdinalIgnoreCase)
                || double.TryParse(rawVal, NumberStyles.Float, CultureInfo.InvariantCulture, out unused);
            if (!scalar) return false;
            key = k;
            val = rawVal;
            if (comment >= 0) inlineHelp = rest.Substring(comment + 1).Trim();
            return true;
        }

        SettingCategory ParseGenericIniCategory(string iniPath, string groupName, string displayName, string sourceName, bool includeCommentedDefaults) {
            try {
                Encoding enc;
                string text = IniFile.DecodeBytes(File.ReadAllBytes(iniPath), out enc);
                string iniDisplay = RelPath(iniPath);
                var baselineDefaults = IniDefaultsCache.Load(Root);
                var shipped = ShippedIni.Of(iniPath);
                var cat = new SettingCategory {
                    Id = "ThirdParty:" + iniDisplay,
                    Name = displayName,
                    Group = groupName,
                    IniPath = iniPath,
                    IniDisplay = iniDisplay,
                    NeedsEngineSignal = false
                };

                string currentSec = "";
                var pendingComments = new List<string>();
                var seenKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var commentedDefaults = new List<Tuple<string, string, string, string>>(); // sec, key, val, help

                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    string line = rawLine.Trim();
                    if (line.Length == 0) {
                        pendingComments.Clear();
                        continue;
                    }
                    if (ShippedIni.TypeOf(line) != null) continue;  // for Mod Forge, not for the reader
                    if (line[0] == ';' || line[0] == '#') {
                        string body = line.Substring(1).Trim();
                        if (includeCommentedDefaults && !string.IsNullOrEmpty(currentSec)) {
                            string ck, cv, ch;
                            if (TryParseCommentedDefault(body, out ck, out cv, out ch)) {
                                commentedDefaults.Add(Tuple.Create(currentSec, ck, cv, ch));
                                pendingComments.Clear();
                                continue;
                            }
                        }
                        if (LooksLikeDividerComment(body)) {
                            pendingComments.Clear();
                        } else if (!string.IsNullOrEmpty(body)) {
                            pendingComments.Add(body);
                            if (pendingComments.Count > 3) pendingComments.RemoveAt(0);
                        }
                        continue;
                    }
                    if (line[0] == '[') {
                        int close = line.IndexOf(']');
                        if (close > 0) currentSec = line.Substring(1, close - 1).Trim();
                        pendingComments.Clear();
                        continue;
                    }
                    if (string.IsNullOrEmpty(currentSec)) {
                        pendingComments.Clear();
                        continue;
                    }
                    int eq = line.IndexOf('=');
                    if (eq <= 0) {
                        pendingComments.Clear();
                        continue;
                    }
                    string key = line.Substring(0, eq).Trim();
                    if (key.Length == 0) {
                        pendingComments.Clear();
                        continue;
                    }
                    string rhs = line.Substring(eq + 1).Trim();
                    string inlineHelp = "";
                    int commentPos = -1;
                    for (int i = 0; i < rhs.Length; i++) {
                        if ((rhs[i] == ';' || rhs[i] == '#') && (i == 0 || rhs[i - 1] == ' ' || rhs[i - 1] == '\t')) {
                            commentPos = i;
                            break;
                        }
                    }
                    string val = (commentPos >= 0 ? rhs.Substring(0, commentPos) : rhs).Trim();
                    if (commentPos >= 0) inlineHelp = rhs.Substring(commentPos + 1).Trim();

                    string sig = currentSec + "\n" + key;
                    if (!seenKeys.Add(sig)) {
                        pendingComments.Clear();
                        continue;
                    }

                    string help = string.Join(" ", pendingComments.ToArray()).Trim();
                    if (!string.IsNullOrEmpty(inlineHelp))
                        help = string.IsNullOrEmpty(help) ? inlineHelp : (help + " — " + inlineHelp);
                    if (help.Length > 220) help = help.Substring(0, 217).TrimEnd() + "...";
                    pendingComments.Clear();

                    string ours = shipped == null ? null : shipped.Value(currentSec, key);
                    string origDef = ours ?? IniDefaultsCache.Lookup(baselineDefaults, iniDisplay, currentSec, key, val);
                    var item = new SettingItem {
                        Id = "ThirdParty:" + iniDisplay + ":" + currentSec + "." + key,
                        Source = sourceName,
                        IniPath = iniPath,
                        IniDisplay = iniDisplay,
                        Section = currentSec,
                        Key = key,
                        Label = HumanizeIdentifier(key),
                        Help = help,
                        DefaultValue = origDef,
                        ShippedValue = ours,
                        ShippedType = shipped == null ? null : shipped.Type(currentSec, key),
                        Value = val,
                        Apply = ApplyMode.NextLaunch,
                        ApplyNote = "Saved to " + iniDisplay,
                        NeedsEngineSignal = false
                    };
                    cat.Items.Add(item);
                }
                double number;
                foreach (var item in cat.Items) {  // now that every line is read: a line that is commented out can say more about a key
                    var said = commentedDefaults.FirstOrDefault(c => c.Item1.Equals(item.Section, StringComparison.OrdinalIgnoreCase) && c.Item2.Equals(item.Key, StringComparison.OrdinalIgnoreCase)
                        && IsNumber(c.Item3, out number) && !SettingKinds.IsSwitchWord(c.Item3));
                    DecideKind(item, said == null ? null : said.Item3, baselineDefaults);
                }

                // Append commented-out defaults (e.g. cancel.ini `; block=0`, `; enabled_at_start=0`, `; debug=0`)
                foreach (var cd in commentedDefaults) {
                    string sig = cd.Item1 + "\n" + cd.Item2;
                    if (!seenKeys.Add(sig)) continue;
                    var item = new SettingItem {
                        Id = "ThirdParty:" + iniDisplay + ":" + cd.Item1 + "." + cd.Item2,
                        Source = sourceName,
                        IniPath = iniPath,
                        IniDisplay = iniDisplay,
                        Section = cd.Item1,
                        Key = cd.Item2,
                        Label = HumanizeIdentifier(cd.Item2),
                        Help = string.IsNullOrEmpty(cd.Item4) ? "Optional default setting (uncommented when saved)." : cd.Item4,
                        DefaultValue = cd.Item3,
                        Value = cd.Item3,
                        Apply = ApplyMode.NextLaunch,
                        ApplyNote = "Saved to " + iniDisplay,
                        NeedsEngineSignal = false
                    };
                    DecideKind(item, null, baselineDefaults);
                    cat.Items.Add(item);
                }

                return cat;
            } catch {
                return null;
            }
        }

        SettingCategory ParseSkillModYamlCategory() {
            string dir = EngineLayout.At(Root, "Nioh3SkillMod");
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return null;
            string userYaml = SkillModFiles.ActiveSettingsYaml(dir);
            string defYaml = Path.Combine(dir, "SkillMod.default.yaml");
            string activeYaml = File.Exists(userYaml) ? userYaml : (File.Exists(defYaml) ? defYaml : null);
            if (string.IsNullOrEmpty(activeYaml) || AtomicIo.IsLink(activeYaml)) return null;
            var fi = new FileInfo(activeYaml);
            if (!fi.Exists || fi.Length == 0 || fi.Length > 524288) return null;

            // Load default values map from SkillMod.default.yaml when available so Reset restores true defaults.
            var defaultsMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (File.Exists(defYaml) && !AtomicIo.IsLink(defYaml)) {
                try {
                    Encoding dEnc;
                    ParseSkillModYamlValues(IniFile.DecodeBytes(File.ReadAllBytes(defYaml), out dEnc), defaultsMap);
                } catch { }
            }

            Encoding enc;
            string text = IniFile.DecodeBytes(File.ReadAllBytes(activeYaml), out enc);
            string targetDisplay = RelPath(userYaml);
            var firstValues = IniDefaultsCache.Load(Root);
            var cat = new SettingCategory {
                Id = "SkillMod:SkillMod.yaml",
                Name = "Nioh 3 Skill Mod",
                Group = "Installed Mods",
                IniPath = userYaml,
                IniDisplay = File.Exists(userYaml) ? targetDisplay : (targetDisplay + " (from default)"),
                NeedsEngineSignal = false
            };

            var stack = new List<Tuple<int, string>>();
            foreach (string raw in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                int indent = 0;
                while (indent < raw.Length && raw[indent] == ' ') indent++;
                string trimmed = raw.Substring(indent).TrimEnd();
                if (trimmed.Length == 0 || trimmed[0] == '#') continue;

                int colon = trimmed.IndexOf(':');
                if (colon <= 0) continue;
                string key = trimmed.Substring(0, colon).Trim();
                if (key.Length == 0) continue;

                while (stack.Count > 0 && stack[stack.Count - 1].Item1 >= indent)
                    stack.RemoveAt(stack.Count - 1);

                string rest = trimmed.Substring(colon + 1);
                bool inSingle = false, inDouble = false;
                int commentIdx = -1;
                for (int i = 0; i < rest.Length; i++) {
                    char c = rest[i];
                    if (c == '\'' && !inDouble) inSingle = !inSingle;
                    else if (c == '"' && !inSingle) inDouble = !inDouble;
                    else if (c == '#' && !inSingle && !inDouble && (i == 0 || rest[i - 1] == ' ' || rest[i - 1] == '\t')) {
                        commentIdx = i;
                        break;
                    }
                }
                string val = (commentIdx >= 0 ? rest.Substring(0, commentIdx) : rest).Trim();
                string comment = commentIdx >= 0 ? rest.Substring(commentIdx + 1).Trim() : "";

                if (val.Length == 0) {
                    stack.Add(Tuple.Create(indent, key));
                    continue;
                }

                string top = stack.Count > 0 ? stack[0].Item2 : "";
                if (!top.Equals("general", StringComparison.OrdinalIgnoreCase) && !top.Equals("items", StringComparison.OrdinalIgnoreCase))
                    continue;

                string fullPath = string.Join(".", stack.Select(s => s.Item2).ToArray()) + "." + key;
                string defVal;
                if (!defaultsMap.TryGetValue(fullPath, out defVal)) defVal = val;

                string sectionLabel = stack.Count <= 1
                    ? top
                    : string.Join(" › ", stack.Skip(1).Select(s => HumanizeIdentifier(s.Item2)).ToArray());

                string label = HumanizeIdentifier(key);
                string help = comment;
                if (top.Equals("items", StringComparison.OrdinalIgnoreCase) && !string.IsNullOrEmpty(comment)) {
                    string cleanTitle = System.Text.RegularExpressions.Regex.Replace(comment, @"^CT\s+\d+\s+", "", System.Text.RegularExpressions.RegexOptions.IgnoreCase).Trim();
                    if (!string.IsNullOrEmpty(cleanTitle)) {
                        label = key.Equals("enabled", StringComparison.OrdinalIgnoreCase)
                            ? cleanTitle + " (Group)"
                            : cleanTitle;
                        help = comment;
                    }
                }

                var item = new SettingItem {
                    Id = "SkillMod:" + fullPath,
                    Source = "Nioh3SkillMod",
                    IniPath = userYaml,
                    IniDisplay = targetDisplay,
                    Section = sectionLabel,
                    Key = key,
                    Label = label,
                    Help = help,
                    DefaultValue = defVal,
                    Value = val,
                    Apply = ApplyMode.NextLaunch,
                    ApplyNote = "Saved to " + targetDisplay + " (or press F5 Apply in-game)",
                    NeedsEngineSignal = false,
                    IsSkillModYaml = true,
                    YamlPathKey = fullPath,
                    YamlFallbackPath = defYaml
                };

                if (SettingKinds.Model(item, null, firstValues) != null) {
                    DecideKind(item, null, firstValues);
                } else if (val.Equals("on", StringComparison.OrdinalIgnoreCase) || val.Equals("off", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Toggle;
                    item.ToggleTrueRaw = "on";
                    item.ToggleFalseRaw = "off";
                } else if (val.Equals("yes", StringComparison.OrdinalIgnoreCase) || val.Equals("no", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Toggle;
                    item.ToggleTrueRaw = "yes";
                    item.ToggleFalseRaw = "no";
                } else if (key.Equals("writes", StringComparison.OrdinalIgnoreCase)) {
                    item.Kind = SettingKind.Choice;
                    item.Choices.Add(Choice("live", "live — Apply to game"));
                    item.Choices.Add(Choice("dry", "dry — Log only (dev)"));
                } else {
                    ConfigureInferredControl(item, key, val);
                }
                cat.Items.Add(item);
            }
            return cat;
        }

        static void ParseSkillModYamlValues(string text, Dictionary<string, string> dest) {
            var stack = new List<Tuple<int, string>>();
            foreach (string raw in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                int indent = 0;
                while (indent < raw.Length && raw[indent] == ' ') indent++;
                string trimmed = raw.Substring(indent).TrimEnd();
                if (trimmed.Length == 0 || trimmed[0] == '#') continue;
                int colon = trimmed.IndexOf(':');
                if (colon <= 0) continue;
                string key = trimmed.Substring(0, colon).Trim();
                if (key.Length == 0) continue;
                while (stack.Count > 0 && stack[stack.Count - 1].Item1 >= indent)
                    stack.RemoveAt(stack.Count - 1);
                string rest = trimmed.Substring(colon + 1);
                int commentIdx = -1;
                bool inSingle = false, inDouble = false;
                for (int i = 0; i < rest.Length; i++) {
                    char c = rest[i];
                    if (c == '\'' && !inDouble) inSingle = !inSingle;
                    else if (c == '"' && !inSingle) inDouble = !inDouble;
                    else if (c == '#' && !inSingle && !inDouble && (i == 0 || rest[i - 1] == ' ' || rest[i - 1] == '\t')) {
                        commentIdx = i; break;
                    }
                }
                string val = (commentIdx >= 0 ? rest.Substring(0, commentIdx) : rest).Trim();
                if (val.Length == 0) {
                    stack.Add(Tuple.Create(indent, key));
                    continue;
                }
                string fullPath = stack.Count > 0
                    ? string.Join(".", stack.Select(s => s.Item2).ToArray()) + "." + key
                    : key;
                dest[fullPath] = val;
            }
        }

        internal static bool IsNumber(string text, out double value) {
            return double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out value) && !double.IsNaN(value) && !double.IsInfinity(value);
        }

        public static string FormatNumber(SettingItem item, double val) {
            double clamped = Math.Max(item.Lo, Math.Min(item.Hi, val));
            double step = item.Step > 0 ? item.Step : 1;
            double snapped = Math.Round((clamped - item.Lo) / step) * step + item.Lo;
            snapped = Math.Max(item.Lo, Math.Min(item.Hi, Math.Round(snapped * 1000000.0) / 1000000.0));
            bool integral = Math.Floor(item.Lo) == item.Lo && Math.Floor(item.Hi) == item.Hi && Math.Floor(step) == step;
            if (integral) return ((long)Math.Round(snapped)).ToString(CultureInfo.InvariantCulture);
            return snapped.ToString("0.######", CultureInfo.InvariantCulture);
        }

        // The files of other mods do not say what their defaults are: Reset goes back to the value from before Mod Forge's first change.
        // Also that it is a number, if it is one: its next value can be 0 or 1.
        internal static void RememberDefault(string root, SettingItem item, string newValue) {
            if (item.Id == null) return;
            if (item.Id.StartsWith("ThirdParty:", StringComparison.OrdinalIgnoreCase) || item.Id.StartsWith("Yaml:", StringComparison.OrdinalIgnoreCase) || item.Id.StartsWith("SkillMod:", StringComparison.OrdinalIgnoreCase))
                SettingKinds.Remember(root, item, newValue);
            if (item.Id.StartsWith("ThirdParty:", StringComparison.OrdinalIgnoreCase)) IniDefaultsCache.RecordIfMissing(root, item.IniDisplay, item.Section, item.Key, item.DefaultValue);
            else if (item.Id.StartsWith("Yaml:", StringComparison.OrdinalIgnoreCase)) IniDefaultsCache.RecordIfMissing(root, item.IniDisplay, "", item.YamlPathKey, item.DefaultValue);
        }

        public SaveOutcome SetValue(SettingItem item, string newValue) {
            if (item == null) throw new IOException("No setting selected.");
            if (item.Kind == SettingKind.Manual)
                throw new IOException(item.Label + " is a manual INI setting.");
            string formatted = newValue ?? "";
            if (item.KindGuessed && (item.Kind == SettingKind.Number || item.Kind == SettingKind.Text)) {
                // As it was typed: a guessed range or step is no reason to change it. A word makes it a text, as at the next reading.
                formatted = formatted.Replace("\r", "").Replace("\n", "").Trim();
            } else if (item.Kind == SettingKind.Number) {
                double parsed;
                if (!double.TryParse(formatted, NumberStyles.Float, CultureInfo.InvariantCulture, out parsed))
                    throw new IOException("Invalid numeric value for " + item.Label + ".");
                item.Reach(parsed);
                formatted = FormatNumber(item, parsed);
            } else if (item.Kind == SettingKind.Toggle) {
                string t = formatted.Trim();
                bool turnOn = t == "1"
                    || t.Equals("true", StringComparison.OrdinalIgnoreCase)
                    || t.Equals("on", StringComparison.OrdinalIgnoreCase)
                    || t.Equals("yes", StringComparison.OrdinalIgnoreCase)
                    || (!string.IsNullOrEmpty(item.ToggleTrueRaw) && t.Equals(item.ToggleTrueRaw, StringComparison.OrdinalIgnoreCase));
                formatted = turnOn
                    ? (string.IsNullOrEmpty(item.ToggleTrueRaw) ? "1" : item.ToggleTrueRaw)
                    : (string.IsNullOrEmpty(item.ToggleFalseRaw) ? "0" : item.ToggleFalseRaw);
            } else if (item.Kind == SettingKind.Text) {
                formatted = formatted.Replace("\r", "").Replace("\n", "").Trim();
            }

            return Write(item, formatted);
        }

        // Puts a value into the file as it is.
        SaveOutcome Write(SettingItem item, string formatted) {
            RememberDefault(Root, item, formatted);
            if (item.IsSkillModYaml) {
                SkillModYaml.WriteAtomic(Root, item.IniPath, item.YamlFallbackPath, new[] {
                    Tuple.Create(item.YamlPathKey, formatted)
                });
            } else {
                IniFile.WriteAtomic(Root, item.IniPath, new[] {
                    new IniEdit { Section = item.Section, Key = item.Key, Value = formatted }
                });
            }
            item.Value = formatted;
            double now;
            if (item.KindGuessed && item.Kind != SettingKind.Toggle) item.Kind = IsNumber(formatted, out now) ? SettingKind.Number : SettingKind.Text;
            if (item.Kind == SettingKind.Number && IsNumber(formatted, out now)) item.Reach(now);

            bool running = LiveBridge.IsGameRunning();
            bool signaled = false;
            bool trigger = false;
            if (running && item.NeedsEngineSignal) {
                signaled = LiveBridge.TrySignalEvent();
                trigger = LiveBridge.WriteTriggerFile(Root, item.IniPath, item.Section, item.Key);
            }

            string msg;
            if (running && item.Apply == ApplyMode.Live) {
                msg = item.Label + " = " + item.DisplayValue() + " — saved and applied live.";
            } else if (running) {
                msg = item.Label + " = " + item.DisplayValue() + " — saved. Applies on next launch.";
            } else {
                msg = item.Label + " = " + item.DisplayValue() + " — saved to " + item.IniDisplay + ".";
            }
            return new SaveOutcome {
                GameRunning = running,
                AppliedLive = running && item.Apply == ApplyMode.Live,
                SignaledEvent = signaled,
                WroteTrigger = trigger,
                Message = msg
            };
        }

        public SaveOutcome ResetItem(SettingItem item) {
            if (item == null || item.Kind == SettingKind.Manual)
                throw new IOException("Cannot reset this setting.");
            var res = Write(item, item.DefaultValue ?? "");  // no step, no range and no other word for on or off
            res.Message = item.Label + " reset to default (" + item.DisplayValue() + ").";
            return res;
        }

        public static string SectionOf(SettingItem item) { return string.IsNullOrWhiteSpace(item.Section) ? "General" : item.Section; }

        // What "Reset" is about to change: the settings of one section (null: of the page) that are not at their default. The ones that are
        // not on screen are counted too, and the question says so. `shown`: whether a setting is on screen.
        public static ResetPlan PlanReset(SettingCategory page, string section, Func<SettingItem, bool> shown) {
            var plan = new ResetPlan { Page = page, Name = section == null ? page.Name : section + " (" + page.Name + ")" };
            plan.Items = page.Items.Where(i => i.Kind != SettingKind.Manual && i.IsModified && (section == null || SectionOf(i).Equals(section, StringComparison.OrdinalIgnoreCase))).ToList();
            int all = plan.Items.Count, hidden = plan.Items.Count(i => !shown(i));
            plan.Title = section == null ? "Reset page?" : "Reset section?";
            plan.Text = all + (all == 1 ? " setting" : " settings") + " of " + plan.Name + (all == 1 ? " goes back to its default." : " go back to their defaults.")
                + (hidden == 0 ? "" : "\n\n" + (hidden == all ? (all == 1 ? "It is an advanced setting that is" : "All of them are advanced settings that are")
                    : hidden + (hidden == 1 ? " of them is an advanced setting that is" : " of them are advanced settings that are")) + " not on screen now.");
            plan.NothingText = plan.Name + (all == 0 ? " already has its default values." : "");
            return plan;
        }

        public SaveOutcome Reset(ResetPlan plan) { return ResetItems(plan.Page, plan.Items, plan.Name); }

        public SaveOutcome ResetCategory(SettingCategory category) {
            if (category == null) throw new IOException("No category selected.");
            return ResetItems(category, category.Items, category.Name);
        }

        SaveOutcome ResetItems(SettingCategory category, IList<SettingItem> items, string name) {
            foreach (var item in items) if (item.Kind != SettingKind.Manual && item.IsModified) RememberDefault(Root, item, item.DefaultValue);
            bool isYaml = items.Any(i => i.IsSkillModYaml);
            if (isYaml) {
                var yamlEdits = new List<Tuple<string, string>>();
                string fallback = null;
                foreach (var item in items) {
                    if (item.Kind == SettingKind.Manual || !item.IsSkillModYaml) continue;
                    yamlEdits.Add(Tuple.Create(item.YamlPathKey, item.DefaultValue));
                    if (fallback == null) fallback = item.YamlFallbackPath;
                }
                if (yamlEdits.Count == 0)
                    return new SaveOutcome { Message = name + " has no editable settings." };
                SkillModYaml.WriteAtomic(Root, category.IniPath, fallback, yamlEdits);
                foreach (var item in items) {
                    if (item.Kind != SettingKind.Manual) item.Value = item.DefaultValue;
                }
                return new SaveOutcome {
                    GameRunning = LiveBridge.IsGameRunning(),
                    Message = name + " reset to defaults in " + category.IniDisplay + "."
                };
            }
            var edits = new Dictionary<string, List<IniEdit>>(StringComparer.OrdinalIgnoreCase);  // a page can hold rows of several modules' inis
            var signalInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            bool anyLive = false;
            foreach (var item in items) {
                if (item.Kind == SettingKind.Manual) continue;
                List<IniEdit> its;
                if (!edits.TryGetValue(item.IniPath, out its)) edits[item.IniPath] = its = new List<IniEdit>();
                its.Add(new IniEdit { Section = item.Section, Key = item.Key, Value = item.DefaultValue });
                if (item.Apply == ApplyMode.Live) anyLive = true;
                if (item.NeedsEngineSignal) signalInis.Add(item.IniPath);
            }
            if (edits.Count == 0) {
                return new SaveOutcome { Message = name + " has no editable settings." };
            }
            foreach (var kv in edits) IniFile.WriteAtomic(Root, kv.Key, kv.Value);
            foreach (var item in items) {
                if (item.Kind != SettingKind.Manual) item.Value = item.DefaultValue;
            }
            bool running = LiveBridge.IsGameRunning();
            bool signaled = false, trigger = false;
            if (running && signalInis.Count > 0) {
                signaled = LiveBridge.TrySignalEvent();
                foreach (string ini in signalInis) trigger |= LiveBridge.WriteTriggerFile(Root, ini, name, "*");
            }
            return new SaveOutcome {
                GameRunning = running,
                AppliedLive = running && anyLive,
                SignaledEvent = signaled,
                WroteTrigger = trigger,
                Message = running && anyLive
                    ? name + " reset to defaults (live settings applied; restart-only settings apply on next launch)."
                    : name + " reset to defaults in " + category.IniDisplay + "."
            };
        }
    }
}
