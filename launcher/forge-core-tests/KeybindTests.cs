using System;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // The mod menu's keys: F10, then the controller, then Escape (test_shrine.py test_menu_rows_name_the_controller_gesture).
        static void MenuKeyTests(string temp) {
            var g = new FakeGame(temp, "menu-keys");
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Module("EngineFix");
            KeybindStore store = null;
            string ini = null;
            Func<string, KeybindEntry> pad = text => {
                g.Menu("[Menu]\r\nKey=F10\r\n" + text);
                var settings = new SettingsStore(g.Dir);
                ini = settings.IniOf("Nioh3EngineFix", "Menu", "Key");
                store = new KeybindStore(g.Dir);
                store.Reload(new Library(g.Dir), settings);
                var rows = store.Entries.Where(e => e.Id.StartsWith("Menu:Menu.")).ToList();
                Check(string.Join(",", rows.Select(e => e.Key).ToArray()) == "Key,HoldButton,KeyTripleTap" && rows[1].Label == "Open Mod Menu (controller)"
                    && rows[2].Label == "Open Mod Menu (second keyboard key)" && rows[2].DisplayKey == "Esc \u00d73", "mod menu keys: F10, then the controller, then Escape (" + text.Trim().Replace("\r\n", ", ") + ")");
                return rows[1];
            };
            string kb, c;
            var p = pad("");
            var own = store.Entries.Where(e => e.Id.StartsWith("Menu:Menu.")).ToList();
            Check(own.Count == 3 && own.All(e => e.ModKey == "Menu" && e.ModDisplayName == "Mod Menu" && e.IsModEnabled && e.IniPath == g.At("Mods/Tools/Menu/Nioh3Menu.ini"))
                && !store.Entries.Any(e => e.Id.StartsWith("EngineFix:") || e.ModKey == "EngineFix"), "a fresh install has the menu's keys under the menu's own ids, and Engine Fix has none");
            string efBefore = "[Menu]\r\nKey=F7\r\n";  // not the menu's file any more: neither read nor written
            g.Put("Performance/EngineFix/Nioh3EngineFix.ini", efBefore);
            pad("");
            store.RebindKeyboard(store.Entries.First(e => e.Id == "Menu:Menu.Key"), 0x77, false, false, false);
            store.RebindGamepad(store.Entries.First(e => e.Id == "Menu:Menu.HoldButton"), "L3+R3");
            store.RebindKeyboard(store.Entries.First(e => e.Id == "Menu:Menu.KeyTripleTap"), 0, false, false, false);
            var now = IniFile.Read(g.At("Mods/Tools/Menu/Nioh3Menu.ini"))["Menu"];
            Check(now["Key"] == "F8" && now["HoldButton"] == "L3+R3" && now["KeyTripleTap"] == "None" && g.Get("Performance/EngineFix/Nioh3EngineFix.ini") == efBefore
                && !File.Exists(g.At("Nioh3Menu.ini")), "all three are written to Nioh3Menu.ini and to no other file: " + string.Join(", ", now.Select(x => x.Key + "=" + x.Value).ToArray()));
            p = pad("");
            Check(p.DisplayKey == "Start \u00d73" && p.RawValue == "Start" && p.Help == "Press Start 3 times quickly on the controller to open or close the mod menu.", "the controller row says to press Start 3 times");
            Check(store.MenuKeys(out kb, out c) == "F10 or Start \u00d73", "the menu keys in short: F10 or Start \u00d73, never Escape");
            p = pad("Gesture=hold\r\n");
            Check(p.DisplayKey == "Hold Start" && p.RawValue == "Start" && p.Help == "Hold Start on the controller to open or close the mod menu." && store.MenuKeys(out kb, out c) == "F10 or Hold Start",
                "the controller row says to hold Start when the gesture is Hold");
            p = pad("Gesture=TripleTap\r\nHoldButton=Back+Start\r\n");
            Check(p.DisplayKey == "Back+Start \u00d73", "the controller row names the button that is set");
            store.RebindGamepad(p, "L3");
            Check(p.DisplayKey == "L3 \u00d73" && p.Help.Contains("Press L3 3 times") && IniFile.Read(ini)["Menu"]["HoldButton"] == "L3", "another button is shown at once; the ini holds the button alone");
            store.RebindGamepad(p, "None");
            Check(p.DisplayKey == "Off" && !p.Help.Contains("3 times") && store.MenuKeys(out kb, out c) == "F10" && c == null, "with no controller button only F10 is named");
        }

        static string FileOf(KeybindEntry e) { return File.Exists(e.IniPath) ? File.ReadAllText(e.IniPath) : ""; }

        // Every row only takes the keys its mod reads. A key it does not read would leave the player with another key, or none, and no word about it.
        static void KeyRuleTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var g = new FakeGame(temp, "key-rules");
                g.Put("Nioh3Engine.asi", "ENGINE");
                foreach (string name in new[] { "EngineFix", "BossRematch", "Training", "StyleMeter" }) g.Module(name);
                g.Menu("[Menu]\r\nKey=F10\r\nKeyTripleTap=Escape\r\nFrameGenToggle=120\r\n");
                g.Put("Mods/BossRematch/Nioh3BossRematch.ini", "[Menu]\r\nHotkey=F7\r\n");
                g.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nFreezeKey=120\r\n");
                g.Put("Mods/StyleMeter/manifest.ini", "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nIni=Nioh3StyleMeter.ini\r\n\r\n[Row]\r\nType=key\r\nLabel=Toggle key\r\nSection=StyleMeter\r\nKey=ToggleKey\r\nDefault=117\r\n");
                g.Put("OptiScaler.ini", "[Menu]\r\nShortcutKey=auto\r\n");
                g.Put("ReShade.ini", "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n");
                g.Put("Nioh3SkillMod.asi", "S");
                g.Put("Nioh3SkillMod/SkillMod.yaml", "general:\r\n  menu_key: F5\r\n");
                g.Put("plugins/YokaiMorphRevival.dll", "Y");
                g.Put("plugins/YokaiMorphRevival.ini", "[General]\r\nKbmYokaiModKey=LAlt\r\nKbmSlot3Key=M4\r\nKbmShrineMenuKey=L\r\n");
                g.Put("nioh3fps.ini", "[nioh3fps]\r\nToggleKey=F10\r\n");
                g.Put("other.asi", "A");
                g.Put("other.ini", "[Keys]\r\nNameKey = F3\r\nCodeKey = 118\r\nHexKey = 0x2D\r\nTupleKey = 36,0,0,0\r\n");
                var store = new KeybindStore(g.Dir);
                store.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
                var rows = store.Entries.Where(e => e.Editable && e.Format != KeybindFormat.Gamepad).ToList();
                Check(store.Entries.All(e => e.Key != "FrameGenToggle"), "FrameGenToggle is no hotkey: the mod reads no key from it");

                const int F1 = 0x70, F12 = 0x7B, F13 = 0x7C, F24 = 0x87, Insert = 0x2D, Pause = 0x13, Esc = 0x1B, Mouse4 = 5, LeftAlt = 0xA4, Num0 = 0x60, Delete = 0x2E, Semicolon = 0xBA;
                var kinds = new[] {  // the row, the keys it takes, the keys it refuses
                    Tuple.Create("Menu:Menu.KeyTripleTap", new[] { Esc }, new[] { F1, Insert, (int)'A', 0x0D, Mouse4, LeftAlt }),
                    Tuple.Create("Menu:Menu.Key", new[] { F1, F12, Insert, 0x24, 0x23, 0x21, 0x22, Pause, 0x91 }, new[] { F13, Delete, Num0, (int)'A', (int)'1', Esc, Mouse4 }),
                    Tuple.Create("BossRematch:Menu.Hotkey", new[] { F1, F12, F13, F24 }, new[] { Insert, Pause, (int)'A', Esc, 0 }),
                    Tuple.Create("Training:", new[] { F1, (int)'A', (int)'1', Num0, Semicolon, Mouse4 }, new[] { LeftAlt }),
                    Tuple.Create("ManifestKey:", new[] { F1, F12, (int)'0', (int)'9', Insert, Delete, 0x24, 0x23, 0x21, 0x22 }, new[] { F13, Pause, (int)'A', Num0, Esc, Mouse4 }),
                    Tuple.Create("OptiScaler:", new[] { F1, (int)'A', Insert, Semicolon }, new[] { Mouse4, LeftAlt }),
                    Tuple.Create("ReShade:", new[] { F1, (int)'A', Insert, Semicolon }, new[] { Mouse4, LeftAlt }),
                    Tuple.Create("Nioh3SkillMod:", new[] { F1, F12 }, new[] { F13, Insert, (int)'A', Mouse4 }),
                    Tuple.Create("YokaiMorphRevival:", new[] { F1, (int)'A', Num0, Mouse4, LeftAlt }, new[] { F13, Semicolon }),
                    Tuple.Create("Nioh3fps:", new[] { F1, (int)'A' }, new[] { F13, Semicolon, Mouse4, LeftAlt }),
                    Tuple.Create("ThirdParty:other.asi:Keys.NameKey", new[] { F1, (int)'A' }, new[] { F13, Semicolon, Mouse4, LeftAlt }),
                    Tuple.Create("ThirdParty:other.asi:Keys.", new[] { F1, (int)'A' }, new[] { Mouse4, LeftAlt })
                };
                Check(kinds.All(k => rows.Any(r => r.Id.StartsWith(k.Item1))), "a row of every kind is there: " + string.Join(", ", kinds.Where(k => !rows.Any(r => r.Id.StartsWith(k.Item1))).Select(k => k.Item1).ToArray()));
                foreach (var row in rows) {
                    var kind = kinds.FirstOrDefault(k => row.Id.StartsWith(k.Item1));
                    if (kind == null) { Fail("no rule is checked for the key row " + row.Id); continue; }
                    string before = FileOf(row), key = row.DisplayKey, wrong = "";
                    foreach (int vk in kind.Item3.Concat(new[] { 0x25, 0x26, 0x27, 0x28, 0x10, 0x11, 0x12, 0x5B, 1, 2, 4, 0xFF })) {
                        string said = null;
                        try { store.RebindKeyboard(row, vk, false, false, false); } catch (IOException error) { said = error.Message; }
                        if (said == null || !said.StartsWith(row.Label) || FileOf(row) != before || row.DisplayKey != key) wrong += " took 0x" + vk.ToString("X2");
                    }
                    foreach (int vk in kind.Item2) {
                        try {
                            store.RebindKeyboard(row, vk, false, false, false);
                            var again = new KeybindStore(g.Dir);
                            again.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
                            if (again.Entries.First(e => e.Id == row.Id).VkCode != vk) wrong += " did not keep 0x" + vk.ToString("X2");
                        } catch (IOException error) { wrong += " refused 0x" + vk.ToString("X2") + " (" + error.Message + ")"; }
                    }
                    Check(wrong == "", row.Id + " takes " + row.KeysText + (wrong == "" ? "" : ":" + wrong));
                    store.ResetEntry(row);
                }
                foreach (var row in rows) {
                    if (row.NeverOff) continue;
                    store.DisableEntry(row);
                    if (row.VkCode != 0) Fail(row.Id + " can be turned off");
                }

                // These manifests declare no shortcuts, as before 2.0.28: catalog.json has them. This is what arrives.
                Func<string, string> shown = id => { var e = store.Entries.First(x => x.Id == id); return string.Join("|", new object[] { e.ModDisplayName, e.Priority, e.Label, e.DefaultValue, e.RequiresShift, e.Editable, e.Help }); };
                Check(shown("Training:Practice.BossKeyKill") == "Training|3|Kill active boss|48|True|True|Practice hotkey (requires Shift while BossHotkeysShift=1).", "listed: " + shown("Training:Practice.BossKeyKill"));
                Check(shown("Training:Return.ReturnGateOpenButtons") == "Training|3|Return Gate open button|4096|False|False|Gamepad XInput button bitmask used at the arena Return Gate.", "listed: " + shown("Training:Return.ReturnGateOpenButtons"));
                Check(shown("BossRematch:Menu.PadGesture") == "Boss Rematch|2|Boss Rematch gamepad gesture|1|False|False|Hold Back/View + D-pad Up for 1 s to open Boss Rematch.", "listed: " + shown("BossRematch:Menu.PadGesture"));
                Check(store.Entries.Take(3).All(e => e.ModDisplayName == "Mod Menu" && e.Priority == 1) && store.Entries.Count(e => e.OpensMenu) == 2, "listed: the mod menu comes first");
                g.Put("Mods/BossRematch/Nioh3BossRematch.ini", "[Menu]\r\nPadGesture=0\r\n");
                g.Put("Mods/Training/Nioh3Training.ini", "[Debug]\r\nHotkeys=0\r\n[Practice]\r\nBossHotkeysShift=0\r\n");
                store.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
                Check(!store.Entries.First(e => e.Id == "Training:Debug.FreezeKey").IsFeatureEnabled && store.Entries.First(e => e.Id == "Training:Practice.BossKeyKill").IsFeatureEnabled
                    && shown("Training:Practice.BossKeyKill").EndsWith("|False|True|Practice hotkey.") && store.Entries.First(e => e.Id == "BossRematch:Menu.PadGesture").RawValue == "None",
                    "listed: a mod's own switches for its shortcuts count");
                rows = store.Entries.Where(r => r.Editable && r.Format != KeybindFormat.Gamepad).ToList();

                // Auto-resolve goes by the same lists: whatever it has to move, no row ends up with a key its mod does not read.
                foreach (var row in rows) {
                    row.RawValue = KeyMap.FormatValueForIni(row, row.Takes(0x76) ? 0x76 : 0x1B, false, false, false);
                    KeybindStore.ParseEntry(row);
                }
                store.AutoResolveConflicts();
                Check(rows.All(r => r.Takes(r.VkCode)), "auto-resolve only gives keys the mod reads: " + string.Join(", ", rows.Where(r => !r.Takes(r.VkCode)).Select(r => r.Id + "=" + r.DisplayKey).ToArray()));
                Check(KeyMap.Describe(store.Entries.First(e => e.Id == "Menu:Menu.Key").Keys) == "F1–F12, Insert, Home, End, Page Up, Page Down, Pause, or Scroll Lock" && KeyMap.Describe(store.Entries.First(e => e.Id == "Menu:Menu.KeyTripleTap").Keys) == "Esc" && KeyMap.Describe(KeyMap.FunctionKeys(24)) == "F1–F24", "the key lists read well");
            } finally { LiveBridge.GameRunningOverride = over; }
        }
    }
}
