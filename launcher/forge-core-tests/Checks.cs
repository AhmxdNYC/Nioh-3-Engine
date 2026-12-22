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
            PathTests, JsonTests, ArchiveTests, SelfUpdateTests, LaunchLogTests, LeavingTests, LinuxGameTests, LinuxPlacesTests, VanillaUndoTests, MenuKeyTests, KeyRuleTests, ModsPageTests, OptInMenuTests, SettingsPageTests, SettingsResetTests, HotkeysPageTests, SaveTests, SaveCopyTests, ForgePathTests, LinuxLaunchTests, LinuxDesktopTests, ShellTests, ToolsPageTests, SavesPageTests, FoldersPageTests, ProfileTests, PackTests, ToolTests, UninstallTests, OutfitOverlayTests
        };

        static int PassCount() { return lines.Count(line => line.StartsWith("PASS ", StringComparison.Ordinal)); }
        static void Note(string text) { lines.Add(text); Console.WriteLine(text); }
        static void Pass(string name) { Note("PASS " + name); }
        static void Fail(string name) { fails++; Note("FAIL " + name); }
        static void Check(bool cond, string name) { if (cond) Pass(name); else Fail(name); }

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
                Put("Nioh3.exe", "MZ");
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
        }

        static string ErrorOf(Action act) {
            try { act(); return null; } catch (Exception e) { return e.Message; }
        }
    }
}
