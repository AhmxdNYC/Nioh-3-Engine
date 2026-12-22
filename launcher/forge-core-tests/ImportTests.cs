using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

namespace Shrine {
    // What a player drops on Mod Forge: single mods, packs, zips, unsafe zips, and any other file.
    static partial class Verify {
        static void Files(string temp) {
            string bare = Path.Combine(temp, "bare");
            Directory.CreateDirectory(bare);
            bool missing = false;
            try { new Library(bare); } catch (IOException) { missing = true; }
            Check(missing, "folder without Nioh3.exe is refused");

            string root = Path.Combine(temp, "game");
            Directory.CreateDirectory(root);
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 1, 2, 3 });
            byte[] keep = Encoding.ASCII.GetBytes("KEEP-EXISTING-ASI-BYTES");
            byte[] notes = Encoding.ASCII.GetBytes("KEEP-NOTES-UNTOUCHED");
            File.WriteAllBytes(Path.Combine(root, "Lantern.asi"), keep);
            File.WriteAllBytes(Path.Combine(root, "readme.txt"), notes);
            string keepHash = Hash(Path.Combine(root, "Lantern.asi"));
            string notesHash = Hash(Path.Combine(root, "readme.txt"));

            var library = new Library(root);
            var listed = library.Read();
            Check(() => listed.Count == 1 && listed[0].Name == "Lantern.asi" && listed[0].Enabled, "existing asi is listed enabled and text files are ignored");

            string incoming = Path.Combine(temp, "StyleMeter.asi");
            byte[] modBytes = Encoding.ASCII.GetBytes("STYLE-METER-PAYLOAD-v1");
            File.WriteAllBytes(incoming, modBytes);
            string imported = library.Import(incoming);
            Check(() => imported == "StyleMeter.asi" && File.Exists(incoming), "import keeps the source file");
            Check(() => File.Exists(Path.Combine(root, "StyleMeter.asi.shrine-off")) && !File.Exists(Path.Combine(root, "StyleMeter.asi")), "import starts disabled");
            Check(() => Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == Hash(incoming), "parked bytes match the dropped file");
            Check(() => Hash(Path.Combine(root, "Lantern.asi")) == keepHash && Hash(Path.Combine(root, "readme.txt")) == notesHash, "existing asi and notes stay byte for byte");

            var again = new Library(root).Read().First(mod => mod.Name == "StyleMeter.asi");
            Check(() => !again.Enabled && !again.Conflict, "a new library instance still sees the mod disabled");
            bool enabled = library.Toggle(again);
            Check(() => enabled && File.Exists(Path.Combine(root, "StyleMeter.asi")) && !File.Exists(Path.Combine(root, "StyleMeter.asi.shrine-off")), "enable puts the asi back");
            Check(() => Hash(Path.Combine(root, "StyleMeter.asi")) == Hash(incoming), "enabled bytes match");
            again.Enabled = true;
            bool disabled = library.Toggle(again);
            Check(() => !disabled && Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == Hash(incoming), "disable parks the same bytes");
            Check(() => !new Library(root).Read().First(mod => mod.Name == "StyleMeter.asi").Enabled, "disabled state survives a new instance");

