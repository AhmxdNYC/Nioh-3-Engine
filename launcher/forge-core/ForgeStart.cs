using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // How Mod Forge was started, and what it does before a window shows. The same for every window.
    public sealed class ForgeStart {
        public string Root;          // --root: this game folder, for this run only
        public string SettingsPath;  // the file with the chosen game folder; everything else Mod Forge remembers is beside it
        public IList<string> Files = new string[0];  // mod files dropped on the icon, or given as arguments
        public long? AfterUpdate;    // --after-update: opened again by the updater, which started at this time (ticks)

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
            return new ForgeStart {
                Files = files, Ignored = ignored,
                Root = string.IsNullOrEmpty(root) ? null : EngineLayout.FindGame(root) ?? root, SettingsPath = Value(args, "--settings") ?? DefaultSettingsPath(),
                AfterUpdate = long.TryParse(Value(args, "--after-update"), System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out since) ? since : (long?)null
            };
        }

        static readonly string[] WithValue = { "--root", "--settings", "--after-update" }, Alone = { "--demo", "--tidy", "--fullscreen", "--selftest" };
        static readonly string[] OldWithValue = { "--tab", "--search", "--shot", "--port" }, OldAlone = { "--web", "--no-browser" };  // the older Mod Forges; still in shortcuts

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
