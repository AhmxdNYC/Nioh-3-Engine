using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // The window of Mod Forge is open: a start beside the game (--check-update-prompt) shows no second one. The system lets go of it with the
    // program, also after a crash. Windows: the name the older Mod Forge knows too. Linux: a file beside the settings, because Steam starts
    // programs in a session of their own.
    public sealed class WindowLock : IDisposable {
        const string Name = "Local\\Nioh3ModForgeInteractive", FileName = "window-open";
        readonly IDisposable held;
        readonly string file;
        WindowLock(IDisposable held, string file) { this.held = held; this.file = file; }

        static string FileFor(string settingsPath) { return Path.Combine(CrashGuard.StateDir(settingsPath), FileName); }

        // Never in the way of the window: what cannot be held is not.
        public static WindowLock Take(string settingsPath) {
            try {
                if (ForgePath.Windows) return new WindowLock(new System.Threading.Mutex(false, Name), null);
                string file = FileFor(settingsPath);
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                return new WindowLock(new FileStream(file, FileMode.OpenOrCreate, FileAccess.Read, FileShare.Read), file);  // shared: two windows both count
            } catch { return new WindowLock(null, null); }
        }

        public static bool IsTaken(string settingsPath) {
            try {
                if (ForgePath.Windows) {
                    System.Threading.Mutex there;
                    if (!System.Threading.Mutex.TryOpenExisting(Name, out there)) return false;
                    there.Dispose();
                    return true;
                }
                string file = FileFor(settingsPath);
                if (!File.Exists(file)) return false;
                try { new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.None).Dispose(); return false; }  // nobody holds it: left by a crash
                catch (FileNotFoundException) { return false; }
                catch (IOException) { return true; }
            } catch { return false; }
        }

        public void Dispose() {
            if (held == null) return;
            held.Dispose();
            if (file == null) return;
            try { using (new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.None)) File.Delete(file); } catch (IOException) { } catch (UnauthorizedAccessException) { }  // the last window
        }
    }

    // How Mod Forge was started, and what it does before a window shows. The same for every window.
    public sealed class ForgeStart {
        public string Root;          // --root: this game folder, for this run only
        public string SettingsPath;  // the file with the chosen game folder; everything else Mod Forge remembers is beside it
        public IList<string> Files = new string[0];  // mod files dropped on the icon, or given as arguments
        public long? AfterUpdate;    // --after-update: opened again by the updater, which started at this time (ticks)

        public string Tab;           // --tab: the page to open, one of the names in ForgeLink
        public string Search;        // --search: typed into the search of that page
        public string Shot;          // --shot: draw the window into this picture and end. Such a start looks for no updates and makes no menu entry

        internal IList<string> Ignored = new string[0];  // options Mod Forge does not have (any more); the start writes them into the activity log

        internal string Program = ForgePlatform.ExePath();  // this Mod Forge; a test has another one

        public static string DefaultSettingsPath() {
            string dir = ForgePlatform.Places.State;
            if (string.IsNullOrEmpty(dir)) throw new IOException("Mod Forge found no folder for its own files: this user has no home folder.");
            return Path.Combine(dir, "game-folder.txt");
        }

        public static ForgeStart Of(string[] args) {
            long since;
            string root = Value(args, "--root");
            IList<string> ignored;
            var files = FilesOf(args, out ignored);
            var start = new ForgeStart {
                Files = files, Ignored = ignored,
                Root = string.IsNullOrEmpty(root) ? null : EngineLayout.FindGame(root) ?? root, SettingsPath = Value(args, "--settings") ?? DefaultSettingsPath(),
                AfterUpdate = long.TryParse(Value(args, "--after-update"), System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out since) ? since : (long?)null
            };
            start.ReadView(args);
            return start;
        }

        // What the window shows first.
        public void ReadView(string[] args) {
            string tab = ViewValue(args, "--tab"), shot = ViewValue(args, "--shot");
            Tab = tab == null ? null : Pages.FirstOrDefault(p => p.Equals(tab, StringComparison.OrdinalIgnoreCase));
            if (tab != null && Tab == null) Ignored = Ignored.Concat(new[] { "--tab" }).ToList();
            Search = ViewValue(args, "--search");
            try { Shot = string.IsNullOrEmpty(shot) ? null : Path.GetFullPath(shot); } catch (ArgumentException) { } catch (NotSupportedException) { } catch (IOException) { }
        }
        public static void MakeFolderFor(string file) { Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(file))); }

        static readonly string[] Pages = { ForgeLink.Mods, ForgeLink.Settings, ForgeLink.Hotkeys, ForgeLink.Saves, ForgeLink.Folders, ForgeLink.Tools, ForgeLink.Uninstall };
        static string ViewValue(string[] args, string name) {
            string value = Value(args, name);
            return value == null || value.StartsWith("-", StringComparison.Ordinal) ? null : value;
        }

        static readonly string[] WithValue = { "--root", "--settings", "--after-update" }, Alone = { "--demo", "--tidy", "--fullscreen", "--selftest" };
        static readonly string[] View = { "--tab", "--search", "--shot" };
        static readonly string[] OldWithValue = { "--port" }, OldAlone = { "--web", "--no-browser" };  // the older Mod Forges; still in shortcuts

        static bool Is(string arg, string[] options) { return options.Contains(arg, StringComparer.OrdinalIgnoreCase); }

        // Everything that is not an option or the value of one. After "--" also a name that starts with "-", unless that is the command of the game
        // (--launch-game -- %command%). Of an option nobody knows, the next word is its value, but never a mod: that is installed.
        static IList<string> FilesOf(string[] args, out IList<string> ignored) {
            var files = new List<string>();
            var unknown = new List<string>();
            ignored = unknown;
            if (args.Any(IsWrapper)) return files;
            int end = Array.IndexOf(args, "--");
            for (int i = 0; i < args.Length; i++) {
                if (i == end || args[i].Length == 0) continue;
                bool option = (end < 0 || i < end) && args[i][0] == '-';
                if (!option) try { files.Add(Path.GetFullPath(args[i])); } catch (ArgumentException) { } catch (NotSupportedException) { } catch (IOException) { }
                else if (Is(args[i], WithValue)) i++;
                else if (Is(args[i], View)) { if (i + 1 < args.Length && !args[i + 1].StartsWith("-", StringComparison.Ordinal)) i++; }
                else if (!Is(args[i], Alone)) {
                    unknown.Add(args[i].Split('=')[0]);
                    string next = i + 1 < args.Length ? args[i + 1] : "";
                    if (next.StartsWith("-", StringComparison.Ordinal) || args[i].IndexOf('=') >= 0 || Is(args[i], OldAlone)) continue;
                    if (Is(args[i], OldWithValue) || !IsMod(next)) i++;
                }
            }
            return files;
        }

        // The name of a mod file, also of one that is gone (that is said then), or something that is there.
        static bool IsMod(string word) {
            if (word.Length == 0) return false;
            try { return ForgeShell.ModFiles.Contains(Path.GetExtension(word).TrimStart('.'), StringComparer.OrdinalIgnoreCase) || File.Exists(word) || Path.IsPathRooted(word) && Directory.Exists(word); }
            catch (ArgumentException) { return false; }
        }
        static bool IsWrapper(string arg) { return arg.Equals("--launch-game", StringComparison.OrdinalIgnoreCase) || arg.Equals("--check-update-prompt", StringComparison.OrdinalIgnoreCase); }

        static string Value(string[] args, string name) {
            for (int i = 0; i < args.Length - 1 && args[i] != "--"; i++) if (string.Equals(args[i], name, StringComparison.OrdinalIgnoreCase)) return args[i + 1];
            return null;
        }

        string Saved() {
            try { return File.Exists(SettingsPath) ? File.ReadAllText(SettingsPath).Trim() : null; } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }
        }

        // The game folder to open: the one asked for, the one of the last time, the one this program is in, or where Steam puts it. Null: the player has to choose.
        public string FindGame() {
            if (!string.IsNullOrEmpty(Root)) return Root;
            return EngineLayout.FindGame(Saved()) ?? EngineLayout.FindGameOf(Program) ?? ForgePlatform.Places.GameFolders().Select(EngineLayout.FindGame).FirstOrDefault(d => d != null);
        }

        // Started by the game, by Steam or by the Mod Forge it replaces (--launch-game, --check-update-prompt, --finish-update): what to exit with, or null when the player wants the window.
        public int? RunWithoutWindow(string[] args) {
            int? updated = SelfUpdate.Run(args, ForgePlatform.ExePath(), Root, SettingsPath);
            if (updated != null) return updated;
            bool prompt = args.Contains("--check-update-prompt", StringComparer.OrdinalIgnoreCase);
            if (!prompt && !args.Contains("--launch-game", StringComparer.OrdinalIgnoreCase)) return null;
            Repair();
            return LaunchGuard.RunLaunchWrapper(SettingsPath, Root, args, prompt);
        }

        // Every start puts right what older versions left in the game folder; also the one at the start of the game.
        public void Repair() {
            string root = !string.IsNullOrEmpty(Root) ? Root : Saved();
            try {
                LegacyAsiRepair.Run(root);
                RdbSkins.RefreshBodyMasksIfStale(root);
            } catch { }
        }
    }
}
