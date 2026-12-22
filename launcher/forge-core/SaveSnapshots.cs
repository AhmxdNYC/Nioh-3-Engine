using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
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
                    if (AtomicIo.IsLink(dir)) continue;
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
                if (Directory.Exists(InGameLibraryRoot()) && !AtomicIo.IsLink(actFile))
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
