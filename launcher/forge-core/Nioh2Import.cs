using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace Shrine {
    // A dropped Nioh 1 or Nioh 2 outfit mod is converted (Nioh2Convert.cs) and then imported like every other outfit.
    public sealed partial class Library {
        // False: not a mod of these games, nothing was done. One that cannot be converted throws with the reason.
        internal bool TryImportNioh2(string path, out SkinImportResult skin, out Nioh2Convert.Report report) {
            skin = null; report = null;
            string dir = path, owned = null, made = null;
            try {
                if (File.Exists(path)) {
                    if (!RdbSkins.IsSupportedArchive(path) || !MayBeNioh2(path)) return false;
                    owned = Path.Combine(Path.GetTempPath(), "shrine-n2-" + Guid.NewGuid().ToString("N"));
                    RdbSkins.ExtractArchiveSafe(path, owned);
                    dir = owned;
                }
                if (!Directory.Exists(dir) || AtomicIo.IsLink(dir) || !Nioh2Mod.LooksLike(Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories))) return false;
                string name = Path.GetFileName(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
                name = RdbSkins.CleanSkinDisplayName(owned == null ? name : Path.GetFileNameWithoutExtension(name));
                made = Path.Combine(Path.GetTempPath(), "shrine-n2out-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(made);
                // two outfits on one armor cannot both be on; an earlier import of the same mod does not count
                var used = new HashSet<uint>(RdbSkins.ReadAll(Root).Where(s => !s.DisplayName.StartsWith(name, StringComparison.OrdinalIgnoreCase)).SelectMany(s => s.AssetHashes));
                try { report = Nioh2Convert.Run(Root, dir, name, made, used.Contains); }
                catch (NotNioh2Exception) { return false; }
                skin = RdbSkins.ImportSkin(Root, made, report.Game);
                return true;
            } finally {
                if (owned != null) DeleteCreated(owned);
                if (made != null) DeleteCreated(made);
            }
        }

        // A zip tells its names at once; the other kinds have to be unpacked first.
        static bool MayBeNioh2(string archive) {
            if (!archive.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) return true;
            try { using (var z = ZipFile.OpenRead(archive)) return Nioh2Mod.LooksLike(z.Entries.Select(e => e.FullName)); }
            catch (InvalidDataException) { return false; }
        }
    }
}
