using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Shrine {
    // Facts about one mod that several screens show: its settings page, its hotkeys, its size, and the short help texts.
    static class ModFacts {
        // The settings page of a mod, or null.
        internal static SettingCategory SettingsOf(SettingsStore settingsStore, Mod item) {
            if (settingsStore == null || item == null) return null;
            if (item.IsFeature) {
                var page = settingsStore.Categories.FirstOrDefault(c => c.Items.Any(i => i.Section == item.FeatureSection && i.Key == item.FeatureKey && ForgePath.Same(i.IniPath ?? "", item.FeatureIniPath ?? "")));
                if (page != null) return page;
                if (!string.IsNullOrEmpty(item.ParentModuleKey) && !string.IsNullOrEmpty(item.FeatureSection)) {
                    string exactId = item.ParentModuleKey + ":" + item.FeatureSection;
                    var exact = settingsStore.Categories.FirstOrDefault(c => c.Id.Equals(exactId, StringComparison.OrdinalIgnoreCase));
                    if (exact != null) return exact;
                }
                if (!string.IsNullOrEmpty(item.ParentModuleKey)) {
                    var byManifest = settingsStore.Categories.FirstOrDefault(c => c.Id.Equals("Manifest:" + item.ParentModuleKey, StringComparison.OrdinalIgnoreCase));
                    if (byManifest != null) return byManifest;
                }
                if (!string.IsNullOrEmpty(item.FeatureIniPath)) {
                    string iniName = Path.GetFileName(item.FeatureIniPath);
                    var byIniFile = settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals(iniName, StringComparison.OrdinalIgnoreCase));
                    if (byIniFile != null) return byIniFile;
                }
                return null;
            }
            string stem = Path.GetFileNameWithoutExtension(ForgePath.Name(item.Name));
            string key = item.ModuleKey ?? stem;
            if (string.IsNullOrEmpty(stem)) return null;
            if (item.IsOverlay && !string.IsNullOrEmpty(item.DisplayName)) {
                if (item.DisplayName.Equals("ReShade", StringComparison.OrdinalIgnoreCase))
                    return settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals("ReShade.ini", StringComparison.OrdinalIgnoreCase));
                if (item.DisplayName.Equals("OptiScaler", StringComparison.OrdinalIgnoreCase))
                    return settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals("OptiScaler.ini", StringComparison.OrdinalIgnoreCase));
            }
            if (stem.Equals("Nioh3SkillMod", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Id == "SkillMod:SkillMod.yaml");
            stem = IniStem(item);
            // Its own pages come before the manifest rows of other mods that share its
            // ini; last, the page of another mod that shows its rows (Streaming's are on Engine Fix's pages).
            Func<string, bool> isIts = ini => !string.IsNullOrEmpty(ini) && Path.GetFileNameWithoutExtension(ini).Equals(stem, StringComparison.OrdinalIgnoreCase);
            return settingsStore.Categories.FirstOrDefault(c => isIts(c.IniPath) && !c.Id.StartsWith("Manifest:", StringComparison.Ordinal))
                ?? settingsStore.Categories.FirstOrDefault(c => c.Id.Equals("Manifest:" + key, StringComparison.OrdinalIgnoreCase))
                ?? settingsStore.Categories.FirstOrDefault(c => isIts(c.IniPath))
                ?? settingsStore.Categories.FirstOrDefault(c => c.Id != SettingsStore.ComboPage && c.Items.Any(it => isIts(it.IniPath)));  // what a mod does with another one is Mod Combos' page
        }

        // The name of a mod's settings file, without extension: its DLL's ("Performance/Streaming" -> Nioh3Streaming).
        static string IniStem(Mod item) {
            var m = ModCatalog.ShippedFind(item.ModuleKey);
            return m != null ? m.Stem : Path.GetFileNameWithoutExtension(ForgePath.Name(item.Name));
        }

        // The rows of `page` that are this mod's own: all of them, or the few it has on another mod's page.
        internal static List<SettingItem> OwnRows(SettingCategory page, Mod item) {
            string stem = IniStem(item);
            var own = page.Items.Where(it => !string.IsNullOrEmpty(it.IniPath) && Path.GetFileNameWithoutExtension(it.IniPath).Equals(stem, StringComparison.OrdinalIgnoreCase)).ToList();
            return own.Count > 0 ? own : page.Items;
        }

        // Every file of a mod on the disk, as a path below the game folder: a module's and an outfit's folder, a file with its settings.
        internal static List<string> FilesOf(Library library, Mod item) {
            var found = new List<string>();
            if (library == null || item == null || item.IsFeature) return found;  // a switch of another mod has none
            try {
                string slug = item.IsSkin ? RdbSkins.TryParseSlug(item.Name) : null, folder = null;
                if (slug != null) folder = EngineLayout.At(library.Root, RdbSkins.SkinsFolder, slug);
                else if (item.IsModule && !string.IsNullOrEmpty(item.SourceFile) && EngineLayout.Rel(library.Root, EngineLayout.At(library.Root, item.SourceFile)).Split('\\', '/').Length > 2)
                    folder = Path.GetDirectoryName(EngineLayout.At(library.Root, item.SourceFile));
                if (folder != null) AddFiles(folder, found, true);
                else {
                    string on = EngineLayout.At(library.Root, item.IsModule && !string.IsNullOrEmpty(item.SourceFile) ? item.SourceFile : item.Name);
                    foreach (string file in new[] { on, on + Library.Parked, library.CompanionConfigPath(item) }) if (file != null && File.Exists(file)) found.Add(file);
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return found.Select(p => EngineLayout.Rel(library.Root, p)).OrderBy(p => p, StringComparer.OrdinalIgnoreCase).ToList();
        }

        static void AddFiles(string folder, List<string> found, bool top) {
            if (!Directory.Exists(folder) || AtomicIo.IsLink(folder) || (!top && File.Exists(Path.Combine(folder, Library.ManifestFile)))) return;  // a folder with a manifest of its own is another mod
            found.AddRange(Directory.GetFiles(folder));
            foreach (string sub in Directory.GetDirectories(folder)) AddFiles(sub, found, false);
        }

        internal static string SizeText(Library library, Mod item) {
            if (library == null || item == null || item.IsFeature) return "";
            if (item.IsSkin && item.Bytes > 0) {
                if (item.Bytes >= 1048576) return (item.Bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
                return Math.Max(1, item.Bytes / 1024) + " KB";
            }
            try {
                string rel = item.Name;
                string onPath = EngineLayout.At(library.Root, rel);
                string offPath = onPath + Library.Parked;
                string actual = File.Exists(onPath) ? onPath : (File.Exists(offPath) ? offPath : null);
                if (actual == null && item.IsModule && !string.IsNullOrEmpty(item.SourceFile)) {
                    string mp = EngineLayout.At(library.Root, item.SourceFile);
                    if (File.Exists(mp)) actual = mp;
                }
                if (actual == null) return "";
                long bytes = new FileInfo(actual).Length;
                if (bytes >= 1048576) return (bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
                return Math.Max(1, bytes / 1024) + " KB";
            } catch { return ""; }
        }

        internal static List<KeybindEntry> KeysOf(KeybindStore keybindStore, Mod item) {
            var list = new List<KeybindEntry>();
            if (keybindStore == null || item == null) return list;
            string stem = Path.GetFileNameWithoutExtension(ForgePath.Name(item.Name));
            foreach (var e in keybindStore.Entries) {
                if (!e.IsActive) continue;
                bool match = string.Equals(e.ModKey, item.Name, StringComparison.OrdinalIgnoreCase)
                    || (item.IsOverlay && !string.IsNullOrEmpty(item.DisplayName) && string.Equals(e.ModKey, item.DisplayName, StringComparison.OrdinalIgnoreCase))
                    || (!string.IsNullOrEmpty(item.ModuleKey) && string.Equals(e.ModKey, item.ModuleKey, StringComparison.OrdinalIgnoreCase))
                    || (!string.IsNullOrEmpty(stem) && !string.IsNullOrEmpty(e.IniPath)
                        && Path.GetFileNameWithoutExtension(e.IniPath).Equals(stem, StringComparison.OrdinalIgnoreCase));
                if (match) list.Add(e);
            }
            return list;
        }

        // Small hover text: what a category holds, or what one of our packs does.
        internal static string HelpFor(string name) {
            switch (name) {
                case "pack:engine-fix": return "Makes Nioh 3 run better: fewer stutters, freezes and crashes, faster loading, and up to 120 FPS.";
                case "pack:side-mods": return "Optional extras: boss rematch, training, damage and style meters, weather, camera and more. Turn on only what you want.";
                case Arrangement.DefaultSkins: return "Mods that change how outfits look. Drop in outfit mods as .zip, .rar, .7z or a folder. Addresses are converted for you automatically.";
                case Arrangement.DefaultPacks: return "Several mods grouped into one card, like our Nioh 3 fixes and extras. Click + Mod Pack to make your own.";
                case Arrangement.DefaultOverlays: return "Mods that change the picture. Supports ReShade, OptiScaler and RenoDX (.dll, .addon64).";
                case Arrangement.Ungrouped: return "Everything else. Supports .asi mods and plugins.";
                default: return "Your own category. Drag mods here to sort them.";
            }
        }

        // Two copies of one mod.
        internal static bool IsTwoCopies(Mod mod) {
            return !string.IsNullOrEmpty(mod.SourceFile) && !string.IsNullOrEmpty(mod.ClashWith) && !mod.SourceFile.Equals(mod.ClashWith, StringComparison.OrdinalIgnoreCase);
        }
        internal static string ClashTitle(Mod mod) {
            if (IsTwoCopies(mod)) return mod.SourceFile + " and " + mod.ClashWith;
            return mod.Name + " is a link";
        }

        // The module a settings category belongs to: a manifest's rows, or a page whose rows are all in one module's own ini.
        static string ModuleOf(SettingCategory cat) {
            if (cat == null || string.IsNullOrEmpty(cat.Id)) return null;
            if (cat.Id.StartsWith("Manifest:", StringComparison.Ordinal)) return cat.Id.Substring(9).Split(':')[0];
            var m = ModCatalog.ShippedByStem(Path.GetFileNameWithoutExtension(cat.IniPath ?? ""));
            return m != null && cat.Items.All(it => string.Equals(it.IniPath, cat.IniPath, StringComparison.OrdinalIgnoreCase)) ? m.Name : null;
        }

        // Report #304 UX: null when the category's module is on and has what it Requires=; otherwise one line saying why its
        // settings do nothing in game. Same ini keys either way (Mod Forge and the in-game menu read and write the same file).
        internal static string OffNote(SettingCategory cat, List<Mod> mods) {
            string key = ModuleOf(cat);
            if (key == null || mods == null) return null;
            var m = mods.FirstOrDefault(x => x.IsModule && x.ModuleKey.Equals(key, StringComparison.OrdinalIgnoreCase));
            if (m == null) return null;
            string shown = ModDeps.Shown(m, key);
            if (!m.Enabled)
                return shown + " is off, so these settings do nothing in game. They are saved and apply once you turn " + shown
                    + " on (Mods tab) and restart the game.";
            var u = ModDeps.UnmetIn(mods).FirstOrDefault(x => x.Mod == m);
            if (u != null) {
                string need = ModDeps.Shown(u.Need, u.NeedKey);
                return shown + " needs " + need + ", which is " + (u.Need == null ? "not installed" : "off")
                    + ", so these settings do nothing in game. Turn " + need + " on (Mods tab) and restart the game.";
            }
            return null;
        }
    }
}
