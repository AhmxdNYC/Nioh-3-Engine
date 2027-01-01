using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // The shortcuts a mod declares in its own manifest ([Hotkey]): Mod Forge's Hotkeys page shows what the mod menu's page shows (hotkey_cases.txt).
    static partial class Verify {
        static KeybindStore KeysIn(FakeGame g) {
            var store = new KeybindStore(g.Dir);
            store.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
            return store;
        }

        // The page in Mod Forge against hotkey_cases.txt. The mod menu's own test (hotkeys_cases_test.cpp beside that file) asks the code of the
        // menu the same: a rule that changes in one of the two shows up in one of these tests.
        static void SharedHotkeyCaseTests(string temp) {
            string name = null, file = null;
            var shows = new List<string>();
            FakeGame g = null;
            int cases = 0;
            Func<string, string> asMenu = key => {  // the same keys, in the menu's words
                key = Regex.Replace(key.Replace(" + ", "+"), " / (Cross|Circle|Square|Triangle)", "");
                return Regex.Replace(key, "^(Left|Right) (Alt|Ctrl|Shift)$", m => m.Value.Substring(0, 1) + m.Groups[2].Value);
            };
            Action done = delegate {
                if (g == null) return;
                g.Put("Nioh3Engine.asi", "ENGINE");
                var page = PageOf(g, temp, "case-" + cases);
                var here = page.Groups.SelectMany(x => x.Rows.Where(r => r.Entry.IsActive).Select(r => x.Name + " | " + r.Name + " | " + (r.Entry.ConflictGroup > 0 ? "!" : "") + asMenu(r.KeyText) + " |"
                    + (r.Entry.Help == "" ? "" : " " + Regex.Replace(r.Entry.Help, @"\(requires Shift while \w+=1\)", "(requires Shift)"))));
                // the rows with no key are only here, to give them one
                var want = shows.Select(l => { var part = l.Split('|'); part[2] = part[2].Replace(" + ", "+"); return string.Join("|", part); });
                string both = string.Join("\n    ", want.Except(here)), more = string.Join("\n    ", here.Except(want));
                Check(want.OrderBy(x => x).SequenceEqual(here.OrderBy(x => x)), "shortcuts as in the mod menu: " + name + (both + more == "" ? "" : "\n  only in hotkey_cases.txt\n    " + both + "\n  only in Mod Forge\n    " + more));
            };
            var text = new StringBuilder();
            Action write = delegate { if (file != null) g.Put(file, text.ToString()); file = null; text.Length = 0; };
            bool listing = false;
            foreach (string line in File.ReadAllLines(FindRepoFile("mod/tools/menu/tests/hotkey_cases.txt"), Encoding.UTF8).Select(l => l.TrimEnd())) {
                if (line.StartsWith("=== ")) {
                    write();
                    done();
                    name = line.Substring(4);
                    shows.Clear();
                    listing = false;
                    g = new FakeGame(temp, "hotkey-case-" + ++cases);
                } else if (g == null) continue;
                else if (line.StartsWith("--- ")) {
                    write();
                    listing = line == "--- shows";
                    if (!listing) file = line.Substring(4);
                } else if (!listing) text.Append(line).Append("\r\n");
                else if (line != "") shows.Add(line);
            }
            write();
            done();
            Check(cases >= 5, cases + " cases in hotkey_cases.txt");
        }

        static HotkeysPage PageOf(FakeGame g, string temp, string name) {
            var session = new ForgeSession(Path.Combine(temp, name + "-state", "folder.txt"));
            session.Prefs.LaunchWithGame = false;
            session.Open(g.Dir, false);
            return new HotkeysPage(session, new FakeHost());
        }

        // Every shipped mod with the manifest of this tree: what it declares is on the page, once. What it then says is for the cases above.
        static void DeclaredShortcutsTests(string temp) {
            string mods = Path.GetDirectoryName(Path.GetDirectoryName(FindRepoFile("mod/shared/n3manifest.h")));
            var g = new FakeGame(temp, "declared");
            g.Put("Nioh3Engine.asi", "ENGINE");
            var said = new List<string>();
            foreach (string file in Directory.GetFiles(mods, "manifest.ini", SearchOption.AllDirectories)) {
                string manifest = File.ReadAllText(file, Encoding.UTF8);
                var known = ModCatalog.ShippedFind(Regex.Match(manifest, @"(?m)^Name=(\w+)").Groups[1].Value);
                if (known == null) continue;  // not shipped
                g.Put(known.Dir + "/" + known.Dll, "DLL");
                g.Put(known.Dir + "/manifest.ini", manifest);
                said.AddRange(Regex.Matches(manifest, @"(?m)^\[Hotkey\]\r?\n(?:[^\[\r\n].*\n)*?Label=(.*)$").Cast<Match>().Select(m => known.Name + " | " + m.Groups[1].Value.Trim()));
            }
            var store = KeysIn(g);
            var owners = new HashSet<string>(said.Select(s => s.Split(' ')[0]));
            var here = store.Entries.Where(e => owners.Contains(e.ModKey) && !e.Id.StartsWith("ManifestKey:") && !e.Id.StartsWith("ModKeys:")).Select(e => e.ModKey + " | " + e.Label).ToList();
            Check(said.Count > 10 && said.OrderBy(x => x).SequenceEqual(here.OrderBy(x => x)), "what our mods declare is on the page: missing " + string.Join("; ", said.Except(here)) + ", too much " + string.Join("; ", here.Except(said)));
            Check(store.Entries.GroupBy(e => e.IniPath + "|" + e.Section + "|" + e.Key, StringComparer.OrdinalIgnoreCase).All(x => x.Count() == 1), "each shortcut is there once");
            Check(store.Entries.Any(e => e.Id == "Training:Debug.FreezeKey" && e.Takes(5) && e.Priority == 3),
                "what only catalog.json says still counts");

            // the on / off key of each mod that can be switched during the game: [ModKeys] in Nioh3Engine.ini, none at first
            string engineIni = g.Dir + "/Nioh3Engine.ini";
            var live = store.Entries.Where(e => e.Id.StartsWith("ModKeys:")).ToList();
            Check(live.Count > 10 && live.All(e => e.RawValue == "None" && string.IsNullOrEmpty(e.CanonicalKey)), "a row per live mod, no key at first: " + live.Count);
            Check(live.Any(e => e.ModKey == "StyleMeter") && live.All(e => e.ModKey != "Training"), "only mods that can be switched live have one");
            File.WriteAllText(engineIni, "[Mods]\r\nStyleMeter=0\r\n[ModKeys]\r\nStyleMeter=F9\r\n");
            store = KeysIn(g);
            var meter = store.Entries.First(e => e.Id == "ModKeys:StyleMeter");
            Check(meter.IsModEnabled && meter.CanonicalKey == "KB:F9" && store.Conflicts.Any(c => c.CanonicalKey == "KB:F9" && c.Entries.Contains(meter)), "it works while its mod is off, and a key used twice is said");
            store.RebindKeyboard(meter, 0x74, false, true, false);
            Check(IniFile.Read(engineIni)["ModKeys"]["StyleMeter"] == "Shift+F5" && IniFile.Read(engineIni)["Mods"]["StyleMeter"] == "0", "changing it writes only the key");
            store.ResetEntry(store.Entries.First(e => e.Id == "ModKeys:StyleMeter"));
            Check(string.IsNullOrEmpty(KeysIn(g).Entries.First(e => e.Id == "ModKeys:StyleMeter").CanonicalKey), "and it can be cleared");
        }

        const string GuestText = "[Mod]\r\nName=Lantern\r\nDll=lantern.dll\r\nDisplayName=Lantern of the North\r\nTab=Lantern\r\nIni=lantern.ini\r\nIniIn=@\r\n"
            + "[Row]\r\nType=key\r\nLabel=Light (row)\r\nSection=Keys\r\nKey=Light\r\nDefault=0\r\n[Row]\r\nType=key\r\nLabel=Dim\r\nSection=Keys\r\nKey=Dim\r\nDefault=0\r\n"
            + "[Hotkey]\r\nLabel=Light on / off\r\nSection=Keys\r\nKey=Light\r\nDefault=O\r\nShift=Keys.LightHotkey\r\nWhen=Main.On, Main.Keys\r\nHelp=Lights it.\r\n"
            + "[hotkey]\r\nkind=KEY\r\nlabel=Again\r\nsection=keys\r\nkey=light\r\ndefault=P\r\n"
            + "[Hotkey]\r\nLabel=Colour\r\nSection=Keys\r\nKey=Colour\r\nDefault=118\r\n"
            + "[Hotkey]\r\nLabel=Combo\r\nSection=Keys\r\nKey=Combo\r\nDefault=Ctrl+F10\r\n"
            + "[Hotkey]\r\nKind=pad\r\nLabel=Wave\r\nPad=LB + D-Up\r\nWhen=Main.Pad\r\n"
            + "[Hotkey]\r\nKind=pad\r\nLabel=Bow\r\nPad=RB + D-Up\r\nWhen=Main.Pad\r\n"
            + "[Hotkey]\r\nKind=padmask\r\nLabel=Button\r\nSection=Keys\r\nKey=Mask\r\nDefault=768\r\n"
            + "[Hotkey]\r\nKind=dance\r\nLabel=Newer\r\nSection=Keys\r\nKey=Newer\r\nDefault=F1\r\n";

        // A mod by somebody else that no list in Mod Forge knows, in both layouts, with its settings in its own folder or beside the game.
        static void GuestShortcutTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                foreach (bool tidy in new[] { false, true })
                foreach (string where in new[] { "mod", "root" }) {
                    string tag = (tidy ? "tidy" : "classic") + ", settings in " + where + ": ", home = tidy ? "Nioh3Engine/" : "", folder = home + "Mods/lantern-2.1/", ini = where == "root" ? "lantern.ini" : folder + "lantern.ini";
                    var g = new FakeGame(temp, "guest-" + tidy + where);
                    g.Put("Nioh3Engine.asi", "ENGINE");
                    if (tidy) { g.Put("dinput8.dll", "MZ Ultimate-ASI-Loader"); g.Put("Nioh3Engine/Common/Core.dll", "CORE"); g.Put("Nioh3Engine/Nioh3Engine.ini", "[Mods]\r\n[Paths]\r\nModsFolder=\r\n"); }
                    g.Put(folder + "lantern.dll", "DLL");
                    g.Put(folder + "manifest.ini", GuestText.Replace("@", where));
                    Func<KeybindStore, string> list = s => string.Join(", ", s.Entries.Where(e => e.ModKey == "Lantern" || e.Id.Contains("lantern")).Select(e => e.Label + " " + e.DisplayKey).ToArray());
                    var store = KeysIn(g);
                    Check(EngineLayout.Of(g.Dir).Tidy == tidy && list(store) == "Light on / off Shift + O, Colour F7, Combo Ctrl + F10, Wave LB + D-Up, Bow RB + D-Up, Button LB + RB, Dim Off", tag + "its shortcuts are there, a mistake and the second of one setting are not: " + list(store));
                    var light = store.Entries.First(e => e.Label == "Light on / off");
                    Check(light.IsActive && light.ModDisplayName == "Lantern" && light.IniPath == g.At(ini) && !File.Exists(g.At(ini)) && light.Help == "Lights it (requires Shift while LightHotkey=1).", tag + "with the name, the file and the help: " + light.IniDisplay + " " + light.Help);

                    // A new key: only this one value, in its ini. Then Reset.
                    store.RebindKeyboard(light, 'K', false, false, false);
                    Check(Regex.Replace(g.Get(ini), @"\s", "") == "[Keys]Light=K", tag + "a new key makes the settings file with that one value: " + g.Get(ini));
                    string text = "; mine\r\n[Main]\r\nOn=1\r\nPad = 1 ; yes\r\n\r\n[Keys]\r\nLight = K\r\nLightHotkey=1\r\nColour=79\r\nother=x\r\n";
                    g.Put(ini, text);
                    store = KeysIn(g);
                    light = store.Entries.First(e => e.Label == "Light on / off");
                    var colour = store.Entries.First(e => e.Label == "Colour");
                    var combo = store.Entries.First(e => e.Label == "Combo");
                    store.RebindKeyboard(light, 0x22, false, false, false);
                    store.RebindKeyboard(colour, 'L', false, false, false);
                    Check(g.Get(ini) == text.Replace("= K", "= PageDown").Replace("79", "76") && light.DisplayKey == "Shift + Page Down" && colour.DisplayKey == "L", tag + "each in the way the mod writes it, the rest of the file stays: " + g.Get(ini));
                    Check(ErrorOf(() => store.RebindKeyboard(light, '5', false, false, false)) != null && ErrorOf(() => store.RebindKeyboard(light, 0xBD, false, false, false)) != null, tag + "no key whose name another parser reads as something else");
                    store.ResetEntry(light);
                    store.DisableEntry(colour);
                    store.RebindKeyboard(combo, 0x74, true, true, false);
                    Check(IniFile.Read(g.At(ini))["Keys"]["Light"] == "O" && IniFile.Read(g.At(ini))["Keys"]["Colour"] == "0" && IniFile.Read(g.At(ini))["Keys"]["Combo"] == "Ctrl+Shift+F5" && KeysIn(g).Entries.First(e => e.Id == combo.Id).DisplayKey == "Ctrl + Shift + F5", tag + "Reset, no key and a combination are saved");

                    // What its own switches do.
                    g.Put(ini, "[Main]\r\nKeys=0\r\nPad=0\r\n[Keys]\r\nMask=0\r\nLightHotkey=0\r\n");
                    store = KeysIn(g);
                    Check(!store.Entries.First(e => e.Label == "Light on / off").IsFeatureEnabled && !store.Entries.First(e => e.Label == "Light on / off").RequiresShift && store.Entries.First(e => e.Label == "Wave").DisplayKey == "Off" && !store.Entries.First(e => e.Label == "Button").IsActive,
                        tag + "a switch at 0 turns its shortcuts off: " + list(store));

                    // It clashes with the menu and with another mod, and gives way.
                    g.Put(home + "Mods/Tools/Menu/Nioh3Menu.dll", "DLL");
                    g.Put(home + "Mods/Tools/Menu/manifest.ini", File.ReadAllText(FindRepoFile("mod/tools/menu/manifest.ini"), Encoding.UTF8));
                    g.Put(home + "Mods/Tools/Menu/Nioh3Menu.ini", "[Menu]\r\nEnabled=1\r\nKey=F10\r\n");
                    g.Put("other.asi", "A");
                    g.Put("other.ini", "[Keys]\r\nToggleKey = O\r\n");
                    g.Put(ini, "[Keys]\r\nLightHotkey=0\r\nColour=121\r\n");
                    store = KeysIn(g);
                    Check(store.Conflicts.Count == 2 && store.Conflicts.All(c => c.Entries.Any(e => e.ModKey == "Lantern")), tag + "clashes are found: " + string.Join("; ", store.Conflicts.Select(c => c.DisplayKey + " " + string.Join("+", c.Entries.Select(e => e.Id).ToArray())).ToArray()));
                    var solved = store.AutoResolveConflicts();
                    store = KeysIn(g);
                    Check(solved.RemainingConflicts == 0 && store.Conflicts.Count == 0 && IniFile.Read(g.At(ini))["Keys"]["Colour"] == "122" && store.Entries.First(e => e.Id == "Menu:Menu.Key").DisplayKey == "F10" && store.Entries.First(e => e.Label == "Light on / off").DisplayKey == "O",
                        tag + "the menu keeps its key, the mod gets a free one in its own way of writing: " + solved.Message);

                    // Switched off: still listed, no clash.
                    g.Put(home + "Nioh3Engine.ini", "[Mods]\r\nLantern=0\r\n");
                    g.Put(ini, "[Keys]\r\nColour=121\r\n");
                    store = KeysIn(g);
                    Check(store.Conflicts.Count == 0 && store.Entries.Count(e => e.ModKey == "Lantern") == 7 && store.Entries.Where(e => e.ModKey == "Lantern").All(e => !e.IsModEnabled), tag + "a mod that is off keeps its lines and clashes with nothing");

                    // The loader refuses a manifest like this: nothing of it runs.
                    foreach (string bad in new[] { GuestText.Replace("@", "elsewhere"), GuestText.Replace("@", where) + "[Mod]\r\nName=Two\r\n", GuestText.Replace("@", where).Replace("Ini=lantern.ini", "Ini=../lantern.ini"), GuestText.Replace("@", where).Replace("Name=Lantern\r\n", "") }) {
                        g.Put(folder + "manifest.ini", bad);
                        if (KeysIn(g).Entries.Any(e => e.Label == "Light on / off")) Fail(tag + "a manifest the game refuses declares nothing");
                    }
                }
            } finally { LiveBridge.GameRunningOverride = over; }
        }

        // The limits of n3manifest.h, and the names of the keys.
        static void HotkeyRuleTests(string temp) {
            Func<string, bool> good = extra => {
                var said = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) { { "Label", "L" }, { "Section", "S" }, { "Key", "K" } };
                foreach (string part in extra.Split('|').Where(p => p != "")) said[part.Split('=')[0]] = part.Split('=')[1];
                return ManifestHotkey.Of(said) != null;
            };
            Func<int, string> x = n => new string('x', n);
            string[] ok = { "", "Kind=Key", "Kind=padmask", "Kind=pad|Pad=Back|Section=|Key=", "Label=" + x(48), "Section=" + x(64), "Key=" + x(64), "Default=" + x(32), "Help=" + x(200), "Shift=A.B", "Shift=A.B.C", "When=A.B", "When=A.B, C.D,E.F ,G.H", "Shift=A." + x(94) };
            string[] not = { "Kind=button", "Kind=pad", "Kind=pad|Pad=" + x(49), "Label=", "Label=" + x(49), "Label=" + new string('\u00e4', 25), "Section=", "Key=", "Section=" + x(65), "Key=" + x(65), "Default=" + x(33), "Help=" + x(201), "Shift=AB", "Shift=.B", "Shift=A.", "Shift=A." + x(95), "When=A", "When=A.B,", "When=A.B,C", "When=A.B,A.B,A.B,A.B,A.B" };
            Check(ok.All(good) && !not.Any(good), "a [Hotkey] block counts as in n3manifest.h: " + string.Join(", ", ok.Where(o => !good(o)).Concat(not.Where(good)).ToArray()));

            var many = new FakeGame(temp, "many-hotkeys");
            many.Put("Nioh3Engine.asi", "ENGINE");
            many.Put("Mods/Many/Many.dll", "DLL");
            many.Put("Mods/Many/manifest.ini", "[Mod]\r\nName=Many\r\nDll=Many.dll\r\n" + string.Concat(Enumerable.Range(1, 40).Select(i => "[Hotkey]\r\nLabel=K" + i + "\r\nSection=S\r\nKey=K" + i + "\r\nDefault=0\r\n").ToArray()));
            Check(KeysIn(many).Entries.Count(e => e.ModKey == "Many") == 32, "no more than 32 of one mod");
            many.Put("Mods/Many/manifest.ini", "[Mod]\r\nName=Many\r\nDll=Many.dll\r\n[Hotkey] ; first\r\nLabel=A\r\nSection=S\r\nKey=A\r\n[ Hotkey ]\r\nLabel=B\r\nSection=S\r\nKey=B\r\n[HOTKEY]\r\nLabel=C\r\nSection=S\r\nKey=C\r\n");
            Check(string.Join(",", KeysIn(many).Entries.Where(e => e.ModKey == "Many").Select(e => e.Label).ToArray()) == "C", "the first line of a block as the game takes it");

            string names = File.ReadAllText(FindRepoFile("mod/shared/key_names.h"), Encoding.UTF8), menu = File.ReadAllText(FindRepoFile("mod/tools/menu/menu/hotkeys.h"), Encoding.UTF8);
            var codes = Regex.Matches(names, "\\{\"([^\"]+)\", 0x([0-9A-F]+)\\}").Cast<Match>().ToDictionary(m => m.Groups[1].Value, m => Convert.ToInt32(m.Groups[2].Value, 16));
            var strange = KeyMap.ManifestNames.Where(vk => {
                string n = KeyMap.VkToIniName(vk).ToLowerInvariant();
                if (Regex.IsMatch(n, "^[a-z]$|^f([1-9]|1[0-2])$|^numpad[0-9]$")) return false;
                return !codes.ContainsKey(n) || codes[n] != vk || !menu.Contains("l == \"" + n + "\"");
            }).Select(KeyMap.VkToIniName).ToArray();
            Check(codes.Count > 40 && strange.Length == 0, "every name Mod Forge writes for such a shortcut is one that key_names.h and the mod menu read: " + string.Join(", ", strange));
        }
    }
}
