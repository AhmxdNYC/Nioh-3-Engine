using System;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // Numbers in an ini that nobody describes: the range is a guess from the value, so it limits nothing. A range that is stated does.
        static void GuessedNumberTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var g = new FakeGame(temp, "guessed-numbers");
                g.Put("Nioh3Engine.asi", "ENGINE");
                g.Put("plugins/Morph.dll", "DLL");
                const string ini = "; mine\r\n[General]\r\nPower = 4\r\nSpeed=2\r\nStrength=0.35\r\nOdd=123   ; as I like it\r\nFine=0.07\r\nShift=-3\r\nLong=5.00\r\n";
                g.Put("plugins/Morph.ini", ini);
                g.Put("Mods/Extra/Extra.dll", "DLL");
                g.Put("Mods/Extra/manifest.ini", "[mod]\r\nname=Extra\r\ndll=Extra.dll\r\nini=Extra.ini\r\n[row]\r\nsection=Main\r\nkey=Level\r\nlabel=Level\r\ntype=slider\r\nmin=0\r\nmax=9\r\nstep=1\r\ndefault=3\r\n"
                    + "[row]\r\nsection=Main\r\nkey=Open\r\nlabel=Open\r\ntype=slider\r\nmin=0\r\nstep=1\r\ndefault=3\r\n");
                g.Put("Mods/Extra/Extra.ini", "[Main]\r\nLevel=3\r\nOpen=3\r\n");
                var host = new FakeHost();
                Func<SettingsPage> open = () => {
                    var session = new ForgeSession(Path.Combine(temp, "guessed-state", "folder.txt"));
                    var made = new SettingsPage(session, host);
                    session.Open(g.Dir, false);
                    return made;
                };
                var page = open();
                Func<string, SettingRow> row = key => {
                    var at = page.Opened.Settings.Categories.SelectMany(c => c.Items.Select(i => new { c, i })).First(x => x.i.Key == key && (x.i.IniDisplay.EndsWith("Morph.ini") || x.i.IniDisplay.EndsWith("Extra.ini")));
                    page.Select(at.c.Id);
                    return page.Groups.SelectMany(x => x.Rows).First(r => r.Id.EndsWith("\u001f" + key));
                };
                Func<string, bool> file = text => g.Get("plugins/Morph.ini") == text;

                foreach (string key in new[] { "Power", "Speed", "Strength", "Odd", "Fine", "Shift", "Long" }) Check(row(key).Kind == SettingKind.Number && row(key).Max > row(key).Min, key + " has a slider with a guessed range");
                Check(row("Odd").Text == "123" && row("Fine").Text == "0.07" && row("Long").Text == "5.00", "a value between the steps of the slider is shown as it is");
                row("Odd").SetNumber(row("Odd").Number);
                row("Fine").SetNumber(row("Fine").Number);
                Check(file(ini), "opening the page and letting go of a slider where it was change nothing in the file");
                row("Power").SetText("6");
                string now = ini.Replace("Power = 4", "Power = 6");
                Check(file(now), "saving another setting leaves every value byte for byte");

                double max = row("Speed").Max;
                Action<string, string> type = (text, saved) => {
                    string was = row("Speed").Item.Value;
                    row("Speed").SetText(text);
                    now = now.Replace("Speed=" + was + "\r", "Speed=" + saved + "\r");
                    Check(file(now) && row("Speed").Text == saved && row("Speed").ErrorText == null, "typed " + text + ": saved as " + saved);
                };
                type("500", "500");
                Check(max < 500 && row("Speed").Max == 500 && row("Speed").Number == 500, "the slider stretches to it");
                type("-40", "-40");
                Check(row("Speed").Min == -40 && row("Speed").Number == -40, "also below zero");
                type("0.123456789", "0.123456789");
                type("1,5", "1.5");
                type("99999999999999999999", "99999999999999999999");
                type("auto", "auto");
                Check(row("Speed").Kind == SettingKind.Text, "a word makes it a text, as at the next start");
                type("7", "7");
                Check(row("Speed").Kind == SettingKind.Number, "a number makes it a number again");
                type("", "");
                type("2", "2");
                row("Speed").SetText("500");
                page = open();
                Check(row("Speed").Text == "500" && row("Speed").Max >= 500, "after the next start it is still there");
                row("Speed").SetNumber(row("Speed").Max + 100);
                Check(row("Speed").Number == row("Speed").Max, "the slider and its buttons stay in its range");

                g.Put("plugins/Morph.ini", ini);
                if (File.Exists(g.At("shrine-defaults.json"))) File.Delete(g.At("shrine-defaults.json"));
                page = open();
                row("Odd").SetText("9");
                row("Odd").Reset();
                Check(file(ini), "Reset brings back the very value there was, also one between the steps");

                row("Level").SetText("50");
                Check(row("Level").Number == 9 && g.Get("Mods/Extra/Extra.ini").Contains("Level=9") && row("Level").Max == 9, "a range the manifest states limits what is typed");
                row("Level").SetText("auto");
                Check(row("Level").ErrorText == "\"auto\" is not a number. It goes from 0 to 9.", "and a word is refused: " + row("Level").ErrorText);
                row("Open").SetText("250");
                Check(g.Get("Mods/Extra/Extra.ini").Contains("Open=250") && row("Open").Max == 250, "an end the manifest leaves out limits nothing");
                row("Open").SetText("-5");
                Check(g.Get("Mods/Extra/Extra.ini").Contains("Open=0"), "the end it states does");
                g.Put("Mods/Extra/Extra.ini", "[Main]\r\nLevel=40\r\nOpen=3\r\n");
                page = open();
                row("Level").SetNumber(row("Level").Number);
                Check(g.Get("Mods/Extra/Extra.ini").Contains("Level=40"), "a value beyond a stated range stays until the player changes it");
                row("Level").SetText("9");
                Check(g.Get("Mods/Extra/Extra.ini").Contains("Level=9"), "and the end of the range can be typed then");
            } finally { LiveBridge.GameRunningOverride = over; }
        }

        static FakeGame PageGame(string temp, string name, FakeHost host, out ForgeSession session) {
            var g = new FakeGame(temp, name);
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("EngineFix");
            g.Menu("[Menu]\r\nKey=F10\r\n");
            g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
            g.Put("other.asi", "A");
            g.Put("other.ini", "[Keys]\r\nToggleKey = F10\r\n[Main]\r\nTitle = hello\r\nAmount = 5\r\n");
            session = new ForgeSession(Path.Combine(temp, name + "-state", "folder.txt"));
            session.Prefs.LaunchWithGame = false;
            return g;
        }

        static SettingRow Row(SettingsPage page, string name) { return page.Groups.SelectMany(g => g.Rows).FirstOrDefault(r => r.Name == name); }

        static void SettingsPageTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            string saves = SaveSnapshotStore.GameFolder;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                ForgeSession session;
                var g = PageGame(temp, "settings-page", host, out session);
                var page = new SettingsPage(session, host);
                Check(!page.Ready && page.EmptyText == "Choose the game folder to view and edit mod settings." && page.CountText == "0 settings", "settings page without a game folder says to choose one");
                session.Open(g.Dir, false);
                Check(page.Ready && page.Nav.Count > 0 && page.Groups.Count == 1 && page.Groups[0].Title == null && page.CanOpenFile, "the first settings page is open: " + page.Title);
                var mod = page.Nav.First(n => n.HasPages);
                Check(mod.Open && mod.HasSelected && !mod.Selected && mod.Pages.Count(p => p.Selected) == 1, "the open page is marked in the list on the left");
                mod.Pick();
                Check(!mod.Open && mod.Pages.Count == 0, "a click on an open mod closes it");
                mod.Pick();

                var toggle = session.Settings.Categories.SelectMany(c => c.Items.Select(i => new { c, i })).First(x => x.i.Kind == SettingKind.Toggle && !x.i.Experimental);
                page.Select(toggle.c.Id);
                page.SetAdvanced(true);
                var row = page.Groups.SelectMany(x => x.Rows).First(r => r.Kind == SettingKind.Toggle);
                var list = page.Groups;
                bool was = row.On;
                int raised = 0;
                row.PropertyChanged += (s, e) => raised++;
                row.Toggle();
                Check(row.On != was && raised == 1 && host.Said.Contains(row.Name) && ReferenceEquals(list, page.Groups) && ReferenceEquals(row, page.Groups.SelectMany(x => x.Rows).First(r => r.Id == row.Id)), "a switched setting is saved, and the list stays the same object");
                page.Refresh();
                Check(row.On != was && row.CanReset, "the new value is in the file");
                row.Reset();
                Check(!row.CanReset, "Reset brings back the default");

                var number = session.Settings.Categories.SelectMany(c => c.Items.Select(i => new { c, i })).First(x => x.i.Kind == SettingKind.Number && x.c.Items.Count(i => i.Section == x.i.Section && i.Key == x.i.Key) == 1);
                page.Reveal(number.c.Id + "\u001f" + number.i.Section + "\u001f" + number.i.Key);
                var slider = page.Groups.SelectMany(x => x.Rows).FirstOrDefault(r => r.Id.EndsWith("\u001f" + number.i.Section + "\u001f" + number.i.Key));
                Check(slider != null, "going to a setting opens its page and section: " + number.i.Label);
                slider.SetNumber(slider.Max + 100);
                Check(slider.Number == slider.Max, "a number stays inside its limits");
                raised = 0;
                slider.PropertyChanged += (s, e) => raised++;
                slider.SetNumber(slider.Max);
                Check(raised > 0, "letting go of the slider without a change moves it back");
                slider.SetText("abc");
                Check(slider.ErrorText != null && slider.Number == slider.Max, "a typed word is refused under the row: " + slider.ErrorText);
                slider.SetText(slider.TextOf(slider.Min));
                Check(slider.ErrorText == null && slider.Number == slider.Min, "a typed number is saved");
                File.SetAttributes(number.i.IniPath, FileAttributes.ReadOnly);
                double before = slider.Number;
                slider.SetNumber(slider.Max);
                File.SetAttributes(number.i.IniPath, FileAttributes.Normal);
                Check(slider.ErrorText == null || slider.Number == before, "a value that cannot be saved stays the old one (" + (slider.ErrorText ?? "saved") + ")");

                // The Hotkeys page listens to the same changes. It must not read the settings under the page's feet.
                var hotkeys = new HotkeysPage(session, host);
                foreach (double n in new[] { slider.Max, slider.Min, slider.Max }) {
                    slider.SetNumber(n);
                    Check(slider.Number == n && page.Groups.SelectMany(x => x.Rows).First(r => r.Id == slider.Id).Number == n, "with the Hotkeys page open too, a row shows its new value: " + slider.TextOf(n));
                }
                Check(!page.RefreshIfChanged() && !hotkeys.RefreshIfChanged(), "nothing changed on the disk: no page reads it again");
                g.Put("copied-by-hand.asi", "NEW");
                Check(page.RefreshIfChanged() && !page.RefreshIfChanged(), "a mod that was copied in by hand is seen");
                session.SyncSettings();
                Check(page.RefreshIfChanged(), "settings that were read again on another page are drawn again");

                foreach (string file in new[] { "Performance/EngineFix/Nioh3EngineFix.ini", "Mods/Tools/Menu/Nioh3Menu.ini" }) {
                    g.Put(file, g.Get(file) + "\r\n; changed by the game\r\n");
                    page.SetAdvanced(!page.Advanced);
                    hotkeys.SetShowDisabled(!hotkeys.ShowDisabled);
                    Check(hotkeys.RefreshIfChanged() && !hotkeys.RefreshIfChanged() && page.RefreshIfChanged(), "a file that changed is read, also when the page was drawn again before: " + file);
                }

                string pageBefore = page.Title;
                page.Search = "title";
                page.Search = "";
                Check(page.Title == pageBefore, "a search does not change which page is open");
                page.Search = "zz no such setting";
                Check(page.Groups.Count == 0 && page.EmptyText.StartsWith("No settings match") && page.Title.StartsWith("Search results"), "a settings search without a hit says so");
                page.Search = "title";
                Check(page.Groups.Count > 0 && page.Groups.All(x => x.Title != null) && !page.CanReset, "search hits say which page they are from");
                page.OpenFile();
                Check(host.Opened == null || host.Opened.Page == ForgeLink.Document, "the settings file opens through the window");
            } finally { LiveBridge.GameRunningOverride = over; SaveSnapshotStore.GameFolder = saves; }
        }

        // Jumpscare is only turned on by its own switch.
        static void OptInMenuTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            string saves = SaveSnapshotStore.GameFolder;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                ForgeSession session;
                var g = PageGame(temp, "opt-in", host, out session);
                g.Module("Jumpscare");
                g.Module("BossRush");
                session.Open(g.Dir, false);
                var page = new ModsPage(session, host) { Worker = work => work() };
                var library = session.Library;
                foreach (var m in library.Read().Where(m => m.IsModule)) library.SetEnabled(m, false);
                page.Refresh();
                Func<string, ModGroup> with = mod => page.Groups.First(x => x.All.Any(m => m.ModuleKey == mod));
                Func<string, ForgeMenuItem> turnOn = mod => ItemOf(with(mod).Menu(), "Turn all on");
                Check(turnOn("Jumpscare").Enabled && turnOn("Jumpscare").Tip == "Mods that are off by default stay off", "Turn all on says that Jumpscare stays off");
                turnOn("Jumpscare").Run();
                var left = with("Jumpscare").All.Where(m => !m.Enabled).Select(m => m.ModuleKey ?? m.FeatureKey).ToArray();
                Check(string.Join(",", left.OrderBy(k => k, StringComparer.Ordinal)) == "ControllerDisplay,HideGameHud,InputDisplay,Jumpscare" && !turnOn("Jumpscare").Enabled && turnOn("Jumpscare").Tip != null, "and it is grey when only such mods are left: " + string.Join(",", left));
                var other = page.Groups.FirstOrDefault(x => x.All.Count > 0 && x.All.All(m => m.ModuleKey != "Jumpscare"));
                Check(other != null && ItemOf(other.Menu(), "Turn all on").Tip == null, "Turn all on has no note in a group without such a mod");
                Func<string> on = () => string.Join(",", library.Read().Where(m => m.Enabled && m.IsModule).Select(m => m.ModuleKey).OrderBy(k => k, StringComparer.Ordinal).ToArray());
                page.DisableAll();
                Check(on() == "" && page.CountToSwitch(false, false) == 0 && page.CountToSwitch(true, false) > 0, "all off");
                page.EnableAll();
                Check(on().Contains("BossRush") && !on().Contains("Jumpscare") && host.Said.EndsWith(" 4 mods that are off by default stay off.") && page.CountToSwitch(true, false) == 0, "Enable all mods leaves Jumpscare off and says so: " + host.Said);
                library.SetEnabled(library.Read().First(m => m.ModuleKey == "Jumpscare"), true);
                page.Refresh();
                page.EnableAll();
                Check(on().Contains("Jumpscare") && host.Said == "Enabled 0 mods. 3 mods that are off by default stay off.", "one that the player turned on stays on: " + host.Said);

                // switches inside a mod: Hide game HUD and the like
                g.Menu("[Menu]\r\nInputDisplay=1\r\nGameMenuRepeat=1\r\n");
                page.Refresh();
                Func<string> hud = () => string.Join(",", library.Read().Where(m => m.IsFeature && m.Enabled).Select(m => m.FeatureKey).OrderBy(k => k, StringComparer.Ordinal).ToArray());
                string was = on(), had = hud();
                page.DisableAll();
                Check(on() == "" && hud() == "", "Disable all mods turns them all off: " + on() + hud());
                var next = new ForgeSession(session.SettingsPath);
                next.Open(g.Dir, false);
                page = new ModsPage(next, host) { Worker = work => work() };  // Mod Forge was closed in between
                page.Refresh();
                Check(page.CountToSwitch(true, false) > 0, "there is something to turn on again");
                page.EnableAll();
                Check(on() == was && hud() == had && had.Contains("InputDisplay") && !hud().Contains("HideGameHud"), "Enable all mods brings back what was on, and nothing else that is off by default: " + on() + " " + hud());
                Check(host.Said.EndsWith(" 2 mods that are off by default stay off.") && page.CountToSwitch(true, false) == 0, "and counts the others: " + host.Said);

                page.DisableAll();
                var input = page.Groups.SelectMany(x => x.All).First(m => m.FeatureKey == "InputDisplay");
                library.Toggle(library.Read().First(m => m.Name == input.Name));
                page.Refresh();
                page.ExpandAll();
                RowOf(page, input.Name).Toggle();  // off again, by hand
                page.EnableAll();
                Check(!hud().Contains("InputDisplay") && on().Contains("Jumpscare"), "one that was switched by hand since then stays as the player left it: " + hud());

                var tool = page.Groups.First(x => x.All.Any(m => m.FeatureKey == "HideGameHud"));
                ItemOf(tool.Menu(), "Turn all off").Run();
                tool = page.Groups.First(x => x.All.Any(m => m.FeatureKey == "HideGameHud"));
                ItemOf(tool.Menu(), "Turn all on").Run();
                Check(hud().Contains("GameMenuRepeat") && !hud().Contains("HideGameHud") && host.Said.Contains("mods that are off by default stay off."), "Turn all on of a group leaves them off too: " + hud() + " " + host.Said);
            } finally { LiveBridge.GameRunningOverride = over; SaveSnapshotStore.GameFolder = saves; }
        }

        // Reset asks first, says how many settings change, and changes only what its button names.
        static void SettingsResetTests(string temp) {
            ResetAllTests(temp);
            var over = LiveBridge.GameRunningOverride;
            string saves = SaveSnapshotStore.GameFolder;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                ForgeSession session;
                var g = PageGame(temp, "settings-reset", host, out session);
                var text = new System.Text.StringBuilder();
                foreach (string part in new[] { "One", "Two" }) {
                    text.Append("[" + part + "]\r\n");
                    for (int i = 0; i < 20; i++) text.Append("Value" + part + i + " = 5\r\n");
                }
                g.Put("long.asi", "L");
                g.Put("long.ini", text.ToString());
                session.Open(g.Dir, false);
                var page = new SettingsPage(session, host);
                var cat = session.Settings.Categories.First(c => c.Items.Any(i => i.Key == "ValueOne0"));
                Func<string, SettingItem> item = key => session.Settings.Categories.SelectMany(c => c.Items).First(i => i.Key == key);
                foreach (string key in new[] { "ValueOne0", "ValueOne1", "ValueTwo0" }) session.Settings.SetValue(item(key), "7");
                item("ValueOne1").Experimental = true;
                page.Select(cat.Id);
                page.PickSection("One");
                Check(page.ResetText == "Reset section" && page.CanReset && page.CanResetPage, "with an open section the button says Reset section");
                host.Answer = new ForgeAnswer { Yes = false };
                page.Reset();
                Check(host.Asked.Title == "Reset section?" && host.Asked.Text.StartsWith("2 settings of One (") && host.Asked.Text.Contains("1 of them is an advanced setting that is not on screen now")
                    && item("ValueOne0").Value == "7", "it asks first, and No changes nothing: " + host.Asked.Text.Replace("\n", " "));
                host.Answer = new ForgeAnswer { Yes = true };
                page.Reset();
                Check(item("ValueOne0").Value == "5" && item("ValueOne1").Value == "5" && item("ValueTwo0").Value == "7" && g.Get("long.ini").Contains("ValueTwo0 = 7") && !g.Get("long.ini").Contains("ValueOne0 = 7"),
                    "Reset section resets that section and its advanced settings, and no other section");
                host.Asked = null;
                page.Reset();
                Check(host.Asked == null && host.Said.Contains("already has its default values"), "with nothing to change there is no question");
                page.ResetPage();
                Check(host.Asked != null && host.Asked.Title == "Reset page?" && host.Asked.Text.StartsWith("1 setting of ") && item("ValueTwo0").Value == "5", "Reset page is its own action, with the same question");
                page.PickSection("__ALL__");
                Check(page.ResetText == "Reset page" && !page.CanResetPage, "with all sections open the button says Reset page");
            } finally { LiveBridge.GameRunningOverride = over; SaveSnapshotStore.GameFolder = saves; }
        }

        // "Reset all mods": the settings of every mod, and nothing that is no setting to the player.
        static void ResetAllTests(string temp) {
            using (var f = new ShellFixture(temp, "reset-all", null)) {
                var g = f.Game;
                Action<string, string, string> mod = delegate(string source, string name, string ini) {
                    g.Module(name);
                    string dir = ModCatalog.ShippedFind(name).Dir + "/";
                    g.Put(dir + "manifest.ini", File.ReadAllText(FindRepoFile("mod/" + source + "/manifest.ini")));
                    g.Put(dir + "Nioh3" + name + ".ini", ini);
                };
                string enemy = "[AiMaster]\r\nEnable=1\r\nStrength=2\r\n\r\n[Spawns]\r\nWorldCode=ABC\r\n", trials = "[ComboTrials]\r\nAuthor=Me\r\nHotKeyShift=1\r\nHotKey=F9\r\n";
                mod("enemyai", "EnemyAI", enemy);
                mod("combotrials", "ComboTrials", trials);
                mod("stylemeter", "StyleMeter", "; mine\r\n[StyleMeter]\r\nShowMeter=0\r\nAlwaysOn=1\r\n");
                g.Put(ModCatalog.MenuDir + "/Nioh3Menu.ini", "[Menu]\r\nKey=F7\r\nInputDisplay=1\r\nHideGameHud=1\r\n");
                g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[General]\r\nEnabled=0\r\n\r\n[ExtraPerf]\r\nPreset=0\r\nXPRT=2\r\n");
                g.Put("Performance/EngineFix/manifest.ini", File.ReadAllText(FindRepoFile("mod/Nioh3EngineFix/manifest.ini")));
                g.Put("other.asi", "O");
                g.Put("other.ini", "[Main]\r\nSpeed = 5\r\nenabled_at_start = 1\r\n");
                g.Put("Mods/StyleMeter/Nioh3Training_scores.tsv", "best");
                f.Shell.Session.Open(g.Dir, false);
                var settings = f.Shell.Session.Settings;
                Func<string, string, SettingItem> item = (section, key) => f.Shell.Session.Settings.Categories.SelectMany(c => c.Items).First(i => i.Section == section && i.Key == key);
                settings.SetValue(item("Main", "Speed"), "9");
                settings.SetValue(item("Main", "enabled_at_start"), "0");
                var before = Everything(g.Dir);
                Func<string> changed = () => Changes(before, Everything(g.Dir)).Replace('\\', '/');

                f.Host.Answer = new ForgeAnswer { Yes = false };
                ItemOf(f.Shell.Menu, "Reset all mods...").Run();
                Check(f.Host.Asked.Title == "Reset all mods?" && f.Host.Asked.Text.StartsWith("4 settings of 3 mods go back to their defaults") && f.Host.Asked.Yes == "Reset 4 settings" && changed() == "",
                    "it says how many settings and mods change, and No changes nothing: " + f.Host.Asked.Text.Replace("\n", " ") + " " + changed());

                // a file that cannot be written: everything is as it was
                f.Host.Answer = new ForgeAnswer { Yes = true };
                string last = g.At("other.ini");
                File.SetAttributes(last, FileAttributes.ReadOnly);
                using (ForgePath.Windows ? new FileStream(last, FileMode.Open, FileAccess.Read, FileShare.Read) : null) {
                    if (ForgePath.Windows) {
                        f.Shell.Settings.ResetAllMods();
                        Check(g.Get("Mods/EnemyAI/Nioh3EnemyAI.ini") == enemy && g.Get("Mods/StyleMeter/Nioh3StyleMeter.ini").Contains("AlwaysOn=1") && f.Host.Said.Contains("Everything is as it was before"), "all or nothing: " + f.Host.Said);
                        Check(item("AiMaster", "Strength").Value == "2", "and the page shows the values that are still there");
                    }
                }
                File.SetAttributes(last, FileAttributes.Normal);
                foreach (string d in Directory.GetDirectories(g.Dir, SettingsResetAll.BackupPrefix + "*")) Directory.Delete(d, true);

                string scores = g.Get("Mods/StyleMeter/Nioh3Training_scores.tsv");
                f.Shell.Settings.ResetAllMods();
                Check(f.Host.Said.StartsWith("Reset 4 settings of 3 mods to default. The old files are in " + SettingsResetAll.BackupPrefix), "it says what it did: " + f.Host.Said);
                Check(g.Get("Mods/StyleMeter/Nioh3StyleMeter.ini") == "; mine\r\n[StyleMeter]\r\nShowMeter=1\r\nAlwaysOn=0\r\n" && g.Get("other.ini").Contains("Speed = 5"), "the settings are at their defaults, the comments stay: " + g.Get("other.ini"));
                Check(g.Get("Mods/EnemyAI/Nioh3EnemyAI.ini") == enemy.Replace("Strength=2", "Strength=1"), "the switch of Enemy AI and the share code stay: " + g.Get("Mods/EnemyAI/Nioh3EnemyAI.ini"));
                Check(g.Get("Mods/ComboTrials/Nioh3ComboTrials.ini") == trials, "the name in trial codes and the hotkey stay");
                Check(g.Get(ModCatalog.MenuDir + "/Nioh3Menu.ini") == "[Menu]\r\nKey=F7\r\nInputDisplay=1\r\nHideGameHud=1\r\n" && g.Get("Performance/EngineFix/Nioh3EngineFix.ini").Contains("Enabled=0") && g.Get("Performance/EngineFix/Nioh3EngineFix.ini").Contains("XPRT=2"),
                    "the menu key and the switches on the mod cards stay");
                Check(g.Get("other.ini").Contains("enabled_at_start = 0") && scores == g.Get("Mods/StyleMeter/Nioh3Training_scores.tsv"), "a mod that starts off stays so, and scores are not touched");
                string backup = Directory.GetDirectories(g.Dir, SettingsResetAll.BackupPrefix + "*").Single();
                Check(File.ReadAllText(Path.Combine(backup, "Mods", "EnemyAI", "Nioh3EnemyAI.ini")) == enemy && Directory.GetFiles(backup, "*", SearchOption.AllDirectories).Length == 3, "the old files are in the backup");
                Check(ForgeFolders.Resolve(g.Dir, f.Settings).Any(l => l.Path == backup), "and the Folders page shows it");
                f.Host.Asked = null;
                f.Shell.Settings.ResetAllMods();
                Check(f.Host.Asked == null && f.Host.Said == "All mods already have their default settings.", "a second time there is nothing to ask: " + f.Host.Said);

                settings.SetValue(item("StyleMeter", "AlwaysOn"), "1");
                f.Pids = new[] { 4242 };
                f.Shell.Settings.ResetAllMods();
                Check(g.Get("Mods/StyleMeter/Nioh3StyleMeter.ini").Contains("AlwaysOn=0") && f.Host.Said.StartsWith("Reset 1 setting of 1 mod to default. ") && f.Host.Said.Contains("next launch"), "it works while the game runs, as Reset page does: " + f.Host.Said);
            }
        }

        // Every changed setting is one line in the activity log: a slider when it is let go or stepped to its place, not each step.
        static void SettingLogTests(string temp) {
            using (var f = new ShellFixture(temp, "setting-log", null)) {
                f.Shell.Session.Open(f.Game.Dir, false);
                f.Shell.Go(ForgeLink.Settings);
                var page = f.Shell.Settings;
                page.SetAdvanced(true);
                Func<SettingKind, SettingRow> row = delegate(SettingKind kind) {
                    foreach (var c in f.Shell.Session.Settings.Categories) foreach (var i in c.Items) {
                        if (i.Kind != kind || kind == SettingKind.Choice && i.Choices.Count < 2 || kind == SettingKind.Number && i.Hi - i.Lo < 3 * i.Step) continue;
                        string id = c.Id + "\u001f" + i.Section + "\u001f" + i.Key;
                        page.Reveal(id);
                        var found = page.Groups.SelectMany(x => x.Rows).FirstOrDefault(r => r.Id == id);
                        if (found != null) return found;
                    }
                    return null;
                };
                Func<string[]> log = () => ActivityLog.ReadMatching(f.Game.Dir, l => l.Contains("[SETTING_CHANGE]"), 100).Select(l => l.Substring(l.IndexOf(']') + 2)).ToArray();
                Func<SettingRow, string> line = r => r.Item.Section + "." + r.Item.Key + "=" + r.Item.Value;

                var list = row(SettingKind.Choice);
                list.Pick(list.Selected == 0 ? 1 : 0);
                Check(log().SequenceEqual(new[] { line(list) }), "a list writes a line: " + string.Join(" ", log()));
                list.Pick(list.Selected);
                Check(log().Length == 1, "not when nothing changed");

                var slider = row(SettingKind.Number);
                slider.SetNumber(slider.Min);
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(1));
                int had = log().Length;
                for (int i = 0; i < 3; i++) slider.StepBy(1);
                Check(log().Length == had, "a slider that still moves writes nothing");
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(2));
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(3));
                Check(log().Length == had + 1 && log().Last() == line(slider), "then one line with where it stopped: " + log().Last());
                slider.StepBy(1);
                slider.StepBy(-1);
                f.Shell.Tick(DateTime.UtcNow.AddMinutes(4));
                Check(log().Length == had + 1, "none when it is back where it was");
                slider.StepBy(-1);
                string moved = line(slider);
                list = row(SettingKind.Choice);
                list.Pick(list.Selected == 0 ? 1 : 0);
                Check(log().Length == had + 3 && log()[had + 1] == moved && log()[had + 2] == line(list), "another change comes after it in the log");
                slider = row(SettingKind.Number);
                slider.StepBy(1);
                moved = line(slider);
                f.Shell.Stop();
                Check(log().Last() == moved, "closing the window does not lose it");
            }
        }

        // Keys that only some mods read by themselves: Ctrl, Shift and Alt, and Backspace, which else means "no key".
        static void LoneKeyTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                ForgeSession session;
                var g = PageGame(temp, "lone-keys", host, out session);
                g.Put("plugins/YokaiMorphRevival.dll", "DLL");
                g.Put("plugins/YokaiMorphRevival.ini", "[General]\r\n");
                var page = new HotkeysPage(session, host);
                session.Open(g.Dir, false);
                Func<HotkeyRow> yokai = () => page.Groups.SelectMany(x => x.Rows).First(r => r.Id.StartsWith("YokaiMorphRevival:General."));
                page.SetShowDisabled(true);
                string key = yokai().Id.Substring("YokaiMorphRevival:General.".Length);
                foreach (var pair in new[] { new[] { 0xA2, 0xA2 }, new[] { 0xA1, 0xA1 }, new[] { 0x10, 0xA0 } }) {
                    yokai().Listen();
                    page.PressKey(pair[0], pair[0] == 0xA2, pair[0] != 0xA2, false);
                    Check(page.Capture == null && yokai().KeyText == KeyMap.VkToDisplay(pair[1]) && g.Get("plugins/YokaiMorphRevival.ini").Contains(key + "=" + KeyMap.VkToIniName(pair[1])), "a key that is only a modifier elsewhere: " + yokai().KeyText + " " + (page.Capture == null ? "" : page.Capture.ErrorText));
                }
                yokai().Listen();
                Check(page.Capture.Allowed.Contains("Ctrl, Shift or Alt alone"), "the page says so: " + page.Capture.Allowed);
                var back = page.Capture.Offers.FirstOrDefault(o => o.Vk == 8);
                Check(back != null && back.Text == "Use Backspace", "Backspace is offered as a key");
                if (back != null) back.Use();
                Check(page.Capture == null && yokai().KeyText == "Backspace", "and is set: " + yokai().KeyText);
                yokai().Listen();
                page.PressKey(8, false, false, false);
                Check(page.Capture == null && yokai().KeyText == "Off", "pressed, it still means no key: " + yokai().KeyText);
                var menu = page.Groups.SelectMany(x => x.Rows).First(r => r.Id == "Menu:Menu.Key");
                menu.Listen();
                page.PressKey(0xA2, true, false, false);
                Check(page.Capture != null && page.Capture.ErrorText == null && page.Capture.Offers.All(o => o.Vk != 8) && !page.Capture.Allowed.Contains("alone"), "a mod that does not read them is not offered them");
                page.Capture.TurnOff();
                Check(page.Capture == null, "Turn off ends the waiting");
            } finally { LiveBridge.GameRunningOverride = over; }
        }

        static void HotkeysPageTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            string saves = SaveSnapshotStore.GameFolder;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var host = new FakeHost();
                ForgeSession session;
                var g = PageGame(temp, "hotkeys-page", host, out session);
                var page = new HotkeysPage(session, host);
                Check(!page.Ready && page.SummaryText == "0 shortcuts" && page.EmptyText.StartsWith("Choose the game folder"), "hotkeys page without a game folder says to choose one");
                session.Open(g.Dir, false);
                var rows = page.Groups.SelectMany(x => x.Rows).ToList();
                var menu = rows.First(r => r.Id == "Menu:Menu.Key");
                Check(string.Join(",", rows.Where(r => r.Id.StartsWith("Menu:Menu.")).Take(3).Select(r => r.KeyText).ToArray()) == "F10,Start \u00d73,Esc \u00d73", "the menu's keys come in the core's order");
                Check(page.Conflicts.Count == 1 && page.Badge == "1" && page.SummaryTone == Tone.Warn && page.Conflicts[0].Title.StartsWith("F10 is used by ") && menu.TagText == "Conflict" && menu.TagIsLink, "two mods on F10 are a conflict: " + page.SummaryText);
                menu.FollowTag();
                Check(host.Opened.Page == ForgeLink.Hotkeys && host.Opened.Target != menu.Id && host.Opened.Target != null, "the conflict label goes to the other key");

                menu.Listen();
                Check(page.Capture != null && menu.IsListening && menu.KeyText == "Press key…" && page.Capture.Title.Contains(menu.Name), "it waits for the new key");
                page.PressKey(17, true, false, false);
                Check(page.Capture != null && page.Capture.ErrorText == null, "Ctrl alone is not a key yet");
                foreach (int vk in new[] { 0x41, 0x28 }) {
                    page.PressKey(vk, false, false, false);
                    Check(page.Capture != null && page.Capture.ErrorText != null && page.Capture.ErrorText == KeyMap.VkToDisplay(vk) + " does not work here." && page.Capture.Text.StartsWith("Current key: F10") && menu.IsListening, "a key the mod cannot use is refused with a reason, and it goes on waiting: " + page.Capture.ErrorText);
                }
                var list = page.Groups;
                page.PressKey(0x78, false, false, false);
                Check(page.Capture == null && menu.KeyText == "F9" && menu.ChangedText == "F10 → F9" && page.Conflicts.Count == 0 && page.Badge == null && ReferenceEquals(list, page.Groups)
                    && g.Get("Mods/Tools/Menu/Nioh3Menu.ini").Contains("F9"), "the new key is saved and the conflict is gone");
                page.ForgetChanges();
                Check(menu.ChangedText == null && menu.TagText == null && menu.CanReset, "after a while the row is a normal one again");
                menu.Reset();
                Check(menu.KeyText == "F10" && page.CanResolve, "Reset brings the default key back");
                page.ResolveAll();
                Check(page.Conflicts.Count == 0 && page.Groups.SelectMany(x => x.Rows).Any(r => r.ChangedText != null), "Auto-resolve gives one of them a free key: " + host.Said);
                Check(page.Shown != null && page.Shown.IsLit && page.Shown.ChangedText != null, "the window goes to the changed row");
                page.LightIsOut();
                Check(page.Shown == null && page.Groups.SelectMany(x => x.Rows).All(r => !r.IsLit), "after a while its light is out");

                var twice = page.Groups.SelectMany(x => x.Rows).First(r => r.Id == "Menu:Menu.KeyTripleTap");
                twice.TurnOff();
                twice.Listen();
                page.PressKey(0x28, false, false, false);
                Check(page.Capture != null && page.Capture.ErrorText != null && twice.IsListening && page.Capture.Offers.Count == 1 && page.Capture.Offers[0].Text == "Use Esc", "the menu's second key does not take the Down arrow");
                page.Capture.Offers[0].Use();
                Check(page.Capture == null && twice.KeyText == "Esc \u00d73", "Use Esc sets it and does not cancel");
                twice.Listen();
                host.Said = null;
                page.Leave();
                Check(page.Capture == null && host.Said == null, "leaving the page stops the waiting without a word");

                menu = page.Groups.SelectMany(x => x.Rows).First(r => r.Id == "Menu:Menu.Key");
                menu.Listen();
                page.PressKey(27, false, false, false);
                Check(page.Capture == null && !menu.IsListening && host.Said == "Hotkey change cancelled.", "Esc keeps the key");
                menu.Listen();
                session.Open(g.Dir, false);
                Check(page.Capture == null, "opening a game folder stops the waiting");
                page.Search = "no such key at all";
                Check(page.EmptyText.StartsWith("No shortcuts match"), "a search without a hit says so (hotkeys)");
                page.Reveal("Menu:Menu.Key");
                Check(page.Search == "" && page.Groups.Count > 0, "going to a key clears the search");
                var pad = page.Groups.SelectMany(x => x.Rows).First(r => r.IsPad);
                Check(pad.PadButtons[pad.PadSelected] == pad.KeyText && pad.KeyText == "Start \u00d73", "the list of controller keys names them as the row does");
                pad.PickPad(pad.PadButtons.ToList().FindIndex(b => b == "Off"));
                Check(!pad.CanTurnOff && pad.KeyText == "Off" && pad.PadButtons[pad.PadSelected] == "Off", "a controller key is picked from its list");
            } finally { LiveBridge.GameRunningOverride = over; SaveSnapshotStore.GameFolder = saves; }
        }
    }
}
