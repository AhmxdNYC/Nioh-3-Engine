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
        internal static readonly string Base = ForgeNames.Part("skillMod").Text("settings"), SettingsFile = Base + ".yaml", DefaultsFile = Base + ".default.yaml", PageId = Base + ":" + SettingsFile;
        static readonly System.Text.RegularExpressions.Regex ManifestVer = new System.Text.RegularExpressions.Regex(
            @"\{\s*id\s*=\s*1\s*,\s*description\s*=\s*""" + System.Text.RegularExpressions.Regex.Escape(ForgeNames.SkillMod.Shown) + @" (\S+?)""");
        static readonly System.Text.RegularExpressions.Regex FileVerRx = new System.Text.RegularExpressions.Regex(@"^(dv\d+\.\d+)\.\d+$");
        static readonly System.Text.RegularExpressions.Regex VersionedName = new System.Text.RegularExpressions.Regex(
            "^" + System.Text.RegularExpressions.Regex.Escape(Base) + @"_v(\d+(?:\.\d+)*)\.yaml$", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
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
            if (pv != null) return Path.Combine(skillDir, Base + "_" + pv + ".yaml");
            string best = null; int[] bestVer = null;
            try {
                if (Directory.Exists(skillDir)) {
                    foreach (string f in ForgePath.Files(skillDir, Base + "_*.yaml")) {
                        var m = VersionedName.Match(Path.GetFileName(f));
                        if (!m.Success) continue;
                        int[] v = VerParts(m.Groups[1].Value);
                        if (best == null || CompareVer(v, bestVer) > 0) { best = f; bestVer = v; }
                    }
                }
            } catch { }
            return best ?? Path.Combine(skillDir, SettingsFile);
        }

        // An inactive Skill Mod settings file (SkillMod.yaml / SkillMod_*.yaml that the mod won't read now).
        public static bool IsStaleSettingsFile(string path, string activePath) {
            string fn = Path.GetFileName(path);
            bool settingsName = fn.Equals(SettingsFile, StringComparison.OrdinalIgnoreCase)
                || (fn.StartsWith(Base + "_", StringComparison.OrdinalIgnoreCase) && fn.EndsWith(".yaml", StringComparison.OrdinalIgnoreCase));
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
        public SettingItem[] ColorParts;   // a colour: its hue, saturation and brightness (Colors.cs)
        public SettingItem ColorOf;        // one of those three: the colour it belongs to

        public bool SetsAll;               // the row for every colour of its mod at once (Sets=all)
        public SettingItem[] ColorSets;    // those colours
        public SettingItem ColorAll;       // a colour: that row, or null

        public int Swatch { get { return ForgeColors.Swatch(this); } }
        public bool Tucked { get { return ColorOf != null && !ForgeColors.IsOwn(ColorOf); } }  // the three are there for "My own colour" only
        public bool Shown(bool advanced) { return (advanced || !Experimental) && !Tucked; }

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
                || Directory.Exists(EngineLayout.At(root, ForgeNames.Main.Dir));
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
        static readonly string ReloadOwner = ForgeNames.Menu.Name;

        // The pages of the mod menu and its overlay have a heading of their own, after Engine Fix's. Their ids stay as they were.
        public static readonly string MenuHeading = ForgeNames.Menu.Shown;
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
            comboRows.Clear();
            manifestTitles.Clear();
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
            string efIni = ResolveModuleIni(ForgeNames.Main.Stem);
            string efDisplay = RelPath(efIni);

            if (!string.IsNullOrEmpty(json)) {
                var ser = new JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 };
                var rootObj = ser.DeserializeObject(json) as Dictionary<string, object>;
                if (rootObj != null) {
                    LoadCatalogMod(rootObj, ForgeNames.Main.Stem, ForgeNames.Main.Shown, efIni, efDisplay, true, readVal);
                    foreach (var page in SettingsCatalog.Mods.SelectMany(m => m.Rows("pages"))) AddPage(page, readVal);
                    foreach (var mod in SettingsCatalog.Mods) {  // other mods whose pages are made from their own settings/groups rows in the catalog
                        if (mod.Stem.Equals(ForgeNames.Main.Stem, StringComparison.OrdinalIgnoreCase) || mod.Stem.Equals(ForgeNames.Menu.Stem, StringComparison.OrdinalIgnoreCase)) continue;
                        if (!mod.Has("settings") || !mod.Has("groups")) continue;
                        var info = ModCatalog.ShippedByStem(mod.Stem);
                        string shown = info != null && !string.IsNullOrEmpty(info.DisplayName) ? info.DisplayName : FriendlyThirdPartyModName(mod.Stem);
                        string ini = ResolveModuleIni(mod.Stem);
                        LoadCatalogMod(rootObj, mod.Stem, shown, ini, RelPath(ini), false, readVal);
                    }
                }
            }
            LoadManifestCategories(readVal);
            AddComboRows();

            var coveredInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var c in Categories) {
                if (!string.IsNullOrEmpty(c.IniPath)) {
                    try { coveredInis.Add(Path.GetFullPath(c.IniPath)); } catch { }
                }
            }
            LoadThirdPartyCategories(coveredInis);
            foreach (var c in Categories) ForgeColors.Link(c.Items);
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

        // "0|1|2", each with the words that "choiceLabels" of the row has for it: {"0": "0 — Off"}
        static List<SettingChoice> BuildChoices(SettingsCatalog.Block said, string rawChoices) {
            var list = new List<SettingChoice>();
            if (string.IsNullOrEmpty(rawChoices)) return list;
            SettingsCatalog.Block labels = said.Part("choiceLabels");
            foreach (string part in rawChoices.Split('|')) list.Add(Choice(part, labels.Has(part) ? labels.Text(part) : part));
            return list;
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
                    // The words for the choices come from the catalog inside Mod Forge: the file in the game folder can be older than they are.
                    SettingsCatalog.Block said = SettingsCatalog.Row(owned ? "Nioh3" + owner : modKey, section, key) ?? new SettingsCatalog.Block(modKey, row);
                    if (said.Has("forgeExperimental")) exp = said.Flag("forgeExperimental");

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
                        cleanLabel = "Enable " + ForgeNames.Main.Shown;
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
                        Choices = kind == SettingKind.Choice ? BuildChoices(said, choicesStr) : new List<SettingChoice>(),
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

        // A page that a mod describes whole in its catalog entry ("pages" in SettingsCatalog.cs).
        void AddPage(SettingsCatalog.Block page, Func<string, string, string, string, string> readVal) {
            string ini = ResolveModuleIni(page.Stem), display = RelPath(ini), source = page.Text("source");
            var cat = new SettingCategory { Id = source + ":" + page.Text("id"), Name = page.Text("name"), Group = page.Text("group"), IniPath = ini, IniDisplay = display, NeedsEngineSignal = false };
            // Forge cannot see whether the mod was live from its start for another reason, so it says so instead of "Applies live".
            string notLive = null;
            if (page.Has("liveWhile")) {
                string[] on = SettingsCatalog.Split(page.Text("liveWhile"));
                if (!IsNumberOn(readVal(ini, on[0], on[1], "0"))) notLive = page.Text("otherwise");
            }
            foreach (var row in page.Rows("rows")) {
                string section = row.Text("section"), key = row.Text("key"), kind = row.Text("kind");
                bool live = row.Flag("live");
                cat.Items.Add(new SettingItem {
                    Id = source + ":" + section + "." + key, Source = source, IniPath = ini, IniDisplay = display,
                    Section = section, Key = key, Label = row.Text("label"), Help = row.Text("help"),
                    DefaultValue = row.Text("default"), Value = readVal(ini, section, key, row.Text("default")),
                    Kind = kind == "toggle" ? SettingKind.Toggle : kind == "choice" ? SettingKind.Choice : SettingKind.Number,
                    Lo = row.Number("lo"), Hi = row.Number("hi"), Step = row.Number("step"), Choices = BuildChoices(row, row.Text("choices")),
                    Apply = live && notLive == null ? ApplyMode.Live : ApplyMode.NextLaunch,
                    ApplyNote = !live ? "Applies on next launch" : notLive ?? "Applies live (" + PollText(page.Number("everyMs")) + ")",
                    NeedsEngineSignal = false
                });
            }
            Categories.Add(cat);
        }

        // B8: One boss applies its live flags when it re-reads its ini: at every menu open, and once a second while the menu is open
        public const string BossRematchLiveNote = "Applies live (when the One boss page opens)";

        static bool IsNumberOn(string raw) {
            int v;
            return int.TryParse((raw ?? "").Split(';', '#')[0].Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out v) && v != 0;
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
                    if (cat == null || cat.Items.Count == 0) continue;
                    // below the last page of its heading, which keeps its spelling; a new heading stands before the pages that have none
                    int last = Categories.FindLastIndex(c => string.Equals(c.Group, cat.Group, StringComparison.OrdinalIgnoreCase));
                    int loose = Categories.FindIndex(c => c.Group == LooseHeading);
                    if (last >= 0) cat.Group = Categories[last].Group;
                    Categories.Insert(last >= 0 ? last + 1 : loose >= 0 ? loose : Categories.Count, cat);
                }
            }
        }

        // The rows with ForCombo= (mod/shared/n3manifest.h): a setting of what two mods do together. They stand on the page of Mod Combos and on no
        // other one, as in the game; the value is in the ini of the mod that has the row. Without Mod Combos there is no page for them.
        sealed class ComboRow { public SettingItem Item; public string Mod, Partner; }
        readonly List<ComboRow> comboRows = new List<ComboRow>();
        readonly Dictionary<string, string> manifestTitles = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        public static readonly string ComboPage = "Manifest:" + ForgeNames.Combos.Name;
        void AddComboRows() {
            var page = Categories.FirstOrDefault(c => c.Id.Equals(ComboPage, StringComparison.OrdinalIgnoreCase));
            if (page == null) return;
            Func<string, string> shown = name => { string title; return manifestTitles.TryGetValue(name, out title) ? title : HumanizeIdentifier(name); };
            foreach (var row in comboRows) {
                row.Item.Label = shown(row.Mod) + " + " + shown(row.Partner) + ": " + row.Item.Label;
                page.Items.Add(row.Item);
            }
        }

        const string LooseHeading = "Installed Mods";

        SettingCategory ParseManifestCategory(string group, string folder, string mfPath, Func<string, string, string, string, string> readVal) {
            try {
                if (new FileInfo(mfPath).Length > 65536) return null;
                Encoding enc;
                string text = IniFile.DecodeBytes(File.ReadAllBytes(mfPath), out enc);
                string modName = folder, displayName = null, tabName = null, iniName = null, heading = null;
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
                        else if (k.Equals("SettingsHeading", StringComparison.OrdinalIgnoreCase)) heading = v.Length > 0 && v.Length <= 40 && !v.Equals(LooseHeading, StringComparison.OrdinalIgnoreCase) ? v : null;
                        else if (k.Equals("IniIn", StringComparison.OrdinalIgnoreCase)) iniRoot = v.Equals("root", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("IniPollMs", StringComparison.OrdinalIgnoreCase) && int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n)) pollMs = n;
                    } else if (curRow != null) {
                        curRow[k] = v;
                    }
                }
                manifestTitles[modName] = !string.IsNullOrEmpty(displayName) ? displayName : !string.IsNullOrEmpty(tabName) ? tabName : modName;
                rows.RemoveAll(r => { string t; return r.TryGetValue("Type", out t) && t.Equals("page", StringComparison.OrdinalIgnoreCase); });  // where its pages stand in the menu: no setting
                if (rows.Count == 0 && features.Count == 0) return null;
                var known = ModCatalog.ShippedFind(modName);  // an older manifest of ours does not say it yet
                string livePoll = PollText(pollMs >= 0 ? pollMs : known != null ? known.IniPollMs : 0);
                if (string.IsNullOrEmpty(iniName)) iniName = modName + ".ini";
                if (iniName.IndexOfAny(new[] { '\\', '/', ':', '*', '?', '"', '<', '>', '|' }) >= 0 || iniName.Contains("..")) return null;
                string iniPath = ResolveManifestIni(group, folder, iniName, iniRoot);
                string iniDisplay = RelPath(iniPath);

                var cat = new SettingCategory {
                    Id = "Manifest:" + modName,
                    Name = manifestTitles[modName],
                    Group = heading ?? LooseHeading,
                    IniPath = iniPath,
                    IniDisplay = iniDisplay,
                    NeedsEngineSignal = false
                };
                foreach (var r in rows.SelectMany(ForgeColors.Rows)) {
                    string type, label, section, key, defStr, help, loStr, hiStr, stepStr, itemsStr, sets;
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
                    bool texty = type.Equals("text", StringComparison.OrdinalIgnoreCase) || type.Equals("copy", StringComparison.OrdinalIgnoreCase);
                    if (defStr == null) defStr = texty ? "" : "0";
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
                        SetsAll = r.TryGetValue("Sets", out sets) && sets.Equals("all", StringComparison.OrdinalIgnoreCase),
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
                    } else if (texty) {
                        item.Kind = SettingKind.Text;  // copy rows too: a box is where text can be selected and copied
                    } else {
                        continue;
                    }
                    string partner;
                    if (r.TryGetValue("ForCombo", out partner)) comboRows.Add(new ComboRow { Item = item, Mod = modName, Partner = partner });
                    else cat.Items.Add(item);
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

        static readonly HashSet<string> SkippedThirdPartyInis = ForgeNames.Set("notSettings");

        // section + "\n" + key of every row an earlier category (a manifest) already shows for this ini
        HashSet<string> KeysShownFor(string fullIni) {
            var shown = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var it in Categories.SelectMany(c => c.Items).Concat(comboRows.Select(r => r.Item))) {
                if (string.IsNullOrEmpty(it.IniPath)) continue;
                try {
                    if (Path.GetFullPath(it.IniPath).Equals(fullIni, StringComparison.OrdinalIgnoreCase))
                        shown.Add((it.Section ?? "") + "\n" + it.Key);
                } catch { }
            }
            return shown;
        }

        // Our mods whose ini has no rows say in the catalog which settings they re-read while the game runs ("live"); the others are read at start.
        static void ApplyLiveNote(string stem, SettingItem it) {
            var live = SettingsCatalog.Mods.Where(m => m.Stem.Equals(stem, StringComparison.OrdinalIgnoreCase)).Select(m => m.Part("live")).FirstOrDefault(l => l.Has("keys"));
            if (live == null) return;
            bool now = live.Texts("keys").Select(SettingsCatalog.Split).Any(k => k[0].Equals(it.Section, StringComparison.OrdinalIgnoreCase)
                && (k[1] == "*" || k[1].Equals(it.Key, StringComparison.OrdinalIgnoreCase)));
            if (!now) return;
            it.Apply = ApplyMode.Live;
            it.ApplyNote = "Applies live (" + PollText(live.Number("everyMs")) + ")";
        }

        void LoadThirdPartyCategories(HashSet<string> coveredInis) {
            var discovered = new List<SettingCategory>();

            // 1. The mod whose ini has a page per section (rules.json "sections"). Audit M5: the Training-hosted
            // manifests (Style, DPS, Extra Weapons, AP, PlayerLog, Tokoyami) also point at this ini, so it is always
            // "covered"; show Training's own sections anyway and leave out only the keys a manifest row already shows.
            string trainIni = ResolveModuleIni(ForgeNames.Sections.Stem);
            try {
                string trainFull = Path.GetFullPath(trainIni);
                if (File.Exists(trainFull) && !AtomicIo.IsLink(trainFull)) {
                    var trainCat = ParseGenericIniCategory(trainFull, ForgeNames.Sections.Shown, ForgeNames.Sections.Shown, ForgeNames.Sections.Stem, false);
                    if (trainCat != null && trainCat.Items.Count > 0) {
                        var shown = KeysShownFor(trainFull);
                        var bySec = new Dictionary<string, SettingCategory>(StringComparer.OrdinalIgnoreCase);
                        var secOrder = new List<string>();
                        foreach (var it in trainCat.Items) {
                            if (shown.Contains((it.Section ?? "") + "\n" + it.Key)) continue;
                            it.ApplyNote = "Applies on next launch";
                            ApplyLiveNote(ForgeNames.Sections.Stem, it);
                            string sec = string.IsNullOrEmpty(it.Section) ? "General" : it.Section;
                            SettingCategory sc;
                            if (!bySec.TryGetValue(sec, out sc)) {
                                sc = new SettingCategory {
                                    Id = ForgeNames.Sections.Name + ":" + sec,
                                    Name = HumanizeIdentifier(sec),
                                    Group = ForgeNames.Sections.Shown,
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
                    bool isGfx = ForgeNames.Texts("graphicsInis").Contains(stem, StringComparer.OrdinalIgnoreCase);
                    var cat = ParseGenericIniCategory(full, isGfx ? "Graphics & Overlays" : "Installed Mods", displayName, stem, true);
                    if (cat != null) foreach (var it in cat.Items) ApplyLiveNote(stem, it);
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

            addDir(ForgeNames.SkillMod.Shown, EngineLayout.At(Root, ForgeNames.SkillMod.Dir));
            try {
                foreach (string f in ForgePath.Files(Root, "*.asi")) {
                    string stem = Path.GetFileNameWithoutExtension(f);
                    if (string.IsNullOrEmpty(stem) || stem.StartsWith("Nioh3Engine", StringComparison.OrdinalIgnoreCase) || ForgeNames.Texts("noChartFolders").Contains(stem, StringComparer.OrdinalIgnoreCase)) continue;
                    string disp = ForgeNames.SkillMod.Is(stem)
                        ? ForgeNames.SkillMod.Shown : FriendlyThirdPartyModName(stem);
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
                        if (modName == ForgeNames.SkillMod.Shown && SkillModFiles.IsStaleSettingsFile(full, SkillModFiles.ActiveSettingsYaml(dir))) continue;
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
                int start, indent = SkillModYaml.Indent(raw, out start);
                string trimmed = raw.Substring(start).TrimEnd();
                if (trimmed.Length == 0) continue;
                if (trimmed[0] == '#') {
                    if (stack.Count > 0) {
                        string cid, cname;
                        if (TryParseYamlCatalogLine(trimmed.Substring(1), out cid, out cname))
                            groupCatalog.Add(Tuple.Create(cid, cname));
                    }
                    continue;
                }
                if (trimmed[0] == '-' || trimmed[0] == '{' || trimmed[0] == '[') continue;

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

        static readonly Dictionary<string, string> ShownNames = ForgeNames.Map("shownNames");
        static string FriendlyThirdPartyModName(string stem) {
            if (string.IsNullOrEmpty(stem)) return "Mod";
            var own = ModCatalog.ShippedByStem(stem);
            if (own != null && !string.IsNullOrEmpty(own.DisplayName)) return own.DisplayName;
            string shown;
            return ShownNames.TryGetValue(stem, out shown) ? shown : HumanizeIdentifier(stem);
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

        // "HitMs" and "hitms", but not "TransForms": there the ending is a part of another word
        static bool IsWordAt(string key, int at) { return at == 0 || !char.IsLower(key[at]) || !char.IsLower(key[at - 1]) || !key.Any(char.IsUpper); }

        static bool LooksLikeNumericKeyName(string key) {
            if (string.IsNullOrEmpty(key)) return false;
            string[] suffixes = {
                "Id", "Count", "Ms", "Sec", "Frames", "FirstN", "Max", "Min", "Pct", "Rate",
                "Distance", "DistanceCm", "Scale", "Multiplier", "Delay", "Window", "Radius", "Cost", "CostInt",
                "DR", "Cap", "Limit", "Size", "Width", "Height", "Fps", "Morphs"
            };
            foreach (string sfx in suffixes) {
                if (key.EndsWith(sfx, StringComparison.OrdinalIgnoreCase) && IsWordAt(key, key.Length - sfx.Length)) return true;
            }
            var place = System.Text.RegularExpressions.Regex.Match(key, "(offset|anchor)[xy]$", System.Text.RegularExpressions.RegexOptions.IgnoreCase | System.Text.RegularExpressions.RegexOptions.CultureInvariant);
            if (place.Success && IsWordAt(key, place.Index)) return true;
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
            if (SettingKinds.IsHotkey(item)) {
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
            string dir = EngineLayout.At(Root, ForgeNames.SkillMod.Dir);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return null;
            string userYaml = SkillModFiles.ActiveSettingsYaml(dir);
            string defYaml = Path.Combine(dir, SkillModFiles.DefaultsFile);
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
                Id = SkillModFiles.PageId,
                Name = ForgeNames.SkillMod.Shown,
                Group = "Installed Mods",
                IniPath = userYaml,
                IniDisplay = File.Exists(userYaml) ? targetDisplay : (targetDisplay + " (from default)"),
                NeedsEngineSignal = false
            };

            var stack = new List<Tuple<int, string>>();
            foreach (string raw in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                int start, indent = SkillModYaml.Indent(raw, out start);
                string trimmed = raw.Substring(start).TrimEnd();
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
                    Id = SkillModFiles.Base + ":" + fullPath,
                    Source = ForgeNames.SkillMod.Name,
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
                int start, indent = SkillModYaml.Indent(raw, out start);
                string trimmed = raw.Substring(start).TrimEnd();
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
            var more = ForgeColors.With(item, formatted);
            if (item.IsSkillModYaml) {
                SkillModYaml.WriteAtomic(Root, item.IniPath, item.YamlFallbackPath, new[] {
                    Tuple.Create(item.YamlPathKey, formatted)
                });
            } else {
                IniFile.WriteAtomic(Root, item.IniPath, new[] {
                    new IniEdit { Section = item.Section, Key = item.Key, Value = formatted }
                }.Concat(more.Select(m => new IniEdit { Section = m.Key.Section, Key = m.Key.Key, Value = m.Value })).ToArray());
            }
            item.Value = formatted;
            foreach (var m in more) m.Key.Value = m.Value;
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
            int all = plan.Items.Count, hidden = plan.Items.Count(i => !i.Tucked && !shown(i));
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
            items = items.Union(items.Select(i => (i.ColorOf ?? i).ColorAll).Where(a => a != null)).ToList();  // the row for all colours is not true any more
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

    public sealed class ResetAllPlan {
        public readonly List<ResetPlan> Pages = new List<ResetPlan>();
        public int Count, Mods;
        public string CountText { get { return Count + (Count == 1 ? " setting" : " settings"); } }
        public string ModsText { get { return Mods + (Mods == 1 ? " mod" : " mods"); } }
        public string Text { get { return CountText + " of " + ModsText + (Count == 1 ? " goes back to its default." : " go back to their defaults, also the advanced ones.")
            + "\n\nHotkeys, saves, records, codes, outfits and which mods are on stay as they are. The settings files are copied to a backup folder first."; } }
    }

    // "Reset all mods": Reset for every page of the settings at once, less what is no setting to the player.
    public static class SettingsResetAll {
        public const string BackupPrefix = "shrine-settings-backup-";

        static string NameOf(string ini, string section, string key) { return Path.GetFullPath(ini) + "\n" + (section ?? "").Trim() + "\n" + (key ?? "").Trim(); }

        // What stays: the switches on the mod cards, the hotkeys, and what the mods name themselves ("resetKeeps" in SettingsCatalog.cs).
        static HashSet<string> Kept(Library library, KeybindStore keys) {
            var kept = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in library.Read().Where(m => m.IsFeature && !string.IsNullOrEmpty(m.FeatureIniPath))) {
                kept.Add(NameOf(m.FeatureIniPath, m.FeatureSection, m.FeatureKey));
                string stem = Path.GetFileNameWithoutExtension(m.FeatureIniPath);
                var twin = SettingsCatalog.TwinOf(stem, m.FeatureSection, m.FeatureKey);  // the same switch in other words
                if (twin != null) kept.Add(NameOf(m.FeatureIniPath, twin.Text("section"), twin.Text("key")));
                var own = SettingsCatalog.Row(stem, m.FeatureSection, m.FeatureKey);
                if (own != null && own.Has("twin")) { string[] at = SettingsCatalog.Split(own.Text("twin")); kept.Add(NameOf(m.FeatureIniPath, at[0], at[1])); }
            }
            if (keys != null) foreach (var k in keys.Entries.Where(k => !string.IsNullOrEmpty(k.IniPath))) kept.Add(NameOf(k.IniPath, k.Section, k.Key));
            return kept;
        }

        static bool Keeps(SettingItem item, HashSet<string> kept) {
            return SettingKinds.IsHotkey(item) || item.Key.IndexOf("hotkey", StringComparison.OrdinalIgnoreCase) >= 0  // also "HotKeyShift"
                || item.Key.Equals("enabled_at_start", StringComparison.OrdinalIgnoreCase)
                || kept.Contains(NameOf(item.IniPath, item.Section, item.Key)) || SettingsCatalog.KeepsAtReset(Path.GetFileNameWithoutExtension(item.IniPath), item.Section, item.Key);
        }

        public static ResetAllPlan Plan(SettingsStore settings, Library library, KeybindStore keys) {
            var plan = new ResetAllPlan();
            var kept = Kept(library, keys);
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var mods = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var page in settings.Categories) {
                var part = SettingsStore.PlanReset(page, null, i => true);
                part.Items = part.Items.Where(i => !string.IsNullOrEmpty(i.IniPath) && !Keeps(i, kept) && seen.Add(NameOf(i.IniPath, i.YamlPathKey == null ? i.Section : "", i.YamlPathKey ?? i.Key))).ToList();
                if (part.Items.Count == 0) continue;
                plan.Pages.Add(part);
                foreach (var i in part.Items) mods.Add(i.IsSkillModYaml ? Path.GetDirectoryName(i.IniPath) : i.IniPath);  // one ini per mod, but several yamls
            }
            plan.Count = seen.Count;
            plan.Mods = mods.Count;
            return plan;
        }

        // All of it or nothing: when a file cannot be written, the others get back what was in them.
        public static SaveOutcome Run(SettingsStore settings, ResetAllPlan plan) {
            var files = plan.Pages.SelectMany(p => p.Items).Select(i => i.IniPath).Where(File.Exists).Distinct(StringComparer.OrdinalIgnoreCase).ToDictionary(f => f, f => File.ReadAllBytes(f));
            string folder = EngineLayout.At(settings.Root, BackupPrefix + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture));
            if (Directory.Exists(folder)) folder += "-" + Guid.NewGuid().ToString("N").Substring(0, 6);
            foreach (var f in files) {
                string copy = Path.Combine(folder, (EngineLayout.Rel(settings.Root, f.Key) ?? Path.GetFileName(f.Key)).Replace('\\', Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(copy));
                File.WriteAllBytes(copy, f.Value);
            }
            bool runs = false, live = false;
            try {
                foreach (var page in plan.Pages) {
                    var done = settings.Reset(page);
                    runs |= done.GameRunning;
                    live |= done.AppliedLive;
                }
            } catch (Exception error) {
                var left = new List<string>();
                foreach (var f in files)
                    try { if (!File.ReadAllBytes(f.Key).SequenceEqual(f.Value)) AtomicIo.WriteBytesAtomic(settings.Root, f.Key, f.Value, Path.GetFileName(f.Key) + " is a link."); }
                    catch (Exception) { left.Add(Path.GetFileName(f.Key)); }
                throw new IOException("The settings were not reset: " + error.Message + (left.Count == 0 ? " Everything is as it was before."
                    : " Not put back: " + string.Join(", ", left.ToArray()) + ". The old files are in " + Path.GetFileName(folder) + "."));
            }
            return new SaveOutcome { GameRunning = runs, AppliedLive = live, Message = "Reset " + plan.CountText + " of " + plan.ModsText + " to default."
                + (!runs ? "" : live ? " Live settings applied; the others apply on next launch." : " They apply on next launch.") + " The old files are in " + Path.GetFileName(folder) + "." };
        }
    }
}
