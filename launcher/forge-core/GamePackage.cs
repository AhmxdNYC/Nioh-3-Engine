using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace Shrine {
    // Reads single files out of the player's own package\ (root.rdb, root.rdx, *.fdata), by their number. Read only.
    public sealed class GamePackage {
        const long MaxFile = 512L << 20;
        readonly string dir;
        readonly Dictionary<uint, RdbSkins.VanillaRdbEntry> entries;
        readonly Dictionary<ushort, string> files;

        public GamePackage(string root, IEnumerable<uint> wanted) {
            dir = EngineLayout.At(root, "package");
            string rdb = Path.Combine(dir, "root.rdb"), rdx = Path.Combine(dir, "root.rdx");
            if (!File.Exists(rdb) || !File.Exists(rdx)) throw new IOException("Nioh 3's own files were not found. Choose the Nioh 3 game folder first.");
            // an older Mod Forge changed these two and kept the originals beside them
            if (File.Exists(rdb + RdbSkins.OrigSuffix) && File.Exists(rdx + RdbSkins.OrigSuffix)) { rdb += RdbSkins.OrigSuffix; rdx += RdbSkins.OrigSuffix; }
            else RdbSkins.SourceIndex(rdb, rdx, out rdb, out rdx);
            entries = RdbSkins.IndexVanillaRdbEntries(File.ReadAllBytes(rdb), new HashSet<uint>(wanted));
            files = RdbSkins.ParseRdx(File.ReadAllBytes(rdx)).GroupBy(x => x.Item1).ToDictionary(g => g.Key, g => RdbSkins.FdataName(g.First().Item2));
        }

        public bool Has(uint hash) {
            RdbSkins.VanillaRdbEntry e;
            return entries.TryGetValue(hash, out e) && e.HasOrigLoc && files.ContainsKey(e.OrigFdataIndex) && File.Exists(Path.Combine(dir, files[e.OrigFdataIndex]));
        }

        public byte[] Read(uint hash) {
            if (!Has(hash)) throw new IOException("Nioh 3's file 0x" + hash.ToString("X8") + " was not found.");
            var e = entries[hash];
            using (var f = File.OpenRead(Path.Combine(dir, files[e.OrigFdataIndex])))
            using (var r = new BinaryReader(f)) {
                if (e.OrigFdataOffset < 0 || e.OrigFdataOffset + 56 > f.Length) throw Bad(hash);
                f.Seek(e.OrigFdataOffset, SeekOrigin.Begin);
                byte[] h = r.ReadBytes(56);
                if (h.Length < 56 || BitConverter.ToUInt32(h, 0) != 0x4B524449) throw Bad(hash);
                long entry = BitConverter.ToInt64(h, 8), stored = BitConverter.ToInt64(h, 16), size = BitConverter.ToInt64(h, 24);
                int how = (int)(BitConverter.ToUInt32(h, 44) >> 20 & 63);
                if (size < 0 || size > MaxFile || stored < 0 || entry - stored < 48 || e.OrigFdataOffset + entry > f.Length) throw Bad(hash);
                f.Seek(e.OrigFdataOffset + entry - stored, SeekOrigin.Begin);   // names and notes lie between the header and the contents
                if (how != 1 && how != 4) {
                    byte[] plain = r.ReadBytes((int)size);
                    if (plain.Length != size) throw Bad(hash);
                    return plain;
                }
                var ms = new MemoryStream((int)size);
                while (ms.Length < size) {
                    int n = how == 4 ? r.ReadUInt16() : r.ReadInt32();
                    if (how == 4) r.ReadBytes(8);
                    if (n <= 2) throw Bad(hash);
                    byte[] z = r.ReadBytes(n);
                    using (var d = new DeflateStream(new MemoryStream(z, 2, z.Length - 2), CompressionMode.Decompress)) d.CopyTo(ms);
                    if (ms.Length > size) throw Bad(hash);
                }
                return ms.ToArray();
            }
        }
        static IOException Bad(uint hash) { return new IOException("Nioh 3's file 0x" + hash.ToString("X8") + " could not be read."); }
    }
}
