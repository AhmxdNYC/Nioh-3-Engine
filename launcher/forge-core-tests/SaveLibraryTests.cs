using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    static partial class Verify {
        const string Mine = "76561190000000000", Theirs = "76561190000000001";

        // A character save as the game writes it: hidden, with a sum that fits. What is in it is made up.
        static byte[] MadeUpSave(string account, int what, ulong savedAt) {
            var b = new byte[SaveFile.Head + SaveFile.Body];
            new Random(what).NextBytes(b);
            Array.Clear(b, 0, 0x49);
            Encoding.ASCII.GetBytes("RNNUSR").CopyTo(b, 0);
            BitConverter.GetBytes(ulong.Parse(account)).CopyTo(b, 0x10);
            BitConverter.GetBytes(SaveFile.Body).CopyTo(b, 0x1C);
            BitConverter.GetBytes(savedAt).CopyTo(b, 0x20);
            BitConverter.GetBytes(0x25111400u).CopyTo(b, 0x158);
            BitConverter.GetBytes(SaveFile.Sum(b)).CopyTo(b, 0x900194);
            SaveFile.TurnBody(b);
            SaveFile.TurnHead(b);
            return b;
        }
        static byte[] MadeUpSystem() {
            var b = new byte[SaveFile.Head + 64];
            Encoding.ASCII.GetBytes("RNNSYS").CopyTo(b, 0);
            SaveFile.TurnHead(b);
            return b;
        }

        // What the game's page asks for: one account, character 00 with its copy, the system save.
        static void FullSave(FakeSaves f, string text) {
            f.Play(text);
            f.Put(Mine + "/SYSTEMSAVEDATA00/SAVEDATA.BIN", "settings");
            f.Put(Mine + "/SAVEDATA01/SAVEDATA.BIN", text + " two");
            f.Put(Mine + "/RECENT_BACKUP_00/BACKUP.BIN", text + " old");
            f.Put("../Savedata_backup/" + Mine + "/SAVEDATA00/BACKUP.BIN", text + " of the game");
        }
        static string Tree(string root) { return Directory.Exists(root) ? FakeSaves.Text(root) : ""; }
        static InGameLibrarySlot Named(string name) { return SaveSnapshotStore.ListInGameLibrarySlots().Single(s => s.Name == name); }
        static bool NoLeft(string lib) { return !Directory.Exists(lib) || !Directory.GetFileSystemEntries(lib, "*", SearchOption.AllDirectories).Any(e => Path.GetFileName(e).StartsWith(".") || e.EndsWith(".tmp") || Path.GetFileName(e) == "operation.lock"); }

        // On made-up saves: keeps the save as "Kept by Forge", then starts a new one with this name. "-": no new one.
        static int MakeNamedSave(string saves, string library, string name) {
            SaveSnapshotStore.SaveRootOverride = Path.Combine(saves, "Savedata");
            SaveSnapshotStore.LibraryRootOverride = library;
            SaveSnapshotStore.StoreRootOverride = Path.Combine(saves, "snapshots");
            LiveBridge.GameRunningOverride = () => false;
            string wrong = ErrorOf(() => Note((name == "-" ? SaveSnapshotStore.KeepAs("Kept by Forge") : SaveSnapshotStore.StartNew(name)).Message));
            if (wrong != null) Note(wrong);
            return wrong == null ? 0 : 1;
        }

        static void SaveLibraryTests(string temp) {
            using (var f = new FakeSaves(temp, "named")) {
                string lib = SaveSnapshotStore.LibraryRootOverride, slots = Path.Combine(lib, "slots");
                Check(ErrorOf(() => SaveSnapshotStore.KeepAs("First")) != null && !Directory.Exists(lib), "without a save nothing is kept and no library is made");
                FullSave(f, "one");
                string live = f.All;

                foreach (string bad in new[] { "", " ", " a", "a ", "-a", "..", "a/b", "a\\b", "a:b", "Gr\u00f6\u00dfe", "\u5263", "a.b", "a\n", "CON", "com1", "NUL", new string('a', 49), "a\u0000b", "{0}", "\U0001F600" })
                    Check(SaveSnapshotStore.NameProblem(bad) != null && ErrorOf(() => SaveSnapshotStore.KeepAs(bad)) != null && !Directory.Exists(lib), "no named save is called \"" + bad.Replace("\u0000", "0").Replace("\n", "n") + "\": " + SaveSnapshotStore.NameProblem(bad));
                foreach (string good in new[] { "a", "My save 2", "A_b-c", new string('a', 48), "COM10", "9" }) Check(SaveSnapshotStore.NameProblem(good) == null, "but \"" + good + "\" is fine");

                // failures in the middle, without a library
                try {
                    foreach (string at in new[] { "copy", "publish" }) {
                        SaveSnapshotStore.BeforeStep = (step, path) => { if (step == at) throw new IOException("disk full"); };
                        Check((ErrorOf(() => SaveSnapshotStore.KeepAs("First")) ?? "").Contains("disk full") && !Directory.Exists(lib) && f.Beside == "Savedata Savedata_backup" && f.All == live, "a full disk at \"" + at + "\": no library, the save as before");
                    }
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "publish") LiveBridge.GameRunningOverride = () => true; };
                    Check((ErrorOf(() => SaveSnapshotStore.KeepAs("First")) ?? "").Contains("Close Nioh 3") && !Directory.Exists(lib), "the game starts meanwhile: the same");
                } finally { SaveSnapshotStore.BeforeStep = null; LiveBridge.GameRunningOverride = () => false; }
                SaveSnapshotStore.FreeSpace = folder => 10;
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("First")) ?? "").Contains("not enough free space") && !Directory.Exists(lib), "too little space is said before anything is written");
                SaveSnapshotStore.FreeSpace = null;

                SaveSnapshotStore.KeepAs("First");
                var first = Named("First");
                Check(f.All == live && Tree(Path.Combine(first.DataPath, "Savedata")) == live && Tree(Path.Combine(first.DataPath, "Savedata_backup")).Contains("of the game") && !first.IsActive, "the save is kept, also the copies the game keeps itself");
                Check(File.ReadAllText(Path.Combine(lib, "sandbox.json")) == "{\"format\": \"NIOH3_COPY_SANDBOX_V1\"}" && new[] { "current", "slots", "transactions" }.All(d => Directory.Exists(Path.Combine(lib, d))) && NoLeft(lib), "in a library like the game makes it");
                var record = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(File.ReadAllText(Path.Combine(slots, "First", "manifest.json")));
                Check((string)record["account"] == Mine && ((System.Collections.IEnumerable)((Dictionary<string, object>)record["tree"])["dirs"]).Cast<object>().Count() == 9, "the record has the account, the files and every folder");
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("first")) ?? "").Contains("already is a save"), "a name is there once, also in other capitals");

                // rename and delete
                SaveSnapshotStore.KeepAs("Second");
                File.WriteAllText(Path.Combine(lib, "active.txt"), "First");
                string all = Tree(slots);
                Check((ErrorOf(() => SaveSnapshotStore.DeleteNamed(Named("First"))) ?? "").Contains("in use") && (ErrorOf(() => SaveSnapshotStore.RenameNamed(Named("First"), "Other")) ?? "").Contains("in use") && Tree(slots) == all, "the save in use is not renamed or deleted");
                Check(ErrorOf(() => SaveSnapshotStore.RenameNamed(Named("Second"), "First")) != null && ErrorOf(() => SaveSnapshotStore.RenameNamed(Named("Second"), "../x")) != null && ErrorOf(() => SaveSnapshotStore.DeleteNamed(new InGameLibrarySlot { Name = "..", DataPath = lib })) != null && Tree(slots) == all, "no name that is taken, no path");
                LiveBridge.GameRunningOverride = () => true;
                foreach (Action act in new Action[] { () => SaveSnapshotStore.KeepAs("X"), () => SaveSnapshotStore.StartNew("X"), () => SaveSnapshotStore.RenameNamed(Named("Second"), "X"), () => SaveSnapshotStore.DeleteNamed(Named("Second")), () => SaveSnapshotStore.RestoreInGameLibrarySlot(Named("Second")) })
                    Check((ErrorOf(act) ?? "").Contains("Close Nioh 3") && Tree(slots) == all && f.All == live, "nothing of it while the game runs");
                LiveBridge.GameRunningOverride = () => false;
                SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "publish") throw new IOException("denied"); };
                try { Check(ErrorOf(() => SaveSnapshotStore.RenameNamed(Named("Second"), "X")) == "denied" && ErrorOf(() => SaveSnapshotStore.DeleteNamed(Named("Second"))) == "denied" && Tree(slots) == all && NoLeft(lib), "one that fails changes nothing"); }
                finally { SaveSnapshotStore.BeforeStep = null; }
                SaveSnapshotStore.RenameNamed(Named("Second"), "Third one");
                Check(Named("Third one") != null && Tree(Named("Third one").DataPath) == Tree(Named("First").DataPath) && SaveSnapshotStore.ListInGameLibrarySlots().Count == 2, "a save gets another name");
                File.WriteAllText(Path.Combine(Named("Third one").DataPath, "Savedata", Mine, "SAVEDATA00", "BACKUP.BIN"), "bad");
                Check(ErrorOf(() => SaveSnapshotStore.RenameNamed(Named("Third one"), "X")) != null, "not a broken one");
                SaveSnapshotStore.DeleteNamed(Named("Third one"));
                Check(SaveSnapshotStore.ListInGameLibrarySlots().Single().Name == "First" && NoLeft(lib) && f.All == live, "but that can be deleted; the live save stays");

                // the lock of the library
                string held = Path.Combine(lib, "operation.lock"), me;
                using (var p = System.Diagnostics.Process.GetCurrentProcess()) me = p.Id + " " + p.StartTime.ToFileTimeUtc();
                File.WriteAllText(held, me);
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("Locked")) ?? "").Contains("Another program") && File.ReadAllText(held) == me && SaveSnapshotStore.ListInGameLibrarySlots().Count == 1, "a library somebody works on is left alone");
                File.WriteAllText(held, "2147483646 5");
                SaveSnapshotStore.KeepAs("Unlocked");
                Check(!File.Exists(held) && SaveSnapshotStore.ListInGameLibrarySlots().Count == 2, "the lock of a program that is gone is taken away");

                // not ours, full, links
                string mark = Path.Combine(lib, "sandbox.json"), was = File.ReadAllText(mark);
                File.WriteAllText(mark, "{\"format\": \"other\"}");
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("X")) ?? "").Contains("not one the game can use") && SaveSnapshotStore.ListInGameLibrarySlots().Count == 2, "a folder that is no library is left alone");
                File.WriteAllText(mark, was);
                for (int i = 2; i < SaveSnapshotStore.MostNamed; i++) { Directory.CreateDirectory(Path.Combine(slots, "n" + i)); File.WriteAllText(Path.Combine(slots, "n" + i, "manifest.json"), "{}"); }
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("One more")) ?? "").Contains("64 named saves"), "never more than the game's page can show");
                for (int i = 2; i < SaveSnapshotStore.MostNamed; i++) Directory.Delete(Path.Combine(slots, "n" + i), true);

                string outside = Path.Combine(temp, "named-outside");
                Directory.CreateDirectory(outside);
                File.WriteAllText(Path.Combine(outside, "private.txt"), "keep");
                if (MakeLink(f.At(Mine + "/SAVEDATA02"), outside)) {
                    Check((ErrorOf(() => SaveSnapshotStore.KeepAs("Linked")) ?? "").Contains("link") && (ErrorOf(() => SaveSnapshotStore.StartNew("Linked")) ?? "").Contains("link") && File.Exists(Path.Combine(outside, "private.txt")), "a link in the save folder: nothing is done");
                    Directory.Delete(f.At(Mine + "/SAVEDATA02"));
                    MakeLink(Path.Combine(slots, "Evil"), outside);
                    Check((ErrorOf(() => SaveSnapshotStore.KeepAs("Linked")) ?? "").Contains("link") && ErrorOf(() => SaveSnapshotStore.DeleteNamed(new InGameLibrarySlot { Name = "Evil", DataPath = outside })) != null && File.Exists(Path.Combine(outside, "private.txt")), "nor with one in the library");
                    Directory.Delete(Path.Combine(slots, "Evil"));
                }

                f.Put(Theirs + "/SAVEDATA00/SAVEDATA.BIN", "b");
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("Two")) ?? "").Contains("2 Steam accounts"), "two accounts: said, a backup can hold them");
                Directory.Delete(f.At(Theirs), true);
                File.Delete(f.At(Mine + "/SAVEDATA00/BACKUP.BIN"));
                Check((ErrorOf(() => SaveSnapshotStore.KeepAs("Half")) ?? "").Contains("missing SAVEDATA00/BACKUP.BIN"), "a save the game's page would refuse is not kept");
            }
        }

        static bool MakeLink(string at, string to) {
            try {
                if (ForgePath.Windows) {
                    using (var p = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("cmd.exe", "/c mklink /J \"" + at + "\" \"" + to + "\"") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true })) { p.StandardOutput.ReadToEnd(); p.WaitForExit(); }
                }
