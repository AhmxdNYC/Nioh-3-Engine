using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // The result of a launch comes only from what the loader wrote after it, in both layouts.
        static void LaunchLogTests(string temp) {
            const string old = "[12:00:00.000] Loader: Nioh3Engine loader, Core API 9\r\n[12:00:01.000] Loader: done: 9 of 9 modules loaded\r\n";
            foreach (bool tidy in new[] { false, true }) {
                var g = new FakeGame(temp, "launch-log-" + tidy);
                string engine = tidy ? EngineLayout.FolderName + "/" : "", settings = Path.Combine(temp, "launch-log-state-" + tidy, "folder.txt");
                g.Put("dinput8.dll", "LOADER");
                g.Put("Nioh3Engine.asi", "ENGINE");
                g.Put(engine + "Nioh3Engine.ini", "[Mods]\r\n");
                g.Put(engine + "Nioh3Engine.log", old);
                Check(EngineLayout.At(g.Dir, "Nioh3Engine.log").Equals(g.At(engine + "Nioh3Engine.log"), StringComparison.OrdinalIgnoreCase), "the log of this layout: " + EngineLayout.At(g.Dir, "Nioh3Engine.log"));
                var s = LaunchTracker.Begin(settings, g.Dir, "Steam", false, new string[0], DateTime.UtcNow);
                LaunchTracker.Evaluate(g.Dir, s, DateTime.UtcNow.AddSeconds(1));
                Check(s.Status == "waiting" && !LaunchTracker.Short(s).Contains("9/9"), "the log of the launch before is not this one's: " + LaunchTracker.Short(s));
                g.Put(engine + "Nioh3Engine.log", old + old.Replace("9 of 9", "7 of 8"));
                LaunchTracker.Evaluate(g.Dir, s, DateTime.UtcNow.AddSeconds(1));
                Check(LaunchTracker.Short(s).Contains("7/8"), "the new lines are: " + LaunchTracker.Short(s));
            }
        }

        // From the click on Uninstall on, Mod Forge writes nothing that would come back after it.
        static void LeavingTests(string temp) {
            var sys = Uninstall.Sys;
            var later = new Queue<Action>();
            bool wait = false;
            using (var f = new ShellFixture(temp, "leaving", work => { if (wait) later.Enqueue(work); else work(); })) {
                try {
                    var side = Use(temp, "leaving");
                    string settings = Path.Combine(side.Side, "state", "folder.txt");
                    var shell = new ForgeShell(new ForgeStart { Root = f.Game.Dir, SettingsPath = settings }, f.Host, work => { if (wait) later.Enqueue(work); else work(); });
                    shell.Session.Open(f.Game.Dir, true);
                    shell.Launch();
                    Check(File.Exists(LaunchTracker.StatePath(settings)) && shell.LastLaunchText != null, "a launch is being watched");
                    shell.Go(ForgeLink.Uninstall);
                    shell.Uninstaller.Options.Single(o => o.Choice == UninstallChoice.Everything).Pick();
                    wait = true;
                    shell.Uninstaller.Start();
                    int waiting = later.Count;
                    shell.Tick(DateTime.UtcNow.AddMinutes(1));
                    shell.Go(ForgeLink.Mods);
                    Check(shell.Uninstaller.Running && later.Count == waiting && shell.Page == ForgeLink.Uninstall, "while it runs nothing else works on the files");
                    wait = false;
                    while (later.Count > 0) later.Dequeue()();
                    Check(!shell.Uninstaller.Running && shell.Uninstaller.DoneText != null && !Directory.Exists(Path.GetDirectoryName(settings)), "everything is removed: " + shell.Uninstaller.NoticeText);
                    var left = Snapshot(f.Game.Dir);
                    shell.Tick(DateTime.UtcNow.AddMinutes(2));
                    shell.SetActive(false);
                    shell.SetActive(true);
                    shell.Session.Prefs.Save(settings);
                    LaunchTracker.Save(settings, new LaunchState());
                    ActivityLog.Record(f.Game.Dir, "LATE", "an answer that came after it");
                    Check(!Directory.Exists(Path.GetDirectoryName(settings)) && Differences(left, Snapshot(f.Game.Dir)) == "", "and nothing comes back while the window is still open");
                } finally {
                    Uninstall.Sys = sys;
                    ActivityLog.Stopped = false;
                }
                LeavingLinuxTests(temp);
                PassthroughTests(f);
            }
        }

        static void LeavingLinuxTests(string temp) {
            string programs = Path.Combine(temp, "leaving-home", "applications"), exe = "/opt/forge/Nioh3ModForge";
            LinuxDesktop.WriteMenuEntry(programs, exe);
            var ours = UninstallSystem.MenuEntry(programs, temp, exe).ToList();
            Check(ours.Count == 2 && ours.All(File.Exists) && ours.Contains(LinuxDesktop.Icon(programs)), "the menu entry goes with its icon");
            Check(!UninstallSystem.MenuEntry(programs, temp, "/opt/other/Forge").Any(), "the entry and icon of another Mod Forge stay");

            string made = Path.Combine(temp, "leaving-demo", "removed files"), trash = Path.Combine(temp, "leaving-demo", "trash");
            Directory.CreateDirectory(made);
            File.WriteAllText(Path.Combine(made, "a.txt"), "a");
            try {
                ForgePlatform.TrashFolder = trash;
                Check(new UninstallSystem().Trash(made) && File.Exists(Path.Combine(trash, "files", "removed files", "a.txt")) && !Directory.Exists(made), "a demo has a trash of its own, on Windows too");
            } finally { ForgePlatform.TrashFolder = null; }
        }

        // Steam's "--launch-game -- %command%": a test or a demo must not start it.
        static void PassthroughTests(ShellFixture f) {
            ProcessStartInfo started = null;
            var hook = GameLauncher.StartHook;
            try {
                GameLauncher.StartHook = info => started = info;
                LaunchGuard.LaunchPassthroughOrConfigured(new[] { f.Game.At("Nioh3.exe"), "-a", "b c" }, f.Settings, f.Game.Dir);
                Check(started != null && started.FileName == f.Game.At("Nioh3.exe") && started.Arguments == "-a \"b c\"", "the command after --launch-game goes through the same start as every other one");
            } finally { GameLauncher.StartHook = hook; }

            // What the game ended with is what Mod Forge ends with, and shrine.sh hears that the game was started (its file goes), but the game not.
            string waiting = Path.Combine(f.Game.Dir, "nioh3-forge.waiting");
            string ask = ForgePath.Windows ? "if defined N3_FORGE_WAITING (exit 5) else exit 99" : "[ -z \"$N3_FORGE_WAITING\" ] || exit 5; exit 99";  // 5: the game sees it too
            string[] game = ForgePath.Windows ? new[] { Path.Combine(Environment.SystemDirectory, "cmd.exe"), "/d", "/c", ask } : new[] { "/bin/sh", "-c", ask };
            var prefs = ForgePrefs.Load(f.Settings);
            bool check = prefs.AutoUpdateOnStartup;
            try {
                GameLauncher.StartHook = null;
                prefs.AutoUpdateOnStartup = false;
                prefs.Save(f.Settings);
                File.WriteAllText(waiting, "");
                Environment.SetEnvironmentVariable(LaunchGuard.WaitingVariable, waiting);
                int? code = new ForgeStart { SettingsPath = f.Settings, Root = f.Game.Dir }.RunWithoutWindow(new[] { "--launch-game", "--" }.Concat(game).ToArray());
                Check(code == 99, "the game's own exit code is passed on, also 99, and the game does not see the file (got " + code + ")");
                Check(!File.Exists(waiting) && string.IsNullOrEmpty(Environment.GetEnvironmentVariable(LaunchGuard.WaitingVariable)), "shrine.sh hears that the game was started");

                File.WriteAllText(waiting, "");
                Environment.SetEnvironmentVariable(LaunchGuard.WaitingVariable, waiting);
                bool broke = false;
                try { LaunchGuard.LaunchPassthroughOrSteam(new[] { f.Game.At("no such program") }); } catch (System.ComponentModel.Win32Exception) { broke = true; }
                Check(broke && File.Exists(waiting), "a game that could not be started is left to shrine.sh");
                File.WriteAllText(waiting, "text");
                LaunchGuard.StopWaiting();
                Check(File.Exists(waiting), "a file with something in it is never removed for this");
            } finally {
                Environment.SetEnvironmentVariable(LaunchGuard.WaitingVariable, null);
                GameLauncher.StartHook = hook;
                prefs.AutoUpdateOnStartup = check;
                prefs.Save(f.Settings);
                File.Delete(waiting);
            }
        }
    }
}
