using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class ModProfile {
        public string Id;
        public string Name;
        public string Description;
        public bool BuiltIn;
        public string OverridesBuiltInId;
        public string FilePath;
        public Dictionary<string, bool> Modules = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
        public List<ProfileIniSetting> Settings = new List<ProfileIniSetting>();
    }

    public sealed class ProfileIniSetting {
        public string ModBase;   // e.g. "Nioh3EngineFix", "Nioh3Training"
        public string Section;
        public string Key;
        public string Value;
        public string Id;        // SettingItem.Id, when the file's name does not say where the setting is (plugins, folders of other mods, yaml); else null
    }

    public sealed class ProfileApplyResult {
        public int ModulesChanged;
        public int SettingsWritten;
        public string Message;
    }

    public static class ProfileStore {
        public const string ProfilesDir = "shrine-profiles";
        const int MaxName = 48;
        const string HiddenBuiltInsFile = "_hidden-builtins.json";

        // ProfileGroup= in the mods' manifests; a mod without it is in no quick profile
        static IEnumerable<string> GameplayModules { get { return ModCatalog.InProfileGroup("gameplay"); } }
        static IEnumerable<string> PerformanceModules { get { return ModCatalog.InProfileGroup("performance"); } }

        internal static Action<string> BeforeWrite;  // tests: called before each file a profile writes

        public static List<ModProfile> GetBuiltInProfiles() {
            var list = new List<ModProfile>();

            // 1. Desktop Max
            var desktop = new ModProfile {
                Id = "builtin:desktop",
                Name = "Desktop Max",
                Description = "Balanced desktop setup: Optimized CPU/GPU fixes, all gameplay modules on, FPS counter visible, FrameWarp off.",
                BuiltIn = true
            };
            foreach (string m in PerformanceModules) desktop.Modules[m] = true;
            foreach (string m in GameplayModules) desktop.Modules[m] = true;
            desktop.Settings.Add(Set("Nioh3EngineFix", "ExtraPerf", "Preset", "2"));
            desktop.Settings.Add(Set("Nioh3EngineFix", "Latency", "FrameWarp", "0"));
            desktop.Settings.Add(Set("Nioh3EngineFix", "Overlay", "FpsCounter", "1"));
            list.Add(desktop);

            // 2. Handheld 60
            var handheld = new ModProfile {
                Id = "builtin:handheld60",
                Name = "Handheld 60",
                Description = "Tuned for Steam Deck / ROG Ally: Handheld 60 preset (ExtraPerf=8), FPS + frame-time counter on, FrameWarp off.",
                BuiltIn = true
            };
            foreach (string m in PerformanceModules) handheld.Modules[m] = true;
            foreach (string m in GameplayModules) handheld.Modules[m] = true;
            handheld.Settings.Add(Set("Nioh3EngineFix", "ExtraPerf", "Preset", "8"));
            handheld.Settings.Add(Set("Nioh3EngineFix", "Latency", "FrameWarp", "0"));
            handheld.Settings.Add(Set("Nioh3EngineFix", "Overlay", "FpsCounter", "1"));
            handheld.Settings.Add(Set("Nioh3EngineFix", "Overlay", "FrameTime", "1"));
            list.Add(handheld);

            // 3. Boss Lab / Practice
            var bossLab = new ModProfile {
                Id = "builtin:bosslab",
                Name = "Boss Lab / Practice",
                Description = "Enables Boss Rematch, Training, Style Meter, Frame Meter, DPS Meter, Enemy AI, and Auto-Continue loading skip.",
                BuiltIn = true
            };
            foreach (string m in PerformanceModules) bossLab.Modules[m] = true;
            foreach (string m in GameplayModules) bossLab.Modules[m] = true;
            bossLab.Settings.Add(Set("Nioh3SkipLoadPrompt", "General", "AutoContinueLoad", "1"));
            // 2.0.28 (tools batch B): each meter has its own ini (Mods\<Meter>\Nioh3<Meter>.ini); the module switch above turns it on,
            // these keep its own "on" key in step.
            bossLab.Settings.Add(Set("Nioh3StyleMeter", "StyleMeter", "StyleMeter", "1"));
            bossLab.Settings.Add(Set("Nioh3FrameMeter", "FrameMeter", "FrameMeter", "1"));
            list.Add(bossLab);

            // 4. Pure Performance (No Gameplay Mods)
            var perfOnly = new ModProfile {
                Id = "builtin:perfonly",
                Name = "Performance Only",
                Description = "Turns OFF gameplay/training/boss modules and runs strictly EngineFix + FramePacing + Streaming + Shaders + Diagnostics.",
                BuiltIn = true
            };
            foreach (string m in PerformanceModules) perfOnly.Modules[m] = true;
            foreach (string m in GameplayModules) perfOnly.Modules[m] = false;
            perfOnly.Settings.Add(Set("Nioh3EngineFix", "ExtraPerf", "Preset", "2"));
            perfOnly.Settings.Add(Set("Nioh3EngineFix", "Latency", "FrameWarp", "0"));
            list.Add(perfOnly);

            return list;
        }

        static ProfileIniSetting Set(string modBase, string sec, string key, string val) {
            return new ProfileIniSetting { ModBase = modBase, Section = sec, Key = key, Value = val };
        }

        public static List<ModProfile> ListAll(string root) {
            var hidden = LoadHiddenBuiltIns(root);
            var customList = new List<ModProfile>();
            var overridesByBuiltIn = new Dictionary<string, ModProfile>(StringComparer.OrdinalIgnoreCase);

            if (!string.IsNullOrEmpty(root)) {
                string dir = EngineLayout.At(root, ProfilesDir);
                if (Directory.Exists(dir) && !AtomicIo.IsLink(dir)) {
                    foreach (string file in ForgePath.Files(dir, "*.json").OrderBy(f => f, StringComparer.OrdinalIgnoreCase)) {
                        try {
                            string fn = Path.GetFileName(file);
                            if (string.IsNullOrEmpty(fn) || fn.StartsWith("_", StringComparison.Ordinal)) continue;
                            if (AtomicIo.IsLink(file) || new FileInfo(file).Length > 524288) continue;
                            var p = ParseJson(File.ReadAllText(file, Encoding.UTF8), file);
                            if (p == null) continue;
                            if (!string.IsNullOrEmpty(p.OverridesBuiltInId))
                                overridesByBuiltIn[p.OverridesBuiltInId] = p;
                            else
                                customList.Add(p);
                        } catch { }
                    }
                }
            }

            var all = new List<ModProfile>();
            foreach (var builtIn in GetBuiltInProfiles()) {
                if (hidden.Contains(builtIn.Id)) continue;
                ModProfile ov;
                if (overridesByBuiltIn.TryGetValue(builtIn.Id, out ov)) all.Add(ov);
                else all.Add(builtIn);
            }
            all.AddRange(customList);
            return all;
        }

        public static bool HasCustomizedBuiltIns(string root) {
            if (string.IsNullOrEmpty(root)) return false;
            if (LoadHiddenBuiltIns(root).Count > 0) return true;
            string dir = EngineLayout.At(root, ProfilesDir);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return false;
            foreach (string file in ForgePath.Files(dir, "*.json")) {
                try {
                    string fn = Path.GetFileName(file);
                    if (string.IsNullOrEmpty(fn) || fn.StartsWith("_", StringComparison.Ordinal)) continue;
                    var p = ParseJson(File.ReadAllText(file, Encoding.UTF8), file);
                    if (p != null && !string.IsNullOrEmpty(p.OverridesBuiltInId)) return true;
                } catch { }
            }
            return false;
        }

        public static void RestoreBuiltIns(string root) {
            if (string.IsNullOrEmpty(root)) return;
            string dir = EngineLayout.At(root, ProfilesDir);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
            string hiddenPath = Path.Combine(dir, HiddenBuiltInsFile);
            if (File.Exists(hiddenPath) && !AtomicIo.IsLink(hiddenPath)) {
                AtomicIo.EnsureInsideRoot(root, hiddenPath, "Profile path leaves the game folder.");
                File.Delete(hiddenPath);
            }
            foreach (string file in ForgePath.Files(dir, "*.json").ToList()) {
                try {
                    string fn = Path.GetFileName(file);
                    if (string.IsNullOrEmpty(fn) || fn.StartsWith("_", StringComparison.Ordinal)) continue;
                    var p = ParseJson(File.ReadAllText(file, Encoding.UTF8), file);
                    if (p != null && !string.IsNullOrEmpty(p.OverridesBuiltInId) && !AtomicIo.IsLink(file)) {
                        AtomicIo.EnsureInsideRoot(root, file, "Profile path leaves the game folder.");
                        File.Delete(file);
                    }
                } catch { }
            }
        }

        static HashSet<string> LoadHiddenBuiltIns(string root) {
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrEmpty(root)) return set;
            try {
                string path = EngineLayout.At(root, ProfilesDir, HiddenBuiltInsFile);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return set;
                var arr = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as object[];
                if (arr != null) {
                    foreach (object o in arr) {
                        string s = Convert.ToString(o, CultureInfo.InvariantCulture);
                        if (!string.IsNullOrWhiteSpace(s)) set.Add(s.Trim());
                    }
                }
            } catch { }
            return set;
        }

        static void SaveHiddenBuiltIns(string root, HashSet<string> set) {
            string path = EngineLayout.At(root, ProfilesDir, HiddenBuiltInsFile);
            string json = new JavaScriptSerializer().Serialize(set.OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToArray());
            AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(json), "Hidden profiles file is a link.");
        }

        public static ModProfile SnapshotCurrent(string name, Library library, SettingsStore settings) {
            string cleanName = CleanProfileName(name);
            if (string.IsNullOrEmpty(cleanName)) throw new IOException("Enter a profile name.");
            var p = new ModProfile {
                Id = "custom:" + Slug(cleanName),
                Name = cleanName,
                Description = "Custom profile saved " + DateTime.Now.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture),
                BuiltIn = false
            };
            if (library != null) {
                foreach (var m in library.Read()) {
                    if (m.IsModule) p.Modules[m.ModuleKey] = m.Enabled;
                    else {
                        string legacyKey = LegacyAsiToModuleKey(m.Name);
                        p.Modules[legacyKey ?? m.Name] = m.Enabled;
                    }
                }
            }
            if (settings != null) {
                foreach (var cat in settings.Categories) {
                    foreach (var it in cat.Items) {
                        if (it.Kind == SettingKind.Manual || !it.IsModified) continue;
                        string ini = it.IniPath ?? cat.IniPath, stem = Path.GetFileNameWithoutExtension(ini);
                        var s = Set(stem, it.Section, it.Key, it.Value);
                        if (it.IsSkillModYaml || !ForgePath.Same(settings.IniOf(stem, it.Section, it.Key), ini)) s.Id = it.Id;
                        p.Settings.Add(s);
                    }
                }
            }
            return p;
        }

        static bool IsSelf(ModProfile a, ModProfile b) {
            return a.FilePath != null && b.FilePath != null ? ForgePath.Same(a.FilePath, b.FilePath) : string.Equals(a.Id, b.Id, StringComparison.OrdinalIgnoreCase);
        }
        static bool SameName(string a, string b) { return string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }

        // Saves a new profile, or a changed one (FilePath). It never replaces another one: a new one gets a number when its name is in use.
        public static string SaveCustom(string root, ModProfile profile) {
            if (profile == null || string.IsNullOrWhiteSpace(profile.Name))
                throw new IOException("Enter a profile name.");
            string dir = EngineLayout.At(root, ProfilesDir);
            bool isNew = string.IsNullOrEmpty(profile.FilePath) && string.IsNullOrEmpty(profile.OverridesBuiltInId);
            if (isNew) {
                var names = ListAll(root).Select(p => p.Name).ToList();
                string name = profile.Name;
                for (int n = 2; names.Any(x => SameName(x, profile.Name)); n++) {
                    string end = " " + n.ToString(CultureInfo.InvariantCulture);
                    profile.Name = (name.Length + end.Length > MaxName ? name.Substring(0, MaxName - end.Length).Trim() : name) + end;
                }
            }
            string slug = Slug(profile.Name), target = Path.Combine(dir, slug + ".json");
            for (int n = 2; File.Exists(target) && (profile.FilePath == null || !ForgePath.Same(profile.FilePath, target)); n++) target = Path.Combine(dir, slug + "-" + n + ".json");
            slug = Path.GetFileNameWithoutExtension(target);
            string json = SerializeJson(profile);
            AtomicIo.WriteBytesAtomic(root, target, new UTF8Encoding(false).GetBytes(json), "Profile file is a link.");
            profile.FilePath = target;
            profile.Id = "custom:" + slug;
            return target;
        }

        public static ModProfile ImportFromFile(string root, string sourceJsonPath) {
            if (string.IsNullOrWhiteSpace(sourceJsonPath) || !File.Exists(sourceJsonPath) || AtomicIo.IsLink(sourceJsonPath))
                throw new IOException("Choose a valid profile .json file.");
            if (new FileInfo(sourceJsonPath).Length > 524288)
                throw new IOException("Profile file is too large.");
            var parsed = ParseJson(File.ReadAllText(sourceJsonPath, Encoding.UTF8), null);
            if (parsed == null || string.IsNullOrWhiteSpace(parsed.Name))
                throw new IOException("That file is not a valid Shrine profile.");
            string same = SerializeJson(parsed);
            var there = ListAll(root).FirstOrDefault(p => p.FilePath != null && SerializeJson(p) == same);
            if (there != null) return there;
            parsed.OverridesBuiltInId = null;  // a changed built-in one of another player: beside the player's own, not in its place
            SaveCustom(root, parsed);
            return parsed;
        }

        public static void ExportToFile(ModProfile profile, string destPath) {
            if (profile == null) throw new IOException("Choose a profile to export.");
            if (string.IsNullOrWhiteSpace(destPath)) throw new IOException("Choose a destination path.");
            string json = SerializeJson(profile);
            File.WriteAllText(destPath, json, new UTF8Encoding(false));
        }

        public static ModProfile UpdateProfile(string root, ModProfile existing, string newName, string newDescription,
            bool recaptureCurrent, Library library, SettingsStore settings) {
            if (existing == null) throw new IOException("Choose a profile to edit.");
            string cleanName = CleanProfileName(newName);
            if (string.IsNullOrEmpty(cleanName)) throw new IOException("Enter a profile name.");
            string cleanDesc = (newDescription ?? "").Trim();
            if (cleanDesc.Length > 240) cleanDesc = cleanDesc.Substring(0, 240).Trim();

            if (!SameName(cleanName, existing.Name) && ListAll(root).Any(p => !IsSelf(p, existing) && SameName(p.Name, cleanName)))
                throw new IOException("There is already a profile named \"" + cleanName + "\". Pick another name.");

            var updated = new ModProfile {
                Id = existing.Id,
                Name = cleanName,
                Description = cleanDesc,
                BuiltIn = false,
                OverridesBuiltInId = existing.BuiltIn ? existing.Id : existing.OverridesBuiltInId,
                FilePath = existing.FilePath
            };

            if (recaptureCurrent && library != null && settings != null) {
                var snap = SnapshotCurrent(cleanName, library, settings);
                updated.Modules = snap.Modules;
                updated.Settings = snap.Settings;
            } else {
                foreach (var kv in existing.Modules) updated.Modules[kv.Key] = kv.Value;
                updated.Settings.AddRange(existing.Settings);
            }

            string oldPath = existing.FilePath;
            string savedPath = SaveCustom(root, updated);
            if (!string.IsNullOrEmpty(oldPath) && !string.Equals(Path.GetFullPath(oldPath), Path.GetFullPath(savedPath), StringComparison.OrdinalIgnoreCase)) {
                try {
                    AtomicIo.EnsureInsideRoot(root, oldPath, "Profile path leaves the game folder.");
                    if (File.Exists(oldPath) && !AtomicIo.IsLink(oldPath)) File.Delete(oldPath);
                } catch { }
            }
            return updated;
        }

        public static void DeleteProfile(string root, ModProfile profile) {
            if (profile == null) throw new IOException("Choose a profile to delete.");
            string builtInId = profile.BuiltIn ? profile.Id : profile.OverridesBuiltInId;
            if (!string.IsNullOrEmpty(builtInId)) {
                var hidden = LoadHiddenBuiltIns(root);
                hidden.Add(builtInId);
                SaveHiddenBuiltIns(root, hidden);
            }
            if (!string.IsNullOrEmpty(profile.FilePath)) {
                AtomicIo.EnsureInsideRoot(root, profile.FilePath, "Profile path leaves the game folder.");
                if (File.Exists(profile.FilePath) && !AtomicIo.IsLink(profile.FilePath))
                    File.Delete(profile.FilePath);
            }
        }

        public static void DeleteCustom(string root, ModProfile profile) {
            DeleteProfile(root, profile);
        }

        // The mods by the names a profile has for them.
        static Dictionary<string, Mod> ByKey(IEnumerable<Mod> mods) {
            var byKey = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in mods) {
                if (m.IsModule && !byKey.ContainsKey(m.ModuleKey)) byKey[m.ModuleKey] = m;
                else {
                    string legacyKey = LegacyAsiToModuleKey(m.Name);
                    if (legacyKey != null && !byKey.ContainsKey(legacyKey)) byKey[legacyKey] = m;
                    if (!byKey.ContainsKey(m.Name)) byKey[m.Name] = m;
                }
            }
            foreach (var m in mods.Where(m => m.IsFeature)) {
                string old = Library.BeforeMove(m.Name);  // a profile from before it had a module of its own
                if (old != null && !byKey.ContainsKey(old)) byKey[old] = m;
            }
            return byKey;
        }

        static List<SettingItem> RowsOf(SettingsStore settings) {
            return settings.Categories.SelectMany(c => c.Items).Where(i => i.Kind != SettingKind.Manual && !string.IsNullOrEmpty(i.IniPath)).ToList();
        }

        static bool SameValue(string a, string b) { return SameName((a ?? "").Trim(), (b ?? "").Trim()); }

        // Would this profile change a switch or a setting that is not at its default, and that no profile has as it is now?
        public static bool Overwrites(ModProfile profile, Library library, SettingsStore settings) {
            if (profile == null || library == null || settings == null) return false;
            var byKey = ByKey(library.Read());
            var rows = RowsOf(settings);
            Func<ModProfile, Dictionary<Mod, bool>> switches = delegate(ModProfile p) {
                var found = new Dictionary<Mod, bool>();
                foreach (var kv in p.Modules) { Mod m; if (byKey.TryGetValue(kv.Key, out m)) found[m] = kv.Value; }
                return found;
            };
            Func<ModProfile, Dictionary<SettingItem, string>> values = delegate(ModProfile p) {
                var found = new Dictionary<SettingItem, string>();
                foreach (var s in p.Settings) {
                    if (string.IsNullOrWhiteSpace(s.ModBase) || string.IsNullOrWhiteSpace(s.Section) || string.IsNullOrWhiteSpace(s.Key)) continue;
                    var row = RowOf(s, settings.IniOf(s.ModBase, s.Section, s.Key), rows);
                    if (row != null) found[row] = s.Value;
                }
                return found;
            };
            var mods = switches(profile).Where(kv => !kv.Key.Conflict && kv.Key.Enabled != kv.Value && kv.Key.Enabled != OnByDefault(kv.Key)).Select(kv => kv.Key).ToList();
            var items = values(profile).Where(kv => kv.Key.IsModified && !SameValue(kv.Key.Value, kv.Value)).Select(kv => kv.Key).ToList();
            if (mods.Count == 0 && items.Count == 0) return false;
            return !ListAll(library.Root).Any(delegate(ModProfile p) {
                var on = switches(p);
                var has = values(p);
                return mods.All(m => on.ContainsKey(m) && on[m] == m.Enabled) && items.All(i => has.ContainsKey(i) && SameValue(has[i], i.Value));
            });
        }
        static bool OnByDefault(Mod m) { return m.IsFeature ? m.FeatureDefault : m.IsModule && !m.OptIn; }

        public static ProfileApplyResult Apply(ModProfile profile, Library library, SettingsStore settings) {
            if (profile == null) throw new IOException("Choose a profile.");
            if (library == null || settings == null) throw new IOException("Choose the game folder first.");

            int modsChanged = 0, settingsWritten = 0, skipped = 0;
            var currentMods = library.Read();
            var byKey = ByKey(currentMods);

            // First where everything goes, and whether it can be written. Nothing is changed yet.
            var rows = RowsOf(settings);
            var byFile = new Dictionary<string, List<KeyValuePair<ProfileIniSetting, SettingItem>>>(StringComparer.OrdinalIgnoreCase);
            foreach (var s in profile.Settings) {
                if (string.IsNullOrWhiteSpace(s.ModBase) || string.IsNullOrWhiteSpace(s.Section) || string.IsNullOrWhiteSpace(s.Key)) continue;
                string own = settings.IniOf(s.ModBase, s.Section, s.Key);
                var row = RowOf(s, own, rows);
                if (row == null && (!string.IsNullOrEmpty(s.Id) || ModCatalog.DirOfStem(s.ModBase) == null && !File.Exists(own))) { skipped++; continue; }  // that mod is not installed
                string file = row != null ? row.IniPath : own;
                if (!byFile.ContainsKey(file)) byFile[file] = new List<KeyValuePair<ProfileIniSetting, SettingItem>>();
                byFile[file].Add(new KeyValuePair<ProfileIniSetting, SettingItem>(s, row));
            }
            foreach (string file in byFile.Keys) {
                AtomicIo.EnsureInsideRoot(library.Root, file, "A settings file of this profile is outside the game folder: " + file);
                if (Directory.Exists(file) || File.Exists(file) && AtomicIo.IsLink(file)) throw new IOException(Path.GetFileName(file) + " cannot be written. The profile was not applied.");
            }

            var undo = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            foreach (string file in byFile.Keys.Concat(currentMods.Where(m => m.IsFeature && !string.IsNullOrEmpty(m.FeatureIniPath)).Select(m => m.FeatureIniPath)).Concat(new[] { EngineLayout.At(library.Root, Library.EngineIni) }))
                undo[file] = File.Exists(file) ? File.ReadAllBytes(file) : null;
            List<string> depNotes;
            try {
                foreach (var kv in profile.Modules) {
                    Mod existing;
                    if (!byKey.TryGetValue(kv.Key, out existing)) continue;
                    if (existing.Conflict) continue;
                    // set as saved without the Requires rules, then turn on what an enabled module still needs (report #304)
                    if (library.SetEnabled(existing, kv.Value)) modsChanged++;
                }
                depNotes = library.FixUnmetRequires();
                modsChanged += depNotes.Count;
                foreach (var kv in byFile) {
                    if (BeforeWrite != null) BeforeWrite(kv.Key);
                    WriteFile(library.Root, kv.Key, kv.Value);
                    settingsWritten += kv.Value.Count;
                }
            } catch (Exception error) {
                string left = Undo(library, currentMods, undo);
                settings.Reload();
                throw new IOException("The profile was not applied: " + error.Message + (left == null ? " Everything is as it was before." : " Not put back: " + left + "."));
            }

            if (byFile.Count > 0 && LiveBridge.IsGameRunning()) {
                LiveBridge.TrySignalEvent();
                foreach (string file in byFile.Keys)  // each module looks for the note beside its own settings
                    try { LiveBridge.WriteTriggerFile(library.Root, file, "Profile", profile.Name); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }

            settings.Reload();
            return new ProfileApplyResult {
                ModulesChanged = modsChanged,
                SettingsWritten = settingsWritten,
                Message = "Applied profile \"" + profile.Name + "\" (" + modsChanged + " module switch" + (modsChanged == 1 ? "" : "es")
                    + ", " + settingsWritten + " setting" + (settingsWritten == 1 ? "" : "s") + ")."
                    + (depNotes.Count > 0 ? " " + string.Join("; ", depNotes.ToArray()) + "." : "")
                    + (skipped > 0 ? " " + skipped + " of its settings " + (skipped == 1 ? "belongs" : "belong") + " to a mod that is not here." : "")
            };
        }

        // The row a saved setting belongs to, or null. Profiles of older versions only name the file: then it has to be the one row that fits.
        static SettingItem RowOf(ProfileIniSetting s, string own, List<SettingItem> rows) {
            if (!string.IsNullOrEmpty(s.Id)) {
                string id = s.Id.Replace('\\', '/');
                return rows.FirstOrDefault(r => r.Id != null && r.Id.Replace('\\', '/').Equals(id, StringComparison.OrdinalIgnoreCase));
            }
            var fit = rows.Where(r => SameName(r.Section, s.Section) && SameName(r.Key, s.Key) && SameName(Path.GetFileNameWithoutExtension(r.IniPath), s.ModBase)).ToList();
            var here = fit.FirstOrDefault(r => ForgePath.Same(r.IniPath, own));
            if (here != null || ModCatalog.DirOfStem(s.ModBase) != null) return here;
            return fit.Count == 1 ? fit[0] : null;
        }

        static void WriteFile(string root, string file, List<KeyValuePair<ProfileIniSetting, SettingItem>> settings) {
            foreach (var kv in settings) if (kv.Value != null) SettingsStore.RememberDefault(root, kv.Value, kv.Key.Value);
            var yaml = settings.Where(kv => kv.Value != null && kv.Value.IsSkillModYaml).ToList();
            if (yaml.Count > 0) SkillModYaml.WriteAtomic(root, file, yaml[0].Value.YamlFallbackPath, yaml.Select(kv => Tuple.Create(kv.Value.YamlPathKey, kv.Key.Value ?? "")).ToList());
            else IniFile.WriteAtomic(root, file, settings.Select(kv => new IniEdit { Section = kv.Key.Section, Key = kv.Key.Key, Value = kv.Key.Value ?? "" }).ToList());
        }

        // Puts the switches and then the files back. Null, or what could not be put back.
        static string Undo(Library library, List<Mod> before, Dictionary<string, byte[]> files) {
            var left = new List<string>();
            List<Mod> now;
            try { now = library.Read(); } catch (Exception) { now = new List<Mod>(); left.Add("the mods that are on"); }
            foreach (var old in before.Where(m => !m.Conflict && !m.IsFeature)) {  // a feature is a line in one of the files
                try {
                    var mod = now.FirstOrDefault(m => SameName(m.Name, old.Name));
                    if (mod != null && mod.Enabled != old.Enabled) library.SetEnabled(mod, old.Enabled);
                } catch (Exception) { left.Add(old.Name); }
            }
            foreach (var kv in files) {
                try {
                    if (kv.Value == null) { if (File.Exists(kv.Key)) File.Delete(kv.Key); }
                    else if (!File.Exists(kv.Key) || !File.ReadAllBytes(kv.Key).SequenceEqual(kv.Value)) AtomicIo.WriteBytesAtomic(library.Root, kv.Key, kv.Value, Path.GetFileName(kv.Key) + " is a link.");
                } catch (Exception) { left.Add(Path.GetFileName(kv.Key)); }
            }
            return left.Count == 0 ? null : string.Join(", ", left.ToArray());
        }

        static string LegacyAsiToModuleKey(string name) {
            if (string.IsNullOrEmpty(name) || !name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)) return null;
            var m = ModCatalog.ShippedByStem(name.Substring(0, name.Length - 4));
            return m != null ? m.Name : null;
        }

        static string CleanProfileName(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            string s = Regex.Replace(raw.Trim(), @"\s+", " ");
            return s.Length > MaxName ? s.Substring(0, MaxName).Trim() : s;
        }

        static string Slug(string name) {
            string slug = Regex.Replace(name.ToLowerInvariant(), @"[^a-z0-9]+", "-").Trim('-');
            return string.IsNullOrEmpty(slug) ? "profile" : slug;
        }

        static string SerializeJson(ModProfile p) {
            var dict = new Dictionary<string, object> {
                { "schema", 1 },
                { "name", p.Name },
                { "description", p.Description ?? "" },
                { "modules", p.Modules },
                { "settings", p.Settings.Select(s => {
                    var row = new Dictionary<string, object> { { "mod", s.ModBase }, { "section", s.Section }, { "key", s.Key }, { "value", s.Value } };
                    if (!string.IsNullOrEmpty(s.Id)) row["id"] = s.Id;
                    return row;
                }).ToList() }
            };
            if (!string.IsNullOrEmpty(p.OverridesBuiltInId))
                dict["overridesBuiltInId"] = p.OverridesBuiltInId;
            return new JavaScriptSerializer().Serialize(dict);
        }

        static ModProfile ParseJson(string json, string filePath) {
            var ser = new JavaScriptSerializer();
            var obj = ser.DeserializeObject(json) as Dictionary<string, object>;
            if (obj == null) return null;
            object nameObj;
            if (!obj.TryGetValue("name", out nameObj) || nameObj == null) return null;
            string name = CleanProfileName(Convert.ToString(nameObj, CultureInfo.InvariantCulture));
            if (string.IsNullOrEmpty(name)) return null;

            object descObj;
            string desc = obj.TryGetValue("description", out descObj) && descObj != null
                ? Convert.ToString(descObj, CultureInfo.InvariantCulture) : "Custom profile";
            string overridesId = Str(obj, "overridesBuiltInId");
            var p = new ModProfile {
                Id = string.IsNullOrEmpty(overridesId) ? ("custom:" + (filePath != null ? Path.GetFileNameWithoutExtension(filePath) : Slug(name))) : overridesId,
                Name = name,
                Description = desc,
                BuiltIn = false,
                OverridesBuiltInId = string.IsNullOrEmpty(overridesId) ? null : overridesId,
                FilePath = filePath
            };
            object modsObj;
            if (obj.TryGetValue("modules", out modsObj) && modsObj is Dictionary<string, object>) {
                foreach (var kv in (Dictionary<string, object>)modsObj) {
                    try { p.Modules[kv.Key] = Convert.ToBoolean(kv.Value, CultureInfo.InvariantCulture); } catch { }
                }
            }
            object setsObj;
            if (obj.TryGetValue("settings", out setsObj) && setsObj is object[]) {
                foreach (var item in (object[])setsObj) {
                    var sd = item as Dictionary<string, object>;
                    if (sd == null) continue;
                    string mod = Str(sd, "mod"), sec = Str(sd, "section"), key = Str(sd, "key"), val = Str(sd, "value");
                    if (!string.IsNullOrEmpty(mod) && !string.IsNullOrEmpty(sec) && !string.IsNullOrEmpty(key))
                        p.Settings.Add(new ProfileIniSetting { ModBase = mod, Section = sec, Key = key, Value = val, Id = Str(sd, "id") });
                }
            }
            return p;
        }

        static string Str(Dictionary<string, object> d, string k) {
            object v;
            return d.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : "";
        }
    }
}
