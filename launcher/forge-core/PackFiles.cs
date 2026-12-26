using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Which file of a mod pack belongs to which of its mods. Names only ("A/data/x.bin"), no disk.
    internal sealed class PackSplit {
        internal sealed class Part {
            public string File, Dest;  // in the pack; below the game folder
            public List<string> Mods;  // the .asi of its mod in the pack, or of every mod that shares it
        }
        public readonly List<string> Mods = new List<string>();
        public readonly List<Part> Files = new List<Part>();
        public readonly List<string> Nobody = new List<string>();  // files that cannot be given to any mod

        static bool IsAsi(string rel) { return rel.EndsWith(".asi", StringComparison.OrdinalIgnoreCase); }
        static bool Under(string dir, string rel) { return dir.Length == 0 || rel.StartsWith(dir + "/", StringComparison.OrdinalIgnoreCase); }
        public static int Depth(string rel) { return rel.Count(c => c == '/'); }

        public static PackSplit Of(IEnumerable<string> names) {
            var it = new PackSplit();
            var all = names.OrderBy(Depth).ThenBy(n => n, StringComparer.OrdinalIgnoreCase).ToList();
            // Every .asi lands beside Nioh3.exe, so of two with one name only the upper one can be taken.
            var taken = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var asis = all.Where(IsAsi).ToList();
            foreach (string asi in asis) if (taken.Add(ForgePath.Name(asi))) it.Mods.Add(asi); else it.Nobody.Add(asi);
            foreach (string file in all.Where(n => !IsAsi(n))) {
                string dest;
                var mods = Owners(asis, file, out dest).Where(it.Mods.Contains).ToList();
                if (mods.Count == 0) it.Nobody.Add(file);
                else it.Files.Add(new Part { File = file, Mods = mods, Dest = dest });
            }
            return it;
        }

        // The nearest folder that says it: the one mod in it, or of several the one with the name of the file (or of the folder the file is in).
        // With no such name it is shared by all mods that lie side by side there. Folders of mods with nothing but loose files beside them share nothing.
        static List<string> Owners(List<string> asis, string file, out string dest) {
            dest = null;
            string at = file;
            do {
                string child = at;
                at = ForgePath.Parent(at);
                var inside = asis.Where(a => Under(at, a)).ToList();
                if (inside.Count == 0) continue;
                var beside = inside.Where(a => ForgePath.Parent(a).Equals(at, StringComparison.OrdinalIgnoreCase)).ToList();
                string mod = inside.Count == 1 ? inside[0] : beside.Count == 1 ? beside[0]
                    : beside.Where(a => NamedAfter(ForgePath.Name(child), Path.GetFileNameWithoutExtension(ForgePath.Name(a)))).OrderByDescending(a => a.Length).FirstOrDefault();
                if (mod == null) {
                    dest = at.Length == 0 ? file : file.Substring(at.Length + 1);
                    return beside;
                }
                // The .asi goes beside Nioh3.exe, and what lies beside or below it keeps its place next to it.
                string home = ForgePath.Parent(mod);
                if (!Under(home, file)) home = Top(asis, mod, at);
                dest = home.Length == 0 ? file : file.Substring(home.Length + 1);
                return new List<string> { mod };
            } while (at.Length > 0);
            return new List<string>();
        }

        // The mod's own folder: the uppermost with no other mod in it.
        static string Top(List<string> asis, string mod, string at) {
            while (at.Length > 0 && asis.Count(a => Under(ForgePath.Parent(at), a)) == 1) at = ForgePath.Parent(at);
            return at;
        }

        static bool NamedAfter(string name, string stem) {
            return name.StartsWith(stem, StringComparison.OrdinalIgnoreCase) && (name.Length == stem.Length || " ._-".IndexOf(name[stem.Length]) >= 0);
        }
    }

    // The files a mod of a pack brought along: copied with it, written down, and removed with it.
    public sealed partial class Library {
        // One line per file: mod, name below the game folder, SHA-256 as copied. A folder made for them ends in "/" and has none.
        public const string PackFilesFile = ".shrine-pack-files.tsv";

        sealed class PackFile {
            public string Mod, Rel, Hash;
            public bool IsFolder { get { return Rel.EndsWith("/", StringComparison.Ordinal); } }
        }

        static bool SameName(string a, string b) { return string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }

        List<PackFile> ReadPackFiles() {
            var list = new List<PackFile>();
            string path = EngineLayout.At(Root, PackFilesFile);
            if (!File.Exists(path) || IsLink(path)) return list;
            foreach (string line in File.ReadAllLines(path, Encoding.UTF8)) {
                string[] part = line.Split('\t');
                if (part.Length == 3 && part[0].Length > 0 && part[1].Length > 0) list.Add(new PackFile { Mod = part[0], Rel = part[1], Hash = part[2] });
            }
            return list;
        }

        void WritePackFiles(List<PackFile> list) {
            string path = EngineLayout.At(Root, PackFilesFile);
            if (list.Count == 0) {
                if (File.Exists(path) && !IsLink(path)) File.Delete(path);
                return;
            }
            string text = string.Concat(list.Select(f => f.Mod + "\t" + f.Rel + "\t" + f.Hash + "\n").ToArray());
            AtomicIo.WriteBytesAtomic(Root, path, new UTF8Encoding(false).GetBytes(text), PackFilesFile + " is a link.");
        }

        // How many files go with this mod (for the question before it is deleted): what it brought out of a pack and no other mod shares.
        public int PackFileCount(Mod mod) {
            try {
                if (mod == null) return 0;
                var record = ReadPackFiles();
                var shared = new HashSet<string>(record.Where(f => !SameName(f.Mod, mod.Name)).Select(f => f.Rel), StringComparer.OrdinalIgnoreCase);
                return record.Count(f => !f.IsFolder && SameName(f.Mod, mod.Name) && !shared.Contains(f.Rel));
            }
            catch (IOException) { return 0; } catch (UnauthorizedAccessException) { return 0; }
        }

        // The pack's files by their name in it, without what an archive program or a system adds.
        static List<string> PackNames(string dir) {
            return ListFiles(dir).Select(f => RelUnder(dir, f)).Where(r => r != null && !IsJunkRel(r)).ToList();
        }

        // One folder for each mod, and none of the folders the game or a loader reads itself.
        static bool HasFolderPerMod(string dir) {
            if (HasGameRootMarker(dir)) return false;
            var asis = PackNames(dir).Where(r => r.EndsWith(".asi", StringComparison.OrdinalIgnoreCase) && !IsLink(Path.Combine(dir, ForgePath.Native(r)))).ToList();
            return asis.Select(a => a.Split('/')[0]).Distinct(StringComparer.OrdinalIgnoreCase).Count() >= 2
                && asis.Select(ForgePath.Name).Distinct(StringComparer.OrdinalIgnoreCase).Count() == asis.Count;
        }

        // Never from a pack: the game itself, and what the game would load as a system file (another loader or an overlay is there for all mods).
        static bool NotForPacks(string rel) {
            return SameName(ForgePath.Name(rel), "Nioh3.exe") || rel.IndexOf('/') < 0 && ClashReport.LoaderNames.Contains(rel);
        }

        string PackDest(string rel) { return NotForPacks(rel) ? null : SafeDest(rel); }

        static bool IsPluginRel(string rel) {
            return PackSplit.Depth(rel) == 1 && rel.StartsWith(PluginPrefix, StringComparison.OrdinalIgnoreCase) && rel.EndsWith(".dll", StringComparison.OrdinalIgnoreCase);
        }

        // `imported`: the mods taken, by their .asi in the pack; `outside`: files beside the pack's folder; `escaping`: names in the zip that
        // lead out of it (never unpacked). Returns what the message says about the files.
        string PlacePackFiles(string pack, PackSplit split, ICollection<string> imported, int outside, List<string> escaping, MirrorJournal j) {
            var files = split.Files.Where(p => p.Mods.Any(imported.Contains)).ToList();
            var nobody = split.Nobody.Concat(split.Files.Where(p => !p.Mods.Any(imported.Contains)).Select(p => p.File)).ToList();
            looseMods = LooseFiles(files.Select(p => p.Dest).ToList(), !ForgePath.Windows);
            var record = ReadPackFiles();
            var byKey = new Dictionary<string, PackFile>(StringComparer.OrdinalIgnoreCase);
            Action<string, string, string> note = (mod, rel, hash) => byKey[mod + "\t" + rel] = new PackFile { Mod = mod, Rel = rel, Hash = hash };
            foreach (var f in record) note(f.Mod, f.Rel, f.Hash);
            var made = new HashSet<string>(record.Where(f => f.IsFolder).Select(f => f.Rel), StringComparer.OrdinalIgnoreCase);
            var hashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var f in record.Where(f => !f.IsFolder)) hashes[f.Rel] = f.Hash;
            int copied = 0, there = 0;
            var taken = new List<string>();
            var refused = new List<string>(escaping);
            var shared = new List<string>();
            long total = 0;
            foreach (var part in files) {
                string source = Path.Combine(pack, ForgePath.Native(part.File)), dest = PackDest(part.Dest);
                if (IsLink(source) || dest == null) { refused.Add(part.File); continue; }
                long size = new FileInfo(source).Length;
                if (size > MaxBytes) { refused.Add(part.File); continue; }
                // No mod of its own to answer for it: another loader would load every .asi twice, whatever it is called.
                if (part.Mods.Count > 1 && part.File.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) && IsUltimateLoader(File.ReadAllBytes(source))) { refused.Add(part.File); continue; }
                total += size;
                if (total > MaxDropBytes) throw new IOException("That drop is larger than 4 GB. It does not look like one mod.");
                string rel = ModsName(part.Dest, looseMods(part.Dest));
                var mods = part.Mods.Where(imported.Contains).Select(ForgePath.Name).ToList();
                if (IsPluginRel(rel)) {  // off, like every new mod
                    try { ValidatePlugin(ForgePath.Name(rel)); } catch (IOException) { refused.Add(part.File); continue; }
                    if (!File.Exists(dest)) dest += Parked;
                }
                if (Directory.Exists(dest)) { taken.Add(part.File); continue; }
                bool isNew = !File.Exists(dest);
                if (isNew) {
                    for (string dir = ForgePath.Parent(rel); dir.Length > 0; dir = ForgePath.Parent(dir)) {
                        string full = SafeDest(dir);
                        if (full != null && !Directory.Exists(full)) made.Add(dir + "/");
                    }
                    EnsureDir(Path.GetDirectoryName(dest), j);
                    File.Copy(source, dest, false);
                    j.Created.Add(dest);
                    File.SetAttributes(dest, FileAttributes.Normal);  // a read-only one could not be removed again
                    hashes[rel] = RdbSkins.Sha256File(dest);
                    copied++;
                } else if (IsLink(dest) || !SameBytes(source, dest)) { taken.Add(part.File); continue; }
                else there++;
                // The same file of two mods is written down for both and goes with the last. What was there before is not ours to remove.
                // Its own .ini is asked about when the mod is deleted (CompanionConfigPath).
                string hash;
                if (mods.Any(m => SameName(rel, Path.GetFileNameWithoutExtension(m) + ".ini")) || !hashes.TryGetValue(rel, out hash)) continue;
                if (mods.Count > 1) shared.Add(part.File);
                foreach (string mod in mods) {
                    note(mod, rel, hash);
                    for (string dir = ForgePath.Parent(rel); dir.Length > 0; dir = ForgePath.Parent(dir))
                        if (made.Contains(dir + "/")) note(mod, dir + "/", "");
                }
            }
            WritePackFiles(byKey.Values.ToList());

            string text = (copied > 0 ? ", with " + Count(copied, "file") + " of theirs" : "") + (there > 0 ? ", " + Count(there, "file") + " already there" : "") + ").";
            if (shared.Count > 0) text += " Shared by several of these mods, and kept until the last of them is deleted: " + Count(shared.Count, "file") + " (" + Shorten(shared) + ").";
            int left = nobody.Count + outside;
            if (left > 0) text += " Not copied: " + Count(left, "file") + " that cannot be given to one mod" + (nobody.Count > 0 ? " (" + Shorten(nobody) + ")" : "") + ".";
            if (taken.Count > 0) text += " Not copied because another file has that name: " + Count(taken.Count, "file") + " (" + Shorten(taken) + ").";
            if (refused.Count > 0) text += " Not copied for safety: " + Count(refused.Count, "file") + " (" + Shorten(refused) + ").";
            return text;
        }

        // A later drop that is no pack brought these too (names below the game folder), so they no longer go with the pack's mods alone: they go with
        // the last of all their mods, or stay for good when no .asi of the drop can answer for them (a module, a plugin, plain files).
        void AlsoBrought(IEnumerable<string> rels, List<string> mods = null) {
            var record = ReadPackFiles();
            if (record.Count == 0) return;
            var brought = new HashSet<string>(rels, StringComparer.OrdinalIgnoreCase);
            var known = record.Where(f => !f.IsFolder && brought.Contains(f.Rel)).ToList();
            if (known.Count == 0) return;
            if (mods == null || mods.Count == 0 || brought.Any(r => IsPluginRel(r) || r.StartsWith("Mods/", StringComparison.OrdinalIgnoreCase))) {
                record.RemoveAll(known.Contains);
            } else {
                var folders = record.Where(f => f.IsFolder && known.Any(k => k.Rel.StartsWith(f.Rel, StringComparison.OrdinalIgnoreCase)));
                foreach (var f in known.Concat(folders).ToList())
                    foreach (string mod in mods)
                        if (!record.Any(r => SameName(r.Mod, mod) && SameName(r.Rel, f.Rel))) record.Add(new PackFile { Mod = mod, Rel = f.Rel, Hash = f.Hash });
            }
            WritePackFiles(record);
        }

        static string Count(int n, string what) { return n + " " + what + (n == 1 ? "" : "s"); }

        // With the mod go the files it brought, unless another mod brought them too or they were changed since (the player's settings, what the
        // mod saved).
        void DeletePackFiles(string mod, List<string> removed) {
            var record = ReadPackFiles();
            var mine = record.Where(f => SameName(f.Mod, mod)).ToList();
            if (mine.Count == 0) return;
            record.RemoveAll(f => SameName(f.Mod, mod));
            var shared = new HashSet<string>(record.Select(f => f.Rel), StringComparer.OrdinalIgnoreCase);
            looseMods = rel => rel.StartsWith("mods/", StringComparison.Ordinal);  // written down the way it was placed
            int gone = 0, kept = 0;
            foreach (var f in mine.Where(f => !f.IsFolder && !shared.Contains(f.Rel))) {
                string path = PackDest(f.Rel);
                if (path == null) continue;
                foreach (string file in IsPluginRel(f.Rel) ? new[] { path, path + Parked } : new[] { path }) {
                    if (!File.Exists(file) || IsLink(file)) continue;
                    try {
                        if (!SameName(RdbSkins.Sha256File(file), f.Hash)) { kept++; continue; }
                        File.Delete(file);
                        gone++;
                    } catch (IOException) { kept++; } catch (UnauthorizedAccessException) { kept++; }
                }
            }
            foreach (var f in mine.Where(f => f.IsFolder && !shared.Contains(f.Rel)).OrderByDescending(f => f.Rel.Length)) {
                string dir = SafeDest(f.Rel.TrimEnd('/'));
                try { if (dir != null && Directory.Exists(dir) && !IsLink(dir) && !Directory.EnumerateFileSystemEntries(dir).Any()) Directory.Delete(dir); }
                catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
            WritePackFiles(record);
            if (gone > 0) removed.Add(Count(gone, "file") + " that came with it");
            if (kept > 0) removed.Add("kept " + Count(kept, "file") + " changed since");
        }
    }
}
