using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class SaveSnapshot {
        public string Id;
        public string Label;
        public string CreatedUtc;
        public int FileCount;
        public long TotalBytes;
        public string FolderPath;
    }

    public sealed class LiveSaveSlotInfo {
        public string SteamId;
        public string SlotName;
        public int FileCount;
        public long TotalBytes;
        public DateTime LastWriteLocal;
        public string FolderPath;
        public bool IsSystemOrAuto;
    }

    public sealed class LiveSavesSummary {
        public string SaveRoot;
        public bool Exists;
        public int TotalFiles;
        public long TotalBytes;
        public List<LiveSaveSlotInfo> Slots = new List<LiveSaveSlotInfo>();
    }

    public sealed class InGameLibrarySlot {
        public string Name;
        public bool IsActive;
        public int FileCount;
        public long TotalBytes;
        public DateTime LastWriteLocal;
        public string DataPath;
    }

    public sealed class SnapshotOutcome {
        public SaveSnapshot Snapshot;
        public bool SizeDropWarning;
        public string Message;
    }

    public static class SaveSnapshotStore {
        public static string SaveRootOverride;
        public static string StoreRootOverride;
        public static string LibraryRootOverride;

        internal static Action<string, string> BeforeStep;  // tests: called before a step ("backup", "swap", "check", "zip") with its path
        public static string GameFolder;   // the chosen game folder: on Linux the saves are in the Proton prefix that belongs to it

        // Full paths; null when there is no such folder (Linux: the game has not been started yet).
        public static string DefaultSaveRoot() {
            return !string.IsNullOrEmpty(SaveRootOverride) ? SaveRootOverride : ForgePlatform.Places.SaveRoot(GameFolder);
        }

        public static string SnapshotRoot() {
            return !string.IsNullOrEmpty(StoreRootOverride) ? StoreRootOverride : ForgePlatform.Places.Snapshots;
        }

        public static string InGameLibraryRoot() {
            return !string.IsNullOrEmpty(LibraryRootOverride) ? LibraryRootOverride : ForgePlatform.Places.SaveLibrary(GameFolder);
        }

        // The save folder to write to.
        static string SaveRootOrStop() {
            string root = DefaultSaveRoot();
            if (string.IsNullOrEmpty(root)) throw new IOException("The Nioh 3 save folder was not found. Start the game once, then try again.");
            return root;
        }

        public static LiveSavesSummary InspectLiveSaves() {
            string root = DefaultSaveRoot();
            var summary = new LiveSavesSummary {
                SaveRoot = root,
                Exists = !string.IsNullOrEmpty(root) && Directory.Exists(root) && !AtomicIo.IsLink(root)
            };
            if (!summary.Exists) return summary;
            try {
                foreach (string acctDir in Directory.EnumerateDirectories(root).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)) {
                    if (AtomicIo.IsLink(acctDir)) continue;
                    string acctName = Path.GetFileName(acctDir);
                    var subDirs = Directory.EnumerateDirectories(acctDir).OrderBy(d => d, StringComparer.OrdinalIgnoreCase).ToList();
                    if (subDirs.Count == 0) {
                        // Flat save folder layout (e.g. test fixtures)
                        int fc = 0; long tb = 0; DateTime latest = DateTime.MinValue;
                        MeasureTree(acctDir, ref fc, ref tb, ref latest);
                        if (fc > 0) {
                            summary.TotalFiles += fc;
                            summary.TotalBytes += tb;
                            summary.Slots.Add(new LiveSaveSlotInfo {
                                SteamId = acctName,
                                SlotName = acctName,
                                FileCount = fc,
                                TotalBytes = tb,
                                LastWriteLocal = latest,
                                FolderPath = acctDir,
                                IsSystemOrAuto = false
                            });
                        }
                        continue;
                    }
                    foreach (string slotDir in subDirs) {
                        if (AtomicIo.IsLink(slotDir)) continue;
                        string slotName = Path.GetFileName(slotDir);
                        int fc = 0; long tb = 0; DateTime latest = DateTime.MinValue;
                        MeasureTree(slotDir, ref fc, ref tb, ref latest);
                        if (fc == 0) continue;
                        summary.TotalFiles += fc;
                        summary.TotalBytes += tb;
                        bool sys = slotName.StartsWith("SYSTEM", StringComparison.OrdinalIgnoreCase)
                            || slotName.StartsWith("RECENT_BACKUP", StringComparison.OrdinalIgnoreCase);
                        summary.Slots.Add(new LiveSaveSlotInfo {
                            SteamId = acctName,
                            SlotName = slotName,
                            FileCount = fc,
                            TotalBytes = tb,
                            LastWriteLocal = latest,
                            FolderPath = slotDir,
                            IsSystemOrAuto = sys
                        });
                    }
                }
            } catch { }
            return summary;
        }

        // The game writes a slot as ".stage-..." and gives it its name at the end, with its record in it. It knows no other names
        // (mod/saves/savelib.h, ValidSlotName), so anything else in the folder is a copy that was cut off.
        static readonly Regex SlotName = new Regex("^[A-Za-z0-9]([A-Za-z0-9 _-]{0,46}[A-Za-z0-9_-])?$", RegexOptions.CultureInvariant);
        const string SlotRecord = "manifest.json";
        static bool IsWholeSlot(string dir) {
            string record = Path.Combine(dir, SlotRecord);
            return SlotName.IsMatch(Path.GetFileName(dir)) && !AtomicIo.IsLink(dir) && File.Exists(record) && !AtomicIo.IsLink(record);
        }

        const string NotWhole = " is not complete: its files do not match its record. It was not restored, and your save is unchanged.";

        // Every file of a slot has to be the one in its record, and no other one may be there.
        static void CheckSlot(InGameLibrarySlot slot, string dir) {
            bool same = false;
            try {
                var record = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(Path.Combine(dir, SlotRecord), Encoding.UTF8)) as Dictionary<string, object>;
                var tree = record == null || !record.ContainsKey("tree") ? null : record["tree"] as Dictionary<string, object>;
                var files = tree == null || !tree.ContainsKey("files") ? null : tree["files"] as Dictionary<string, object>;
                var there = new List<string>();
                if (files != null) FilesIn(slot.DataPath, "", there);
                same = files != null && files.Count > 0 && there.Count == files.Count && there.All(rel => IsFile(Path.Combine(slot.DataPath, ForgePath.Native(rel)), files.ContainsKey(rel) ? files[rel] as Dictionary<string, object> : null));
            } catch (ArgumentException) { } catch (InvalidOperationException) { } catch (IOException) { } catch (UnauthorizedAccessException) { }
            if (!same) throw new IOException("The save slot \"" + slot.Name + "\"" + NotWhole);
        }

        static void FilesIn(string dir, string rel, List<string> found) {
            foreach (string file in Directory.GetFiles(dir)) if (!AtomicIo.IsLink(file)) found.Add(rel + Path.GetFileName(file));
            foreach (string sub in Directory.GetDirectories(dir)) if (!AtomicIo.IsLink(sub)) FilesIn(sub, rel + Path.GetFileName(sub) + "/", found);
        }

        static bool IsFile(string path, Dictionary<string, object> record) {
            if (record == null || new FileInfo(path).Length != Num(record, "size")) return false;
            using (var sha = SHA256.Create())
            using (var file = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").Equals(Str(record, "sha256", ""), StringComparison.OrdinalIgnoreCase);
        }

        public static List<InGameLibrarySlot> ListInGameLibrarySlots() {
            var list = new List<InGameLibrarySlot>();
            string lib = InGameLibraryRoot();
            if (string.IsNullOrEmpty(lib)) return list;
            string slotsDir = Path.Combine(lib, "slots");
            if (!Directory.Exists(slotsDir) || AtomicIo.IsLink(slotsDir)) return list;
            string active = "";
            try {
                string actFile = Path.Combine(lib, "active.txt");
                if (File.Exists(actFile) && !AtomicIo.IsLink(actFile))
                    active = File.ReadAllText(actFile, Encoding.UTF8).Trim();
            } catch { }
            try {
                foreach (string dir in Directory.EnumerateDirectories(slotsDir).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)) {
                    if (!IsWholeSlot(dir)) continue;
                    string name = Path.GetFileName(dir);
                    string dataDir = Path.Combine(dir, "data");
                    if (!Directory.Exists(dataDir) || AtomicIo.IsLink(dataDir)) continue;
                    int fc = 0; long tb = 0; DateTime latest = DateTime.MinValue;
                    MeasureTree(dataDir, ref fc, ref tb, ref latest);
                    if (fc == 0) continue;
                    list.Add(new InGameLibrarySlot {
                        Name = name,
                        IsActive = !string.IsNullOrEmpty(active) && string.Equals(active, name, StringComparison.OrdinalIgnoreCase),
                        FileCount = fc,
                        TotalBytes = tb,
                        LastWriteLocal = latest,
                        DataPath = dataDir
                    });
                }
            } catch { }
            return list;
        }

        public static SnapshotOutcome RestoreInGameLibrarySlot(InGameLibrarySlot slot) {
            if (slot == null || string.IsNullOrEmpty(slot.DataPath))
                throw new IOException("Choose an in-game save library slot to restore.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before restoring a save slot.");
            if (!Directory.Exists(slot.DataPath) || AtomicIo.IsLink(slot.DataPath))
                throw new IOException("Library slot data folder is missing.");
            string slotDir = Path.GetDirectoryName(Path.GetFullPath(slot.DataPath));
            if (!IsWholeSlot(slotDir)) throw new IOException("The save slot \"" + slot.Name + "\"" + NotWhole);
            CheckSlot(slot, slotDir);

            // In-game SaveManager stores either the NIOH3 parent (containing Savedata/) or Savedata contents directly
            string srcSavedata = Path.Combine(slot.DataPath, "Savedata");
            string copyFrom = Directory.Exists(srcSavedata) && !AtomicIo.IsLink(srcSavedata) ? srcSavedata : slot.DataPath;

            int count = PutBack(copyFrom, false, "Auto-backup before library switch (" + slot.Name + ")");
            try {
                string actFile = Path.Combine(InGameLibraryRoot(), "active.txt");
                if (Directory.Exists(InGameLibraryRoot()) && (!File.Exists(actFile) || !AtomicIo.IsLink(actFile)))
                    File.WriteAllText(actFile, slot.Name, new UTF8Encoding(false));
            } catch { }
            return new SnapshotOutcome {
                Message = "Switched live saves to library slot \"" + slot.Name + "\" (" + count + " files). Previous save backed up automatically."
            };
        }

        public static List<SaveSnapshot> List() {
            var list = new List<SaveSnapshot>();
            string store = SnapshotRoot();
            if (!Directory.Exists(store) || AtomicIo.IsLink(store)) return list;
            foreach (string dir in Directory.EnumerateDirectories(store)) {
                try {
                    if (AtomicIo.IsLink(dir)) continue;
                    string metaPath = Path.Combine(dir, "snapshot.json");
                    if (!File.Exists(metaPath) || AtomicIo.IsLink(metaPath)) continue;
                    var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(metaPath, Encoding.UTF8)) as Dictionary<string, object>;
                    if (obj == null) continue;
                    list.Add(new SaveSnapshot {
                        Id = Path.GetFileName(dir),
                        Label = Str(obj, "label", Path.GetFileName(dir)),
                        CreatedUtc = Str(obj, "createdUtc", ""),
                        FileCount = (int)Num(obj, "fileCount"),
                        TotalBytes = Num(obj, "totalBytes"),
                        FolderPath = dir
                    });
                } catch { }
            }
            list.Sort((a, b) => string.Compare(b.CreatedUtc ?? "", a.CreatedUtc ?? "", StringComparison.Ordinal));
            return list;
        }

        public static SnapshotOutcome Create(string label) {
            string saveRoot = SaveRootOrStop();
            if (!Directory.Exists(saveRoot) || AtomicIo.IsLink(saveRoot))
                throw new IOException("Nioh 3 save folder not found (" + saveRoot + ").");

            var existing = List();
            long prevBytes = existing.Count > 0 ? existing[0].TotalBytes : 0;

            string cleanLabel = string.IsNullOrWhiteSpace(label) ? "Manual snapshot" : Regex.Replace(label.Trim(), @"\s+", " ");
            if (cleanLabel.Length > 48) cleanLabel = cleanLabel.Substring(0, 48).Trim();
            string slug = Regex.Replace(cleanLabel.ToLowerInvariant(), @"[^a-z0-9]+", "-").Trim('-');
            if (string.IsNullOrEmpty(slug)) slug = "snapshot";

            string id = DateTime.UtcNow.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "_" + slug + "_" + Guid.NewGuid().ToString("N").Substring(0, 4);
            string store = SnapshotRoot();
            if (string.IsNullOrEmpty(store)) throw new IOException("Mod Forge found no folder for save backups: this user has no home folder.");
            Directory.CreateDirectory(store);
            string destDir = Path.Combine(store, id);
            string dataDir = Path.Combine(destDir, "Savedata");
            Directory.CreateDirectory(dataDir);

            int count = 0;
            long totalBytes = 0;
            CopyTree(saveRoot, dataDir, ref count, ref totalBytes);
            if (count == 0) {
                Directory.Delete(destDir, true);
                throw new IOException("Save folder is empty — nothing to snapshot.");
            }

            string created = DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
            var meta = new Dictionary<string, object> {
                { "schema", 1 },
                { "label", cleanLabel },
                { "createdUtc", created },
                { "fileCount", count },
                { "totalBytes", totalBytes }
            };
            File.WriteAllText(Path.Combine(destDir, "snapshot.json"), new JavaScriptSerializer().Serialize(meta), new UTF8Encoding(false));

            bool dropWarn = prevBytes > 0 && totalBytes < (long)(prevBytes * 0.75);
            var snap = new SaveSnapshot {
                Id = id, Label = cleanLabel, CreatedUtc = created,
                FileCount = count, TotalBytes = totalBytes, FolderPath = destDir
            };
            string msg = "Saved snapshot \"" + cleanLabel + "\" (" + count + " files, " + FormatKb(totalBytes) + ").";
            if (dropWarn)
                msg += " Warning: save size dropped >25% vs previous snapshot (" + FormatKb(prevBytes) + ")!";
            return new SnapshotOutcome { Snapshot = snap, SizeDropWarning = dropWarn, Message = msg };
        }

        public static SnapshotOutcome Restore(SaveSnapshot snap) {
            if (snap == null || string.IsNullOrEmpty(snap.FolderPath))
                throw new IOException("Choose a snapshot to restore.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before restoring a save snapshot.");
            string dataDir = Path.Combine(snap.FolderPath, "Savedata");
            if (!Directory.Exists(dataDir) || AtomicIo.IsLink(dataDir))
                throw new IOException("Snapshot data folder is missing.");
            int files = 0;
            long bytes = 0;
            DateTime latest = DateTime.MinValue;
            MeasureTree(dataDir, ref files, ref bytes, ref latest);
            if (files != snap.FileCount || bytes != snap.TotalBytes) throw new IOException("The backup \"" + snap.Label + "\"" + NotWhole);

            int count = PutBack(dataDir, true, "Auto-backup before restore");
            return new SnapshotOutcome {
                Snapshot = snap,
                Message = "Restored \"" + snap.Label + "\" (" + count + " files). Previous save backed up automatically."
            };
        }

        // ---- putting a copy in the place of the live save

        // The folders the game makes for an account. Anything else in there is not the save's.
        static readonly Regex GameSaveFolder = new Regex("^((SYSTEM)?SAVEDATA[0-9]{2}|RECENT_BACKUP(_[0-9]+)?)$", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);

        // One folder or file of the save that is replaced as a whole.
        sealed class SavePart {
            public string From;       // in the copy; null: the copy has no such folder, so it goes
            public string To;
            public string New, Old;   // where the new one waits and the old one is kept meanwhile
            public bool Out, In;      // what has been moved
        }

        // The save becomes exactly the copy, for the folders it covers. A copy of the whole save folder (whole) also covers the folders of its
        // accounts that it does not have: a newer slot left there would be the one the game continues. A slot of the in-game library can be one
        // character alone, so it only covers the folders in it. Other accounts and unknown files are never touched.
        // The backup is checked before anything is moved, and a failure puts everything back.
        static int PutBack(string source, bool whole, string backupLabel) {
            string root = Path.GetFullPath(SaveRootOrStop()).TrimEnd(Path.DirectorySeparatorChar);
            if (Directory.Exists(root) && AtomicIo.IsLink(root)) throw new IOException("The Nioh 3 save folder is a link. Your save is unchanged.");
            Directory.CreateDirectory(root);
            var parts = PartsOf(source, root, whole);
            foreach (var p in parts) NoLinks(p.To);

            // Beside the save folder: on the same disk, so every move is one rename, and out of the game's sight.
            string stage = Path.Combine(Path.GetDirectoryName(root), ".mod-forge-restore-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            var made = new List<string>();
            bool keep = false;
            try {
                foreach (string d in new[] { "new", "old", "undone" }) Directory.CreateDirectory(Path.Combine(stage, d));
                for (int i = 0; i < parts.Count; i++) {
                    parts[i].New = Path.Combine(stage, "new", i.ToString(CultureInfo.InvariantCulture));
                    parts[i].Old = Path.Combine(stage, "old", i.ToString(CultureInfo.InvariantCulture));
                    if (parts[i].From == null) continue;
                    CopyPart(parts[i].From, parts[i].New);
                    if (!SameTree(parts[i].From, parts[i].New)) throw new IOException("The copy could not be read completely. Your save is unchanged.");
                }
                BackUpLive(root, backupLabel);
                if (LiveBridge.IsGameRunning()) throw new IOException("Nioh 3 was started meanwhile. Your save is unchanged.");
                try {
                    foreach (var p in parts) {
                        Step("swap", p.To);
                        string above = Path.GetDirectoryName(p.To);
                        if (!Directory.Exists(above)) { Directory.CreateDirectory(above); made.Add(above); }
                        if (There(p.To)) { MovePart(p.To, p.Old); p.Out = true; }
                        if (p.From != null) { MovePart(p.New, p.To); p.In = true; }
                    }
                    Step("check", root);
                    if (parts.Any(p => p.From == null ? There(p.To) : !SameTree(p.From, p.To))) throw new IOException("The restored files are not the ones of the copy.");
                } catch (Exception error) {
                    string left = TakeBack(parts, made, Path.Combine(stage, "undone"));
                    keep = left != null;
                    throw new IOException("The save was not restored: " + error.Message + (left == null ? " Your save is as it was before."
                        : " Not everything could be put back (" + left + "). The save from before is in the newest backup, and what was moved is in " + stage + "."));
                }
            } finally { if (!keep) Clear(stage); }
            return parts.Where(p => p.From != null).Sum(p => FilesOf(p.From).Count);
        }

        static List<SavePart> PartsOf(string source, string root, bool whole) {
            var parts = new List<SavePart>();
            Action<string, string> files = delegate(string from, string to) {
                foreach (string file in Directory.GetFiles(from)) if (!AtomicIo.IsLink(file)) parts.Add(new SavePart { From = file, To = In(to, Path.GetFileName(file)) });
            };
            files(source, root);
            foreach (string account in Directory.GetDirectories(source)) {
                if (AtomicIo.IsLink(account)) continue;
                string to = In(root, Path.GetFileName(account));
                if (Directory.Exists(to) && AtomicIo.IsLink(to)) throw new IOException("The save folder of the account is a link (" + to + "). Your save is unchanged.");
                files(account, to);
                var has = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (string slot in Directory.GetDirectories(account)) {
                    if (AtomicIo.IsLink(slot)) continue;
                    has.Add(Path.GetFileName(slot));
                    parts.Add(new SavePart { From = slot, To = In(to, Path.GetFileName(slot)) });
                }
                if (whole && Directory.Exists(to))
                    foreach (string live in Directory.GetDirectories(to))
                        if (!has.Contains(Path.GetFileName(live)) && GameSaveFolder.IsMatch(Path.GetFileName(live))) parts.Add(new SavePart { To = live });
            }
            if (parts.All(p => p.From == null)) throw new IOException("There is no save in this copy. Your save is unchanged.");
            return parts;
        }

        // The folders of the live save that a restore of this backup removes, because it has none like it.
        public sealed class LostSlots {
            public List<string> Names = new List<string>();
            public bool AllNewer = true;   // each was written after the backup was made
        }

        public static LostSlots LostBy(SaveSnapshot snap) {
            var lost = new LostSlots();
            string root = DefaultSaveRoot(), data = Path.Combine(snap.FolderPath, "Savedata");
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root) || !Directory.Exists(data)) return lost;
            DateTime made;
            if (!DateTime.TryParseExact(snap.CreatedUtc, "yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal, out made)) lost.AllNewer = false;
            foreach (var p in PartsOf(data, root, true).Where(p => p.From == null)) {
                int files = 0;
                long bytes = 0;
                DateTime written = DateTime.MinValue;
                MeasureTree(p.To, ref files, ref bytes, ref written);
                lost.Names.Add(Path.GetFileName(p.To));
                if (written <= made) lost.AllNewer = false;  // both are local times
            }
            lost.Names.Sort(StringComparer.OrdinalIgnoreCase);
            return lost;
        }

        // The entry as it is there already: Wine finds "savedata00" for "SAVEDATA00", Linux does not.
        static string In(string dir, string name) {
            string there = Directory.Exists(dir) ? Directory.GetFileSystemEntries(dir).FirstOrDefault(e => Path.GetFileName(e).Equals(name, StringComparison.OrdinalIgnoreCase)) : null;
            return there ?? Path.Combine(dir, name);
        }

        static bool There(string path) { return File.Exists(path) || Directory.Exists(path); }
        static void Step(string name, string path) { if (BeforeStep != null) BeforeStep(name, path); }

        // A backup leaves out links, so a folder with one in it is not replaced.
        static void NoLinks(string path) {
            if (!There(path)) return;
            if (AtomicIo.IsLink(path)) throw new IOException("There is a link in the save folder (" + path + "). Your save is unchanged.");
            if (Directory.Exists(path)) foreach (string e in Directory.GetFileSystemEntries(path)) NoLinks(e);
        }

        static void BackUpLive(string root, string label) {
            if (FilesOf(root).Count == 0) return;
            var backup = Create(label).Snapshot;
            string copy = Path.Combine(backup.FolderPath, "Savedata");
            Step("backup", copy);
            if (SameTree(root, copy)) return;
            try { Delete(backup); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            throw new IOException("The backup of your save is not complete, so nothing was restored. Your save is unchanged.");
        }

        // The files of a folder; a file alone is itself.
        static List<string> FilesOf(string path) {
            var found = new List<string>();
            if (File.Exists(path)) found.Add("");
            else FilesIn(path, "", found);
            return found;
        }

        // The same files with the same bytes, no more and no less.
        static bool SameTree(string a, string b) {
            if (File.Exists(a) != File.Exists(b) || !There(b)) return false;
            var files = FilesOf(a);
            var others = new HashSet<string>(FilesOf(b), StringComparer.Ordinal);
            return files.Count == others.Count && files.All(rel => others.Contains(rel) && SameBytes(rel.Length == 0 ? a : Path.Combine(a, ForgePath.Native(rel)), rel.Length == 0 ? b : Path.Combine(b, ForgePath.Native(rel))));
        }

        static bool SameBytes(string a, string b) { using (var one = File.OpenRead(a)) using (var two = File.OpenRead(b)) return SameBytes(one, two); }
        static bool SameBytes(Stream a, Stream b) {
            using (var x = SHA256.Create()) using (var y = SHA256.Create()) return x.ComputeHash(a).SequenceEqual(y.ComputeHash(b));
        }

        static void CopyPart(string from, string to) {
            int count = 0;
            long bytes = 0;
            if (File.Exists(from)) File.Copy(from, to, false);
            else CopyTree(from, to, ref count, ref bytes);
        }

        // A virus scanner that looks at the files holds a rename up for a moment.
        static void MovePart(string from, string to) {
            for (int i = 0; ; i++) {
                try {
                    if (File.Exists(from)) File.Move(from, to); else Directory.Move(from, to);
                    return;
                } catch (IOException) { if (i == 9) throw; } catch (UnauthorizedAccessException) { if (i == 9) throw; }
                System.Threading.Thread.Sleep(50);
            }
        }

        // Undoes the moves, the last one first. Returns what could not be put back, or null.
        static string TakeBack(List<SavePart> parts, List<string> made, string undone) {
            var left = new List<string>();
            for (int i = parts.Count - 1; i >= 0; i--) {
                var p = parts[i];
                try {
                    if (p.In) MovePart(p.To, Path.Combine(undone, i.ToString(CultureInfo.InvariantCulture)));
                    if (p.Out) MovePart(p.Old, p.To);
                } catch (IOException) { left.Add(Path.GetFileName(p.To)); } catch (UnauthorizedAccessException) { left.Add(Path.GetFileName(p.To)); }
            }
            foreach (string dir in made) try { Directory.Delete(dir); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return left.Count == 0 ? null : string.Join(", ", left.ToArray());
        }

        // The work folder, also with write-protected files in it. What cannot be deleted stays.
        static void Clear(string dir) {
            try {
                if (!Directory.Exists(dir)) return;
                foreach (string file in Directory.GetFiles(dir, "*", SearchOption.AllDirectories)) File.SetAttributes(file, FileAttributes.Normal);
                Directory.Delete(dir, true);
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        public static void Delete(SaveSnapshot snap) {
            if (snap == null || string.IsNullOrEmpty(snap.FolderPath))
                throw new IOException("Choose a snapshot to delete.");
            string store = Path.GetFullPath(SnapshotRoot() ?? snap.FolderPath).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string full = Path.GetFullPath(snap.FolderPath);
            if (!full.StartsWith(store, StringComparison.OrdinalIgnoreCase) || AtomicIo.IsLink(full))
                throw new IOException("Snapshot path is outside the snapshot store.");
            if (Directory.Exists(full)) Directory.Delete(full, true);
        }

        public static string ExportZip(SaveSnapshot snap, string destZip) {
            if (snap == null || string.IsNullOrEmpty(snap.FolderPath) || !Directory.Exists(snap.FolderPath))
                throw new IOException("Choose a valid snapshot to export.");
            if (string.IsNullOrWhiteSpace(destZip))
                throw new IOException("Choose a destination .zip path.");
            string to = Path.GetFullPath(destZip), from = Path.GetFullPath(snap.FolderPath).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (to.StartsWith(from, StringComparison.OrdinalIgnoreCase)) throw new IOException("Choose a place outside the backup itself.");
            string temp = to + "." + Guid.NewGuid().ToString("N").Substring(0, 8) + ".tmp";
            try {
                ZipFile.CreateFromDirectory(snap.FolderPath, temp, CompressionLevel.Optimal, false);
                Step("zip", temp);
                if (!IsWholeZip(temp, snap.FolderPath)) throw new IOException("The export is not complete. Nothing was replaced.");
                AtomicIo.PutInPlace(temp, to);
            } finally { if (File.Exists(temp)) File.Delete(temp); }
            return destZip;
        }

        static bool IsWholeZip(string zip, string dir) {
            var files = new HashSet<string>(FilesOf(dir), StringComparer.Ordinal);
            using (var z = ZipFile.OpenRead(zip))
                foreach (var e in z.Entries.Where(e => e.Name.Length > 0)) {
                    string rel = e.FullName.Replace('\\', '/');
                    if (!files.Remove(rel)) return false;
                    using (var one = e.Open()) using (var two = File.OpenRead(Path.Combine(dir, ForgePath.Native(rel)))) if (!SameBytes(one, two)) return false;
                }
            return files.Count == 0;
        }

        static void MeasureTree(string dir, ref int count, ref long totalBytes, ref DateTime latestLocal) {
            foreach (string file in Directory.EnumerateFiles(dir)) {
                if (AtomicIo.IsLink(file)) continue;
                var fi = new FileInfo(file);
                count++;
                totalBytes += fi.Length;
                if (fi.LastWriteTime > latestLocal) latestLocal = fi.LastWriteTime;
            }
            foreach (string sub in Directory.EnumerateDirectories(dir)) {
                if (AtomicIo.IsLink(sub)) continue;
                MeasureTree(sub, ref count, ref totalBytes, ref latestLocal);
            }
        }

        static void CopyTree(string srcDir, string dstDir, ref int count, ref long totalBytes) {
            Directory.CreateDirectory(dstDir);
            foreach (string file in Directory.EnumerateFiles(srcDir)) {
                if (AtomicIo.IsLink(file)) continue;
                string dst = Path.Combine(dstDir, Path.GetFileName(file));
                File.Copy(file, dst, true);
                count++;
                totalBytes += new FileInfo(dst).Length;
            }
            foreach (string sub in Directory.EnumerateDirectories(srcDir)) {
                if (AtomicIo.IsLink(sub)) continue;
                CopyTree(sub, Path.Combine(dstDir, Path.GetFileName(sub)), ref count, ref totalBytes);
            }
        }

        public static string FormatKb(long bytes) {
            if (bytes >= 1024 * 1024)
                return (bytes / (1024.0 * 1024.0)).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
            return Math.Max(1, bytes / 1024).ToString(CultureInfo.InvariantCulture) + " KB";
        }

        static string Str(Dictionary<string, object> obj, string key, string fallback) {
            object v;
            return obj.TryGetValue(key, out v) && v != null ? v.ToString() : fallback;
        }

        static long Num(Dictionary<string, object> obj, string key) {
            object v;
            if (!obj.TryGetValue(key, out v) || v == null) return 0;
            try { return Convert.ToInt64(v, CultureInfo.InvariantCulture); } catch { return 0; }
        }
    }
}
