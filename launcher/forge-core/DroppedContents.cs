using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // One thing of a drop. Explorer's view into a zip gives no files, only names ("Pack\sub\a.asi") and their contents while the drop goes on:
    // then Path is null.
    public sealed class DroppedItem {
        public string Path;
        public string Name;
        public Func<Stream> Open;
    }

    public sealed partial class DroppedFiles {
        internal static long MostBytes = Library.MaxDropBytes;  // a test: less

        // To be called while the drop is still going on. Contents are written into a folder of ours. All of it or an IOException: half a mod
        // is worse than none.
        public static DroppedFiles Keep(IList<DroppedItem> items, string gameRoot, Action<string> slow) { return Keep(items, gameRoot, slow, TempFolders()); }
        internal static DroppedFiles Keep(IList<DroppedItem> items, string gameRoot, Action<string> slow, IList<string> temps) {
            var given = items.Where(i => !string.IsNullOrEmpty(i.Path)).Select(i => i.Path).ToList();
            var contents = items.Where(i => string.IsNullOrEmpty(i.Path) && i.Open != null).ToList();
            var it = Keep(given, gameRoot, slow, temps);
            if (contents.Count == 0) return it;
            try { it.Write(contents, temps[0], slow); }
            catch (Exception) { it.Dispose(); throw; }
            return it;
        }

        void Write(List<DroppedItem> contents, string temp, Action<string> slow) {
            if (contents.Count > Library.MaxDropFiles) throw new IOException("That drop has more than " + Library.MaxDropFiles + " files. It does not look like one mod.");
            var names = contents.Select(c => SafeRel(c.Name)).ToList();  // all of them before the first one is written
            var above = new HashSet<string>(names.SelectMany(Above), StringComparer.OrdinalIgnoreCase);
            RemoveOld(temp);
            string to = Path.Combine(NewFolder(temp), Library.UnnamedPick);
            Directory.CreateDirectory(to);
            var top = new List<string>();
            long total = 0;
            bool told = false;
            for (int i = 0; i < contents.Count; i++) {
                if (names[i].EndsWith("/", StringComparison.Ordinal) || above.Contains(names[i])) continue;  // a folder: it is made with what is in it
                string target = Path.Combine(to, names[i].Replace('/', Path.DirectorySeparatorChar));
                if (!ForgePath.Below(to, target)) throw Unsafe(names[i]);
                if (File.Exists(target)) throw new IOException("\"" + names[i] + "\" is in that drop twice.");
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                Copy(contents[i].Open, names[i], target, delegate(int more) {
                    total += more;
                    if (total > MostBytes) throw new IOException("That drop is larger than 4 GB. It does not look like one mod.");
                    if (told || total < SlowBytes || slow == null) return;
                    told = true;
                    slow("Unpacking what was dropped...");
                });
                string first = Path.Combine(to, names[i].Split('/')[0]);
                if (!top.Contains(first)) top.Add(first);
            }
            foreach (string t in top) Paths.Add(t);
        }

        static void Copy(Func<Stream> open, string name, string target, Action<int> copied) {
            Stream from;
            try { from = open(); } catch (Exception e) { throw Unreadable(name, e); }
            if (from == null) throw Unreadable(name, null);
            using (from)
            using (var file = new FileStream(target, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                var part = new byte[1 << 20];
                while (true) {
                    int n;
                    try { n = from.Read(part, 0, part.Length); } catch (Exception e) { throw Unreadable(name, e); }  // Windows has many kinds of error here
                    if (n <= 0) return;
                    copied(n);
                    file.Write(part, 0, n);
                }
            }
        }

        // The name as "a/b/c", or an IOException when it could lead out of our folder, or to something else than a file in it.
        static string SafeRel(string name) {
            string rel = (name ?? "").Replace('\\', '/');
            var parts = (rel.EndsWith("/", StringComparison.Ordinal) ? rel.Substring(0, rel.Length - 1) : rel).Split('/');
            // "" is a rooted path, ':' a drive letter; Windows drops dots and spaces at the end, so ".. " would be ".."
            if (parts.Any(p => p.Length == 0 || p.IndexOfAny(ForgePath.BadNameChars) >= 0 || p.EndsWith(".", StringComparison.Ordinal) || p.EndsWith(" ", StringComparison.Ordinal))) throw Unsafe(name);
            return rel;
        }

        static IEnumerable<string> Above(string rel) {
            for (int at = rel.IndexOf('/'); at > 0; at = rel.IndexOf('/', at + 1)) yield return rel.Substring(0, at);
        }

        static IOException Unsafe(string name) { return new IOException("\"" + name + "\" is not a safe file name, so nothing of that drop was added."); }
        static IOException Unreadable(string name, Exception why) {
            return new IOException("\"" + name + "\" could not be read out of the archive" + (why == null ? "" : " (" + why.Message.TrimEnd(' ', '.', '\r', '\n') + ")") + ". Unpack the archive first, then drop its files here.", why);
        }
    }
}
