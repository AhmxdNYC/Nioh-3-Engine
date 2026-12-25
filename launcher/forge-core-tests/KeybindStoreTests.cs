using System;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // The hotkeys Mod Forge finds, their conflicts, and what it writes for a new key.
    static partial class Verify {
        static void KeybindsTests(string temp) {
            string folder = Path.Combine(temp, "keybinds-test");
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRush"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("PROXY"));
            File.WriteAllBytes(Path.Combine(folder, "FreeCam.asi"), Encoding.ASCII.GetBytes("FREECAM"));

            // The menu tool, whatever runs the menu in this version: its keys are its own.
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Tools", "Menu"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Tools", "Menu", "Nioh3Menu.dll"), Encoding.ASCII.GetBytes("MENU"));
            File.WriteAllText(Path.Combine(folder, "Mods", "Tools", "Menu", "manifest.ini"),
                "[Mod]\r\nName=Menu\r\nTool=1\r\nDll=Nioh3Menu.dll\r\nDisplayName=Menu & Overlay\r\nIni=Nioh3Menu.ini\r\n[Feature]\r\nId=InputDisplay\r\nSection=Menu\r\nKey=InputDisplay\r\n", new UTF8Encoding(false));

            // The menu F10, Lantern F9 (collides with Training FreezeKey=120=F9!),
            // OptiScaler auto (FG=Home collides with ReShade KeyOverlay=36,0,0,0=Home!),
            // FreeCam.ini ToggleKey=F10 (collides with EngineFix F10!)
            File.WriteAllBytes(Path.Combine(folder, "Lantern.asi"), Encoding.ASCII.GetBytes("LANTERN"));
            File.WriteAllText(Path.Combine(folder, "Lantern.ini"), "[Hotkeys]\r\nToggleKey = F9\r\n", new UTF8Encoding(false));
            // One boss had a key and a pad gesture of its own once: lines that stayed in its file are no shortcut
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.ini"),
                "[Menu]\r\nOverlay = 1\r\nHotkey = F10\r\nPadGesture = 1\r\n", new UTF8Encoding(false));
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

            Check(() => kb.Entries.All(e => e.ModKey != "BossRush" && e.IniDisplay.IndexOf("BossRush", StringComparison.OrdinalIgnoreCase) < 0), "Boss Rush has no shortcut, whatever its old file says");
            Check(() => kb.Conflicts.Count == 3, "detects all 3 cross-format conflicts (F10, F9, Home)");
            var menuKey = kb.Entries.First(e => e.Id == "Menu:Menu.Key");
            Check(() => menuKey.IsModEnabled && menuKey.ModKey == "Menu" && menuKey.ModDisplayName == "Mod Menu" && menuKey.IniPath == Path.Combine(folder, "Mods", "Tools", "Menu", "Nioh3Menu.ini") && !File.Exists(menuKey.IniPath),
                "the menu tool's default key is listed under its own name before Nioh3Menu.ini exists");
            Check(() => kb.Conflicts.Any(c => c.CanonicalKey == "KB:F9" && c.Entries.Count == 2),
                "detects KeyName F9 clashing with VkDecimal 120 (F9)");
            Check(() => kb.Conflicts.Any(c => c.CanonicalKey == "KB:HOME" && c.Entries.Count == 2),
                "detects OptiScaler auto Home clashing with ReShade 36,0,0,0 (Home)");
            Check(() => kb.Conflicts.Any(c => c.CanonicalKey == "KB:F10" && c.Entries.Count == 2),
                "detects 3rd-party FreeCam.ini ToggleKey=F10 clashing with EngineFix F10");

            // Turning FreeCam.asi OFF removes its conflict dynamically
            var freeCam = lib.Read().First(m => m.Name == "FreeCam.asi");
            lib.Toggle(freeCam);
            kb.Reload(lib, settings);
            Check(() => kb.Conflicts.Count == 2 && !kb.Conflicts.Any(c => c.CanonicalKey == "KB:F10"),
                "disabling a conflicting mod clears its conflict immediately");

            // Turning FreeCam.asi back ON restores the F10 conflict
            freeCam.Enabled = false;
            lib.Toggle(freeCam);
            kb.Reload(lib, settings);
            Check(() => kb.Conflicts.Count == 3, "re-enabling FreeCam restores the F10 conflict");

            // Manual rebind preserves native ReShade tuple format with modifiers
            var rsOverlay = kb.Entries.First(e => e.Id == "ReShade:INPUT.KeyOverlay");
            kb.RebindKeyboard(rsOverlay, 0x7A, false, true, false); // Shift+F11
            var rsDisk = IniFile.Read(Path.Combine(folder, "ReShade.ini"));
            Check(() => rsDisk["INPUT"]["KeyOverlay"] == "122,0,1,0" && kb.Conflicts.Count == 2,
                "manual ReShade rebind writes vk,ctrl,shift,alt tuple and clears Home conflict");

            // Reset restores Home conflict so AutoResolve handles all 3
            kb.ResetEntry(rsOverlay);
            Check(() => kb.Conflicts.Count == 3, "resetting ReShade KeyOverlay restores default 36,0,0,0");

            // EngineFix KeyName refuses unsupported letter key
            var efMenu = kb.Entries.First(e => e.Id == "Menu:Menu.Key");
            bool refusedLetter = false;
            try { kb.RebindKeyboard(efMenu, (int)'A', false, false, false); } catch (IOException) { refusedLetter = true; }
            Check(refusedLetter, "EngineFix KeyName refuses unsupported gameplay letter keys");

            // 1-click Auto-Resolve fixes all 3 conflicts while preserving higher-priority primary bindings
            var resolved = kb.AutoResolveConflicts();
            Check(() => resolved.ResolvedCount == 3 && resolved.RemainingConflicts == 0 && kb.Conflicts.Count == 0,
                "AutoResolveConflicts resolves all 3 conflicts cleanly");
            Check(() => kb.Entries.First(e => e.Id == "Menu:Menu.Key").RawValue == "F10",
                "AutoResolve keeps primary EngineFix F10 binding intact");

            // Fresh store reload from disk confirms 0 conflicts persisted cleanly
            var fresh = new KeybindStore(folder);
            fresh.Reload(lib, new SettingsStore(folder));
            Check(() => fresh.Conflicts.Count == 0, "resolved keybinds persist on disk with 0 conflicts");

            // Real third-party mods tested with Shrine: Nioh3SkillMod (SkillMod.yaml general.menu_key), YokaiMorphRevival (plugins/*.ini), Nioh3fps
            string tpFolder = Path.Combine(temp, "keybinds-thirdparty");
            Directory.CreateDirectory(Path.Combine(tpFolder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "Nioh3SkillMod"));
            Directory.CreateDirectory(Path.Combine(tpFolder, "plugins"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(tpFolder, "dinput8.dll"), Encoding.ASCII.GetBytes("UAL"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(tpFolder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILLMOD"));
            File.WriteAllBytes(Path.Combine(tpFolder, "plugins", "YokaiMorphRevival.dll"), Encoding.ASCII.GetBytes("YOKAI"));
            new FakeGame(temp, "keybinds-thirdparty").Menu("[Menu]\r\nEnabled = 1\r\nKey = F10\r\n");
            File.WriteAllText(Path.Combine(tpFolder, "Mods", "Training", "Nioh3Training.ini"),
                "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 116\r\n", new UTF8Encoding(false));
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
            Check(() => skillEntry != null && skillEntry.Editable && skillEntry.DisplayKey == "F5",
                "Nioh3SkillMod reads general.menu_key=F5 from SkillMod.default.yaml as editable");
            Check(() => tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmYokaiModKey" && e.DisplayKey == "Left Alt")
                && tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmSlot3Key" && e.DisplayKey == "Mouse 4")
                && tpKb.Entries.Any(e => e.Id == "YokaiMorphRevival:General.KbmShrineMenuKey" && e.DisplayKey == "L"),
                "YokaiMorphRevival.ini parses LAlt, Mouse 4, and L shortcuts cleanly");
            Check(() => tpKb.Conflicts.Any(c => c.CanonicalKey == "KB:F5") && tpKb.Conflicts.Any(c => c.CanonicalKey == "KB:F10"),
                "detects Training F5 clashing with Nioh3SkillMod F5 and nioh3fps F10 clashing with EngineFix F10");

            // YokaiMorphRevival allows letter rebinding (not blocked by EngineFix key restrictions)
            var yokaiMenu = tpKb.Entries.First(e => e.Id == "YokaiMorphRevival:General.KbmShrineMenuKey");
            tpKb.RebindKeyboard(yokaiMenu, (int)'K', false, false, false);
            Check(() => IniFile.Read(Path.Combine(tpFolder, "plugins", "YokaiMorphRevival.ini"))["General"]["KbmShrineMenuKey"] == "K",
                "YokaiMorphRevival letter keybind writes K cleanly to plugins/YokaiMorphRevival.ini");

            // Manual SkillMod YAML rebind with modifier writes ctrl+F6 into SkillMod.yaml while keeping items section intact
            tpKb.RebindKeyboard(skillEntry, 0x75, true, false, false);
            string yamlWritten = File.ReadAllText(Path.Combine(tpFolder, "Nioh3SkillMod", "SkillMod.yaml"));
            Check(() => yamlWritten.Contains("menu_key: ctrl+F6") && yamlWritten.Contains("sample: on") && yamlWritten.Contains("# opens options"),
                "rebind writes ctrl+F6 into Nioh3SkillMod/SkillMod.yaml preserving YAML comments and items");
            tpKb.ResetEntry(skillEntry);

            // Auto-Resolve moves SkillMod.yaml off F5 (keeping Training priority 3 on F5) and moves nioh3fps off F10
            var tpRes = tpKb.AutoResolveConflicts();
            string yamlResolved = File.ReadAllText(Path.Combine(tpFolder, "Nioh3SkillMod", "SkillMod.yaml"));
            Check(() => tpRes.ResolvedCount == 2 && tpKb.Conflicts.Count == 0
                && !yamlResolved.Contains("menu_key: F5 ")
                && tpKb.Entries.First(e => e.Id == "Training:Debug.FreezeKey").DisplayKey == "F5"
                && tpKb.Entries.First(e => e.Id == "Menu:Menu.Key").DisplayKey == "F10",
                "AutoResolve rewrites SkillMod.yaml to a free F-key and keeps Training F5 + EngineFix F10");

            // Fail-soft: mods with no INI / no hotkeys / no manifest OR corrupt binary INI still import, toggle, and run cleanly
            string plainSrc = Path.Combine(temp, "NoHotkeysPassive.asi");
            File.WriteAllBytes(plainSrc, Encoding.ASCII.GetBytes("PASSIVE-MOD-NO-INI"));
            tpLib.Import(plainSrc);
            File.WriteAllBytes(Path.Combine(tpFolder, "CorruptIniMod.asi"), Encoding.ASCII.GetBytes("CORRUPT-MOD"));
            File.WriteAllBytes(Path.Combine(tpFolder, "CorruptIniMod.ini"), new byte[] { 0x00, 0xFF, 0xFE, 0x00, 0x89, 0x50, 0x4E, 0x47 });
            var passiveMod = tpLib.Read().FirstOrDefault(m => m.Name == "NoHotkeysPassive.asi");
            bool passiveEnabled = passiveMod != null && tpLib.Toggle(passiveMod);
            tpKb.Reload(tpLib, new SettingsStore(tpFolder));
            Check(() => passiveEnabled && File.Exists(Path.Combine(tpFolder, "NoHotkeysPassive.asi")) && tpKb.Conflicts.Count == 0,
                "mods with no hotkeys, no menu manifest, or corrupt binary INI still import, toggle, and leave launcher healthy");
        }
    }
}
