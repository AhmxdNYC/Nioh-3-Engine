using System;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // The Skill Mod comes with its own loader and many data files: every version is installed, updated and repaired.
    static partial class Verify {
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
            Check(() => Hash(Path.Combine(keep, "dinput8.dll")) == keptHash, "an existing ASI loader named dinput8.dll is kept");
            Check(() => !File.Exists(Path.Combine(keep, "winmm.dll")) && !File.Exists(Path.Combine(keep, "version.dll")), "an existing ASI loader is not copied to another name");
            Check(() => File.Exists(Path.Combine(keep, "Nioh3SkillMod.asi.shrine-off")) && !File.Exists(Path.Combine(keep, "Nioh3SkillMod.asi")), "the skill asi lands off");
            Check(() => File.ReadAllText(Path.Combine(keep, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "the skill folder lands next to the exe");

            string move = SkillGame(temp, "move");
            File.WriteAllBytes(Path.Combine(move, "dinput8.dll"), other);
            new Library(move).ImportSkillPack(pack);
            Check(() => other.SequenceEqual(File.ReadAllBytes(Path.Combine(move, "dinput8.dll"))), "a dinput8.dll that is not an ASI loader is kept");
            Check(() => incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(move, "winmm.dll"))), "the skill loader moves to winmm.dll");
            Check(() => !File.Exists(Path.Combine(move, "version.dll")), "winmm.dll is used before version.dll");
            Check(() => File.ReadAllText(Path.Combine(move, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "the skill folder still lands when the loader moves");

            string version = SkillGame(temp, "version");
            File.WriteAllBytes(Path.Combine(version, "dinput8.dll"), other);
            File.WriteAllBytes(Path.Combine(version, "winmm.dll"), Encoding.ASCII.GetBytes("taken"));
            new Library(version).ImportSkillPack(pack);
            Check(() => Encoding.ASCII.GetBytes("taken").SequenceEqual(File.ReadAllBytes(Path.Combine(version, "winmm.dll"))), "a taken winmm.dll is kept");
            Check(() => incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(version, "version.dll"))), "the skill loader moves to version.dll when winmm.dll is taken");
            Check(() => other.SequenceEqual(File.ReadAllBytes(Path.Combine(version, "dinput8.dll"))), "version.dll placement still keeps dinput8.dll");

            // Linux report: kassent's plugin loader at dinput8.dll + an ASI loader at winmm.dll must not get a 2nd copy
            string twice = SkillGame(temp, "twice");
            File.WriteAllBytes(Path.Combine(twice, "dinput8.dll"), Encoding.ASCII.GetBytes("nioh3_plugin_initialize kassent"));
            File.WriteAllBytes(Path.Combine(twice, "winmm.dll"), mine);
            new Library(twice).ImportSkillPack(pack);
            Check(() => mine.SequenceEqual(File.ReadAllBytes(Path.Combine(twice, "winmm.dll"))) && !File.Exists(Path.Combine(twice, "version.dll"))
                && ModCompat.ScanUalLoaders(twice).Count == 1, "an ASI loader at winmm.dll is reused, never a second copy");

            string zip = Path.Combine(temp, "skill.zip");
            WriteZip(zip, new[] { "Nioh3SkillMod.asi", "dinput8.dll", "Nioh3SkillMod/SkillConfig/keep.txt" },
                new[] { Encoding.ASCII.GetBytes("SKILLASI"), incoming, Encoding.ASCII.GetBytes("options") });
            string zipped = SkillGame(temp, "zip");
            File.WriteAllBytes(Path.Combine(zipped, "dinput8.dll"), other);
            new Library(zipped).ImportSkillPack(zip);
            Check(() => incoming.SequenceEqual(File.ReadAllBytes(Path.Combine(zipped, "winmm.dll"))), "a skill zip moves the loader to winmm.dll");
            Check(() => File.ReadAllText(Path.Combine(zipped, "Nioh3SkillMod", "SkillConfig", "keep.txt")) == "options", "a skill zip lands the skill folder");
            Check(() => other.SequenceEqual(File.ReadAllBytes(Path.Combine(zipped, "dinput8.dll"))), "a skill zip keeps a dinput8.dll that is not an ASI loader");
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
            Check(() => r1.Ok == 1 && r1.Errors.Count == 0, "Skill Mod v2.2 zip imports with no skipped files");
            Check(() => File.Exists(Path.Combine(fresh, "Nioh3SkillMod.asi.shrine-off")) && !File.Exists(Path.Combine(fresh, "Nioh3SkillMod.asi"))
                && ModCompat.ScanUalLoaders(fresh).SequenceEqual(new[] { "dinput8.dll" }), "Skill Mod v2.2 lands off with its loader as dinput8.dll");
            Check(() => AllV22Data(fresh) && File.Exists(Path.Combine(fresh, "README.txt")), "Skill Mod v2.2 scripts/ng3, ngs2, defaults, PNGs and README are mirrored next to Nioh3.exe");

            // update over v1.9 (on): asi updated in place, still on, old copies backed up, player's yaml kept, old loader kept
            string upd = SkillV19Game(temp, "v22-update-on", true);
            byte[] oldLoader = File.ReadAllBytes(Path.Combine(upd, "dinput8.dll"));
            var r2 = new Library(upd).ImportDrop(new[] { zip }, true);
            Check(() => r2.Ok == 1 && r2.Errors.Count == 0, "Skill Mod v2.2 imports over an installed v1.9 (no 'already exists' refusal)");
            Check(() => File.ReadAllBytes(Path.Combine(upd, "Nioh3SkillMod.asi")).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi"))
                && !File.Exists(Path.Combine(upd, "Nioh3SkillMod.asi" + Library.Parked)), "an enabled Skill Mod is updated in place and stays on");
            string bak = BackupDirOf(upd);
            Check(() => bak != null && File.ReadAllText(Path.Combine(bak, "Nioh3SkillMod.asi")) == "v1.9 asi"
                && File.ReadAllText(Path.Combine(bak, "Nioh3SkillMod", "scripts", "runtime.lua")) == "-- v1.9 runtime\n",
                "replaced Skill Mod files are kept in shrine-import-backup-<time>");
            Check(() => AllV22Data(upd) && File.ReadAllText(Path.Combine(upd, "Nioh3SkillMod", "SkillMod.yaml")) == "general:\n  menu_key: F6\n"
                && File.ReadAllText(Path.Combine(upd, "Nioh3SkillMod", "SkillConfig_v1.9.yaml")) == "slots: mine\n",
                "the v2.2 data merges in and the player's own SkillMod.yaml / v1.9 slots stay");
            Check(() => File.ReadAllBytes(Path.Combine(upd, "dinput8.dll")).SequenceEqual(oldLoader) && !File.Exists(Path.Combine(upd, "winmm.dll"))
                && ModCompat.ScanUalLoaders(upd).Count == 1, "updating keeps the one ASI loader already there");

            string updOff = SkillV19Game(temp, "v22-update-off", false);
            var r3 = new Library(updOff).ImportDrop(new[] { zip }, true);
            Check(() => r3.Errors.Count == 0 && !File.Exists(Path.Combine(updOff, "Nioh3SkillMod.asi"))
                && File.ReadAllBytes(Path.Combine(updOff, "Nioh3SkillMod.asi" + Library.Parked)).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi")),
                "a disabled Skill Mod is updated in place and stays off");

            // the same zip again changes nothing and makes no backup
            var r4 = new Library(fresh).ImportDrop(new[] { zip }, true);
            Check(() => r4.Errors.Count == 0 && BackupDirOf(fresh) == null && AllV22Data(fresh), "dropping the same Skill Mod again is a clean no-op");

            // the extracted items picked together (what players drag from the unzipped folder)
            string extracted = SkillV22Folder(temp, "v22-extracted");
            string[] picked = new[] { "dinput8.dll", "Nioh3SkillMod.asi", "README.txt", "Nioh3SkillMod" }.Select(n => Path.Combine(extracted, n)).ToArray();
            string multi = SkillV19Game(temp, "v22-multi", true);
            var r5 = new Library(multi).ImportDrop(picked, true);
            Check(() => r5.Ok == 1 && r5.Errors.Count == 0 && AllV22Data(multi)
                && File.ReadAllBytes(Path.Combine(multi, "Nioh3SkillMod.asi")).SequenceEqual(SkillV22Bytes("Nioh3SkillMod.asi")),
                "picking dinput8.dll + Nioh3SkillMod.asi + README.txt + Nioh3SkillMod\\ together imports as one Skill Mod");
            Check(() => Directory.Exists(extracted) && File.Exists(picked[0]), "a multi-pick drop leaves the source files alone");

            // only the data folder
            string dataOnly = SkillGame(temp, "v22-data");
            var r6 = new Library(dataOnly).ImportDrop(new[] { Path.Combine(extracted, "Nioh3SkillMod") }, true);
            Check(() => r6.Errors.Count == 0 && AllV22Data(dataOnly) && !Directory.Exists(Path.Combine(dataOnly, "scripts")),
                "dropping just the Nioh3SkillMod folder lands as <game>\\Nioh3SkillMod (not spilled into the game root)");

            // a player-edited v2.2 slot file is kept on re-import
            File.WriteAllText(Path.Combine(fresh, "Nioh3SkillMod", "SkillConfig_v2.2.yaml"), "slots: edited\n");
            var r7 = new Library(fresh).ImportDrop(new[] { zip }, true);
            Check(() => r7.Errors.Count == 0 && File.ReadAllText(Path.Combine(fresh, "Nioh3SkillMod", "SkillConfig_v2.2.yaml")) == "slots: edited\n"
                && r7.Soft.Any(s => s.Contains("kept your existing")), "a player-edited SkillConfig yaml is kept with a soft note");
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
            Check(() => held != null && held.Held && held.Text.Contains("Left the files alone"), "an unsafe loader ini is reported and not written");
            Check(() => File.Exists(Path.Combine(bad, "dxgi.dll")) && !File.Exists(Path.Combine(bad, "d3d12.dll")), "unsafe ini blocks the reshade rename");
            Check(() => File.ReadAllBytes(Path.Combine(bad, "dinput8.ini")).SequenceEqual(before), "unsafe utf-16 ini bytes stay, including the Japanese text");
            Check(() => File.ReadAllBytes(Path.Combine(bad, "dxgi.dll")).SequenceEqual(dxgi), "unsafe ini leaves the reshade bytes where they were");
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
            Check(() => SkillModFiles.ActiveSettingsYaml(sd) == v22,
                "Skill Mod file = SkillMod_<manifest version>.yaml (v2.2), the exact rule of the mod's runtime.lua");

            var st = new SettingsStore(g);
            var cat = st.Categories.FirstOrDefault(c => c.Id == "SkillMod:SkillMod.yaml");
            var hold = cat == null ? null : cat.Items.FirstOrDefault(i => i.YamlPathKey == "general.spirit_hold");
            Check(() => cat != null && cat.IniPath == v22 && hold != null && hold.Value == "no"
                && !st.Categories.Any(c => c.IniPath != null && (Path.GetFileName(c.IniPath).Equals("SkillMod.yaml", StringComparison.OrdinalIgnoreCase)
                    || Path.GetFileName(c.IniPath).Equals("SkillMod_v2.10.yaml", StringComparison.OrdinalIgnoreCase))),
                "Settings reads SkillMod_v2.2.yaml (defaults until the mod makes it) and hides the stale SkillMod.yaml / other versions");
            st.SetValue(hold, "yes");
            Check(() => File.Exists(v22) && File.ReadAllText(v22).Contains("spirit_hold: yes") && File.ReadAllText(v22).Contains("# CT 50 Sample")
                && File.ReadAllText(Path.Combine(sd, "SkillMod.yaml")).Contains("menu_key: F7"),
                "Settings writes SkillMod_v2.2.yaml from the defaults; the old SkillMod.yaml is left alone");

            var kb = new KeybindStore(g);
            kb.Reload(new Library(g), new SettingsStore(g));
            var ke = kb.Entries.FirstOrDefault(e => e.Id == "Nioh3SkillMod:general.menu_key");
            Check(() => ke != null && ke.IniPath == v22 && ke.DisplayKey == "F5" && ke.IniDisplay == "Nioh3SkillMod/SkillMod_v2.2.yaml",
                "Keybinds reads menu_key from SkillMod_v2.2.yaml, not SkillMod.yaml (F7)");
            kb.RebindKeyboard(ke, 0x75, false, false, false);
            Check(() => File.ReadAllText(v22).Contains("menu_key: F6") && File.ReadAllText(Path.Combine(sd, "SkillMod.yaml")).Contains("menu_key: F7"),
                "Keybinds rebind writes F6 into SkillMod_v2.2.yaml");

            // B. dev pack dv1.9.10 -> SkillMod_dv1.9.yaml (fileVer)
            string gd = Path.Combine(temp, "skillmod-dev");
            Directory.CreateDirectory(Path.Combine(gd, "scripts"));
            File.WriteAllText(Path.Combine(gd, "scripts", "manifest.lua"), "{id = 1, description = \"Nioh 3 Skill Mod dv1.9.10\", parent = nil}", utf);
            Check(() => Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gd)) == "SkillMod_dv1.9.yaml",
                "a dev pack dv1.9.10 shares SkillMod_dv1.9.yaml like the mod's fileVer");

            // C. no manifest: newest SkillMod_v*.yaml by version number (v2.10 > v2.9), else SkillMod.yaml; never invents a versioned name
            string gn = Path.Combine(temp, "skillmod-nomanifest");
            Directory.CreateDirectory(gn);
            Check(() => Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gn)) == "SkillMod.yaml",
                "no manifest and no versioned file: SkillMod.yaml (no new versioned file)");
            File.WriteAllText(Path.Combine(gn, "SkillMod.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_v2.9.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_v2.10.yaml"), "general:\n", utf);
            File.WriteAllText(Path.Combine(gn, "SkillMod_vX.yaml"), "general:\n", utf);
            Check(() => Path.GetFileName(SkillModFiles.ActiveSettingsYaml(gn)) == "SkillMod_v2.10.yaml",
                "no manifest: newest SkillMod_v*.yaml by version number (v2.10 over v2.9)");
        }
    }
}
