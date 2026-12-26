using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // What the old Windows app's tests prove by looking at its window (launcher/shrine/Selftest.cs), asked of the pages both
    // new apps draw. So nothing is lost when that window goes away.
    static partial class Verify {
        // One Mod Forge on a made-up game: nothing slow, no game running, no sound, no page opened.
        static void WithShell(string temp, string name, string game, Action<ForgeShell, FakeHost> test) {
            string saves = SaveSnapshotStore.GameFolder;
            var runs = LiveBridge.GameRunningOverride;
            bool silent = ForgeAudio.HeadlessSilent;
            var desktop = ForgePlatform.Desktop;
            try {
                ForgeAudio.HeadlessSilent = true;
                ForgePlatform.Desktop = new NoSteam();
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                var shell = new ForgeShell(new ForgeStart { Root = game, SettingsPath = Path.Combine(temp, name + "-state", "folder.txt") }, host, work => work());
                if (game != null) {  // without one it would look for the real game
                    shell.Start();
                    shell.Stop();
                }
                test(shell, host);
            } finally {
                SaveSnapshotStore.GameFolder = saves;
                LiveBridge.GameRunningOverride = runs;
                ForgeAudio.HeadlessSilent = silent;
                ForgePlatform.Desktop = desktop;
            }
        }

        static ModGroup GroupWith(ModsPage page, string file) { return page.Groups.First(g => g.All.Any(m => m.Name == file)); }
        static ModProblem ProblemOf(ModsPage page, string file, string text) { return RowOf(page, file).Problems.FirstOrDefault(p => p.Text.Contains(text)); }
        static string Order(ForgeShell shell, string category) {
            return string.Join(" ", Arrangement.Read(shell.Session.Root, shell.Session.Library.Read()).Single(c => c.Name == category).Mods.Select(m => m.Replace(".asi", "")).ToArray());
        }
        static DropPlace On(ModsPage page, string file) { return RowOf(page, file).Place; }

        // Selftest: Ui and CategoryUi.
        static void OldListTests(string temp) {
            var g = new FakeGame(temp, "old-list");
            foreach (string file in new[] { "Lantern.asi", "Katana.asi", "SkillMod.asi.shrine-off" }) g.Put(file, file);
            g.Put("Duplicate.asi", "one");
            g.Put("Duplicate.asi.shrine-off", "two");
            g.Put("dxgi.dll", "reshade.me");
            g.Put("d3d12.dll", "SpecialK");
            g.Put("shrine-names.json", "{\n  \"katana.asi\": \"Night training\"\n}\n");
            string before = null;
            WithShell(temp, "old-list", g.Dir, (shell, host) => {
                var page = shell.Mods;
                Check(() => page.Groups.All(x => x.Open == (x.Name == Library.OutfitPack)) && page.ShowDropBox && page.ExpandAllText == "Expand all" && RowOf(page, "Katana.asi") == null, "every group starts closed but the empty outfit list, with the drop box under them (core)");
                page.Search = "night";
                Check(() => RowOf(page, "Katana.asi") != null && RowOf(page, "Katana.asi").Name == "Night training" && RowOf(page, "Lantern.asi") == null && page.CountText.StartsWith("1 of "), "a search finds a nickname inside closed groups (core)");
                page.Search = "";
                Check(() => RowOf(page, "Katana.asi") == null, "clearing the search closes the groups again (core)");
                page.ExpandAll();
                Check(() => page.ExpandAllText == "Collapse all" && !page.ShowDropBox && RowOf(page, "Katana.asi") != null, "Expand all opens every group and turns into Collapse all (core)");
                page.ExpandAll();
                Check(() => page.ExpandAllText == "Expand all" && page.Groups.All(x => !x.Open), "Collapse all closes them");
                page.ExpandAll();
                page.SetFilter("attention");
                Check(() => page.ShowNotices && page.Filters.Single(f => f.Id == "attention").Count != "0" && RowOf(page, "Duplicate.asi") != null && RowOf(page, "Katana.asi") == null, "Needs attention lists the notices and only the mods with a warning (core)");
                Check(() => page.Notices.Any(n => n.Title == "dxgi.dll and d3d12.dll") && shell.CanLaunch && shell.LaunchTip.Contains("Needs attention"), "two loaders in the way are told, and Launch still works (core)");
                page.SetFilter("all");
                page.Search = "LANTERN";
                Check(() => RowOf(page, "Lantern.asi") != null && RowOf(page, "Katana.asi") == null, "search by file name, any case (core)");
                page.Search = "";
                var dup = shell.Session.Library.Read().First(m => m.Name == "Duplicate.asi");
                Check(() => dup.SourceFile != null && dup.ClashWith != null && !dup.SourceFile.Equals(dup.ClashWith, StringComparison.OrdinalIgnoreCase), "two copies of a mod: both file names are known");

                Check(() => page.Categories.Any(c => c.Name == "Skins"), "the Skins category is there from the start (core)");
                page.AddCategory("Training");
                Check(() => !page.AddCategory("training") && host.Said.Contains("already exists") && page.Categories.Count(c => c.Name == "Training") == 1, "a category with the same name in other letters is refused (core): " + host.Said);
                var training = page.Categories.First(c => c.Name == "Training").Place;
                page.Drop(RowOf(page, "Katana.asi").Drag, training, false);
                page.Groups.First(x => x.Key == "Training").Flip();
                page.Drop(RowOf(page, "SkillMod.asi").Drag, training, false);
                Check(() => Order(shell, "Training") == "Katana SkillMod", "a category takes mods in the order they are dropped (core)");
                page.Drop(RowOf(page, "Katana.asi").Drag, On(page, "SkillMod.asi"), true);
                Check(() => Order(shell, "Training") == "SkillMod Katana", "the lower half of a row puts a mod after it (core)");
                page.Drop(RowOf(page, "Katana.asi").Drag, On(page, "SkillMod.asi"), false);
                Check(() => Order(shell, "Training") == "Katana SkillMod", "the upper half puts it before (core)");
                string home = RowOf(page, "Lantern.asi").Category;
                page.Drop(RowOf(page, "SkillMod.asi").Drag, On(page, "Lantern.asi"), false);
                Check(() => Order(shell, "Training") == "Katana" && Order(shell, home).Contains("SkillMod Lantern"), "a mod dropped on one of another category goes beside it (core): " + Order(shell, home));
                page.Drop(RowOf(page, "SkillMod.asi").Drag, training, false);
                RowOf(page, "Katana.asi").Toggle();
                Check(() => File.Exists(g.At("Katana.asi.shrine-off")) && Order(shell, "Training") == "Katana SkillMod" && RowOf(page, "Katana.asi").Name == "Night training", "a switch keeps the nickname and the place in the list (core)");
                RowOf(page, "Katana.asi").Toggle();
                string incoming = Path.Combine(temp, "CameraTuning.asi");
                File.WriteAllText(incoming, "demo");
                shell.InstallFiles(new[] { incoming });
                Check(() => File.Exists(g.At("CameraTuning.asi.shrine-off")) && Order(shell, Arrangement.Ungrouped).Contains("CameraTuning"), "a mod that comes in is off and in no category (core)");
                before = string.Join("|", page.Categories.Select(c => c.Name + ":" + Order(shell, c.Name)).ToArray());
            });
            WithShell(temp, "old-list", g.Dir, (shell, host) =>
                Check(() => before == string.Join("|", shell.Mods.Categories.Select(c => c.Name + ":" + Order(shell, c.Name)).ToArray()), "the next start has the same categories and order (core)"));
        }

        // Selftest: Layout2Ui.
        static void OldModuleNameTests(string temp) {
            var g = new FakeGame(temp, "old-module");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("EngineFix");
            g.Put("Mods/StyleMeter/Nioh3StyleMeter.dll", "STYLE");
            g.Put("Mods/StyleMeter/manifest.ini", "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\n");
            WithShell(temp, "old-module", g.Dir, (shell, host) => {
                var page = shell.Mods;
                page.Search = "style meter";
                Check(() => RowOf(page, "Mods/StyleMeter") != null && RowOf(page, "Mods/StyleMeter").Name == "Style Meter" && RowOf(page, "Performance/EngineFix") == null, "a search finds the name in a manifest (core)");
                page.Search = "performance";
                Check(() => RowOf(page, "Performance/EngineFix") != null && RowOf(page, "Mods/StyleMeter") == null, "a search finds a mod by its folder (core)");
                page.Search = "";
                page.ExpandAll();
                page.Rename("Mods/StyleMeter", "Rank Tracker");
                Check(() => RowOf(page, "Mods/StyleMeter").Name == "Rank Tracker", "a nickname goes before the name in the manifest (core)");
                page.Rename("Mods/StyleMeter", "");
                Check(() => RowOf(page, "Mods/StyleMeter").Name == "Style Meter", "without it the manifest's name is back (core)");
            });
        }

        // Selftest: PackDragUi.
        static void OldPackTests(string temp) {
            var g = new FakeGame(temp, "old-packs");
            string[] names = { "a1", "b1", "a2", "b2", "solo", "tail" };
            foreach (string name in names) g.Put(name + ".asi", "ASI-" + name);
            WithShell(temp, "old-packs", g.Dir, (shell, host) => {
                var page = shell.Mods;
                var lib = shell.Session.Library;
                lib.SaveCustomPackExact(null, "Pack A", new[] { "a1.asi", "a2.asi" });
                lib.SaveCustomPackExact(null, "Pack B", new[] { "b1.asi", "b2.asi" });
                Check(() => Arrangement.Read(g.Dir, lib.Read()).Single(c => c.Name == Arrangement.DefaultPacks).Mods.Count == 4, "packs of the player start in the Mod Packs category (core)");
                Arrangement.Add(lib, "Other");
                foreach (string name in names) Arrangement.Move(lib, name + ".asi", Arrangement.Ungrouped, null, false);
                page.Refresh();
                page.ExpandAll();
                Func<string> list = () => Order(shell, Arrangement.Ungrouped);
                Func<string, ModGroup> pack = name => GroupOf(page, name);
                string start = list();
                Check(() => start == "a1 b1 a2 b2 solo tail" && pack("Pack A").Place.IsPack, "a pack takes what is dropped on it (core)");
                page.Drop(pack("Pack A").Drag, pack("Pack A").Place, true);
                Check(() => list() == start, "a pack dropped on itself changes nothing (core)");
                page.Drop(pack("Pack A").Drag, pack("Pack B").Place, true);
                Check(() => list() == "b1 b2 a1 a2 solo tail", "a pack below another one moves as one block (core): " + list());
                page.Drop(pack("Pack A").Drag, On(page, "solo.asi"), true);
                Check(() => list() == "b1 b2 solo a1 a2 tail", "a pack drops below a single mod (core): " + list());
                page.Drop(RowOf(page, "tail.asi").Drag, pack("Pack B").Place, false);
                string above = list();
                page.Drop(RowOf(page, "tail.asi").Drag, pack("Pack B").Place, true);
                Check(() => above == "tail b1 b2 solo a1 a2" && list() == "b1 b2 tail solo a1 a2", "a mod drops above or below a whole pack (core): " + above + " | " + list());
                var other = page.Categories.First(c => c.Name == "Other");
                page.Drop(pack("Pack B").Drag, other.Place, false);
                Check(() => list() == "tail solo a1 a2" && Order(shell, "Other") == "b1 b2", "a pack goes to a category with all its mods (core)");
                Func<string, string> tip = name => page.Categories.First(c => c.Name == name).Help ?? "";
                Check(() => tip("Graphics & Overlays").Contains("ReShade") && tip("Skins").Contains("converted for you automatically") && tip("Mod Packs").Contains("+ Mod Pack") && tip("Other").Contains("Your own category"), "every category says what it is for (core)");
                page.Search = "2.asi";
                page.Drop(pack("Pack A").Drag, other.Place, false);
                page.Search = "";
                Check(() => Order(shell, "Other") == "b1 b2 a1 a2", "a pack moved while searching takes the mods that do not show too (core)");
                ItemOf(ItemOf(pack("Pack A").Menu(), "Move to category").Items, Arrangement.Ungrouped).Run();
                Check(() => list().EndsWith("a1 a2") && Order(shell, "Other") == "b1 b2", "a pack moves from its menu too (core)");
                ItemOf(pack("Pack A").Menu(), "Turn all off").Run();
                Check(() => pack("Pack A").ActiveText == "0/2 active" && pack("Pack B").ActiveText == "2/2 active", "a pack's menu switches just that pack off (core)");
                page.SetCategory("Other");
                Check(() => page.Title == "Other" && pack("Pack B") != null && pack("Pack A") == null, "a category in the sidebar shows only its mods (core)");
            });
        }

        // Selftest: WarningClickTests. Every warning leads to its mod.
        static void OldWarningTests(string temp) {
            string g = Path.Combine(temp, "old-warnings");
            Directory.CreateDirectory(g);
            Action<string, string> put = (rel, text) => {
                string p = Path.Combine(g, ForgePath.Native(rel));
                Directory.CreateDirectory(Path.GetDirectoryName(p));
                File.WriteAllText(p, text, new UTF8Encoding(false));
            };
            WriteFakePe(Path.Combine(g, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp);
            put("Nioh3Engine.asi", "ENGINE-ASI");
            put("filler.asi", "FILLER");
            put("zz-double.asi", "ONE");
            put("zz-double.asi.shrine-off", "TWO");
            WriteFakePe(Path.Combine(g, "zz-old.asi"), 0x65000000u);
            WriteFakePe(Path.Combine(g, "Nioh3SkillMod.asi"), 0x65000000u);
            put("Nioh3SkillMod/SkillMod.default.yaml", "general:\n  menu_key: F5\n");
            put("Mods/Training/Nioh3Training.dll", "TRAINING");
            put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=116\r\n");
            put("cancel.asi", "CANCEL");
            put("cancel.ini", "[cancel]\r\n; enabled_at_start=0\r\n; hotkey_vk=118\r\ndodge=1\r\n");
            put("Mods/BigHost/BigHost.dll", "HOST-DLL");
            put("Mods/BigHost/BigHost.ini", "[Main]\r\nExtra=1\r\n");
            put("Mods/BigHost/manifest.ini", "[Mod]\r\nName=BigHost\r\nDisplayName=Big Host\r\nDll=BigHost.dll\r\nIni=BigHost.ini\r\nIniIn=mod\r\nPack=Big Pack\r\nSubPack=Hosts\r\n"
                + "[Feature]\r\nId=Extra\r\nDisplayName=Extra Thing\r\nPack=Big Pack\r\nSubPack=Extras\r\nSection=Main\r\nKey=Extra\r\nDefault=1\r\nLive=1\r\n");
            WriteOutfit(g, "aa-first", "AA First", 5, 1001, 1002);
            WriteOutfit(g, "mid", "Mid", 6, 2000);
            WriteOutfit(g, "zz-last", "ZZ Last", 7, 1002, 1003);
            WithShell(temp, "old-warnings", null, (shell, host) => {
                shell.SetAutoFix(false);
                shell.Session.Open(g, false);
                var page = shell.Mods;
                var lib = shell.Session.Library;
                var big = lib.Read().First(m => m.ModuleKey == "BigHost");
                string boss = lib.Read().First(m => m.ModuleKey == "Training").Name;
                if (big.Enabled) lib.Toggle(big);
                var feature = lib.Read().First(m => m.IsFeature);
                if (!feature.Enabled) lib.Toggle(feature);
                page.Refresh();
                Func<string, bool> landed = file => host.Opened != null && host.Opened.Page == ForgeLink.Mods && host.Opened.Files[0] == file && RowOf(page, file) != null;
                // every group closed; then one opened, to reach a mod's own warning
                Action<string> start = file => {
                    page.Search = "";
                    page.SetFilter("all");
                    foreach (var x in page.Groups.Where(x => x.Open).ToList()) x.Flip();
                    if (file != null) GroupWith(page, file).Flip();
                    host.Opened = null;
                };
                start(null);
                var outfits = GroupWith(page, "skins/aa-first");
                var pack = GroupWith(page, feature.Name);
                Check(() => !outfits.Open && outfits.Warning == null && pack.Warning.Text == "1 warning" && GroupWith(page, "zz-old.asi").Warning != null, "closed groups carry their warnings, and outfits on the same armor are none (core)");
                pack.Warning.Go();
                Check(() => landed(feature.Name) && pack.Open, "a group's warning opens the group and goes to its first problem mod (core)");
                page.SetFilter("attention");
                host.Opened = null;
                pack.Warning.Go();
                Check(() => landed(feature.Name) && page.Title == "Needs attention" && RowOf(page, "zz-old.asi") != null && RowOf(page, "filler.asi") == null, "also inside Needs attention, which lists only the mods with a warning (core)");

                start("zz-double.asi");
                ProblemOf(page, "zz-double.asi", "Two copies").Go();
                Check(() => landed("zz-double.asi") && RowOf(page, "zz-double.asi").Details.ClashText != null, "Two copies: goes to the mod, with its details open (core)");
                ProblemOf(page, "zz-old.asi", "Pre-DLC2").Go();
                Check(() => landed("zz-old.asi") && RowOf(page, "zz-old.asi").Details.Fixes.Any(f => f.ButtonText == "Turn it off"), "Pre-DLC2 build: goes to the mod, with Turn it off (core)");
                ProblemOf(page, "Nioh3SkillMod.asi", "May need an update").Go();
                Check(() => landed("Nioh3SkillMod.asi") && RowOf(page, "Nioh3SkillMod.asi").On, "May need an update: shows the details and switches nothing off by itself (core)");
                ProblemOf(page, "cancel.asi", "Starts off").Go();
                var startOn = RowOf(page, "cancel.asi").Details.Fixes.FirstOrDefault(f => f.ButtonText == "Start it on");
                Check(() => landed("cancel.asi") && startOn != null, "Starts off in-game: shows the details with Start it on (core)");
                if (startOn != null) startOn.Run();
                Check(() => ProblemOf(page, "cancel.asi", "Starts off") == null && File.ReadAllText(Path.Combine(g, "cancel.ini")).Contains("enabled_at_start=1"), "Start it on fixes it and the warning goes away (core)");

                start(feature.Name);
                page.Search = "Extra Thing";
                bool hidden = RowOf(page, big.Name) == null;
                ProblemOf(page, feature.Name, "Needs BigHost on").Go();
                Check(() => hidden && landed(big.Name) && page.Search == "", "Needs another mod on: goes to that mod, also when a search hid it (core)");

                start(boss);
                page.ExpandAll();
                if (page.ExpandAllText != "Collapse all") page.ExpandAll();
                Check(() => page.Groups.SelectMany(x => x.Parts).SelectMany(p => p.Rows).SelectMany(r => r.Problems).All(p => p.Tip.Contains("Click to ")), "every warning says where a click goes (core)");
                const string bossKey = "Training:Debug.FreezeKey", skillKey = "Nioh3SkillMod:general.menu_key";
                Func<string, HotkeyRow> key = id => shell.Hotkeys.Groups.SelectMany(x => x.Rows).FirstOrDefault(r => r.Id == id);
                shell.Hotkeys.Search = "zzz";
                ProblemOf(page, boss, "F5 conflict").Go();
                shell.Follow(host.Opened);
                Check(() => shell.Page == ForgeLink.Hotkeys && shell.Hotkeys.Search == "" && key(bossKey).IsLit && !key(skillKey).IsLit && shell.Hotkeys.Shown == key(bossKey), "a key conflict goes to that row of the Hotkeys page (core)");
                key(bossKey).FollowTag();
                shell.Follow(host.Opened);
                Check(() => key(skillKey).IsLit && !key(bossKey).IsLit, "and from there to the other row with the same key (core)");
                foreach (string word in new[] { "keybinds", "hotkeys", "conflict" }) {
                    shell.Hotkeys.Search = word;
                    Check(() => key(bossKey) != null && key(skillKey) != null, "searching " + word + " finds the hotkeys (core)");
                }
                shell.Hotkeys.Search = "";
                Check(() => shell.HotkeysEntry.Badge == "1", "Hotkeys in the sidebar has the number of conflicts (core)");
                shell.Hotkeys.ResolveAll();
                shell.Go(ForgeLink.Mods);
                Check(() => shell.HotkeysEntry.Badge == null && ProblemOf(page, boss, "conflict") == null, "a conflict that is solved no longer shows on the Mods page (core)");
            });
        }

        // Selftest: SettingsUiTests and the settings list of ForgePrefsUiTests.
        static void OldSettingsTests(string temp) {
            var g = new FakeGame(temp, "old-settings");
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string name in new[] { "EngineFix", "BossRush" }) g.Module(name);
            g.Put("Mods/StyleMeter/Nioh3StyleMeter.dll", "SM");
            g.Put("Mods/StyleMeter/manifest.ini", "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n");
            g.Put("cancel.asi", "C");
            g.Put("cancel.ini", "[cancel]\r\ndodge=1\r\n");
            WithShell(temp, "old-settings", g.Dir, (shell, host) => {
                var page = shell.Settings;
                bool gameRuns = false;
                LiveBridge.GameRunningOverride = () => gameRuns;
                Check(() => shell.Page == ForgeLink.Mods, "Mod Forge starts on the Mods page (core)");
                shell.Go(ForgeLink.Settings);
                Func<string, SettingsNav> nav = name => page.Nav.FirstOrDefault(n => n.Name == name);
                Check(() => nav("Engine Fix") != null && nav(SettingsStore.MenuHeading) != null && nav("Style Meter") != null && nav("Cancel Mod") != null && nav("Fights and boss list") == null, "the settings list has one entry for each mod (core): " + string.Join(", ", page.Nav.Select(n => n.Name).ToArray()));
                page.Select(shell.Session.Settings.Categories.First(c => c.Name == "Fights and boss list").Id);
                Check(() => nav("Boss Rush").Open && nav("Boss Rush").Pages.Any(p => p.Name == "Fights and boss list" && p.Selected) && !nav("Engine Fix").Open, "an open page opens its mod in the list and closes the one before (core)");
                Check(() => shell.GameText == null, "no badge while the game is closed (core)");
                gameRuns = true;
                shell.Tick(DateTime.UtcNow.AddMinutes(1));
                page.Refresh();
                Check(() => shell.GameText != null && shell.GameText.StartsWith("Nioh 3 running"), "the badge says that the game runs (core)");
                page.Select("Nioh3EngineFix:Overlay");
                Check(() => Row(page, "FPS counter") != null && Row(page, "FPS counter").TagText == "LIVE", "the FPS counter says LIVE while the game runs (core)");
                page.Select("Nioh3EngineFix:General");
                Check(() => page.Groups.SelectMany(x => x.Rows).Any(r => r.TagText == "NEXT LAUNCH"), "a setting that needs a restart says NEXT LAUNCH (core)");
                page.Search = "ButtonStyle";
                Check(() => Row(page, "Controller button style") != null, "a search finds a setting by its key in the file (core)");
                page.Search = "";
                page.Select("Nioh3EngineFix:ExtraPerf");
                Func<int> rows = () => page.Groups.Sum(x => x.Rows.Count);
                int few = rows();
                page.SetAdvanced(true);
                Check(() => rows() > few && page.AdvancedText == "Advanced: On", "Advanced shows more settings (core)");
                gameRuns = false;

                shell.Go(ForgeLink.Mods);
                shell.Mods.Reveal("cancel.asi");
                shell.Mods.ShowDetails("cancel.asi", true);
                var details = RowOf(shell.Mods, "cancel.asi").Details;
                Check(() => details.SettingsText != null && details.SettingsText.StartsWith("Settings (") && details.SettingsLink != null, "the details of a mod with a settings file lead to its settings (core): " + details.SettingsText);
                shell.Follow(details.SettingsLink);
                Check(() => shell.Page == ForgeLink.Settings && page.Title.Contains("Cancel Mod"), "and open them (core): " + page.Title);
            });
        }

        // Selftest: KeybindsUiTests and the key picker of ForgePrefsUiTests.
        static void OldHotkeyTests(string temp) {
            var g = new FakeGame(temp, "old-hotkeys");
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string name in new[] { "EngineFix", "BossRush", "Training" }) g.Module(name);
            g.Put("dxgi.dll", "PROXY");
            g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[Menu]\r\nEnabled = 1\r\nKey = F10\r\nKeyTripleTap = Escape\r\nHoldButton = Start\r\n");
            g.Put("Lantern.asi", "LANTERN");
            g.Put("Lantern.ini", "[Hotkeys]\r\nToggleKey = F9\r\n");
            g.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 120\r\nBugKey = 119\r\n[Practice]\r\nBossHotkeys = 1\r\nBossHotkeysShift = 1\r\n");
            g.Put("OptiScaler.ini", "[Menu]\r\nOverlayMenu=auto\r\nShortcutKey=auto\r\nFGShortcutKey=auto\r\n");
            g.Put("ReShade.ini", "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n");
            WithShell(temp, "old-hotkeys", g.Dir, (shell, host) => {
                Check(() => shell.HotkeysEntry.Badge == "2", "Hotkeys shows 2 conflicts before it is opened (core): " + shell.HotkeysEntry.Badge);
                shell.Go(ForgeLink.Hotkeys);
                var page = shell.Hotkeys;
                Check(() => page.Conflicts.Count == 2 && page.CanResolve && page.Conflicts.All(c => c.Choices.Count >= 2), "each conflict offers a new key for either mod (core)");
                var offer = page.Conflicts[0].Choices[0];
                offer.Run();
                Check(() => page.Capture != null && page.Capture.Title.StartsWith("Press the new key for "), "and one click waits for the new key (core): " + (page.Capture == null ? "" : page.Capture.Title));
                page.Cancel();
                Check(() => page.Capture == null && page.Conflicts.Count == 2, "Cancel stops the waiting and changes nothing (core)");
                page.ResolveAll();
                Check(() => page.Conflicts.Count == 0 && !page.CanResolve && shell.HotkeysEntry.Badge == null, "Auto-resolve clears every conflict and the badge (core)");
            });
        }

        // Selftest: ForgePrefsUiTests and FixWindow. What Mod Forge repairs by itself, and what it leaves alone when told to.
        static void OldFixTests(string temp) {
            var g = new FakeGame(temp, "old-fix-off");
            g.Put("dinput8.dll", "Ultimate-ASI-Loader-KEEP-INTACT");
            g.Put("dxgi.dll", "ReShade-DXGI-KEEP-INTACT");
            g.Put("cancel.asi", "CANCEL-MOD");
            string drop = Path.Combine(temp, "old-fix-drop");
            Directory.CreateDirectory(drop);
            File.WriteAllText(Path.Combine(drop, "dinput8.dll"), "STANDALONE-PROXY-DLL");
            File.WriteAllText(Path.Combine(drop, "myproxy.ini"), "[proxy]\r\nEnabled=1\r\n");
            string state = Path.Combine(temp, "old-fix-state", "folder.txt");
            var prefs = ForgePrefs.Load(state);
            prefs.AutoFixLoader = false;
            prefs.SoundEnabled = false;
            prefs.Save(state);
            WithShell(temp, "old-fix", g.Dir, (shell, host) => {
                Check(() => !shell.Session.Prefs.AutoFixLoader && !shell.Session.Prefs.SoundEnabled, "the choices of the last time are read (core)");
                Check(() => g.Get("dxgi.dll") == "ReShade-DXGI-KEEP-INTACT" && !File.Exists(g.At("d3d12.dll")), "with Auto-fix off the loader files stay as they are (core)");
                shell.InstallFiles(new[] { drop });
                Check(() => !File.Exists(g.At("myproxy.asi.shrine-off")) && g.Get("dinput8.dll") == "Ultimate-ASI-Loader-KEEP-INTACT", "and a mod that is a dinput8.dll is not changed into another file (core): " + host.Said);
                shell.SetAutoFix(true);
                Check(() => ForgePrefs.Load(state).AutoFixLoader, "Auto-fix on is saved (core)");
                shell.InstallFiles(new[] { drop });
                Check(() => File.Exists(g.At("myproxy.asi.shrine-off")) && g.Get("dinput8.dll") == "Ultimate-ASI-Loader-KEEP-INTACT", "with Auto-fix on it is, and our loader stays (core)");

                var page = shell.Mods;
                page.SetFilter("off");
                Check(() => RowOf(page, "myproxy.asi") != null && RowOf(page, "cancel.asi") == null, "the Disabled list has only mods that are off (core)");
                page.SetFilter("on");
                Check(() => RowOf(page, "cancel.asi") != null && RowOf(page, "myproxy.asi") == null, "the Active list has only mods that are on (core)");
                page.SetFilter("all");
                Check(() => ItemOf(shell.Menu, "Disable all mods").Enabled && ItemOf(shell.Menu, "Enable all mods").Enabled, "with one mod on and one off, both entries can be used (core)");
                page.DisableAll();
                Check(() => shell.Session.Library.Read().All(m => !m.Enabled) && !ItemOf(shell.Menu, "Disable all mods").Enabled && ItemOf(shell.Menu, "Enable all mods").Enabled, "all mods are off, and only Enable all mods can be used (core)");
                page.EnableAll();
                Check(() => shell.Session.Library.Read().All(m => m.Enabled) && ItemOf(shell.Menu, "Disable all mods").Enabled && !ItemOf(shell.Menu, "Enable all mods").Enabled, "all mods are on again, and only Disable all mods can be used (core)");
                page.SetIcon("cancel.asi", "\u2694\uFE0F");
                var icons = new ModIcons();
                icons.Bind(g.Dir);
                bool set = icons.Get("cancel.asi") == "\u2694\uFE0F";
                page.SetIcon("cancel.asi", "");
                icons.Bind(g.Dir);
                Check(() => set && icons.Get("cancel.asi") == "", "an icon is kept for the next start, and can be taken away (core)");

                shell.Caught(new InvalidOperationException("Simulated test crash in " + Home + "SecretPlayer\\Nioh3"));
                var crash = CrashGuard.LoadPendingCrash(state);
                Check(() => shell.Crash != null && crash != null && !crash.Message.Contains("SecretPlayer") && !shell.Crash.Detail.Contains("SecretPlayer") && File.Exists(crash.CrashLogPath) && File.Exists(g.At(CrashGuard.GameCrashLogFile)), "an error is kept without the player's name, with its log (core)");
                shell.DismissCrash();
                Check(() => shell.Crash == null && CrashGuard.LoadPendingCrash(state) == null, "closing the message forgets it (core)");

                shell.Updates.Apply(UpdateChecker.ParseReleasesList("1.9.24", "1.0.0", TwoChannels), true, "both");
                Check(() => shell.Updates.Banner != null && shell.Updates.Banner.Title.Contains("2.0.0") && shell.Updates.Banner.SecondTitle != null && shell.Updates.Banner.SecondTitle.Contains("1.2.0") && shell.Updates.MenuText == "2 Updates", "an update of the mods and one of Mod Forge are offered side by side (core): " + shell.Updates.MenuText);
                EndOnlyOffered(shell, host);
            });

            string fix = Path.Combine(temp, "old-fix-on");
            Directory.CreateDirectory(fix);
            WriteProxySet(fix);
            var utf16 = new UnicodeEncoding(false, true);
            File.WriteAllText(Path.Combine(fix, "dinput8.ini"), "[GlobalSets]\r\n; \u6280\u80FD\r\nDontLoadFromDllMain=1\r\n", utf16);
            byte[] loader = File.ReadAllBytes(Path.Combine(fix, "dinput8.dll")), reshade = File.ReadAllBytes(Path.Combine(fix, "dxgi.dll"));
            WithShell(temp, "old-fix-on", fix, (shell, host) => {
                Check(() => (shell.Mods.FixNote ?? "").Contains("d3d12.dll") && shell.Mods.FixNote.Contains("DontLoadFromDllMain=0"), "the page says what it repaired (core): " + shell.Mods.FixNote);
                Check(() => !File.Exists(Path.Combine(fix, "dxgi.dll")) && File.ReadAllBytes(Path.Combine(fix, "d3d12.dll")).SequenceEqual(reshade) && File.ReadAllBytes(Path.Combine(fix, "dinput8.dll")).SequenceEqual(loader), "ReShade has its other name, every byte is the same, and the ASI loader stays (core)");
                byte[] ini = File.ReadAllBytes(Path.Combine(fix, "dinput8.ini"));
                string text = Encoding.Unicode.GetString(ini);
                Check(() => ini[0] == 0xFF && ini[1] == 0xFE && text.Contains("\u6280\u80FD") && text.Contains("DontLoadFromDllMain=0") && !text.Contains("DontLoadFromDllMain=1"), "a UTF-16 loader ini stays UTF-16, with its Japanese text (core)");
                Check(() => File.Exists(Path.Combine(fix, "shrine-coexist-backup", "coexist.json")) && File.Exists(Path.Combine(fix, "shrine-coexist-backup", "coexist-before", "dinput8.ini")), "the files from before are in a backup (core)");
            });
        }

        // End Nioh 3 ends the game that was told about, no other one, and asks first.
        static void EndOnlyOffered(ForgeShell shell, FakeHost host) {
            var pids = LiveBridge.GamePidsOverride;
            var kill = LiveBridge.KillOverride;
            var alive = new List<int> { 4242, 4243 };
            var killed = new List<int>();
            try {
                LiveBridge.GameRunningOverride = null;
                LiveBridge.GamePidsOverride = () => alive.ToArray();
                LiveBridge.KillOverride = pid => { killed.Add(pid); alive.Remove(pid); };
                shell.Updates.UpdateMods();
                Check(() => shell.Updates.CanEndGame && shell.Updates.BlockedText.Contains("PIDs 4242, 4243"), "an update the game blocks says which one (core): " + shell.Updates.BlockedText);
                host.Answer = new ForgeAnswer();
                shell.Updates.EndGame();
                Check(() => killed.Count == 0 && shell.Updates.CanEndGame, "No ends nothing (core)");
                host.Answer = new ForgeAnswer { Yes = true };
                alive.Add(5555);  // started after the offer
                shell.Updates.EndGame();
                Check(() => string.Join(",", killed) == "4242,4243" && host.Asked.Text.Contains("PIDs 4242, 4243") && shell.Updates.BlockedText != null && alive.Count == 1, "Yes ends only the game that was told about; one that started later still blocks the update (core)");
            } finally {
                LiveBridge.GameRunningOverride = () => false;
                LiveBridge.GamePidsOverride = pids;
                LiveBridge.KillOverride = kill;
            }
            shell.Updates.DismissBlocked();
        }

        // Selftest: FocusWindow. The game or another program changed something while Mod Forge was in the background.
        static void OldFocusTests(string temp) {
            var g = new FakeGame(temp, "old-focus");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("Training");
            WithShell(temp, "old-focus", g.Dir, (shell, host) => {
                shell.Mods.Reveal("Mods/Training");
                int drawn = 0;
                shell.Mods.Changed += () => drawn++;
                shell.SetActive(false);
                shell.SetActive(true);
                Check(() => drawn == 0 && RowOf(shell.Mods, "Mods/Training").On, "back in the window with nothing changed: nothing is read again (core)");
                shell.SetActive(false);
                g.Put(Library.EngineIni, "[Mods]\r\nTraining=0\r\n");
                File.SetLastWriteTimeUtc(g.At(Library.EngineIni), DateTime.UtcNow.AddSeconds(5));
                shell.SetActive(true);
                Check(() => drawn > 0 && !RowOf(shell.Mods, "Mods/Training").On, "a mod the game switched off meanwhile shows as off (core)");
            });
            WithShell(temp, "old-inside", null, (shell, host) => {
                var tidy = new FakeGame(temp, "old-inside");
                tidy.Put("Nioh3Engine.asi", "ENGINE");
                tidy.Put("Nioh3Engine/Common/Core.dll", "CORE");
                host.Folder = tidy.At("Nioh3Engine");
                shell.ChooseGameFolder();
                Check(() => shell.Session.Root == tidy.Dir && File.ReadAllText(shell.Session.SettingsPath) == tidy.Dir, "choosing the Nioh3Engine folder opens the game above it (core)");
            });
        }

        // In ScenarioBCoexistenceTests, on its folder with an old Skill Mod and two ASI loaders.
        static void CompatPageChecks(string temp, string game) {
            const string title = "A mod may not be compatible with your game version";
            Func<ForgeShell, ModNotice> old = shell => shell.Mods.Notices.FirstOrDefault(n => n.Title == title);
            WithShell(temp, "old-compat", game, (shell, host) => {
                Check(() => old(shell) != null && old(shell).ButtonText == "Turn it off", "an outdated mod is a notice (core)");
                Check(() => (shell.Mods.FixNote ?? "").Contains("winmm.dll") && ModCompat.ScanUalLoaders(game).Count == 1 && File.Exists(Path.Combine(game, "dinput8.dll"))
                    && !File.Exists(Path.Combine(game, "winmm.dll")) && File.Exists(Path.Combine(game, "winmm.dll.shrine-off")), "of two ASI loaders dinput8.dll is kept and the other one parked (core)");
                Check(() => shell.GameVersions.Any(v => v.Name == "v2.02" && !v.Mine) && shell.GameVersions.Count(v => v.Supported) == GameBuilds.Supported.Count() && shell.GameVersions.Count(v => v.Good) == 1, "the supported game versions are listed, with the player's own marked (core)");
                old(shell).Dismiss();
                Check(() => old(shell) == null, "Not now hides the notice (core)");
            });
            WithShell(temp, "old-compat", game, (shell, host) => {
                Check(() => old(shell) != null, "it is back at the next start (core)");
                old(shell).Run();
                Check(() => old(shell) == null && !shell.Session.Library.Read().First(m => m.Name == "Nioh3SkillMod.asi").Enabled, "its button turns that mod off (core)");

                // with Auto-fix off the second loader is a notice with a button
                shell.SetAutoFix(false);
                File.Move(Path.Combine(game, "winmm.dll.shrine-off"), Path.Combine(game, "winmm.dll"));
                shell.Mods.Refresh();
                var two = shell.Mods.Notices.FirstOrDefault(n => n.Title.StartsWith("Duplicate ASI loader"));
                Check(() => two != null && File.Exists(Path.Combine(game, "winmm.dll")), "with Auto-fix off two loaders are a notice, and nothing is moved");
                if (two != null) two.Run();
                Check(() => !File.Exists(Path.Combine(game, "winmm.dll")) && File.Exists(Path.Combine(game, "winmm.dll.shrine-off")) && !shell.Mods.Notices.Any(n => n.Title.StartsWith("Duplicate ASI loader")), "its button parks the second one");
            });
        }

        // In BodyMaskChecks, on its two outfits: Hands are hidden and Feet shown. Ends without a change of the player's own.
        static void BodyTabChecks(string temp, string game, string slug, int row, byte[] autoLayer) {
            string file = "skins/" + slug;
            WithShell(temp, "old-body", game, (shell, host) => {
                var page = shell.Mods;
                var group = GroupWith(page, file);
                Check(() => group.Name == "Modded Outfits" && !group.Open && group.Badge == "Not shown in the game" && group.NotShownReason == OutfitOverlay.NotShownReason(game) && group.NotShownReason != null, "without the Outfits mod the outfits say why they do not show in the game (core)");
                string dll = EngineLayout.At(game, "Mods", "Outfits", "Nioh3Outfits.dll"), manifest = EngineLayout.At(game, "Mods", "Outfits", "manifest.ini"), loader = Path.Combine(game, "dinput8.dll");
                byte[] loaderWas = File.Exists(loader) ? File.ReadAllBytes(loader) : null;
                Directory.CreateDirectory(Path.GetDirectoryName(dll));
                File.WriteAllText(dll, "x");
                File.WriteAllText(manifest, "[Mod]\nName=Outfits\nVersion=1\nDll=Nioh3Outfits.dll\nOverlay=1\n");
                File.WriteAllBytes(loader, FakeLoader(10));
                page.Refresh();
                group = GroupWith(page, file);
                Check(() => group.Badge == "Auto addresses" && group.NotShownReason == null, "with it and its loader they only say Auto addresses (core): " + group.NotShownReason);
                File.Delete(dll);
                File.Delete(manifest);
                if (loaderWas != null) File.WriteAllBytes(loader, loaderWas); else File.Delete(loader);
                page.Refresh();
                group = GroupWith(page, file);
                Check(() => (group.Help ?? "").Contains("Drop in outfit mods") && page.Categories.First(c => c.Name == "Skins").Help == group.Help, "Skins and Modded Outfits have the same note (core)");

                group.Flip();
                page.ShowDetails(file, true);
                Func<OutfitBody> body = () => RowOf(page, file).Details.Body;
                Func<string, OutfitBodyPart> part = name => body().Groups.SelectMany(x => x.Parts).First(p => p.Name == name);
                Func<uint> mask = () => BodyPartMasks.RowMask(Lfm.Read(SeenArchive(game), BodyPartMasks.TablePath, 32), row);
                Check(() => body().TabText == "Body · 2" && body().Groups.SelectMany(x => x.Parts).Any(p => p.Name == "Ankles & shins") && body().Groups.Single(x => x.Advanced).Parts.Any(p => p.Name == "Other (bit 7)"), "the Body tab counts the changes and names the body parts (core)");
                var knees = part("Knees");
                knees.Pick(knees.Modes.IndexOf("Hide"));
                Check(() => RdbSkins.LoadSkin(game, slug).BodyHide == 0x04400005u && mask() == BodyRegions.Merge(0x7FFFFFFAu, 0x04400005u, 0x24000u) && body().TabText == "Body · 3" && part("Knees").CanReset, "Knees: Hide is saved and built into the game's files (core)");
                part("Knees").Reset();
                Check(() => RdbSkins.LoadSkin(game, slug).BodyHide == 0x5u && body().TabText == "Body · 2", "Reset puts a part back on Auto (core)");
                body().ResetAll();
                Check(() => !RdbSkins.LoadSkin(game, slug).HasBodyOverrides && File.ReadAllBytes(OutfitOverlay.FileOf(game, "archive/archive_31.bin")).SequenceEqual(autoLayer) && body().TabText == "Body" && !body().CanResetAll, "Reset all: the outfit mod's own mask is back, byte for byte (core)");
            });
        }

        // In ScenarioBCoexistenceTests: our two packs, and the combo lines in the details.
        static void PackPageChecks(string temp, string game) {
            WithShell(temp, "old-ours", game, (shell, host) => {
                Func<string, string> tip = id => shell.Mods.Groups.Single(x => x.PackId == id).Help ?? "";
                Check(() => tip("pack:engine-fix").Contains("run better") && tip("pack:side-mods").Contains("Optional extras"), "our two packs say what they do (core)");
                Check(() => (shell.Mods.MenuKeyText ?? "").Contains(" or Start \u00d73") && shell.Mods.MenuKeyTip.Contains("in the game"), "the key of the menu in the game is told (core): " + shell.Mods.MenuKeyText);
            });
        }

        static void ComboPageChecks(string temp, string game) {
            WithShell(temp, "old-combos", game, (shell, host) => {
                Func<string, IList<ModCombo>> lines = file => { shell.Mods.Reveal(file); shell.Mods.ShowDetails(file, true); return RowOf(shell.Mods, file).Details.Combos; };
                Check(() => lines("Mods/StyleMeter").Any(c => c.Lit && c.Text == "\u2726 With Boss Rush: rank card after a boss fight, final score after a run")
                    && lines("Mods/SoulCores").Any(c => !c.Lit && c.Text == "\u2726 With Camera Customization: camera follows big soul core forms (turn on Camera Customization)"), "a mod's details have its combo lines, lit and dim (core)");
            });
        }
    }
}
