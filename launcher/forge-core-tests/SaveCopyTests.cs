using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

namespace Shrine {
    static partial class Verify {
        // The save folder, the backups and the in-game Save Manager's library, all made up.
        sealed class FakeSaves : IDisposable {
            const string Slot = "76561190000000000/SAVEDATA00/";
            readonly string dir, save = SaveSnapshotStore.SaveRootOverride, store = SaveSnapshotStore.StoreRootOverride, library = SaveSnapshotStore.LibraryRootOverride;
            readonly Func<bool> runs = LiveBridge.GameRunningOverride;
            public FakeSaves(string temp, string name) {
                dir = Path.Combine(temp, name);
                SaveSnapshotStore.SaveRootOverride = Path.Combine(dir, "Savedata");
                SaveSnapshotStore.StoreRootOverride = Path.Combine(dir, "Backups");
                SaveSnapshotStore.LibraryRootOverride = Path.Combine(dir, "Library");
                LiveBridge.GameRunningOverride = () => false;
            }
            public void Dispose() {
                SaveSnapshotStore.SaveRootOverride = save;
                SaveSnapshotStore.StoreRootOverride = store;
                SaveSnapshotStore.LibraryRootOverride = library;
                LiveBridge.GameRunningOverride = runs;
            }

            static string Name(string root, string file) { return Path.Combine(root, (Slot + file).Replace('/', Path.DirectorySeparatorChar)); }
            static void Write(string path, string text) { Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllText(path, text); }
            public string Live { get { return File.ReadAllText(Name(SaveSnapshotStore.SaveRootOverride, "SAVEDATA.BIN")); } }
            public void Play(string text) { foreach (string f in new[] { "SAVEDATA.BIN", "BACKUP.BIN" }) Write(Name(SaveSnapshotStore.SaveRootOverride, f), text); }

            // A slot as the game writes it (mod/saves/savelib.cpp, Backup). Without a record it is one that was cut off.
            public string Copy(string slot, string text, bool record) {
                string at = Path.Combine(SaveSnapshotStore.LibraryRootOverride, "slots", slot), data = Path.Combine(at, "data", "Savedata");
                foreach (string f in new[] { "SAVEDATA.BIN", "BACKUP.BIN" }) Write(Name(data, f), text);
                string hash;
                using (var sha = SHA256.Create()) hash = BitConverter.ToString(sha.ComputeHash(File.ReadAllBytes(Name(data, "SAVEDATA.BIN")))).Replace("-", "").ToLowerInvariant();
                Func<string, string> entry = f => "\"Savedata/" + Slot + f + "\": {\"size\": " + text.Length + ", \"sha256\": \"" + hash + "\"}";
                if (record) File.WriteAllText(Path.Combine(at, "manifest.json"), "{\"account\": \"76561190000000000\", \"tree\": {\"files\": {" + entry("BACKUP.BIN") + ", " + entry("SAVEDATA.BIN") + "}, \"dirs\": [\"Savedata\"]}}");
                return data;
            }
            public string At(string rel) { return Path.Combine(SaveSnapshotStore.SaveRootOverride, rel.Replace('/', Path.DirectorySeparatorChar)); }
            public void Put(string rel, string text) { Write(At(rel), text); }
            // Everything in the save folder, "name=text" each.
            public string All { get { return Text(SaveSnapshotStore.SaveRootOverride); } }
            public static string Text(string root) {
                return string.Join(" ", Directory.GetFiles(root, "*", SearchOption.AllDirectories).Select(p => p.Substring(root.Length + 1).Replace('\\', '/').Replace("7656119000000000", "") + "=" + File.ReadAllText(p)).OrderBy(t => t, StringComparer.Ordinal).ToArray());
            }
            // What is beside the save folder: a restore leaves nothing of its own there.
            public string Beside { get { return string.Join(" ", Directory.GetFileSystemEntries(dir).Select(Path.GetFileName).OrderBy(t => t, StringComparer.Ordinal).ToArray()); } }
            public string FileIn(string data, string file) { return Name(data, file); }
        }

