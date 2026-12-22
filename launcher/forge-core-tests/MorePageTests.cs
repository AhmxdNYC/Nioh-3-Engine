using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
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
                Game.Put(ModCatalog.MenuDir + "/Nioh3Menu.ini", "[Menu]\r\n");  // the game reads LaunchModForge there
                Game.Put("alpha.asi", "A");
                Settings = Path.Combine(temp, name + "-state", "folder.txt");
                Shell = new ForgeShell(new ForgeStart { Root = Game.Dir, SettingsPath = Settings }, Host, worker ?? (work => work()));
            }
            public void Dispose() { back(); }
        }

        static void ToolsPageTests(string temp) {
            using (var f = new ShellFixture(temp, "tools", null)) {
                var host = f.Host;
                var tools = f.Shell.Tools;
                f.Shell.Go(ForgeLink.Tools);
                Check(!tools.CanUseProfiles && !tools.CanMakeZip && !tools.CanCapture && tools.HealthText.StartsWith("Choose the game folder") && tools.Profiles.Count > 0 && tools.Profiles.All(p => !p.CanUse), "Tools without a game folder: the presets show, nothing can be used");
                f.Shell.Session.Open(f.Game.Dir, false);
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

        static void ToolsSwitchTests(ShellFixture f) {
            var tools = f.Shell.Tools;
            foreach (var s in tools.Switches) {
                bool was = s.On;
                int raised = 0;
                s.PropertyChanged += delegate { raised++; };
                s.Flip();
                var saved = ForgePrefs.Load(f.Settings);
                bool now = s.Id == "AutoFix" ? saved.AutoFixLoader : s.Id == "Sound" ? saved.SoundEnabled : s.Id == "LaunchWithGame" ? saved.LaunchWithGame : s.Id == "AutoUpdate" ? saved.AutoUpdateOnStartup : saved.ShareDiagnosticData;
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
            preset.Delete();
            Check(row(gone) == null && tools.CanRestoreProfiles && host.Said.Contains("Restore defaults"), "a deleted preset can come back");
            tools.RestoreProfiles();
            Check(row(gone) != null && !tools.CanRestoreProfiles, "Restore defaults brings it back");

            host.SaveTo = f.Game.At("out.json");
            row("Quiet").Export();
            Check(File.Exists(host.SaveTo) && host.SaveAsked.Name == "Quiet.json", "a profile is exported");
            row("Quiet").Delete();
            host.Files = new[] { host.SaveTo };
            tools.ImportProfile();
            Check(row("Quiet") != null && host.Said == "Imported custom profile \"Quiet\".", "and imported again");
            Check(ForgePath.SafeName("a/b: c?") == "a_b_ c_" && ForgePath.SafeName(" .. ") == "_", "a profile's name is a file's name without what a file may not have");

            f.Shell.Go(ForgeLink.Mods);
            f.Shell.Mods.Refresh();
            f.Shell.Session.Library.Toggle(f.Shell.Session.Library.Read().First(m => m.Name.EndsWith("EngineFix")));
            f.Shell.Go(ForgeLink.Tools);
            row("Quiet").Apply();
            Check(f.Shell.Session.Library.Read().First(m => m.Name.EndsWith("EngineFix")).Enabled && f.Shell.Mods.FooterText.Contains("2 / 2"), "Apply switches the mods, and the Mods page knows it: " + host.Said + " " + f.Shell.Mods.FooterText);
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
                f.Shell.Session.Open(f.Game.Dir, false);
                var all = page.Groups.SelectMany(g => g.Rows).ToList();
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
