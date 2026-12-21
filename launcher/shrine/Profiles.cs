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
    }

    public sealed class ProfileApplyResult {
        public int ModulesChanged;
        public int SettingsWritten;
        public string Message;
    }

    public static class ProfileStore {
        public const string ProfilesDir = "shrine-profiles";
        const string HiddenBuiltInsFile = "_hidden-builtins.json";

        static readonly string[] GameplayModules = new[] {
            "BossRematch", "Training", "StyleMeter", "FrameMeter", "DpsMeter",
            "ExtraWeapons", "BossInsert", "EnemyAI", "SoulCores",
            "ArtsProficiency"  // TokoyamiWatch / PlayerLog: hidden tools since 2.0.28 (no [Mods] switch)
        };

        static readonly string[] PerformanceModules = new[] {
            "EngineFix", "FramePacing", "Streaming", "FpsShaders", "Diagnostics", "ColorFilters"
        };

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
            desktop.Modules["CamKi"] = true;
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
            handheld.Modules["CamKi"] = true;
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
            bossLab.Modules["CamKi"] = true;
            bossLab.Settings.Add(Set("Nioh3EngineFix", "General", "AutoContinueLoad", "1"));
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
            perfOnly.Modules["CamKi"] = false;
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
                string dir = Path.Combine(root, ProfilesDir);
                if (Directory.Exists(dir) && !AtomicIo.IsLink(dir)) {
                    foreach (string file in Directory.EnumerateFiles(dir, "*.json").OrderBy(f => f, StringComparer.OrdinalIgnoreCase)) {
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
            string dir = Path.Combine(root, ProfilesDir);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return false;
            foreach (string file in Directory.EnumerateFiles(dir, "*.json")) {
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
            string dir = Path.Combine(root, ProfilesDir);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
            string hiddenPath = Path.Combine(dir, HiddenBuiltInsFile);
            if (File.Exists(hiddenPath) && !AtomicIo.IsLink(hiddenPath)) {
                AtomicIo.EnsureInsideRoot(root, hiddenPath, "Profile path leaves the game folder.");
                File.Delete(hiddenPath);
            }
            foreach (string file in Directory.EnumerateFiles(dir, "*.json").ToList()) {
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
                string path = Path.Combine(root, ProfilesDir, HiddenBuiltInsFile);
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
            string path = Path.Combine(root, ProfilesDir, HiddenBuiltInsFile);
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
                    string baseName = Path.GetFileNameWithoutExtension(cat.IniPath);
                    foreach (var it in cat.Items) {
                        if (it.Kind == SettingKind.Manual || !it.IsModified) continue;
                        p.Settings.Add(Set(baseName, it.Section, it.Key, it.Value));
                    }
                }
            }
            return p;
        }

        public static string SaveCustom(string root, ModProfile profile) {
            if (profile == null || string.IsNullOrWhiteSpace(profile.Name))
                throw new IOException("Enter a profile name.");
            string slug = Slug(profile.Name);
            string dir = Path.Combine(root, ProfilesDir);
            string target = Path.Combine(dir, slug + ".json");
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
            parsed.BuiltIn = false;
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
                foreach (var s in existing.Settings) updated.Settings.Add(Set(s.ModBase, s.Section, s.Key, s.Value));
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

        public static ProfileApplyResult Apply(ModProfile profile, Library library, SettingsStore settings) {
            if (profile == null) throw new IOException("Choose a profile.");
            if (library == null || settings == null) throw new IOException("Choose the game folder first.");

            int modsChanged = 0;
            var currentMods = library.Read();
            var byKey = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in currentMods) {
                if (m.IsModule && !byKey.ContainsKey(m.ModuleKey)) byKey[m.ModuleKey] = m;
                else {
                    string legacyKey = LegacyAsiToModuleKey(m.Name);
                    if (legacyKey != null && !byKey.ContainsKey(legacyKey)) byKey[legacyKey] = m;
                    if (!byKey.ContainsKey(m.Name)) byKey[m.Name] = m;
                }
            }

            foreach (var kv in profile.Modules) {
                Mod existing;
                if (!byKey.TryGetValue(kv.Key, out existing)) continue;
                if (existing.Conflict) continue;
                // set as saved without the Requires rules, then turn on what an enabled module still needs (report #304)
                if (library.SetEnabled(existing, kv.Value)) modsChanged++;
            }
            var depNotes = library.FixUnmetRequires();
            modsChanged += depNotes.Count;

            var editsByIni = new Dictionary<string, List<IniEdit>>(StringComparer.OrdinalIgnoreCase);
            bool touchesEngineFix = false;
            foreach (var s in profile.Settings) {
                if (string.IsNullOrWhiteSpace(s.ModBase) || string.IsNullOrWhiteSpace(s.Section) || string.IsNullOrWhiteSpace(s.Key))
                    continue;
                string iniPath = settings.ResolveModuleIni(s.ModBase);
                List<IniEdit> list;
                if (!editsByIni.TryGetValue(iniPath, out list)) {
                    list = new List<IniEdit>();
                    editsByIni[iniPath] = list;
                }
                list.Add(new IniEdit { Section = s.Section, Key = s.Key, Value = s.Value ?? "" });
                if (s.ModBase.Equals("Nioh3EngineFix", StringComparison.OrdinalIgnoreCase)) touchesEngineFix = true;
            }

            int settingsWritten = 0;
            foreach (var kv in editsByIni) {
                IniFile.WriteAtomic(library.Root, kv.Key, kv.Value);
                settingsWritten += kv.Value.Count;
            }

            if (touchesEngineFix && LiveBridge.IsGameRunning()) {
                LiveBridge.TrySignalEvent();
                string efIni = settings.ResolveModuleIni("Nioh3EngineFix");
                LiveBridge.WriteTriggerFile(library.Root, efIni, "Profile", profile.Name);
            }

            settings.Reload();
            return new ProfileApplyResult {
                ModulesChanged = modsChanged,
                SettingsWritten = settingsWritten,
                Message = "Applied profile \"" + profile.Name + "\" (" + modsChanged + " module switch" + (modsChanged == 1 ? "" : "es")
                    + ", " + settingsWritten + " setting" + (settingsWritten == 1 ? "" : "s") + ")."
                    + (depNotes.Count > 0 ? " " + string.Join("; ", depNotes.ToArray()) + "." : "")
            };
        }

        static string LegacyAsiToModuleKey(string name) {
            if (string.IsNullOrEmpty(name)) return null;
            if (name.Equals("Nioh3EngineFix.asi", StringComparison.OrdinalIgnoreCase)) return "EngineFix";
            if (name.Equals("Nioh3BossRematch.asi", StringComparison.OrdinalIgnoreCase)) return "BossRematch";
            if (name.Equals("Nioh3Training.asi", StringComparison.OrdinalIgnoreCase)) return "Training";
            if (name.Equals("Nioh3CamKiProbe.asi", StringComparison.OrdinalIgnoreCase)) return "CamKi";
            return null;
        }

        static string CleanProfileName(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            string s = Regex.Replace(raw.Trim(), @"\s+", " ");
            return s.Length > 48 ? s.Substring(0, 48).Trim() : s;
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
                { "settings", p.Settings.Select(s => new Dictionary<string, object> {
                    { "mod", s.ModBase }, { "section", s.Section }, { "key", s.Key }, { "value", s.Value }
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
                Id = string.IsNullOrEmpty(overridesId) ? ("custom:" + Slug(name)) : overridesId,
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
                        p.Settings.Add(Set(mod, sec, key, val));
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
