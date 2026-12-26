using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;

namespace Shrine {
    // How the game is started: Steam, the game itself, or a program of the player.
    static partial class Verify {
        // "Launch with": setting parse/persist, validation, and the exact ProcessStartInfo each method builds.
        // Nothing is started: GameLauncher.StartHook captures the ProcessStartInfo instead.
        static void LaunchWithTests(string temp) {
            string dir = Path.Combine(temp, "launch-with");
            Directory.CreateDirectory(dir);
            string settingsFile = Path.Combine(dir, "cfg", "game-folder.txt");
            string root = Path.Combine(dir, "game dir");
            Directory.CreateDirectory(root);
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 0x90, 0x00 });
            string tools = Path.Combine(dir, "My Launchers");
            Directory.CreateDirectory(tools);
            string exe = Path.Combine(tools, "Playnite.DesktopApp.exe");
            string bat = Path.Combine(tools, "start nioh.bat");
            string lnk = Path.Combine(tools, "Nioh 3.lnk");
            string url = Path.Combine(tools, "Nioh 3.url");
            string txt = Path.Combine(tools, "notes.txt");
            string forge = Path.Combine(tools, "Nioh3ModForge.exe");
            foreach (string f in new[] { exe, bat, lnk, url, txt, forge }) File.WriteAllBytes(f, new byte[] { 1, 2, 3 });

            // Parse / persist
            Check(() => LaunchSettings.Parse(null).Method == LaunchMethod.Steam && LaunchSettings.Parse("not json").Method == LaunchMethod.Steam
                && LaunchSettings.Parse("{\"method\":\"warp\"}").Method == LaunchMethod.Steam && LaunchSettings.Parse("{\"method\":7}").Method == LaunchMethod.Steam,
                "Launch with: missing, broken or unknown values fall back to Steam");
            Check(() => GameLauncher.ParseMethod(" Direct ") == LaunchMethod.Direct && GameLauncher.ParseMethod("CUSTOM") == LaunchMethod.Custom
                && GameLauncher.ParseMethod("steam") == LaunchMethod.Steam && GameLauncher.MethodId(LaunchMethod.Custom) == "custom",
                "Launch with: method ids parse case-insensitively and round-trip");
            Check(() => LaunchSettings.Load(settingsFile).Method == LaunchMethod.Steam, "Launch with defaults to Steam when nothing is saved");
            Check(() => Path.GetDirectoryName(LaunchSettings.PathFor(settingsFile)) == Path.GetDirectoryName(ForgePrefs.PathFor(settingsFile))
                && Path.GetFileName(LaunchSettings.PathFor(settingsFile)) == "launch-with.json",
                "Launch with is saved in Mod Forge's own settings folder (launch-with.json)");
            var saved = new LaunchSettings { Method = LaunchMethod.Custom, DirectArgs = "-dx12", CustomPath = exe, CustomArgs = "--start \"Nioh 3\"", CustomWorkDir = tools };
            saved.Save(settingsFile);
            var loaded = LaunchSettings.Load(settingsFile);
            // Linux has one command, as words: nothing for a direct start, and the quotes of a shell
            Check(() => loaded.Method == LaunchMethod.Custom && loaded.DirectArgs == (ForgePath.Windows ? "-dx12" : "") && loaded.CustomPath == exe
                && loaded.CustomArgs == (ForgePath.Windows ? "--start \"Nioh 3\"" : "--start 'Nioh 3'") && loaded.CustomWorkDir == tools,
                "Launch with save/load round-trips every field");
            foreach (bool linux in new[] { false, true }) {
                var back = LaunchSettings.Parse(saved.ToJson(linux), linux);
                Check(() => back.Method == LaunchMethod.Custom && back.DirectArgs == (linux ? "" : "-dx12") && back.CustomPath == exe
                    && back.CustomArgs == (linux ? "--start 'Nioh 3'" : "--start \"Nioh 3\"") && back.CustomWorkDir == tools,
                    "Launch with: the file of " + (linux ? "Linux" : "Windows") + " keeps every field it has");
            }
            Check(() => LaunchSettings.Parse("{\"method\":\"custom\",\"customPath\":\"" + new string('a', 5000) + "\"}", false).CustomPath.Length == GameLauncher.MaxFieldLength,
                "Launch with clamps oversized saved fields");

