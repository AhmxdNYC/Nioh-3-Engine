using System;
using System.IO;
using System.Linq;

namespace Shrine {
    // How Mod Forge was started, and what it does before a window shows. The same for every window.
    public sealed class ForgeStart {
        public string Root;          // --root: this game folder, for this run only
        public string SettingsPath;  // the file with the chosen game folder; everything else Mod Forge remembers is beside it
        public long? AfterUpdate;    // --after-update: opened again by the updater, which started at this time (ticks)

        public static string DefaultSettingsPath() {
            string dir = ForgePlatform.Places.State;
            if (string.IsNullOrEmpty(dir)) throw new IOException("Mod Forge found no folder for its own files: this user has no home folder.");
            return Path.Combine(dir, "game-folder.txt");
        }

        public static ForgeStart Of(string[] args) {
            long since;
            string root = Value(args, "--root");
            return new ForgeStart {
                Root = string.IsNullOrEmpty(root) ? null : EngineLayout.FindGame(root) ?? root, SettingsPath = Value(args, "--settings") ?? DefaultSettingsPath(),
                AfterUpdate = long.TryParse(Value(args, "--after-update"), System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out since) ? since : (long?)null
            };
        }

        static string Value(string[] args, string name) {
            for (int i = 0; i < args.Length - 1; i++) if (string.Equals(args[i], name, StringComparison.OrdinalIgnoreCase)) return args[i + 1];
            return null;
        }

        string Saved() {
            try { return File.Exists(SettingsPath) ? File.ReadAllText(SettingsPath).Trim() : null; } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }
        }

        // The game folder to open: the one asked for, the one of the last time, the one this program is in, or where Steam puts it. Null: the player has to choose.
        public string FindGame() {
            if (!string.IsNullOrEmpty(Root)) return Root;
            return new[] { Saved(), ForgePlatform.ExeDir() }.Concat(ForgePlatform.Places.GameFolders()).Where(d => !string.IsNullOrEmpty(d)).Select(EngineLayout.FindGame).FirstOrDefault(d => d != null);
        }

        // Started by the game, by Steam or by the Mod Forge it replaces (--launch-game, --check-update-prompt, --finish-update): what to exit with, or null when the player wants the window.
        public int? RunWithoutWindow(string[] args) {
            int? updated = SelfUpdate.Run(args, ForgePlatform.ExePath(), Root, SettingsPath);
            if (updated != null) return updated;
            bool prompt = args.Contains("--check-update-prompt", StringComparer.OrdinalIgnoreCase);
            if (!prompt && !args.Contains("--launch-game", StringComparer.OrdinalIgnoreCase)) return null;
            int code = LaunchGuard.RunLaunchWrapper(SettingsPath, Root, args, prompt);
            return code == 99 ? (int?)null : code;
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
