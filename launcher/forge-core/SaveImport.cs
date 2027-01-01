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
    // A zip that "Export .zip" made, here or on another PC, becomes a backup. The live save and the backups that are there are never touched.
    // It is unpacked into a folder of its own and looked at completely: every name, every size, every save in it. Only then does it get its
    // record, and only a folder with a record is a backup.
    public static partial class SaveSnapshotStore {
        const int MostFiles = 2000;
        const long MostBytes = 4L * 1024 * 1024 * 1024;
        static readonly Regex InZip = new Regex(@"^Savedata/([0-9]{17})/((SYSTEM)?SAVEDATA[0-9]{2}|RECENT_BACKUP(_[0-9]{1,6})?)/([A-Z0-9_]{1,40})\.BIN\z", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);

        // A zip that is unpacked and good, and waits for a yes.
        public sealed class SaveImport {
            internal string Folder, Created;
            internal int Files;
            internal long Bytes;
            public string Label;
            public string Account;         // whose it is
            public bool OtherAccount;      // not one that has a save on this PC
            public bool UnknownAccount;    // there is no save on this PC to compare with
        }

        static IOException NotOurs(string why) { return new IOException(why + " Nothing was imported."); }

        public static SaveImport OpenZip(string zip) {
            if (string.IsNullOrEmpty(zip) || !File.Exists(zip)) throw NotOurs("The file is not there.");
            string store = SnapshotRoot();
            if (string.IsNullOrEmpty(store)) throw new IOException("Mod Forge found no folder for save backups: this user has no home folder.");
            if (Directory.Exists(store) && AtomicIo.IsLink(store)) throw NotOurs("The folder of the backups is a link.");
            Directory.CreateDirectory(store);
            foreach (string old in Directory.GetDirectories(store, ".import-*")) if (!AtomicIo.IsLink(old) && Directory.GetCreationTimeUtc(old) < DateTime.UtcNow.AddDays(-1)) Clear(old);
            string folder = Path.Combine(store, ".import-" + Guid.NewGuid().ToString("N"));
            try {
                using (var z = ZipFile.OpenRead(zip)) return Unpack(z, folder);
            } catch (Exception error) {
                Clear(folder);
                if (error is InvalidDataException || error is NotSupportedException || error is ArgumentException || error is InvalidOperationException || error is EndOfStreamException) throw NotOurs("This file is broken, or it is no zip.");
                throw;
            }
        }

        static SaveImport Unpack(ZipArchive z, string folder) {
            const string Foreign = "This zip is not a save backup of Mod Forge";
            var record = z.Entries.Where(e => e.FullName == "snapshot.json").ToList();
            if (record.Count != 1 || record[0].Length > 2000000) throw NotOurs(Foreign + ". Use one that was made with Export .zip.");
            Dictionary<string, object> meta;
            using (var text = new StreamReader(record[0].Open(), Encoding.UTF8)) meta = new JavaScriptSerializer().DeserializeObject(text.ReadToEnd()) as Dictionary<string, object>;
            if (meta == null || !meta.ContainsKey("fileCount")) throw NotOurs(Foreign + ".");
            if (Num(meta, "schema") != 1) throw NotOurs("This backup is from a newer Mod Forge. Update Mod Forge first.");

            // Every name first. Nothing is written before all of them are known to be good.
            var take = new List<KeyValuePair<string, ZipArchiveEntry>>();
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var accounts = new SortedSet<string>(StringComparer.Ordinal);
            int count = 0;
            long bytes = 0;
            foreach (var e in z.Entries) {
                if (e == record[0]) continue;
                string rel = e.FullName.Replace('\\', '/');
                if (rel.EndsWith("/", StringComparison.Ordinal)) {
                    if (rel.StartsWith("/", StringComparison.Ordinal) || rel.Contains(":") || rel.Split('/').Any(p => p == ".." || p == ".") || !rel.StartsWith("Savedata/", StringComparison.Ordinal)) throw NotOurs(Foreign + ": it has the folder \"" + Short(rel) + "\" in it.");
                    continue;
                }
                count++;
                bytes += e.Length;
                if (!seen.Add(rel)) throw NotOurs("This zip has the same file in it twice (" + Short(rel) + ").");
                if (Regex.IsMatch(rel, @"^Savedata/([0-9]{17}/)?steam_autocloud\.vdf\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)) continue;  // Steam's own mark, it makes it again
                var m = InZip.Match(rel);
                if (!m.Success || Regex.IsMatch(m.Groups[5].Value, "^(CON|PRN|AUX|NUL|(COM|LPT)[0-9])$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant))
                    throw NotOurs(Foreign + ": \"" + Short(rel) + "\" in it is not part of a Nioh 3 save.");
                accounts.Add(m.Groups[1].Value);
                take.Add(new KeyValuePair<string, ZipArchiveEntry>(rel, e));
                if (count > MostFiles || bytes > MostBytes) throw NotOurs("This zip is far too big for a save backup.");
            }
            if (take.Count == 0) throw NotOurs("There is no save in this zip.");
            if (count != Num(meta, "fileCount") || bytes != Num(meta, "totalBytes")) throw NotOurs("This backup is not complete: files are missing, or they were changed.");
            bytes = take.Sum(t => t.Value.Length);
            MustFit(bytes, Path.GetDirectoryName(folder));

            foreach (var t in take) {
                string to = Path.Combine(folder, ForgePath.Native(t.Key));
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                Step("copy", to);
                using (var from = t.Value.Open()) using (var file = new FileStream(to, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                    var buffer = new byte[81920];
                    long left = t.Value.Length;
                    for (int n; (n = from.Read(buffer, 0, buffer.Length)) > 0; left -= n) {
                        if (n > left) throw NotOurs("This file is broken: \"" + Short(t.Key) + "\" is bigger than it says.");
                        file.Write(buffer, 0, n);
                    }
                    if (left != 0) throw NotOurs("This file is broken: \"" + Short(t.Key) + "\" is not complete.");
                }
            }

            // Exports from 3.0.3 on say what each file is. In every one of them the saves themselves tell whether they are whole.
            var files = meta.ContainsKey("files") ? meta["files"] as Dictionary<string, object> : null;
            foreach (var t in take) {
                string rel = t.Key.Substring("Savedata/".Length), path = Path.Combine(folder, ForgePath.Native(t.Key)), name = Path.GetFileName(path), slot = Path.GetFileName(Path.GetDirectoryName(path));
                if (meta.ContainsKey("files") && (files == null || !files.ContainsKey(rel) || !IsFile(path, files[rel] as Dictionary<string, object>))) throw NotOurs("This backup was changed or is broken: \"" + Short(t.Key) + "\".");
                string account = InZip.Match(t.Key).Groups[1].Value;
                var head = SaveFile.ReadHeader(path);
                string wrong = head == null ? "it is no Nioh 3 save"
                    : name.Equals("SAVEDATA.BIN", StringComparison.OrdinalIgnoreCase) && slot.StartsWith("SAVEDATA", StringComparison.OrdinalIgnoreCase) ? SaveFile.ProblemOf(path, account)
                    : head.Character && head.Account != account ? "it belongs to another Steam account than its folder says" : null;
                if (wrong != null) throw NotOurs("\"" + Short(t.Key) + "\" in this zip cannot be used: " + wrong + ".");
            }

            DateTime made;
            string created = Str(meta, "createdUtc", "");
            if (!DateTime.TryParseExact(created, "yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal, out made)) created = DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
            string label = Short(Regex.Replace(Str(meta, "label", ""), @"[\s\p{C}]+", " ").Trim());
            var ids = accounts.ToList();
            return new SaveImport {
                Folder = folder, Label = label.Length == 0 ? "Imported backup" : label, Created = created, Files = take.Count, Bytes = bytes,
                Account = string.Join(", ", ids.ToArray()), OtherAccount = OtherAccount(ids) != null, UnknownAccount = AccountsIn(DefaultSaveRoot()).Count == 0
            };
        }

        static string Short(string text) {
            text = Regex.Replace(text, @"\p{C}", "?");
            return text.Length <= 48 ? text : text.Substring(0, 48).Trim();
        }

        public static SnapshotOutcome FinishImport(SaveImport import) {
            string id = DateTime.UtcNow.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "_import_" + Guid.NewGuid().ToString("N").Substring(0, 8), to = Path.Combine(SnapshotRoot(), id);
            try {
                WriteRecord(import.Folder, import.Label, import.Created, import.Files, import.Bytes);
                Step("publish", to);
                MovePart(import.Folder, to);
            } catch {
                DropImport(import);
                throw;
            }
            return new SnapshotOutcome { Message = "Imported \"" + import.Label + "\" as a backup. Your current save is unchanged. Press Restore to use it." };
        }

        public static void DropImport(SaveImport import) { Clear(import.Folder); }
    }
}