#if NET
                else Directory.CreateSymbolicLink(at, to);
#endif
            } catch (IOException) { }
            bool made = Directory.Exists(at);
            Check(made, "a link can be made for the test");
            return made;
        }

        // An empty save, the way back, and what Steam Cloud can do to it.
        static void SaveNewTests(string temp) {
            using (var f = new FakeSaves(temp, "new-save")) {
                string lib = SaveSnapshotStore.LibraryRootOverride, game = Path.Combine(Path.GetDirectoryName(SaveSnapshotStore.SaveRootOverride), "Savedata_backup");
                FullSave(f, "one");
                f.Put(Mine + "/notes/mine.txt", "keep");
                string live = f.All, own = Tree(game);
                SaveSnapshotStore.KeepAs("Main");
                File.WriteAllText(Path.Combine(lib, "active.txt"), "Main");
                string slots = Tree(Path.Combine(lib, "slots")), beside = f.Beside;
                Func<bool> same = () => f.All == live && Tree(game) == own && Tree(Path.Combine(lib, "slots")) == slots && SaveSnapshotStore.ActiveName() == "Main" && NoLeft(lib) && f.Beside == beside;
                Check(ErrorOf(() => SaveSnapshotStore.StartNew("Main")) != null && ErrorOf(() => SaveSnapshotStore.StartNew("a/b")) != null && same(), "a new save needs a free, good name");
                try {
                    for (int at = 1; at <= 4; at++) {
                        int n = 0;
                        SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "swap" && ++n == at) throw new IOException("disk gone"); };
                        string error = ErrorOf(() => SaveSnapshotStore.StartNew("Fresh")) ?? "";
                        Check(n == at && error.Contains("as it was before") && same(), "a new save that stops at folder " + at + " changes nothing: " + error);
                    }
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "check") f.Put(Mine + "/SAVEDATA00/SAVEDATA.BIN", "somebody"); };
                    Check((ErrorOf(() => SaveSnapshotStore.StartNew("Fresh")) ?? "").Contains("as it was before") && same(), "also when a folder is there again at the end");
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "copy") throw new IOException("disk full"); };
                    Check(ErrorOf(() => SaveSnapshotStore.StartNew("Fresh")) == "disk full" && same(), "a full disk while the old one is kept");
                    SaveSnapshotStore.BeforeStep = null;
                    LiveBridge.GameRunningOverride = () => SaveSnapshotStore.ListInGameLibrarySlots().Count > 1;
                    Check((ErrorOf(() => SaveSnapshotStore.StartNew("Fresh")) ?? "").Contains("started meanwhile") && same(), "the game starts right before the swap: all stays as it was");
                } finally { SaveSnapshotStore.BeforeStep = null; LiveBridge.GameRunningOverride = () => false; }

                string said = SaveSnapshotStore.StartNew("Fresh").Message;
                var old = SaveSnapshotStore.ListInGameLibrarySlots().Single(s => s.Name != "Main");
                Check(f.All == "0/SYSTEMSAVEDATA00/SAVEDATA.BIN=settings 0/notes/mine.txt=keep" && Tree(game) == "", "the characters are gone, the settings and other files stay: " + f.All);
                Check(old.Name.StartsWith("Main 20") && old.Name.Length <= 48 && Tree(Path.Combine(old.DataPath, "Savedata")) == live && Tree(Path.Combine(old.DataPath, "Savedata_backup")) == own && said.Contains(old.Name), "all of the old save is kept: " + said);
                Check(SaveSnapshotStore.ActiveName() == "Fresh" && SaveSnapshotStore.PutBackByCloud() == null && f.Beside == beside && NoLeft(lib), "the new one is in use");

                string back = Path.Combine(old.DataPath, "Savedata", Mine, "SAVEDATA01", "SAVEDATA.BIN");
                f.Put(Mine + "/SAVEDATA01/SAVEDATA.BIN", File.ReadAllText(back));
                Check(SaveSnapshotStore.PutBackByCloud() == old.Name, "Steam Cloud brings the old one back: that is seen");
                Directory.Delete(f.At(Mine + "/SAVEDATA01"), true);

                f.Play("fresh");
                f.Put(Mine + "/SAVEDATA03/SAVEDATA.BIN", "fresh too");
                Check(SaveSnapshotStore.PutBackByCloud() == null && SaveSnapshotStore.KeptName() == "Fresh", "a new character is none of the old ones, and it can be kept under its name");
                Check(SaveSnapshotStore.LostBy(old).Names.SequenceEqual(new[] { "SAVEDATA03" }), "the question can say what a switch takes away");
                string now = f.All;
                said = SaveSnapshotStore.RestoreInGameLibrarySlot(old).Message;
                Check(f.All == live && SaveSnapshotStore.ActiveName() == old.Name && said.Contains("If Steam asks"), "the way back: exactly the old save, no character of the other one is left: " + said);
                Check(SaveSnapshotStore.List().Any(s => Tree(Path.Combine(s.FolderPath, "Savedata")) == now), "and the new one is in a backup");
                Check((DateTime.UtcNow - File.GetLastWriteTimeUtc(f.At(Mine + "/SAVEDATA00/SAVEDATA.BIN"))).TotalMinutes < 5, "its files are the newest, also for Steam");

                File.WriteAllText(Path.Combine(lib, "active.txt"), new string('a', 48));
                FullSave(f, "x");
                SaveSnapshotStore.KeepAs(new string('a', 48));
                string longest = SaveSnapshotStore.KeptName();
                Check(longest.Length <= 48 && SaveSnapshotStore.NameProblem(longest) == null, "a long name is cut, not refused: " + longest);

                Directory.Move(f.At(Mine), f.At(Theirs));
                string other = f.All;
                Check((ErrorOf(() => SaveSnapshotStore.RestoreInGameLibrarySlot(Named("Main"))) ?? "").Contains("another Steam account") && f.All == other, "a named save of another account is not put in");
            }
        }

        static void SaveImportTests(string temp) {
            using (var f = new FakeSaves(temp, "import")) {
                string dir = Path.Combine(temp, "import-zips"), store = SaveSnapshotStore.StoreRootOverride;
                Directory.CreateDirectory(dir);
                byte[] one = MadeUpSave(Mine, 1, 1700000000), two = MadeUpSave(Mine, 2, 1700003600), system = MadeUpSystem();
                Action<string, byte[]> put = (rel, bytes) => { Directory.CreateDirectory(Path.GetDirectoryName(f.At(rel))); File.WriteAllBytes(f.At(rel), bytes); };
                put(Mine + "/SAVEDATA00/SAVEDATA.BIN", one);
                put(Mine + "/SAVEDATA00/BACKUP.BIN", one);
                put(Mine + "/SAVEDATA07/SAVEDATA.BIN", two);
                put(Mine + "/SYSTEMSAVEDATA00/SAVEDATA.BIN", system);
                f.Put("steam_autocloud.vdf", "steam");
                Check(SaveFile.ProblemOf(f.At(Mine + "/SAVEDATA00/SAVEDATA.BIN"), Mine) == null && SaveFile.ProblemOf(f.At(Mine + "/SAVEDATA00/SAVEDATA.BIN"), Theirs).Contains("another Steam account"), "a save tells whose it is");
                Check(SaveSnapshotStore.InspectLiveSaves().Slots.Single(s => s.SlotName == "SAVEDATA07").LastWriteLocal == new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddSeconds(1700003600).ToLocalTime(), "and when it was played last");
                var made = SaveSnapshotStore.Create("Gr\u00f6\u00dfe \u5263 <x>").Snapshot;
                string zip = Path.Combine(dir, "good.zip"), live = LiveHash(f);
                SaveSnapshotStore.ExportZip(made, zip);

                var got = SaveSnapshotStore.OpenZip(zip);
                Check(!got.OtherAccount && !got.UnknownAccount && got.Account == Mine && got.Label == "Gr\u00f6\u00dfe \u5263 <x>" && SaveSnapshotStore.List().Count == 1, "a good zip is known; it is no backup yet");
                SaveSnapshotStore.FinishImport(got);
                var added = SaveSnapshotStore.List().Single(s => s.Id != made.Id);
                Check(added.Label == made.Label && added.CreatedUtc == made.CreatedUtc && added.FileCount == 4 && LiveHash(f) == live, "it becomes a second backup, and the live save stays");
                File.Delete(f.At(Mine + "/SAVEDATA07/SAVEDATA.BIN"));
                SaveSnapshotStore.Restore(added);
                Check(LiveHash(f) == live, "and can be restored");

                // an export of an older Mod Forge has no list of its files
                string older = Path.Combine(dir, "older.zip");
                Change(zip, older, e => e == "snapshot.json" ? Edit(File.ReadAllText(Path.Combine(made.FolderPath, "snapshot.json")), m => m.Remove("files")) : null, null);
                Check(ErrorOf(() => SaveSnapshotStore.DropImport(SaveSnapshotStore.OpenZip(older))) == null, "the export of an older Mod Forge is good too");

                string tree = Listing(store), record = File.ReadAllText(Path.Combine(made.FolderPath, "snapshot.json"));
                Action<string, string, string> refused = delegate(string what, string file, string says) {
                    string error = ErrorOf(() => SaveSnapshotStore.FinishImport(SaveSnapshotStore.OpenZip(file)));
                    Check(error != null && (says == null || error.Contains(says)) && Listing(store) == tree && LiveHash(f) == live, "refused, " + what + ": " + error);
                };
                int n = 0;
                Func<Func<string, byte[]>, Action<ZipArchive>, string> bad = delegate(Func<string, byte[]> swap, Action<ZipArchive> more) { string to = Path.Combine(dir, "bad" + n++ + ".zip"); Change(zip, to, swap, more); return to; };
                string text1 = Path.Combine(dir, "text.zip"), cut = Path.Combine(dir, "cut.zip");
                File.WriteAllText(text1, "not a zip");
                refused("no zip", text1, "no zip");
                File.WriteAllBytes(cut, File.ReadAllBytes(zip).Take(5000000).ToArray());
                refused("a zip that was cut off", cut, "broken");
                refused("no file", Path.Combine(dir, "none.zip"), "not there");
                byte[] flip = File.ReadAllBytes(zip);
                for (int i = 0; i < 64; i++) flip[flip.Length / 2 + i] ^= 0x5A;
                File.WriteAllBytes(Path.Combine(dir, "flip.zip"), flip);
                refused("bytes changed inside", Path.Combine(dir, "flip.zip"), null);
                refused("a zip of something else", bad(e => e == "snapshot.json" ? new byte[0] : null, null), null);
                refused("a newer format", bad(e => e == "snapshot.json" ? Edit(record, m => m["schema"] = 2) : null, null), "newer Mod Forge");
                refused("a file count that is not right", bad(e => e == "snapshot.json" ? Edit(record, m => m["fileCount"] = 9) : null, null), "not complete");
                string slot = "Savedata/" + Mine + "/SAVEDATA00/";
                // names are looked at before anything is unpacked: a zip with only the small system save and one file more
                Func<string, byte[]> small = e => e == "snapshot.json" ? Edit(record, m => { m.Remove("files"); m["fileCount"] = 3; m["totalBytes"] = system.Length + 6; }) : e.Contains("/SAVEDATA0") ? new byte[0] : null;
                SaveSnapshotStore.DropImport(SaveSnapshotStore.OpenZip(bad(small, z => AddTo(z, "Savedata/" + Mine + "/steam_autocloud.vdf", new byte[1]))));
                foreach (string evil in new[] { "../evil.BIN", "Savedata/../../evil.BIN", "/evil.BIN", "C:/evil.BIN", "C:\\evil.BIN", "..\\evil.BIN", "\\\\pc\\x\\evil.BIN", slot + "evil.exe", slot + "a.BIN:x", slot + "CON.BIN", slot + "sub/a.BIN", "Savedata/" + Mine + "/Other/a.BIN", "evil.dll", slot + "SAVEDATA.BIN ", slot + "G\u00f6.BIN" })
                    refused("the name " + evil.Replace("\n", "n"), bad(small, z => AddTo(z, evil, new byte[1])), "not a save backup");
                // a line break: the .NET Framework makes no such name, so it is written into the finished zip
                string broken = bad(small, z => AddTo(z, slot + "a#.BIN", new byte[1]));
                byte[] raw = File.ReadAllBytes(broken);
                int put2 = 0;
                for (int i = 0; i + 6 < raw.Length; i++) if (raw[i] == 'a' && raw[i + 1] == '#' && raw[i + 2] == '.' && raw[i + 3] == 'B') { raw[i + 1] = 10; put2++; }
                File.WriteAllBytes(broken, raw);
                Check(put2 == 2, "the name is in the zip twice");
                refused("a name with a line break", broken, null);
                refused("a folder outside", bad(small, z => z.CreateEntry("../out/")), "not a save backup");
                refused("the same file twice, in other capitals", bad(small, z => { AddTo(z, slot + "a.BIN", new byte[1]); AddTo(z, slot + "A.bin", new byte[1]); }), "twice");
                refused("a changed file with a list", bad(e => e == slot + "BACKUP.BIN" ? two : null, null), "changed or is broken");
                Func<string, byte[], string> old = (rel, bytes) => bad(e => e == rel ? bytes : e == "snapshot.json" ? Edit(record, m => m.Remove("files")) : null, null);
                byte[] harmed = (byte[])one.Clone();
                harmed[0x500000] ^= 1;
                refused("one bit wrong in a save, without a list", old(slot + "SAVEDATA.BIN", harmed), "damaged");
                refused("no save at all in it", old(slot + "BACKUP.BIN", new byte[one.Length]), "no Nioh 3 save");
                refused("a save of another account in this one's folder", old(slot + "SAVEDATA.BIN", MadeUpSave(Theirs, 3, 1700000000)), "another Steam account");
                try {
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "copy" && path.Contains("SAVEDATA07")) throw new IOException("disk full"); };
                    refused("a full disk in the middle", zip, "disk full");
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "publish") throw new IOException("denied"); };
                    refused("a folder that cannot be named", zip, "denied");
                } finally { SaveSnapshotStore.BeforeStep = null; }
                SaveSnapshotStore.FreeSpace = folder => 1000;
                refused("too little space", zip, "not enough free space");
                SaveSnapshotStore.FreeSpace = null;

                // whose it is, before anything is imported
                Directory.Move(f.At(Mine), f.At(Theirs));
                var other = SaveSnapshotStore.OpenZip(zip);
                Check(other.OtherAccount && other.Account == Mine && Listing(store).Contains(".import-"), "a save of another account is known as one");
                SaveSnapshotStore.DropImport(other);
                Check(Listing(store) == tree, "and is gone after a No");
                Directory.Delete(SaveSnapshotStore.SaveRootOverride, true);
                other = SaveSnapshotStore.OpenZip(zip);
                Check(!other.OtherAccount && other.UnknownAccount, "without a save on this PC nobody knows");
                SaveSnapshotStore.DropImport(other);
            }
        }

        static string Listing(string root) { return string.Join("\n", Directory.GetFileSystemEntries(root, "*", SearchOption.AllDirectories).OrderBy(p => p, StringComparer.Ordinal).ToArray()); }
        static string LiveHash(FakeSaves f) {
            using (var sha = System.Security.Cryptography.SHA256.Create())
                return string.Join("\n", Directory.GetFiles(SaveSnapshotStore.SaveRootOverride, "*", SearchOption.AllDirectories).OrderBy(p => p, StringComparer.Ordinal).Where(p => !p.EndsWith(".vdf")).Select(p => p + Convert.ToBase64String(sha.ComputeHash(File.ReadAllBytes(p)))).ToArray());
        }
        static byte[] Edit(string record, Action<Dictionary<string, object>> change) {
            var m = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(record);
            change(m);
            return Encoding.UTF8.GetBytes(new JavaScriptSerializer().Serialize(m));
        }
        static void AddTo(ZipArchive z, string name, byte[] bytes) { using (var s = z.CreateEntry(name, CompressionLevel.NoCompression).Open()) s.Write(bytes, 0, bytes.Length); }
        // The same zip, with other bytes for some files (an empty array: without the file).
        static void Change(string zip, string to, Func<string, byte[]> swap, Action<ZipArchive> more) {
            using (var from = ZipFile.OpenRead(zip)) using (var z = ZipFile.Open(to, ZipArchiveMode.Create)) {
                foreach (var e in from.Entries) {
                    byte[] other = swap == null ? null : swap(e.FullName.Replace('\\', '/'));  // the .NET Framework writes \
                    if (other != null && other.Length == 0) continue;
                    using (var s = z.CreateEntry(e.FullName, CompressionLevel.NoCompression).Open())
                        if (other != null) s.Write(other, 0, other.Length);
                        else using (var r = e.Open()) r.CopyTo(s);
                }
                if (more != null) more(z);
            }
        }
    }
}