            // Steam
            foreach (bool linux in new[] { false, true }) {
                var desktop = ForgePlatform.Desktop;
                LaunchPlan steam;
                try {
                    ForgePlatform.Desktop = linux ? (IForgeDesktop)new LinuxDesktop(program => program == "steam") : new WindowsDesktop();
                    steam = GameLauncher.Plan(new LaunchSettings(), null, linux);
                } finally { ForgePlatform.Desktop = desktop; }
                if (linux) Check(() => steam.Ok && steam.StartInfo.FileName == "steam" && steam.StartInfo.Arguments == "steam://rungameid/3681010" && !steam.StartInfo.UseShellExecute,
                    "Launch with Steam on Linux gives steam://rungameid/3681010 to the steam command");
                else Check(() => steam.Ok && steam.StartInfo.FileName == "steam://rungameid/3681010" && steam.StartInfo.UseShellExecute,
                    "Launch with Steam builds steam://rungameid/3681010 (same as before)");
            }

            // The rules of Windows, then those of Linux: each is asked for by name, so both are looked at on both systems.
            LaunchRulesOfWindows(dir, root, tools, exe, bat, lnk, url, txt, forge);
            LaunchRulesOfLinux(dir, root, tools);

            // UI + Play + launch wrapper, with StartHook capturing instead of starting
            var started = new List<ProcessStartInfo>();
            var prevRun = LiveBridge.GameRunningOverride;
            var prevDesktop = ForgePlatform.Desktop;
            bool running = false;
            LiveBridge.GameRunningOverride = () => running;
            GameLauncher.StartHook = psi => started.Add(psi);
            try {
                string uiSettings = Path.Combine(dir, "ui", "game-folder.txt");
                AtWindow("launch-with", temp, root);
                started.Clear();
                new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-dx12" }.Save(uiSettings);
                if (!ForgePath.Windows) ForgePlatform.Desktop = new LinuxDesktop(program => program == "steam");

                // `--launch-game` without `-- %command%` follows the setting; with it, the Steam command still wins.
                LaunchGuard.LaunchPassthroughOrConfigured(new string[0], uiSettings, root);
                Check(() => started.Count == 1 && started[0].FileName == (ForgePath.Windows ? Path.Combine(root, "Nioh3.exe") : "steam"),
                    ForgePath.Windows ? "launch wrapper without a Steam command starts the game the way Launch with says"
                        : "launch wrapper without a Steam command: \"directly\" is Steam on Linux, Nioh3.exe only runs inside Proton");
            } finally {
                GameLauncher.StartHook = null;
                LiveBridge.GameRunningOverride = prevRun;
                ForgePlatform.Desktop = prevDesktop;
            }
        }

        static void LaunchRulesOfLinux(string dir, string root, string tools) {
            Func<string, string> unix = p => p.Replace('\\', '/');  // a full path with / is one on Windows too
            string script = Path.Combine(tools, "start nioh.sh"), forge = Path.Combine(tools, "nioh3-mod-forge");
            foreach (string f in new[] { script, forge }) { File.WriteAllText(f, "#!/bin/sh\n"); ForgePath.MakeRunnable(f); }
            string plain = Path.Combine(tools, "notes.txt");
            Func<string, string, string, LaunchPlan> plan = (program, args, work) =>
                GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = program, CustomArgs = args, CustomWorkDir = work }, root, true);
            Func<string, string, string, bool> refused = (program, args, says) => { var p = plan(program, args, ""); return !p.Ok && p.StartInfo == null && p.Error.Contains(says); };

            var direct = GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, root, true);
            Check(() => !direct.Ok && direct.StartInfo == null && direct.Error.Contains("only runs inside Proton"), "Linux: no direct start of Nioh3.exe, and the reason is said");
            Check(() => refused("", "", "Pick the program") && refused(unix(Path.Combine(tools, "gone.sh")), "", "not found: ") && refused(unix(tools), "", "is a folder")
                && refused("tools/start.sh", "", "full path"), "Linux: a custom program must be there, a file, and a full path");
            Check(() => refused(unix(forge), "", "Mod Forge itself"), "Linux: Mod Forge itself is refused (no launch loop)");
            var runs = LinuxLaunch.CanRun;
            try {
                if (ForgePath.Windows) LinuxLaunch.CanRun = f => f.EndsWith(".sh", StringComparison.Ordinal);  // Windows has no such right on a file
                Check(() => refused(unix(plain), "", "not executable"), "Linux: a file that may not be run is refused, whatever it is called");
                var custom = plan("\"" + unix(script) + "\"", "-fast 'two words' a&b", "");
                Check(() => custom.Ok && custom.StartInfo.FileName == unix(script) && custom.StartInfo.Arguments == "-fast \"two words\" a&b" && !custom.StartInfo.UseShellExecute
                    && ForgePath.Same(custom.StartInfo.WorkingDirectory, tools) && custom.StartInfo.EnvironmentVariables["WINEDLLOVERRIDES"].Contains("dinput8"),
                    "Linux: a custom program runs without a shell, in its own folder, with dinput8 of the game folder");
                var there = plan(unix(script), "", unix(root));
                Check(() => there.Ok && ForgePath.Same(there.StartInfo.WorkingDirectory, root) && !plan(unix(script), "", unix(Path.Combine(dir, "nowhere"))).Ok,
                    "Linux: the chosen working folder is used, one that is missing is told");
                Check(() => refused(unix(script), "'open", "unmatched quote") && refused(unix(script), "\"a\nb\"", "line breaks"), "Linux: an unmatched quote and a line break in the arguments are refused");
            } finally { LinuxLaunch.CanRun = runs; }
        }

        static void LaunchRulesOfWindows(string dir, string root, string tools, string exe, string bat, string lnk, string url, string txt, string forge) {
            // Direct
            Check(() => !GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, null, false).Ok, "Direct launch needs a game folder");
            var noExe = GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, tools, false);
            Check(() => !noExe.Ok && noExe.StartInfo == null && noExe.Error.Contains("Nioh3.exe was not found"), "Direct launch reports a missing Nioh3.exe clearly");
            var direct = GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "  -dx12 \"some value\" " }, root, false);
            Check(() => direct.Ok && direct.StartInfo.FileName == Path.Combine(root, "Nioh3.exe") && direct.StartInfo.Arguments == "-dx12 \"some value\""
                && !direct.StartInfo.UseShellExecute && direct.StartInfo.WorkingDirectory == root,
                "Direct launch: Nioh3.exe in the game folder, arguments verbatim, no shell, game folder as working dir");
            Check(() => !GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-a\r\ncalc" }, root, false).Ok
                && !GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-a \"open" }, root, false).Ok,
                "Direct launch refuses line breaks and unmatched quotes in arguments");

            // Custom
            Func<LaunchSettings, LaunchPlan> plan = cfg => GameLauncher.Plan(cfg, root, false);
            var empty = plan(new LaunchSettings { Method = LaunchMethod.Custom });
            Check(() => !empty.Ok && empty.Error.Contains("Pick the program"), "Custom launch with no program asks the player to pick one");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = "Playnite.exe" }).Ok, "Custom launch refuses a relative path");
            var missing = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = Path.Combine(tools, "gone.exe") });
            Check(() => !missing.Ok && missing.Error.Contains("not found") && missing.Error.Contains("gone.exe"), "Custom launch names a missing program");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = tools }).Ok, "Custom launch refuses a folder");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = txt }).Ok, "Custom launch refuses non-program files (.txt)");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = forge }).Ok, "Custom launch refuses Mod Forge itself (no launch loop)");
            var cexe = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = "\"" + exe + "\"", CustomArgs = "--start x & calc.exe" });
            Check(() => cexe.Ok && cexe.StartInfo.FileName == exe && cexe.StartInfo.Arguments == "--start x & calc.exe"
                && !cexe.StartInfo.UseShellExecute && cexe.StartInfo.WorkingDirectory == tools,
                "Custom .exe: quotes stripped from the path, arguments passed literally to CreateProcess (no shell), program folder as working dir");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = exe, CustomWorkDir = Path.Combine(dir, "nowhere") }).Ok,
                "Custom launch reports a missing working folder");
            var withDir = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = exe, CustomWorkDir = root });
            Check(() => withDir.Ok && withDir.StartInfo.WorkingDirectory == root, "Custom launch uses the chosen working folder");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "a & calc" }).Ok
                && !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "%PATH%" }).Ok
                && !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "a | b" }).Ok,
                "Custom .bat refuses cmd.exe metacharacters in arguments");
            var cbat = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "-fast \"two words\"" });
            Check(() => cbat.Ok && cbat.StartInfo.FileName == bat && !cbat.StartInfo.UseShellExecute && cbat.StartInfo.Arguments == "-fast \"two words\"",
                "Custom .bat with plain arguments starts without ShellExecute");
            var clnk = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = lnk, CustomArgs = "-x" });
            Check(() => clnk.Ok && clnk.StartInfo.FileName == lnk && clnk.StartInfo.UseShellExecute && clnk.StartInfo.Arguments == "-x",
                "Custom .lnk is opened through the shell so Windows resolves the shortcut");
            Check(() => !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = url, CustomArgs = "-x" }).Ok
                && plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = url }).Ok,
                "Custom .url works without arguments and refuses arguments");
        }
    }
}
