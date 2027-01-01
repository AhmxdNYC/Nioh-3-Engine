using System;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // Runs every check, also after a failed one. Exit code 0 = all passed. An argument runs only the groups with that text in the name.
        static int Main(string[] args) {
            Environment.SetEnvironmentVariable("N3_NO_REAL_SEND", "1");  // never the real report site (ForgeNet)
            ForgeAudio.HeadlessSilent = true;
            ActivityLog.RateLimitOn = false;
            if (args.Length == 4 && args[0] == "--uninstall") return UninstallMadeUpGame(args[1], args[2], args[3]);  // release/tests/test_uninstall.py
            if (args.Length == 4 && args[0] == "--crash") return Crash(args[1], args[2], args[3]);  // CrashTests starts itself again
            if (args.Length == 4 && args[0] == "--named-save") return MakeNamedSave(args[1], args[2], args[3]);  // mod/saves/tests/test_forge_library.py
            if (args.Length == 2 && args[0] == "--end-game") return EndRealGame(int.Parse(args[1]));
            string temp = Path.Combine(Path.GetTempPath(), "forge-core-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            OwnPlaces(temp);
            try {
                foreach (var group in CoreGroups.Concat(new Action<string>[] { WindowLockTests, CrashTests, DroppedFilesTests, PackFilesTests, TrialTests })) {
                    if (args.Length > 0 && group.Method.Name.IndexOf(args[0], StringComparison.OrdinalIgnoreCase) < 0) continue;
                    LiveBridge.GameRunningOverride = () => false;  // the real game may be running on this PC
                    try { group(temp); }
                    catch (Exception error) { Fail(group.Method.Name + " stopped: " + error); }
                }
            } finally { try { Directory.Delete(temp, true); } catch (IOException) { } catch (UnauthorizedAccessException) { } }
            Note(fails == 0 ? "CORE " + PassCount() + "/" + PassCount() : "CORE FAIL " + fails + " (passed " + PassCount() + ")");
            return fails == 0 ? 0 : 1;
        }

        // By hand, on a real Proton: ends the running program with this PID as Mod Forge does. It must be called Nioh3.exe, so take a small
        // Windows program with that name that writes down its WM_CLOSE. Prints what the activity log got and how long it took.
        static int EndRealGame(int pid) {
            string root = Path.Combine(Path.GetTempPath(), "forge-core-end-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(root);
            try {
                if (!ForgePlatform.Game.IsGame(pid)) { Console.WriteLine("PID " + pid + " is not a running Nioh3.exe"); return 2; }
                var time = System.Diagnostics.Stopwatch.StartNew();
                int[] left = LiveBridge.EndGame(new[] { pid }, 5000, root);
                Console.WriteLine((left.Length == 0 ? "ended after " : "still there after ") + time.ElapsedMilliseconds + " ms");
                string log = ActivityLog.LogPath(root);
                Console.Write(File.Exists(log) ? File.ReadAllText(log) : "nothing in the activity log" + Environment.NewLine);
                return left.Length == 0 ? 0 : 1;
            } finally { Directory.Delete(root, true); }
        }
    }
}
