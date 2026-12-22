using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Everything that Windows and Linux do differently. Each part has a Windows and a Linux version (PlatformWindows.cs, PlatformLinux.cs);
    // the rest of the code asks ForgePlatform and does not know which one it got.
    public static class ForgePlatform {
        public static IGameProcess Game = ForgePath.Windows ? (IGameProcess)new WindowsGameProcess() : new LinuxGameProcess("/proc");
        public static IForgePlaces Places = ForgePath.Windows ? (IForgePlaces)new WindowsPlaces()
            : new LinuxPlaces(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), Environment.GetEnvironmentVariable);

        public static IForgeDesktop Desktop = ForgePath.Windows ? (IForgeDesktop)new WindowsDesktop() : new LinuxDesktop(ForgePath.OnPath);

        // A demo puts what it removes in here, not in the Recycle Bin or the trash of this PC. null: the real one.
        public static string TrashFolder;

        // Starts the first of the commands that works. An error says what is missing. It can take seconds: not on the window's thread.
        public static void Run(IList<ForgeCommand> commands, string missing) {
            string last = null;
            foreach (var command in commands) {
                try {
                    using (var p = System.Diagnostics.Process.Start(command.Start))
                        if (!command.CanFail || p == null || !p.WaitForExit(3000) || p.ExitCode == 0) return;  // still there: it works
                        else last = Path.GetFileName(command.Start.FileName) + " ended with error " + p.ExitCode + ".";
                } catch (Exception error) { last = error.Message; }
            }
            throw new IOException(last ?? missing);
        }

        // The program that is running (Nioh3ModForge.exe, or the Linux one).
        public static string ExePath() {
#if NET
            string image = Environment.GetEnvironmentVariable("APPIMAGE");  // an AppImage runs from a folder that is gone afterwards
            return !ForgePath.Windows && !string.IsNullOrEmpty(image) && File.Exists(image) ? image : Environment.ProcessPath;
#else
            return typeof(ForgePlatform).Assembly.Location;
#endif
        }
        // Steam's full-screen mode for handhelds: one window at a time, no desktop, no file manager behind it.
        public static bool IsGameMode() { return !ForgePath.Windows && IsGameMode(Environment.GetEnvironmentVariable); }
        internal static bool IsGameMode(Func<string, string> env) {
            foreach (string v in new[] { "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP" })
                if ((env(v) ?? "").Split(':').Any(d => d.Trim().Equals("gamescope", StringComparison.OrdinalIgnoreCase))) return true;
            return !string.IsNullOrEmpty(env("GAMESCOPE_WAYLAND_DISPLAY"));  // programs started from Steam there
        }

        public static string ExeDir() {
            string exe = ExePath();
            return string.IsNullOrEmpty(exe) ? null : Path.GetDirectoryName(exe);
        }
    }

    public interface IGameProcess {
        int[] Pids();                  // the running Nioh 3 processes, sorted; null when the processes cannot be listed
        bool IsGame(int pid);
        bool HasSignal { get; }        // false: no reload event here (Linux); the game sees the trigger file (LiveBridge.WriteTriggerFile)
        bool Signal(string name);
        bool Listening(string name);   // the game takes changes while it runs
    }

    // Folders outside the game folder. Always full paths, or null when there is no such folder: never one relative to the current folder.
    public interface IForgePlaces {
        string State { get; }                          // Mod Forge's own small files
        string Snapshots { get; }                      // save backups
        string Programs { get; }                       // the list of programs of the desktop: the Start menu
        IEnumerable<string> GameFolders();             // where Nioh 3 may be installed
        string SaveRoot(string gameFolder);            // the game's Savedata; gameFolder may be null
        string SaveLibrary(string gameFolder);         // the in-game Save Manager's slots
    }
}
