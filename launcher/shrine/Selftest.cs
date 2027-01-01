using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace Shrine {
    // The checks that draw windows. Every logic check is in launcher/forge-core-tests, and runs here first (CoreGroups).
    static partial class Verify {
        static string shotDir;  // where the proof pictures go (the --shot file's folder)

        public static int Run(Application app, string shot, string log) {
            Environment.SetEnvironmentVariable("N3_NO_REAL_SEND", "1");   // the copies of Mod Forge started below may not reach the internet either (ForgeNet)
            fails = 0;
            lines.Clear();
            app.ShutdownMode = ShutdownMode.OnExplicitShutdown;  // closing one test window must not close the next one
            shotDir = string.IsNullOrEmpty(shot) ? null : Path.GetDirectoryName(Path.GetFullPath(shot));
            ActivityLog.RateLimitOn = false;   // ForgeReportChecks turns it on for its own rate-limit check
            string temp = Path.Combine(Path.GetTempPath(), "shrine-" + Guid.NewGuid().ToString("N"));
            try {
                if (string.IsNullOrEmpty(shot)) Fail("shot path");
                Note("temp " + temp);
                Note("live Steam folder is not opened");
                Directory.CreateDirectory(temp);
                OwnPlaces(temp);
                string coreTemp = Path.Combine(temp, "core");
                Directory.CreateDirectory(coreTemp);
                AtWindow = DrawAt;
                foreach (var group in CoreGroups) {
                    var one = group;
                    LiveBridge.GameRunningOverride = () => false;  // the real game may be running on this PC
                    Group(one.Method.Name, () => one(coreTemp));
                }
                LiveBridge.GameRunningOverride = null;
                Group("Ui", () => Ui(temp, shot));
                Group("Layout2Ui", () => Layout2Ui(temp));
                Group("SettingsUiTests", () => SettingsUiTests(temp, shot));
                Group("KeybindsUiTests", () => KeybindsUiTests(temp, shot));
                Group("WarningClickTests", () => WarningClickTests(temp));
                Group("ForgePrefsUiTests", () => ForgePrefsUiTests(temp));
                Group("FixWindow", () => FixWindow(temp, shot));
                Note(fails == 0 ? "SELFTEST " + PassCount() + "/" + PassCount() : "SELFTEST FAIL " + fails);
            } catch (Exception error) {
                Fail("exception " + error.GetType().Name + " " + error.Message);
                Note("SELFTEST FAIL " + fails);
            } finally {
                try { if (Directory.Exists(temp)) Directory.Delete(temp, true); } catch (Exception error) { Note("cleanup " + error.Message); }
                WriteLog(log);
            }
            return fails == 0 ? 0 : 1;
        }

        // Every group runs, also after one that failed: the log has all failures of a run.
        static void Group(string name, Action checks) {
            try { checks(); } catch (Exception error) { Fail(name + " stopped: " + error.GetType().Name + " " + error.Message); }
        }

        // The window's part of the core's checks (AtWindow in launcher/forge-core-tests/Checks.cs): on the made-up game as it is there.
        static void DrawAt(string place, string temp, string game) {
            switch (place) {
                case "b5-focus": FocusWindow(temp, game); break;
                case "tidy": TidyWindow(temp, game, false); break;
                case "tidy-moved": TidyWindow(temp, game, true); break;
                case "folders": FoldersWindow(temp, game); break;
                case "tools": ToolsWindow(temp, game); break;
                case "launch-with": LaunchWithWindow(temp, game); StopWindow(temp, game); break;
                case "packs": PacksWindow(temp, game); break;
                case "combos": CombosWindow(temp, game); break;
                case "compat": CompatWindow(temp, game); break;
                case "body": BodyWindow(temp, game); break;
                default: throw new ArgumentException("no window for " + place);
            }
        }

        static void FocusWindow(string temp, string game) {
            // M14: Forge re-reads when it gets focus back and an ini changed while it was away
            var desktop = new Desktop(Path.Combine(temp, "b5-ui.txt"), null, false);
            desktop.Select(game, false);
            desktop.MarkAway();
            Check(!desktop.RefreshIfChangedWhileAway(), "B5 M14: focus back with nothing changed does not re-read");
            desktop.MarkAway();
            File.WriteAllText(Path.Combine(game, Library.EngineIni), "[Mods]\r\nTraining=0\r\n", new UTF8Encoding(false));
            File.SetLastWriteTimeUtc(Path.Combine(game, Library.EngineIni), DateTime.UtcNow.AddSeconds(5));
            Check(desktop.RefreshIfChangedWhileAway(), "B5 M14: focus back after the game changed [Mods] re-reads the list");
            desktop.Window.Close();
        }

        static void TidyWindow(string temp, string game, bool moved) {
            string home = Path.Combine(game, EngineLayout.FolderName), tag = moved ? "tidy, Mods folder elsewhere: " : "tidy: ";
            string saved = Path.Combine(temp, "tidy-state", moved ? "m.txt" : "t.txt");
            var d = new Desktop(saved, null, false);
            d.Select(home, true);
            Check(d.ConnectedRoot == game && File.ReadAllText(saved) == game, tag + "choosing the Nioh3Engine folder opens the game above it");
            d.Window.Close();
        }

        static void FoldersWindow(string temp, string game) {
            var desktop = new Desktop(Path.Combine(temp, "folders-ui.txt"), null, false);
            desktop.Select(game, false);
            Click(desktop.Find<Button>("TabFolders"));
            Check(desktop.ActiveTab == "folders" && desktop.Find<Grid>("FoldersView").Visibility == Visibility.Visible
                && desktop.Find<Grid>("ToolsView").Visibility == Visibility.Collapsed, "Folders has its own tab, apart from Tools");
            DependencyObject up = desktop.Find<Button>("Browse");
            while (up != null && up != desktop.Find<Grid>("FoldersView")) up = LogicalTreeHelper.GetParent(up);
            Check(up != null,
                "Browse files is on the Folders tab, not in the drop box");
            var rows = desktop.Find<StackPanel>("FolderRows");
            var buttons = FindButtons(rows);
            Check(RowShows(rows, "Nioh3Training.ini") && RowShows(rows, "Performance\\EngineFix") && RowShows(rows, "Nioh 3 save folder")
                && buttons.Any(b => "(not found)".Equals(b.Content) && !b.IsEnabled)
                && buttons.Any(b => "Open folder".Equals(b.Content) && b.IsEnabled)
                && buttons.Any(b => "Show file".Equals(b.Content) && b.IsEnabled)
                && buttons.Any(b => "Copy path".Equals(b.Content)),
                "Folders tab lists Folders & files with Open/Show/Copy path, missing ones greyed out as (not found)");
            desktop.Window.Close();
        }

        static void ToolsWindow(string temp, string game) {
            var desktop = new Desktop(Path.Combine(temp, "tools-ui.txt"), null, false);
            desktop.Select(game, false);
            desktop.ApplyUpdateInfo(UpdateChecker.Check(game));
            Check(desktop.Find<Border>("UpdateBanner").Visibility == Visibility.Visible,
                "UpdateBanner displays when newer version is available");
            Click(desktop.Find<Button>("TabTools"));
            Check(desktop.ActiveTab == "tools" && desktop.Find<Grid>("ToolsView").Visibility == Visibility.Visible
                && RowShows(desktop.Find<StackPanel>("ProfilesRows"), "Handheld 60")
                && RowShows(desktop.Find<StackPanel>("HealthRows"), "Game patch: DLC2 (v3.00.01)"),
                "Tools tab renders Profiles and Health Check cleanly");
            Click(desktop.Find<Button>("TabSaves"));
            Check(desktop.ActiveTab == "saves" && desktop.Find<Grid>("SavesView").Visibility == Visibility.Visible
                && RowShows(desktop.Find<StackPanel>("LiveSaveRows"), "123456")
                && RowShows(desktop.Find<StackPanel>("SnapshotRows"), "Pre-DLC2")
                && RowShows(desktop.Find<StackPanel>("InGameSaveLibRows"), "BossLab"),
                "Saves tab renders live save slots, named snapshots, and in-game Save Manager library cleanly");
            desktop.Window.Close();

            string toolsShot = Path.Combine(shotDir, "shrine-tools.png");
            using (var child = Process.Start(new ProcessStartInfo {
                FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                Arguments = "--root \"" + game + "\" --tab tools --shot \"" + toolsShot + "\""
            })) {
                child.WaitForExit();
                Check(child.ExitCode == 0 && new FileInfo(toolsShot).Length > 8000,
                    "tools tab capture is a real png");
            }
        }

        static void LaunchWithWindow(string temp, string game) {
            string dir = Path.Combine(temp, "launch-with"), tools = Path.Combine(dir, "My Launchers"), exe = Path.Combine(tools, "Playnite.DesktopApp.exe");
            string uiSettings = Path.Combine(dir, "ui", "game-folder.txt");
            var started = new List<ProcessStartInfo>();
            bool gameRuns = false;
            var hookWas = GameLauncher.StartHook;
            var runsWas = LiveBridge.GameRunningOverride;
            GameLauncher.StartHook = psi => started.Add(psi);
            LiveBridge.GameRunningOverride = () => gameRuns;
            var desktop = new Desktop(uiSettings, game, false);
            var box = desktop.Find<ComboBox>("LaunchMethodBox");
            Check(box != null && box.Items.Count == 3 && box.SelectedIndex == 0 && desktop.LaunchWith.Method == LaunchMethod.Steam
                && desktop.Find<FrameworkElement>("LaunchCustomPanel").Visibility == Visibility.Collapsed,
                "Tools > Launch with shows Steam selected by default");
            string note = desktop.Find<TextBlock>("LaunchWithNote").Text;
            Check(note.Contains("game folder") && note.Contains("doesn't need to be open"), "Tools > Launch with shows the 'Mod Forge doesn't need to be open' note");
            Check(started.Count == 0, "opening Mod Forge starts nothing");

            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 1 && started[0].FileName == GameLauncher.SteamUrl, "Play with Steam still asks Steam to launch");
            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 1 && "Starting...".Equals(desktop.Find<Button>("Play").Content) && !desktop.Find<Button>("Play").IsEnabled, "until the game is there nothing starts it again");
            Action given = () => desktop.UpdateLiveBadge(DateTime.UtcNow.AddMinutes(2));  // no game came: the button is Launch again
            given();

            desktop.Find<TextBox>("LaunchCustomPathBox").Text = Path.Combine(tools, "gone.exe");
            box.SelectedIndex = 2;
            Check(LaunchSettings.Load(uiSettings).Method == LaunchMethod.Custom
                && desktop.Find<FrameworkElement>("LaunchCustomPanel").Visibility == Visibility.Visible
                && desktop.Find<TextBlock>("LaunchWithStatus").Text.Contains("not found"),
                "choosing Custom program saves it, shows its fields and flags the missing path");
            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 1 && desktop.Find<TextBlock>("Status").Text.Contains("not found"),
                "Play with a missing custom program starts nothing and says why");

            desktop.SetLaunchWith(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = exe, CustomArgs = "--start Nioh3" });
            Check(desktop.Find<TextBox>("LaunchCustomPathBox").Text == exe && desktop.Find<TextBox>("LaunchCustomArgsBox").Text == "--start Nioh3",
                "saved custom settings show in the Launch with fields");
            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 2 && started[1].FileName == exe && started[1].Arguments == "--start Nioh3" && !started[1].UseShellExecute,
                "Play with Custom program starts exactly the chosen program and arguments");
            given();

            gameRuns = true;
            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 2 && desktop.Find<TextBlock>("Status").Text.Contains("already running"),
                "Play does not start a second copy when Nioh 3 is already running (custom/direct)");
            gameRuns = false;

            desktop.SetLaunchWith(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-dx12" });
            Check(desktop.Find<FrameworkElement>("LaunchDirectPanel").Visibility == Visibility.Visible
                && ((ComboBoxItem)box.SelectedItem).Tag is LaunchMethod && (LaunchMethod)((ComboBoxItem)box.SelectedItem).Tag == LaunchMethod.Direct,
                "Direct shows its arguments field");
            Click(desktop.Find<Button>("Play"));
            Check(started.Count == 3 && started[2].FileName == Path.Combine(game, "Nioh3.exe") && started[2].Arguments == "-dx12",
                "Play with Nioh3.exe directly starts the game exe with its arguments");
            desktop.Window.Close();
            GameLauncher.StartHook = hookWas;
            LiveBridge.GameRunningOverride = runsWas;
        }

        // The button while the game runs. The programs are made up; nothing real is asked to close or ended.
        static void StopWindow(string temp, string game) {
            var hookWas = GameLauncher.StartHook;
            var runsWas = LiveBridge.GameRunningOverride;
            var pidsWas = LiveBridge.GamePidsOverride;
            var killWas = LiveBridge.KillOverride;
            var closeWas = LiveBridge.CloseOverride;
            var confirmWas = Desktop.ConfirmEndGameOverride;
            int waitWas = LiveBridge.CloseWaitMs, starts = 0;
            var pids = new int[0];
            var done = new List<string>();
            Action work = null;
            try {
                GameLauncher.StartHook = psi => starts++;
                LiveBridge.GameRunningOverride = null;
                LiveBridge.GamePidsOverride = () => pids;
                LiveBridge.CloseWaitMs = 100;
                LiveBridge.CloseOverride = pid => { done.Add("close " + pid); pids = new int[0]; };
                LiveBridge.KillOverride = pid => { done.Add("kill " + pid); pids = new int[0]; };
                var desktop = new Desktop(Path.Combine(temp, "stop-ui", "game-folder.txt"), game, false);
                desktop.gameWork = w => work = w;
                var play = desktop.Find<Button>("Play");
                Func<string> said = () => desktop.Find<TextBlock>("Status").Text;
                Func<string, bool, bool> shows = (text, stop) => text.Equals(play.Content) && ReferenceEquals(play.Style, desktop.Window.Resources[stop ? "StopButton" : "LaunchButton"]);
                Check(shows("Launch Nioh 3", false) && play.IsEnabled, "stop button: Launch while the game is closed");

                pids = new[] { 4242 };  // started from Steam
                desktop.UpdateLiveBadge();
                Check(shows("Stop Nioh 3", true) && play.IsEnabled, "stop button: a running game turns it into Stop");
                string before = said();
                string asked = null;
                Desktop.ConfirmEndGameOverride = text => { asked = text; return false; };
                Click(play);
                Check(asked == "Progress since your last save is lost." && work == null && done.Count == 0 && starts == 0 && shows("Stop Nioh 3", true) && said() == before, "stop button: No does nothing");
                if (shotDir != null) desktop.Capture(Path.Combine(shotDir, "shrine-stop.png"));

                Desktop.ConfirmEndGameOverride = text => true;
                Click(play);
                Check(shows("Stopping...", true) && !play.IsEnabled && done.Count == 0 && said() == "Stopping Nioh 3...", "stop button: Stopping, and the window does not wait");
                Click(play);
                Check(starts == 0, "stop button: no start meanwhile");
                work();
                Check(string.Join(",", done.ToArray()) == "close 4242" && shows("Launch Nioh 3", false) && play.IsEnabled && said() == "Nioh 3 closed.", "stop button: closed by asking, and Launch again: " + said());
                Check(File.ReadAllText(ActivityLog.LogPath(game)).Contains("[STOP_GAME] Nioh 3 closed."), "stop button: it is in the activity log");

                LiveBridge.CloseOverride = pid => { };
                LiveBridge.KillOverride = pid => { throw new InvalidOperationException("made up: access denied"); };
                LiveBridge.CloseWaitMs = 0;
                pids = new[] { 4242 };
                desktop.UpdateLiveBadge();
                Click(play);
                work();
                Check(shows("Stop Nioh 3", true) && play.IsEnabled && said() == LiveBridge.DidNotEnd(new[] { 4242 }), "stop button: a game that cannot be ended is said: " + said());

                work = null;
                Desktop.ConfirmEndGameOverride = text => { pids = new int[0]; desktop.UpdateLiveBadge(); return true; };
                Click(play);
                Check(work == null && shows("Launch Nioh 3", false) && said() == GameButton.Gone, "stop button: a game that ends while it asks is not ended again: " + said());
                desktop.Window.Close();
            } finally {
                GameLauncher.StartHook = hookWas;
                LiveBridge.GameRunningOverride = runsWas;
                LiveBridge.GamePidsOverride = pidsWas;
                LiveBridge.KillOverride = killWas;
                LiveBridge.CloseOverride = closeWas;
                LiveBridge.CloseWaitMs = waitWas;
                Desktop.ConfirmEndGameOverride = confirmWas;
            }
        }

        static void PacksWindow(string temp, string game) {
            var packDesk = new Desktop(Path.Combine(temp, "packtips-ui.txt"), game, false);
            Func<string, string> packTip = id => {
                var card = (Grid)packDesk.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == id).Child;
                var box = card.Children.OfType<DockPanel>().Single().Children.OfType<TextBlock>().First().ToolTip as string;
                return box ?? "";
            };
            Check(packTip("pack:engine-fix").Contains("run better") && packTip("pack:side-mods").Contains("Optional extras"), "hovering our two packs says what they do");
            Check(!RowShows(packDesk.Find<StackPanel>("Rows"), "MOD PACK") && RowShows(packDesk.Find<StackPanel>("Rows"), "Engine Fix Side Mods"), "mod packs carry no MOD PACK tag");
            var chip = packDesk.Find<Button>("MenuChip");
            Check(chip.Visibility == Visibility.Visible && packDesk.Find<TextBlock>("MenuChipKey").Text.Contains(" or Start \u00d73") && (chip.ToolTip as string ?? "").Contains("in the game"),
                "the in-game menu key is in the More menu");
            var ring = packDesk.Find<Button>("MoreBtn");
            ring.ApplyTemplate();
            var ringBefore = ((Border)ring.Template.FindName("chrome", ring)).BorderBrush.ToString();
            ring.Focus();
            Check(((Border)ring.Template.FindName("chrome", ring)).BorderBrush.ToString() == ringBefore && ring.FocusVisualStyle != null
                && !ring.Template.Triggers.OfType<Trigger>().Any(tr => tr.Property.Name == "IsKeyboardFocused"),
                "a clicked button keeps no gold ring; only keyboard focus draws one");
            Check(packDesk.Find<Image>("HeaderLogo").Source != null && packDesk.Find<Image>("HeaderLogo").Source == packDesk.Window.Icon, "the header shows the app logo");
            Click(chip);
            Check(packDesk.ActiveTab == "settings", "clicking the in-game menu button opens its settings");
            packDesk.Window.Close();
        }

        static void CombosWindow(string temp, string game) {
            // the row itself (and a proof picture of it): Style Meter's row carries the lit line
            var cbDesk = new Desktop(Path.Combine(temp, "combos-folder.txt"), game, false);
            cbDesk.Find<TextBox>("SearchBox").Text = "e";  // a search opens every pack, so each row is built
            foreach (var m in new Library(game).Read()) cbDesk.ShowModDetails(m.Name, true);
            Check(RowShows(cbDesk.Find<StackPanel>("Rows"), "\u2726 With Boss Rush: a made-up line about ranks")
                && RowShows(cbDesk.Find<StackPanel>("Rows"), "\u2726 With Camera Customization: a made-up line about the camera (turn on Camera Customization)"),
                "Mod details show the combo lines (lit and dim)");
            if (shotDir != null) {
                string comboShot = Path.Combine(shotDir, "shrine-combos.png");
                using (var child = Process.Start(new ProcessStartInfo {
                    FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                    Arguments = "--root \"" + game + "\" --search e --shot \"" + comboShot + "\""
                })) child.WaitForExit();
                Check(File.Exists(comboShot) && new FileInfo(comboShot).Length > 8000, "combos picture is a real png");
            }
        }

        static void CompatWindow(string temp, string game) {
            string copy = Path.Combine(temp, "CompatGameWindow");  // its buttons change the folder, and the core test goes on with it
            foreach (string file in Directory.GetFiles(game, "*", SearchOption.AllDirectories)) {
                string to = copy + file.Substring(game.Length);
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                File.Copy(file, to);
            }
            var compatLib = new Library(copy);
            // Desktop UI 1-click DisableOutdatedMods & RemoveDuplicateLoaders
            var compatSettings = Path.Combine(temp, "compat-settings.txt");
            var compatDesk = new Desktop(compatSettings, copy, false);
            var compatNotices = compatDesk.Find<StackPanel>("Warnings");
            Check(RowShows(compatNotices, "A mod may not be compatible with your game version"), "the outdated-mod notice shows");
            var versionBar = compatDesk.Find<StackPanel>("GameVersions");
            Check(RowShows(versionBar, "v2.02") && GameBuilds.Supported.Count() == 4
                && GameBuilds.Supported.Count(v => RowShows(versionBar, "\u2713 " + v.Value + "  \u00B7  your game")) == 1,
                "the header lists the supported game versions and marks the player's own");
            Click(FindButtons(compatNotices).First(b => (string)b.Content == "Not now"));
            Check(!RowShows(compatNotices, "A mod may not be compatible with your game version"), "Not now hides the outdated-mod notice");
            var compatAgain = new Desktop(compatSettings, copy, false);
            Check(RowShows(compatAgain.Find<StackPanel>("Warnings"), "A mod may not be compatible with your game version"), "the notice is back the next time Mod Forge opens");
            Check(compatDesk.DisableOutdatedMods() == 1
                && !compatLib.Read().First(m => m.Name.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)).Enabled,
                "DisableOutdatedMods disables pre-DLC2 Nioh3SkillMod.asi in one click");
            // Auto-fix ASI / dinput8 (on by default) already parks it on the Desktop's first refresh; the button covers Off.
            int dupRemoved = compatDesk.RemoveDuplicateLoaders();
            Check(dupRemoved <= 1
                && ModCompat.ScanUalLoaders(copy).Count == 1
                && File.Exists(Path.Combine(copy, "dinput8.dll"))
                && !File.Exists(Path.Combine(copy, "winmm.dll"))
                && File.Exists(Path.Combine(copy, "winmm.dll.shrine-off")),
                "Auto-fix / RemoveDuplicateLoaders safely parks redundant winmm.dll as winmm.dll.shrine-off while keeping dinput8.dll");
        }

        static void BodyWindow(string temp, string game) {
            string slug = RdbSkins.ReadAll(game).First(r => r.HasBodyOverrides).Slug;
            RdbSkins.SetBodyOverrides(game, slug, 0, 0);
            string arc31b = OutfitOverlay.FileOf(game, "archive/archive_31.bin");
            byte[] autoLayer = File.ReadAllBytes(arc31b);
            RdbSkins.SetBodyOverrides(game, slug, 0x5u, 0x24000u);
            int aliceRow = 0x219 + 26;  // BodyMaskChecks puts 26 rows before it
            // the UI: Outfit card > Body sub-tab > Knees: Hide, then the region's Reset and Reset all
            var bodyDesk = new Desktop(Path.Combine(temp, "body-ui.txt"), game, false);
            Func<string, Button> btn = tag => TaggedButtons(bodyDesk.Find<StackPanel>("Rows")).FirstOrDefault(b => (string)b.Tag == tag);
            // outfits sit in the closed "Modded Outfits" pack: open it like a player does
            Check(btn("outfit-subtab:body:" + slug) == null && !RowShows(bodyDesk.Find<StackPanel>("Rows"), "MOD PACK") && !RowShows(bodyDesk.Find<StackPanel>("Rows"), "OUTFIT MODS") && !RowShows(bodyDesk.Find<StackPanel>("Rows"), "Auto addresses")
                && RowShows(bodyDesk.Find<StackPanel>("Rows"), "Not shown in the game") && WalkTextBlocks(bodyDesk.Find<StackPanel>("Rows")).Any(t => t.Text == OutfitOverlay.NotShownReason(game))
                && RowShows(bodyDesk.Find<StackPanel>("Rows"), "Modded Outfits"), "two outfits show as one closed Modded Outfits group; without the Outfits mod it is tagged Not shown in the game, with the reason as text");
            string okDll = EngineLayout.At(game, "Mods", "Outfits", "Nioh3Outfits.dll"), okManifest = EngineLayout.At(game, "Mods", "Outfits", "manifest.ini"), okLoader = Path.Combine(game, "dinput8.dll");
            byte[] loaderWas = File.Exists(okLoader) ? File.ReadAllBytes(okLoader) : null;
            File.WriteAllText(okDll, "x");
            File.WriteAllText(okManifest, "[Mod]\nName=Outfits\nVersion=1\nDll=Nioh3Outfits.dll\nOverlay=1\n");
            File.WriteAllBytes(okLoader, FakeLoader(10));
            string okWhy = OutfitOverlay.NotShownReason(game);
            var okRows = new Desktop(Path.Combine(temp, "body-ok.txt"), game, false).Find<StackPanel>("Rows");
            Check(okWhy == null && RowShows(okRows, "Auto addresses") && !RowShows(okRows, "Not shown in the game"), "with the Outfits mod and its loader the group is tagged only Auto addresses " + okWhy);
            File.Delete(okDll);
            File.Delete(okManifest);
            if (loaderWas != null) File.WriteAllBytes(okLoader, loaderWas); else File.Delete(okLoader);
            Check(WalkTextBlocks(bodyDesk.Find<StackPanel>("Rows")).Any(t => t.Text == "Modded Outfits" && (t.ToolTip as string ?? "").Contains("Drop in outfit mods"))
                && ((((Button)bodyDesk.Find<StackPanel>("CategoryNav").Children.OfType<Border>().Single(row => (string)row.Tag == "Skins").Child).ToolTip as string) ?? "").Contains("Drop in outfit mods"),
                "hovering Skins and Modded Outfits shows the same note");
            Click(FindButtons(bodyDesk.Find<StackPanel>("Rows")).First(b => (b.Content as string ?? "").StartsWith("Show ")));
            bodyDesk.ShowModDetails("skins/" + slug, true);
            var bodyTab = btn("outfit-subtab:body:" + slug);
            bool tabFound = bodyTab != null && (string)bodyTab.Content == "Body · 2";
            if (bodyTab != null) Click(bodyTab);
            var knees = btn("body-mode:" + slug + ":knees:Hide");
            bool kneesVisible = knees != null && ShownInTree(knees);
            if (knees != null) Click(knees);
            var o3 = Lfm.Read(SeenArchive(game), BodyPartMasks.TablePath, 32);
            var kneeReset = btn("body-reset:" + slug + ":knees");
            bool stillBody = kneeReset != null && ShownInTree(kneeReset);
            bool advNamed = TaggedText(bodyDesk.Find<StackPanel>("Rows")).Contains("Other (bit 7)") && TaggedText(bodyDesk.Find<StackPanel>("Rows")).Contains("Ankles & shins");
            Check(tabFound && kneesVisible && stillBody && advNamed && RdbSkins.LoadSkin(game, slug).BodyHide == 0x04400005u
                && BodyPartMasks.RowMask(o3, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x04400005u, 0x24000u),
                "UI: the outfit card's Body sub-tab lists named regions (+ Advanced 'Other (bit N)'); Knees: Hide saves and rebakes; the tab stays open"
                + (tabFound && kneesVisible && stillBody && advNamed ? "" : " [tab " + tabFound + (bodyTab != null ? " '" + bodyTab.Content + "'" : "") + " knees " + kneesVisible + " body " + stillBody + " adv " + advNamed + "]"));
            if (kneeReset != null) Click(kneeReset);
            bool kneeBack = RdbSkins.LoadSkin(game, slug).BodyHide == 0x5u;
            var resetAllBtn = btn("body-reset-all:" + slug);
            if (resetAllBtn != null) Click(resetAllBtn);
            var aRec3 = RdbSkins.LoadSkin(game, slug);
            Check(kneeBack && resetAllBtn != null && !aRec3.HasBodyOverrides && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer)
                && btn("outfit-subtab:body:" + slug) != null && (string)btn("outfit-subtab:body:" + slug).Content == "Body",
                "UI: a region's Reset returns it to Auto; Reset all to mod default restores the layer byte-for-byte");
            bodyDesk.Window.Close();
        }

        static void ForgePrefsUiTests(string temp) {
            string prefDir = Path.Combine(temp, "forge-prefs-test");
            Directory.CreateDirectory(prefDir);
            string settingsFile = Path.Combine(prefDir, "game-folder.txt");

            // 1. Setup game folder with UAL dinput8.dll + ReShade dxgi.dll + cancel.ini
            string folder = Path.Combine(temp, "autofix-off-game");
            Directory.CreateDirectory(folder);
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 0x90, 0x00 });
            byte[] ualBytes = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-KEEP-INTACT");
            byte[] reshadeBytes = Encoding.ASCII.GetBytes("ReShade-DXGI-KEEP-INTACT");
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), ualBytes);
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), reshadeBytes);
            File.WriteAllText(Path.Combine(folder, "cancel.ini"), "[cancel]\r\ndodge=1\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "cancel.asi"), Encoding.ASCII.GetBytes("CANCEL-MOD"));

            // Default preferences: AutoFixLoader = true, SoundEnabled = true
            var defPrefs = ForgePrefs.Load(settingsFile);
            // Persist AutoFixLoader=false & SoundEnabled=false BEFORE opening folder so Refresh respects it
            defPrefs.AutoFixLoader = false;
            defPrefs.SoundEnabled = false;
            defPrefs.Save(settingsFile);

            var desktop = new Desktop(settingsFile, folder, false);
            Check(!desktop.AutoFixLoader && !desktop.SoundEnabled,
                "Desktop loads persisted AutoFixLoader=false and SoundEnabled=false");
            Check(File.Exists(Path.Combine(folder, "dxgi.dll"))
                && !File.Exists(Path.Combine(folder, "d3d12.dll"))
                && File.ReadAllBytes(Path.Combine(folder, "dxgi.dll")).SequenceEqual(reshadeBytes),
                "AutoFixLoader=false leaves ReShade dxgi.dll and loader DLLs untouched on Refresh");

            // Dropping a standalone dinput8.dll proxy pack while AutoFixLoader=false refuses auto-conversion
            string proxyDrop = Path.Combine(temp, "manual-proxy-drop");
            Directory.CreateDirectory(proxyDrop);
            File.WriteAllBytes(Path.Combine(proxyDrop, "dinput8.dll"), Encoding.ASCII.GetBytes("STANDALONE-PROXY-DLL"));
            File.WriteAllText(Path.Combine(proxyDrop, "myproxy.ini"), "[proxy]\r\nEnabled=1\r\n", new UTF8Encoding(false));
            desktop.Drop(new DataObject(DataFormats.FileDrop, new[] { proxyDrop }));
            Check(!File.Exists(Path.Combine(folder, "myproxy.asi.shrine-off"))
                && File.ReadAllBytes(Path.Combine(folder, "dinput8.dll")).SequenceEqual(ualBytes),
                "AutoFixLoader=false skips auto-converting dropped dinput8.dll proxy packs");

            // Turning AutoFixLoader back On via UI toggle converts the dropped proxy pack cleanly
            Click(desktop.Find<Button>("AutoFixToggleBtn"));
            Check(desktop.AutoFixLoader && ForgePrefs.Load(settingsFile).AutoFixLoader,
                "AutoFixToggleBtn re-enables AutoFixLoader and persists preference");
            desktop.Drop(new DataObject(DataFormats.FileDrop, new[] { proxyDrop }));
            Check(File.Exists(Path.Combine(folder, "myproxy.asi.shrine-off"))
                && File.ReadAllBytes(Path.Combine(folder, "dinput8.dll")).SequenceEqual(ualBytes),
                "Re-enabling AutoFixLoader resumes proxy auto-conversion safely");

            // "How to report": due until it was closed once, then never again
            Check(!new Desktop(Path.Combine(prefDir, "none.txt"), null, false).ReportTipDue && desktop.ReportTipDue, "How to report waits for a game folder and is due once");
            string tipPicture = Path.Combine(temp, "report-tip.png");
            desktop.DrawReportTip(tipPicture);
            Check(new FileInfo(tipPicture).Length > 0, "How to report is drawn with one button");
            desktop.ReportTipClosed();
            Check(!desktop.ReportTipDue && ForgePrefs.Load(settingsFile).ReportTipShown && ForgePrefs.Load(settingsFile).AutoFixLoader
                && !new Desktop(settingsFile, folder, false).ReportTipDue, "How to report does not come back after a restart; the other choices stay");

            // Clicking the gear button on a mod row jumps straight to that mod's Settings page
            desktop.SetAllGroupsOpen(true);
            foreach (var m in new Library(folder).Read()) desktop.ShowModDetails(m.Name, true);
            var gearBtns = FindButtons(desktop.Find<StackPanel>("Rows"))
                .Where(b => Convert.ToString(b.Content).StartsWith("Settings (", StringComparison.Ordinal)).ToList();
            Check(gearBtns.Count >= 1, "the details of a mod with a config file have a Settings button");
            if (gearBtns.Count > 0) {
                Click(gearBtns[0]);
                Check(desktop.ActiveTab == "settings", "clicking it opens the Settings page directly");
            }

            // Mods filter pills (All / Active / Off)
            desktop.SwitchTab("mods");
            Click(desktop.Find<Button>("ModsFilterOff"));
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "myproxy.asi") && !RowShows(desktop.Find<StackPanel>("Rows"), "cancel.asi"),
                "Mods Off filter shows only disabled mods");
            Click(desktop.Find<Button>("ModsFilterOn"));
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "cancel.asi") && !RowShows(desktop.Find<StackPanel>("Rows"), "myproxy.asi"),
                "Mods Active filter shows only enabled mods");
            Click(desktop.Find<Button>("ModsFilterAll"));

            // Interactive Keybind Conflict Picker -> Capture Spotlight Banner
            var bossGame = new FakeGame(folder, "");
            bossGame.Put("Nioh3Engine.asi", "ENGINE");
            bossGame.Module("Training");
            bossGame.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=116\r\n");
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "general:\n  menu_key: F5\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILL-MOD"));
            desktop.Select(folder, false);
            desktop.SwitchTab("keybinds");
            var pickBtns = FindButtons(desktop.Find<StackPanel>("KeybindConflictList"))
                .Where(b => Convert.ToString(b.Content).StartsWith("Change ", StringComparison.Ordinal)).ToList();
            Check(pickBtns.Count >= 2, "Keybind conflict banner lets you pick between each colliding mod directly");
            if (pickBtns.Count > 0) {
                Click(pickBtns[0]);
                Check(desktop.Find<Border>("KeybindCaptureBanner").Visibility == Visibility.Visible
                    && desktop.Find<StackPanel>("KeybindCaptureBody").Children.OfType<TextBlock>()
                        .Any(tb => tb.Text != null && tb.Text.StartsWith("Press the new key for ") && tb.Text.Contains(" › ")),
                    "picking a conflicting mod shows the bright active KeybindCaptureBanner naming that mod");
                Click(desktop.Find<Button>("KeybindCaptureCancel"));
                Check(desktop.Find<Border>("KeybindCaptureBanner").Visibility == Visibility.Collapsed,
                    "cancelling key capture hides KeybindCaptureBanner cleanly");
            }

            // Update button + Auto-update on startup + Launch with Nioh 3 preference + trusted asset URL validation
            string menuIni = desktop.Settings.IniOf("Nioh3EngineFix", "Update", "LaunchModForge");
            Check(!File.Exists(menuIni), "opening a game makes no settings file of our mods");
            Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
            File.WriteAllText(menuIni, "[Update]\r\n");  // as with our mods: the switch makes no ini without them
            Check(desktop.LaunchWithGame, "LaunchWithGame defaults to true");
            Click(desktop.Find<Button>("ToolsLaunchWithGameBtn"));
            Check(!desktop.LaunchWithGame && !ForgePrefs.Load(settingsFile).LaunchWithGame
                && !LaunchGuard.ReadGameLaunchSetting(desktop.ConnectedRoot, true),
                "ToolsLaunchWithGameBtn toggles LaunchWithGame off, persists, and writes LaunchModForge=0 for the game");
            Click(desktop.Find<Button>("ToolsLaunchWithGameBtn"));
            Check(desktop.LaunchWithGame && ForgePrefs.Load(settingsFile).LaunchWithGame
                && LaunchGuard.ReadGameLaunchSetting(desktop.ConnectedRoot, false),
                "ToolsLaunchWithGameBtn toggles LaunchWithGame back on and writes LaunchModForge=1 for the game");
            Check(desktop.AutoUpdateOnStartup, "AutoUpdateOnStartup defaults to true");
            Click(desktop.Find<Button>("ToolsAutoUpdateBtn"));
            Check(!desktop.AutoUpdateOnStartup && !ForgePrefs.Load(settingsFile).AutoUpdateOnStartup,
                "ToolsAutoUpdateBtn toggles AutoUpdateOnStartup off and persists");
            Click(desktop.Find<Button>("ToolsAutoUpdateBtn"));
            Check(desktop.AutoUpdateOnStartup && ForgePrefs.Load(settingsFile).AutoUpdateOnStartup,
                "ToolsAutoUpdateBtn toggles AutoUpdateOnStartup back on");

            var parsedRel = UpdateChecker.ParseReleaseJson("1.9.24", ReleaseJson);
            desktop.ApplyUpdateInfo(parsedRel, true);
            Check(Convert.ToString(desktop.Find<Button>("HeaderUpdateBtn").Content) == "Update v2.1.0"
                && desktop.Find<Border>("UpdateBanner").Visibility == Visibility.Visible,
                "HeaderUpdateBtn highlights available update version and reveals UpdateBanner");

            // Disable all mods / Enable all mods footer button
            desktop.Select(folder, false);
            var toggleAll = desktop.Find<Button>("ToggleAllModsBtn");
            Check(Convert.ToString(toggleAll.Content) == "Disable all mods", "ToggleAllModsBtn shows Disable all mods when mods are active");
            Click(toggleAll);
            Check(new Library(folder).Read().All(m => !m.Enabled)
                && Convert.ToString(toggleAll.Content) == "Enable all mods",
                "clicking Disable all mods turns every mod off and flips button to Enable all mods");
            Click(toggleAll);
            Check(new Library(folder).Read().All(m => m.Enabled)
                && Convert.ToString(toggleAll.Content) == "Disable all mods",
                "clicking Enable all mods turns every mod back on cleanly");

            // Inline mod rename regression test (ensures BeginRename works cleanly with WrapPanel titleBar)
            var cancelRowTitle = WalkTextBlocks(desktop.Find<StackPanel>("Rows"))
                .FirstOrDefault(tb => tb.Text == "cancel.asi");
            Check(cancelRowTitle != null, "finds cancel.asi title TextBlock for inline rename test");
            if (cancelRowTitle != null) {
                MenuPick(desktop.ModMenu(new Library(folder).Read().First(m => m.Name == "cancel.asi"), Arrangement.Ungrouped), "Rename");
                var renameBoxes = WalkTextBoxes(desktop.Find<StackPanel>("Rows"));
                Check(renameBoxes.Count == 1, "Rename in a mod's menu opens the inline text box");
            }

            // Share data is the game's own value, in the ini of the Reports tool: off until the player says yes, nothing to switch without the tool
            var shareButton = desktop.Find<Button>("ToolsDataSharingBtn");
            Click(shareButton);
            Check(!desktop.ShareDiagnosticData && (string)shareButton.Content == "Off", "without the Reports tool ToolsDataSharingBtn stays off");
            string reportsDir = Path.Combine(folder, "Mods", "Tools", "Reports"), reportsIni = Path.Combine(reportsDir, "Nioh3Reports.ini");
            Directory.CreateDirectory(reportsDir);
            File.WriteAllText(reportsIni, "[Report]\r\nShareData=0\r\n", new UTF8Encoding(false));
            Check(!desktop.ShareDiagnosticData, "Share data is off until the player says yes");
            Click(shareButton);
            Check(desktop.ShareDiagnosticData && (string)shareButton.Content == "On" && File.ReadAllText(reportsIni).Contains("ShareData=1"),
                "ToolsDataSharingBtn turns Share data on, in the file the game reads");
            Click(shareButton);
            Check(!desktop.ShareDiagnosticData && (string)shareButton.Content == "Off" && File.ReadAllText(reportsIni).Contains("ShareData=0"),
                "ToolsDataSharingBtn turns it off again, in the same file");
            Directory.Delete(Path.Combine(folder, "Mods"), true);

            desktop.HandleCaughtCrash(new InvalidOperationException("Simulated test crash in " + Home + "SecretPlayer\\Nioh3"));
            var loadedCrash = CrashGuard.LoadPendingCrash(settingsFile);
            Check(desktop.Find<Border>("CrashBanner").Visibility == Visibility.Visible
                && loadedCrash != null
                && !loadedCrash.Message.Contains("SecretPlayer")
                && File.Exists(loadedCrash.CrashLogPath)
                && File.Exists(Path.Combine(folder, CrashGuard.GameCrashLogFile)),
                "HandleCaughtCrash scrubs username, writes crash logs, persists pending recovery, and shows CrashBanner");
            Click(desktop.Find<Button>("CrashDismissBtn"));
            Check(desktop.Find<Border>("CrashBanner").Visibility == Visibility.Collapsed
                && CrashGuard.LoadPendingCrash(settingsFile) == null,
                "Dismissing CrashBanner hides it and clears pending crash state");

            // Customizable ModIcons library persistence
            desktop.SetModIcon("cancel.asi", "\u2694\uFE0F");
            var reloadedIcons = new ModIcons();
            reloadedIcons.Bind(folder);
            Check(reloadedIcons.Get("cancel.asi") == "\u2694\uFE0F", "chosen mod icon persists across restarts in shrine-icons.json");
            desktop.SetModIcon("cancel.asi", "");
            reloadedIcons.Bind(folder);
            Check(reloadedIcons.Get("cancel.asi") == "", "clearing a mod icon removes it cleanly");

            // Mod-first collapsible Settings sidebar
            desktop.SwitchTab("settings");
            var catPanel = desktop.Find<StackPanel>("CategoryList");
            Check(RowShows(catPanel, "Engine Fix") && RowShows(catPanel, "Boss Rush")
                && RowShows(catPanel, "Cancel Mod") && !RowShows(catPanel, "Fights and boss list"),
                "Settings sidebar shows mod names cleanly and keeps non-active multi-section mods collapsed");
            var bossMatchesCat = desktop.Settings.Categories.First(c => c.Name == "Fights and boss list");
            desktop.SelectCategory(bossMatchesCat.Id);
            Check(RowShows(catPanel, "Fights and boss list") && !RowShows(catPanel, "On-screen overlay"),
                "selecting One boss's page expands its sections and collapses Engine Fix");

            var dualStatus = UpdateChecker.ParseReleasesList("1.9.24", "1.0.0", TwoChannels);
            desktop.ApplyDualUpdateStatus(dualStatus, true, "both");
            Check(Convert.ToString(desktop.Find<Button>("HeaderUpdateBtn").Content) == "2 Updates"
                && desktop.Find<DockPanel>("ForgeUpdateBannerRow").Visibility == Visibility.Visible
                && desktop.Find<Button>("InstallModUpdateBtn").Visibility == Visibility.Visible
                && desktop.Find<Button>("InstallForgeUpdateBtn").Visibility == Visibility.Visible,
                "dual update UI displays both Mod Suite and Mod Forge update actions independently");

            // #292: only a live Nioh3.exe counts as running; a stale reload event alone must not block updates.
            {
                var prevRun = LiveBridge.GameRunningOverride;
                var prevPids = LiveBridge.GamePidsOverride;
                var prevKill = LiveBridge.KillOverride;
                var prevEvt = LiveBridge.EventNameOverride;
                var prevConfirm = Desktop.ConfirmEndGameOverride;
                var alive = new List<int>();
                var killed = new List<int>();
                string staleName = "Local\\Nioh3Selftest_Stale_" + Guid.NewGuid().ToString("N");
                using (var stale = new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, staleName)) {
                    try {
                        LiveBridge.GameRunningOverride = null;
                        LiveBridge.EventNameOverride = staleName;
                        LiveBridge.GamePidsOverride = () => alive.ToArray();
                        LiveBridge.KillOverride = pid => { killed.Add(pid); alive.Remove(pid); };
                        alive.AddRange(new[] { 4242, 4243 });
                        int resumed = 0;
                        desktop.OfferEndGame("updating mod files", () => resumed++);
                        var endBtn = desktop.Find<Button>("EndGameBtn");
                        Check(endBtn.Visibility == Visibility.Visible
                            && desktop.Find<TextBlock>("ModUpdateStatusText").Text.Contains("PIDs 4242, 4243"),
                            "blocked mod update shows the PIDs and an End Nioh 3 button");
                        Desktop.ConfirmEndGameOverride = text => false;
                        desktop.EndGameAndResume();
                        Check(killed.Count == 0 && resumed == 0 && endBtn.Visibility == Visibility.Visible,
                            "End Nioh 3 declined in the confirm kills nothing");
                        alive.Add(5555);  // started after the offer: never ended by this button
                        Desktop.ConfirmEndGameOverride = text => text.Contains("PIDs 4242, 4243");
                        desktop.EndGameAndResume();
                        Check(string.Join(",", killed) == "4242,4243" && resumed == 0 && endBtn.Visibility == Visibility.Visible,
                            "End Nioh 3 kills only the offered PIDs; a still-running game keeps the update blocked");
                        alive.Clear(); killed.Clear(); alive.Add(77);
                        desktop.OfferEndGame("updating mod files", () => resumed++);
                        Desktop.ConfirmEndGameOverride = text => true;
                        desktop.EndGameAndResume();
                        Check(string.Join(",", killed) == "77" && resumed == 1 && endBtn.Visibility == Visibility.Collapsed
                            && !LiveBridge.IsGameRunning(),
                            "End Nioh 3 ends the game, re-checks and resumes the blocked update");
                    } finally {
                        LiveBridge.GameRunningOverride = prevRun;
                        LiveBridge.GamePidsOverride = prevPids;
                        LiveBridge.KillOverride = prevKill;
                        LiveBridge.EventNameOverride = prevEvt;
                        Desktop.ConfirmEndGameOverride = prevConfirm;
                    }
                }
            }
        }

        static void WriteLog(string log) {
            if (string.IsNullOrEmpty(log)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(log));
            File.WriteAllLines(log, lines, new UTF8Encoding(false));
        }

        static void Layout2Ui(string temp) {
            string folder = Path.Combine(temp, "l2-ui");
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "StyleMeter"));
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("STYLE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllText(Path.Combine(folder, "Mods", "StyleMeter", "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\n",
                new UTF8Encoding(false));

            var desktop = new Desktop(Path.Combine(temp, "l2-settings.txt"), null, false);
            desktop.Select(folder, false);
            desktop.SetAllGroupsOpen(true);
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Style Meter") && RowShows(desktop.Find<StackPanel>("Rows"), "Mods/StyleMeter"),
                "layout-2 UI shows manifest DisplayName above Mods/<Name>");
            var search = desktop.Find<TextBox>("SearchBox");
            search.Text = "style meter";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Style Meter") && !RowShows(desktop.Find<StackPanel>("Rows"), "Performance/EngineFix"),
                "layout-2 UI search matches manifest DisplayName live");
            search.Text = "performance";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Performance/EngineFix") && !RowShows(desktop.Find<StackPanel>("Rows"), "Style Meter"),
                "layout-2 UI search matches module group path");
            search.Text = "";
            desktop.SetName("Mods/StyleMeter", "Rank Tracker");
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Rank Tracker"),
                "layout-2 custom nickname overrides manifest DisplayName");
            desktop.SetName("Mods/StyleMeter", "");
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Style Meter"),
                "clearing custom nickname restores manifest DisplayName");
            desktop.Window.Close();
        }

        static bool RowShows(StackPanel rows, string text) {
            if (rows == null) return false;
            foreach (object child in rows.Children)
                if (BlockShows(child, text)) return true;
            return false;
        }

        static bool BlockShows(object node, string text) {
            var border = node as Border;
            if (border != null) return BlockShows(border.Child, text);
            var warning = node as Button;
            if (warning != null) return BlockShows(warning.Content, text);  // a warning tag
            var label = node as TextBlock;
            // A mod's file name is the first line of its hover note.
            if (label != null && (label.Text == text || (label.ToolTip as string ?? "").Split('\r', '\n')[0] == text)) return true;
            var panel = node as Panel;
            if (panel == null) return false;
            foreach (object child in panel.Children)
                if (BlockShows(child, text)) return true;
            return false;
        }

        static void FixWindow(string temp, string shot) {
            string folder = Path.Combine(temp, "fixwindow");
            Directory.CreateDirectory(folder);
            WriteProxySet(folder);
            var enc = new UnicodeEncoding(false, true);
            File.WriteAllText(Path.Combine(folder, "dinput8.ini"), "[GlobalSets]\r\n; \u6280\u80FD\r\nDontLoadFromDllMain=1\r\n", enc);
            byte[] loader = File.ReadAllBytes(Path.Combine(folder, "dinput8.dll"));
            byte[] reshade = File.ReadAllBytes(Path.Combine(folder, "dxgi.dll"));
            string settings = Path.Combine(temp, "fix-settings.txt");
            var desktop = new Desktop(settings, null, false);
            desktop.Select(folder, false);
            string status = desktop.Find<TextBlock>("Status").Text;
            Check(status.Contains("d3d12.dll") && status.Contains("DontLoadFromDllMain=0"), "the window says the reshade and loader fix happened");
            Check(!File.Exists(Path.Combine(folder, "dxgi.dll")) && File.ReadAllBytes(Path.Combine(folder, "d3d12.dll")).SequenceEqual(reshade), "the window moved reshade and kept its bytes");
            Check(File.ReadAllBytes(Path.Combine(folder, "dinput8.dll")).SequenceEqual(loader), "the window left dinput8.dll as the ASI loader");
            byte[] iniBytes = File.ReadAllBytes(Path.Combine(folder, "dinput8.ini"));
            Check(iniBytes.Length >= 2 && iniBytes[0] == 0xFF && iniBytes[1] == 0xFE, "utf-16 loader ini keeps its BOM");
            string ini = Encoding.Unicode.GetString(iniBytes);
            Check(ini.Contains("\u6280\u80FD") && ini.Contains("DontLoadFromDllMain=0") && !ini.Contains("DontLoadFromDllMain=1"), "utf-16 Japanese text stays and the loader value changes");
            Check(File.Exists(Path.Combine(folder, "shrine-coexist-backup", "coexist.json")), "a backup journal is written before the fix");
            Check(File.Exists(Path.Combine(folder, "shrine-coexist-backup", "coexist-before", "dinput8.ini")), "the old loader ini is kept in the backup");
            desktop.Window.Close();

            string picture = Path.Combine(temp, "fix-picture");
            Directory.CreateDirectory(picture);
            WriteProxySet(picture);
            File.WriteAllText(Path.Combine(picture, "dinput8.ini"), "[GlobalSets]\r\n; \u6280\u80FD\r\nDontLoadFromDllMain=1\r\n", enc);
            string fixShot = Path.Combine(Path.GetDirectoryName(shot), "reshade-fix.png");
            using (var child = Process.Start(new ProcessStartInfo {
                FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                Arguments = "--root \"" + picture + "\" --shot \"" + fixShot + "\""
            })) {
                child.WaitForExit();
                Check(child.ExitCode == 0 && new FileInfo(fixShot).Length > 8000, "reshade fix capture is a real png");
            }
            Check(!File.Exists(Path.Combine(picture, "dxgi.dll")) && File.Exists(Path.Combine(picture, "d3d12.dll")), "the pictured launcher moved reshade");
        }

        static void Ui(string temp, string shot) {
            string demo = Path.Combine(temp, "Nioh3");
            Directory.CreateDirectory(demo);
            File.WriteAllBytes(Path.Combine(demo, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            WriteSized(Path.Combine(demo, "Lantern.asi"), 180 * 1024, 1);
            WriteSized(Path.Combine(demo, "Katana.asi"), 96 * 1024, 2);
            WriteSized(Path.Combine(demo, "SkillMod.asi.shrine-off"), 48 * 1024, 3);
            WriteSized(Path.Combine(demo, "Duplicate.asi"), 12 * 1024, 4);
            WriteSized(Path.Combine(demo, "Duplicate.asi.shrine-off"), 12 * 1024, 5);
            File.WriteAllBytes(Path.Combine(demo, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(demo, "d3d12.dll"), Encoding.ASCII.GetBytes("SpecialK"));
            File.WriteAllText(Path.Combine(demo, "do-not-touch.txt"), "safe");
            File.WriteAllText(Path.Combine(demo, "shrine-names.json"), "{\n  \"katana.asi\": \"Night training\"\n}\n", new UTF8Encoding(false));
            string safe = Hash(Path.Combine(demo, "do-not-touch.txt"));

            string settings = Path.Combine(temp, "game-folder.txt");
            string other = Path.Combine(temp, "core", "game");  // from the core's Files
            var desktop = new Desktop(settings, other, false);
            desktop.Select(demo, true);
            Check(File.ReadAllText(settings).Trim() == new Library(demo).Root, "chosen folder is saved and reread");
            Check(!RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && RowShows(desktop.Find<StackPanel>("Rows"), "Other mods")
                && desktop.Find<Grid>("DropArea").Visibility == Visibility.Visible && desktop.Find<TextBlock>("ExpandAllText").Text == "Expand all", "every group with mods starts closed, with the drop box under them");
            desktop.Find<TextBox>("SearchBox").Text = "night";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "a search looks inside closed groups");
            desktop.Find<TextBox>("SearchBox").Text = "";
            Check(!RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "clearing the search closes the groups again");
            Click(desktop.Find<Button>("ExpandAll"));
            Check(desktop.Find<TextBlock>("ExpandAllText").Text == "Collapse all" && desktop.Find<Grid>("DropArea").Visibility != Visibility.Visible, "Expand all opens every group and turns into Collapse all");
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "shrine-names.json shows in the list");
            Click(desktop.Find<Button>("ModsFilterAttention"));
            Check(desktop.Find<StackPanel>("Warnings").Visibility == Visibility.Visible && desktop.Find<TextBlock>("NavAttentionCount").Text != "0"
                && RowShows(desktop.Find<StackPanel>("Rows"), "Duplicate.asi") && !RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "Needs attention lists the notices and only the mods with a warning");
            Click(desktop.Find<Button>("ModsFilterAll"));
            var search = desktop.Find<TextBox>("SearchBox");
            search.Text = "night";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && !RowShows(desktop.Find<StackPanel>("Rows"), "Lantern.asi"), "typing a nickname filters the list live");
            Check(desktop.Find<TextBlock>("Count").Text.StartsWith("1 of "), "the count says how many mods match");
            search.Text = "LANTERN";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Lantern.asi") && !RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "search by file name, any case");
            search.Text = "zzz-none";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "No mods match \"zzz-none\". Press Esc to clear the search."), "a search with no hits says so");
            search.Text = "";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && RowShows(desktop.Find<StackPanel>("Rows"), "Lantern.asi"), "clearing the search shows every mod again");
            Check(desktop.Find<TextBlock>("Source").Text == "Source", "the source link is on the window");
            Check((string)desktop.Find<Button>("Play").Content == "Launch Nioh 3" && desktop.Find<Button>("Play").IsEnabled, "launch stays available with warnings");
            var dup = new Library(demo).Read().First(mod => mod.Name == "Duplicate.asi");
            Check(dup.SourceFile != null && dup.ClashWith != null && !dup.SourceFile.Equals(dup.ClashWith, StringComparison.OrdinalIgnoreCase), "the clash seal has both file names");
            desktop.Window.ShowActivated = false;
            desktop.Window.ShowInTaskbar = false;
            desktop.Window.WindowStartupLocation = WindowStartupLocation.Manual;
            desktop.Window.Left = -16000;
            desktop.Window.Show();
            desktop.Window.UpdateLayout();
            CategoryUi(desktop, temp, settings);
            PackDragUi(temp);
            var restored = new Desktop(settings, null, true);
            desktop.SetAllGroupsOpen(true);
            restored.SetAllGroupsOpen(true);
            Check(RowOrder(restored).SequenceEqual(RowOrder(desktop)), "a fresh launcher restores category and row order from the selected folder");
            desktop.Window.Close();
            restored.Capture(shot);
            string searchShot = Path.Combine(Path.GetDirectoryName(shot), "shrine-search.png");  // #197566 proof picture
            using (var child = Process.Start(new ProcessStartInfo {
                FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                Arguments = "--root \"" + demo + "\" --search night --shot \"" + searchShot + "\""
            })) {
                child.WaitForExit();
                Check(child.ExitCode == 0 && new FileInfo(searchShot).Length > 8000, "search picture is a real png");
            }
            string restartShot = Path.Combine(temp, "restart.png");
            using (var child = Process.Start(new ProcessStartInfo {
                FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                Arguments = "--root \"" + demo + "\" --shot \"" + restartShot + "\" --expand"
            })) {
                child.WaitForExit();
                Check(child.ExitCode == 0 && Hash(shot) == Hash(restartShot), "a separate launcher process renders the identical arranged library");
            }
            var info = new FileInfo(shot);
            Check(info.Exists && info.Length > 8000, "ui capture is a real png (" + info.Length + " bytes)");
            Check(Hash(Path.Combine(demo, "do-not-touch.txt")) == safe, "ui capture does not rewrite the demo folder");
        }

        static IEnumerable<Button> TaggedButtons(DependencyObject root) {
            foreach (object c in LogicalTreeHelper.GetChildren(root)) {
                var d = c as DependencyObject;
                if (d == null) continue;
                var b = d as Button;
                if (b != null && b.Tag is string) yield return b;
                foreach (var x in TaggedButtons(d)) yield return x;
            }
        }

        // Visible as far as the element tree goes (the test window is never shown, so IsVisible is always false)
        static bool ShownInTree(FrameworkElement e) {
            for (DependencyObject d = e; d != null; d = LogicalTreeHelper.GetParent(d)) {
                var u = d as UIElement;
                if (u != null && !(u is Window) && u.Visibility != Visibility.Visible) return false;   // the window itself is never shown
            }
            return true;
        }

        static string TaggedText(DependencyObject root) {
            var sb = new StringBuilder();
            foreach (object c in LogicalTreeHelper.GetChildren(root)) {
                var tb = c as TextBlock;
                if (tb != null) sb.Append(tb.Text).Append('\n');
                var d = c as DependencyObject;
                if (d != null) sb.Append(TaggedText(d));
            }
            return sb.ToString();
        }

        static void Click(Button button) {
            button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent, button));
        }

        static string[] RowOrder(Desktop desktop) {
            return desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Select(row => (string)row.Tag).ToArray();
        }

        // WPF creates DragEventArgs internally. Route through the same preview and bubble
        // handlers as OLE without moving the player's pointer or focusing this test window.
        static DragDropEffects RouteDrag(Desktop desktop, DataObject data, string targetName, bool after) {
            desktop.Window.UpdateLayout();
            var target = desktop.Find<StackPanel>("Rows").Children.OfType<Border>().SingleOrDefault(row => (string)row.Tag == targetName)
                ?? desktop.Find<StackPanel>("CategoryNav").Children.OfType<Border>().Single(row => (string)row.Tag == targetName);
            var position = new Point(8, target.ActualHeight * (after ? 0.75 : 0.25));
            var ctor = typeof(DragEventArgs).GetConstructors(System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)
                .Single(info => info.GetParameters().Length == 5);
            var args = (DragEventArgs)ctor.Invoke(new object[] {
                data, DragDropKeyStates.LeftMouseButton, DragDropEffects.Copy | DragDropEffects.Move, target, position
            });
            foreach (var preview in new[] { DragDrop.PreviewDragOverEvent, DragDrop.PreviewDropEvent }) {
                args.RoutedEvent = preview;
                args.Handled = false;
                target.RaiseEvent(args);
                if (!args.Handled) {
                    args.RoutedEvent = preview == DragDrop.PreviewDropEvent ? DragDrop.DropEvent : DragDrop.DragOverEvent;
                    target.RaiseEvent(args);
                }
            }
            return args.Effects;
        }

        static void PackDragUi(string temp) {
            string game = Path.Combine(temp, "packdrag-game");
            Directory.CreateDirectory(game);
            File.WriteAllBytes(Path.Combine(game, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            foreach (string name in new[] { "a1", "b1", "a2", "b2", "solo", "tail" })
                File.WriteAllBytes(Path.Combine(game, name + ".asi"), Encoding.ASCII.GetBytes("ASI-" + name));
            var lib = new Library(game);
            lib.SaveCustomPackExact(null, "Pack A", new[] { "a1.asi", "a2.asi" });
            lib.SaveCustomPackExact(null, "Pack B", new[] { "b1.asi", "b2.asi" });
            Check(Arrangement.Read(game, lib.Read()).Single(g => g.Name == Arrangement.DefaultPacks).Mods.Count == 4, "other mod packs start in the Mod Packs category");
            Arrangement.Add(lib, "Other");
            foreach (string name in new[] { "a1", "b1", "a2", "b2", "solo", "tail" })
                Arrangement.Move(lib, name + ".asi", Arrangement.Ungrouped, null, false);
            var desk = new Desktop(Path.Combine(temp, "packdrag-ui.txt"), game, false);
            desk.Window.ShowActivated = false;
            desk.Window.ShowInTaskbar = false;
            desk.Window.WindowStartupLocation = WindowStartupLocation.Manual;
            desk.Window.Left = -16000;
            desk.Window.Show();  // drops need real row heights
            desk.ShowCategories(true);
            desk.SetAllGroupsOpen(true);
            string a = Library.PackSlug("Pack A"), b = Library.PackSlug("Pack B");
            Func<string, string> list = category => string.Join(" ", Arrangement.Read(game, lib.Read())
                .Single(g => g.Name == category).Mods.Select(m => m.Replace(".asi", "")).ToArray());
            Func<string, string, string, bool, string> pack = (id, from, to, after) => {
                RouteDrag(desk, desk.DragData(new Desktop.DragUnit { PackId = id, From = from, Shown = id }), to, after);
                return list(Arrangement.Ungrouped);
            };
            Func<string, string, bool, string> mod = (file, to, after) => {
                RouteDrag(desk, desk.DragData(new Desktop.DragUnit { File = file, Shown = file }), to, after);
                return list(Arrangement.Ungrouped);
            };
            string start = list(Arrangement.Ungrouped);
            Check(start == "a1 b1 a2 b2 solo tail" && RowOrder(desk).Contains(a) && RowOrder(desk).Contains(b), "mod packs are drop targets in the list");
            Check(pack(a, Arrangement.Ungrouped, a, true) == start, "dropping a mod pack on itself changes nothing");
            Check(pack(a, Arrangement.Ungrouped, b, true) == "b1 b2 a1 a2 solo tail", "a mod pack dragged below another pack moves as one block");
            Check(pack(a, Arrangement.Ungrouped, "solo.asi", true) == "b1 b2 solo a1 a2 tail", "a mod pack drops below a single mod");
            string above = mod("tail.asi", b, false), below = mod("tail.asi", b, true);
            Check(above == "tail b1 b2 solo a1 a2" && below == "b1 b2 tail solo a1 a2",
                "a single mod drops above or below a whole mod pack (" + above + " | " + below + ")");
            Check(pack(b, Arrangement.Ungrouped, "Other", false) == "tail solo a1 a2" && list("Other") == "b1 b2",
                "a mod pack dropped on a category title moves there with all its mods");
            Func<string, string> tip = tag => {
                return ((Button)desk.Find<StackPanel>("CategoryNav").Children.OfType<Border>().Single(row => (string)row.Tag == tag).Child).ToolTip as string ?? "";
            };
            Check(tip("Graphics & Overlays").Contains("ReShade") && tip("Skins").Contains("converted for you automatically") && tip("Mod Packs").Contains("+ Mod Pack")
                && tip("Other").Contains("Your own category"), "hovering a category name says what it is for");
            var note = new ToolTip { Content = desk.Find<TextBox>("SearchBox").ToolTip ?? "Search", PlacementTarget = desk.Find<TextBox>("SearchBox") };
            note.IsOpen = true;
            note.UpdateLayout();
            var plate = System.Windows.Media.VisualTreeHelper.GetChildrenCount(note) == 1 ? System.Windows.Media.VisualTreeHelper.GetChild(note, 0) as Border : null;
            Check(plate != null && plate.Background.ToString() == Theme.PanelRaised.Replace("#", "#FF"), "hover notes are dark, not the white Windows box");
            note.IsOpen = false;
            desk.Find<TextBox>("SearchBox").Text = "2.asi";
            RouteDrag(desk, desk.DragData(new Desktop.DragUnit { PackId = a, From = Arrangement.Ungrouped, Shown = a }), "Other", false);
            Check(list("Other") == "b1 b2 a1 a2", "a mod pack dragged while searching still moves all its mods");
            desk.Find<TextBox>("SearchBox").Text = "";
            var grip = desk.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == a);
            Check(((Grid)grip.Child).Children.OfType<DockPanel>().Single().Tag is Desktop.DragUnit, "a mod pack row can be dragged");
            MenuPick(desk.GroupMenuFor(a), "Move to category", Arrangement.Ungrouped);
            Check(list(Arrangement.Ungrouped).EndsWith("a1 a2") && list("Other") == "b1 b2", "a mod pack also moves from its menu");
            MenuPick(desk.GroupMenuFor(a), "Turn all off");
            Check(lib.Read().Where(m => m.PackId == a).All(m => !m.Enabled) && lib.Read().Where(m => m.PackId == b).All(m => m.Enabled), "a group menu switches just that group off");
            desk.SetModsCategory("Other");
            Check(desk.Find<TextBlock>("ModsTitle").Text == "Other" && RowOrder(desk).Contains(b) && !RowOrder(desk).Contains(a), "picking a category in the sidebar shows only its mods");
            desk.Window.Close();
        }

        static void CategoryUi(Desktop desktop, string temp, string settings) {
            Click(desktop.Find<Button>("NewCategory"));
            desktop.Find<TextBox>("CategoryName").Text = "Training";
            Click(desktop.Find<Button>("SaveCategory"));
            desktop.SetAllGroupsOpen(true);
            Check(RowOrder(desktop).Contains("Training")
                && Array.IndexOf(RowOrder(desktop), "Training") < Array.IndexOf(RowOrder(desktop), "Uncategorized"),
                "Add Category displays an empty drop target");
            Click(desktop.Find<Button>("NewCategory"));
            desktop.Find<TextBox>("CategoryName").Text = "training";
            Click(desktop.Find<Button>("SaveCategory"));
            Check(RowOrder(desktop).Count(name => name == "Training") == 1 &&
                desktop.Find<TextBlock>("Status").Text.Contains("already exists"), "duplicate category leaves the original intact");
            Click(desktop.Find<Button>("CancelCategory"));
            Check(desktop.Find<StackPanel>("CategoryNav").Children.OfType<Border>().Any(row => (string)row.Tag == "Skins"), "Skins category is prebuilt by default");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Katana.asi", Shown = "Katana.asi" }), "Training", false);
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Training", false);
            int trIdx = Array.IndexOf(RowOrder(desktop), "Training");
            Check(trIdx >= 0 && RowOrder(desktop).Skip(trIdx).Take(4).SequenceEqual(new[] { "Training", "Katana.asi", "SkillMod.asi", "Uncategorized" }),
                "category header accepts row drops and appends in drop order");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Katana.asi", Shown = "Katana.asi" }), "SkillMod.asi", true);
            Check(RowOrder(desktop)[trIdx + 2] == "Katana.asi", "lower row half moves a mod after its neighbour");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Katana.asi", Shown = "Katana.asi" }), "SkillMod.asi", false);
            Check(RowOrder(desktop)[trIdx + 1] == "Katana.asi", "upper row half moves a mod before its neighbour");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Lantern.asi", false);
            Check(RowOrder(desktop)[trIdx + 2] == "Uncategorized" && RowOrder(desktop).Last() == "Lantern.asi",
                "drag onto a mod in another category inserts beside that mod");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Training", false);
            var training = desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == "Katana.asi");
            var toggle = FindButtons(training).Single(b => (string)b.Content == "On" || (string)b.Content == "Off");
            Click(toggle);
            string root = File.ReadAllText(settings).Trim();
            Check(File.Exists(Path.Combine(root, "Katana.asi.shrine-off")) && RowOrder(desktop)[trIdx + 1] == "Katana.asi" &&
                RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "toggling keeps the alias, original filename and category position");
            training = desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == "Katana.asi");
            Click(FindButtons(training).Single(b => (string)b.Content == "On" || (string)b.Content == "Off"));
            string incoming = Path.Combine(temp, "CameraTuning.asi");
            File.WriteAllText(incoming, "demo");
            RouteDrag(desktop, new DataObject(DataFormats.FileDrop, new[] { incoming }), "Training", false);
            Check(File.Exists(Path.Combine(root, "CameraTuning.asi.shrine-off")) &&
                Array.IndexOf(RowOrder(desktop), "CameraTuning.asi") > Array.IndexOf(RowOrder(desktop), "Uncategorized"),
                "external file drop on a category imports the mod disabled into Uncategorized");
            Check(desktop.Find<Button>("Play").IsEnabled &&
                RowShows(desktop.Find<StackPanel>("Warnings"), "dxgi.dll and d3d12.dll"), "arrangement preserves conflict warnings and launch override");
        }

        static void SettingsUiTests(string temp, string shot) {
            string folder = Path.Combine(temp, "settings-ui");
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "StyleMeter"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("SM"));
            File.WriteAllText(Path.Combine(folder, "Mods", "StyleMeter", "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n\r\n" +
                "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n",
                new UTF8Encoding(false));

            LiveBridge.GameRunningOverride = () => false;
            try {
                var desktop = new Desktop(Path.Combine(temp, "sui-settings.txt"), null, false);
                desktop.Select(folder, false);
                Check(desktop.ActiveTab == "mods" && desktop.Find<Grid>("ModsView").Visibility == Visibility.Visible
                    && desktop.Find<Grid>("SettingsView").Visibility == Visibility.Collapsed,
                    "Shrine starts on the Mods tab");

                Click(desktop.Find<Button>("TabSettings"));
                Check(desktop.ActiveTab == "settings" && desktop.Find<Grid>("SettingsView").Visibility == Visibility.Visible
                    && desktop.Find<Grid>("ModsView").Visibility == Visibility.Collapsed,
                    "clicking Settings switches to the Settings tab");
                Check(RowShows(desktop.Find<StackPanel>("CategoryList"), "Engine Fix") && RowShows(desktop.Find<StackPanel>("CategoryList"), SettingsStore.MenuHeading)
                    && RowShows(desktop.Find<StackPanel>("CategoryList"), "Style Meter"),
                    "Settings sidebar shows Engine Fix, Mod Menu and discovered manifest mods");
                Check(desktop.Find<Border>("LiveBadge").Visibility != Visibility.Visible,
                    "the badge is hidden when Nioh 3 is not running");

                // Switch live state to running and verify badge updates
                LiveBridge.GameRunningOverride = () => true;
                desktop.UpdateLiveBadge();
                Check(desktop.Find<Border>("LiveBadge").Visibility == Visibility.Visible && desktop.Find<TextBlock>("LiveBadgeText").Text.Contains("Nioh 3 running"),
                    "live badge shows Nioh 3 running when game is active");

                // Select On-screen overlay category & verify LIVE badge and setting rows
                desktop.SelectCategory("Nioh3EngineFix:Overlay");
                Check(RowShows(desktop.Find<StackPanel>("SettingsRows"), "FPS counter")
                    && RowShows(desktop.Find<StackPanel>("SettingsRows"), "LIVE"),
                    "Overlay category displays FPS counter with LIVE badge");

                // Verify General category displays NEXT LAUNCH badge
                desktop.SelectCategory("Nioh3EngineFix:General");
                Check(RowShows(desktop.Find<StackPanel>("SettingsRows"), "NEXT LAUNCH"),
                    "General category displays NEXT LAUNCH badge for restart-only settings");

                // Search settings across categories
                var sSearch = desktop.Find<TextBox>("SettingsSearchBox");
                sSearch.Text = "ButtonStyle";
                Check(RowShows(desktop.Find<StackPanel>("SettingsRows"), "Controller button style"),
                    "Settings search finds items across categories by INI key");
                sSearch.Text = "";

                // Experimental filter toggle reveals advanced settings
                desktop.SelectCategory("Nioh3EngineFix:ExtraPerf");
                int beforeAdv = desktop.Find<StackPanel>("SettingsRows").Children.Count;
                Click(desktop.Find<Button>("ShowExperimental"));
                int afterAdv = desktop.Find<StackPanel>("SettingsRows").Children.Count;
                Check(afterAdv > beforeAdv && (string)desktop.Find<Button>("ShowExperimental").Content == "Advanced: On",
                    "Advanced toggle reveals experimental settings");

                // Switch back to Mods tab
                Click(desktop.Find<Button>("TabMods"));
                Check(desktop.ActiveTab == "mods" && desktop.Find<Grid>("ModsView").Visibility == Visibility.Visible,
                    "clicking Mods returns to the Mods tab");
                desktop.Window.Close();

                // Capture real PNG of Settings tab
                string settingsShot = Path.Combine(Path.GetDirectoryName(shot), "shrine-settings.png");
                using (var child = Process.Start(new ProcessStartInfo {
                    FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                    Arguments = "--root \"" + folder + "\" --tab settings --shot \"" + settingsShot + "\""
                })) {
                    child.WaitForExit();
                    Check(child.ExitCode == 0 && new FileInfo(settingsShot).Length > 8000,
                        "settings tab capture is a real png");
                }
            } finally {
                LiveBridge.GameRunningOverride = null;
            }
        }

        static void KeybindsUiTests(string temp, string shot) {
            string folder = Path.Combine(temp, "keybinds-ui");
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRush"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("PROXY"));
            new FakeGame(temp, "keybinds-ui").Menu("[Menu]\r\nEnabled = 1\r\nKey = F10\r\nKeyTripleTap = Escape\r\nHoldButton = Start\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.ini"),
                "[Menu]\r\nOverlay = 1\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "Lantern.asi"), Encoding.ASCII.GetBytes("LANTERN"));
            File.WriteAllText(Path.Combine(folder, "Lantern.ini"), "[Hotkeys]\r\nToggleKey = F9\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"),
                "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 120\r\nBugKey = 119\r\n[Practice]\r\nBossHotkeys = 1\r\nBossHotkeysShift = 1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "OptiScaler.ini"),
                "[Menu]\r\nOverlayMenu=auto\r\nShortcutKey=auto\r\nFGShortcutKey=auto\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "ReShade.ini"),
                "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n", new UTF8Encoding(false));

            // Capture real PNG of Keybinds tab WITH active conflicts before resolving
            string kbShot = Path.Combine(Path.GetDirectoryName(shot), "shrine-keybinds.png");
            using (var child = Process.Start(new ProcessStartInfo {
                FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                Arguments = "--root \"" + folder + "\" --tab keybinds --shot \"" + kbShot + "\""
            })) {
                child.WaitForExit();
                Check(child.ExitCode == 0 && new FileInfo(kbShot).Length > 8000,
                    "keybinds tab capture is a real png");
            }

            var desktop = new Desktop(Path.Combine(temp, "kbui-settings.txt"), null, false);
            desktop.Select(folder, false);
            Check(desktop.Find<Border>("KeybindConflictPill").Visibility == Visibility.Visible
                && desktop.Find<TextBlock>("KeybindConflictPillText").Text == "2",
                "Keybinds tab badge shows 2 active conflicts before clicking tab");

            Click(desktop.Find<Button>("TabKeybinds"));
            Check(desktop.ActiveTab == "keybinds"
                && desktop.Find<Grid>("KeybindsView").Visibility == Visibility.Visible
                && desktop.Find<Border>("KeybindConflictBanner").Visibility == Visibility.Visible,
                "clicking Keybinds shows KeybindsView and amber conflict banner");

            var kSearch = desktop.Find<TextBox>("KeybindsSearchBox");
            kSearch.Text = "conflict";
            Check(RowShows(desktop.Find<StackPanel>("KeybindsRows"), "Conflict"),
                "typing 'conflict' filters directly to clashing shortcuts");
            kSearch.Text = "";

            Click(desktop.Find<Button>("AutoResolveKeybinds"));
            Check(desktop.Keybinds.Conflicts.Count == 0
                && desktop.Find<Border>("KeybindConflictBanner").Visibility == Visibility.Collapsed
                && desktop.Find<Border>("KeybindConflictPill").Visibility == Visibility.Collapsed,
                "clicking Auto-Resolve Conflicts clears banner, badge, and all conflicts");
            desktop.Window.Close();
        }

        // Lets the window finish drawing and scrolling.
        static void Settle() {
            var frame = new System.Windows.Threading.DispatcherFrame();
            System.Windows.Threading.Dispatcher.CurrentDispatcher.BeginInvoke(System.Windows.Threading.DispatcherPriority.ContextIdle, new Action(delegate { frame.Continue = false; }));
            System.Windows.Threading.Dispatcher.PushFrame(frame);
        }

        static bool Lit(FrameworkElement row) {
            var grid = row as Grid;
            return grid != null && grid.Children.OfType<Border>().Any(b => (b.Tag as string) == "flash" && b.Opacity > 0.9);
        }

        // All of the row is inside what the list shows right now.
        static bool OnScreen(ScrollViewer scroll, FrameworkElement row) {
            if (row == null || !row.IsDescendantOf(scroll)) return false;
            double y = row.TransformToAncestor(scroll).Transform(new Point()).Y;
            return y >= -1 && y + row.ActualHeight <= scroll.ViewportHeight + 1;
        }

        // A click on any warning lands on the row where it is fixed: page, open group, on screen, lit up.
        static void WarningClickTests(string temp) {
            string g = Path.Combine(temp, "warning-clicks");
            Directory.CreateDirectory(g);
            WriteFakePe(Path.Combine(g, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp);
            File.WriteAllBytes(Path.Combine(g, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));
            for (int i = 10; i < 40; i++) File.WriteAllBytes(Path.Combine(g, "filler" + i + ".asi"), Encoding.ASCII.GetBytes("FILLER" + i));
            File.WriteAllBytes(Path.Combine(g, "zz-double.asi"), Encoding.ASCII.GetBytes("ONE"));
            File.WriteAllBytes(Path.Combine(g, "zz-double.asi.shrine-off"), Encoding.ASCII.GetBytes("TWO"));
            WriteFakePe(Path.Combine(g, "zz-old.asi"), 0x65000000u);
            WriteFakePe(Path.Combine(g, "Nioh3SkillMod.asi"), 0x65000000u);
            Directory.CreateDirectory(Path.Combine(g, "Nioh3SkillMod"));
            File.WriteAllText(Path.Combine(g, "Nioh3SkillMod", "SkillMod.default.yaml"), "general:\n  menu_key: F5\n", new UTF8Encoding(false));
            var bossGame = new FakeGame(g, "");
            bossGame.Module("Training");
            bossGame.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=116\r\n");
            File.WriteAllBytes(Path.Combine(g, "cancel.asi"), Encoding.ASCII.GetBytes("CANCEL"));
            File.WriteAllText(Path.Combine(g, "cancel.ini"), "[cancel]\r\n; enabled_at_start=0\r\n; hotkey_vk=118\r\ndodge=1\r\n", new UTF8Encoding(false));
            string host = Path.Combine(g, "Mods", "BigHost");
            Directory.CreateDirectory(host);
            File.WriteAllBytes(Path.Combine(host, "BigHost.dll"), Encoding.ASCII.GetBytes("HOST-DLL"));
            File.WriteAllText(Path.Combine(host, "BigHost.ini"), "[Main]\r\nExtra=1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(host, "manifest.ini"), "[Mod]\r\nName=BigHost\r\nDisplayName=Big Host\r\nDll=BigHost.dll\r\nIni=BigHost.ini\r\nIniIn=mod\r\nPack=Big Pack\r\nSubPack=Hosts\r\n"
                + "[Feature]\r\nId=Extra\r\nDisplayName=Extra Thing\r\nPack=Big Pack\r\nSubPack=Extras\r\nSection=Main\r\nKey=Extra\r\nDefault=1\r\nLive=1\r\n", new UTF8Encoding(false));
            WriteOutfit(g, "aa-first", "AA First", 5, 1001, 1002);
            for (int i = 10; i < 35; i++) WriteOutfit(g, "mid" + i, "Mid " + i, 6, (uint)(2000 + i));
            WriteOutfit(g, "zz-last", "ZZ Last", 7, 1002, 1003);
            var lib = new Library(g);
            var hostMod = lib.Read().First(m => m.ModuleKey == "BigHost");
            string boss = lib.Read().First(m => m.ModuleKey == "Training").Name;
            if (hostMod.Enabled) lib.Toggle(hostMod);
            if (!lib.Read().First(m => m.IsFeature).Enabled) lib.Toggle(lib.Read().First(m => m.IsFeature));

            var desktop = new Desktop(Path.Combine(temp, "warning-settings", "folder.txt"), null, false);
            desktop.SetAutoFixLoader(false);
            desktop.Select(g, false);
            desktop.Window.ShowActivated = false;
            desktop.Window.ShowInTaskbar = false;
            desktop.Window.WindowStartupLocation = WindowStartupLocation.Manual;
            desktop.Window.Left = -16000;
            desktop.Window.Show();
            Settle();
            var list = desktop.Find<ScrollViewer>("LibraryScroll");
            var keys = desktop.Find<ScrollViewer>("KeybindsScroll");
            string other = Arrangement.Ungrouped, outfits = Library.PackSlug(Library.OutfitPack), pack = Library.PackSlug("Big Pack");
            string feature = lib.Read().First(m => m.IsFeature).Name;
            Func<string, string, Button> warning = (key, text) => desktop.WarningsOn(key).FirstOrDefault(b => WalkTextBlocks(b.Content).Any(t => t.Text.Contains(text)));
            // Every group closed, the list at the top, nothing lit; then one group opened to reach a mod's own warning.
            Action<string> start = open => {
                desktop.SwitchTab("mods");
                desktop.Find<TextBox>("SearchBox").Text = "";
                desktop.SetModsFilter("all");
                desktop.SetAllGroupsOpen(false);
                if (open != null) desktop.OpenGroup(open);
                list.ScrollToTop();
                Settle();
            };
            Func<string, bool> landed = file => desktop.ActiveTab == "mods" && Lit(desktop.ModRowOf(file)) && OnScreen(list, desktop.ModRowOf(file));

            start(null);
            Check(desktop.ModRowOf("zz-old.asi") == null && warning(other, "warnings") != null && warning(outfits, "warning") == null && warning(pack, "1 warning") != null, "closed groups carry their warning buttons");
            Click(warning(pack, "1 warning"));
            Settle();
            Check(landed(feature), "a group's warning opens the group and lights up its first problem mod");
            start(null);
            Click(warning(other, "warnings"));
            Settle();
            Check(new[] { "cancel.asi", "Nioh3SkillMod.asi" }.Any(landed), "the same for the Other mods group");
            Check(list.VerticalOffset >= 0 && desktop.Find<TextBlock>("ModsTitle").Text == "All mods", "it stays in the list the player was looking at");
            desktop.SetModsFilter("attention");
            Settle();
            Click(warning(pack, "1 warning"));
            Settle();
            Check(landed(feature) && desktop.Find<TextBlock>("ModsTitle").Text == "Needs attention", "a group's warning also works inside Needs attention, where a click used to change nothing");
            Click(desktop.Find<Button>("ModsFilterAttention"));
            Check(desktop.ModRowOf("zz-old.asi") != null && desktop.ModRowOf("filler10.asi") == null, "Needs attention still lists only the mods with a warning");

            start(other);
            Click(warning("zz-double.asi", "Two copies"));
            Settle();
            Check(landed("zz-double.asi") && list.VerticalOffset > 0 && FindButtons(desktop.ModRowOf("zz-double.asi")).Any(b => (b.Content as string) == "Show the files"), "Two copies: scrolls to the mod, with its details and a button to the files");
            start(other);
            Click(warning("zz-old.asi", "Pre-DLC2"));
            Settle();
            Check(landed("zz-old.asi") && list.VerticalOffset > 0 && FindButtons(desktop.ModRowOf("zz-old.asi")).Any(b => (b.Content as string) == "Turn it off"), "Pre-DLC2 build: scrolls to the mod, with its details and Turn it off");
            start(other);
            Click(warning("Nioh3SkillMod.asi", "May need an update"));
            Settle();
            Check(landed("Nioh3SkillMod.asi") && new Library(g).Read().First(m => m.Name == "Nioh3SkillMod.asi").Enabled, "May need an update: shows the mod's details and does not switch it off by itself");
            start(other);
            Click(warning("cancel.asi", "Starts off"));
            Settle();
            var startOn = FindButtons(desktop.ModRowOf("cancel.asi")).FirstOrDefault(b => (b.Content as string) == "Start it on");
            Check(landed("cancel.asi") && startOn != null, "Starts off in-game: shows the mod's details with Start it on");
            if (startOn != null) Click(startOn);
            Check(warning("cancel.asi", "Starts off") == null && File.ReadAllText(Path.Combine(g, "cancel.ini")).Contains("enabled_at_start=1"), "Start it on fixes it and the warning goes away");

            start(outfits);
            string heads = string.Join(",", desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Select(b => b.Tag as string).Where(t => t != null && t.StartsWith("outfits:")).ToArray());
            Check(heads == "outfits:nioh3,outfits:nioh2,outfits:nioh1,outfits:other", "the outfits are under the headings Nioh 3, Nioh 2 and Nioh 1: " + heads);

            start(pack);
            desktop.Find<TextBox>("SearchBox").Text = "Extra Thing";
            Settle();
            Check(desktop.ModRowOf(hostMod.Name) == null, "the search hides the mod the feature needs");
            Click(warning(feature, "Needs BigHost on"));
            Settle();
            Check(landed(hostMod.Name) && desktop.Find<TextBox>("SearchBox").Text == "", "Needs another mod on: goes to that mod's switch, even when a search hid it");

            // A press on a warning must stay with it: the row under it starts a drag from a press.
            start(null);
            desktop.SetAllGroupsOpen(true);
            Settle();
            var held = warning(boss, "F5 conflict");
            held.Focusable = false;  // keeps the keyboard where it is during the test
            var press = new System.Windows.Input.MouseButtonEventArgs(System.Windows.Input.Mouse.PrimaryDevice, 0, System.Windows.Input.MouseButton.Left) { RoutedEvent = UIElement.MouseLeftButtonDownEvent };
            held.RaiseEvent(press);
            held.Focusable = true;
            Check(press.Handled && held.Cursor == System.Windows.Input.Cursors.Hand && held.IsTabStop && ((string)held.ToolTip).Contains("Click to go to this key on the Hotkeys page"), "a warning is a real button: takes the press, hand cursor, Tab stop, says where it goes");
            Check(desktop.Find<StackPanel>("Rows") != null && lib.Read().SelectMany(m => desktop.WarningsOn(m.Name)).All(b => ((string)b.ToolTip).Contains("Click to ")), "every warning says where a click goes");

            desktop.SwitchTab("keybinds");
            desktop.Find<TextBox>("KeybindsSearchBox").Text = "zzz";
            desktop.SwitchTab("mods");
            Click(warning(boss, "F5 conflict"));
            Settle();
            const string bossKey = "Training:Debug.FreezeKey", skillKey = "Nioh3SkillMod:general.menu_key";
            Check(desktop.ActiveTab == "keybinds" && desktop.Find<TextBox>("KeybindsSearchBox").Text == "" && Lit(desktop.KeyRowOf(bossKey)) && OnScreen(keys, desktop.KeyRowOf(bossKey)) && !Lit(desktop.KeyRowOf(skillKey)),
                "Key conflict: lands on that exact row of the Hotkeys page");
            Click(FindButtons(desktop.KeyRowOf(bossKey)).First(b => (b.ToolTip as string ?? "").StartsWith("Same key as")));
            Settle();
            Check(Lit(desktop.KeyRowOf(skillKey)) && OnScreen(keys, desktop.KeyRowOf(skillKey)) && !Lit(desktop.KeyRowOf(bossKey)), "Conflict on the Hotkeys page goes to the other row with the same key");
            foreach (string word in new[] { "keybinds", "hotkeys" }) {
                desktop.Find<TextBox>("KeybindsSearchBox").Text = word;
                Check(desktop.KeyRowOf(bossKey) != null && desktop.KeyRowOf(skillKey) != null, "searching " + word + " finds the hotkeys");
            }
            desktop.Find<TextBox>("KeybindsSearchBox").Text = "";

            // Sidebar entry
            Click(desktop.Find<Button>("TabMods"));
            Settle();
            var nav = desktop.Find<Button>("NavKeybinds");
            Check(nav.IsVisible && WalkTextBlocks(nav.Content).Any(t => t.Text == "Hotkeys") && nav.Style == desktop.Find<Button>("ModsFilterAll").Style
                && desktop.Find<Border>("NavKeybindConflictPill").IsVisible && desktop.Find<TextBlock>("NavKeybindConflictPillText").Text == "1", "Hotkeys is in the Mods sidebar with the number of conflicts");
            Click(nav);
            Settle();
            Check(desktop.ActiveTab == "keybinds" && keys.IsVisible && desktop.Find<TextBlock>("PageTitle").Text == "Hotkeys" && desktop.Find<Button>("TabMods").IsVisible
                && (string)desktop.Find<Button>("MoreKeybinds").Content == "Hotkeys", "it opens the Hotkeys page, one click from the mods, under the same name everywhere");
            Click(desktop.Find<Button>("AutoResolveKeybinds"));
            Click(desktop.Find<Button>("TabMods"));
            Settle();
            Check(desktop.ActiveTab == "mods" && list.IsVisible && warning(boss, "conflict") == null && desktop.ModRowOf(boss) != null
                && !desktop.Find<Border>("NavKeybindConflictPill").IsVisible, "back on the mods page a solved conflict no longer shows its warning");
            desktop.Window.Close();
        }

        // Clicks an entry of a three-dot menu; a second name is an entry of its submenu.
        static void MenuPick(ContextMenu menu, params string[] path) {
            ItemsControl at = menu;
            foreach (string text in path) at = at.Items.OfType<MenuItem>().Single(i => (string)i.Header == text);
            at.RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent, at));
        }

        static List<TextBlock> WalkTextBlocks(object node) {
            var list = new List<TextBlock>();
            Action<object> walk = null;
            walk = n => {
                var tb = n as TextBlock;
                if (tb != null) { list.Add(tb); return; }
                var dec = n as Decorator;
                if (dec != null && dec.Child != null) { walk(dec.Child); return; }
                var p = n as Panel;
                if (p != null) foreach (object c in p.Children) walk(c);
            };
            walk(node);
            return list;
        }

        static List<TextBox> WalkTextBoxes(object node) {
            var list = new List<TextBox>();
            Action<object> walk = null;
            walk = n => {
                var tb = n as TextBox;
                if (tb != null) { list.Add(tb); return; }
                var dec = n as Decorator;
                if (dec != null && dec.Child != null) { walk(dec.Child); return; }
                var p = n as Panel;
                if (p != null) foreach (object c in p.Children) walk(c);
            };
            walk(node);
            return list;
        }

        static List<Button> FindButtons(object node) {
            var list = new List<Button>();
            CollectButtons(node, list);
            return list;
        }

        static void CollectButtons(object node, List<Button> dest) {
            var btn = node as Button;
            if (btn != null) { dest.Add(btn); return; }
            var dec = node as Decorator;
            if (dec != null && dec.Child != null) { CollectButtons(dec.Child, dest); return; }
            var panel = node as Panel;
            if (panel != null) {
                foreach (object child in panel.Children) CollectButtons(child, dest);
            }
        }

    }
}
