using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        static void ForgePathTests(string temp) {
            Check(ForgePath.CommandLine(new[] { "a", "b c", "", "say \"hi\"", "C:\\x y\\", "a\\\"b" }) == "a \"b c\" \"\" \"say \\\"hi\\\"\" \"C:\\x y\\\\\" \"a\\\\\\\"b\"", "arguments with spaces, quotes and slashes stay one argument each");
        }

        static void LinuxLaunchTests(string temp) {
            Check(LinuxLaunch.Split("a 'b c' \"d \\\"e\\\"\" f\\ g ''").SequenceEqual(new[] { "a", "b c", "d \"e\"", "f g", "" }), "a command line is split like a shell does");
            Check(ErrorOf(() => LinuxLaunch.Split("a 'b")) != null && ErrorOf(() => LinuxLaunch.Split("a\\")) != null, "an unmatched quote is an error");
            var words = new[] { "--game", "it's", "a b", "", "x=y" };
            Check(LinuxLaunch.Split(LinuxLaunch.Join(words)).SequenceEqual(words), "arguments are shown so that they are read the same again");

            var env = new Dictionary<string, string>();
            var run = LinuxLaunch.Take(new[] { "PROTON_LOG=1", "gamemoderun", "--opt=x", "heroic://launch?x=y", "%COMMAND%", "B=2" }, env);
            Check(run.SequenceEqual(new[] { "gamemoderun", "--opt=x", "heroic://launch?x=y", "B=2" }) && env.Count == 1 && env["PROTON_LOG"] == "1", "NAME=value before %command% is a variable; everything else is an argument");
            Check(LinuxLaunch.MergeOverride(null) == "dinput8=n,b" && LinuxLaunch.MergeOverride("d3d11=n;") == "d3d11=n;dinput8=n,b" && LinuxLaunch.MergeOverride("dxgi,DINPUT8.dll=b") == "dxgi,DINPUT8.dll=b",
                "WINEDLLOVERRIDES gets dinput8, unless it names it already");

            const string file = "{\"method\": \"custom\", \"argv\": [\"/usr/bin/lutris\", \"A=1\", \"lutris:rungame/nioh 3\"], \"cwd\": \"/tmp\"}";
            var s = LaunchSettings.Parse(file, true);
            Check(s.Method == LaunchMethod.Custom && s.CustomPath == "/usr/bin/lutris" && s.CustomWorkDir == "/tmp" && s.CustomArgs == "A=1 'lutris:rungame/nioh 3'", "the file of the Python Mod Forge is read");
            Check(s.ToJson(true) == file.Replace(": ", ":").Replace(", ", ","), "and written with the same shape: " + s.ToJson(true));
            Check(LaunchSettings.Parse("{\"method\":\"direct\"}", true).Method == LaunchMethod.Steam && LaunchSettings.Parse("{\"method\":\"direct\"}", false).Method == LaunchMethod.Direct, "Nioh3.exe alone is not offered on Linux");
            Check(!GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, temp, true).Ok, "and does not start there");

            var oldEnv = LinuxLaunch.Env;
            var oldPath = LinuxLaunch.OnPath;
            var oldRun = LinuxLaunch.CanRun;
            try {
                LinuxLaunch.Env = name => name == "WINEDLLOVERRIDES" ? "dxgi=n" : null;
                LinuxLaunch.OnPath = name => name == "lutris";
                LinuxLaunch.CanRun = path => !path.EndsWith("plain.sh");
                Func<string, string, LaunchPlan> plan = (program, args) => GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = program, CustomArgs = args }, null, true);
                var ok = plan("A=1", "lutris \"x y\" %command%");
                Check(ok.Ok && ok.StartInfo.FileName == "lutris" && ok.StartInfo.Arguments == "\"x y\"" && !ok.StartInfo.UseShellExecute && ok.StartInfo.EnvironmentVariables["A"] == "1"
                    && ok.StartInfo.EnvironmentVariables["WINEDLLOVERRIDES"] == "dxgi=n;dinput8=n,b" && ok.Note != null, "a custom command starts without a shell, with its variables");
                Check(plan("heroic", "").Error == "The program to launch with was not found on PATH: heroic" && !plan("", "").Ok && !plan("lutris", "'x").Ok && !plan("nioh3-mod-forge", "").Ok && !plan("bin/lutris", "").Ok, "what cannot start says why");
                string script = Path.Combine(temp, "plain.sh").Replace('\\', '/');
                File.WriteAllText(script, "#!/bin/sh\n");
                Check(plan(script, "").Error.Contains("chmod +x"), "a script that may not run says how to change that");
            } finally { LinuxLaunch.Env = oldEnv; LinuxLaunch.OnPath = oldPath; LinuxLaunch.CanRun = oldRun; }
        }

        static void LinuxDesktopTests(string temp) {
            var all = new LinuxDesktop(p => true);
            Func<IList<ForgeCommand>, string> text = list => string.Join(" | ", list.Select(c => c.Start.FileName + " " + c.Start.Arguments).ToArray());
            Check(text(all.Show("/g/My Mods", false)) == "xdg-open \"/g/My Mods\"", "a folder opens in the file manager");
            var file = all.Show("/g/My Mods/a, b.ini", true);
            Check(file.Count == 2 && file[0].CanFail && file[0].Start.Arguments.EndsWith("ShowItems array:string:file:///g/My%20Mods/a%2C%20b.ini string:"), "a file is selected there, else its folder opens: " + text(file));
            Check(text(new LinuxDesktop(p => p == "flatpak").Open(GameLauncher.SteamUrl)) == "flatpak run com.valvesoftware.Steam steam://rungameid/3681010" && new LinuxDesktop(p => false).Open("https://x").Count == 0,
                "Steam from Flatpak is found; nothing is tried that is not installed");
            Check(ErrorOf(() => ForgePlatform.Run(new List<ForgeCommand>(), "nothing here")) == "nothing here", "no program for it: an error says so");

            string programs = Path.Combine(temp, "applications");
            LinuxDesktop.WriteMenuEntry(programs, "/opt/My $App/100%/forge");
            string entry = File.ReadAllText(Path.Combine(programs, "nioh3-mod-forge.desktop"));
            Check(entry.StartsWith("[Desktop Entry]\n") && entry.Contains("\nExec=env \"/opt/My \\\\$App/100%%/forge\"\n") && LinuxDesktop.MenuEntry("/opt/forge", "/i.png").Contains("\nExec=\"/opt/forge\"\nIcon=/i.png\n"), "the menu entry quotes the path of the program; one with a % is started by env");
            Check(entry.EndsWith("\nCategories=Game;\n"), "it is in one category: with two a menu may list it twice");
            string icon = Path.Combine(temp, "nioh3-shrine", "icon.png");
            Check(File.Exists(icon) && new FileInfo(icon).Length > 1000 && entry.Contains("\nIcon=" + icon.Replace("\\", "\\\\") + "\n"), "its icon is there");
            Func<int, ForgeCommand> ends = code => {
                var c = ForgePath.Windows ? ForgeCommand.Of("cmd.exe", "/c", "exit", code.ToString()) : ForgeCommand.Of("sh", "-c", "exit " + code);
                c.Start.CreateNoWindow = true;
                return c;
            };
            Check(ErrorOf(() => ForgePlatform.Run(new[] { ends(3), ends(0) }, "x")) == null, "a command that ends with an error: the next one is tried");
            Check((ErrorOf(() => ForgePlatform.Run(new[] { ends(3), ends(4) }, "x")) ?? "").Contains("error 4"), "when all of them fail it is said");
            Check((string)new LaunchState().ToDict()["platform"] == (ForgePath.Windows ? "windows" : "linux"), "a launch says which system it was on");

            string steam = Path.Combine(temp, "steam-home"), card = Path.Combine(temp, "card");
            string apps = Path.Combine(steam, ".local", "share", "Steam", "steamapps");
            Directory.CreateDirectory(apps);
            File.WriteAllText(Path.Combine(apps, "libraryfolders.vdf"), "\"libraryfolders\"\n{\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + card + "\"\n\t}\n}\n");
            var places = new LinuxPlaces(steam, name => null);
            Check(places.GameFolders().Contains(Path.Combine(card, "steamapps", "common", "Nioh3")), "a game on another disk is found");
        }

        sealed class NoSteam : IForgeDesktop {
            public IList<ForgeCommand> Show(string path, bool isFile) { return new ForgeCommand[0]; }
            public IList<ForgeCommand> Open(string target) { return new[] { ForgeCommand.Of("no-such-program-here", target) }; }
        }

        static void ShellTests(string temp) {
            string saves = SaveSnapshotStore.GameFolder;
            var runs = LiveBridge.GameRunningOverride;
            var pids = LiveBridge.GamePidsOverride;
            var kill = LiveBridge.KillOverride;
            var hook = GameLauncher.StartHook;
            bool silent = ForgeAudio.HeadlessSilent;
            var realDesktop = ForgePlatform.Desktop;
            try {
                bool gameRuns = false;
                ProcessStartInfo started = null;
                ForgeAudio.HeadlessSilent = true;
                ForgePlatform.Desktop = new NoSteam();  // no test opens a page or a folder
                LiveBridge.GameRunningOverride = () => gameRuns;
                LiveBridge.GamePidsOverride = () => gameRuns ? new[] { 4242 } : new int[0];
                GameLauncher.StartHook = info => started = info;
                var host = new FakeHost();
                var g = new FakeGame(temp, "shell");
                g.Put("Nioh3Engine.asi", "ENGINE");
                g.Module("EngineFix");
                g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
                g.Put("alpha.asi", "A");
                string settings = Path.Combine(temp, "shell-state", "folder.txt");
                Check(ForgeStart.Of(new[] { "--settings", settings, "--root", g.Dir, "--after-update", "77" }).AfterUpdate == 77 && ForgeStart.Of(new string[0]).AfterUpdate == null
                    && ForgeStart.Of(new string[0]).SettingsPath == ForgeStart.DefaultSettingsPath(), "the start options are read");

                Func<string, ForgeShell> open = root => new ForgeShell(new ForgeStart { Root = root, SettingsPath = settings }, host, work => work());
                var shell = open(g.Dir);
                Check(!shell.CanLaunch && !shell.CanInstall && shell.VersionText == "No game folder yet" && shell.Page == ForgeLink.Mods && shell.LastLaunchText == null, "a shell without a game folder can only choose one");
                shell.Start();
                shell.Stop();
                Check(shell.Session.Ready && shell.CanLaunch && host.Said == "Ready — changes save automatically to disk." && shell.GameVersions.Count > 0, "Start opens the game folder");
                int raised = 0;
                shell.PropertyChanged += (s, e) => raised++;
                shell.Go(ForgeLink.Hotkeys);
                Check(shell.PageTitle == "Hotkeys" && shell.Pages.Single(p => p.Selected).Id == ForgeLink.Hotkeys && raised > 0, "going to a page selects it");
                var chip = shell.Menu.First(i => i.Text == "In-game menu:");
                shell.Go(ForgeLink.Mods);
                chip.Run();
                Check(shell.Page == ForgeLink.Hotkeys && shell.Hotkeys.Shown != null && shell.Hotkeys.Shown.Id == "EngineFix:Menu.Key", "the menu's chip goes to its key");
                Check(shell.Follow(new ForgeLink { Page = ForgeLink.Settings }) && shell.Page == ForgeLink.Settings && !shell.Follow(new ForgeLink { Page = ForgeLink.NewCategory }) && !shell.Follow(new ForgeLink { Page = ForgeLink.Mods, Files = new[] { "alpha.asi" } }), "links go to their page; the window does the rest");
                shell.Follow(new ForgeLink { Page = ForgeLink.File, Target = Path.Combine(g.Dir, "not-there.ini") });
                Check(host.Said.StartsWith("not-there.ini was not found"), "a file that is gone is not opened: " + host.Said);

                shell.Go(ForgeLink.Mods);
                foreach (var group in shell.Mods.Groups) if (!group.Open) group.Flip();
                foreach (var part in shell.Mods.Groups.SelectMany(x => x.Parts)) if (!part.Open) part.Flip();
                var row = shell.Mods.Groups.SelectMany(x => x.Parts).SelectMany(x => x.Rows).First(r => r.File.EndsWith("EngineFix"));
                row.FlipDetails();
                Check(row.Details.KeysLink != null && shell.Follow(row.Details.KeysLink) && shell.Hotkeys.Shown != null && shell.Hotkeys.Shown.Id.StartsWith("EngineFix:"), "the keys of a mod link to its key in Hotkeys");

                var menu = shell.Menu;
                shell.Tick(DateTime.UtcNow);
                Check(ReferenceEquals(menu, shell.Menu), "the More menu stays the same object while nothing in it changes");
                bool fix = shell.Session.Prefs.AutoFixLoader;
                menu.First(i => (i.Text ?? "").StartsWith("Auto-fix")).Run();
                Check(shell.Session.Prefs.AutoFixLoader != fix && ForgePrefs.Load(settings).AutoFixLoader != fix && !ReferenceEquals(menu, shell.Menu), "Auto-fix is switched and saved");
                shell.SetAutoFix(fix);

                shell.Launch();
                Check(started != null && started.Arguments == GameLauncher.SteamUrl && host.Said == "Launch requested through Steam." && shell.LastLaunchText != null, "Launch starts the game and watches it: " + shell.LastLaunchText);
                shell.ShowLastLaunch();
                Check(host.Shown != null && host.Shown.Text.Length > 0, "the last launch can be looked at");
                started = null;
                gameRuns = true;
                shell.Tick(DateTime.UtcNow.AddMinutes(1));
                Check(shell.GameRuns && shell.GameText.StartsWith("Nioh 3 running"), "a running game is seen");
                shell.LaunchWith.Method = LaunchMethod.Custom;
                shell.LaunchWith.CustomPath = "x";
                shell.Launch();
                Check(started == null && host.Said.StartsWith("Can't launch: "), "a launch that cannot work says why: " + host.Said);
                shell.LaunchWith.Method = LaunchMethod.Steam;

                shell.Updates.Apply(new DualUpdateStatus { ModUpdate = new UpdateInfo { UpdateAvailable = true, LatestVersion = "9.9.9", InstalledVersion = "2.0.0" } }, true, "both");
                Check(shell.Updates.Banner != null && shell.Updates.Banner.Title.Contains("9.9.9") && shell.Updates.Banner.SecondTitle == null && shell.Menu.Any(i => i.Text == "Update v9.9.9") && shell.Updates.ModLine.ButtonText != null, "an update is said in the banner, the menu and the Tools page");
                shell.Updates.UpdateMods();
                Check(shell.Updates.BlockedText != null && shell.Updates.CanEndGame, "it does not install while the game runs");
                LiveBridge.KillOverride = pid => { gameRuns = false; };
                shell.Updates.DismissBlocked();
                Check(shell.Updates.BlockedText == null && !shell.Updates.CanEndGame && gameRuns, "the player can close the message about the running game");
                shell.Updates.UpdateMods();
                shell.Updates.EndGame();
                Check(host.Asked.Title == "End Nioh 3?" && shell.Updates.BlockedText == null && host.Said.StartsWith("Could not open https://"), "after ending the game the update goes on");
                shell.Updates.Dismiss();
                Check(shell.Updates.Banner == null, "the banner can be closed");
                shell.Updates.Apply(new DualUpdateStatus(), true, "both");
                Check(host.Said.StartsWith("Could not reach GitHub"), "a check without an answer says so");
                shell.Tick(DateTime.UtcNow.AddMinutes(2));
                Check(!shell.GameRuns && shell.GameText == null, "the closed game is seen");

                var desktop = ForgePlatform.Desktop;
                try {
                    GameLauncher.StartHook = null;
                    ForgePlatform.Desktop = new NoSteam();
                    shell.Launch();
                    Check(host.Said.StartsWith("Could not start Steam"), "Steam that does not start is said: " + host.Said);
                } finally { ForgePlatform.Desktop = desktop; GameLauncher.StartHook = info => started = info; }

                shell.Menu.Last().Run();
                Check(shell.Page == ForgeLink.Uninstall && shell.PageTitle == "Uninstall" && shell.Uninstaller.Groups.Count > 0 && shell.Pages.All(p => !p.Selected), "More has Uninstall");
                shell.Go(ForgeLink.Mods);

                shell.FlipVanilla();
                Check(VanillaLaunch.IsVanillaMode(g.Dir) && started != null && shell.Menu.Any(i => i.Text == "Restore Mods"), "Launch Vanilla parks the loader and starts the game");
                shell.FlipVanilla();
                Check(!VanillaLaunch.IsVanillaMode(g.Dir) && File.Exists(g.At("Nioh3Engine.asi")) && shell.Menu.Any(i => i.Text == "Launch Vanilla"), "Restore Mods brings it back");

                shell.Caught(new InvalidOperationException("boom"));
                Check(shell.Crash != null && shell.Crash.Detail.Contains("InvalidOperationException: boom"), "a caught error is shown");
                var again = open(g.Dir);
                Check(again.Crash != null && again.Crash.Title.Contains("recovered"), "and also at the next start");
                again.ReportCrash();
                var form = host.Report;
                Check(again.Crash == null && form != null && form.Title.Contains("crash") && form.Category == "Mod Forge app" && !form.CanSend && form.IncludedText.Length > 60, "Report opens the form about it");
                form.Text = new string('x', 2000);
                Check(form.CountText == "900 / 900", "a report has a longest text");
                form.Share = true;
                Check(form.CanSend, "and can be sent with a text and the logs");
                form.Share = false;
                Check(!form.CanSend && form.StatusText.StartsWith("Tick"), "not without the logs");

                var none = open(null);
                host.Folder = g.Dir;
                none.ChooseGameFolder();
                host.Files = new string[0];
                none.Install();
                Check(none.Session.Ready && new ForgeStart { SettingsPath = settings }.FindGame() == none.Session.Root, "a chosen game folder is opened, and found at the next start");
            } finally {
                SaveSnapshotStore.GameFolder = saves;
                LiveBridge.GameRunningOverride = runs;
                LiveBridge.GamePidsOverride = pids;
                LiveBridge.KillOverride = kill;
                GameLauncher.StartHook = hook;
                ForgeAudio.HeadlessSilent = silent;
                ForgePlatform.Desktop = realDesktop;
            }
        }
    }
}
