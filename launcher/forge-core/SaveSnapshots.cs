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

            string saveRoot = SaveRootOrStop();
            Directory.CreateDirectory(saveRoot);
            if (Directory.EnumerateFiles(saveRoot, "*", SearchOption.AllDirectories).Any()) {
                Create("Auto-backup before library switch (" + slot.Name + ")");
            }
            int count = 0;
            long totalBytes = 0;
            CopyTree(copyFrom, saveRoot, ref count, ref totalBytes);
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

            string saveRoot = SaveRootOrStop();
            Directory.CreateDirectory(saveRoot);
            // Always take an automatic safety backup of the current save before overwriting!
            if (Directory.EnumerateFiles(saveRoot, "*", SearchOption.AllDirectories).Any()) {
                Create("Auto-backup before restore");
            }

            int count = 0;
            long totalBytes = 0;
            CopyTree(dataDir, saveRoot, ref count, ref totalBytes);
            return new SnapshotOutcome {
                Snapshot = snap,
                Message = "Restored \"" + snap.Label + "\" (" + count + " files). Previous save backed up automatically."
            };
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
            if (File.Exists(destZip)) File.Delete(destZip);
            ZipFile.CreateFromDirectory(snap.FolderPath, destZip, CompressionLevel.Optimal, false);
            return destZip;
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