        // A copy that is not whole never goes over the real save.
        static void SaveCopyTests(string temp) {
            using (var f = new FakeSaves(temp, "save-copies")) {
                f.Play("live");
                f.Copy("Archer", "archer", true);
                string half = f.Copy(".stage-0123456789abcdef", "half", false);
                f.Copy("Cut off", "half", false);
                Func<string, InGameLibrarySlot> made = name => new InGameLibrarySlot { Name = name, DataPath = Path.Combine(SaveSnapshotStore.LibraryRootOverride, "slots", name, "data") };
                Check(SaveSnapshotStore.ListInGameLibrarySlots().Select(s => s.Name).SequenceEqual(new[] { "Archer" }), "a half copy of the in-game Save Manager is not listed");
                foreach (string name in new[] { ".stage-0123456789abcdef", "Cut off" })
                    Check(ErrorOf(() => SaveSnapshotStore.RestoreInGameLibrarySlot(made(name))) != null && f.Live == "live" && SaveSnapshotStore.List().Count == 0, "and is refused when it is asked for: " + name);
                File.WriteAllText(Path.Combine(Path.GetDirectoryName(Path.GetDirectoryName(half)), "manifest.json"), "{}");
                Check(SaveSnapshotStore.ListInGameLibrarySlots().Count == 1 && ErrorOf(() => SaveSnapshotStore.RestoreInGameLibrarySlot(made(".stage-0123456789abcdef"))) != null, "also with a record beside it");

                var archer = SaveSnapshotStore.ListInGameLibrarySlots()[0];
                SaveSnapshotStore.RestoreInGameLibrarySlot(archer);
                Check(f.Live == "archer" && SaveSnapshotStore.List().Count == 1, "a whole copy is restored, after a backup");
                Check(SaveSnapshotStore.ListInGameLibrarySlots()[0].IsActive, "and is the active slot, also the first time");

                f.Play("live");
                Action<string, Action<string>> broken = delegate(string what, Action<string> harm) {
                    string data = f.Copy("Archer", "archer", true);
                    harm(data);
                    string error = ErrorOf(() => SaveSnapshotStore.RestoreInGameLibrarySlot(archer));
                    Check(error != null && error.Contains("do not match its record") && f.Live == "live", "a slot with " + what + " is refused: " + error);
                };
                broken("a file missing", data => File.Delete(f.FileIn(data, "BACKUP.BIN")));
                broken("a shorter file", data => File.WriteAllText(f.FileIn(data, "SAVEDATA.BIN"), "arc"));
                broken("other bytes of the same length", data => File.WriteAllText(f.FileIn(data, "SAVEDATA.BIN"), "ARCHER"));
                broken("a file more", data => File.WriteAllText(f.FileIn(data, "SAVEDATA.NEW"), "x"));
                broken("a broken record", data => File.WriteAllText(Path.Combine(Path.GetDirectoryName(Path.GetDirectoryName(data)), "manifest.json"), "{\"tree\""));

                var mine = SaveSnapshotStore.Create("Mine").Snapshot;
                int copies = SaveSnapshotStore.List().Count;
                f.Play("later");
                string one = f.FileIn(Path.Combine(mine.FolderPath, "Savedata"), "BACKUP.BIN");
                File.WriteAllText(one, "l");
                Check((ErrorOf(() => SaveSnapshotStore.Restore(mine)) ?? "").Contains("do not match its record") && f.Live == "later" && SaveSnapshotStore.List().Count == copies, "a backup with a cut file is refused, nothing changes");
                File.Delete(one);
                Check(ErrorOf(() => SaveSnapshotStore.Restore(mine)) != null && f.Live == "later", "and one with a file missing");
                File.WriteAllText(one, "live");
                SaveSnapshotStore.Restore(mine);
                Check(f.Live == "live", "a whole one is restored");
                File.Delete(Path.Combine(mine.FolderPath, "snapshot.json"));
                Check(SaveSnapshotStore.List().All(s => s.Id != mine.Id), "a backup that was cut off has no record and is not listed");
            }
        }

