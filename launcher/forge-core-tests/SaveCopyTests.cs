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
    }
}
