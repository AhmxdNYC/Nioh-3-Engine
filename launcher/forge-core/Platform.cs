using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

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

        // A test or a demo gets the helper that cleans up after an uninstall in here (true = it counts as started). null: it is really started.
        public static Func<ProcessStartInfo, bool> StartHelper;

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

        // Tells the player something when Mod Forge has no window to say it in. False: nothing here can show it. Never throws.
        // Windows: comes back when the player has closed the message. Linux: the message stays when Mod Forge ends.
        public static bool Tell(string title, string text) {
            try {
                if (TellHook != null) return TellHook(title ?? "", text ?? "");
                if (ForgePath.Windows) return MessageBoxW(IntPtr.Zero, text ?? "", title ?? "", MB_ICONERROR | MB_TASKMODAL | MB_SETFOREGROUND) != 0;
                return ShowFirst(new LinuxDesktop(ForgePath.OnPath).Tell(title ?? "", text ?? ""));
            } catch { return false; }
        }
        public static Func<string, string, bool> TellHook;  // tests: instead of the desktop
        const uint MB_ICONERROR = 0x10, MB_TASKMODAL = 0x2000, MB_SETFOREGROUND = 0x10000;
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int MessageBoxW(IntPtr owner, string text, string title, uint type);

        // The first one that is still there after a moment, or has ended well. A message the player closes later may end with an error: it was seen.
        internal static bool ShowFirst(IList<ForgeCommand> commands, int waitMs = 1000) {
            foreach (var command in commands) {
                try {
                    using (var p = System.Diagnostics.Process.Start(command.Start)) if (p != null && (!p.WaitForExit(waitMs) || p.ExitCode == 0)) return true;
                } catch (Exception) { }  // not installed after all: the next one
            }
            return false;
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
        bool Uses(string root, string dll);  // the game that runs now has this DLL of the game folder `root` loaded
    }

    // Folders outside the game folder. Always full paths, or null when there is no such folder: never one relative to the current folder.
    // A program that is one file reads its parts out of that file when each is first used. Once the file has been moved (an uninstall) or another
    // one is in its place (Setup or the updater, while the window is open) it cannot do that any more, and what needs a new part fails.
    // So everything is read before.
    public static class ProgramParts {
#if NET
        static readonly object Gate = new object();
        static bool loaded;
#endif
        public static void Load() {
#if NET
            if (typeof(ProgramParts).Assembly.Location.Length > 0) return;  // not one file
            lock (Gate) {
                if (loaded) return;
                var seen = new HashSet<string>(StringComparer.Ordinal);
                var next = new Queue<System.Reflection.Assembly>(AppDomain.CurrentDomain.GetAssemblies());
                while (next.Count > 0)
                    foreach (var part in next.Dequeue().GetReferencedAssemblies()) {
                        if (!seen.Add(part.FullName)) continue;
                        try { next.Enqueue(System.Reflection.Assembly.Load(part)); }
                        catch (IOException) { } catch (BadImageFormatException) { }  // named, but not in the program: it cannot be used either
                    }
                loaded = true;
            }
#endif
        }

        // The window is there first.
        public static void LoadSoon() {
            new System.Threading.Thread(Load) { IsBackground = true, Priority = System.Threading.ThreadPriority.BelowNormal, Name = "parts" }.Start();
        }
    }

    public interface IForgePlaces {
        string State { get; }                          // Mod Forge's own small files
        string Snapshots { get; }                      // save backups
        string Programs { get; }                       // the list of programs of the desktop: the Start menu
        string Desktop { get; }                        // where the player's own shortcuts are; null: not looked at
        IEnumerable<string> GameFolders();             // where Nioh 3 may be installed
        string SaveRoot(string gameFolder);            // the game's Savedata; gameFolder may be null
        string SaveLibrary(string gameFolder);         // the in-game Save Manager's slots
    }
}