            // TASK #197602: NIOH3-Plugin-Loader mods in plugins\ are listed and switched like .asi mods
            string plugDir = Path.Combine(root, "plugins");
            Directory.CreateDirectory(plugDir);
            byte[] plugBytes = Encoding.ASCII.GetBytes("PLUGIN-DLL-BYTES");
            File.WriteAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.dll"), plugBytes);
            File.WriteAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.ini"), notes);
            var plug = new Library(root).Read().FirstOrDefault(mod => mod.Name == "plugins/YokaiMorphRevival.dll");
            Check(() => plug != null && plug.Enabled && !plug.Conflict, "a plugins\\*.dll mod is listed on");
            Check(() => new Library(root).Read().All(mod => !mod.Name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)), "plugin ini files are not listed");
            bool plugOn = library.Toggle(plug);
            Check(() => !plugOn && File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll.shrine-off")) && !File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll")), "turning a plugin off parks it in plugins\\");
            var plugOff = new Library(root).Read().First(mod => mod.Name == "plugins/YokaiMorphRevival.dll");
            Check(() => !plugOff.Enabled && library.Toggle(plugOff) && File.Exists(Path.Combine(plugDir, "YokaiMorphRevival.dll")), "turning it on brings the same file back");
            Check(() => Hash(Path.Combine(plugDir, "YokaiMorphRevival.dll")) == Hash(Path.Combine(plugDir, "YokaiMorphRevival.ini")) == false
                && File.ReadAllBytes(Path.Combine(plugDir, "YokaiMorphRevival.dll")).SequenceEqual(plugBytes), "plugin bytes unchanged after the round trip");
            bool escaped = false;
            try { library.Toggle(new Mod { Name = "plugins/../Nioh3.exe", Enabled = true }); } catch (IOException) { escaped = true; }
            Check(() => escaped && File.Exists(Path.Combine(root, "Nioh3.exe")), "a plugin name cannot leave the plugins folder");
            Directory.Delete(plugDir, true);

            bool kept = false;
            string before = Hash(Path.Combine(root, "StyleMeter.asi.shrine-off"));
            try { library.Import(incoming); } catch (IOException) { kept = true; }
            Check(() => kept && Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == before, "reimport refuses and keeps the parked mod");

            string empty = Path.Combine(temp, "Empty.asi");
            File.WriteAllBytes(empty, new byte[0]);
            bool emptyRefused = false;
            try { library.Import(empty); } catch (IOException) { emptyRefused = true; }
            Check(() => emptyRefused && !File.Exists(Path.Combine(root, "Empty.asi.shrine-off")), "empty file is refused");

            string big = Path.Combine(temp, "Big.asi");
            File.WriteAllBytes(big, Encoding.ASCII.GetBytes("0123456789"));
            bool capped = false;
            try { library.Import(big, 8); } catch (IOException) { capped = true; }
            Check(() => capped && !File.Exists(Path.Combine(root, "Big.asi")) && !File.Exists(Path.Combine(root, "Big.asi.shrine-off")), "over-limit import writes nothing");

            string text = Path.Combine(temp, "notes.txt");
            File.WriteAllText(text, "nope");
            bool textRefused = false;
            try { library.Import(text); } catch (IOException) { textRefused = true; }
            Check(textRefused, "non-asi import is refused");

            string zipOne = Path.Combine(temp, "one.zip");
            WriteZip(zipOne, new[] { "Folder/CoolMod.asi" }, new[] { Encoding.ASCII.GetBytes("COOL-ONE") });
            library.Import(zipOne);
            Check(() => File.Exists(Path.Combine(root, "CoolMod.asi.shrine-off")) && !File.Exists(Path.Combine(root, "CoolMod.asi")), "zip entry uses the file name and starts disabled");
            Check(() => Hash(Path.Combine(root, "CoolMod.asi.shrine-off")) == HashBytes(Encoding.ASCII.GetBytes("COOL-ONE")), "zip payload matches");

            string zipTwo = Path.Combine(temp, "two.zip");
            WriteZip(zipTwo, new[] { "A.asi", "B.asi" }, new[] { new byte[] { 1 }, new byte[] { 2 } });
            int beforeCount = Directory.GetFiles(root).Length;
            bool twoRefused = false;
            try { library.Import(zipTwo); } catch (IOException) { twoRefused = true; }
            Check(() => twoRefused && Directory.GetFiles(root).Length == beforeCount, "multi-file zip is refused and adds no files");

            string clash = Path.Combine(root, "Duplicate.asi");
            File.WriteAllBytes(clash, new byte[] { 9 });
            File.WriteAllBytes(clash + ".shrine-off", new byte[] { 8 });
            var conflict = library.Read().First(mod => mod.Name == "Duplicate.asi");
            bool clashHeld = false;
            try { library.Toggle(conflict); } catch (IOException) { clashHeld = true; }
            Check(() => conflict.Conflict && clashHeld && File.Exists(clash) && File.Exists(clash + ".shrine-off"), "conflict is not toggled and both files stay");

            string box = Path.Combine(temp, "drop");
            Directory.CreateDirectory(box);
            File.WriteAllBytes(Path.Combine(box, "FromFolder.asi"), new byte[] { 4, 5 });
            File.WriteAllText(Path.Combine(box, "skip.txt"), "x");
            var expanded = Library.Expand(box);
            Check(() => expanded.Length == 1 && expanded[0].EndsWith("FromFolder.asi", StringComparison.OrdinalIgnoreCase), "a dropped folder expands to its asi files only");

            TryLink(temp, root);
            Check(() => (conflict.SourceFile ?? "") != (conflict.ClashWith ?? "") && conflict.SourceFile != null && conflict.ClashWith != null, "a clash names both the on and off files");
            Check(() => conflict.Enabled && !conflict.SourceFile.EndsWith(".shrine-off"), "of two copies the one the game loads is shown, in whatever order the system lists them");
            string stylePath = Path.Combine(root, "StyleMeter.asi.shrine-off");
            string styleHash = Hash(stylePath);
            var nick = new Names(root);
            nick.Set("StyleMeter.asi", "Night training");
            var style = library.Read().First(mod => mod.Name == "StyleMeter.asi");
            library.Toggle(style);
            style.Enabled = true;
            library.Toggle(style);
            Check(() => new Names(root).Shown("stylemeter.asi") == "Night training", "a typed name sticks across on and off");
            Check(() => Hash(Path.Combine(root, "StyleMeter.asi.shrine-off")) == styleHash, "the typed name does not change the mod bytes");
            Check(() => !File.Exists(Path.Combine(root, "Night training.asi")), "a typed name does not rename the file");
            nick.Set("StyleMeter.asi", " ");
            Check(() => new Names(root).Shown("StyleMeter.asi") == "StyleMeter.asi", "a blank name shows the real file name only");
            string savedNames = File.ReadAllText(Path.Combine(root, "shrine-names.json"));
            Check(() => savedNames.IndexOf("stylemeter", StringComparison.OrdinalIgnoreCase) < 0, "a blank name removes the key");
            nick.Set("StyleMeter.asi", "Night training");
            var reread = new Names(root);  // #197566 search: nickname read back from disk by a fresh store
            Check(() => reread.Matches("StyleMeter.asi", "NIGHT"), "search finds a mod by its saved nickname, any case");
            Check(() => reread.Matches("StyleMeter.asi", "stylemeter"), "search finds a nicknamed mod by its real file name");
            Check(() => reread.Matches("StyleMeter.asi", "night style"), "search words can mix nickname and file name");
            Check(() => !reread.Matches("StyleMeter.asi", "enginefix"), "search hides a mod that matches neither name");
            Check(() => reread.Matches("StyleMeter.asi", "  ") && reread.Matches("StyleMeter.asi", ""), "an empty search shows every mod");
            Check(() => new Names(root).Matches("Plain.asi", "plain") && !new Names(root).Matches("Plain.asi", "night"), "a mod without a nickname matches only its file name");
            nick.Set("StyleMeter.asi", " ");
            Parts(temp, ProxyPairs, SkillModFix, SkillDrop, SkillV22Drop, AnyFileDrop);
            Check(() => Hash(Path.Combine(root, "Lantern.asi")) == keepHash && Hash(Path.Combine(root, "readme.txt")) == notesHash, "protected files still match after every file test");
        }

        static void ProxyPairs(string temp) {
            string proxies = Path.Combine(temp, "proxies");
            Directory.CreateDirectory(proxies);
            File.WriteAllBytes(Path.Combine(proxies, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(proxies, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(proxies, "d3d12.dll"), Encoding.ASCII.GetBytes("SpecialK"));
            var reshade = ClashReport.Read(proxies);
            Check(() => reshade.Any(pair => pair.Left == "dxgi.dll" && pair.Right == "d3d12.dll" && pair.Why.Contains("ReShade") && pair.Why.Contains("Special K")), "ReShade dxgi.dll and d3d12.dll are both named");
            string loaders = Path.Combine(temp, "loaders");
            Directory.CreateDirectory(loaders);
            File.WriteAllBytes(Path.Combine(loaders, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(loaders, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(loaders, "winmm.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            var two = ClashReport.Read(loaders);
            Check(() => two.Any(pair => pair.Why.Contains("dinput8.dll") && pair.Why.Contains("winmm.dll")), "two ASI loaders are both named");
        }

        static void WriteProxySet(string folder) {
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), Encoding.ASCII.GetBytes("Ultimate-ASI-Loader"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("reshade.me"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), new byte[] { 1, 2, 3 });
            File.WriteAllBytes(Path.Combine(folder, "renodx-dlss-nr.addon64"), new byte[] { 4, 5 });
        }

        static void TryLink(string temp, string root) {
            string target = Path.Combine(temp, "link-target.bin");
            File.WriteAllBytes(target, Encoding.ASCII.GetBytes("LINK-TARGET"));
            string link = Path.Combine(root, "Linked.asi");
            bool created = ForgePath.Windows ? CreateSymbolicLinkW(link, target, 2) || CreateSymbolicLinkW(link, target, 0) : symlink(target, link) == 0;
            if (!created || !File.Exists(link)) {
                Note("SKIP symlink (this process cannot create one)");
                return;
            }
            string[] names = Directory.GetFiles(root).Select(Path.GetFileName).ToArray();
            var linked = new Library(root).Read().FirstOrDefault(mod => mod.Name.Equals("Linked.asi", StringComparison.OrdinalIgnoreCase));
            if (linked == null) {
                Fail("symlink was not listed: " + string.Join(", ", names));
                return;
            }
            bool refused = false;
            try { new Library(root).Toggle(linked); } catch (IOException) { refused = true; }
            bool importRefused = false;
            try { new Library(root).Import(link); } catch (IOException) { importRefused = true; }
            Check(() => linked.Conflict && refused && importRefused && Hash(target) == HashBytes(Encoding.ASCII.GetBytes("LINK-TARGET")), "symlink is not enabled, imported, or retargeted");
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool CreateSymbolicLinkW(string link, string target, int flags);

        [DllImport("libc")]
        static extern int symlink(string target, string link);

        // Generic drops of layouts Mod Forge has no importer for: every type is copied as laid out, safely.
        static void AnyFileDrop(string temp) {
            string g = SkillGame(temp, "anyfile");
            byte[] exe = File.ReadAllBytes(Path.Combine(g, "Nioh3.exe"));
            File.WriteAllText(Path.Combine(g, "shared.dat"), "old shared");
            File.WriteAllText(Path.Combine(g, "CoolMod.ini"), "mine=1\n");

            string zip = Path.Combine(temp, "CoolMod-1.2.zip");
            var names = new[] { "CoolMod-1.2/CoolMod.asi", "CoolMod-1.2/CoolMod.ini", "CoolMod-1.2/data/thing.xyz", "CoolMod-1.2/data/blob",
                "CoolMod-1.2/tools/helper.exe", "CoolMod-1.2/plugins/Extra.dll", "CoolMod-1.2/shared.dat", "CoolMod-1.2/Nioh3.exe",
                "CoolMod-1.2/__MACOSX/._CoolMod.asi" };
            WriteZip(zip, names, names.Select(n => Encoding.ASCII.GetBytes("new " + n)).ToArray());
            var r = new Library(g).ImportDrop(new[] { zip }, true);
            Check(() => r.Ok == 1 && r.Errors.Count == 0, "a pack of unknown file types imports with no errors");
            Check(() => File.Exists(Path.Combine(g, "CoolMod.asi.shrine-off")) && File.Exists(Path.Combine(g, "plugins", "Extra.dll.shrine-off"))
                && !File.Exists(Path.Combine(g, "CoolMod.asi")), "the wrapper folder is stripped and .asi / plugins dll land off");
            Check(() => File.Exists(Path.Combine(g, "data", "thing.xyz")) && File.Exists(Path.Combine(g, "data", "blob")) && File.Exists(Path.Combine(g, "tools", "helper.exe"))
                && !Directory.Exists(Path.Combine(g, "__MACOSX")), "unknown files are mirrored as laid out (zip junk is not)");
            Check(() => r.Soft.Any(s => s.Contains(".xyz") && s.Contains("(no extension)")) && r.Soft.Any(s => s.Contains(".exe") && s.Contains("never runs")),
                "unknown and program types get a soft note, not an error");
            Check(() => File.ReadAllBytes(Path.Combine(g, "Nioh3.exe")).SequenceEqual(exe) && r.Soft.Any(s => s.Contains("never replaced")),
                "a pack can never replace Nioh3.exe");
            string bak = BackupDirOf(g);
            Check(() => File.ReadAllText(Path.Combine(g, "shared.dat")) == "new CoolMod-1.2/shared.dat" && bak != null
                && File.ReadAllText(Path.Combine(bak, "shared.dat")) == "old shared", "an existing different file is backed up before it is replaced");
            Check(() => File.ReadAllText(Path.Combine(g, "CoolMod.ini")) == "mine=1\n", "an existing config .ini is kept");

            // a lone unknown file goes next to Nioh3.exe
            string loose = Path.Combine(temp, "preset.weird");
            File.WriteAllText(loose, "x");
            var r2 = new Library(g).ImportDrop(new[] { loose }, true);
            Check(() => r2.Errors.Count == 0 && File.Exists(Path.Combine(g, "preset.weird")) && r2.Soft.Any(s => s.Contains(".weird")),
                "a single file of any type is accepted with a soft note");

            // a folder with no game-root files lands as itself
            string presets = Path.Combine(temp, "MyPresets");
            Directory.CreateDirectory(Path.Combine(presets, "sub"));
            File.WriteAllText(Path.Combine(presets, "a.fx"), "fx");
            File.WriteAllText(Path.Combine(presets, "sub", "b.cube"), "lut");
            var r3 = new Library(g).ImportDrop(new[] { presets }, true);
            Check(() => r3.Errors.Count == 0 && File.Exists(Path.Combine(g, "MyPresets", "a.fx")) && File.Exists(Path.Combine(g, "MyPresets", "sub", "b.cube")),
                "a plain folder is mirrored as <game>\\<folder>");

            // a non-ASI-loader dinput8.dll in the game folder is never replaced by a pack
            string keep = SkillGame(temp, "anyfile-dinput");
            File.WriteAllText(Path.Combine(keep, "dinput8.dll"), "OTHER PROXY");
            string zip2 = Path.Combine(temp, "with-proxy.zip");
            WriteZip(zip2, new[] { "Thing.asi", "dinput8.dll", "Thing.cfgx" }, new[] { Encoding.ASCII.GetBytes("T"), Encoding.ASCII.GetBytes("SOME PROXY"), Encoding.ASCII.GetBytes("c") });
            var r4 = new Library(keep).ImportDrop(new[] { zip2 }, true);
            Check(() => r4.Errors.Count == 0 && File.ReadAllText(Path.Combine(keep, "dinput8.dll")) == "OTHER PROXY" && File.Exists(Path.Combine(keep, "Thing.asi.shrine-off")),
                "an existing dinput8.dll is kept when a pack carries another one");

            // path escape: entries leaving the folder are refused and nothing lands outside the game folder
            string evil = Path.Combine(temp, "evil.zip");
            WriteZip(evil, new[] { "ok.txt", "../escape.txt", "a/../../escape2.txt" }, new[] { new byte[] { 1 }, new byte[] { 2 }, new byte[] { 3 } });
            string esc = SkillGame(temp, "anyfile-escape");
            var r5 = new Library(esc).ImportDrop(new[] { evil }, true);
            Check(() => !File.Exists(Path.Combine(temp, "escape.txt")) && !File.Exists(Path.Combine(temp, "escape2.txt"))
                && !File.Exists(Path.Combine(Path.GetDirectoryName(esc), "escape.txt")) && !File.Exists(Path.Combine(esc, "ok.txt")) && r5.Errors.Count == 1,
                "an archive with paths leaving the folder is refused and writes nothing");

            // dropping something from inside the game folder is refused
            File.WriteAllText(Path.Combine(g, "inside.weird"), "i");
            var r6 = new Library(g).ImportDrop(new[] { Path.Combine(g, "inside.weird") }, true);
            Check(() => r6.Errors.Count == 1 && r6.Ok == 0, "a file already inside the game folder is not re-imported onto itself");

            // several .asi files picked together still import one by one (no grouping)
            string a1 = Path.Combine(temp, "PickA.asi"), a2 = Path.Combine(temp, "PickB.asi");
            File.WriteAllText(a1, "A"); File.WriteAllText(a2, "B");
            var r7 = new Library(g).ImportDrop(new[] { a1, a2 }, true);
            Check(() => r7.AddedAsi.Count == 2 && r7.Errors.Count == 0 && File.Exists(Path.Combine(g, "PickA.asi.shrine-off")), "several picked .asi files import one by one");
        }
    }
}
