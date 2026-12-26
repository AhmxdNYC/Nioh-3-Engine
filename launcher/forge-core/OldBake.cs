using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Shrine {
    // Up to 2.0.27 outfit mods were written into the game's own package\root.rdb / root.rdx (originals kept beside them as
    // *.shrine-orig) and archive\ (layer 31). This puts the original files back, once, before outfits move to the overlay
    // (OutfitOverlay.cs). Every step is checked by hash. When it cannot be sure, it changes nothing and says what to do.
    public static class OldBake {
        const string Help = " Nothing was changed. In Steam: Nioh 3, Properties, Installed Files, Verify integrity. Then open Mod Forge again.";

        static string Pkg(string root) { return EngineLayout.At(root, "package"); }
        static string StatePath(string root) { return Path.Combine(Pkg(root), RdbSkins.StateFileName); }
        static readonly string[] Names = { "root.rdb", "root.rdx" };

        public static bool Present(string root) {
            string p = Pkg(root);
            return File.Exists(StatePath(root)) || Names.Any(n => File.Exists(Path.Combine(p, n + RdbSkins.OrigSuffix))) || BodyPartMasks.OldLayerPresent(root);
        }

        // Returns true when it put something back. Throws an IOException with a plain sentence when it can't.
        public static bool Restore(string root) {
            string pkg = Pkg(root), sp = StatePath(root);
            string[] real = Names.Select(n => Path.Combine(pkg, n)).ToArray(), orig = real.Select(r => r + RdbSkins.OrigSuffix).ToArray();
            if (!File.Exists(sp) && !orig.Any(File.Exists)) return BodyPartMasks.RemoveOldLayer(root);
            foreach (string p in real.Concat(orig).Concat(new[] { sp }))
                if (File.Exists(p) && AtomicIo.IsLink(p)) throw new IOException(ForgePath.Shown("package\\") + Path.GetFileName(p) + " is a link." + Help);
            var st = RdbSkins.LoadRdbState(sp);
            string[] was = { st.OrigRdbSha256, st.OrigRdxSha256 }, baked = { st.PatchedRdbSha256, st.PatchedRdxSha256 };

            // decide for both files before touching either
            var put = new bool[2];
            for (int i = 0; i < 2; i++) {
                string now = RdbSkins.Sha256File(real[i]), kept = File.Exists(orig[i]) ? RdbSkins.Sha256File(orig[i]) : "";
                if (Same(now, was[i]) || Same(now, kept)) continue;                    // already the original
                if (Same(now, baked[i])) {
                    if (kept.Length == 0) throw new IOException(ForgePath.Shown("The original package\\") + Names[i] + " that outfit mods replaced is gone." + Help);
                    if (was[i].Length > 0 && !Same(kept, was[i])) throw new IOException(ForgePath.Shown("The saved original of package\\") + Names[i] + " is damaged." + Help);
                    put[i] = true;
                } else if (baked[i].Length == 0) {
                    // the state file is lost: the file is ours only when what it adds to the original are data files of our own outfits
                    List<string> added;
                    int k = Ours(root, orig[1], real[1], out added);
                    if (k < 0 || (k == 1 && kept.Length == 0)) throw new IOException(ForgePath.Shown("Mod Forge cannot tell whether package\\") + Names[i] + " is the original." + Help);
                    put[i] = k == 1;
                    if (put[i]) st.ManagedFdatas = st.ManagedFdatas.Concat(added).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
                } else if (RdbSkins.FdataNames(File.ReadAllBytes(real[1])).Any(n => st.ManagedFdatas.Contains(n, StringComparer.OrdinalIgnoreCase))) {
                    // changed since, and root.rdx still names our outfits' files: another tool's edit, neither an original nor ours
                    throw new IOException(ForgePath.Shown("Another program changed package\\") + Names[i] + " while outfits were in it." + Help);
                }                                                                       // else: Steam wrote a newer one; that is the original now
            }
            var vanilla = new HashSet<string>(RdbSkins.FdataNames(File.ReadAllBytes(put[1] ? orig[1] : real[1])), StringComparer.OrdinalIgnoreCase);
            if (vanilla.Count == 0) throw new IOException(ForgePath.Shown("package\\root.rdx cannot be read.") + Help);
            BodyPartMasks.RemoveOldLayer(root);
            for (int i = 0; i < 2; i++) {
                if (!put[i]) continue;
                AtomicIo.WriteBytesAtomic(pkg, real[i], File.ReadAllBytes(orig[i]), Names[i] + " is a link.");
                if (!Same(RdbSkins.Sha256File(real[i]), RdbSkins.Sha256File(orig[i]))) throw new IOException(ForgePath.Shown("package\\") + Names[i] + " could not be put back; its original is still there as " + Names[i] + RdbSkins.OrigSuffix + ".");
            }
            // both are originals from here on: the copies, our data files and the state file can go (state last: a crash before
            // that only repeats this)
            foreach (string fn in st.ManagedFdatas) {
                string fp = Path.Combine(pkg, Path.GetFileName(fn));
                if (vanilla.Contains(Path.GetFileName(fn)) || !fn.EndsWith(".fdata", StringComparison.OrdinalIgnoreCase)) continue;
                if (File.Exists(fp) && !AtomicIo.IsLink(fp)) File.Delete(fp);
            }
            foreach (string o in orig) if (File.Exists(o)) File.Delete(o);
            if (File.Exists(sp)) File.Delete(sp);
            try { ActivityLog.Record(root, "OUTFITS_RESTORED", "the game's own root.rdb / root.rdx are back (" + (put[0] || put[1] ? "from the saved originals, checked" : "they already were the originals")
                + "); outfits are served from Mods\\Outfits\\overlay now"); } catch { }
            return true;
        }

        static bool Same(string a, string b) { return !string.IsNullOrEmpty(a) && string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }

        // 1 = root.rdx is the saved original plus our outfits' data files, 0 = it has nothing of ours (a new original), -1 = unknown
        static int Ours(string root, string origRdx, string rdx, out List<string> more) {
            more = new List<string>();
            if (!File.Exists(origRdx)) return -1;
            var had = new HashSet<string>(RdbSkins.FdataNames(File.ReadAllBytes(origRdx)), StringComparer.OrdinalIgnoreCase);
            more = RdbSkins.FdataNames(File.ReadAllBytes(rdx)).Where(n => !had.Contains(n)).ToList();
            if (more.Count == 0) return 0;
            var own = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var s in RdbSkins.ReadAll(root)) {
                own.Add(RdbSkins.FdataName(s.FdataHash));
                own.Add(RdbSkins.FdataName(RdbSkins.ComputeDeterministicSkinFdataHash(s.Slug, null)));
            }
            int n2 = more.Count(own.Contains);
            return n2 == more.Count ? 1 : n2 == 0 && !more.Any(m => m.StartsWith("0xf", StringComparison.OrdinalIgnoreCase)) ? 0 : -1;
        }
    }
}
