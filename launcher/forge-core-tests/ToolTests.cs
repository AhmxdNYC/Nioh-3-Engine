using System;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // Tools (Mods/Tools): one with [Feature] switches is a group with those switches, one without is not shown. The tool with switches here
        // has the place and the settings file of the in-game menu, whatever its name is.
        static void ToolTests(string temp) {
            var g = new FakeGame(temp, "tool-modules");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("EngineFix");
            g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
            g.Put(ModCatalog.MenuDir + "/Nioh3Menu.ini", "[Menu]\r\nGlow=0\r\n[Overlay]\r\nFpsCounter=0\r\n");
            var alone = new Library(g.Dir).Read();
            var plain = new SettingsStore(g.Dir);
            Check(alone.All(m => !m.IsFeature) && plain.Categories.First(c => c.Items.Any(i => i.Key == "FpsCounter")).Group == "Mod Menu", "the menu's settings have their own heading, also without the menu itself");

            string tool = "[Mod]\r\nName=Lantern\r\nDll=Lantern.dll\r\nTool=1\r\nDisplayName=Lantern & Overlay\r\nIni=Nioh3Menu.ini\r\nLog=Lantern.log\r\nReportLogLines=3\r\n"
                + "[Feature]\r\nId=Glow\r\nDisplayName=Glow in the dark\r\nSection=Menu\r\nKey=Glow\r\nDefault=0\r\nLive=1\r\nCategory=HUD & Meters\r\n"
                + "[Feature]\r\nId=Fps\r\nDisplayName=FPS counter\r\nSection=Overlay\r\nKey=FpsCounter\r\nDefault=0\r\n";
            g.Put(ModCatalog.MenuDir + "/Lantern.dll", "DLL");
            g.Put(ModCatalog.MenuDir + "/manifest.ini", tool);
            g.Put("Mods/Tools/Quiet/Quiet.dll", "DLL");
            g.Put("Mods/Tools/Quiet/manifest.ini", "[Mod]\r\nName=Quiet\r\nDll=Quiet.dll\r\nTool=1\r\nDisplayName=Quiet\r\n");
            var lib = new Library(g.Dir);
            var mods = lib.Read();
            Check(mods.Where(m => m.IsFeature).Select(m => m.Name).SequenceEqual(new[] { "Feature/Lantern/Fps", "Feature/Lantern/Glow" }) && !mods.Any(m => m.Name.Contains("Quiet") || m.ModuleKey == "Lantern"),
                "a tool shows its switches and has none of its own; a tool without switches is not shown");
            Check(mods.Where(m => m.IsFeature).All(m => m.PackName == "Lantern & Overlay" && m.ParentEnabled && m.ParentTitle == "Lantern & Overlay"), "the switches of a tool are one group with its name");

            string backups = SaveSnapshotStore.GameFolder;
            var over = LiveBridge.GameRunningOverride;
            var desktop = ForgePlatform.Desktop;
            try {
                ForgePlatform.Desktop = new NoSteam();
                LiveBridge.GameRunningOverride = () => false;
                var session = new ForgeSession(Path.Combine(temp, "tools-state", "folder.txt"));
                session.Prefs.LaunchWithGame = false;
                // what the player saved while the switch was in Engine Fix
                g.Put("shrine-names.json", "{\"Feature/EngineFix/Glow\": \"My glow\"}");
                g.Put("shrine-icons.json", "{\"Feature/EngineFix/Glow\": \"X\"}");
                g.Put("shrine-layout.json", "[{\"Name\":\"Mine\",\"Mods\":[\"Feature/EngineFix/Glow\",\"Feature/EngineFix/Fps\"]}]");
                var page = new ModsPage(session, new FakeHost()) { Worker = work => work() };
                session.Open(g.Dir, true);
                var group = GroupOf(page, "Lantern & Overlay");
                Check(group != null && group.All.Count == 2 && group.Category == "Mine" && !page.Groups.Any(x => x.Name == "Quiet"), "it is one entry in the list, where the player had put its switches");
                Check(session.Shown(group.All.First(m => m.Name.EndsWith("Glow"))) == "My glow" && session.Icons.Get("Feature/Lantern/Glow") == "X", "nickname and icon from before stay");
                session.Names.Set("Feature/Lantern/Glow", "");
                Check(!session.Names.HasCustom("Feature/Lantern/Glow"), "and the old nickname can be taken away");
                lib.Toggle(mods.First(m => m.Name == "Feature/Lantern/Glow"));
                Check(g.Get(ModCatalog.MenuDir + "/Nioh3Menu.ini").Contains("Glow=1") && !g.Get("Nioh3Engine.ini").Contains("Lantern"), "a switch writes the tool's own settings file");
                session.Library.SaveCustomPackExact(null, "Mine too", new[] { "Feature/EngineFix/Glow", "Mods/EngineFix" });
                Check(lib.Read().First(m => m.Name == "Feature/Lantern/Glow").PackName == "Mine too", "a pack of the player from before still has it");
            } finally { SaveSnapshotStore.GameFolder = backups; LiveBridge.GameRunningOverride = over; ForgePlatform.Desktop = desktop; }

            // ---- settings and hotkeys
            var store = new SettingsStore(g.Dir);
            var fps = store.Categories.First(c => c.Items.Any(i => i.Key == "FpsCounter"));
            Check(fps.Group == "Mod Menu" && Path.GetFileName(fps.IniPath) == "Nioh3Menu.ini" && fps.Items.First(i => i.Key == "FpsCounter").Id == "Nioh3EngineFix:Overlay.FpsCounter"
                && store.Categories.Any(c => c.Group == "Engine Fix"), "and the ids they had, and lead to their own file");
            var ef = store.Categories.Where(c => c.Id.StartsWith("Nioh3EngineFix:")).ToList();
            Func<string, string> head = key => ef.First(c => c.Items.Any(i => i.Key == key)).Group;
            Check(new[] { "StartupPopup", "StartupPopupSeconds", "StartupPopupDelay", "ControllerFeatures" }.All(k => head(k) == "Mod Menu") && head("ReBarNotice") == "Engine Fix"
                && ef.SkipWhile(c => c.Group == "Engine Fix").Count() == 2 && ef.Skip(ef.Count - 2).All(c => c.Group == "Mod Menu"), "every row of the menu is there, in one piece after Engine Fix's");
            var menuRows = ef.Last().Items.Select(i => i.Section).ToList();
            Check(menuRows[0] == "Menu" && menuRows.SkipWhile(x => x == "Menu").Count() == 4 && menuRows.SkipWhile(x => x == "Menu").All(x => x == "General"), "the menu's page opens on its own rows; the ones from General follow");
            Check(ModFacts.SettingsOf(store, lib.Read().First(m => m.Name == "Feature/Lantern/Fps")) == fps, "a switch of the tool leads to its settings");
            var keys = new KeybindStore(g.Dir);
            keys.Reload(lib, store);
            var open = keys.Entries.First(e => e.Id == "Menu:Menu.Key");
            Check(open.ModKey == "Lantern" && open.ModDisplayName == "Mod Menu" && open.IsModEnabled, "the menu's key is the tool's");

            // ---- a profile from before, while the game runs
            try {
                var old = new ModProfile { Id = "custom:old", Name = "Old" };
                old.Modules["Feature/EngineFix/Glow"] = false;
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "Overlay", Key = "FpsCounter", Value = "1" });
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "ExtraPerf", Key = "Preset", Value = "2" });
                LiveBridge.GameRunningOverride = () => true;
                ProfileStore.Apply(old, lib, store);
                string ini = g.Get(ModCatalog.MenuDir + "/Nioh3Menu.ini");
                Check(ini.Contains("Glow=0") && ini.Contains("FpsCounter=1") && g.Get("Performance/EngineFix/Nioh3EngineFix.ini").Contains("Preset=2"), "a profile from before still switches and sets everything");
                Check(File.Exists(g.At(ModCatalog.MenuDir + "/" + LiveBridge.ReloadTriggerFile)) && File.Exists(g.At("Performance/EngineFix/" + LiveBridge.ReloadTriggerFile)),
                    "the running game is told beside every settings file that changed");
            } finally { LiveBridge.GameRunningOverride = over; }

            // ---- a report
            g.Put(ModCatalog.MenuDir + "/Lantern.log", "line one\r\nline two\r\nline three\r\nline four " + Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "x") + "\r\n");
            g.Put("Mods/Tools/Quiet/Quiet.log", "quiet tool\r\n");
            g.Put("Mods/Loud/Loud.dll", "DLL");
            g.Put("Mods/Loud/manifest.ini", "[Mod]\r\nName=Loud\r\nDll=Loud.dll\r\nLogIn=root\r\nReportFile=Loud-notes.txt\r\n");
            g.Put("Loud.log", "loud game log\r\n");
            g.Put("Loud-notes.txt", "loud notes\r\n");
            g.Put("Mods/Sly/Sly.dll", "DLL");
            g.Put("Mods/Sly/manifest.ini", "[Mod]\r\nName=Sly\r\nDll=Sly.dll\r\nLog=../../secret.txt\r\n");
            g.Put("secret.txt", "not a log of it\r\n");
            g.Put("Nioh3EngineFix.log", "engine fix log\r\n");
            string report = ReportSender.BuildSnapshot(g.Dir, lib, null, null, null);
            Check(report.Contains("line four") && report.Contains("line two") && !report.Contains("line one") && !report.Contains(Path.GetFileName(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)) + Path.DirectorySeparatorChar + "x"), "a report has the newest lines of the tool's log, without private names");
            Check(ReportSender.SourceLine(false, new ReportSender.Origin()) == "Source: Mod Forge Linux - Report a problem window" && report.Contains(ReportSender.SourceLine(ForgePath.Windows, new ReportSender.Origin())), "a report says which Mod Forge made it");
            string state = Path.Combine(temp, "report-state");
            report = ReportSender.BuildSnapshot(g.Dir, lib, null, null, null, new ReportSender.Origin { Settings = Path.Combine(state, "folder.txt") }, null) + report;
            Check(report.Contains(" in " + ReportSender.Short(Path.Combine(state, "crashes")) + ", newest 3)"), "and where its crash logs are");
            Check(ReportSender.Short(Path.Combine(state, "crashes"), state + Path.DirectorySeparatorChar, "$HOME") == "$HOME" + Path.DirectorySeparatorChar + "crashes" && ReportSender.Short(state + "2", state, "$HOME") == state + "2", "without the name of the player");
            Check(new[] { "quiet tool", "loud game log", "loud notes", "engine fix log" }.All(report.Contains) && !report.Contains("not a log of it"), "and of every module's log its manifest names, never a file elsewhere");
        }
    }
}
