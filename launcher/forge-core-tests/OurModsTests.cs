using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace Shrine {
    // Our own mods in the list: packs, features, needs, combos, old copies; and mods that do not fit the game version.
    static partial class Verify {
        static void ScenarioBCoexistenceTests(string temp) {
            Parts(temp, PreinstalledCancelTests, TwoCancelModsTests, SteamCommandTests, DeleteModTests, GraphicsDropTests, CancelAtStartTests, OurPackTests, RequiresTests,
                ComboTests, FreezeReportTests, GameVersionTests, OldCopyTests,
                BodyMaskChecks, SkinFeatureChecks, ReportChecks, ForgeReportChecks, ReportNameChecks, ReportSecretChecks, ReportFactChecks, ReportCountChecks, ReportSystemChecks, ReportTooBigChecks);
        }

        static void PreinstalledCancelTests(string temp) {
            // Scenario B: User ALREADY installed Cancel Mod (dinput8.dll + cancel.ini) BEFORE Engine Fix
            string dir = Path.Combine(temp, "scenario-b-cancel-first");
            Directory.CreateDirectory(dir);
            File.WriteAllBytes(Path.Combine(dir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            byte[] cancelProxy = Encoding.ASCII.GetBytes("NIOH3-CANCEL-MOD-STANDALONE-PROXY");
            File.WriteAllBytes(Path.Combine(dir, "dinput8.dll"), cancelProxy);
            File.WriteAllText(Path.Combine(dir, "cancel.ini"), "[cancel]\r\ndodge=1\r\nmist=1\r\n; hotkey_vk=118\r\n", new UTF8Encoding(false));
            var game = new FakeGame(temp, "scenario-b-cancel-first");
            game.Put("Nioh3Engine.asi", "ENGINE");
            game.Module("EngineFix");
            game.Module("Training");
            game.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=118\r\n");

            // 1. ClashReport.Read & HealthCheck BOTH catch non-UAL Cancel Mod dinput8.dll blocking .asi mods!
            var clashes = ClashReport.Read(dir);
            Check(() => clashes.Any(c => c.Left == "dinput8.dll" && c.Why.Contains("Cancel Mod")),
                "Scenario B: ClashReport flags standalone Cancel Mod dinput8.dll blocking .asi mods");
            var lib = new Library(dir);
            var healthBefore = DiagnosticsBundle.RunHealthCheck(dir, lib, null);
            Check(() => healthBefore.Items.Any(i => i.Severity == HealthSeverity.Error && i.Title.Contains("not Ultimate ASI Loader")),
                "Scenario B: HealthCheck flags non-UAL dinput8.dll as Error");

            // 2. Installing/updating Engine Fix ZIP (with UAL dinput8.dll) auto-preserves Cancel Mod as cancel.asi!
            string efZip = Path.Combine(temp, "enginefix-update.zip");
            byte[] ualBytes = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-v4.68");
            WriteZip(efZip,
                new[] { "dinput8.dll", "Nioh3Engine.asi", "Performance/EngineFix/Nioh3EngineFix.dll" },
                new[] { ualBytes, Encoding.ASCII.GetBytes("ENGINE-NEW"), Encoding.ASCII.GetBytes("EF-NEW") });
            var res = UpdateChecker.ApplyModZipUpdate(dir, efZip, "1.9.25");
            Check(() => File.Exists(Path.Combine(dir, "cancel.asi"))
                && File.ReadAllBytes(Path.Combine(dir, "cancel.asi")).SequenceEqual(cancelProxy)
                && File.ReadAllBytes(Path.Combine(dir, "dinput8.dll")).SequenceEqual(ualBytes)
                && File.ReadAllText(Path.Combine(dir, "cancel.ini")).Contains("dodge=1")
                && res.Message.Contains("cancel.asi"),
                "Scenario B: ApplyModZipUpdate preserves pre-installed Cancel Mod dinput8.dll as cancel.asi while installing UAL");

            // 3. After auto-preservation: 0 loader clashes, HealthCheck OK, and F7 keybind conflict auto-resolves cleanly!
            var clashesAfter = ClashReport.Read(dir);
            Check(() => clashesAfter.Count == 0,
                "Scenario B: 0 DLL/loader clashes remain after preserving Cancel Mod as cancel.asi");
            var kb = new KeybindStore(dir);
            kb.Reload(lib, new SettingsStore(dir));
            Check(() => kb.Conflicts.Any(c => c.DisplayKey == "F7"),
                "Scenario B: F7 conflict detected between Training and preserved cancel.asi");
            var resolved = kb.AutoResolveConflicts();
            Check(() => resolved.RemainingConflicts == 0 && resolved.ResolvedCount >= 1
                && File.ReadAllText(Path.Combine(dir, "cancel.ini")).Contains("hotkey_vk="),
                "Scenario B: F7 conflict auto-resolves cleanly and persists to cancel.ini");
        }

        // Combat Flow (with Cancel) and the other Cancel mod do the same: said while both are on, and nobody's file is touched.
        static void TwoCancelModsTests(string temp) {
            var game = new FakeGame(temp, "two-cancel-mods");
            game.Put("Nioh3Engine.asi", "ENGINE");
            game.Put("cancel.asi", "THEIRS");
            Func<List<Clash>> found = () => ClashReport.Read(game.Dir).Where(c => c.Left == "Combat Flow").ToList();
            Check(() => found().Count == 0, "Two Cancel mods: only the other one is there, nothing to say");
            game.Module("CombatFlow");
            Check(() => found().Count == 1 && found()[0].Right == "cancel.asi" && found()[0].Why.Contains("Turn one of them off"), "Two Cancel mods: both on is said");
            game.Put("Nioh3Engine.ini", "[Mods]\r\nCombatFlow=0\r\n");
            Check(() => found().Count == 0, "Two Cancel mods: ours is off, nothing to say");
            game.Put("Nioh3Engine.ini", "[Mods]\r\nCombatFlow=1\r\n");
            File.Move(game.At("cancel.asi"), game.At("cancel.asi.shrine-off"));
            Check(() => found().Count == 0 && game.Get("cancel.asi.shrine-off") == "THEIRS", "Two Cancel mods: the other one is off, nothing to say");
        }

        static void SteamCommandTests(string temp) {
            // 4. LaunchGuard Steam wrapper helper tests
            string dir = new FakeGame(temp, "steam-command").Dir;
            string opt = LaunchGuard.BuildSteamLaunchOption(Path.Combine(dir, "Nioh3ModForge.exe"));
            Check(() => opt.Contains("--launch-game -- %command%") && opt.StartsWith("\""),
                "LaunchGuard builds valid quoted Steam Launch Options string");
            string[] extracted = LaunchGuard.ExtractPassthroughCommand(new[] { "--launch-game", "--", Path.Combine(dir, "Nioh3.exe"), "-dx12" });
            Check(() => extracted.Length == 2 && extracted[0].EndsWith("Nioh3.exe") && extracted[1] == "-dx12",
                "LaunchGuard extracts passthrough %command% cleanly");
            Check(() => string.Equals(LaunchGuard.ResolveGameRoot(null, null, extracted), Path.GetFullPath(dir), StringComparison.OrdinalIgnoreCase),
                "LaunchGuard resolves game root directly from Steam %command%");
            string multiZipJson = "{\"tag_name\":\"v2.2.0\",\"html_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/tag/v2.2.0\",\"assets\":["
                + "{\"name\":\"Nioh3-2.2.0-combined.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-combined.zip\"},"
                + "{\"name\":\"Nioh3-2.2.0-linux.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-linux.zip\"},"
                + "{\"name\":\"Nioh3-2.2.0-full-install.zip\",\"browser_download_url\":\"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.2.0/Nioh3-2.2.0-full-install.zip\"}]}";
            var parsedZips = UpdateChecker.ParseReleaseJson("1.9.26", multiZipJson);
            Check(() => parsedZips != null && parsedZips.ModZipAssetUrl.EndsWith("Nioh3-2.2.0-full-install.zip"),
                "ParseReleaseJson prioritizes *-full-install.zip over combined/linux zips");
            var renamedZip = UpdateChecker.ParseReleaseJson("2.0.30", multiZipJson.Replace("full-install", "manual-setup"));
            Check(() => renamedZip != null && renamedZip.ModZipAssetUrl.EndsWith("Nioh3-2.2.0-manual-setup.zip"),
                "ParseReleaseJson takes *-manual-setup.zip, the name after 2.0.30");
        }

        static void DeleteModTests(string temp) {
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
            Check(() => remA.Contains("Alpha.asi") && !File.Exists(Path.Combine(delDir, "Alpha.asi"))
                && File.Exists(Path.Combine(delDir, "Alpha.ini")),
                "Library.Delete removes active .asi and preserves companion .ini by default");

            var betaMod = dlib.Read().First(m => m.Name == "Beta.asi");
            var remB = dlib.Delete(betaMod, true);
            Check(() => !File.Exists(Path.Combine(delDir, "Beta.asi.shrine-off")) && !File.Exists(Path.Combine(delDir, "Beta.ini")),
                "Library.Delete removes parked .asi and companion .ini when deleteConfig=true");

            var plugMod = dlib.Read().First(m => m.Name == "plugins/PlugA.dll");
            dlib.Delete(plugMod, false);
            Check(() => !File.Exists(Path.Combine(delDir, "plugins", "PlugA.dll")),
                "Library.Delete removes plugins/*.dll cleanly");

            var l2Mod = dlib.Read().First(m => m.Name == "Mods/TestModule");
            dlib.Delete(l2Mod, false);
            Check(() => !Directory.Exists(Path.Combine(delDir, "Mods", "TestModule")),
                "Library.Delete removes Layout-2 module folder cleanly");

            string trials = Path.Combine(delDir, "Mods", "ComboTrials", "trials");  // the player's recorded combos stay
            Directory.CreateDirectory(trials); Directory.CreateDirectory(Path.Combine(delDir, "Mods", "ComboTrials", "other"));
            File.WriteAllBytes(Path.Combine(delDir, "Mods", "ComboTrials", "Nioh3ComboTrials.dll"), Encoding.ASCII.GetBytes("MOD"));
            File.WriteAllText(Path.Combine(trials, "Sword 1.txt"), "format = 1");
            dlib.Delete(dlib.Read().First(m => m.Name == "Mods/ComboTrials"), false);
            Check(() => File.ReadAllText(Path.Combine(trials, "Sword 1.txt")) == "format = 1" && Directory.GetFileSystemEntries(Path.Combine(delDir, "Mods", "ComboTrials")).Length == 1 && !dlib.Read().Any(m => m.Name == "Mods/ComboTrials"),
                "Library.Delete keeps the trials folder of Combo Trials");
        }

        static void GraphicsDropTests(string temp) {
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
            Check(() => glib.LooksLikeGraphicsOverlayPack(rsPack) && glib.LooksLikeGraphicsOverlayPack(optiPack),
                "Library recognizes dropped ReShade and OptiScaler overlay folders");
            glib.ImportGraphicsOverlayPack(rsPack, true);
            Check(() => File.Exists(Path.Combine(gfxGame, "dxgi.dll")) && File.Exists(Path.Combine(gfxGame, "ReShade.ini")),
                "Dropping ReShade installs dxgi.dll + ReShade.ini cleanly");
            string optiNote = glib.ImportGraphicsOverlayPack(optiPack, true);
            Check(() => File.Exists(Path.Combine(gfxGame, "ReShade64.dll"))
                && Encoding.ASCII.GetString(File.ReadAllBytes(Path.Combine(gfxGame, "dxgi.dll"))).Contains("OptiScaler")
                && File.Exists(Path.Combine(gfxGame, "OptiScaler.ini"))
                && optiNote.Contains("ReShade64.dll"),
                "Dropping OptiScaler over ReShade auto-chains ReShade -> ReShade64.dll so both coexist");
            var gfxMods = glib.Read();
            Check(() => gfxMods.Any(m => m.IsOverlay && m.DisplayName == "OptiScaler" && m.Name == "dxgi.dll")
                && gfxMods.Any(m => m.IsOverlay && m.DisplayName == "ReShade" && m.Name == "ReShade64.dll"),
                "Library.Read surfaces OptiScaler and ReShade as toggleable overlay cards");
            var gfxCats = Arrangement.Read(gfxGame, gfxMods);
            var overlayCat = gfxCats.FirstOrDefault(c => c.Name == Arrangement.DefaultOverlays);
            Check(() => overlayCat != null && overlayCat.Mods.Contains("dxgi.dll") && overlayCat.Mods.Contains("ReShade64.dll"),
                "Arrangement automatically places ReShade and OptiScaler under Graphics & Overlays");
            var optiCard = gfxMods.First(m => m.Name == "dxgi.dll");
            glib.Toggle(optiCard);
            Check(() => File.Exists(Path.Combine(gfxGame, "dxgi.dll.shrine-off")) && !File.Exists(Path.Combine(gfxGame, "dxgi.dll")),
                "Toggling OptiScaler overlay parks dxgi.dll cleanly as dxgi.dll.shrine-off");
        }

        static void CancelAtStartTests(string temp) {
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
            Check(() => impMsg.Contains("cancel.asi") && impMsg.Contains("enabled_at_start=0") && impMsg.Contains("F7"),
                "ImportProxyModPack notes that cancel.ini starts disarmed in-game (F7)");
            var cancelMod = clib.Read().First(m => m.Name.Equals("cancel.asi", StringComparison.OrdinalIgnoreCase));
            clib.Toggle(cancelMod); // enable cancel.asi
            cancelMod = clib.Read().First(m => m.Name.Equals("cancel.asi", StringComparison.OrdinalIgnoreCase));
            var disInfo = clib.ReadDisarmedAtStart(cancelMod);
            Check(() => disInfo != null && disInfo.IniName == "cancel.ini" && disInfo.HotkeyLabel == "F7",
                "ReadDisarmedAtStart detects commented enabled_at_start=0 with F7 default");
            var hcBefore = DiagnosticsBundle.RunHealthCheck(cancelGame, clib, null);
            Check(() => hcBefore.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.Contains("starts disarmed")),
                "HealthCheck warns when enabled cancel.asi starts disarmed in-game");
            Library.EnableModAtStart(cancelGame, disInfo.IniPath, disInfo.Section);
            Check(() => clib.ReadDisarmedAtStart(cancelMod) == null
                && File.ReadAllText(Path.Combine(cancelGame, "cancel.ini")).Contains("enabled_at_start=1"),
                "EnableModAtStart writes enabled_at_start=1 atomically and clears disarmed warning");
            var hcAfter = DiagnosticsBundle.RunHealthCheck(cancelGame, clib, null);
            Check(() => !hcAfter.Items.Any(i => i.Title.Contains("starts disarmed")),
                "HealthCheck clears disarmed warning once enabled_at_start=1 is set");
        }

        static void OurPackTests(string temp) {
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
            foreach (string sm in new[] { "Weather", "ColorFilters", "BossRush", "Training", "SoulCores", "StyleMeter", "ArtsProficiency", "Carnage", "BossInsert" }) {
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
            new FakeGame(temp, "modpack-l2-game").Menu("[Menu]\r\nKey = F10\r\n");
            var plib = new Library(packGame);
            var pmods = plib.Read();
            Check(() => !pmods.Any(m => m.Name.Equals("Nioh3Engine.asi", StringComparison.OrdinalIgnoreCase)),
                "Layout-2 hides Nioh3Engine.asi root host loader from mod list");
            Check(() => !pmods.Any(m => m.ModuleKey == "DarkRealm" || m.ModuleKey == "TokoyamiWatch" || m.ModuleKey == "PlayerLog" || m.ModuleKey == "Tools"),
                "Layout-2 hides the retired DarkRealm leftover and the Tokoyami Watch / Player Log tools (Mods\\Tools) from the mod list");
            Check(() => pmods.Count(m => m.ModuleKey == "ArtsProficiency") == 1
                && pmods.Count(m => m.ModuleKey == "Carnage") == 1 && pmods.Count(m => m.ModuleKey == "BossInsert") == 1,
                "2.0.28: Arts Proficiency, Carnage Select and Boss Insert each have exactly one card of their own");
            Check(() => !pmods.Any(m => m.Name.Equals("UI/Menu", StringComparison.OrdinalIgnoreCase)),
                "Layout-2 hides stale unmanifested UI/Menu DLL from mod list");
            var brMod = pmods.FirstOrDefault(m => m.ModuleKey == "BossRush");
            var wxMod = pmods.FirstOrDefault(m => m.ModuleKey == "Weather");
            Check(() => brMod != null && brMod.DisplayName == "Boss Rush" && !string.IsNullOrWhiteSpace(brMod.Description)
                && wxMod != null && wxMod.DisplayName == "Weather & Time of Day" && wxMod.SubPackId == "subpack:qol" && wxMod.SubPackName == "QoL & Visuals",
                "Built-in Layout-2 modules get human-readable display names, descriptions, and nested QoL/HUD/Combat sub-packs");
            Check(() => Names.HumanizeModulePath("Mods/CustomComboMod") == "Custom Combo Mod",
                "HumanizeModulePath converts manifest-less Mods/<CamelCase> keys into clean titles");
            var perfPack = pmods.Where(m => m.PackId == "pack:engine-fix").ToList();
            var sidePack = pmods.Where(m => m.PackId == "pack:side-mods").ToList();
            Check(() => perfPack.Count == 5 && perfPack.All(m => m.PackName == "Nioh 3 Engine Fix"),
                "5 Performance/* modules group into Nioh 3 Engine Fix mod pack");
            var menuSwitches = sidePack.Where(m => m.Name.StartsWith("Feature/Menu/")).ToList();
            var sideOnly = sidePack.Except(menuSwitches).ToList();
            Check(() => menuSwitches.Count == 5 && menuSwitches.All(m => m.PackName == "Engine Fix Side Mods") && menuSwitches.Count(m => m.SubPackId == "subpack:qol") == 1
                && menuSwitches.Count(m => m.SubPackId == "subpack:hud") == 4, "the menu's five switches are in the same pack");
            Check(() => sideOnly.Count == 9 && sideOnly.All(m => m.PackName == "Engine Fix Side Mods")
                && sideOnly.Count(m => m.SubPackId == "subpack:qol") == 2
                && sideOnly.Count(m => m.SubPackId == "subpack:hud") == 2
                && sideOnly.Count(m => m.SubPackId == "subpack:combat") == 2 && sideOnly.Count(m => m.SubPackId == "subpack:modes") == 3,
                "User-facing Mods/* modules group into Engine Fix Side Mods with nested QoL & Visuals, Overlays, Combat & Gameplay and Modes sub-packs");
            // 2.0.28 (rule 13): toggling Training moves no other mod in Nioh3Engine.ini
            var trMod = sidePack.First(m => m.ModuleKey == "Training");
            plib.Toggle(trMod);
            string engIniTxt = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
            Check(() => engIniTxt.Contains("Training=0") && !engIniTxt.Contains("BossInsert") && !engIniTxt.Contains("Carnage") && !engIniTxt.Contains("DarkRealm"),
                "Toggling Training off writes only Training: Boss Insert and Carnage Select stay on; the retired DarkRealm gets no [Mods] key");
            Check(() => !engIniTxt.Contains("ArtsProficiency=0") && !engIniTxt.Contains("PlayerLog=0") && !engIniTxt.Contains("TokoyamiWatch"),
                "2.0.28: Training off leaves Arts Proficiency and the Tokoyami Watch / Player Log tools running (no [Mods] write)");
            {   // Arts Proficiency's card toggles only its own mod; the Player Log tool never gets a [Mods] key
                var apMod = plib.Read().First(m => m.ModuleKey == "ArtsProficiency");
                plib.Toggle(apMod);
                string a1 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(() => a1.Contains("ArtsProficiency=0") && !a1.Contains("PlayerLog") && a1.Contains("Training=0") && !a1.Contains("TokoyamiWatch"),
                    "Arts Proficiency's card turns off only Arts Proficiency");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "ArtsProficiency"));
                string a3 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(() => a3.Contains("ArtsProficiency=1") && !a3.Contains("PlayerLog") && a3.Contains("Training=0") && !a3.Contains("BossInsert"),
                    "Turning Arts Proficiency back on leaves Training and Boss Insert as they were");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "Carnage"));
                string a4 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(() => a4.Contains("Carnage=0") && !a4.Contains("BossInsert") && a4.Contains("Training=0") && a4.Contains("ArtsProficiency=1"),
                    "Carnage Select's card turns off only Carnage Select");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "BossInsert"));
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "Training"));
                string a5 = File.ReadAllText(Path.Combine(packGame, "Nioh3Engine.ini"));
                Check(() => a5.Contains("BossInsert=0") && a5.Contains("Carnage=0") && a5.Contains("Training=1"),
                    "Boss Insert's card turns off only Boss Insert; Training back on leaves both off (no sync)");
                plib.Toggle(plib.Read().First(m => m.ModuleKey == "Carnage"));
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
                Check(() => inCat("Mod Packs").SequenceEqual(ours) && !Arrangement.Read(plib.Root, plib.Read()).Any(c => c.Name == "Engine Fix"),
                    "a fresh install puts Engine Fix and its side mods in Mod Packs, with no Engine Fix category");
                Func<string> firstTwo = () => string.Join(", ", Arrangement.Read(plib.Root, plib.Read()).Take(2).Select(c => c.Name).ToArray());
                Check(() => firstTwo() == "Mod Packs, Skins", "a fresh list starts with Mod Packs, then Skins");
                AtWindow("packs", temp, plib.Root);
                PackPageChecks(temp, plib.Root);
                var js = new System.Web.Script.Serialization.JavaScriptSerializer();
                File.WriteAllText(layout, js.Serialize(new[] {
                    new Category { Name = "Mine", Mods = new List<string> { sideNames[0] } },
                    new Category { Name = "Uncategorized", Mods = perfNames.Concat(sideNames.Skip(1)).ToList() } }));
                Check(() => inCat("Mod Packs").SequenceEqual(ours.Where(n => n != sideNames[0])) && inCat("Mine").SequenceEqual(sideNames.Take(1)),
                    "a list saved by an older version gets the Mod Packs category, and a mod the player filed stays there");
                Check(() => firstTwo() == "Mod Packs, Skins", "an older saved list gets the same order");
                Arrangement.MovePack(plib, "pack:engine-fix", "Mod Packs", "Uncategorized", null, false);
                Check(() => inCat("Mod Packs").SequenceEqual(sideNames.Skip(1)) && perfNames.All(n => inCat("Uncategorized").Contains(n)), "a pack dragged out of its category stays out");
                if (kept != null) File.WriteAllBytes(layout, kept); else File.Delete(layout);
            }
            // Master TogglePack turns all 5 Performance modules off then back on
            int turnedOff = plib.TogglePack(perfPack, false);
            Check(() => turnedOff == 5 && plib.Read().Where(m => m.PackId == "pack:engine-fix").All(m => !m.Enabled),
                "TogglePack disables all 5 Performance modules in one action");
            int turnedOn = plib.TogglePack(plib.Read().Where(m => m.PackId == "pack:engine-fix"), true);
            Check(() => turnedOn == 5 && plib.Read().Where(m => m.PackId == "pack:engine-fix").All(m => m.Enabled),
                "TogglePack re-enables all 5 Performance modules in one action");
            // Community multi-.asi Mod Pack import
            string commPackDir = Path.Combine(temp, "CombatOverhaulPack");
            Directory.CreateDirectory(commPackDir);
            File.WriteAllText(Path.Combine(commPackDir, "pack.ini"), "Name=Combat Overhaul Pack\r\n");
            File.WriteAllBytes(Path.Combine(commPackDir, "QuickStep.asi"), Encoding.ASCII.GetBytes("QS"));
            File.WriteAllBytes(Path.Combine(commPackDir, "ParryPlus.asi"), Encoding.ASCII.GetBytes("PP"));
            Check(() => plib.LooksLikeMultiModPack(commPackDir), "Recognizes multi-.asi folder as a community Mod Pack");
            string packImp = plib.ImportModPack(commPackDir);
            var commMods = plib.Read().Where(m => m.PackName == "Combat Overhaul Pack").ToList();
            Check(() => packImp.Contains("Combat Overhaul Pack") && commMods.Count == 2 && commMods.All(m => !m.Enabled),
                "ImportModPack imports community multi-.asi pack parked Off and groups both under Combat Overhaul Pack");
            // In-app custom Mod Pack creation, editing/renaming, and ungrouping without deleting files
            plib.SaveCustomPackExact(null, "My Boss Pack", new[] { "Mods/BossRush", "Mods/StyleMeter" });
            Check(() => plib.IsCustomPack("My Boss Pack")
                && plib.Read().Count(m => m.PackName == "My Boss Pack") == 2,
                "SaveCustomPackExact creates a custom Mod Pack from already-installed mods (overriding default pack)");
            plib.SaveCustomPackExact("My Boss Pack", "Renamed Boss Pack", new[] { "Mods/BossRush", "Mods/StyleMeter", "QuickStep.asi" });
            Check(() => !plib.IsCustomPack("My Boss Pack") && plib.IsCustomPack("Renamed Boss Pack")
                && plib.Read().Count(m => m.PackName == "Renamed Boss Pack") == 3,
                "SaveCustomPackExact renames and updates members of an existing custom Mod Pack");
            plib.UngroupCustomPack("Renamed Boss Pack");
            Check(() => !plib.IsCustomPack("Renamed Boss Pack")
                && plib.Read().Any(m => m.Name == "QuickStep.asi")
                && plib.Read().First(m => m.Name == "Mods/BossRush").PackName == "Engine Fix Side Mods",
                "UngroupCustomPack removes custom pack grouping while preserving all mod files");
        }

        static void RequiresTests(string temp) {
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
            depMod("Mods", "BossRush", null);
            depMod("Mods", "StyleMeter", "[Mod]\r\nName=StyleMeter\r\nDll=Nioh3StyleMeter.dll\r\nRequires=Training\r\nCategory=HUD & Meters\r\n");
            depMod("Mods", "DpsMeter", "[Mod]\r\nName=DpsMeter\r\nDll=Nioh3DpsMeter.dll\r\nRequires=Training\r\nCategory=HUD & Meters\r\n");
            depMod("Mods", "CombatFlow", "[Mod]\r\nName=CombatFlow\r\nDll=Nioh3CombatFlow.dll\r\nRequires=Training\r\nCategory=Combat & Gameplay\r\n");
            depMod("Mods", "Ghostly", "[Mod]\r\nName=Ghostly\r\nDll=Nioh3Ghostly.dll\r\nRequires=Ghost\r\n");
            depMod("Mods", "Carnage", null);
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\n");
            var depLib = new Library(depGame);
            Func<string, Mod> depM = k => depLib.Read().First(m => m.ModuleKey == k);
            Func<string, bool> depOn = k => depM(k).Enabled;
            Check(() => depM("StyleMeter").Requires.SequenceEqual(new[] { "Training" }) && depM("Training").Requires.Length == 0
                && ModDeps.RequiresFor("Carnage", false, null).Length == 0 && ModDeps.RequiresFor("BossInsert", false, null).Length == 0
                && ModDeps.RequiresFor("Carnage", true, new string[0]).Length == 0
                && ModDeps.ParseRequires(" Training ,BossRush, training,bad name").SequenceEqual(new[] { "Training", "BossRush" }),
                "Requires= is read from manifest.ini (a manifest wins over the built-in list, even when it lists nothing)");
            var depWouldGo = depLib.DependentsTurnedOffBy(new[] { depM("Training") }).Select(m => m.ModuleKey).OrderBy(k => k).ToArray();
            Check(() => depWouldGo.SequenceEqual(new[] { "CombatFlow", "DpsMeter", "StyleMeter" }),
                "Turning Training off names the mods that need it before anything changes (" + string.Join(",", depWouldGo) + ")");
            depLib.Toggle(depM("Training"));
            Check(() => !depOn("Training") && !depOn("StyleMeter") && !depOn("DpsMeter") && !depOn("CombatFlow") && depOn("BossRush") && depLib.LastDepChanges.Count == 3
                && depLib.LastDepChanges.Any(n => n.Contains("Style Meter turned off (it needs Training)")),
                "Turning a required mod off turns off every mod that needs it (" + string.Join("; ", depLib.LastDepChanges) + ")");
            depLib.Toggle(depM("StyleMeter"));
            Check(() => depOn("StyleMeter") && depOn("Training") && !depOn("DpsMeter") && depLib.LastDepChanges.Count == 1
                && depLib.LastDepChanges[0].Contains("Training turned on (Style Meter needs it)"),
                "Turning a mod on turns on what it Requires (and nothing else)");
            // the report #304 click: the pack with Training Off must not leave Style Meter on without Training
            var depCombat = depLib.Read().Where(m => m.SubPackId == "subpack:modes").ToList();
            var depPackGo = depLib.DependentsTurnedOffBy(depCombat.Where(m => m.Enabled)).Select(m => m.ModuleKey).ToArray();
            int depPc = depLib.TogglePack(depCombat, false);
            Check(() => depPackGo.SequenceEqual(new[] { "StyleMeter" }) && !depOn("Training") && !depOn("StyleMeter") && !depOn("BossRush")
                && depLib.LastDepChanges.Count == 1 && depLib.LastDepChanges[0].StartsWith("Style Meter turned off"),
                "Pack Off follows the same rule: a mod outside the pack that needs a pack member goes off too (" + depPc + " in pack)");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:hud"), true);
            Check(() => depOn("StyleMeter") && depOn("DpsMeter") && depOn("Training") && depLib.LastDepChanges.Count == 1,
                "Pack On turns on what its members Require, also outside the pack");
            // stale list: two switches from one Read() must not flip a cascaded mod back on (Toggle All / bulk paths use SetEnabled)
            var depSnap = depLib.Read();
            depLib.SetEnabled(depSnap.First(m => m.ModuleKey == "Training"), false);
            depLib.SetEnabled(depSnap.First(m => m.ModuleKey == "StyleMeter"), false);
            Check(() => !depOn("Training") && !depOn("StyleMeter") && depOn("DpsMeter"), "SetEnabled sets the given state from a stale list (no Requires rules)");
            // health check: an enabled mod whose requirement is off (the old state, a hand edit or the in-game menu)
            var hcDeps = DiagnosticsBundle.RunHealthCheck(depGame, depLib, null);
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=1\r\nTraining=0\r\nStyleMeter=1\r\n");
            var hcDeps2 = DiagnosticsBundle.RunHealthCheck(depGame, depLib, null);
            Check(() => hcDeps.Items.Any(i => i.Title == "DPS Meter needs Training, which is off" && i.Severity == HealthSeverity.Warn)
                && hcDeps2.Items.Any(i => i.Title == "Style Meter needs Training, which is off")
                && hcDeps2.Items.Any(i => i.Title == "Ghostly needs Ghost, which is not installed"),
                "Health check warns for an enabled mod whose Requires= target is off or not installed");
            // presets / profiles: set as saved, then on wins (a profile with Style Meter on and Training off gets Training on)
            var depProf = new ModProfile { Name = "Meter only" };
            depProf.Modules["StyleMeter"] = true;
            depProf.Modules["Training"] = false;
            depProf.Modules["DpsMeter"] = false;
            var depRes = ProfileStore.Apply(depProf, depLib, new SettingsStore(depGame));
            Check(() => depOn("StyleMeter") && depOn("Training") && !depOn("DpsMeter") && depRes.Message.Contains("Training turned on ("),
                "Applying a profile turns on what its enabled mods Require ('" + depRes.Message + "')");
            Check(() => depLib.FixUnmetRequires().Count == 0 && ModDeps.UnmetIn(depLib.Read()).All(u => u.Need == null),
                "FixUnmetRequires leaves only requirements that are not installed");
            // report #304 UX: Settings of a mod that is off (or whose requirement is off) say so; same ini keys as in game
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nTraining=0\r\nStyleMeter=1\r\nDpsMeter=0\r\n");
            var offMods = depLib.Read();
            string smNote = ModFacts.OffNote(new SettingCategory { Id = "Manifest:StyleMeter" }, offMods);
            string dpsNote = ModFacts.OffNote(new SettingCategory { Id = "Manifest:DpsMeter" }, offMods);
            string trNote = ModFacts.OffNote(new SettingCategory { Id = "Training:Practice", IniPath = "Nioh3Training.ini" }, offMods);
            string efNote = ModFacts.OffNote(new SettingCategory { Id = "Overlay:Fps" }, offMods);
            Check(() => smNote != null && smNote.StartsWith("Style Meter needs Training, which is off")
                && dpsNote != null && dpsNote.StartsWith("DPS Meter is off") && trNote != null && trNote.StartsWith("Training is off")
                && efNote == null && ModFacts.OffNote(new SettingCategory { Id = "Manifest:BossRush" }, offMods) == null,
                "Settings pages of a mod that is off, or needs a mod that is off, carry a note ('" + smNote + "')");

            // B11: Jumpscare is opt-in only: a pack switch turned on skips it, turned off still turns it off
            depMod("Mods", "Jumpscare", "[Mod]\r\nName=Jumpscare\r\nDll=Nioh3Jumpscare.dll\r\nCategory=Combat & Gameplay\r\n");
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nJumpscare=0\r\nTraining=0\r\nBossRush=0\r\n");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:combat" || m.SubPackId == "subpack:modes"), true);
            bool jsAfterOn = depOn("Jumpscare"), trAfterOn = depOn("Training");
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\nGhostly=0\r\nJumpscare=1\r\n");
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:combat"), false);
            Check(() => !jsAfterOn && trAfterOn && !depOn("Jumpscare"), "Pack On never turns Jumpscare on (opt-in); Pack Off still turns it off");
            // missing or from an older release: the card and the off-by-default rule stay as we shipped them
            File.WriteAllText(Path.Combine(depGame, "Nioh3Engine.ini"), "[Mods]\r\n");
            var jsOld = depM("Jumpscare");
            File.Delete(Path.Combine(depGame, "Mods", "Jumpscare", "manifest.ini"));
            var jsNone = depM("Jumpscare");
            Check(() => new[] { jsOld, jsNone }.All(j => j.OptIn && !j.Enabled && j.DisplayName == "Jumpscare" && j.SubPackId == "subpack:combat"),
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
            Check(() => sfInstalled == 0 && sfLeft && (sfRunning || File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep)),
                "Deleting the Shader Optimizer puts the game's own shader files back; while it is installed they are left to it" + (sfRunning ? " (game running: not now)" : ""));
            sfStage("ours", "game");
            LegacyAsiRepair.Run(depGame);
            Check(() => sfRunning || File.ReadAllText(sfGame) == "game", "Its DLL deleted by hand: the files are put back when Mod Forge starts" + (sfRunning ? " (game running: not now)" : ""));
            sfStage("ours", "game");
            Check(() => ShaderFiles.PutBack(depGame) == 1 && File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep)
                && Directory.GetFiles(Path.GetDirectoryName(sfGame)).Length == 1, "The game's shader file is put back whole and nothing of ours is left");
            sfStage("a newer game file", "game");
            int sfNew = ShaderFiles.PutBack(depGame);
            bool sfNewLeft = File.ReadAllText(sfGame) == "a newer game file";
            sfStage("ours", "broken");
            Check(() => sfNew == 0 && sfNewLeft && ShaderFiles.PutBack(depGame) == 0 && File.ReadAllText(sfGame) == "ours",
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
                Check(() => File.Exists(vanDll) && sfVan.IsVanilla && sfVan.Message.Contains("1 game shader file put back") && File.ReadAllText(sfGame) == "game" && !Directory.Exists(sfKeep),
                    "Vanilla mode puts the game's own shader files back, with the Shader Optimizer still installed");
                VanillaLaunch.RestoreMods(vanGame);
                Check(() => File.Exists(vanLoader) && File.Exists(vanDll) && File.ReadAllText(sfGame) == "game", "Restore Mods leaves the shader files to the Shader Optimizer's next start");
                sfStage("a newer game file", "game");
                sfVan = VanillaLaunch.EnterVanillaMode(vanGame);
                Check(() => sfVan.IsVanilla && !sfVan.Message.Contains("shader") && File.ReadAllText(sfGame) == "a newer game file", "Vanilla mode never touches a shader file the game updated");
                VanillaLaunch.RestoreMods(vanGame);
                File.Delete(vanLoader);
                sfStage("ours", "game");
                sfVan = VanillaLaunch.EnterVanillaMode(vanGame);
                Check(() => !sfVan.IsVanilla && File.ReadAllText(sfGame) == "game" && sfVan.Message.Contains("shader file put back"), "With no loader left to park, the shader files are still put back");
                Directory.Delete(vanGame, true);
                sfGame = depFile; sfKeep = depKeep;
            }

            // 8c. A made-up mod folder with a manifest is a full mod, and no source file names it (test_shrine.py DroppedInModTests)
            Check(() => ReportIndex.ModAreaOf("dropmod") == null, "A mod that is not installed has no report area");
            depMod("Mods", "DropMod", "[Mod]\r\nName=DropMod\r\nDll=Nioh3DropMod.dll\r\nDisplayName=Dropped Mod\r\nDescription=Made up\r\n"
                + "Pack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\nOrder=145\r\nLiveToggle=1\r\nDefaultOn=0\r\nReportArea=meters\r\n"
                + "IniPollMs=500\r\nProfileGroup=gameplay\r\n[Row]\r\nType=toggle\r\nLabel=Glow\r\nSection=Drop\r\nKey=Glow\r\nDefault=1\r\n");
            depMod("Performance", "DropPerf", "[Mod]\r\nName=DropPerf\r\nDll=Nioh3DropPerf.dll\r\nPack=Nioh 3 Engine Fix\r\nReportArea=fps\r\n"
                + "ProfileGroup=performance\r\n[Row]\r\nType=toggle\r\nLabel=Fast\r\nSection=Drop\r\nKey=Fast\r\nDefault=1\r\n");
            var dropM = depM("DropMod");
            var dropP = depM("DropPerf");
            Check(() => dropM.DisplayName == "Dropped Mod" && dropM.Description == "Made up" && dropM.PackName == "Engine Fix Side Mods" && dropM.SubPackId == "subpack:hud"
                && dropP.PackName == "Nioh 3 Engine Fix" && dropP.Enabled, "A dropped-in mod gets a card in the category its manifest names");
            bool dropFirst = dropM.Enabled;
            depLib.TogglePack(depLib.Read().Where(m => m.SubPackId == "subpack:hud"), true);
            bool dropPack = depOn("DropMod");
            depLib.Toggle(depM("DropMod"));
            Check(() => !dropFirst && !dropPack && depOn("DropMod"), "DefaultOn=0: a dropped-in mod is off until the player turns it on by itself");
            var dropRows = new SettingsStore(depGame).Categories.SelectMany(c => c.Items).ToList();
            var dropGlow = dropRows.FirstOrDefault(i => i.Id == "Manifest:DropMod:Drop.Glow");
            var dropFast = dropRows.FirstOrDefault(i => i.Id == "Manifest:DropPerf:Drop.Fast");
            Check(() => dropGlow != null && dropGlow.ApplyNote == "Applies live (~0.5 s)" && dropFast != null && dropFast.ApplyNote == "Applies on next launch"
                && dropFast.IniPath.EndsWith(Path.DirectorySeparatorChar + Path.Combine("Performance", "DropPerf", "DropPerf.ini"), StringComparison.OrdinalIgnoreCase),
                "The settings of a dropped-in mod show, in Mods and Performance, with a truthful apply note");
            // the settings of a combo (ForCombo=): on the page of Mod Combos, in the ini of the mod that has the row, and on no other page
            depMod("Mods", "DropDuo", "[Mod]\r\nName=DropDuo\r\nDll=Nioh3DropDuo.dll\r\nDisplayName=Dropped Duo\r\nIni=DropDuo.ini\r\nCombo=DropMod|both\r\nCombo=NotHere|x\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Both glow\r\nSection=Duo\r\nKey=Glow\r\nDefault=0\r\nForCombo=DropMod\r\n"
                + "[Row]\r\nType=slider\r\nLabel=Points\r\nSection=Duo\r\nKey=Points\r\nDefault=40\r\nMin=0\r\nMax=200\r\nForCombo=NotHere\r\n");
            string duoIni = Path.Combine(depGame, "Mods", "DropDuo", "DropDuo.ini");
            File.WriteAllText(duoIni, "[Duo]\r\nGlow=1\r\nPoints=55\r\nPlain=1\r\n");
            Func<List<SettingItem>, bool> duoNone = items => !items.Any(i => i.Key == "Points" || i.Key == "Glow" && i.Section == "Duo") && items.Any(i => i.Key == "Plain" && i.Section == "Duo");
            var duoWithout = new SettingsStore(depGame).Categories.SelectMany(c => c.Items).ToList();
            Check(() => duoNone(duoWithout), "Without Mod Combos the settings of a combo are on no page");
            depMod("Mods", "ModCombos", "[Mod]\r\nName=ModCombos\r\nDll=Nioh3ModCombos.dll\r\nDisplayName=Mod Combos\r\n[Row]\r\nType=toggle\r\nLabel=All combos\r\nSection=Combos\r\nKey=All\r\nDefault=1\r\n");
            var duoStore = new SettingsStore(depGame);
            var duoPage = duoStore.Categories.FirstOrDefault(c => c.Id == SettingsStore.ComboPage);
            Check(() => duoPage != null && string.Join("|", duoPage.Items.Select(i => i.Label + "=" + i.Value))
                    == "All combos=1|Dropped Duo + Dropped Mod: Both glow=1|Dropped Duo + Not Here: Points=55"
                && ForgePath.Same(duoPage.Items[2].IniPath, duoIni) && duoNone(duoStore.Categories.Where(c => c != duoPage).SelectMany(c => c.Items).ToList()),
                "The settings of a combo are on the page of Mod Combos only, with the player's values");
            Directory.Delete(Path.Combine(depGame, "Mods", "DropDuo"), true);
            Directory.Delete(Path.Combine(depGame, "Mods", "ModCombos"), true);
            Check(() => ReportIndex.ModAreaOf("dropmod") == "meters" && ReportIndex.ModAreaOf("dropperf") == "fps"
                && ReportIndex.SettingsFor("meters").Contains("Mods.DropMod") && ModCatalog.InProfileGroup("gameplay").Contains("DropMod")
                && ModCatalog.InProfileGroup("performance").Contains("DropPerf"), "Reports and quick profiles know a dropped-in mod from its manifest");
            Directory.Delete(Path.Combine(depGame, "Mods", "DropMod"), true);
            depLib.Read();
            Check(() => ReportIndex.ModAreaOf("dropmod") == null && !ModCatalog.InProfileGroup("gameplay").Contains("DropMod"), "A removed mod is forgotten");
        }

        static void ComboTests(string temp) {
            // 8c. Mod combos: Combo=Partner|text (manifest.ini, or ModDeps.BuiltInCombos without one), shown on both mods' rows:
            // lit when the other mod is installed and on, dim "(turn on X)" when off, hidden when not installed
            Check(() => ModCombos.StateOf(false, true) == ModCombos.State.Hidden && ModCombos.StateOf(true, false) == ModCombos.State.Dim
                && ModCombos.StateOf(true, true) == ModCombos.State.Lit
                && ModCombos.Format("Boss Rush", "x", ModCombos.State.Lit) == "With Boss Rush: x"
                && ModCombos.Format("Boss Rush", "x", ModCombos.State.Dim) == "With Boss Rush: x (turn on Boss Rush)"
                && ModCombos.Format("Boss Rush", "x", ModCombos.State.Hidden) == "",
                "Combo rule: hidden / dim / lit and the line text (same as n3combo_calc.h)");
            var pc = ModDeps.ParseCombo("StyleMeter", " BossRush | style rank ");
            Check(() => pc != null && pc.Partner == "BossRush" && pc.Text == "style rank" && pc.Mod == "StyleMeter"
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
            cbMod("Performance", "EngineFix", "Nioh3EngineFix.dll", null);
            cbMod("Mods", "Training", "Nioh3Training.dll", null);
            cbMod("Mods", "BossRush", "Nioh3BossRush.dll", "[Mod]\r\nName=BossRush\r\nDisplayName=Boss Rush\r\nDll=Nioh3BossRush.dll\r\nCategory=Combat & Gameplay\r\n");
            cbMod("Mods", "StyleMeter", "Nioh3StyleMeter.dll", "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nCategory=HUD & Meters\r\n"
                + "Combo=BossRush|a made-up line about ranks\r\n"
                + "Combo=SoulCores|a made-up line about points\r\n");
            cbMod("Mods", "CamKi", "Nioh3CamKiProbe.dll", "[Mod]\r\nName=CamKi\r\nDisplayName=Camera Customization\r\nDll=Nioh3CamKiProbe.dll\r\nCategory=QoL & Visuals\r\n"
                + "Combo=SoulCores|a made-up line about the camera\r\n");
            cbMod("Mods", "SoulCores", "Nioh3SoulCores.dll", null);
            cbMod("Mods", "DpsMeter", "Nioh3DpsMeter.dll", "[Mod]\r\nName=DpsMeter\r\nDisplayName=DPS Meter\r\nDll=Nioh3DpsMeter.dll\r\nCategory=HUD & Meters\r\n");
            cbMod("Mods", "Lonely", "Lonely.dll", "[Mod]\r\nName=Lonely\r\nDll=Lonely.dll\r\nCombo=NotInstalled|never shown\r\n");
            File.WriteAllText(Path.Combine(cbGame, "Nioh3Engine.ini"), "[Mods]\r\nTraining=0\r\n");
            var cbLib = new Library(cbGame);
            var cbMods = cbLib.Read();
            Func<string, List<ModCombos.Line>> cbLines = k => ModCombos.LinesFor(cbMods.First(m => m.ModuleKey == k), cbMods);
            var smL = cbLines("StyleMeter");
            var trL = cbLines("Training");
            Check(() => cbMods.First(m => m.ModuleKey == "StyleMeter").Combos.Length == 2 && cbMods.First(m => m.ModuleKey == "Training").Combos.Length == 0
                && ModDeps.BuiltInCombos.Length == 0 && ModDeps.CombosFor("X", false, null).Length == 0,
                "Combos come from manifest.ini Combo= lines (no built-in combo is left)");
            var rushL = cbLines("BossRush");
            Check(() => smL.Count == 2 && smL.All(l => l.State == ModCombos.State.Lit) && smL[0].OtherKey == "BossRush" && smL[1].OtherKey == "SoulCores"
                && smL[0].Shown == "With Boss Rush: a made-up line about ranks",
                "Style Meter's row: lit lines with Boss Rush and Soul Cores ('" + (smL.Count > 0 ? smL[0].Shown : "") + "')");
            Check(() => rushL.Count == 1 && rushL[0].OtherKey == "StyleMeter" && rushL[0].State == ModCombos.State.Lit
                && rushL[0].Shown == "With Style Meter: a made-up line about ranks",
                "Boss Rush's row names Style Meter only");
            var scL = cbLines("SoulCores");
            scL = scL.Where(l => l.OtherKey != "StyleMeter").ToList();  // + the Style Meter soul core points line (its Combo=SoulCores)
            Check(() => cbLines("SoulCores").Count == 2 && scL.Count == 1 && scL[0].OtherKey == "CamKi" && scL[0].State == ModCombos.State.Lit
                && scL[0].Shown == "With Camera Customization: a made-up line about the camera"
                && cbLines("CamKi").Count == 1 && cbLines("CamKi")[0].OtherKey == "SoulCores",
                "Soul Cores' row: the camera combo with Camera Customization (Nioh3SoulCores_Camera* exports)");
            Check(() => trL.Count == 0 && cbLines("DpsMeter").Count == 0 && cbLines("Lonely").Count == 0,
                "Training's row has no line; none for a mod without combos or whose partner is not installed");
            cbLib.Toggle(cbMods.First(m => m.ModuleKey == "BossRush"));  // off
            cbMods = cbLib.Read();
            smL = cbLines("StyleMeter");
            Check(() => smL.Count == 2 && smL[0].State == ModCombos.State.Dim && smL[0].Shown.EndsWith(" (turn on Boss Rush)")
                && smL[1].State == ModCombos.State.Lit,
                "Turning Boss Rush off dims Style Meter's Boss Rush line (the Soul Cores line stays lit)");
            cbLib.Toggle(cbMods.First(m => m.ModuleKey == "BossRush"));  // back on
            Directory.Delete(Path.Combine(cbGame, "Mods", "BossRush"), true);
            cbMods = cbLib.Read();
            Check(() => cbLines("StyleMeter").Count == 1 && cbLines("StyleMeter")[0].OtherKey == "SoulCores" && cbLines("CamKi").Count == 1,
                "Boss Rush not installed: its combo line is hidden (Style Meter keeps its Soul Cores line, the camera combo stays)");
            cbMod("Mods", "BossRush", "Nioh3BossRush.dll", "[Mod]\r\nName=BossRush\r\nDisplayName=Boss Rush\r\nDll=Nioh3BossRush.dll\r\n");
            cbLib.Toggle(cbLib.Read().First(m => m.ModuleKey == "CamKi"));  // off: Soul Cores' camera line goes dim
            // forward compatible: a manifest key / block from a newer release is skipped and logged (once), the mod and its combos stay
            cbMod("Mods", "Futurist", "Futurist.dll", "[Mod]\r\nName=Futurist\r\nDisplayName=Futurist Mod\r\nDll=Futurist.dll\r\nFutureKey=1\r\n"
                + "Combo=BossRush|future combo\r\n[Row]\r\nType=toggle\r\nLabel=L\r\nSection=S\r\nKey=K\r\nDefault=1\r\nGlow=2\r\n[Future]\r\nX=1\r\n"
                + "[Hotkey]\r\nKind=pad\r\nLabel=H\r\nPad=Back\r\nHold=1\r\n");
            var fut = cbLib.Read().FirstOrDefault(m => m.ModuleKey == "Futurist");
            cbLib.Read();
            string cbLog = File.Exists(ActivityLog.LogPath(cbGame)) ? File.ReadAllText(ActivityLog.LogPath(cbGame)) : "";
            int ignoredLines = cbLog.Split(new[] { "MANIFEST_KEY_IGNORED" }, StringSplitOptions.None).Length - 1;
            Check(() => fut != null && fut.DisplayName == "Futurist Mod" && fut.Combos.Length == 1 && ignoredLines == 4
                && cbLog.Contains("Mods/Futurist/manifest.ini: line 5: unknown [Mod] key FutureKey (not known to this Mod Forge version)")
                && cbLog.Contains("line 13: unknown [Row] key Glow") && cbLog.Contains("line 14: unknown block [Future]")
                && cbLog.Contains("line 20: unknown [Hotkey] key Hold"),
                "Unknown manifest keys and blocks are skipped and logged once; the mod still shows (" + ignoredLines + " log lines)");
            Directory.Delete(Path.Combine(cbGame, "Mods", "Futurist"), true);
            AtWindow("combos", temp, cbGame);
            ComboPageChecks(temp, cbGame);
        }

        static void FreezeReportTests(string temp) {
            // 9. Emergency Freeze / Slow-Load Capture payload builder + username scrubbing + local backup
            var game = new FakeGame(temp, "freeze-game");
            game.Put("Nioh3Engine.asi", "ENGINE");
            game.Module("EngineFix");
            game.Put("Performance/EngineFix/Nioh3EngineFix.log",
                "[12:00:00] Nioh3EngineFix 1.9.29\r\n" + Home + "TestPlayer99\\Nioh3\\secret.txt\r\n");
            game.Put("Nioh3EngineFix-heartbeat.txt",
                "2026-12-17 12:00:05 #000001 gap 5000 | frame 16.7ms age 5000\r\n");
            var emPayload = DiagnosticsBundle.BuildEmergencyFreezePayload(
                game.Dir, new Library(game.Dir), "Stuck on autosave screen at " + Home + "TestPlayer99\\file",
                "launched via Steam", "still running at t=30s",
                new List<string> { "t=1s: alive", "t=30s: alive" },
                new List<string> { "Nioh3EngineFix.dll (4200000 B)" });
            Check(() => File.Exists(emPayload.LocalReportPath)
                && emPayload.EngineFixVersion == "1.9.29"
                && !emPayload.JsonBody.Contains("TestPlayer99")
                && emPayload.JsonBody.Contains("\"kind\":\"player\"")
                && emPayload.JsonBody.Contains("\"via\":\"keyboard\"")
                && emPayload.JsonBody.Contains("Nioh3EngineFix-heartbeat.txt"),
                "BuildEmergencyFreezePayload scrubs usernames, writes local backup, and produces valid /api/report JSON");
        }

        static void GameVersionTests(string temp) {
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
            File.WriteAllText(Path.Combine(compatGame, "Nioh3Engine.asi"), "ENGINE");
            Directory.CreateDirectory(Path.Combine(compatGame, "Performance", "EngineFix"));
            WriteFakePe(Path.Combine(compatGame, "Performance", "EngineFix", "Nioh3EngineFix.dll"), 0x6AA7C106u); // first-party suite
            File.WriteAllBytes(Path.Combine(compatGame, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-Primary"));
            File.WriteAllBytes(Path.Combine(compatGame, "winmm.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-Duplicate"));

            var compatLib = new Library(compatGame);
            var cmods = compatLib.Read();
            var crep = ModCompat.InspectAll(compatGame, cmods);
            Check(() => crep.IsDlc2OrNewer && crep.GameTimestamp == ModCompat.Dlc2Timestamp,
                "ModCompat reads DLC2 Nioh3.exe PE TimeDateStamp");

            // 10a. One shared game build table: the 4 known builds get names, an unknown build is OK/info, never a WARN.
            {
                var builds = new[] {
                    new { Ts = 0x6AA7C106u, Patch = "v2.02", Short = "v2.02", Badge = "Nioh 3 v2.02", Dlc2 = false },
                    new { Ts = 0x6B1FC343u, Patch = "DLC2 (v3.00.01)", Short = "DLC2 v3.00.01", Badge = "Nioh 3 DLC2 (v3.00.01)", Dlc2 = true },
                    new { Ts = 0x6B223E95u, Patch = "DLC2 (v3.00.02)", Short = "DLC2 v3.00.02", Badge = "Nioh 3 DLC2 (v3.00.02)", Dlc2 = true },
                    new { Ts = 0x6B2D0427u, Patch = "DLC2 (v3.01.01)", Short = "DLC2 v3.01.01", Badge = "Nioh 3 DLC2 (v3.01.01)", Dlc2 = true },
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
                    Check(() => GameBuilds.Patch(b.Ts) == b.Patch && GameBuilds.Short(b.Ts) == b.Short && GameBuilds.Badge(b.Ts) == b.Badge
                        && known == (b.Ts != 0x6B300000u),
                        "GameBuilds names " + tag + " as " + b.Badge);
                    Check(() => hr.DetectedPatch == b.Patch && patchItem != null && patchItem.Severity == HealthSeverity.Ok
                        && !hr.Items.Any(i => i.Title.IndexOf("Unrecognized", StringComparison.OrdinalIgnoreCase) >= 0)
                        && (known || patchItem.Detail.Contains("byte pattern")),
                        "HealthCheck shows " + tag + " as OK '" + b.Patch + "'" + (known ? "" : " with the by-pattern note"));
                    Check(() => GameFacts.Build(buildGame).Contains("PE stamp " + tag + " (" + b.Short + ")"),
                        "Forge report game line names " + tag + " as " + b.Short);
                    Check(() => ModCompat.InspectAll(buildGame, new List<Mod>()).IsDlc2OrNewer == b.Dlc2 && GameBuilds.IsDlc2Era(b.Ts) == b.Dlc2,
                        "ModCompat counts " + tag + (b.Dlc2 ? " as DLC2-era" : " as pre-DLC2"));
                }
                Check(() => GameBuilds.Badge(0x60000000u) == "Nioh 3 (build 0x60000000)" && !GameBuilds.IsDlc2Era(0x60000000u),
                    "GameBuilds names an unknown older stamp without calling it newer");
            }
            Check(() => crep.EnabledOutdated.Count == 1
                && crep.EnabledOutdated[0].ModName.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)
                && crep.ForMod("Nioh3SkillMod.asi").Kind == ModCompatKind.OutdatedKnownBroken,
                "ModCompat Tier 1 flags pre-DLC2 Nioh3SkillMod (318.enable.lua 0xB440 + pre-DLC2 PE timestamp)");
            Check(() => crep.EnabledPrePatch.Count == 1
                && crep.EnabledPrePatch[0].ModName.Equals("plugins/LooseFileLoader.dll", StringComparison.OrdinalIgnoreCase)
                && crep.ForMod("plugins/LooseFileLoader.dll").Kind == ModCompatKind.BuiltBeforeGamePatch,
                "ModCompat Tier 2 flags pre-DLC2 plugins/LooseFileLoader.dll as PRE-DLC2 BUILD");
            Check(() => crep.ForMod("cancel.asi") == null && cmods.Any(m => m.ModuleKey == "EngineFix") && crep.ForMod(cmods.First(m => m.ModuleKey == "EngineFix").Name) == null,
                "ModCompat excludes verified patch-proof cancel.asi and first-party Engine Fix (zero false positives)");
            Check(() => crep.DuplicateLoaders.Count == 1
                && crep.PrimaryLoader.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)
                && crep.DuplicateLoaders[0].Equals("winmm.dll", StringComparison.OrdinalIgnoreCase),
                "ModCompat Tier 3 detects duplicate Ultimate ASI Loader (dinput8.dll + winmm.dll)");

            // Health Check integration surfaces all 3 findings
            var chealth = DiagnosticsBundle.RunHealthCheck(compatGame, compatLib, null);
            Check(() => chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("may not be compatible", StringComparison.OrdinalIgnoreCase) >= 0)
                && chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("built before DLC2", StringComparison.OrdinalIgnoreCase) >= 0)
                && chealth.Items.Any(i => i.Severity == HealthSeverity.Warn && i.Title.IndexOf("Duplicate ASI loader", StringComparison.OrdinalIgnoreCase) >= 0),
                "RunHealthCheck reports Tier 1 Warn, Tier 2 Warn, and Tier 3 Duplicate ASI Loader Warn");

            AtWindow("compat", temp, compatGame);
            CompatPageChecks(temp, compatGame);

            // Once Skill Mod author ships DLC2 update (new PE timestamp + updated 0xB450 script), Tier 1 clears automatically
            compatLib.Toggle(compatLib.Read().First(m => m.Name.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase)));
            WriteFakePe(Path.Combine(compatGame, "Nioh3SkillMod.asi"), ModCompat.Dlc2Timestamp + 86400u);
            File.WriteAllText(Path.Combine(compatGame, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"),
                "writeBytes(p + 0xB450, 0)\r\n");
            var crepAfter = ModCompat.InspectAll(compatGame, compatLib.Read());
            Check(() => crepAfter.ForMod("Nioh3SkillMod.asi") == null && crepAfter.EnabledOutdated.Count == 0 && crepAfter.DuplicateLoaders.Count == 0,
                "ModCompat clears SkillMod warning automatically once DLC2-updated binary and script are installed");
        }

        static void OldCopyTests(string temp) {
            // Hermetic: the skin toggles below refuse while a real Nioh3.exe runs on this PC (release builds run beside the game).
            var prevSkinRun = LiveBridge.GameRunningOverride;
            LiveBridge.GameRunningOverride = () => false;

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
            Check(() => lagMoved == 1 && !File.Exists(Path.Combine(lag, "update", "Nioh3EngineFix.asi"))
                && Directory.GetFiles(Path.Combine(lag, "Nioh3-old-asi-backup"), "Nioh3EngineFix.asi", SearchOption.AllDirectories).Length == 1,
                "LegacyAsiRepair moves an old update\\Nioh3EngineFix.asi into Nioh3-old-asi-backup when a newer one is installed");
            Check(() => File.Exists(Path.Combine(lag, "update", "Nioh3Training.asi")) && File.Exists(Path.Combine(lag, "update", "Other.asi")),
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
            Check(() => dupMoved == 2 && File.ReadAllText(Path.Combine(dup, "Nioh3Engine.asi")) == "root"
                && !File.Exists(Path.Combine(dup, "scripts", "Nioh3Engine.asi")) && !File.Exists(Path.Combine(dup, "update", "Nioh3Engine.asi"))
                && Directory.GetFiles(Path.Combine(dup, "Nioh3-old-asi-backup"), "Nioh3Engine.asi", SearchOption.AllDirectories).Length == 2
                && File.Exists(Path.Combine(dup, "scripts", "Other.asi")),
                "LegacyAsiRepair moves duplicate Nioh3Engine.asi copies out of scripts\\ and update\\ and keeps the game-folder one (report #303)");
            string dupOnly = Path.Combine(temp, "dup-loader-only");
            Directory.CreateDirectory(Path.Combine(dupOnly, "scripts"));
            File.WriteAllText(Path.Combine(dupOnly, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(dupOnly, "scripts", "Nioh3Engine.asi"), "only copy");
            Check(() => LegacyAsiRepair.Run(dupOnly) == 0 && File.Exists(Path.Combine(dupOnly, "scripts", "Nioh3Engine.asi")),
                "LegacyAsiRepair keeps a scripts\\Nioh3Engine.asi when the game folder has none (it is the only loader)");
            // 2.0.28: the retired DarkRealm module (install_mod.py RETIRED) is moved to Nioh3-old-asi-backup and its emptied folder removed
            string ret = Path.Combine(temp, "retired-module-game");
            Directory.CreateDirectory(Path.Combine(ret, "Mods", "DarkRealm"));
            Directory.CreateDirectory(Path.Combine(ret, "Mods", "BossInsert"));
            File.WriteAllText(Path.Combine(ret, "Nioh3.exe"), "x");
            File.WriteAllText(Path.Combine(ret, "Mods", "DarkRealm", "Nioh3DarkRealm.dll"), "dr old");
            File.WriteAllText(Path.Combine(ret, "Mods", "DarkRealm", "manifest.ini"), "old manifest");
            File.WriteAllText(Path.Combine(ret, "Mods", "BossInsert", "Nioh3BossInsert.dll"), "kept");
            Check(() => LegacyAsiRepair.Run(ret) == 2 && !Directory.Exists(Path.Combine(ret, "Mods", "DarkRealm"))
                && Directory.GetFiles(Path.Combine(ret, "Nioh3-old-asi-backup"), "Nioh3DarkRealm.dll", SearchOption.AllDirectories).Length == 1
                && File.Exists(Path.Combine(ret, "Mods", "BossInsert", "Nioh3BossInsert.dll")),
                "LegacyAsiRepair moves the retired Mods\\DarkRealm files to Nioh3-old-asi-backup and removes the emptied folder");
            // Every earlier mod of ours that another one took the place of (ship.ini Replaces=): the DLL goes, the settings wait for the new mod's first
            // start; nobody else's mod of the same name is hidden
            string flow = Path.Combine(temp, "retired-flow-game");
            Action<string, string> put = (rel, text) => { string p = Path.Combine(flow, rel.Replace('\\', Path.DirectorySeparatorChar)); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, text); };
            put("Nioh3.exe", "x"); put("Nioh3Engine.asi", "x");
            string[] olds = ModCatalog.Replaced.Select(r => r[0]).ToArray();
            foreach (string n in olds) {
                put("Mods\\" + n + "\\Nioh3" + n + ".dll", "old"); put("Mods\\" + n + "\\manifest.ini", "[Mod]\r\nName=" + n + "\r\nDll=Nioh3" + n + ".dll\r\n");
                put("Mods\\" + n + "\\Nioh3" + n + ".ini", "mine");
            }
            put("Mods\\TheirCancel\\Theirs.dll", "x"); put("Mods\\TheirCancel\\manifest.ini", "[Mod]\r\nName=Cancel\r\nDll=Theirs.dll\r\n");
            Check(() => { var keys = new Library(flow).Read().Select(x => x.ModuleKey).ToArray(); return keys.Contains("Cancel") && keys.Count(k => olds.Contains(k)) == 1; },
                "a leftover of a replaced mod is no card, somebody else's mod called Cancel is");
            Check(() => olds.Length >= 4 && LegacyAsiRepair.Run(flow) > 0 && olds.All(n => {
                    string[] left = Directory.Exists(Path.Combine(flow, "Mods", n)) ? Directory.GetFiles(Path.Combine(flow, "Mods", n)).Select(Path.GetFileName).ToArray() : new string[0];
                    return ModCatalog.Retired.Contains("Mods\\" + n + "\\Nioh3" + n + ".ini") ? left.Length == 0 && !Directory.Exists(Path.Combine(flow, "Mods", n)) : left.SequenceEqual(new[] { "Nioh3" + n + ".ini" });
                }), "LegacyAsiRepair moves every replaced mod out and leaves its settings for the new one");

            LiveBridge.GameRunningOverride = prevSkinRun;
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
                "[Mod]\r\nName=EngineFix\r\nDisplayName=Nioh 3 Engine Fix\r\nDll=Nioh3EngineFix.dll\r\nIni=Nioh3EngineFix.ini\r\nIniIn=mod\r\n"
                + "[Feature]\r\nId=GameMenuRepeat\r\nDisplayName=Game Menu Hold & Stick Scroll\r\nDescription=Hold D-pad and left stick in menus\r\nCategory=QoL & Visuals\r\nIni=Nioh3Menu.ini\r\nIniIn=root\r\nSection=Menu\r\nKey=GameMenuRepeat\r\nDefault=1\r\nLive=1\r\n"
                + "[Feature]\r\nId=ControllerDisplay\r\nDisplayName=Controller Overlay\r\nDescription=Live controller overlay\r\nCategory=HUD & Meters\r\nIni=Nioh3Menu.ini\r\nIniIn=root\r\nSection=Menu\r\nKey=ControllerDisplay\r\nDefault=0\r\nLive=1\r\n",
                new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(camDir, "Nioh3CamKiProbe.dll"), Encoding.ASCII.GetBytes("CAM-DLL"));
            File.WriteAllText(Path.Combine(camDir, "manifest.ini"),
                "[Mod]\r\nName=CamKi\r\nDisplayName=Camera Customization\r\nDescription=Custom camera controls\r\nDll=Nioh3CamKiProbe.dll\r\nCategory=QoL & Visuals\r\n",
                new UTF8Encoding(false));
            File.WriteAllBytes(Path.Combine(customDir, "AudioTweak.dll"), Encoding.ASCII.GetBytes("AUD-DLL"));
            File.WriteAllText(Path.Combine(customDir, "manifest.ini"),
                "[Mod]\r\nName=AudioTweak\r\nDisplayName=Audio Tweak\r\nDescription=Future community subpack test\r\nDll=AudioTweak.dll\r\nPack=Engine Fix Side Mods\r\nSubPack=Audio & UI\r\n",
                new UTF8Encoding(false));

            var lib = new Library(dir);
            var mods = lib.Read();
            var cam = mods.FirstOrDefault(m => m.Name == "Mods/CamKi");
            Check(() => cam != null && cam.DisplayName == "Camera Customization" && cam.SubPackId == "subpack:qol" && cam.SubPackName == "QoL & Visuals",
                "CamKi manifest loads as Camera Customization under QoL & Visuals");
            var aud = mods.FirstOrDefault(m => m.Name == "Mods/AudioTweak");
            Check(() => aud != null && aud.PackId == "pack:side-mods" && aud.SubPackId == "subpack:audio-ui" && aud.SubPackName == "Audio & UI",
                "future manifest SubPack creates dynamic nested subpack without hardcoding");
            var gmr = mods.FirstOrDefault(m => m.Name == "Feature/EngineFix/GameMenuRepeat");
            var ctl = mods.FirstOrDefault(m => m.Name == "Feature/EngineFix/ControllerDisplay");
            Check(() => gmr != null && gmr.IsFeature && gmr.Enabled && gmr.SubPackId == "subpack:qol" && gmr.FeatureLive,
                "EngineFix [Feature] GameMenuRepeat discovered under QoL & Visuals with live flag and ON state");
            Check(() => ctl != null && ctl.IsFeature && !ctl.Enabled && ctl.SubPackId == "subpack:hud",
                "EngineFix [Feature] ControllerDisplay discovered under HUD & Meters with OFF state");

            // Toggle feature writes INI atomically while preserving comments and signals .shrine-reload when running
            var prevRunning = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => true;
                Check(() => !lib.Toggle(gmr), "toggling GameMenuRepeat turns it Off");
                string iniText = File.ReadAllText(menuIni);
                Check(() => iniText.Contains("GameMenuRepeat=0") && iniText.Contains("; keep comment") && File.Exists(Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile))
                    && !File.Exists(Path.Combine(dir, "Nioh3Menu.ini")) && !File.ReadAllText(Path.Combine(efDir, "Nioh3EngineFix.ini")).Contains("GameMenuRepeat"),
                    "a menu feature toggle updates Mods/Tools/Menu/Nioh3Menu.ini and no other file, preserving comments and writes .shrine-reload live trigger");
                Check(() => lib.Toggle(ctl), "toggling ControllerDisplay turns it On");
                Check(() => File.ReadAllText(menuIni).Contains("ControllerDisplay=1"), "ControllerDisplay toggle persists to Nioh3Menu.ini");
            } finally {
                LiveBridge.GameRunningOverride = prevRunning;
            }

            bool refusedDelete = false;
            try { lib.Delete(gmr, false); } catch (IOException) { refusedDelete = true; }
            Check(refusedDelete, "built-in manifest [Feature] refuses file deletion safely");
        }
    }
}
