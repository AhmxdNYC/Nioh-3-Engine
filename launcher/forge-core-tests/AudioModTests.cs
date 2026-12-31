using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace Shrine {
    static partial class Verify {
        static void AudioModTests(string temp) {
            string box = Path.Combine(temp, "audio-mods-test");
            string game = Path.Combine(box, "game");
            Directory.CreateDirectory(game);
            File.WriteAllBytes(Path.Combine(game, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            var lib = new Library(game);

            // 1. Companion tool zip (Nioh3AudioModManager) is detected and never dumped into game root
            string toolZip = Path.Combine(box, "Nioh3AudioModManager-1.1.7.43-windows-linux-portable.zip");
            using (var z = ZipFile.Open(toolZip, ZipArchiveMode.Create)) {
                WriteZipText(z, "Nioh3AudioModManager/run.bat", "@echo off\r\n");
                WriteZipText(z, "Nioh3AudioModManager/nioh3amm/__init__.py", "__version__ = '1.1.7.43'\n");
            }
            var toolDrop = lib.ImportDrop(new[] { toolZip }, true);
            Check(toolDrop.Errors.Count == 0 && toolDrop.Notes.Count == 1 && toolDrop.Notes[0].Contains("companion app")
                && !Directory.Exists(Path.Combine(game, "Nioh3AudioModManager")),
                "audio mods: Nioh3AudioModManager zip recognized cleanly without dumping files into game folder");

            // 2. Direct RDB BGM swap zip (nioh3-rdb-bgm-mod) never clobbers package/root.rdb
            string rdbZip = Path.Combine(box, "BossBgmSwap.zip");
            using (var z = ZipFile.Open(rdbZip, ZipArchiveMode.Create)) {
                WriteZipText(z, "manifest.json", "{\"format\":\"nioh3-rdb-bgm-mod\",\"tracks\":[{\"track\":\"BGM_1\",\"audio\":\"a.ogg\"}]}");
                WriteZipText(z, "package/root.rdb", "FAKE_RDB");
            }
            var rdbDrop = lib.ImportDrop(new[] { rdbZip }, true);
            Check(rdbDrop.Errors.Count == 0 && rdbDrop.Notes.Count == 1 && rdbDrop.Notes[0].Contains("1 BGM track")
                && !File.Exists(Path.Combine(game, "package", "root.rdb")),
                "audio mods: RDB BGM swap zip warns instead of blindly overwriting package/root.rdb");

            // 3. LFL audio bank zip with mod.json (Shadow78 format) imports normalized to mods/<Name>/ and starts Off
            string audioZip = Path.Combine(box, "CombatAudio.zip");
            using (var z = ZipFile.Open(audioZip, ZipArchiveMode.Create)) {
                WriteZipBytes(z, "CombatAudio/946059B5.SRSA", Encoding.ASCII.GetBytes("ASRS0000FAKEBANK1234"));
                WriteZipText(z, "CombatAudio/mod.json", "{\"mod_name\":\"Combat Audio\",\"author\":\"Shadow78\",\"version\":\"1.2\",\"description\":\"Punchier parries\"}");
            }
            var audioDrop = lib.ImportDrop(new[] { audioZip }, true);
            string installedBankOff = Path.Combine(game, "mods", "Combat Audio", "0x946059b5.srsa.shrine-off");
            Check(audioDrop.Ok == 1 && audioDrop.Errors.Count == 0 && File.Exists(installedBankOff)
                && audioDrop.LastNote.Contains("LooseFileLoader"),
                "audio mods: .srsa zip with mod.json imports normalized lowercase 0x<hex> starting Off and warns if LooseFileLoader missing");

            // 4. Read discovers it with metadata; Toggle switches On/Off; manifest.ini takes priority
            var mods = lib.Read();
            var m1 = mods.FirstOrDefault(m => m.Name == "audio/Combat Audio");
            Check(m1 != null && m1.IsAudio && !m1.Enabled && m1.DisplayName == "Combat Audio"
                && m1.Description == "Punchier parries" && m1.AudioMeta.Contains("by Shadow78") && m1.AudioMeta.Contains("v1.2"),
                "audio mods: Library.Read exposes installed audio mod with mod.json metadata");

            bool nowOn = lib.Toggle(m1);
            Check(nowOn && File.Exists(Path.Combine(game, "mods", "Combat Audio", "0x946059b5.srsa")) && !File.Exists(installedBankOff),
                "audio mods: Toggle On activates bank files for LooseFileLoader");

            // Add LooseFileLoader + second audio mod with manifest.ini sharing the same bank hash -> clash detected!
            Directory.CreateDirectory(Path.Combine(game, "plugins"));
            File.WriteAllBytes(Path.Combine(game, "plugins", "LooseFileLoader.dll"), new byte[] { 0x4D, 0x5A });
            string secondDir = Path.Combine(game, "mods", "CustomParry");
            Directory.CreateDirectory(secondDir);
            File.WriteAllBytes(Path.Combine(secondDir, "0x946059b5.srsa"), Encoding.ASCII.GetBytes("ASRS0000SECOND"));
            File.WriteAllText(Path.Combine(secondDir, "manifest.ini"),
                "[Mod]\r\nDisplayName=Custom Parry SFX\r\nAuthor=CreatorX\r\nVersion=2.0\r\nDescription=Alt parry tone\r\nCategory=Audio\r\n",
                Encoding.UTF8);

            mods = lib.Read();
            var m2 = mods.FirstOrDefault(m => m.Name == "audio/CustomParry");
            Check(m2 != null && m2.Enabled && m2.DisplayName == "Custom Parry SFX" && m2.Description == "Alt parry tone"
                && m2.AudioMeta.Contains("by CreatorX") && m2.AudioMeta.Contains("v2.0")
                && !m2.AudioMeta.Contains("Needs LooseFileLoader")
                && m2.AudioMeta.Contains("Shares bank with Combat Audio"),
                "audio mods: manifest.ini metadata, LooseFileLoader detection, and bank hash clash detection work");

            // 5. Toggle Off & Delete cleanly without disturbing sibling audio mod
            bool nowOff = lib.Toggle(m2);
            Check(!nowOff && File.Exists(Path.Combine(secondDir, "0x946059b5.srsa.shrine-off")),
                "audio mods: Toggle Off parks bank with .shrine-off");
            var deleted = lib.Delete(m2, true);
            Check(deleted.Count >= 2 && !Directory.Exists(secondDir) && Directory.Exists(Path.Combine(game, "mods", "Combat Audio")),
                "audio mods: Delete removes only target audio mod folder");
        }

        static void WriteZipText(ZipArchive z, string entryName, string content) {
            WriteZipBytes(z, entryName, Encoding.UTF8.GetBytes(content));
        }

        static void WriteZipBytes(ZipArchive z, string entryName, byte[] data) {
            var e = z.CreateEntry(entryName);
            using (var s = e.Open()) s.Write(data, 0, data.Length);
        }
    }
}
