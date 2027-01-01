using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // What every check group uses. Logic checks are in this folder; the ones that draw windows are in launcher/shrine/Selftest.cs.
    static partial class Verify {
        static int fails;
        static readonly List<string> lines = new List<string>();

        // Every group of logic checks, in order. Each gets a folder of its own to write in.
        static readonly Action<string>[] CoreGroups = {
            PathTests, JsonTests, ArchiveTests, SelfUpdateTests, SmallUpdateTests, LaunchLogTests, LeavingTests, LinuxGameTests, LinuxCloseTests, LinuxPlacesTests, VanillaUndoTests, MenuKeyTests, KeyRuleTests, SharedHotkeyCaseTests, DeclaredShortcutsTests, GuestShortcutTests, HotkeyRuleTests, ModsPageTests, OptInMenuTests, SettingsPageTests, SettingsResetTests, HotkeysPageTests, LoneKeyTests, GuessedNumberTests, SettingKindTests, ExactResetTests, OwnPageTests, ClashTextTests, OwnSessionTests, ModFilesTests, SaveTests, KeptFileTests, TabbedYamlTests, SaveCopyTests, SaveRestoreTests, SaveExportTests, SaveLibraryTests, SaveNewTests, SaveImportTests, ForgePathTests, LinuxLaunchTests, LinuxDesktopTests, TellTests, FailedImportTests, TwoModsTests, FindOwnGameTests, OwnPlacesTests, SettingLogTests, ShellTests, RunningGameTests, GameButtonTests, OpeningTests, OpenFolderRepairTests, ToolsPageTests, SavesPageTests, FoldersPageTests, ProfileTests, PackTests, GroupTests, ToolTests, UninstallTests, OutfitOverlayTests, ShareCodeTests, OutfitCodeTests, Nioh2Tests, AudioModTests,
            Files, Layout2Tests, SettingsTests, KeybindsTests, ToolsAndQolTests, ForgeFoldersTests, EngineLayoutTests, CancelModScalingTests, ThirdPartySettingsTests, SkillModVersionedFileTests, ForgePrefsTests, UpdateListTests, UpdaterLoopTests, RunningPidTests, LaunchWithTests, ScenarioBCoexistenceTests, ManifestFeatureArchitectureTests, B5ForgeCatalogTests, SplitModuleTests,
            OldListTests, OldModuleNameTests, OldPackTests, OldWarningTests, OldSettingsTests, OldHotkeyTests, OldFixTests, OldFocusTests
        };

        // The old Windows app draws its window at these places and looks at it (Selftest.DrawAt): place, temp folder, made-up game.
        static Action<string, string, string> AtWindow = (place, temp, game) => { };

        // Before the first check: Mod Forge's own files, the save backups, the Start menu and the desktop are not those of this PC. What a
        // check does without a game folder is written into the activity log there.
        static void OwnPlaces(string temp) {
            string own = Path.Combine(temp, "own-places"), state = Path.Combine(own, "state");
            Directory.CreateDirectory(state);
            ForgePlatform.Places = new FakePlaces { State = state, Snapshots = Path.Combine(own, "snapshots") };
        }

        static int PassCount() { return lines.Count(line => line.StartsWith("PASS ", StringComparison.Ordinal)); }
        static void Note(string text) { lines.Add(text); Console.WriteLine(text); }
        static void Pass(string name) { Note("PASS " + name); }
        static void Fail(string name) { fails++; Note("FAIL " + name); }
        static void Check(bool cond, string name) { if (cond) Pass(name); else Fail(name); }
        // An error in the question itself is this check's failure; the checks after it still run.
        static void Check(Func<bool> cond, string name) {
            bool ok;
            try { ok = cond(); } catch (Exception error) { Fail(name + " - stopped: " + Short(error)); return; }
            Check(ok, name);
        }
        // The parts of a group that do not need one another: when one stops, the next still runs.
        static void Parts(string temp, params Action<string>[] parts) {
            foreach (var part in parts) try { part(temp); } catch (Exception error) { Fail(part.Method.Name + " stopped: " + error); }
        }
        static string Short(Exception error) {
            string where = (error.StackTrace ?? "").Split('\n').Select(l => l.Trim()).FirstOrDefault(l => l.Contains("Shrine.Verify.") && l.Contains(".cs:"));
            return error.GetType().Name + ": " + error.Message + (where == null ? "" : " (" + where + ")");
        }

        static string FindRepoFile(string rel) {
            rel = rel.Replace('\\', Path.DirectorySeparatorChar).Replace('/', Path.DirectorySeparatorChar);
            foreach (string start in new[] { Path.GetDirectoryName(typeof(Verify).Assembly.Location), Environment.CurrentDirectory }) {
                string dir = start;
                for (int i = 0; i < 6 && !string.IsNullOrEmpty(dir); i++) {
                    string cand = Path.Combine(dir, rel);
                    if (File.Exists(cand)) return cand;
                    dir = Path.GetDirectoryName(dir);
                }
            }
            return null;
        }

        // A made-up game folder: Put("Mods/X/X.ini", text) writes a file in it, Get reads one ("" when it is not there).
        sealed class FakeGame {
            public readonly string Dir;
            public FakeGame(string temp, string name) {
                Dir = Path.Combine(temp, name);
                if (!File.Exists(At("Nioh3.exe"))) Put("Nioh3.exe", "MZ");
            }
            public string At(string rel) { return Path.Combine(Dir, rel.Replace('/', Path.DirectorySeparatorChar)); }
            public void Put(string rel, string text) {
                Directory.CreateDirectory(Path.GetDirectoryName(At(rel)));
                File.WriteAllText(At(rel), text, new UTF8Encoding(false));
            }
            public string Get(string rel) { return File.Exists(At(rel)) ? File.ReadAllText(At(rel), Encoding.UTF8) : ""; }
            public void Module(string name) {
                var m = ModCatalog.ShippedFind(name);
                Put(m.Dir + "/" + m.Dll, "DLL " + name);
                Put(m.Dir + "/manifest.ini", "[Mod]\r\nName=" + name + "\r\nDll=" + m.Dll + "\r\n");
            }
            // The in-game menu as a fresh install has it: its DLL, the manifest we ship and its settings file.
            public void Menu(string ini) {
                Put(ModCatalog.MenuDir + "/Nioh3Menu.dll", "DLL Menu");
                Put(ModCatalog.MenuDir + "/manifest.ini", File.ReadAllText(FindRepoFile("mod/tools/menu/manifest.ini"), Encoding.UTF8));
                Put(ModCatalog.MenuDir + "/Nioh3Menu.ini", ini);
            }
        }

        static string ErrorOf(Action act) {
            try { act(); return null; } catch (Exception e) { return e.Message; }
        }
    }
}
