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
            var alone = LaunchSettings.Parse(new LaunchSettings { Method = LaunchMethod.Custom, CustomArgs = "A=1 'x y'", CustomWorkDir = "/tmp" }.ToJson(true), true);
            Check(alone.CustomPath == "" && alone.CustomArgs == "A=1 'x y'" && alone.CustomWorkDir == "/tmp" && LaunchSettings.Parse(new LaunchSettings().ToJson(true), true).CustomPath == "", "arguments without a program are still arguments after a restart: " + alone.CustomPath + " | " + alone.CustomArgs);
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
                Check(plan("heroic", "").Error == "The program to launch with was not found on PATH: heroic" && !plan("", "").Ok && !plan("", "lutris x").Ok && !plan("lutris", "'x").Ok && !plan("nioh3-mod-forge", "").Ok && !plan("bin/lutris", "").Ok, "what cannot start says why");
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
            Check(entry.StartsWith("[Desktop Entry]\n") && entry.Contains("\nExec=env \"/opt/My \\\\$App/100%%/forge\" -- %F\n") && LinuxDesktop.MenuEntry("/opt/forge", "/i.png").Contains("\nExec=\"/opt/forge\" -- %F\nIcon=/i.png\n"), "the menu entry quotes the path of the program; one with a % is started by env");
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

        // A message without a window of Mod Forge. No test shows one: the hook and made-up commands stand in.
        static void TellTests(string temp) {
            var hook = ForgePlatform.TellHook;
            try {
                string said = null;
                ForgePlatform.TellHook = (title, text) => { said = title + "|" + text; return true; };
                Check(ForgePlatform.Tell("Mod Forge", "No window.") && said == "Mod Forge|No window.", "a message goes to the desktop");
                ForgePlatform.TellHook = (title, text) => { throw new InvalidOperationException("no desktop"); };
                Check(!ForgePlatform.Tell("Mod Forge", "No window."), "one that cannot be shown is not an error of its own");
            } finally { ForgePlatform.TellHook = hook; }
            Func<IList<ForgeCommand>, string> text2 = list => string.Join(" | ", list.Select(c => c.Start.FileName + " " + c.Start.Arguments).ToArray());
            string all = text2(new LinuxDesktop(p => true).Tell("Mod Forge", "-No <b>window</b>.\nTry again."));
            Check(all == "zenity --error --no-markup \"--title=Mod Forge\" \"--text=-No <b>window</b>.\nTry again.\" | kdialog --title \"Mod Forge\" --error \"-No <b>window</b>.\nTry again.\" | notify-send --urgency=critical -- \"Mod Forge\" \"-No &lt;b&gt;window&lt;/b&gt;.\nTry again.\"", "Linux: zenity, then kdialog, then notify-send: " + all);
            Check(text2(new LinuxDesktop(p => p == "notify-send").Tell("a", "b")) == "notify-send --urgency=critical -- a b" && new LinuxDesktop(p => false).Tell("a", "b").Count == 0, "only what is installed");
            Func<string, ForgeCommand> run = line => {
                var c = ForgePath.Windows ? ForgeCommand.Of("cmd.exe", new[] { "/c" }.Concat(line.Split(' ')).ToArray()) : ForgeCommand.Of("sh", "-c", line);
                c.Start.CreateNoWindow = true;
                return c;
            };
            string marker = Path.Combine(temp, "tell-second");
            var second = run("mkdir tell-second");
            second.Start.WorkingDirectory = temp;
            Check(ForgePlatform.ShowFirst(new[] { run("exit 1"), second }, 60000) && Directory.Exists(marker), "one that ends with an error at once: the next is tried");
            Directory.Delete(marker);
            Check(ForgePlatform.ShowFirst(new[] { run(ForgePath.Windows ? "ping -n 3 127.0.0.1" : "sleep 2"), second }) && !Directory.Exists(marker), "one that stays is what the player sees: no second message");
            Check(!ForgePlatform.ShowFirst(new[] { run("exit 1"), ForgeCommand.Of("no-such-program-here") }, 60000), "none works: false");
        }

        // An install that fails leaves the game folder as it was, also without an empty backup folder.
        static void FailedImportTests(string temp) {
            var g = new FakeGame(temp, "failed-import");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Put("data/one.bin", "old");
            string pack = Path.Combine(temp, "failed-pack", "data");
            Directory.CreateDirectory(pack);
            File.WriteAllText(Path.Combine(pack, "one.bin"), "new");
            File.WriteAllText(Path.Combine(pack, "two.bin"), "new");
            Func<string[]> backups = () => Directory.GetDirectories(g.Dir, Library.ImportBackupPrefix + "*");
            using (new FileStream(Path.Combine(pack, "two.bin"), FileMode.Open, FileAccess.ReadWrite, FileShare.None)) {
                var drop = new Library(g.Dir).ImportDrop(new[] { pack }, false);
                Check(drop.Errors.Count == 1 && g.Get("data/one.bin") == "old" && !File.Exists(g.At("data/two.bin")), "a failed install puts the files back: " + string.Join(" ", drop.Errors.ToArray()));
                Check(backups().Length == 0, "and leaves no empty backup folder");
            }
            var journal = new Library.MirrorJournal { BackupDir = g.At(Library.ImportBackupPrefix + "x") };
            g.Put(Library.ImportBackupPrefix + "x/data/kept.bin", "only copy");
            Directory.CreateDirectory(g.At(Library.ImportBackupPrefix + "x/empty/deep"));
            journal.Rollback();
            Check(g.Get(Library.ImportBackupPrefix + "x/data/kept.bin") == "only copy", "a backup folder with a file in it stays");
            foreach (string dir in backups()) Directory.Delete(dir, true);
            var good = new Library(g.Dir).ImportDrop(new[] { pack }, false);
            Check(good.Errors.Count == 0 && g.Get("data/one.bin") == "new" && backups().Length == 1, "an install that works keeps the old file there");
        }

        // Linux: Mods is what our DLLs ask for, mods what the Loose File Loader asks for. With both there, each gets its own.
        static void TwoModsTests(string temp) {
            var drop = new[] { "MODS/Glow/manifest.ini", "MODS/Glow/Glow.dll", "MODS/Glow/art/a.png", "MODS/coat/a.g1t", "MODS/readme.txt", "plugins/x.dll" };
            Func<bool, string> kinds = perFolder => {
                var loose = Library.LooseFiles(drop, perFolder);
                return string.Join(" ", drop.Select(r => Library.ModsName(r, loose(r))).ToArray());
            };
            Check(kinds(true) == "Mods/Glow/manifest.ini Mods/Glow/Glow.dll Mods/Glow/art/a.png mods/coat/a.g1t mods/readme.txt plugins/x.dll", "modules go to Mods and loose files to mods, whatever the drop calls the folder: " + kinds(true));
            Check(kinds(false).StartsWith("Mods/Glow/manifest.ini") && !kinds(false).Contains("mods/"), "on Windows a drop with a module is all ours");

            foreach (string have in new[] { "Mods mods", "mods", "Mods", "" }) {
                var there = new HashSet<string>(have.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries), StringComparer.Ordinal);
                Func<string, string> placed = rel => ForgePath.FindCase("/g", rel, p => there.Contains(p.Replace('\\', '/').Substring(3)), d => d == "/g" ? there.ToArray() : new string[0]).Replace('\\', '/').Substring(3);
                string want = have == "Mods mods" ? "mods/a Mods/b" : have == "" ? "mods/a Mods/b" : have + "/a " + have + "/b";
                Check(placed("mods/a") + " " + placed("Mods/b") == want, "there: \"" + have + "\", so they go to " + want);
            }

            var g = new FakeGame(temp, "two-mods");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Put("Mods/Old/x.txt", "x");
            if (!ForgePath.Windows) g.Put("mods/old.g1t", "x");  // two real folders
            string pack = Path.Combine(temp, "two-mods-pack");
            foreach (string rel in new[] { "MODS/Glow/manifest.ini", "MODS/Glow/Glow.dll", "MODS/coat/a.g1t" }) {
                string file = Path.Combine(pack, rel.Replace('/', Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                File.WriteAllText(file, rel.EndsWith(".ini") ? "[Mod]\r\nName=Glow\r\nDll=Glow.dll\r\n" : "x");
            }
            var done = new Library(g.Dir).ImportDrop(new[] { pack }, false);
            int folders = Directory.GetDirectories(g.Dir).Count(d => Path.GetFileName(d).Equals("mods", StringComparison.OrdinalIgnoreCase));
            Check(done.Errors.Count == 0 && File.Exists(g.At("Mods/Glow/Glow.dll")) && File.Exists(g.At("mods/coat/a.g1t")) && folders == (ForgePath.Windows ? 1 : 2), "a real install puts both where the game looks: " + string.Join(" ", done.Errors.ToArray()));
            if (!ForgePath.Windows) {
                var one = new FakeGame(temp, "one-mods");
                one.Put("Nioh3Engine.asi", "ENGINE");
                one.Put("mods/old.g1t", "x");
                new Library(one.Dir).ImportDrop(new[] { pack }, false);
                Check(File.Exists(one.At("mods/Glow/Glow.dll")) && File.Exists(one.At("mods/coat/a.g1t")) && !Directory.Exists(one.At("Mods")), "with one folder there, no second is made");
                Check(EngineLayout.TwoModsFolders(g.Dir) && !EngineLayout.TwoModsFolders(one.Dir), "two real folders are seen");
            }

            var names = EngineLayout.FolderNames;
            try {
                Func<bool> warned = () => DiagnosticsBundle.RunHealthCheck(g.Dir, null, null).Items.Any(i => i.Severity == HealthSeverity.Warn
                    && i.Detail == "There are two folders, Mods and mods. The game sees them as different, so some mods may not load.");
                Func<bool> reported = () => ReportSender.BuildSnapshot(g.Dir, null, null, null, null).Contains("There are two folders, Mods and mods. The game sees them as different, so some mods may not load.");
                EngineLayout.FolderNames = dir => new[] { "Mods", "mods", "plugins" };
                Check(warned() && reported(), "two folders: the health check warns, and a report says it");
                EngineLayout.FolderNames = dir => new[] { "mods", "Mods2" };
                Check(!warned() && !reported(), "one folder: neither");
            } finally { EngineLayout.FolderNames = names; }
        }

        sealed class FakePlaces : IForgePlaces {
            public string State { get; set; }
            public string Snapshots { get; set; }
            public string Programs { get; set; }
            public string Desktop { get; set; }
            public string[] Games = new string[0];
            public IEnumerable<string> GameFolders() { return Games; }
            public string SaveRoot(string gameFolder) { return null; }
            public string SaveLibrary(string gameFolder) { return null; }
        }

        // The game Mod Forge is installed in is found without a question, however deep its folder is.
        static void FindOwnGameTests(string temp) {
            var before = ForgePlatform.Places;
            try {
                var steam = new FakeGame(temp, "own-steam");
                ForgePlatform.Places = new FakePlaces { Games = new[] { Path.Combine(temp, "own-none"), steam.Dir } };
                string settings = Path.Combine(temp, "own-state", "folder.txt");
                Func<string, string> find = exe => new ForgeStart { SettingsPath = settings, Program = exe }.FindGame();
                foreach (string rel in new[] { "Nioh3Engine/Nioh3ModForge/", "Nioh3ModForge/", "Nioh3Engine/Nioh3ModForge/linux/", "Nioh3Engine/", "" }) {
                    var g = new FakeGame(temp, "own-" + rel.Replace('/', '-'));
                    g.Put(rel + "Nioh3ModForge.bin", "EXE");
                    Check(find(g.At(rel + "Nioh3ModForge.bin")) == g.Dir, "Mod Forge in <game>/" + rel + " finds that game, before the one of Steam");
                }
                var deep = new FakeGame(temp, "own-deep");
                deep.Put("a/b/c/d/Nioh3ModForge.bin", "EXE");
                Check(find(deep.At("a/b/c/d/Nioh3ModForge.bin")) == steam.Dir, "four folders, not more");
                string outside = Path.Combine(temp, "own-apps", "Nioh3Engine", "Nioh3ModForge");
                Directory.CreateDirectory(outside);
                Check(find(Path.Combine(outside, "Nioh3ModForge.bin")) == steam.Dir && find(null) == steam.Dir, "outside a game folder it takes the one of Steam, whatever its folders are called");
                ForgePlatform.Places = new FakePlaces();
                Check(find(Path.Combine(outside, "Nioh3ModForge.bin")) == null, "or none");
                var saved = new FakeGame(temp, "own-saved");
                Directory.CreateDirectory(Path.GetDirectoryName(settings));
                File.WriteAllText(settings, saved.Dir);
                Check(find(deep.At("Nioh3ModForge.bin")) == saved.Dir, "the game the player chose comes first");
                File.Delete(settings);
                if (!ForgePath.Windows) {  // started through a link to the program, or to its folder
                    var real = new FakeGame(temp, "own-real");
                    real.Put("Nioh3Engine/Nioh3ModForge/Nioh3ModForge.bin", "EXE");
                    string links = Path.Combine(temp, "own-links"), file = Path.Combine(links, "forge"), folder = Path.Combine(links, "folder");
                    Directory.CreateDirectory(links);
                    symlink(real.At("Nioh3Engine/Nioh3ModForge/Nioh3ModForge.bin"), file);
                    symlink("../own-real/Nioh3Engine/Nioh3ModForge", folder);
                    Check(find(file) == ForgePath.Real(real.Dir), "Linux: a link to the program leads to its game: " + find(file));
                    Check(find(folder + "/Nioh3ModForge.bin") == ForgePath.Real(real.Dir), "Linux: a link to its folder too");
                }
            } finally { ForgePlatform.Places = before; }
        }

        // What Mod Forge writes and starts outside the game folder goes where Places and the hooks say.
        static void OwnPlacesTests(string temp) {
            var before = ForgePlatform.Places;
            try {
                string programs = Path.Combine(temp, "own-menu", "applications");
                Directory.CreateDirectory(programs);
                ForgePlatform.Places = new FakePlaces { Programs = programs };
                LaunchGuard.EnsureStartMenuShortcut(ForgePath.Windows ? Path.Combine(Environment.SystemDirectory, "notepad.exe") : "/bin/sh");  // a program in the temp folder gets none
                string[] made = Directory.GetFiles(programs).Select(Path.GetFileName).ToArray();
                Check(made.SequenceEqual(new[] { ForgePath.Windows ? "Nioh 3 Mod Forge.lnk" : LinuxDesktop.MenuFile }), "the Start menu entry goes into the folder of Places: " + string.Join(", ", made));
                Check(new UninstallSystem().Shortcuts(temp, null).All(s => !s.StartsWith(programs, StringComparison.Ordinal)), "the uninstaller leaves an entry that is not Mod Forge's");
                ForgePlatform.Places = new FakePlaces();
                LaunchGuard.EnsureStartMenuShortcut(ForgePath.Windows ? Path.Combine(Environment.SystemDirectory, "notepad.exe") : "/bin/sh");
                Check(!new UninstallSystem().Shortcuts(temp, null).Any(), "and without such a folder nothing is written or found");
                if (ForgePath.Windows) {
                    string desktop = Path.Combine(temp, "own-desktop"), link = Path.Combine(desktop, "Mod Forge.lnk");
                    Directory.CreateDirectory(desktop);
                    var kind = Type.GetTypeFromProgID("WScript.Shell");
                    object entry = kind.InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, Activator.CreateInstance(kind), new object[] { link });
                    entry.GetType().InvokeMember("TargetPath", System.Reflection.BindingFlags.SetProperty, null, entry, new object[] { Path.Combine(temp, "Nioh3ModForge.exe") });
                    entry.GetType().InvokeMember("Save", System.Reflection.BindingFlags.InvokeMethod, null, entry, null);
                    ForgePlatform.Places = new FakePlaces { Desktop = desktop };
                    Check(new UninstallSystem().Shortcuts(temp, null).SequenceEqual(new[] { link }), "Windows: the player's shortcut on the desktop is found, in the folder of Places");
                }
            } finally { ForgePlatform.Places = before; }

            ProcessStartInfo helper = null;
            try {
                ForgePlatform.StartHelper = info => { helper = info; return true; };
                string left = Path.Combine(temp, "own-left");
                Directory.CreateDirectory(left);
                Check(new UninstallSystem().FinishAfterClose(new List<string> { left }, new List<string>()) && helper != null && !helper.UseShellExecute && Directory.Exists(left), "the helper after an uninstall goes to the hook and is not started");
                ForgePlatform.StartHelper = info => false;
                Check(!new UninstallSystem().FinishAfterClose(new List<string> { left }, new List<string>()), "which can also say that it did not start");
            } finally { ForgePlatform.StartHelper = null; }
        }

        sealed class NoSteam : IForgeDesktop {
            public IList<ForgeCommand> Show(string path, bool isFile) { return new ForgeCommand[0]; }
            public IList<ForgeCommand> Open(string target) { return new[] { ForgeCommand.Of("no-such-program-here", target) }; }
        }

        // Mod files dropped on the program's icon, or given as arguments.
        static void StartFileTests(string temp) {
            var g = new FakeGame(temp, "start-files");
            g.Put("Nioh3Engine.asi", "ENGINE");
            string mod = Path.Combine(temp, "Dropped.asi"), other = Path.Combine(temp, "Second.asi");
            File.WriteAllText(mod, "MOD");
            File.WriteAllText(other, "MOD2");
            var host = new FakeHost { Folder = g.Dir };
            Func<string, string, ForgeShell> start = delegate(string root, string file) {
                var shell = new ForgeShell(new ForgeStart { Root = root, SettingsPath = Path.Combine(temp, "start-files-state", "folder.txt"), Files = new[] { file } }, host, work => work());
                shell.Start();
                shell.Stop();
                return shell;
            };
            Func<ForgeShell, string, bool> has = (shell, name) => shell.Session.Ready && shell.Session.Library.Read().Any(m => m.Name.StartsWith(name));
            Check(has(start(g.Dir, mod), "Dropped"), "a mod file given at the start is added: " + host.Said);
            var later = new ForgeShell(new ForgeStart { Root = Path.Combine(temp, "no-game-here"), SettingsPath = Path.Combine(temp, "start-files-state2", "folder.txt"), Files = new[] { other } }, host, work => work());
            later.Start();
            later.Stop();
            Check(!later.Session.Ready && host.Said.Contains("Second.asi"), "without a game folder it waits: " + host.Said);
            later.ChooseGameFolder();
            Check(has(later, "Second"), "and is added when the folder is chosen: " + host.Said);
            foreach (string file in Directory.GetFiles(g.Dir, "Second*", SearchOption.AllDirectories)) File.Delete(file);
            later.ChooseGameFolder();
            Check(!has(later, "Second"), "once");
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
                g.Module("BossRush");
                g.Module("Training");
                g.Menu("[Menu]\r\nKey=F10\r\n");
                g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
                g.Put("alpha.asi", "A");
                string settings = Path.Combine(temp, "shell-state", "folder.txt");
                Check(ForgeStart.Of(new[] { "--settings", settings, "--root", g.Dir, "--after-update", "77" }).AfterUpdate == 77 && ForgeStart.Of(new string[0]).AfterUpdate == null
                    && ForgeStart.Of(new string[0]).SettingsPath == ForgeStart.DefaultSettingsPath(), "the start options are read");

                string here = Environment.CurrentDirectory;
                Func<string[], string> files = args => string.Join("|", ForgeStart.Of(args).Files.Select(p => p.StartsWith(here) ? p.Substring(here.Length + 1) : p).ToArray());
                Check(files(new[] { "a.zip", "--settings", settings, "--unknown", "b.asi", "--root", g.Dir, "--after-update", "7", "--", "-c.zip", "--root" }) == "a.zip|b.asi|-c.zip|--root" && files(new[] { "--launch-game", "--", "Nioh3.exe" }) == "" && files(new[] { "--check-update-prompt", "--", "Nioh3.exe" }) == "",
                    "files among the start options are taken, the game's own command is not");
                Check(files(new[] { "--tab", "settings", "--search", "boss", "--shot", "a.png", "--port", "80", "--web", "--no-browser", "a.zip" }) == "a.zip" && ForgeStart.Of(new[] { "--tab", "settings", "--search", "boss", "--shot", "a.png", "--port", "80", "--web" }).Ignored.SequenceEqual(new[] { "--port", "--web" }), "the options of the older Mod Forges are no files; what is gone is ignored with its value");
                var seen = ForgeStart.Of(new[] { "--tab", "KeyBinds", "--search", "boss", "--shot", "a.png" });
                Check(seen.Tab == ForgeLink.Hotkeys && seen.Search == "boss" && seen.Shot == Path.GetFullPath("a.png"), "a page, a search and a picture can be asked for");
                var odd2 = ForgeStart.Of(new[] { "--tab", "nowhere", "--search", "--shot" });
                Check(odd2.Tab == null && odd2.Search == null && odd2.Shot == null && odd2.Ignored.SequenceEqual(new[] { "--tab" }), "a page nobody knows is told, an option without its value does nothing");
                Check(files(new[] { "--search", "Camera.asi", "a.zip", "--tab", "--root", g.Dir }) == "a.zip" && ForgeStart.Of(new[] { "--tab", "--root", g.Dir }).Root == g.Dir, "the value may look like a file; another option is none");
                Check(files(new[] { "--foo", "bar", "--foo=bar", "-x", "7", "a.zip" }) == "a.zip" && files(new[] { "--foo", "mod.zip" }) == "mod.zip" && files(new[] { "--foo", "Mod.ASI", "b.7z" }) == "Mod.ASI|b.7z",
                    "an option nobody knows is ignored with its value, but a mod after it is installed");
                string odd = Path.Combine(temp, "no-extension");
                File.WriteAllText(odd, "x");
                Check(ForgeStart.Of(new[] { "--foo", odd }).Files.Single() == odd && ForgeStart.Of(new[] { "--foo", g.Dir }).Files.Single() == g.Dir && files(new[] { "--foo", "--", "--tab", "x" }) == "--tab|x", "so is a file or folder that is there, and everything after --");
                Check(ForgeStart.Of(new[] { "--demo", "--tidy", "--fullscreen", "--selftest", "--root", g.Dir, "--launch-game", "--", "x", "--foo" }).Ignored.Count == 0, "the options there are are not reported");
                string startLog = ActivityLog.LogPath(g.Dir);
                Func<int> told = () => File.Exists(startLog) ? File.ReadAllLines(startLog).Count(l => l.Contains("[START_OPTIONS]")) : 0;
                int toldBefore = told();
                var odds = ForgeStart.Of(new[] { "--port", "80", "--foo=private", "bar.zip", "--root", g.Dir, "--settings", Path.Combine(temp, "odd-state", "folder.txt") });
                odds.Files = new string[0];
                var odder = new ForgeShell(odds, host, work => work());
                odder.Start();
                odder.Stop();
                Check(told() == toldBefore + 1 && File.ReadAllText(startLog).Contains("no such option: --port, --foo") && !File.ReadAllText(startLog).Contains("private"), "one line in the activity log names them, without their values");
                StartFileTests(temp);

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
                Check(shell.Page == ForgeLink.Hotkeys && shell.Hotkeys.Shown != null && shell.Hotkeys.Shown.Id == "Menu:Menu.Key", "the menu's chip goes to its key");
                Check(shell.Follow(new ForgeLink { Page = ForgeLink.Settings }) && shell.Page == ForgeLink.Settings && !shell.Follow(new ForgeLink { Page = ForgeLink.NewCategory }) && !shell.Follow(new ForgeLink { Page = ForgeLink.Mods, Files = new[] { "alpha.asi" } }), "links go to their page; the window does the rest");
                shell.Follow(new ForgeLink { Page = ForgeLink.File, Target = Path.Combine(g.Dir, "not-there.ini") });
                Check(host.Said.StartsWith("not-there.ini was not found"), "a file that is gone is not opened: " + host.Said);

                shell.Go(ForgeLink.Mods);
                foreach (var group in shell.Mods.Groups) if (!group.Open) group.Flip();
                foreach (var part in shell.Mods.Groups.SelectMany(x => x.Parts)) if (!part.Open) part.Flip();
                Func<string, ModRow> rowOf = name => shell.Mods.Groups.SelectMany(x => x.Parts).SelectMany(x => x.Rows).First(r => r.File.EndsWith(name));
                var row = rowOf("EngineFix");
                row.FlipDetails();
                Check(row.Details.KeysLink == null, "Engine Fix has no key: the menu's are the menu's own");
                row.FlipDetails();
                row = rowOf("BossRush");
                row.FlipDetails();
                Check(row.Details.KeysLink == null, "Boss Rush has no key: its pages open in the mod menu");
                row.FlipDetails();
                row = rowOf("Training");
                row.FlipDetails();
                Check(row.Details.KeysLink != null && shell.Follow(row.Details.KeysLink) && shell.Hotkeys.Shown != null && shell.Hotkeys.Shown.Id.StartsWith("Training:"), "the keys of a mod link to its key in Hotkeys");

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
                host.Answer = new ForgeAnswer { Yes = false };
                shell.Launch();
                Check(started == null && host.Asked.Title == "Stop Nioh 3?", "while it runs the button stops it");
                host.Answer = new ForgeAnswer { Yes = true };
                gameRuns = false;
                shell.Tick(DateTime.UtcNow.AddMinutes(2));
                shell.Launch();
                Check(started == null && host.Said.StartsWith("Can't launch: "), "a launch that cannot work says why: " + host.Said);
                shell.LaunchWith.Method = LaunchMethod.Steam;
                gameRuns = true;

                shell.Updates.Apply(new DualUpdateStatus { ModUpdate = new UpdateInfo { UpdateAvailable = true, LatestVersion = "9.9.9", InstalledVersion = "2.0.0" } }, true, "both");
                Check(shell.Updates.Banner != null && shell.Updates.Banner.Title.Contains("9.9.9") && shell.Updates.Banner.SecondTitle == null && shell.Menu.Any(i => i.Text == "Update v9.9.9") && shell.Updates.ModLine.ButtonText == "Update mods (v9.9.9)" && shell.Updates.AppLine.ButtonText == "Check", "an update is said in the banner, the menu and the Tools page");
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
                shell.Tick(DateTime.UtcNow.AddMinutes(3));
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
