using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Named saves: the library of the game's own Saves page (mod/saves/savelib.cpp), written in the same format, so both sides see and use them.
    //   <library>\sandbox.json              the mark of a library, one key
    //   <library>\slots\<name>\data         Savedata and Savedata_backup of the game, as they were
    //   <library>\slots\<name>\manifest.json  {"account", "tree": {"files": {path: {size, sha256}}, "dirs": [...]}}; "whole" is ours, the game ignores it
    //   <library>\active.txt                the name of the save in use; no file: "My current save"
    //   <library>\operation.lock            "<process id> <its start>" while one side works
    // A copy is made as slots\.stage-<32 hex> and gets its name at the end. If it is cut off, the game's page sets it aside at its next start.
    public static partial class SaveSnapshotStore {
        const string FirstName = "My current save", Mark = "NIOH3_COPY_SANDBOX_V1", NewNote = "new-save.json";
        public const int MostNamed = 64;   // the game's page shows none at all when there are more (savefiles.h, kMaxSlots)
        public const int NameLength = 48;
        internal const string CloudHint = " If Steam asks which save to use, choose the one on this PC.";

        // ---- names

        // What is wrong with a name for a named save, or null. The same rules as savelib.h, ValidSlotName.
        public static string NameProblem(string name) {
            name = name ?? "";
            if (name.Trim().Length == 0) return "Type a name.";
            if (name.Length > NameLength) return "The name is too long.";
            if (!SlotName.IsMatch(name)) return "Use only the letters a to z, numbers, spaces, - and _. Start with a letter or a number.";
            if (Regex.IsMatch(name, @"^(CON|PRN|AUX|NUL|(COM|LPT)[1-9])\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)) return "Windows does not allow this name.";
            return Taken(name) ? "There already is a save with this name." : null;
        }

        static bool Taken(string name) {
            string lib = InGameLibraryRoot(), slots = string.IsNullOrEmpty(lib) ? null : Path.Combine(lib, "slots");
            return slots != null && Directory.Exists(slots) && Directory.GetFileSystemEntries(slots).Any(e => Path.GetFileName(e).Equals(name, StringComparison.OrdinalIgnoreCase));
        }

        static void GoodName(string name) {
            string wrong = NameProblem(name);
            if (wrong != null) throw new IOException(wrong);
        }

        // The save the live one came from. It may have no named save yet (a new one that was just started).
        public static string ActiveName() {
            string lib = InGameLibraryRoot();
            try {
                string file = string.IsNullOrEmpty(lib) ? null : Path.Combine(lib, "active.txt");
                string name = file != null && File.Exists(file) && !AtomicIo.IsLink(file) ? File.ReadAllText(file, Encoding.UTF8).Trim() : "";
                return name.Length > 0 ? name : FirstName;
            } catch (IOException) { return FirstName; } catch (UnauthorizedAccessException) { return FirstName; }
        }

        static void SetActive(string name) {
            string lib = InGameLibraryRoot();
            try {
                if (string.IsNullOrEmpty(lib) || !Directory.Exists(lib) || AtomicIo.IsLink(lib)) return;
                string file = Path.Combine(lib, "active.txt");
                if (!File.Exists(file) || !AtomicIo.IsLink(file)) File.WriteAllText(file, name, new UTF8Encoding(false));
            } catch (IOException) { } catch (UnauthorizedAccessException) { }  // only a mark in the list
        }

        // The name the current save gets when a new one is started.
        public static string KeptName() {
            string name = ActiveName();
            if (!SlotName.IsMatch(name)) name = FirstName;
            if (NameProblem(name) == null) return name;
            string time = DateTime.Now.ToString("yyyy-MM-dd HHmm", CultureInfo.InvariantCulture);
            for (int n = 1; ; n++) {
                string end = " " + time + (n == 1 ? "" : "-" + n);
                string full = name.Substring(0, Math.Min(name.Length, NameLength - end.Length)).TrimEnd() + end;
                if (!Taken(full)) return full;
            }
        }

        // ---- what a click does

        public static SnapshotOutcome KeepAs(string name) {
            Closed();
            GoodName(name);
            string root = LiveRoot(), account = Identity(root);
            InLibrary(lib => AddNamed(lib, name, root, account));
            return new SnapshotOutcome { Message = "Your current save is kept as \"" + name + "\"." };
        }

        // The current save becomes a named one. Then its characters leave the save folder; the settings stay.
        public static SnapshotOutcome StartNew(string name) {
            Closed();
            GoodName(name);
            string root = LiveRoot(), account = Identity(root), kept = KeptName();
            if (kept.Equals(name, StringComparison.OrdinalIgnoreCase)) throw new IOException("Your current save gets this name. Choose another one for the new save.");
            var parts = new List<SavePart>();
            foreach (string of in new[] { root, root + "_backup" }) {  // the game keeps its own copies in the second one
                string folder = Path.Combine(of, account);
                if (!Directory.Exists(folder)) continue;
                NoLinks(of);
                foreach (string dir in Directory.GetDirectories(folder))
                    if (GameSaveFolder.IsMatch(Path.GetFileName(dir)) && !Path.GetFileName(dir).StartsWith("SYSTEM", StringComparison.OrdinalIgnoreCase)) parts.Add(new SavePart { To = dir });
            }
            var heads = parts.Select(p => HeadOf(p.To)).Where(h => h != null).Distinct().ToArray();
            string made = null;
            try {
                // The named copy is the backup here: of everything that goes, compared with it.
                Swap(parts, root, "The new save was not started: ", delegate {
                    InLibrary(lib => AddNamed(lib, kept, root, account));
                    made = kept;
                });
            } catch (Exception error) {
                var swap = error as SwapError;
                if (made != null && (swap == null || swap.Undone)) try { InLibrary(lib => Drop(lib, made)); } catch (IOException) { } catch (UnauthorizedAccessException) { }
                throw;
            }
            SetActive(name);
            try {
                File.WriteAllText(Path.Combine(InGameLibraryRoot(), NewNote), new JavaScriptSerializer().Serialize(new Dictionary<string, object> { { "name", name }, { "kept", kept }, { "heads", heads } }), new UTF8Encoding(false));
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return new SnapshotOutcome { Message = "\"" + name + "\" is ready: start Nioh 3 and make a new character. The save from before is kept as \"" + kept + "\"." };
        }

        public static SnapshotOutcome RenameNamed(InGameLibrarySlot slot, string name) {
            Closed();
            GoodName(name);
            InLibrary(lib => {
                string dir = NotInUse(lib, slot);
                CheckSlot(slot, dir);
                Step("publish", dir);
                MovePart(dir, Path.Combine(lib, "slots", name));
            });
            return new SnapshotOutcome { Message = "Renamed \"" + slot.Name + "\" to \"" + name + "\"." };
        }

        public static SnapshotOutcome DeleteNamed(InGameLibrarySlot slot) {
            Closed();
            InLibrary(lib => {
                NotInUse(lib, slot);
                Drop(lib, slot.Name);
            });
            return new SnapshotOutcome { Message = "Deleted the named save \"" + slot.Name + "\"." };
        }

        // ---- Steam Cloud

        // Steam Cloud has put the save back that "Start a new save" took away: its name, or null.
        public static string PutBackByCloud() {
            string lib = InGameLibraryRoot(), root = DefaultSaveRoot();
            try {
                string note = string.IsNullOrEmpty(lib) ? null : Path.Combine(lib, NewNote);
                if (note == null || !File.Exists(note) || AtomicIo.IsLink(note) || string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
                var was = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(note, Encoding.UTF8)) as Dictionary<string, object>;
                if (was == null || !Str(was, "name", "").Equals(ActiveName(), StringComparison.Ordinal) || !was.ContainsKey("heads")) return null;
                var heads = was["heads"] as System.Collections.IEnumerable;
                var old = new HashSet<string>(heads == null ? new string[0] : heads.Cast<object>().Select(h => h as string));
                return Directory.GetDirectories(root).SelectMany(Directory.GetDirectories).Any(d => old.Contains(HeadOf(d))) ? Str(was, "kept", "") : null;
            } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; } catch (ArgumentException) { return null; } catch (InvalidOperationException) { return null; }
        }

        static void ForgetNew() {
            string lib = InGameLibraryRoot();
            try { if (!string.IsNullOrEmpty(lib) && Directory.Exists(lib)) File.Delete(Path.Combine(lib, NewNote)); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        // The start of the character save in this folder: its time and its own keys are in there.
        static string HeadOf(string dir) {
            string file = Path.Combine(dir, "SAVEDATA.BIN");
            if (!Path.GetFileName(dir).StartsWith("SAVEDATA", StringComparison.OrdinalIgnoreCase) || !File.Exists(file)) return null;
            var head = new byte[SaveFile.Head];
            int n = 0;
            using (var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                for (int got; n < head.Length && (got = f.Read(head, n, head.Length - n)) > 0; n += got) { }
            using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(head, 0, n)).Replace("-", "");
        }

        // "Continue" loads the save with the newest time. Is that one the switch did not bring?
        static string ContinueHint(string copy) {
            try {
                string root = DefaultSaveRoot();
                var brought = Directory.GetDirectories(copy).SelectMany(Directory.GetDirectories).Select(Path.GetFileName).ToList();
                string newest = Directory.GetDirectories(root).SelectMany(Directory.GetDirectories).Where(d => Path.GetFileName(d).StartsWith("SAVEDATA", StringComparison.OrdinalIgnoreCase))
                    .Select(d => new { Name = Path.GetFileName(d), At = Played(d, DateTime.MinValue) }).OrderByDescending(d => d.At).Select(d => d.At > DateTime.MinValue ? d.Name : null).FirstOrDefault();
                if (newest == null || brought.Contains(newest, StringComparer.OrdinalIgnoreCase)) return "";
                string mine = brought.FirstOrDefault(b => b.StartsWith("SAVEDATA", StringComparison.OrdinalIgnoreCase));
                return mine == null ? "" : " In the game choose Load Game and " + SaveSlotRow.NameOf(mine) + ": Continue would load " + SaveSlotRow.NameOf(newest) + ", which is newer.";
            } catch (IOException) { return ""; } catch (UnauthorizedAccessException) { return ""; }
        }

        // ---- accounts

        static readonly Regex AccountFolder = new Regex(@"^[0-9]{17}\z", RegexOptions.CultureInvariant);
        static List<string> AccountsIn(string savedata) {
            return string.IsNullOrEmpty(savedata) || !Directory.Exists(savedata) ? new List<string>()
                : Directory.GetDirectories(savedata).Select(Path.GetFileName).Where(n => AccountFolder.IsMatch(n)).OrderBy(n => n, StringComparer.Ordinal).ToList();
        }

        // The account of a copy when it is none of this PC's; null: it fits, or there is no save here to compare with.
        public static string OtherAccount(string savedata) { return OtherAccount(AccountsIn(savedata)); }
        static string OtherAccount(List<string> theirs) {
            var mine = AccountsIn(DefaultSaveRoot());
            return mine.Count == 0 || theirs.Count == 0 || theirs.Any(mine.Contains) ? null : theirs[0];
        }

        // What the game's page asks of a save before it takes it (savelib.cpp, Identity). Returns the account.
        static string Identity(string root) {
            if (!Directory.Exists(root)) throw new IOException("There is no Nioh 3 save yet. Play once and save, then try again.");
            var all = Directory.GetDirectories(root).Select(Path.GetFileName).ToList();
            var ids = AccountsIn(root);
            if (ids.Count > 1) throw new IOException("There are saves of " + ids.Count + " Steam accounts on this PC. A named save holds only one. Make a backup instead: it holds all of them.");
            if (ids.Count == 0) throw new IOException("There is no Nioh 3 save yet. Play once and save, then try again.");
            if (all.Count > 1) throw new IOException("There is a folder in the save folder that is not from the game (" + all.First(n => n != ids[0]) + "). Move it away, or make a backup instead.");
            foreach (string file in new[] { "SAVEDATA00/SAVEDATA.BIN", "SAVEDATA00/BACKUP.BIN", "SYSTEMSAVEDATA00/SAVEDATA.BIN" }) {
                string path = Path.Combine(root, ids[0], ForgePath.Native(file));
                if (!File.Exists(path) || new FileInfo(path).Length == 0)
                    throw new IOException("Your save is missing " + file + ", so the game could not use a named copy of it. Load your character once and save, or make a backup instead.");
            }
            return ids[0];
        }

        // ---- the library

        static void Closed() { if (LiveBridge.IsGameRunning()) throw new IOException("Close Nioh 3 first. Nothing was changed."); }

        // Runs work on the library, under its lock. Without a library: on a new one, which gets its place only when the work is done. The
        // game makes its first own copy only while there is no library, so an empty one is never left there.
        static void InLibrary(Action<string> work) {
            string lib = InGameLibraryRoot();
            if (string.IsNullOrEmpty(lib)) throw new IOException("The Nioh 3 save folder was not found. Start the game once, then try again.");
            lib = Path.GetFullPath(lib);
            if (Directory.Exists(lib) && !AtomicIo.IsLink(lib) && Directory.GetFileSystemEntries(lib).Length > 0) {
                CheckLibrary(lib);
                using (new LibraryLock(lib)) work(lib);
                return;
            }
            if (Directory.Exists(lib) && AtomicIo.IsLink(lib)) throw new IOException("The folder of the named saves is a link (" + lib + "). Nothing was changed.");
            string made = lib + ".bootstrap-" + Guid.NewGuid().ToString("N");
            try {
                foreach (string d in new[] { "current", "slots", "transactions" }) Directory.CreateDirectory(Path.Combine(made, d));
                File.WriteAllText(Path.Combine(made, "sandbox.json"), "{\"format\": \"" + Mark + "\"}", new UTF8Encoding(false));
                work(made);
                Step("publish", lib);
                if (Directory.Exists(lib)) Directory.Delete(lib);  // an empty one; with something in it this fails
                MovePart(made, lib);
            } finally { Clear(made); }
        }

        static void CheckLibrary(string lib) {
            string mark = Path.Combine(lib, "sandbox.json");
            bool ours = false;
            try {
                var d = File.Exists(mark) ? new JavaScriptSerializer().DeserializeObject(File.ReadAllText(mark, Encoding.UTF8)) as Dictionary<string, object> : null;
                ours = d != null && d.Count == 1 && Str(d, "format", "") == Mark && Directory.Exists(Path.Combine(lib, "slots"));
            } catch (ArgumentException) { } catch (InvalidOperationException) { }
            if (!ours) throw new IOException("The folder of the named saves is not one the game can use (" + lib + "). Nothing was changed.");
            NoLinks(lib);  // the game refuses all of it then
            if (File.Exists(Path.Combine(lib, "pending.json"))) throw new IOException("A switch of the save in the game was not finished. Nothing was changed.");
        }

        static void AddNamed(string lib, string name, string root, string account) {
            string slots = Path.Combine(lib, "slots"), target = Path.Combine(slots, name), stage = Path.Combine(slots, ".stage-" + Guid.NewGuid().ToString("N")), data = Path.Combine(stage, "data");
            if (Directory.GetDirectories(slots).Count(IsWholeSlot) >= MostNamed) throw new IOException("There are " + MostNamed + " named saves already, more the game cannot show. Delete one first.");
            var roots = new[] { root, root + "_backup" }.Where(Directory.Exists).ToArray();
            foreach (string r in roots) NoLinks(r);
            MustFit(roots.Sum(r => SizeOf(r)), lib);
            try {
                Directory.CreateDirectory(data);
                foreach (string r in roots) {
                    string to = Path.Combine(data, r == root ? "Savedata" : "Savedata_backup");
                    int count = 0;
                    long bytes = 0;
                    Step("copy", to);
                    CopyTree(r, to, ref count, ref bytes);
                    if (!SameTree(r, to)) throw new IOException("Your save changed while it was copied. Nothing was changed. Try again.");
                }
                var dirs = new List<string>();
                FoldersIn(data, "", dirs);
                var tree = new Dictionary<string, object> { { "files", RecordOf(data) }, { "dirs", dirs.OrderBy(d => d, StringComparer.Ordinal).ToArray() } };
                File.WriteAllText(Path.Combine(stage, SlotRecord), new JavaScriptSerializer().Serialize(new Dictionary<string, object> { { "account", account }, { "tree", tree }, { "whole", true } }), new UTF8Encoding(false));
                CheckSlot(new InGameLibrarySlot { Name = name, DataPath = data }, stage);
                Step("publish", target);
                Closed();
                if (There(target)) throw new IOException("There already is a save with this name.");
                MovePart(stage, target);
            } finally { Clear(stage); }
        }

        static void FoldersIn(string dir, string rel, List<string> found) {
            foreach (string sub in Directory.GetDirectories(dir)) {
                found.Add(rel + Path.GetFileName(sub));
                FoldersIn(sub, rel + Path.GetFileName(sub) + "/", found);
            }
        }

        // Our own copies hold the whole save folder; one the game made may be a single character.
        static bool IsWholeFolder(string slotDir) {
            try {
                var record = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(Path.Combine(slotDir, SlotRecord), Encoding.UTF8)) as Dictionary<string, object>;
                return record != null && record.ContainsKey("whole") && true.Equals(record["whole"]);
            } catch (IOException) { return false; } catch (UnauthorizedAccessException) { return false; } catch (ArgumentException) { return false; } catch (InvalidOperationException) { return false; }
        }

        // The folder of a named save that may be changed.
        static string NotInUse(string lib, InGameLibrarySlot slot) {
            if (slot == null || !SlotName.IsMatch(slot.Name ?? "")) throw new IOException("Choose a named save.");
            string dir = Path.Combine(lib, "slots", slot.Name);
            if (!Directory.Exists(dir) || !IsWholeSlot(dir)) throw new IOException("The named save \"" + slot.Name + "\" is no longer there.");
            if (ActiveName().Equals(slot.Name, StringComparison.OrdinalIgnoreCase)) throw new IOException("\"" + slot.Name + "\" is in use. Switch to another save first.");
            return dir;
        }

        // Out of the list in one step, then off the disk.
        static void Drop(string lib, string name) {
            string dir = Path.Combine(lib, "slots", name), gone = Path.Combine(lib, "slots", ".stage-" + Guid.NewGuid().ToString("N"));
            Step("publish", dir);
            MovePart(dir, gone);
            Clear(gone);
        }

        // <library>\operation.lock, as the game's page takes it (savelib.cpp, Lock): written beside it, renamed without replacing.
        sealed class LibraryLock : IDisposable {
            readonly string path, mine;
            public LibraryLock(string lib) {
                path = Path.Combine(lib, "operation.lock");
                using (var me = Process.GetCurrentProcess()) mine = me.Id + " " + me.StartTime.ToFileTimeUtc();
                string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try {
                    File.WriteAllText(temp, mine, new UTF8Encoding(false));
                    for (int i = 0; ; i++) {
                        try { File.Move(temp, path); return; }
                        catch (IOException) {
                            if (File.Exists(path) && !(i == 0 && Gone())) throw new IOException("Another program works on the named saves right now. Nothing was changed. Try again in a moment.");
                            if (i == 9) throw;
                            if (File.Exists(path)) File.Delete(path);
                            else System.Threading.Thread.Sleep(50);
                        }
                    }
                } finally { if (File.Exists(temp)) File.Delete(temp); }
            }

            // A crash leaves the lock behind. The game is closed when we come here, so only another Mod Forge can hold it.
            bool Gone() {
                string text;
                try { text = File.ReadAllText(path); } catch (IOException) { return false; } catch (UnauthorizedAccessException) { return false; }
                var m = Regex.Match(text, @"^([0-9]{1,10})(?: ([0-9]{1,19}))?\z");
                int pid;
                if (!m.Success || !int.TryParse(m.Groups[1].Value, out pid)) return false;
                try {
                    using (var p = Process.GetProcessById(pid)) using (var me = Process.GetCurrentProcess()) {
                        if (!ForgePath.Windows) return p.ProcessName != me.ProcessName;  // the game's numbers are those of its own Windows, not of this system
                        return m.Groups[2].Success && p.StartTime.ToFileTimeUtc().ToString(CultureInfo.InvariantCulture) != m.Groups[2].Value;
                    }
                } catch (ArgumentException) { return true; } catch (InvalidOperationException) { return true; } catch (System.ComponentModel.Win32Exception) { return false; }
            }

            public void Dispose() {
                try { if (File.Exists(path) && File.ReadAllText(path) == mine) File.Delete(path); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
        }
    }
}
