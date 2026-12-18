using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace Shrine {
    public sealed class ForgeLocation {
        public string Group;
        public string Label;
        public string Description;
        public string Path;      // null when it cannot be known (no game folder chosen)
        public bool IsFile;
        public bool Exists;
    }

    // Tools > Folders & files: every place the mod suite and Mod Forge read or write, resolved the way the rest of Mod Forge
    // already does it (Library.ModuleDirs/plugins, RdbSkins.SkinsFolder, Settings.ResolveModuleIni, crashupload.cpp's
    // <EngineFix dir>\Nioh3CrashReports, CrashGuard.StateDir, SaveSnapshotStore, UpdateCheck/Clash backups). Nothing here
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

        // Where Nioh3EngineFix.dll lives: Performance\EngineFix (layout 2) or the game folder (layout 1). Its crash reports,
        // log and Nioh3Reports sit beside it (crashupload.cpp / reportsend.cpp use the folder of the module).
        public static string EngineFixDir(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string ef = Path.Combine(root, "Performance", "EngineFix");
            if (Directory.Exists(ef)) return ef;
            return File.Exists(Path.Combine(root, "Nioh3EngineFix.asi")) ? root : ef;
        }

        // First existing of <EngineFix dir>\Nioh3CrashReports and <game>\Nioh3CrashReports (DiagnosticsBundle reads both).
        public static string CrashReportsDir(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string primary = Path.Combine(EngineFixDir(root), "Nioh3CrashReports");
            string legacy = Path.Combine(root, "Nioh3CrashReports");
            if (Directory.Exists(primary)) return primary;
            if (Directory.Exists(legacy)) return legacy;
            return primary;
        }

        // Newest shrine-update-backup-<stamp> folder the mod updater (UpdateCheck.ApplyModZipUpdate) left, or null.
        public static string LatestUpdateBackup(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
            try {
                return Directory.EnumerateDirectories(root, "shrine-update-backup-*")
                    .Where(d => !AtomicIo.IsLink(d))
                    .OrderByDescending(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)
                    .FirstOrDefault();
            } catch { return null; }
        }

        public static List<ForgeLocation> Resolve(string root, string settingsPath) {
            var list = new List<ForgeLocation>();
            bool game = !string.IsNullOrEmpty(root) && Directory.Exists(root);
            if (game) root = Path.GetFullPath(root);
            Func<string, string> G = rel => game ? (rel.Length == 0 ? root : Path.Combine(root, rel)) : null;

            // Game & mods
            Add(list, GroupGame, "Nioh 3 game folder", "Where Nioh3.exe lives. The mod folders below are all inside it.", G(""), false);
            Add(list, GroupGame, "Mods", "Gameplay mods (Boss Rematch, Training, meters...). One subfolder per mod.", G("Mods"), false);
            Add(list, GroupGame, "Performance", "Engine Fix performance modules. One subfolder per module.", G("Performance"), false);
            Add(list, GroupGame, "Performance\\EngineFix", "Engine Fix: its DLL, Nioh3EngineFix.ini, log and crash files.", G(Path.Combine("Performance", "EngineFix")), false);
            Add(list, GroupGame, "Performance\\FpsShaders", "Shader Optimizer & VRS module and its settings.", G(Path.Combine("Performance", "FpsShaders")), false);
            Add(list, GroupGame, "UI", "UI and HUD modules.", G("UI"), false);
            Add(list, GroupGame, "Outfit mods (" + RdbSkins.SkinsFolder + ")", "Outfit and skin mods Mod Forge manages, one folder per outfit.", G(RdbSkins.SkinsFolder), false);
            Add(list, GroupGame, "Loose File Loader folder (mods)", "Kassent's Loose File Loader reads replacement game files from <game>\\mods (the same folder as Mods on Windows).", G("mods"), false);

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
            Add(list, GroupLogs, "Crash reports (Nioh3CrashReports)", "Game crash reports Engine Fix writes beside its DLL.", game ? CrashReportsDir(root) : null, false);
            Add(list, GroupLogs, "Sent reports (Nioh3Reports)", "Copies of the bug reports sent from the in-game menu, and reports.log.", game ? Path.Combine(EngineFixDir(root), "Nioh3Reports") : null, false);
            string state = CrashGuard.StateDir(settingsPath);
            Add(list, GroupLogs, "Mod Forge crash logs", "Logs written when Mod Forge itself crashes.", Path.Combine(state, "crashes"), false);

            // Saves & backups
            Add(list, GroupBackups, "Nioh 3 save folder", "The game's live Savedata (the folder the Saves tab backs up).", SaveSnapshotStore.DefaultSaveRoot(), false);
            Add(list, GroupBackups, "Save backups (snapshots)", "Save snapshots made from the Saves tab.", SaveSnapshotStore.SnapshotRoot(), false);
            Add(list, GroupBackups, "In-game save library", "Save slots stored by the in-game Save Manager.", SaveSnapshotStore.InGameLibraryRoot(), false);
            string upd = game ? LatestUpdateBackup(root) : null;
            Add(list, GroupBackups, "Latest mod update backup", "Old files the mod updater replaced (shrine-update-backup-<date>).",
                upd, false);   // null when there is none: '<' and '>' are not path characters
            Add(list, GroupBackups, "Old .asi backups", "Stale .asi copies moved out of update, scripts and plugins.", G("Nioh3-old-asi-backup"), false);
            Add(list, GroupBackups, "Loader fix backup", "Loader files saved before Mod Forge fixed an ASI loader clash.", G("shrine-coexist-backup"), false);
            Add(list, GroupBackups, "Original root.rdb", "Untouched copy of the game's root.rdb, kept while outfit mods are baked in.",
                G(Path.Combine("package", "root.rdb" + RdbSkins.OrigSuffix)), true);

            // Mod Forge
            Add(list, GroupForge, "Mod Forge data folder", "Mod Forge's saved game folder, preferences and state.", state, false);
            string exe = null;
            try { exe = typeof(ForgeFolders).Assembly.Location; } catch { }
            Add(list, GroupForge, "Mod Forge program", "The Nioh3ModForge.exe you are running.", string.IsNullOrEmpty(exe) ? null : exe, true);
            return list;
        }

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
                AddFiles(found, root, pattern);
                foreach (string group in Library.ModuleDirs) {
                    string gd = Path.Combine(root, group);
                    if (!Directory.Exists(gd) || AtomicIo.IsLink(gd)) continue;
                    foreach (string sub in Directory.EnumerateDirectories(gd).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)) {
                        string name = Path.GetFileName(sub);
                        if (string.IsNullOrEmpty(name) || name[0] == '.' || AtomicIo.IsLink(sub)) continue;
                        AddFiles(found, sub, pattern);
                    }
                }
                AddFiles(found, Path.Combine(root, "plugins"), pattern);
            } catch { }
            return found.Take(MaxListedFiles).ToList();
        }

        static void AddFiles(List<string> found, string dir, string pattern) {
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
            string ext = pattern.StartsWith("*", StringComparison.Ordinal) ? pattern.Substring(1) : pattern;
            // EnumerateFiles("*.ini") also matches "*.ini_old" style 8.3 names; keep only the exact extension
            foreach (string f in Directory.EnumerateFiles(dir, pattern).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
                if (f.EndsWith(ext, StringComparison.OrdinalIgnoreCase) && !AtomicIo.IsLink(f)) found.Add(f);
        }

        static string RelDir(string root, string file) {
            string dir = Path.GetDirectoryName(file) ?? "";
            string prefix = root.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (dir.Equals(root.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase)) return "";
            return dir.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) ? dir.Substring(prefix.Length) : dir;
        }

        static string IniDescription(string root, string file) {
            string name = Path.GetFileName(file);
            string rel = RelDir(root, file);
            string where = rel.Length == 0 ? "the game folder" : rel;
            if (name.Equals(Library.EngineIni, StringComparison.OrdinalIgnoreCase))
                return "Mod loader: which modules are on or off ([Mods]). In " + where + ".";
            string module = rel.Length == 0 ? null : Path.GetFileName(rel);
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
            string module = rel.Length == 0 ? null : Path.GetFileName(rel);
            string shown = module != null ? Library.BuiltInModuleName(module) : null;
            if (shown != null) return shown + " log. In " + where + ".";
            return "Log file in " + where + ".";
        }

        // explorer.exe "<folder>" opens a folder; explorer.exe /select,"<file>" opens its folder with the file selected.
        public static ProcessStartInfo ExplorerCommand(string path, bool isFile) {
            if (string.IsNullOrEmpty(path)) throw new IOException("No path to open.");
            string full = Path.GetFullPath(path);
            if (full.Length > 3) full = full.TrimEnd(Path.DirectorySeparatorChar);
            if (full.IndexOf('"') >= 0) throw new IOException("That path cannot be opened.");
            string args = isFile ? "/select,\"" + full + "\"" : "\"" + full + "\"";
            string explorer = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "explorer.exe");
            if (!File.Exists(explorer)) explorer = "explorer.exe";
            return new ProcessStartInfo(explorer, args) { UseShellExecute = false };
        }

        // Re-checks the place right before opening (it may have been deleted since the list was drawn).
        public static bool Open(ForgeLocation loc, out string message) {
            message = null;
            if (loc == null || string.IsNullOrEmpty(loc.Path)) { message = "Choose the Nioh 3 folder first."; return false; }
            bool exists = loc.IsFile ? File.Exists(loc.Path) : Directory.Exists(loc.Path);
            if (!exists) { message = loc.Label + " was not found: " + loc.Path; return false; }
            try {
                using (Process.Start(ExplorerCommand(loc.Path, loc.IsFile))) { }
                return true;
            } catch (Exception e) {
                message = "Could not open " + loc.Label + ": " + e.Message;
                return false;
            }
        }
    }
}
