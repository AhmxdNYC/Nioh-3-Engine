using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Shrine {
    // What happens when Mod Forge itself breaks, in a program of its own that really ends by it; and how a start beside the game sees the open window.
    static partial class Verify {
        static int Crash(string how, string settings, string root) {
            string page = how == "startup" ? null : "saves";
            CrashGuard.Listen(settings, () => root, () => page);
            string secret = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "made-up.txt");
            if (how == "task") {
                Forget(secret);
                for (int i = 0; i < 50 && !File.Exists(Path.Combine(Path.GetDirectoryName(settings), CrashGuard.LastCrashFile)); i++) { GC.Collect(); GC.WaitForPendingFinalizers(); Thread.Sleep(50); }
                Console.WriteLine("still here");
                return 0;
            }
            if (how == "locked") {  // what broke holds the lock of the activity log
                object gate = typeof(ActivityLog).GetField("Gate", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).GetValue(null);
                Monitor.Enter(gate);
            }
            new Thread(() => { throw new InvalidOperationException("made up: " + secret); }).Start();
            Thread.Sleep(Timeout.Infinite);
            return 0;
        }

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        static void Forget(string secret) {
            var task = Task.Run(() => { throw new InvalidOperationException("made up: " + secret); });
            ((IAsyncResult)task).AsyncWaitHandle.WaitOne();
        }

        static void CrashTests(string temp) {
            string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            var all = new[] { "startup", "window", "task", "locked", "nowhere" }.Select(how => {
                var g = new FakeGame(temp, "crash-" + how);
                string settings = Path.Combine(temp, "crash-state-" + how, "folder.txt");
                if (how == "nowhere") File.WriteAllText(Path.GetDirectoryName(settings), "a file, not a folder");
                else Directory.CreateDirectory(Path.GetDirectoryName(settings));
                string mine = Environment.ProcessPath, dll = typeof(Verify).Assembly.Location;
                var start = new ProcessStartInfo(mine) { RedirectStandardError = true, RedirectStandardOutput = true, UseShellExecute = false };
                if (Path.GetFileNameWithoutExtension(mine).Equals("dotnet", StringComparison.OrdinalIgnoreCase)) start.ArgumentList.Add(dll);
                foreach (string arg in new[] { "--crash", how, settings, g.Dir }) start.ArgumentList.Add(arg);
                start.Environment["DOTNET_DbgEnableMiniDump"] = "0";
                var p = Process.Start(start);
                return new { how, g, settings, p, said = p.StandardOutput.ReadToEndAsync(), wrong = p.StandardError.ReadToEndAsync() };
            }).ToList();
            foreach (var it in all) {
                bool ended = it.p.WaitForExit(30000);
                if (!ended) it.p.Kill();
                Check(ended && (it.how == "task") == (it.p.ExitCode == 0), "a crash (" + it.how + ") ends the program, or only its task, and never hangs");
                var rec = CrashGuard.LoadPendingCrash(it.settings);
                if (it.how == "nowhere") { Check(rec == null && it.wrong.Result.Contains("made up") && !it.wrong.Result.Contains("CrashGuard"), "when nothing can be written the crash itself is still the one that is told"); continue; }
                Check(rec != null && rec.Message.Contains("made up") && rec.ActiveTab == (it.how == "startup" ? "startup" : "saves"), "it is written down with the open page (" + it.how + "): " + (rec == null ? "nothing" : rec.ActiveTab + ", " + rec.Message));
                if (rec == null) continue;
                Check(!rec.Message.Contains(home) && !File.ReadAllText(rec.CrashLogPath).Contains(home), "without the player's own folder: " + rec.Message);
                if (it.how == "locked") continue;
                Check(File.ReadAllText(ActivityLog.LogPath(it.g.Dir)).Contains("[CRASH_CAUGHT]"), "and stands in the activity log");
                using (var f = new ForgeSessionOf(it.settings, it.g.Dir)) Check(f.Shell.Crash != null && f.Shell.Crash.Title.StartsWith("Mod Forge recovered from a crash"), "the next start shows it: " + (f.Shell.Crash == null ? "nothing" : f.Shell.Crash.Title));
            }
        }

        sealed class ForgeSessionOf : IDisposable {
            public readonly ForgeShell Shell;
            public ForgeSessionOf(string settings, string root) { Shell = new ForgeShell(new ForgeStart { SettingsPath = settings, Root = root }, new FakeHost(), work => work()); }
            public void Dispose() { Shell.Stop(); }
        }

        static void WindowLockTests(string temp) {
            string settings = Path.Combine(temp, "window-lock", "folder.txt");
            Check(!WindowLock.IsTaken(settings), "no window is open");
            var first = WindowLock.Take(settings);
            var second = WindowLock.Take(settings);
            Check(WindowLock.IsTaken(settings), "an open window is seen");
            first.Dispose();
            Check(WindowLock.IsTaken(settings), "also the second one, when the first has closed");
            second.Dispose();
            string folder = Path.GetDirectoryName(settings);  // Windows needs no file, so there it is never made
            Check(!WindowLock.IsTaken(settings) && (!Directory.Exists(folder) || Directory.GetFiles(folder).Length == 0), "after the last one nothing is left");
            if (ForgePath.Windows) return;
            File.WriteAllText(Path.Combine(Path.GetDirectoryName(settings), "window-open"), "");
            Check(!WindowLock.IsTaken(settings), "what a crash left is no window");
            string file = Path.Combine(temp, "no-folder");
            File.WriteAllText(file, "x");
            using (WindowLock.Take(Path.Combine(file, "folder.txt"))) Check(!WindowLock.IsTaken(Path.Combine(file, "folder.txt")), "where nothing can be written the window opens all the same");
        }
    }
}
