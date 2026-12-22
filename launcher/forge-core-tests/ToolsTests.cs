using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace Shrine {
    // Presets, the health check, the support zip, launching without mods, save copies and the check for updates.
    static partial class Verify {
        static void ToolsAndQolTests(string temp) {
            string folder = Path.Combine(temp, "tools-qol");
            string fakeSave = Path.Combine(temp, "fake-save");
            string fakeSnapStore = Path.Combine(temp, "fake-snaps");
            Directory.CreateDirectory(Path.Combine(folder, "Common"));
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(fakeSave, "123456"));

            WriteFakePe(Path.Combine(folder, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-Bytes"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI-BYTES"));
            File.WriteAllBytes(Path.Combine(folder, "Common", "Core.dll"), Encoding.ASCII.GetBytes("CORE-DLL"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllText(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"),
                "[ExtraPerf]\r\nPreset = 2\r\n[Overlay]\r\nFpsCounter = 1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.log"),
                "Nioh3EngineFix 1.9.24 loaded from " + Home + "SecretPlayer\\Nioh3\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN"), new byte[4096]);

            SaveSnapshotStore.SaveRootOverride = fakeSave;
            SaveSnapshotStore.StoreRootOverride = fakeSnapStore;
            LiveBridge.GameRunningOverride = () => false;
            try {
                var lib = new Library(folder);
                var settings = new SettingsStore(folder);
                var kb = new KeybindStore(folder);
                kb.Reload(lib, settings);

                // 1. Profiles: apply Handheld 60 & Performance Only + save/export/import custom JSON
                var handheld = ProfileStore.GetBuiltInProfiles().First(p => p.Id == "builtin:handheld60");
                var pRes = ProfileStore.Apply(handheld, lib, settings);
                Check(() => pRes.SettingsWritten >= 4 && IniFile.Read(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"))["ExtraPerf"]["Preset"] == "8",
                    "Handheld 60 profile writes ExtraPerf Preset=8 cleanly");

                var perfOnly = ProfileStore.GetBuiltInProfiles().First(p => p.Id == "builtin:perfonly");
                ProfileStore.Apply(perfOnly, lib, settings);
                Check(() => !lib.Read().First(m => m.ModuleKey == "BossRematch").Enabled && lib.Read().First(m => m.ModuleKey == "EngineFix").Enabled,
                    "Performance Only profile disables gameplay modules while keeping EngineFix on");

                var custom = ProfileStore.SnapshotCurrent("My Custom Lab", lib, settings);
                ProfileStore.SaveCustom(folder, custom);
                string exportPath = Path.Combine(temp, "exported-profile.json");
                ProfileStore.ExportToFile(custom, exportPath);
                var reimported = ProfileStore.ImportFromFile(folder, exportPath);
                Check(() => reimported.Name == "My Custom Lab" && ProfileStore.ListAll(folder).Any(p => p.Name == "My Custom Lab"),
                    "custom profiles save, export to JSON, and re-import cleanly");

                // 2. ActivityLog + HealthCheck (DLC2 PE detect) + Support Zip (username scrubbing + activity log) + Issue Markdown
                ActivityLog.Record(folder, "MOD_TOGGLE", "Testing " + Home + "SecretPlayer\\Nioh3 toggle");
                var health = DiagnosticsBundle.RunHealthCheck(folder, lib, kb);
                Check(() => health.DetectedPatch == "DLC2 (v3.00.01)" && health.ErrorCount == 0,
                    "HealthCheck detects DLC2 (v3.00.01) from PE TimeDateStamp with 0 errors");

                string zipOut = Path.Combine(temp, "support-test.zip");
                var bundle = DiagnosticsBundle.CreateSupportZip(folder, lib, kb, zipOut);
                bool hasHealth = false, hasAct = false, leakedUser = false;
                using (var z = ZipFile.OpenRead(zipOut)) {
                    foreach (var entry in z.Entries) {
                        if (entry.FullName == "health-report.txt") hasHealth = true;
                        if (entry.FullName == "shrine-activity.log") hasAct = true;
                        using (var sr = new StreamReader(entry.Open(), Encoding.UTF8)) {
                            string content = sr.ReadToEnd();
                            if (content.IndexOf("SecretPlayer", StringComparison.OrdinalIgnoreCase) >= 0) leakedUser = true;
                        }
                    }
                }
                string issueMd = DiagnosticsBundle.BuildIssueMarkdown(folder, lib, kb, "support-test.zip");
                Check(() => bundle.FilesIncluded >= 3 && hasHealth && hasAct && !leakedUser
                    && issueMd.Contains("DLC2 (v3.00.01)") && issueMd.Contains("MOD_TOGGLE") && !issueMd.Contains("SecretPlayer"),
                    "Support Zip & Report Issue bundle health report + activity log and scrub usernames");

                // 3. Reversible Launch Vanilla + Restore Mods with SHA256 verification
                string dinputHash = Hash(Path.Combine(folder, "dinput8.dll"));
                string engHash = Hash(Path.Combine(folder, "Nioh3Engine.asi"));
                var van = VanillaLaunch.EnterVanillaMode(folder);
                Check(() => van.IsVanilla && VanillaLaunch.IsVanillaMode(folder)
                    && !File.Exists(Path.Combine(folder, "dinput8.dll"))
                    && File.Exists(Path.Combine(folder, "dinput8.dll" + VanillaLaunch.ParkedSuffix)),
                    "EnterVanillaMode sidelines loader files with SHA256 journal");
                var rest = VanillaLaunch.RestoreMods(folder);
                Check(() => !rest.IsVanilla && !VanillaLaunch.IsVanillaMode(folder)
                    && Hash(Path.Combine(folder, "dinput8.dll")) == dinputHash
                    && Hash(Path.Combine(folder, "Nioh3Engine.asi")) == engHash,
                    "RestoreMods returns exact byte-for-byte loader files and cleans journal");

                // 4. Named Save Snapshots + size-drop warning + auto-backup before restore
                var s1 = SaveSnapshotStore.Create("Pre-DLC2");
                Check(() => s1.Snapshot != null && !s1.SizeDropWarning && s1.Snapshot.FileCount == 1,
                    "SaveSnapshot creates labeled backup cleanly");
                // Shrink save >25% to verify size-drop guardrail
                File.WriteAllBytes(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN"), new byte[512]);
                var s2 = SaveSnapshotStore.Create("Shrunk Save");
                Check(() => s2.SizeDropWarning, "SaveSnapshot flags >25% save-size drop warning");
                SaveSnapshotStore.Restore(s1.Snapshot);
                Check(() => new FileInfo(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN")).Length == 4096
                    && SaveSnapshotStore.List().Any(x => x.Label == "Auto-backup before restore"),
                    "SaveSnapshot restore recovers original bytes and creates automatic safety backup first");

                string fakeLib = Path.Combine(temp, "savelib-fake");
                string fakeSlotData = Path.Combine(fakeLib, "slots", "BossLab", "data", "Savedata", "123456");
                Directory.CreateDirectory(fakeSlotData);
                File.WriteAllBytes(Path.Combine(fakeSlotData, "SAVEDATA00.BIN"), Enumerable.Repeat((byte)0x5A, 2048).ToArray());
                using (var sha = System.Security.Cryptography.SHA256.Create())
                    File.WriteAllText(Path.Combine(fakeLib, "slots", "BossLab", "manifest.json"), "{\"account\": \"123456\", \"tree\": {\"files\": {\"Savedata/123456/SAVEDATA00.BIN\": {\"size\": 2048, \"sha256\": \""
                        + BitConverter.ToString(sha.ComputeHash(File.ReadAllBytes(Path.Combine(fakeSlotData, "SAVEDATA00.BIN")))).Replace("-", "").ToLowerInvariant() + "\"}}, \"dirs\": [\"Savedata\", \"Savedata/123456\"]}}");
                File.WriteAllText(Path.Combine(fakeLib, "active.txt"), "BossLab", new UTF8Encoding(false));
                SaveSnapshotStore.LibraryRootOverride = fakeLib;

                var liveSum = SaveSnapshotStore.InspectLiveSaves();
                Check(() => liveSum.Exists && liveSum.TotalFiles == 1 && liveSum.Slots.Count == 1,
                    "SaveSnapshotStore.InspectLiveSaves discovers live Nioh 3 save slots");
                var libSlots = SaveSnapshotStore.ListInGameLibrarySlots();
                Check(() => libSlots.Count == 1 && libSlots[0].Name == "BossLab" && libSlots[0].IsActive,
                    "SaveSnapshotStore.ListInGameLibrarySlots reads shared in-game Save Manager library");
                string expZip = Path.Combine(temp, "snap-export.zip");
                SaveSnapshotStore.ExportZip(s1.Snapshot, expZip);
                Check(() => File.Exists(expZip) && new FileInfo(expZip).Length > 100,
                    "SaveSnapshotStore.ExportZip writes portable zip backup");
                SaveSnapshotStore.RestoreInGameLibrarySlot(libSlots[0]);
                Check(() => new FileInfo(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN")).Length == 2048
                    && SaveSnapshotStore.List().Any(x => x.Label.Contains("BossLab")),
                    "RestoreInGameLibrarySlot switches live saves and creates automatic safety backup first");
                SaveSnapshotStore.Delete(s2.Snapshot);
                Check(() => !SaveSnapshotStore.List().Any(x => x.Id == s2.Snapshot.Id),
                    "SaveSnapshotStore.Delete removes backup snapshot without touching live saves");

                // 5. Offline UpdateChecker + Tools & Saves tab UI + PNG capture
                UpdateChecker.FetchJsonOverride = () =>
                    "{\"tag_name\":\"v1.9.26\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v1.9.26\",\"body\":\"- Fixed frame pacing\\n- Added Shrine Tools tab\"}";
                var upd = UpdateChecker.Check(folder);
                Check(() => upd != null && upd.UpdateAvailable && upd.LatestVersion == "1.9.26" && upd.Highlights.Count == 2,
                    "UpdateChecker detects newer semver release and parses changelog highlights offline");

                AtWindow("tools", temp, folder);
            } finally {
                SaveSnapshotStore.SaveRootOverride = null;
                SaveSnapshotStore.StoreRootOverride = null;
                SaveSnapshotStore.LibraryRootOverride = null;
                UpdateChecker.FetchJsonOverride = null;
                LiveBridge.GameRunningOverride = null;
            }
        }
    }
}