        // After a restore the save is the backup and nothing else; what is not of it stays, and a failure changes nothing.
        static void SaveRestoreTests(string temp) {
            using (var f = new FakeSaves(temp, "save-restore")) {
                const string A = "76561190000000000/", B = "76561190000000001/";
                f.Play("old");
                f.Put(A + "SYSTEMSAVEDATA00/SYSTEMSAVEDATA.BIN", "old");
                var old = SaveSnapshotStore.Create("Old").Snapshot;
                string before = f.All;

                f.Play("new");
                f.Put(A + "SAVEDATA00/EXTRA.BIN", "new");
                f.Put(A + "SAVEDATA01/SAVEDATA.BIN", "new");
                f.Put(A + "RECENT_BACKUP_00/SAVEDATA.BIN", "new");
                f.Put(A + "notes/mine.txt", "keep");
                f.Put(A + "mine.txt", "keep");
                f.Put(B + "SAVEDATA00/SAVEDATA.BIN", "keep");
                f.Put("other.txt", "keep");
                string now = f.All, kept = " 0/mine.txt=keep 0/notes/mine.txt=keep 1/SAVEDATA00/SAVEDATA.BIN=keep other.txt=keep";
                Func<string, string> sorted = text => string.Join(" ", text.Split(' ').OrderBy(t => t, StringComparer.Ordinal).ToArray());

                try {
                    foreach (int at in new[] { 1, 2, 3, 4 }) {
                        int n = 0;
                        SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "swap" && ++n == at) throw new IOException("disk gone"); };
                        string error = ErrorOf(() => SaveSnapshotStore.Restore(old)) ?? "";
                        Check(n == at && error.Contains("disk gone") && error.Contains("as it was before") && f.All == now && f.Beside == "Backups Savedata", "a restore that stops at folder " + at + " puts the save back: " + error);
                    }
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "check") File.WriteAllText(Path.Combine(path, A.TrimEnd('/'), "SAVEDATA00", "BACKUP.BIN"), "bad"); };
                    Check((ErrorOf(() => SaveSnapshotStore.Restore(old)) ?? "").Contains("as it was before") && f.All == now, "also when the new files are not right at the end");
                    int copies = SaveSnapshotStore.List().Count;
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "backup") File.WriteAllText(f.FileIn(path, "SAVEDATA.BIN"), "bad"); };
                    Check((ErrorOf(() => SaveSnapshotStore.Restore(old)) ?? "").Contains("backup of your save is not complete") && f.All == now && SaveSnapshotStore.List().Count == copies, "without a good backup nothing is changed, and the bad one is not kept");
                } finally { SaveSnapshotStore.BeforeStep = null; }

                SaveSnapshotStore.Restore(old);
                Check(f.All == sorted(before + kept), "the save is exactly the backup; another account and unknown files stay: " + f.All);
                Check(f.Beside == "Backups Savedata" && SaveSnapshotStore.List().Any(s => FakeSaves.Text(Path.Combine(s.FolderPath, "Savedata")) == now), "the save from before is in a backup, complete");

                f.Copy("Archer", "archer", true);
                f.Put(A + "SAVEDATA00/EXTRA.BIN", "new");
                f.Put(A + "SAVEDATA01/SAVEDATA.BIN", "other");
                SaveSnapshotStore.RestoreInGameLibrarySlot(SaveSnapshotStore.ListInGameLibrarySlots()[0]);
                Check(f.All == sorted("0/SAVEDATA00/BACKUP.BIN=archer 0/SAVEDATA00/SAVEDATA.BIN=archer 0/SAVEDATA01/SAVEDATA.BIN=other 0/SYSTEMSAVEDATA00/SYSTEMSAVEDATA.BIN=old" + kept), "a slot of the game replaces only the folders it has: " + f.All);
            }
        }

        static void SaveExportTests(string temp) {
            using (var f = new FakeSaves(temp, "save-export")) {
                f.Play("one");
                var snap = SaveSnapshotStore.Create("One").Snapshot;
                string dir = Path.Combine(temp, "save-export-to"), zip = Path.Combine(dir, "my.zip");
                Directory.CreateDirectory(dir);
                File.WriteAllText(zip, "the old export");
                Func<bool> same = () => File.ReadAllText(zip) == "the old export" && Directory.GetFiles(dir).Length == 1;
                using (new FileStream(f.FileIn(Path.Combine(snap.FolderPath, "Savedata"), "SAVEDATA.BIN"), FileMode.Open, FileAccess.ReadWrite, FileShare.None))
                    Check(ErrorOf(() => SaveSnapshotStore.ExportZip(snap, zip)) != null && same(), "an export that fails leaves the old one");
                try {
                    SaveSnapshotStore.BeforeStep = (step, path) => { if (step == "zip") using (var z = System.IO.Compression.ZipFile.Open(path, System.IO.Compression.ZipArchiveMode.Update)) z.Entries[0].Delete(); };
                    Check(ErrorOf(() => SaveSnapshotStore.ExportZip(snap, zip)) != null && same(), "and one that is not complete");
                } finally { SaveSnapshotStore.BeforeStep = null; }
                Check(ErrorOf(() => SaveSnapshotStore.ExportZip(snap, Path.Combine(snap.FolderPath, "x.zip"))) != null, "a backup is not exported into itself");
                SaveSnapshotStore.ExportZip(snap, zip);
                using (var z = System.IO.Compression.ZipFile.OpenRead(zip)) Check(z.Entries.Count(e => e.Length > 0) == 3 && Directory.GetFiles(dir).Length == 1, "a good one takes its place");
            }
        }
    }
}
