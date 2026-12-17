using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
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

    public sealed class SnapshotOutcome {
        public SaveSnapshot Snapshot;
        public bool SizeDropWarning;
        public string Message;
    }

    public static class SaveSnapshotStore {
        public static string SaveRootOverride;
        public static string StoreRootOverride;

        public static string DefaultSaveRoot() {
            if (!string.IsNullOrEmpty(SaveRootOverride)) return SaveRootOverride;
            string docs = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
            return Path.Combine(docs, "KoeiTecmo", "NIOH3", "Savedata");
        }

        public static string SnapshotRoot() {
            if (!string.IsNullOrEmpty(StoreRootOverride)) return StoreRootOverride;
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Nioh3Shrine", "snapshots");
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
            string saveRoot = DefaultSaveRoot();
            if (string.IsNullOrEmpty(saveRoot) || !Directory.Exists(saveRoot) || AtomicIo.IsLink(saveRoot))
                throw new IOException("Nioh 3 save folder not found (" + saveRoot + ").");

            var existing = List();
            long prevBytes = existing.Count > 0 ? existing[0].TotalBytes : 0;

            string cleanLabel = string.IsNullOrWhiteSpace(label) ? "Manual snapshot" : Regex.Replace(label.Trim(), @"\s+", " ");
            if (cleanLabel.Length > 48) cleanLabel = cleanLabel.Substring(0, 48).Trim();
            string slug = Regex.Replace(cleanLabel.ToLowerInvariant(), @"[^a-z0-9]+", "-").Trim('-');
            if (string.IsNullOrEmpty(slug)) slug = "snapshot";

            string id = DateTime.UtcNow.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "_" + slug + "_" + Guid.NewGuid().ToString("N").Substring(0, 4);
            string store = SnapshotRoot();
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

            string saveRoot = DefaultSaveRoot();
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

        static string Str(Dictionary<string, object> d, string k, string fallback) {
            object v;
            return d.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : fallback;
        }

        static long Num(Dictionary<string, object> d, string k) {
            object v;
            if (!d.TryGetValue(k, out v) || v == null) return 0;
            try { return Convert.ToInt64(v, CultureInfo.InvariantCulture); } catch { return 0; }
        }
    }
}
