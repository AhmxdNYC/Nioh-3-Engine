using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    static partial class Verify {
        // On/off or a number: a setting that nobody describes must not become a switch because it is 0 or 1 at the moment, and a switch stays one.
        static void SettingKindTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                ShippedFiles(temp);
                OwnKinds(temp);
                NotEveryKeyIsAHotkey(temp);
                ShippedFileElsewhere(temp);
                ForeignIniKinds(temp);
                ForeignYamlKinds(temp);
                ColorRows(temp);
                RealColorRows(temp);
            } finally { LiveBridge.GameRunningOverride = over; }
        }

        static SettingItem Read(FakeGame g, string ini, string key) {
            return new SettingsStore(g.Dir).Categories.SelectMany(c => c.Items).First(i => i.Key == key && (i.IniDisplay ?? "").Replace('\\', '/').EndsWith(ini, StringComparison.OrdinalIgnoreCase));
        }
        static SettingItem ReadIn(FakeGame g, string section, string key) {
            return new SettingsStore(g.Dir).Categories.SelectMany(c => c.Items).First(i => i.Key == key && i.Section == section);
        }
        static List<KeybindEntry> Hotkeys(FakeGame g) {
            var keys = new KeybindStore(g.Dir);
            keys.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
            return keys.Entries;
        }
        static void Save(FakeGame g, SettingItem item, string value) { new SettingsStore(g.Dir).SetValue(item, value); }
        static readonly string[] OwnInis = { "Mods/Training/Nioh3Training.ini", "Mods/SoulCores/Nioh3SoulCores.ini", "Mods/Saves/Nioh3Saves.ini", "Mods/SkipLoadPrompt/Nioh3SkipLoadPrompt.ini" };
        static string Shipped(string file) {
            string name = Path.GetFileName(file), stem = Path.GetFileNameWithoutExtension(name);
            return File.ReadAllText(FindRepoFile("mod/" + (stem == "Nioh3Training" ? stem : stem.Substring(5).ToLowerInvariant()) + "/" + name), Encoding.UTF8);
        }

        // Type=color: the shared colours after the mod's own choices, and three sliders that are there for "My own colour" only.
        static void ColorRows(string temp) {
            ulong sum = 0;
            for (int h = 0; h < 360; h++) for (int s = 0; s <= 100; s++) for (int v = 0; v <= 100; v++) sum = (sum * 31 + (ulong)ForgeColors.Rgb(h, s, v)) & 0xFFFFFFFFFFFF;
            Check(sum == 149305487918119, "colours: every hue, saturation and brightness looks as in the game (color_calc.h)");

            var g = new FakeGame(temp, "colors");
            string ini = "Mods/SampleColors/SampleColors.ini";
            g.Put("Mods/SampleColors/manifest.ini", File.ReadAllText(FindRepoFile("launcher/forge-core-tests/sample_colors_manifest.ini"), Encoding.UTF8));
            g.Put(ini, "[Glow]\r\nPreset=3\r\n[Perfect]\r\nColor=11\r\nHue=120\r\nSaturation=100\r\nBrightness=50\r\n");
            var page = new SettingsStore(g.Dir).Categories.Single(c => c.Id == "Manifest:SampleColors");
            Func<string, string, SettingItem> row = (section, key) => page.Items.Single(i => i.Section == section && i.Key == key);
            var picks = page.Items.Where(i => i.ColorParts != null && i.Key != "OutlineColor").ToList();  // the outlines have colours of their own
            Check(picks.Count == 5 && picks[0].Section == "All" && picks.All(p => p.Kind == SettingKind.Choice && p.ColorParts.Length == 3 && page.Items.IndexOf(p.ColorParts[0]) == page.Items.IndexOf(p) + 1), "colours: the row for all, and four, each with its sliders right under it");
            var ki = row("Glow", "Preset");
            var perfect = row("Perfect", "Color");
            Check(ki.DisplayValue() == "Gold" && ki.Swatch == 0xFFC619 && ki.ColorParts.All(p => p.Tucked && !p.Shown(true)), "colours: a preset shows its swatch, no sliders");
            Check(perfect.DisplayValue() == ForgeColors.Own && perfect.Swatch == 0x008000 && perfect.ColorParts.All(p => p.Shown(false)), "colours: an own colour has its sliders and is mixed from them");
            Check(perfect.ColorParts[0].DefaultValue == "45" && ki.ColorParts[0].DefaultValue == "200" && row("Slash", "Preset").Swatch == ForgeColors.None, "colours: the hue at first is the manifest's, and what the game draws itself has no swatch");
            Save(g, ki, "11");
            Save(g, perfect, "1");
            Save(g, row("Perfect", "Hue"), "200");
            Check(g.Get(ini).Contains("[Glow]\r\nPreset=11") && g.Get(ini).Contains("Color=1\r\nHue=200"), "colours: saved as the numbers the mod reads");
            page = new SettingsStore(g.Dir).Categories.Single(c => c.Id == "Manifest:SampleColors");
            Check(row("Glow", "Preset").Swatch == ForgeColors.None && row("Glow", "Preset").DisplayValue() == "RGB" && row("Perfect", "Color").Swatch == ForgeColors.None && row("Perfect", "Hue").Tucked, "colours: RGB has no swatch, and one of the mod's own choices");
            var plan = SettingsStore.PlanReset(page, null, i => i.Shown(false));
            Check(plan.Items.Count == 5 && !plan.Text.Contains("advanced"), "colours: Reset page also puts sliders back that are not on screen: " + plan.Items.Count);

            // all at once: it goes into the numbers of the others, and one that is changed afterwards puts it back
            Action read = () => page = new SettingsStore(g.Dir).Categories.Single(c => c.Id == "Manifest:SampleColors");
            Func<string> singles = () => string.Join(" ", page.Items.Where(i => i.ColorParts != null && i.Key != "OutlineColor").Select(i => i.Value).ToArray());
            read(); Save(g, row("All", "Preset"), "2"); read();
            Check(singles() == "2 1 2 1 1", "colours: all of them red at once: " + singles());
            Check(page.Items.Count(i => i.Key == "OutlineColor" && i.Value == "1") == 2 && page.Items.Where(i => i.Key == "Outline").All(i => i.Value == i.DefaultValue), "colours: the two outline colours follow the row for all, and no outline goes on by it");
            Save(g, row("All", "Preset"), "11"); read(); Save(g, row("All", "Hue"), "60"); read();
            Check(singles() == "11 10 11 10 10" && row("Wave", "Hue").Value == "60" && row("Slash", "Preset").Swatch == ForgeColors.Rgb(60, 80, 100), "colours: all of them an own colour: " + singles());
            Save(g, row("Wave", "Preset"), "4"); read();
            Check(singles() == "0 10 11 4 10", "colours: one of them changed afterwards: " + singles());
            Save(g, row("All", "Preset"), "1"); read();
            Check(singles() == "1 0 0 0 0", "colours: all of them off: " + singles());
            Save(g, row("All", "Preset"), "0"); read();
            Check(singles() == "0 0 0 0 0", "colours: each its own leaves them alone: " + singles());

            g.Put("Mods/Tools/Menu/Nioh3Menu.dll", "DLL");
            foreach (var one in new[] { Tuple.Create("Red", 0xFF3B3B), Tuple.Create("Gold", 0xFFC619), Tuple.Create("12ab34", 0x12AB34), Tuple.Create("Rainbow", ForgeColors.None), Tuple.Create("nonsense", ForgeColors.None), Tuple.Create("My own colour", 0x33BBFF) }) {
                g.Put("Mods/Tools/Menu/Nioh3Menu.ini", "[Menu]\r\nControllerDisplayPressColor = " + one.Item1 + "\r\n");
                var press = ReadIn(g, "Menu", "ControllerDisplayPressColor");
                Check(press.Swatch == one.Item2 && press.ColorParts.All(p => p.Tucked == (one.Item1 != ForgeColors.Own)), "colours: the controller display's " + one.Item1 + " " + press.Swatch.ToString("X"));
            }
        }

        // Every colour row of every mod in the repo, however many it has: each is on the mod's page as a choice with its three sliders.
        static void RealColorRows(string temp) {
            string top = FindRepoFile("mod/settings/catalog.json");
            if (top == null) return;  // the exe alone
            var g = new FakeGame(temp, "real-colors");
            var wrong = new List<string>();
            int seen = 0;
            foreach (string file in Directory.GetFiles(Path.GetDirectoryName(Path.GetDirectoryName(top)), "manifest.ini", SearchOption.AllDirectories)) {
                string text = File.ReadAllText(file, Encoding.UTF8);
                string name = Regex.Match(text, @"(?m)^Name=(\w+)").Groups[1].Value;
                int said = Regex.Matches(text, @"(?mi)^\s*Type\s*=\s*color\s*$").Count;
                if (said == 0) continue;
                g.Put("Mods/" + name + "/manifest.ini", text);
                var page = new SettingsStore(g.Dir).Categories.SingleOrDefault(c => c.Id == "Manifest:" + name);
                int shown = page == null ? 0 : page.Items.Count(i => i.Kind == SettingKind.Choice && i.ColorParts != null && i.ColorParts.Length == 3
                    && i.ColorParts.Select(p => page.Items.IndexOf(p)).SequenceEqual(new[] { 1, 2, 3 }.Select(n => page.Items.IndexOf(i) + n)));
                if (shown != said) wrong.Add(name + ": " + said + " in its manifest, " + shown + " on its page");
                seen += said;
            }
            Check(wrong.Count == 0 && seen > 0, "colours: every colour row of our mods is a choice with its sliders: " + (wrong.Count == 0 ? "ok" : string.Join("; ", wrong.ToArray())));
        }

        static void ShippedFiles(string temp) {
            var g = new FakeGame(temp, "shipped-file");
            Func<string, ShippedIni> read = text => { g.Put("a.ini.default", text); return ShippedIni.Of(g.At("a.ini")); };
            Check(ShippedIni.Of(g.At("a.ini")) == null, "shipped: no file, nothing known");
            var s = read("[One]\r\n; about\r\n; Type: number\r\nA=0\r\nB=1 ; note\r\n;Type:SWITCH\r\nC=5\r\n\r\n; Type: number\r\n\r\nD=1\r\n; Type: number\r\n; more\r\nE=1\r\n; Type: whatever\r\nF=1\r\n"
                + "[Two]\r\n; Type: number\r\n54D10=1\r\n; Type: text\r\nG=0\r\n; H=7\r\n[Three]\r\n; first\r\n; Type: number\r\nI=0\r\nJ=0\r\n; Type: number\r\n; K=2\r\nK=0\r\n");
            Check(s.Type("One", "A") == "number" && s.Value("one", "a") == "0", "shipped: the line above the key says what it is");
            Check(s.Type("One", "B") == null && s.Value("One", "B") == "1", "shipped: it counts for one key");
            Check(s.Type("One", "C") == "switch" && s.Type("One", "D") == null && s.Type("One", "E") == null && s.Type("One", "F") == null && s.Type("Three", "K") == null, "shipped: only directly above, and only a type we know");
            Check(s.Type("Two", "54D10") == "number" && s.Type("Two", "new one") == "number" && s.Type("Two", "G") == "text", "shipped: below the section it counts for every key without its own");
            Check(s.Type("Three", "I") == "number" && s.Type("Three", "J") == null, "shipped: below another line it is the first key's own");
            Check(s.Value("Two", "H") == null && s.Value("Four", "A") == null, "shipped: what is not there is not known");
        }

        static void OwnKinds(string temp) {
            var g = new FakeGame(temp, "own-kinds");
            const string training = "Mods/Training/Nioh3Training.ini", cores = "Mods/SoulCores/Nioh3SoulCores.ini", memory = "shrine-defaults.json";
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string ini in OwnInis) {
                g.Put(ini.Replace(".ini", ".dll"), "DLL");
                g.Put(ini, Shipped(ini));
            }
            Func<List<SettingItem>> items = () => new SettingsStore(g.Dir).Categories.SelectMany(c => c.Items).Where(i => i.Id.StartsWith("ThirdParty:")).ToList();
            var without = items();
            foreach (string ini in OwnInis) g.Put(ini + ".default", Shipped(ini));

            // every setting of ours, as shipped and with 0 and 1 in its place
            var all = items();
            var kinds = all.ToDictionary(i => i.Id, i => i.Kind);
            Check(all.Count(i => i.Kind == SettingKind.Toggle) > 100 && all.Count(i => i.Kind == SettingKind.Number) > 100, "our inis have switches and numbers: " + all.Count);
            Check(all.Select(i => i.Id + i.Section + i.Label + Help(i)).SequenceEqual(without.Select(i => i.Id + i.Section + i.Label + Help(i))), "ours: the file beside the ini adds, hides and moves no setting");
            Check(!all.Any(i => i.Help.IndexOf("Type:", StringComparison.OrdinalIgnoreCase) >= 0), "ours: no help text shows a Type line");
            Check(new SettingsStore(g.Dir).Categories.All(c => c.IniPath == null || !c.IniPath.EndsWith(".default")), "ours: the file beside the ini has no page");
            foreach (string to in new[] { "1", "0" }) {
                foreach (string file in OwnInis) {
                    string text = Shipped(file);
                    foreach (var i in all.Where(i => i.IniDisplay.Replace('\\', '/').EndsWith(file) && kinds[i.Id] != SettingKind.Text)) text = IniText(text, i.Section, i.Key, to);
                    g.Put(file, text);
                }
                var changed = items().Where(i => i.Kind != kinds[i.Id]).Select(i => i.Id).ToArray();
                Check(changed.Length == 0, "ours: every number is a number and every switch a switch with " + to + ": " + string.Join(", ", changed.Take(8).ToArray()));
            }
            Check(!File.Exists(g.At(memory)), "ours: reading writes nothing");

            foreach (string ini in OwnInis) g.Put(ini, Shipped(ini));
            foreach (string key in new[] { "SessionNoDeath", "BossLoot", "HoldKiBreakV2" }) Check(Read(g, training, key).Kind == SettingKind.Toggle, "ours: " + key + " is a switch");
            Check(Read(g, cores, "SoulCoreForms").Kind == SettingKind.Toggle, "ours: SoulCoreForms is a switch, its ending is not Ms");
            Check(Read(g, "Nioh3SkipLoadPrompt.ini", "AutoContinueLoad").Kind == SettingKind.Toggle && Read(g, "Nioh3Saves.ini", "LiveTitle").Kind == SettingKind.Toggle, "ours: the ones of Skip Load Prompt and Saves are switches");
            Check(Read(g, cores, "FormKey").Kind == SettingKind.Toggle && Read(g, cores, "FormKey").Help.Length == 0, "ours: FormKey is a switch and no hotkey, Soul Cores says so");
            Check(!Hotkeys(g).Any(k => k.Key == "FormKey"), "ours: and it is not on the Hotkeys page");
            foreach (string key in new[] { "FastSummonSpeed", "FastSummonSpawnCm", "YawWatch", "A9F39", "SealIdleMinMs" }) Check(Read(g, cores, key).Kind == SettingKind.Number, "ours: " + key + " is a number");
            foreach (string key in new[] { "Weather", "PlayerCantDie", "CrossWorldCellLoads", "RespawnOnWinMs" }) Check(Read(g, training, key).Kind == SettingKind.Number, "ours: " + key + " is a number");

            // a number, there and back; also when Mod Forge first sees it as 1
            var size = Read(g, training, "CrossWorldCellLoads");
            foreach (string v in new[] { "12", "1", "0", "7", "1" }) { Save(g, size, v); size = Read(g, training, "CrossWorldCellLoads"); Check(size.Kind == SettingKind.Number && size.Value == v && size.Lo <= 0 && size.Hi >= 12 && size.Step == 1, "ours: a number set to " + v + " stays a number"); }
            foreach (string v in new[] { "2.5", "0", "1", "1.5" }) { Save(g, Read(g, cores, "FastSummonSpeed"), v); Check(Read(g, cores, "FastSummonSpeed").Kind == SettingKind.Number && Read(g, cores, "FastSummonSpeed").Value == v, "ours: a fraction can be typed: " + v); }
            g.Put(training, IniText(Shipped(training), "Summon", "Distance", "1").Replace("BossHoldMaxMs = 60000", "BossHoldMaxMs = 1"));
            Check(ReadIn(g, "Summon", "Distance").Kind == SettingKind.Number && Read(g, training, "BossHoldMaxMs").Kind != SettingKind.Toggle, "ours: first seen as 1 and still no switch");
            Save(g, ReadIn(g, "Summon", "Distance"), ReadIn(g, "Summon", "Distance").DefaultValue);
            Check(ReadIn(g, "Summon", "Distance").Value == "300", "ours: Reset brings the shipped value, not the first one seen");

            // a switch, also after a 2 in the file, and whatever Mod Forge remembers
            g.Put(training, IniText(Shipped(training), "Summon", "BossLoot", "2"));
            Check(Read(g, training, "BossLoot").Kind == SettingKind.Number, "ours: a switch with a 2 in the file shows the 2");
            Save(g, Read(g, training, "BossLoot"), "1");
            Check(Read(g, training, "BossLoot").Kind == SettingKind.Toggle, "ours: and with 1 it is a switch again");

            // an update brings a new file beside the player's ini: the player's value stays, and Reset goes to the new one
            g.Put(training, Shipped(training));
            g.Put(training + ".default", IniText(Shipped(training), "Summon", "Distance", "450"));
            var far = ReadIn(g, "Summon", "Distance");
            Check(far.Value == "300" && far.DefaultValue == "450" && far.IsModified, "ours: after an update the value stays and counts as changed");
            Save(g, far, far.DefaultValue);
            Check(ReadIn(g, "Summon", "Distance").Value == "450", "ours: Reset then sets the newly shipped value");

            // an older mod without the file is read like anybody's
            foreach (string ini in OwnInis) { File.Delete(g.At(ini + ".default")); g.Put(ini, Shipped(ini)); }
            if (File.Exists(g.At(memory))) File.Delete(g.At(memory));
            Check(Read(g, training, "Weather").Kind == SettingKind.Toggle, "older: a 0 alone is a switch");
            Check(Read(g, cores, "FormKey").Kind == SettingKind.Text, "older: a name that ends in Key is taken for a hotkey, as before");
            g.Put(training, IniText(Shipped(training), "Practice", "Weather", "3"));
            Save(g, Read(g, training, "Weather"), "0");
            Check(Read(g, training, "Weather").Kind == SettingKind.Number, "older: once it was 3 it stays a number");
        }

        // A name that ends in Key gets a hint about hotkeys as long as nobody says that it is something else.
        static string Help(SettingItem i) { return i.Help == "Hotkey value (also on the Hotkeys page)." ? "" : i.Help; }

        // A mod of anybody can say in its shipped ini that a setting is no hotkey.
        static void NotEveryKeyIsAHotkey(string temp) {
            var g = new FakeGame(temp, "no-hotkey");
            const string ini = "[Main]\r\nFar=300\r\n; Type: switch\r\nBossKey=1\r\n; Type: number\r\nTurnKey=3\r\nOpenKey=5\r\n";
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string at in new[] { "plugins/Quick", "Loose" }) {
                g.Put(at + ".dll", "DLL");
                g.Put(at + ".ini", ini);
                string name = at.Split('/').Last() + ".ini";
                Func<string> keys = () => string.Join(" ", Hotkeys(g).Where(k => k.IniDisplay.EndsWith(name)).Select(k => k.Key).OrderBy(k => k));
                Check(keys() == "BossKey OpenKey TurnKey", "no hotkey: without a word from the mod the name decides: " + name + " " + keys());
                g.Put(at + ".ini.default", ini);
                Check(keys() == "OpenKey", "no hotkey: the mod says what is none: " + name + " " + keys());
                Check(Read(g, name, "BossKey").Kind == SettingKind.Toggle && Read(g, name, "TurnKey").Kind == SettingKind.Number && Read(g, name, "OpenKey").Kind == SettingKind.Text, "no hotkey: and the settings page shows a switch, a number and a text: " + name);
            }
        }

        // The file beside the ini is no settings file of the player: not in a report's settings, not in the support zip, and it goes with the mod.
        static void ShippedFileElsewhere(string temp) {
            var g = new FakeGame(temp, "shipped-elsewhere");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("Training");
            g.Put(OwnInis[0], "[Practice]\r\nWeather=0\r\n");
            g.Put(OwnInis[0] + ".default", "[Practice]\r\n; Type: number\r\nWeather=0\r\n");
            Func<byte[], List<string>> names = zip => { using (var z = new System.IO.Compression.ZipArchive(new MemoryStream(zip))) return z.Entries.Select(e => e.FullName).ToList(); };
            var report = ReportBundleBuilder.Build(g.Dir, Path.Combine(g.Dir, "settings.json"), "text", 1);
            Check(names(report.Zip).Any(n => n.EndsWith("Nioh3Training.ini")) && !names(report.Zip).Any(n => n.EndsWith(".default")), "beside: a report has the player's ini and not this one");
            string support = Path.Combine(temp, "beside-support.zip");
            var lib = new Library(g.Dir);
            DiagnosticsBundle.CreateSupportZip(g.Dir, lib, null, support);
            Check(names(File.ReadAllBytes(support)).Any(n => n.EndsWith("Nioh3Training.ini")) && !names(File.ReadAllBytes(support)).Any(n => n.EndsWith(".default")), "beside: the support zip too");
            Check(lib.Read().Count(m => m.Name.Contains("Training")) == 1 && !lib.Read().Any(m => m.Name.Contains(".default")), "beside: it is no mod");
            foreach (var choice in new[] { UninstallChoice.Everything, UninstallChoice.KeepSettings }) {
                var plan = Uninstall.Plan(g.Dir, choice);
                Check(plan.Files.First(f => f.Name == OwnInis[0] + ".default").Fate == UninstallFate.GoesAway, "beside: uninstall takes it away: " + choice);
            }
            Check(Uninstall.Plan(g.Dir, UninstallChoice.KeepSettings).Files.First(f => f.Name == OwnInis[0]).Fate == UninstallFate.Stays, "beside: the player's ini stays when the settings are kept");
            // the DLL and the manifest are gone, whoever took them: still ours
            string folder = Path.Combine(g.Dir, "Mods", "Training");
            foreach (string f in Directory.GetFiles(folder)) if (f.EndsWith(".dll") || f.EndsWith("manifest.ini")) File.Delete(f);
            Check(Uninstall.Plan(g.Dir, UninstallChoice.KeepSettings).Files.First(f => f.Name == OwnInis[0] + ".default").Fate == UninstallFate.GoesAway, "beside: uninstall takes it away without the mod too");
            g.Module("Training");
            lib = new Library(g.Dir);
            lib.Delete(lib.Read().First(m => m.Name.Contains("Training")), false);
            Check(!File.Exists(Path.Combine(g.Dir, OwnInis[0].Replace('\\', Path.DirectorySeparatorChar) + ".default")), "beside: it goes with a mod deleted in Mod Forge");
        }

        static string IniText(string text, string section, string key, string value) { return IniFile.UpdateIniText(text, section, key, value, text.Contains("\r\n") ? "\r\n" : "\n"); }

        static void ForeignIniKinds(string temp) {
            var g = new FakeGame(temp, "foreign-kinds");
            const string file = "plugins/Quick.ini", memory = "shrine-defaults.json";
            const string ini = "[Main]\r\nSpeed=2\r\nPower=0.35\r\nFar=300\r\nOften=1\r\nEnabled=1\r\nShow=0\r\nWords=true\r\nMode=auto\r\nLimit=5\r\n; Limit=20\r\nHeavy=1\r\n; Heavy=3\r\nLight=1\r\n; Light=0\r\n";
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Put("plugins/Quick.dll", "DLL");
            Action fresh = () => { g.Put(file, ini); if (File.Exists(g.At(memory))) File.Delete(g.At(memory)); };
            Func<string, SettingItem> read = key => Read(g, "Quick.ini", key);
            Action<string, string> save = (key, value) => Save(g, read(key), value);
            Action<string, string> byHand = (key, value) => g.Put(file, IniText(g.Get(file), "Main", key, value));
            Action<string, SettingKind, string, string> want = (key, kind, value, what) => {
                var i = read(key);
                Check(i.Kind == kind && i.Value == value, "foreign: " + what + " (" + key + " " + i.Kind + " " + i.Value + ")");
            };

            fresh();
            want("Speed", SettingKind.Number, "2", "a number");
            foreach (string key in new[] { "Often", "Enabled", "Show", "Words", "Light" }) Check(read(key).Kind == SettingKind.Toggle, "foreign: " + key + " is a switch");
            want("Heavy", SettingKind.Number, "1", "the line that is commented out shows a number");
            Check(!File.Exists(g.At(memory)) && g.Get(file) == ini, "foreign: reading writes nothing");

            foreach (string v in new[] { "1", "0", "3", "1" }) { save("Speed", v); want("Speed", SettingKind.Number, v, "a number set to " + v + " stays one"); }
            save("Speed", "2");
            want("Speed", SettingKind.Number, "2", "and gets back to 2");
            save("Power", "1");
            Check(read("Power").Kind == SettingKind.Number && read("Power").Step < 1 && read("Power").Hi >= 1, "foreign: a fraction keeps its steps");
            save("Far", "1");
            Check(read("Far").Kind == SettingKind.Number && SettingsStore.FormatNumber(read("Far"), 1) == "1", "foreign: the slider of a large number can stand on 1");
            save("Mode", "1");
            want("Mode", SettingKind.Text, "1", "a text set to 1 stays a text");
            save("Mode", "auto");
            want("Mode", SettingKind.Text, "auto", "and gets its word back");
            save("Speed", "true");
            want("Speed", SettingKind.Text, "true", "a number with a word in it takes text");
            save("Speed", "1");
            want("Speed", SettingKind.Number, "1", "and is a number again");

            foreach (string key in new[] { "Enabled", "Show", "Words" }) {
                bool on = read(key).IsToggleOn();
                save(key, on ? "0" : "1");
                Check(read(key).Kind == SettingKind.Toggle && read(key).IsToggleOn() != on, "foreign: the switch " + key + " stays a switch");
                Save(g, read(key), read(key).DefaultValue);
                Check(read(key).Kind == SettingKind.Toggle && read(key).IsToggleOn() == on, "foreign: also after Reset");
            }
            Check(!g.Get(memory).Contains("enabled|number") && !g.Get(memory).Contains("show|number") && !g.Get(memory).Contains("words|number"), "foreign: nothing says that a switch is a number");

            // first seen as 1, changed outside to 2, then saved here
            fresh();
            byHand("Often", "2");
            want("Often", SettingKind.Number, "2", "changed to 2 by hand");
            save("Often", "1");
            want("Often", SettingKind.Number, "1", "then set to 1 here: still a number");
            // the first value is remembered as 1, and the 2 comes later
            foreach (string way in new[] { "one", "page" }) {
                fresh();
                save("Often", "0");
                save("Often", "1");
                want("Often", SettingKind.Toggle, "1", "0 and 1 only: a switch");
                byHand("Often", "2");
                var store = new SettingsStore(g.Dir);
                var page = store.Categories.First(c => c.Items.Any(i => i.Key == "Often"));
                if (way == "one") store.ResetItem(page.Items.First(i => i.Key == "Often"));
                else store.Reset(SettingsStore.PlanReset(page, null, i => true));
                want("Often", SettingKind.Number, "1", "Reset (" + way + ") back to 1 keeps the box");
                save("Often", "4");
                want("Often", SettingKind.Number, "4", "so 4 can be typed");
            }
            // 2 by hand and back by hand, without a save here: nobody can know
            fresh();
            byHand("Enabled", "2");
            read("Enabled");
            byHand("Enabled", "1");
            want("Enabled", SettingKind.Toggle, "1", "a 2 that came and went by hand leaves a switch");
            Check(!File.Exists(g.At(memory)), "foreign: and nothing was written");
            // a new version of the mod brings its own file
            fresh();
            save("Speed", "1");
            g.Put(file, ini.Replace("Speed=2", "Speed=1"));
            want("Speed", SettingKind.Number, "1", "after an update of the mod that ships 1 it is still a number");

            // a profile brings the number
            fresh();
            var set = new ModProfile { Name = "Three" };
            set.Settings.Add(new ProfileIniSetting { ModBase = "Quick", Section = "Main", Key = "Often", Value = "3" });
            ProfileStore.Apply(set, new Library(g.Dir), new SettingsStore(g.Dir));
            byHand("Often", "1");
            want("Often", SettingKind.Number, "1", "a profile set it to 3 once: a number");

            // the Linux app reads the same file: one flat list of texts, the first values unchanged
            fresh();
            save("Often", "0");
            byHand("Often", "2");
            save("Often", "1");
            var kept = new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(g.Get(memory)) as Dictionary<string, object>;
            Check(kept.Count == 2 && kept.Values.All(v => v is string) && (string)kept["plugins/quick.ini|main|often"] == "1" && (string)kept["plugins/quick.ini|main|often|number"] == "2", "foreign: what is remembered: " + g.Get(memory));
        }

        static void ForeignYamlKinds(string temp) {
            var g = new FakeGame(temp, "yaml-kinds");
            const string file = "plugins/Quick/Quick.yaml";
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Put("plugins/Quick.dll", "DLL");
            g.Put(file, "main:\n  speed: 2\n  limit: 5\n  shown: on\n  often: 1\n");
            Func<string, SettingItem> read = key => Read(g, "Quick.yaml", key);
            Save(g, read("speed"), "1");
            Check(read("speed").Kind == SettingKind.Number && read("speed").Value == "1", "yaml: a number set to 1 stays a number");
            Save(g, read("limit"), "off");
            Check(read("limit").Kind == SettingKind.Text && read("limit").Value == "off", "yaml: a number set to off can be typed again");
            Save(g, read("shown"), "0");
            Check(read("shown").Kind == SettingKind.Toggle && read("shown").Value == "off", "yaml: a switch stays a switch");
            Save(g, read("often"), "0");
            Check(read("often").Kind == SettingKind.Toggle, "yaml: 0 and 1 only: a switch");
            g.Put(file, g.Get(file).Replace("often: 0", "often: 3"));
            Save(g, read("often"), "1");
            Check(read("often").Kind == SettingKind.Number, "yaml: it had a 3: a number");

            // SkillMod has a file with its defaults beside the one of the player
            g.Put("Nioh3SkillMod/SkillMod.default.yaml", "general:\n  hold_frames: 1\n  power: 3\n  spirit: on\n  often: 1\n");
            Func<string, SettingItem> skill = key => ReadIn(g, "general", key);
            foreach (string key in new[] { "power", "spirit", "often" }) Save(g, skill(key), "1");
            Check(skill("power").Kind == SettingKind.Number && skill("power").Value == "1" && skill("spirit").Kind == SettingKind.Toggle && skill("often").Kind == SettingKind.Toggle, "SkillMod: its own defaults say what is a number");
            const string mine = "Nioh3SkillMod/SkillMod.yaml";
            g.Put(mine, g.Get(mine).Replace("often: 1", "often: 2"));
            Save(g, skill("often"), "1");
            Check(skill("often").Kind == SettingKind.Number, "SkillMod: it had a 2: a number");
        }

        // Reset puts the default into the file as it is written where it comes from: every setting of our mods, and odd ones of another mod.
        static void ExactResetTests(string temp) {
            var g = new FakeGame(temp, "exact-reset");
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string ini in OwnInis) { g.Put(ini.Replace(".ini", ".dll"), "DLL"); g.Put(ini, Shipped(ini)); g.Put(ini + ".default", Shipped(ini)); }
            Action<string, string, string> row = (type, key, more) => g.Put("Mods/Odd/manifest.ini", (File.Exists(g.At("Mods/Odd/manifest.ini")) ? g.Get("Mods/Odd/manifest.ini") : "[Mod]\r\nName=Odd\r\nDll=Odd.dll\r\nIni=Odd.ini\r\n")
                + "[Row]\r\nType=" + type + "\r\nLabel=" + key + "\r\nSection=O\r\nKey=" + key + "\r\n" + more);
            row("slider", "OffStep", "Min=0\r\nMax=100\r\nStep=10\r\nDefault=33\r\n");
            row("slider", "OutOfRange", "Min=0\r\nMax=100\r\nStep=1\r\nDefault=4096\r\n");
            row("slider", "Zeros", "Min=0\r\nMax=5\r\nStep=1\r\nDefault=1.50\r\n");
            row("slider", "Word", "Min=0\r\nMax=5\r\nStep=1\r\nDefault=auto\r\n");
            row("toggle", "Yes", "Default=Yes\r\n");
            g.Put("Mods/Odd/Odd.dll", "DLL");
            g.Put("other.asi", "O"); g.Put("other.ini", "[O]\r\nGate = 4096\r\nNumber = 672\r\nScale = 2.250\r\nOn = True\r\n");
            g.Put("plugins/Other.dll", "O"); g.Put("plugins/Other/Other.yaml", "general:\n  scale: 2.25\n");
            var store = new SettingsStore(g.Dir);
            var all = store.Categories.SelectMany(c => c.Items).Where(i => i.Kind != SettingKind.Manual).ToList();
            var wrong = new List<string>();
            foreach (var item in all) {
                string want = item.DefaultValue;
                store.SetValue(item, item.Kind == SettingKind.Toggle ? (item.IsToggleOn() ? "0" : "1") : item.Kind == SettingKind.Choice ? item.Choices.Last(c => c.Raw != want).Raw : item.Kind == SettingKind.Number ? "1" : "x");
                try { store.ResetItem(item); } catch (IOException e) { wrong.Add(item.Key + ": " + e.Message); continue; }
                string now = item.IsSkillModYaml ? File.ReadAllText(item.IniPath).Contains(item.Key + ": " + want + "\n") ? want : "?" : IniFile.Read(item.IniPath)[item.Section][item.Key];
                if (!string.Equals(now, want, StringComparison.Ordinal) || item.IsModified) wrong.Add(item.Key + "=" + now + " not " + want);
            }
            Check(all.Count > 400 && new[] { "Word", "Gate", "scale", "ReturnGateOpenButtons" }.All(k => all.Any(i => i.Key == k)) && wrong.Count == 0,
                "Reset writes the default as it is, without a step, a range or another word: " + (wrong.Count == 0 ? "ok" : wrong.Count + " wrong, " + string.Join(", ", wrong.Take(12).ToArray())));
        }

        // All our mods as they are in this repo: every setting is on one page only, and one that a mod's manifest names is on the page of that mod.
        static void OwnPageTests(string temp) {
            string repo = FindRepoFile("mod/skiploadprompt/manifest.ini");
            if (repo == null) return;  // the exe alone
            foreach (string pre in new[] { "", "Nioh3Engine/" }) {
                var g = new FakeGame(temp, "own-page" + pre.Trim('/'));
                g.Put("Nioh3Engine.asi", "ENGINE"); g.Put(pre + "Common/Core.dll", "CORE");
                int mods = 0;
                foreach (string manifest in Directory.GetFiles(Path.GetDirectoryName(Path.GetDirectoryName(repo)), "manifest.ini", SearchOption.AllDirectories)) {
                    var said = IniFile.Read(manifest);
                    Dictionary<string, string> mod;
                    string name, ini;
                    if (!said.TryGetValue("Mod", out mod) || !mod.TryGetValue("Name", out name)) continue;
                    var known = ModCatalog.Shipped.FirstOrDefault(m => m.Name == name);
                    if (known == null) continue;
                    mods++;
                    g.Put(pre + known.Dir + "/manifest.ini", File.ReadAllText(manifest));
                    g.Put(pre + known.Dir + "/" + known.Dll, "DLL");
                    if (mod.TryGetValue("Ini", out ini) && File.Exists(Path.Combine(Path.GetDirectoryName(manifest), ini))) g.Put(pre + known.Dir + "/" + ini, File.ReadAllText(Path.Combine(Path.GetDirectoryName(manifest), ini)));
                }
                var store = new SettingsStore(g.Dir);
                var twice = store.Categories.SelectMany(c => c.Items.Select(i => new { Page = c.Name, What = Path.GetFileName(i.IniPath) + " " + i.Section + "." + i.Key }))
                    .GroupBy(x => x.What).Where(x => x.Count() > 1).Select(x => x.Key + " on " + string.Join(" and ", x.Select(y => y.Page).ToArray())).ToArray();
                Check(mods > 20 && twice.Length == 0, "every setting of our mods is on one page only (" + mods + " mods): " + (twice.Length == 0 ? "ok" : string.Join(", ", twice.Take(8).ToArray())));

                var pages = store.Categories.Where(c => c.Items.Any(i => i.Section == "General" && i.Key == "AutoContinueLoad")).ToList();
                Check(pages.Count == 1 && pages[0].Name == "Less Waiting" && pages[0].Items.Count == 3 && pages[0].Items.All(i => i.Help.Length > 20) &&
                    pages[0].Items.All(i => (i.Apply == ApplyMode.Live) == (i.Key == "AutoContinueLoad")) && pages[0].Items.Any(i => i.Key == "SkipStartLogos") && pages[0].Items.Any(i => i.Key == "ShortDeath"),
                    "the settings of Skip Load Prompt are on its page, with what the catalog or the manifest says about it: " + string.Join(", ", pages.Select(c => c.Name + " " + c.Items.Count).ToArray()));

                g.Put(pre + "Mods/SkipLoadPrompt/Nioh3SkipLoadPrompt.ini", "[General]\r\nAutoContinueLoad = 0\r\nNewer = 5\r\n");
                store.Reload();
                var page = store.Categories.Single(c => c.Items.Any(i => i.Key == "AutoContinueLoad"));
                store.SetValue(page.Items.First(i => i.Key == "AutoContinueLoad"), "1");
                var plan = SettingsStore.PlanReset(page, null, i => true);
                Check(page.Items.Any(i => i.Key == "Newer") && plan.Items.Count == 1, "what else its ini has is on the same page, and Reset page sees a change");
                store.Reset(plan);
                Check(g.Get(pre + "Mods/SkipLoadPrompt/Nioh3SkipLoadPrompt.ini") == "[General]\r\nAutoContinueLoad = 0\r\nNewer = 5\r\n", "and puts it back");
            }
        }
    }
}
