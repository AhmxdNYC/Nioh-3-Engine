using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Where our files are: the game folder, the Nioh3Engine folder, a Mods folder elsewhere; and the Folders page's list.
    static partial class Verify {
        static void Layout2Tests(string temp) {
            // A full install: Mods/, Performance/, UI/, manifests, non-dll folder
            string l2 = Path.Combine(temp, "layout2");
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "StyleMeter"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "CustomMod"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "CamKi"));
            Directory.CreateDirectory(Path.Combine(l2, "Mods", "EmptyData"));
            Directory.CreateDirectory(Path.Combine(l2, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(l2, "UI", "MiniHud"));
            File.WriteAllBytes(Path.Combine(l2, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(l2, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));

            string styleDll = Path.Combine(l2, "Mods", "StyleMeter", "Nioh3StyleMeter.dll");
            string customDll = Path.Combine(l2, "Mods", "CustomMod", "CustomMod.dll");
            string camDll = Path.Combine(l2, "Mods", "CamKi", "Nioh3CamKiProbe.dll");
            string efDll = Path.Combine(l2, "Performance", "EngineFix", "Nioh3EngineFix.dll");
            string hudDll = Path.Combine(l2, "UI", "MiniHud", "MiniHud.dll");
            File.WriteAllBytes(styleDll, Encoding.ASCII.GetBytes("STYLE-DLL-BYTES"));
            File.WriteAllBytes(customDll, Encoding.ASCII.GetBytes("CUSTOM-DLL-BYTES"));
            File.WriteAllBytes(camDll, Encoding.ASCII.GetBytes("CAMKI-DLL-BYTES"));
            File.WriteAllBytes(efDll, Encoding.ASCII.GetBytes("ENGINEFIX-DLL-BYTES"));
            File.WriteAllBytes(hudDll, Encoding.ASCII.GetBytes("HUD-DLL-BYTES"));
            File.WriteAllText(Path.Combine(l2, "Mods", "EmptyData", "readme.txt"), "data only");
            File.WriteAllText(Path.Combine(l2, "Mods", "StyleMeter", "manifest.ini"),
                "; Style Meter manifest\r\n[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\n\r\n[Row]\r\nLabel=Turn on\r\n",
                new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(l2, "UI", "MiniHud", "manifest.ini"),
                "[Mod]\r\nName=MiniHud\r\nDisplayName=Mini HUD\r\nDll=MiniHud.dll\r\n",
                new UTF8Encoding(false));

            string styleHash = Hash(styleDll);
            string efHash = Hash(efDll);

            var lib = new Library(l2);
            var mods = lib.Read();
            var style = mods.FirstOrDefault(m => m.Name == "Mods/StyleMeter");
            var custom = mods.FirstOrDefault(m => m.Name == "Mods/CustomMod");
            var cam = mods.FirstOrDefault(m => m.Name == "Mods/CamKi");
            var ef = mods.FirstOrDefault(m => m.Name == "Performance/EngineFix");
            var hud = mods.FirstOrDefault(m => m.Name == "UI/MiniHud");
            Check(() => style != null && style.IsModule && style.ModuleKey == "StyleMeter" && style.DisplayName == "Style Meter" && style.Enabled,
                "layout-2 Mods/<Name> discovers Nioh3<Name>.dll, manifest DisplayName, and defaults enabled");
            Check(() => custom != null && custom.IsModule && custom.DisplayName == null && custom.Enabled,
                "layout-2 Mods/<Name>/<Name>.dll discovered without manifest");
            Check(() => cam != null && cam.IsModule && cam.Enabled,
                "layout-2 Mods/<Name> discovers differently named module dll (CamKi)");
            Check(() => ef != null && ef.IsModule && ef.ModuleKey == "EngineFix" && ef.Enabled,
                "layout-2 Performance/<Name>/*.dll discovered enabled by default");
            Check(() => hud != null && hud.IsModule && hud.DisplayName == "Mini HUD" && hud.Enabled,
                "layout-2 UI/<Name>/*.dll discovered with manifest DisplayName");
            Check(() => mods.All(m => !m.Name.Contains("EmptyData")),
                "layout-2 folder without a dll is ignored");

            // Toggling without an existing Nioh3Engine.ini creates it atomically and never moves DLLs
            bool now = lib.Toggle(style);
            string iniPath = Path.Combine(l2, "Nioh3Engine.ini");
            Check(() => !now && File.Exists(iniPath) && File.ReadAllText(iniPath).Contains("[Mods]") && File.ReadAllText(iniPath).Contains("StyleMeter=0"),
                "toggling a layout-2 module off creates Nioh3Engine.ini [Mods] Key=0");
            Check(() => File.Exists(styleDll) && !File.Exists(styleDll + Library.Parked) && Hash(styleDll) == styleHash,
                "layout-2 toggle never renames or modifies the module dll");
            Check(() => !Directory.GetFiles(l2, ".shrine-*.tmp").Any(),
                "atomic INI write leaves no temp files behind");
            Check(() => !new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter").Enabled,
                "layout-2 disabled state survives a fresh Library instance");

            // Rich existing Nioh3Engine.ini: comments, other sections, inline comments, spacing preserved
            string richIni = "; Top engine comment\r\n[General]\r\nLogLevel=2\r\nStyleMeter=0\r\n\r\n[Mods]\r\n; Keep this comment\r\nEngineFix = 1 ; keep inline\r\nStyleMeter=0\r\n\r\n; Plugins section comment\r\n[Plugins]\r\nStyleMeter=1\r\n";
            File.WriteAllText(iniPath, richIni, new UTF8Encoding(false));
            var richMods = new Library(l2).Read();
            Check(() => !richMods.First(m => m.Name == "Mods/StyleMeter").Enabled && richMods.First(m => m.Name == "Performance/EngineFix").Enabled,
                "layout-2 reads [Mods] 0/1 with spaces and inline comments");

            // Toggle EngineFix OFF (in-place update preserving spacing + inline comment)
            var efMod = richMods.First(m => m.Name == "Performance/EngineFix");
            Check(() => !lib.Toggle(efMod), "toggling EngineFix off returns false");
            string afterEf = File.ReadAllText(iniPath);
            Check(() => afterEf.Contains("EngineFix = 0 ; keep inline"), "in-place INI toggle preserves spacing and inline comment");
            Check(() => afterEf.Contains("; Top engine comment") && afterEf.Contains("LogLevel=2") && afterEf.Contains("; Keep this comment")
                && afterEf.Contains("; Plugins section comment") && afterEf.Contains("[Plugins]\r\nStyleMeter=1"),
                "in-place INI toggle preserves comments and other sections");
            Check(() => Hash(efDll) == efHash, "EngineFix dll stays untouched after toggle");

            // Toggle MiniHud OFF (new key inserted inside [Mods], before [Plugins])
            var hudMod = new Library(l2).Read().First(m => m.Name == "UI/MiniHud");
            Check(() => !lib.Toggle(hudMod), "toggling absent layout-2 module off returns false");
            string afterHud = File.ReadAllText(iniPath);
            int idxMods = afterHud.IndexOf("[Mods]", StringComparison.Ordinal);
            int idxHud = afterHud.IndexOf("MiniHud=0", StringComparison.Ordinal);
            int idxPlugins = afterHud.IndexOf("[Plugins]", StringComparison.Ordinal);
            Check(() => idxMods >= 0 && idxHud > idxMods && idxHud < idxPlugins,
                "new layout-2 key is inserted inside [Mods] before [Plugins]");

            // Toggle StyleMeter back ON (updates [Mods] only, leaves [General] StyleMeter=0 intact)
            var styleOff = new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter");
            Check(() => lib.Toggle(styleOff) && new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter").Enabled,
                "toggling layout-2 module back on sets [Mods] Key=1");
            string afterStyleOn = File.ReadAllText(iniPath);
            int idxGen = afterStyleOn.IndexOf("[General]", StringComparison.Ordinal);
            Check(() => afterStyleOn.Substring(idxGen, idxMods - idxGen).Contains("StyleMeter=0"),
                "toggling [Mods] leaves same-named keys in other sections untouched");

            // UTF-16 LE BOM preservation
            var u16 = new UnicodeEncoding(false, true);
            File.WriteAllText(iniPath, "[General]\r\n; \u6280\u80FD\r\nLogLevel=1\r\n", u16);
            Check(() => !lib.Toggle(new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter")),
                "toggling appends [Mods] to UTF-16 INI without [Mods]");
            byte[] u16Bytes = File.ReadAllBytes(iniPath);
            Check(() => u16Bytes.Length >= 2 && u16Bytes[0] == 0xFF && u16Bytes[1] == 0xFE,
                "UTF-16 LE Nioh3Engine.ini keeps its BOM");
            string u16Text = Encoding.Unicode.GetString(u16Bytes, 2, u16Bytes.Length - 2);
            Check(() => u16Text.Contains("\u6280\u80FD") && u16Text.Contains("[Mods]") && u16Text.Contains("StyleMeter=0"),
                "UTF-16 LE Nioh3Engine.ini keeps Japanese comment and adds [Mods] entry");

            // Invalid module key / path traversal refused
            bool badKey = false;
            try { lib.Toggle(new Mod { Name = "Mods/../Nioh3.exe", Enabled = true }); } catch (IOException) { badKey = true; }
            Check(badKey, "invalid layout-2 module path traversal is refused");

            // Duplicate module key across folders flagged as conflict and refused
            Directory.CreateDirectory(Path.Combine(l2, "Performance", "StyleMeter"));
            File.WriteAllBytes(Path.Combine(l2, "Performance", "StyleMeter", "StyleMeter.dll"), Encoding.ASCII.GetBytes("DUP"));
            var dupMod = new Library(l2).Read().First(m => m.Name == "Mods/StyleMeter");
            bool dupRefused = false;
            try { lib.Toggle(dupMod); } catch (IOException) { dupRefused = true; }
            Check(() => dupMod.Conflict && dupRefused && !string.IsNullOrEmpty(dupMod.ClashWith),
                "duplicate layout-2 module key is marked conflict and not toggled");
        }

        // Tools > Folders & files: every path comes from the same resolution the rest of Mod Forge uses.
        // ---- The tidy folder (EngineLayout): shared vectors + every reader/writer on a fake tidy install ----
        static void EngineLayoutTests(string temp) {
            string vectors = FindRepoFile(Path.Combine("release", "tests", "engine_layout_vectors.tsv"));
            if (vectors != null && ForgePath.Windows) {  // the vectors are Windows paths
                int ran = 0;
                var wrong = new List<string>();
                foreach (string line in File.ReadAllLines(vectors, Encoding.UTF8)) {
                    if (line.Length == 0 || line[0] == '#') continue;
                    string[] c = line.Split('\t');
                    string got;
                    if (c[0] == "detect") got = EngineLayout.IsTidy(c[1] == "1", c[2] == "1", c[3] == "1") ? "tidy" : "classic";
                    else if (c[0] == "folder") got = EngineLayout.DecodeModsFolder(c[1] == "-" ? "" : c[1]) ?? "-";
                    else if (c[0] == "encode") got = EngineLayout.EncodeModsFolder(c[1]);
                    else {
                        bool tidy = c[1] != "classic";
                        string engine = tidy ? "C:\\G\\Nioh3Engine" : "C:\\G";
                        got = new EngineLayout { Game = "C:\\G", Engine = engine, Tidy = tidy, Mods = c[1] == "moved" ? "D:\\M" : engine + "\\Mods" }.Target(c[2]);
                    }
                    ran++;
                    if (got != c[c.Length - 1]) wrong.Add(line + " -> " + got);
                }
                Check(() => ran > 50 && wrong.Count == 0, "EngineLayout follows all shared layout vectors (" + ran + ") " + string.Join(" | ", wrong));
            }
            string im = FindRepoFile(Path.Combine("release", "install_mod.py"));
            if (im != null) {
                var missing = System.Text.RegularExpressions.Regex.Matches(File.ReadAllText(im), @"[/""](Nioh3[A-Za-z]+)\.(?:dll|asi)""")
                    .Cast<System.Text.RegularExpressions.Match>().Select(m => m.Groups[1].Value).Distinct()
                    .Where(s => !EngineLayout.Stems.Contains(s)).ToList();
                Check(() => missing.Count == 0, "EngineLayout knows every module name of install_mod.py " + string.Join(", ", missing));
            }

            foreach (bool moved in new[] { false, true }) {
                string tag = moved ? "tidy, Mods folder elsewhere: " : "tidy: ";
                string game = Path.Combine(temp, moved ? "tidy-moved" : "tidy-game", "Nioh3 \u00f6");
                string home = Path.Combine(game, "Nioh3Engine");
                string mods = moved ? Path.Combine(temp, "Mods \u30c7\u30c3\u30ad 100%") : Path.Combine(home, "Mods");
                Directory.CreateDirectory(Path.Combine(home, "Common"));
                Directory.CreateDirectory(Path.Combine(home, "Performance", "EngineFix"));
                Directory.CreateDirectory(Path.Combine(mods, "Training"));
                Directory.CreateDirectory(Path.Combine(game, "Mods", "LooseOutfit"));
                WriteFakePe(Path.Combine(game, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
                File.WriteAllText(Path.Combine(game, "dinput8.dll"), "MZ Ultimate-ASI-Loader");
                File.WriteAllText(Path.Combine(game, "Nioh3Engine.asi"), "ENGINE");
                File.WriteAllText(Path.Combine(game, "Other.asi"), "OTHER");
                File.WriteAllText(Path.Combine(home, "Common", "Core.dll"), "CORE");
                string ini = Path.Combine(home, "Nioh3Engine.ini");
                File.WriteAllText(ini, "[Mods]\r\nTraining=1\r\n[Paths]\r\nModsFolder=" + (moved ? EngineLayout.EncodeModsFolder(ForgePath.ToGame(mods)) : "") + "\r\n");
                File.WriteAllText(Path.Combine(home, "Performance", "EngineFix", "Nioh3EngineFix.dll"), "EF");
                string dll = Path.Combine(mods, "Training", "Nioh3Training.dll"), tini = Path.Combine(mods, "Training", "Nioh3Training.ini");
                File.WriteAllText(dll, "TRAINING");
                File.WriteAllText(tini, "[Training]\r\nMine=7\r\n");
                File.WriteAllText(Path.Combine(mods, "Training", Library.ManifestFile), "[Module]\r\nName=Training\r\n");

                var l = EngineLayout.Of(game);
                Check(() => l.Tidy && l.Engine == home && l.Mods == mods && l.MissingMods == null, tag + "found, with its Mods folder");
                Check(() => EngineLayout.At(game, "Mods/Training/Nioh3Training.dll") == dll && EngineLayout.At(game, "Nioh3Engine.ini") == ini
                    && EngineLayout.At(game, "shrine-names.json") == Path.Combine(home, "shrine-names.json")
                    && EngineLayout.At(game, "package", "root.rdb") == Path.Combine(game, "package", "root.rdb")
                    && EngineLayout.At(game, "Nioh3Engine.asi") == Path.Combine(game, "Nioh3Engine.asi")
                    && EngineLayout.At(game, "Other.asi.shrine-disabled") == Path.Combine(game, "Other.asi.shrine-disabled"),
                    tag + "our files in Nioh3Engine, game files and .asi in the game folder");
                Check(() => EngineLayout.Rel(game, dll) == @"Mods\Training\Nioh3Training.dll" && EngineLayout.Rel(game, ini) == "Nioh3Engine.ini"
                    && EngineLayout.Rel(game, Path.Combine(game, "Nioh3.exe")) == "Nioh3.exe" && EngineLayout.Rel(game, temp) == null
                    && EngineLayout.Inside(game, dll) && !EngineLayout.Inside(game, Path.Combine(temp, "x.dll")), tag + "names below the game folder and back");
                Check(() => EngineLayout.FindGame(home) == game && EngineLayout.FindGame(home + "\\") == game && EngineLayout.FindGame(game) == game
                    && EngineLayout.FindGame(mods) == null, tag + "Mod Forge inside Nioh3Engine finds the game");

                var lib = new Library(game);
                var list = lib.Read();
                Mod training = list.FirstOrDefault(m => m.IsModule && m.ModuleKey == "Training");
                Check(() => training != null && training.Enabled && list.Any(m => m.Name == "Other.asi"), tag + "module and other .asi are listed");
                if (training == null) continue;
                lib.Toggle(training);
                bool off = File.ReadAllText(ini).Contains("Training=0") && !File.Exists(Path.Combine(game, "Nioh3Engine.ini"));
                lib.Toggle(lib.Read().First(m => m.IsModule && m.ModuleKey == "Training"));
                Check(() => off && File.ReadAllText(ini).Contains("Training=1"), tag + "a switch writes Nioh3Engine\\Nioh3Engine.ini");
                Mod other = lib.Read().First(m => m.Name == "Other.asi");
                lib.Toggle(other);
                Check(() => !File.Exists(Path.Combine(game, "Other.asi")) && File.Exists(Path.Combine(game, "Other.asi" + Library.Parked)), tag + "another .asi is switched off in the game folder");

                string zip = Path.Combine(temp, "tidy-update.zip");
                WriteZip(zip, new[] { "dinput8.dll", "Nioh3Engine.asi", "Nioh3Engine.ini", "Common/Core.dll", "Performance/EngineFix/Nioh3EngineFix.dll",
                        "Mods/Training/Nioh3Training.dll", "Mods/Training/Nioh3Training.ini", "Mods/Training/manifest.ini" },
                    new[] { "MZ Ultimate-ASI-Loader v2", "ENGINE2", "[Mods]\r\nTraining=1\r\n", "CORE2", "EF2", "TRAINING2", "[Training]\r\nMine=0\r\n", "[Module]\r\nName=Training\r\n" }
                        .Select(s => Encoding.ASCII.GetBytes(s)).ToArray());
                UpdateChecker.ApplyModZipUpdate(game, zip, "9.9.9");
                Check(() => File.ReadAllText(dll) == "TRAINING2" && File.ReadAllText(Path.Combine(home, "Common", "Core.dll")) == "CORE2"
                    && File.ReadAllText(Path.Combine(game, "Nioh3Engine.asi")) == "ENGINE2" && File.ReadAllText(tini).Contains("Mine=7")
                    && EngineLayout.Of(game).Mods == mods, tag + "a zip update lands in the same places and keeps settings");
                TidyBodyPlanCheck(game, home, tag);
                Check(() => !Directory.Exists(Path.Combine(game, "Common")) && !Directory.Exists(Path.Combine(game, "Performance"))
                    && !Directory.Exists(Path.Combine(game, "Mods", "Training")) && Directory.Exists(Path.Combine(game, "Mods", "LooseOutfit"))
                    && Directory.GetDirectories(game, "shrine-*").Length == 0 && Directory.GetFiles(game).Select(Path.GetFileName)
                        .All(f => new[] { "Nioh3.exe", "dinput8.dll", "Nioh3Engine.asi", "Other.asi" + Library.Parked }.Contains(f)),
                    tag + "nothing of ours lands in the game folder: " + string.Join(", ", Directory.GetFileSystemEntries(game).Select(Path.GetFileName)));

                var locs = ForgeFolders.Resolve(game, Path.Combine(temp, "tidy-state", "game-folder.txt"));
                Check(() => locs.Any(x => x.Label == "Mod folder" && x.Path == home) && locs.Any(x => x.Label == "Mods" && x.Path == mods && x.Exists),
                    tag + "Tools > Folders shows the mod folder and the Mods folder");
                AtWindow(moved ? "tidy-moved" : "tidy", temp, game);
            }

            string gone = Path.Combine(temp, "tidy-gone");
            Directory.CreateDirectory(Path.Combine(gone, "Nioh3Engine", "Mods"));
            File.WriteAllText(Path.Combine(gone, "Nioh3Engine", "Nioh3Engine.ini"), "[Paths]\r\nModsFolder=" + ForgePath.ToGame(Path.Combine(temp, "not-there")) + "\r\n");
            var g = EngineLayout.Of(gone);
            Check(() => g.Tidy && g.Mods == Path.Combine(gone, "Nioh3Engine", "Mods") && g.MissingMods == ForgePath.ToGame(Path.Combine(temp, "not-there")),
                "tidy: a Mods folder that is not there is reported and the own one used, as in the game");
            Directory.CreateDirectory(Path.Combine(gone, "Common"));
            File.WriteAllText(Path.Combine(gone, "Common", "Core.dll"), "x");
            Check(() => !EngineLayout.Of(gone).Tidy, "a classic install beside a Nioh3Engine folder stays classic");
        }

        // Outfit Body: the plan the in-game menu reads and the overrides in skin.json are read and written in Nioh3Engine
        static void TidyBodyPlanCheck(string game, string home, string tag) {
            string skinDir = Path.Combine(home, RdbSkins.SkinsFolder, "tidy-body"), manifest = Path.Combine(skinDir, RdbSkins.SkinManifestName);
            Directory.CreateDirectory(skinDir);
            File.WriteAllText(manifest, "{\"schema\":1,\"slug\":\"tidy-body\",\"displayName\":\"Tidy\",\"kind\":\"loose\",\"enabled\":false}");
            bool saved = RdbSkins.SetBodyOverrides(game, "tidy-body", 0x5u, 0x24000u);
            var rec = RdbSkins.LoadSkin(game, "tidy-body");
            var table = new byte[8 + 20];
            table[1] = 0x22; table[2] = 0x04; table[3] = 0x20; table[4] = 1;
            Buffer.BlockCopy(BitConverter.GetBytes(0xAAAA0001u), 0, table, 8, 4);
            var sm = BodyPartMasks.LoadSkinMasks(skinDir, rec);
            sm.ReplacedKeys.Add(0xAAAA0001u);
            string plan = Path.Combine(home, BodyPlan.FileName);
            BodyPlan.Write(game, table, new[] { sm });
            var baked = BodyPlan.ReadBaked(game);
            rec.Enabled = true;   // in memory only: Stale compares the outfits that are On with the plan
            bool fresh = !BodyPlan.Stale(game, new[] { rec });
            bool there = File.Exists(plan) && File.ReadAllText(manifest).Contains("\"bodyShow\":147456");
            BodyPlan.Write(game, table, new BodyPartMasks.SkinMasks[0]);
            Check(() => saved && rec.BodyHide == 0x5u && rec.BodyShow == 0x24000u && there && fresh && baked != null && baked.ContainsKey("tidy-body")
                && baked["tidy-body"][0] == 0x5u && baked["tidy-body"][1] == 0x24000u && !File.Exists(plan)
                && !File.Exists(Path.Combine(game, BodyPlan.FileName)) && !Directory.Exists(Path.Combine(game, RdbSkins.SkinsFolder)),
                tag + "the outfit Body plan and overrides are read and written in Nioh3Engine");
        }

        static void ForgeFoldersTests(string temp) {
            string folder = Path.Combine(temp, "folders-game");
            string fakeSave = Path.Combine(temp, "folders-save");
            string fakeSnaps = Path.Combine(temp, "folders-snaps");
            string settings = Path.Combine(temp, "folders-state", "game-folder.txt");
            string ef = Path.Combine(folder, "Performance", "EngineFix");
            Directory.CreateDirectory(ef);
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3CrashReports"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRematch"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", ".hidden"));
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));
            Directory.CreateDirectory(Path.Combine(folder, RdbSkins.SkinsFolder));
            Directory.CreateDirectory(Path.Combine(folder, "package"));
            Directory.CreateDirectory(Path.Combine(folder, "shrine-update-backup-20250101-000000"));
            Directory.CreateDirectory(Path.Combine(folder, "shrine-update-backup-20260301-120000"));
            Directory.CreateDirectory(fakeSave);
            WriteFakePe(Path.Combine(folder, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.asi"), "ENGINE");
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.ini"), "[Mods]\r\nTraining=1\r\n");
            File.WriteAllText(Path.Combine(folder, "Nioh3Engine.log"), "loaded\r\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.dll"), "EF");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.ini"), "[Overlay]\r\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.log"), "ef\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"), "[Training]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", Library.ManifestFile), "[Module]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRematch", "Nioh3BossRematch.ini"), "[Boss]\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", ".hidden", "Skip.ini"), "");
            File.WriteAllText(Path.Combine(folder, "plugins", "SomePlugin.ini"), "");
            Directory.CreateDirectory(OutfitOverlay.Dir(folder));

            SaveSnapshotStore.SaveRootOverride = fakeSave;
            SaveSnapshotStore.StoreRootOverride = fakeSnaps;
            try {
                var locs = ForgeFolders.Resolve(folder, settings);
                Func<string, ForgeLocation> by = label => locs.FirstOrDefault(l => l.Label == label);
                Func<string, string> rel = r => Path.Combine(folder, r);
                Check(() => by("Nioh 3 game folder") != null && by("Nioh 3 game folder").Path == Path.GetFullPath(folder) && by("Nioh 3 game folder").Exists,
                    "Folders: game folder is the chosen Nioh 3 folder");
                Check(() => by("Mods").Path == rel("Mods") && by("Mods").Exists && by("Performance\\EngineFix").Path == ef && by("Performance\\EngineFix").Exists,
                    "Folders: Mods and Performance\\EngineFix resolve inside the game folder");
                var fps = by("Performance\\FpsShaders");
                Check(() => fps.Path == rel(Path.Combine("Performance", "FpsShaders")) && !fps.Exists,
                    "Folders: a missing FpsShaders folder is listed as not found, with its path kept");
                Check(() => by("plugins").Exists && !by("scripts").Exists && by("scripts").Path == rel("scripts") && by("update").Path == rel("update"),
                    "Folders: plugins/scripts/update are the ASI loader folders");
                Check(() => by("Outfit mods (" + RdbSkins.SkinsFolder + ")").Path == rel(RdbSkins.SkinsFolder) && by("Outfit mods (" + RdbSkins.SkinsFolder + ")").Exists,
                    "Folders: outfit mods folder is <game>\\shrine-skins");
                Check(() => by("Loose File Loader folder (mods)").Path == rel(ForgePath.Windows ? "mods" : "Mods") && by("Loose File Loader folder (mods)").Exists,
                    "Folders: Loose File Loader folder is <game>\\mods; Mods is the same folder for the game, on Linux too");
                if (!ForgePath.Windows) {
                    Directory.CreateDirectory(rel("mods"));
                    Check(() => ForgeFolders.Resolve(folder, settings).First(x => x.Label == "Loose File Loader folder (mods)").Path == rel("mods"),
                        "Folders: with a mods and a Mods folder on Linux, mods is the Loose File Loader's");
                    Directory.Delete(rel("mods"));
                }

                var inis = locs.Where(l => l.Group == ForgeFolders.GroupInis).ToList();
                var iniPaths = new HashSet<string>(inis.Select(l => l.Path), StringComparer.OrdinalIgnoreCase);
                Check(() => inis.Count == 5 && inis.All(l => l.IsFile && l.Exists)
                    && iniPaths.Contains(rel("Nioh3Engine.ini")) && iniPaths.Contains(Path.Combine(ef, "Nioh3EngineFix.ini"))
                    && iniPaths.Contains(rel(Path.Combine("Mods", "Training", "Nioh3Training.ini")))
                    && iniPaths.Contains(rel(Path.Combine("Mods", "BossRematch", "Nioh3BossRematch.ini")))
                    && iniPaths.Contains(rel(Path.Combine("plugins", "SomePlugin.ini"))),
                    "Folders: one button per mod ini (root, module folders, plugins), manifest.ini and dot-folders skipped");
                Check(() => by("Nioh3Training.ini").Description.Contains("Training & Practice Suite")
                    && by("Nioh3Engine.ini").Description.Contains("[Mods]"),
                    "Folders: ini rows carry a one-line description naming the mod");

                Check(() => by("Nioh3EngineFix.log") != null && by("Nioh3EngineFix.log").Path == Path.Combine(ef, "Nioh3EngineFix.log")
                    && by("Nioh3Engine.log") != null && by("Nioh3Engine.log").Group == ForgeFolders.GroupLogs,
                    "Folders: log files are listed from the game and module folders");
                Check(() => by("Crash reports (Nioh3CrashReports)").Path == rel("Nioh3CrashReports") && by("Crash reports (Nioh3CrashReports)").Exists
                    && by("Sent reports (Nioh3Reports)").Path == rel("Nioh3Reports"),
                    "Folders: crash records and sent reports are in the engine folder, where the Reports tool writes them");
                Check(() => by("Mod Forge crash logs").Path == Path.Combine(Path.GetDirectoryName(settings), "crashes")
                    && by("Mod Forge data folder").Path == Path.GetDirectoryName(settings),
                    "Folders: Mod Forge data and crash-log folders follow CrashGuard.StateDir");
                Check(() => by("Nioh 3 save folder").Path == fakeSave && by("Nioh 3 save folder").Exists
                    && by("Save backups (snapshots)").Path == fakeSnaps,
                    "Folders: save folder and save backups come from SaveSnapshotStore");
                Check(() => by("Latest mod update backup").Path == rel("shrine-update-backup-20260301-120000") && by("Latest mod update backup").Exists,
                    "Folders: latest mod update backup is the newest shrine-update-backup-*");
                Check(() => by("Outfit files for the game (overlay)").Exists && !by("Old .asi backups").Exists,
                    "Folders: the outfit overlay is found, missing Nioh3-old-asi-backup is not");

                // a folder without Performance\EngineFix: the reports are in the same place
                string l1 = Path.Combine(temp, "folders-no-enginefix");
                Directory.CreateDirectory(Path.Combine(l1, "Nioh3CrashReports"));
                Check(() => ForgeFolders.CrashReportsDir(l1) == Path.Combine(l1, "Nioh3CrashReports"),
                    "Folders: crash reports do not need Engine Fix");
                var l1Locs = ForgeFolders.Resolve(l1, settings);
                Check(() => l1Locs.Any(l => l.Label == "Latest mod update backup" && l.Path == null && !l.Exists)
                    && l1Locs.Any(l => l.Label == "Performance\\EngineFix" && !l.Exists),
                    "Folders: a game folder with no update backup lists it as not found (no throw)");

                var none = ForgeFolders.Resolve(null, settings);
                Check(() => none.Any(l => l.Label == "Nioh 3 game folder" && l.Path == null && !l.Exists)
                    && !none.Any(l => l.Group == ForgeFolders.GroupInis)
                    && none.Any(l => l.Label == "Nioh 3 save folder" && l.Path == fakeSave),
                    "Folders: with no game folder, game rows are not found and Mod Forge rows still resolve");

                var dirCmd = ForgeFolders.ShowCommands(ef + "\\", false)[0].Start;
                var fileCmd = ForgeFolders.ShowCommands(Path.Combine(ef, "Nioh3EngineFix.ini"), true)[0].Start;
                if (ForgePath.Windows) Check(() => dirCmd.FileName.EndsWith("explorer.exe", StringComparison.OrdinalIgnoreCase) && dirCmd.Arguments == "\"" + ef + "\""
                    && fileCmd.Arguments == "/select,\"" + Path.Combine(ef, "Nioh3EngineFix.ini") + "\"",
                    "Folders: explorer.exe opens folders by path and files with /select,");
                string msg;
                Check(() => !ForgeFolders.Open(fps, out msg) && !string.IsNullOrEmpty(msg) && !ForgeFolders.Open(none[0], out msg),
                    "Folders: opening a missing place reports it and does not throw");

                AtWindow("folders", temp, folder);
            } finally {
                SaveSnapshotStore.SaveRootOverride = null;
                SaveSnapshotStore.StoreRootOverride = null;
            }
        }
    }
}
