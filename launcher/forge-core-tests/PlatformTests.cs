using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    static partial class Verify {
        static void PathTests(string temp) {
            // the Linux file system, made up: upper and lower case differ
            string top = Path.Combine(temp, "case");
            var there = new HashSet<string>(StringComparer.Ordinal) { "", "mods", "mods/Training", "mods/Training/nioh3training.INI", "Mods2", "UI", "ui" };
            Func<string, string> rel = p => p.Length == top.Length ? "" : p.Substring(top.Length + 1).Replace(Path.DirectorySeparatorChar, '/');
            Func<string, string> find = r => rel(ForgePath.FindCase(top, r.Replace('/', Path.DirectorySeparatorChar), p => there.Contains(rel(p)),
                d => there.Where(n => n.Length > 0 && (n.LastIndexOf('/') < 0 ? "" : n.Substring(0, n.LastIndexOf('/'))) == rel(d)).Select(n => n.Substring(n.LastIndexOf('/') + 1)).ToArray()));
            Check(find("Mods/Training/Nioh3Training.ini") == "mods/Training/nioh3training.INI", "Linux: a file is found whatever its upper and lower case");
            Check(find("Mods/Training/New.ini") == "mods/Training/New.ini", "Linux: a new file goes into the folder that is there, however it is written");
            Check(find("UI/x.txt") == "UI/x.txt" && find("ui/x.txt") == "ui/x.txt", "Linux: the name as written comes first when both are there");
            Check(find("Performance/EngineFix/a.ini") == "Performance/EngineFix/a.ini", "Linux: nothing there yet: the name as written");
            Check(ForgePath.Name(@"Mods\X\X.dll") == "X.dll" && ForgePath.Name("Mods/X/X.dll") == "X.dll" && ForgePath.Name("X.dll") == "X.dll"
                && ForgePath.Parent(@"Mods\X\X.dll") == @"Mods\X" && ForgePath.Parent("X.dll") == "", "the last part of a name, with either slash");

            // both layouts, with files that differ from the usual spelling
            foreach (bool tidy in new[] { false, true }) {
                string tag = tidy ? "tidy: " : "classic: ";
                var g = new FakeGame(temp, "paths-" + (tidy ? "tidy" : "classic"));
                string pre = tidy ? "Nioh3Engine/" : "";
                g.Put(pre + "Common/Core.dll", "CORE");
                g.Put("Nioh3Engine.asi", "ENGINE");
                g.Put(pre + "Nioh3Engine.ini", "[Mods]\r\nTraining=1\r\n");
                g.Put(pre + "mods/training/Nioh3Training.dll", "DLL");
                g.Put(pre + "mods/training/nioh3training.ini", "[Debug]\r\nFreezeKey=121\r\n");
                Check(EngineLayout.Of(g.Dir).Tidy == tidy, tag + "the layout is seen");
                string ini = EngineLayout.At(g.Dir, "Mods", "Training", "Nioh3Training.ini");
                Check(File.Exists(ini) && EngineLayout.At(g.Dir, @"Mods\Training\Nioh3Training.ini") == ini && EngineLayout.At(g.Dir, "Mods/Training/Nioh3Training.ini") == ini,
                    tag + "a name below the game folder becomes the real path, with either slash and any case");
                Check(EngineLayout.Inside(g.Dir, ini) && EngineLayout.Inside(g.Dir, Path.Combine(g.Dir, "new.txt")) && !EngineLayout.Inside(g.Dir, g.Dir)
                    && !EngineLayout.Inside(g.Dir, g.Dir + "2" + Path.DirectorySeparatorChar + "x") && !EngineLayout.Inside(g.Dir, Path.Combine(g.Dir, "..", "x")), tag + "inside the game folder or not");
                Check(EngineLayout.Rel(g.Dir, ini).Equals(@"Mods\Training\Nioh3Training.ini", StringComparison.OrdinalIgnoreCase), tag + "a real path becomes the name below the game folder");
                IniFile.WriteAtomic(g.Dir, ini, new[] { new IniEdit { Section = "Debug", Key = "FreezeKey", Value = "122" } });
                Check(g.Get(pre + "mods/training/nioh3training.ini").Contains("FreezeKey=122") && Directory.GetFiles(Path.GetDirectoryName(ini)).Length == 2, tag + "a setting is written into the file that is there");
                var lib = new Library(g.Dir);
                var mod = lib.Read().FirstOrDefault(m => "Training".Equals(m.ModuleKey, StringComparison.OrdinalIgnoreCase));
                Check(mod != null && lib.SetEnabled(mod, false) && !new Library(g.Dir).Read().First(m => "Training".Equals(m.ModuleKey, StringComparison.OrdinalIgnoreCase)).Enabled
                    && g.Get(pre + "Nioh3Engine.ini").IndexOf("training=0", StringComparison.OrdinalIgnoreCase) > 0, tag + "a module is switched off");
            }

            // the same mods in both layouts give the same pages
            var pages = new List<string>();
            foreach (bool tidy in new[] { false, true }) {
                var g = new FakeGame(temp, "pages-" + (tidy ? "tidy" : "classic"));
                string pre = tidy ? "Nioh3Engine/" : "";
                g.Put(pre + "Common/Core.dll", "CORE");
                g.Put("Nioh3Engine.asi", "ENGINE");
                g.Put(pre + "Nioh3Engine.ini", "[Mods]\r\n");
                foreach (var m in ModCatalog.Shipped) {
                    g.Put(pre + m.Dir + "/" + m.Dll, "DLL");
                    string manifest = FindRepoFile("mod/" + m.Name + "/manifest.ini");
                    if (manifest != null) g.Put(pre + m.Dir + "/manifest.ini", File.ReadAllText(manifest));
                }
                g.Put(pre + "Performance/EngineFix/Nioh3EngineFix.ini", "[ExtraPerf]\r\nPreset=8\r\n");
                var s = new SettingsStore(g.Dir);
                pages.Add(string.Join("\n", s.Categories.Select(c => c.Name + ": " + string.Join(", ", c.Items.Select(i => i.Id + "=" + i.Value + "@" + i.IniDisplay).ToArray())).ToArray()));
                Check(s.Categories.SelectMany(c => c.Items).Any(i => i.Key == "Preset" && i.Value == "8"), (tidy ? "tidy: " : "classic: ") + "a setting's value comes from its file");
            }
            Check(pages[0] == pages[1] && pages[0].Length > 5000, "the settings pages are the same in both layouts");
        }

        static void LinuxGameTests(string temp) {
            string proc = Path.Combine(temp, "proc");
            Action<int, string, string, string> fake = (pid, cmd, comm, state) => {
                string d = Path.Combine(proc, pid.ToString());
                Directory.CreateDirectory(d);
                File.WriteAllText(Path.Combine(d, "cmdline"), cmd.Replace('|', '\0'), new UTF8Encoding(false));
                File.WriteAllText(Path.Combine(d, "comm"), comm + "\n");
                File.WriteAllText(Path.Combine(d, "stat"), pid + " (" + comm + ") " + state + " 1 1");
            };
            var game = new LinuxGameProcess(proc);
            Check(game.Pids() == null, "Linux: no process list: not known, not \"not running\"");
            fake(100, "/opt/steam/reaper|SteamLaunch|AppId=3681010|--|proton|waitforexitandrun|/g/Nioh3/Nioh3.exe|", "reaper", "S");
            fake(101, "python3|/x/proton|waitforexitandrun|/g/Nioh3/Nioh3.exe|", "python3", "S");
            fake(102, "", "Nioh3.exe", "S");
            fake(103, @"Z:\g\Nioh3\Nioh3.exe|", "Nioh3.exe", "Z");
            fake(104, "/usr/bin/nioh3-mod-forge|/g/Nioh3|", "nioh3-mod-forge", "S");
            Directory.CreateDirectory(Path.Combine(proc, "sys"));
            Check(game.Pids().Length == 0 && !game.Listening("x"), "Linux: Steam's and Proton's helpers, a zombie and Mod Forge are not the game");
            fake(105, @"Z:\g\Nioh3\Nioh3.exe|-x|", "Nioh3.exe", "S");
            fake(106, "/opt/wine64-preloader|/g/Nioh3/Nioh3.exe|", "Nioh3.exe", "R");
            fake(107, "nioh3.EXE|", "a) b", "S");
            Check(string.Join(",", game.Pids()) == "105,106,107" && game.IsGame(105) && !game.IsGame(103) && !game.IsGame(999), "Linux: the running game is seen under Proton and Wine");
            var before = ForgePlatform.Game;
            var over = LiveBridge.GameRunningOverride;
            var pids = LiveBridge.GamePidsOverride;
            try {
                ForgePlatform.Game = game;
                LiveBridge.GameRunningOverride = null;
                LiveBridge.GamePidsOverride = null;
                Check(LiveBridge.IsGameRunning() && LiveBridge.IsGameRunning(true) && LiveBridge.GetGamePids().Length == 3, "Linux: the core knows that the game runs, with the quick check too");
                foreach (int pid in new[] { 105, 106, 107 }) Directory.Delete(Path.Combine(proc, pid.ToString()), true);
                Check(!LiveBridge.IsGameRunning() && !LiveBridge.IsGameRunning(true), "Linux: the core knows that the game has ended");
            } finally { ForgePlatform.Game = before; LiveBridge.GameRunningOverride = over; LiveBridge.GamePidsOverride = pids; }
        }

        static void LinuxPlacesTests(string temp) {
            string home = Path.Combine(temp, "home");
            var env = new Dictionary<string, string>();
            Func<string, string> get = k => env.ContainsKey(k) ? env[k] : null;
            var none = new LinuxPlaces("", get);
            Check(none.State == null && none.Snapshots == null && none.SaveRoot(null) == null && none.SaveLibrary(null) == null && !none.GameFolders().Any(),
                "Linux: without a home folder there is no folder, never one below the current folder");
            env["XDG_CONFIG_HOME"] = "config";
            env["XDG_DATA_HOME"] = "data";
            var places = new LinuxPlaces(home, get);
            Check(places.State == Path.Combine(home, ".config", "nioh3-shrine") && places.Snapshots == Path.Combine(home, ".local", "share", "nioh3-shrine", "snapshots"),
                "Linux: Mod Forge's own folders are where the Python version has them; a relative XDG folder is ignored");
            env["XDG_CONFIG_HOME"] = Path.Combine(temp, "cfg");
            Check(places.State == Path.Combine(temp, "cfg", "nioh3-shrine"), "Linux: XDG_CONFIG_HOME is used");
            string card = Path.Combine(temp, "card", "steamapps"), game = Path.Combine(card, "common", "Nioh3");
            Check(places.SaveRoot(game) == null && places.SaveLibrary(game) == null, "Linux: no saves before the game has been started");
            string user = Path.Combine(card, "compatdata", "3681010", "pfx", "drive_c", "users", "steamuser");
            Directory.CreateDirectory(user);
            string local = Path.Combine(user, "AppData", "Local");
            Check(places.SaveRoot(game + Path.DirectorySeparatorChar) == Path.Combine(local, "KoeiTecmo", "NIOH3", "Savedata") && places.SaveLibrary(game) == Path.Combine(local, "Nioh3SaveManager", "library"),
                "Linux: the saves are in the Proton prefix of the library the game is in");
            string docs = Path.Combine(user, "Documents", "KoeiTecmo", "NIOH3", "Savedata");
            Directory.CreateDirectory(docs);
            Check(places.SaveRoot(game) == docs, "Linux: saves in Documents are found");
            string mine = Path.Combine(home, ".local", "share", "Steam", "steamapps", "compatdata", "3681010", "pfx", "drive_c", "users", "steamuser");
            Directory.CreateDirectory(mine);
            Check(places.SaveRoot(null).StartsWith(mine) && places.SaveRoot(Path.Combine(temp, "elsewhere", "Nioh3")).StartsWith(mine), "Linux: a game folder outside Steam's folders: Steam's own prefix");

            var before = ForgePlatform.Places;
            string saveOver = SaveSnapshotStore.SaveRootOverride, storeOver = SaveSnapshotStore.StoreRootOverride, libOver = SaveSnapshotStore.LibraryRootOverride;
            try {
                ForgePlatform.Places = none;
                SaveSnapshotStore.SaveRootOverride = SaveSnapshotStore.StoreRootOverride = SaveSnapshotStore.LibraryRootOverride = null;
                string error = ErrorOf(() => SaveSnapshotStore.Create("x"));
                Check(error != null && error.Contains("not found") && !SaveSnapshotStore.InspectLiveSaves().Exists && SaveSnapshotStore.List().Count == 0 && SaveSnapshotStore.ListInGameLibrarySlots().Count == 0
                    && ForgeFolders.Resolve(null, Path.Combine(temp, "x.txt")).Count > 0, "Linux: no save folder is said in words (" + error + ")");
            } finally {
                ForgePlatform.Places = before;
                SaveSnapshotStore.SaveRootOverride = saveOver; SaveSnapshotStore.StoreRootOverride = storeOver; SaveSnapshotStore.LibraryRootOverride = libOver;
            }
            Func<string, string, bool> mode = (k, v) => ForgePlatform.IsGameMode(n => n == k ? v : null);
            Check(mode("XDG_CURRENT_DESKTOP", "gamescope") && mode("XDG_SESSION_DESKTOP", "Gamescope") && mode("GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0") && !mode("XDG_CURRENT_DESKTOP", "KDE") && !mode("X", ""),
                "Linux: Game Mode is told from the desktop");
            string option = LaunchGuard.BuildSteamLaunchOption(null);
            Check(option.EndsWith("\" --launch-game -- %command%") && Path.IsPathRooted(ForgePlatform.ExePath()) && option.Contains(ForgePlatform.ExePath()) && !option.Contains("ForgeCore.dll"),
                "the Steam launch option names the program itself (" + option + ")");
        }

        static void VanillaUndoTests(string temp) {
            LiveBridge.GameRunningOverride = () => false;
            try {
                var g = new FakeGame(temp, "vanilla");
                g.Put("dinput8.dll", "MZ Ultimate-ASI-Loader");
                g.Put("Nioh3Engine.asi", "ENGINE");
                Func<string> files = () => string.Join(",", Directory.GetFiles(g.Dir).Select(f => Path.GetFileName(f)).Where(n => !n.StartsWith("shrine-activity")).OrderBy(n => n, StringComparer.Ordinal).ToArray());
                string before = files();
                Directory.CreateDirectory(g.At("shrine-vanilla.json"));  // the journal cannot be written
                string error = ErrorOf(() => VanillaLaunch.EnterVanillaMode(g.Dir));
                Check(error != null && files() == before, "Vanilla mode with a journal that cannot be written changes nothing (" + error + ": " + files() + ")");
                Directory.Delete(g.At("shrine-vanilla.json"));

                // the outfits cannot be taken out: the loader files come back too
                g.Put("shrine-skins/coat/skin.json", "{\"displayName\":\"Coat\",\"enabled\":true}");
                foreach (string n in new[] { "root.rdb", "root.rdx" }) { g.Put("package/" + n, "patched"); g.Put("package/" + n + RdbSkins.OrigSuffix, "orig"); }
                before = files();
                using (new FileStream(g.At("package/root.rdb"), FileMode.Open, FileAccess.Read, FileShare.None))
                    error = ErrorOf(() => VanillaLaunch.EnterVanillaMode(g.Dir));
                Check(error != null && File.Exists(g.At("dinput8.dll")) && File.Exists(g.At("Nioh3Engine.asi")), "Vanilla mode that fails at the outfits puts the loader files back (" + error + ")");
                Check(VanillaLaunch.IsVanillaMode(g.Dir) && error.Contains("Restore Mods"), "what cannot be put back is said, and Restore Mods can still do it");
                Directory.Delete(g.At("shrine-skins"), true);
                foreach (string n in new[] { "root.rdb", "root.rdx" }) { File.Delete(g.At("package/" + n)); File.Delete(g.At("package/" + n + RdbSkins.OrigSuffix)); }
                VanillaLaunch.RestoreMods(g.Dir);
                Check(!VanillaLaunch.IsVanillaMode(g.Dir) && files() == before, "Restore Mods after that failure");

                // Mod Forge ended in the middle: only the first file is parked
                VanillaLaunch.EnterVanillaMode(g.Dir);
                File.Move(g.At("Nioh3Engine.asi" + VanillaLaunch.ParkedSuffix), g.At("Nioh3Engine.asi"));
                VanillaLaunch.RestoreMods(g.Dir);
                Check(files() == before, "Restore Mods after Mod Forge was ended in the middle of the switch");
            } finally { LiveBridge.GameRunningOverride = null; }
        }
    }
}
