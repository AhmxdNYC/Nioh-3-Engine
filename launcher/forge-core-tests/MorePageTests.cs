using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    static partial class Verify {
        // What stands beside the launch button when mods clash. As in linux/shrine_tk.py: two copies, loader files, mods for an older game.
        static void ClashTextTests(string temp) {
            using (var f = new ShellFixture(temp, "clash-text", null)) {
                f.Shell.Start();
                f.Shell.Stop();
                Check(f.Shell.ClashText == null && f.Shell.LaunchText == "Launch Nioh 3", "without a clash the button just launches");
                f.Shell.SetAutoFix(false);
                f.Game.Put("beta.asi", "B");
                f.Game.Put("beta.asi.shrine-off", "B");
                f.Game.Put("dxgi.dll", "X");
                f.Game.Put("d3d12.dll", "X");
                int raised = 0;
                f.Shell.PropertyChanged += (s, e) => raised++;
                f.Shell.Mods.Refresh();
                Check(f.Shell.ClashText.Equals("beta.asi (two copies); dxgi.dll / d3d12.dll") && raised > 0, "every clash is named: " + f.Shell.ClashText);
                Check(f.Shell.LaunchText == "Launch anyway" && f.Shell.CanLaunch, "and the button launches anyway");
                f.Shell.Go(ForgeLink.Saves);
                f.Shell.ShowClashes();
                Check(f.Shell.Page == ForgeLink.Mods && f.Shell.Mods.ShowNotices && f.Shell.Mods.Notices.Count == 2, "a click shows what is known about them");
                f.Started = null;
                f.Shell.Session.Prefs.AutoFixLoader = false;
                ForgePlatform.Desktop = ForgePath.Windows ? (IForgeDesktop)new WindowsDesktop() : new LinuxDesktop(program => program == "steam");  // the start itself is caught
                f.Shell.Launch();
                Check(f.Started != null && f.Host.Said == "Launching anyway. Clashing mods: beta.asi (two copies). Launch requested through Steam.", "it is never in the way of the launch: " + f.Host.Said);
                foreach (string file in new[] { "beta.asi.shrine-off", "dxgi.dll", "d3d12.dll" }) File.Delete(f.Game.At(file));
                f.Shell.Mods.Refresh();
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(2));  // no game came
                Check(f.Shell.ClashText == null && f.Shell.LaunchText == "Launch Nioh 3", "it is gone with the clash");
            }
        }

        // Linux: a program of the player gets a session of its own. This one is really started: a script that writes down what it finds.
        static void OwnSessionTests(string temp) {
            if (ForgePath.Windows) return;
            string dir = Path.Combine(temp, "own session"), work = Path.Combine(dir, "work here"), script = Path.Combine(dir, "start me.sh"), told = Path.Combine(dir, "told");
            Directory.CreateDirectory(work);
            File.WriteAllText(script, "#!/bin/sh\nfiles=$(for n in 0 1 2; do readlink /proc/$$/fd/$n; done)\n{ cut -d' ' -f6 /proc/$$/stat; echo \"$files\"; pwd; echo \"$GREETING|$WINEDLLOVERRIDES|$HOME\"; echo \"$#|$1|$2\"; echo $$; } > \"$TOLD.new\"\nmv \"$TOLD.new\" \"$TOLD\"\n");
            ForgePath.MakeRunnable(script);
            Func<string, string, LaunchPlan> plan = (program, args) => GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = program, CustomArgs = args, CustomWorkDir = work }, null, true);
            Check(GameLauncher.Start(plan(script, "GREETING='two words' TOLD='" + told + "' 'one \"arg\"' ''")) == null, "a program of the player starts");
            for (int i = 0; i < 100 && !File.Exists(told); i++) System.Threading.Thread.Sleep(50);
            string[] seen = File.Exists(told) ? File.ReadAllLines(told) : new string[8];
            string mine = File.ReadAllText("/proc/self/stat").Split(')').Last().Split(' ')[4];
            Check(!string.IsNullOrEmpty(seen[0]) && seen[0] != mine && seen[0] == seen[7], "it has a session of its own: " + seen[0] + ", ours is " + mine);
            Check(seen[1] == "/dev/null" && seen[2] == "/dev/null" && seen[3] == "/dev/null", "it reads and writes nothing of ours");
            Check(seen[4] == work && seen[5] == "two words|dinput8=n,b|" + Environment.GetEnvironmentVariable("HOME") && seen[6] == "2|one \"arg\"|", "its folder, variables and arguments are right: " + seen[4] + " " + seen[5] + " " + seen[6]);
            for (int i = 0; i < 100 && Directory.Exists("/proc/" + seen[7]); i++) System.Threading.Thread.Sleep(50);
            Check(!Directory.Exists("/proc/" + seen[7]), "nothing of it is left when it has ended");

            string broken = Path.Combine(dir, "broken.sh");
            File.WriteAllText(broken, "#!/no/such/program\n");
            ForgePath.MakeRunnable(broken);
            string error = GameLauncher.Start(plan(broken, ""));
            Check(error != null && error.StartsWith("Could not start broken.sh: ") && error.Length > 30, "one that cannot start is told: " + error);
            var gone = plan(script, "");
            Directory.Delete(work);
            Check(GameLauncher.Start(gone) != null, "so is a working folder that is gone meanwhile");
        }

        // A shell on a made-up game, with a game that is not running. Everything it changes for all tests is put back.
        sealed class ShellFixture : IDisposable {
            public readonly FakeHost Host = new FakeHost();
            public readonly FakeGame Game;
            public readonly FakeSaves Saves;
            public readonly ForgeShell Shell;
            public readonly string Settings;
            public int[] Pids = new int[0];
            public ProcessStartInfo Started;
            readonly Action back;

            public ShellFixture(string temp, string name, Action<Action> worker) {
                string folder = SaveSnapshotStore.GameFolder;
                var runs = LiveBridge.GameRunningOverride;
                var pids = LiveBridge.GamePidsOverride;
                var hook = GameLauncher.StartHook;
                bool silent = ForgeAudio.HeadlessSilent;
                var desktop = ForgePlatform.Desktop;
                back = delegate {
                    SaveSnapshotStore.GameFolder = folder;
                    LiveBridge.GameRunningOverride = runs;
                    LiveBridge.GamePidsOverride = pids;
                    GameLauncher.StartHook = hook;
                    ForgeAudio.HeadlessSilent = silent;
                    ForgePlatform.Desktop = desktop;
                    Saves.Dispose();
                };
                ForgeAudio.HeadlessSilent = true;
                Saves = new FakeSaves(temp, name + "-saves");
                ForgePlatform.Desktop = new NoSteam();  // no test opens a folder or a program
                LiveBridge.GameRunningOverride = () => Pids.Length > 0;
                LiveBridge.GamePidsOverride = () => Pids;
                GameLauncher.StartHook = info => Started = info;
                Game = new FakeGame(temp, name);
                Game.Put("Nioh3Engine.asi", "ENGINE");
                Game.Module("EngineFix");
                Game.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
                Game.Menu("[Menu]\r\n");  // the game reads LaunchModForge there
                Game.Put("alpha.asi", "A");
                Settings = Path.Combine(temp, name + "-state", "folder.txt");
                Shell = new ForgeShell(new ForgeStart { Root = Game.Dir, SettingsPath = Settings }, Host, worker ?? (work => work()));
            }
            public void Dispose() { back(); }
        }

        // Every file below a folder with what is in it, for a look before and after.
        static Dictionary<string, string> Everything(string folder) {
            return Directory.GetFiles(folder, "*", SearchOption.AllDirectories).ToDictionary(f => f.Substring(folder.Length + 1).Replace('\\', '/'), f => Convert.ToBase64String(File.ReadAllBytes(f)));
        }
        static string Changes(Dictionary<string, string> was, Dictionary<string, string> now) {
            return string.Join(" ", was.Keys.Union(now.Keys).OrderBy(f => f, StringComparer.Ordinal).Where(f => !was.ContainsKey(f) || !now.ContainsKey(f) || was[f] != now[f])
                .Select(f => (!was.ContainsKey(f) ? "+" : !now.ContainsKey(f) ? "-" : "~") + f).ToArray());
        }

        // Opening Mod Forge, looking at every page and closing it changes no file of the game or a mod. Its own files in a game with
        // nothing to repair: the activity log, and shrine-icons.json when a mod has no icon yet, and
        // where Mod Forge is (shrine-forge-path.txt), when the tests run in the Windows program of that name. The switch for the check at the start of the game changes one value.
        static void OpeningTests(string temp) {
            Encoding old = Encoding.GetEncoding(28591);
            Func<string, byte[]> utf = t => Encoding.UTF8.GetBytes(t), ansi = t => old.GetBytes(t);
            string body = "; caf\u00e9\r\n[Menu]\nKey = F7\r\n\r\n[Update]\r\nLaunchModForge = 0 ; f\u00fcr sp\u00e4ter\r\nOther=1\n[Last]\r\nEnd=2";
            var inis = new[] {
                Tuple.Create("0 with a note, as UTF-8", utf(body)), Tuple.Create("the same with a BOM", new byte[] { 0xEF, 0xBB, 0xBF }.Concat(utf(body)).ToArray()),
                Tuple.Create("the same in an old code page", ansi(body)), Tuple.Create("no word about it", utf("[Menu]\nKey = F7\n")), Tuple.Create("no ini", (byte[])null) };
            string exe = Path.GetFullPath(ForgePlatform.ExePath());
            bool pointer = Path.GetFileName(exe).Equals("Nioh3ModForge.exe", StringComparison.OrdinalIgnoreCase) && !exe.StartsWith(Path.GetFullPath(Path.GetTempPath()), StringComparison.OrdinalIgnoreCase);
            for (int n = 0; n < inis.Length * 2 + 1; n++) {
                bool tidy = n % 2 == 1, none = n == inis.Length * 2;
                byte[] ini = none ? null : inis[n / 2].Item2;
                string what = none ? "a game without mods" : (tidy ? "tidy, " : "classic, ") + inis[n / 2].Item1;
                using (var f = new ShellFixture(temp, "opening-" + n, null)) {
                    string game = f.Game.Dir, engine = tidy ? "Nioh3Engine/" : "", menu = engine + "Mods/Tools/Menu/Nioh3Menu.ini";
                    foreach (string file in Directory.GetFiles(game, "*", SearchOption.AllDirectories)) if (Path.GetFileName(file) != "Nioh3.exe") File.Delete(file);
                    foreach (string dir in Directory.GetDirectories(game)) Directory.Delete(dir, true);
                    if (!none) {
                        f.Game.Put("Nioh3Engine.asi", "ENGINE"); f.Game.Put("alpha.asi", "A"); f.Game.Put("beta.asi.shrine-off", "B"); f.Game.Put("alpha.ini", "[A]\nSpeed=1.50\n");
                        f.Game.Put(engine + "Common/Core.dll", "CORE");
                        f.Game.Put(engine + "Nioh3Engine.ini", "[Mods]\nOther=0 ; off\n");
                        f.Game.Put(engine + "Performance/EngineFix/Nioh3EngineFix.dll", "EF"); f.Game.Put(engine + "Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\nPreset=8");
                        f.Game.Put(engine + "Mods/Tools/Menu/Nioh3Menu.dll", "MENU");
                        f.Game.Put(engine + "Mods/Other/Other.dll", "OTHER"); f.Game.Put(engine + "Mods/Other/Other.ini", "[O]\r\nPath=x\n"); f.Game.Put(engine + "Mods/Other/Other.yaml", "speed: 2.25\n");
                        if (ini != null) { f.Game.Put(menu, ""); File.WriteAllBytes(f.Game.At(menu), ini); }
                    }
                    var before = Everything(game);
                    string wrote = null;
                    ForgeShell last = null;
                    for (int start = 0; start < 2; start++) {
                        var shell = new ForgeShell(new ForgeStart { Root = game, SettingsPath = f.Settings }, f.Host, work => work());
                        shell.Start();
                        foreach (string page in new[] { ForgeLink.Mods, ForgeLink.Settings, ForgeLink.Hotkeys, ForgeLink.Saves, ForgeLink.Folders, ForgeLink.Tools }) shell.Go(page);
                        shell.Stop();
                        last = shell;
                        wrote = Changes(before, Everything(game));
                    }
                    Check(wrote == "+" + engine + ActivityLog.LogFileName + (pointer ? " +" + engine + "shrine-forge-path.txt" : "") + (none ? "" : " +" + engine + ModIcons.FileName) && last.Session.Ready, "opening and closing changes no file but the activity log, the icons and where Mod Forge is (" + what + "): " + wrote);
                    if (pointer) Check(File.ReadAllText(f.Game.At(engine + "shrine-forge-path.txt")) == exe + "\r\n", "the game's menu finds this Mod Forge (" + what + ")");

                    var change = last.Tools.Switches.First(s => s.Id == "LaunchWithGame");
                    bool says0 = ini != null && n / 2 < 3;
                    Check(change.On == !says0, "the switch shows what the game does (" + what + ")");
                    before = Everything(game);
                    change.Flip();
                    var now = Everything(game);
                    byte[] want = says0 ? (n / 2 == 2 ? ansi(body.Replace("Forge = 0", "Forge = 1")) : before[menu].StartsWith("77u/", StringComparison.Ordinal) ? new byte[] { 0xEF, 0xBB, 0xBF }.Concat(utf(body.Replace("Forge = 0", "Forge = 1"))).ToArray() : utf(body.Replace("Forge = 0", "Forge = 1")))
                        : utf(ini == null ? "[Update]\r\nLaunchModForge=0\r\n" : "[Menu]\nKey = F7\n\n[Update]\nLaunchModForge=0\n");
                    Check(change.On == says0 && Changes(before, now).Replace("~" + engine + ActivityLog.LogFileName, "").Trim() == (none ? "" : (ini == null ? "+" : "~") + menu)
                        && (none || now[menu] == Convert.ToBase64String(want)), "the switch changes that one value and nothing else, and makes no ini without our mods (" + what + "): " + Changes(before, now));
                }
            }
        }

        // What the player can do while the game runs: switches that leave nothing half done, and a stuck game that is ended first.
        static void RunningGameTests(string temp) {
            var kill = LiveBridge.KillOverride;
            var close = LiveBridge.CloseOverride;
            int wait = LiveBridge.CloseWaitMs;
            try {
                using (var f = new ShellFixture(temp, "running-game", null)) {
                    f.Game.Put("shrine-skins/coat/skin.json", "{\"displayName\":\"Coat\",\"enabled\":false}");
                    f.Game.Put("beta.asi.shrine-off", "B");
                    f.Shell.Session.Open(f.Game.Dir, false);
                    Func<string> on = () => string.Join(" ", f.Shell.Session.Library.Read().Where(m => m.Enabled).Select(m => m.Name.Substring(m.Name.IndexOf(':') + 1)).OrderBy(n => n, StringComparer.Ordinal).ToArray());
                    f.Pids = new[] { 4242 };
                    string before = on();
                    var all = f.Shell.Session.Library.Read();
                    string error = ErrorOf(() => f.Shell.Session.Library.TogglePack(all.OrderBy(m => m.IsSkin), true));
                    Check(error != null && error.Contains("Close Nioh 3") && on() == before, "a pack with an outfit to switch is refused before anything changes: " + error + " " + on());
                    Check(ErrorOf(() => f.Shell.Session.Library.TogglePack(all, false)) == null && on() == "", "one whose outfits stay as they are is switched");
                    f.Shell.Mods.Refresh();
                    f.Shell.Mods.EnableAll();
                    Check(on().Contains("alpha.asi") && on().Contains("beta.asi") && !on().Contains("coat") && f.Host.Said.StartsWith("Enabled 5 mods") && f.Host.Said.Contains("Outfits"), "All mods leaves the outfits alone and says so: " + f.Host.Said);
                    Check(f.Shell.Mods.CountToSwitch(true, true) == 0 && f.Shell.Mods.CountToSwitch(true, false) == 1, "with only an outfit left to turn on, Enable all mods has nothing to do while the game runs");
                    f.Shell.Mods.DisableAll();
                    Check(on() == "" && f.Host.Said.StartsWith("Disabled 5 mods"), "also when it turns them off: " + f.Host.Said);

                    // the game is asked to close, and forced only when it does not
                    var done = new List<string>();
                    LiveBridge.CloseWaitMs = 200;
                    LiveBridge.CloseOverride = pid => { done.Add("close " + pid); f.Pids = new int[0]; };
                    LiveBridge.KillOverride = pid => { done.Add("kill " + pid); f.Pids = new int[0]; };
                    Check(LiveBridge.EndGame(new[] { 4242, 7 }, 0, f.Game.Dir).Length == 0 && string.Join(",", done.ToArray()) == "close 4242", "a game that closes when asked is not killed: " + string.Join(",", done.ToArray()));
                    f.Pids = new[] { 4242 };
                    done.Clear();
                    LiveBridge.CloseOverride = pid => done.Add("close " + pid);
                    Check(!f.Game.Get("shrine-activity.log").Contains("GAME_CLOSE"), "nothing in the log for one that closed");
                    Check(LiveBridge.EndGame(new[] { 4242 }, 0, f.Game.Dir).Length == 0 && string.Join(",", done.ToArray()) == "close 4242,kill 4242", "one that does not is ended after the wait: " + string.Join(",", done.ToArray()));
                    Check(f.Game.Get("shrine-activity.log").Contains("[GAME_CLOSE] PID 4242: did not close within 0.2 s and was ended"), "and the log says so");

                    // it closes by itself, but not at once
                    var asked = System.Diagnostics.Stopwatch.StartNew();
                    f.Pids = new[] { 4242 };
                    done.Clear();
                    LiveBridge.CloseWaitMs = 5000;
                    LiveBridge.CloseOverride = pid => { asked.Restart(); System.Threading.ThreadPool.QueueUserWorkItem(x => { System.Threading.Thread.Sleep(400); f.Pids = new int[0]; }); };
                    Check(LiveBridge.EndGame(new[] { 4242 }, 0, null).Length == 0 && done.Count == 0 && asked.ElapsedMilliseconds < 4000, "one that needs a moment to close is not ended, and not waited for longer than it needs");
                    LiveBridge.CloseWaitMs = 200;
                    LiveBridge.CloseOverride = pid => done.Add("close " + pid);

                    // Launch with a game that hangs
                    f.Pids = new[] { 4242 };
                    f.Shell.LaunchWith.Method = LaunchMethod.Custom;
                    f.Shell.LaunchWith.CustomPath = ForgePath.Windows ? f.Game.At("Nioh3.exe") : "sh";
                    f.Host.Asked = null;
                    f.Host.Answer = new ForgeAnswer { Yes = false };
                    f.Shell.Launch();
                    Check(f.Host.Asked != null && f.Host.Asked.Yes == "End Nioh 3" && f.Host.Asked.Text.Contains("4242") && f.Started == null && f.Pids.Length == 1, "Launch offers to end the running game");
                    f.Host.Answer = new ForgeAnswer { Yes = true };
                    f.Shell.Launch();
                    Check(f.Started != null && f.Pids.Length == 0 && f.Host.Said.StartsWith("Launch requested with"), "then starts it again: " + f.Host.Said);
                    f.Shell.Tick(DateTime.UtcNow.AddMinutes(2));  // it never came up: the button is Launch again
                    f.Started = null;
                    f.Pids = new[] { 4242 };
                    LiveBridge.KillOverride = pid => { };
                    f.Shell.Launch();
                    Check(f.Started == null && f.Host.Said.Contains("did not end"), "a game that does not end is said: " + f.Host.Said);
                }
            } finally { LiveBridge.KillOverride = kill; LiveBridge.CloseOverride = close; LiveBridge.CloseWaitMs = wait; }
        }

        static void ModFilesTests(string temp) {
            using (var f = new ShellFixture(temp, "mod-files", null)) {
                f.Game.Put("Performance/EngineFix/lang/de.txt", "x");
                f.Game.Module("Training");
                f.Game.Put("alpha.ini", "[A]\r\n");
                f.Game.Put("beta.asi.shrine-off", "B");
                f.Game.Put("shrine-skins/coat/skin.json", "{\"displayName\":\"Coat\",\"enabled\":false}");
                f.Shell.Session.Open(f.Game.Dir, false);
                var lib = f.Shell.Session.Library;
                Func<string, string> files = name => string.Join(" ", ModFacts.FilesOf(lib, lib.Read().First(m => m.Name.EndsWith(name))).Select(p => p.Replace('\\', '/')).ToArray());
                Check(files("EngineFix") == "Performance/EngineFix/lang/de.txt Performance/EngineFix/manifest.ini Performance/EngineFix/Nioh3EngineFix.dll Performance/EngineFix/Nioh3EngineFix.ini", "a module has all files of its folder: " + files("EngineFix"));
                Check(files("alpha.asi") == "alpha.asi alpha.ini" && files("beta.asi") == "beta.asi.shrine-off" && files("coat") == "shrine-skins/coat/skin.json", "a file has its settings, an outfit its folder: " + files("alpha.asi") + " | " + files("beta.asi") + " | " + files("coat"));
                f.Shell.Mods.Search = "alpha";
                var row = f.Shell.Mods.Groups.SelectMany(x => x.Parts).SelectMany(x => x.Rows).First(r => r.File == "alpha.asi");
                row.FlipDetails();
                Check(row.Details.FilesText == "2 files" && row.Details.Files.Count == 2, "the details list them");
                f.Shell.Mods.Search = "Training";
                row = f.Shell.Mods.Groups.SelectMany(x => x.Parts).SelectMany(x => x.Rows).First(r => r.File == "Mods/Training");
                row.FlipDetails();
                Check(row.Details.Files.Contains(Path.Combine("Mods", "Training", "manifest.ini")), "with the slash of this system: " + string.Join(" ", row.Details.Files.ToArray()));
                Check(ForgePath.Shown(@"Mods\Training\a.ini", false) == "Mods/Training/a.ini" && ForgePath.Shown(@"Mods\Training\a.ini", true) == @"Mods\Training\a.ini", "on Linux and on Windows");

                var fix = lib.Read().First(m => m.Name.EndsWith("Training"));
                f.Shell.Mods.Search = fix.PackName + " Training";
                Check(!string.IsNullOrEmpty(fix.PackName) && f.Shell.Mods.Groups.SelectMany(x => x.Parts).SelectMany(x => x.Rows).Any(r => r.File == fix.Name) && f.Shell.Mods.CountText.StartsWith("1 of "), "a mod is found by its pack's name: " + fix.PackName + " " + f.Shell.Mods.CountText);

                f.Shell.Clicked("main", "Launch\nNioh 3", "Play", null);
                f.Shell.Clicked("Report", "", "Share", true);
                string log = File.ReadAllText(ActivityLog.LogPath(f.Game.Dir));
                Check(log.Contains("[UI_CLICK] main: Launch Nioh 3 [Play]") && log.Contains("[UI_CLICK] Report: (no label) [Share] -> on"), "a click is in the activity log, as the Windows app wrote it");
            }
        }

        // What an older version left is put right in the folder that is opened, not only in the one of the last time.
        static void OpenFolderRepairTests(string temp) {
            using (var f = new ShellFixture(temp, "repair-open", null)) {
                f.Game.Put("Performance/EngineFix/Nioh3EngineFix.dll", "NEW");
                f.Game.Put("scripts/Nioh3EngineFix.asi", "OLD");
                File.SetLastWriteTimeUtc(f.Game.At("scripts/Nioh3EngineFix.asi"), DateTime.UtcNow.AddDays(-30));
                var other = new FakeGame(temp, "repair-saved");
                var shell = new ForgeShell(new ForgeStart { Root = other.Dir, SettingsPath = f.Settings }, f.Host, work => work());
                shell.Start();
                shell.Stop();
                f.Host.Folder = f.Game.Dir;
                shell.ChooseGameFolder();
                Check(shell.Session.Root == f.Game.Dir && !File.Exists(f.Game.At("scripts/Nioh3EngineFix.asi")) && Directory.Exists(f.Game.At("Nioh3-old-asi-backup")), "a folder the player picks is repaired too");
            }
        }

        static void ToolsPageTests(string temp) {
            using (var f = new ShellFixture(temp, "tools", null)) {
                var host = f.Host;
                var tools = f.Shell.Tools;
                f.Shell.Go(ForgeLink.Tools);
                Check(!tools.CanUseProfiles && !tools.CanMakeZip && !tools.CanCapture && tools.HealthText.StartsWith("Choose the game folder") && tools.Profiles.Count > 0 && tools.Profiles.All(p => !p.CanUse), "Tools without a game folder: the presets show, nothing can be used");
                NoGameUpdateTests(f);
                f.Shell.Session.Open(f.Game.Dir, false);
                Check(f.Shell.Updates.ModLine.Text == "Update available: v9.9.9  (installed: v" + UpdateChecker.DetectInstalledVersion(f.Game.Dir) + ") — preserves your INI settings." && f.Shell.Updates.MenuText == "Update v9.9.9", "with a game folder the update found before is compared: " + f.Shell.Updates.ModLine.Text);
                f.Shell.Updates.Apply(new DualUpdateStatus(), true, "both");
                Check(tools.CanUseProfiles && tools.Profiles.All(p => p.CanUse) && tools.HealthText.StartsWith("Patch: ") && tools.Health.Count > 0, "opening a game folder fills the page: " + tools.HealthText);
                var health = tools.Health;
                var rows = tools.Profiles;
                tools.CheckAgain();
                Check(ReferenceEquals(health, tools.Health) && ReferenceEquals(rows, tools.Profiles) && host.Said == "Health check refreshed.", "the lists stay the same objects while nothing in them changes");
                Check(tools.Health.All(h => (h.Badge == null) == (h.Tone == Tone.Good)), "every health line that is not fine has a badge");

                ToolsSwitchTests(f);
                ToolsLaunchTests(f);
                ToolsProfileTests(f);

                tools.MakeSupportZip();
                string zip = Directory.GetFiles(f.Game.At("Nioh3Reports"), "Nioh3-Support-*.zip").SingleOrDefault();
                Check(zip != null && tools.CanMakeZip, "a support zip is made");
                tools.Report();
                Check(host.Report != null && !host.Report.Title.Contains("crash"), "Report issue opens the report form");
                CaptureTests(f);
            }
        }

        // Nothing is installed that Mod Forge knows of: no version, and nothing is up to date.
        static void NoGameUpdateTests(ShellFixture f) {
            var updates = f.Shell.Updates;
            string old = UpdateChecker.FallbackInstalledVersion;
            Check(updates.ModLine.Text.StartsWith("Choose the game folder") && !updates.ModLine.Text.Contains(old), "no mod version without a game folder: " + updates.ModLine.Text);
            foreach (string channel in new[] { "both", "mods" }) {
                updates.Apply(new DualUpdateStatus { ModUpdate = new UpdateInfo { LatestVersion = old, InstalledVersion = old }, ForgeUpdate = new UpdateInfo { LatestVersion = "1.0.0", InstalledVersion = "1.0.0" } }, true, channel);
                Check(!updates.ModLine.Text.Contains("Up to date") && !f.Host.Said.Contains("Everything") && !f.Host.Said.Contains("Mod Suite is up to date") && f.Host.Said.Contains("Choose the game folder"), "and nothing is called up to date (" + channel + "): " + f.Host.Said);
            }
            updates.Apply(new DualUpdateStatus { ModUpdate = new UpdateInfo { UpdateAvailable = true, LatestVersion = "9.9.9", InstalledVersion = old } }, true, "both");
            Check(updates.Banner == null && updates.MenuText == "Check updates" && updates.ModLine.ButtonText == "Check" && f.Host.Said.Contains("9.9.9") && !f.Host.Said.Contains(old), "an update of the mods waits for the game folder: " + f.Host.Said);
        }

        static void ToolsSwitchTests(ShellFixture f) {
            var tools = f.Shell.Tools;
            var share = tools.Switches.Single(s => s.Id == "Diagnostics");
            share.Flip();
            Check(!share.On && f.Host.Said.StartsWith("The Reports tool is not installed"), "without the Reports tool Share data stays off and says why: " + f.Host.Said);
            f.Game.Put("Mods/Tools/Reports/Nioh3Reports.ini", "[Report]\r\nShareData = 0\r\nShareAsked = 0\r\n");
            foreach (var s in tools.Switches) {
                bool was = s.On;
                int raised = 0;
                s.PropertyChanged += delegate { raised++; };
                s.Flip();
                var saved = ForgePrefs.Load(f.Settings);
                bool now = s.Id == "AutoFix" ? saved.AutoFixLoader : s.Id == "Sound" ? saved.SoundEnabled : s.Id == "LaunchWithGame" ? saved.LaunchWithGame : s.Id == "AutoUpdate" ? saved.AutoUpdateOnStartup : s.Id == "AskBeforeGame" ? saved.AsksBeforeGame : ShareChoice.On(f.Game.Dir);
                Check(s.On != was && now != was && s.ButtonText == (was ? "Off" : "On") && raised == 1, "the choice " + s.Id + " is switched, shown and saved");
                if (s.Id == "LaunchWithGame") Check(LaunchGuard.ReadGameLaunchSetting(f.Game.Dir, was) != was, "and written where the game reads it");
                s.Flip();
            }
            tools.CopySteamOption();
            Check(f.Host.Copied.EndsWith(" --launch-game -- %command%") && f.Host.Said.StartsWith("Copied Steam Launch Option!"), "the Steam option is copied");
            f.Host.CopyError = "busy";
            tools.CopySteamOption();
            Check(f.Host.Said == "Could not copy the launch option: busy", "a clipboard that does not work is said");
            f.Host.CopyError = null;
        }

        static void ToolsLaunchTests(ShellFixture f) {
            var launch = f.Shell.Tools.Launch;
            var host = f.Host;
            Check(launch.Selected.Text == "Steam (default)" && launch.Tone == Tone.Dim && launch.Methods.Count == (ForgePath.Windows ? 3 : 2), "Launch with starts at Steam: " + launch.Text);
            launch.Selected = launch.Methods.Last();
            Check(launch.ShowCustom && launch.Tone == Tone.Warn && host.Said == "Launch Nioh 3 now starts the game with Custom program." && LaunchSettings.Load(f.Settings).Method == LaunchMethod.Custom, "another way is saved at once, and says what is missing: " + launch.Text);
            string program = f.Game.At(ForgePath.Windows ? "my launcher.exe" : "my-launcher.exe");
            File.WriteAllText(program, "MZ");
            host.Files = new[] { program };
            launch.PickProgram();
            launch.CustomArgs = "--game nioh";
            if (ForgePath.Windows) Check(launch.Tone == Tone.Good && launch.Text == "Launch Nioh 3 starts " + program + " --game nioh", "the program is shown with its arguments: " + launch.Text);
            else {
                ForgePath.MakeRunnable(program);
                launch.CustomArgs = "GREETING='two words' --game nioh";
                Check(launch.Text == "Launch Nioh 3 starts " + program + " --game nioh\nIt sets GREETING='two words' WINEDLLOVERRIDES=dinput8=n,b" && launch.Tone == Tone.Good, "the program is shown with the variables it finds: " + launch.Text);
                launch.CustomArgs = "WINEDLLOVERRIDES=winmm=n,b --game nioh";
                Check(launch.Text.EndsWith("\nIt sets WINEDLLOVERRIDES='winmm=n,b;dinput8=n,b'"), "and the loader's own one as it will be: " + launch.Text);
                launch.CustomArgs = "--game nioh";
            }
            var saved = LaunchSettings.Load(f.Settings);
            Check(saved.CustomPath == program && saved.CustomArgs == "--game nioh", "and kept for the next start");
            if (ForgePath.Windows) {
                f.Started = null;
                f.Shell.Launch();
                Check(f.Started != null && f.Started.FileName == program, "Launch uses it right away");
            }
            launch.CustomArgs = new string('x', 5000);
            Check(launch.CustomArgs.Length == GameLauncher.MaxFieldLength, "a text has a longest length");
            launch.Selected = null;  // a list that is taken off the screen
            Check(launch.ShowCustom, "no choice is not a choice");
            launch.Selected = launch.Methods[0];
            host.Files = null;
        }

        static void ToolsProfileTests(ShellFixture f) {
            var tools = f.Shell.Tools;
            var host = f.Host;
            Func<string, ProfileRow> row = name => tools.Profiles.FirstOrDefault(p => p.Name == name);
            tools.NewProfileName = "  Boss runs ";
            tools.SaveProfile();
            var mine = row("Boss runs");
            Check(mine != null && mine.Badge == "Custom" && tools.NewProfileName == "" && host.Said == "Saved custom profile \"Boss runs\".", "Save current makes a profile and empties the box");
            tools.SaveProfile();
            Check(row("My Setup") != null, "without a name it is My Setup");

            mine.FlipEdit();
            var other = row("My Setup");
            other.FlipEdit();
            Check(!mine.Editing && other.Editing && other.EditButtonText == "Close", "one form is open at a time");
            other.EditName = "Boss runs";
            other.SaveEdit();
            Check(other.Editing && other.EditName == "Boss runs" && row("My Setup") != null, "a name in use: the form stays open with the text: " + host.Said);
            other.EditName = "Quiet";
            other.EditText = "No meters";
            other.SaveEdit();
            Check(row("My Setup") == null && row("Quiet") != null && row("Quiet").Text == "No meters" && !tools.Profiles.Any(p => p.Editing), "an edit is saved");

            var preset = tools.Profiles.First(p => p.Badge == "Preset");
            string gone = preset.Name;
            host.Asked = null;
            preset.Delete();
            Check(host.Asked == null && row(gone) == null && tools.CanRestoreProfiles && host.Said.Contains("Restore defaults"), "a deleted preset can come back");
            tools.RestoreProfiles();
            Check(row(gone) != null && !tools.CanRestoreProfiles, "Restore defaults brings it back");

            host.SaveTo = f.Game.At("out.json");
            row("Quiet").Export();
            Check(File.Exists(host.SaveTo) && host.SaveAsked.Name == "Quiet.json", "a profile is exported");
            host.Asked = null;
            host.Answer = new ForgeAnswer { Yes = false };
            row("Quiet").Delete();
            Check(row("Quiet") != null && host.Asked != null && host.Asked.Tone == Tone.Danger && host.Asked.Text.Contains("Quiet"), "the player's own profile is only deleted when they say so");
            host.Answer = new ForgeAnswer { Yes = true };
            row("Quiet").Delete();
            Check(row("Quiet") == null, "and then it is");
            host.Files = new[] { host.SaveTo };
            tools.ImportProfile();
            Check(row("Quiet") != null && host.Said == "Imported custom profile \"Quiet\".", "and imported again");
            Check(ForgePath.SafeName("a/b: c?") == "a_b_ c_" && ForgePath.SafeName(" .. ") == "_", "a profile's name is a file's name without what a file may not have");

            f.Shell.Go(ForgeLink.Mods);
            f.Shell.Mods.Refresh();
            f.Shell.Session.Library.Toggle(f.Shell.Session.Library.Read().First(m => m.Name.EndsWith("EngineFix")));
            f.Shell.Go(ForgeLink.Tools);
            host.Asked = null;
            host.Answer = new ForgeAnswer { Yes = false };
            row("Quiet").Apply();
            Check(host.Asked != null && host.Asked.Yes == "Apply" && !f.Shell.Session.Library.Read().First(m => m.Name.EndsWith("EngineFix")).Enabled, "Apply asks before it overwrites what is in no profile");
            tools.NewProfileName = "Engine off";
            tools.SaveProfile();
            host.Asked = null;
            row("Quiet").Apply();
            Check(host.Asked == null, "not when a profile has it");
            var fix = f.Shell.Session.Settings.Categories.SelectMany(c => c.Items).First(i => i.Section == "ExtraPerf" && i.Key == "Preset");
            string was = fix.Value;
            f.Shell.Session.Settings.SetValue(fix, was == "3" ? "4" : "3");
            row("Quiet").Apply();
            bool named = row("Quiet").Profile.Settings.Any(s => s.Key == "Preset");
            Check((host.Asked != null) == named, "a setting counts when the profile would change it");
            host.Answer = new ForgeAnswer { Yes = true };
            row("Quiet").Apply();
            Check(f.Shell.Session.Library.Read().First(m => m.Name.EndsWith("EngineFix")).Enabled && f.Shell.Mods.FooterText.Contains("4 / 7"), "Apply switches the mods, and the Mods page knows it: " + host.Said + " " + f.Shell.Mods.FooterText);
            host.SaveTo = null;
            host.Files = null;
        }

        static void CaptureTests(ShellFixture f) {
            var tools = f.Shell.Tools;
            var host = f.Host;
            Func<string> report = delegate {  // the text of the newest one; its name has the time in seconds, so the next one may be the same file
                string file = Directory.GetFiles(f.Game.Dir, "Nioh3-Emergency-Report-*.txt").OrderBy(p => p).LastOrDefault();
                return file == null ? "" : File.ReadAllText(file);
            };
            int seconds = 0;
            var second = typeof(ToolsPage).GetMember("CaptureSecond", System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.Instance);
            Check(second.Length == 1, "the app's own test can shorten the capture");
            tools.CaptureSecond = delegate { seconds++; };
            host.Text = null;
            tools.Capture();
            Check(host.TextAsked.MaxLength == 300 && seconds == 0 && tools.CanCapture, "a capture that is cancelled does nothing");
            host.Text = "froze at the shrine";
            using (var self = Process.GetCurrentProcess()) f.Pids = new[] { self.Id };
            tools.Capture();
            Check(seconds == 30 && host.Said.StartsWith("Upload failed (") && tools.CanCapture, "a capture watches for 30 seconds and keeps its report when it cannot be sent: " + host.Said);
            string text = report();
            Check(File.ReadAllText(ActivityLog.LogPath(f.Game.Dir)).Contains("Emergency capture (30s): froze at the shrine") && text.Contains("still running at t=30s") && text.Contains("t=5s: alive"), "the report has what was seen, the log has the note");
            Check(text.Contains("note:      Emergency capture (30s): froze at the shrine"), "and so has the report, which is all there is when it was not sent");
            f.Pids = new[] { int.MaxValue - 3 };
            seconds = 0;
            tools.Capture();
            Check(seconds == 0 && report().Contains("exited early at t=1s"), "a game that ends stops the capture");
            f.Pids = new int[0];
            f.Started = null;
            tools.Capture();
            Check(f.Started != null && seconds == 45 && report().Contains("did not start within 45s"), "a game that does not start is said in the report");
            host.Text = null;
        }

        static void SavesPageTests(string temp) {
            var later = new Queue<Action>();
            bool wait = false;
            using (var f = new ShellFixture(temp, "saves-page", work => { if (wait) later.Enqueue(work); else work(); })) {
                var host = f.Host;
                var page = f.Shell.Saves;
                f.Shell.Go(ForgeLink.Saves);
                Check(!page.CanTake && !page.CanOpenFolder && page.NoSlotsText != null && page.FolderText.StartsWith("Nioh 3 save folder not found yet"), "Saves without a save folder says so");
                string slot = Path.Combine(SaveSnapshotStore.SaveRootOverride, "76561190000000000", "SAVEDATA00"), file = Path.Combine(slot, "SAVEDATA.BIN");
                Directory.CreateDirectory(slot);
                File.WriteAllText(file, "first");
                page.RefreshNow();
                Check(page.CanTake && page.Slots.Any(s => s.Name == "Character Save Slot 1" && s.AccountText == "ID 76561190000000000") && page.NoSlotsText == null, "the slots of the game are listed: " + string.Join(", ", page.Slots.Select(s => s.Name).ToArray()));
                Check(SaveSlotRow.NameOf("SYSTEMSAVEDATA00") == "System Settings Save" && SaveSlotRow.NameOf("RECENT_BACKUP_03") == "Game Auto-Backup (03)" && SaveSlotRow.NameOf("other") == "other", "slots have readable names");

                page.NewName = "Before the boss";
                wait = true;
                page.Take();
                Check(page.Busy && !page.CanTake, "a backup runs beside the window");
                page.Take();
                wait = false;
                Check(later.Count == 1, "and only once");
                while (later.Count > 0) later.Dequeue()();
                Check(!page.Busy && page.Snapshots.Count == 1 && page.Snapshots[0].Name == "Before the boss" && page.NewName == "" && host.Said.StartsWith("Saved snapshot"), "it is in the list");

                var row = page.Snapshots[0];
                var list = page.Snapshots;
                page.Refresh();
                Check(ReferenceEquals(list, page.Snapshots), "the list stays the same object while nothing in it changes");
                int raised = 0;
                row.PropertyChanged += delegate { raised++; };
                f.Pids = new[] { 4242 };
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(1));
                Check(page.GameTone == Tone.Warn && !row.CanRestore && raised == 1 && page.CanTake, "a running game locks Restore, not the backup");
                host.Asked = null;
                row.Restore();
                Check(host.Asked == null, "nothing is asked then");
                f.Pids = new int[0];
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(2));

                File.WriteAllText(file, "second");
                host.Answer = new ForgeAnswer { Yes = false };
                row.Restore();
                Check(File.ReadAllText(file) == "second", "No changes nothing");
                host.Answer = new ForgeAnswer { Yes = true };
                row.Restore();
                Check(File.ReadAllText(file) == "first" && page.Snapshots.Count == 2 && host.Said.StartsWith("Restored \"Before the boss\""), "Restore brings the save back and keeps a backup of the one before");

                Check(!host.Asked.Text.Contains("removes"), "the question says nothing of a removed slot when there is none");
                string second = Path.Combine(Path.GetDirectoryName(slot), "SAVEDATA01"), auto = Path.Combine(Path.GetDirectoryName(slot), "RECENT_BACKUP_00");
                Directory.CreateDirectory(second);
                File.WriteAllText(Path.Combine(second, "SAVEDATA.BIN"), "later");
                File.SetLastWriteTimeUtc(Path.Combine(second, "SAVEDATA.BIN"), DateTime.UtcNow.AddHours(1));
                host.Answer = new ForgeAnswer { Yes = false };
                row.Restore();
                Check(host.Asked.Text.Contains("This removes Character Save Slot 2, which is newer than this backup. Your current saves are backed up first.") && Directory.Exists(second), "the question names the slot that goes: " + host.Asked.Text);
                Directory.CreateDirectory(auto);
                File.WriteAllText(Path.Combine(auto, "SAVEDATA.BIN"), "older");
                File.SetLastWriteTimeUtc(Path.Combine(auto, "SAVEDATA.BIN"), DateTime.UtcNow.AddYears(-1));
                row.Restore();
                Check(host.Asked.Text.Contains("This removes Game Auto-Backup (00) and Character Save Slot 2, which are not in this backup."), "all of them, and not as newer when one is not: " + host.Asked.Text);
                Directory.Delete(second, true);
                Directory.Delete(auto, true);
                host.Answer = new ForgeAnswer { Yes = true };

                host.SaveTo = Path.Combine(temp, "backup.zip");
                page.Snapshots.First(s => s.Name == "Before the boss").Export();
                Check(File.Exists(host.SaveTo) && host.Said == "Exported save snapshot to backup.zip.", "a backup is exported");
                page.Snapshots.First(s => s.Name == "Before the boss").Delete();
                Check(host.Asked.Tone == Tone.Danger && page.Snapshots.Count == 1 && File.Exists(file), "a backup is deleted, the save is not touched");
                Check(page.NoLibraryText != null && !page.CanOpenLibrary, "no in-game library yet");

                LibraryTest(f, page, file);
            }
        }

        static void LibraryTest(ShellFixture f, SavesPage page, string file) {
            f.Saves.Copy("Archer", "archer", true);
            page.Refresh();
            var row = page.LibrarySlots.Single();
            Check(row.Name == "Archer" && !row.Active && row.CanSwitch && page.CanOpenLibrary && page.NoLibraryText == null, "a slot of the in-game library is listed");
            row.Switch();
            Check(File.ReadAllText(file) == "archer" && page.LibrarySlots.Single().Active && f.Host.Asked.Yes == "Switch slot", "Switch puts it in the save folder, and it is the active one: " + f.Host.Said);
        }

        static void FoldersPageTests(string temp) {
            using (var f = new ShellFixture(temp, "folders-page", null)) {
                var page = f.Shell.Folders;
                f.Shell.Go(ForgeLink.Folders);
                Check(page.Text.StartsWith("Choose the game folder") && page.Groups.Count > 0, "Folders without a game folder: " + page.Text);
                Check(page.Groups.SelectMany(g => g.Rows).All(r => !r.Text.Contains("Install layout")), "no layout is named then");
                Check(ForgeFolders.ProgramText("/opt/forge/nioh3-mod-forge") == "The nioh3-mod-forge you are running." && ForgeFolders.ProgramText(null) == "The program you are running.", "the program has its own name");
                f.Shell.Session.Open(f.Game.Dir, false);
                Check(page.Groups.SelectMany(g => g.Rows).Any(r => r.Text.Contains("Install layout: ")), "with a game folder it is");
                var all = page.Groups.SelectMany(g => g.Rows).ToList();
                Check(ForgePath.Windows || all.All(r => !r.Name.Contains("\\") && !r.Text.Contains("\\")), "Linux: no row shows a Windows path: " + string.Join("; ", all.Where(r => (r.Name + r.Text).Contains("\\")).Select(r => r.Name + ": " + r.Text)));
                string wrong;
                var gone = new ForgeLocation { Label = "Performance\\EngineFix", Path = Path.Combine(temp, "no-such-place") };
                Check(!ForgeFolders.Open(gone, out wrong) && wrong.StartsWith("Performance" + Path.DirectorySeparatorChar + "EngineFix was not found") && gone.ShownLabel == "Performance" + Path.DirectorySeparatorChar + "EngineFix", "a folder is named the way this system writes it: " + wrong);
                var ini = all.First(r => r.Name == "Nioh3EngineFix.ini");
                Check(ini.Exists && ini.OpenText == "Show file" && all.Any(r => !r.Exists && r.OpenText == "(not found)") && page.Text.Contains(all.Count(r => r.Exists) + " of " + all.Count + " found."), "every place is listed: " + page.Text);
                ini.CopyPath();
                Check(f.Host.Copied == ini.Path && f.Host.Said == "Copied: " + ini.Path, "a path is copied");
                var groups = page.Groups;
                page.RefreshNow();
                Check(ReferenceEquals(groups, page.Groups), "the list stays the same object while nothing in it changes");
                File.Delete(ini.Path);
                ini.Open();
                Check(f.Host.Said.Contains("was not found") && page.Groups.SelectMany(g => g.Rows).All(r => r.Path != ini.Path), "a file that went away is said and leaves the list");
            }
        }
    }
}
