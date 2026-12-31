using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace Shrine {
    public sealed class ForgeLocation {
        public string Group;
        public string Label;
        public string ShownLabel { get { return ForgePath.Shown(Label); } }   // as the player reads it; Label itself is the name code looks it up by
        public string Description;
        public string Path;      // null when it cannot be known (no game folder chosen)
        public bool IsFile;
        public bool Exists;
    }

    // Folders tab: every place the mod suite and Mod Forge read or write, resolved the way the rest of Mod Forge
    // already does it (Library.ModuleDirs/plugins, RdbSkins.SkinsFolder, Settings.ResolveModuleIni, the Reports tool's
    // Nioh3CrashReports, CrashGuard.StateDir, SaveSnapshotStore, UpdateCheck/Clash backups). Nothing here
    // writes or creates anything; a missing place is listed with Exists = false and its button is greyed out.
    public static class ForgeFolders {
        public const string GroupGame = "Game & mods";
        public const string GroupLoaders = "Loader folders";
        public const string GroupInis = "Mod settings (.ini)";
        public const string GroupLogs = "Logs & crash reports";
        public const string GroupBackups = "Saves & backups";
        public const string GroupForge = "Mod Forge";
        public const int MaxListedFiles = 80;

        public static readonly string[] Groups = { GroupGame, GroupLoaders, GroupInis, GroupLogs, GroupBackups, GroupForge };

        // The game's Reports tool keeps its crash records and sent reports in the engine folder.
        public static string CrashReportsDir(string root) {
            return string.IsNullOrEmpty(root) ? null : EngineLayout.At(root, "Nioh3CrashReports");
        }

        // Newest shrine-update-backup-<stamp> folder the mod updater (UpdateCheck.ApplyModZipUpdate) left, or null.
        public static string LatestUpdateBackup(string root) { return Latest(root, "shrine-update-backup-"); }

        static string Latest(string root, string prefix) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
            try {
                return EngineLayout.Roots(root).SelectMany(r => ForgePath.Folders(r, prefix + "*"))
                    .Where(d => !AtomicIo.IsLink(d))
                    .OrderByDescending(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)
                    .FirstOrDefault();
            } catch { return null; }
        }

        public static List<ForgeLocation> Resolve(string root, string settingsPath) {
            var list = new List<ForgeLocation>();
            bool game = !string.IsNullOrEmpty(root) && Directory.Exists(root);
            if (game) root = Path.GetFullPath(root);
            Func<string, string> G = rel => game ? (rel.Length == 0 ? root : EngineLayout.At(root, rel)) : null;

            var where = EngineLayout.Of(game ? root : null);
            // Game & mods
            Add(list, GroupGame, "Nioh 3 game folder", where.Tidy
                ? "Where Nioh3.exe lives. Of this mod only dinput8.dll and Nioh3Engine.asi are here: the ASI loader needs them beside the game."
                : "Where Nioh3.exe lives. The mod folders below are all inside it.", G(""), false);
            Add(list, GroupGame, "Mod folder", !game ? "Where the files of this mod are." : where.Tidy ? "Install layout: tidy. Everything of this mod is in " + EngineLayout.FolderName + "\\."
                : "Install layout: classic. The mod files are in the game folder; the clean install in Nioh3-Setup moves them into " + EngineLayout.FolderName + "\\.",
                game ? where.Engine : null, false);
            Add(list, GroupGame, "Mods", where.MissingMods != null
                ? "The Mods folder named in Nioh3Engine.ini is not there: " + (ForgePath.FromGame(where.MissingMods) ?? where.MissingMods) + ". The game uses this one instead."
                : ForgeNames.Say("modsFolder") + " To use another folder: [Paths] ModsFolder in Nioh3Engine.ini.", G("Mods"), false);
            Add(list, GroupGame, "Performance", ForgeNames.Main.Shown + " performance modules. One subfolder per module.", G("Performance"), false);
            Add(list, GroupGame, ForgeNames.Main.Dir.Replace('/', '\\'), ForgeNames.Main.Shown + ": its DLL, " + ForgeNames.Main.Stem + ".ini and log.", G(ForgeNames.Main.Dir.Replace('/', '\\')), false);
            foreach (var m in ModCatalog.All.Where(m => m.Dir.StartsWith("Performance/", StringComparison.OrdinalIgnoreCase) && !ForgeNames.Main.Is(m.Name)))
                Add(list, GroupGame, m.Dir.Replace('/', '\\'), m.DisplayName + ": its DLL, settings and log.", G(m.Dir.Replace('/', '\\')), false);
            Add(list, GroupGame, "UI", "UI and HUD modules.", G("UI"), false);
            Add(list, GroupGame, "Outfit mods (" + RdbSkins.SkinsFolder + ")", "Outfit and skin mods Mod Forge manages, one folder per outfit.", G(RdbSkins.SkinsFolder), false);
            Add(list, GroupGame, "Loose File Loader folder (mods)", "Kassent's Loose File Loader reads replacement game files from <game>\\mods (the same folder as Mods on Windows).", game ? ForgePath.Join(root, "mods") : null, false);

            // Loader folders (Clash.AsiDirs / LegacyAsiRepair.Subs / Library plugins)
            Add(list, GroupLoaders, "plugins", "Plugin Loader mods (*.dll) that Nioh3Engine.asi loads. The ASI loader also looks here for .asi files.", G("plugins"), false);
            Add(list, GroupLoaders, "scripts", "The ASI loader also loads .asi mods from here.", G("scripts"), false);
            Add(list, GroupLoaders, "update", "ASI loader override folder: an .asi here wins over the game folder copy.", G("update"), false);

            // Mod settings: one entry per ini on disk
            if (game) foreach (var ini in ScanFiles(root, "*.ini")) {
                if (Path.GetFileName(ini).Equals(Library.ManifestFile, StringComparison.OrdinalIgnoreCase)) continue;
                Add(list, GroupInis, Path.GetFileName(ini), IniDescription(root, ini), ini, true);
            }

            // Logs & crash reports
            if (game) foreach (var log in ScanFiles(root, "*.log"))
                Add(list, GroupLogs, Path.GetFileName(log), LogDescription(root, log), log, true);
            Add(list, GroupLogs, "Crash reports (Nioh3CrashReports)", "Crash records the game's Reports tool keeps. The crash texts are the " + ForgeNames.Main.Stem + "-crash files beside this folder.", game ? CrashReportsDir(root) : null, false);
            Add(list, GroupLogs, "Sent reports (Nioh3Reports)", "Copies of the bug reports sent from the in-game menu, and reports.log.", game ? EngineLayout.At(root, "Nioh3Reports") : null, false);
            string state = CrashGuard.StateDir(settingsPath);
            Add(list, GroupLogs, "Mod Forge crash logs", "Logs written when Mod Forge itself crashes.", Path.Combine(state, "crashes"), false);

            // Saves & backups
            Add(list, GroupBackups, "Nioh 3 save folder", "The game's live Savedata (the folder the Saves tab backs up).", SaveSnapshotStore.DefaultSaveRoot(), false);
            Add(list, GroupBackups, "Save backups (snapshots)", "Save snapshots made from the Saves tab.", SaveSnapshotStore.SnapshotRoot(), false);
            Add(list, GroupBackups, "In-game save library", "Save slots stored by the in-game Save Manager.", SaveSnapshotStore.InGameLibraryRoot(), false);
            string upd = game ? LatestUpdateBackup(root) : null;
            Add(list, GroupBackups, "Latest mod update backup", "Old files the mod updater replaced (shrine-update-backup-<date>).",
                upd, false);   // null when there is none: '<' and '>' are not path characters
            string reset = game ? Latest(root, SettingsResetAll.BackupPrefix) : null;
            if (reset != null) Add(list, GroupBackups, "Settings from before Reset all mods", "The settings files as they were before the last Reset all mods. Copy one back to have its settings again.", reset, false);
            Add(list, GroupBackups, "Old .asi backups", "Stale .asi copies moved out of update, scripts and plugins.", G("Nioh3-old-asi-backup"), false);
            Add(list, GroupBackups, "Old mod files (clean install)", "Everything the clean install in Nioh3-Setup moved out of the game folder, by date.",
                game ? ForgePath.Join(root, EngineLayout.FolderName + "/Backup") : null, false);
            Add(list, GroupBackups, "Loader fix backup", "Loader files saved before Mod Forge fixed an ASI loader clash.", G("shrine-coexist-backup"), false);
            Add(list, GroupGame, "Outfit files for the game (overlay)", "What the game reads instead of its own files while outfits are on. Made by Mod Forge; the game's package folder is not changed.",
                game ? OutfitOverlay.Dir(root) : null, false);

            // Mod Forge
            Add(list, GroupForge, "Mod Forge data folder", "Mod Forge's saved game folder, preferences and state.", state, false);
            string exe = null;
            try { exe = ForgePlatform.ExePath(); } catch { }
            Add(list, GroupForge, "Mod Forge program", ProgramText(exe), string.IsNullOrEmpty(exe) ? null : exe, true);
            return list;
        }

        internal static string ProgramText(string exe) { return "The " + (string.IsNullOrEmpty(exe) ? "program" : ForgePath.Name(exe)) + " you are running."; }

        static void Add(List<ForgeLocation> list, string group, string label, string desc, string path, bool isFile) {
            bool exists = false;
            if (!string.IsNullOrEmpty(path)) {
                try { exists = isFile ? File.Exists(path) : Directory.Exists(path); } catch { }
            }
            list.Add(new ForgeLocation { Group = group, Label = label, Description = desc, Path = path, IsFile = isFile, Exists = exists });
        }

        // <game>\<pattern>, then <game>\{Mods,Performance,UI}\<module>\<pattern>, then <game>\plugins\<pattern>.
        public static List<string> ScanFiles(string root, string pattern) {
            var found = new List<string>();
            try {
                foreach (string top in EngineLayout.Roots(root)) AddFiles(found, top, pattern);
                foreach (string group in Library.ModuleDirs) {
                    string gd = EngineLayout.At(root, group);
                    if (!Directory.Exists(gd) || AtomicIo.IsLink(gd)) continue;
                    foreach (string sub in Directory.EnumerateDirectories(gd).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)) {
                        string name = Path.GetFileName(sub);
                        if (string.IsNullOrEmpty(name) || name[0] == '.' || AtomicIo.IsLink(sub)) continue;
                        AddFiles(found, sub, pattern);
                    }
                }
                AddFiles(found, EngineLayout.At(root, "plugins"), pattern);
            } catch { }
            return found.Take(MaxListedFiles).ToList();
        }

        static void AddFiles(List<string> found, string dir, string pattern) {
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
            string ext = pattern.StartsWith("*", StringComparison.Ordinal) ? pattern.Substring(1) : pattern;
            // EnumerateFiles("*.ini") also matches "*.ini_old" style 8.3 names; keep only the exact extension
            foreach (string f in ForgePath.Files(dir, pattern).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
                if (f.EndsWith(ext, StringComparison.OrdinalIgnoreCase) && !AtomicIo.IsLink(f)) found.Add(f);
        }

        static string RelDir(string root, string file) {
            string dir = Path.GetDirectoryName(file) ?? "";
            var l = EngineLayout.Of(root);
            if (dir.Equals(root.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase)) return "";
            if (dir.Equals(l.Engine, StringComparison.OrdinalIgnoreCase)) return EngineLayout.FolderName;
            return EngineLayout.Rel(root, dir) ?? dir;
        }

        static string IniDescription(string root, string file) {
            string name = Path.GetFileName(file);
            string rel = RelDir(root, file);
            string where = rel.Length == 0 ? "the game folder" : rel;
            if (name.Equals(Library.EngineIni, StringComparison.OrdinalIgnoreCase))
                return "Mod loader: which modules are on or off ([Mods]). In " + where + ".";
            string module = rel.Length == 0 ? null : ForgePath.Name(rel);
            string shown = module != null ? Library.BuiltInModuleName(module) : null;
            if (shown != null) return shown + " settings. In " + where + ".";
            return "Settings file in " + where + ".";
        }

        static string LogDescription(string root, string file) {
            string name = Path.GetFileName(file);
            string rel = RelDir(root, file);
            string where = rel.Length == 0 ? "the game folder" : rel;
            if (name.Equals(ActivityLog.LogFileName, StringComparison.OrdinalIgnoreCase))
                return "Mod Forge activity: installs, toggles, updates and errors.";
            if (name.Equals("Nioh3Engine.log", StringComparison.OrdinalIgnoreCase))
                return "Mod loader log: which modules loaded at game start.";
            string module = rel.Length == 0 ? null : ForgePath.Name(rel);
            string shown = module != null ? Library.BuiltInModuleName(module) : null;
            if (shown != null) return shown + " log. In " + where + ".";
            return "Log file in " + where + ".";
        }

        // What opens a folder, or shows a file in its folder.
        public static IList<ForgeCommand> ShowCommands(string path, bool isFile) {
            if (string.IsNullOrEmpty(path)) throw new IOException("No path to open.");
            string full = Path.GetFullPath(path);
            if (full.Length > 3) full = full.TrimEnd(Path.DirectorySeparatorChar);
            return ForgePlatform.Desktop.Show(full, isFile);
        }

        // Opens a document, or a web page, with the player's own program for it. Null, or what went wrong.
        public static string OpenWith(string target) {
            try {
                bool web = target.StartsWith("https://", StringComparison.Ordinal);
                if (!web && !File.Exists(target)) return ForgePath.Name(target) + " was not found.";
                ForgePlatform.Run(ForgePlatform.Desktop.Open(target), "no program for it was found (xdg-open).");
                return null;
            } catch (Exception e) { return "Could not open " + (target.StartsWith("https://", StringComparison.Ordinal) ? target : ForgePath.Name(target)) + ": " + e.Message; }
        }

        // Re-checks the place right before opening (it may have been deleted since the list was drawn).
        public static bool Open(ForgeLocation loc, out string message) {
            message = null;
            if (loc == null || string.IsNullOrEmpty(loc.Path)) { message = "Choose the Nioh 3 folder first."; return false; }
            bool exists = loc.IsFile ? File.Exists(loc.Path) : Directory.Exists(loc.Path);
            if (!exists) { message = loc.ShownLabel + " was not found: " + loc.Path; return false; }
            try {
                ForgePlatform.Run(ShowCommands(loc.Path, loc.IsFile), "no program for folders was found (xdg-open).");
                return true;
            } catch (Exception e) {
                message = "Could not open " + loc.ShownLabel + ": " + e.Message;
                return false;
            }
        }
    }
}
