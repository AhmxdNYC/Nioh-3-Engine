using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // What a .rar says about itself: its other parts, a password, and the size and checksum of every file in it. Another program unpacks it
    // (ArchiveTools), and Windows' own one gives wrong files for an archive of several parts without an error.
    sealed class RarFile {
        sealed class Item { public string Name; public long Size; public string Crc; }  // Size -1, Crc null: the archive does not say

        static readonly Regex NewName = new Regex(@"^(.*\.part)(\d+)(\.rar)$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

        public IList<string> Parts { get; private set; }  // the files, the first part first
        public bool HasParts { get; private set; }
        public bool Password { get; private set; }
        bool readable = true, more;                       // more: the last part that is here says that another one follows
        readonly List<Item> items = new List<Item>();

        RarFile() { Parts = new List<string>(); }

        // Throws when a part is not there.
        public static RarFile Open(string archive) {
            var rar = new RarFile();
            string folder = Path.GetDirectoryName(archive), name = Path.GetFileName(archive);
            var here = Directory.GetFiles(folder).Select(Path.GetFileName).ToList();
            Func<string, string> find = n => here.Contains(n) ? n : here.FirstOrDefault(h => h.Equals(n, StringComparison.OrdinalIgnoreCase));
            Func<int, string> named;
            Match m = NewName.Match(name);
            if (m.Success) {
                int digits = m.Groups[2].Length;
                named = i => m.Groups[1].Value + (i + 1).ToString(CultureInfo.InvariantCulture).PadLeft(digits, '0') + m.Groups[3].Value;
            } else {
                string start = Path.GetFileNameWithoutExtension(name);
                named = i => i == 0 ? name : start + "." + (char)('r' + (i - 1) / 100) + ((i - 1) % 100).ToString("00", CultureInfo.InvariantCulture);
            }
            rar.HasParts = m.Success || find(named(1)) != null;
            for (int i = 0; i < 900; i++) {
                string part = find(named(i));
                if (part == null) {
                    if (i == 0) throw new IOException("The first part of this archive, " + named(0) + ", is missing. Put all its parts in one folder and try again.");
                    if (rar.more) throw new IOException("A part of this archive, " + named(i) + ", is missing. Put all its parts in one folder and try again.");
                    break;
                }
                rar.Parts.Add(Path.Combine(folder, part));
                rar.more = false;
                try { rar.Read(rar.Parts[i]); }
                catch (EndOfStreamException) { rar.readable = false; }  // the program that unpacks it has the last word
                if (rar.Password || !rar.HasParts) break;
            }
            return rar;
        }

        // Of an archive in parts only the first one is a mod to install, when that is there too.
        public static string[] WithoutLaterParts(string[] paths) {
            var names = new HashSet<string>(paths.Where(p => p != null), StringComparer.OrdinalIgnoreCase);
            return paths.Where(p => {
                if (p == null) return true;
                Match m = NewName.Match(p);
                if (m.Success) {
                    int number;
                    if (!int.TryParse(m.Groups[2].Value, out number) || number <= 1) return true;
                    return !names.Contains(m.Groups[1].Value + "1".PadLeft(m.Groups[2].Length, '0') + m.Groups[3].Value);
                }
                return !(Regex.IsMatch(p, @"\.[r-z]\d\d$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant) && names.Contains(p.Substring(0, p.Length - 4) + ".rar"));
            }).ToArray();
        }

        // Whether every file came out as the archive has it. By size and checksum, not by name: old archives write names in several ways.
        public bool CameOut(string folder) {
            if (!readable) return true;
            var sizes = new HashSet<long>(items.Select(i => i.Size));
            var files = new Dictionary<string, int>();
            foreach (string file in Files(folder)) {
                long size = new FileInfo(file).Length;
                if (!sizes.Contains(size) && !sizes.Contains(-1)) continue;
                string crc = OutfitOverlay.Crc32(file).ToUpperInvariant();
                foreach (string key in new[] { size + " " + crc, size + " ", "-1 " + crc, "-1 " }) {
                    int had;
                    files.TryGetValue(key, out had);
                    files[key] = had + 1;
                }
            }
            return items.GroupBy(i => i.Size + " " + i.Crc).All(g => files.ContainsKey(g.Key) && files[g.Key] >= g.Count());
        }

        static IEnumerable<string> Files(string folder) {
            foreach (string path in Directory.GetFileSystemEntries(folder)) {
                if (AtomicIo.IsLink(path)) continue;
                if (!Directory.Exists(path)) yield return path;
                else foreach (string file in Files(path)) yield return file;
            }
        }

        void Add(string name, long size, uint? crc) {
            items.RemoveAll(i => i.Name == name);  // twice in it: the later one is on the disk in the end
            items.Add(new Item { Name = name, Size = size, Crc = crc == null ? null : crc.Value.ToString("X8", CultureInfo.InvariantCulture) });
        }

        // ---- one part

        void Read(string path) {
            using (var from = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                byte[] mark = Take(from, 7);
                if (Encoding.ASCII.GetString(mark, 0, 4) != "Rar!" || mark[4] != 0x1A || mark[5] != 7) { readable = false; return; }
                if (mark[6] == 0) Read4(from);
                else if (mark[6] == 1 && from.ReadByte() == 0) Read5(from);
                else readable = false;
            }
        }

        static byte[] Take(Stream from, long count) {
            if (count < 0 || count > 1 << 22) throw new EndOfStreamException();  // no head of a real archive is that large
            var data = new byte[count];
            for (int have = 0; have < count; ) {
                int read = from.Read(data, have, (int)count - have);
                if (read == 0) throw new EndOfStreamException();
                have += read;
            }
            return data;
        }

        static void Skip(Stream from, long count) {
            if (count < 0 || count > from.Length - from.Position) throw new EndOfStreamException();
            from.Position += count;
        }

        void Read4(Stream from) {
            while (from.Position < from.Length) {
                byte[] head = Take(from, 7);
                int type = head[2], flags = BitConverter.ToUInt16(head, 3);
                byte[] rest = Take(from, BitConverter.ToUInt16(head, 5) - 7);
                bool file = type == 0x74;
                if (type == 0x73) {
                    if ((flags & 1) != 0) HasParts = true;
                    if ((flags & 0x80) != 0) { Password = true; return; }
                } else if (type == 0x7B) {
                    more = (flags & 1) != 0;
                    return;
                }
                long data = 0;
                if (file || type == 0x7A || (flags & 0x8000) != 0) {
                    if (rest.Length < 4) throw new EndOfStreamException();
                    data = BitConverter.ToUInt32(rest, 0);
                }
                if (file || type == 0x7A) {
                    int name = (flags & 0x100) != 0 ? 33 : 25;
                    if (rest.Length < name + BitConverter.ToUInt16(rest, 19)) throw new EndOfStreamException();
                    long size = BitConverter.ToUInt32(rest, 4);
                    if ((flags & 0x100) != 0) {
                        data |= (long)BitConverter.ToUInt32(rest, 25) << 32;
                        size |= (long)BitConverter.ToUInt32(rest, 29) << 32;
                    }
                    if ((flags & 0x100) == 0 && size == uint.MaxValue) size = -1;
                    if (file) {
                        more = (flags & 2) != 0;
                        if ((flags & 4) != 0) Password = true;
                        bool folder = (flags & 0xE0) == 0xE0, link = rest[8] == 3 && (BitConverter.ToUInt32(rest, 21) & 0xF000) == 0xA000, older = (flags & 0x800) != 0;
                        // Of a file in several parts, the last piece has the checksum of the whole.
                        if (!more && !folder && !link && !older)
                            Add(Encoding.GetEncoding("ISO-8859-1").GetString(rest, name, BitConverter.ToUInt16(rest, 19)), size, BitConverter.ToUInt32(rest, 9));
                    }
                }
                Skip(from, data);
            }
        }

        static ulong Number(byte[] data, ref int at) {
            ulong value = 0;
            for (int shift = 0; shift < 64; shift += 7) {
                if (at >= data.Length) break;
                byte b = data[at++];
                value |= (ulong)(b & 0x7F) << shift;
                if ((b & 0x80) == 0) return value;
            }
            throw new EndOfStreamException();
        }

        void Read5(Stream from) {
            while (from.Position < from.Length) {
                Take(from, 4);  // the checksum of the head
                var length = new List<byte>();
                do { length.Add(Take(from, 1)[0]); } while ((length.Last() & 0x80) != 0 && length.Count < 10);
                int at = 0;
                byte[] head = Take(from, (long)Number(length.ToArray(), ref at));
                at = 0;
                ulong type = Number(head, ref at), flags = Number(head, ref at);
                long extra = (flags & 1) != 0 ? (long)Number(head, ref at) : 0, data = (flags & 2) != 0 ? (long)Number(head, ref at) : 0;
                if (extra < 0 || extra > head.Length - at) throw new EndOfStreamException();
                if (type == 4) { Password = true; return; }
                if (type == 1 && (Number(head, ref at) & 1) != 0) HasParts = true;
                if (type == 5) { more = (Number(head, ref at) & 1) != 0; return; }
                if (type == 2) {
                    more = (flags & 0x10) != 0;
                    ulong about = Number(head, ref at);
                    long size = (long)Number(head, ref at);
                    Number(head, ref at);  // attributes
                    if ((about & 2) != 0) at += 4;
                    uint? crc = null;
                    if ((about & 4) != 0) {
                        if (at + 4 > head.Length) throw new EndOfStreamException();
                        crc = BitConverter.ToUInt32(head, at);
                        at += 4;
                    }
                    Number(head, ref at);  // how it is packed, and on which system
                    Number(head, ref at);
                    int name = (int)Number(head, ref at);
                    if (name < 0 || name > head.Length - at) throw new EndOfStreamException();
                    string called = Encoding.UTF8.GetString(head, at, name);
                    bool other = (about & 1) != 0;  // a folder, a link or an older version: no file of its own comes out
                    for (at = head.Length - (int)extra; at < head.Length; ) {
                        long end = (long)Number(head, ref at);
                        end += at;
                        if (end <= at || end > head.Length) throw new EndOfStreamException();
                        ulong kind = Number(head, ref at);
                        if (kind == 1) Password = true;
                        if (kind == 4 || kind == 5) other = true;
                        at = (int)end;
                    }
                    if (!more && !other) Add(called, (about & 8) != 0 ? -1 : size, crc);
                }
                Skip(from, data);
            }
        }
    }
}
