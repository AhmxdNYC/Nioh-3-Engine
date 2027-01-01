using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    public sealed class Mod {
        public string Name;
        public string SourceFile;
        public string ClashWith;
        public string DisplayName;
        public string Description;
        public string ModuleKey;
        public bool OptIn;  // DefaultOn=0 in its manifest: off until the player turns it on by itself
        public string PackId;
        public string PackName;
        public string SubPackId;
        public string SubPackName;
        public string Card;  // Card= of its manifest; ModsPage shows the mods of one card as one line
        public int PageOrder = int.MaxValue;  // Order= of its first [Row] Type=page in manifest.ini (keeps Mod Forge in sync with in-game menu order)
        public bool LiveSwitch;  // LiveToggle=1: its switch works while the game runs
        public bool Enabled;
        public bool Conflict;
        public bool IsOverlay;
        public bool IsSkin;
        public string SkinMeta;
        public bool IsAudio;
        public string AudioMeta;
        public string WhyOff;  // why it cannot be turned on, or null
        public bool CanSwitch { get { return !Conflict && WhyOff == null; } }
        public bool IsFeature;
        public string ParentModuleKey;
        public string ParentModuleName;
        public string ParentTitle;  // as the player knows it: "Nioh 3 Engine Fix"
        public bool ParentEnabled;
        public string FeatureIniPath;
        public string FeatureSection;
        public string FeatureKey;
        public string FeatureOnValue;
        public string FeatureOffValue;
        public bool FeatureDefault;
        public bool FeatureLive;
        // report #304: module keys this module needs loaded (manifest.ini Requires=, or ModDeps.BuiltInRequires without one)
        public string[] Requires = new string[0];
        // mod combos this module declares (manifest.ini Combo=, or ModDeps.BuiltInCombos without one); ModCombos.LinesFor shows them
        public ComboDef[] Combos = new ComboDef[0];
        public long Bytes;
        public bool IsModule { get { return !string.IsNullOrEmpty(ModuleKey); } }
    }

    // The filename is the switch. A same-folder rename is one NTFS update, so a crash cannot leave two copies.
    public sealed partial class Library {
        public const string Parked = ".shrine-off";
        public const long MaxBytes = 256L * 1024 * 1024;
        public readonly string Root;

        public Library(string path) {
            if (string.IsNullOrWhiteSpace(path)) throw new IOException("Choose the folder containing Nioh3.exe.");
            Root = Path.GetFullPath(path);
            if (!File.Exists(EngineLayout.At(Root, "Nioh3.exe")))
                throw new IOException("Choose the folder containing Nioh3.exe.");
        }

        public static string[] Expand(string path) {
            if (string.IsNullOrWhiteSpace(path)) throw new IOException("Drop a mod file.");
            path = Path.GetFullPath(path);
            if (Directory.Exists(path)) {
                if (IsLink(path)) throw new IOException("Links are not imported.");
                var found = Directory.EnumerateFiles(path)
                    .Where(file => file.EndsWith(".asi", StringComparison.OrdinalIgnoreCase) && !IsLink(file))
                    .ToArray();
                if (found.Length == 0) throw new IOException("That folder has no .asi mods.");
                return found;
            }
            return new[] { path };
        }

        static bool IsLink(string file) {
            return AtomicIo.IsLink(file);
        }

        static void Validate(string name) {
            if (name != Path.GetFileName(name) || name.IndexOfAny(ForgePath.BadNameChars) >= 0 ||
                !name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase) || name.Length <= 4 ||
                name.EndsWith(".", StringComparison.Ordinal) || name.EndsWith(" ", StringComparison.Ordinal) ||
                Regex.IsMatch(name, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])\.", RegexOptions.IgnoreCase))
                throw new IOException("Choose a mod with a valid .asi filename.");
        }

        // TASK #197602: plugins\*.dll are NIOH3-Plugin-Loader mods (Nioh3Engine.asi hosts that API). They are listed as
        // "plugins/<file>.dll" and switched the same way: the parked name no longer ends in .dll, so no loader takes it.
        public const string PluginPrefix = "plugins/";

        // Layout 2 (n3modlist.h): Nioh3Engine.asi + Mods\*\*.dll, Performance\*\*.dll, UI\*\*.dll.
        // Turning a Layout-2 module off writes [Mods] <Name>=0 in Nioh3Engine.ini; DLLs are never renamed or moved.
        public const string EngineAsi = "Nioh3Engine.asi";
        public const string EngineIni = "Nioh3Engine.ini";
        public const string ManifestFile = "manifest.ini";
        public static readonly string[] ModuleDirs = new[] { "Mods", "Performance", "UI" };

        static bool IsValidModuleKey(string key) {
            if (string.IsNullOrEmpty(key) || key.Length > 64) return false;
            for (int i = 0; i < key.Length; i++) {
                char c = key[i];
                bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
                if (!ok) return false;
            }
            return true;
        }

        static bool HasModulePrefix(string name) {
            if (string.IsNullOrEmpty(name)) return false;
            foreach (string group in ModuleDirs)
                if (name.StartsWith(group + "/", StringComparison.OrdinalIgnoreCase)) return true;
            return false;
        }

        public static bool TryParseModuleName(string name, out string key) {
            key = null;
            if (string.IsNullOrEmpty(name)) return false;
            foreach (string group in ModuleDirs) {
                string prefix = group + "/";
                if (!name.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) continue;
                string rest = name.Substring(prefix.Length);
                if (!IsValidModuleKey(rest)) return false;
                key = rest;
                return true;
            }
            return false;
        }

        bool HasLayout2() {
            return File.Exists(EngineLayout.At(Root, EngineAsi)) || File.Exists(EngineLayout.At(Root, EngineAsi + Parked));
        }

        static bool IsSafeDllName(string file) {
            if (string.IsNullOrEmpty(file) || file.Length > 64) return false;
            if (file != Path.GetFileName(file) || file.IndexOfAny(ForgePath.BadNameChars) >= 0) return false;
            if (file.IndexOf("..", StringComparison.Ordinal) >= 0) return false;
            if (!file.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) || file.Length <= 4) return false;
            return !Regex.IsMatch(file, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])\.", RegexOptions.IgnoreCase);
        }

        static string CleanDisplayName(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return null;
            var built = new StringBuilder();
            bool space = false;
            foreach (char c in raw) {
                if (c < ' ') continue;
                if (char.IsWhiteSpace(c)) { space = true; continue; }
                if (space && built.Length > 0) built.Append(' ');
                space = false;
                built.Append(c);
            }
            string cleaned = built.ToString().Trim();
            if (cleaned.Length > 80) cleaned = cleaned.Substring(0, 80);
            return cleaned.Length > 0 ? cleaned : null;
        }

        public const string CustomPacksFile = ".shrine-packs.json";

        // An earlier mod of ours that another one took the place of (ship.ini Replaces=): a leftover the installer, the updater or Mod Forge's start did
        // not move out yet is never a card. By name and file: somebody else's mod may be called "Cancel" too.
        static bool IsRetired(string name, string dll) {
            return ModCatalog.Replaced.Any(r => r[0].Equals(name, StringComparison.OrdinalIgnoreCase)
                && ("Nioh3" + r[0]).Equals(Path.GetFileNameWithoutExtension(dll), StringComparison.OrdinalIgnoreCase));
        }

        // The heading in a pack, by the name it has now; null = none, also where the pack itself is called so.
        static string GroupIn(string pack, string group) {
            if (string.IsNullOrEmpty(group)) return null;
            string now = ModGroups.Current.Now(group);
            return now.Equals(pack, StringComparison.OrdinalIgnoreCase) ? null : now;
        }

        // Display name of a module folder (EngineFix -> "Nioh 3 Engine Fix"), or null.
        public static string BuiltInModuleName(string key) {
            var m = ModCatalog.Find(key);
            return m != null && !string.IsNullOrEmpty(m.DisplayName) ? m.DisplayName : null;
        }

        public const string OutfitPack = "Modded Outfits";
        internal static string PackSlug(string name) {
            if (string.IsNullOrWhiteSpace(name)) return "";
            var ours = OwnPacks.FirstOrDefault(p => p.Text("name").Equals(name.Trim(), StringComparison.OrdinalIgnoreCase));
            return ours != null ? ours.Text("id") : ModGroups.Slug("pack", name);
        }
        static readonly SettingsCatalog.Block[] OwnPacks = ForgeNames.Rows("packs");
        // What Mod Forge itself says about a pack of ours (its icon, a line of help), by its id; null = not one of them.
        internal static SettingsCatalog.Block OwnPack(string id) { return OwnPacks.FirstOrDefault(p => p.Text("id") == id); }

        sealed class ManifestFeatureDef {
            public string Id;
            public string DisplayName;
            public string Description;
            public string PackHint;
            public string Category;
            public string Section;
            public string Key;
            public string IniName;
            public bool IniRoot;
            public string OnValue = "1";
            public string OffValue = "0";
            public bool DefaultEnabled;
            public bool Live;
        }

        sealed class ManifestInfo {
            public string Name;
            public string DisplayName;
            public string Description;
            public string DllName;
            public string IniName;
            public bool IniRoot;
            public string PackHint;  // Pack= of an older mod by someone else (ours have none): groups it while nothing else does
            public string Category;
            public string Card;      // mods with the same one are shown as one mod with a switch for each inside
            public bool IsInternal, LiveToggle;
            public int? Order, IniPollMs;  // null = the manifest does not say
            public bool? DefaultOn;        // DefaultOn=0: a missing [Mods] key means off; pack switches never turn it on
            public string ReportArea, ProfileGroup;
            public bool Tool;              // Tool=1: always loaded, no switch of its own
            public string LogName, ReportFile;  // Log= ("none": it writes none) and one more text file for a report
            public bool LogRoot;
            public int ReportLogLines;     // 0 = the usual few
            public bool Exists;  // a manifest.ini was read (its Requires= is the truth, even when empty)
            public readonly List<string> Requires = new List<string>();
            public readonly List<string> ComboValues = new List<string>();  // raw Combo= values (parsed once Name is known)
            // keys / blocks this version does not know ("line 7: unknown [Mod] key FutureKey"): skipped, logged, never fatal
            public readonly List<string> Ignored = new List<string>();
            public readonly List<ManifestFeatureDef> Features = new List<ManifestFeatureDef>();
            public readonly ModGroups.Says Groups = new ModGroups.Says();  // the headings it has a place or another name for, its share codes
            public readonly List<string> ResetKeeps = new List<string>();  // ResetKeeps=: Section.Key pairs kept on reset
            public string PageCategory;  // the heading of its first page in the menu ([Row] Type=page): its own while it says no Category=
            public int? PageOrder;       // Order= of its first page in the menu ([Row] Type=page)
            public string Tab;       // the title of its tab in the mod menu
            public bool GameSkips;   // the loader and the menu refuse this manifest: nothing of it counts in the game
            public readonly List<ManifestHotkey> Hotkeys = new List<ManifestHotkey>();
        }

        static string CleanDescription(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return null;
            var built = new StringBuilder();
            bool space = false;
            foreach (char c in raw) {
                if (c < ' ') continue;
                if (char.IsWhiteSpace(c)) { space = true; continue; }
                if (space && built.Length > 0) built.Append(' ');
                space = false;
                built.Append(c);
            }
            string cleaned = built.ToString().Trim();
            if (cleaned.Length > 200) cleaned = cleaned.Substring(0, 200);
            return cleaned.Length > 0 ? cleaned : null;
        }

        static bool IsSafeIniName(string file) {
            if (string.IsNullOrEmpty(file) || file.Length > 64) return false;
            if (file != Path.GetFileName(file) || file.IndexOfAny(ForgePath.BadNameChars) >= 0) return false;
            if (file.IndexOf("..", StringComparison.Ordinal) >= 0) return false;
            return file.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) && file.Length > 4;
        }

        // The keys mod/shared/n3manifest.h knows (the loader / in-game menu parser). Anything else is from a newer release: it is
        // skipped and logged, like the loader does, and never hides the mod. The guard tools/fastrel/tests/test_manifest_keys.py
        // fails when these lists, n3manifest.h and linux/shrine_lib.py differ.
        static readonly HashSet<string> KnownModKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Name", "Version", "Dll", "DisplayName", "Description", "Tab", "Ini", "IniIn", "Internal", "Category", "Card", "Pack", "SubPack", "Tool", "Uses", "Requires", "Combo",
            "Order", "LiveToggle", "LoadWhenOff", "LoadFirst", "BeforeGame", "Tell", "TellWhen", "Overlay", "DefaultOn", "ReportArea", "IniPollMs", "ProfileGroup",
            "Log", "LogIn", "ReportFile", "ReportLogLines", "ReportIni", "SettingsHeading", "Groups", "TextGroups", "OldGroups", "OldTabs", "HudParts", "Codes", "ShowsOnly", "ConfigGroups", "ResetKeeps", "Icon", "GroupIcons" };
        static readonly HashSet<string> KnownRowKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Type", "Label", "Section", "Key", "Default", "Min", "Max", "Step", "Items", "Hue", "Sets", "ForCombo", "When", "Help", "OffWhile",
            "Short", "Note", "Category", "Order", "Fold", "In", "Always", "Else", "Session", "Home" };
        static readonly HashSet<string> KnownFeatureKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Id", "DisplayName", "Description", "Category", "Pack", "SubPack", "Section", "Key", "Default", "OnValue", "OffValue", "Live", "Ini", "IniIn" };
        static readonly HashSet<string> KnownHotkeyKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Kind", "Label", "Section", "Key", "Default", "Pad", "When", "WhenOff", "Shift", "Help" };
        static readonly HashSet<string> LoggedIgnored = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // once per file + line per run

        static ManifestInfo ReadManifestInfo(string dir) {
            var info = new ManifestInfo();
            string path = Path.Combine(dir, ManifestFile);
            if (!File.Exists(path) || IsLink(path)) return info;
            try {
                if (new FileInfo(path).Length > 65536) return info;
                info.Exists = true;
                Encoding enc;
                string text = DecodeIniBytes(File.ReadAllBytes(path), out enc);
                int secKind = 0; // 1 = Mod, 2 = Feature, 3 = Row (keys checked only), 4 = Hotkey
                int modBlocks = 0;
                bool rowIsPage = false;
                string rowCategory = null;
                int? rowOrder = null;
                bool badIni = false;
                var hotkeys = new List<KeyValuePair<int, Dictionary<string, string>>>();  // line, what the block says
                ManifestFeatureDef curFeat = null;
                int lineNo = 0;
                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    lineNo++;
                    string line = rawLine.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[') {
                        int close = line.IndexOf(']');
                        if (close > 0) {
                            string sec = line.Substring(1, close - 1).Trim();
                            if (sec.Equals("Mod", StringComparison.OrdinalIgnoreCase)) {
                                secKind = 1;
                                modBlocks++;
                                curFeat = null;
                            } else if (sec.Equals("Feature", StringComparison.OrdinalIgnoreCase)) {
                                secKind = 2;
                                curFeat = new ManifestFeatureDef();
                                info.Features.Add(curFeat);
                            } else if (sec.Equals("Row", StringComparison.OrdinalIgnoreCase)) {
                                secKind = 3;  // menu rows: the in-game menu reads them; Mod Forge checks the keys and takes a page's heading
                                rowIsPage = false;
                                rowCategory = null;
                                rowOrder = null;
                                curFeat = null;
                            } else if (sec.Equals("Hotkey", StringComparison.OrdinalIgnoreCase)) {
                                secKind = 4;  // the shortcuts the mod reads (ManifestHotkeys.cs). The game takes no other spelling, and no more than so many
                                hotkeys.Add(new KeyValuePair<int, Dictionary<string, string>>(line.Length == sec.Length + 2 && hotkeys.Count < ManifestHotkey.Most ? lineNo : 0, new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)));
                                curFeat = null;
                            } else {
                                secKind = 0;
                                curFeat = null;
                                if (info.Ignored.Count < 16) info.Ignored.Add("line " + lineNo + ": unknown block [" + sec + "]");
                            }
                        }
                        continue;
                    }
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string k = line.Substring(0, eq).Trim();
                    string v = line.Substring(eq + 1).Trim();
                    var known = secKind == 1 ? KnownModKeys : secKind == 2 ? KnownFeatureKeys : secKind == 3 ? KnownRowKeys : secKind == 4 ? KnownHotkeyKeys : null;
                    if (known != null && !known.Contains(k) && info.Ignored.Count < 16)
                        info.Ignored.Add("line " + lineNo + ": unknown [" + (secKind == 1 ? "Mod" : secKind == 2 ? "Feature" : secKind == 3 ? "Row" : "Hotkey") + "] key " + k);
                    if (secKind == 4) hotkeys[hotkeys.Count - 1].Value[k] = new string(v.Select(c => c < ' ' ? ' ' : c).ToArray());
                    if (secKind == 3) {
                        if (k.Equals("Type", StringComparison.OrdinalIgnoreCase)) rowIsPage = v.Equals("page", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("Category", StringComparison.OrdinalIgnoreCase)) rowCategory = CleanDisplayName(v);
                        else if (k.Equals("Order", StringComparison.OrdinalIgnoreCase)) {
                            int n;
                            if (int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n) && n < 10000) rowOrder = n;
                        }
                        if (rowIsPage && info.PageCategory == null) info.PageCategory = rowCategory;
                        if (rowIsPage && info.PageOrder == null && rowOrder != null) info.PageOrder = rowOrder;
                    }
                    if (secKind == 1) {
                        if (k.Equals("Name", StringComparison.OrdinalIgnoreCase) && IsValidModuleKey(v))
                            info.Name = v;
                        else if (k.Equals("DisplayName", StringComparison.OrdinalIgnoreCase))
                            info.DisplayName = CleanDisplayName(v);
                        else if (k.Equals("Description", StringComparison.OrdinalIgnoreCase))
                            info.Description = CleanDescription(v);
                        else if (k.Equals("Dll", StringComparison.OrdinalIgnoreCase) && IsSafeDllName(v))
                            info.DllName = v;
                        else if (k.Equals("Ini", StringComparison.OrdinalIgnoreCase)) {
                            if (IsSafeIniName(v)) info.IniName = v;
                            else if (v.Length > 0) badIni = true;
                        } else if (k.Equals("Tab", StringComparison.OrdinalIgnoreCase))
                            info.Tab = CleanDisplayName(v.Length > 24 ? v.Substring(0, 24) : v);
                        else if (k.Equals("IniIn", StringComparison.OrdinalIgnoreCase)) {
                            info.IniRoot = v.Equals("root", StringComparison.OrdinalIgnoreCase);
                            if (!info.IniRoot && v.Length > 0 && !v.Equals("mod", StringComparison.OrdinalIgnoreCase)) badIni = true;
                        } else if (k.Equals("Pack", StringComparison.OrdinalIgnoreCase))
                            info.PackHint = CleanDisplayName(v);
                        else if (k.Equals("Category", StringComparison.OrdinalIgnoreCase) || k.Equals("SubPack", StringComparison.OrdinalIgnoreCase))
                            info.Category = CleanDisplayName(v);
                        else if (k.Equals("Groups", StringComparison.OrdinalIgnoreCase)) info.Groups.Groups.Add(v);
                        else if (k.Equals("OldGroups", StringComparison.OrdinalIgnoreCase)) info.Groups.OldGroups.Add(v);
                        else if (k.Equals("Codes", StringComparison.OrdinalIgnoreCase)) info.Groups.Codes.Add(v);
                        else if (k.Equals("ResetKeeps", StringComparison.OrdinalIgnoreCase)) {
                            foreach (string rk in v.Split(',')) {
                                string t = rk.Trim();
                                if (t.IndexOf('.') > 0 && t.IndexOf('.') < t.Length - 1) info.ResetKeeps.Add(t);
                            }
                        }
                        else if (k.Equals("Card", StringComparison.OrdinalIgnoreCase)) {
                            if (v.Length > 0 && v.Length <= 32 && v.All(c => c >= ' ' && c <= '~')) info.Card = v;
                        } else if (k.Equals("Internal", StringComparison.OrdinalIgnoreCase))
                            info.IsInternal = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase) || v.Equals("yes", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("LiveToggle", StringComparison.OrdinalIgnoreCase))
                            info.LiveToggle = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("Tool", StringComparison.OrdinalIgnoreCase))
                            info.Tool = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("Log", StringComparison.OrdinalIgnoreCase) && (v.Equals("none", StringComparison.OrdinalIgnoreCase) || IsTextFileName(v)))
                            info.LogName = v;
                        else if (k.Equals("LogIn", StringComparison.OrdinalIgnoreCase))
                            info.LogRoot = v.Equals("root", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("ReportFile", StringComparison.OrdinalIgnoreCase) && IsTextFileName(v))
                            info.ReportFile = v;
                        else if (k.Equals("ReportLogLines", StringComparison.OrdinalIgnoreCase)) {
                            int n;
                            if (int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n) && n >= 1 && n <= 100) info.ReportLogLines = n;
                        }
                        else if (k.Equals("Order", StringComparison.OrdinalIgnoreCase)) {
                            int n;
                            if (int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n) && n < 10000) info.Order = n;
                        } else if (k.Equals("DefaultOn", StringComparison.OrdinalIgnoreCase))
                            info.DefaultOn = !(v == "0" || v.Equals("false", StringComparison.OrdinalIgnoreCase));
                        else if (k.Equals("ReportArea", StringComparison.OrdinalIgnoreCase))
                            { if (ReportIndex.AreaIds.Contains(v.ToLowerInvariant())) info.ReportArea = v.ToLowerInvariant(); }
                        else if (k.Equals("ProfileGroup", StringComparison.OrdinalIgnoreCase))
                            info.ProfileGroup = v.ToLowerInvariant();
                        else if (k.Equals("IniPollMs", StringComparison.OrdinalIgnoreCase)) {
                            int n;
                            if (int.TryParse(v, NumberStyles.None, CultureInfo.InvariantCulture, out n)) info.IniPollMs = n;
                        }
                        else if (k.Equals("Requires", StringComparison.OrdinalIgnoreCase)) {
                            foreach (string r in ModDeps.ParseRequires(v))
                                if (!info.Requires.Contains(r, StringComparer.OrdinalIgnoreCase)) info.Requires.Add(r);
                        } else if (k.Equals("Combo", StringComparison.OrdinalIgnoreCase))
                            info.ComboValues.Add(v);
                    } else if (secKind == 2 && curFeat != null) {
                        if (k.Equals("Id", StringComparison.OrdinalIgnoreCase) && IsValidModuleKey(v))
                            curFeat.Id = v;
                        else if (k.Equals("DisplayName", StringComparison.OrdinalIgnoreCase))
                            curFeat.DisplayName = CleanDisplayName(v);
                        else if (k.Equals("Description", StringComparison.OrdinalIgnoreCase))
                            curFeat.Description = CleanDescription(v);
                        else if (k.Equals("Pack", StringComparison.OrdinalIgnoreCase))
                            curFeat.PackHint = CleanDisplayName(v);
                        else if (k.Equals("Category", StringComparison.OrdinalIgnoreCase) || k.Equals("SubPack", StringComparison.OrdinalIgnoreCase))
                            curFeat.Category = CleanDisplayName(v);
                        else if (k.Equals("Section", StringComparison.OrdinalIgnoreCase))
                            curFeat.Section = v;
                        else if (k.Equals("Key", StringComparison.OrdinalIgnoreCase))
                            curFeat.Key = v;
                        else if (k.Equals("Ini", StringComparison.OrdinalIgnoreCase) && IsSafeIniName(v))
                            curFeat.IniName = v;
                        else if (k.Equals("IniIn", StringComparison.OrdinalIgnoreCase))
                            curFeat.IniRoot = v.Equals("root", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("Default", StringComparison.OrdinalIgnoreCase))
                            curFeat.DefaultEnabled = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase) || v.Equals("yes", StringComparison.OrdinalIgnoreCase);
                        else if (k.Equals("OnValue", StringComparison.OrdinalIgnoreCase) && !string.IsNullOrWhiteSpace(v) && v.Length <= 32)
                            curFeat.OnValue = v;
                        else if (k.Equals("OffValue", StringComparison.OrdinalIgnoreCase) && !string.IsNullOrWhiteSpace(v) && v.Length <= 32)
                            curFeat.OffValue = v;
                        else if (k.Equals("Live", StringComparison.OrdinalIgnoreCase))
                            curFeat.Live = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase) || v.Equals("yes", StringComparison.OrdinalIgnoreCase);
                    }
                }
                info.GameSkips = modBlocks != 1 || badIni || info.Name == null || info.Name.Length > 32 || info.Name.Contains("-") || info.DllName == null || new FileInfo(path).Length > 16384;
                foreach (var block in hotkeys) {
                    var hotkey = block.Key == 0 ? null : ManifestHotkey.Of(block.Value);
                    if (hotkey != null) info.Hotkeys.Add(hotkey);
                    else if (info.Ignored.Count < 16) info.Ignored.Add(block.Key == 0 ? "a [Hotkey] block too many, or with more on its first line" : "line " + block.Key + ": bad [Hotkey] block");
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            info.Category = info.Category ?? info.PageCategory;
            info.Features.RemoveAll(f => string.IsNullOrEmpty(f.Id) || string.IsNullOrEmpty(f.Section) || string.IsNullOrEmpty(f.Key));
            return info;
        }

        static bool IsTextFileName(string name) {
            return name.Length > 4 && name.IndexOfAny(new[] { '/', '\\', ':', '*', '?', '"', '<', '>', '|' }) < 0 && !name.Contains("..")
                && (name.EndsWith(".log", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".txt", StringComparison.OrdinalIgnoreCase));
        }

        // ---- tools: modules in Mods/Tools that are always loaded. One with [Feature] switches is shown, as a group with those switches.

        public const string ToolsDir = "Mods/Tools";

        // Every installed module with a manifest: its folder ("Mods/X"), full path, manifest and DLL.
        static IEnumerable<Tuple<string, string, ManifestInfo, string>> Manifests(string root, IEnumerable<string> groups) {
            foreach (string group in groups) {
                string dir = EngineLayout.At(root, group);
                if (!Directory.Exists(dir) || IsLink(dir)) continue;
                foreach (string sub in Directory.GetDirectories(dir).OrderBy(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)) {
                    string folder = Path.GetFileName(sub);
                    if (folder[0] == '.' || IsLink(sub)) continue;
                    var mf = ReadManifestInfo(sub);
                    string dll = mf.Exists ? FindModuleDll(sub, folder, mf.DllName) : null;
                    if (dll != null) yield return Tuple.Create(group + "/" + folder, sub, mf, dll);
                }
            }
        }

        // The tools with switches of their own: name, folder and what the player knows them as.
        internal static List<ModInfo> ShownTools(string root) {
            return Manifests(root, new[] { ToolsDir }).Where(m => m.Item3.Features.Count > 0 && !m.Item3.IsInternal).Select(m => new ModInfo {
                Name = m.Item3.Name ?? Path.GetFileName(m.Item2), Dir = m.Item1, Dll = Path.GetFileName(m.Item4), Hidden = true,
                DisplayName = m.Item3.DisplayName ?? m.Item3.Name ?? Path.GetFileName(m.Item2) }).ToList();
        }

        // The installed mods and tools that declare shortcuts ([Hotkey]), ours in the folder we ship them in first: of two folders with one
        // mod the game takes that one.
        internal static List<ModShortcuts> Shortcuts(string root) {
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            return Manifests(root, ModuleDirs.Concat(new[] { ToolsDir })).Where(m => !m.Item3.GameSkips && !IsRetired(m.Item3.Name, m.Item4))
                .OrderBy(m => { var known = ModCatalog.ShippedFind(m.Item3.Name); return known != null && ForgePath.Same(known.Dir, m.Item1) ? 0 : 1; })
                .Where(m => seen.Add(m.Item3.Name) && m.Item3.Hotkeys.Count > 0).Select(m => {
                    string ini = m.Item3.IniName ?? m.Item3.Name + ".ini";
                    return new ModShortcuts {
                        Name = m.Item3.Name, Title = m.Item3.Tab ?? m.Item3.Name, Keys = m.Item3.Hotkeys, AlwaysOn = m.Item3.Tool || m.Item3.IsInternal || m.Item1.StartsWith(ToolsDir + "/", StringComparison.OrdinalIgnoreCase),
                        IniPath = m.Item3.IniRoot ? SettingsStore.OwnIni(root, ini) : Path.Combine(m.Item2, ini)
                    };
                }).ToList();
        }

        // The log files of the installed modules, as their manifests name them, and how many of the newest lines a report takes.
        internal static List<KeyValuePair<string, int>> ModuleLogs(string root) {
            var list = new List<KeyValuePair<string, int>>();
            foreach (var m in Manifests(root, ModuleDirs.Concat(new[] { ToolsDir }))) {
                int lines = m.Item3.ReportLogLines > 0 ? m.Item3.ReportLogLines : 25;
                string log = m.Item3.LogName ?? Path.GetFileNameWithoutExtension(m.Item4) + ".log";
                if (!log.Equals("none", StringComparison.OrdinalIgnoreCase))
                    list.Add(new KeyValuePair<string, int>(m.Item3.LogRoot ? EngineLayout.At(root, log) : Path.Combine(m.Item2, log), lines));
                if (m.Item3.ReportFile != null) list.Add(new KeyValuePair<string, int>(EngineLayout.At(root, m.Item3.ReportFile), lines));
            }
            return list;
        }

        // Switches that were in Engine Fix before are in a module of their own now. What the player saved under the old name (a profile, a
        // pack, a place in the list, a nickname, an icon) still counts. null: this is not such a switch.
        internal static string BeforeMove(string name) {
            string[] part = (name ?? "").Split('/');
            return part.Length == 3 && part[0] == "Feature" && !ForgeNames.Main.Is(part[1]) ? "Feature/" + ForgeNames.Main.Name + "/" + part[2] : null;
        }

        Dictionary<string, string> ReadCustomPackMap() {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            string path = EngineLayout.At(Root, CustomPacksFile);
            if (!File.Exists(path) || IsLink(path)) return map;
            try {
                string text = File.ReadAllText(path, Encoding.UTF8);
                foreach (Match m in Regex.Matches(text, "\"((?:[^\"\\\\]|\\\\.)+)\"\\s*:\\s*\\[([^\\]]*)\\]")) {
                    string pack = Regex.Unescape(m.Groups[1].Value).Trim();
                    if (string.IsNullOrEmpty(pack)) continue;
                    foreach (Match item in Regex.Matches(m.Groups[2].Value, "\"((?:[^\"\\\\]|\\\\.)+)\"")) {
                        string mod = Regex.Unescape(item.Groups[1].Value).Trim();
                        if (!string.IsNullOrEmpty(mod)) map[mod] = pack;
                    }
                }
            } catch { }
            return map;
        }

        void WriteCustomPacks(Dictionary<string, List<string>> current) {
            var sb = new StringBuilder();
            sb.Line("{");
            var keys = current.Keys.Where(k => current[k].Count > 0).OrderBy(k => k, StringComparer.OrdinalIgnoreCase).ToList();
            for (int i = 0; i < keys.Count; i++) {
                string k = keys[i];
                var items = current[k].Select(x => "\"" + x.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"").ToArray();
                sb.Append("  \"").Append(k.Replace("\\", "\\\\").Replace("\"", "\\\"")).Append("\": [")
                  .Append(string.Join(", ", items)).Append("]").Line(i + 1 < keys.Count ? "," : "");
            }
            sb.Line("}");
            string path = EngineLayout.At(Root, CustomPacksFile);
            AtomicIo.WriteBytesAtomic(Root, path, new UTF8Encoding(false).GetBytes(sb.ToString()), CustomPacksFile + " is a link.");
        }

        Dictionary<string, List<string>> ReadCustomPacksGrouped() {
            var current = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            foreach (var kv in ReadCustomPackMap()) {
                List<string> list;
                if (!current.TryGetValue(kv.Value, out list)) { list = new List<string>(); current[kv.Value] = list; }
                if (!list.Any(x => x.Equals(kv.Key, StringComparison.OrdinalIgnoreCase))) list.Add(kv.Key);
            }
            return current;
        }

        public bool IsCustomPack(string packName) {
            if (string.IsNullOrWhiteSpace(packName)) return false;
            return ReadCustomPacksGrouped().ContainsKey(packName.Trim());
        }

        public void RegisterCustomPack(string packName, IEnumerable<string> modNames) {
            if (string.IsNullOrWhiteSpace(packName)) return;
            string cleanPack = CleanDisplayName(packName);
            if (string.IsNullOrEmpty(cleanPack)) return;
            var current = ReadCustomPacksGrouped();
            List<string> target;
            if (!current.TryGetValue(cleanPack, out target)) { target = new List<string>(); current[cleanPack] = target; }
            foreach (string mod in modNames) {
                if (string.IsNullOrWhiteSpace(mod)) continue;
                foreach (var list in current.Values) list.RemoveAll(x => x.Equals(mod, StringComparison.OrdinalIgnoreCase));
                target.Add(mod);
            }
            WriteCustomPacks(current);
        }

        public void SaveCustomPackExact(string oldPackName, string newPackName, IEnumerable<string> modNames) {
            string cleanPack = CleanDisplayName(newPackName);
            if (string.IsNullOrEmpty(cleanPack)) throw new IOException("Enter a name for the Mod Pack.");
            var chosen = (modNames ?? Enumerable.Empty<string>())
                .Where(m => !string.IsNullOrWhiteSpace(m))
                .Distinct(StringComparer.OrdinalIgnoreCase)
                .ToList();
            if (chosen.Count < 2) throw new IOException("Choose at least 2 mods to form a Mod Pack.");
            var current = ReadCustomPacksGrouped();
            if (!string.IsNullOrWhiteSpace(oldPackName)) current.Remove(oldPackName.Trim());
            current.Remove(cleanPack);
            foreach (string mod in chosen) {
                foreach (var list in current.Values) list.RemoveAll(x => x.Equals(mod, StringComparison.OrdinalIgnoreCase));
            }
            current[cleanPack] = chosen;
            WriteCustomPacks(current);
        }

        public void UngroupCustomPack(string packName) {
            if (string.IsNullOrWhiteSpace(packName)) return;
            var current = ReadCustomPacksGrouped();
            if (current.Remove(packName.Trim())) WriteCustomPacks(current);
        }

        static string FindModuleDll(string dir, string folder, string manifestDll) {
            if (!string.IsNullOrEmpty(manifestDll)) {
                string exact = Path.Combine(dir, manifestDll);
                if (File.Exists(exact)) return exact;
            }
            var dlls = new List<string>();
            foreach (string file in Directory.EnumerateFiles(dir)) {
                string name = Path.GetFileName(file);
                if (name.EndsWith(".dll", StringComparison.OrdinalIgnoreCase))
                    dlls.Add(file);
            }
            if (dlls.Count == 0) return null;
            dlls.Sort((a, b) => StringComparer.OrdinalIgnoreCase.Compare(Path.GetFileName(a), Path.GetFileName(b)));
            string direct = folder + ".dll";
            string prefixed = "Nioh3" + folder + ".dll";
            foreach (string file in dlls)
                if (string.Equals(Path.GetFileName(file), direct, StringComparison.OrdinalIgnoreCase)) return file;
            foreach (string file in dlls)
                if (string.Equals(Path.GetFileName(file), prefixed, StringComparison.OrdinalIgnoreCase)) return file;
            return dlls[0];
        }

        static string DecodeIniBytes(byte[] raw, out Encoding encoding) {
            return AtomicIo.DecodeBytes(raw, out encoding);
        }

        static byte[] EncodeIniText(string text, Encoding encoding) {
            return AtomicIo.EncodeText(text, encoding);
        }

        static bool ParseIniEnabled(string rawValue) {
            if (rawValue == null) return false;
            string s = rawValue.TrimStart();
            int i = 0;
            if (i < s.Length && (s[i] == '+' || s[i] == '-')) i++;
            int start = i;
            while (i < s.Length && s[i] >= '0' && s[i] <= '9') i++;
            if (i == start) return false;
            long num;
            if (!long.TryParse(s.Substring(0, i), out num)) return true;
            return num != 0;
        }

        // Is a shipped module switched on and loaded by the game that runs now from this folder?
        internal bool ModuleOn(string key) {
            var m = ModCatalog.ShippedFind(key);
            bool on;
            return m != null && (ReadEngineIniMods().TryGetValue(key, out on) ? on : m.DefaultOn);
        }
        internal static bool ModuleOnIn(string root, string key) {
            try { return new Library(root).ModuleOn(key); } catch (IOException) { return false; }
        }
        internal bool ModuleRuns(string key) {
            var m = ModCatalog.ShippedFind(key);
            if (!ModuleOn(key)) return false;
            string dll = EngineLayout.At(Root, m.Dir, m.Dll);
            return File.Exists(dll) && LiveBridge.IsGameRunning() && ForgePlatform.Game.Uses(Root, dll);
        }

        Dictionary<string, bool> ReadEngineIniMods() {
            var result = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
            string path = EngineLayout.At(Root, EngineIni);
            if (!File.Exists(path) || IsLink(path)) return result;
            try {
                Encoding enc;
                string text = DecodeIniBytes(File.ReadAllBytes(path), out enc);
                bool inMods = false;
                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    string line = rawLine.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[') {
                        int close = line.IndexOf(']');
                        if (close > 0) {
                            string sec = line.Substring(1, close - 1).Trim();
                            inMods = sec.Equals("Mods", StringComparison.OrdinalIgnoreCase);
                        }
                        continue;
                    }
                    if (!inMods) continue;
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string key = line.Substring(0, eq).Trim();
                    if (key.Length == 0 || result.ContainsKey(key)) continue;
                    result[key] = ParseIniEnabled(line.Substring(eq + 1));
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return result;
        }

        static string ReplaceIniLineValue(string line, string newValue) {
            int eq = line.IndexOf('=');
            if (eq < 0) return line;
            string prefix = line.Substring(0, eq + 1);
            string rest = line.Substring(eq + 1);
            int lead = 0;
            while (lead < rest.Length && (rest[lead] == ' ' || rest[lead] == '\t')) lead++;
            int comment = -1;
            for (int i = lead; i < rest.Length; i++) {
                if (rest[i] == ';' || rest[i] == '#') { comment = i; break; }
            }
            string tail = "";
            if (comment >= 0) {
                int ws = comment;
                while (ws > lead && (rest[ws - 1] == ' ' || rest[ws - 1] == '\t')) ws--;
                tail = rest.Substring(ws);
            }
            return prefix + rest.Substring(0, lead) + newValue + tail;
        }

        static string UpdateModsIniText(string text, string key, bool enabled, string nl) {
            string val = enabled ? "1" : "0";
            if (string.IsNullOrEmpty(text))
                return "[Mods]" + nl + key + "=" + val + nl;

            List<string> ends;
            var lines = IniFile.SplitLines(text, out ends);

            bool inMods = false;
            bool sawModsKey = false;
            bool sawBlankInMods = false;
            int modsHeader = -1;
            int modsInsertAt = -1;
            var matched = new List<int>();
            for (int i = 0; i < lines.Count; i++) {
                string trimmed = lines[i].Trim();
                if (trimmed.Length == 0) {
                    if (inMods) sawBlankInMods = true;
                    continue;
                }
                if (trimmed[0] == ';' || trimmed[0] == '#') {
                    if (inMods && !sawBlankInMods && !sawModsKey) modsInsertAt = i + 1;
                    continue;
                }
                if (trimmed[0] == '[') {
                    int close = trimmed.IndexOf(']');
                    if (close > 0) {
                        string sec = trimmed.Substring(1, close - 1).Trim();
                        bool isMods = sec.Equals("Mods", StringComparison.OrdinalIgnoreCase);
                        if (isMods && modsHeader < 0) {
                            modsHeader = i;
                            modsInsertAt = i + 1;
                            sawModsKey = false;
                            sawBlankInMods = false;
                        }
                        inMods = isMods;
                        continue;
                    }
                }
                if (!inMods) continue;
                sawModsKey = true;
                sawBlankInMods = false;
                modsInsertAt = i + 1;
                int eq = trimmed.IndexOf('=');
                if (eq > 0) {
                    string k = trimmed.Substring(0, eq).Trim();
                    if (k.Equals(key, StringComparison.OrdinalIgnoreCase)) matched.Add(i);
                }
            }

            if (matched.Count > 0) {
                foreach (int idx in matched)
                    lines[idx] = ReplaceIniLineValue(lines[idx], val);
            } else if (modsHeader >= 0) {
                lines.Insert(modsInsertAt, key + "=" + val);
                ends.Insert(modsInsertAt, nl);
            } else {
                if (lines.Count > 0 && lines[lines.Count - 1].Trim().Length > 0)
                    lines.Add("");
                lines.Add("[Mods]");
                lines.Add(key + "=" + val);
            }
            return IniFile.JoinLines(lines, ends, nl);
        }

        void WriteEngineIniMod(string key, bool enabled) {
            if (!IsValidModuleKey(key))
                throw new IOException("Choose a module with a valid name.");
            string path = EngineLayout.At(Root, EngineIni);
            if (Directory.Exists(path) || (File.Exists(path) && IsLink(path)))
                throw new IOException("Nioh3Engine.ini is a link. It was left alone.");
            Encoding encoding = new UTF8Encoding(false);
            string nl = "\r\n";
            string existing = "";
            if (File.Exists(path)) {
                existing = AtomicIo.DecodeBytes(File.ReadAllBytes(path), out encoding);
                if (existing.IndexOf("\r\n", StringComparison.Ordinal) >= 0) nl = "\r\n";
                else if (existing.IndexOf('\n') >= 0) nl = "\n";
            }
            string updated = UpdateModsIniText(existing, key, enabled, nl);
            byte[] payload = AtomicIo.EncodeText(updated, encoding);
            AtomicIo.WriteBytesAtomic(Root, path, payload, "Nioh3Engine.ini is a link. It was left alone.");
        }

        static void ValidatePlugin(string file) {
            if (file != Path.GetFileName(file) || file.IndexOfAny(ForgePath.BadNameChars) >= 0 ||
                !file.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) || file.Length <= 4 ||
                Regex.IsMatch(file, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])\.", RegexOptions.IgnoreCase))
                throw new IOException("Choose a plugin with a valid .dll filename.");
        }

        public static bool IsOverlayFileName(string name) {
            if (string.IsNullOrWhiteSpace(name)) return false;
            if (name != Path.GetFileName(name) || name.IndexOfAny(ForgePath.BadNameChars) >= 0) return false;
            if (name.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase)
                || name.Equals("d3d12.dll", StringComparison.OrdinalIgnoreCase)
                || name.Equals("ReShade64.dll", StringComparison.OrdinalIgnoreCase)
                || name.Equals("OptiScaler.dll", StringComparison.OrdinalIgnoreCase))
                return true;
            return (name.EndsWith(".addon", StringComparison.OrdinalIgnoreCase) && name.Length > 6)
                || (name.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase) && name.Length > 8);
        }

        static string OverlayDisplayName(string name, byte[] bytes) {
            if (name.EndsWith(".addon", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase))
                return "RenoDX — " + Path.GetFileNameWithoutExtension(name);
            if (bytes != null) {
                if (IndexOf(bytes, Ascii("OptiScaler")) >= 0) return "OptiScaler";
                if (IndexOf(bytes, Ascii("SpecialK")) >= 0 || IndexOf(bytes, Ascii("Special K")) >= 0) return "Special K";
                if (IndexOf(bytes, Ascii("reshade.me")) >= 0 || IndexOf(bytes, Ascii("crosire")) >= 0
                    || IndexOf(bytes, Ascii("ReShade64")) >= 0 || IndexOf(bytes, Utf16Le("ReShade")) >= 0)
                    return "ReShade";
                if (IndexOf(bytes, Ascii("dxvk")) >= 0 || IndexOf(bytes, Ascii("vkd3d")) >= 0) return "DXVK / VKD3D";
            }
            return Path.GetFileNameWithoutExtension(name);
        }

        string Inside(string name) {
            if (name.StartsWith(PluginPrefix, StringComparison.OrdinalIgnoreCase)) {
                string file = name.Substring(PluginPrefix.Length);
                ValidatePlugin(file);
                string dir = EngineLayout.At(Root, "plugins");
                string pfull = Path.GetFullPath(Path.Combine(dir, file));
                if (!string.Equals(Path.GetDirectoryName(pfull), dir, StringComparison.OrdinalIgnoreCase))
                    throw new IOException("The mod path leaves the plugins folder.");
                return pfull;
            }
            if (!IsOverlayFileName(name)) Validate(name);
            string full = Path.GetFullPath(EngineLayout.At(Root, name));
            if (!EngineLayout.Inside(Root, full))
                throw new IOException("The mod path leaves the game folder.");
            return full;
        }

        static void Regular(string file) {
            if (!File.Exists(file) || IsLink(file))
                throw new IOException("Choose a regular file. Links and folders are protected.");
        }

        // Of two copies the first is the one that is shown. The game loads X.asi, so that has to be it and not X.asi.shrine-off; Linux gives
        // the files in any order.
        static IEnumerable<string> InOrder(string folder) { return Directory.EnumerateFiles(folder).OrderBy(f => Path.GetFileName(f), StringComparer.OrdinalIgnoreCase); }

        public List<Mod> Read() {
            var mods = new SortedDictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            bool layout2 = HasLayout2();
            var customPacks = ReadCustomPackMap();
            foreach (var path in InOrder(Root)) {
                var name = Path.GetFileName(path);
                bool off = name.EndsWith(".asi" + Parked, StringComparison.OrdinalIgnoreCase);
                if (!off && !name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)) continue;
                if (off) name = name.Substring(0, name.Length - Parked.Length);
                // In Layout-2 (rewrite), Nioh3Engine.asi is the root host loader (like dinput8.dll), not a user mod card.
                if (layout2 && name.Equals(EngineAsi, StringComparison.OrdinalIgnoreCase)) continue;
                string raw = Path.GetFileName(path);
                Mod other;
                if (mods.TryGetValue(name, out other)) {
                    other.Conflict = true;
                    other.ClashWith = raw;
                    continue;
                }
                var info = new FileInfo(path);
                string cPack;
                customPacks.TryGetValue(name, out cPack);
                mods.Add(name, new Mod {
                    Name = name,
                    SourceFile = raw,
                    PackName = cPack,
                    PackId = !string.IsNullOrEmpty(cPack) ? PackSlug(cPack) : null,
                    Enabled = !off,
                    Bytes = info.Length,
                    Conflict = IsLink(path)
                });
            }
            // Graphics overlays (ReShade, OptiScaler, Special K, DXVK, RenoDX *.addon64) — active or parked .shrine-off
            foreach (var path in InOrder(Root)) {
                string raw = Path.GetFileName(path);
                bool off = raw.EndsWith(Parked, StringComparison.OrdinalIgnoreCase);
                string baseName = off ? raw.Substring(0, raw.Length - Parked.Length) : raw;
                if (!IsOverlayFileName(baseName)) continue;
                bool isAddon = baseName.EndsWith(".addon", StringComparison.OrdinalIgnoreCase)
                    || baseName.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase);
                byte[] sample = null;
                if (!isAddon && !IsLink(path)) {
                    try {
                        var fi = new FileInfo(path);
                        if (fi.Length == 0 || fi.Length > MaxBytes) continue;
                        sample = File.ReadAllBytes(path);
                        if (!IsKnownGraphicsProxy(sample)) continue;
                    } catch { continue; }
                }
                Mod other;
                if (mods.TryGetValue(baseName, out other)) {
                    other.Conflict = true;
                    other.ClashWith = raw;
                    continue;
                }
                string ovPack;
                customPacks.TryGetValue(baseName, out ovPack);
                mods.Add(baseName, new Mod {
                    Name = baseName,
                    SourceFile = raw,
                    DisplayName = OverlayDisplayName(baseName, sample),
                    PackName = ovPack,
                    PackId = !string.IsNullOrEmpty(ovPack) ? PackSlug(ovPack) : null,
                    Enabled = !off,
                    IsOverlay = true,
                    Bytes = new FileInfo(path).Length,
                    Conflict = IsLink(path)
                });
            }
            string plugins = EngineLayout.At(Root, "plugins");
            if (Directory.Exists(plugins) && !IsLink(plugins)) {
                foreach (var path in InOrder(plugins)) {
                    string raw = Path.GetFileName(path);
                    bool off = raw.EndsWith(".dll" + Parked, StringComparison.OrdinalIgnoreCase);
                    if (!off && !raw.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) continue;
                    string name = PluginPrefix + (off ? raw.Substring(0, raw.Length - Parked.Length) : raw);
                    Mod other;
                    if (mods.TryGetValue(name, out other)) {
                        other.Conflict = true;
                        other.ClashWith = PluginPrefix + raw;
                        continue;
                    }
                    string cPack;
                    customPacks.TryGetValue(name, out cPack);
                    mods.Add(name, new Mod {
                        Name = name, SourceFile = PluginPrefix + raw,
                        PackName = cPack, PackId = !string.IsNullOrEmpty(cPack) ? PackSlug(cPack) : null,
                        Enabled = !off, Bytes = new FileInfo(path).Length, Conflict = IsLink(path)
                    });
                }
            }
            if (layout2) {
                var activeManifests = Manifests(Root, new[] { ToolsDir }.Concat(ModuleDirs)).Where(m => !IsRetired(m.Item3.Name, m.Item4)).ToList();
                ModGroups.SetInstalled(activeManifests.Select(m => m.Item3.Groups));  // the tools first, as in the game
                SettingsCatalog.SetInstalledKeeps(activeManifests.SelectMany(m => {
                    string stem = Path.GetFileNameWithoutExtension(m.Item4 ?? "");
                    return m.Item3.ResetKeeps.Select(rk => new KeyValuePair<string, string>(stem, rk));
                }));
                var iniMods = ReadEngineIniMods();
                var seenKeys = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
                var installed = new List<ModInfo>();
                foreach (string group in ModuleDirs.Concat(new[] { ToolsDir })) {
                    string groupDir = EngineLayout.At(Root, group);
                    if (!Directory.Exists(groupDir) || IsLink(groupDir)) continue;
                    var subDirs = Directory.EnumerateDirectories(groupDir)
                        .OrderBy(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase);
                    foreach (string subDir in subDirs) {
                        string folder = Path.GetFileName(subDir);
                        if (string.IsNullOrEmpty(folder) || folder[0] == '.' || IsLink(subDir)) continue;
                        ManifestInfo mf = ReadManifestInfo(subDir);
                        foreach (string ig in mf.Ignored) {  // a key from a newer release: skipped, the mod and its settings stay
                            string what = group + "/" + folder + "/manifest.ini: " + ig;
                            lock (LoggedIgnored) if (!LoggedIgnored.Add(Root + "|" + what)) continue;
                            ActivityLog.Record(Root, "MANIFEST_KEY_IGNORED", what + " (not known to this Mod Forge version)");
                        }
                        string dllPath = FindModuleDll(subDir, folder, mf.DllName);
                        if (dllPath == null) continue;
                        string key = !string.IsNullOrEmpty(mf.Name) ? mf.Name : (IsValidModuleKey(folder) ? folder : null);
                        if (key == null) continue;
                        var known = ModCatalog.ShippedFind(key);  // what we shipped it with, for whatever its manifest does not say (missing, damaged or older)
                        bool tool = group == ToolsDir || mf.Tool || (known != null && known.Hidden);
                        if (mf.IsInternal || (tool && mf.Features.Count == 0) || IsRetired(key, dllPath)) continue;
                        // Hide stale unmanifested legacy UI/Menu DLLs (the in-game mod menu is a built-in engine feature, not a standalone mod card).
                        if (group.Equals("UI", StringComparison.OrdinalIgnoreCase)
                            && ForgeNames.Menu.Is(key)
                            && string.IsNullOrEmpty(mf.DisplayName)) continue;
                        string relDll = group + "/" + folder + "/" + Path.GetFileName(dllPath);
                        Mod existing;
                        if (seenKeys.TryGetValue(key, out existing)) {
                            if (tool) continue;
                            existing.Conflict = true;
                            existing.ClashWith = relDll;
                            continue;
                        }
                        string modName = group + "/" + key;
                        string mDisplay = mf.DisplayName;
                        if (string.IsNullOrEmpty(mDisplay) && known != null) mDisplay = known.DisplayName;
                        string modDesc = mf.Description;
                        if (string.IsNullOrEmpty(modDesc) && known != null) modDesc = known.Description;
                        bool defaultOn = mf.DefaultOn ?? (known == null || known.DefaultOn);
                        bool enabled;
                        if (tool) enabled = true;
                        else if (!iniMods.TryGetValue(key, out enabled)) enabled = defaultOn;
                        if (mf.Exists)
                            installed.Add(new ModInfo {
                                Name = key, Dll = Path.GetFileName(dllPath), Dir = group + "/" + folder, Hidden = tool, Order = mf.Order ?? (known != null ? known.Order : 10000),
                                DisplayName = mDisplay ?? "", Description = modDesc ?? "", Category = mf.Category ?? "",
                                ReportArea = mf.ReportArea ?? (known != null ? known.ReportArea : ""), IniPollMs = mf.IniPollMs ?? (known != null ? known.IniPollMs : 0),
                                ProfileGroup = mf.ProfileGroup ?? (known != null ? known.ProfileGroup : ""), DefaultOn = defaultOn
                            });
                        string packName = null;
                        string packId = null;
                        string subPackId = null;
                        string subPackName = null;
                        string customP;
                        if (customPacks.TryGetValue(modName, out customP)) {
                            packName = customP;
                            packId = PackSlug(customP);
                        } else {
                            packName = ModCatalog.DefaultPackOf(key) ?? mf.PackHint ?? (tool ? mDisplay ?? key : null);  // a tool is a group of its own switches
                            if (!string.IsNullOrEmpty(packName)) packId = PackSlug(packName);
                            subPackName = mf.Category ?? (known != null && known.Category != "" ? known.Category : null);
                            subPackName = GroupIn(packName, subPackName);
                            if (subPackName != null) subPackId = ModGroups.Current.IdOf(subPackName);
                        }
                        var mod = new Mod {
                            Name = modName,
                            SourceFile = relDll,
                            DisplayName = mDisplay,
                            Description = modDesc,
                            ModuleKey = key,
                            PackId = packId,
                            PackName = packName,
                            SubPackId = subPackId,
                            SubPackName = subPackName,
                            Enabled = enabled,
                            Card = tool ? null : mf.Card,
                            PageOrder = mf.PageOrder ?? int.MaxValue,
                            LiveSwitch = mf.LiveToggle,
                            OptIn = !defaultOn,
                            Requires = ModDeps.RequiresFor(key, mf.Exists, mf.Requires),
                            Combos = ModDeps.CombosFor(key, mf.Exists, mf.ComboValues.Select(cv => ModDeps.ParseCombo(key, cv))),
                            Bytes = new FileInfo(dllPath).Length,
                            Conflict = IsLink(dllPath)
                        };
                        if (!tool) {
                            seenKeys[key] = mod;
                            mods[modName] = mod;
                        }

                        // Manifest-declared built-in [Feature] toggles hosted inside this module (e.g. EngineFix QoL/HUD features)
                        if (mf.Features.Count > 0) {
                            var iniCache = new Dictionary<string, Dictionary<string, Dictionary<string, string>>>(StringComparer.OrdinalIgnoreCase);
                            foreach (var feat in mf.Features) {
                                string fName = "Feature/" + key + "/" + feat.Id;
                                if (mods.ContainsKey(fName)) continue;
                                string iniFile = !string.IsNullOrEmpty(feat.IniName)
                                    ? feat.IniName
                                    : (!string.IsNullOrEmpty(mf.IniName) ? mf.IniName : (key + ".ini"));
                                bool iniInRoot = !string.IsNullOrEmpty(feat.IniName) ? feat.IniRoot : mf.IniRoot;
                                string fIniPath = iniInRoot ? SettingsStore.OwnIni(Root, iniFile) : Path.Combine(subDir, iniFile);
                                Dictionary<string, Dictionary<string, string>> parsedIni;
                                if (!iniCache.TryGetValue(fIniPath, out parsedIni)) {
                                    parsedIni = IniFile.Read(fIniPath);
                                    iniCache[fIniPath] = parsedIni;
                                }
                                bool fEnabled = FeatureEnabledIn(parsedIni, fIniPath, feat.Section, feat.Key, feat.OnValue, feat.OffValue, feat.DefaultEnabled);

                                string fPackName = null;
                                string fPackId = null;
                                string fSubPackName = null;
                                string fSubPackId = null;
                                string fCustomPack;
                                if (customPacks.TryGetValue(fName, out fCustomPack) || customPacks.TryGetValue(BeforeMove(fName) ?? fName, out fCustomPack)) {
                                    fPackName = fCustomPack;
                                    fPackId = PackSlug(fCustomPack);
                                } else {
                                    fPackName = ModCatalog.DefaultPackOf(key + "/" + feat.Id) ?? feat.PackHint ?? packName;
                                    fPackId = !string.IsNullOrEmpty(fPackName) ? PackSlug(fPackName) : null;
                                    fSubPackName = feat.Category != null ? GroupIn(fPackName, feat.Category) : subPackName;
                                    fSubPackId = fSubPackName != null ? ModGroups.Current.IdOf(fSubPackName) : null;
                                }
                                mods[fName] = new Mod {
                                    Name = fName,
                                    SourceFile = relDll,
                                    DisplayName = !string.IsNullOrEmpty(feat.DisplayName) ? feat.DisplayName : feat.Id,
                                    Description = feat.Description,
                                    PackId = fPackId,
                                    PackName = fPackName,
                                    SubPackId = fSubPackId,
                                    SubPackName = fSubPackName,
                                    Enabled = fEnabled,
                                    IsFeature = true,
                                    ParentModuleKey = key,
                                    ParentModuleName = modName,
                                    ParentTitle = mDisplay ?? key,
                                    ParentEnabled = enabled,
                                    FeatureIniPath = fIniPath,
                                    FeatureSection = feat.Section,
                                    FeatureKey = feat.Key,
                                    FeatureOnValue = feat.OnValue ?? "1",
                                    FeatureOffValue = feat.OffValue ?? "0",
                                    FeatureDefault = feat.DefaultEnabled,
                                    FeatureLive = feat.Live,
                                    Bytes = 0,
                                    Conflict = File.Exists(fIniPath) && IsLink(fIniPath)
                                };
                            }
                        }
                    }
                }
                ModCatalog.SetInstalled(installed);
            }
            // Managed outfit / skin mods (shrine-skins/<slug>/, Yumia RDB + loose .g1m/.g1t)
            var outfits = RdbSkins.ReadAll(Root);
            OutfitOrigin.Fill(Root, outfits);
            foreach (var sk in outfits) {
                string sName = RdbSkins.SkinPrefix + sk.Slug;
                if (mods.ContainsKey(sName)) continue;
                string cPack;
                if (!customPacks.TryGetValue(sName, out cPack)) cPack = OutfitPack;  // outfits group by themselves; a pack the player made wins
                bool kept = sk.Kind == OutfitOrigin.KeptKind;
                var heading = cPack == OutfitPack ? OutfitOrigin.HeadingOf(sk.Game) : null;
                string meta = kept ? "Kept as downloaded" : sk.AssetCount + (sk.AssetCount == 1 ? " asset" : " assets")
                    + (sk.Kind == "yumia" ? " · RDB" : " · Loose→RDB")
                    + (string.IsNullOrWhiteSpace(sk.Description) ? "" : (" · " + sk.Description));
                mods[sName] = new Mod {
                    Name = sName,
                    SourceFile = RdbSkins.SkinsFolder + "/" + sk.Slug,
                    DisplayName = sk.DisplayName,
                    PackName = cPack,
                    PackId = !string.IsNullOrEmpty(cPack) ? PackSlug(cPack) : null,
                    SubPackId = heading != null ? heading.Id : null,
                    SubPackName = heading != null ? heading.Name : null,
                    Enabled = sk.Enabled && !kept,
                    WhyOff = kept ? OutfitOrigin.WhyKept : null,
                    IsSkin = true,
                    SkinMeta = meta,
                    Bytes = sk.Bytes
                };
            }
            // Managed audio bank mods (<game>/mods/<Folder>/*.srsa|.srst, interoperable with LooseFileLoader & Nioh3AudioModManager)
            foreach (var au in AudioMods.ReadAll(Root)) {
                string aName = AudioMods.AudioPrefix + au.Folder;
                if (mods.ContainsKey(aName)) continue;
                string cPack;
                customPacks.TryGetValue(aName, out cPack);
                mods[aName] = new Mod {
                    Name = aName,
                    SourceFile = AudioMods.ModsFolder + "/" + au.Folder,
                    DisplayName = au.DisplayName,
                    Description = au.Description,
                    PackName = cPack,
                    PackId = !string.IsNullOrEmpty(cPack) ? PackSlug(cPack) : null,
                    Enabled = au.Enabled,
                    IsAudio = true,
                    AudioMeta = AudioMods.BuildMetaLine(au),
                    Bytes = au.Bytes
                };
            }
            return mods.Values.ToList();
        }

        // A built-in [Feature]'s on/off state from its ini key (absent = the manifest Default).
        static bool FeatureEnabledIn(Dictionary<string, Dictionary<string, string>> parsedIni, string iniPath, string section, string key,
            string onValue, string offValue, bool defaultEnabled) {
            bool fEnabled = defaultEnabled;
            Dictionary<string, string> secVals;
            string rawVal;
            if (parsedIni != null && parsedIni.TryGetValue(section, out secVals) && secVals.TryGetValue(key, out rawVal)) {
                bool customVals = !string.Equals(onValue, "1", StringComparison.Ordinal) ||
                                  !string.Equals(offValue, "0", StringComparison.Ordinal);
                if (customVals) {
                    string clean = (rawVal ?? "").Split(';', '#')[0].Trim();
                    fEnabled = clean.Length > 0 && !clean.Equals(offValue, StringComparison.OrdinalIgnoreCase);
                } else {
                    fEnabled = ParseIniEnabled(rawVal);
                }
            }
            // audit M13: two keys can set the same level and the stronger one wins, so the feature is on while either one says so.
            return fEnabled || TwinIsOn(parsedIni, iniPath, section, key);
        }

        // The same setting in other words (SettingsCatalog "twin"): its value for this one, from the choices of both.
        static IniEdit TwinEdit(string iniPath, string section, string key, string value) {
            string stem = Path.GetFileNameWithoutExtension(iniPath ?? "");
            var twin = SettingsCatalog.TwinOf(stem, section, key);
            if (twin == null) return null;
            string[] mine = SettingsCatalog.Row(stem, section, key).Text("choices").Split('|'), its = twin.Text("choices").Split('|');
            int at = Array.IndexOf(mine, (value ?? "").Trim());
            return at < 0 ? null : new IniEdit { Section = twin.Text("section"), Key = twin.Text("key"), Value = its[at] };
        }

        // The twin says that the setting is on: its value lies beyond its first choice, on the side of the others. 0 or less says nothing.
        static bool TwinIsOn(Dictionary<string, Dictionary<string, string>> parsedIni, string iniPath, string section, string key) {
            var twin = SettingsCatalog.TwinOf(Path.GetFileNameWithoutExtension(iniPath ?? ""), section, key);
            Dictionary<string, string> sec;
            string raw;
            if (twin == null || parsedIni == null || !parsedIni.TryGetValue(twin.Text("section"), out sec) || !sec.TryGetValue(twin.Text("key"), out raw)) return false;
            int[] its = twin.Text("choices").Split('|').Select(c => int.Parse(c, System.Globalization.CultureInfo.InvariantCulture)).ToArray();
            int now;
            if (!int.TryParse((raw ?? "").Split(';', '#')[0].Trim(), System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out now) || now <= 0) return false;
            return Math.Sign(now - its[0]) == Math.Sign(its[its.Length - 1] - its[0]);
        }

        // Audit M14: the list a click acts on may be stale (the in-game menu or Mods page changed the ini since it was read).
        // Re-read the real on/off state from disk right before a toggle so the click always flips what is there now.
        public void RefreshState(Mod mod) {
            if (mod == null || mod.Conflict) return;
            try {
                if (mod.IsFeature) {
                    if (string.IsNullOrWhiteSpace(mod.FeatureIniPath) || string.IsNullOrWhiteSpace(mod.FeatureSection)
                        || string.IsNullOrWhiteSpace(mod.FeatureKey) || IsLink(mod.FeatureIniPath)) return;
                    mod.Enabled = FeatureEnabledIn(IniFile.Read(mod.FeatureIniPath), mod.FeatureIniPath, mod.FeatureSection, mod.FeatureKey,
                        mod.FeatureOnValue ?? "1", mod.FeatureOffValue ?? "0", mod.FeatureDefault);
                } else if (mod.IsModule && IsValidModuleKey(mod.ModuleKey)) {
                    bool on;
                    mod.Enabled = ReadEngineIniMods().TryGetValue(mod.ModuleKey, out on) ? on : !mod.OptIn;
                } else if (mod.IsSkin) {  // another outfit on the same armor may have turned it off
                    var now = RdbSkins.LoadSkin(Root, RdbSkins.TryParseSlug(mod.Name));
                    if (now != null) mod.Enabled = now.Enabled;
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }

        public bool Toggle(Mod mod) {
            if (mod == null) throw new IOException("Choose a mod.");
            // report #304 + B5: clear the last click's dependency notes first. The early return below (already changed in game)
            // skips ApplyRequires, and the UI must not show the previous toggle's "X turned on/off" lines for this click.
            LastDepChanges = new List<string>();
            // A click asks for the opposite of what the player saw. If the file already holds that (changed in game since the
            // list was read), there is nothing to write; this also keeps TogglePack's cached compare from flipping it back.
            bool seen = mod.Enabled;
            RefreshState(mod);
            if (mod.Enabled != seen) return mod.Enabled;
            if (mod.IsFeature) {
                if (mod.Conflict) throw new IOException("Resolve the conflict in the game folder.");
                if (string.IsNullOrWhiteSpace(mod.FeatureIniPath) || string.IsNullOrWhiteSpace(mod.FeatureSection) || string.IsNullOrWhiteSpace(mod.FeatureKey))
                    throw new IOException("Built-in feature is missing its config mapping.");
                bool next = !mod.Enabled;
                string writeVal = next
                    ? (string.IsNullOrEmpty(mod.FeatureOnValue) ? "1" : mod.FeatureOnValue)
                    : (string.IsNullOrEmpty(mod.FeatureOffValue) ? "0" : mod.FeatureOffValue);
                var featEdits = new List<IniEdit> {
                    new IniEdit { Section = mod.FeatureSection, Key = mod.FeatureKey, Value = writeVal }
                };
                var twin = TwinEdit(mod.FeatureIniPath, mod.FeatureSection, mod.FeatureKey, writeVal);
                if (twin != null) featEdits.Add(twin);
                IniFile.WriteAtomic(Root, mod.FeatureIniPath, featEdits);
                if (mod.FeatureLive && LiveBridge.IsGameRunning()) {
                    try { LiveBridge.TrySignalEvent(); } catch { }
                    try { LiveBridge.WriteTriggerFile(Root, mod.FeatureIniPath, mod.FeatureSection, mod.FeatureKey); } catch { }
                }
                return next;
            }
            if (mod.IsAudio || AudioMods.IsAudioModName(mod.Name)) {
                string folder = AudioMods.TryParseFolder(mod.Name);
                if (string.IsNullOrEmpty(folder)) throw new IOException("Choose an audio mod with a valid name.");
                return AudioMods.ToggleAudioMod(Root, folder);
            }
            if (mod.IsSkin || RdbSkins.IsSkinModName(mod.Name)) {
                string slug = RdbSkins.TryParseSlug(mod.Name);
                if (string.IsNullOrEmpty(slug)) throw new IOException("Choose a skin with a valid name.");
                List<string> covered;
                bool lit = RdbSkins.ToggleSkin(Root, slug, out covered);
                LastDepChanges = covered.Select(n => n + " turned off (same armor)").ToList();
                return lit;
            }
            if (mod.IsModule || HasModulePrefix(mod.Name)) {
                string key = mod.IsModule ? mod.ModuleKey : null;
                if (string.IsNullOrEmpty(key) && !TryParseModuleName(mod.Name, out key))
                    throw new IOException("Choose a module with a valid name.");
                if (!IsValidModuleKey(key))
                    throw new IOException("Choose a module with a valid name.");
                if (mod.Conflict)
                    throw new IOException("Resolve the conflict in the game folder.");
                bool next = !mod.Enabled;
                SetModuleRaw(key, next);
                // report #304: on = what it needs comes on too; off = what needs it goes off too (the UI asked first)
                LastDepChanges = ApplyRequires(key, next);
                return next;
            }
            string active = Inside(mod.Name), parked = active + Parked;
            string source = mod.Enabled ? active : parked, dest = mod.Enabled ? parked : active;
            Regular(source);
            if (File.Exists(dest) || Directory.Exists(dest))
                throw new IOException("Both filenames are occupied. Resolve the conflict in the game folder.");
            File.Move(source, dest);
            return !mod.Enabled;
        }

        // What "Disable / Enable all mods" switches. Outfits stay as they are while the game runs: it has their files open.
        public List<Mod> BulkMods() {
            bool runs = LiveBridge.IsGameRunning();
            return Read().Where(m => m.CanSwitch && !(runs && m.IsSkin)).ToList();
        }

        // The pack switch follows the same Requires rules as one switch (report #304): every member is set first, then each
        // module's requirements (on) or dependents (off) follow, also outside the pack. LastDepChanges lists those extras.
        public int TogglePack(IEnumerable<Mod> packMods, bool targetEnabled) {
            int changed = 0;
            var deps = new List<string>();
            if (packMods == null) { LastDepChanges = deps; return 0; }
            var list = packMods.Where(m => m != null && m.CanSwitch).ToList();
            // before anything else in the pack is switched
            if (list.Any(m => m.IsSkin && m.Enabled != targetEnabled) && LiveBridge.IsGameRunning()) throw new IOException("Close Nioh 3 before toggling outfit/skin mods.");
            var keys = new List<string>();
            foreach (var mod in list) {
                if (mod.IsModule) {
                    if (targetEnabled && mod.OptIn) continue;  // B11: opt-in only (off turns it off)
                    keys.Add(mod.ModuleKey);
                    if (SetModuleRaw(mod.ModuleKey, targetEnabled)) changed++;
                } else if (mod.Enabled != targetEnabled) {
                    Toggle(mod);
                    deps.AddRange(LastDepChanges);
                    changed++;
                }
            }
            foreach (string k in keys)
                foreach (string d in ApplyRequires(k, targetEnabled))
                    if (!deps.Contains(d)) deps.Add(d);
            LastDepChanges = deps;
            return changed;
        }

        public bool LooksLikeMultiModPack(string path) {
            string owned = null;
            try { return MultiModPackRoot(path, out owned) != null; }
            catch { return false; }
            finally { if (owned != null) DeleteCreated(owned); }
        }

        // `escaping` gets the names in a zip that lead out of it; they are never unpacked.
        string MultiModPackRoot(string path, out string owned, List<string> escaping = null) {
            owned = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            string dir = path;
            if (File.Exists(path) && path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) && !IsLink(path)) {
                owned = Path.Combine(Path.GetTempPath(), "shrine-modpack-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(owned);
                ExtractZip(path, owned, escaping);
                dir = owned;
            } else if (!Directory.Exists(path) || IsLink(path)) {
                return null;
            }
            if (FolderHasMultiModPack(dir)) return dir;
            string[] subs = Directory.GetDirectories(dir).Where(s => !SameName(Path.GetFileName(s), "__MACOSX")).ToArray();
            if (subs.Length == 1 && !IsLink(subs[0]) && FolderHasMultiModPack(subs[0])) return subs[0];
            return null;
        }

        static bool FolderHasMultiModPack(string dir) {
            var asis = ForgePath.Files(dir, "*.asi").Where(f => !IsLink(f)).ToArray();
            if (asis.Length >= 2) return true;
            if (asis.Length >= 1 && (File.Exists(Path.Combine(dir, "pack.ini")) || File.Exists(Path.Combine(dir, "modpack.ini"))))
                return true;
            return asis.Length == 0 && HasFolderPerMod(dir);
        }

        static string ReadPackDisplayName(string dir, string sourcePath) {
            foreach (string mf in new[] { "pack.ini", "modpack.ini" }) {
                string p = Path.Combine(dir, mf);
                if (!File.Exists(p) || IsLink(p)) continue;
                try {
                    foreach (string raw in File.ReadAllLines(p)) {
                        string line = raw.Trim();
                        int eq = line.IndexOf('=');
                        if (eq <= 0) continue;
                        string k = line.Substring(0, eq).Trim();
                        if (k.Equals("Name", StringComparison.OrdinalIgnoreCase) || k.Equals("DisplayName", StringComparison.OrdinalIgnoreCase)) {
                            string v = CleanDisplayName(line.Substring(eq + 1).Trim());
                            if (!string.IsNullOrEmpty(v)) return v;
                        }
                    }
                } catch { }
            }
            string rawName = Path.GetFileNameWithoutExtension(sourcePath.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
            return CleanDisplayName(rawName) ?? "Mod Pack";
        }

        public string ImportModPack(string path) { int mods; return ImportModPack(path, out mods); }
        public string ImportModPack(string path, out int mods) {
            mods = 0;
            string owned = null;
            var escaping = new List<string>();
            string pack = MultiModPackRoot(path, out owned, escaping);
            try {
                if (pack == null) throw new IOException("That folder or zip is not a multi-mod pack.");
                string packName = ReadPackDisplayName(pack, path);
                var names = PackNames(pack);
                var linked = names.Where(n => n.EndsWith(".asi", StringComparison.OrdinalIgnoreCase) && IsLink(Path.Combine(pack, ForgePath.Native(n)))).ToList();
                var split = PackSplit.Of(names.Where(n => !SameName(n, "pack.ini") && !SameName(n, "modpack.ini")).Except(linked));
                split.Nobody.AddRange(linked);
                string top = owned ?? Path.GetFullPath(path);
                int outside = ForgePath.Same(top, pack) ? 0 : PackNames(top).Count - names.Count;  // beside the pack's folder
                foreach (string asi in split.Mods) Validate(ForgePath.Name(asi));
                var imported = new List<string>();
                var j = new MirrorJournal();
                string files;
                try {
                    foreach (string asi in split.Mods) {
                        string active = Inside(ForgePath.Name(asi)), parked = active + Parked;
                        if (!File.Exists(active) && !File.Exists(parked)) {
                            byte[] bytes = File.ReadAllBytes(Path.Combine(pack, ForgePath.Native(asi)));
                            if (bytes.Length == 0 || bytes.Length > MaxBytes) continue;
                            WriteNew(parked, bytes);
                            j.Created.Add(parked);
                        }
                        imported.Add(asi);
                    }
                    if (imported.Count == 0) throw new IOException("No valid .asi mods found in that mod pack.");
                    j.Remember(EngineLayout.At(Root, PackFilesFile));
                    files = PlacePackFiles(pack, split, imported, outside, escaping, j);
                    RegisterCustomPack(packName, imported.Select(ForgePath.Name));
                } catch {
                    j.Rollback();
                    throw;
                }
                mods = imported.Count;
                return "Imported Mod Pack \"" + packName + "\" (" + Count(mods, "mod") + ", starts Off" + files;
            } finally {
                if (owned != null) DeleteCreated(owned);
            }
        }

        public string CompanionConfigPath(Mod mod) {
            if (mod == null || string.IsNullOrEmpty(mod.Name) || mod.IsModule || HasModulePrefix(mod.Name)) return null;
            try {
                if (mod.IsOverlay) {
                    string tool = ForgeNames.Texts("graphicsInis").FirstOrDefault(t => t.Equals(mod.DisplayName, StringComparison.OrdinalIgnoreCase));
                    string its = tool != null ? EngineLayout.At(Root, tool + ".ini") : null;
                    return its != null && File.Exists(its) && !IsLink(its) ? its : null;
                }
                if (mod.Name.StartsWith(PluginPrefix, StringComparison.OrdinalIgnoreCase)) {
                    string rel = mod.Name.Substring(PluginPrefix.Length);
                    string ini = EngineLayout.At(Root, "plugins", Path.GetFileNameWithoutExtension(rel) + ".ini");
                    if (File.Exists(ini) && !IsLink(ini)) return ini;
                    return null;
                }
                string rootIni = EngineLayout.At(Root, Path.GetFileNameWithoutExtension(mod.Name) + ".ini");
                if (File.Exists(rootIni) && !IsLink(rootIni)) return rootIni;
            } catch { }
            return null;
        }

        public sealed class DisarmedAtStartInfo {
            public string IniPath;
            public string IniName;
            public string Section;
            public string HotkeyLabel;
        }

        public DisarmedAtStartInfo ReadDisarmedAtStart(Mod mod) {
            if (mod == null || mod.IsModule || mod.IsOverlay) return null;
            string iniPath = CompanionConfigPath(mod);
            return ReadDisarmedAtStartFromIni(iniPath);
        }

        public static DisarmedAtStartInfo ReadDisarmedAtStartFromIni(string iniPath) {
            if (string.IsNullOrEmpty(iniPath) || !File.Exists(iniPath) || IsLink(iniPath)) return null;
            try {
                string[] lines = File.ReadAllLines(iniPath);
                string curSection = "";
                bool sawEnabledKey = false;
                bool enabledAtStart = false;
                bool sawItsSection = false;
                string targetSection = null;
                var known = ForgeNames.Part("startsOff");  // a mod whose ini starts it off without saying so
                int hotkeyVk = known.Number("vk");
                bool sawHotkey = false;

                foreach (string raw in lines) {
                    string s = raw.Trim();
                    if (s.Length == 0) continue;
                    bool commented = s.StartsWith(";") || s.StartsWith("#");
                    string inner = commented ? s.TrimStart(';', '#', ' ', '\t') : s;
                    if (!commented && inner.StartsWith("[") && inner.EndsWith("]")) {
                        curSection = inner.Substring(1, inner.Length - 2).Trim();
                        if (curSection.Equals(known.Text("section"), StringComparison.OrdinalIgnoreCase))
                            sawItsSection = true;
                        continue;
                    }
                    int eq = inner.IndexOf('=');
                    if (eq <= 0) continue;
                    string k = inner.Substring(0, eq).Trim();
                    string v = inner.Substring(eq + 1).Trim();
                    int cmt = v.IndexOfAny(new[] { ';', '#' });
                    if (cmt >= 0) v = v.Substring(0, cmt).Trim();

                    if (k.Equals("enabled_at_start", StringComparison.OrdinalIgnoreCase)) {
                        if (!commented) {
                            sawEnabledKey = true;
                            targetSection = curSection;
                            enabledAtStart = v == "1" || v.Equals("true", StringComparison.OrdinalIgnoreCase) || v.Equals("yes", StringComparison.OrdinalIgnoreCase);
                        } else if (!sawEnabledKey) {
                            sawEnabledKey = true;
                            targetSection = curSection;
                            enabledAtStart = false;
                        }
                    } else if (k.Equals("hotkey_vk", StringComparison.OrdinalIgnoreCase)) {
                        int parsed;
                        if (int.TryParse(v, out parsed)) {
                            if (!commented || !sawHotkey) {
                                hotkeyVk = parsed;
                                sawHotkey = true;
                            }
                        }
                    }
                }

                bool isItsIni = Path.GetFileName(iniPath).Equals(known.Text("ini"), StringComparison.OrdinalIgnoreCase);
                if (!sawEnabledKey && !(isItsIni && sawItsSection)) return null;
                if (enabledAtStart) return null;
                // it is on from the start when hotkey_vk=0
                if (sawItsSection && hotkeyVk == 0) return null;

                string hkLabel = hotkeyVk > 0 ? KeyMap.VkToDisplay(hotkeyVk) : "its hotkey";
                return new DisarmedAtStartInfo {
                    IniPath = iniPath,
                    IniName = Path.GetFileName(iniPath),
                    Section = string.IsNullOrEmpty(targetSection) ? (sawItsSection ? known.Text("section") : "") : targetSection,
                    HotkeyLabel = hkLabel
                };
            } catch {
                return null;
            }
        }

        public static void EnableModAtStart(string root, string iniPath, string section) {
            if (string.IsNullOrEmpty(iniPath) || !File.Exists(iniPath) || IsLink(iniPath))
                throw new IOException("Config file not found.");
            Encoding encoding;
            string text = AtomicIo.DecodeBytes(File.ReadAllBytes(iniPath), out encoding);
            string nl = text.IndexOf("\r\n", StringComparison.Ordinal) >= 0 || text.IndexOf('\n') < 0 ? "\r\n" : "\n";
            List<string> ends;
            var lines = IniFile.SplitLines(text, out ends);
            var outLines = new List<string>(lines.Count + 2);
            string curSection = "";
            bool replaced = false;
            int sectionInsertIdx = -1;

            foreach (string raw in lines) {
                string s = raw.Trim();
                bool commented = s.StartsWith(";") || s.StartsWith("#");
                string inner = commented ? s.TrimStart(';', '#', ' ', '\t') : s;
                if (!commented && inner.StartsWith("[") && inner.EndsWith("]")) {
                    curSection = inner.Substring(1, inner.Length - 2).Trim();
                    outLines.Add(raw);
                    if (!string.IsNullOrEmpty(section) && curSection.Equals(section, StringComparison.OrdinalIgnoreCase))
                        sectionInsertIdx = outLines.Count;
                    continue;
                }
                int eq = inner.IndexOf('=');
                if (eq > 0 && !replaced) {
                    string k = inner.Substring(0, eq).Trim();
                    bool sectionMatch = string.IsNullOrEmpty(section) || curSection.Equals(section, StringComparison.OrdinalIgnoreCase);
                    if (sectionMatch && k.Equals("enabled_at_start", StringComparison.OrdinalIgnoreCase)) {
                        outLines.Add(commented ? "enabled_at_start=1" : IniFile.ReplaceLineValue(raw, "1"));
                        replaced = true;
                        continue;
                    }
                }
                outLines.Add(raw);
            }
            if (!replaced) {
                if (sectionInsertIdx >= 0) {
                    outLines.Insert(sectionInsertIdx, "enabled_at_start=1");
                    ends.Insert(sectionInsertIdx, nl);
                } else {
                    if (!string.IsNullOrEmpty(section)) outLines.Add("[" + section + "]");
                    outLines.Add("enabled_at_start=1");
                }
            }
            AtomicIo.WriteBytesAtomic(root, iniPath, AtomicIo.EncodeText(IniFile.JoinLines(outLines, ends, nl), encoding), Path.GetFileName(iniPath) + " is a link.");
        }

        public bool LooksLikeSkinPack(string path) {
            return RdbSkins.LooksLikeSkinPack(path);
        }

        public SkinImportResult ImportSkinPack(string path) {
            return RdbSkins.ImportSkin(Root, path);
        }

        // Safely removes a mod's binary file(s) from the game folder (never touches links, Nioh3.exe, or dinput8.dll).
        // The combos a player recorded or got from others (Combo Trials). They stay when the mod is deleted: a later install finds them again.
        internal const string TrialsFolder = "trials";
        static void DeleteModFolder(string dir) {
            string own = Path.Combine(dir, TrialsFolder);
            if (!Directory.Exists(own) || !Directory.EnumerateFileSystemEntries(own).Any()) { Directory.Delete(dir, true); return; }
            foreach (string d in Directory.GetDirectories(dir)) if (!string.Equals(Path.GetFileName(d), TrialsFolder, StringComparison.OrdinalIgnoreCase)) Directory.Delete(d, true);
            foreach (string f in Directory.GetFiles(dir)) File.Delete(f);
        }
        // Companion .ini configs are preserved unless deleteConfig=true.
        public List<string> Delete(Mod mod, bool deleteConfig) {
            if (mod == null || string.IsNullOrWhiteSpace(mod.Name))
                throw new IOException("Choose a mod to delete.");
            if (mod.IsFeature)
                throw new IOException("Built-in features live inside " + (mod.ParentModuleName ?? "their host module") + " and cannot be deleted separately — toggle it Off instead.");
            if (mod.IsAudio || AudioMods.IsAudioModName(mod.Name)) {
                string folder = AudioMods.TryParseFolder(mod.Name);
                if (string.IsNullOrEmpty(folder)) throw new IOException("Choose an audio mod with a valid name.");
                return AudioMods.DeleteAudioMod(Root, folder);
            }
            if (mod.IsSkin || RdbSkins.IsSkinModName(mod.Name)) {
                string slug = RdbSkins.TryParseSlug(mod.Name);
                if (string.IsNullOrEmpty(slug)) throw new IOException("Choose a skin with a valid name.");
                return RdbSkins.DeleteSkin(Root, slug);
            }
            var removed = new List<string>();
            if (mod.IsModule || HasModulePrefix(mod.Name)) {
                string key = mod.IsModule ? mod.ModuleKey : null;
                if (string.IsNullOrEmpty(key) && !TryParseModuleName(mod.Name, out key))
                    throw new IOException("Choose a module with a valid name.");
                if (string.IsNullOrWhiteSpace(mod.SourceFile))
                    throw new IOException("Could not locate module folder.");
                string dllFull = Path.GetFullPath(EngineLayout.At(Root, mod.SourceFile.Replace('/', Path.DirectorySeparatorChar)));
                string modDir = Path.GetDirectoryName(dllFull);
                if (string.IsNullOrEmpty(modDir) || !EngineLayout.Inside(Root, modDir) || (EngineLayout.Rel(Root, modDir) ?? "").IndexOf('\\') < 0
                    || string.Equals(modDir.TrimEnd(Path.DirectorySeparatorChar), Root.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase))
                    throw new IOException("Refused unsafe module delete path.");
                if (!Directory.Exists(modDir) || IsLink(modDir))
                    throw new IOException("Module folder is missing or is a link.");
                foreach (string f in Directory.EnumerateFiles(modDir, "*", SearchOption.AllDirectories))
                    if (IsLink(f)) throw new IOException("Module folder contains a link and was left alone.");
                DeleteModFolder(modDir);
                removed.Add(mod.Name);
                try { WriteEngineIniMod(key, false); } catch { }
                ShaderFiles.PutBackIfModGone(Root);
                return removed;
            }

            string active = Inside(mod.Name);
            string parked = active + Parked;
            string cfgPath = deleteConfig ? CompanionConfigPath(mod) : null;

            bool any = false;
            if (File.Exists(active)) {
                if (IsLink(active)) throw new IOException("Links are protected and cannot be deleted here.");
                File.Delete(active);
                removed.Add(mod.Name);
                any = true;
            }
            if (File.Exists(parked)) {
                if (IsLink(parked)) throw new IOException("Links are protected and cannot be deleted here.");
                File.Delete(parked);
                removed.Add(mod.Name + Parked);
                any = true;
            }
            if (!any) throw new IOException("That mod file was already removed.");

            if (!string.IsNullOrEmpty(cfgPath) && File.Exists(cfgPath) && !IsLink(cfgPath)) {
                string fullCfg = Path.GetFullPath(cfgPath);
                string cfgRel = EngineLayout.Rel(Root, fullCfg);
                if (cfgRel != null) {
                    File.Delete(fullCfg);
                    removed.Add(cfgRel.Replace('\\', '/'));
                }
            }
            DeletePackFiles(mod.Name, removed);
            return removed;
        }

        public string Import(string source) { return Import(source, MaxBytes); }

        public string Import(string source, long limit) {
            Regular(source);
            using (var input = File.OpenRead(source)) {
                if (!source.EndsWith(".zip", StringComparison.OrdinalIgnoreCase))
                    return Store(Path.GetFileName(source), input, input.Length, limit);
                using (var zip = new ZipArchive(input, ZipArchiveMode.Read)) {
                    var files = zip.Entries.Where(item => item.Name.Length > 0).ToList();
                    if (files.Count != 1 || !files[0].Name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase))
                        throw new IOException("This ZIP needs manual setup. Install its files using the mod author's instructions, then refresh the library.");
                    var only = files[0];
                    using (var stream = only.Open()) return Store(only.Name, stream, only.Length, limit);
                }
            }
        }

        string Store(string name, Stream input, long length, long limit) {
            string active = Inside(name), parked = active + Parked;
            if (File.Exists(active) || Directory.Exists(active) || File.Exists(parked) || Directory.Exists(parked))
                throw new IOException(name + " already exists. The existing mod was kept.");
            if (limit <= 0 || limit > MaxBytes) throw new IOException("Choose a mod between 1 byte and 256 MB.");
            if (length > limit || length == 0) throw new IOException("Choose a mod between 1 byte and 256 MB.");
            string temp = EngineLayout.At(Root, ".shrine-" + Guid.NewGuid().ToString("N") + ".tmp");
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                try {
                    CopyCapped(input, output, length, limit);
                    output.Flush(true);
                } catch {
                    output.Dispose();
                    File.Delete(temp);
                    throw;
                }
            }
            try {
                if (File.Exists(active) || Directory.Exists(active) || File.Exists(parked) || Directory.Exists(parked))
                    throw new IOException(name + " already exists. The existing mod was kept.");
                File.Move(temp, parked);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
            return name;
        }

        public bool LooksLikeSkillPack(string path) {
            string owned = null;
            try { return SkillRoot(path, out owned) != null; }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
            finally { if (owned != null) DeleteCreated(owned); }
        }

        static readonly string SkillAsi = ForgeNames.SkillMod.Stem + ".asi";
        static readonly string NoSkillDrop = ForgeNames.Say("noSkillDrop");
        public string ImportSkillPack(string path) { return ImportSkillPack(path, new List<string>()); }

        // Fresh install or update. Every file of the drop is mirrored next to Nioh3.exe (README, Nioh3SkillMod\scripts\ng3 ...,
        // any new type): an existing Nioh3SkillMod.asi is updated in place keeping its on/off state, replaced files go to
        // shrine-import-backup-<time>\, your own SkillMod*.yaml/.ini edits are kept, and only one ASI loader is ever kept.
        public string ImportSkillPack(string path, List<string> soft) {
            if (soft == null) soft = new List<string>();
            string owned = null;
            string pack = SkillRoot(path, out owned);
            try {
            if (pack == null) throw new IOException(NoSkillDrop);
            string asi = Path.Combine(pack, SkillAsi);
            string loader = Path.Combine(pack, "dinput8.dll");
            if (!File.Exists(asi) || !File.Exists(loader))
                throw new IOException(NoSkillDrop);
            if (new FileInfo(loader).Length > MaxBytes || new FileInfo(asi).Length > MaxBytes)
                throw new IOException("Choose a mod between 1 byte and 256 MB.");
            byte[] loaderBytes = File.ReadAllBytes(loader);
            if (!IsUltimateLoader(loaderBytes))
                throw new IOException(NoSkillDrop);
            string outside = Path.GetFullPath(pack);
            string rootPrefix = Root.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (outside.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase)
                || rootPrefix.StartsWith(outside.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                throw new IOException("Drop the mod from outside the game folder.");
            bool hadSkill = File.Exists(EngineLayout.At(Root, SkillAsi)) || File.Exists(EngineLayout.At(Root, SkillAsi + Parked));
            bool wasOn = File.Exists(EngineLayout.At(Root, SkillAsi));
            string loaderName = LoaderDestination();   // null = an ASI loader is already there and is kept
            var addedSwitchable = new List<string>();
            string mirrored = Mirror(pack, ListFiles(pack), "", ForgeNames.SkillMod.Name, soft, addedSwitchable);
            if (hadSkill) {
                return ForgeNames.SkillMod.Name + " updated in place (still " + (wasOn ? "on" : "off") + "). " + mirrored
                    + (loaderName == null ? " Kept your ASI loader." : " The loader is " + loaderName + ".");
            }
            if (loaderName == null) {
                var keptLoaders = ModCompat.ScanUalLoaders(Root);
                return ForgeNames.SkillMod.Name + " brought in, off until you turn it on. Kept the ASI loader already named "
                    + (keptLoaders.Count > 0 ? keptLoaders[0] : "dinput8.dll") + ".";
            }
            if (string.Equals(loaderName, "dinput8.dll", StringComparison.OrdinalIgnoreCase))
                return ForgeNames.SkillMod.Name + " brought in, off until you turn it on. The loader is dinput8.dll.";
            return ForgeNames.SkillMod.Name + " brought in, off until you turn it on. The loader is " + loaderName + ". The existing dinput8.dll was kept.";
            } finally { if (owned != null) DeleteCreated(owned); }
        }

        string LoaderDestination() {
            // One Ultimate ASI Loader only: a copy already at dinput8/winmm/version (any version) loads the new .asi too.
            // A second copy loads every .asi twice (the "Two ASI loaders" clash).
            if (ModCompat.ScanUalLoaders(Root).Count > 0) return null;
            string dinput = EngineLayout.At(Root, "dinput8.dll");
            if (!File.Exists(dinput) && !Directory.Exists(dinput)) return "dinput8.dll";
            if (!File.Exists(EngineLayout.At(Root, "winmm.dll")) && !Directory.Exists(EngineLayout.At(Root, "winmm.dll")))
                return "winmm.dll";
            if (!File.Exists(EngineLayout.At(Root, "version.dll")) && !Directory.Exists(EngineLayout.At(Root, "version.dll")))
                return "version.dll";
            throw new IOException("dinput8.dll, winmm.dll, and version.dll are already in the folder. The existing files were kept.");
        }

        string SkillRoot(string path, out string ownedTemp) {
            ownedTemp = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            if (Directory.Exists(path)) {
                if (FolderHasLoader(path)) return path;
                string[] dirs = Directory.GetDirectories(path);
                if (dirs.Length == 1 && Directory.GetFiles(path).Length == 0 && FolderHasLoader(dirs[0])) return dirs[0];
                return null;
            }
            if (!File.Exists(path) || !path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) return null;
            string temp = Path.Combine(Path.GetTempPath(), "shrine-pack-" + Guid.NewGuid().ToString("N"));
            try { ExtractZip(path, temp); }
            catch (InvalidDataException) { DeleteCreated(temp); return null; }
            catch (IOException) { DeleteCreated(temp); return null; }
            string found = FolderHasLoader(temp) ? temp : null;
            if (found == null) {
                string[] dirs = Directory.Exists(temp) ? Directory.GetDirectories(temp) : new string[0];
                if (dirs.Length == 1 && Directory.GetFiles(temp).Length == 0 && FolderHasLoader(dirs[0])) found = dirs[0];
            }
            if (found == null) { DeleteCreated(temp); return null; }
            ownedTemp = temp;
            return found;
        }

        static void ExtractZip(string zipPath, string dest, List<string> escaping = null) {
            Directory.CreateDirectory(dest);
            string prefix = Path.GetFullPath(dest).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            using (var input = File.OpenRead(zipPath))
            using (var zip = new ZipArchive(input, ZipArchiveMode.Read)) {
                foreach (var entry in zip.Entries) {
                    string name = entry.FullName.Replace('\\', '/');
                    if (name.Length == 0 || name[0] == '/' || name.IndexOf("../", StringComparison.Ordinal) >= 0) { if (escaping != null && name.Length > 0) escaping.Add(name); continue; }
                    if (entry.Length > MaxBytes) throw new IOException("Choose a mod between 1 byte and 256 MB.");
                    string target = Path.GetFullPath(Path.Combine(dest, name.Replace('/', Path.DirectorySeparatorChar)));
                    if (!target.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) { if (escaping != null) escaping.Add(name); continue; }
                    if (name.EndsWith("/") || string.IsNullOrEmpty(entry.Name)) { Directory.CreateDirectory(target); continue; }
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    using (var source = entry.Open())
                    using (var output = File.Create(target)) {
                        byte[] buffer = new byte[81920];
                        int n;
                        long got = 0;
                        while ((n = source.Read(buffer, 0, buffer.Length)) != 0) {
                            got += n;
                            if (got > MaxBytes) throw new IOException("Choose a mod between 1 byte and 256 MB.");
                            output.Write(buffer, 0, n);
                        }
                    }
                }
            }
        }

        public bool LooksLikePluginPack(string path) {
            string owned = null;
            try { return PluginPackRoot(path, out owned) != null; }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
            finally { if (owned != null) DeleteCreated(owned); }
        }

        // Auto-import NIOH3-Plugin-Loader packs (e.g. Nioh3_ModSuite_v1.0.0-beta1.zip payload/plugins/ or extracted plugins folder)
        // into plugins\ with DLLs parked .shrine-off and companion .ini/.json/assets copied safely!
        public string ImportPluginPack(string path) { int mods; return ImportPluginPack(path, out mods); }
        public string ImportPluginPack(string path, out int mods) {
            mods = 0;
            // BodyPartMask v1.1 plugin alone: Mod Forge applies outfit masks itself, the plugin is not installed
            if (BodyPartMasks.LooksLikePluginDrop(path)) throw new IOException(BodyPartMasks.PluginNotNeeded);
            string owned = null;
            string plugDirSrc = PluginPackRoot(path, out owned);
            try {
                if (plugDirSrc == null) throw new IOException("That folder or zip does not contain plugin DLLs.");
                string dstPlugDir = EngineLayout.At(Root, "plugins");
                Directory.CreateDirectory(dstPlugDir);
                var installedDlls = new List<string>();
                int copiedSupport = 0;

                foreach (string file in Directory.GetFiles(plugDirSrc)) {
                    if (IsLink(file)) continue;
                    string name = Path.GetFileName(file);
                    if (name.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) {
                        ValidatePlugin(name);
                        byte[] bytes = File.ReadAllBytes(file);
                        if (bytes.Length == 0 || bytes.Length > MaxBytes) continue;
                        if (IsUltimateLoader(bytes) || IsKnownGraphicsProxy(bytes)) continue;
                        string active = Path.Combine(dstPlugDir, name);
                        string parked = active + Parked;
                        if (File.Exists(active) || File.Exists(parked)) continue;
                        WriteNew(parked, bytes);
                        installedDlls.Add("plugins/" + name);
                    } else if (name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
                        || name.EndsWith(".json", StringComparison.OrdinalIgnoreCase)) {
                        string dst = Path.Combine(dstPlugDir, name);
                        if (!File.Exists(dst) && !Directory.Exists(dst)) {
                            WriteNew(dst, File.ReadAllBytes(file));
                            copiedSupport++;
                        }
                    }
                }
                // Copy sibling assets folder if inside a payload/ tree (e.g. ModSuite payload/assets/YokaiMorphRevival_assets -> plugins/)
                string parentDir = Path.GetDirectoryName(plugDirSrc);
                if (!string.IsNullOrEmpty(parentDir)) {
                    string assetsDir = Path.Combine(parentDir, "assets");
                    if (Directory.Exists(assetsDir) && !IsLink(assetsDir)) {
                        foreach (string sub in Directory.GetDirectories(assetsDir)) {
                            if (IsLink(sub)) continue;
                            string dstSub = Path.Combine(dstPlugDir, Path.GetFileName(sub));
                            if (!Directory.Exists(dstSub)) {
                                CopyTree(sub, dstSub);
                                copiedSupport++;
                            }
                        }
                    }
                }
                AlsoBrought(Directory.GetFiles(plugDirSrc).Select(f => "plugins/" + Path.GetFileName(f)));
                if (!string.IsNullOrEmpty(parentDir) && Directory.Exists(Path.Combine(parentDir, "assets")))
                    AlsoBrought(PackNames(Path.Combine(parentDir, "assets")).Select(r => "plugins/" + r));
                if (installedDlls.Count == 0)
                    throw new IOException("All plugins in this pack are already installed (existing files kept).");

                mods = installedDlls.Count;
                return "Installed " + installedDlls.Count + " plugin" + (installedDlls.Count == 1 ? "" : "s")
                    + ForgePath.Shown(" into plugins\\ (") + string.Join(", ", installedDlls.ToArray()) + "; off until you turn them on"
                    + (copiedSupport > 0 ? ", copied " + copiedSupport + " config/asset item" + (copiedSupport == 1 ? "" : "s") : "") + ").";
            } finally {
                if (owned != null) DeleteCreated(owned);
            }
        }

        string PluginPackRoot(string path, out string owned) {
            owned = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            string dir = path;
            if (File.Exists(path) && RdbSkins.IsSupportedArchive(path) && !IsLink(path)) {
                owned = Path.Combine(Path.GetTempPath(), "shrine-plug-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(owned);
                RdbSkins.ExtractArchiveSafe(path, owned);
                dir = owned;
            } else if (!Directory.Exists(path) || IsLink(path)) {
                return null;
            }
            // Check dir directly, or <dir>/plugins, or <dir>/payload/plugins, or single nested root/<...>/payload/plugins
            string[] candidates = new[] {
                Path.Combine(dir, "payload", "plugins"),
                Path.Combine(dir, "plugins"),
                dir
            };
            foreach (string c in candidates)
                if (FolderHasPluginDlls(c) && !OwnerHasAsi(c, dir)) return c;
            foreach (string sub in Directory.GetDirectories(dir)) {
                if (IsLink(sub)) continue;
                foreach (string c in new[] { Path.Combine(sub, "payload", "plugins"), Path.Combine(sub, "plugins") })
                    if (FolderHasPluginDlls(c) && !OwnerHasAsi(c, dir)) return c;
            }
            return null;
        }

        // A plugins\ folder sitting next to .asi mods is part of a mixed pack: the generic mirror keeps all of it.
        static bool OwnerHasAsi(string pluginDir, string dropRoot) {
            if (string.Equals(Path.GetFullPath(pluginDir).TrimEnd(Path.DirectorySeparatorChar), Path.GetFullPath(dropRoot).TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase))
                return false;
            string owner = Path.GetDirectoryName(pluginDir);
            return !string.IsNullOrEmpty(owner) && Directory.Exists(owner) && ForgePath.Files(owner, "*.asi").Any(f => !IsLink(f));
        }

        static bool FolderHasPluginDlls(string dir) {
            if (!Directory.Exists(dir) || IsLink(dir)) return false;
            if (ForgePath.Files(dir, "*.asi").Length > 0) return false;
            string dinput = Path.Combine(dir, "dinput8.dll");
            if (File.Exists(dinput)) return false;
            var dlls = ForgePath.Files(dir, "*.dll").Where(f => !IsLink(f)).ToArray();
            if (dlls.Length == 0) return false;
            foreach (string dll in dlls) {
                string name = Path.GetFileName(dll);
                if (name.Equals("winmm.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("version.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("d3d12.dll", StringComparison.OrdinalIgnoreCase))
                    return false;
            }
            return true;
        }

        public bool LooksLikeGraphicsOverlayPack(string path) {
            string owned = null;
            try { return GraphicsOverlayRoot(path, out owned) != null; }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
            finally { if (owned != null) DeleteCreated(owned); }
        }

        // Auto-import graphics overlays (ReShade, OptiScaler, Special K, DXVK, RenoDX *.addon64) dropped as
        // a file, folder, or .zip — automatically chaining ReShade as ReShade64.dll when OptiScaler is present!
        public string ImportGraphicsOverlayPack(string path, bool autoFixLoader) {
            string owned = null;
            string pack = GraphicsOverlayRoot(path, out owned);
            try {
                if (pack == null) throw new IOException("That item is not a ReShade, OptiScaler, or RenoDX overlay.");
                var notes = new List<string>();
                int installedFiles = 0;

                // Single dropped file case (e.g. dxgi.dll or renodx-dlss-nr.addon64)
                bool singleFile = owned == null && File.Exists(path);
                string[] srcFiles = singleFile ? new[] { Path.GetFullPath(path) } : Directory.GetFiles(pack);

                foreach (string file in srcFiles) {
                    if (IsLink(file)) continue;
                    string name = Path.GetFileName(file);
                    if (name.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)) continue; // never overwrite UAL

                    if (name.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) {
                        byte[] bytes = File.ReadAllBytes(file);
                        if (bytes.Length == 0 || bytes.Length > MaxBytes) continue;
                        if (IsUltimateLoader(bytes)) continue;

                        bool isReshade = IndexOf(bytes, Ascii("reshade.me")) >= 0 || IndexOf(bytes, Ascii("ReShade64")) >= 0 || IndexOf(bytes, Utf16Le("ReShade")) >= 0;
                        bool isOpti = IndexOf(bytes, Ascii("OptiScaler")) >= 0;
                        string targetName = name;

                        string existingDxgi = EngineLayout.At(Root, "dxgi.dll");
                        if (name.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase) && File.Exists(existingDxgi) && !IsLink(existingDxgi)) {
                            byte[] exBytes = File.ReadAllBytes(existingDxgi);
                            bool exOpti = IndexOf(exBytes, Ascii("OptiScaler")) >= 0;
                            bool exReshade = IndexOf(exBytes, Ascii("reshade.me")) >= 0 || IndexOf(exBytes, Ascii("ReShade64")) >= 0 || IndexOf(exBytes, Utf16Le("ReShade")) >= 0;

                            if (isReshade && exOpti && autoFixLoader) {
                                targetName = "ReShade64.dll";
                                notes.Add("OptiScaler already owns dxgi.dll — auto-chained ReShade as ReShade64.dll");
                            } else if (isOpti && exReshade && autoFixLoader && !File.Exists(EngineLayout.At(Root, "ReShade64.dll"))) {
                                File.Move(existingDxgi, EngineLayout.At(Root, "ReShade64.dll"));
                                targetName = "dxgi.dll";
                                notes.Add("Moved existing ReShade dxgi.dll → ReShade64.dll so OptiScaler can own dxgi.dll and load ReShade");
                            } else if (isReshade && !File.Exists(EngineLayout.At(Root, "d3d12.dll")) && autoFixLoader) {
                                targetName = "d3d12.dll";
                                notes.Add("dxgi.dll was occupied — installed ReShade as d3d12.dll");
                            }
                        }

                        string dest = EngineLayout.At(Root, targetName);
                        if (!File.Exists(dest) && !Directory.Exists(dest)) {
                            WriteNew(dest, bytes);
                            installedFiles++;
                            if (notes.Count == 0)
                                notes.Add((isOpti ? "OptiScaler" : isReshade ? "ReShade" : "Overlay") + " installed as " + targetName);
                        }
                    } else if (name.EndsWith(".addon", StringComparison.OrdinalIgnoreCase)
                        || name.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase)
                        || name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)) {
                        string dest = EngineLayout.At(Root, name);
                        if (!File.Exists(dest) && !Directory.Exists(dest)) {
                            WriteNew(dest, File.ReadAllBytes(file));
                            installedFiles++;
                            if (name.EndsWith(".addon", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase))
                                notes.Add("Installed RenoDX add-on " + name);
                        }
                    }
                }

                // Copy companion shader folders (e.g. reshade-shaders/) when dropping a folder/zip
                if (!singleFile && Directory.Exists(pack)) {
                    foreach (string sub in Directory.GetDirectories(pack)) {
                        if (IsLink(sub)) continue;
                        string subName = Path.GetFileName(sub);
                        if (subName.Equals("reshade-shaders", StringComparison.OrdinalIgnoreCase)
                            || subName.Equals("Shaders", StringComparison.OrdinalIgnoreCase)
                            || subName.Equals("Textures", StringComparison.OrdinalIgnoreCase)) {
                            string dstSub = EngineLayout.At(Root, subName);
                            if (!Directory.Exists(dstSub) && !File.Exists(dstSub)) {
                                CopyTree(sub, dstSub);
                                installedFiles++;
                            }
                        }
                    }
                }

                AlsoBrought(singleFile ? new List<string> { Path.GetFileName(path) } : PackNames(pack));
                if (installedFiles == 0)
                    throw new IOException("Those overlay files are already installed (existing files kept).");
                return string.Join("; ", notes.ToArray()) + (notes.Count > 0 ? " (" : "Installed ")
                    + installedFiles + " file" + (installedFiles == 1 ? "" : "s") + (notes.Count > 0 ? ")." : ".");
            } finally {
                if (owned != null) DeleteCreated(owned);
            }
        }

        string GraphicsOverlayRoot(string path, out string owned) {
            owned = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            if (File.Exists(path) && !IsLink(path)) {
                string name = Path.GetFileName(path);
                if (name.EndsWith(".addon", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".addon64", StringComparison.OrdinalIgnoreCase))
                    return Path.GetDirectoryName(path);
                if (name.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("d3d12.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("ReShade64.dll", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("OptiScaler.dll", StringComparison.OrdinalIgnoreCase)) {
                    byte[] b = File.ReadAllBytes(path);
                    if (IsKnownGraphicsProxy(b)) return Path.GetDirectoryName(path);
                    return null;
                }
                if (name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                    owned = Path.Combine(Path.GetTempPath(), "shrine-gfx-" + Guid.NewGuid().ToString("N"));
                    Directory.CreateDirectory(owned);
                    ExtractZip(path, owned);
                    if (FolderHasGraphicsOverlay(owned)) return owned;
                    string[] subs = Directory.GetDirectories(owned);
                    if (subs.Length == 1 && !IsLink(subs[0]) && FolderHasGraphicsOverlay(subs[0])) return subs[0];
                    DeleteCreated(owned);
                    owned = null;
                    return null;
                }
                return null;
            }
            if (!Directory.Exists(path) || IsLink(path)) return null;
            if (FolderHasGraphicsOverlay(path)) return path;
            string[] dirs = Directory.GetDirectories(path);
            if (dirs.Length == 1 && !IsLink(dirs[0]) && FolderHasGraphicsOverlay(dirs[0])) return dirs[0];
            return null;
        }

        static bool FolderHasGraphicsOverlay(string dir) {
            if (!Directory.Exists(dir) || IsLink(dir)) return false;
            if (ForgePath.Files(dir, "*.addon").Length > 0 || ForgePath.Files(dir, "*.addon64").Length > 0)
                return true;
            foreach (string dllName in new[] { "dxgi.dll", "d3d12.dll", "ReShade64.dll", "OptiScaler.dll" }) {
                string p = Path.Combine(dir, dllName);
                if (!File.Exists(p) || IsLink(p)) continue;
                try {
                    var fi = new FileInfo(p);
                    if (fi.Length > 0 && fi.Length <= MaxBytes && IsKnownGraphicsProxy(File.ReadAllBytes(p)))
                        return true;
                } catch { }
            }
            return false;
        }

        public bool LooksLikeProxyModPack(string path) {
            string owned = null;
            try { return ProxyModRoot(path, out owned) != null; }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
            finally { if (owned != null) DeleteCreated(owned); }
        }

        // Auto-import any standalone non-UAL dinput8.dll proxy mod (e.g. ren-/nioh3-cancel-mod, nioh3fps)
        // as <AutoName>.asi.shrine-off + its companion .ini(s), leaving our Ultimate ASI Loader dinput8.dll untouched!
        public string ImportProxyModPack(string path) {
            string owned = null;
            string pack = ProxyModRoot(path, out owned);
            try {
                if (pack == null) throw new IOException("That folder or zip is not a standalone dinput8 proxy mod.");
                string dllPath = Path.Combine(pack, "dinput8.dll");
                byte[] dllBytes = File.ReadAllBytes(dllPath);
                if (dllBytes.Length == 0 || dllBytes.Length > MaxBytes)
                    throw new IOException("Choose a mod between 1 byte and 256 MB.");
                if (IsUltimateLoader(dllBytes) || IsKnownGraphicsProxy(dllBytes))
                    throw new IOException("That dinput8.dll is a loader or graphics overlay, not a standalone proxy mod.");

                var iniFiles = ForgePath.Files(pack, "*.ini")
                    .Where(f => !IsLink(f) && !Path.GetFileName(f).Equals("dinput8.ini", StringComparison.OrdinalIgnoreCase))
                    .OrderBy(f => Path.GetFileName(f), StringComparer.OrdinalIgnoreCase)
                    .ToList();

                // Auto-derive a clean .asi name: prefer the companion .ini stem (e.g. cancel.ini -> cancel.asi), else folder/zip name
                string rawStem = iniFiles.Count == 1
                    ? Path.GetFileNameWithoutExtension(iniFiles[0])
                    : Path.GetFileNameWithoutExtension(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
                if (string.IsNullOrWhiteSpace(rawStem) || rawStem.Equals("dist", StringComparison.OrdinalIgnoreCase) || rawStem.Equals("dinput8", StringComparison.OrdinalIgnoreCase))
                    rawStem = iniFiles.Count > 0 ? Path.GetFileNameWithoutExtension(iniFiles[0]) : "ProxyMod";
                string cleanStem = Regex.Replace(rawStem, @"[^A-Za-z0-9._-]+", "_").Trim('_', '.', ' ');
                if (string.IsNullOrEmpty(cleanStem)) cleanStem = "ProxyMod";
                string asiName = cleanStem + ".asi";
                Validate(asiName);

                string activeAsi = Inside(asiName);
                string parkedAsi = activeAsi + Parked;
                if (File.Exists(activeAsi) || File.Exists(parkedAsi))
                    throw new IOException(asiName + " already exists. The existing mod was kept.");

                WriteNew(parkedAsi, dllBytes);
                int copiedInis = 0;
                DisarmedAtStartInfo disarmedHint = null;
                foreach (string ini in iniFiles) {
                    string iniName = Path.GetFileName(ini);
                    string dstIni = EngineLayout.At(Root, iniName);
                    if (!File.Exists(dstIni) && !Directory.Exists(dstIni)) {
                        WriteNew(dstIni, File.ReadAllBytes(ini));
                        copiedInis++;
                    }
                    if (disarmedHint == null && File.Exists(dstIni))
                        disarmedHint = ReadDisarmedAtStartFromIni(dstIni);
                }
                AlsoBrought(iniFiles.Select(Path.GetFileName));
                return "Auto-converted standalone dinput8.dll into " + asiName + " (off until you turn it on; your dinput8.dll loader stayed untouched"
                    + (copiedInis > 0 ? ", copied " + copiedInis + " config file" + (copiedInis == 1 ? "" : "s") : "") + ")."
                    + (disarmedHint != null ? (" Note: " + disarmedHint.IniName + " starts disarmed in-game (enabled_at_start=0) until you press " + disarmedHint.HotkeyLabel + " — flip it on the mod card or in Settings.") : "");
            } finally {
                if (owned != null) DeleteCreated(owned);
            }
        }

        string ProxyModRoot(string path, out string owned) {
            owned = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            string dir = path;
            if (File.Exists(path) && path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) && !IsLink(path)) {
                owned = Path.Combine(Path.GetTempPath(), "shrine-proxy-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(owned);
                ExtractZip(path, owned);
                dir = owned;
            } else if (File.Exists(path) && Path.GetFileName(path).Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase) && !IsLink(path)) {
                string parent = Path.GetDirectoryName(path);
                string rootPrefix = Root.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
                if (string.IsNullOrEmpty(parent) || Path.GetFullPath(parent).StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
                    return null;
                dir = parent;
            } else if (!Directory.Exists(path) || IsLink(path)) {
                return null;
            }
            if (FolderHasStandaloneProxy(dir)) return dir;
            string[] subs = Directory.GetDirectories(dir);
            if (subs.Length == 1 && !IsLink(subs[0]) && FolderHasStandaloneProxy(subs[0])) return subs[0];
            return null;
        }

        static bool FolderHasStandaloneProxy(string dir) {
            string dll = Path.Combine(dir, "dinput8.dll");
            if (!File.Exists(dll) || IsLink(dll)) return false;
            if (ForgePath.Files(dir, "*.asi").Length > 0) return false;
            var info = new FileInfo(dll);
            if (info.Length == 0 || info.Length > MaxBytes) return false;
            byte[] data = File.ReadAllBytes(dll);
            if (IsUltimateLoader(data) || IsKnownGraphicsProxy(data)) return false;
            return true;
        }

        public static bool IsKnownGraphicsProxy(byte[] data) {
            if (data == null || data.Length == 0) return false;
            return IndexOf(data, Ascii("OptiScaler")) >= 0
                || IndexOf(data, Ascii("reshade.me")) >= 0
                || IndexOf(data, Ascii("crosire")) >= 0
                || IndexOf(data, Ascii("ReShade64")) >= 0
                || IndexOf(data, Utf16Le("ReShade")) >= 0
                || IndexOf(data, Ascii("SpecialK")) >= 0
                || IndexOf(data, Ascii("Special K")) >= 0
                || IndexOf(data, Ascii("dxvk")) >= 0
                || IndexOf(data, Ascii("vkd3d")) >= 0;
        }

        public static bool IsMicrosoftSystemDll(byte[] data) {
            if (data == null || data.Length == 0) return false;
            return IndexOf(data, Utf16Le("Microsoft Corporation")) >= 0;
        }

        public static string DeriveStandaloneProxyAsiName(string root, byte[] dllBytes) {
            string stem = null;
            if (!string.IsNullOrEmpty(root) && Directory.Exists(root)) {
                stem = ForgeNames.Rows("standaloneProxies").Where(p => File.Exists(EngineLayout.At(root, p.Text("ini")))
                    || (dllBytes != null && p.Texts("says").Any(w => IndexOf(dllBytes, Ascii(w)) >= 0))).Select(p => p.Text("stem")).FirstOrDefault();
            }
            if (string.IsNullOrEmpty(stem)) stem = "dinput8Proxy";

            for (int n = 1; n <= 99; n++) {
                string candidate = n == 1 ? (stem + ".asi") : (stem + "-" + n + ".asi");
                string active = EngineLayout.At(root, candidate);
                string parked = active + Parked;
                if (File.Exists(active)) {
                    try {
                        if (dllBytes != null && File.ReadAllBytes(active).SequenceEqual(dllBytes)) return null; // already preserved
                    } catch { }
                    continue;
                }
                if (File.Exists(parked)) {
                    try {
                        if (dllBytes != null && File.ReadAllBytes(parked).SequenceEqual(dllBytes)) return null; // already preserved (parked)
                    } catch { }
                    continue;
                }
                return candidate;
            }
            return null;
        }

        // When Ultimate ASI Loader is about to replace dinput8.dll, preserve any existing standalone proxy mod
        // (e.g. Cancel Mod's dinput8.dll + cancel.ini -> cancel.asi) or graphics proxy (-> dinput8Hooked.dll).
        public static string PreserveStandaloneProxyBeforeUal(string root, byte[] incomingUalBytes) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
            if (!IsUltimateLoader(incomingUalBytes)) return null;
            string dinput = EngineLayout.At(root, "dinput8.dll");
            if (!File.Exists(dinput) || IsLink(dinput)) return null;
            byte[] existing;
            try {
                var fi = new FileInfo(dinput);
                if (fi.Length == 0 || fi.Length > MaxBytes) return null;
                existing = File.ReadAllBytes(dinput);
            } catch {
                return null;
            }
            if (IsUltimateLoader(existing) || IsMicrosoftSystemDll(existing)) return null;

            if (IsKnownGraphicsProxy(existing)) {
                string hooked = EngineLayout.At(root, "dinput8Hooked.dll");
                if (!File.Exists(hooked) && !Directory.Exists(hooked)) {
                    AtomicIo.WriteBytesAtomic(root, hooked, existing, "dinput8Hooked.dll is a link.");
                    return "Preserved existing graphics proxy dinput8.dll as dinput8Hooked.dll.";
                }
                return null;
            }

            string asiName = DeriveStandaloneProxyAsiName(root, existing);
            if (string.IsNullOrEmpty(asiName)) return null;
            string dest = EngineLayout.At(root, asiName);
            AtomicIo.WriteBytesAtomic(root, dest, existing, asiName + " is a link.");
            return "Preserved existing standalone proxy dinput8.dll as " + asiName + " so it loads alongside Engine Fix.";
        }

        static bool FolderHasLoader(string path) {
            string asi = Path.Combine(path, SkillAsi);
            string dll = Path.Combine(path, "dinput8.dll");
            if (!File.Exists(asi) || !File.Exists(dll) || IsLink(asi) || IsLink(dll)) return false;
            return IsUltimateLoader(File.ReadAllBytes(dll));
        }

        public static bool IsUltimateLoader(byte[] data) {
            if (data == null || data.Length == 0) return false;
            return IndexOf(data, Ascii("Ultimate-ASI-Loader")) >= 0
                || IndexOf(data, Ascii("IsUltimateASILoader")) >= 0
                || IndexOf(data, Ascii("ThirteenAG")) >= 0
                || IndexOf(data, Utf16Le("Ultimate ASI Loader")) >= 0;
        }

        static byte[] Ascii(string text) {
            var bytes = new byte[text.Length];
            for (int i = 0; i < text.Length; i++) bytes[i] = (byte)text[i];
            return bytes;
        }

        static byte[] Utf16Le(string text) {
            var bytes = new byte[text.Length * 2];
            for (int i = 0; i < text.Length; i++) bytes[i * 2] = (byte)text[i];
            return bytes;
        }

        static int IndexOf(byte[] data, byte[] needle) {
            if (needle.Length == 0 || data.Length < needle.Length) return -1;
            for (int i = 0; i <= data.Length - needle.Length; i++) {
                int j = 0;
                for (; j < needle.Length; j++) if (data[i + j] != needle[j]) break;
                if (j == needle.Length) return i;
            }
            return -1;
        }

        static void CopyTree(string source, string dest) {
            if (IsLink(source)) throw new IOException("Links are not imported.");
            Directory.CreateDirectory(dest);
            foreach (string file in Directory.GetFiles(source)) {
                if (IsLink(file)) continue;
                var info = new FileInfo(file);
                if (info.Length > MaxBytes) throw new IOException("Choose a mod between 1 byte and 256 MB.");
                File.Copy(file, Path.Combine(dest, info.Name), false);
            }
            foreach (string dir in Directory.GetDirectories(source)) {
                if (IsLink(dir)) continue;
                CopyTree(dir, Path.Combine(dest, Path.GetFileName(dir)));
            }
        }

        static void WriteNew(string dest, byte[] bytes) {
            string temp = dest + "." + Guid.NewGuid().ToString("N") + ".tmp";
            File.WriteAllBytes(temp, bytes);
            try {
                if (File.Exists(dest) || Directory.Exists(dest))
                    throw new IOException(Path.GetFileName(dest) + " already exists. The existing file was kept.");
                File.Move(temp, dest);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }

        static void DeleteCreated(string path) {
            try {
                if (Directory.Exists(path)) Directory.Delete(path, true);
                else if (File.Exists(path)) File.Delete(path);
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }

        static void CopyCapped(Stream input, Stream output, long length, long limit) {
            byte[] buffer = new byte[81920];
            long got = 0;
            int n;
            while ((n = input.Read(buffer, 0, buffer.Length)) != 0) {
                got += n;
                if (got > limit || (length >= 0 && got > length))
                    throw new IOException("The mod is larger than it claimed.");
                output.Write(buffer, 0, n);
            }
            if (got == 0 || (length >= 0 && got != length))
                throw new IOException(got == 0 ? "Choose a mod between 1 byte and 256 MB." : "Incomplete mod file.");
        }
    }
}
