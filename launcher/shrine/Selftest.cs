using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace Shrine {
    static class Verify {
        // Folders of made-up players, joined when the test runs: written out, they would sit in the shipped exe like a real one.
        static readonly string Home = "C:\\Users\\", HomeD = "D:\\Users\\";
        static int fails;
        static string shotDir;  // where the proof pictures go (the --shot file's folder)
        static readonly List<string> lines = new List<string>();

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
                Files(temp);
                if (fails == 0) Layout2Tests(temp);
                if (fails == 0) SettingsTests(temp);
                if (fails == 0) Ui(temp, shot);
                if (fails == 0) Layout2Ui(temp);
                if (fails == 0) SettingsUiTests(temp, shot);
                if (fails == 0) KeybindsTests(temp);
                if (fails == 0) KeybindsUiTests(temp, shot);
                if (fails == 0) WarningClickTests(temp);
                if (fails == 0) ToolsAndQolTests(temp, shot);
                if (fails == 0) ForgeFoldersTests(temp);
                if (fails == 0) EngineLayoutTests(temp);
                if (fails == 0) CancelModScalingTests(temp);
                if (fails == 0) ThirdPartySettingsTests(temp);
                if (fails == 0) SkillModVersionedFileTests(temp);
                if (fails == 0) ForgePrefsAndAutoFixTests(temp);
                if (fails == 0) LaunchWithTests(temp);
                if (fails == 0) ScenarioBCoexistenceTests(temp);
                if (fails == 0) ManifestFeatureArchitectureTests(temp);
                if (fails == 0) B5ForgeCatalogTests(temp);
                if (fails == 0) SplitModuleTests(temp);
                if (fails == 0) FixWindow(temp, shot);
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

        static int PassCount() {
            return lines.Count(line => line.StartsWith("PASS ", StringComparison.Ordinal));
        }

        static void Note(string text) { lines.Add(text); Console.WriteLine(text); }
        static void Pass(string name) { Note("PASS " + name); }
        static void Fail(string name) { fails++; Note("FAIL " + name); }
        static void Check(bool cond, string name) { if (cond) Pass(name); else Fail(name); }

        // ---- Audit batch B5: one catalog, shipped Reset defaults, Training settings, fresh toggles, live signal + labels ----
        static string FindRepoFile(string rel) {
            foreach (string start in new[] { Path.GetDirectoryName(typeof(Verify).Assembly.Location), Environment.CurrentDirectory }) {
                string dir = start;
                for (int i = 0; i < 6 && !string.IsNullOrEmpty(dir); i++) {
                    string cand = Path.Combine(dir, rel);
                    if (File.Exists(cand)) return cand;
                    dir = Path.GetDirectoryName(dir);
                }
            }
            return null;
        }

        // Settings that left Engine Fix's ini for their own module's: every reader and writer follows the catalog's owner.
        static void SplitModuleTests(string temp) {
            string dir = Path.Combine(temp, "split-modules");
            Action<string, string> file = (rel, text) => {
                string p = Path.Combine(dir, rel.Replace('/', '\\'));
                Directory.CreateDirectory(Path.GetDirectoryName(p));
                File.WriteAllText(p, text, new UTF8Encoding(false));
            };
            file("Nioh3.exe", "MZ");
            file("Nioh3Engine.asi", "ENGINE-ASI");
            foreach (string n in new[] { "EngineFix", "Streaming", "FramePacing", "Diagnostics", "FpsShaders", "Outfits", "Training", "CamKi", "BossRematch" }) {
                var m = ModCatalog.ShippedFind(n);
                file(m.Dir + "/" + m.Dll, "DLL " + n);
                file(m.Dir + "/manifest.ini", "[Mod]\r\nName=" + n + "\r\nDll=" + m.Dll + "\r\n");
            }
            const string ef = "Performance/EngineFix/Nioh3EngineFix.ini", st = "Performance/Streaming/Nioh3Streaming.ini";
            Func<string, string, string, string> disk = (path, sec, key) => {
                Dictionary<string, string> keys; string v;
                return IniFile.Read(Path.Combine(dir, path.Replace('/', '\\'))).TryGetValue(sec, out keys) && keys.TryGetValue(key, out v) ? v : null;
            };
            LiveBridge.GameRunningOverride = () => false;
            try {
                var lib = new Library(dir);
                var store = new SettingsStore(dir);
                Func<string, SettingItem> row = id => store.Categories.SelectMany(c => c.Items).First(i => i.Id == id);

                var rc = row("Nioh3EngineFix:Patches.RC");
                string other = rc.DefaultValue == "0" ? "1" : "0";
                store.SetValue(rc, other);
                var snap = ProfileStore.SnapshotCurrent("Split", lib, store);
                Check(snap.Settings.Any(s => s.ModBase == "Nioh3Streaming" && s.Key == "RC" && s.Value == other) && !snap.Settings.Any(s => s.ModBase == "Nioh3EngineFix" && s.Key == "RC"),
                    "a saved profile names the module that owns a setting");
                file(st, "");
                var old = new ModProfile { Name = "Old" };  // saved before the split
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "Patches", Key = "RC", Value = other });
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "General", Key = "AiStepTime", Value = "7" });
                ProfileStore.Apply(old, lib, store);
                Check(disk(st, "Patches", "RC") == other && disk(ef, "Patches", "RC") == null && disk("Performance/FramePacing/Nioh3FramePacing.ini", "General", "AiStepTime") == "7",
                    "an older profile's setting is written to the module that owns it now, also a key without a row");

                var page = store.Categories.First(c => c.Items.Any(i => i.Id == rc.Id));
                store.ResetCategory(page);
                Check(disk(st, "Patches", "RC") == rc.DefaultValue && disk(ef, "Patches", "RC") == null, "resetting a page writes each row to its own module's ini");

                var desk = new Desktop(Path.Combine(temp, "split-ui.txt"), dir, false);
                var mods = lib.Read();
                foreach (string n in new[] { "Streaming", "FramePacing", "Diagnostics", "FpsShaders" }) {
                    string id = desk.FindSettingCategoryForMod(mods.First(m => m.ModuleKey == n));
                    Check(id != null && store.Categories.First(c => c.Id == id).Items.Any(i => i.IniPath.EndsWith("Nioh3" + n + ".ini", StringComparison.OrdinalIgnoreCase)),
                        n + "'s card opens the page that has its settings (" + id + ")");
                }
                Check(desk.FindSettingCategoryForMod(mods.First(m => m.ModuleKey == "Outfits")) == null, "Outfits has no settings, so its card has no Settings button");

                var folders = ForgeFolders.Resolve(dir, Path.Combine(temp, "split-ui.txt"));
                Check(new[] { "Streaming", "FramePacing", "Diagnostics", "FpsShaders" }.All(n => folders.Count(l => l.Label == "Performance\\" + n && l.Exists) == 1), "every performance module's folder is listed");

                file(ef, "[Patches]\r\n; a comment\r\nE1 = 1\r\n[Report]\r\nInstallId = 0123456789abcdef0123456789abcdef\r\n");
                file("Mods/Other/Nioh3Other.ini", "[Theirs]\r\nSecret = 1\r\n");
                file("Nioh3Fix.ini", "[Theirs]\r\nSecret = 2\r\n");
                string inis = DiagnosticsBundle.OwnInisActive(dir);
                Check(inis.StartsWith("-- ", StringComparison.Ordinal) && inis.IndexOf("Nioh3EngineFix.ini", StringComparison.Ordinal) < inis.IndexOf("Nioh3Streaming.ini", StringComparison.Ordinal)
                    && inis.Contains("AiStepTime") && !inis.Contains("a comment") && !inis.Contains("0123456789abcdef") && !inis.Contains("Secret"),
                    "the emergency report has the settings of all our modules, no secrets, and none of another author's");

                // the mod menu with an ini of its own: a catalog that says so is all it takes
                string json;
                using (var s = typeof(SettingsStore).Assembly.GetManifestResourceStream("Shrine.catalog.json"))
                using (var r = new StreamReader(s, Encoding.UTF8)) json = r.ReadToEnd();
                var ser = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 };
                var cat = (Dictionary<string, object>)ser.DeserializeObject(json);
                var efCat = (Dictionary<string, object>)cat["Nioh3EngineFix"];
                foreach (Dictionary<string, object> r in (object[])efCat["settings"])
                    if ((string)r["section"] == "Overlay" || ((string)r["section"] == "Menu" && (string)r["key"] != "FrameGenToggle" && (string)r["key"] != "PauseHintFlags")) r["owner"] = "Menu";
                ((Dictionary<string, object>)efCat["ownerIniOnly"])["Menu"] = new object[] { "Update.LaunchModForge" };
                file("Common/catalog.json", ser.Serialize(cat));
                file(ef, "[Menu]\r\nKey = F7\r\nFrameGenToggle = 120\r\n[Overlay]\r\nFpsCounter = 0\r\n[Update]\r\nLaunchModForge = 0\r\n");
                store.Reload();
                string menuIni = store.IniOf("Nioh3EngineFix", "Menu", "Key");
                string menuRel = EngineLayout.Rel(dir, menuIni);
                Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
                File.WriteAllText(Path.ChangeExtension(menuIni, ".dll"), "MENU");
                Check(Path.GetFileName(menuIni) == "Nioh3Menu.ini" && row("Nioh3EngineFix:Overlay.FpsCounter").IniPath == menuIni
                    && row("Nioh3EngineFix:Overlay.FpsCounter").Value != "0", "the menu's rows are in Nioh3Menu.ini; an old value in Engine Fix's ini is not shown");
                Check(EngineLayout.Rel(dir, store.IniOf("Nioh3EngineFix", "Menu", "PauseHintFlags")).Replace('\\', '/') == "Mods/Tools/GameState/Nioh3GameState.ini",
                    "PauseHintFlags is in the GameState tool's own ini");
                var kb = new KeybindStore(dir);
                kb.Reload(lib, store);
                Func<string, KeybindEntry> key = k => kb.Entries.First(e => e.Id == "EngineFix:Menu." + k);
                Check(key("Key").IniPath == menuIni && key("Key").RawValue == "F10" && key("Key").IsModEnabled && key("HoldButton").IniPath == menuIni && key("KeyTripleTap").IniPath == menuIni
                    && key("FrameGenToggle").RawValue == "120" && key("FrameGenToggle").ModKey == "EngineFix", "hotkeys follow the menu to its ini; the frame generation key stays with Engine Fix");
                kb.RebindKeyboard(key("Key"), 0x77, false, false, false);
                ProfileStore.Apply(ProfileStore.GetBuiltInProfiles().First(p => p.Id == "builtin:handheld60"), lib, store);
                LaunchGuard.SyncGameLaunchSetting(dir, true, null);
                Check(disk(menuRel, "Menu", "Key") == "F8" && disk(menuRel, "Overlay", "FrameTime") == "1" && disk(menuRel, "Update", "LaunchModForge") == "1"
                    && disk(ef, "Menu", "Key") == "F7" && disk(ef, "Overlay", "FpsCounter") == "0" && disk(ef, "Update", "LaunchModForge") == "0" && disk(ef, "ExtraPerf", "Preset") == "8"
                    && LaunchGuard.ReadGameLaunchSetting(dir, false), "hotkeys, profiles and the launch switch write Nioh3Menu.ini, and Engine Fix's keys stay in its own");
                LiveBridge.GameRunningOverride = () => true;
                var live = store.Categories.SelectMany(c => c.Items).First(i => i.Section == "Overlay" && i.Apply == ApplyMode.Live && i.Kind == SettingKind.Toggle);
                store.SetValue(live, live.Value == "0" ? "1" : "0");
                Check(File.Exists(Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile)) && !File.Exists(Path.Combine(dir, "Performance", "EngineFix", LiveBridge.ReloadTriggerFile)),
                    "a live menu setting puts the reload signal beside Nioh3Menu.ini");
            } finally { LiveBridge.GameRunningOverride = null; }
        }

        static void B5ForgeCatalogTests(string temp) {
            // M4: the embedded catalog is the game's catalog, byte for byte, with the rows the old copy lacked
            byte[] embedded;
            using (var s = typeof(SettingsStore).Assembly.GetManifestResourceStream("Shrine.catalog.json"))
            using (var ms = new MemoryStream()) { s.CopyTo(ms); embedded = ms.ToArray(); }
            string gameCatalog = FindRepoFile(Path.Combine("mod", "settings", "catalog.json"));
            if (gameCatalog != null)
                Check(embedded.SequenceEqual(File.ReadAllBytes(gameCatalog)), "B5 M4: embedded catalog.json = mod/settings/catalog.json byte for byte");
            else
                Note("B5 M4: mod/settings/catalog.json not found next to the build (sparse checkout); byte check skipped");

            string dir = Path.Combine(temp, "b5-catalog");
            string efDir = Path.Combine(dir, "Performance", "EngineFix");
            string trDir = Path.Combine(dir, "Mods", "Training");
            string smDir = Path.Combine(dir, "Mods", "StyleMeter");
            string tpDir = Path.Combine(dir, "Mods", "ThirdPartyThing");
            foreach (string d in new[] { efDir, trDir, smDir, tpDir }) Directory.CreateDirectory(d);
            File.WriteAllBytes(Path.Combine(dir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(dir, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));
            File.WriteAllBytes(Path.Combine(efDir, "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF-DLL"));
            File.WriteAllBytes(Path.Combine(trDir, "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR-DLL"));
            File.WriteAllBytes(Path.Combine(smDir, "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("SM-DLL"));
            File.WriteAllBytes(Path.Combine(tpDir, "ThirdPartyThing.dll"), Encoding.ASCII.GetBytes("TP-DLL"));
            string efIni = Path.Combine(efDir, "Nioh3EngineFix.ini");
            File.WriteAllText(efIni, "[Patches]\r\nE1 = 1\r\nESM1 = 1\r\nPoolConsolidate = 0\r\n[GpuOpt]\r\nBarriers = 0\r\n"
                + "[ExtraPerf]\r\nXPRT = 0\r\nParticleAmount = 50\r\nRenderDistance = 1.00\r\n[Look]\r\nFilter = 3\r\n", new UTF8Encoding(false));
            // a Particle Reducer that points at XPRT (mod/Nioh3EngineFix/manifest.ini) plus a plain feature
            File.WriteAllText(Path.Combine(efDir, "manifest.ini"),
                "[Mod]\r\nName=EngineFix\r\nDll=Nioh3EngineFix.dll\r\nIni=Nioh3EngineFix.ini\r\nIniIn=mod\r\n"
                + "[Feature]\r\nId=ParticleAmount\r\nDisplayName=Particle Reducer\r\nSection=ExtraPerf\r\nKey=XPRT\r\nDefault=0\r\nOnValue=2\r\nOffValue=0\r\nLive=1\r\n"
                + "[Feature]\r\nId=HideGameHud\r\nDisplayName=Clean HUD\r\nSection=Menu\r\nKey=HideGameHud\r\nDefault=0\r\nLive=1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(trDir, "Nioh3Training.ini"),
                "[Practice]\r\n; infinite Ki\r\nPlayerInfiniteKi=0\r\nBossHotkeys=1\r\n[Summon]\r\nTokoyamiLog=0\r\nSummonDistance=300\r\n"
                + "[StyleMeter]\r\nStyleMeter=0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(smDir, "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDll=Nioh3StyleMeter.dll\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpDir, "manifest.ini"),
                "[Mod]\r\nName=ThirdPartyThing\r\nDll=ThirdPartyThing.dll\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Thing on\r\nSection=Thing\r\nKey=On\r\nDefault=0\r\n", new UTF8Encoding(false));

            var prevRunning = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var store = new SettingsStore(dir);
                Func<string, SettingItem> item = id => store.Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.Id == id);
                foreach (string id in new[] { "General.AiClock120", "Patches.OBJN", "ExtraPerf.ParticleVisibility", "ExtraPerf.ParticleSize",
                                              "ExtraPerf.ParticleLive", "Debug.AssetLog" })
                    Check(item("Nioh3EngineFix:" + id) != null, "B5 M4: Settings shows " + id + " (missing from the old Forge catalog)");
                var pam = item("Nioh3EngineFix:ExtraPerf.ParticleAmount");
                Check(pam != null && string.Join("|", pam.Choices.Select(c => c.Raw).ToArray()) == "100|75|50|25|10",
                    "B5 M4: ParticleAmount offers the game's 100|75|50|25|10");

                // M2: Reset writes the shipped values, and PoolConsolidate has no "-1 auto" (GH #269)
                var e1 = item("Nioh3EngineFix:Patches.E1");
                var esm1 = item("Nioh3EngineFix:Patches.ESM1");
                var pool = item("Nioh3EngineFix:Patches.PoolConsolidate");
                var barriers = item("Nioh3EngineFix:GpuOpt.Barriers");
                Check(e1 != null && e1.DefaultValue == "1" && esm1 != null && esm1.DefaultValue == "1",
                    "B5 M2: E1 / ESM1 reset to the shipped 1 (not the code default 0)");
                Check(pool != null && pool.DefaultValue == "0" && pool.Kind == SettingKind.Toggle,  // choices 0|1 = an on/off switch
                    "B5 M2: PoolConsolidate defaults to 0 with choices 0|1 (GH #269)");
                Check(barriers != null && barriers.DefaultValue == "0",
                    "B5 M2: Barriers resets to 0, what the PerfDefaultV migration leaves after the first boot");
                File.WriteAllText(efIni, File.ReadAllText(efIni).Replace("E1 = 1", "E1 = 0"), new UTF8Encoding(false));
                store.ResetItem(e1);
                Check(IniFile.Read(efIni)["Patches"]["E1"] == "1", "B5 M2: Reset of E1 writes 1 to the ini");
                var patchesCat = store.Categories.First(c => c.Items.Contains(e1));
                store.ResetCategory(patchesCat);
                Check(IniFile.Read(efIni)["Patches"]["E1"] == "1" && IniFile.Read(efIni)["Patches"]["ESM1"] == "1",
                    "B5 M2: Reset section keeps E1 / ESM1 on");

                // M27: the Pass 5 ExtraPerf rows are live and signal the engine
                foreach (string k in new[] { "RenderDistance", "ParticleAmount", "ParticleVisibility", "ParticleSize", "SkipRenewFilter" }) {
                    var it = item("Nioh3EngineFix:ExtraPerf." + k);
                    Check(it != null && it.Apply == ApplyMode.Live && it.NeedsEngineSignal,
                        "B5 M27: ExtraPerf." + k + " is live and signals the engine");
                }
                Check(item("Nioh3EngineFix:ExtraPerf.RenderDistance").Help.IndexOf("restart", StringComparison.OrdinalIgnoreCase) < 0,
                    "B5 M27: the live RenderDistance row no longer says restart");
                Check(item("Nioh3EngineFix:ExtraPerf.ParticleLive").Apply == ApplyMode.NextLaunch,
                    "B5 M27: ParticleLive (a boot hook) stays next launch");
                string trig = Path.Combine(efDir, LiveBridge.ReloadTriggerFile);
                if (File.Exists(trig)) File.Delete(trig);
                LiveBridge.GameRunningOverride = () => true;
                var rdOut = store.SetValue(item("Nioh3EngineFix:ExtraPerf.RenderDistance"), "0.80");
                Check(rdOut.AppliedLive && File.Exists(trig), "B5 M27: a RenderDistance edit while the game runs writes the reload trigger");
                LiveBridge.GameRunningOverride = () => false;

                // M5: Training's own sections show although manifests point at Nioh3Training.ini; manifest keys are not repeated
                var trainCats = store.Categories.Where(c => c.Group == "Training").ToList();
                Check(trainCats.Any(c => c.Id == "Training:Practice") && trainCats.Any(c => c.Id == "Training:Summon"),
                    "B5 M5: Training settings categories show with Training-hosted manifests installed");
                Check(!trainCats.SelectMany(c => c.Items).Any(i => i.Section == "StyleMeter" && i.Key == "StyleMeter")
                    && store.Categories.SelectMany(c => c.Items).Count(i => i.Section == "StyleMeter" && i.Key == "StyleMeter") == 1,
                    "B5 M5: a key a manifest row shows is not repeated in the Training categories");

                // Truthful "Applies live" labels
                var trItems = trainCats.SelectMany(c => c.Items).ToList();
                var pik = trItems.FirstOrDefault(i => i.Key == "PlayerInfiniteKi");
                var hot = trItems.FirstOrDefault(i => i.Key == "BossHotkeys");
                var sumd = trItems.FirstOrDefault(i => i.Key == "SummonDistance");
                Check(pik != null && pik.Apply == ApplyMode.Live && hot != null && hot.Apply == ApplyMode.NextLaunch
                    && sumd != null && sumd.Apply == ApplyMode.NextLaunch && sumd.ApplyNote == "Applies on next launch",
                    "B5 labels: only Training keys the game re-reads (polled [Practice]) say live");
                var smRow = item("Manifest:StyleMeter:StyleMeter.StyleMeter");
                var tpRow = item("Manifest:ThirdPartyThing:Thing.On");
                Check(smRow != null && smRow.Apply == ApplyMode.Live && smRow.ApplyNote.StartsWith("Applies live", StringComparison.Ordinal),
                    "B5 labels: Style Meter's manifest rows (polled) stay live");
                Check(tpRow != null && tpRow.Apply == ApplyMode.NextLaunch && tpRow.ApplyNote == "Applies on next launch",
                    "B5 labels: a third-party manifest row is not labelled live");
                var filt = item("Look:Look.Filter");
                Check(filt != null && filt.Apply == ApplyMode.NextLaunch && filt.ApplyNote == SettingsStore.LookNotArmedNote && !filt.NeedsEngineSignal
                    && filt.IniPath.EndsWith("Nioh3ColorFilters.ini", StringComparison.OrdinalIgnoreCase) && filt.Value == "0",
                    "B5 labels: color filter rows say when they are live while [Look] Live=0; they write Color Filters' own ini (audit #7)");
                var rcRow = item("Nioh3EngineFix:Patches.RC");
                Check(rcRow != null && rcRow.IniPath.EndsWith("Nioh3Streaming.ini", StringComparison.OrdinalIgnoreCase) && !rcRow.NeedsEngineSignal
                    && rcRow.Label == "Repeat-read fix",
                    "audit #1: Streaming's rows (catalog owner) write Nioh3Streaming.ini, keep their label, need no EngineFix signal");
                var kgRow = item("Nioh3BossRematch:Rematch.KeepGearInArenas");
                Check(kgRow != null && kgRow.IniPath.EndsWith("Nioh3Trips.ini", StringComparison.OrdinalIgnoreCase) && !kgRow.NeedsEngineSignal
                    && kgRow.Label == "Keep my items and gear in arenas",
                    "Keep gear in arenas: shown with Boss Matches, written to the Trips tool's own Nioh3Trips.ini");
                var ssRow = item("Nioh3EngineFix:ShaderSwap.Enabled");
                Check(ssRow != null && ssRow.IniPath.EndsWith("Nioh3FpsShaders.ini", StringComparison.OrdinalIgnoreCase) && !ssRow.NeedsEngineSignal
                    && ssRow.Label == "Enable at next launch",
                    "the Shader Optimizer's rows write Nioh3FpsShaders.ini, keep their label, need no EngineFix signal");
                Directory.CreateDirectory(Path.GetDirectoryName(filt.IniPath));
                File.WriteAllText(filt.IniPath, "[Look]\r\nLive = 1\r\n", new UTF8Encoding(false));
                store.Reload();
                Check(item("Look:Look.Filter").Apply == ApplyMode.Live, "B5 labels: color filter rows are live with [Look] Live=1");
                var lib0 = new Library(dir);
                var kb = new KeybindStore(dir);
                kb.Reload(lib0, store);
                var menuKey = kb.Entries.FirstOrDefault(e => e.Id == "EngineFix:Menu.Key");
                Check(menuKey == null || !menuKey.NeedsEngineSignal, "B5 labels: the menu key is not claimed applied live (read once at startup)");

                // M13: Particle Reducer on XPRT; ParticleAmount follows, and a reducing ParticleAmount counts as on
                var lib = new Library(dir);
                var pr = lib.Read().FirstOrDefault(m => m.Name == "Feature/EngineFix/ParticleAmount");
                Check(pr != null && pr.Enabled, "B5 M13: Particle Reducer reads on while the legacy ParticleAmount reduces (XPRT 0, PAM 50)");
                Check(!lib.Toggle(pr), "B5 M13: Particle Reducer off");
                var ef = IniFile.Read(efIni)["ExtraPerf"];
                Check(ef["XPRT"] == "0" && ef["ParticleAmount"] == "100", "B5 M13: off writes XPRT 0 and ParticleAmount 100 (really off)");
                pr = lib.Read().First(m => m.Name == "Feature/EngineFix/ParticleAmount");
                Check(lib.Toggle(pr), "B5 M13: Particle Reducer on");
                ef = IniFile.Read(efIni)["ExtraPerf"];
                Check(ef["XPRT"] == "2" && ef["ParticleAmount"] == "50", "B5 M13: on writes XPRT 2 and ParticleAmount 50");
                string repoManifest = FindRepoFile(Path.Combine("mod", "Nioh3EngineFix", "manifest.ini"));
                if (repoManifest != null) {
                    string mf = File.ReadAllText(repoManifest);
                    int at = mf.IndexOf("Id=ParticleAmount", StringComparison.Ordinal);
                    string block = at >= 0 ? mf.Substring(at, Math.Min(400, mf.Length - at)) : "";
                    Check(block.Contains("Key=XPRT") && block.Contains("OnValue=2") && block.Contains("OffValue=0"),
                        "B5 M13: the shipped EngineFix manifest points Particle Reducer at XPRT");
                }

                // M14: toggles act on the file, not on the list Forge read earlier
                var hud = lib.Read().First(m => m.Name == "Feature/EngineFix/HideGameHud");
                Check(!hud.Enabled, "B5 M14: Clean HUD starts off");
                IniFile.WriteAtomic(dir, efIni, new[] { new IniEdit { Section = "Menu", Key = "HideGameHud", Value = "1" } }); // the game turns it on
                Check(lib.Toggle(hud) && IniFile.Read(efIni)["Menu"]["HideGameHud"] == "1",
                    "B5 M14: a click on a stale Off row (already on in the file) leaves it on, not off");
                var hudStale = new Mod { Name = hud.Name, IsFeature = true, Enabled = false, FeatureIniPath = hud.FeatureIniPath,
                    FeatureSection = "Menu", FeatureKey = "HideGameHud", FeatureOnValue = "1", FeatureOffValue = "0" };
                lib.TogglePack(new[] { hudStale }, true);
                Check(IniFile.Read(efIni)["Menu"]["HideGameHud"] == "1", "B5 M14: a pack switch On with a stale cache keeps it on");
                var trMod = lib.Read().First(m => m.IsModule && m.ModuleKey == "Training");
                Check(trMod.Enabled, "B5 M14: Training module starts on");
                File.WriteAllText(Path.Combine(dir, Library.EngineIni), "[Mods]\r\nTraining=0\r\n", new UTF8Encoding(false)); // off in game
                Check(!lib.Toggle(trMod) && lib.Read().First(m => m.IsModule && m.ModuleKey == "Training").Enabled == false,
                    "B5 M14: a click on a stale On module (already off in [Mods]) leaves it off");
                var trNow = lib.Read().First(m => m.IsModule && m.ModuleKey == "Training");
                Check(lib.Toggle(trNow) && lib.Read().First(m => m.IsModule && m.ModuleKey == "Training").Enabled,
                    "B5 M14: a fresh click still flips the module");

                // M14: Forge re-reads when it gets focus back and an ini changed while it was away
                LiveBridge.GameRunningOverride = () => false;
                var desktop = new Desktop(Path.Combine(temp, "b5-ui.txt"), null, false);
                desktop.Select(dir, false);
                desktop.MarkAway();
                Check(!desktop.RefreshIfChangedWhileAway(), "B5 M14: focus back with nothing changed does not re-read");
                desktop.MarkAway();
                File.WriteAllText(Path.Combine(dir, Library.EngineIni), "[Mods]\r\nTraining=0\r\n", new UTF8Encoding(false));
                File.SetLastWriteTimeUtc(Path.Combine(dir, Library.EngineIni), DateTime.UtcNow.AddSeconds(5));
                Check(desktop.RefreshIfChangedWhileAway(), "B5 M14: focus back after the game changed [Mods] re-reads the list");
                desktop.Window.Close();
            } finally {
                LiveBridge.GameRunningOverride = prevRunning;
            }
        }

        static void WriteLog(string log) {
            if (string.IsNullOrEmpty(log)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(log));
            File.WriteAllLines(log, lines, new UTF8Encoding(false));
        }

        static void Files(string temp) {
            string bare = Path.Combine(temp, "bare");
            Directory.CreateDirectory(bare);
            bool missing = false;
            try { new Library(bare); } catch (IOException) { missing = true; }
            Check(missing, "folder without Nioh3.exe is refused");

            string root = Path.Combine(temp, "game");
            Directory.CreateDirectory(root);
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 1, 2, 3 });
            byte[] keep = Encoding.ASCII.GetBytes("KEEP-EXISTING-ASI-BYTES");
            byte[] notes = Encoding.ASCII.GetBytes("KEEP-NOTES-UNTOUCHED");
            File.WriteAllBytes(Path.Combine(root, "Nioh3EngineFix.asi"), keep);
            File.WriteAllBytes(Path.Combine(root, "readme.txt"), notes);
            string keepHash = Hash(Path.Combine(root, "Nioh3EngineFix.asi"));
            string notesHash = Hash(Path.Combine(root, "readme.txt"));

            var library = new Library(root);
            var listed = library.Read();
            Check(listed.Count == 1 && listed[0].Name == "Nioh3EngineFix.asi" && listed[0].Enabled, "existing asi is listed enabled and text files are ignored");

            string incoming = Path.Combine(temp, "StyleMeter.asi");
            byte[] modBytes = Encoding.ASCII.GetBytes("STYLE-METER-PAYLOAD-v1");
            File.WriteAllBytes(incoming, modBytes);
            string imported = library.Import(incoming);
            Check(imported == "StyleMeter.asi" && File.Exists(incoming), "import keeps the source file");
            Check(File.Exists(Path.Combine(root, "StyleMeter.asi.shrine-off")) && !File.Exists(Path.Combine(root, "StyleMeter.asi")), "import starts disabled");
            Check(Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == Hash(incoming), "parked bytes match the dropped file");
            Check(Hash(Path.Combine(root, "Nioh3EngineFix.asi")) == keepHash && Hash(Path.Combine(root, "readme.txt")) == notesHash, "existing asi and notes stay byte for byte");

            var again = new Library(root).Read().First(mod => mod.Name == "StyleMeter.asi");
            Check(!again.Enabled && !again.Conflict, "a new library instance still sees the mod disabled");
            bool enabled = library.Toggle(again);
            Check(enabled && File.Exists(Path.Combine(root, "StyleMeter.asi")) && !File.Exists(Path.Combine(root, "StyleMeter.asi.shrine-off")), "enable puts the asi back");
            Check(Hash(Path.Combine(root, "StyleMeter.asi")) == Hash(incoming), "enabled bytes match");
            again.Enabled = true;
            bool disabled = library.Toggle(again);
            Check(!disabled && Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == Hash(incoming), "disable parks the same bytes");
            Check(!new Library(root).Read().First(mod => mod.Name == "StyleMeter.asi").Enabled, "disabled state survives a new instance");

            // TASK #197602: NIOH3-Plugin-Loader mods in plugins\ are listed and switched like .asi mods
            string plugDir = Path.Combine(root, "plugins");
            Directory.CreateDirectory(plugDir);
            byte[] plugBytes = Encoding.ASCII.GetBytes("PLUGIN-DLL-BYTES");
            File.WriteAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.dll"), plugBytes);
            File.WriteAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.ini"), notes);
            var plug = new Library(root).Read().FirstOrDefault(mod => mod.Name == "plugins/YokaiMorphRevival.dll");
            Check(plug != null && plug.Enabled && !plug.Conflict, "a plugins\\*.dll mod is listed on");
            Check(new Library(root).Read().All(mod => !mod.Name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)), "plugin ini files are not listed");
            bool plugOn = library.Toggle(plug);
            Check(!plugOn && File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll.shrine-off")) && !File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll")), "turning a plugin off parks it in plugins\\");
            var plugOff = new Library(root).Read().First(mod => mod.Name == "plugins/YokaiMorphRevival.dll");
            Check(!plugOff.Enabled && library.Toggle(plugOff) && File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll")), "turning it on brings the same file back");
            Check(Hash(Path.Combine(plugDir, "YokaiMorphRevival.dll")) == Hash(Path.Combine(plugDir, "YokaiMorphRevival.ini")) == false
                && File.ReadAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.dll")).SequenceEqual(plugBytes), "plugin bytes unchanged after the round trip");
            bool escaped = false;
            try { library.Toggle(new Mod { Name = "plugins/../Nioh3.exe", Enabled = true }); } catch (IOException) { escaped = true; }
            Check(escaped && File.Exists(Path.Combine(root, "Nioh3.exe")), "a plugin name cannot leave the plugins folder");
            Directory.Delete(plugDir, true);

            bool kept = false;
            string before = Hash(Path.Combine(root, "StyleMeter.asi.shrine-off"));
            try { library.Import(incoming); } catch (IOException) { kept = true; }
            Check(kept && Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == before, "reimport refuses and keeps the parked mod");

            string empty = Path.Combine(temp, "Empty.asi");
            File.WriteAllBytes(empty, new byte[0]);
            bool emptyRefused = false;
            try { library.Import(empty); } catch (IOException) { emptyRefused = true; }
            Check(emptyRefused && !File.Exists(Path.Combine(root, "Empty.asi.shrine-off")), "empty file is refused");

            string big = Path.Combine(temp, "Big.asi");
            File.WriteAllBytes(big, Encoding.ASCII.GetBytes("0123456789"));
            bool capped = false;
            try { library.Import(big, 8); } catch (IOException) { capped = true; }
            Check(capped && !File.Exists(Path.Combine(root, "Big.asi")) && !File.Exists(Path.Combine(root, "Big.asi.shrine-off")), "over-limit import writes nothing");

            string text = Path.Combine(temp, "notes.txt");
            File.WriteAllText(text, "nope");
            bool textRefused = false;
            try { library.Import(text); } catch (IOException) { textRefused = true; }
            Check(textRefused, "non-asi import is refused");

            string zipOne = Path.Combine(temp, "one.zip");
            WriteZip(zipOne, new[] { "Folder/CoolMod.asi" }, new[] { Encoding.ASCII.GetBytes("COOL-ONE") });
            library.Import(zipOne);
            Check(File.Exists(Path.Combine(root, "CoolMod.asi.shrine-off")) && !File.Exists(Path.Combine(root, "CoolMod.asi")), "zip entry uses the file name and starts disabled");
            Check(Hash(Path.Combine(root, "CoolMod.asi.shrine-off")) == HashBytes(Encoding.ASCII.GetBytes("COOL-ONE")), "zip payload matches");

            string zipTwo = Path.Combine(temp, "two.zip");
            WriteZip(zipTwo, new[] { "A.asi", "B.asi" }, new[] { new byte[] { 1 }, new byte[] { 2 } });
            int beforeCount = Directory.GetFiles(root).Length;
            bool twoRefused = false;
            try { library.Import(zipTwo); } catch (IOException) { twoRefused = true; }
            Check(twoRefused && Directory.GetFiles(root).Length == beforeCount, "multi-file zip is refused and adds no files");

            string clash = Path.Combine(root, "Duplicate.asi");
            File.WriteAllBytes(clash, new byte[] { 9 });
            File.WriteAllBytes(clash + ".shrine-off", new byte[] { 8 });
            var conflict = library.Read().First(mod => mod.Name == "Duplicate.asi");
            bool clashHeld = false;
            try { library.Toggle(conflict); } catch (IOException) { clashHeld = true; }
            Check(conflict.Conflict && clashHeld && File.Exists(clash) && File.Exists(clash + ".shrine-off"), "conflict is not toggled and both files stay");

            string box = Path.Combine(temp, "drop");
            Directory.CreateDirectory(box);
            File.WriteAllBytes(Path.Combine(box, "FromFolder.asi"), new byte[] { 4, 5 });
            File.WriteAllText(Path.Combine(box, "skip.txt"), "x");
            var expanded = Library.Expand(box);
            Check(expanded.Length == 1 && expanded[0].EndsWith("FromFolder.asi", StringComparison.OrdinalIgnoreCase), "a dropped folder expands to its asi files only");

            TryLink(temp, root);
            Check((conflict.SourceFile ?? "") != (conflict.ClashWith ?? "") && conflict.SourceFile != null && conflict.ClashWith != null, "a clash names both the on and off files");
            string stylePath = Path.Combine(root, "StyleMeter.asi.shrine-off");
            string styleHash = Hash(stylePath);
            var nick = new Names(root);
            nick.Set("StyleMeter.asi", "Night training");
            var style = library.Read().First(mod => mod.Name == "StyleMeter.asi");
            library.Toggle(style);
            style.Enabled = true;
            library.Toggle(style);
            Check(new Names(root).Shown("stylemeter.asi") == "Night training", "a typed name sticks across on and off");
            Check(Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == styleHash, "the typed name does not change the mod bytes");
            Check(!File.Exists(Path.Combine(root, "Night training.asi")), "a typed name does not rename the file");
            nick.Set("StyleMeter.asi", " ");
            Check(new Names(root).Shown("StyleMeter.asi") == "StyleMeter.asi", "a blank name shows the real file name only");
            string savedNames = File.ReadAllText(Path.Combine(root, "shrine-names.json"));
            Check(savedNames.IndexOf("stylemeter", StringComparison.OrdinalIgnoreCase) < 0, "a blank name removes the key");
            nick.Set("StyleMeter.asi", "Night training");
            var reread = new Names(root);  // #197566 search: nickname read back from disk by a fresh store
            Check(reread.Matches("StyleMeter.asi", "NIGHT"), "search finds a mod by its saved nickname, any case");
            Check(reread.Matches("StyleMeter.asi", "stylemeter"), "search finds a nicknamed mod by its real file name");
            Check(reread.Matches("StyleMeter.asi", "night style"), "search words can mix nickname and file name");
            Check(!reread.Matches("StyleMeter.asi", "enginefix"), "search hides a mod that matches neither name");
            Check(reread.Matches("StyleMeter.asi", "  ") && reread.Matches("StyleMeter.asi", ""), "an empty search shows every mod");
            Check(new Names(root).Matches("Plain.asi", "plain") && !new Names(root).Matches("Plain.asi", "night"), "a mod without a nickname matches only its file name");
            nick.Set("StyleMeter.asi", " ");
            ProxyPairs(temp);
            SkillModFix(temp);
            SkillDrop(temp);
            SkillV22Drop(temp);
            AnyFileDrop(temp);
            Check(Hash(Path.Combine(root, "Nioh3EngineFix.asi")) == keepHash && Hash(Path.Combine(root, "readme.txt")) == notesHash, "protected files still match after every file test");
        }

        static void Layout2Tests(string temp) {
            // Without Nioh3Engine.asi, Layout-2 folders are ignored (Layout-1 compatibility)
            string l1 = Path.Combine(temp, "layout1-only");
            Directory.CreateDirectory(Path.Combine(l1, "Mods", "StyleMeter"));
            File.WriteAllBytes(Path.Combine(l1, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(l1, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("STYLE-DLL"));
            Check(new Library(l1).Read().Count == 0, "layout-2 folders are not scanned without Nioh3Engine.asi");

            // Full Layout-2 setup: Mods/, Performance/, UI/, manifests, non-dll folder
            string l2 = Path.Combine(temp, "layout2");
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "StyleMeter"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "CustomMod"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "CamKi"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "EmptyData"));
            Directory.CreateDirectory(Path.Combine(l2, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(l2, "UI", "MiniHud"));
            File.WriteAllBytes(Path.Combine(l2, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(l2, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));

            string styleDll = Path.Combine(l2, "Mods", "StyleMeter", "Nioh3StyleMeter.dll");
            string customDll = Path.Combine(l2, "Mods", "CustomMod", "CustomMod.dll");
            string camDll = Path.Combine(l2, "Mods", "CamKi", "Nioh3CamKiProbe.dll");
            string efDll = Path.Combine(l2, "Performance", "EngineFix", "Nioh3EngineFix.dll");
            string hudDll = Path.Combine(l2, "UI", "MiniHud", "MiniHud.dll");
            File.WriteAllBytes(styleDll, Encoding.ASCII.GetBytes("STYLE-DLL-BYTES"));
            File.WriteAllBytes(customDll, Encoding.ASCII.GetBytes("CUSTOM-DLL-BYTES"));
            File.WriteAllBytes(camDll, Encoding.ASCII.GetBytes("CAMKI-DLL-BYTES"));
            File.WriteAllBytes(efDll, Encoding.ASCII.GetBytes("ENGINEFIX-DLL-BYTES"));
            File.WriteAllBytes(hudDll, Encoding.ASCII.GetBytes("HUD-DLL-BYTES"));
            File.WriteAllText(Path.Combine(l2, "Mods", "EmptyData", "readme.txt"), "data only");
            File.WriteAllText(Path.Combine(l2, "Mods", "StyleMeter", "manifest.ini"),
                "; Style Meter manifest\r\n[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\n\r\n[Row]\r\nLabel=Turn on\r\n",
                new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(l2, "UI", "MiniHud", "manifest.ini"),
                "[Mod]\r\nName=MiniHud\r\nDisplayName=Mini HUD\r\nDll=MiniHud.dll\r\n",
                new UTF8Encoding(false));

            string styleHash = Hash(styleDll);
            string efHash = Hash(efDll);

            var lib = new Library(l2);
            var mods = lib.Read();
            var style = mods.FirstOrDefault(m => m.Name == "Mods/StyleMeter");
            var custom = mods.FirstOrDefault(m => m.Name == "Mods/CustomMod");
            var cam = mods.FirstOrDefault(m => m.Name == "Mods/CamKi");
            var ef = mods.FirstOrDefault(m => m.Name == "Performance/EngineFix");
            var hud = mods.FirstOrDefault(m => m.Name == "UI/MiniHud");
            Check(style != null && style.IsModule && style.ModuleKey == "StyleMeter" && style.DisplayName == "Style Meter" && style.Enabled,
                "layout-2 Mods/<Name> discovers Nioh3<Name>.dll, manifest DisplayName, and defaults enabled");
            Check(custom != null && custom.IsModule && custom.DisplayName == null && custom.Enabled,
                "layout-2 Mods/<Name>/<Name>.dll discovered without manifest");
            Check(cam != null && cam.IsModule && cam.Enabled,
                "layout-2 Mods/<Name> discovers differently named module dll (CamKi)");
            Check(ef != null && ef.IsModule && ef.ModuleKey == "EngineFix" && ef.Enabled,
                "layout-2 Performance/<Name>/*.dll discovered enabled by default");
            Check(hud != null && hud.IsModule && hud.DisplayName == "Mini HUD" && hud.Enabled,
                "layout-2 UI/<Name>/*.dll discovered with manifest DisplayName");
            Check(mods.All(m => !m.Name.Contains("EmptyData")),
                "layout-2 folder without a dll is ignored");

            // Toggling without an existing Nioh3Engine.ini creates it atomically and never moves DLLs
            bool now = lib.Toggle(style);
            string iniPath = Path.Combine(l2, "Nioh3Engine.ini");
            Check(!now && File.Exists(iniPath) && File.ReadAllText(iniPath).Contains("[Mods]") && File.ReadAllText(iniPath).Contains("StyleMeter=0"),
                "toggling a layout-2 module off creates Nioh3Engine.ini [Mods] Key=0");
            Check(File.Exists(styleDll) && !File.Exists(styleDll + Library.Parked) && Hash(styleDll) == styleHash,
                "layout-2 toggle never renames or modifies the module dll");
            Check(!Directory.GetFiles(l2, ".shrine-*.tmp").Any(),
                "atomic INI write leaves no temp files behind");
            Check(!new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter").Enabled,
                "layout-2 disabled state survives a fresh Library instance");

            // Rich existing Nioh3Engine.ini: comments, other sections, inline comments, spacing preserved
            string richIni = "; Top engine comment\r\n[General]\r\nLogLevel=2\r\nStyleMeter=0\r\n\r\n[Mods]\r\n; Keep this comment\r\nEngineFix = 1 ; keep inline\r\nStyleMeter=0\r\n\r\n; Plugins section comment\r\n[Plugins]\r\nStyleMeter=1\r\n";
            File.WriteAllText(iniPath, richIni, new UTF8Encoding(false));
            var richMods = new Library(l2).Read();
            Check(!richMods.First(m => m.Name == "Mods/StyleMeter").Enabled && richMods.First(m => m.Name == "Performance/EngineFix").Enabled,
                "layout-2 reads [Mods] 0/1 with spaces and inline comments");

            // Toggle EngineFix OFF (in-place update preserving spacing + inline comment)
            var efMod = richMods.First(m => m.Name == "Performance/EngineFix");
            Check(!lib.Toggle(efMod), "toggling EngineFix off returns false");
            string afterEf = File.ReadAllText(iniPath);
            Check(afterEf.Contains("EngineFix = 0 ; keep inline"), "in-place INI toggle preserves spacing and inline comment");
            Check(afterEf.Contains("; Top engine comment") && afterEf.Contains("LogLevel=2") && afterEf.Contains("; Keep this comment")
                && afterEf.Contains("; Plugins section comment") && afterEf.Contains("[Plugins]\r\nStyleMeter=1"),
                "in-place INI toggle preserves comments and other sections");
            Check(Hash(efDll) == efHash, "EngineFix dll stays untouched after toggle");

            // Toggle MiniHud OFF (new key inserted inside [Mods], before [Plugins])
            var hudMod = new Library(l2).Read().First(m => m.Name == "UI/MiniHud");
            Check(!lib.Toggle(hudMod), "toggling absent layout-2 module off returns false");
            string afterHud = File.ReadAllText(iniPath);
            int idxMods = afterHud.IndexOf("[Mods]", StringComparison.Ordinal);
            int idxHud = afterHud.IndexOf("MiniHud=0", StringComparison.Ordinal);
            int idxPlugins = afterHud.IndexOf("[Plugins]", StringComparison.Ordinal);
            Check(idxMods >= 0 && idxHud > idxMods && idxHud < idxPlugins,
                "new layout-2 key is inserted inside [Mods] before [Plugins]");

            // Toggle StyleMeter back ON (updates [Mods] only, leaves [General] StyleMeter=0 intact)
            var styleOff = new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter");
            Check(lib.Toggle(styleOff) && new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter").Enabled,
                "toggling layout-2 module back on sets [Mods] Key=1");
            string afterStyleOn = File.ReadAllText(iniPath);
            int idxGen = afterStyleOn.IndexOf("[General]", StringComparison.Ordinal);
            Check(afterStyleOn.Substring(idxGen, idxMods - idxGen).Contains("StyleMeter=0"),
                "toggling [Mods] leaves same-named keys in other sections untouched");

            // UTF-16 LE BOM preservation
            var u16 = new UnicodeEncoding(false, true);
            File.WriteAllText(iniPath, "[General]\r\n; \u6280\u80FD\r\nLogLevel=1\r\n", u16);
            Check(!lib.Toggle(new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter")),
                "toggling appends [Mods] to UTF-16 INI without [Mods]");
            byte[] u16Bytes = File.ReadAllBytes(iniPath);
            Check(u16Bytes.Length >= 2 && u16Bytes[0] == 0xFF && u16Bytes[1] == 0xFE,
                "UTF-16 LE Nioh3Engine.ini keeps its BOM");
            string u16Text = Encoding.Unicode.GetString(u16Bytes, 2, u16Bytes.Length - 2);
            Check(u16Text.Contains("\u6280\u80FD") && u16Text.Contains("[Mods]") && u16Text.Contains("StyleMeter=0"),
                "UTF-16 LE Nioh3Engine.ini keeps Japanese comment and adds [Mods] entry");

            // Invalid module key / path traversal refused
            bool badKey = false;
            try { lib.Toggle(new Mod { Name = "Mods/../Nioh3.exe", Enabled = true }); } catch (IOException) { badKey = true; }
            Check(badKey, "invalid layout-2 module path traversal is refused");

            // Duplicate module key across folders flagged as conflict and refused
            Directory.CreateDirectory(Path.Combine(l2, "Performance", "StyleMeter"));
            File.WriteAllBytes(Path.Combine(l2, "Performance", "StyleMeter", "StyleMeter.dll"), Encoding.ASCII.GetBytes("DUP"));
            var dupMod = new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter");
            bool dupRefused = false;
            try { lib.Toggle(dupMod); } catch (IOException) { dupRefused = true; }
            Check(dupMod.Conflict && dupRefused && !string.IsNullOrEmpty(dupMod.ClashWith),
                "duplicate layout-2 module key is marked conflict and not toggled");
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

        static string SkillGame(string temp, string name) {
            string folder = Path.Combine(temp, "skill-" + name);
            Directory.CreateDirectory(folder);
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            return folder;
        }

        static string SkillPack(string temp, string name, byte[] loader) {
            string pack = Path.Combine(temp, name);
            Directory.CreateDirectory(Path.Combine(pack, "Nioh3SkillMod", "SkillConfig"));
            File.WriteAllBytes(Path.Combine(pack, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILLASI"));
            File.WriteAllBytes(Path.Combine(pack, "dinput8.dll"), loader);
            File.WriteAllText(Path.Combine(pack, "Nioh3SkillMod", "SkillConfig", "keep.txt"), "options");
            return pack;
        }

        static void SkillDrop(string temp) {
            byte[] incoming = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-SKILL");
            byte[] mine = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-MINE");
            byte[] other = Encoding.ASCII.GetBytes("reshade.me");
            string pack = SkillPack(temp, "pack-keep", incoming);

            string keep = SkillGame(temp, "keep");
            File.WriteAllBytes(Path.Combine(keep, "dinput8.dll"), mine);
            string keptHash = Hash(Path.Combine(keep, "dinput8.dll"));
            new Library(keep).ImportSkillPack(pack);
            Check(Hash(Path.Combine(keep, "dinput8.dll")) == keptHash, "an existing ASI loader named dinput8.dll is kept");
            Check(!File.Exists(Path.Combine(keep, "winmm.dll")) && !File.Exists(Path.Combine(keep, "version.dll")), "an existing ASI loader is not copied to another name");
            Check(File.Exists(Path.Combine(keep, "Nioh3SkillMod.asi.shrine-off")) && !File.Exists(Path.Combine(keep, "Nioh3SkillMod.asi")), "the skill asi lands off");
            Check(File.ReadAllText(Path.Combine(keep, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "the skill folder lands next to the exe");

            string move = SkillGame(temp, "move");
            File.WriteAllBytes(Path.Combine(move, "dinput8.dll"), other);
            new Library(move).ImportSkillPack(pack);
            Check(other.SequenceEqual(File.ReadAllBytes(Path.Combine(move, "dinput8.dll"))), "a dinput8.dll that is not an ASI loader is kept");
            Check(incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(move, "winmm.dll"))), "the skill loader moves to winmm.dll");
            Check(!File.Exists(Path.Combine(move, "version.dll")), "winmm.dll is used before version.dll");
            Check(File.ReadAllText(Path.Combine(move, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "the skill folder still lands when the loader moves");

            string version = SkillGame(temp, "version");
            File.WriteAllBytes(Path.Combine(version, "dinput8.dll"), other);
            File.WriteAllBytes(Path.Combine(version, "winmm.dll"), Encoding.ASCII.GetBytes("taken"));
            new Library(version).ImportSkillPack(pack);
            Check(Encoding.ASCII.GetBytes("taken").SequenceEqual(File.ReadAllBytes(Path.Combine(version, "winmm.dll"))), "a taken winmm.dll is kept");
            Check(incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(version, "version.dll"))), "the skill loader moves to version.dll when winmm.dll is taken");
            Check(other.SequenceEqual(File.ReadAllBytes(Path.Combine(version, "dinput8.dll"))), "version.dll placement still keeps dinput8.dll");

            // Linux report: kassent's plugin loader at dinput8.dll + an ASI loader at winmm.dll must not get a 2nd copy
            string twice = SkillGame(temp, "twice");
            File.WriteAllBytes(Path.Combine(twice, "dinput8.dll"), Encoding.ASCII.GetBytes("nioh3_plugin_initialize kassent"));
            File.WriteAllBytes(Path.Combine(twice, "winmm.dll"), mine);
            new Library(twice).ImportSkillPack(pack);
            Check(mine.SequenceEqual(File.ReadAllBytes(Path.Combine(twice, "winmm.dll"))) && !File.Exists(Path.Combine(twice, "version.dll"))
                && ModCompat.ScanUalLoaders(twice).Count == 1, "an ASI loader at winmm.dll is reused, never a second copy");

            string zip = Path.Combine(temp, "skill.zip");
            WriteZip(zip, new[] { "Nioh3SkillMod.asi", "dinput8.dll", "Nioh3SkillMod/SkillConfig/keep.txt" },
                new[] { Encoding.ASCII.GetBytes("SKILLASI"), incoming, Encoding.ASCII.GetBytes("options") });
            string zipped = SkillGame(temp, "zip");
            File.WriteAllBytes(Path.Combine(zipped, "dinput8.dll"), other);
            new Library(zipped).ImportSkillPack(zip);
            Check(incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(zipped, "winmm.dll"))), "a skill zip moves the loader to winmm.dll");
            Check(File.ReadAllText(Path.Combine(zipped, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "a skill zip lands the skill folder");
            Check(other.SequenceEqual(File.ReadAllBytes(Path.Combine(zipped, "dinput8.dll"))), "a skill zip keeps a dinput8.dll that is not an ASI loader");
        }

        // Nioh 3 Skill Mod v2.2 (P3.00.02) layout: file names and folders of the real release, synthetic bytes.
        // v2.2 added Nioh3SkillMod\scripts\defaults\, scripts\ng3\, scripts\ngs2\ and versioned SkillConfig/PNG names.
        static readonly string[] SkillV22Files = {
            "dinput8.dll", "Nioh3SkillMod.asi", "README.txt",
            "Nioh3SkillMod/SkillConfig_v2.2.yaml", "Nioh3SkillMod/SkillMod.default.yaml",
            "Nioh3SkillMod/v2.2_NG_Ninja_A.png", "Nioh3SkillMod/v2.2_Samurai_DIR.png",
            "Nioh3SkillMod/scripts/manifest.json", "Nioh3SkillMod/scripts/manifest.lua", "Nioh3SkillMod/scripts/monitor.lua",
            "Nioh3SkillMod/scripts/movelabels.lua", "Nioh3SkillMod/scripts/prelude.lua", "Nioh3SkillMod/scripts/runtime.lua",
            "Nioh3SkillMod/scripts/SkillConfig.DIR.default.yaml", "Nioh3SkillMod/scripts/SkillConfig.L2.default.yaml",
            "Nioh3SkillMod/scripts/defaults/SkillMod.default_v1.8.yaml", "Nioh3SkillMod/scripts/defaults/SkillMod.default_v2.1.yaml",
            "Nioh3SkillMod/scripts/items/1.enable.lua", "Nioh3SkillMod/scripts/items/318.enable.lua", "Nioh3SkillMod/scripts/items/318.disable.lua",
            "Nioh3SkillMod/scripts/items/357.enable.lua",
            "Nioh3SkillMod/scripts/ng3/clip_manifest_ng3.json", "Nioh3SkillMod/scripts/ng3/n3_ryu_template.json",
            "Nioh3SkillMod/scripts/ngs2/clip_manifest.json", "Nioh3SkillMod/scripts/ngs2/g2a_jointlimits.json",
            "Nioh3SkillMod/scripts/ngs2/n3_sword_template.json"
        };

        static byte[] SkillV22Bytes(string name) {
            if (name == "dinput8.dll") return Encoding.ASCII.GetBytes("MZ Ultimate-ASI-Loader v22");
            return Encoding.ASCII.GetBytes("v2.2 " + name);
        }

        static string SkillV22Folder(string temp, string name) {
            string dir = Path.Combine(temp, name);
            foreach (string f in SkillV22Files) {
                string p = Path.Combine(dir, f.Replace('/', Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(p));
                File.WriteAllBytes(p, SkillV22Bytes(f));
            }
            return dir;
        }

        static string SkillV19Game(string temp, string name, bool on) {
            string g = SkillGame(temp, name);
            File.WriteAllBytes(Path.Combine(g, on ? "Nioh3SkillMod.asi" : "Nioh3SkillMod.asi" + Library.Parked), Encoding.ASCII.GetBytes("v1.9 asi"));
            File.WriteAllBytes(Path.Combine(g, "dinput8.dll"), Encoding.ASCII.GetBytes("MZ Ultimate-ASI-Loader v19"));
            Directory.CreateDirectory(Path.Combine(g, "Nioh3SkillMod", "scripts", "items"));
            File.WriteAllText(Path.Combine(g, "Nioh3SkillMod", "SkillMod.yaml"), "general:\n  menu_key: F6\n");
            File.WriteAllText(Path.Combine(g, "Nioh3SkillMod", "SkillConfig_v1.9.yaml"), "slots: mine\n");
            File.WriteAllText(Path.Combine(g, "Nioh3SkillMod", "scripts", "runtime.lua"), "-- v1.9 runtime\n");
            File.WriteAllText(Path.Combine(g, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"), "-- v1.9 0xB440\n");
            return g;
        }

        static bool AllV22Data(string g) {
            return SkillV22Files.Where(f => f.StartsWith("Nioh3SkillMod/", StringComparison.Ordinal))
                .All(f => File.Exists(Path.Combine(g, f.Replace('/', Path.DirectorySeparatorChar)))
                    && File.ReadAllBytes(Path.Combine(g, f.Replace('/', Path.DirectorySeparatorChar))).SequenceEqual(SkillV22Bytes(f)));
        }

        static string BackupDirOf(string g) {
            return Directory.GetDirectories(g, Library.ImportBackupPrefix + "*").FirstOrDefault();
        }

        static void SkillV22Drop(string temp) {
            string zip = Path.Combine(temp, "Nioh3SkillMod V2.2 P3.00.02.zip");
            WriteZip(zip, SkillV22Files, SkillV22Files.Select(SkillV22Bytes).ToArray());

            // fresh install from the zip
            string fresh = SkillGame(temp, "v22-fresh");
            var r1 = new Library(fresh).ImportDrop(new[] { zip }, true);
            Check(r1.Ok == 1 && r1.Errors.Count == 0, "Skill Mod v2.2 zip imports with no skipped files");
            Check(File.Exists(Path.Combine(fresh, "Nioh3SkillMod.asi.shrine-off")) && !File.Exists(Path.Combine(fresh, "Nioh3SkillMod.asi"))
                && ModCompat.ScanUalLoaders(fresh).SequenceEqual(new[] { "dinput8.dll" }), "Skill Mod v2.2 lands off with its loader as dinput8.dll");
            Check(AllV22Data(fresh) && File.Exists(Path.Combine(fresh, "README.txt")), "Skill Mod v2.2 scripts/ng3, ngs2, defaults, PNGs and README are mirrored next to Nioh3.exe");

            // update over v1.9 (on): asi updated in place, still on, old copies backed up, player's yaml kept, old loader kept
            string upd = SkillV19Game(temp, "v22-update-on", true);
            byte[] oldLoader = File.ReadAllBytes(Path.Combine(upd, "dinput8.dll"));
            var r2 = new Library(upd).ImportDrop(new[] { zip }, true);
            Check(r2.Ok == 1 && r2.Errors.Count == 0, "Skill Mod v2.2 imports over an installed v1.9 (no 'already exists' refusal)");
            Check(File.ReadAllBytes(Path.Combine(upd, "Nioh3SkillMod.asi")).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi"))
                && !File.Exists(Path.Combine(upd, "Nioh3SkillMod.asi" + Library.Parked)), "an enabled Skill Mod is updated in place and stays on");
            string bak = BackupDirOf(upd);
            Check(bak != null && File.ReadAllText(Path.Combine(bak, "Nioh3SkillMod.asi")) == "v1.9 asi"
                && File.ReadAllText(Path.Combine(bak, "Nioh3SkillMod", "scripts", "runtime.lua")) == "-- v1.9 runtime\n",
                "replaced Skill Mod files are kept in shrine-import-backup-<time>");
            Check(AllV22Data(upd) && File.ReadAllText(Path.Combine(upd, "Nioh3SkillMod", "SkillMod.yaml")) == "general:\n  menu_key: F6\n"
                && File.ReadAllText(Path.Combine(upd, "Nioh3SkillMod", "SkillConfig_v1.9.yaml")) == "slots: mine\n",
                "the v2.2 data merges in and the player's own SkillMod.yaml / v1.9 slots stay");
            Check(File.ReadAllBytes(Path.Combine(upd, "dinput8.dll")).SequenceEqual(oldLoader) && !File.Exists(Path.Combine(upd, "winmm.dll"))
                && ModCompat.ScanUalLoaders(upd).Count == 1, "updating keeps the one ASI loader already there");

            string updOff = SkillV19Game(temp, "v22-update-off", false);
            var r3 = new Library(updOff).ImportDrop(new[] { zip }, true);
            Check(r3.Errors.Count == 0 && !File.Exists(Path.Combine(updOff, "Nioh3SkillMod.asi"))
                && File.ReadAllBytes(Path.Combine(updOff, "Nioh3SkillMod.asi" + Library.Parked)).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi")),
                "a disabled Skill Mod is updated in place and stays off");

            // the same zip again changes nothing and makes no backup
            var r4 = new Library(fresh).ImportDrop(new[] { zip }, true);
            Check(r4.Errors.Count == 0 && BackupDirOf(fresh) == null && AllV22Data(fresh), "dropping the same Skill Mod again is a clean no-op");

            // the extracted items picked together (what players drag from the unzipped folder)
            string extracted = SkillV22Folder(temp, "v22-extracted");
            string[] picked = new[] { "dinput8.dll", "Nioh3SkillMod.asi", "README.txt", "Nioh3SkillMod" }.Select(n => Path.Combine(extracted, n)).ToArray();
            string multi = SkillV19Game(temp, "v22-multi", true);
            var r5 = new Library(multi).ImportDrop(picked, true);
            Check(r5.Ok == 1 && r5.Errors.Count == 0 && AllV22Data(multi)
                && File.ReadAllBytes(Path.Combine(multi, "Nioh3SkillMod.asi")).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi")),
                "picking dinput8.dll + Nioh3SkillMod.asi + README.txt + Nioh3SkillMod\\ together imports as one Skill Mod");
            Check(Directory.Exists(extracted) && File.Exists(picked[0]), "a multi-pick drop leaves the source files alone");

            // only the data folder
            string dataOnly = SkillGame(temp, "v22-data");
            var r6 = new Library(dataOnly).ImportDrop(new[] { Path.Combine(extracted, "Nioh3SkillMod") }, true);
            Check(r6.Errors.Count == 0 && AllV22Data(dataOnly) && !Directory.Exists(Path.Combine(dataOnly, "scripts")),
                "dropping just the Nioh3SkillMod folder lands as <game>\\Nioh3SkillMod (not spilled into the game root)");

            // a player-edited v2.2 slot file is kept on re-import
            File.WriteAllText(Path.Combine(fresh, "Nioh3SkillMod", "SkillConfig_v2.2.yaml"), "slots: edited\n");
            var r7 = new Library(fresh).ImportDrop(new[] { zip }, true);
            Check(r7.Errors.Count == 0 && File.ReadAllText(Path.Combine(fresh, "Nioh3SkillMod", "SkillConfig_v2.2.yaml")) == "slots: edited\n"
                && r7.Soft.Any(s => s.Contains("kept your existing")), "a player-edited SkillConfig yaml is kept with a soft note");
        }

        // Generic drops of layouts Mod Forge has no importer for: every type is copied as laid out, safely.
        static void AnyFileDrop(string temp) {
            string g = SkillGame(temp, "anyfile");
            byte[] exe = File.ReadAllBytes(Path.Combine(g, "Nioh3.exe"));
            File.WriteAllText(Path.Combine(g, "shared.dat"), "old shared");
            File.WriteAllText(Path.Combine(g, "CoolMod.ini"), "mine=1\n");

            string zip = Path.Combine(temp, "CoolMod-1.2.zip");
            var names = new[] { "CoolMod-1.2/CoolMod.asi", "CoolMod-1.2/CoolMod.ini", "CoolMod-1.2/data/thing.xyz", "CoolMod-1.2/data/blob",
                "CoolMod-1.2/tools/helper.exe", "CoolMod-1.2/plugins/Extra.dll", "CoolMod-1.2/shared.dat", "CoolMod-1.2/Nioh3.exe",
                "CoolMod-1.2/__MACOSX/._CoolMod.asi" };
            WriteZip(zip, names, names.Select(n => Encoding.ASCII.GetBytes("new " + n)).ToArray());
            var r = new Library(g).ImportDrop(new[] { zip }, true);
            Check(r.Ok == 1 && r.Errors.Count == 0, "a pack of unknown file types imports with no errors");
            Check(File.Exists(Path.Combine(g, "CoolMod.asi.shrine-off")) && File.Exists(Path.Combine(g, "plugins", "Extra.dll.shrine-off"))
                && !File.Exists(Path.Combine(g, "CoolMod.asi")), "the wrapper folder is stripped and .asi / plugins dll land off");
            Check(File.Exists(Path.Combine(g, "data", "thing.xyz")) && File.Exists(Path.Combine(g, "data", "blob")) && File.Exists(Path.Combine(g, "tools", "helper.exe"))
                && !Directory.Exists(Path.Combine(g, "__MACOSX")), "unknown files are mirrored as laid out (zip junk is not)");
            Check(r.Soft.Any(s => s.Contains(".xyz") && s.Contains("(no extension)")) && r.Soft.Any(s => s.Contains(".exe") && s.Contains("never runs")),
                "unknown and program types get a soft note, not an error");
            Check(File.ReadAllBytes(Path.Combine(g, "Nioh3.exe")).SequenceEqual(exe) && r.Soft.Any(s => s.Contains("never replaced")),
                "a pack can never replace Nioh3.exe");
            string bak = BackupDirOf(g);
            Check(File.ReadAllText(Path.Combine(g, "shared.dat")) == "new CoolMod-1.2/shared.dat" && bak != null
                && File.ReadAllText(Path.Combine(bak, "shared.dat")) == "old shared", "an existing different file is backed up before it is replaced");
            Check(File.ReadAllText(Path.Combine(g, "CoolMod.ini")) == "mine=1\n", "an existing config .ini is kept");

            // a lone unknown file goes next to Nioh3.exe
            string loose = Path.Combine(temp, "preset.weird");
            File.WriteAllText(loose, "x");
            var r2 = new Library(g).ImportDrop(new[] { loose }, true);
            Check(r2.Errors.Count == 0 && File.Exists(Path.Combine(g, "preset.weird")) && r2.Soft.Any(s => s.Contains(".weird")),
                "a single file of any type is accepted with a soft note");

            // a folder with no game-root files lands as itself
            string presets = Path.Combine(temp, "MyPresets");
            Directory.CreateDirectory(Path.Combine(presets, "sub"));
            File.WriteAllText(Path.Combine(presets, "a.fx"), "fx");
            File.WriteAllText(Path.Combine(presets, "sub", "b.cube"), "lut");
            var r3 = new Library(g).ImportDrop(new[] { presets }, true);
            Check(r3.Errors.Count == 0 && File.Exists(Path.Combine(g, "MyPresets", "a.fx")) && File.Exists(Path.Combine(g, "MyPresets", "sub", "b.cube")),
                "a plain folder is mirrored as <game>\\<folder>");

            // a non-ASI-loader dinput8.dll in the game folder is never replaced by a pack
            string keep = SkillGame(temp, "anyfile-dinput");
            File.WriteAllText(Path.Combine(keep, "dinput8.dll"), "OTHER PROXY");
            string zip2 = Path.Combine(temp, "with-proxy.zip");
            WriteZip(zip2, new[] { "Thing.asi", "dinput8.dll", "Thing.cfgx" }, new[] { Encoding.ASCII.GetBytes("T"), Encoding.ASCII.GetBytes("SOME PROXY"), Encoding.ASCII.GetBytes("c") });
            var r4 = new Library(keep).ImportDrop(new[] { zip2 }, true);
            Check(r4.Errors.Count == 0 && File.ReadAllText(Path.Combine(keep, "dinput8.dll")) == "OTHER PROXY" && File.Exists(Path.Combine(keep, "Thing.asi.shrine-off")),
                "an existing dinput8.dll is kept when a pack carries another one");

            // path escape: entries leaving the folder are refused and nothing lands outside the game folder
            string evil = Path.Combine(temp, "evil.zip");
            WriteZip(evil, new[] { "ok.txt", "../escape.txt", "a/../../escape2.txt" }, new[] { new byte[] { 1 }, new byte[] { 2 }, new byte[] { 3 } });
            string esc = SkillGame(temp, "anyfile-escape");
            var r5 = new Library(esc).ImportDrop(new[] { evil }, true);
            Check(!File.Exists(Path.Combine(temp, "escape.txt")) && !File.Exists(Path.Combine(temp, "escape2.txt"))
                && !File.Exists(Path.Combine(Path.GetDirectoryName(esc), "escape.txt")) && !File.Exists(Path.Combine(esc, "ok.txt")) && r5.Errors.Count == 1,
                "an archive with paths leaving the folder is refused and writes nothing");

            // dropping something from inside the game folder is refused
            File.WriteAllText(Path.Combine(g, "inside.weird"), "i");
            var r6 = new Library(g).ImportDrop(new[] { Path.Combine(g, "inside.weird") }, true);
            Check(r6.Errors.Count == 1 && r6.Ok == 0, "a file already inside the game folder is not re-imported onto itself");

            // several .asi files picked together still import one by one (no grouping)
            string a1 = Path.Combine(temp, "PickA.asi"), a2 = Path.Combine(temp, "PickB.asi");
            File.WriteAllText(a1, "A"); File.WriteAllText(a2, "B");
            var r7 = new Library(g).ImportDrop(new[] { a1, a2 }, true);
            Check(r7.AddedAsi.Count == 2 && r7.Errors.Count == 0 && File.Exists(Path.Combine(g, "PickA.asi.shrine-off")), "several picked .asi files import one by one");
        }

        static void ProxyPairs(string temp) {
            string proxies = Path.Combine(temp, "proxies");
            Directory.CreateDirectory(proxies);
            File.WriteAllBytes(Path.Combine(proxies, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(proxies, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(proxies, "d3d12.dll"), Encoding.ASCII.GetBytes("SpecialK"));
            var reshade = ClashReport.Read(proxies);
            Check(reshade.Any(pair => pair.Left == "dxgi.dll" && pair.Right == "d3d12.dll" && pair.Why.Contains("ReShade") && pair.Why.Contains("Special K")), "ReShade dxgi.dll and d3d12.dll are both named");
            string loaders = Path.Combine(temp, "loaders");
            Directory.CreateDirectory(loaders);
            File.WriteAllBytes(Path.Combine(loaders, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(loaders, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(loaders, "winmm.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            var two = ClashReport.Read(loaders);
            Check(two.Any(pair => pair.Why.Contains("dinput8.dll") && pair.Why.Contains("winmm.dll")), "two ASI loaders are both named");
        }

        static void SkillModFix(string temp) {
            string bad = Path.Combine(temp, "badini");
            Directory.CreateDirectory(bad);
            WriteProxySet(bad);
            var enc = new UnicodeEncoding(false, true);
            string badText = "[GlobalSets]\r\nDontLoadFromDllMain=1\r\nDontLoadFromDllMain=1 ; \u6280\u80FD\r\n";
            File.WriteAllText(Path.Combine(bad, "dinput8.ini"), badText, enc);
            byte[] before = File.ReadAllBytes(Path.Combine(bad, "dinput8.ini"));
            byte[] dxgi = File.ReadAllBytes(Path.Combine(bad, "dxgi.dll"));
            FixReport held = ClashReport.Apply(bad);
            Check(held != null && held.Held && held.Text.Contains("Left the files alone"), "an unsafe loader ini is reported and not written");
            Check(File.Exists(Path.Combine(bad, "dxgi.dll")) && !File.Exists(Path.Combine(bad, "d3d12.dll")), "unsafe ini blocks the reshade rename");
            Check(File.ReadAllBytes(Path.Combine(bad, "dinput8.ini")).SequenceEqual(before), "unsafe utf-16 ini bytes stay, including the Japanese text");
            Check(File.ReadAllBytes(Path.Combine(bad, "dxgi.dll")).SequenceEqual(dxgi), "unsafe ini leaves the reshade bytes where they were");
        }

        static void WriteProxySet(string folder) {
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), new byte[] { 1, 2, 3 });
            File.WriteAllBytes(Path.Combine(folder, "renodx-dlss-nr.addon64"), new byte[] { 4, 5 });
        }

        static void TryLink(string temp, string root) {
            string target = Path.Combine(temp, "link-target.bin");
            File.WriteAllBytes(target, Encoding.ASCII.GetBytes("LINK-TARGET"));
            string link = Path.Combine(root, "Linked.asi");
            bool created = CreateSymbolicLinkW(link, target, 2) || CreateSymbolicLinkW(link, target, 0);
            if (!created || !File.Exists(link)) {
                Note("SKIP symlink (this process cannot create one)");
                return;
            }
            string[] names = Directory.GetFiles(root).Select(Path.GetFileName).ToArray();
            var linked = new Library(root).Read().FirstOrDefault(mod => mod.Name.Equals("Linked.asi", StringComparison.OrdinalIgnoreCase));
            if (linked == null) {
                Fail("symlink was not listed: " + string.Join(", ", names));
                return;
            }
            bool refused = false;
            try { new Library(root).Toggle(linked); } catch (IOException) { refused = true; }
            bool importRefused = false;
            try { new Library(root).Import(link); } catch (IOException) { importRefused = true; }
            Check(linked.Conflict && refused && importRefused && Hash(target) == HashBytes(Encoding.ASCII.GetBytes("LINK-TARGET")), "symlink is not enabled, imported, or retargeted");
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool CreateSymbolicLinkW(string link, string target, int flags);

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
            WriteSized(Path.Combine(demo, "Nioh3EngineFix.asi"), 180 * 1024, 1);
            WriteSized(Path.Combine(demo, "Nioh3Training.asi"), 96 * 1024, 2);
            WriteSized(Path.Combine(demo, "SkillMod.asi.shrine-off"), 48 * 1024, 3);
            WriteSized(Path.Combine(demo, "Duplicate.asi"), 12 * 1024, 4);
            WriteSized(Path.Combine(demo, "Duplicate.asi.shrine-off"), 12 * 1024, 5);
            File.WriteAllBytes(Path.Combine(demo, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(demo, "d3d12.dll"), Encoding.ASCII.GetBytes("SpecialK"));
            File.WriteAllText(Path.Combine(demo, "do-not-touch.txt"), "safe");
            File.WriteAllText(Path.Combine(demo, "shrine-names.json"), "{\n  \"nioh3training.asi\": \"Night training\"\n}\n", new UTF8Encoding(false));
            string safe = Hash(Path.Combine(demo, "do-not-touch.txt"));

            string settings = Path.Combine(temp, "game-folder.txt");
            string other = Path.Combine(temp, "game");
            var desktop = new Desktop(settings, other, false);
            desktop.Select(demo, true);
            Check(File.ReadAllText(settings).Trim() == new Library(demo).Root, "chosen folder is saved and reread");
            Check(!RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && RowShows(desktop.Find<StackPanel>("Rows"), "Other mods")
                && desktop.Find<Grid>("DropArea").Visibility == Visibility.Visible && desktop.Find<TextBlock>("ExpandAllText").Text == "Expand all", "every group starts closed, with the drop box under them");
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
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && !RowShows(desktop.Find<StackPanel>("Rows"), "Nioh3EngineFix.asi"), "typing a nickname filters the list live");
            Check(desktop.Find<TextBlock>("Count").Text.StartsWith("1 of "), "the count says how many mods match");
            search.Text = "ENGINEFIX";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Nioh3EngineFix.asi") && !RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "search by file name, any case");
            search.Text = "zzz-none";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "No mods match \"zzz-none\". Press Esc to clear the search."), "a search with no hits says so");
            search.Text = "";
            Check(RowShows(desktop.Find<StackPanel>("Rows"), "Night training") && RowShows(desktop.Find<StackPanel>("Rows"), "Nioh3EngineFix.asi"), "clearing the search shows every mod again");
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
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Nioh3Training.asi", Shown = "Nioh3Training.asi" }), "Training", false);
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Training", false);
            int trIdx = Array.IndexOf(RowOrder(desktop), "Training");
            Check(trIdx >= 0 && RowOrder(desktop).Skip(trIdx).Take(4).SequenceEqual(new[] { "Training", "Nioh3Training.asi", "SkillMod.asi", "Uncategorized" }),
                "category header accepts row drops and appends in drop order");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Nioh3Training.asi", Shown = "Nioh3Training.asi" }), "SkillMod.asi", true);
            Check(RowOrder(desktop)[trIdx + 2] == "Nioh3Training.asi", "lower row half moves a mod after its neighbour");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "Nioh3Training.asi", Shown = "Nioh3Training.asi" }), "SkillMod.asi", false);
            Check(RowOrder(desktop)[trIdx + 1] == "Nioh3Training.asi", "upper row half moves a mod before its neighbour");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Nioh3EngineFix.asi", false);
            Check(RowOrder(desktop)[trIdx + 2] == "Uncategorized" && RowOrder(desktop).Last() == "Nioh3EngineFix.asi",
                "drag onto a mod in another category inserts beside that mod");
            RouteDrag(desktop, desktop.DragData(new Desktop.DragUnit { File = "SkillMod.asi", Shown = "SkillMod.asi" }), "Training", false);
            var training = desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == "Nioh3Training.asi");
            var toggle = FindButtons(training).Single(b => (string)b.Content == "On" || (string)b.Content == "Off");
            Click(toggle);
            string root = File.ReadAllText(settings).Trim();
            Check(File.Exists(Path.Combine(root, "Nioh3Training.asi.shrine-off")) && RowOrder(desktop)[trIdx + 1] == "Nioh3Training.asi" &&
                RowShows(desktop.Find<StackPanel>("Rows"), "Night training"), "toggling keeps the alias, original filename and category position");
            training = desktop.Find<StackPanel>("Rows").Children.OfType<Border>().Single(row => (string)row.Tag == "Nioh3Training.asi");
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

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateEventW(IntPtr attrs, bool manualReset, bool initialState, string name);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern uint WaitForSingleObject(IntPtr handle, uint ms);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool CloseHandle(IntPtr handle);

        static void SettingsTests(string temp) {
            string root = Path.Combine(temp, "settings-l2");
            Directory.CreateDirectory(Path.Combine(root, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "StyleMeter"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "CamKi"));
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(root, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(root, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(root, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("SM"));

            string efIni = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.ini");
            string origEf = "; Header comment\r\n[General]\r\n; keep enabled note\r\nEnabled = 1 ; inline note\r\nUnknownKey=keepme\r\n\r\n[Overlay]\r\nFpsCounter = 0 ; keep fps comment\r\nBrightness=1.0\r\n\r\n[CustomSection]\r\nFoo=Bar\r\n";
            File.WriteAllText(efIni, origEf, new UTF8Encoding(false));
            string menuIni = Path.Combine(root, "Mods", "Tools", "Menu", "Nioh3Menu.ini");  // [Overlay] is the menu's
            Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
            File.WriteAllText(menuIni, origEf, new UTF8Encoding(false));

            File.WriteAllText(Path.Combine(root, "Mods", "StyleMeter", "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nTab=Style Meter\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n\r\n" +
                "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n\r\n" +
                "[Row]\r\nType=slider\r\nLabel=Size (%)\r\nSection=StyleMeter\r\nKey=StyleMeterScale\r\nDefault=100\r\nMin=25\r\nMax=400\r\nStep=25\r\n\r\n" +
                "[Row]\r\nType=list\r\nLabel=Rank colors\r\nSection=StyleMeter\r\nKey=ClassicRankColors\r\nDefault=0\r\nItems=Nioh gear,Classic\r\n",
                new UTF8Encoding(false));

            LiveBridge.GameRunningOverride = () => false;
            string testEvent = "Local\\Nioh3Engine_ShrineSelfTest_" + Guid.NewGuid().ToString("N");
            LiveBridge.EventNameOverride = testEvent;
            try {
                var store = new SettingsStore(root);
                Check(store.Categories.Count >= 16, "settings catalog loads EngineFix, Look, CamKi, BossRematch, and manifest categories");
                var overlayCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:Overlay");
                var genCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:General");
                var epCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:ExtraPerf");
                var smCat = store.Categories.FirstOrDefault(c => c.Id == "Manifest:StyleMeter");
                Check(overlayCat != null && overlayCat.IniPath.Equals(efIni, StringComparison.OrdinalIgnoreCase),
                    "Layout-2 EngineFix settings resolve to Performance/EngineFix/Nioh3EngineFix.ini");
                Check(smCat != null && smCat.IniPath.Equals(Path.Combine(root, "Mods", "Training", "Nioh3Training.ini"), StringComparison.OrdinalIgnoreCase),
                    "Layout-2 StyleMeter manifest resolves IniIn=root to Mods/Training/Nioh3Training.ini");

                var fps = overlayCat.Items.First(i => i.Key == "FpsCounter");
                var bright = overlayCat.Items.First(i => i.Key == "Brightness");
                var enabled = genCat.Items.First(i => i.Key == "Enabled");
                var preset = epCat.Items.First(i => i.Key == "Preset");
                Check(fps.Value == "0" && fps.Kind == SettingKind.Toggle && fps.Apply == ApplyMode.Live,
                    "FpsCounter reads current INI value as Live toggle");
                Check(enabled.Apply == ApplyMode.NextLaunch,
                    "General.Enabled is marked NextLaunch");
                Check(preset.Kind == SettingKind.Choice && preset.Choices.Any(c => c.Raw == "7" && c.Label.Contains("Handheld Balanced")),
                    "ExtraPerf.Preset exposes friendly preset choices");
                var allEf = store.Categories.Where(c => c.Group == "Engine Fix").SelectMany(c => c.Items).ToList();
                var fw = allEf.First(i => i.Section == "Latency" && i.Key == "FrameWarp");
                var pc = allEf.First(i => i.Section == "Patches" && i.Key == "PoolConsolidate");
                var pf = allEf.First(i => i.Section == "Patches" && i.Key == "PrioFix");
                Check(fw.DefaultValue == "0" && fw.Kind == SettingKind.Toggle && fw.Apply == ApplyMode.Live,
                    "Latency.FrameWarp defaults to 0 as a Live toggle");
                Check(pc.DefaultValue == "0" && pc.Kind == SettingKind.Toggle,
                    "Patches.PoolConsolidate defaults to 0 (disabled by default, opt-in toggle)");
                Check(pf.DefaultValue == "-1" && pf.Kind == SettingKind.Choice && pf.Choices.Any(c => c.Raw == "-1" && c.Label.Contains("4 cores")),
                    "Patches.PrioFix defaults to -1 (Auto <= 4 cores)");

                // Pre-launch edit: atomic INI write preserves comments/unknown keys and writes NO trigger file
                var pre = store.SetValue(fps, "1");
                string trigPath = Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile);
                Check(!pre.GameRunning && !pre.AppliedLive && !File.Exists(trigPath),
                    "pre-launch setting edit writes INI without creating .shrine-reload trigger");
                string afterFps = File.ReadAllText(menuIni);
                Check(afterFps.Contains("FpsCounter = 1 ; keep fps comment")
                    && afterFps.Contains("; Header comment")
                    && afterFps.Contains("UnknownKey=keepme")
                    && afterFps.Contains("[CustomSection]\r\nFoo=Bar"),
                    "atomic settings INI write preserves comments, spacing, inline comments, and unknown keys");
                Check(File.ReadAllText(efIni) == origEf, "a menu setting leaves Engine Fix's ini alone");
                Check(!Directory.GetFiles(Path.GetDirectoryName(menuIni), ".shrine-*.tmp").Any(),
                    "atomic settings INI write leaves no temp files behind");

                // Decimal slider rounding & clamping
                store.SetValue(bright, "1.37");
                Check(bright.Value == "1.4" && File.ReadAllText(menuIni).Contains("Brightness=1.4"),
                    "decimal number setting snaps cleanly to step and writes exact value");

                // Manifest toggle/slider/list write to Mods/Training/Nioh3Training.ini
                var smOn = smCat.Items.First(i => i.Key == "StyleMeter");
                var smScale = smCat.Items.First(i => i.Key == "StyleMeterScale");
                var smColors = smCat.Items.First(i => i.Key == "ClassicRankColors");
                store.SetValue(smOn, "1");
                store.SetValue(smScale, "150");
                store.SetValue(smColors, "1");
                string trText = File.ReadAllText(smCat.IniPath);
                Check(trText.Contains("[StyleMeter]") && trText.Contains("StyleMeter=1")
                    && trText.Contains("StyleMeterScale=150") && trText.Contains("ClassicRankColors=1"),
                    "manifest toggle, slider, and list write atomically to Mods/Training/Nioh3Training.ini");

                // Mid-game live edit: signals real Win32 named event + writes .shrine-reload trigger
                IntPtr hEvent = CreateEventW(IntPtr.Zero, false, false, testEvent);
                Check(hEvent != IntPtr.Zero, "test Win32 live-reload event created");
                try {
                    LiveBridge.GameRunningOverride = () => true;
                    var liveRes = store.SetValue(fps, "0");
                    bool signaled = WaitForSingleObject(hEvent, 200) == 0;
                    Check(liveRes.GameRunning && liveRes.AppliedLive && liveRes.SignaledEvent && signaled,
                        "mid-game live setting edit signals Win32 named reload event");
                    Check(liveRes.WroteTrigger && File.Exists(trigPath) && File.ReadAllText(trigPath).Contains("key=FpsCounter"),
                        "mid-game live setting edit writes atomic .shrine-reload trigger file");

                    // Mid-game NextLaunch setting: saves INI, does NOT signal live event, notes next launch
                    var nextRes = store.SetValue(enabled, "0");
                    bool signaledNext = WaitForSingleObject(hEvent, 30) == 0;
                    Check(nextRes.GameRunning && !nextRes.AppliedLive && !signaledNext && nextRes.Message.Contains("next launch"),
                        "mid-game NextLaunch setting saves INI without signaling live event and tells player next launch");

                    // Reset section resets editable keys atomically and signals live reload
                    var rstRes = store.ResetCategory(overlayCat);
                    bool signaledRst = WaitForSingleObject(hEvent, 200) == 0;
                    Check(rstRes.AppliedLive && signaledRst && bright.Value == bright.DefaultValue,
                        "reset section restores defaults atomically and signals live reload");
                } finally {
                    if (hEvent != IntPtr.Zero) CloseHandle(hEvent);
                }

                // UTF-16 LE BOM preservation on settings INI
                var u16 = new UnicodeEncoding(false, true);
                File.WriteAllText(menuIni, "[Overlay]\r\n; \u6280\u80FD\r\nFpsCounter=0\r\n", u16);
                LiveBridge.GameRunningOverride = () => false;
                store.SetValue(fps, "1");
                byte[] u16Raw = File.ReadAllBytes(menuIni);
                Check(u16Raw.Length >= 2 && u16Raw[0] == 0xFF && u16Raw[1] == 0xFE
                    && Encoding.Unicode.GetString(u16Raw, 2, u16Raw.Length - 2).Contains("\u6280\u80FD")
                    && Encoding.Unicode.GetString(u16Raw, 2, u16Raw.Length - 2).Contains("FpsCounter=1"),
                    "settings INI write preserves UTF-16 LE BOM and Japanese comments");

                // Path traversal refused
                bool escaped = false;
                try { IniFile.WriteAtomic(root, Path.Combine(temp, "outside.ini"), new[] { new IniEdit { Section = "A", Key = "B", Value = "1" } }); }
                catch (IOException) { escaped = true; }
                Check(escaped && !File.Exists(Path.Combine(temp, "outside.ini")),
                    "settings INI writer refuses paths outside the game folder");
            } finally {
                LiveBridge.GameRunningOverride = null;
                LiveBridge.EventNameOverride = null;
            }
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
                Check(RowShows(desktop.Find<StackPanel>("CategoryList"), "On-screen overlay")
                    && RowShows(desktop.Find<StackPanel>("CategoryList"), "Style Meter"),
                    "Settings sidebar shows EngineFix categories and discovered manifest mods");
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

        static void KeybindsTests(string temp) {
            string folder = Path.Combine(temp, "keybinds-test");
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("PROXY"));
            File.WriteAllBytes(Path.Combine(folder, "FreeCam.asi"), Encoding.ASCII.GetBytes("FREECAM"));

            // EngineFix F10, BossRematch F9 (collides with Training FreezeKey=120=F9!),
            // OptiScaler auto (FG=Home collides with ReShade KeyOverlay=36,0,0,0=Home!),
            // FreeCam.ini ToggleKey=F10 (collides with EngineFix F10!)
            File.WriteAllText(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"),
                "[Menu]\r\nEnabled = 1\r\nKey = F10\r\nKeyTripleTap = Escape\r\nHoldButton = Start\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.ini"),
                "[Menu]\r\nOverlay = 1\r\nHotkey = F9\r\nPadGesture = 1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"),
                "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 120\r\nBugKey = 119\r\n[Practice]\r\nBossHotkeys = 1\r\nBossHotkeysShift = 1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "OptiScaler.ini"),
                "[Menu]\r\nOverlayMenu=auto\r\nShortcutKey=auto\r\nFpsShortcutKey=auto\r\nFpsCycleShortcutKey=auto\r\nFGShortcutKey=auto\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "ReShade.ini"),
                "[INPUT]\r\nKeyOverlay=36,0,0,0\r\nKeyEffects=0,0,0,0\r\nKeyScreenshot=44,0,0,0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "FreeCam.ini"),
                "[Hotkeys]\r\nToggleKey = F10\r\n", new UTF8Encoding(false));

            var lib = new Library(folder);
            var settings = new SettingsStore(folder);
            var kb = new KeybindStore(folder);
            kb.Reload(lib, settings);

            Check(kb.Conflicts.Count == 3, "detects all 3 cross-format conflicts (F10, F9, Home)");
            var menuKey = kb.Entries.First(e => e.Id == "EngineFix:Menu.Key");
            Check(menuKey.IsModEnabled && menuKey.IniPath == Path.Combine(folder, "Mods", "Tools", "Menu", "Nioh3Menu.ini") && !File.Exists(menuKey.IniPath),
                "Engine Fix runs the menu: its default key is listed before Nioh3Menu.ini exists");
            Check(kb.Conflicts.Any(c => c.CanonicalKey == "KB:F9" && c.Entries.Count == 2),
                "detects KeyName F9 clashing with VkDecimal 120 (F9)");
            Check(kb.Conflicts.Any(c => c.CanonicalKey == "KB:HOME" && c.Entries.Count == 2),
                "detects OptiScaler auto Home clashing with ReShade 36,0,0,0 (Home)");
            Check(kb.Conflicts.Any(c => c.CanonicalKey == "KB:F10" && c.Entries.Count == 2),
                "detects 3rd-party FreeCam.ini ToggleKey=F10 clashing with EngineFix F10");

            // Turning FreeCam.asi OFF removes its conflict dynamically
            var freeCam = lib.Read().First(m => m.Name == "FreeCam.asi");
            lib.Toggle(freeCam);
            kb.Reload(lib, settings);
            Check(kb.Conflicts.Count == 2 && !kb.Conflicts.Any(c => c.CanonicalKey == "KB:F10"),
                "disabling a conflicting mod clears its conflict immediately");

            // Turning FreeCam.asi back ON restores the F10 conflict
            freeCam.Enabled = false;
            lib.Toggle(freeCam);
            kb.Reload(lib, settings);
            Check(kb.Conflicts.Count == 3, "re-enabling FreeCam restores the F10 conflict");

            // Manual rebind preserves native ReShade tuple format with modifiers
            var rsOverlay = kb.Entries.First(e => e.Id == "ReShade:INPUT.KeyOverlay");
            kb.RebindKeyboard(rsOverlay, 0x7A, false, true, false); // Shift+F11
            var rsDisk = IniFile.Read(Path.Combine(folder, "ReShade.ini"));
            Check(rsDisk["INPUT"]["KeyOverlay"] == "122,0,1,0" && kb.Conflicts.Count == 2,
                "manual ReShade rebind writes vk,ctrl,shift,alt tuple and clears Home conflict");

            // Reset restores Home conflict so AutoResolve handles all 3
            kb.ResetEntry(rsOverlay);
            Check(kb.Conflicts.Count == 3, "resetting ReShade KeyOverlay restores default 36,0,0,0");

            // EngineFix KeyName refuses unsupported letter key
            var efMenu = kb.Entries.First(e => e.Id == "EngineFix:Menu.Key");
            bool refusedLetter = false;
            try { kb.RebindKeyboard(efMenu, (int)'A', false, false, false); } catch (IOException) { refusedLetter = true; }
            Check(refusedLetter, "EngineFix KeyName refuses unsupported gameplay letter keys");

            // 1-click Auto-Resolve fixes all 3 conflicts while preserving higher-priority primary bindings
            var resolved = kb.AutoResolveConflicts();
            Check(resolved.ResolvedCount == 3 && resolved.RemainingConflicts == 0 && kb.Conflicts.Count == 0,
                "AutoResolveConflicts resolves all 3 conflicts cleanly");
            Check(kb.Entries.First(e => e.Id == "EngineFix:Menu.Key").RawValue == "F10",
                "AutoResolve keeps primary EngineFix F10 binding intact");

            // Fresh store reload from disk confirms 0 conflicts persisted cleanly
            var fresh = new KeybindStore(folder);
            fresh.Reload(lib, new SettingsStore(folder));
            Check(fresh.Conflicts.Count == 0, "resolved keybinds persist on disk with 0 conflicts");

            // Real third-party mods tested with Shrine: Nioh3SkillMod (SkillMod.yaml general.menu_key), YokaiMorphRevival (plugins/*.ini), Nioh3fps
            string tpFolder = Path.Combine(temp, "keybinds-thirdparty");
            Directory.CreateDirectory(Path.Combine(tpFolder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "Nioh3SkillMod"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "plugins"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(tpFolder, "dinput8.dll"), Encoding.ASCII.GetBytes("UAL"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Mods", "BossRematch", "Nioh3BossRematch.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILLMOD"));
            File.WriteAllBytes(Path.Combine(tpFolder, "plugins", "YokaiMorphRevival.dll"), Encoding.ASCII.GetBytes("YOKAI"));
            File.WriteAllText(Path.Combine(tpFolder, "Performance", "EngineFix", "Nioh3EngineFix.ini"),
                "[Menu]\r\nEnabled = 1\r\nKey = F10\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpFolder, "Mods", "BossRematch", "Nioh3BossRematch.ini"),
                "[Menu]\r\nOverlay = 1\r\nHotkey = F5\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpFolder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "general:\r\n  writes: live\r\n  menu_key: F5  # opens options\r\nitems:\r\n  sample: on\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpFolder, "plugins", "YokaiMorphRevival.ini"),
                "[General]\r\nEnabled=1\r\nKbmYokaiModKey=LAlt\r\nKbmSlot1Key=Q\r\nKbmSlot2Key=E\r\nKbmSlot3Key=M4\r\nKbmBurstKey=F\r\nKbmUltGsKey=M5\r\nKbmShrineMenuKey=L\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpFolder, "nioh3fps.ini"),
                "[nioh3fps]\r\nEnabled=1\r\nToggleKey=F10\r\nDumpKey=Ctrl+F10\r\nMarkerKey=F9\r\n", new UTF8Encoding(false));

            var tpLib = new Library(tpFolder);
            var tpKb = new KeybindStore(tpFolder);
            tpKb.Reload(tpLib, new SettingsStore(tpFolder));
            var skillEntry = tpKb.Entries.FirstOrDefault(e => e.Id == "Nioh3SkillMod:general.menu_key");
            Check(skillEntry != null && skillEntry.Editable && skillEntry.DisplayKey == "F5",
                "Nioh3SkillMod reads general.menu_key=F5 from SkillMod.default.yaml as editable");
            Check(tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmYokaiModKey" && e.DisplayKey == "Left Alt")
                && tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmSlot3Key" && e.DisplayKey == "Mouse 4")
                && tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmShrineMenuKey" && e.DisplayKey == "L"),
                "YokaiMorphRevival.ini parses LAlt, Mouse 4, and L shortcuts cleanly");
            Check(tpKb.Conflicts.Any(c => c.CanonicalKey == "KB:F5") && tpKb.Conflicts.Any(c => c.CanonicalKey == "KB:F10"),
                "detects BossRematch F5 clashing with Nioh3SkillMod F5 and nioh3fps F10 clashing with EngineFix F10");

            // YokaiMorphRevival allows letter rebinding (not blocked by EngineFix key restrictions)
            var yokaiMenu = tpKb.Entries.First(e => e.Id == "YokaiMorphRevival:General.KbmShrineMenuKey");
            tpKb.RebindKeyboard(yokaiMenu, (int)'K', false, false, false);
            Check(IniFile.Read(Path.Combine(tpFolder, "plugins", "YokaiMorphRevival.ini"))["General"]["KbmShrineMenuKey"] == "K",
                "YokaiMorphRevival letter keybind writes K cleanly to plugins/YokaiMorphRevival.ini");

            // Manual SkillMod YAML rebind with modifier writes ctrl+F6 into SkillMod.yaml while keeping items section intact
            tpKb.RebindKeyboard(skillEntry, 0x75, true, false, false);
            string yamlWritten = File.ReadAllText(Path.Combine(tpFolder, "Nioh3SkillMod", "SkillMod.yaml"));
            Check(yamlWritten.Contains("menu_key: ctrl+F6") && yamlWritten.Contains("sample: on") && yamlWritten.Contains("# opens options"),
                "rebind writes ctrl+F6 into Nioh3SkillMod/SkillMod.yaml preserving YAML comments and items");
            tpKb.ResetEntry(skillEntry);

            // Auto-Resolve moves SkillMod.yaml off F5 (keeping BossRematch priority 2 on F5) and moves nioh3fps off F10
            var tpRes = tpKb.AutoResolveConflicts();
            string yamlResolved = File.ReadAllText(Path.Combine(tpFolder, "Nioh3SkillMod", "SkillMod.yaml"));
            Check(tpRes.ResolvedCount == 2 && tpKb.Conflicts.Count == 0
                && !yamlResolved.Contains("menu_key: F5 ")
                && tpKb.Entries.First(e => e.Id == "BossRematch:Menu.Hotkey").DisplayKey == "F5"
                && tpKb.Entries.First(e => e.Id == "EngineFix:Menu.Key").DisplayKey == "F10",
                "AutoResolve rewrites SkillMod.yaml to a free F-key and keeps BossRematch F5 + EngineFix F10");

            // Fail-soft: mods with no INI / no hotkeys / no manifest OR corrupt binary INI still import, toggle, and run cleanly
            string plainSrc = Path.Combine(temp, "NoHotkeysPassive.asi");
            File.WriteAllBytes(plainSrc, Encoding.ASCII.GetBytes("PASSIVE-MOD-NO-INI"));
            tpLib.Import(plainSrc);
            File.WriteAllBytes(Path.Combine(tpFolder, "CorruptIniMod.asi"), Encoding.ASCII.GetBytes("CORRUPT-MOD"));
            File.WriteAllBytes(Path.Combine(tpFolder, "CorruptIniMod.ini"), new byte[] { 0x00, 0xFF, 0xFE, 0x00, 0x89, 0x50, 0x4E, 0x47 });
            var passiveMod = tpLib.Read().FirstOrDefault(m => m.Name == "NoHotkeysPassive.asi");
            bool passiveEnabled = passiveMod != null && tpLib.Toggle(passiveMod);
            tpKb.Reload(tpLib, new SettingsStore(tpFolder));
            Check(passiveEnabled && File.Exists(Path.Combine(tpFolder, "NoHotkeysPassive.asi")) && tpKb.Conflicts.Count == 0,
                "mods with no hotkeys, no menu manifest, or corrupt binary INI still import, toggle, and leave launcher healthy");
        }

        static void KeybindsUiTests(string temp, string shot) {
            string folder = Path.Combine(temp, "keybinds-ui");
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("PROXY"));
            File.WriteAllText(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"),
                "[Menu]\r\nEnabled = 1\r\nKey = F10\r\nKeyTripleTap = Escape\r\nHoldButton = Start\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.ini"),
                "[Menu]\r\nOverlay = 1\r\nHotkey = F9\r\nPadGesture = 1\r\n", new UTF8Encoding(false));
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

        static void WriteOutfit(string game, string slug, string name, long at, params uint[] assets) {
            string dir = EngineLayout.At(game, RdbSkins.SkinsFolder, slug);
            Directory.CreateDirectory(dir);
            File.WriteAllText(Path.Combine(dir, RdbSkins.SkinManifestName), "{\"schema\":1,\"slug\":\"" + slug + "\",\"displayName\":\"" + name + "\",\"kind\":\"loose\",\"enabled\":true,\"enabledAt\":\""
                + at + "\",\"assetCount\":" + assets.Length + ",\"assetHashes\":[" + string.Join(",", assets.Select(a => a.ToString()).ToArray()) + "]}", new UTF8Encoding(false));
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
            File.WriteAllBytes(Path.Combine(g, "Nioh3BossRematch.asi"), Encoding.ASCII.GetBytes("BOSS-REMATCH"));
            File.WriteAllText(Path.Combine(g, "Nioh3BossRematch.ini"), "[Menu]\r\nHotkey=116\r\n", new UTF8Encoding(false));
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
            Check(desktop.ModRowOf("zz-old.asi") == null && warning(other, "warnings") != null && warning(outfits, "2 warnings") != null && warning(pack, "1 warning") != null, "closed groups carry their warning buttons");
            Click(warning(outfits, "2 warnings"));
            Settle();
            Check(landed("skins/aa-first") && !Lit(desktop.ModRowOf("skins/zz-last")), "a group's warning opens the group and lights up its first problem mod");
            start(null);
            Click(warning(other, "warnings"));
            Settle();
            Check(new[] { "cancel.asi", "Nioh3BossRematch.asi" }.Any(landed), "the same for the Other mods group");
            Check(list.VerticalOffset >= 0 && desktop.Find<TextBlock>("ModsTitle").Text == "All mods", "it stays in the list the player was looking at");
            desktop.SetModsFilter("attention");
            Settle();
            Click(warning(outfits, "2 warnings"));
            Settle();
            Check(landed("skins/aa-first") && desktop.Find<TextBlock>("ModsTitle").Text == "Needs attention", "a group's warning also works inside Needs attention, where a click used to change nothing");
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
            Click(warning("skins/aa-first", "Overlaps ZZ Last"));
            Settle();
            Check(landed("skins/zz-last") && list.VerticalOffset > 0 && Lit(desktop.ModRowOf("skins/aa-first")), "Overlaps: scrolls to the other outfit and lights up both");

            start(pack);
            desktop.Find<TextBox>("SearchBox").Text = "Extra Thing";
            Settle();
            Check(desktop.ModRowOf(hostMod.Name) == null, "the search hides the mod the feature needs");
            Click(warning(feature, "Needs BigHost on"));
            Settle();
            Check(landed(hostMod.Name) && desktop.Find<TextBox>("SearchBox").Text == "", "Needs another mod on: goes to that mod's switch, even when a search hid it");

            // A press on a warning must stay with it: the row under it starts a drag from a press.
            start(other);
            var held = warning("Nioh3BossRematch.asi", "F5 conflict");
            held.Focusable = false;  // keeps the keyboard where it is during the test
            var press = new System.Windows.Input.MouseButtonEventArgs(System.Windows.Input.Mouse.PrimaryDevice, 0, System.Windows.Input.MouseButton.Left) { RoutedEvent = UIElement.MouseLeftButtonDownEvent };
            held.RaiseEvent(press);
            held.Focusable = true;
            Check(press.Handled && held.Cursor == System.Windows.Input.Cursors.Hand && held.IsTabStop && ((string)held.ToolTip).Contains("Click to go to this key on the Hotkeys page"), "a warning is a real button: takes the press, hand cursor, Tab stop, says where it goes");
            Check(desktop.Find<StackPanel>("Rows") != null && lib.Read().SelectMany(m => desktop.WarningsOn(m.Name)).All(b => ((string)b.ToolTip).Contains("Click to ")), "every warning says where a click goes");

            desktop.SwitchTab("keybinds");
            desktop.Find<TextBox>("KeybindsSearchBox").Text = "zzz";
            desktop.SwitchTab("mods");
            Click(warning("Nioh3BossRematch.asi", "F5 conflict"));
            Settle();
            const string bossKey = "BossRematch:Menu.Hotkey", skillKey = "Nioh3SkillMod:general.menu_key";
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
            Check(desktop.ActiveTab == "mods" && list.IsVisible && warning("Nioh3BossRematch.asi", "conflict") == null && desktop.ModRowOf("Nioh3BossRematch.asi") != null
                && !desktop.Find<Border>("NavKeybindConflictPill").IsVisible, "back on the mods page a solved conflict no longer shows its warning");
            desktop.Window.Close();
        }

        static void WriteFakePe(string path, uint timestamp, uint imageSize) {
            byte[] buf = new byte[0x200];
            buf[0] = 0x4D; buf[1] = 0x5A; // MZ
            BitConverter.GetBytes(0x80).CopyTo(buf, 0x3C);
            buf[0x80] = 0x50; buf[0x81] = 0x45; // PE\0\0
            BitConverter.GetBytes(timestamp).CopyTo(buf, 0x80 + 8);
            BitConverter.GetBytes(imageSize).CopyTo(buf, 0x80 + 24 + 56);
            File.WriteAllBytes(path, buf);
        }

        static void ToolsAndQolTests(string temp, string shot) {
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
                Check(pRes.SettingsWritten >= 4 && IniFile.Read(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"))["ExtraPerf"]["Preset"] == "8",
                    "Handheld 60 profile writes ExtraPerf Preset=8 cleanly");

                var perfOnly = ProfileStore.GetBuiltInProfiles().First(p => p.Id == "builtin:perfonly");
                ProfileStore.Apply(perfOnly, lib, settings);
                Check(!lib.Read().First(m => m.ModuleKey == "BossRematch").Enabled && lib.Read().First(m => m.ModuleKey == "EngineFix").Enabled,
                    "Performance Only profile disables gameplay modules while keeping EngineFix on");

                var custom = ProfileStore.SnapshotCurrent("My Custom Lab", lib, settings);
                ProfileStore.SaveCustom(folder, custom);
                string exportPath = Path.Combine(temp, "exported-profile.json");
                ProfileStore.ExportToFile(custom, exportPath);
                var reimported = ProfileStore.ImportFromFile(folder, exportPath);
                Check(reimported.Name == "My Custom Lab" && ProfileStore.ListAll(folder).Any(p => p.Name == "My Custom Lab"),
                    "custom profiles save, export to JSON, and re-import cleanly");

                // 2. ActivityLog + HealthCheck (DLC2 PE detect) + Support Zip (username scrubbing + activity log) + Issue Markdown
                ActivityLog.Record(folder, "MOD_TOGGLE", "Testing " + Home + "SecretPlayer\\Nioh3 toggle");
                var health = DiagnosticsBundle.RunHealthCheck(folder, lib, kb);
                Check(health.DetectedPatch == "DLC2 (v3.00.01)" && health.ErrorCount == 0,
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
                Check(bundle.FilesIncluded >= 3 && hasHealth && hasAct && !leakedUser
                    && issueMd.Contains("DLC2 (v3.00.01)") && issueMd.Contains("MOD_TOGGLE") && !issueMd.Contains("SecretPlayer"),
                    "Support Zip & Report Issue bundle health report + activity log and scrub usernames");

                // 3. Reversible Launch Vanilla + Restore Mods with SHA256 verification
                string dinputHash = Hash(Path.Combine(folder, "dinput8.dll"));
                string engHash = Hash(Path.Combine(folder, "Nioh3Engine.asi"));
                var van = VanillaLaunch.EnterVanillaMode(folder);
                Check(van.IsVanilla && VanillaLaunch.IsVanillaMode(folder)
                    && !File.Exists(Path.Combine(folder, "dinput8.dll"))
                    && File.Exists(Path.Combine(folder, "dinput8.dll" + VanillaLaunch.ParkedSuffix)),
                    "EnterVanillaMode sidelines loader files with SHA256 journal");
                var rest = VanillaLaunch.RestoreMods(folder);
                Check(!rest.IsVanilla && !VanillaLaunch.IsVanillaMode(folder)
                    && Hash(Path.Combine(folder, "dinput8.dll")) == dinputHash
                    && Hash(Path.Combine(folder, "Nioh3Engine.asi")) == engHash,
                    "RestoreMods returns exact byte-for-byte loader files and cleans journal");

                // 4. Named Save Snapshots + size-drop warning + auto-backup before restore
                var s1 = SaveSnapshotStore.Create("Pre-DLC2");
                Check(s1.Snapshot != null && !s1.SizeDropWarning && s1.Snapshot.FileCount == 1,
                    "SaveSnapshot creates labeled backup cleanly");
                // Shrink save >25% to verify size-drop guardrail
                File.WriteAllBytes(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN"), new byte[512]);
                var s2 = SaveSnapshotStore.Create("Shrunk Save");
                Check(s2.SizeDropWarning, "SaveSnapshot flags >25% save-size drop warning");
                SaveSnapshotStore.Restore(s1.Snapshot);
                Check(new FileInfo(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN")).Length == 4096
                    && SaveSnapshotStore.List().Any(x => x.Label == "Auto-backup before restore"),
                    "SaveSnapshot restore recovers original bytes and creates automatic safety backup first");

                string fakeLib = Path.Combine(temp, "savelib-fake");
                string fakeSlotData = Path.Combine(fakeLib, "slots", "BossLab", "data", "Savedata", "123456");
                Directory.CreateDirectory(fakeSlotData);
                File.WriteAllBytes(Path.Combine(fakeSlotData, "SAVEDATA00.BIN"), Enumerable.Repeat((byte)0x5A, 2048).ToArray());
                File.WriteAllText(Path.Combine(fakeLib, "active.txt"), "BossLab", new UTF8Encoding(false));
                SaveSnapshotStore.LibraryRootOverride = fakeLib;

                var liveSum = SaveSnapshotStore.InspectLiveSaves();
                Check(liveSum.Exists && liveSum.TotalFiles == 1 && liveSum.Slots.Count == 1,
                    "SaveSnapshotStore.InspectLiveSaves discovers live Nioh 3 save slots");
                var libSlots = SaveSnapshotStore.ListInGameLibrarySlots();
                Check(libSlots.Count == 1 && libSlots[0].Name == "BossLab" && libSlots[0].IsActive,
                    "SaveSnapshotStore.ListInGameLibrarySlots reads shared in-game Save Manager library");
                string expZip = Path.Combine(temp, "snap-export.zip");
                SaveSnapshotStore.ExportZip(s1.Snapshot, expZip);
                Check(File.Exists(expZip) && new FileInfo(expZip).Length > 100,
                    "SaveSnapshotStore.ExportZip writes portable zip backup");
                SaveSnapshotStore.RestoreInGameLibrarySlot(libSlots[0]);
                Check(new FileInfo(Path.Combine(fakeSave, "123456", "SAVEDATA00.BIN")).Length == 2048
                    && SaveSnapshotStore.List().Any(x => x.Label.Contains("BossLab")),
                    "RestoreInGameLibrarySlot switches live saves and creates automatic safety backup first");
                SaveSnapshotStore.Delete(s2.Snapshot);
                Check(!SaveSnapshotStore.List().Any(x => x.Id == s2.Snapshot.Id),
                    "SaveSnapshotStore.Delete removes backup snapshot without touching live saves");

                // 5. Offline UpdateChecker + Tools & Saves tab UI + PNG capture
                UpdateChecker.FetchJsonOverride = () =>
                    "{\"tag_name\":\"v1.9.26\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v1.9.26\",\"body\":\"- Fixed frame pacing\\n- Added Shrine Tools tab\"}";
                var upd = UpdateChecker.Check(folder);
                Check(upd != null && upd.UpdateAvailable && upd.LatestVersion == "1.9.26" && upd.Highlights.Count == 2,
                    "UpdateChecker detects newer semver release and parses changelog highlights offline");

                var desktop = new Desktop(Path.Combine(temp, "tools-ui.txt"), null, false);
                desktop.Select(folder, false);
                desktop.ApplyUpdateInfo(upd);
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

                string toolsShot = Path.Combine(Path.GetDirectoryName(shot), "shrine-tools.png");
                using (var child = Process.Start(new ProcessStartInfo {
                    FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                    Arguments = "--root \"" + folder + "\" --tab tools --shot \"" + toolsShot + "\""
                })) {
                    child.WaitForExit();
                    Check(child.ExitCode == 0 && new FileInfo(toolsShot).Length > 8000,
                        "tools tab capture is a real png");
                }
            } finally {
                SaveSnapshotStore.SaveRootOverride = null;
                SaveSnapshotStore.StoreRootOverride = null;
                SaveSnapshotStore.LibraryRootOverride = null;
                UpdateChecker.FetchJsonOverride = null;
                LiveBridge.GameRunningOverride = null;
            }
        }

        // Tools > Folders & files: every path comes from the same resolution the rest of Mod Forge uses.
        // ---- The tidy folder (EngineLayout): shared vectors + every reader/writer on a fake tidy install ----
        static void EngineLayoutTests(string temp) {
            string vectors = FindRepoFile(Path.Combine("release", "tests", "engine_layout_vectors.tsv"));
            if (vectors != null) {
                int ran = 0;
                var wrong = new List<string>();
                foreach (string line in File.ReadAllLines(vectors, Encoding.UTF8)) {
                    if (line.Length == 0 || line[0] == '#') continue;
                    string[] c = line.Split('\t');
                    string got;
                    if (c[0] == "detect") got = EngineLayout.IsTidy(c[1] == "1", c[2] == "1", c[3] == "1") ? "tidy" : "classic";
                    else if (c[0] == "folder") got = EngineLayout.DecodeModsFolder(c[1] == "-" ? "" : c[1]) ?? "-";
                    else if (c[0] == "encode") got = EngineLayout.EncodeModsFolder(c[1]);
                    else {
                        bool tidy = c[1] != "classic";
                        string engine = tidy ? "C:\\G\\Nioh3Engine" : "C:\\G";
                        got = new EngineLayout { Game = "C:\\G", Engine = engine, Tidy = tidy, Mods = c[1] == "moved" ? "D:\\M" : engine + "\\Mods" }.Target(c[2]);
                    }
                    ran++;
                    if (got != c[c.Length - 1]) wrong.Add(line + " -> " + got);
                }
                Check(ran > 50 && wrong.Count == 0, "EngineLayout follows all shared layout vectors (" + ran + ") " + string.Join(" | ", wrong));
            }
            string im = FindRepoFile(Path.Combine("release", "install_mod.py"));
            if (im != null) {
                var missing = System.Text.RegularExpressions.Regex.Matches(File.ReadAllText(im), @"[/""](Nioh3[A-Za-z]+)\.(?:dll|asi)""")
                    .Cast<System.Text.RegularExpressions.Match>().Select(m => m.Groups[1].Value).Distinct()
                    .Where(s => !EngineLayout.Stems.Contains(s)).ToList();
                Check(missing.Count == 0, "EngineLayout knows every module name of install_mod.py " + string.Join(", ", missing));
            }

            foreach (bool moved in new[] { false, true }) {
                string tag = moved ? "tidy, Mods folder elsewhere: " : "tidy: ";
                string game = Path.Combine(temp, moved ? "tidy-moved" : "tidy-game", "Nioh3 \u00f6");
                string home = Path.Combine(game, "Nioh3Engine");
                string mods = moved ? Path.Combine(temp, "Mods \u30c7\u30c3\u30ad 100%") : Path.Combine(home, "Mods");
                Directory.CreateDirectory(Path.Combine(home, "Common"));
                Directory.CreateDirectory(Path.Combine(home, "Performance", "EngineFix"));
                Directory.CreateDirectory(Path.Combine(mods, "Training"));
                Directory.CreateDirectory(Path.Combine(game, "Mods", "LooseOutfit"));
                WriteFakePe(Path.Combine(game, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
                File.WriteAllText(Path.Combine(game, "dinput8.dll"), "MZ Ultimate-ASI-Loader");
                File.WriteAllText(Path.Combine(game, "Nioh3Engine.asi"), "ENGINE");
                File.WriteAllText(Path.Combine(game, "Other.asi"), "OTHER");
                File.WriteAllText(Path.Combine(home, "Common", "Core.dll"), "CORE");
                string ini = Path.Combine(home, "Nioh3Engine.ini");
                File.WriteAllText(ini, "[Mods]\r\nTraining=1\r\n[Paths]\r\nModsFolder=" + (moved ? EngineLayout.EncodeModsFolder(mods) : "") + "\r\n");
                File.WriteAllText(Path.Combine(home, "Performance", "EngineFix", "Nioh3EngineFix.dll"), "EF");
                string dll = Path.Combine(mods, "Training", "Nioh3Training.dll"), tini = Path.Combine(mods, "Training", "Nioh3Training.ini");
                File.WriteAllText(dll, "TRAINING");
                File.WriteAllText(tini, "[Training]\r\nMine=7\r\n");
                File.WriteAllText(Path.Combine(mods, "Training", Library.ManifestFile), "[Module]\r\nName=Training\r\n");

                var l = EngineLayout.Of(game);
                Check(l.Tidy && l.Engine == home && l.Mods == mods && l.MissingMods == null, tag + "found, with its Mods folder");
                Check(EngineLayout.At(game, "Mods/Training/Nioh3Training.dll") == dll && EngineLayout.At(game, "Nioh3Engine.ini") == ini
                    && EngineLayout.At(game, "shrine-names.json") == Path.Combine(home, "shrine-names.json")
                    && EngineLayout.At(game, "package", "root.rdb") == Path.Combine(game, "package", "root.rdb")
                    && EngineLayout.At(game, "Nioh3Engine.asi") == Path.Combine(game, "Nioh3Engine.asi")
                    && EngineLayout.At(game, "Other.asi.shrine-disabled") == Path.Combine(game, "Other.asi.shrine-disabled"),
                    tag + "our files in Nioh3Engine, game files and .asi in the game folder");
                Check(EngineLayout.Rel(game, dll) == @"Mods\Training\Nioh3Training.dll" && EngineLayout.Rel(game, ini) == "Nioh3Engine.ini"
                    && EngineLayout.Rel(game, Path.Combine(game, "Nioh3.exe")) == "Nioh3.exe" && EngineLayout.Rel(game, temp) == null
                    && EngineLayout.Inside(game, dll) && !EngineLayout.Inside(game, Path.Combine(temp, "x.dll")), tag + "names below the game folder and back");
                Check(EngineLayout.FindGame(home) == game && EngineLayout.FindGame(home + "\\") == game && EngineLayout.FindGame(game) == game
                    && EngineLayout.FindGame(mods) == null, tag + "Mod Forge inside Nioh3Engine finds the game");

                var lib = new Library(game);
                var list = lib.Read();
                Mod training = list.FirstOrDefault(m => m.IsModule && m.ModuleKey == "Training");
                Check(training != null && training.Enabled && list.Any(m => m.Name == "Other.asi"), tag + "module and other .asi are listed");
                if (training == null) continue;
                lib.Toggle(training);
                bool off = File.ReadAllText(ini).Contains("Training=0") && !File.Exists(Path.Combine(game, "Nioh3Engine.ini"));
                lib.Toggle(lib.Read().First(m => m.IsModule && m.ModuleKey == "Training"));
                Check(off && File.ReadAllText(ini).Contains("Training=1"), tag + "a switch writes Nioh3Engine\\Nioh3Engine.ini");
                Mod other = lib.Read().First(m => m.Name == "Other.asi");
                lib.Toggle(other);
                Check(!File.Exists(Path.Combine(game, "Other.asi")) && File.Exists(Path.Combine(game, "Other.asi" + Library.Parked)), tag + "another .asi is switched off in the game folder");

                string zip = Path.Combine(temp, "tidy-update.zip");
                WriteZip(zip, new[] { "dinput8.dll", "Nioh3Engine.asi", "Nioh3Engine.ini", "Common/Core.dll", "Performance/EngineFix/Nioh3EngineFix.dll",
                        "Mods/Training/Nioh3Training.dll", "Mods/Training/Nioh3Training.ini", "Mods/Training/manifest.ini" },
                    new[] { "MZ Ultimate-ASI-Loader v2", "ENGINE2", "[Mods]\r\nTraining=1\r\n", "CORE2", "EF2", "TRAINING2", "[Training]\r\nMine=0\r\n", "[Module]\r\nName=Training\r\n" }
                        .Select(s => Encoding.ASCII.GetBytes(s)).ToArray());
                UpdateChecker.ApplyModZipUpdate(game, zip, "9.9.9");
                Check(File.ReadAllText(dll) == "TRAINING2" && File.ReadAllText(Path.Combine(home, "Common", "Core.dll")) == "CORE2"
                    && File.ReadAllText(Path.Combine(game, "Nioh3Engine.asi")) == "ENGINE2" && File.ReadAllText(tini).Contains("Mine=7")
                    && EngineLayout.Of(game).Mods == mods, tag + "a zip update lands in the same places and keeps settings");
                TidyBodyPlanCheck(game, home, tag);
                Check(!Directory.Exists(Path.Combine(game, "Common")) && !Directory.Exists(Path.Combine(game, "Performance"))
                    && !Directory.Exists(Path.Combine(game, "Mods", "Training")) && Directory.Exists(Path.Combine(game, "Mods", "LooseOutfit"))
                    && Directory.GetDirectories(game, "shrine-*").Length == 0 && Directory.GetFiles(game).Select(Path.GetFileName)
                        .All(f => new[] { "Nioh3.exe", "dinput8.dll", "Nioh3Engine.asi", "Other.asi" + Library.Parked }.Contains(f)),
                    tag + "nothing of ours lands in the game folder: " + string.Join(", ", Directory.GetFileSystemEntries(game).Select(Path.GetFileName)));

                var locs = ForgeFolders.Resolve(game, Path.Combine(temp, "tidy-state", "game-folder.txt"));
                Check(locs.Any(x => x.Label == "Mod folder" && x.Path == home) && locs.Any(x => x.Label == "Mods" && x.Path == mods && x.Exists),
                    tag + "Tools > Folders shows the mod folder and the Mods folder");
                string saved = Path.Combine(temp, "tidy-state", moved ? "m.txt" : "t.txt");
                var d = new Desktop(saved, null, false);
                d.Select(home, true);
                Check(d.ConnectedRoot == game && File.ReadAllText(saved) == game, tag + "choosing the Nioh3Engine folder opens the game above it");
                d.Window.Close();
            }

            string gone = Path.Combine(temp, "tidy-gone");
            Directory.CreateDirectory(Path.Combine(gone, "Nioh3Engine", "Mods"));
            File.WriteAllText(Path.Combine(gone, "Nioh3Engine", "Nioh3Engine.ini"), "[Paths]\r\nModsFolder=" + Path.Combine(temp, "not-there") + "\r\n");
            var g = EngineLayout.Of(gone);
            Check(g.Tidy && g.Mods == Path.Combine(gone, "Nioh3Engine", "Mods") && g.MissingMods == Path.Combine(temp, "not-there"),
                "tidy: a Mods folder that is not there is reported and the own one used, as in the game");
            Directory.CreateDirectory(Path.Combine(gone, "Common"));
            File.WriteAllText(Path.Combine(gone, "Common", "Core.dll"), "x");
            Check(!EngineLayout.Of(gone).Tidy, "a classic install beside a Nioh3Engine folder stays classic");
        }

        // Outfit Body: the plan the in-game menu reads and the overrides in skin.json are read and written in Nioh3Engine
        static void TidyBodyPlanCheck(string game, string home, string tag) {
            string skinDir = Path.Combine(home, RdbSkins.SkinsFolder, "tidy-body"), manifest = Path.Combine(skinDir, RdbSkins.SkinManifestName);
            Directory.CreateDirectory(skinDir);
            File.WriteAllText(manifest, "{\"schema\":1,\"slug\":\"tidy-body\",\"displayName\":\"Tidy\",\"kind\":\"loose\",\"enabled\":false}");
            bool saved = RdbSkins.SetBodyOverrides(game, "tidy-body", 0x5u, 0x24000u);
            var rec = RdbSkins.LoadSkin(game, "tidy-body");
            var table = new byte[8 + 20];
            table[1] = 0x22; table[2] = 0x04; table[3] = 0x20; table[4] = 1;
            Buffer.BlockCopy(BitConverter.GetBytes(0xAAAA0001u), 0, table, 8, 4);
            var sm = BodyPartMasks.LoadSkinMasks(skinDir, rec);
            sm.ReplacedKeys.Add(0xAAAA0001u);
            string plan = Path.Combine(home, BodyPlan.FileName);
            BodyPlan.Write(game, table, new[] { sm });
            var baked = BodyPlan.ReadBaked(game);
            rec.Enabled = true;   // in memory only: Stale compares the outfits that are On with the plan
            bool fresh = !BodyPlan.Stale(game, new[] { rec });
            bool there = File.Exists(plan) && File.ReadAllText(manifest).Contains("\"bodyShow\":147456");
            BodyPlan.Write(game, table, new BodyPartMasks.SkinMasks[0]);
            Check(saved && rec.BodyHide == 0x5u && rec.BodyShow == 0x24000u && there && fresh && baked != null && baked.ContainsKey("tidy-body")
                && baked["tidy-body"][0] == 0x5u && baked["tidy-body"][1] == 0x24000u && !File.Exists(plan)
                && !File.Exists(Path.Combine(game, BodyPlan.FileName)) && !Directory.Exists(Path.Combine(game, RdbSkins.SkinsFolder)),
                tag + "the outfit Body plan and overrides are read and written in Nioh3Engine");
        }

        static void ForgeFoldersTests(string temp) {
            string folder = Path.Combine(temp, "folders-game");
            string fakeSave = Path.Combine(temp, "folders-save");
            string fakeSnaps = Path.Combine(temp, "folders-snaps");
            string settings = Path.Combine(temp, "folders-state", "game-folder.txt");
            string ef = Path.Combine(folder, "Performance", "EngineFix");
            Directory.CreateDirectory(ef);
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3CrashReports"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", ".hidden"));
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));
            Directory.CreateDirectory(Path.Combine(folder, RdbSkins.SkinsFolder));
            Directory.CreateDirectory(Path.Combine(folder, "package"));
            Directory.CreateDirectory(Path.Combine(folder, "shrine-update-backup-20250101-000000"));
            Directory.CreateDirectory(Path.Combine(folder, "shrine-update-backup-20260301-120000"));
            Directory.CreateDirectory(fakeSave);
            WriteFakePe(Path.Combine(folder, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.asi"), "ENGINE");
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.ini"), "[Mods]\r\nTraining=1\r\n");
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.log"), "loaded\r\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.dll"), "EF");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.ini"), "[Overlay]\r\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.log"), "ef\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"), "[Training]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", Library.ManifestFile), "[Module]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.ini"), "[Boss]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", ".hidden", "Skip.ini"), "");
            File.WriteAllText(Path.Combine(folder, "plugins", "SomePlugin.ini"), "");
            File.WriteAllText(Path.Combine(folder, "package", "root.rdb" + RdbSkins.OrigSuffix), "RDB");

            SaveSnapshotStore.SaveRootOverride = fakeSave;
            SaveSnapshotStore.StoreRootOverride = fakeSnaps;
            try {
                var locs = ForgeFolders.Resolve(folder, settings);
                Func<string, ForgeLocation> by = label => locs.FirstOrDefault(l => l.Label == label);
                Func<string, string> rel = r => Path.Combine(folder, r);
                Check(by("Nioh 3 game folder") != null && by("Nioh 3 game folder").Path == Path.GetFullPath(folder) && by("Nioh 3 game folder").Exists,
                    "Folders: game folder is the chosen Nioh 3 folder");
                Check(by("Mods").Path == rel("Mods") && by("Mods").Exists && by("Performance\\EngineFix").Path == ef && by("Performance\\EngineFix").Exists,
                    "Folders: Mods and Performance\\EngineFix resolve inside the game folder");
                var fps = by("Performance\\FpsShaders");
                Check(fps.Path == rel(Path.Combine("Performance", "FpsShaders")) && !fps.Exists,
                    "Folders: a missing FpsShaders folder is listed as not found, with its path kept");
                Check(by("plugins").Exists && !by("scripts").Exists && by("scripts").Path == rel("scripts") && by("update").Path == rel("update"),
                    "Folders: plugins/scripts/update are the ASI loader folders");
                Check(by("Outfit mods (" + RdbSkins.SkinsFolder + ")").Path == rel(RdbSkins.SkinsFolder) && by("Outfit mods (" + RdbSkins.SkinsFolder + ")").Exists,
                    "Folders: outfit mods folder is <game>\\shrine-skins");
                Check(by("Loose File Loader folder (mods)").Path == rel("mods") && by("Loose File Loader folder (mods)").Exists,
                    "Folders: Loose File Loader folder is <game>\\mods (same folder as Mods on Windows)");

                var inis = locs.Where(l => l.Group == ForgeFolders.GroupInis).ToList();
                var iniPaths = new HashSet<string>(inis.Select(l => l.Path), StringComparer.OrdinalIgnoreCase);
                Check(inis.Count == 5 && inis.All(l => l.IsFile && l.Exists)
                    && iniPaths.Contains(rel("Nioh3Engine.ini")) && iniPaths.Contains(Path.Combine(ef, "Nioh3EngineFix.ini"))
                    && iniPaths.Contains(rel(Path.Combine("Mods", "Training", "Nioh3Training.ini")))
                    && iniPaths.Contains(rel(Path.Combine("Mods", "BossRematch", "Nioh3BossRematch.ini")))
                    && iniPaths.Contains(rel(Path.Combine("plugins", "SomePlugin.ini"))),
                    "Folders: one button per mod ini (root, module folders, plugins), manifest.ini and dot-folders skipped");
                Check(by("Nioh3Training.ini").Description.Contains("Training & Practice Suite")
                    && by("Nioh3Engine.ini").Description.Contains("[Mods]"),
                    "Folders: ini rows carry a one-line description naming the mod");

                Check(by("Nioh3EngineFix.log") != null && by("Nioh3EngineFix.log").Path == Path.Combine(ef, "Nioh3EngineFix.log")
                    && by("Nioh3Engine.log") != null && by("Nioh3Engine.log").Group == ForgeFolders.GroupLogs,
                    "Folders: log files are listed from the game and module folders");
                Check(by("Crash reports (Nioh3CrashReports)").Path == rel("Nioh3CrashReports") && by("Crash reports (Nioh3CrashReports)").Exists
                    && by("Sent reports (Nioh3Reports)").Path == rel("Nioh3Reports"),
                    "Folders: crash records and sent reports are in the engine folder, where the Reports tool writes them");
                Check(by("Mod Forge crash logs").Path == Path.Combine(Path.GetDirectoryName(settings), "crashes")
                    && by("Mod Forge data folder").Path == Path.GetDirectoryName(settings),
                    "Folders: Mod Forge data and crash-log folders follow CrashGuard.StateDir");
                Check(by("Nioh 3 save folder").Path == fakeSave && by("Nioh 3 save folder").Exists
                    && by("Save backups (snapshots)").Path == fakeSnaps,
                    "Folders: save folder and save backups come from SaveSnapshotStore");
                Check(by("Latest mod update backup").Path == rel("shrine-update-backup-20260301-120000") && by("Latest mod update backup").Exists,
                    "Folders: latest mod update backup is the newest shrine-update-backup-*");
                Check(by("Original root.rdb").IsFile && by("Original root.rdb").Exists && !by("Old .asi backups").Exists,
                    "Folders: original root.rdb backup found, missing Nioh3-old-asi-backup is not");

                // a folder without Performance\EngineFix: the reports are in the same place
                string l1 = Path.Combine(temp, "folders-l1");
                Directory.CreateDirectory(Path.Combine(l1, "Nioh3CrashReports"));
                File.WriteAllText(Path.Combine(l1, "Nioh3EngineFix.asi"), "EF");
                Check(ForgeFolders.CrashReportsDir(l1) == Path.Combine(l1, "Nioh3CrashReports"),
                    "Folders: crash reports do not need Engine Fix");
                var l1Locs = ForgeFolders.Resolve(l1, settings);
                Check(l1Locs.Any(l => l.Label == "Latest mod update backup" && l.Path == null && !l.Exists)
                    && l1Locs.Any(l => l.Label == "Performance\\EngineFix" && !l.Exists),
                    "Folders: a game folder with no update backup lists it as not found (no throw)");

                var none = ForgeFolders.Resolve(null, settings);
                Check(none.Any(l => l.Label == "Nioh 3 game folder" && l.Path == null && !l.Exists)
                    && !none.Any(l => l.Group == ForgeFolders.GroupInis)
                    && none.Any(l => l.Label == "Nioh 3 save folder" && l.Path == fakeSave),
                    "Folders: with no game folder, game rows are not found and Mod Forge rows still resolve");

                var dirCmd = ForgeFolders.ExplorerCommand(ef + "\\", false);
                var fileCmd = ForgeFolders.ExplorerCommand(Path.Combine(ef, "Nioh3EngineFix.ini"), true);
                Check(dirCmd.FileName.EndsWith("explorer.exe", StringComparison.OrdinalIgnoreCase) && dirCmd.Arguments == "\"" + ef + "\""
                    && fileCmd.Arguments == "/select,\"" + Path.Combine(ef, "Nioh3EngineFix.ini") + "\"",
                    "Folders: explorer.exe opens folders by path and files with /select,");
                string msg;
                Check(!ForgeFolders.Open(fps, out msg) && !string.IsNullOrEmpty(msg) && !ForgeFolders.Open(none[0], out msg),
                    "Folders: opening a missing place reports it and does not throw");

                var desktop = new Desktop(Path.Combine(temp, "folders-ui.txt"), null, false);
                desktop.Select(folder, false);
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
            } finally {
                SaveSnapshotStore.SaveRootOverride = null;
                SaveSnapshotStore.StoreRootOverride = null;
            }
        }

        static void CancelModScalingTests(string temp) {
            // Simulate a real player dropping ren-/nioh3-cancel-mod (dinput8.dll + cancel.ini) alongside
            // Layout-2 + Nioh3SkillMod + YokaiMorphRevival + OptiScaler + ReShade!
            string folder = Path.Combine(temp, "scaling-all-mods");
            Directory.CreateDirectory(Path.Combine(folder, "Common"));
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));

            WriteFakePe(Path.Combine(folder, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
            byte[] ualBytes = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-REAL-LOADER");
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), ualBytes);
            string ualHashBefore = Hash(Path.Combine(folder, "dinput8.dll"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Common", "Core.dll"), Encoding.ASCII.GetBytes("CORE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILL"));
            File.WriteAllBytes(Path.Combine(folder, "plugins", "YokaiMorphRevival.dll"), Encoding.ASCII.GetBytes("YOKAI"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("OPTISCALER"));

            File.WriteAllText(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.ini"),
                "[Menu]\r\nEnabled = 1\r\nKey = F10\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.ini"),
                "[Menu]\r\nOverlay = 1\r\nHotkey = F7\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"),
                "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 120\r\nBugKey = 119\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "general:\r\n  menu_key: F5\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"),
                "[General]\r\nEnabled=1\r\nKbmYokaiModKey=LAlt\r\nKbmShrineMenuKey=L\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "OptiScaler.ini"),
                "[Menu]\r\nOverlayMenu=auto\r\nShortcutKey=auto\r\nFGShortcutKey=auto\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "ReShade.ini"),
                "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n", new UTF8Encoding(false));

            // Create ren-/nioh3-cancel-mod style drop folder (standalone non-UAL dinput8.dll + cancel.ini with commented ; hotkey_vk=118)
            string cancelDrop = Path.Combine(temp, "nioh3-cancel-mod-drop");
            Directory.CreateDirectory(cancelDrop);
            byte[] cancelProxyBytes = Encoding.ASCII.GetBytes("NIOH3-CANCEL-MOD-PROXY-DLL-v2.2");
            File.WriteAllBytes(Path.Combine(cancelDrop, "dinput8.dll"), cancelProxyBytes);
            File.WriteAllText(Path.Combine(cancelDrop, "cancel.ini"),
                "[cancel]\r\ndodge=1\r\nmist=1\r\n; hotkey_vk=118 ; toggle key (118 = F7)\r\n", new UTF8Encoding(false));

            var lib = new Library(folder);
            Check(lib.LooksLikeProxyModPack(cancelDrop), "detects ren-/nioh3-cancel-mod standalone dinput8.dll proxy folder");
            string msg = lib.ImportProxyModPack(cancelDrop);
            Check(Hash(Path.Combine(folder, "dinput8.dll")) == ualHashBefore
                && File.Exists(Path.Combine(folder, "cancel.asi.shrine-off"))
                && File.ReadAllBytes(Path.Combine(folder, "cancel.asi.shrine-off")).SequenceEqual(cancelProxyBytes)
                && File.Exists(Path.Combine(folder, "cancel.ini"))
                && msg.Contains("cancel.asi"),
                "auto-names cancel-mod proxy to cancel.asi.shrine-off, copies cancel.ini, and keeps UAL dinput8.dll untouched");

            // Also verify direct file drop (dinput8.dll path directly) works via ZIP too
            string cancelZip = Path.Combine(temp, "nioh3-cancel-mod-v2.2.zip");
            WriteZip(cancelZip, new[] { "dist/dinput8.dll", "dist/cancel.ini" },
                new[] { cancelProxyBytes, Encoding.UTF8.GetBytes("[cancel]\r\ndodge=1\r\n") });
            Check(lib.LooksLikeProxyModPack(cancelZip), "detects nested dist/dinput8.dll proxy mod inside a dropped ZIP");

            // Turn cancel.asi ON and verify F7 clash with BossRematch + Home clash with OptiScaler/ReShade are BOTH detected & auto-resolved!
            var cancelMod = lib.Read().First(m => m.Name == "cancel.asi");
            lib.Toggle(cancelMod);
            var kb = new KeybindStore(folder);
            kb.Reload(lib, new SettingsStore(folder));
            Check(kb.Conflicts.Any(c => c.CanonicalKey == "KB:F7" && c.Entries.Any(e => e.IniDisplay == "cancel.ini")),
                "auto-detects cancel.ini commented default hotkey_vk=118 (F7) clashing with BossRematch F7");

            var resolved = kb.AutoResolveConflicts();
            var cancelIniDisk = IniFile.Read(Path.Combine(folder, "cancel.ini"));
            Check(resolved.ResolvedCount >= 2 && kb.Conflicts.Count == 0
                && cancelIniDisk.ContainsKey("cancel") && cancelIniDisk["cancel"].ContainsKey("hotkey_vk")
                && cancelIniDisk["cancel"]["hotkey_vk"] != "118",
                "AutoResolve writes non-conflicting hotkey_vk into cancel.ini and clears all conflicts across all 6 mod ecosystems");
        }

        static void ThirdPartySettingsTests(string temp) {
            string folder = Path.Combine(temp, "thirdparty-settings");
            Directory.CreateDirectory(folder);
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 0x90, 0x00 });

            // 1. cancel.ini with commented defaults
            File.WriteAllText(Path.Combine(folder, "cancel.ini"),
                "[cancel]\r\n; dodge=1 allows dodge cancel\r\ndodge=1\r\nmist=1\r\nhotkey_vk=122\r\n; block=0 ; allow ki pulse state\r\n; enabled_at_start=0 ; start active\r\n",
                new UTF8Encoding(false));

            // 2. plugins\YokaiMorphRevival.ini with toggles, floats, strings
            File.WriteAllText(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"),
                "[General]\r\n; Master switch\r\nEnabled=1\r\n; Aim mode string\r\nAimMode=DoubleTapLT_Or_LTL3\r\n; Super armor during morph\r\nEnableSuperArmor=1\r\nMorphDamageMultiplier=0.50\r\n",
                new UTF8Encoding(false));

            // 3. Nioh3SkillMod\SkillMod.default.yaml (no SkillMod.yaml yet)
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "# Nioh 3 Skill Mod options\n"
                + "general:\n"
                + "  writes: live            # live = apply to game\n"
                + "  spirit_hold: no         # yes = held only\n"
                + "items:\n"
                + "  additional_flick_s_inputs: on    # CT 53 Additional flick inputs\n"
                + "  qol_and_balance_changes:\n"
                + "    enabled: on    # CT 55 QoL and balance changes\n"
                + "    sword:\n"
                + "      faster_dashq_q_q: on    # CT 54 Faster dashQ,Q,Q\n",
                new UTF8Encoding(false));

            // 4. Corrupt binary INI must be ignored fail-soft
            File.WriteAllBytes(Path.Combine(folder, "corrupt_mod.ini"), new byte[] { 0x00, 0xFF, 0xFE, 0x01, 0x02 });

            var store = new SettingsStore(folder);
            var cancelCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Cancel Mod");
            var yokaiCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Yokai Morph Revival");
            var skillCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Nioh 3 Skill Mod");
            Check(cancelCat != null && yokaiCat != null && skillCat != null,
                "auto-discovers Cancel Mod, Yokai Morph Revival (plugins), and Nioh 3 Skill Mod (YAML) under Installed Mods");

            var blockItem = cancelCat.Items.FirstOrDefault(i => i.Key == "block");
            var dodgeItem = cancelCat.Items.FirstOrDefault(i => i.Key == "dodge");
            Check(dodgeItem != null && dodgeItem.Kind == SettingKind.Toggle && dodgeItem.IsToggleOn()
                && blockItem != null && blockItem.Kind == SettingKind.Toggle && !blockItem.IsToggleOn(),
                "cancel.ini exposes active dodge=1 and commented-out default block=0 as toggles");

            store.SetValue(dodgeItem, "0");
            store.SetValue(blockItem, "1");
            var cancelDisk = IniFile.Read(Path.Combine(folder, "cancel.ini"));
            Check(cancelDisk["cancel"]["dodge"] == "0" && cancelDisk["cancel"]["block"] == "1",
                "toggling cancel.ini active and commented-default keys writes cleanly to cancel.ini");

            var aimItem = yokaiCat.Items.FirstOrDefault(i => i.Key == "AimMode");
            var armorItem = yokaiCat.Items.FirstOrDefault(i => i.Key == "EnableSuperArmor");
            Check(aimItem != null && aimItem.Kind == SettingKind.Text
                && armorItem != null && armorItem.Kind == SettingKind.Toggle && armorItem.Help.Contains("Super armor"),
                "plugins/YokaiMorphRevival.ini infers Text for AimMode, Toggle + comment help for EnableSuperArmor");

            store.SetValue(aimItem, "Toggle_LTRT");
            store.SetValue(armorItem, "0");
            var yokaiDisk = IniFile.Read(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"));
            Check(yokaiDisk["General"]["AimMode"] == "Toggle_LTRT" && yokaiDisk["General"]["EnableSuperArmor"] == "0",
                "editing YokaiMorphRevival.ini Text and Toggle saves atomically");

            var swordItem = skillCat.Items.FirstOrDefault(i => i.YamlPathKey == "items.qol_and_balance_changes.sword.faster_dashq_q_q");
            var holdItem = skillCat.Items.FirstOrDefault(i => i.YamlPathKey == "general.spirit_hold");
            Check(swordItem != null && swordItem.Kind == SettingKind.Toggle && swordItem.Label == "Faster dashQ,Q,Q"
                && holdItem != null && holdItem.Kind == SettingKind.Toggle && holdItem.ToggleTrueRaw == "yes",
                "SkillMod.default.yaml parses nested CT titles as labels and yes/no + on/off toggles");

            store.SetValue(swordItem, "off");
            store.SetValue(holdItem, "yes");
            string skillYamlPath = Path.Combine(folder, "Nioh3SkillMod", "SkillMod.yaml");
            string skillText = File.Exists(skillYamlPath) ? File.ReadAllText(skillYamlPath, Encoding.UTF8) : "";
            Check(File.Exists(skillYamlPath)
                && skillText.Contains("faster_dashq_q_q: off")
                && skillText.Contains("# CT 54 Faster dashQ,Q,Q")
                && skillText.Contains("spirit_hold: yes")
                && skillText.Contains("additional_flick_s_inputs: on"),
                "toggling SkillMod settings creates SkillMod.yaml from default and preserves comments and sibling keys");

            store.ResetCategory(skillCat);
            string resetText = File.ReadAllText(skillYamlPath, Encoding.UTF8);
            Check(resetText.Contains("faster_dashq_q_q: on") && resetText.Contains("spirit_hold: no"),
                "ResetCategory restores SkillMod.yaml back to SkillMod.default.yaml values");
        }

        // Skill Mod v2.2+ keeps its options in SkillMod_<ver>.yaml (runtime.lua: "SkillMod_" .. fileVer(packVersion()) .. ".yaml",
        // packVersion from scripts\manifest.lua entry id 1). Settings and Keybinds must read / write that file, not SkillMod.yaml.
        static void SkillModVersionedFileTests(string temp) {
            var utf = new UTF8Encoding(false);
            string defBody = "general:\n  menu_key: F5  # opens options\n  spirit_hold: no\nitems:\n  sample: on    # CT 50 Sample\n";

            // A. v2.2 layout: manifest says v2.2, only SkillMod.default.yaml + a stale v1.9-era SkillMod.yaml on disk
            string g = Path.Combine(temp, "skillmod-v22");
            string sd = Path.Combine(g, "Nioh3SkillMod");
            Directory.CreateDirectory(Path.Combine(sd, "scripts"));
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(g, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILLMOD"));
            File.WriteAllText(Path.Combine(sd, "scripts", "manifest.lua"),
                "return {\n  source = \"Nioh3_Skill_Mod_v2.2.ct\",\n  entries = {\n    {id = 1, description = \"Nioh 3 Skill Mod v2.2\", parent = nil},\n  }\n}\n", utf);
            File.WriteAllText(Path.Combine(sd, "SkillMod.default.yaml"), defBody, utf);
            File.WriteAllText(Path.Combine(sd, "SkillMod.yaml"), "general:\n  menu_key: F7\n  spirit_hold: yes\nitems:\n  sample: off\n", utf);
            File.WriteAllText(Path.Combine(sd, "SkillMod_v2.10.yaml"), "general:\n  menu_key: F8\n", utf);   // not this pack's version
            string v22 = Path.Combine(sd, "SkillMod_v2.2.yaml");
            Check(SkillModFiles.ActiveSettingsYaml(sd) == v22,
                "Skill Mod file = SkillMod_<manifest version>.yaml (v2.2), the exact rule of the mod's runtime.lua");

            var st = new SettingsStore(g);
            var cat = st.Categories.FirstOrDefault(c => c.Id == "SkillMod:SkillMod.yaml");
            var hold = cat == null ? null : cat.Items.FirstOrDefault(i => i.YamlPathKey == "general.spirit_hold");
            Check(cat != null && cat.IniPath == v22 && hold != null && hold.Value == "no"
                && !st.Categories.Any(c => c.IniPath != null && (Path.GetFileName(c.IniPath).Equals("SkillMod.yaml", StringComparison.OrdinalIgnoreCase)
                    || Path.GetFileName(c.IniPath).Equals("SkillMod_v2.10.yaml", StringComparison.OrdinalIgnoreCase))),
                "Settings reads SkillMod_v2.2.yaml (defaults until the mod makes it) and hides the stale SkillMod.yaml / other versions");
            st.SetValue(hold, "yes");
            Check(File.Exists(v22) && File.ReadAllText(v22).Contains("spirit_hold: yes") && File.ReadAllText(v22).Contains("# CT 50 Sample")
                && File.ReadAllText(Path.Combine(sd, "SkillMod.yaml")).Contains("menu_key: F7"),
                "Settings writes SkillMod_v2.2.yaml from the defaults; the old SkillMod.yaml is left alone");

            var kb = new KeybindStore(g);
            kb.Reload(new Library(g), new SettingsStore(g));
            var ke = kb.Entries.FirstOrDefault(e => e.Id == "Nioh3SkillMod:general.menu_key");
            Check(ke != null && ke.IniPath == v22 && ke.DisplayKey == "F5" && ke.IniDisplay == "Nioh3SkillMod/SkillMod_v2.2.yaml",
                "Keybinds reads menu_key from SkillMod_v2.2.yaml, not SkillMod.yaml (F7)");
            kb.RebindKeyboard(ke, 0x75, false, false, false);
            Check(File.ReadAllText(v22).Contains("menu_key: F6") && File.ReadAllText(Path.Combine(sd, "SkillMod.yaml")).Contains("menu_key: F7"),
                "Keybinds rebind writes F6 into SkillMod_v2.2.yaml");

            // B. dev pack dv1.9.10 -> SkillMod_dv1.9.yaml (fileVer)
            string gd = Path.Combine(temp, "skillmod-dev");
            Directory.CreateDirectory(Path.Combine(gd, "scripts"));
            File.WriteAllText(Path.Combine(gd, "scripts", "manifest.lua"), "{id = 1, description = \"Nioh 3 Skill Mod dv1.9.10\", parent = nil}", utf);
            Check(Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gd)) == "SkillMod_dv1.9.yaml",
                "a dev pack dv1.9.10 shares SkillMod_dv1.9.yaml like the mod's fileVer");

            // C. no manifest: newest SkillMod_v*.yaml by version number (v2.10 > v2.9), else SkillMod.yaml; never invents a versioned name
            string gn = Path.Combine(temp, "skillmod-nomanifest");
            Directory.CreateDirectory(gn);
            Check(Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gn)) == "SkillMod.yaml",
                "no manifest and no versioned file: SkillMod.yaml (no new versioned file)");
            File.WriteAllText(Path.Combine(gn, "SkillMod.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_v2.9.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_v2.10.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_vX.yaml"), "general:\n", utf);
            Check(Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gn)) == "SkillMod_v2.10.yaml",
                "no manifest: newest SkillMod_v*.yaml by version number (v2.10 over v2.9)");
        }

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
            Check(LaunchSettings.Parse(null).Method == LaunchMethod.Steam && LaunchSettings.Parse("not json").Method == LaunchMethod.Steam
                && LaunchSettings.Parse("{\"method\":\"warp\"}").Method == LaunchMethod.Steam && LaunchSettings.Parse("{\"method\":7}").Method == LaunchMethod.Steam,
                "Launch with: missing, broken or unknown values fall back to Steam");
            Check(GameLauncher.ParseMethod(" Direct ") == LaunchMethod.Direct && GameLauncher.ParseMethod("CUSTOM") == LaunchMethod.Custom
                && GameLauncher.ParseMethod("steam") == LaunchMethod.Steam && GameLauncher.MethodId(LaunchMethod.Custom) == "custom",
                "Launch with: method ids parse case-insensitively and round-trip");
            Check(LaunchSettings.Load(settingsFile).Method == LaunchMethod.Steam, "Launch with defaults to Steam when nothing is saved");
            Check(Path.GetDirectoryName(LaunchSettings.PathFor(settingsFile)) == Path.GetDirectoryName(ForgePrefs.PathFor(settingsFile))
                && Path.GetFileName(LaunchSettings.PathFor(settingsFile)) == "launch-with.json",
                "Launch with is saved in Mod Forge's own settings folder (launch-with.json)");
            var saved = new LaunchSettings { Method = LaunchMethod.Custom, DirectArgs = "-dx12", CustomPath = exe, CustomArgs = "--start \"Nioh 3\"", CustomWorkDir = tools };
            saved.Save(settingsFile);
            var loaded = LaunchSettings.Load(settingsFile);
            Check(loaded.Method == LaunchMethod.Custom && loaded.DirectArgs == "-dx12" && loaded.CustomPath == exe
                && loaded.CustomArgs == "--start \"Nioh 3\"" && loaded.CustomWorkDir == tools,
                "Launch with save/load round-trips every field");
            Check(LaunchSettings.Parse("{\"method\":\"custom\",\"customPath\":\"" + new string('a', 5000) + "\"}").CustomPath.Length == GameLauncher.MaxFieldLength,
                "Launch with clamps oversized saved fields");

            // Steam
            var steam = GameLauncher.Plan(new LaunchSettings(), null);
            Check(steam.Ok && steam.StartInfo.FileName == "steam://rungameid/3681010" && steam.StartInfo.UseShellExecute,
                "Launch with Steam builds steam://rungameid/3681010 (same as before)");

            // Direct
            Check(!GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, null).Ok, "Direct launch needs a game folder");
            var noExe = GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct }, tools);
            Check(!noExe.Ok && noExe.StartInfo == null && noExe.Error.Contains("Nioh3.exe was not found"), "Direct launch reports a missing Nioh3.exe clearly");
            var direct = GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "  -dx12 \"some value\" " }, root);
            Check(direct.Ok && direct.StartInfo.FileName == Path.Combine(root, "Nioh3.exe") && direct.StartInfo.Arguments == "-dx12 \"some value\""
                && !direct.StartInfo.UseShellExecute && direct.StartInfo.WorkingDirectory == root,
                "Direct launch: Nioh3.exe in the game folder, arguments verbatim, no shell, game folder as working dir");
            Check(!GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-a\r\ncalc" }, root).Ok
                && !GameLauncher.Plan(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-a \"open" }, root).Ok,
                "Direct launch refuses line breaks and unmatched quotes in arguments");

            // Custom
            Func<LaunchSettings, LaunchPlan> plan = cfg => GameLauncher.Plan(cfg, root);
            var empty = plan(new LaunchSettings { Method = LaunchMethod.Custom });
            Check(!empty.Ok && empty.Error.Contains("Pick the program"), "Custom launch with no program asks the player to pick one");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = "Playnite.exe" }).Ok, "Custom launch refuses a relative path");
            var missing = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = Path.Combine(tools, "gone.exe") });
            Check(!missing.Ok && missing.Error.Contains("not found") && missing.Error.Contains("gone.exe"), "Custom launch names a missing program");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = tools }).Ok, "Custom launch refuses a folder");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = txt }).Ok, "Custom launch refuses non-program files (.txt)");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = forge }).Ok, "Custom launch refuses Mod Forge itself (no launch loop)");
            var cexe = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = "\"" + exe + "\"", CustomArgs = "--start x & calc.exe" });
            Check(cexe.Ok && cexe.StartInfo.FileName == exe && cexe.StartInfo.Arguments == "--start x & calc.exe"
                && !cexe.StartInfo.UseShellExecute && cexe.StartInfo.WorkingDirectory == tools,
                "Custom .exe: quotes stripped from the path, arguments passed literally to CreateProcess (no shell), program folder as working dir");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = exe, CustomWorkDir = Path.Combine(dir, "nowhere") }).Ok,
                "Custom launch reports a missing working folder");
            var withDir = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = exe, CustomWorkDir = root });
            Check(withDir.Ok && withDir.StartInfo.WorkingDirectory == root, "Custom launch uses the chosen working folder");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "a & calc" }).Ok
                && !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "%PATH%" }).Ok
                && !plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "a | b" }).Ok,
                "Custom .bat refuses cmd.exe metacharacters in arguments");
            var cbat = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = bat, CustomArgs = "-fast \"two words\"" });
            Check(cbat.Ok && cbat.StartInfo.FileName == bat && !cbat.StartInfo.UseShellExecute && cbat.StartInfo.Arguments == "-fast \"two words\"",
                "Custom .bat with plain arguments starts without ShellExecute");
            var clnk = plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = lnk, CustomArgs = "-x" });
            Check(clnk.Ok && clnk.StartInfo.FileName == lnk && clnk.StartInfo.UseShellExecute && clnk.StartInfo.Arguments == "-x",
                "Custom .lnk is opened through the shell so Windows resolves the shortcut");
            Check(!plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = url, CustomArgs = "-x" }).Ok
                && plan(new LaunchSettings { Method = LaunchMethod.Custom, CustomPath = url }).Ok,
                "Custom .url works without arguments and refuses arguments");

            // UI + Play + launch wrapper, with StartHook capturing instead of starting
            var started = new List<ProcessStartInfo>();
            var prevRun = LiveBridge.GameRunningOverride;
            bool running = false;
            LiveBridge.GameRunningOverride = () => running;
            GameLauncher.StartHook = psi => started.Add(psi);
            try {
                string uiSettings = Path.Combine(dir, "ui", "game-folder.txt");
                var desktop = new Desktop(uiSettings, root, false);
                var box = desktop.Find<ComboBox>("LaunchMethodBox");
                Check(box != null && box.Items.Count == 3 && box.SelectedIndex == 0 && desktop.LaunchWith.Method == LaunchMethod.Steam
                    && desktop.Find<FrameworkElement>("LaunchCustomPanel").Visibility == Visibility.Collapsed,
                    "Tools > Launch with shows Steam selected by default");
                string note = desktop.Find<TextBlock>("LaunchWithNote").Text;
                Check(note.Contains("game folder") && note.Contains("doesn't need to be open"), "Tools > Launch with shows the 'Mod Forge doesn't need to be open' note");
                Check(started.Count == 0, "opening Mod Forge starts nothing");

                Click(desktop.Find<Button>("Play"));
                Check(started.Count == 1 && started[0].FileName == GameLauncher.SteamUrl, "Play with Steam still asks Steam to launch");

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

                running = true;
                Click(desktop.Find<Button>("Play"));
                Check(started.Count == 2 && desktop.Find<TextBlock>("Status").Text.Contains("already running"),
                    "Play does not start a second copy when Nioh 3 is already running (custom/direct)");
                running = false;

                desktop.SetLaunchWith(new LaunchSettings { Method = LaunchMethod.Direct, DirectArgs = "-dx12" });
                Check(desktop.Find<FrameworkElement>("LaunchDirectPanel").Visibility == Visibility.Visible
                    && ((ComboBoxItem)box.SelectedItem).Tag is LaunchMethod && (LaunchMethod)((ComboBoxItem)box.SelectedItem).Tag == LaunchMethod.Direct,
                    "Direct shows its arguments field");
                Click(desktop.Find<Button>("Play"));
                Check(started.Count == 3 && started[2].FileName == Path.Combine(root, "Nioh3.exe") && started[2].Arguments == "-dx12",
                    "Play with Nioh3.exe directly starts the game exe with its arguments");
                desktop.Window.Close();

                // `--launch-game` without `-- %command%` follows the setting; with it, the Steam command still wins.
                LaunchGuard.LaunchPassthroughOrConfigured(new string[0], uiSettings, root);
                Check(started.Count == 4 && started[3].FileName == Path.Combine(root, "Nioh3.exe"),
                    "launch wrapper without a Steam command starts the game the way Launch with says");
            } finally {
                GameLauncher.StartHook = null;
                LiveBridge.GameRunningOverride = prevRun;
            }
        }

        static void ForgePrefsAndAutoFixTests(string temp) {
            string prefDir = Path.Combine(temp, "forge-prefs-test");
            Directory.CreateDirectory(prefDir);
            string settingsFile = Path.Combine(prefDir, "game-folder.txt");

            // 1. Setup game folder with UAL dinput8.dll + ReShade dxgi.dll + cancel.ini + Nioh3EngineFix.asi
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
            Check(defPrefs.AutoFixLoader && defPrefs.SoundEnabled,
                "ForgePrefs defaults to AutoFixLoader=true and SoundEnabled=true");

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

            // Preset Edit, Delete (built-in & custom), and Restore Defaults
            var lib = new Library(folder);
            var settings = new SettingsStore(folder);
            var builtInDesktop = ProfileStore.ListAll(folder).First(p => p.Id == "builtin:desktop");
            var edited = ProfileStore.UpdateProfile(folder, builtInDesktop, "My Tweaked Desktop", "Custom description", true, lib, settings);
            Check(ProfileStore.ListAll(folder).Any(p => p.Name == "My Tweaked Desktop" && p.Description == "Custom description")
                && ProfileStore.HasCustomizedBuiltIns(folder),
                "built-in preset can be edited with custom name, description, and recaptured setup");

            ProfileStore.DeleteProfile(folder, edited);
            Check(!ProfileStore.ListAll(folder).Any(p => p.Name == "My Tweaked Desktop" || p.Id == "builtin:desktop"),
                "edited/built-in preset can be deleted cleanly");

            ProfileStore.RestoreBuiltIns(folder);
            Check(ProfileStore.ListAll(folder).Any(p => p.Id == "builtin:desktop" && p.BuiltIn)
                && !ProfileStore.HasCustomizedBuiltIns(folder),
                "RestoreBuiltIns brings back all default presets cleanly");

            // Interactive Keybind Conflict Picker -> Capture Spotlight Banner
            File.WriteAllText(Path.Combine(folder, "Nioh3BossRematch.ini"), "[Menu]\r\nHotkey=116\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3BossRematch.asi"), Encoding.ASCII.GetBytes("BOSS-REMATCH"));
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
            Check(desktop.LaunchWithGame, "LaunchWithGame defaults to true");
            Click(desktop.Find<Button>("ToolsLaunchWithGameBtn"));
            Check(!desktop.LaunchWithGame && !ForgePrefs.Load(settingsFile).LaunchWithGame
                && !LaunchGuard.ReadGameLaunchSetting(desktop.ConnectedRoot, true),
                "ToolsLaunchWithGameBtn toggles LaunchWithGame off, persists, and writes LaunchModForge=0 to Nioh3EngineFix.ini");
            Click(desktop.Find<Button>("ToolsLaunchWithGameBtn"));
            Check(desktop.LaunchWithGame && ForgePrefs.Load(settingsFile).LaunchWithGame
                && LaunchGuard.ReadGameLaunchSetting(desktop.ConnectedRoot, false),
                "ToolsLaunchWithGameBtn toggles LaunchWithGame back on and writes LaunchModForge=1 to Nioh3EngineFix.ini");
            Check(desktop.AutoUpdateOnStartup, "AutoUpdateOnStartup defaults to true");
            Click(desktop.Find<Button>("ToolsAutoUpdateBtn"));
            Check(!desktop.AutoUpdateOnStartup && !ForgePrefs.Load(settingsFile).AutoUpdateOnStartup,
                "ToolsAutoUpdateBtn toggles AutoUpdateOnStartup off and persists");
            Click(desktop.Find<Button>("ToolsAutoUpdateBtn"));
            Check(desktop.AutoUpdateOnStartup && ForgePrefs.Load(settingsFile).AutoUpdateOnStartup,
                "ToolsAutoUpdateBtn toggles AutoUpdateOnStartup back on");

            string releaseJson = "{\"tag_name\":\"v2.1.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.1.0\","
                + "\"body\":\"- Faster boot\\n- New forge UI\","
                + "\"assets\":["
                + "{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.1.0/Nioh3ModForge.exe\"},"
                + "{\"name\":\"Nioh3Updater.exe\",\"browser_download_url\":\"https://evil.example.com/Nioh3Updater.exe\"}"
                + "]}";
            var parsedRel = UpdateChecker.ParseReleaseJson("1.9.24", releaseJson);
            Check(parsedRel != null && parsedRel.UpdateAvailable
                && !string.IsNullOrEmpty(parsedRel.ForgeAssetUrl)
                && string.IsNullOrEmpty(parsedRel.UpdaterAssetUrl),
                "UpdateChecker accepts trusted GitHub release assets and rejects untrusted URLs");
            desktop.ApplyUpdateInfo(parsedRel, true);
            Check(Convert.ToString(desktop.Find<Button>("HeaderUpdateBtn").Content) == "Update v2.1.0"
                && desktop.Find<Border>("UpdateBanner").Visibility == Visibility.Visible,
                "HeaderUpdateBtn highlights available update version and reveals UpdateBanner");

            // Persistent INI baseline defaults + per-setting reset + 1-click keybind Off + per-mod/all keybind Reset
            var st1 = new SettingsStore(folder);
            var cCat1 = st1.Categories.First(c => c.Name == "Cancel Mod");
            var cDodge1 = cCat1.Items.First(i => i.Key == "dodge");
            st1.SetValue(cDodge1, "0");
            // Simulate app restart with fresh SettingsStore — must still remember dodge default = 1!
            var st2 = new SettingsStore(folder);
            var cDodge2 = st2.Categories.First(c => c.Name == "Cancel Mod").Items.First(i => i.Key == "dodge");
            Check(cDodge2.Value == "0" && cDodge2.DefaultValue == "1" && cDodge2.IsModified,
                "auto-discovered INI baseline defaults persist across restarts via shrine-defaults.json");
            st2.ResetItem(cDodge2);
            Check(IniFile.Read(Path.Combine(folder, "cancel.ini"))["cancel"]["dodge"] == "1",
                "ResetItem restores individual auto-discovered INI setting back to baseline default");

            var kbReset = new KeybindStore(folder);
            kbReset.Reload(new Library(folder), st2);
            var skillKb = kbReset.Entries.First(e => e.Id == "Nioh3SkillMod:general.menu_key");
            var bossKb = kbReset.Entries.First(e => e.Id == "BossRematch:Menu.Hotkey");
            kbReset.DisableEntry(skillKb);
            kbReset.DisableEntry(bossKb);
            Check(!skillKb.IsActive && skillKb.DisplayKey == "Off" && !bossKb.IsActive && bossKb.DisplayKey == "Off",
                "DisableEntry turns off both YAML and INI keybinds cleanly");
            kbReset.ResetMod(bossKb.ModDisplayName);
            Check(bossKb.IsActive && bossKb.DisplayKey == "F7" && !skillKb.IsActive,
                "ResetMod resets only that mod's keybinds back to default");
            kbReset.ResetAll();
            Check(skillKb.IsActive && skillKb.DisplayKey == "F5",
                "ResetAll restores all modified keybinds across every mod back to defaults");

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

            // Crash detection & recovery banner + ShareDiagnosticData toggle
            Check(desktop.ShareDiagnosticData, "ShareDiagnosticData defaults to true");
            Click(desktop.Find<Button>("ToolsDataSharingBtn"));
            Check(!desktop.ShareDiagnosticData && !ForgePrefs.Load(settingsFile).ShareDiagnosticData,
                "ToolsDataSharingBtn toggles ShareDiagnosticData off and persists");
            Click(desktop.Find<Button>("ToolsDataSharingBtn"));
            Check(desktop.ShareDiagnosticData, "ToolsDataSharingBtn toggles ShareDiagnosticData back on");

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
            Check(ModIcons.Library.Sum(g => g.Icons.Length) >= 60, "ModIcons picker ships 60+ selectable icons");
            desktop.SetModIcon("cancel.asi", "\u2694\uFE0F");
            var reloadedIcons = new ModIcons();
            reloadedIcons.Bind(folder);
            Check(reloadedIcons.Get("cancel.asi") == "\u2694\uFE0F", "chosen mod icon persists across restarts in shrine-icons.json");
            desktop.SetModIcon("cancel.asi", "");
            reloadedIcons.Bind(folder);
            Check(reloadedIcons.Get("cancel.asi") == "", "clearing a mod icon removes it cleanly");

            var auto = new ModIcons();
            auto.Bind(folder);
            var autoMods = new Library(folder).Read();
            Check(autoMods.Count > 1 && autoMods.All(m => auto.Get(m.Name).Length > 0 || m.Name == "cancel.asi")
                && !autoMods.Any(m => ModIcons.Library.Last().Icons.Contains(auto.Get(m.Name))),
                "every mod gets a random icon by itself (never a warning sign or tick), and a cleared one stays empty");

            // Mod-first collapsible Settings sidebar
            desktop.SwitchTab("settings");
            var catPanel = desktop.Find<StackPanel>("CategoryList");
            Check(RowShows(catPanel, "Engine Fix") && RowShows(catPanel, "Boss Rematch")
                && RowShows(catPanel, "Cancel Mod") && !RowShows(catPanel, "Boss Matches"),
                "Settings sidebar shows mod names cleanly and keeps non-active multi-section mods collapsed");
            var bossMatchesCat = desktop.Settings.Categories.First(c => c.Name == "Boss Matches");
            desktop.SelectCategory(bossMatchesCat.Id);
            Check(RowShows(catPanel, "Boss Matches") && !RowShows(catPanel, "On-screen overlay"),
                "selecting Boss Rematch expands its sections and collapses Engine Fix");

            // Dual update channels (Mod Suite vs Mod Forge app) + native Mod ZIP updater preserving user INIs
            string dualJson = "["
                + "{\"tag_name\":\"forge-v1.2.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/forge-v1.2.0\",\"body\":\"- New forge UI\","
                + "\"assets\":[{\"name\":\"Nioh3ModForge.exe\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/forge-v1.2.0/Nioh3ModForge.exe\"}]},"
                + "{\"tag_name\":\"v2.0.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.0.0\",\"body\":\"- Rewrite engine release\","
                + "\"assets\":[{\"name\":\"Nioh3-Engine-v2.0.0.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.0.0/Nioh3-Engine-v2.0.0.zip\"}]}"
                + "]";
            var dualStatus = UpdateChecker.ParseReleasesList("1.9.24", "1.0.0", dualJson);
            Check(dualStatus.ModUpdate != null && dualStatus.ModUpdate.UpdateAvailable && dualStatus.ModUpdate.LatestVersion == "2.0.0"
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
            Check(oooStatus.ModUpdate != null && !oooStatus.ModUpdate.UpdateAvailable && oooStatus.ModUpdate.LatestVersion == "1.9.29"
                && oooStatus.ForgeUpdate != null && oooStatus.ForgeUpdate.UpdateAvailable && oooStatus.ForgeUpdate.LatestVersion == "1.9.30"
                && oooStatus.ForgeUpdate.ForgeAssetUrl.IndexOf("forge-v1.9.30", StringComparison.OrdinalIgnoreCase) >= 0,
                "ParseReleasesList finds newer forge-v* release even when listed after v* mod release");

            desktop.ApplyDualUpdateStatus(dualStatus, true, "both");
            Check(Convert.ToString(desktop.Find<Button>("HeaderUpdateBtn").Content) == "2 Updates"
                && desktop.Find<DockPanel>("ForgeUpdateBannerRow").Visibility == Visibility.Visible
                && desktop.Find<Button>("InstallModUpdateBtn").Visibility == Visibility.Visible
                && desktop.Find<Button>("InstallForgeUpdateBtn").Visibility == Visibility.Visible,
                "dual update UI displays both Mod Suite and Mod Forge update actions independently");

            // #292: only a live Nioh3.exe counts as running; a stale reload event alone must not block updates.
            {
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
                Check(string.Join(",", found) == "10,11,12,13", "game PID filter keeps live Nioh3.exe only (#292): " + string.Join(",", found));
                Check(LiveBridge.DescribePids(new[] { 7 }) == "PID 7" && LiveBridge.DescribePids(new[] { 7, 9 }) == "PIDs 7, 9",
                    "game PID description reads PID n / PIDs a, b");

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
                        Check(LiveBridge.IsLiveEventListening() && !LiveBridge.IsGameRunning() && !LiveBridge.IsGameRunning(true)
                            && LiveBridge.GetGamePids().Length == 0,
                            "stale reload event with no Nioh3.exe process is not 'running' (#292)");
                        alive.AddRange(new[] { 4242, 4243 });
                        Check(LiveBridge.IsGameRunning() && string.Join(",", LiveBridge.GetGamePids()) == "4242,4243",
                            "GetGamePids returns the Nioh3 PIDs and IsGameRunning follows them");
                        Check(LiveBridge.RunningBlockMessage("updating mod files").Contains("PIDs 4242, 4243"),
                            "blocked update message names the Nioh 3 PIDs");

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
                        alive.Add(88);
                        Check(LiveBridge.EndGame(new[] { 99 }, 0).Length == 0 && !killed.Contains(99) && !killed.Contains(88),
                            "EndGame never touches PIDs the detector did not return");
                    } finally {
                        LiveBridge.GameRunningOverride = prevRun;
                        LiveBridge.GamePidsOverride = prevPids;
                        LiveBridge.KillOverride = prevKill;
                        LiveBridge.EventNameOverride = prevEvt;
                        Desktop.ConfirmEndGameOverride = prevConfirm;
                    }
                }
            }

            // Native Mod ZIP install preserves user INI and backs up overwritten binary
            string modUpdDir = Path.Combine(temp, "mod-zip-update-test");
            Directory.CreateDirectory(modUpdDir);
            File.WriteAllBytes(Path.Combine(modUpdDir, "Nioh3EngineFix.asi"), Encoding.ASCII.GetBytes("OLD-ASI-v1.9.24"));
            File.WriteAllText(Path.Combine(modUpdDir, "Nioh3EngineFix.ini"), "[General]\r\nMyCustomSetting=42\r\n", new UTF8Encoding(false));
            string modZip = Path.Combine(temp, "Nioh3-Engine-v2.0.0.zip");
            WriteZip(modZip,
                new[] { "Nioh3-Engine-v2.0.0/Nioh3EngineFix.asi", "Nioh3-Engine-v2.0.0/Nioh3EngineFix.ini", "Nioh3-Engine-v2.0.0/Performance/EngineFix/Nioh3EngineFix.dll" },
                new[] { Encoding.ASCII.GetBytes("NEW-ASI-v2.0.0"), Encoding.UTF8.GetBytes("[General]\r\nMyCustomSetting=0\r\n"), Encoding.ASCII.GetBytes("NEW-LAYOUT2-DLL") });
            var instRes = UpdateChecker.ApplyModZipUpdate(modUpdDir, modZip, "2.0.0");
            Check(instRes.FilesUpdated == 2 && instRes.IniFilesPreserved == 1
                && Encoding.ASCII.GetString(File.ReadAllBytes(Path.Combine(modUpdDir, "Nioh3EngineFix.asi"))) == "NEW-ASI-v2.0.0"
                && File.Exists(Path.Combine(modUpdDir, "Performance", "EngineFix", "Nioh3EngineFix.dll"))
                && File.ReadAllText(Path.Combine(modUpdDir, "Nioh3EngineFix.ini")).Contains("MyCustomSetting=42")
                && !string.IsNullOrEmpty(instRes.BackupDir) && File.Exists(Path.Combine(instRes.BackupDir, "Nioh3EngineFix.asi"))
                && UpdateChecker.DetectInstalledVersion(modUpdDir) == "2.0.0",
                "ApplyModZipUpdate installs Layout-1/Layout-2 binaries, backs up old binaries, updates version, and preserves user INIs");
            UpdaterLoopTests(temp);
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
            Check(UpdateChecker.DetectInstalledVersion(root) == "2.0.15", "#287 without the binary the Engine Fix log still gives the version");
            File.WriteAllBytes(dll, Encoding.ASCII.GetBytes("MZ\0\0junk Nioh3EngineFix 2.0.16 (built Dec 19 2026) - native port\0tail"));
            File.SetLastWriteTimeUtc(dll, DateTime.UtcNow.AddMinutes(-5));
            File.SetLastWriteTimeUtc(log, DateTime.UtcNow);  // the log is newer, as after any game run before the update
            Check(UpdateChecker.DetectInstalledVersion(root) == "2.0.16" && UpdateChecker.DetectInstalledBinaryVersion(root) == "2.0.16",
                "#287 installed Mod Suite version comes from the Engine Fix binary the updater replaced, not the stale log");
            File.WriteAllBytes(Path.Combine(root, "Nioh3EngineFix.asi"), Encoding.ASCII.GetBytes("MZ Nioh3EngineFix 1.9.33 (built Dec 1 2026)"));
            Check(UpdateChecker.DetectInstalledVersion(root) == "2.0.16", "#287 a stale root Nioh3EngineFix.asi does not lower the detected version");
            File.Delete(Path.Combine(root, "Nioh3EngineFix.asi"));
            var upd = UpdateChecker.ParseReleaseJson(UpdateChecker.DetectInstalledVersion(root),
                "{\"tag_name\":\"v2.0.16\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.0.16\",\"assets\":[]}");
            Check(upd != null && !upd.UpdateAvailable, "#287 after the updater installed v2.0.16 Mod Forge no longer offers v2.0.16");

            string backups = Path.Combine(root, "nioh3-update-backups");
            string stuck = "3f0fbd0e83944024870ba685ec468712", done = "0a80e837b4fb4f0baa462dad3ba0494b";
            Directory.CreateDirectory(Path.Combine(backups, stuck));
            Directory.CreateDirectory(Path.Combine(backups, done));
            Directory.CreateDirectory(Path.Combine(backups, "not-a-backup"));
            File.WriteAllText(Path.Combine(backups, stuck, "journal.json"), "{\"state\": \"prepared\", \"version\": \"2.0.16\", \"entries\": []}");
            File.WriteAllText(Path.Combine(backups, done, "journal.json"), "{\"state\": \"installed\", \"version\": \"2.0.16\", \"entries\": []}");
            File.WriteAllText(Path.Combine(backups, "not-a-backup", "journal.json"), "{\"state\": \"prepared\"}");
            var prepared = UpdaterRun.PreparedBackups(root);
            Check(prepared.Count == 1 && prepared[0] == stuck, "#287 a stuck (prepared) updater journal is found, others are not");

            string forgeExe = Path.Combine(root, "Nioh3ModForge.exe");
            Check(UpdaterRun.RunsFromGameFolder(forgeExe, root + "\\") && !UpdaterRun.RunsFromGameFolder(Path.Combine(temp, "Nioh3ModForge.exe"), root),
                "#287 Mod Forge knows when it runs from the game folder (its exe is in the updater's file list)");
            string script = UpdaterRun.BuildScript(root, Path.Combine(root, "Nioh3Updater.exe"), forgeExe, 4242, prepared, 638700000000000000L);
            int iWait = script.IndexOf("PID eq 4242", StringComparison.Ordinal);
            int iRoll = script.IndexOf("--no-pause --rollback " + stuck, StringComparison.Ordinal);
            int iRun = script.IndexOf("start \"Nioh 3 Mod Updater\" /wait \"" + Path.Combine(root, "Nioh3Updater.exe") + "\"", StringComparison.Ordinal);
            int iExit = script.IndexOf(" echo %ERRORLEVEL%", StringComparison.Ordinal);
            int iBack = script.IndexOf("\"" + forgeExe + "\" --root \"" + root + "\" --after-update 638700000000000000", StringComparison.Ordinal);
            Check(iWait > 0 && iRoll > iWait && iRun > iRoll && iExit > iRun && iBack > iExit
                && script.Contains(">\"" + Path.Combine(root, UpdaterRun.ExitFile) + "\" echo") && !script.Contains("not-a-backup"),
                "#287 updater script: wait for Mod Forge to close, undo the stuck journal, run the updater, keep its exit code, reopen Mod Forge");

            long since = DateTime.UtcNow.Ticks;
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile),
                "{\"ok\": true, \"version\": \"2.0.16\", \"changed\": 25, \"from\": \"2.0.15\", \"backup\": \"" + done + "\"}");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ExitFile), "0\r\n");
            var outcome = UpdaterRun.Read(root, since, int.MinValue);
            string msg = UpdaterRun.Describe(outcome, "2.0.16");
            Check(outcome.Known && outcome.Ok && outcome.Changed == 25 && outcome.ExitCode == 0 && outcome.InstalledVersion == "2.0.16"
                && msg.Contains("updated 25 files to v2.0.16") && msg.Contains("still waiting") && !File.Exists(Path.Combine(root, UpdaterRun.ExitFile)),
                "#287 updater result file is read and described for the activity log");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile),
                "{\"ok\": false, \"error\": \"[WinError 5] Access is denied: Nioh3ModForge.exe\"}");
            msg = UpdaterRun.Describe(UpdaterRun.Read(root, since, 1), "2.0.16");
            Check(msg.StartsWith("Nioh3Updater.exe stopped: [WinError 5] Access is denied", StringComparison.Ordinal), "#287 a failed updater run is logged with its error");
            File.WriteAllText(Path.Combine(root, UpdaterRun.ResultFile), "{\"ok\": true, \"version\": \"2.0.15\", \"changed\": 0}");
            msg = UpdaterRun.Describe(UpdaterRun.Read(root, since, 0), "2.0.17");
            Check(msg.Contains("changed no files") && msg.Contains("does not list v2.0.17 yet"), "#287 a stale update server (cached manifest) is named, not reported as an update");
            File.SetLastWriteTimeUtc(Path.Combine(root, UpdaterRun.ResultFile), DateTime.UtcNow.AddHours(-1));
            var oldOnly = UpdaterRun.Read(root, since, 1);  // a shipped updater writes no result file: the exit code is used
            Check(oldOnly.Known && !oldOnly.Ok && oldOnly.ExitCode == 1 && UpdaterRun.Describe(oldOnly, null).Contains("(exit 1)"),
                "#287 an old result file is ignored and a shipped updater's exit code still gives a result");
        }

        static void ScenarioBCoexistenceTests(string temp) {
            // Scenario B: User ALREADY installed Cancel Mod (dinput8.dll + cancel.ini) BEFORE Engine Fix
            string dir = Path.Combine(temp, "scenario-b-cancel-first");
            Directory.CreateDirectory(dir);
            File.WriteAllBytes(Path.Combine(dir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            byte[] cancelProxy = Encoding.ASCII.GetBytes("NIOH3-CANCEL-MOD-STANDALONE-PROXY");
            File.WriteAllBytes(Path.Combine(dir, "dinput8.dll"), cancelProxy);
            File.WriteAllText(Path.Combine(dir, "cancel.ini"), "[cancel]\r\ndodge=1\r\nmist=1\r\n; hotkey_vk=118\r\n", new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(dir, "Nioh3EngineFix.asi"), Encoding.ASCII.GetBytes("EF-ASI"));
            File.WriteAllBytes(Path.Combine(dir, "Nioh3BossRematch.asi"), Encoding.ASCII.GetBytes("BR-ASI"));
            File.WriteAllText(Path.Combine(dir, "Nioh3BossRematch.ini"), "[Menu]\r\nMenuKey=F7\r\n", new UTF8Encoding(false));

            // 1. ClashReport.Read & HealthCheck BOTH catch non-UAL Cancel Mod dinput8.dll blocking .asi mods!
            var clashes = ClashReport.Read(dir);
            Check(clashes.Any(c => c.Left == "dinput8.dll" && c.Why.Contains("Cancel Mod")),
                "Scenario B: ClashReport flags standalone Cancel Mod dinput8.dll blocking .asi mods");
            var lib = new Library(dir);
            var healthBefore = DiagnosticsBundle.RunHealthCheck(dir, lib, null);
            Check(healthBefore.Items.Any(i => i.Severity == HealthSeverity.Error && i.Title.Contains("not Ultimate ASI Loader")),
                "Scenario B: HealthCheck flags non-UAL dinput8.dll as Error");

            // 2. Installing/updating Engine Fix ZIP (with UAL dinput8.dll) auto-preserves Cancel Mod as cancel.asi!
            string efZip = Path.Combine(temp, "enginefix-update.zip");
            byte[] ualBytes = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-v4.68");
            WriteZip(efZip,
                new[] { "dinput8.dll", "Nioh3EngineFix.asi", "Nioh3EngineFix.ini" },
                new[] { ualBytes, Encoding.ASCII.GetBytes("EF-ASI-NEW"), Encoding.UTF8.GetBytes("[Menu]\r\nMenuKey=F10\r\n") });
            var res = UpdateChecker.ApplyModZipUpdate(dir, efZip, "1.9.25");
            Check(File.Exists(Path.Combine(dir, "cancel.asi"))
                && File.ReadAllBytes(Path.Combine(dir, "cancel.asi")).SequenceEqual(cancelProxy)
                && File.ReadAllBytes(Path.Combine(dir, "dinput8.dll")).SequenceEqual(ualBytes)
                && File.ReadAllText(Path.Combine(dir, "cancel.ini")).Contains("dodge=1")
                && res.Message.Contains("cancel.asi"),
                "Scenario B: ApplyModZipUpdate preserves pre-installed Cancel Mod dinput8.dll as cancel.asi while installing UAL");

            // 3. After auto-preservation: 0 loader clashes, HealthCheck OK, and F7 keybind conflict auto-resolves cleanly!
            var clashesAfter = ClashReport.Read(dir);
            Check(clashesAfter.Count == 0,
                "Scenario B: 0 DLL/loader clashes remain after preserving Cancel Mod as cancel.asi");
            var kb = new KeybindStore(dir);
            kb.Reload(lib, new SettingsStore(dir));
            Check(kb.Conflicts.Any(c => c.DisplayKey == "F7"),
                "Scenario B: F7 conflict detected between Boss Rematch and preserved cancel.asi");
            var resolved = kb.AutoResolveConflicts();
            Check(resolved.RemainingConflicts == 0 && resolved.ResolvedCount >= 1
                && File.ReadAllText(Path.Combine(dir, "cancel.ini")).Contains("hotkey_vk="),
                "Scenario B: F7 conflict auto-resolves cleanly and persists to cancel.ini");

            // 4. LaunchGuard Steam wrapper helper tests
            string opt = LaunchGuard.BuildSteamLaunchOption(Path.Combine(dir, "Nioh3ModForge.exe"));
            Check(opt.Contains("--launch-game -- %command%") && opt.StartsWith("\""),
                "LaunchGuard builds valid quoted Steam Launch Options string");
            string[] extracted = LaunchGuard.ExtractPassthroughCommand(new[] { "--launch-game", "--", Path.Combine(dir, "Nioh3.exe"), "-dx12" });
            Check(extracted.Length == 2 && extracted[0].EndsWith("Nioh3.exe") && extracted[1] == "-dx12",
                "LaunchGuard extracts passthrough %command% cleanly");
            Check(string.Equals(LaunchGuard.ResolveGameRoot(null, null, extracted), Path.GetFullPath(dir), StringComparison.OrdinalIgnoreCase),
                "LaunchGuard resolves game root directly from Steam %command%");
            string multiZipJson = "{\"tag_name\":\"v2.2.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.2.0\",\"assets\":["
                + "{\"name\":\"Nioh3-2.2.0-combined.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-combined.zip\"},"
                + "{\"name\":\"Nioh3-2.2.0-linux.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-linux.zip\"},"
                + "{\"name\":\"Nioh3-2.2.0-full-install.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-full-install.zip\"}]}";
            var parsedZips = UpdateChecker.ParseReleaseJson("1.9.26", multiZipJson);
            Check(parsedZips != null && parsedZips.ModZipAssetUrl.EndsWith("Nioh3-2.2.0-full-install.zip"),
                "ParseReleaseJson prioritizes *-full-install.zip over combined/linux zips");

            // 5. Safe Mod Deletion (active/parked ASI, companion INI keep vs delete, plugins/*.dll, Layout-2 module)
            string delDir = Path.Combine(temp, "delete-mods");
            Directory.CreateDirectory(Path.Combine(delDir, "plugins"));
            Directory.CreateDirectory(Path.Combine(delDir, "Mods", "TestModule"));
            File.WriteAllBytes(Path.Combine(delDir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(delDir, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(delDir, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("L2-ENGINE"));
            File.WriteAllBytes(Path.Combine(delDir, "Alpha.asi"), Encoding.ASCII.GetBytes("ALPHA"));
            File.WriteAllText(Path.Combine(delDir, "Alpha.ini"), "[A]\r\nX=1\r\n");
            File.WriteAllBytes(Path.Combine(delDir, "Beta.asi.shrine-off"), Encoding.ASCII.GetBytes("BETA"));
            File.WriteAllText(Path.Combine(delDir, "Beta.ini"), "[B]\r\nY=2\r\n");
            File.WriteAllBytes(Path.Combine(delDir, "plugins", "PlugA.dll"), Encoding.ASCII.GetBytes("PLUG"));
            File.WriteAllBytes(Path.Combine(delDir, "Mods", "TestModule", "TestModule.dll"), Encoding.ASCII.GetBytes("MOD"));

            var dlib = new Library(delDir);
            var alphaMod = dlib.Read().First(m => m.Name == "Alpha.asi");
            var remA = dlib.Delete(alphaMod, false);
            Check(remA.Contains("Alpha.asi") && !File.Exists(Path.Combine(delDir, "Alpha.asi"))
                && File.Exists(Path.Combine(delDir, "Alpha.ini")),
                "Library.Delete removes active .asi and preserves companion .ini by default");

            var betaMod = dlib.Read().First(m => m.Name == "Beta.asi");
            var remB = dlib.Delete(betaMod, true);
            Check(!File.Exists(Path.Combine(delDir, "Beta.asi.shrine-off")) && !File.Exists(Path.Combine(delDir, "Beta.ini")),
                "Library.Delete removes parked .asi and companion .ini when deleteConfig=true");

            var plugMod = dlib.Read().First(m => m.Name == "plugins/PlugA.dll");
            dlib.Delete(plugMod, false);
            Check(!File.Exists(Path.Combine(delDir, "plugins", "PlugA.dll")),
                "Library.Delete removes plugins/*.dll cleanly");

            var l2Mod = dlib.Read().First(m => m.Name == "Mods/TestModule");
            dlib.Delete(l2Mod, false);
            Check(!Directory.Exists(Path.Combine(delDir, "Mods", "TestModule")),
                "Library.Delete removes Layout-2 module folder cleanly");

            // 6. Drag-and-drop ReShade + OptiScaler + RenoDX graphics overlay auto-chaining
            string gfxGame = Path.Combine(temp, "gfx-game");
            Directory.CreateDirectory(gfxGame);
            File.WriteAllBytes(Path.Combine(gfxGame, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(gfxGame, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            string rsPack = Path.Combine(temp, "drop-reshade");
            Directory.CreateDirectory(rsPack);
            File.WriteAllBytes(Path.Combine(rsPack, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me ReShade64"));
            File.WriteAllText(Path.Combine(rsPack, "ReShade.ini"), "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n");
            string optiPack = Path.Combine(temp, "drop-optiscaler");
            Directory.CreateDirectory(optiPack);
            File.WriteAllBytes(Path.Combine(optiPack, "dxgi.dll"), Encoding.ASCII.GetBytes("OptiScaler v0.7"));
            File.WriteAllText(Path.Combine(optiPack, "OptiScaler.ini"), "[Menu]\r\nShortcutKey=0x2D\r\n");

            var glib = new Library(gfxGame);
            Check(glib.LooksLikeGraphicsOverlayPack(rsPack) && glib.LooksLikeGraphicsOverlayPack(optiPack),
                "Library recognizes dropped ReShade and OptiScaler overlay folders");
            glib.ImportGraphicsOverlayPack(rsPack, true);
            Check(File.Exists(Path.Combine(gfxGame, "dxgi.dll")) && File.Exists(Path.Combine(gfxGame, "ReShade.ini")),
                "Dropping ReShade installs dxgi.dll + ReShade.ini cleanly");
            string optiNote = glib.ImportGraphicsOverlayPack(optiPack, true);
            Check(File.Exists(Path.Combine(gfxGame, "ReShade64.dll"))
                && Encoding.ASCII.GetString(File.ReadAllBytes(Path.Combine(gfxGame, "dxgi.dll"))).Contains("OptiScaler")
                && File.Exists(Path.Combine(gfxGame, "OptiScaler.ini"))
                && optiNote.Contains("ReShade64.dll"),
                "Dropping OptiScaler over ReShade auto-chains ReShade -> ReShade64.dll so both coexist");
            var gfxMods = glib.Read();
            Check(gfxMods.Any(m => m.IsOverlay && m.DisplayName == "OptiScaler" && m.Name == "dxgi.dll")
                && gfxMods.Any(m => m.IsOverlay && m.DisplayName == "ReShade" && m.Name == "ReShade64.dll"),
                "Library.Read surfaces OptiScaler and ReShade as toggleable overlay cards");
            var gfxCats = Arrangement.Read(gfxGame, gfxMods);
            var overlayCat = gfxCats.FirstOrDefault(c => c.Name == Arrangement.DefaultOverlays);
            Check(overlayCat != null && overlayCat.Mods.Contains("dxgi.dll") && overlayCat.Mods.Contains("ReShade64.dll"),
                "Arrangement automatically places ReShade and OptiScaler under Graphics & Overlays");
            var optiCard = gfxMods.First(m => m.Name == "dxgi.dll");
            glib.Toggle(optiCard);
            Check(File.Exists(Path.Combine(gfxGame, "dxgi.dll.shrine-off")) && !File.Exists(Path.Combine(gfxGame, "dxgi.dll")),
                "Toggling OptiScaler overlay parks dxgi.dll cleanly as dxgi.dll.shrine-off");

            // 7. Cancel Mod disarmed-at-start detection, import hint, HealthCheck warning, and 1-click EnableModAtStart fix
            string cancelGame = Path.Combine(temp, "cancel-disarmed-game");
            Directory.CreateDirectory(cancelGame);
            File.WriteAllBytes(Path.Combine(cancelGame, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(cancelGame, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            string cancelDrop = Path.Combine(temp, "drop-cancel-pack");
            Directory.CreateDirectory(cancelDrop);
            File.WriteAllBytes(Path.Combine(cancelDrop, "dinput8.dll"), Encoding.ASCII.GetBytes("NIOH3-CANCEL-MOD-STANDALONE-PROXY"));
            File.WriteAllText(Path.Combine(cancelDrop, "cancel.ini"),
                "[cancel]\r\n; enabled_at_start=0\r\n; hotkey_vk=118\r\ndodge=1\r\nmist=1\r\n");

            var clib = new Library(cancelGame);
            string impMsg = clib.ImportProxyModPack(cancelDrop);
            Check(impMsg.Contains("cancel.asi") && impMsg.Contains("enabled_at_start=0") && impMsg.Contains("F7"),
                "ImportProxyModPack notes that cancel.ini starts disarmed in-game (F7)");
            var cancelMod = clib.Read().First(m => m.Name.Equals("cancel.asi", StringComparison.OrdinalIgnoreCase));
            clib.Toggle(cancelMod); // enable cancel.asi
            cancelMod = clib.Read().First(m => m.Name.Equals("cancel.asi", StringComparison.OrdinalIgnoreCase));
            var disInfo = clib.ReadDisarmedAtStart(cancelMod);
            Check(disInfo != null && disInfo.IniName == "cancel.ini" && disInfo.HotkeyLabel == "F7",
                "ReadDisarmedAtStart detects commented enabled_at_start=0 with F7 default");
            var hcBefore = DiagnosticsBundle.RunHealthCheck(cancelGame, clib, null);
            Check(hcBefore.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.Contains("starts disarmed")),
                "HealthCheck warns when enabled cancel.asi starts disarmed in-game");
            Library.EnableModAtStart(cancelGame, disInfo.IniPath, disInfo.Section);
            Check(clib.ReadDisarmedAtStart(cancelMod) == null
                && File.ReadAllText(Path.Combine(cancelGame, "cancel.ini")).Contains("enabled_at_start=1"),
                "EnableModAtStart writes enabled_at_start=1 atomically and clears disarmed warning");
            var hcAfter = DiagnosticsBundle.RunHealthCheck(cancelGame, clib, null);
            Check(!hcAfter.Items.Any(i => i.Title.Contains("starts disarmed")),
                "HealthCheck clears disarmed warning once enabled_at_start=1 is set");

            // 8. Mod Pack support + Layout-2 host/internal-helper hiding + Training helper sync
            string packGame = Path.Combine(temp, "modpack-l2-game");
            Directory.CreateDirectory(packGame);
            File.WriteAllBytes(Path.Combine(packGame, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(packGame, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(packGame, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-HOST"));
            foreach (string pm in new[] { "EngineFix", "FramePacing", "Streaming", "FpsShaders", "Diagnostics" }) {
                string d = Path.Combine(packGame, "Performance", pm);
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3" + pm + ".dll"), Encoding.ASCII.GetBytes("PERF-" + pm));
            }
            foreach (string sm in new[] { "Weather", "ColorFilters", "BossRematch", "Training", "SoulCores", "StyleMeter", "ArtsProficiency", "EnemyAI", "BossInsert" }) {
                string d = Path.Combine(packGame, "Mods", sm);
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3" + sm + ".dll"), Encoding.ASCII.GetBytes("SIDE-" + sm));
            }
            foreach (string ih in new[] { "DarkRealm", "TokoyamiWatch", "PlayerLog" }) {  // TokoyamiWatch / PlayerLog: old 2.0.27 folders; DarkRealm: a retired module's leftover
                string d = Path.Combine(packGame, "Mods", ih);
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3" + ih + ".dll"), Encoding.ASCII.GetBytes("HELPER-" + ih));
            }
            {   // 2.0.28: Tokoyami Watch is a hidden tool (Mods\Tools\TokoyamiWatch, Tool=1): never a card, never in [Mods]
                string d = Path.Combine(packGame, "Mods", "Tools", "TokoyamiWatch");
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3TokoyamiWatch.dll"), Encoding.ASCII.GetBytes("TOOL-TokoyamiWatch"));
                File.WriteAllText(Path.Combine(d, "manifest.ini"), "[Mod]\nName=TokoyamiWatch\nTool=1\nInternal=1\nDll=Nioh3TokoyamiWatch.dll\n");
            }
            {   // 2.0.28 (user): the Player Log is always-on logging, a hidden tool too (Mods\Tools\PlayerLog)
                string d = Path.Combine(packGame, "Mods", "Tools", "PlayerLog");
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3PlayerLog.dll"), Encoding.ASCII.GetBytes("TOOL-PlayerLog"));
                File.WriteAllText(Path.Combine(d, "manifest.ini"), "[Mod]\nName=PlayerLog\nTool=1\nInternal=1\nDll=Nioh3PlayerLog.dll\n");
            }
            // Stale unmanifested legacy UI/Menu DLL must NOT show up as a standalone mod card
            string staleUiMenu = Path.Combine(packGame, "UI", "Menu");
            Directory.CreateDirectory(staleUiMenu);
            File.WriteAllBytes(Path.Combine(staleUiMenu, "Nioh3Menu.dll"), Encoding.ASCII.GetBytes("STALE-MENU"));
            var plib = new Library(packGame);
            var pmods = plib.Read();
            Check(!pmods.Any(m => m.Name.Equals("Nioh3Engine.asi", StringComparison.OrdinalIgnoreCase)),
                "Layout-2 hides Nioh3Engine.asi root host loader from mod list");
            Check(!pmods.Any(m => m.ModuleKey == "DarkRealm" || m.ModuleKey == "TokoyamiWatch" || m.ModuleKey == "PlayerLog" || m.ModuleKey == "Tools"),
                "Layout-2 hides the retired DarkRealm leftover and the Tokoyami Watch / Player Log tools (Mods\\Tools) from the mod list");
            Check(pmods.Count(m => m.ModuleKey == "ArtsProficiency") == 1
                && pmods.Count(m => m.ModuleKey == "EnemyAI") == 1 && pmods.Count(m => m.ModuleKey == "BossInsert") == 1,
                "2.0.28: Arts Proficiency, Enemy AI and Boss Insert each have exactly one card of their own");
            Check(!pmods.Any(m => m.Name.Equals("UI/Menu", StringComparison.OrdinalIgnoreCase)),
                "Layout-2 hides stale unmanifested UI/Menu DLL from mod list");
            var brMod = pmods.FirstOrDefault(m => m.ModuleKey == "BossRematch");
            var wxMod = pmods.FirstOrDefault(m => m.ModuleKey == "Weather");
            Check(brMod != null && brMod.DisplayName == "Boss Rematch" && !string.IsNullOrWhiteSpace(brMod.Description)
                && wxMod != null && wxMod.DisplayName == "Weather & Time of Day" && wxMod.SubPackId == "subpack:qol" && wxMod.SubPackName == "QoL & Visuals",
                "Built-in Layout-2 modules get human-readable display names, descriptions, and nested QoL/HUD/Combat sub-packs");
            Check(Names.HumanizeModulePath("Mods/CustomComboMod") == "Custom Combo Mod",
                "HumanizeModulePath converts manifest-less Mods/<CamelCase> keys into clean titles");
            var perfPack = pmods.Where(m => m.PackId == "pack:engine-fix").ToList();
            var sidePack = pmods.Where(m => m.PackId == "pack:side-mods").ToList();
            Check(perfPack.Count == 5 && perfPack.All(m => m.PackName == "Nioh 3 Engine Fix"),
                "5 Performance/* modules group into Nioh 3 Engine Fix mod pack");
            Check(sidePack.Count == 9 && sidePack.All(m => m.PackName == "Engine Fix Side Mods")
                && sidePack.Count(m => m.SubPackId == "subpack:qol") == 2
                && sidePack.Count(m => m.SubPackId == "subpack:hud") == 2
                && sidePack.Count(m => m.SubPackId == "subpack:combat") == 5,
                "User-facing Mods/* modules group into Engine Fix Side Mods with nested QoL & Visuals, HUD & Meters, and Combat & Gameplay sub-packs");
            // 2.0.28 (rule 13): toggling Training moves no other mod in Nioh3Engine.ini
            var trMod = sidePack.First(m => m.ModuleKey == "Training");
            plib.Toggle(trMod);
            string engIniTxt = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
            Check(engIniTxt.Contains("Training=0") && !engIniTxt.Contains("BossInsert") && !engIniTxt.Contains("EnemyAI") && !engIniTxt.Contains("DarkRealm"),
                "Toggling Training off writes only Training: Boss Insert and Enemy AI stay on; the retired DarkRealm gets no [Mods] key");
            Check(!engIniTxt.Contains("ArtsProficiency=0") && !engIniTxt.Contains("PlayerLog=0") && !engIniTxt.Contains("TokoyamiWatch"),
                "2.0.28: Training off leaves Arts Proficiency and the Tokoyami Watch / Player Log tools running (no [Mods] write)");
            {   // Arts Proficiency's card toggles only its own mod; the Player Log tool never gets a [Mods] key
                var apMod = plib.Read().First(m => m.ModuleKey == "ArtsProficiency");
                plib.Toggle(apMod);
                string a1 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(a1.Contains("ArtsProficiency=0") && !a1.Contains("PlayerLog") && a1.Contains("Training=0") && !a1.Contains("TokoyamiWatch"),
                    "Arts Proficiency's card turns off only Arts Proficiency");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "ArtsProficiency"));
                string a3 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(a3.Contains("ArtsProficiency=1") && !a3.Contains("PlayerLog") && a3.Contains("Training=0") && !a3.Contains("BossInsert"),
                    "Turning Arts Proficiency back on leaves Training and Boss Insert as they were");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "EnemyAI"));
                string a4 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(a4.Contains("EnemyAI=0") && !a4.Contains("BossInsert") && a4.Contains("Training=0") && a4.Contains("ArtsProficiency=1"),
                    "Enemy AI's card turns off only Enemy AI");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "BossInsert"));
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "Training"));
                string a5 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(a5.Contains("BossInsert=0") && a5.Contains("EnemyAI=0") && a5.Contains("Training=1"),
                    "Boss Insert's card turns off only Boss Insert; Training back on leaves both off (no sync)");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "EnemyAI"));
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "BossInsert"));
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "Training"));
            }
            {   // built-in Mod Packs category
                string layout = EngineLayout.At(plib.Root, "shrine-layout.json");
                byte[] kept = File.Exists(layout) ? File.ReadAllBytes(layout) : null;
                Func<string, string[]> inCat = title => Arrangement.Read(plib.Root, plib.Read()).Single(c => c.Name == title).Mods.OrderBy(n => n).ToArray();
                string[] perfNames = perfPack.Select(m => m.Name).ToArray(), sideNames = sidePack.Select(m => m.Name).OrderBy(n => n).ToArray();
                if (kept != null) File.Delete(layout);
                string[] ours = perfNames.Concat(sideNames).OrderBy(n => n).ToArray();
                Check(inCat("Mod Packs").SequenceEqual(ours) && !Arrangement.Read(plib.Root, plib.Read()).Any(c => c.Name == "Engine Fix"),
                    "a fresh install puts Engine Fix and its side mods in Mod Packs, with no Engine Fix category");
                Func<string> firstTwo = () => string.Join(", ", Arrangement.Read(plib.Root, plib.Read()).Take(2).Select(c => c.Name).ToArray());
                Check(firstTwo() == "Mod Packs, Skins", "a fresh list starts with Mod Packs, then Skins");
                var packDesk = new Desktop(Path.Combine(temp, "packtips-ui.txt"), plib.Root, false);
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
                var js = new System.Web.Script.Serialization.JavaScriptSerializer();
                File.WriteAllText(layout, js.Serialize(new[] {
                    new Category { Name = "Mine", Mods = new List<string> { sideNames[0] } },
                    new Category { Name = "Uncategorized", Mods = perfNames.Concat(sideNames.Skip(1)).ToList() } }));
                Check(inCat("Mod Packs").SequenceEqual(ours.Where(n => n != sideNames[0])) && inCat("Mine").SequenceEqual(sideNames.Take(1)),
                    "a list saved by an older version gets the Mod Packs category, and a mod the player filed stays there");
                Check(firstTwo() == "Mod Packs, Skins", "an older saved list gets the same order");
                Arrangement.MovePack(plib, "pack:engine-fix", "Mod Packs", "Uncategorized", null, false);
                Check(inCat("Mod Packs").SequenceEqual(sideNames.Skip(1)) && perfNames.All(n => inCat("Uncategorized").Contains(n)), "a pack dragged out of its category stays out");
                if (kept != null) File.WriteAllBytes(layout, kept); else File.Delete(layout);
            }
            // Master TogglePack turns all 5 Performance modules off then back on
            int turnedOff = plib.TogglePack(perfPack, false);
            Check(turnedOff == 5 && plib.Read().Where(m => m.PackId == "pack:engine-fix").All(m => !m.Enabled),
                "TogglePack disables all 5 Performance modules in one action");
            int turnedOn = plib.TogglePack(plib.Read().Where(m => m.PackId == "pack:engine-fix"), true);
            Check(turnedOn == 5 && plib.Read().Where(m => m.PackId == "pack:engine-fix").All(m => m.Enabled),
                "TogglePack re-enables all 5 Performance modules in one action");
            // Community multi-.asi Mod Pack import
            string commPackDir = Path.Combine(temp, "CombatOverhaulPack");
            Directory.CreateDirectory(commPackDir);
            File.WriteAllText(Path.Combine(commPackDir, "pack.ini"), "Name=Combat Overhaul Pack\r\n");
            File.WriteAllBytes(Path.Combine(commPackDir, "QuickStep.asi"), Encoding.ASCII.GetBytes("QS"));
            File.WriteAllBytes(Path.Combine(commPackDir, "ParryPlus.asi"), Encoding.ASCII.GetBytes("PP"));
            Check(plib.LooksLikeMultiModPack(commPackDir), "Recognizes multi-.asi folder as a community Mod Pack");
            string packImp = plib.ImportModPack(commPackDir);
            var commMods = plib.Read().Where(m => m.PackName == "Combat Overhaul Pack").ToList();
            Check(packImp.Contains("Combat Overhaul Pack") && commMods.Count == 2 && commMods.All(m => !m.Enabled),
                "ImportModPack imports community multi-.asi pack parked Off and groups both under Combat Overhaul Pack");
            // In-app custom Mod Pack creation, editing/renaming, and ungrouping without deleting files
            plib.SaveCustomPackExact(null, "My Boss Pack", new[] { "Mods/BossRematch", "Mods/StyleMeter" });
            Check(plib.IsCustomPack("My Boss Pack")
                && plib.Read().Count(m => m.PackName == "My Boss Pack") == 2,
                "SaveCustomPackExact creates a custom Mod Pack from already-installed mods (overriding default pack)");
            plib.SaveCustomPackExact("My Boss Pack", "Renamed Boss Pack", new[] { "Mods/BossRematch", "Mods/StyleMeter", "QuickStep.asi" });
            Check(!plib.IsCustomPack("My Boss Pack") && plib.IsCustomPack("Renamed Boss Pack")
                && plib.Read().Count(m => m.PackName == "Renamed Boss Pack") == 3,
                "SaveCustomPackExact renames and updates members of an existing custom Mod Pack");
            plib.UngroupCustomPack("Renamed Boss Pack");
            Check(!plib.IsCustomPack("Renamed Boss Pack")
                && plib.Read().Any(m => m.Name == "QuickStep.asi")
                && plib.Read().First(m => m.Name == "Mods/BossRematch").PackName == "Engine Fix Side Mods",
                "UngroupCustomPack removes custom pack grouping while preserving all mod files");

            // 8b. Report #304: Requires= (manifest.ini, or ModDeps.BuiltInRequires without one) is enforced on every switch
            string depGame = Path.Combine(temp, "deps-l2-game");
            Directory.CreateDirectory(depGame);
            File.WriteAllBytes(Path.Combine(depGame, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(depGame, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-HOST"));
            Action<string, string, string> depMod = (grp, key, manifest) => {
                string d = Path.Combine(depGame, grp, key);
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, "Nioh3" + key + ".dll"), Encoding.ASCII.GetBytes("DLL-" + key));
                if (manifest != null) File.WriteAllText(Path.Combine(d, "manifest.ini"), manifest, new UTF8Encoding(false));
            };
            depMod("Performance", "EngineFix", null);
            depMod("Mods", "Training", null);
            depMod("Mods", "BossRematch", null);
            depMod("Mods", "StyleMeter", "[Mod]\r\nName=StyleMeter\r\nDll=Nioh3StyleMeter.dll\r\nRequires=Training\r\nPack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\n");
            depMod("Mods", "DpsMeter", "[Mod]\r\nName=DpsMeter\r\nDll=Nioh3DpsMeter.dll\r\nRequires=Training\r\nPack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\n");
            depMod("Mods", "ExtraWeapons", "[Mod]\r\nName=ExtraWeapons\r\nDll=Nioh3ExtraWeapons.dll\r\nRequires=Training\r\nPack=Engine Fix Side Mods\r\nSubPack=Combat & Gameplay\r\n");
            depMod("Mods", "Ghostly", "[Mod]\r\nName=Ghostly\r\nDll=Nioh3Ghostly.dll\r\nRequires=Ghost\r\n");
            depMod("Mods", "EnemyAI", null);
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\n");
            var depLib = new Library(depGame);
            Func<string, Mod> depM = k => depLib.Read().First(m => m.ModuleKey == k);
            Func<string, bool> depOn = k => depM(k).Enabled;
            Check(depM("StyleMeter").Requires.SequenceEqual(new[] { "Training" }) && depM("Training").Requires.Length == 0
                && ModDeps.RequiresFor("EnemyAI", false, null).Length == 0 && ModDeps.RequiresFor("BossInsert", false, null).Length == 0
                && ModDeps.RequiresFor("EnemyAI", true, new string[0]).Length == 0
                && ModDeps.ParseRequires(" Training ,BossRematch, training,bad name").SequenceEqual(new[] { "Training", "BossRematch" }),
                "Requires= is read from manifest.ini (a manifest wins over the built-in list, even when it lists nothing)");
            var depWouldGo = depLib.DependentsTurnedOffBy(new[] { depM("Training") }).Select(m => m.ModuleKey).OrderBy(k => k).ToArray();
            Check(depWouldGo.SequenceEqual(new[] { "DpsMeter", "ExtraWeapons", "StyleMeter" }),
                "Turning Training off names the mods that need it before anything changes (" + string.Join(",", depWouldGo) + ")");
            depLib.Toggle(depM("Training"));
            Check(!depOn("Training") && !depOn("StyleMeter") && !depOn("DpsMeter") && !depOn("ExtraWeapons") && depOn("BossRematch") && depLib.LastDepChanges.Count == 3
                && depLib.LastDepChanges.Any(n => n.Contains("Style Meter turned off (it needs Training & Practice Suite)")),
                "Turning a required mod off turns off every mod that needs it (" + string.Join("; ", depLib.LastDepChanges) + ")");
            depLib.Toggle(depM("StyleMeter"));
            Check(depOn("StyleMeter") && depOn("Training") && !depOn("DpsMeter") && depLib.LastDepChanges.Count == 1
                && depLib.LastDepChanges[0].Contains("Training & Practice Suite turned on (Style Meter needs it)"),
                "Turning a mod on turns on what it Requires (and nothing else)");
            // the report #304 click: the Combat & Gameplay pack Off must not leave Style Meter on without Training
            var depCombat = depLib.Read().Where(m => m.SubPackId == "subpack:combat").ToList();
            var depPackGo = depLib.DependentsTurnedOffBy(depCombat.Where(m => m.Enabled)).Select(m => m.ModuleKey).ToArray();
            int depPc = depLib.TogglePack(depCombat, false);
            Check(depPackGo.SequenceEqual(new[] { "StyleMeter" }) && !depOn("Training") && !depOn("StyleMeter") && !depOn("BossRematch")
                && depLib.LastDepChanges.Count == 1 && depLib.LastDepChanges[0].StartsWith("Style Meter turned off"),
                "Pack Off follows the same rule: a mod outside the pack that needs a pack member goes off too (" + depPc + " in pack)");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:hud"), true);
            Check(depOn("StyleMeter") && depOn("DpsMeter") && depOn("Training") && depLib.LastDepChanges.Count == 1,
                "Pack On turns on what its members Require, also outside the pack");
            // stale list: two switches from one Read() must not flip a cascaded mod back on (Toggle All / bulk paths use SetEnabled)
            var depSnap = depLib.Read();
            depLib.SetEnabled(depSnap.First(m => m.ModuleKey == "Training"), false);
            depLib.SetEnabled(depSnap.First(m => m.ModuleKey == "StyleMeter"), false);
            Check(!depOn("Training") && !depOn("StyleMeter") && depOn("DpsMeter"), "SetEnabled sets the given state from a stale list (no Requires rules)");
            // health check: an enabled mod whose requirement is off (the old state, a hand edit or the in-game menu)
            var hcDeps = DiagnosticsBundle.RunHealthCheck(depGame, depLib, null);
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=1\r\nTraining=0\r\nStyleMeter=1\r\n");
            var hcDeps2 = DiagnosticsBundle.RunHealthCheck(depGame, depLib, null);
            Check(hcDeps.Items.Any(i => i.Title == "DPS Meter needs Training & Practice Suite, which is off" && i.Severity == HealthSeverity.Warn)
                && hcDeps2.Items.Any(i => i.Title == "Style Meter needs Training & Practice Suite, which is off")
                && hcDeps2.Items.Any(i => i.Title == "Ghostly needs Ghost, which is not installed"),
                "Health check warns for an enabled mod whose Requires= target is off or not installed");
            // presets / profiles: set as saved, then on wins (a profile with Style Meter on and Training off gets Training on)
            var depProf = new ModProfile { Name = "Meter only" };
            depProf.Modules["StyleMeter"] = true;
            depProf.Modules["Training"] = false;
            depProf.Modules["DpsMeter"] = false;
            var depRes = ProfileStore.Apply(depProf, depLib, new SettingsStore(depGame));
            Check(depOn("StyleMeter") && depOn("Training") && !depOn("DpsMeter") && depRes.Message.Contains("Training & Practice Suite turned on ("),
                "Applying a profile turns on what its enabled mods Require ('" + depRes.Message + "')");
            Check(depLib.FixUnmetRequires().Count == 0 && ModDeps.UnmetIn(depLib.Read()).All(u => u.Need == null),
                "FixUnmetRequires leaves only requirements that are not installed");
            // report #304 UX: Settings of a mod that is off (or whose requirement is off) say so; same ini keys as in game
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nTraining=0\r\nStyleMeter=1\r\nDpsMeter=0\r\n");
            var offMods = depLib.Read();
            string smNote = Desktop.ModuleOffNote(new SettingCategory { Id = "Manifest:StyleMeter" }, offMods);
            string dpsNote = Desktop.ModuleOffNote(new SettingCategory { Id = "Manifest:DpsMeter" }, offMods);
            string trNote = Desktop.ModuleOffNote(new SettingCategory { Id = "Training:Practice", IniPath = "Nioh3Training.ini" }, offMods);
            string efNote = Desktop.ModuleOffNote(new SettingCategory { Id = "Overlay:Fps" }, offMods);
            Check(smNote != null && smNote.StartsWith("Style Meter needs Training & Practice Suite, which is off")
                && dpsNote != null && dpsNote.StartsWith("DPS Meter is off") && trNote != null && trNote.StartsWith("Training & Practice Suite is off")
                && efNote == null && Desktop.ModuleOffNote(new SettingCategory { Id = "Manifest:BossRematch" }, offMods) == null,
                "Settings pages of a mod that is off, or needs a mod that is off, carry a note ('" + smNote + "')");

            // B11: Jumpscare is opt-in only: a pack switch turned on skips it, turned off still turns it off
            depMod("Mods", "Jumpscare", "[Mod]\r\nName=Jumpscare\r\nDll=Nioh3Jumpscare.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=Combat & Gameplay\r\n");
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nJumpscare=0\r\nTraining=0\r\nBossRematch=0\r\n");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:combat"), true);
            bool jsAfterOn = depOn("Jumpscare"), trAfterOn = depOn("Training");
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nJumpscare=1\r\n");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:combat"), false);
            Check(!jsAfterOn && trAfterOn && !depOn("Jumpscare"), "Pack On never turns Jumpscare on (opt-in); Pack Off still turns it off");
            // missing or from an older release: the card and the off-by-default rule stay as we shipped them
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\n");
            var jsOld = depM("Jumpscare");
            File.Delete(Path.Combine(depGame, "Mods", "Jumpscare", "manifest.ini"));
            var jsNone = depM("Jumpscare");
            Check(new[] { jsOld, jsNone }.All(j => j.OptIn && !j.Enabled && j.DisplayName == "Jumpscare" && j.SubPackId == "subpack:combat"),
                "A mod of ours with an older or missing manifest keeps its name, category and default state");

            // 8b2. The Shader Optimizer's DLL is deleted, not turned off: Mod Forge puts the game's shader files back (test_shrine.py ShaderFilesModGone)
            depMod("Performance", "FpsShaders", null);
            string sfGame = Path.Combine(depGame, "shader_dx12", "0x29ee0902.file"), sfKeep = Path.Combine(depGame, "Nioh3Mod_shader_dx12");
            Func<string, string> sfHash = t => { using (var h = System.Security.Cryptography.SHA256.Create()) return BitConverter.ToString(h.ComputeHash(Encoding.ASCII.GetBytes(t))).Replace("-", "").ToLowerInvariant(); };
            Action<string, string> sfStage = (now, orig) => {
                Directory.CreateDirectory(Path.GetDirectoryName(sfGame));
                Directory.CreateDirectory(Path.Combine(sfKeep, "original"));
                File.WriteAllText(sfGame, now, Encoding.ASCII);
                File.WriteAllText(Path.Combine(sfKeep, "original", "0x29ee0902.file"), orig, Encoding.ASCII);
                File.WriteAllText(Path.Combine(sfKeep, "shaders.txt"), "# table\r\n0x29ee0902.file " + sfHash("game") + " " + sfHash("ours") + "\r\n", Encoding.ASCII);
            };
            sfStage("ours", "game");
            int sfInstalled = ShaderFiles.PutBack(depGame);
            bool sfLeft = File.ReadAllText(sfGame) == "ours", sfRunning = LiveBridge.IsGameRunning();  // a running game is left alone
            depLib.Delete(depM("FpsShaders"), false);
            Check(sfInstalled == 0 && sfLeft && (sfRunning || File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep)),
                "Deleting the Shader Optimizer puts the game's own shader files back; while it is installed they are left to it" + (sfRunning ? " (game running: not now)" : ""));
            sfStage("ours", "game");
            LegacyAsiRepair.Run(depGame);
            Check(sfRunning || File.ReadAllText(sfGame) == "game", "Its DLL deleted by hand: the files are put back when Mod Forge starts" + (sfRunning ? " (game running: not now)" : ""));
            sfStage("ours", "game");
            Check(ShaderFiles.PutBack(depGame) == 1 && File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep)
                && Directory.GetFiles(Path.GetDirectoryName(sfGame)).Length == 1, "The game's shader file is put back whole and nothing of ours is left");
            sfStage("a newer game file", "game");
            int sfNew = ShaderFiles.PutBack(depGame);
            bool sfNewLeft = File.ReadAllText(sfGame) == "a newer game file";
            sfStage("ours", "broken");
            Check(sfNew == 0 && sfNewLeft && ShaderFiles.PutBack(depGame) == 0 && File.ReadAllText(sfGame) == "ours",
                "A shader file the game updated, or a damaged original, is never touched");
            Directory.Delete(sfKeep, true);
            // Vanilla mode with the Shader Optimizer installed: its DLL does not run then, so Mod Forge puts the files back. A game folder of its own.
            if (!sfRunning) {
                string vanGame = Path.Combine(depGame, "van"), vanLoader = Path.Combine(vanGame, "winmm.dll"), vanDll = Path.Combine(vanGame, "Performance", "FpsShaders", "Nioh3FpsShaders.dll");
                string depFile = sfGame, depKeep = sfKeep;
                sfGame = Path.Combine(vanGame, "shader_dx12", "0x29ee0902.file");
                sfKeep = Path.Combine(vanGame, "Nioh3Mod_shader_dx12");
                Directory.CreateDirectory(Path.GetDirectoryName(vanDll));
                File.WriteAllText(vanDll, "dll", Encoding.ASCII);
                File.WriteAllText(vanLoader, "loader", Encoding.ASCII);
                sfStage("ours", "game");
                var sfVan = VanillaLaunch.EnterVanillaMode(vanGame);
                Check(File.Exists(vanDll) && sfVan.IsVanilla && sfVan.Message.Contains("1 game shader file put back") && File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep),
                    "Vanilla mode puts the game's own shader files back, with the Shader Optimizer still installed");
                VanillaLaunch.RestoreMods(vanGame);
                Check(File.Exists(vanLoader) && File.Exists(vanDll) && File.ReadAllText(sfGame) == "game", "Restore Mods leaves the shader files to the Shader Optimizer's next start");
                sfStage("a newer game file", "game");
                sfVan = VanillaLaunch.EnterVanillaMode(vanGame);
                Check(sfVan.IsVanilla && !sfVan.Message.Contains("shader") && File.ReadAllText(sfGame) == "a newer game file", "Vanilla mode never touches a shader file the game updated");
                VanillaLaunch.RestoreMods(vanGame);
                File.Delete(vanLoader);
                sfStage("ours", "game");
                sfVan = VanillaLaunch.EnterVanillaMode(vanGame);
                Check(!sfVan.IsVanilla && File.ReadAllText(sfGame) == "game" && sfVan.Message.Contains("shader file put back"), "With no loader left to park, the shader files are still put back");
                Directory.Delete(vanGame, true);
                sfGame = depFile; sfKeep = depKeep;
            }

            // 8c. A made-up mod folder with a manifest is a full mod, and no source file names it (test_shrine.py DroppedInModTests)
            Check(ReportIndex.ModAreaOf("dropmod") == null, "A mod that is not installed has no report area");
            depMod("Mods", "DropMod", "[Mod]\r\nName=DropMod\r\nDll=Nioh3DropMod.dll\r\nDisplayName=Dropped Mod\r\nDescription=Made up\r\n"
                + "Pack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\nOrder=145\r\nLiveToggle=1\r\nDefaultOn=0\r\nReportArea=meters\r\n"
                + "IniPollMs=500\r\nProfileGroup=gameplay\r\n[Row]\r\nType=toggle\r\nLabel=Glow\r\nSection=Drop\r\nKey=Glow\r\nDefault=1\r\n");
            depMod("Performance", "DropPerf", "[Mod]\r\nName=DropPerf\r\nDll=Nioh3DropPerf.dll\r\nPack=Nioh 3 Engine Fix\r\nReportArea=fps\r\n"
                + "ProfileGroup=performance\r\n[Row]\r\nType=toggle\r\nLabel=Fast\r\nSection=Drop\r\nKey=Fast\r\nDefault=1\r\n");
            var dropM = depM("DropMod");
            var dropP = depM("DropPerf");
            Check(dropM.DisplayName == "Dropped Mod" && dropM.Description == "Made up" && dropM.PackName == "Engine Fix Side Mods" && dropM.SubPackId == "subpack:hud"
                && dropP.PackName == "Nioh 3 Engine Fix" && dropP.Enabled, "A dropped-in mod gets a card in the category its manifest names");
            bool dropFirst = dropM.Enabled;
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:hud"), true);
            bool dropPack = depOn("DropMod");
            depLib.Toggle(depM("DropMod"));
            Check(!dropFirst && !dropPack && depOn("DropMod"), "DefaultOn=0: a dropped-in mod is off until the player turns it on by itself");
            var dropRows = new SettingsStore(depGame).Categories.SelectMany(c => c.Items).ToList();
            var dropGlow = dropRows.FirstOrDefault(i => i.Id == "Manifest:DropMod:Drop.Glow");
            var dropFast = dropRows.FirstOrDefault(i => i.Id == "Manifest:DropPerf:Drop.Fast");
            Check(dropGlow != null && dropGlow.ApplyNote == "Applies live (~0.5 s)" && dropFast != null && dropFast.ApplyNote == "Applies on next launch"
                && dropFast.IniPath.EndsWith("\\Performance\\DropPerf\\DropPerf.ini", StringComparison.OrdinalIgnoreCase),
                "The settings of a dropped-in mod show, in Mods and Performance, with a truthful apply note");
            Check(ReportIndex.ModAreaOf("dropmod") == "meters" && ReportIndex.ModAreaOf("dropperf") == "fps"
                && ReportIndex.SettingsFor("meters").Contains("Mods.DropMod") && ModCatalog.InProfileGroup("gameplay").Contains("DropMod")
                && ModCatalog.InProfileGroup("performance").Contains("DropPerf"), "Reports and quick profiles know a dropped-in mod from its manifest");
            Directory.Delete(Path.Combine(depGame, "Mods", "DropMod"), true);
            depLib.Read();
            Check(ReportIndex.ModAreaOf("dropmod") == null && !ModCatalog.InProfileGroup("gameplay").Contains("DropMod"), "A removed mod is forgotten");

            // 8c. Mod combos: Combo=Partner|text (manifest.ini, or ModDeps.BuiltInCombos without one), shown on both mods' rows:
            // lit when the other mod is installed and on, dim "(turn on X)" when off, hidden when not installed
            Check(ModCombos.StateOf(false, true) == ModCombos.State.Hidden && ModCombos.StateOf(true, false) == ModCombos.State.Dim
                && ModCombos.StateOf(true, true) == ModCombos.State.Lit
                && ModCombos.Format("Boss Rematch", "x", ModCombos.State.Lit) == "With Boss Rematch: x"
                && ModCombos.Format("Boss Rematch", "x", ModCombos.State.Dim) == "With Boss Rematch: x (turn on Boss Rematch)"
                && ModCombos.Format("Boss Rematch", "x", ModCombos.State.Hidden) == "",
                "Combo rule: hidden / dim / lit and the line text (same as n3combo_calc.h)");
            var pc = ModDeps.ParseCombo("StyleMeter", " BossRematch | style rank ");
            Check(pc != null && pc.Partner == "BossRematch" && pc.Text == "style rank" && pc.Mod == "StyleMeter"
                && ModDeps.ParseCombo("A", "B") == null && ModDeps.ParseCombo("A", "|x") == null && ModDeps.ParseCombo("A", "Bad name|x") == null
                && ModDeps.ParseCombo("A", "B|") == null && ModDeps.ParseCombo("A", "a|self") == null && ModDeps.ParseCombo("A", "B|x|y") == null
                && ModDeps.ParseCombo("A", "B|caf\u00e9") == null && ModDeps.ParseCombo("A", "B|" + new string('x', 65)) == null
                && ModDeps.ParseCombo("A", "B|" + new string('x', 64)) != null,
                "Combo= parsing: Partner|text, ASCII, max 64, bad lines dropped (same as n3manifest.h ParseCombo)");
            string cbGame = Path.Combine(temp, "combos-game");
            Directory.CreateDirectory(cbGame);
            File.WriteAllBytes(Path.Combine(cbGame, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(cbGame, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-HOST"));
            Action<string, string, string, string> cbMod = (grp, key, dll, manifest) => {
                string d = Path.Combine(cbGame, grp, key);
                Directory.CreateDirectory(d);
                File.WriteAllBytes(Path.Combine(d, dll), Encoding.ASCII.GetBytes("DLL-" + key));
                if (manifest != null) File.WriteAllText(Path.Combine(d, "manifest.ini"), manifest, new UTF8Encoding(false));
            };
            Func<string, string, string> shippedManifest0 = (folder, fallback) => {
                string p = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(typeof(Verify).Assembly.Location), "..", "..", "..", "mod", folder, "manifest.ini"));
                return File.Exists(p) ? File.ReadAllText(p) : fallback;
            };
            cbMod("Performance", "EngineFix", "Nioh3EngineFix.dll", null);
            cbMod("Mods", "BossRematch", "Nioh3BossRematch.dll", shippedManifest0("Nioh3BossRematch",  // 2.0.28: its own manifest (Combo=Training)
                "[Mod]\r\nName=BossRematch\r\nDisplayName=Boss Rematch\r\nDll=Nioh3BossRematch.dll\r\n"
                + "Combo=Training|Training trips from Boss Matches; Return gate opens Training\r\n"));
            cbMod("Mods", "Training", "Nioh3Training.dll", null);
            cbMod("Mods", "BossRush", "Nioh3BossRush.dll", shippedManifest0("bossrush",
                "[Mod]\r\nName=BossRush\r\nDisplayName=Boss Rush\r\nDll=Nioh3BossRush.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=Combat & Gameplay\r\n"));
            // the shipped manifests themselves (repo checkout next to the build), else the same Combo= lines
            Func<string, string, string> shippedManifest = shippedManifest0;
            cbMod("Mods", "StyleMeter", "Nioh3StyleMeter.dll", shippedManifest("stylemeter",
                "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\n"
                + "Combo=BossRematch|rank card after each boss fight\r\nCombo=BossRush|final style score and rank on the Boss Rush clear card\r\n"
                + "Combo=SoulCores|Soul core points for the forms Soul Cores starts\r\n"));
            cbMod("Mods", "CamKi", "Nioh3CamKiProbe.dll", shippedManifest("Nioh3CamKiProbe",
                "[Mod]\r\nName=CamKi\r\nDisplayName=Camera Customization\r\nDll=Nioh3CamKiProbe.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=QoL & Visuals\r\n"
                + "Combo=SoulCores|camera follows big soul core forms\r\n"));
            cbMod("Mods", "SoulCores", "Nioh3SoulCores.dll", null);
            cbMod("Mods", "DpsMeter", "Nioh3DpsMeter.dll", "[Mod]\r\nName=DpsMeter\r\nDisplayName=DPS Meter\r\nDll=Nioh3DpsMeter.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\n");
            cbMod("Mods", "Lonely", "Lonely.dll", "[Mod]\r\nName=Lonely\r\nDll=Lonely.dll\r\nCombo=NotInstalled|never shown\r\n");
            File.WriteAllText(Path.Combine(cbGame, "Nioh3Engine.ini"), "[Mods]\r\nTraining=0\r\n");
            var cbLib = new Library(cbGame);
            var cbMods = cbLib.Read();
            Func<string, List<ModCombos.Line>> cbLines = k => ModCombos.LinesFor(cbMods.First(m => m.ModuleKey == k), cbMods);
            var smL = cbLines("StyleMeter");
            var brL = cbLines("BossRematch");
            var trL = cbLines("Training");
            Check(cbMods.First(m => m.ModuleKey == "StyleMeter").Combos.Length == 3 && cbMods.First(m => m.ModuleKey == "BossRematch").Combos.Length == 1
                && cbMods.First(m => m.ModuleKey == "BossRematch").Combos[0].Partner == "Training"
                && ModDeps.BuiltInCombos.Length == 0 && ModDeps.CombosFor("X", false, null).Length == 0,
                "Combos come from manifest.ini Combo= lines (2.0.28: Boss Rematch ships one, no built-in combo is left)");
            var rushL = cbLines("BossRush");
            Check(smL.Count == 3 && smL.All(l => l.State == ModCombos.State.Lit) && smL[0].OtherKey == "BossRematch" && smL[1].OtherKey == "BossRush" && smL[2].OtherKey == "SoulCores"
                && smL[1].Shown == "With Boss Rush: final style score and rank on the Boss Rush clear card",
                "Style Meter's row: lit lines with Boss Rematch, Boss Rush and Soul Cores ('" + (smL.Count > 1 ? smL[1].Shown : "") + "')");
            Check(rushL.Count == 1 && rushL[0].OtherKey == "StyleMeter" && rushL[0].State == ModCombos.State.Lit
                && rushL[0].Shown == "With Style Meter: final style score and rank on the Boss Rush clear card",
                "Boss Rush's row: the clear card's style line with Style Meter");
            var scL = cbLines("SoulCores");
            scL = scL.Where(l => l.OtherKey != "StyleMeter").ToList();  // + the Style Meter soul core points line (its Combo=SoulCores)
            Check(cbLines("SoulCores").Count == 2 && scL.Count == 1 && scL[0].OtherKey == "CamKi" && scL[0].State == ModCombos.State.Lit
                && scL[0].Shown == "With Camera Customization: camera follows big soul core forms"
                && cbLines("CamKi").Count == 1 && cbLines("CamKi")[0].OtherKey == "SoulCores",
                "Soul Cores' row: the camera combo with Camera Customization (Nioh3SoulCores_Camera* exports)");
            Check(brL.Count == 2 && brL.Count(l => l.OtherKey == "StyleMeter") == 1 && !brL.Any(l => l.OtherKey == "CamKi")
                && brL.Any(l => l.OtherKey == "Training" && l.Shown.Contains("Training trips from Boss Matches; Return gate opens Training")),
                "Boss Rematch's row names Style Meter and Training (F-tr: Training trips / gate jumps); the camera combo is Soul Cores'");
            Check(trL.Count == 1 && trL[0].OtherKey == "BossRematch" && cbLines("DpsMeter").Count == 0 && cbLines("Lonely").Count == 0,
                "Training's row shows the Boss Rematch combo; no line for a mod without combos or whose partner is not installed");
            cbLib.Toggle(cbMods.First(m => m.ModuleKey == "BossRematch"));  // off
            cbMods = cbLib.Read();
            smL = cbLines("StyleMeter");
            Check(smL.Count == 3 && smL[0].State == ModCombos.State.Dim && smL[0].Shown.EndsWith(" (turn on Boss Rematch)")
                && smL[1].State == ModCombos.State.Lit && smL[2].State == ModCombos.State.Lit,
                "Turning Boss Rematch off dims Style Meter's Boss Rematch line (the Boss Rush line stays lit)");
            cbLib.Toggle(cbMods.First(m => m.ModuleKey == "BossRematch"));  // back on
            Directory.Delete(Path.Combine(cbGame, "Mods", "BossRematch"), true);
            cbMods = cbLib.Read();
            Check(cbLines("StyleMeter").Count == 2 && cbLines("StyleMeter")[0].OtherKey == "BossRush" && cbLines("CamKi").Count == 1,
                "Boss Rematch not installed: its combo lines are hidden (Style Meter keeps its Boss Rush line, the camera combo stays)");
            cbMod("Mods", "BossRematch", "Nioh3BossRematch.dll", shippedManifest0("Nioh3BossRematch",  // 2.0.28: its own manifest (Combo=Training)
                "[Mod]\r\nName=BossRematch\r\nDisplayName=Boss Rematch\r\nDll=Nioh3BossRematch.dll\r\n"
                + "Combo=Training|Training trips from Boss Matches; Return gate opens Training\r\n"));
            cbLib.Toggle(cbLib.Read().First(m => m.ModuleKey == "CamKi"));  // off: Soul Cores' camera line goes dim
            // forward compatible: a manifest key / block from a newer release is skipped and logged (once), the mod and its combos stay
            cbMod("Mods", "Futurist", "Futurist.dll", "[Mod]\r\nName=Futurist\r\nDisplayName=Futurist Mod\r\nDll=Futurist.dll\r\nFutureKey=1\r\n"
                + "Combo=BossRematch|future combo\r\n[Row]\r\nType=toggle\r\nLabel=L\r\nSection=S\r\nKey=K\r\nDefault=1\r\nGlow=2\r\n[Future]\r\nX=1\r\n"
                + "[Hotkey]\r\nKind=pad\r\nLabel=H\r\nPad=Back\r\nHold=1\r\n");
            var fut = cbLib.Read().FirstOrDefault(m => m.ModuleKey == "Futurist");
            cbLib.Read();
            string cbLog = File.Exists(ActivityLog.LogPath(cbGame)) ? File.ReadAllText(ActivityLog.LogPath(cbGame)) : "";
            int ignoredLines = cbLog.Split(new[] { "MANIFEST_KEY_IGNORED" }, StringSplitOptions.None).Length - 1;
            Check(fut != null && fut.DisplayName == "Futurist Mod" && fut.Combos.Length == 1 && ignoredLines == 4
                && cbLog.Contains("Mods/Futurist/manifest.ini: line 5: unknown [Mod] key FutureKey (not known to this Mod Forge version)")
                && cbLog.Contains("line 13: unknown [Row] key Glow") && cbLog.Contains("line 14: unknown block [Future]")
                && cbLog.Contains("line 20: unknown [Hotkey] key Hold"),
                "Unknown manifest keys and blocks are skipped and logged once; the mod still shows (" + ignoredLines + " log lines)");
            Directory.Delete(Path.Combine(cbGame, "Mods", "Futurist"), true);
            // the row itself (and a proof picture of it): Style Meter's row carries the lit line
            var cbDesk = new Desktop(Path.Combine(temp, "combos-folder.txt"), cbGame, false);
            cbDesk.Find<TextBox>("SearchBox").Text = "e";  // a search opens every pack, so each row is built
            foreach (var m in cbLib.Read()) cbDesk.ShowModDetails(m.Name, true);
            Check(RowShows(cbDesk.Find<StackPanel>("Rows"), "\u2726 With Boss Rematch: rank card after each boss fight")
                && RowShows(cbDesk.Find<StackPanel>("Rows"), "\u2726 With Camera Customization: camera follows big soul core forms (turn on Camera Customization)"),
                "Mod details show the combo lines (lit and dim)");
            if (shotDir != null) {
                string comboShot = Path.Combine(shotDir, "shrine-combos.png");
                using (var child = Process.Start(new ProcessStartInfo {
                    FileName = typeof(Program).Assembly.Location, UseShellExecute = false,
                    Arguments = "--root \"" + cbGame + "\" --search e --shot \"" + comboShot + "\""
                })) child.WaitForExit();
                Check(File.Exists(comboShot) && new FileInfo(comboShot).Length > 8000, "combos picture is a real png");
            }

            // 9. Emergency Freeze / Slow-Load Capture payload builder + username scrubbing + local backup
            File.WriteAllText(Path.Combine(packGame, "Nioh3EngineFix.log"),
                "[12:00:00] Nioh3EngineFix 1.9.29\r\n" + Home + "TestPlayer99\\Nioh3\\secret.txt\r\n");
            File.WriteAllText(Path.Combine(packGame, "Nioh3EngineFix-heartbeat.txt"),
                "2026-12-17 12:00:05 #000001 gap 5000 | frame 16.7ms age 5000\r\n");
            var emPayload = DiagnosticsBundle.BuildEmergencyFreezePayload(
                packGame, plib, "Stuck on autosave screen at " + Home + "TestPlayer99\\file",
                "launched via Steam", "still running at t=30s",
                new List<string> { "t=1s: alive", "t=30s: alive" },
                new List<string> { "Nioh3EngineFix.asi (4200000 B)" });
            Check(File.Exists(emPayload.LocalReportPath)
                && emPayload.EngineFixVersion == "1.9.29"
                && !emPayload.JsonBody.Contains("TestPlayer99")
                && emPayload.JsonBody.Contains("\"kind\":\"player\"")
                && emPayload.JsonBody.Contains("\"via\":\"keyboard\"")
                && emPayload.JsonBody.Contains("Nioh3EngineFix-heartbeat.txt"),
                "BuildEmergencyFreezePayload scrubs usernames, writes local backup, and produces valid /api/report JSON");

            // 10. Automatic DLC2+ mod compatibility & duplicate Ultimate ASI Loader detector + 1-click fixes
            string compatGame = Path.Combine(temp, "CompatGame");
            Directory.CreateDirectory(compatGame);
            Directory.CreateDirectory(Path.Combine(compatGame, "plugins"));
            Directory.CreateDirectory(Path.Combine(compatGame, "Nioh3SkillMod", "scripts", "items"));
            WriteFakePe(Path.Combine(compatGame, "Nioh3.exe"), ModCompat.Dlc2Timestamp);
            WriteFakePe(Path.Combine(compatGame, "Nioh3SkillMod.asi"), 0x6AA7C106u); // v2.02 pre-DLC2
            File.WriteAllText(Path.Combine(compatGame, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"),
                "writeBytes(p + 0xB440, 0)\r\n");
            WriteFakePe(Path.Combine(compatGame, "plugins", "LooseFileLoader.dll"), 0x6AA7C106u); // pre-DLC2 plugin
            WriteFakePe(Path.Combine(compatGame, "cancel.asi"), 0x6AA7C106u); // verified patch-proof AOB mod
            WriteFakePe(Path.Combine(compatGame, "Nioh3EngineFix.asi"), 0x6AA7C106u); // first-party suite
            File.WriteAllBytes(Path.Combine(compatGame, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-Primary"));
            File.WriteAllBytes(Path.Combine(compatGame, "winmm.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-Duplicate"));

            var compatLib = new Library(compatGame);
            var cmods = compatLib.Read();
            var crep = ModCompat.InspectAll(compatGame, cmods);
            Check(crep.IsDlc2OrNewer && crep.GameTimestamp == ModCompat.Dlc2Timestamp,
                "ModCompat reads DLC2 Nioh3.exe PE TimeDateStamp");

            // 10a. One shared game build table: the 3 known builds get names, an unknown build is OK/info, never a WARN.
            {
                var builds = new[] {
                    new { Ts = 0x6AA7C106u, Patch = "v2.02", Short = "v2.02", Badge = "Nioh 3 v2.02", Dlc2 = false },
                    new { Ts = 0x6B1FC343u, Patch = "DLC2 (v3.00.01)", Short = "DLC2 v3.00.01", Badge = "Nioh 3 DLC2 (v3.00.01)", Dlc2 = true },
                    new { Ts = 0x6B223E95u, Patch = "DLC2 (v3.00.02)", Short = "DLC2 v3.00.02", Badge = "Nioh 3 DLC2 (v3.00.02)", Dlc2 = true },
                    new { Ts = 0x6B300000u, Patch = "newer build 0x6B300000", Short = "newer build 0x6B300000", Badge = "Nioh 3 (newer build 0x6B300000)", Dlc2 = true },
                };
                string buildGame = Path.Combine(temp, "GameBuildTable");
                Directory.CreateDirectory(buildGame);
                foreach (var b in builds) {
                    string tag = "0x" + b.Ts.ToString("X8");
                    WriteFakePe(Path.Combine(buildGame, "Nioh3.exe"), b.Ts);
                    var hr = DiagnosticsBundle.RunHealthCheck(buildGame, new Library(buildGame), null);
                    var patchItem = hr.Items.FirstOrDefault(i => i.Title.StartsWith("Game patch: ", StringComparison.Ordinal));
                    bool known = GameBuilds.IsKnown(b.Ts);
                    Check(GameBuilds.Patch(b.Ts) == b.Patch && GameBuilds.Short(b.Ts) == b.Short && GameBuilds.Badge(b.Ts) == b.Badge
                        && known == (b.Ts != 0x6B300000u),
                        "GameBuilds names " + tag + " as " + b.Badge);
                    Check(hr.DetectedPatch == b.Patch && patchItem != null && patchItem.Severity == HealthSeverity.Ok
                        && !hr.Items.Any(i => i.Title.IndexOf("Unrecognized", StringComparison.OrdinalIgnoreCase) >= 0)
                        && (known || patchItem.Detail.Contains("byte pattern")),
                        "HealthCheck shows " + tag + " as OK '" + b.Patch + "'" + (known ? "" : " with the by-pattern note"));
                    Check(GameFacts.Build(buildGame).Contains("PE stamp " + tag + " (" + b.Short + ")"),
                        "Forge report game line names " + tag + " as " + b.Short);
                    Check(ModCompat.InspectAll(buildGame, new List<Mod>()).IsDlc2OrNewer == b.Dlc2 && GameBuilds.IsDlc2Era(b.Ts) == b.Dlc2,
                        "ModCompat counts " + tag + (b.Dlc2 ? " as DLC2-era" : " as pre-DLC2"));
                }
                Check(GameBuilds.Badge(0x60000000u) == "Nioh 3 (build 0x60000000)" && !GameBuilds.IsDlc2Era(0x60000000u),
                    "GameBuilds names an unknown older stamp without calling it newer");
            }
            Check(crep.EnabledOutdated.Count == 1
                && crep.EnabledOutdated[0].ModName.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)
                && crep.ForMod("Nioh3SkillMod.asi").Kind == ModCompatKind.OutdatedKnownBroken,
                "ModCompat Tier 1 flags pre-DLC2 Nioh3SkillMod (318.enable.lua 0xB440 + pre-DLC2 PE timestamp)");
            Check(crep.EnabledPrePatch.Count == 1
                && crep.EnabledPrePatch[0].ModName.Equals("plugins/LooseFileLoader.dll", StringComparison.OrdinalIgnoreCase)
                && crep.ForMod("plugins/LooseFileLoader.dll").Kind == ModCompatKind.BuiltBeforeGamePatch,
                "ModCompat Tier 2 flags pre-DLC2 plugins/LooseFileLoader.dll as PRE-DLC2 BUILD");
            Check(crep.ForMod("cancel.asi") == null && crep.ForMod("Nioh3EngineFix.asi") == null,
                "ModCompat excludes verified patch-proof cancel.asi and first-party Nioh3EngineFix.asi (zero false positives)");
            Check(crep.DuplicateLoaders.Count == 1
                && crep.PrimaryLoader.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)
                && crep.DuplicateLoaders[0].Equals("winmm.dll", StringComparison.OrdinalIgnoreCase),
                "ModCompat Tier 3 detects duplicate Ultimate ASI Loader (dinput8.dll + winmm.dll)");

            // Health Check integration surfaces all 3 findings
            var chealth = DiagnosticsBundle.RunHealthCheck(compatGame, compatLib, null);
            Check(chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("may not be compatible", StringComparison.OrdinalIgnoreCase) >= 0)
                && chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("built before DLC2", StringComparison.OrdinalIgnoreCase) >= 0)
                && chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("Duplicate ASI loader", StringComparison.OrdinalIgnoreCase) >= 0),
                "RunHealthCheck reports Tier 1 Warn, Tier 2 Warn, and Tier 3 Duplicate ASI Loader Warn");

            // Desktop UI 1-click DisableOutdatedMods & RemoveDuplicateLoaders
            var compatSettings = Path.Combine(temp, "compat-settings.txt");
            var compatDesk = new Desktop(compatSettings, compatGame, false);
            var compatNotices = compatDesk.Find<StackPanel>("Warnings");
            Check(RowShows(compatNotices, "A mod may not be compatible with your game version"), "the outdated-mod notice shows");
            var versionBar = compatDesk.Find<StackPanel>("GameVersions");
            Check(RowShows(versionBar, "v2.02") && GameBuilds.Supported.Count() == 3
                && GameBuilds.Supported.Count(v => RowShows(versionBar, "\u2713 " + v.Value + "  \u00B7  your game")) == 1,
                "the header lists the supported game versions and marks the player's own");
            Click(FindButtons(compatNotices).First(b => (string)b.Content == "Not now"));
            Check(!RowShows(compatNotices, "A mod may not be compatible with your game version"), "Not now hides the outdated-mod notice");
            var compatAgain = new Desktop(compatSettings, compatGame, false);
            Check(RowShows(compatAgain.Find<StackPanel>("Warnings"), "A mod may not be compatible with your game version"), "the notice is back the next time Mod Forge opens");
            Check(compatDesk.DisableOutdatedMods() == 1
                && !compatLib.Read().First(m => m.Name.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)).Enabled,
                "DisableOutdatedMods disables pre-DLC2 Nioh3SkillMod.asi in one click");
            // Auto-fix ASI / dinput8 (on by default) already parks it on the Desktop's first refresh; the button covers Off.
            int dupRemoved = compatDesk.RemoveDuplicateLoaders();
            Check(dupRemoved <= 1
                && ModCompat.ScanUalLoaders(compatGame).Count == 1
                && File.Exists(Path.Combine(compatGame, "dinput8.dll"))
                && !File.Exists(Path.Combine(compatGame, "winmm.dll"))
                && File.Exists(Path.Combine(compatGame, "winmm.dll.shrine-off")),
                "Auto-fix / RemoveDuplicateLoaders safely parks redundant winmm.dll as winmm.dll.shrine-off while keeping dinput8.dll");

            // Once Skill Mod author ships DLC2 update (new PE timestamp + updated 0xB450 script), Tier 1 clears automatically
            compatLib.Toggle(compatLib.Read().First(m => m.Name.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)));
            WriteFakePe(Path.Combine(compatGame, "Nioh3SkillMod.asi"), ModCompat.Dlc2Timestamp + 86400u);
            File.WriteAllText(Path.Combine(compatGame, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"),
                "writeBytes(p + 0xB450, 0)\r\n");
            var crepAfter = ModCompat.InspectAll(compatGame, compatLib.Read());
            Check(crepAfter.ForMod("Nioh3SkillMod.asi") == null && crepAfter.EnabledOutdated.Count == 0 && crepAfter.DuplicateLoaders.Count == 0,
                "ModCompat clears SkillMod warning automatically once DLC2-updated binary and script are installed");

            // Hermetic: the skin toggles below refuse while a real Nioh3.exe runs on this PC (release builds run beside the game).
            var prevSkinRun = LiveBridge.GameRunningOverride;
            LiveBridge.GameRunningOverride = () => false;

            // 11. Native RDB & Loose-File Outfit / Skin Mod Engine (Yumia .yumiamod.json + .fdata AND nioh3modmanifest.json + loose .g1m/.g1t)
            string skinGame = Path.Combine(temp, "SkinGame");
            string skinPkg = Path.Combine(skinGame, "package");
            Directory.CreateDirectory(skinPkg);
            File.WriteAllBytes(Path.Combine(skinGame, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            byte[] origRdxBytes = BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) });
            byte[] origRdbBytes = BuildFakeRdb(new[] {
                Tuple.Create(0x8F33D76Du, 0x563BDEF1u, 20u, (ushort)0),
                Tuple.Create(0x5072E8D0u, 0x563BDEF1u, 20u, (ushort)0)
            });
            File.WriteAllBytes(Path.Combine(skinPkg, "root.rdx"), origRdxBytes);
            File.WriteAllBytes(Path.Combine(skinPkg, "root.rdb"), origRdbBytes);
            string origRdbHash = Hash(Path.Combine(skinPkg, "root.rdb"));
            string origRdxHash = Hash(Path.Combine(skinPkg, "root.rdx"));

            // 11a. Yumia RDB outfit mod zip (0x98989898.yumiamod.json + 0x98989898.fdata)
            byte[] yumiaFdata = BuildFakeFdata(0x8F33D76Du, 0x563BDEF1u, 20u, Encoding.ASCII.GetBytes("MODDED_DENIM_G1M"));
            string yumiaJson = "{\"fdata_hash\":2560137368,\"files\":[{\"filename\":\"0x8F33D76D.g1m\",\"name_hash\":2402539373,\"tkid_hash\":1446764273,\"entry_type\":20,\"string_size\":13,\"r_extradata\":\"" + Convert.ToBase64String(new byte[16]) + "\"}]}";
            string yumiaZip = Path.Combine(temp, "denim hot pants-106-1-01-1772904388.zip");
            WriteZip(yumiaZip,
                new[] { "0x98989898.yumiamod.json", "0x98989898.fdata" },
                new[] { Encoding.UTF8.GetBytes(yumiaJson), yumiaFdata });

            // 11b. Loose-file outfit mod zip (nioh3modmanifest.json + common/0x5072E8D0.g1m + BodyPartMask.ini)
            string aliceManifest = "{\"mod_manager_version\":\"1.0\",\"mod_name\":\"Alice SB X Nikke\",\"description\":\"Shinobi outfit\",\"common_files_dir\":\"common\"}";
            string aliceZip = Path.Combine(temp, "Alice SB X Nikke 198 1 2026-12-09T16-07Z Ug9If5tD6.zip");
            WriteZip(aliceZip,
                new[] { "nioh3modmanifest.json", "common/0x5072E8D0.g1m", "common/Alice-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes(aliceManifest), Encoding.ASCII.GetBytes("MODDED_ALICE_G1M"), Encoding.UTF8.GetBytes("[BodyPartMask]\r\nIndices=219\r\n") });

            // 11c. Second Yumia mod reusing colliding fdata_hash 0x98989898 AND same asset hash 0x8F33D76D (tests collision remap + overlap warn)
            string yumiaZip2 = Path.Combine(temp, "alternate-shorts-202-1-0-1772999999.zip");
            WriteZip(yumiaZip2,
                new[] { "0x98989898.yumiamod.json", "0x98989898.fdata" },
                new[] { Encoding.UTF8.GetBytes(yumiaJson), yumiaFdata });

            // v2.0.6 LegacyAsiRepair: stale update\ copy with a newer root replacement is moved; one with no replacement stays
            string lag = Path.Combine(temp, "legacy-asi-game");
            Directory.CreateDirectory(Path.Combine(lag, "update"));
            File.WriteAllText(Path.Combine(lag, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(lag, "update", "Nioh3EngineFix.asi"), "old");
            File.WriteAllText(Path.Combine(lag, "update", "Nioh3Training.asi"), "old");
            File.WriteAllText(Path.Combine(lag, "update", "Other.asi"), "someone else");
            File.SetLastWriteTimeUtc(Path.Combine(lag, "update", "Nioh3EngineFix.asi"), new DateTime(2026, 1, 1));
            File.WriteAllText(Path.Combine(lag, "Nioh3EngineFix.asi"), "new");
            int lagMoved = LegacyAsiRepair.Run(lag);
            Check(lagMoved == 1 && !File.Exists(Path.Combine(lag, "update", "Nioh3EngineFix.asi"))
                && Directory.GetFiles(Path.Combine(lag, "Nioh3-old-asi-backup"), "Nioh3EngineFix.asi", SearchOption.AllDirectories).Length == 1,
                "LegacyAsiRepair moves an old update\\Nioh3EngineFix.asi into Nioh3-old-asi-backup when a newer one is installed");
            Check(File.Exists(Path.Combine(lag, "update", "Nioh3Training.asi")) && File.Exists(Path.Combine(lag, "update", "Other.asi")),
                "LegacyAsiRepair keeps a copy with no installed replacement and never touches other mods");
            // report #303: Nioh3Engine.asi copies in scripts\ + update\ next to the game-folder one are moved; without a game-folder copy, kept
            string dup = Path.Combine(temp, "dup-loader-game");
            foreach (string d in new[] { "scripts", "update" }) Directory.CreateDirectory(Path.Combine(dup, d));
            File.WriteAllText(Path.Combine(dup, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(dup, "Nioh3Engine.asi"), "root");
            File.WriteAllText(Path.Combine(dup, "scripts", "Nioh3Engine.asi"), "dupe");
            File.WriteAllText(Path.Combine(dup, "update", "Nioh3Engine.asi"), "dupe");
            File.WriteAllText(Path.Combine(dup, "scripts", "Other.asi"), "someone else");
            int dupMoved = LegacyAsiRepair.Run(dup);
            Check(dupMoved == 2 && File.ReadAllText(Path.Combine(dup, "Nioh3Engine.asi")) == "root"
                && !File.Exists(Path.Combine(dup, "scripts", "Nioh3Engine.asi")) && !File.Exists(Path.Combine(dup, "update", "Nioh3Engine.asi"))
                && Directory.GetFiles(Path.Combine(dup, "Nioh3-old-asi-backup"), "Nioh3Engine.asi", SearchOption.AllDirectories).Length == 2
                && File.Exists(Path.Combine(dup, "scripts", "Other.asi")),
                "LegacyAsiRepair moves duplicate Nioh3Engine.asi copies out of scripts\\ and update\\ and keeps the game-folder one (report #303)");
            string dupOnly = Path.Combine(temp, "dup-loader-only");
            Directory.CreateDirectory(Path.Combine(dupOnly, "scripts"));
            File.WriteAllText(Path.Combine(dupOnly, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(dupOnly, "scripts", "Nioh3Engine.asi"), "only copy");
            Check(LegacyAsiRepair.Run(dupOnly) == 0 && File.Exists(Path.Combine(dupOnly, "scripts", "Nioh3Engine.asi")),
                "LegacyAsiRepair keeps a scripts\\Nioh3Engine.asi when the game folder has none (it is the only loader)");
            // 2.0.28: the retired DarkRealm module (install_mod.py RETIRED) is moved to Nioh3-old-asi-backup and its emptied folder removed
            string ret = Path.Combine(temp, "retired-module-game");
            Directory.CreateDirectory(Path.Combine(ret, "Mods", "DarkRealm"));
            Directory.CreateDirectory(Path.Combine(ret, "Mods", "BossInsert"));
            File.WriteAllText(Path.Combine(ret, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(ret, "Mods", "DarkRealm", "Nioh3DarkRealm.dll"), "dr old");
            File.WriteAllText(Path.Combine(ret, "Mods", "DarkRealm", "manifest.ini"), "old manifest");
            File.WriteAllText(Path.Combine(ret, "Mods", "BossInsert", "Nioh3BossInsert.dll"), "kept");
            Check(LegacyAsiRepair.Run(ret) == 2 && !Directory.Exists(Path.Combine(ret, "Mods", "DarkRealm"))
                && Directory.GetFiles(Path.Combine(ret, "Nioh3-old-asi-backup"), "Nioh3DarkRealm.dll", SearchOption.AllDirectories).Length == 1
                && File.Exists(Path.Combine(ret, "Mods", "BossInsert", "Nioh3BossInsert.dll")),
                "LegacyAsiRepair moves the retired Mods\\DarkRealm files to Nioh3-old-asi-backup and removes the emptied folder");
            {   // the same list as release/install_mod.py RETIRED (Setup / Nioh3Updater)
                string im = FindRepoFile(Path.Combine("release", "install_mod.py"));
                if (im != null) {
                    var rm = System.Text.RegularExpressions.Regex.Match(File.ReadAllText(im), @"(?s)\nRETIRED = \((.*?)\)\r?\n");
                    string[] py = rm.Success ? System.Text.RegularExpressions.Regex.Matches(rm.Groups[1].Value, "\"([^\"]+)\"")
                        .Cast<System.Text.RegularExpressions.Match>().Select(x => x.Groups[1].Value.Replace('/', '\\')).ToArray() : new string[0];
                    Check(py.Length > 0 && py.SequenceEqual(LegacyAsiRepair.Retired), "Mod Forge retires the same files as install_mod.py RETIRED");
                }
            }

            var slib = new Library(skinGame);
            Check(RdbSkins.IsYumiaInjectorTool("yumia_mod_insert_into_rdb (1).exe"),
                "Recognizes yumia_mod_insert_into_rdb.exe so UI can inform user it is not needed");
            Check(slib.LooksLikeSkinPack(yumiaZip) && slib.LooksLikeSkinPack(aliceZip),
                "Detects both Yumia RDB outfit zips and loose-file nioh3modmanifest outfit zips");

            var yRes = slib.ImportSkinPack(yumiaZip);
            var aRes = slib.ImportSkinPack(aliceZip);
            var yRes2 = slib.ImportSkinPack(yumiaZip2);
            var smods = slib.Read();
            Check(yRes.DisplayName == "Denim Hot Pants" && aRes.DisplayName == "Alice SB X Nikke"
                && smods.Count(m => m.IsSkin) == 3 && smods.All(m => !m.Enabled)
                && smods.Where(m => m.IsSkin).All(m => m.PackId == "pack:modded-outfits" && m.PackName == "Modded Outfits"),
                "Imports Yumia and loose outfit mods cleanly with polished display names, starting Off");

            var sCats = Arrangement.Read(skinGame, smods);
            var skinsGroup = sCats.FirstOrDefault(c => c.Name == Arrangement.DefaultSkins);
            Check(skinsGroup != null && skinsGroup.Mods.Count == 3,
                "Arrangement automatically places imported outfit/skin mods into the prebuilt Skins category");

            // Enable all 3 skins -> verifies RDB patching, colliding 0x98989898 auto-remap, BodyPartMask mirroring, and slot overlap detection!
            foreach (var sm in smods) slib.Toggle(sm);
            Check(File.Exists(Path.Combine(skinPkg, "root.rdb.shrine-orig"))
                && File.Exists(Path.Combine(skinPkg, "root.rdx.shrine-orig"))
                && Hash(Path.Combine(skinPkg, "root.rdb")) != origRdbHash
                && new FileInfo(Path.Combine(skinPkg, "root.rdx")).Length == origRdxBytes.Length + 24,
                "Enabling 3 skins backs up vanilla root.rdb/rdx and appends 3 non-colliding .fdata entries to root.rdx (remapping duplicate 0x98989898)");
            Check(Directory.GetFiles(skinPkg, "0x*.fdata").Length == 3
                && !Directory.Exists(Path.Combine(skinGame, "mods", "shrine-" + aRes.Slug))
                && RdbSkins.LastMaskSync != null && !RdbSkins.LastMaskSync.LayerActive
                && !File.Exists(Path.Combine(skinGame, "archive", "lfm_order_31.bin")),
                "Active skins deploy 3 unique .fdata files; BodyPartMask is native (no mods/ mirror, a mask with no rows writes nothing)");

            var overlaps = RdbSkins.DetectOverlaps(RdbSkins.ReadAll(skinGame));
            Check(overlaps.ContainsKey(yRes.ModName) && overlaps.ContainsKey(yRes2.ModName) && !overlaps.ContainsKey(aRes.ModName),
                "DetectOverlaps flags skins modifying the same asset hash (0x8F33D76D) while leaving non-overlapping skins clean");

            // Vanilla mode restores pristine vanilla root.rdb/rdx and RestoreMods re-applies enabled skins!
            var vEnter = VanillaLaunch.EnterVanillaMode(skinGame);
            Check(vEnter.IsVanilla
                && Hash(Path.Combine(skinPkg, "root.rdb")) == origRdbHash
                && Hash(Path.Combine(skinPkg, "root.rdx")) == origRdxHash
                && Directory.GetFiles(skinPkg, "0x*.fdata").Length == 0,
                "VanillaLaunch.EnterVanillaMode restores byte-identical vanilla root.rdb/rdx and removes managed skin .fdata files");
            var vRestore = VanillaLaunch.RestoreMods(skinGame);
            Check(!vRestore.IsVanilla && Directory.GetFiles(skinPkg, "0x*.fdata").Length == 3
                && Hash(Path.Combine(skinPkg, "root.rdb")) != origRdbHash,
                "VanillaLaunch.RestoreMods automatically re-applies enabled skins to package/root.rdb");

            // Turning all skins Off restores byte-identical vanilla root.rdb/rdx and cleans up package/ + mods/
            foreach (var sm in slib.Read()) slib.Toggle(sm);
            Check(Hash(Path.Combine(skinPkg, "root.rdb")) == origRdbHash
                && Hash(Path.Combine(skinPkg, "root.rdx")) == origRdxHash
                && Directory.GetFiles(skinPkg, "0x*.fdata").Length == 0
                && !Directory.Exists(Path.Combine(skinGame, "mods", "shrine-" + aRes.Slug)),
                "Disabling all skins restores byte-identical vanilla root.rdb/rdx and removes managed .fdata and mirrored masks");

            // Deleting a skin removes its folder cleanly
            slib.Delete(slib.Read().First(m => m.Name == yRes2.ModName), false);
            Check(slib.Read().Count(m => m.IsSkin) == 2,
                "Library.Delete removes managed skin cleanly");

            BodyMaskChecks(temp);
            SkinFeatureChecks(temp);
            ReportChecks(temp);
            ForgeReportChecks(temp);
            ReportNameChecks(temp);
            LiveBridge.GameRunningOverride = prevSkinRun;
        }

        static byte[] BuildFakeRdx(Tuple<ushort, uint>[] entries) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                foreach (var e in entries) {
                    bw.Write(e.Item1);
                    bw.Write((byte)0xFF);
                    bw.Write((byte)0xFF);
                    bw.Write(e.Item2);
                }
                return ms.ToArray();
            }
        }

        static byte[] BuildFakeRdb(Tuple<uint, uint, uint, ushort>[] entries) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(Encoding.ASCII.GetBytes("_DRK0000"));
                bw.Write((uint)32);
                bw.Write((uint)14);
                bw.Write((uint)entries.Length);
                bw.Write((uint)0xADD53B4Bu);
                bw.Write(Encoding.ASCII.GetBytes("data/\0\0\0"));
                foreach (var e in entries) {
                    byte[] rExtra = new byte[16];
                    byte[] loc = new byte[] { 0x01, 0x04, 0x10, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, (byte)(e.Item4 & 0xFF), (byte)(e.Item4 >> 8), 0x00 };
                    ulong esize = (ulong)(48 + rExtra.Length + loc.Length);
                    bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                    bw.Write(esize);
                    bw.Write((ulong)loc.Length);
                    bw.Write((ulong)128);
                    bw.Write(e.Item3);
                    bw.Write(e.Item1);
                    bw.Write(e.Item2);
                    bw.Write(0x00020000u);
                    bw.Write(rExtra);
                    bw.Write(loc);
                    int pad = (int)((4 - (esize % 4)) % 4);
                    for (int p = 0; p < pad; p++) bw.Write((byte)0);
                }
                return ms.ToArray();
            }
        }

        static byte[] BuildFakeFdata(uint nameHash, uint tkidHash, uint entryType, byte[] payload) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(Encoding.ASCII.GetBytes("PDRK0000"));
                bw.Write((uint)16);
                bw.Write((uint)0);
                byte[] fExtra = new byte[16];
                ulong esize = (ulong)(48 + fExtra.Length + payload.Length);
                bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                bw.Write(esize);
                bw.Write((ulong)payload.Length);
                bw.Write((ulong)payload.Length);
                bw.Write(entryType);
                bw.Write(nameHash);
                bw.Write(tkidHash);
                bw.Write((uint)0);
                bw.Write(fExtra);
                bw.Write(payload);
                int pad = (int)((4 - (ms.Position % 4)) % 4);
                for (int p = 0; p < pad; p++) bw.Write((byte)0);
                long end = ms.Position;
                ms.Seek(12, SeekOrigin.Begin);
                bw.Write((uint)end);
                return ms.ToArray();
            }
        }

        static void WriteFakePe(string path, uint timeDateStamp) {
            var buf = new byte[0x120];
            buf[0] = (byte)'M'; buf[1] = (byte)'Z';
            BitConverter.GetBytes(0x80).CopyTo(buf, 0x3C);
            buf[0x80] = (byte)'P'; buf[0x81] = (byte)'E'; buf[0x82] = 0; buf[0x83] = 0;
            BitConverter.GetBytes(timeDateStamp).CopyTo(buf, 0x88);
            BitConverter.GetBytes(0x00100000u).CopyTo(buf, 0x80 + 24 + 56);
            File.WriteAllBytes(path, buf);
        }

        static void ManifestFeatureArchitectureTests(string temp) {
            string dir = Path.Combine(temp, "manifest-feature-arch");
            Directory.CreateDirectory(dir);
            File.WriteAllBytes(Path.Combine(dir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(dir, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));
            string efDir = Path.Combine(dir, "Performance", "EngineFix");
            string camDir = Path.Combine(dir, "Mods", "CamKi");
            string customDir = Path.Combine(dir, "Mods", "AudioTweak");
            Directory.CreateDirectory(efDir);
            Directory.CreateDirectory(camDir);
            Directory.CreateDirectory(customDir);
            File.WriteAllBytes(Path.Combine(efDir, "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF-DLL"));
            File.WriteAllText(Path.Combine(efDir, "Nioh3EngineFix.ini"),
                "[General]\r\nAutoContinueLoad=0\r\n", new UTF8Encoding(false));
            string menuIni = Path.Combine(dir, "Mods", "Tools", "Menu", "Nioh3Menu.ini");  // where the game reads it (mod/shared/menu_ini.h)
            Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
            File.WriteAllText(menuIni, "[Menu]\r\n; keep comment\r\nGameMenuRepeat=1\r\nControllerDisplay=0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(efDir, "manifest.ini"),
                "[Mod]\r\nName=EngineFix\r\nDisplayName=Nioh 3 Engine Fix\r\nDll=Nioh3EngineFix.dll\r\nIni=Nioh3EngineFix.ini\r\nIniIn=mod\r\nPack=Nioh 3 Engine Fix\r\n"
                + "[Feature]\r\nId=GameMenuRepeat\r\nDisplayName=Game Menu Hold & Stick Scroll\r\nDescription=Hold D-pad and left stick in menus\r\nPack=Engine Fix Side Mods\r\nSubPack=QoL & Visuals\r\nIni=Nioh3Menu.ini\r\nIniIn=root\r\nSection=Menu\r\nKey=GameMenuRepeat\r\nDefault=1\r\nLive=1\r\n"
                + "[Feature]\r\nId=ControllerDisplay\r\nDisplayName=Controller Overlay\r\nDescription=Live controller overlay\r\nPack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\nIni=Nioh3Menu.ini\r\nIniIn=root\r\nSection=Menu\r\nKey=ControllerDisplay\r\nDefault=0\r\nLive=1\r\n",
                new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(camDir, "Nioh3CamKiProbe.dll"), Encoding.ASCII.GetBytes("CAM-DLL"));
            File.WriteAllText(Path.Combine(camDir, "manifest.ini"),
                "[Mod]\r\nName=CamKi\r\nDisplayName=Camera Customization\r\nDescription=Custom camera controls\r\nDll=Nioh3CamKiProbe.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=QoL & Visuals\r\n",
                new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(customDir, "AudioTweak.dll"), Encoding.ASCII.GetBytes("AUD-DLL"));
            File.WriteAllText(Path.Combine(customDir, "manifest.ini"),
                "[Mod]\r\nName=AudioTweak\r\nDisplayName=Audio Tweak\r\nDescription=Future community subpack test\r\nDll=AudioTweak.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=Audio & UI\r\n",
                new UTF8Encoding(false));

            var lib = new Library(dir);
            var mods = lib.Read();
            var cam = mods.FirstOrDefault(m => m.Name == "Mods/CamKi");
            Check(cam != null && cam.DisplayName == "Camera Customization" && cam.SubPackId == "subpack:qol" && cam.SubPackName == "QoL & Visuals",
                "CamKi manifest loads as Camera Customization under QoL & Visuals");
            var aud = mods.FirstOrDefault(m => m.Name == "Mods/AudioTweak");
            Check(aud != null && aud.PackId == "pack:side-mods" && aud.SubPackId == "subpack:audio-ui" && aud.SubPackName == "Audio & UI",
                "future manifest SubPack creates dynamic nested subpack without hardcoding");
            var gmr = mods.FirstOrDefault(m => m.Name == "Feature/EngineFix/GameMenuRepeat");
            var ctl = mods.FirstOrDefault(m => m.Name == "Feature/EngineFix/ControllerDisplay");
            Check(gmr != null && gmr.IsFeature && gmr.Enabled && gmr.SubPackId == "subpack:qol" && gmr.FeatureLive,
                "EngineFix [Feature] GameMenuRepeat discovered under QoL & Visuals with live flag and ON state");
            Check(ctl != null && ctl.IsFeature && !ctl.Enabled && ctl.SubPackId == "subpack:hud",
                "EngineFix [Feature] ControllerDisplay discovered under HUD & Meters with OFF state");

            // Toggle feature writes INI atomically while preserving comments and signals .shrine-reload when running
            var prevRunning = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => true;
                Check(!lib.Toggle(gmr), "toggling GameMenuRepeat turns it Off");
                string iniText = File.ReadAllText(menuIni);
                Check(iniText.Contains("GameMenuRepeat=0") && iniText.Contains("; keep comment") && File.Exists(Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile))
                    && !File.Exists(Path.Combine(dir, "Nioh3Menu.ini")) && !File.ReadAllText(Path.Combine(efDir, "Nioh3EngineFix.ini")).Contains("GameMenuRepeat"),
                    "a menu feature toggle updates Mods/Tools/Menu/Nioh3Menu.ini and no other file, preserving comments and writes .shrine-reload live trigger");
                Check(lib.Toggle(ctl), "toggling ControllerDisplay turns it On");
                Check(File.ReadAllText(menuIni).Contains("ControllerDisplay=1"), "ControllerDisplay toggle persists to Nioh3Menu.ini");
            } finally {
                LiveBridge.GameRunningOverride = prevRunning;
            }

            bool refusedDelete = false;
            try { lib.Delete(gmr, false); } catch (IOException) { refusedDelete = true; }
            Check(refusedDelete, "built-in manifest [Feature] refuses file deletion safely");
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

        static void WriteSized(string path, int size, byte seed) {
            var data = new byte[size];
            for (int i = 0; i < data.Length; i++) data[i] = (byte)(seed + i);
            File.WriteAllBytes(path, data);
        }

        // BodyPartMask.ini -> LFM layer 31 over the body mesh mask table (BodyPartMasks.cs)
        // Body sub-tab: region names -> mask bits and the merge (BodyRegions), plus BodyPartMasks.Apply with overrides
        static void BodyRegionChecks() {
            uint union = 0; bool disjoint = true;
            foreach (var r in BodyRegions.All) { if ((union & r.Bits) != 0) disjoint = false; union |= r.Bits; }
            uint adv = BodyRegions.All.Where(r => r.Advanced).Aggregate(0u, (x, r) => x | r.Bits);
            Check(disjoint && union == 0xFFFFFFFFu && adv == 0xF0000380u
                && BodyRegions.All.Where(r => r.Advanced).All(r => r.Name.StartsWith("Other (bit "))
                && BodyRegions.Find("hands").Bits == 0x5u && BodyRegions.Find("wrists").Bits == 0xAu && BodyRegions.Find("feet").Bits == 0x24000u
                && BodyRegions.Find("knees").Bits == 0x04400000u && BodyRegions.Find("chest").Bits == 0x20u,
                "Body regions cover all 32 mask bits exactly once; unnamed bits 7-9 and 28-31 are 'Other (bit N)' under Advanced");
            bool autoSame = true, hideExact = true, showExact = true;
            foreach (uint m in new[] { 0u, 0x7FFFFFFAu, 0x0FF00000u, 0x00003FF0u, 0xFFFFFFFFu, 0x12345678u }) {
                if (BodyRegions.Merge(m, 0, 0) != m) autoSame = false;
                foreach (var r in BodyRegions.All) {
                    uint h = 0, sh = 0;
                    BodyRegions.SetMode(r, BodyMode.Hide, ref h, ref sh);
                    if ((BodyRegions.Merge(m, h, sh) ^ m) != (r.Bits & ~m) || (BodyRegions.Merge(m, h, sh) & r.Bits) != r.Bits) hideExact = false;
                    h = 0; sh = 0;
                    BodyRegions.SetMode(r, BodyMode.Show, ref h, ref sh);
                    if ((BodyRegions.Merge(m, h, sh) ^ m) != (r.Bits & m) || (BodyRegions.Merge(m, h, sh) & r.Bits) != 0) showExact = false;
                }
            }
            Check(autoSame && hideExact && showExact, "Body merge: Auto keeps the mod mask, Hide / Show flip exactly the region's bits and nothing else");
            uint hh = 0, ss = 0;
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Hide, ref hh, ref ss);
            BodyRegions.SetMode(BodyRegions.Find("feet"), BodyMode.Show, ref hh, ref ss);
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Show, ref hh, ref ss);
            var modeHands = BodyRegions.ModeOf(BodyRegions.Find("hands"), hh, ss);
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Auto, ref hh, ref ss);
            Check(modeHands == BodyMode.Show && hh == 0 && ss == 0x24000u && BodyRegions.ModeOf(BodyRegions.Find("feet"), hh, ss) == BodyMode.Show
                && BodyRegions.ModeOf(BodyRegions.Find("hands"), hh, ss) == BodyMode.Auto && BodyRegions.Describe(hh, ss) == "Show: Feet"
                && BodyRegions.Describe(0, 0) == "" && BodyRegions.Merge(0x5u, 0x5u, 0x5u) == 0u,
                "Body modes: switching a region replaces its old mode, Reset (Auto) clears only that region, Show beats Hide on a clash");
            Check(BodyRegions.ModAction(BodyRegions.Find("hands"), 0x7FFFFFFAu, 0) == "Game default" && BodyRegions.ModAction(BodyRegions.Find("wrists"), 0x7FFFFFFAu, 0) == "Mod hides"
                && BodyRegions.ModAction(BodyRegions.Find("chest"), 0, 0x30u) == "Mod shows" && BodyRegions.ModAction(BodyRegions.Find("hands"), 0x1u, 0) == "Mod hides part",
                "Body tab says what the mod's own mask does per region (Alice: hands game default, wrists hidden)");

            // Apply: overrides land on the outfit's mask rows right after its rules; a mask-less outfit uses the armor rows it replaces
            var t = new byte[8 + 20 * 3];
            t[1] = 0x22; t[2] = 0x04; t[3] = 0x20;
            Buffer.BlockCopy(BitConverter.GetBytes(3u), 0, t, 4, 4);
            uint[] keys = { 0xAAAA0001u, 0xAAAA0002u, 0xAAAA0003u }, masks = { 0x3FF0u, 0u, 0x0FF00000u };
            for (int i = 0; i < 3; i++) {
                Buffer.BlockCopy(BitConverter.GetBytes(keys[i]), 0, t, 8 + 20 * i, 4);
                Buffer.BlockCopy(BitConverter.GetBytes(masks[i]), 0, t, 8 + 20 * i + 8, 4);
            }
            Func<BodyPartMasks.SkinMasks> masked = () => {
                var sm = new BodyPartMasks.SkinMasks { Name = "M", Era = BodyPartMasks.EraCurrent };
                var rule = new BodyPartMasks.MaskRule { Hide = 0x7FFFFFFAu };
                rule.Keys.Add(keys[0]);
                sm.Rules.Add(rule);
                return sm;
            };
            var tAuto = (byte[])t.Clone();
            BodyPartMasks.Apply(tAuto, new[] { masked() }, null);
            var tOv = (byte[])t.Clone();
            var mOv = masked(); mOv.OverrideHide = 0x5u; mOv.OverrideShow = 0x24000u;
            var noMask = new BodyPartMasks.SkinMasks { Name = "N", OverrideHide = 0x04400000u };
            noMask.ReplacedKeys.Add(keys[1]);
            var orphan = new BodyPartMasks.SkinMasks { Name = "O", OverrideHide = 0x1u };
            var apNotes = new List<string>();
            int changed = BodyPartMasks.Apply(tOv, new[] { mOv, noMask, orphan }, apNotes);
            Check(BodyPartMasks.RowMask(tAuto, 0) == 0x7FFFFFFAu
                && BodyPartMasks.RowMask(tOv, 0) == ((0x7FFFFFFAu | 0x5u) & ~0x24000u) && (BodyPartMasks.RowMask(tOv, 0) ^ BodyPartMasks.RowMask(tAuto, 0)) == 0x24005u
                && BodyPartMasks.RowMask(tOv, 1) == 0x04400000u && BodyPartMasks.RowMask(tOv, 2) == 0x0FF00000u && changed == 2
                && apNotes.Any(x => x.StartsWith("O: body part overrides skipped")) && apNotes.Any(x => x == "N: body parts Hide: Knees on 1 row(s)"),
                "Apply: overrides go on the outfit's own mask row (hands hidden, feet shown), a mask-less outfit's replaced armor row, nothing else");

            // BodyPlan (in-game Body page): replaying base -> op -> overrides per outfit gives exactly the baked table, for any overrides
            var pm = masked(); pm.Slug = "m"; pm.OverrideHide = 0x5u; pm.OverrideShow = 0x24000u;
            var pn = new BodyPartMasks.SkinMasks { Name = "N", Slug = "n", OverrideHide = 0x04400000u };
            pn.ReplacedKeys.Add(keys[1]); pn.ReplacedKeys.Add(keys[0]);
            var pAuto = new BodyPartMasks.SkinMasks { Name = "Plain", Slug = "plain" };
            string plan = BodyPlan.Format(t, new[] { pm, pn, pAuto });
            var tBake = (byte[])t.Clone();
            BodyPartMasks.Apply(tBake, new[] { pm, pn, pAuto }, null);
            var lines = plan.Split('\n').Select(x => x.Split('\t')).ToList();
            Func<string, uint> hx = x => uint.Parse(x, NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            var replay = new Dictionary<int, uint>();
            foreach (var f in lines.Where(x => x[0] == "row")) replay[int.Parse(f[1], CultureInfo.InvariantCulture)] = hx(f[3]);
            bool bakedCol = lines.Where(f => f[0] == "row").All(f => hx(f[4]) == BodyPartMasks.RowMask(tBake, int.Parse(f[1], CultureInfo.InvariantCulture)));
            foreach (var sk in lines.Where(f => f[0] == "skin")) {
                uint oh = hx(sk[3]), os = hx(sk[4]);
                foreach (var f in lines.Where(x => x[0] == "op" && x[1] == sk[1])) {
                    int row = int.Parse(f[2], CultureInfo.InvariantCulture);
                    replay[row] = BodyRegions.Merge((replay[row] | hx(f[4])) & ~hx(f[5]), oh, os);
                }
            }
            bool replayed = replay.All(kv => kv.Value == BodyPartMasks.RowMask(tBake, kv.Key));
            Check(bakedCol && replayed && replay.Count == 2 && lines.Count(f => f[0] == "region") == BodyRegions.All.Length
                && lines.Any(f => f[0] == "skin" && f[1] == "plain") && lines.Count(f => f[0] == "op" && f[1] == "n") == 2
                && plan.Contains("region\tbit7\tOther (bit 7)\tAdvanced\t00000080\n") && plan.Contains("\nv\t1\n"),
                "Body plan for the in-game menu: regions from BodyRegions, every outfit that is On, and replaying it gives the baked rows");
        }

        static void BodyMaskChecks(string temp) {
            BodyRegionChecks();
            const string aliceIni = "[BodyPartMask]\r\n; \u8896\u795e 3DC,3DD,3DB,3DF,3DE\r\n;your mod - equipment index\r\n;Indices = 3C9,3C8\r\nIndices = 219\r\n\r\n"
                + "; hide all body mesh, remove ;\r\nHideRows = 1,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n"
                + "; show all body mesh\r\n;ShowRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n"
                + ": You can refer to body.png for specific details\r\n; ShowRows = 5\r\n";
            var ar = BodyPartMasks.ParseIni(aliceIni);
            Check(ar.Count == 1 && ar[0].Indices.Count == 1 && ar[0].Indices[0] == 0x219 && ar[0].Hide == 0x7FFFFFFAu && ar[0].Show == 0,
                "BodyPartMasks.ParseIni reads the real Alice SB X Nikke mask (index 0x219, rows 1,3-30 hidden, comments ignored)");
            var mr = BodyPartMasks.ParseIni("[A]\nIndices=3C9, 0x3C8\nShowRows=5\n[B]\nIndices=10\nHideRows=4 ; neck\n");
            Check(mr.Count == 2 && mr[0].Indices.SequenceEqual(new[] { 0x3C9, 0x3C8 }) && mr[0].Show == 0x20u && mr[1].Hide == 0x10u,
                "BodyPartMasks.ParseIni handles several sections, hex indices with 0x, ShowRows and trailing comments");
            Check(BodyPartMasks.EraFromTime(new DateTime(2026, 12, 6, 0, 0, 0, DateTimeKind.Utc)) == BodyPartMasks.EraLegacy
                && BodyPartMasks.EraFromTime(new DateTime(2026, 12, 20, 0, 0, 0, DateTimeKind.Utc)) == BodyPartMasks.EraCurrent,
                "Masks written before DLC 2 use the old row numbering, newer ones the live numbering");

            // Fake game: live table = 26 new rows in front of the 1634 pre-DLC2 rows (like DLC 2 shifting the rows).
            uint[] old = BodyPartMasks.LegacyKeys();
            Check(old.Length == 1634 && old[0x219] == 0x332B47D7u, "Embedded pre-DLC2 key list (1634 rows, 0x219 = Heir's Shinobi Garment F)");
            const int shift = 26;
            int rows = old.Length + shift;
            var table = new byte[8 + 20 * rows];
            table[1] = 0x22; table[2] = 0x04; table[3] = 0x20;
            Buffer.BlockCopy(BitConverter.GetBytes((uint)rows), 0, table, 4, 4);
            for (int i = 0; i < rows; i++) {
                uint key = i < shift ? 0xA0000000u + (uint)i : old[i - shift];
                Buffer.BlockCopy(BitConverter.GetBytes(key), 0, table, 8 + 20 * i, 4);
                Buffer.BlockCopy(BitConverter.GetBytes(i % 7 == 0 ? 0x3FF0u : 0u), 0, table, 8 + 20 * i + 8, 4);
            }
            Check(BodyPartMasks.IsMaskTable(table) && BodyPartMasks.ResolveRow(table, 0x219, BodyPartMasks.EraLegacy) == 0x219 + shift
                && BodyPartMasks.ResolveRow(table, 0x219, BodyPartMasks.EraCurrent) == 0x219
                && BodyPartMasks.ResolveRow(table, rows + 5, BodyPartMasks.EraCurrent) == -1,
                "Old row numbers follow their key into the live table; live numbers are used as-is; unknown rows are skipped");

            Check(ArmorIndex.Count > 1500 && ArmorIndex.LoadError == null
                && ArmorIndex.Summary(new[] { 0x64777ECBu, 0x0E05A298u, 0x2273EB58u }) == "Replaces: Ferryman's Robes / Naval Vest (F), Ferryman's Hakama / Naval Hakama (F)"
                && ArmorIndex.Summary(new[] { 0x2273EB58u }).StartsWith("Retextures: Ferryman's Robes / Naval Vest (F)")
                && ArmorIndex.Summary(new[] { 0x0BADF00Du }) == "",
                "Armor index maps model hashes to armor names (YoRHa -> Ferryman's Robes + Hakama F), textures alone count as a retexture, unknown -> nothing");
            {   // in-game Outfits tab: replaced armor rows -> item ids + slot keys (OutfitWardrobe, menu/outfits.h)
                Func<int, uint, uint, uint, uint, uint[]> item = (row, slot, m, f, id) => {
                    var r = new uint[104]; r[OutfitWardrobe.ColSlot] = slot; r[OutfitWardrobe.ColMale] = m; r[OutfitWardrobe.ColFemale] = f;
                    r[OutfitWardrobe.ColId] = id << 16; return r;
                };
                Func<uint, uint, uint, uint, uint[]> eq = (k, key, code, pack) => { var r = new uint[57]; r[0] = k; r[OutfitWardrobe.EquipColKey] = key; r[OutfitWardrobe.EquipColSlot] = code; r[OutfitWardrobe.EquipColPack] = pack; return r; };
                var items = new[] {
                    item(0, 0x2B2F, 0xE1, 0xE2, 0xDDC6),   // body, M look -> key A1, F look -> key A2
                    item(1, 0x2B2F, 0xE3, 0xE2, 0x1111),   // body, F look shared with item 0, M look other
                    item(2, 0x07B7, 0xE8, 0xE7, 0xBDC7),   // arms, F look A5 but its rows are content pack 11: never picked (test6 crash)
                    item(3, 0x72B1, 0xE1, 0xE2, 0x2222),   // a weapon slot key: never picked
                    item(4, 0x403B, 0xE6, 0xE6, 0x0000),   // id 0: never picked
                    item(5, 0x07B7, 0xE4, 0xE5, 0xF687) }; // arms, F look key A5, base game
                var equip = new[] { eq(0xE1, 0xA1, 0x20, 0), eq(0xE2, 0xA2, 0x20, 0), eq(0xE3, 0xA3, 0x20, 0), eq(0xE4, 0xA4, 0x21, 0), eq(0xE5, 0xA5, 0x21, 0),
                                    eq(0xE6, 0xA6, 0x22, 0), eq(0xE7, 0xA5, 0x21, 11), eq(0xE8, 0xA4, 0x21, 11) };
                var ix = OutfitWardrobe.BuildIndex(items, equip);
                var oF = OutfitWardrobe.Plan(ix, "alice", "Alice", new uint[] { 0xA2, 0xA5 }, "Replaces: x");
                var oMF = OutfitWardrobe.Plan(ix, "both", "Both", new uint[] { 0xA1, 0xA2 }, "");
                var oNone = OutfitWardrobe.Plan(ix, "none", "None", new uint[] { 0xA6, 0xBEEF }, "");
                string txt = OutfitWardrobe.Format(new[] { oF, oMF, oNone });
                var back = OutfitWardrobe.Parse(txt);
                Check(ix != null && oF.Picks.Count == 2 && oF.Picks[0].Slot == 0x2B2F && oF.Picks[0].Id == 0xDDC6 && oF.Picks[1].Slot == 0x07B7
                      && oF.Picks[1].Id == 0xF687 && oF.Female && !oF.Male
                      && oMF.Picks.Count == 1 && oMF.Picks[0].Id == 0xDDC6 && oMF.Female && oMF.Male
                      && oNone.Picks.Count == 0
                      && back.Count == 2 && back[0].Slug == "alice" && back[0].Picks.Count == 2 && back[0].Picks[1].Id == 0xF687
                      && back[0].Female && !back[0].Male && back[1].Male && txt.Contains("outfit\talice\tAlice\tF\tReplaces: x\tddc6:2b2f,f687:07b7\t2b2f:000000a2,07b7:000000a5")
                      && back[0].Looks.Count == 2 && back[0].Looks[1].Key == 0x07B7 && back[0].Looks[1].Value == 0xA5
                      && !OutfitWardrobe.ItemOk(ix, 2) && OutfitWardrobe.ItemOk(ix, 5),
                      "Outfits tab data: one armor item per slot (most replaced looks first), weapons / id 0 / unknown rows never picked, file round-trips");
                {   // test8 LookPlan: one mod per look (test7 crash: Alice's body model with YoRHa's textures)
                    var looks = new Dictionary<uint, uint[]> { { 0x11, new uint[] { 0xA1, 0xB1, 0xB2 } }, { 0x22, new uint[] { 0xA2, 0xB2 } }, { 0x33, new uint[] { 0xA3, 0xB3 } } };
                    var models = new Dictionary<uint, uint> { { 0xA1, 0x11 }, { 0xA2, 0x22 }, { 0xA3, 0x33 } };
                    Func<uint, IEnumerable<uint>> of = f => looks.Where(kv => kv.Value.Contains(f)).Select(kv => kv.Key).ToList();
                    Func<uint, IEnumerable<uint>> mo = f => models.ContainsKey(f) ? new[] { models[f] } : new uint[0];
                    Func<uint, bool> inGame = f => f != 0xEE;
                    Func<uint, string> nm = k => "L" + k.ToString("x");
                    var yo = new LookPlan.Skin { Slug = "yorha", Name = "YoRHa" };
                    foreach (var f in new uint[] { 0xA1, 0xB1, 0xB2, 0xA3, 0xB3 }) yo.Files[f] = @"x\files\f";
                    yo.Files[0xEE] = @"x\files\f";  // a file the game lacks, next to model A3 (and A1)
                    var al = new LookPlan.Skin { Slug = "alice", Name = "Alice" };
                    foreach (var f in new uint[] { 0xA1, 0xB2 }) al.Files[f] = @"y\files\f";
                    var lp = LookPlan.Plan(new[] { yo, al }, of, mo, inGame, nm);  // Alice turned on later
                    Check(lp.Winner[0x11] == "alice" && lp.Winner[0x22] == "alice" && lp.Winner[0x33] == "yorha"
                          && lp.Bakes("alice", 0xA1) && !lp.Bakes("yorha", 0xA1) && !lp.Bakes("yorha", 0xB1) && !lp.Bakes("alice", 0xB1)
                          && lp.Bakes("alice", 0xB2) && !lp.Bakes("yorha", 0xB2) && lp.Bakes("yorha", 0xA3)
                          && lp.Complete["alice"].SetEquals(new uint[] { 0x11, 0x22 }) && lp.Complete["yorha"].Count == 0
                          && lp.Bad.ContainsKey(0x33) && lp.Notes["yorha"].Any(x => x.Contains("shown by Alice")) && lp.Notes["yorha"].Any(x => x.Contains("doesn't have")),
                          "Outfit looks are baked from ONE mod: the later outfit takes the whole look (the older one's textures for it are dropped), a look missing files is not offered");
                    // a file shared by two looks with different winners: the look that would get a foreign file is unsafe
                    var b1 = new LookPlan.Skin { Slug = "b", Name = "B" };
                    b1.Files[0xA1] = @"b\f"; b1.Files[0xB2] = @"b\f";
                    var a1 = new LookPlan.Skin { Slug = "a", Name = "A" };
                    a1.Files[0xA2] = @"a\f";
                    var lp2 = LookPlan.Plan(new[] { b1, a1 }, of, mo, inGame, nm);
                    Check(lp2.Winner[0x22] == "a" && lp2.Winner[0x11] == "b" && lp2.Bakes("b", 0xB2) && lp2.Bad.ContainsKey(0x22)
                          && lp2.Complete["a"].Count == 0 && lp2.Complete["b"].SetEquals(new uint[] { 0x11 })
                          && OutfitWardrobe.Format(new OutfitWardrobe.Outfit[0], lp2.Bad.Keys).Contains("unsafe\t00000022"),
                          "A file two looks share, won by different outfits, makes the other look unsafe (listed for the Outfits tab)");
                    var plain = OutfitWardrobe.Parse(OutfitWardrobe.Format(new[] { new OutfitWardrobe.Outfit { Slug = "s", Name = "S", Checked = true, Note = "n", Looks = { new KeyValuePair<ushort, uint>(0x403B, 0xA65DD56B) } } }));
                    Check(plain.Count == 1 && plain[0].Checked && plain[0].Note == "n" && !OutfitWardrobe.Parse("outfit\ts\tS\tF\tr\t\t403b:1").Single().Checked,
                          "Outfits tab file: the looks-checked mark and note round-trip; a line from an older Mod Forge is unchecked");
                }
                var tg = Path.Combine(Path.GetTempPath(), "shrine-wardrobe-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(tg);
                File.WriteAllText(Path.Combine(tg, OutfitWardrobe.FileName), "old");
                int wrote = OutfitWardrobe.Write(tg, new SkinRecord[0], false);
                Check(wrote == 0 && !File.Exists(Path.Combine(tg, OutfitWardrobe.FileName)), "Outfits tab file is removed when no outfit is on");
                try { Directory.Delete(tg, true); } catch { }
                string real = @"C:\Program Files (x86)\Steam\steamapps\common\Nioh3";
                var rix = Directory.Exists(Path.Combine(real, "archive")) ? OutfitWardrobe.LoadIndex(real) : null;
                if (rix != null) {
                    // Alice SB X Nikke models -> Heir's Shinobi Garment / Greaves / Waistguard + Rogue's Gauntlets (F)
                    var keys = ArmorIndex.Replaced(new[] { 0x5072E8D0u, 0x5548953Fu, 0x88296E01u, 0xFED6B90Cu }).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                    var ro = OutfitWardrobe.Plan(rix, "alice", "Alice", keys, "");
                    Check(ro.Picks.Count == 4 && ro.Picks.All(p => p.Id != 0) && ro.Picks.Select(p => p.Slot).Distinct().Count() == 4 && ro.Female,
                          "Outfits tab data on the real game: Alice -> 4 armor slots with item ids (" + string.Join(",", ro.Picks.Select(p => p.Id.ToString("x4") + ":" + p.Slot.ToString("x4")).ToArray()) + ")");
                    // YoRHa Uniform (test6 crash): arms / legs must be Thief's Gauntlets f36f / Greaves d355, never Kusarigama Master (pack 11)
                    var yk = ArmorIndex.Replaced(new[] { 0x5548953Fu, 0xD5148561u, 0x6AAFB297u, 0x191382D3u }).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                    var yo = OutfitWardrobe.Plan(rix, "yorha-uniform", "YoRHa", yk, "");
                    Check(yo.Picks.Any(p => p.Slot == 0x07B7 && p.Id == 0xF36F) && yo.Picks.Any(p => p.Slot == 0x09A9 && p.Id == 0xD355)
                          && !yo.Picks.Any(p => p.Id == 0xBDC7 || p.Id == 0xBC5E) && yo.Looks.Count == 4,
                          "Outfits tab data on the real game: YoRHa -> base-game items only (" + string.Join(",", yo.Picks.Select(p => p.Id.ToString("x4") + ":" + p.Slot.ToString("x4")).ToArray()) + ")");
                }
            }
            var pickNotes = new List<string>();
            var smA = new BodyPartMasks.SkinMasks { Name = "A", Era = BodyPartMasks.EraCurrent };
            smA.ReplacedKeys.Add(0x332B47D7u);
            int rowA = BodyPartMasks.PickRow(table, 0x219, smA, pickNotes);
            var smB = new BodyPartMasks.SkinMasks { Name = "B", Era = BodyPartMasks.EraLegacy };
            smB.ReplacedKeys.Add(0x332B47D7u);
            int rowB = BodyPartMasks.PickRow(table, 3, smB, pickNotes);
            var smC = new BodyPartMasks.SkinMasks { Name = "C", Era = BodyPartMasks.EraCurrent };
            int rowC = BodyPartMasks.PickRow(table, 0x219, smC, pickNotes);
            Check(rowA == 0x219 + shift && rowB == 0x219 + shift && rowC == 0x219 && pickNotes.Any(x => x.StartsWith("B: mask 0x3 is not an armor this outfit replaces; retargeted")),
                "Mask rows follow the replaced armor (beats a wrong file date, retargets a stray index to the single replaced row); date rule only without armor data");

            string g = Path.Combine(temp, "MaskGame");
            string pkg = Path.Combine(g, "package");
            string adir = Path.Combine(g, "archive");
            Directory.CreateDirectory(pkg);
            Directory.CreateDirectory(adir);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdb"), BuildFakeRdb(new[] {
                Tuple.Create(0x5548953Fu, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x0BADF00Du, 0x563BDEF1u, 20u, (ushort)0) }));
            WriteFakeLfm(adir, 3, new[] { "/11/" + new string('1', 62), BodyPartMasks.TablePath }, new[] { Encoding.ASCII.GetBytes("other"), table });
            string archSha = Hash(Path.Combine(adir, "archive_03.bin"));
            var baseRead = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
            Check(baseRead != null && baseRead.SequenceEqual(table), "Lfm.Read finds and inflates a chunked zlib entry by path");

            string aliceZip = Path.Combine(temp, "mask-alice.zip");
            WriteZipDated(aliceZip, new[] { "nioh3modmanifest.json", "common/0x5548953F.g1m", "common/Alice SB X Nikke-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Alice SB X Nikke\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("ALICE"), Encoding.UTF8.GetBytes(aliceIni) },
                new DateTime(2026, 12, 6, 1, 37, 0));
            string newZip = Path.Combine(temp, "mask-new.zip");
            WriteZipDated(newZip, new[] { "nioh3modmanifest.json", "common/0x0BADF00D.g1m", "common/New-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"New Outfit\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("NEW"),
                    Encoding.UTF8.GetBytes("[BodyPartMask]\nIndices=7\nShowRows=4,5\n") },
                new DateTime(2026, 12, 20, 12, 0, 0));
            var lib = new Library(g);
            var a = lib.ImportSkinPack(aliceZip);
            Check(a.Message.Contains("Replaces: Heir's Shinobi Garment / Shadowstep Vest / Thief's Cuirass (F)"),
                "Import says which armor an outfit replaces, worked out from its model hash (Alice -> Heir's Shinobi Garment F)");
            var n = lib.ImportSkinPack(newZip);
            var recs = RdbSkins.ReadAll(g);
            Check(recs.First(r => r.Slug == a.Slug).MaskEra == BodyPartMasks.EraLegacy && recs.First(r => r.Slug == n.Slug).MaskEra == BodyPartMasks.EraCurrent,
                "Import keeps the mask file date and records the row numbering (Dec 6 = old, Dec 20 = live)");

            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            string order31 = Path.Combine(adir, "lfm_order_31.bin");
            var over = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
            int aliceRow = 0x219 + shift;
            bool onlyAlice = over != null && over.Length == table.Length;
            if (onlyAlice)
                for (int i = 0; i < rows; i++)
                    if (BodyPartMasks.RowMask(over, i) != (i == aliceRow ? 0x7FFFFFFAu : BodyPartMasks.RowMask(table, i))) { onlyAlice = false; break; }
            Check(RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("mask 0x219 (pre-DLC2 numbering) -> row 0x" + aliceRow.ToString("X") + " (Heir's Shinobi Garment")),
                "Alice's mask row is chosen because it is the armor the outfit replaces (logged), not by file date");
            Check(File.Exists(order31) && File.Exists(Path.Combine(adir, "archive_31.bin")) && File.Exists(Path.Combine(adir, "load_inf_31.bin")) && onlyAlice
                && Hash(Path.Combine(adir, "archive_03.bin")) == archSha && Lfm.Read(adir, BodyPartMasks.TablePath, 31).SequenceEqual(table),
                "Enabling Alice writes LFM layer 31 where only Heir's Shinobi Garment's row hides the body; the shipped archive is untouched");

            lib.Toggle(lib.Read().First(m => m.Name == n.ModName));
            over = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
            Check(BodyPartMasks.RowMask(over, aliceRow) == 0x7FFFFFFAu && BodyPartMasks.RowMask(over, 7) == (BodyPartMasks.RowMask(table, 7) & ~0x30u)
                && RdbSkins.LastMaskSync.LayerActive && RdbSkins.LastMaskSync.RowsChanged == 2,
                "Two outfits' masks combine in one layer (old-numbered Alice + live-numbered ShowRows)");

            {   // Body sub-tab overrides on a real bake: Auto = mod mask, Hide/Show flip exactly their bits, Reset restores the layer
                string arc31b = Path.Combine(adir, "archive_31.bin");
                byte[] autoLayer = File.ReadAllBytes(arc31b);
                uint row7 = BodyPartMasks.RowMask(over, 7);
                Check(!RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0) && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer),
                    "Body tab all Auto: nothing to save and the layer stays byte-identical to the mod's own masks");
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0);
                var o1 = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                var o2 = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                var aRec2 = RdbSkins.LoadSkin(g, a.Slug);
                bool restSame2 = true;
                for (int i = 0; i < rows; i++)
                    if (i != aliceRow && BodyPartMasks.RowMask(o2, i) != BodyPartMasks.RowMask(over, i)) { restSame2 = false; break; }
                Check(BodyPartMasks.RowMask(o1, aliceRow) == 0x7FFFFFFFu && BodyPartMasks.RowMask(o2, aliceRow) == (0x7FFFFFFFu & ~0x24000u)
                    && (BodyPartMasks.RowMask(o2, aliceRow) ^ 0x7FFFFFFAu) == 0x24005u && BodyPartMasks.RowMask(o2, 7) == row7 && restSame2
                    && aRec2.BodyHide == 0x5u && aRec2.BodyShow == 0x24000u
                    && File.ReadAllText(Path.Combine(g, RdbSkins.SkinsFolder, a.Slug, RdbSkins.SkinManifestName)).Contains("\"bodyShow\":147456"),
                    "Body tab Hide hands + Show feet on Alice: only Alice's row changes, by exactly those bits; saved in the outfit's skin.json");
                var prevRunB = LiveBridge.GameRunningOverride;
                var prevEvB = LiveBridge.EventNameOverride;
                LiveBridge.GameRunningOverride = () => true;
                LiveBridge.EventNameOverride = "Local\\Nioh3ShrineSelftest-" + Guid.NewGuid().ToString("N");
                string outfitsDll = Path.Combine(g, "Mods", "Outfits", "Nioh3Outfits.dll"), engineIni = EngineLayout.At(g, "Nioh3Engine.ini");
                Directory.CreateDirectory(Path.GetDirectoryName(outfitsDll));
                File.WriteAllText(outfitsDll, "OUTFITS");
                Func<bool> refused = () => {
                    string busy = null;
                    try { RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0); } catch (IOException ex) { busy = ex.Message; }
                    return busy != null && busy.Contains("Close Nioh 3") && RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x5u;
                };
                byte[] iniBefore = File.Exists(engineIni) ? File.ReadAllBytes(engineIni) : null;
                using (new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, LiveBridge.EventNameOverride)) {  // Engine Fix is on
                    Check(refused(), "Engine Fix on, Outfits not loaded: body parts of an outfit that is On are refused while the game runs (nothing saved)");
                    File.WriteAllText(engineIni, "[Mods]\r\nOutfits=0\r\n");
                    using (new FileStream(outfitsDll, FileMode.Open, FileAccess.Read, FileShare.Read))
                        Check(refused(), "Engine Fix on, Outfits loaded but switched off: refused as well");
                    File.WriteAllText(engineIni, "[Mods]\r\nEngineFix=0\r\nOutfits=1\r\n");
                }
                // with the Outfits mod running (it watches the files) the change is saved to skin.json, the layer is not
                // touched while the game holds it, and the next Mod Forge start with the game closed bakes it (BodyPlan.Stale)
                string planPath = Path.Combine(g, BodyPlan.FileName);
                var planBaked = BodyPlan.ReadBaked(g);
                bool planOk = File.Exists(planPath) && planBaked != null && planBaked.ContainsKey(a.Slug) && planBaked[a.Slug][0] == 0x5u && planBaked[a.Slug][1] == 0x24000u
                    && !BodyPlan.Stale(g, RdbSkins.ReadAll(g));
                byte[] layerBefore = File.ReadAllBytes(arc31b);
                bool liveSaved = false;
                using (new FileStream(outfitsDll, FileMode.Open, FileAccess.Read, FileShare.Read)) {  // held like a loaded DLL
                    string why = "plan " + File.Exists(planPath) + " " + BodyPlan.LastError + " " + string.Join("|", RdbSkins.LastMaskSync.Notes) + " active " + RdbSkins.LastMaskSync.LayerActive + ", listening " + LiveBridge.IsLiveEventListening();
                    try { liveSaved = RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u | 0x04400000u, 0x24000u); }
                    catch (IOException ex) { throw new IOException(ex.Message + " (" + why + ")"); }
                }
                if (iniBefore != null) File.WriteAllBytes(engineIni, iniBefore); else File.Delete(engineIni);
                Directory.Delete(Path.GetDirectoryName(outfitsDll), true);
                bool staleWhileLive = BodyPlan.Stale(g, RdbSkins.ReadAll(g)) && File.ReadAllBytes(arc31b).SequenceEqual(layerBefore);
                LiveBridge.GameRunningOverride = () => false;
                RdbSkins.RefreshBodyMasksIfStale(g);
                var o2b = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                bool rebaked = !BodyPlan.Stale(g, RdbSkins.ReadAll(g)) && BodyPartMasks.RowMask(o2b, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x04400005u, 0x24000u);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                LiveBridge.GameRunningOverride = prevRunB;
                LiveBridge.EventNameOverride = prevEvB;
                Check(planOk && liveSaved && staleWhileLive && rebaked && RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x5u,
                    "Engine Fix off, Outfits running: Body changes save to skin.json, which the Outfits mod applies live; the layer is rebaked at the next start with the game closed");

                // the UI: Outfit card > Body sub-tab > Knees: Hide, then the region's Reset and Reset all
                var bodyDesk = new Desktop(Path.Combine(temp, "body-ui.txt"), g, false);
                Func<string, Button> btn = tag => TaggedButtons(bodyDesk.Find<StackPanel>("Rows")).FirstOrDefault(b => (string)b.Tag == tag);
                // outfits sit in the closed "Modded Outfits" pack: open it like a player does
                Check(btn("outfit-subtab:body:" + a.Slug) == null && !RowShows(bodyDesk.Find<StackPanel>("Rows"), "MOD PACK") && !RowShows(bodyDesk.Find<StackPanel>("Rows"), "OUTFIT MODS") && RowShows(bodyDesk.Find<StackPanel>("Rows"), "Auto addresses")
                    && RowShows(bodyDesk.Find<StackPanel>("Rows"), "Modded Outfits"), "two outfits show as one closed Modded Outfits group, tagged only Auto addresses");
                Check(WalkTextBlocks(bodyDesk.Find<StackPanel>("Rows")).Any(t => t.Text == "Modded Outfits" && (t.ToolTip as string ?? "").Contains("Drop in outfit mods"))
                    && ((((Button)bodyDesk.Find<StackPanel>("CategoryNav").Children.OfType<Border>().Single(row => (string)row.Tag == "Skins").Child).ToolTip as string) ?? "").Contains("Drop in outfit mods"),
                    "hovering Skins and Modded Outfits shows the same note");
                Click(FindButtons(bodyDesk.Find<StackPanel>("Rows")).First(b => (b.Content as string ?? "").StartsWith("Show ")));
                bodyDesk.ShowModDetails("skins/" + a.Slug, true);
                var bodyTab = btn("outfit-subtab:body:" + a.Slug);
                bool tabFound = bodyTab != null && (string)bodyTab.Content == "Body · 2";
                if (bodyTab != null) Click(bodyTab);
                var knees = btn("body-mode:" + a.Slug + ":knees:Hide");
                bool kneesVisible = knees != null && ShownInTree(knees);
                if (knees != null) Click(knees);
                var o3 = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                var kneeReset = btn("body-reset:" + a.Slug + ":knees");
                bool stillBody = kneeReset != null && ShownInTree(kneeReset);
                bool advNamed = TaggedText(bodyDesk.Find<StackPanel>("Rows")).Contains("Other (bit 7)") && TaggedText(bodyDesk.Find<StackPanel>("Rows")).Contains("Ankles & shins");
                Check(tabFound && kneesVisible && stillBody && advNamed && RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x04400005u
                    && BodyPartMasks.RowMask(o3, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x04400005u, 0x24000u),
                    "UI: the outfit card's Body sub-tab lists named regions (+ Advanced 'Other (bit N)'); Knees: Hide saves and rebakes; the tab stays open"
                    + (tabFound && kneesVisible && stillBody && advNamed ? "" : " [tab " + tabFound + (bodyTab != null ? " '" + bodyTab.Content + "'" : "") + " knees " + kneesVisible + " body " + stillBody + " adv " + advNamed + "]"));
                if (kneeReset != null) Click(kneeReset);
                bool kneeBack = RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x5u;
                var resetAllBtn = btn("body-reset-all:" + a.Slug);
                if (resetAllBtn != null) Click(resetAllBtn);
                var aRec3 = RdbSkins.LoadSkin(g, a.Slug);
                Check(kneeBack && resetAllBtn != null && !aRec3.HasBodyOverrides && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer)
                    && btn("outfit-subtab:body:" + a.Slug) != null && (string)btn("outfit-subtab:body:" + a.Slug).Content == "Body",
                    "UI: a region's Reset returns it to Auto; Reset all to mod default restores the layer byte-for-byte");
                bodyDesk.Window.Close();

                // the same bake on a tidy install: our files in Nioh3Engine, the game's archive folder stays where it is
                string home = Path.Combine(g, EngineLayout.FolderName);
                Directory.CreateDirectory(Path.Combine(home, "Common"));
                File.WriteAllText(Path.Combine(home, "Common", "Core.dll"), "x");
                Action<string, string> moveOurs = (from, to) => {
                    foreach (string d in Directory.GetDirectories(from, "shrine-*")) Directory.Move(d, Path.Combine(to, Path.GetFileName(d)));
                    foreach (string f in Directory.GetFiles(from, "shrine-*")) File.Move(f, Path.Combine(to, Path.GetFileName(f)));
                };
                moveOurs(g, home);
                bool tidySaved = RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                var o4 = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                var tidyPlan = BodyPlan.ReadBaked(g);
                bool tidyOk = tidySaved && EngineLayout.Of(g).Tidy && File.Exists(Path.Combine(home, BodyPlan.FileName))
                    && Directory.GetFileSystemEntries(g, "shrine-*").Length == 0 && tidyPlan != null && tidyPlan[a.Slug][0] == 0x5u
                    && BodyPartMasks.RowMask(o4, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x5u, 0x24000u);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0);
                moveOurs(home, g);
                Directory.Delete(home, true);
                Check(tidyOk && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer) && !BodyPlan.Stale(g, RdbSkins.ReadAll(g)),
                    "Body tab on a tidy install: outfit, overrides and plan in Nioh3Engine, the layer in the game's archive folder");
            }

            var vEnter = VanillaLaunch.EnterVanillaMode(g);
            Check(vEnter.IsVanilla && !File.Exists(order31) && !File.Exists(Path.Combine(adir, "archive_31.bin")),
                "Vanilla mode removes the body mask layer");
            VanillaLaunch.RestoreMods(g);
            Check(File.Exists(order31), "Restoring mods brings the body mask layer back");

            // Confidence pass: the loader's file list, pause/recovery, game patch, lost state, Mod Forge update over an old install.
            string fpPath = Path.Combine(adir, BodyPartMasks.FingerprintFileName);
            string arc31 = Path.Combine(adir, "archive_31.bin"), inf31 = Path.Combine(adir, "load_inf_31.bin");
            string fpText = File.Exists(fpPath) ? File.ReadAllText(fpPath) : "";
            var fpNames = fpText.Split('\n').Where(l => l.Length > 0).Select(l => l.Split(' ')[0]).ToList();
            Check(fpText == BodyPartMasks.Fingerprint(adir) && fpNames.SequenceEqual(new[] { "archive_03.bin", "archive_31.bin", "lfm_order_03.bin", "load_inf_31.bin" })
                && fpText.Split('\n').Where(l => l.Length > 0).All(l => l.Split(' ').Length == 3) && !BodyPartMasks.NeedsRefresh(g),
                "The layer is written with the file list the game loader checks (every layer below 31 + our archive/load_inf, never our lfm_order)");
            byte[] layerBytes = File.ReadAllBytes(arc31);
            foreach (string stem in new[] { "lfm_order", "archive", "load_inf" }) File.Move(Path.Combine(adir, stem + "_31.bin"), Path.Combine(adir, stem + "_31.bin.stale"));
            bool pausedSeen = BodyPartMasks.NeedsRefresh(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(pausedSeen && File.Exists(order31) && File.ReadAllBytes(arc31).SequenceEqual(layerBytes) && !Directory.GetFiles(adir, "*.stale").Any(),
                "A layer the game loader paused (*.stale) is recognized as ours and rebuilt on the next Mod Forge start");
            var oldTime = new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc);
            File.SetLastWriteTimeUtc(Path.Combine(adir, "archive_03.bin"), oldTime);
            File.SetLastWriteTimeUtc(arc31, oldTime);
            bool patchSeen = BodyPartMasks.NeedsRefresh(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(patchSeen && !BodyPartMasks.NeedsRefresh(g) && File.ReadAllText(fpPath) == BodyPartMasks.Fingerprint(adir) && File.GetLastWriteTimeUtc(arc31) == oldTime,
                "A game archive change (patch) triggers a rebuild on Mod Forge start; unchanged layer files are not rewritten");
            File.Delete(Path.Combine(adir, BodyPartMasks.StateFileName));
            File.Delete(order31);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(File.Exists(order31) && File.Exists(Path.Combine(adir, BodyPartMasks.StateFileName)) && RdbSkins.LastMaskSync.LayerActive,
                "An interrupted write (no lfm_order, no state file) is recognized by shape and finished on the next start");
            File.Delete(fpPath);
            Directory.CreateDirectory(Path.Combine(g, "mods", "shrine-" + a.Slug));
            Check(BodyPartMasks.NeedsRefresh(g), "A layer without the loader's file list (built by an older Mod Forge) needs a refresh");
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(File.Exists(fpPath) && !Directory.Exists(Path.Combine(g, "mods", "shrine-" + a.Slug)) && File.Exists(order31),
                "Mod Forge update over an old install: the layer gets its file list and the old mods\\shrine-* mask mirror is removed");
            foreach (string f in new[] { order31, arc31, inf31, fpPath, Path.Combine(adir, BodyPartMasks.StateFileName) }) File.Delete(f);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(File.Exists(order31) && File.Exists(fpPath), "Enabled masked outfits with no layer at all (older Mod Forge) get one on start");
            {   // test7: Mod Forge started while the game runs: the mask layer waits, an old Outfits tab file is still refreshed
                var prevRun = LiveBridge.GameRunningOverride;
                string tsvP = Path.Combine(g, OutfitWardrobe.FileName);
                File.WriteAllText(tsvP, "# outfit\tslug\tname\tsex\treplaces\titem-id:slot-key (hex)\n");
                File.Delete(fpPath);
                LiveBridge.GameRunningOverride = () => true;
                RdbSkins.RefreshBodyMasksIfStale(g);
                bool layerWaited = !File.Exists(fpPath);
                bool tsvKept = File.Exists(tsvP);
                LiveBridge.GameRunningOverride = prevRun;
                RdbSkins.RefreshBodyMasksIfStale(g);
                Check(layerWaited && tsvKept && File.Exists(fpPath),
                      "Mod Forge start while the game runs: the mask layer is left for later, the Outfits tab file is refreshed in place (never deleted)");
                // a package baked by test7 or older (no one-mod-per-look): nothing offered while the game runs, re-baked at the next start
                string stP = Path.Combine(pkg, RdbSkins.StateFileName);
                File.WriteAllText(stP, File.ReadAllText(stP).Replace(",\"lookPlan\":1", ""));
                bool oldBake = !RdbSkins.BakedWithLookPlan(g);
                LiveBridge.GameRunningOverride = () => true;
                File.Delete(tsvP);
                RdbSkins.RefreshBodyMasksIfStale(g);
                bool noneOffered = !File.Exists(tsvP) || OutfitWardrobe.Parse(File.ReadAllText(tsvP)).All(o => !o.Checked);
                LiveBridge.GameRunningOverride = prevRun;
                RdbSkins.RefreshBodyMasksIfStale(g);
                Check(oldBake && noneOffered && RdbSkins.BakedWithLookPlan(g) && File.ReadAllText(stP).Contains("\"lookPlan\":1"),
                      "An older bake (looks may mix two mods): the Outfits tab offers nothing from it, the next start with the game closed re-bakes");
            }
            VanillaLaunch.EnterVanillaMode(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(!File.Exists(order31) && !File.Exists(arc31) && !File.Exists(fpPath), "Mod Forge start never brings the mask layer back in vanilla mode");
            VanillaLaunch.RestoreMods(g);
            Check(File.Exists(order31), "Restoring mods after that brings it back");

            foreach (var m in lib.Read()) if (m.Enabled) lib.Toggle(m);
            Check(!File.Exists(order31) && !File.Exists(Path.Combine(adir, "archive_31.bin")) && !File.Exists(Path.Combine(adir, "load_inf_31.bin"))
                && !File.Exists(Path.Combine(adir, BodyPartMasks.StateFileName)) && Lfm.Read(adir, BodyPartMasks.TablePath, 32).SequenceEqual(table),
                "Turning the outfits off deletes layer 31: the game reads the shipped table again");

            {   // BodyPartMask v1.1 (Nexus 178): "Keys" = the row key; the plugin's own files ship next to it (layout only, fake bytes)
                const string templIni = "[BodyPartMask]\r\n\r\n\r\n; your mod - equipment key (preferred; F9 prints `key 0x...`)\r\n; Keys = AD3BEE82,54E3FB4F\r\nKeys = A1855FA1\r\n\r\n"
                    + "; your mod - equipment index (legacy; changes when container order changes)\r\n; Indices = 3C9,3C8\r\n; Indices = 3C9\r\n\r\n"
                    + "; hide all body meshes, remove ;\r\nHideRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n"
                    + "; show all body meshes, remove ;\r\n; ShowRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n; chest = 5\r\n; ShowRows = 5\r\n; HideRows = 5\r\n";
                const string plugIni = "[BodyPartMask]\r\n; Master switch.\r\nEnabled = 1\r\nLogIndices = 0\r\nToggleKey = F8\r\nCaptureKey = F9\r\n";
                var tr = BodyPartMasks.ParseIni(templIni);
                var kr = BodyPartMasks.ParseIni("[BodyPartMask]\nKeys = 0xAD3BEE82, 54e3fb4f ; two pieces\nKey=zz\nShowRows=5\n");
                Check(tr.Count == 1 && tr[0].Keys.SequenceEqual(new[] { 0xA1855FA1u }) && tr[0].Indices.Count == 0 && tr[0].Hide == 0x7FFFFFFFu
                      && kr.Count == 1 && kr[0].Keys.SequenceEqual(new[] { 0xAD3BEE82u, 0x54E3FB4Fu }) && kr[0].Show == 0x20u
                      && BodyPartMasks.ParseIni(plugIni).Count == 0,
                      "BodyPartMask v1.1: ParseIni reads Keys (hex, 0x, lower case, comments) without Indices; the plugin's settings ini has no rules");

                string[] plugNames = { "body.png", "BodyPartMask.dll", "BodyPartMask.ini", "Your-Mod-BodyPartMask.ini" };
                byte[][] plugData = { Encoding.ASCII.GetBytes("PNG"), Encoding.ASCII.GetBytes("MZ fake nioh3_plugin_initialize"), Encoding.UTF8.GetBytes(plugIni), Encoding.UTF8.GetBytes(templIni) };
                string plugZip = Path.Combine(temp, "BodyPartMask-v1.1 178 1.1 2026-12-16T14-26Z NFiWlYZOo.zip");
                WriteZipDated(plugZip, plugNames, plugData, new DateTime(2026, 12, 16, 14, 26, 0));
                string plugDir = Path.Combine(temp, "bpm-plugin-folder");
                Directory.CreateDirectory(plugDir);
                for (int i = 0; i < plugNames.Length; i++) File.WriteAllBytes(Path.Combine(plugDir, plugNames[i]), plugData[i]);
                bool plugIsPlug = BodyPartMasks.LooksLikePluginDrop(plugZip) && BodyPartMasks.LooksLikePluginDrop(plugDir)
                    && BodyPartMasks.LooksLikePluginDrop(Path.Combine(plugDir, "BodyPartMask.dll"));
                bool plugNotSkin = !lib.LooksLikeSkinPack(plugZip) && !lib.LooksLikeSkinPack(plugDir);
                string plugRefused = null;
                try { lib.ImportPluginPack(plugZip); } catch (IOException ex) { plugRefused = ex.Message; }
                Check(lib.LooksLikePluginPack(plugZip) && plugRefused == BodyPartMasks.PluginNotNeeded
                      && !File.Exists(Path.Combine(g, "plugins", "BodyPartMask.dll" + Library.Parked)) && !File.Exists(Path.Combine(g, "plugins", "BodyPartMask.dll"))
                      && !File.Exists(Path.Combine(g, "plugins", "Your-Mod-BodyPartMask.ini")),
                      "Dropping the BodyPartMask v1.1 plugin installs nothing and says Mod Forge applies masks itself");

                // An outfit using v1.1 Keys, shipping the plugin's files next to its own mask (the layout players copy)
                string kZip = Path.Combine(temp, "mask-keys.zip");
                WriteZipDated(kZip, new[] { "nioh3modmanifest.json", "common/0x0BADF00D.g1m", "common/Keyed-BodyPartMask.ini",
                                            "BodyPartMask.dll", "BodyPartMask.ini", "Your-Mod-BodyPartMask.ini", "body.png" },
                    new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Keyed Outfit\"}"), Encoding.ASCII.GetBytes("KEYED"),
                            Encoding.UTF8.GetBytes("[BodyPartMask]\r\nKeys = AD3BEE82,DEADBEEF\r\n; Indices = 3C9\r\nHideRows = 5,6\r\n"),
                            plugData[1], plugData[2], plugData[3], plugData[0] },
                    new DateTime(2026, 12, 17, 9, 0, 0));
                bool kSkin = lib.LooksLikeSkinPack(kZip) && !BodyPartMasks.LooksLikePluginDrop(kZip);
                var kr2 = lib.ImportSkinPack(kZip);
                var krec = RdbSkins.ReadAll(g).First(r => r.Slug == kr2.Slug);
                Check(plugIsPlug && plugNotSkin && kSkin && krec.BodyPartMasks.SequenceEqual(new[] { "Keyed-BodyPartMask.ini" })
                      && kr2.Message.Contains("BodyPartMask.dll (BodyPartMask plugin file") && !kr2.Message.Contains("unknown file type"),
                      "BodyPartMask v1.1 drop: the plugin alone is recognized (zip, folder, dll) and not a skin; an outfit bundling it imports with only its own mask");

                lib.Toggle(lib.Read().First(m => m.Name == kr2.ModName));
                over = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
                int keyRow = 0x3C9 + shift, templRow = 0x3D3 + shift;
                bool restSame = over != null && over.Length == table.Length;
                if (restSame)
                    for (int i = 0; i < rows; i++)
                        if (i != keyRow && BodyPartMasks.RowMask(over, i) != BodyPartMasks.RowMask(table, i)) { restSame = false; break; }
                Check(restSame && BodyPartMasks.RowKey(over, keyRow) == 0xAD3BEE82u && BodyPartMasks.RowMask(over, keyRow) == (BodyPartMasks.RowMask(table, keyRow) | 0x60u)
                      && BodyPartMasks.RowMask(over, templRow) == BodyPartMasks.RowMask(table, templRow) && RdbSkins.LastMaskSync.RowsChanged == 1
                      && RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("key 0xDEADBEEF is not in this game version")),
                      "BodyPartMask v1.1 Keys bake into layer 31 on the keyed row whatever the numbering; the template's Keys=A1855FA1 never applies");
                lib.Toggle(lib.Read().First(m => m.Name == kr2.ModName));
                RdbSkins.DeleteSkin(g, kr2.Slug);
                Check(!File.Exists(order31), "Turning the keyed outfit off removes layer 31 again");
            }

            File.WriteAllBytes(order31, Encoding.ASCII.GetBytes("someone else's layer"));
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            Check(File.ReadAllText(order31) == "someone else's layer" && RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("belongs to something else")),
                "A layer 31 that Mod Forge did not write is never overwritten");
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            File.Delete(order31);

            // Two outfits for the same armor (Thief 2 Nier + Alice both ship 0x5548953F.g1m): the one turned On last wins,
            // not folder order; files the game does not have are named at import instead of silently skipped.
            string thiefZip = Path.Combine(temp, "mask-thief.zip");
            WriteZipDated(thiefZip, new[] { "nioh3modmanifest.json", "common/0x5548953F.g1m", "common/0x0DEAD000.g1ts" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Thief Uniform\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("THIEF"), Encoding.ASCII.GetBytes("GONE") },
                new DateTime(2026, 4, 4, 0, 0, 0));
            var th = lib.ImportSkinPack(thiefZip);
            Check(th.Message.Contains("Not in this game version (skipped): 0x0DEAD000.g1ts") && !a.Message.Contains("Not in this game version"),
                "Import names outfit files whose hash the game does not have (they cannot be placed)");
            lib.Toggle(lib.Read().First(m => m.Name == th.ModName));
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));   // Alice turned On last; its slug sorts first
            var bothRecs = RdbSkins.ReadAll(g);
            var thRec = bothRecs.First(r => r.Slug == th.Slug);
            var aRec = bothRecs.First(r => r.Slug == a.Slug);
            Func<string> managed = () => File.ReadAllText(Path.Combine(pkg, RdbSkins.StateFileName));
            string stateAliceLast = managed();
            var ovs = RdbSkins.DetectOverlaps(bothRecs);
            bool aliceWins = ovs.ContainsKey(a.ModName) && ovs[a.ModName].Any(o => o.Wins) && ovs.ContainsKey(th.ModName) && !ovs[th.ModName].Any(o => o.Wins);
            lib.Toggle(lib.Read().First(m => m.Name == th.ModName));
            lib.Toggle(lib.Read().First(m => m.Name == th.ModName));   // now Thief is the later one
            var ovs2 = RdbSkins.DetectOverlaps(RdbSkins.ReadAll(g));
            string stateThiefLast = managed();
            string fa = "0x" + aRec.FdataHash.ToString("x8"), ft = "0x" + thRec.FdataHash.ToString("x8");
            Check(aliceWins && ovs2[th.ModName].Any(o => o.Wins) && aRec.EnabledAt > thRec.EnabledAt
                && stateAliceLast.IndexOf(ft) >= 0 && stateAliceLast.IndexOf(ft) < stateAliceLast.IndexOf(fa)
                && stateThiefLast.IndexOf(fa) >= 0 && stateThiefLast.IndexOf(fa) < stateThiefLast.IndexOf(ft),
                "Two outfits replacing the same model: the one turned On last is baked last and wins (Overlaps badge says which)");
            foreach (var m in lib.Read()) if (m.IsSkin && m.Enabled) lib.Toggle(m);
            File.Delete(order31);
        }

        // Local stand-in for the report site (/api/report): answers queued (status, json) replies, records each request.
        sealed class MockReportSite {
            public readonly System.Net.Sockets.TcpListener L = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            public readonly List<Tuple<string, Dictionary<string, string>, string>> Got = new List<Tuple<string, Dictionary<string, string>, string>>();
            public readonly Queue<Tuple<int, string>> Replies = new Queue<Tuple<int, string>>();
            public readonly List<byte[]> Raw = new List<byte[]>();
            public int Port { get { return ((System.Net.IPEndPoint)L.LocalEndpoint).Port; } }
            public MockReportSite() {
                L.Start();
                var t = new System.Threading.Thread(Serve) { IsBackground = true };
                t.Start();
            }
            void Serve() {
                while (true) {
                    System.Net.Sockets.TcpClient c;
                    try { c = L.AcceptTcpClient(); } catch { return; }
                    using (c) {
                        try {
                            var ns = c.GetStream();
                            var head = new List<byte>();
                            while (head.Count < 4 || !(head[head.Count - 4] == 13 && head[head.Count - 3] == 10 && head[head.Count - 2] == 13 && head[head.Count - 1] == 10)) {
                                int b = ns.ReadByte();
                                if (b < 0) break;
                                head.Add((byte)b);
                            }
                            string[] lines = Encoding.ASCII.GetString(head.ToArray()).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries);
                            var hdr = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                            foreach (string l in lines.Skip(1)) { int i = l.IndexOf(':'); if (i > 0) hdr[l.Substring(0, i).Trim()] = l.Substring(i + 1).Trim(); }
                            int len = hdr.ContainsKey("Content-Length") ? int.Parse(hdr["Content-Length"]) : 0;
                            var body = new byte[len];
                            for (int got = 0; got < len;) { int n = ns.Read(body, got, len - got); if (n <= 0) break; got += n; }
                            Tuple<int, string> rep;
                            lock (this) { Raw.Add(body); Got.Add(Tuple.Create(lines.Length > 0 ? lines[0] : "", hdr, Encoding.UTF8.GetString(body))); rep = Replies.Count > 0 ? Replies.Dequeue() : Tuple.Create(500, "{}"); }
                            if (rep.Item1 == 0) continue;   // status 0 = hang up without an answer (connection dropped)
                            byte[] rb = Encoding.UTF8.GetBytes(rep.Item2);
                            byte[] rh = Encoding.ASCII.GetBytes("HTTP/1.1 " + rep.Item1 + " X\r\nContent-Type: application/json\r\nContent-Length: " + rb.Length + "\r\nConnection: close\r\n\r\n");
                            ns.Write(rh, 0, rh.Length);
                            ns.Write(rb, 0, rb.Length);
                        } catch { }
                    }
                }
            }
        }

        // Mod Forge Report window backend: same body / endpoint / headers / status lines as the in-game Report box. Local mock only.
        static void ReportChecks(string temp) {
            string g = Path.Combine(temp, "ReportGame");
            string rpDir = Path.Combine(g, "Mods", "Tools", "Reports");   // no Engine Fix in this folder: reports must not need it
            Directory.CreateDirectory(rpDir);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            var site = new MockReportSite();
            string ini = Path.Combine(rpDir, "Nioh3Reports.ini");
            // up to 2.0.27 these were in Engine Fix's ini; nobody reads them there any more
            File.WriteAllText(Path.Combine(g, "Nioh3EngineFix.ini"), "[Report]\r\nReportUrl=http://127.0.0.1:1/old\r\nInstallId=ffffffffffffffffffffffffffffffff\r\n");
            Check(ReportSender.ReadConfig(g).InstallId == null && ReportSender.ReadConfig(g).Url == "https://nioh3-mod-feedback.vercel.app/api/report",
                "Report settings in Engine Fix's ini are not read");
            File.Delete(Path.Combine(g, "Nioh3EngineFix.ini"));
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\nReportBypass=testbypass\r\n");
            string user = Environment.UserName, pc = Environment.MachineName;
            File.WriteAllText(Path.Combine(g, "Nioh3EngineFix.log"), "loaded from C:\\Users\\" + user + "\\AppData\\x.dll on " + pc + " steam 76561198012345678\r\nok\r\n");
            var lib = new Library(g);

            // the default address, with the real sender: refused before a request exists
            string goneReply;
            bool blocked = !ForgeNet.Allowed(new Uri(ReportSender.DefaultBase + "/api/report"));   // first: a broken block must not send
            var real = !blocked ? new ReportSender.Result() : ReportSender.Post(ReportSender.DefaultBase + "/api/report", "", new string('0', 32), "{}");
            Check(blocked && !real.Ok && real.Code == -1 && real.NetDetail.Contains("a test run may only reach this PC")
                && !DiagnosticsBundle.SubmitEmergencyFreezeReport("{}", out goneReply)
                && !ForgeNet.Allowed(new Uri("http://127.0.0.1.example.com/")) && !ForgeNet.Allowed(null) && ForgeNet.Allowed(new Uri("http://127.0.0.1:1/")),
                "A test run cannot reach the real report site, only this PC");
            var none = ReportSender.Send(g, lib, null, "Something else", "it broke", "", null, false);
            var empty = ReportSender.Send(g, lib, null, "Something else", "   ", "", null, true);
            Check(!none.Ok && none.Status.StartsWith("Not sent: tick") && empty.Status == "Type what went wrong first." && site.Got.Count == 0
                && !File.ReadAllText(ini).Contains("InstallId"),
                "Report refuses to send without text or without the attach-logs consent (nothing leaves the PC, no install id made)");

            site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"stored\":1,\"ref\":\"mf-ref-1\"}"));
            var ok = ReportSender.Send(g, lib, null, "Outfit / skin mod", "Outfit shows the body through the coat", "kai#1234", null, true);
            var req = site.Got.Count > 0 ? site.Got[0] : null;
            var body = req != null ? new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 22 }.DeserializeObject(req.Item3) as Dictionary<string, object> : null;
            var allowed = new HashSet<string> { "kind", "id", "ver", "via", "t", "player_text", "snapshot", "event_count", "events", "input_count", "input", "perf" };
            string id = ReportSender.ReadConfig(g).InstallId;
            string snap = body != null ? Convert.ToString(body["snapshot"]) : "";
            Check(ok.Ok && ok.Status.StartsWith("Sent. Thank you! Reference mf-ref-1 (logs bundle saved locally: Nioh3Reports\\report-")
                && ok.Status.Contains("does not take attachments yet") && ok.BundleCopy != null && File.Exists(Path.Combine(g, ok.BundleCopy)) && req.Item1.StartsWith("POST /api/report ")
                && body != null && body.Keys.All(allowed.Contains) && (string)body["kind"] == "player" && (string)body["via"] == "modforge"
                && id != null && (string)body["id"] == id && req.Item2["X-Nioh3-Install"] == id && req.Item2["x-vercel-protection-bypass"] == "testbypass"
                && (string)body["player_text"] == "[Outfit / skin mod] Outfit shows the body through the coat\nContact: kai#1234"
                && System.Text.RegularExpressions.Regex.IsMatch((string)body["t"], @"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d$"),
                "Report sends the in-game JSON (kind player, via modforge, install id stored in the Reports tool's ini + X-Nioh3-Install, bypass header) and shows the reference");
            Check(snap.Contains("Nioh3EngineFix.log") && (snap.Contains("<user>")) && snap.Contains("<steamid>")
                && !ShowsName(snap, user) && !ShowsName(snap, pc)
                && !snap.Contains("testbypass") && !snap.Contains(id) && snap.Contains("ShareData=1"),
                "Report snapshot carries the logs + active settings with user/PC names and Steam ids removed (never the install id or bypass)");
            Check(ok.LocalCopy != null && File.Exists(Path.Combine(g, ok.LocalCopy)) && ok.LocalCopy.StartsWith("Nioh3Reports\\report-")
                && File.ReadAllText(Path.Combine(g, ok.LocalCopy)) == req.Item3,
                "Report keeps a local copy next to the game's own (Nioh3Reports\\report-*.json)");

            site.Replies.Enqueue(Tuple.Create(429, "{\"ok\":false,\"error\":\"too many reports from this address, try again in a few minutes\"}"));
            var busy = ReportSender.Send(g, lib, null, "Something else", "again", "", null, true);
            site.Replies.Enqueue(Tuple.Create(400, "{\"ok\":false,\"error\":\"bad json\"}"));
            var bad = ReportSender.Send(g, lib, null, "Something else", "again", "", null, true);
            Check(!busy.Ok && busy.Status.StartsWith("Not sent: too many reports, try again in a few minutes. Saved a copy: Nioh3Reports\\")
                && !bad.Ok && bad.Status.StartsWith("Not sent: site answered 400: bad json.") && site.Got.Count == 3
                && site.Got.All(x => x.Item2["X-Nioh3-Install"] == id),
                "Report failures say why like the game does (rate limit, site error) and keep the same install id");

            site.L.Stop();
            var off = ReportSender.Send(g, lib, null, "Something else", "offline", "", null, true);
            Check(!off.Ok && off.Code == -1 && off.Status.StartsWith("Not sent: couldn't reach the report site: connection refused (a firewall/antivirus or proxy blocked it?). Saved a copy: ")
                && off.NetDetail.StartsWith("ConnectFailure | SocketException(ConnectionRefused): "),
                "Report with the site unreachable says why in plain words (connection refused) and keeps the technical detail (" + off.NetDetail + ")");
            string offLog = File.ReadAllText(Path.Combine(g, ActivityLog.LogFileName));
            Check(offLog.Contains("[REPORT_SEND] http=-1 ") && offLog.Contains(" net=ConnectFailure | SocketException(ConnectionRefused)") && offLog.Contains(" tls="),
                "Report network failure reason + TLS setup land in the Mod Forge activity log");
            ReportNetChecks(temp, g, ini, lib);

            File.WriteAllText(ini, "[Report]\r\nUrl=https://example.invalid/\r\n");
            string u1 = ReportSender.ReadConfig(g).Url;
            File.Delete(ini);
            string u2 = ReportSender.ReadConfig(g).Url;
            Check(u1 == "https://example.invalid/api/report" && u2 == "https://nioh3-mod-feedback.vercel.app/api/report"
                && ReportSender.ComposeText("Something else", new string('x', 1500), "").Length == 1000,
                "Report endpoint follows [Report] ReportUrl / Url like the game (default nioh3-mod-feedback); text capped at 1000");
        }

        // Network failure wording (no more one-size "no connection"), the one transient retry, and the TLS setup.
        static void ReportNetChecks(string temp, string g, string ini, Library lib) {
            Func<WebExceptionStatus, Exception, ForgeNet.Failure> d = (st, inner) => ForgeNet.Describe(new WebException("x", inner, st, null));
            var sock = new System.Net.Sockets.SocketException(10061);
            var cases = new[] {
                Tuple.Create(d(WebExceptionStatus.NameResolutionFailure, null), "DNS lookup failed (no internet, or DNS blocked)", false),
                Tuple.Create(d(WebExceptionStatus.ProxyNameResolutionFailure, null), "the proxy server's name could not be found (check Windows proxy settings)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, sock), "connection refused (a firewall/antivirus or proxy blocked it?)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, null), "could not connect (no internet, or a firewall/antivirus blocked it?)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, new System.Net.Sockets.SocketException(10051)), "no route to the site (no internet?)", false),
                Tuple.Create(d(WebExceptionStatus.Timeout, null), "timed out (slow or unstable connection?)", true),
                Tuple.Create(d(WebExceptionStatus.TrustFailure, new System.Security.Authentication.AuthenticationException("The remote certificate is invalid according to the validation procedure.")),
                    "the site's certificate was not trusted (antivirus/proxy HTTPS scanning, or a wrong PC clock?)", false),
                Tuple.Create(d(WebExceptionStatus.SecureChannelFailure, new System.Security.Authentication.AuthenticationException("A call to SSPI failed")),
                    "secure connection failed (antivirus/proxy HTTPS scanning?)", false),
                Tuple.Create(d(WebExceptionStatus.ReceiveFailure, new IOException("Unable to read", new System.Net.Sockets.SocketException(10054))),
                    "connection was reset (network, firewall or antivirus?)", true),
                Tuple.Create(d(WebExceptionStatus.ConnectionClosed, null), "connection dropped (network, firewall or antivirus?)", true),
                Tuple.Create(d(WebExceptionStatus.ServerProtocolViolation, null), "the reply was not a valid web reply (a proxy or antivirus in the way?)", false),
                Tuple.Create(d(WebExceptionStatus.MessageLengthLimitExceeded, null), "network error (MessageLengthLimitExceeded)", false),
                Tuple.Create(ForgeNet.Describe(new NullReferenceException("Object reference not set")), "unexpected error (NullReferenceException: Object reference not set)", false),
                Tuple.Create(ForgeNet.Describe(new System.Net.Sockets.SocketException(10060)), "timed out (slow or unstable connection?)", true),
            };
            var wrong = cases.Where(c => c.Item1.Reason != c.Item2 || c.Item1.Transient != c.Item3).Select(c => c.Item1.Status + "=" + c.Item1.Reason).ToList();
            Check(wrong.Count == 0, "Report network failures map to plain reasons (DNS, proxy, refused, no route, timeout, certificate, secure channel, reset, dropped, bad reply, code bug); only timeout/reset/dropped retry" + (wrong.Count > 0 ? " WRONG: " + string.Join("; ", wrong) : ""));
            var tf = cases[6].Item1;
            Check(tf.Detail == "TrustFailure | AuthenticationException: The remote certificate is invalid according to the validation procedure."
                && cases[8].Item1.Detail.StartsWith("ReceiveFailure | IOException: Unable to read | SocketException(ConnectionReset): ")
                && cases[12].Item1.Detail == "NotWeb | NullReferenceException: Object reference not set",
                "Report failure detail keeps the WebExceptionStatus + inner exception types/messages for the activity log (" + tf.Detail + ")");

            // one automatic retry of a dropped connection (delay 0 here; 2 s for players)
            var site = new MockReportSite();
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\n");
            int oldDelay = ReportSender.RetryDelayMs;
            ReportSender.RetryDelayMs = 0;
            try {
                site.Replies.Enqueue(Tuple.Create(0, ""));
                site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"ref\":\"mf-retry\"}"));
                var again = ReportSender.Send(g, lib, null, "Something else", "retry me", "", null, true);
                Check(again.Ok && again.Ref == "mf-retry" && site.Got.Count(x => x.Item1.StartsWith("POST /api/report ")) == 2,
                    "Report retries once on its own when the connection drops, then sends (" + again.Status + ")");
                site.Replies.Enqueue(Tuple.Create(0, ""));
                site.Replies.Enqueue(Tuple.Create(0, ""));
                var dropped = ReportSender.Send(g, lib, null, "Something else", "retry me twice", "", null, true);
                Check(!dropped.Ok && dropped.Status.StartsWith("Not sent: couldn't reach the report site: connection dropped (network, firewall or antivirus?). ")
                    && dropped.NetDetail.Contains("; retried after ") && site.Got.Count(x => x.Item1.StartsWith("POST /api/report ")) == 4,
                    "Report gives up after one retry and says the connection dropped (" + dropped.Status + " / " + dropped.NetDetail + ")");
            } finally { ReportSender.RetryDelayMs = oldDelay; site.L.Stop(); }

            // TLS setup: TLS 1.2 always; TLS 1.3 only on Windows 11 / Server 2022+; SystemDefault left to Windows; 1.3 off after a secure-channel failure
            var saved = ServicePointManager.SecurityProtocol;
            try {
                ForgeNet.ResetForTest();
                ForgeNet.OsBuildOverride = 19045;   // Windows 10 22H2
                ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls;
                ForgeNet.EnsureTls();
                int w10 = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.OsBuildOverride = 22631;   // Windows 11 23H2
                ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls;
                ForgeNet.EnsureTls();
                int w11 = (int)ServicePointManager.SecurityProtocol;
                bool on11 = ForgeNet.Tls13On;
                ForgeNet.DisableTls13();
                ForgeNet.EnsureTls();
                int after = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.ResetForTest();
                ServicePointManager.SecurityProtocol = 0;
                ForgeNet.EnsureTls();
                int sys = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.DisableTls13();
                int sysOff = (int)ServicePointManager.SecurityProtocol;
                Check(w10 == (192 | 3072) && (w11 == (192 | 3072 | 12288) || w11 == (192 | 3072)) && (w11 != (192 | 3072) || !on11)
                    && after == (192 | 3072) && sys == 0 && sysOff == 3072,
                    "Mod Forge TLS: 1.2 always added, 1.3 only on Windows 11+ (not Windows 10), SystemDefault left to Windows, 1.3 dropped after a secure-channel failure ("
                    + w10 + "/" + w11 + "/" + after + "/" + sys + "/" + sysOff + ")");
            } finally { ForgeNet.OsBuildOverride = null; ForgeNet.ResetForTest(); ServicePointManager.SecurityProtocol = saved; }
        }

        // Is this account or PC name still readable in a report? Our own placeholders are taken out first: "<user>" is not the name of an
        // account called "User". A name of 3+ letters, as a whole word in any case (what ForgeScrub removes).
        static bool ShowsName(string text, string name) {
            string s = System.Text.RegularExpressions.Regex.Replace(text ?? "", ForgeScrub.Placeholders, "\0", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
            return name.Length >= 3 && System.Text.RegularExpressions.Regex.IsMatch(s, @"(?i)(?<![A-Za-z0-9_])" + System.Text.RegularExpressions.Regex.Escape(name) + @"(?![A-Za-z0-9_])");
        }

        // Reports from accounts called User / user / a made-up name: never the name, the placeholders whole, and the check itself catches a real one.
        static void ReportNameChecks(string temp) {
            foreach (string name in new[] { "User", "user", "Kaelenor" }) {
                string g = Path.Combine(temp, "NameGame-" + name + (name == "user" ? "2" : "")), raw = Home + name + "\\x.dll from " + name + " on PCOF1, " + HomeD + "Bob\\y";
                Directory.CreateDirectory(Path.Combine(g, "Mods", "Weather"));
                File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
                File.WriteAllText(Path.Combine(g, "Nioh3EngineFix.log"), "[10:00:00.000] [enginefix][err][crash] failed: " + raw + "\n");
                File.WriteAllText(Path.Combine(g, "Mods", "Weather", "Weather.yaml"), "path: " + raw + "\nrain: 1\n");
                ForgeScrub.UserOverride = name; ForgeScrub.PcOverride = "PCOF1"; ForgeScrub.ProfileOverride = Home + name;
                try {
                    string once = ForgeScrub.Text(raw);
                    Check(once == "C:\\Users\\<user>\\x.dll from <user> on <pc>, D:\\Users\\<user>\\y" && ForgeScrub.Text(once) == once && ForgeScrub.Text("<USER>") == "<USER>",
                        "Report scrub, account '" + name + "': the name is gone and a second scrub changes nothing (" + ForgeScrub.Text(once) + ")");
                    Check(ShowsName(raw, name) && ShowsName("by " + name.ToUpperInvariant() + ".", name) && ShowsName("<user> is " + name, name) && !ShowsName(once, name),
                        "Report name check, account '" + name + "': a name left in is caught, our placeholder is not");
                    var b = ReportBundleBuilder.Build(g, Path.Combine(g, "settings.json"), "it broke for " + name, 1);
                    bool clean = true, whole = true; int n = 0;
                    using (var z = new ZipArchive(new MemoryStream(b.Zip), ZipArchiveMode.Read))
                        foreach (var e in z.Entries)
                            using (var r = new StreamReader(e.Open(), Encoding.UTF8)) {
                                string t = r.ReadToEnd();
                                n++;
                                clean &= !ShowsName(t, name) && !ShowsName(t, "PCOF1") && (name != "Kaelenor" || t.IndexOf(name, StringComparison.OrdinalIgnoreCase) < 0);
                                whole &= !t.Contains("<<user>>");
                            }
                    Check(n > 5 && clean && whole, "Report bundle, account '" + name + "': built, and no file in it shows the account or PC name (" + n + " files)");
                } finally { ForgeScrub.UserOverride = ForgeScrub.PcOverride = ForgeScrub.ProfileOverride = null; }
            }
        }

        // Complete Mod Forge reports: scrub, activity rate limit, import lines, last-launch results, the zip bundle and its upload.
        static void ForgeReportChecks(string temp) {
            // scrub: whole words only (all rules: mod/tools/reports/tests/scrub_cases.json)
            ForgeScrub.UserOverride = "aus"; ForgeScrub.PcOverride = "GAMERPC"; ForgeScrub.ProfileOverride = "C:\\Users\\aus";
            string sc = ForgeScrub.Text("paused at " + Home + "aus\\AppData\\Local\\x.log on GAMERPC by aus, " + HomeD + "Bob\\m.dll /home/deck/.steam id 76561198012345678");
            ForgeScrub.UserOverride = ForgeScrub.PcOverride = ForgeScrub.ProfileOverride = null;
            Check(sc == "paused at C:\\Users\\<user>\\AppData\\Local\\x.log on <pc> by <user>, D:\\Users\\<user>\\m.dll /home/<user>/.steam id <steamid>",
                "Report scrub: user folders -> <user>, user/PC names only as whole words ('paused' stays 'paused'), other user folders and Steam ids removed (" + sc + ")");
            Check(ForgeScrub.DropSecrets("[Report]\r\nInstallId=abc\r\nShareData=1\r\n\"ReportBypass\": \"x\"").Contains("ShareData=1")
                && !ForgeScrub.DropSecrets("InstallId=abc123").Contains("abc123") && !ForgeScrub.DropSecrets("\"ReportBypass\": \"zz9\"").Contains("zz9"),
                "Report bundle configs drop InstallId / ReportBypass / CrashBypass values");

            // activity log rate limit
            string rl = Path.Combine(temp, "RateGame");
            Directory.CreateDirectory(rl);
            DateTime clock = new DateTime(2026, 12, 18, 12, 0, 0, DateTimeKind.Utc);
            ActivityLog.Clock = () => clock;
            ActivityLog.ResetRateLimitForTest();
            ActivityLog.RateLimitOn = true;
            for (int i = 0; i < 5; i++) ActivityLog.Record(rl, "UI_CLICK", "main: Launch Nioh 3 [Play]");
            for (int i = 0; i < 130; i++) ActivityLog.Record(rl, "MOD_TOGGLE", "mod" + i + " -> ON");
            clock = clock.AddSeconds(61);
            ActivityLog.Record(rl, "UI_CLICK", "main: Launch Nioh 3 [Play]");
            ActivityLog.RateLimitOn = false;
            ActivityLog.Clock = () => DateTime.UtcNow;
            ActivityLog.ResetRateLimitForTest();
            var rlLines = File.ReadAllLines(Path.Combine(rl, ActivityLog.LogFileName));
            int rlClicks = rlLines.Count(l => l.Contains("[UI_CLICK]")), rlToggles = rlLines.Count(l => l.Contains("[MOD_TOGGLE]"));
            int rlDropped = rlLines.Select(l => System.Text.RegularExpressions.Regex.Match(l, @"\[LOG_THROTTLED\] (\d+) lines dropped$")).Where(m => m.Success).Sum(m => int.Parse(m.Groups[1].Value));
            string rlThrottle = rlDropped.ToString();
            Check(rlClicks == 4 && rlToggles >= 100 && rlToggles <= 117 && rlDropped == 135 - 3 - rlToggles,
                "Activity log is rate-limited (same line 3x a minute, 120 lines a minute) and says how many lines it dropped (" + rlClicks + " clicks, " + rlToggles + " toggles, '" + rlThrottle + "')");

            // drop import result lines
            string g = Path.Combine(temp, "ReportGame");
            var lib = new Library(g);
            string inside = Path.Combine(g, "inside-mod");
            Directory.CreateDirectory(inside);
            File.WriteAllText(Path.Combine(inside, "a.txt"), "x");
            lib.ImportDrop(new[] { inside }, true);
            string act = File.ReadAllText(Path.Combine(g, ActivityLog.LogFileName));
            Check(act.Contains("[DROP] 1 item(s): inside-mod\\") && act.Contains("[IMPORT_REJECT] inside-mod") && act.Contains("[IMPORT_RESULT] ok=0 errors=1"),
                "Drops log what was dropped, each refusal with its reason, and the totals");

            // last launch: loader log + mod log + skipped.txt + crash file written after the launch
            string lg = Path.Combine(temp, "LaunchGame");
            string ef = Path.Combine(lg, "Performance", "EngineFix");
            Directory.CreateDirectory(ef);
            File.WriteAllBytes(Path.Combine(lg, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllText(Path.Combine(lg, "Nioh3Engine.log"), "10:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n10:00:00.100 [INF] Loader: done: 5 of 9 modules loaded (0 from manifests)\n");
            string settings = Path.Combine(temp, "LaunchState", "settings.txt");
            DateTime t0 = DateTime.UtcNow.AddSeconds(-2);
            var st = LaunchTracker.Begin(settings, lg, "Steam", false, new[] { "Mods/Weather", "Performance/EngineFix" }, t0);
            File.AppendAllText(Path.Combine(lg, "Nioh3Engine.log"),
                "11:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                + "11:00:00.010 [INF] Loader: plugins: 1 of 2 loaded\n"
                + "11:00:00.011 [WRN] Loader: plugins\\Bad.dll: nioh3_plugin_initialize false, unloaded (game 3.0.2.0)\n"
                + "11:00:00.020 [INF] Loader: EngineFix loaded (0)\n"
                + "11:00:00.030 [INF] Loader: ColorFilters loaded + init (7)\n"
                + "11:00:00.040 [ERR] Loader: Weather load failed, error 126\n"
                + "11:00:00.050 [INF] Loader: DpsMeter off ([Mods] DpsMeter=0)\n"
                + "11:00:00.060 [INF] Loader: done: 20 of 21 modules loaded (0 from manifests)\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.log"), "[11:00:00.001] Nioh3EngineFix 2.0.16 (built Dec 18 2026) - native port\n[11:00:00.002] CBU: SynFlushCbvTables differ - not installed\n[11:00:00.003] PCM: installed\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.skipped.txt"), "pid=1234\nskipped, pattern not found: EngineFix P1E7 (unknown game build) ([Patches] P1E7)\n");
            File.WriteAllText(Path.Combine(lg, "Nioh3EngineFix-crash-20261218-120000.txt"), "crash");
            File.WriteAllText(Path.Combine(lg, "Nioh3EngineFix-crash-20200101-000000.txt"), "old crash");
            File.SetLastWriteTimeUtc(Path.Combine(lg, "Nioh3EngineFix-crash-20200101-000000.txt"), t0.AddHours(-3));
            bool waiting = LaunchTracker.Evaluate(lg, st, t0.AddSeconds(5)) && st.Status == "waiting";
            LaunchTracker.Tick(settings, lg, st, t0.AddSeconds(30));
            var back = LaunchTracker.Load(settings);
            string lgAct = File.ReadAllText(Path.Combine(lg, ActivityLog.LogFileName));
            Check(waiting && st.Status == "done" && st.Loaded == 20 && st.Total == 21
                && st.Summary == "Last launch: 20/21 loaded (2 failed: plugins\\Bad.dll, Weather) · 2 features skipped (P1E7, CBU) · 1 crash"
                && st.Details.Any(d => d.Contains("FAILED  Weather - load failed, error 126")) && st.Details.Any(d => d.Contains("OFF     DpsMeter"))
                && st.Details.Any(d => d.Contains("OK      ColorFilters")) && st.Details.Any(d => d.Contains("Nioh3EngineFix 2.0.16 (built Dec 18 2026)"))
                && back != null && back.Summary == st.Summary && back.ResultLogged
                && lgAct.Contains("[LAUNCH] Steam; enabled 2: Mods/Weather, Performance/EngineFix") && lgAct.Contains("[LAUNCH_RESULT] Last launch: 20/21 loaded")
                && lgAct.Contains("[LAUNCH_CRASH] Nioh3EngineFix-crash-20261218-120000.txt") && !lgAct.Contains("20200101"),
                "Last launch reads the loader log (only lines after the launch), mod log headers, *.skipped.txt and new crash files into '" + st.Summary + "'");
            Check(LaunchTracker.Short(st) == "Last launch: 20/21 loaded · 2 failed · 1 crash", "the footer shows only counts for the last launch ('" + LaunchTracker.Short(st) + "')");
            var none = LaunchTracker.Begin(settings, lg, "Nioh3.exe directly", false, new string[0], DateTime.UtcNow.AddMinutes(-5));
            LaunchTracker.Evaluate(lg, none, DateTime.UtcNow);
            Check(none.Status == "no-loader-log" && none.Summary.Contains("the mod loader did not write its log - mods did not load")
                && none.Details.Any(d => d.Contains("Nioh3Engine.log got no new lines")),
                "Last launch with no new loader lines after 4 minutes says the mod loader did not run");
            Check(LaunchTracker.Short(none) == "Last launch: mods did not load · 1 crash", "the footer says it plainly when the mod loader did not run ('" + LaunchTracker.Short(none) + "')");
            // report #304: the loader's Requires warning shows in Last launch (summary + a NEEDS detail line)
            var stReq = LaunchTracker.Begin(settings, lg, "Steam", false, new[] { "Mods/StyleMeter" }, DateTime.UtcNow.AddSeconds(-40));
            File.AppendAllText(Path.Combine(lg, "Nioh3Engine.log"),
                "12:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                + "12:00:00.010 [INF] Loader: Training off ([Mods] Training=0)\n"
                + "12:00:00.020 [INF] Loader: StyleMeter loaded + init (7)\n"
                + "12:00:00.030 [WRN] Loader: StyleMeter needs Training, which is off ([Mods] Training=0): StyleMeter does nothing this launch. Turn on Training in Mod Forge and restart\n"
                + "12:00:00.040 [INF] Loader: done: 1 of 2 modules loaded (0 from manifests)\n");
            LaunchTracker.Evaluate(lg, stReq, DateTime.UtcNow);
            Check(stReq.Unmet.SequenceEqual(new[] { "StyleMeter needs Training" }) && stReq.Summary.Contains("· StyleMeter needs Training (off) ·")
                && stReq.Details.Any(d => d.Contains("NEEDS   StyleMeter - needs Training, which is off ([Mods] Training=0) (it did nothing)"))
                && LaunchState.FromDict(stReq.ToDict()).Unmet.Count == 1,
                "Last launch shows a mod that loaded without what it Requires ('" + stReq.Summary + "')");

            // bundle: file tree with hashes (not for game package files), configs without secrets, dumps by name only, no user name
            Directory.CreateDirectory(Path.Combine(g, "Mods", "Weather"));
            File.WriteAllBytes(Path.Combine(g, "Mods", "Weather", "Weather.dll"), Encoding.ASCII.GetBytes("MZ-weather"));
            Directory.CreateDirectory(Path.Combine(g, "archive"));
            File.WriteAllBytes(Path.Combine(g, "archive", "archive_00.bin"), new byte[4096]);
            File.WriteAllBytes(Path.Combine(g, "Nioh3CrashDump.dmp"), new byte[2048]);
            File.WriteAllText(Path.Combine(g, "Mods", "Weather", "Weather.yaml"), "path: C:\\Users\\" + Environment.UserName + "\\x\nrain: 1\n");
            Directory.CreateDirectory(Path.Combine(g, "Performance", "EngineFix"));
            File.WriteAllText(Path.Combine(g, "Performance", "EngineFix", "Nioh3EngineFix.ini"), "[Report]\r\nInstallId=0123456789abcdef0123456789abcdef\r\nShareData=1\r\n");
            File.WriteAllText(Path.Combine(g, "Performance", "EngineFix", "Nioh3EngineFix-prev.log"), "[10:30:00.000] STALL: #1 no game frame for 30 s\n");  // #292
            var bundle = ReportBundleBuilder.Build(g, settings, "report text " + Environment.MachineName, 3);
            var entries = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(bundle.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) entries[e.FullName] = rd.ReadToEnd();
            string tree = entries.ContainsKey("tree.tsv") ? entries["tree.tsv"] : "";
            string weatherHash;
            using (var sha = System.Security.Cryptography.SHA256.Create()) weatherHash = BitConverter.ToString(sha.ComputeHash(Encoding.ASCII.GetBytes("MZ-weather"))).Replace("-", "").ToLowerInvariant();
            string engIni = entries.Keys.FirstOrDefault(k => k.EndsWith("Nioh3EngineFix.ini", StringComparison.OrdinalIgnoreCase));
            Check(entries.ContainsKey("manifest.txt") && entries.ContainsKey("report.txt") && entries.ContainsKey("dumps.tsv")
                && tree.Contains("Mods\\Weather\\Weather.dll\t10\t") && tree.Contains(weatherHash)
                && System.Text.RegularExpressions.Regex.IsMatch(tree, @"archive\\archive_00\.bin\t4096\t[^\t]+\t\r\n")
                && entries["dumps.tsv"].Contains("Nioh3CrashDump.dmp\t2048") && !entries.Keys.Any(k => k.EndsWith(".dmp"))
                && entries.ContainsKey("configs/Mods/Weather/Weather.yaml") && entries["configs/Mods/Weather/Weather.yaml"].Contains("rain: 1")
                && engIni != null && !entries[engIni].Contains("0123456789abcdef0123456789abcdef") && entries[engIni].Contains("ShareData=1")
                && entries.ContainsKey("logs/Nioh3EngineFix.log") && entries.Keys.Any(k => k.StartsWith("activity/"))
                && entries.Keys.Any(k => k.EndsWith("Nioh3EngineFix-prev.log", StringComparison.OrdinalIgnoreCase) && entries[k].Contains("STALL: #1"))  // #292
                && entries.Values.All(v => !ShowsName(v, Environment.UserName) && !ShowsName(v, Environment.MachineName))
                && bundle.Preview.StartsWith("Included: system + game build, 3 mods (versions), last launch") && bundle.Preview.Contains("hashed")
                && bundle.Zip.LongLength <= ReportBundleBuilder.MaxZipBytes,
                "Report bundle: whole file tree with size/date and sha256 for mod files (none for game packages), configs without secrets, logs, dump names only, scrubbed, preview line");

            // whole logs (every mod's own log + its rotated .old.log under Mods\<mod>\), logs.tsv, REPORT_INDEX.json + SUMMARY.md
            string jsDir = Path.Combine(g, "Mods", "Jumpscare");
            Directory.CreateDirectory(jsDir);
            var jsLog = new StringBuilder();
            for (int i = 0; i < 3000; i++) jsLog.Append("[10:00:").Append((i % 60).ToString("00")).Append(".000] [jumpscare][info][rush] tick ").Append(i).Append("\n");
            jsLog.Append("[10:59:00.000] [jumpscare][warn][rush] spawn failed: boss table missing (C:\\Users\\" + Environment.UserName + "\\x)\n");
            File.WriteAllText(Path.Combine(jsDir, "Nioh3Jumpscare.log"), jsLog.ToString());
            File.WriteAllText(Path.Combine(jsDir, "Nioh3Jumpscare.old.log"), "[09:00:00.000] older generation\n");
            var b2 = ReportBundleBuilder.Build(g, settings, "report text", 3, "the boss rush spawn is broken", ReportBundleBuilder.MaxZipBytes);
            var e2 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var order2 = new List<string>();
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b2.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) { e2[e.FullName] = rd.ReadToEnd(); order2.Add(e.FullName); }
            string jsZip = "logs/Mods/Jumpscare/Nioh3Jumpscare.log";
            Dictionary<string, object> idx2 = null;
            try { idx2 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.DeserializeObject(e2["REPORT_INDEX.json"]) as Dictionary<string, object>; } catch { }
            var areaTab2 = idx2 != null && idx2.ContainsKey("area_table") ? idx2["area_table"] as object[] : null;
            var modTab2 = idx2 != null && idx2.ContainsKey("mod_table") ? idx2["mod_table"] as object[] : null;
            var third2 = idx2 != null && idx2.ContainsKey("modules") ? ((Dictionary<string, object>)idx2["modules"])["third_party"] as object[] : null;
            Check(order2.Count > 2 && order2[0] == "SUMMARY.md" && order2[1] == "REPORT_INDEX.json" && idx2 != null && Convert.ToInt32(idx2["schema"]) == 1
                && !idx2.ContainsKey("areas_ranked")
                && areaTab2 != null && areaTab2.Cast<Dictionary<string, object>>().Any(r => Convert.ToString(r["area"]) == "rush" && Convert.ToInt32(r["warnings"]) >= 1)
                && modTab2 != null && modTab2.Cast<Dictionary<string, object>>().Any(r => Convert.ToString(r["mod"]).Equals("jumpscare", StringComparison.OrdinalIgnoreCase) && Convert.ToInt32(r["warnings"]) >= 1)
                && third2 != null && third2.Cast<object>().Any(x => Convert.ToString(x) == "Mods/Weather/Weather.dll")
                && e2.ContainsKey(jsZip) && e2[jsZip].Length > 100000 && !e2[jsZip].Contains("bytes cut") && e2[jsZip].Contains("tick 0\n") && e2[jsZip].Contains("spawn failed")
                && e2.ContainsKey("logs/Mods/Jumpscare/Nioh3Jumpscare.old.log")
                && e2["logs.tsv"].StartsWith("path\tsize\tmodified_utc\tincluded_bytes\ttrimmed_bytes")
                && System.Text.RegularExpressions.Regex.IsMatch(e2["logs.tsv"], "(?m)^" + System.Text.RegularExpressions.Regex.Escape(jsZip) + "\t(\\d+)\t[^\t]+\t\\1\t0\r?$")
                && e2["SUMMARY.md"].Contains("\n| rush | ") && e2["SUMMARY.md"].Contains("## Counts by mod") && e2["REPORT_INDEX.json"].Contains("\"" + jsZip + ":3001\"") && !b2.Cut && b2.TrimmedLogs == 0
                && !ShowsName(e2["REPORT_INDEX.json"], Environment.UserName) && !ShowsName(e2["SUMMARY.md"], Environment.UserName),
                "Report bundle: every mod log whole (Mods\\Jumpscare\\Nioh3Jumpscare.log + .old.log), logs.tsv, SUMMARY.md + REPORT_INDEX.json first, counts by area/mod, third-party modules from the file tree, no user name");
            // over the upload limit: the big log is cut to head + tail and that is said in logs.tsv, the index and the summary
            var rnd = new Random(7);
            var big = new StringBuilder();
            while (big.Length < 4 * 1024 * 1024) { big.Append("[11:00:00.000] FileLinger: "); for (int i = 0; i < 24; i++) big.Append(rnd.Next().ToString("x8")); big.Append('\n'); }
            File.WriteAllText(Path.Combine(g, "Nioh3Big.log"), big.ToString());
            long cap = 2300L * 1024;
            var b3 = ReportBundleBuilder.Build(g, settings, "report text", 3, "", cap);
            var e3 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b3.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) e3[e.FullName] = rd.ReadToEnd();
            var bigRow = e3.ContainsKey("logs.tsv") ? e3["logs.tsv"].Split('\n').FirstOrDefault(l => l.StartsWith("logs/Nioh3Big.log\t")) : null;
            string[] bigCols = bigRow != null ? bigRow.TrimEnd('\r').Split('\t') : new string[0];
            Check(b3.Cut && b3.Zip.LongLength <= cap && b3.TrimmedLogs >= 1 && e3.ContainsKey("logs/Nioh3Big.log") && e3["logs/Nioh3Big.log"].Contains("bytes cut to fit the 10 MB upload limit")
                && bigCols.Length == 5 && long.Parse(bigCols[4]) > 0 && long.Parse(bigCols[3]) == 256 * 1024 + 2 * 1024 * 1024
                && e3.ContainsKey("REPORT_INDEX.json") && e3["REPORT_INDEX.json"].Contains("\"logs/Nioh3Big.log\"") && e3["REPORT_INDEX.json"].Contains("\"any\": true")
                && e3["SUMMARY.md"].Contains("TRIMMED to fit the upload limit: logs/Nioh3Big.log") && e3[jsZip].Contains("tick 0\n") && !e3[jsZip].Contains("bytes cut")
                && b3.Preview.Contains("cut to fit the 10 MB upload limit") && e3["manifest.txt"].Contains("cut to the first 256 KB + last 2048 KB"),
                "Report bundle over the upload limit: only the big log is cut (head 256 KB + tail 2 MB), listed in logs.tsv, REPORT_INDEX.json trimmed and SUMMARY.md; small logs stay whole");
            if (!b3.Cut || b3.Zip.LongLength > cap || !e3.ContainsKey("SUMMARY.md"))
                Note("  big-log bundle: cut=" + b3.Cut + " zip=" + b3.Zip.LongLength + " trimmed=" + b3.TrimmedLogs + " row=" + bigRow + " entries=" + string.Join(",", e3.Keys.Take(12).ToArray()));
            File.Delete(Path.Combine(g, "Nioh3Big.log"));

            // 2.0.28: Nioh3PlayerLog.txt (+ .txt.old) always rides along, only its newest part, its lines tagged [playerlog]
            {
                var pl = new StringBuilder();
                for (int i = 0; pl.Length < 3 * 1024 * 1024; i++)
                    pl.Append("12:").Append((i / 60 % 60).ToString("00")).Append(':').Append((i % 60).ToString("00")).Append(".000  +").Append((i * 1000).ToString().PadRight(7)).Append(" PAD  down A  | 61 fps 16.4 ms\n");
                pl.Append("12:59:59.000  +1       LOG  the newest line\n");
                File.WriteAllText(Path.Combine(g, "Nioh3PlayerLog.txt"), pl.ToString());
                File.WriteAllText(Path.Combine(g, "Nioh3PlayerLog.txt.old"), "11:00:00.000  +0       HITSTOP  start  act 0x61D7  speed 0.30  | fps 80\n");
                var b4 = ReportBundleBuilder.Build(g, settings, "report text", 3);
                var e4 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b4.Zip)))
                    foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) e4[e.FullName] = rd.ReadToEnd();
                string plZip = "logs/Nioh3PlayerLog.txt", plOld = "logs/Nioh3PlayerLog.txt.old";
                Dictionary<string, object> idx4 = null;
                try { idx4 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.DeserializeObject(e4["REPORT_INDEX.json"]) as Dictionary<string, object>; } catch { }
                var files4 = idx4 != null && idx4.ContainsKey("files") ? ((object[])idx4["files"]).Cast<Dictionary<string, object>>().ToList() : new List<Dictionary<string, object>>();
                var plRow = e4.ContainsKey("logs.tsv") ? e4["logs.tsv"].Split('\n').FirstOrDefault(l => l.StartsWith(plZip + "\t")) : null;
                string[] plCols = plRow != null ? plRow.TrimEnd('\r').Split('\t') : new string[0];
                Check(e4.ContainsKey(plZip) && e4[plZip].StartsWith("...(") && e4[plZip].TrimEnd().EndsWith("LOG  the newest line")
                    && Encoding.UTF8.GetByteCount(e4[plZip]) <= 2048 * 1024 + 400
                    && e4.ContainsKey(plOld) && e4[plOld].Contains("HITSTOP  start")
                    && plCols.Length == 5 && long.Parse(plCols[3]) + long.Parse(plCols[4]) == long.Parse(plCols[1]) && long.Parse(plCols[4]) > 0
                    && files4.Count(f => Convert.ToString(f["path"]).Contains("Nioh3PlayerLog.txt") && Convert.ToString(f["mod"]) == "playerlog") == 2
                    && files4.Where(f => Convert.ToString(f["path"]).Contains("Nioh3PlayerLog.txt")).All(f => Convert.ToInt32(f["errors"]) + Convert.ToInt32(f["warnings"]) == 0)
                    && e4["manifest.txt"].Contains("Nioh3PlayerLog.txt (+ .old)") && !b4.Cut && b4.TrimmedLogs == 0 && e4[jsZip].Contains("tick 0\n")
                    && b4.Zip.LongLength <= ReportBundleBuilder.MaxZipBytes,
                    "Report bundle: Nioh3PlayerLog.txt + .txt.old (game root) always included, newest 2 MB only from a whole line, logs.tsv, index mod 'playerlog', other logs stay whole");
                if (!e4.ContainsKey(plZip)) Note("  player-log bundle entries: " + string.Join(",", e4.Keys.Take(20).ToArray()));
                File.Delete(Path.Combine(g, "Nioh3PlayerLog.txt"));
                File.Delete(Path.Combine(g, "Nioh3PlayerLog.txt.old"));
            }

            // send with a site that takes attachments: report json, then the zip in parts with token + sha headers
            var site = new MockReportSite();
            string ini = Path.Combine(g, "Mods", "Tools", "Reports", "Nioh3Reports.ini");
            Directory.CreateDirectory(Path.GetDirectoryName(ini));
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\n");
            site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"stored\":1,\"ref\":\"#900\",\"attach\":{\"url\":\"/api/report-attach\",\"token\":\"#900.1.abc\",\"max_bytes\":10485760,\"part_bytes\":65536}}"));
            for (int i = 0; i < 200; i++) site.Replies.Enqueue(Tuple.Create(200, "{\"ok\":true}"));
            var origin = new ReportSender.Origin { Window = "Report a problem window", Button = "header Report issue button", Settings = settings };
            var sent = ReportSender.Send(g, lib, null, "Something else", "game froze", "", null, true, origin, "Included: test preview");
            site.L.Stop();
            var parts = site.Got.Skip(1).ToList();
            var rawParts = site.Raw.Skip(1).ToList();
            byte[] joined = rawParts.SelectMany(x => x).ToArray();
            var body0 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 22 }.DeserializeObject(site.Got[0].Item3) as Dictionary<string, object>;
            string snap = body0 != null ? Convert.ToString(body0["snapshot"]) : "";
            Check(sent.Ok && sent.BundleSent && sent.Status.StartsWith("Sent. Thank you! Reference #900 (+ logs bundle ") && parts.Count >= 1
                && parts.All(x => x.Item1.StartsWith("POST /api/report-attach ") && x.Item2["X-Attach-Token"] == "#900.1.abc" && x.Item2["X-Attach-Part"].EndsWith("/" + parts.Count)
                    && x.Item2["X-Nioh3-Install"] == site.Got[0].Item2["X-Nioh3-Install"] && x.Item2["Content-Type"] == "application/zip")
                && rawParts.All(x => x.Length <= 65536) && joined.Length == sent.BundleBytes && joined.Length > 4 && joined[0] == (byte)'P' && joined[1] == (byte)'K',
                "Report uploads the logs bundle in parts to /api/report-attach with the token, part and sha256 headers (" + parts.Count + " parts)");
            Check(snap.Contains("Source: Mod Forge Windows - Report a problem window (header Report issue button)") && snap.Contains("Game build: Nioh3.exe")
                && snap.Contains("Folder layout: layout 2") && snap.Contains("-- included (what the player saw before sending) --\r\nIncluded: test preview")
                && snap.Contains("-- last launch --") && snap.Contains("-- clash / loader state --") && snap.Contains("-- last import attempts (UTC) --")
                && snap.Contains("[IMPORT_REJECT] inside-mod") && snap.Contains("[REPORT_SEND_START] Report a problem window (header Report issue button)")
                && snap.Contains("-- Mod Forge crash logs") && snap.StartsWith(ReportSender.SummaryHeader + "\r\n# Report summary")
                && snap.Contains("\r\n\r\nNioh 3 Mod Forge report\r\n"),
                "Report text opens with the bundle's SUMMARY.md, says where it was filed from and carries build, layout, last launch, clash/loader state, import attempts and the report's own filing");
        }

        // nioh3modmanifest.json features (one option folder per feature) + .g1ts streaming textures + skip notices
        static void SkinFeatureChecks(string temp) {
            string g = Path.Combine(temp, "FeatureGame");
            string pkg = Path.Combine(g, "package");
            Directory.CreateDirectory(pkg);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdb"), BuildFakeRdb(new[] {
                Tuple.Create(0x64777ECBu, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x2273EB58u, 0xAD57EBBAu, 20u, (ushort)0),
                Tuple.Create(0x0E05A298u, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x455E11A6u, 0xAD57EBBAu, 20u, (ushort)0),
                Tuple.Create(0x11111111u, 0x563BDEF1u, 20u, (ushort)0) }));
            string manifest = "{\"mod_manager_version\":\"1.0\",\"mod_name\":\"YoRHa Unofficial Ceremonial Attire\",\"common_files_dir\":\"common\","
                + "\"features\":[{\"name\":\"With Shoes?\",\"directory\":\"shoes\",\"optional\":false},{\"name\":\"Cape\",\"directory\":\"cape\",\"optional\":true}]}";
            string zip = Path.Combine(temp, "yorha-test.zip");
            WriteZip(zip, new[] {
                    "YoRHa/nioh3modmanifest.json", "YoRHa/create.bat", "YoRHa/common/0x64777ECB.g1m", "YoRHa/common/0x2273EB58.g1ts", "YoRHa/common/0x22222222.xyz",
                    "YoRHa/shoes/no_shoes/0x0E05A298.g1m", "YoRHa/shoes/READ_MOD_DESCRIPTION/0x0E05A298.g1m", "YoRHa/shoes/READ_MOD_DESCRIPTION/0x455E11A6.g1ts",
                    "YoRHa/cape/long/0x11111111.g1m", "YoRHa/stray/0x33333333.g1m" },
                new[] { Encoding.UTF8.GetBytes(manifest), Encoding.ASCII.GetBytes("@echo off"), Encoding.ASCII.GetBytes("PAYLOAD_BODY"), Encoding.ASCII.GetBytes("PAYLOAD_TEX_STREAM"),
                    Encoding.ASCII.GetBytes("?"), Encoding.ASCII.GetBytes("PAYLOAD_BAREFOOT"), Encoding.ASCII.GetBytes("PAYLOAD_SHOES"), Encoding.ASCII.GetBytes("PAYLOAD_SHOE_TEX"),
                    Encoding.ASCII.GetBytes("PAYLOAD_CAPE"), Encoding.ASCII.GetBytes("PAYLOAD_STRAY") });
            var lib = new Library(g);
            Check(lib.LooksLikeSkinPack(zip), "A features-only outfit (nested folder, .g1ts textures) is recognized as a skin pack");
            var res = lib.ImportSkinPack(zip);
            var rec = RdbSkins.LoadSkin(g, res.Slug);
            Check(rec != null && rec.Features.Count == 2 && rec.Features[0].Options.SequenceEqual(new[] { "no_shoes", "READ_MOD_DESCRIPTION" })
                && rec.Features[0].Choice == "no_shoes" && rec.Features[1].Optional && rec.Features[1].Choice == "long",
                "Manifest features become per-skin choices (sorted option folders, first one picked by default)");
            Check(rec.AssetHashes.OrderBy(h => h).SequenceEqual(new[] { 0x0E05A298u, 0x11111111u, 0x2273EB58u, 0x64777ECBu }),
                "Only common_files_dir + one option per feature are used (.g1ts included, the other option and stray folders left out)");
            Check(res.Message.Contains("stray/0x33333333.g1m") && res.Message.Contains("0x22222222.xyz") && !res.Message.Contains("create.bat"),
                "Import notice lists files left out (outside the manifest folders, unknown asset types) instead of dropping them silently");

            lib.Toggle(lib.Read().First(m => m.Name == res.ModName));
            Func<string> fdataText = () => string.Join("|", Directory.GetFiles(pkg, "0x*.fdata").Select(f => Encoding.ASCII.GetString(File.ReadAllBytes(f))).ToArray());
            string baked = fdataText();
            Check(baked.Contains("PAYLOAD_BAREFOOT") && !baked.Contains("PAYLOAD_SHOES") && baked.Contains("PAYLOAD_TEX_STREAM") && baked.Contains("PAYLOAD_CAPE") && !baked.Contains("PAYLOAD_STRAY"),
                "Enabled outfit bakes common files (incl. .g1ts) + the chosen options only");

            RdbSkins.SetFeatureChoice(g, res.Slug, 0, "READ_MOD_DESCRIPTION");
            RdbSkins.SetFeatureChoice(g, res.Slug, 1, "");
            baked = fdataText();
            rec = RdbSkins.LoadSkin(g, res.Slug);
            Check(baked.Contains("PAYLOAD_SHOES") && baked.Contains("PAYLOAD_SHOE_TEX") && !baked.Contains("PAYLOAD_BAREFOOT") && !baked.Contains("PAYLOAD_CAPE")
                && rec.Features[0].Choice == "READ_MOD_DESCRIPTION" && rec.Features[1].Choice == "" && rec.AssetCount == 4,
                "Changing an option re-bakes the enabled outfit (other shoe model + its textures in, optional cape set to None)");
            bool refused = false;
            try { RdbSkins.SetFeatureChoice(g, res.Slug, 0, ""); } catch (IOException) { refused = true; }
            bool refused2 = false;
            try { RdbSkins.SetFeatureChoice(g, res.Slug, 0, "..\\..\\x"); } catch (IOException) { refused2 = true; }
            Check(refused && refused2 && RdbSkins.LoadSkin(g, res.Slug).Features[0].Choice == "READ_MOD_DESCRIPTION",
                "A required feature cannot be set to None, and only listed option folders are accepted");
            lib.Toggle(lib.Read().First(m => m.Name == res.ModName));
            Check(Directory.GetFiles(pkg, "0x*.fdata").Length == 0, "Turning the featured outfit Off removes its baked files");
        }

        static void WriteZipDated(string path, string[] names, byte[][] payloads, DateTime when) {
            using (var stream = File.Create(path))
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Create)) {
                for (int i = 0; i < names.Length; i++) {
                    var entry = zip.CreateEntry(names[i]);
                    entry.LastWriteTime = new DateTimeOffset(when, TimeSpan.Zero);
                    using (var output = entry.Open()) output.Write(payloads[i], 0, payloads[i].Length);
                }
            }
        }

        // archive_NN.bin (entries zlib-chunked like the game's) + lfm_order_NN.bin
        static void WriteFakeLfm(string adir, int nn, string[] paths, byte[][] datas) {
            var blobs = new List<byte[]>();
            foreach (var d in datas) {
                var ms = new MemoryStream();
                for (int p = 0; p < d.Length; p += 0x4000) {
                    int len = Math.Min(0x4000, d.Length - p);
                    var z = new MemoryStream();
                    z.WriteByte(0x78); z.WriteByte(0x9C);
                    using (var ds = new DeflateStream(z, CompressionLevel.Optimal, true)) ds.Write(d, p, len);
                    z.Write(new byte[4], 0, 4);   // adler (not checked by the reader)
                    byte[] zb = z.ToArray();
                    ms.Write(BitConverter.GetBytes(0x8000u | (uint)zb.Length), 0, 4);
                    ms.Write(zb, 0, zb.Length);
                    while (ms.Length % 16 != 0) ms.WriteByte(0);
                }
                blobs.Add(ms.ToArray());
            }
            var arc = new MemoryStream();
            var w = new BinaryWriter(arc);
            w.Write(Encoding.ASCII.GetBytes("LFMB")); w.Write(0u); w.Write((uint)paths.Length); w.Write(0u); w.Write(0UL); w.Write(0x1000UL);
            long off = 0x1000;
            for (int i = 0; i < paths.Length; i++) {
                w.Write((ulong)off); w.Write((ulong)datas[i].Length); w.Write((ulong)blobs[i].Length); w.Write(1u); w.Write(0u);
                off += (blobs[i].Length + 0xFFF) & ~0xFFF;
            }
            for (int i = 0; i < paths.Length; i++) {
                while (arc.Length % 0x1000 != 0) arc.WriteByte(0);
                arc.Write(blobs[i], 0, blobs[i].Length);
            }
            File.WriteAllBytes(Path.Combine(adir, "archive_" + nn.ToString("00") + ".bin"), arc.ToArray());
            var o = new MemoryStream();
            var ow = new BinaryWriter(o);
            byte[] dirs = Encoding.ASCII.GetBytes("archive\0");
            int toff = 0x28, dirOff = toff + 12 * paths.Length, pathOff = dirOff + dirs.Length;
            ow.Write(Encoding.ASCII.GetBytes("LFMO")); ow.Write(1u); ow.Write((uint)paths.Length); ow.Write(0x20u); ow.Write((uint)toff); ow.Write((uint)dirOff); ow.Write((uint)pathOff); ow.Write(0u);
            ow.Write(0u); ow.Write((uint)dirOff);
            int so = pathOff;
            for (int i = 0; i < paths.Length; i++) { ow.Write(0u); ow.Write((uint)i); ow.Write((uint)so); so += paths[i].Length + 1; }
            ow.Write(dirs);
            foreach (var p in paths) ow.Write(Encoding.ASCII.GetBytes(p + "\0"));
            File.WriteAllBytes(Path.Combine(adir, "lfm_order_" + nn.ToString("00") + ".bin"), o.ToArray());
        }

        static void WriteZip(string path, string[] names, byte[][] payloads) {
            using (var stream = File.Create(path))
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Create)) {
                for (int i = 0; i < names.Length; i++) {
                    var entry = zip.CreateEntry(names[i]);
                    using (var output = entry.Open()) output.Write(payloads[i], 0, payloads[i].Length);
                }
            }
        }

        static string Hash(string path) {
            using (var sha = SHA256.Create())
            using (var stream = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
        }

        static string HashBytes(byte[] data) {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "");
        }
    }
}
