using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    static partial class Verify {
        // Made-up .rar files without packing: files of name -> bytes, in parts of that many bytes. The names of the parts, first one first.
        static string[] MakeRar5(string start, int room, bool password, params KeyValuePair<string, byte[]>[] files) {
            Func<long, byte[]> num = n => { var o = new List<byte>(); do { o.Add((byte)((n & 127) | (n > 127 ? 128L : 0L))); n >>= 7; } while (n > 0); return o.ToArray(); };
            Func<byte[][], byte[]> join = all => all.SelectMany(x => x).ToArray();
            Func<int, int, byte[], byte[], byte[]> block = (type, flags, body, data) => {
                byte[] head = join(new[] { num(type), num(flags | (data.Length > 0 ? 2 : 0)), data.Length > 0 ? num(data.Length) : data, body });
                head = join(new[] { num(head.Length), head });
                return join(new[] { BitConverter.GetBytes(CrcOf(head)), head, data });
            };
            Func<int, List<byte>> begin = i => new List<byte>(join(new[] { new byte[] { 0x52, 0x61, 0x72, 0x21, 0x1A, 7, 1, 0 }, block(1, 0, i == 0 ? num(room < 1 << 28 ? 1 : 0) : join(new[] { num(3), num(i) }), new byte[0]) }));
            return MakeParts(room, files, begin, (name, all, piece, first, last) => {
                byte[] n = Encoding.UTF8.GetBytes(name), extra = password ? new byte[] { 2, 1, 0 } : new byte[0];
                byte[] body = join(new[] { num(4), num(all.Length), num(0x20), BitConverter.GetBytes(CrcOf(last ? all : piece)), num(0), num(0), num(n.Length), n, extra });
                int flags = (first ? 0 : 8) | (last ? 0 : 16) | (password ? 1 : 0);
                if (!password) return block(2, flags, body, piece);
                byte[] head = join(new[] { num(2), num(flags | 2), num(extra.Length), num(piece.Length), body });
                head = join(new[] { num(head.Length), head });
                return join(new[] { BitConverter.GetBytes(CrcOf(head)), head, piece });
            }, last => block(5, 0, num(last ? 0 : 1), new byte[0]), i => start + (room < 1 << 28 ? ".part" + (i + 1) : "") + ".rar");
        }

        static string[] MakeRar4(string start, int room, bool password, params KeyValuePair<string, byte[]>[] files) {
            Func<int, int, byte[], byte[]> block = (type, flags, rest) => {
                byte[] head = new[] { (byte)type }.Concat(BitConverter.GetBytes((ushort)flags)).Concat(BitConverter.GetBytes((ushort)(7 + rest.Length))).Concat(rest).ToArray();
                return BitConverter.GetBytes((ushort)CrcOf(head)).Concat(head).ToArray();
            };
            Func<int, List<byte>> begin = i => new List<byte>(new byte[] { 0x52, 0x61, 0x72, 0x21, 0x1A, 7, 0 }.Concat(block(0x73, (room < 1 << 28 ? 1 : 0) | (i == 0 ? 0x100 : 0), new byte[6])));
            return MakeParts(room, files, begin, (name, all, piece, first, last) => {
                byte[] n = Encoding.ASCII.GetBytes(name);
                var rest = new MemoryStream();
                var w = new BinaryWriter(rest);
                w.Write(piece.Length); w.Write(all.Length); w.Write((byte)2); w.Write(CrcOf(last ? all : piece)); w.Write(0x5A210000); w.Write((byte)20); w.Write((byte)0x30); w.Write((ushort)n.Length); w.Write(0x20); w.Write(n);
                return block(0x74, 0x8000 | (first ? 0 : 1) | (last ? 0 : 2) | (password ? 4 : 0), rest.ToArray()).Concat(piece).ToArray();
            }, last => block(0x7B, last ? 0 : 1, new byte[0]), i => start + (i == 0 ? ".rar" : ".r" + (i - 1).ToString("00")));
        }

        delegate byte[] RarPiece(string name, byte[] all, byte[] piece, bool first, bool last);
        static string[] MakeParts(int room, KeyValuePair<string, byte[]>[] files, Func<int, List<byte>> begin, RarPiece piece, Func<bool, byte[]> end, Func<int, string> name) {
            var parts = new List<List<byte>> { begin(0) };
            int left = room;
            foreach (var f in files)
                for (int off = 0; off < f.Value.Length; ) {
                    if (left == 0) { parts.Last().AddRange(end(false)); parts.Add(begin(parts.Count)); left = room; }
                    byte[] some = f.Value.Skip(off).Take(left).ToArray();
                    parts.Last().AddRange(piece(f.Key, f.Value, some, off == 0, off + some.Length == f.Value.Length));
                    off += some.Length;
                    left -= some.Length;
                }
            parts.Last().AddRange(end(true));
            for (int i = 0; i < parts.Count; i++) File.WriteAllBytes(name(i), parts[i].ToArray());
            return parts.Select((p, i) => name(i)).ToArray();
        }

        static uint CrcOf(byte[] data) {
            uint c = 0xFFFFFFFF;
            foreach (byte b in data) { c ^= b; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? c >> 1 ^ 0xEDB88320 : c >> 1; }
            return ~c;
        }

        static void RarTests(string dir) {
            Directory.CreateDirectory(dir);
            var random = new Random(1);
            byte[] dll = new byte[250000], text = Encoding.ASCII.GetBytes(string.Concat(Enumerable.Repeat("[Mod]\nName=X\n", 30))), last = new byte[8000];
            random.NextBytes(dll);
            var files = new[] { new KeyValuePair<string, byte[]>("Mods/X/X.dll", dll), new KeyValuePair<string, byte[]>("Mods/X/manifest.ini", text), new KeyValuePair<string, byte[]>("Mods/X/last.txt", last) };
            Func<string, bool> right = to => files.All(f => File.Exists(Path.Combine(to, ForgePath.Native(f.Key))) && File.ReadAllBytes(Path.Combine(to, ForgePath.Native(f.Key))).SequenceEqual(f.Value));
            int n = 0;
            Func<string, string> unpack = archive => {  // "" = all files are right; "WRONG" = they are not and nobody said so
                string to = Path.Combine(dir, "to" + n++), error = ErrorOf(() => RdbSkins.ExtractArchiveSafe(archive, to));
                return error ?? (right(to) ? "" : "WRONG");
            };
            string[] five = MakeRar5(Path.Combine(dir, "five"), 100000, false, files), four = MakeRar4(Path.Combine(dir, "four"), 100000, false, files);
            string one5 = MakeRar5(Path.Combine(dir, "one5"), 1 << 28, false, files).Single(), one4 = MakeRar4(Path.Combine(dir, "one4"), 1 << 28, false, files).Single();
            Check(five.Length == 3 && four.Length == 3 && four[1].EndsWith(".r00"), "the made-up archives have three parts");
            Func<string, bool> fine = said => said == "" || said.StartsWith("Could not extract");
            foreach (string archive in new[] { five[0], four[0] }) {
                string said = unpack(archive);
                Check(fine(said), "a .rar in several parts comes out right or is refused (" + Path.GetFileName(archive) + "): " + (said == "" ? "right" : said));
            }
            foreach (string archive in new[] { one5, one4 }) {
                string said = unpack(archive);
                Check(ForgePath.Windows ? said == "" : fine(said), "a .rar in one part is unpacked (" + Path.GetFileName(archive) + "): " + (said == "" ? "right" : said));
            }
            // What the archive says, against what came out.
            string good = Path.Combine(dir, "good");
            foreach (var f in files) { string to = Path.Combine(good, ForgePath.Native(f.Key)); Directory.CreateDirectory(Path.GetDirectoryName(to)); File.WriteAllBytes(to, f.Value); }
            var all = new[] { five[0], five[2], four[0], one5, one4 }.Select(RarFile.Open).ToArray();
            Check(all.All(r => r.CameOut(good)) && all.Select(r => r.Parts.Count).SequenceEqual(new[] { 3, 3, 3, 1, 1 }) && all.Select(r => r.HasParts).SequenceEqual(new[] { true, true, true, false, false }) && all[1].Parts[0] == five[0], "every part leads to the whole archive");
            string bad = Path.Combine(good, "Mods", "X", "X.dll");
            dll[200000] ^= 1;
            File.WriteAllBytes(bad, dll);
            Check(all.All(r => !r.CameOut(good)), "one other byte in one file is seen");
            dll[200000] ^= 1;
            File.WriteAllBytes(bad, dll);
            File.Delete(Path.Combine(good, "Mods", "X", "last.txt"));
            Check(all.All(r => !r.CameOut(good)), "and a file that is missing");

            string locked5 = MakeRar5(Path.Combine(dir, "locked5"), 1 << 28, true, files).Single(), locked4 = MakeRar4(Path.Combine(dir, "locked4"), 1 << 28, true, files).Single();
            var time = System.Diagnostics.Stopwatch.StartNew();
            Check(unpack(locked5) == ArchiveTools.PasswordText && unpack(locked4) == ArchiveTools.PasswordText && time.ElapsedMilliseconds < 5000, "an archive with a password says so at once: " + unpack(locked5));

            Check(RarFile.WithoutLaterParts(five.Concat(four).Concat(new[] { one5, "x.part2.rar", "y.r00", null }).ToArray()).SequenceEqual(new[] { five[0], four[0], one5, "x.part2.rar", "y.r00", null }), "all parts dropped at once are one mod");
            File.Delete(five[2]);
            File.Delete(four[1]);
            Check(unpack(five[0]).Contains("five.part3.rar, is missing") && unpack(four[0]).Contains("four.r00, is missing"), "a missing part is named: " + unpack(five[0]));
            File.Delete(five[0]);
            Check(unpack(five[1]).Contains("first part of this archive, five.part1.rar, is missing"), "also the first one");
            File.WriteAllBytes(one5, File.ReadAllBytes(one5).Take(150000).ToArray());
            string cut = unpack(one5);
            Check(cut.StartsWith("Could not extract one5.rar"), "an archive that was cut off is refused: " + cut);
        }

        static void ArchiveTests(string temp) {
            Func<string, bool, string[]> linux = (name, parts) => ArchiveTools.For(name, "/tmp/my mods", parts, false, p => true).Select(c => c.Start.FileName + " " + c.Start.Arguments).ToArray();
            Func<string, bool, string> windows = (name, parts) => string.Join(" ", ArchiveTools.For(name, "C:\\x", parts, true, p => true).Select(c => c.Start.FileName.Split('\\', '/').Last()).Distinct().ToArray());
            Check(linux("/d/a b.7z", false).SequenceEqual(new[] { "bsdtar -xf \"/d/a b.7z\" -C \"/tmp/my mods\"", "7z x -y -p- \"-o/tmp/my mods\" \"/d/a b.7z\"", "7zz x -y -p- \"-o/tmp/my mods\" \"/d/a b.7z\"", "7za x -y -p- \"-o/tmp/my mods\" \"/d/a b.7z\"" }), "Linux: a .7z is unpacked by the program that is there");
            Check(linux("/d/a.RAR", false).First() == "unrar x -y -p- /d/a.RAR \"/tmp/my mods/\"" && linux("/d/a.rar", false).Last().StartsWith("bsdtar") && windows("a.rar", false) == "UnRAR.exe 7z.exe tar.exe", "a .rar: unrar first, bsdtar last");
            Check(!linux("/d/a.rar", true).Any(c => c.StartsWith("bsdtar")) && linux("/d/a.rar", true).Length == 4 && windows("a.rar", true) == "UnRAR.exe 7z.exe", "a .rar in several parts: never bsdtar, which is also Windows' tar.exe");
            Check(ArchiveTools.For("/d/a.7z", "/tmp/x", false, false, p => p == "7zz").Single().Start.FileName == "7zz", "only programs that are there are tried");
            Func<string, bool, bool, string[], string> advice = ArchiveTools.Advice;
            Check(advice("a.rar", false, false, new[] { "7z" }).StartsWith("install unrar,") && advice("a.7z", false, false, new string[0]).StartsWith("install bsdtar or 7z") && advice("a.rar", true, true, new string[0]).Contains("several parts: install 7-Zip")
                && advice("a.rar", true, true, new[] { "C:\\7-Zip\\7z.exe" }) == "unpack it yourself and drop the folder", "the advice names a program that can do it and is not here");
            Func<string, string, string> locale = (name, value) => {
                var info = new System.Diagnostics.ProcessStartInfo("x");
                foreach (string n in new[] { "LC_ALL", "LC_CTYPE", "LANG" }) info.EnvironmentVariables.Remove(n);
                if (name != null) info.EnvironmentVariables[name] = value;
                ArchiveTools.Locale(info);
                return info.EnvironmentVariables.ContainsKey("LC_ALL") ? info.EnvironmentVariables["LC_ALL"] : null;
            };
            Check(locale("LC_ALL", "C") == "C.UTF-8" && locale("LANG", "POSIX") == "C.UTF-8" && locale(null, null) == "C.UTF-8" && string.IsNullOrEmpty(locale("LANG", "de_DE.UTF-8")) && locale("LC_ALL", "ja_JP.utf8") == "ja_JP.utf8", "the program gets a UTF-8 locale when there is none, for names with other letters");
            RarTests(Path.Combine(temp, "rar"));

            string from = Path.Combine(temp, "archive files"), archive = Path.Combine(temp, "a mod.7z"), to = Path.Combine(temp, "unpacked here");
            Directory.CreateDirectory(Path.Combine(from, "sub"));
            for (int i = 0; i < 400; i++) File.WriteAllText(Path.Combine(from, "sub", "a file with a rather long name so that a list of them is long " + i + ".txt"), "text " + i);
            string tar = ForgePath.Windows ? Path.Combine(Environment.SystemDirectory, "tar.exe") : "bsdtar";
            if (ForgePath.Windows ? File.Exists(tar) : ForgePath.OnPath(tar)) {
                using (var p = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(tar, ForgePath.CommandLine(new[] { "--format=7zip", "-cf", archive, "-C", from, "." })) { UseShellExecute = false, CreateNoWindow = true })) p.WaitForExit();
                RdbSkins.ExtractArchiveSafe(archive, to);
                Check(Directory.GetFiles(Path.Combine(to, "sub")).Length == 400 && File.ReadAllText(Directory.GetFiles(Path.Combine(to, "sub"), "* 7.txt").Single()) == "text 7", "a real .7z is unpacked");
            } else Note("SKIP a real .7z: no " + tar + " here");
            string bad = Path.Combine(temp, "bad.rar");
            File.WriteAllText(bad, "not an archive");
            string error = ErrorOf(() => RdbSkins.ExtractArchiveSafe(bad, Path.Combine(temp, "bad here")));
            Check(error != null && error.StartsWith("Could not extract bad.rar (") && error.Contains("unpack it yourself"), "a broken archive says so: " + error);
            Check((ErrorOf(() => ArchiveTools.Check(from, 5)) ?? "").Contains("larger than"), "a file that is too large is refused");
        }
    }
}
