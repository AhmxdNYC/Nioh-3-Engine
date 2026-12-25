using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Mod Forge's own choices and memory, updates, and whether the game runs.
    static partial class Verify {
        // a release page with a good file and one from somewhere else; and one with a release of each of our two programs
        const string ReleaseJson = "{\"tag_name\":\"v2.1.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.1.0\","
            + "\"body\":\"- Faster boot\\n- New forge UI\","
            + "\"assets\":["
            + "{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.1.0/Nioh3ModForge.exe\"},"
            + "{\"name\":\"Nioh3Updater.exe\",\"browser_download_url\":\"https://evil.example.com/Nioh3Updater.exe\"}"
            + "]}";
        const string TwoChannels = "["
            + "{\"tag_name\":\"forge-v1.2.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/forge-v1.2.0\",\"body\":\"- New forge UI\","
            + "\"assets\":[{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/forge-v1.2.0/Nioh3ModForge.exe\"}]},"
            + "{\"tag_name\":\"v2.0.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.0.0\",\"body\":\"- Rewrite engine release\","
            + "\"assets\":[{\"name\":\"Nioh3-Engine-v2.0.0.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.0.0/Nioh3-Engine-v2.0.0.zip\"}]}"
            + "]";

        // Mod Forge's own choices, its presets, what it remembers of a mod's settings, and the check for updates.
        static void ForgePrefsTests(string temp) {
            string settingsFile = Path.Combine(temp, "forge-prefs", "game-folder.txt");
            string folder = Path.Combine(temp, "prefs-game");
            Directory.CreateDirectory(folder);
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 0x90, 0x00 });
            File.WriteAllText(Path.Combine(folder, "cancel.ini"), "[cancel]\r\ndodge=1\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "cancel.asi"), Encoding.ASCII.GetBytes("CANCEL-MOD"));
            var defPrefs = ForgePrefs.Load(settingsFile);
            Check(() => defPrefs.AutoFixLoader && defPrefs.SoundEnabled,
                "ForgePrefs defaults to AutoFixLoader=true and SoundEnabled=true");

            // Preset Edit, Delete (built-in & custom), and Restore Defaults
            var lib = new Library(folder);
            var settings = new SettingsStore(folder);
            var builtInDesktop = ProfileStore.ListAll(folder).First(p => p.Id == "builtin:desktop");
            var edited = ProfileStore.UpdateProfile(folder, builtInDesktop, "My Tweaked Desktop", "Custom description", true, lib, settings);
            Check(() => ProfileStore.ListAll(folder).Any(p => p.Name == "My Tweaked Desktop" && p.Description == "Custom description")
                && ProfileStore.HasCustomizedBuiltIns(folder),
                "built-in preset can be edited with custom name, description, and recaptured setup");

            ProfileStore.DeleteProfile(folder, edited);
            Check(() => !ProfileStore.ListAll(folder).Any(p => p.Name == "My Tweaked Desktop" || p.Id == "builtin:desktop"),
                "edited/built-in preset can be deleted cleanly");

            ProfileStore.RestoreBuiltIns(folder);
            Check(() => ProfileStore.ListAll(folder).Any(p => p.Id == "builtin:desktop" && p.BuiltIn)
                && !ProfileStore.HasCustomizedBuiltIns(folder),
                "RestoreBuiltIns brings back all default presets cleanly");

            // two mods on the same key
            var game = new FakeGame(folder, "");
            game.Put("Nioh3Engine.asi", "ENGINE");
            game.Module("Training");
            game.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=116\r\n");
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"), "general:\n  menu_key: F5\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILL-MOD"));

            // Persistent INI baseline defaults + per-setting reset + 1-click keybind Off + per-mod/all keybind Reset
            var st1 = new SettingsStore(folder);
            var cCat1 = st1.Categories.First(c => c.Name == "Cancel Mod");
            var cDodge1 = cCat1.Items.First(i => i.Key == "dodge");
            st1.SetValue(cDodge1, "0");
            // Simulate app restart with fresh SettingsStore — must still remember dodge default = 1!
            var st2 = new SettingsStore(folder);
            var cDodge2 = st2.Categories.First(c => c.Name == "Cancel Mod").Items.First(i => i.Key == "dodge");
            Check(() => cDodge2.Value == "0" && cDodge2.DefaultValue == "1" && cDodge2.IsModified,
                "auto-discovered INI baseline defaults persist across restarts via shrine-defaults.json");
            st2.ResetItem(cDodge2);
            Check(() => IniFile.Read(Path.Combine(folder, "cancel.ini"))["cancel"]["dodge"] == "1",
                "ResetItem restores individual auto-discovered INI setting back to baseline default");

            var kbReset = new KeybindStore(folder);
            kbReset.Reload(new Library(folder), st2);
            var skillKb = kbReset.Entries.First(e => e.Id == "Nioh3SkillMod:general.menu_key");
            var trainKb = kbReset.Entries.First(e => e.Id == "Training:Debug.FreezeKey");
            kbReset.DisableEntry(skillKb);
            kbReset.RebindKeyboard(trainKb, 0x77, false, false, false);
            Check(() => !skillKb.IsActive && skillKb.DisplayKey == "Off", "DisableEntry turns off a YAML keybind cleanly (an INI one: forge-core-tests)");
            kbReset.ResetMod(trainKb.ModDisplayName);
            Check(() => trainKb.IsActive && trainKb.DisplayKey == "F9" && !skillKb.IsActive,
                "ResetMod resets only that mod's keybinds back to default");
            kbReset.ResetAll();
            Check(() => skillKb.IsActive && skillKb.DisplayKey == "F5",
                "ResetAll restores all modified keybinds across every mod back to defaults");

            Check(() => ModIcons.Library.Sum(g => g.Icons.Length) >= 60, "ModIcons picker ships 60+ selectable icons");
            var clearedIcon = new ModIcons();
            clearedIcon.Bind(folder);
            clearedIcon.Set("cancel.asi", "\u2694\uFE0F");
            clearedIcon.Bind(folder);
            Check(() => clearedIcon.Get("cancel.asi") == "\u2694\uFE0F", "a chosen icon is read again");
            clearedIcon.Set("cancel.asi", "");
            var auto = new ModIcons();
            auto.Bind(folder);
            var autoMods = new Library(folder).Read();
            auto.AutoPick(autoMods);
            Check(() => autoMods.Count > 1 && autoMods.All(m => auto.Get(m.Name).Length > 0 || m.Name == "cancel.asi")
                && !autoMods.Any(m => ModIcons.Library.Last().Icons.Contains(auto.Get(m.Name))),
                "every mod gets a random icon by itself (never a warning sign or tick), and a cleared one stays empty");
        }

        static void UpdateListTests(string temp) {
            var parsedRel = UpdateChecker.ParseReleaseJson("1.9.24", ReleaseJson);
            Check(() => parsedRel != null && parsedRel.UpdateAvailable
                && !string.IsNullOrEmpty(parsedRel.ForgeAssetUrl)
                && string.IsNullOrEmpty(parsedRel.UpdaterAssetUrl),
                "UpdateChecker accepts trusted GitHub release assets and rejects untrusted URLs");

            // Dual update channels (Mod Suite vs Mod Forge app) + native Mod ZIP updater preserving user INIs
            var dualStatus = UpdateChecker.ParseReleasesList("1.9.24", "1.0.0", TwoChannels);
            Check(() => dualStatus.ModUpdate != null && dualStatus.ModUpdate.UpdateAvailable && dualStatus.ModUpdate.LatestVersion == "2.0.0"
                && !string.IsNullOrEmpty(dualStatus.ModUpdate.ModZipAssetUrl)
                && dualStatus.ForgeUpdate != null && dualStatus.ForgeUpdate.UpdateAvailable && dualStatus.ForgeUpdate.LatestVersion == "1.2.0"
                && !string.IsNullOrEmpty(dualStatus.ForgeUpdate.ForgeAssetUrl),
                "UpdateChecker parses independent Mod Suite and Mod Forge release channels cleanly");

            // Regression: dedicated forge-v* release appearing AFTER a v* mod release that also bundles Nioh3ModForge.exe must still win
            string outOfOrderJson = "["
                + "{\"tag_name\":\"v1.9.29\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v1.9.29\",\"body\":\"- Mod hotfix\","
                + "\"assets\":[{\"name\":\"Nioh3-1.9.29-full-install.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v1.9.29/Nioh3-1.9.29-full-install.zip\"},"
                + "{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v1.9.29/Nioh3ModForge.exe\"}]},"
                + "{\"tag_name\":\"forge-v1.9.30\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/forge-v1.9.30\",\"body\":\"- Freeze capture\","
                + "\"assets\":[{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/forge-v1.9.30/Nioh3ModForge.exe\"}]}"
                + "]";
            var oooStatus = UpdateChecker.ParseReleasesList("1.9.29", "1.9.29", outOfOrderJson);
            Check(() => oooStatus.ModUpdate != null && !oooStatus.ModUpdate.UpdateAvailable && oooStatus.ModUpdate.LatestVersion == "1.9.29"
                && oooStatus.ForgeUpdate != null && oooStatus.ForgeUpdate.UpdateAvailable && oooStatus.ForgeUpdate.LatestVersion == "1.9.30"
                && oooStatus.ForgeUpdate.ForgeAssetUrl.IndexOf("forge-v1.9.30", StringComparison.OrdinalIgnoreCase) >= 0,
                "ParseReleasesList finds newer forge-v* release even when listed after v* mod release");

            // Native Mod ZIP install preserves user INI and backs up overwritten binary
            var modUpd = new FakeGame(temp, "mod-zip-update-test");
            string modUpdDir = modUpd.Dir;
            modUpd.Put("Nioh3Engine.asi", "OLD-ENGINE");
            modUpd.Module("EngineFix");
            modUpd.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[General]\r\nMyCustomSetting=42\r\n");
            string modZip = Path.Combine(temp, "Nioh3-Engine-v2.0.0.zip");
            WriteZip(modZip,
                new[] { "Nioh3-Engine-v2.0.0/Nioh3Engine.asi", "Nioh3-Engine-v2.0.0/Performance/EngineFix/Nioh3EngineFix.ini", "Nioh3-Engine-v2.0.0/Performance/EngineFix/Nioh3EngineFix.dll" },
                new[] { "NEW-ENGINE", "[General]\r\nMyCustomSetting=0\r\n", "NEW-DLL" }.Select(t => Encoding.ASCII.GetBytes(t)).ToArray());
            var instRes = UpdateChecker.ApplyModZipUpdate(modUpdDir, modZip, "2.0.0");
            Check(() => instRes.FilesUpdated == 2 && instRes.IniFilesPreserved == 1 && modUpd.Get("Nioh3Engine.asi") == "NEW-ENGINE" && modUpd.Get("Performance/EngineFix/Nioh3EngineFix.dll") == "NEW-DLL"
                && modUpd.Get("Performance/EngineFix/Nioh3EngineFix.ini").Contains("MyCustomSetting=42")
                && !string.IsNullOrEmpty(instRes.BackupDir) && File.ReadAllText(Path.Combine(instRes.BackupDir, "Nioh3Engine.asi")) == "OLD-ENGINE"
                && File.ReadAllText(Path.Combine(instRes.BackupDir, "Performance", "EngineFix", "Nioh3EngineFix.dll")) == "DLL EngineFix"
                && UpdateChecker.DetectInstalledVersion(modUpdDir) == "2.0.0",
                "ApplyModZipUpdate installs the binaries, backs up the old ones, updates the version, and preserves user INIs");
        }

        // #287: Mod Forge launched Nioh3Updater.exe while running from the game folder; the updater could not replace the
        // running Nioh3ModForge.exe, rolled back, left a "prepared" journal, and refused every later run. Mod Forge kept
        // offering the update (it read the version from the Engine Fix log, which only the next game launch rewrites).
        static void UpdaterLoopTests(string temp) {
            string root = Path.Combine(temp, "updater-loop-287");
            Directory.CreateDirectory(Path.Combine(root, "Performance", "EngineFix"));
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            string log = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.log");
            string dll = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.dll");
            File.WriteAllText(log, "[20:11:27.993] Nioh3EngineFix 2.0.15 (built Dec 18 2026) - native port\r\n");
            Check(() => UpdateChecker.DetectInstalledVersion(root) == "2.0.15", "#287 without the binary the Engine Fix log still gives the version");
            File.WriteAllBytes(dll, Encoding.ASCII.GetBytes("MZ\0\0junk Nioh3EngineFix 2.0.16 (built Dec 19 2026) - native port\0tail"));
            File.SetLastWriteTimeUtc(dll, DateTime.UtcNow.AddMinutes(-5));
            File.SetLastWriteTimeUtc(log, DateTime.UtcNow);  // the log is newer, as after any game run before the update
            Check(() => UpdateChecker.DetectInstalledVersion(root) == "2.0.16" && UpdateChecker.DetectInstalledBinaryVersion(root) == "2.0.16",
                "#287 installed Mod Suite version comes from the Engine Fix binary the updater replaced, not the stale log");
            var upd = UpdateChecker.ParseReleaseJson(UpdateChecker.DetectInstalledVersion(root),
                "{\"tag_name\":\"v2.0.16\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.0.16\",\"assets\":[]}");
            Check(() => upd != null && !upd.UpdateAvailable, "#287 after the updater installed v2.0.16 Mod Forge no longer offers v2.0.16");

            string backups = Path.Combine(root, "nioh3-update-backups");
            string stuck = "3f0fbd0e83944024870ba685ec468712", done = "0a80e837b4fb4f0baa462dad3ba0494b";
            Directory.CreateDirectory(Path.Combine(backups, stuck));
            Directory.CreateDirectory(Path.Combine(backups, done));
            Directory.CreateDirectory(Path.Combine(backups, "not-a-backup"));
            File.WriteAllText(Path.Combine(backups, stuck, "journal.json"), "{\"state\": \"prepared\", \"version\": \"2.0.16\", \"entries\": []}");
            File.WriteAllText(Path.Combine(backups, done, "journal.json"), "{\"state\": \"installed\", \"version\": \"2.0.16\", \"entries\": []}");
            File.WriteAllText(Path.Combine(backups, "not-a-backup", "journal.json"), "{\"state\": \"prepared\"}");
            var prepared = UpdaterRun.PreparedBackups(root);
            Check(() => prepared.Count == 1 && prepared[0] == stuck, "#287 a stuck (prepared) updater journal is found, others are not");

            string forgeExe = Path.Combine(root, "Nioh3ModForge.exe");
            Check(() => UpdaterRun.RunsFromGameFolder(forgeExe, root + Path.DirectorySeparatorChar) && !UpdaterRun.RunsFromGameFolder(Path.Combine(temp, "Nioh3ModForge.exe"), root),
                "#287 Mod Forge knows when it runs from the game folder (its exe is in the updater's file list)");
            string script = UpdaterRun.BuildScript(root, Path.Combine(root, "Nioh3Updater.exe"), forgeExe, 4242, prepared, 638700000000000000L);
            int iWait = script.IndexOf("PID eq 4242", StringComparison.Ordinal);
            int iRoll = script.IndexOf("--no-pause --rollback " + stuck, StringComparison.Ordinal);
            int iRun = script.IndexOf("start \"Nioh 3 Mod Updater\" /wait \"" + Path.Combine(root, "Nioh3Updater.exe") + "\"", StringComparison.Ordinal);
            int iExit = script.IndexOf(" echo %ERRORLEVEL%", StringComparison.Ordinal);
            int iBack = script.IndexOf("\"" + forgeExe + "\" --root \"" + root + "\" --after-update 638700000000000000", StringComparison.Ordinal);
            Check(() => iWait > 0 && iRoll > iWait && iRun > iRoll && iExit > iRun && iBack > iExit
                && script.Contains(">\"" + Path.Combine(root, UpdaterRun.ExitFile) + "\" echo") && !script.Contains("not-a-backup"),
                "#287 updater script: wait for Mod Forge to close, undo the stuck journal, run the updater, keep its exit code, reopen Mod Forge");

            long since = DateTime.UtcNow.Ticks;
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile),
                "{\"ok\": true, \"version\": \"2.0.16\", \"changed\": 25, \"from\": \"2.0.15\", \"backup\": \"" + done + "\"}");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ExitFile), "0\r\n");
            var outcome = UpdaterRun.Read(root, since, int.MinValue);
            string msg = UpdaterRun.Describe(outcome, "2.0.16");
            Check(() => outcome.Known && outcome.Ok && outcome.Changed == 25 && outcome.ExitCode == 0 && outcome.InstalledVersion == "2.0.16"
                && msg.Contains("updated 25 files to v2.0.16") && msg.Contains("still waiting") && !File.Exists(Path.Combine(root, UpdaterRun.ExitFile)),
                "#287 updater result file is read and described for the activity log");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile),
                "{\"ok\": false, \"error\": \"[WinError 5] Access is denied: Nioh3ModForge.exe\"}");
            msg = UpdaterRun.Describe(UpdaterRun.Read(root, since, 1), "2.0.16");
            Check(() => msg.StartsWith("Nioh3Updater.exe stopped: [WinError 5] Access is denied", StringComparison.Ordinal), "#287 a failed updater run is logged with its error");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile), "{\"ok\": true, \"version\": \"2.0.15\", \"changed\": 0}");
            msg = UpdaterRun.Describe(UpdaterRun.Read(root, since, 0), "2.0.17");
            Check(() => msg.Contains("changed no files") && msg.Contains("does not list v2.0.17 yet"), "#287 a stale update server (cached manifest) is named, not reported as an update");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile), "{\"ok\": true, \"version\": null, \"changed\": 0, \"no_list\": true, \"message\": \"" + UpdaterRun.NoListText + "\"}");
            msg = UpdaterRun.Describe(UpdaterRun.Read(root, since, 0), null);
            Check(() => msg.StartsWith(UpdaterRun.NoListText, StringComparison.Ordinal) && !msg.Contains("up to date") && !msg.Contains("Nioh3Updater.exe"), "no update list online: Mod Forge says the updater's own words");
            File.SetLastWriteTimeUtc(Path.Combine(root, UpdaterRun.ResultFile), DateTime.UtcNow.AddHours(-1));
            var oldOnly = UpdaterRun.Read(root, since, 1);  // a shipped updater writes no result file: the exit code is used
            Check(() => oldOnly.Known && !oldOnly.Ok && oldOnly.ExitCode == 1 && UpdaterRun.Describe(oldOnly, null).Contains("(exit 1)"),
                "#287 an old result file is ignored and a shipped updater's exit code still gives a result");
        }

        // #292: only a live Nioh3.exe counts as running; a stale reload event alone must not block updates.
        static void RunningPidTests(string temp) {
            var G = new Func<int, string, string, bool, LiveBridge.GameProcInfo>((pid, name, exe, exited) =>
                new LiveBridge.GameProcInfo { Pid = pid, Name = name, ExePath = exe, Exited = exited });
            int[] found = LiveBridge.FilterGamePids(new[] {
                G(10, "Nioh3", @"C:\Games\Nioh3\Nioh3.exe", false),
                G(11, "nioh3", @"Z:\home\u\Nioh3\NIOH3.EXE", false),
                G(12, "Nioh3", "/home/deck/Nioh3/Nioh3.exe", false),
                G(13, "Nioh3", null, false),                              // image not readable: trust the name
                G(20, "Nioh3", @"C:\Games\Nioh3\Nioh3.exe", true),     // exited
                G(21, "Nioh3", @"C:\Tools\Nioh3Launcher.exe", false),   // different image
                G(22, "Nioh3ModForge", @"C:\Games\Nioh3\Nioh3ModForge.exe", false),
                G(23, "Nioh3", @"C:\Games\Nioh3\Nioh3.exe", false),    // ourselves
                G(0, "Nioh3", null, false), null }, 23);
            Check(() => string.Join(",", found) == "10,11,12,13", "game PID filter keeps live Nioh3.exe only (#292): " + string.Join(",", found));
            Check(() => LiveBridge.DescribePids(new[] { 7 }) == "PID 7" && LiveBridge.DescribePids(new[] { 7, 9 }) == "PIDs 7, 9",
                "game PID description reads PID n / PIDs a, b");

            var prevRun = LiveBridge.GameRunningOverride;
            var prevPids = LiveBridge.GamePidsOverride;
            var prevKill = LiveBridge.KillOverride;
            var prevEvt = LiveBridge.EventNameOverride;
            var alive = new List<int>();
            var killed = new List<int>();
            string staleName = "Local\\Nioh3Selftest_Stale_" + Guid.NewGuid().ToString("N");
            var prevGame = ForgePlatform.Game;
            using (var stale = ForgePath.Windows ? new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, staleName) : null) {
                try {
                    LiveBridge.GameRunningOverride = null;
                    LiveBridge.EventNameOverride = staleName;
                    LiveBridge.GamePidsOverride = () => alive.ToArray();
                    LiveBridge.KillOverride = pid => { killed.Add(pid); alive.Remove(pid); };
                    // Linux has no reload event at all: there the game counts as listening when its process is there
                    if (!ForgePath.Windows) ForgePlatform.Game = new LinuxGameProcess(Path.Combine(temp, "no-processes"));
                    Check(() => LiveBridge.IsLiveEventListening() == ForgePath.Windows && ForgePlatform.Game.HasSignal == ForgePath.Windows && !LiveBridge.IsGameRunning() && !LiveBridge.IsGameRunning(true)
                        && LiveBridge.GetGamePids().Length == 0,
                        ForgePath.Windows ? "stale reload event with no Nioh3.exe process is not 'running' (#292)" : "Linux has no reload event, and without a Nioh3.exe process the game is not 'running' (#292)");
                    alive.AddRange(new[] { 4242, 4243 });
                    Check(() => LiveBridge.IsGameRunning() && string.Join(",", LiveBridge.GetGamePids()) == "4242,4243",
                        "GetGamePids returns the Nioh3 PIDs and IsGameRunning follows them");
                    Check(() => LiveBridge.RunningBlockMessage("updating mod files").Contains("PIDs 4242, 4243"),
                        "blocked update message names the Nioh 3 PIDs");

                    alive.Add(88);
                    Check(() => LiveBridge.EndGame(new[] { 99 }, 0, null).Length == 0 && !killed.Contains(99) && !killed.Contains(88),
                        "EndGame never touches PIDs the detector did not return");
                } finally {
                    LiveBridge.GameRunningOverride = prevRun;
                    LiveBridge.GamePidsOverride = prevPids;
                    LiveBridge.KillOverride = prevKill;
                    LiveBridge.EventNameOverride = prevEvt;
                    ForgePlatform.Game = prevGame;
                }
            }
        }
    }
}
