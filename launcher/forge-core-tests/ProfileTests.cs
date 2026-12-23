using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    static partial class Verify {
        static void ProfileTests(string temp) {
            LiveBridge.GameRunningOverride = () => false;
            try {
                QuickProfiles();
                ProfileFilesTests(new FakeGame(temp, "profile-files"));
                ProfileUndoTests(new FakeGame(temp, "profile-undo"));
                ProfileNamesTests(new FakeGame(temp, "profile-names"));
            } finally {
                LiveBridge.GameRunningOverride = null;
                ProfileStore.BeforeWrite = null;
            }
        }

        // What our mods say about the quick profiles in the catalog arrives as it always was.
        static void QuickProfiles() {
            var all = ProfileStore.GetBuiltInProfiles();
            Func<string, string> of = id => { var p = all.First(x => x.Id == "builtin:" + id); return p.Description + " | " + string.Join(", ", p.Settings.Select(s => s.ModBase + "." + s.Section + "." + s.Key + "=" + s.Value).ToArray()); };
            Check(of("desktop") == "Balanced desktop setup: Optimized CPU/GPU fixes, all gameplay modules on, FPS counter visible, FrameWarp off. | "
                + "Nioh3EngineFix.ExtraPerf.Preset=2, Nioh3EngineFix.Latency.FrameWarp=0, Nioh3EngineFix.Overlay.FpsCounter=1", "quick profile: " + of("desktop"));
            Check(of("handheld60") == "Tuned for Steam Deck / ROG Ally: Handheld 60 preset (ExtraPerf=8), FPS + frame-time counter on, FrameWarp off. | "
                + "Nioh3EngineFix.ExtraPerf.Preset=8, Nioh3EngineFix.Latency.FrameWarp=0, Nioh3EngineFix.Overlay.FpsCounter=1, Nioh3EngineFix.Overlay.FrameTime=1", "quick profile: " + of("handheld60"));
            Check(of("bosslab").EndsWith(" | Nioh3SkipLoadPrompt.General.AutoContinueLoad=1"), "quick profile: " + of("bosslab"));
            var lab = all.First(x => x.Id == "builtin:bosslab").Modules;
            Check(new[] { "StyleMeter", "FrameMeter", "DpsMeter" }.All(m => lab.ContainsKey(m) && lab[m]), "Boss Lab turns the meters on: their switch in [Mods] is the only one");
            Check(of("perfonly").EndsWith(" | Nioh3EngineFix.ExtraPerf.Preset=2, Nioh3EngineFix.Latency.FrameWarp=0"), "quick profile: " + of("perfonly"));
        }

        static SettingItem Row(SettingsStore s, string ini, string key) {
            return s.Categories.SelectMany(c => c.Items).First(i => i.IniDisplay.Replace('\\', '/').EndsWith(ini, StringComparison.OrdinalIgnoreCase) && i.Key == key);
        }

        // Settings of other mods go back to the very file they came from, and Reset still knows the author's value.
        static void ProfileFilesTests(FakeGame g) {
            g.Put("Nioh3Engine.asi", "ENGINE");
            g.Put("plugins/Morph.dll", "DLL");
            g.Put("plugins/Morph.ini", "[General]\r\nPower=1\r\nSpeed=2\r\n");
            g.Put("Mods/Extra/Extra.dll", "DLL");
            g.Put("Mods/Extra/manifest.ini", "[mod]\r\nname=Extra\r\ndll=Extra.dll\r\nini=Extra.ini\r\n[row]\r\nsection=Main\r\nkey=Level\r\nlabel=Level\r\ntype=slider\r\nmin=0\r\nmax=9\r\nstep=1\r\ndefault=3\r\n");
            g.Put("Mods/Extra/Extra.ini", "[Main]\r\nLevel=3\r\n");
            g.Put("Nioh3SkillMod.asi", "ASI");
            g.Put("Nioh3SkillMod/SkillMod.default.yaml", "general:\n  spirit_hold: no\nitems:\n  sword:\n    enabled: on\n  spear:\n    enabled: on\n");
            var lib = new Library(g.Dir);
            var s = new SettingsStore(g.Dir);

            s.SetValue(Row(s, "plugins/Morph.ini", "Power"), "0");
            var skill = s.Categories.SelectMany(c => c.Items).ToDictionary(i => i.Id, i => i);
            s.SetValue(skill["SkillMod:items.spear.enabled"], "off");
            var level = s.Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.Key == "Level");
            if (level != null) s.SetValue(level, "7");
            Check(level != null && level.IniPath == g.At("Mods/Extra/Extra.ini"), "another author's module shows its own settings");
            ProfileStore.SaveCustom(g.Dir, ProfileStore.SnapshotCurrent("Mine", lib, s));

            // the files as their authors ship them, on another PC
            g.Put("plugins/Morph.ini", "[General]\r\nPower=1\r\nSpeed=2\r\n");
            g.Put("Mods/Extra/Extra.ini", "[Main]\r\nLevel=3\r\n");
            foreach (string f in Directory.GetFiles(g.At("Nioh3SkillMod"), "*.yaml")) if (!f.EndsWith(".default.yaml")) File.Delete(f);
            if (File.Exists(g.At("shrine-defaults.json"))) File.Delete(g.At("shrine-defaults.json"));
            s.Reload();
            ProfileStore.Apply(ProfileStore.ListAll(g.Dir).First(p => p.Name == "Mine"), lib, s);
            Check(g.Get("plugins/Morph.ini").Contains("Power=0") && !File.Exists(g.At("Morph.ini")), "a profile writes a plugin's setting to the ini in plugins");
            Check(g.Get("Mods/Extra/Extra.ini").Contains("Level=7") && !File.Exists(g.At("Extra.ini")), "a profile writes another module's setting to the ini in its folder");
            string yaml = string.Join("", Directory.GetFiles(g.At("Nioh3SkillMod"), "*.yaml").Where(f => !f.EndsWith(".default.yaml")).Select(f => File.ReadAllText(f)).ToArray());
            Check(yaml.Replace(" ", "").Contains("spear:\nenabled:off") && yaml.Replace(" ", "").Contains("sword:\nenabled:on"), "a profile writes a Skill Mod setting to its yaml, to the right one of two with the same name");
            Check(!Directory.GetFiles(g.Dir, "*.ini").Any(f => Path.GetFileName(f).StartsWith("SkillMod")), "a profile makes no ini for a yaml setting");

            s.Reload();
            var power = Row(s, "plugins/Morph.ini", "Power");
            Check(power.Value == "0" && power.DefaultValue == "1", "Reset still knows the first value of a setting a profile changed");
            s.ResetItem(power);
            Check(g.Get("plugins/Morph.ini").Contains("Power=1"), "Reset after a profile puts the first value back");

            // saved by an older version: only the file's name
            var old = new ModProfile { Name = "Old" };
            old.Settings.Add(new ProfileIniSetting { ModBase = "Morph", Section = "General", Key = "Speed", Value = "9" });
            old.Settings.Add(new ProfileIniSetting { ModBase = "GoneMod", Section = "A", Key = "B", Value = "1" });
            ProfileStore.Apply(old, lib, s);
            Check(g.Get("plugins/Morph.ini").Contains("Speed=9") && !File.Exists(g.At("Morph.ini")), "an older profile finds a plugin's ini by its name");
            Check(!File.Exists(g.At("GoneMod.ini")), "a profile leaves the settings of a mod that is not installed");

            // a yaml of another mod: Reset after a change, also after a restart of Mod Forge
            g.Put("OtherMod.asi", "ASI");
            g.Put("OtherMod/config.yaml", "speed: 5\ngroup:\n  power: 1\n");
            s.Reload();
            var speed = s.Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.Key == "speed" && i.IsSkillModYaml);
            Check(speed != null, "another mod's yaml settings are listed");
            if (speed == null) return;
            s.SetValue(speed, "8");
            s.Reload();
            speed = s.Categories.SelectMany(c => c.Items).First(i => i.Key == "speed" && i.IsSkillModYaml);
            Check(speed.Value == "8" && speed.DefaultValue == "5", "Reset knows the first value in another mod's yaml");

            // keys above the first [section]
            g.Put("plugins/Flat.ini", "Loose=1\r\n[Main]\r\nTight=1\r\n");
            g.Put("plugins/Flat.dll", "DLL");
            s.Reload();
            var flat = s.Categories.SelectMany(c => c.Items).Where(i => i.IniDisplay.EndsWith("Flat.ini", StringComparison.OrdinalIgnoreCase)).Select(i => i.Key).ToArray();
            var snap = ProfileStore.SnapshotCurrent("Flat", lib, s);
            Check(string.Join(",", flat) == "Tight" && !snap.Settings.Any(x => string.IsNullOrEmpty(x.Section)), "a key above the first [section] is not a setting here, so a profile never holds one");
        }

        // All or nothing: a profile that cannot be applied changes nothing.
        static void ProfileUndoTests(FakeGame g) {
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string m in new[] { "EngineFix", "Training", "StyleMeter" }) g.Module(m);
            g.Put("Nioh3Engine.ini", "[Mods]\r\nTraining=1\r\nStyleMeter=1\r\n");
            g.Put("Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=2\r\n");
            g.Put("cancel.asi", "ASI");
            g.Put("cancel.ini", "[cancel]\r\ndodge=1\r\n");
            var lib = new Library(g.Dir);
            var s = new SettingsStore(g.Dir);
            var p = new ModProfile { Name = "Undo" };
            p.Modules["Training"] = false;
            p.Modules["cancel.asi"] = false;
            p.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "ExtraPerf", Key = "Preset", Value = "8" });
            p.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3Training", Section = "Debug", Key = "FreezeKey", Value = "121" });
            Func<string> state = () => string.Join("|", Directory.GetFiles(g.Dir, "*", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal)
                .Where(f => !Path.GetFileName(f).StartsWith("shrine-", StringComparison.OrdinalIgnoreCase)).Select(f => f + "=" + File.ReadAllText(f)).ToArray());
            string before = state();

            int writes = 0;
            ProfileStore.BeforeWrite = path => { if (++writes == 2) throw new IOException("The disk is full."); };
            string error = ErrorOf(() => ProfileStore.Apply(p, lib, s));
            ProfileStore.BeforeWrite = null;
            Check(writes == 2 && error != null && error.Contains("The disk is full.") && state() == before,
                "a profile that fails halfway puts every switch and file back (" + error + ")");

            // seen before anything is touched: an ini path that is a folder
            Directory.CreateDirectory(g.At("Mods/Training/Nioh3Training.ini"));
            writes = 0;
            ProfileStore.BeforeWrite = path => writes++;
            error = ErrorOf(() => ProfileStore.Apply(p, lib, s));
            ProfileStore.BeforeWrite = null;
            Check(error != null && writes == 0 && state() == before, "a profile with a file it cannot write changes nothing");
            Directory.Delete(g.At("Mods/Training/Nioh3Training.ini"));

            var res = ProfileStore.Apply(p, lib, s);
            Check(File.Exists(g.At("cancel.asi" + Library.Parked)) && g.Get("Performance/EngineFix/Nioh3EngineFix.ini").Contains("Preset=8")
                && !lib.Read().First(m => m.ModuleKey == "Training").Enabled && res.SettingsWritten == 2, "the same profile applies once nothing is in the way");
        }

        // No profile replaces another one unasked.
        static void ProfileNamesTests(FakeGame g) {
            Func<string, string, ModProfile> made = (name, value) => {
                var p = new ModProfile { Name = name, Description = "d" };
                p.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "ExtraPerf", Key = "Preset", Value = value });
                return p;
            };
            Func<string, string> valueOf = name => {
                var p = ProfileStore.ListAll(g.Dir).FirstOrDefault(x => !x.BuiltIn && x.Name == name);
                return p == null ? null : p.Settings[0].Value;
            };
            ProfileStore.SaveCustom(g.Dir, made("Boss Lab", "1"));
            ProfileStore.SaveCustom(g.Dir, made("Boss-Lab!", "2"));
            Check(valueOf("Boss Lab") == "1" && valueOf("Boss-Lab!") == "2", "two profiles whose names differ only in signs are both kept");
            var again = made("Boss Lab", "3");
            ProfileStore.SaveCustom(g.Dir, again);
            Check(valueOf("Boss Lab") == "1" && again.Name == "Boss Lab 2" && valueOf("Boss Lab 2") == "3", "saving under a name in use makes a new profile with a number");
            ProfileStore.SaveCustom(g.Dir, made("\u30DC\u30B9", "4"));
            ProfileStore.SaveCustom(g.Dir, made("\u7DF4\u7FD2", "5"));
            Check(valueOf("\u30DC\u30B9") == "4" && valueOf("\u7DF4\u7FD2") == "5", "two profiles with Japanese names are both kept");
            var ids = ProfileStore.ListAll(g.Dir).Select(p => p.Id).ToList();
            Check(ids.Distinct(StringComparer.OrdinalIgnoreCase).Count() == ids.Count, "every profile in the list has an id of its own");

            string file = Path.Combine(g.Dir, "in.json");
            ProfileStore.ExportToFile(made("Boss Lab", "6"), file);
            var imported = ProfileStore.ImportFromFile(g.Dir, file);
            Check(valueOf("Boss Lab") == "1" && valueOf(imported.Name) == "6", "an imported profile does not replace one of the same name (" + imported.Name + ")");
            int count = ProfileStore.ListAll(g.Dir).Count;
            ProfileStore.ImportFromFile(g.Dir, imported.FilePath);
            Check(ProfileStore.ListAll(g.Dir).Count == count, "importing the very same profile again adds nothing");

            var second = ProfileStore.ListAll(g.Dir).First(p => p.Name == "Boss-Lab!");
            string error = ErrorOf(() => ProfileStore.UpdateProfile(g.Dir, second, "Boss Lab", "x", false, null, null));
            Check(error != null && valueOf("Boss Lab") == "1" && valueOf("Boss-Lab!") == "2", "renaming to a name in use is refused (" + error + ")");
            var renamed = ProfileStore.UpdateProfile(g.Dir, second, "Lab", "x", false, null, null);
            Check(valueOf("Lab") == "2" && valueOf("Boss-Lab!") == null && ProfileStore.UpdateProfile(g.Dir, renamed, "Lab", "y", false, null, null).FilePath == renamed.FilePath,
                "renaming to a free name moves the profile, and saving it again keeps its file");
        }
    }
}
