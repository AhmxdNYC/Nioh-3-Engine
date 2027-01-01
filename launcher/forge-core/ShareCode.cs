using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;

namespace Shrine {
    // One way for both: the values go into a code, or come out of it. The field numbers and hints are those of N3Coder (mod/shared/abi/codes_abi.h).
    public abstract class ShareCoder {
        public bool Reading { get; protected set; }
        public int Version { get; protected set; }
        public bool Bad;                                                            // a value that is not allowed
        public abstract int Num(uint field, int v, int bits, uint a, uint b);       // 0 .. 2^bits - 1, bits 1 .. 16
        public abstract uint Word(uint field, uint v, uint like, uint a);           // 16 bits; uses field and field + 32
        public abstract uint Text(ref string s, int cap);                           // plain signs, at most cap - 1
    }

    public sealed class ShareKind {
        public string Id, Name, Where;
        public int Version = 1;
        public string[] Prime = new string[0];
    }

    // The share codes of the in-game menu, for Mod Forge: the same format, limits and messages as mod/shared/codes_calc.h, line by line. A change there is a change here;
    // forge-core-tests/ShareCodeTests.cs reads and writes a code the menu's own coder made. Never a second format.
    public static class ShareCode {
        public const int BodyMax = 3843, DataMax = 2800, PasteMax = 16384, MessageMax = 2000;
        public enum Read { Ok = 1, NoCode = -1, Cut = -2, Broken = -3, Newer = -4 }

        // Every kind the installed mods have (Codes= in their manifests; rules.json for a mod that is not there), so that a code in the wrong place is named.
        static ShareKind[] Known { get { return ModGroups.Current.Codes.Select(c => new ShareKind { Id = c[0], Name = c[1], Where = c[2] }).ToArray(); } }
        internal static ShareKind Kind(string id, int version, params string[] prime) {
            var kind = Known.FirstOrDefault(k => k.Id == id) ?? new ShareKind { Id = id, Name = id, Where = "" };
            kind.Version = version;
            kind.Prime = prime;
            return kind;
        }

        const int In = 4, Slots = 1 << 16;

        sealed class Coder : ShareCoder {
            readonly int mode;                    // 0 = pack, 1 = unpack
            int now;                              // the mode of this moment: 2 = only read along
            uint lo, hi = 0xFFFFFFFFu, x;
            readonly byte[] b; readonly int cap;
            internal int N;
            internal uint Lo { get { return lo; } }
            internal uint Hi { get { return hi; } }
            readonly ushort[][] p = new ushort[In][];
            readonly byte[][] seen = new byte[In][];
            readonly int[][] w = { new int[In], new int[In] };
            readonly short[] stretch = new short[4096];
            readonly uint[] ctx = new uint[In];
            readonly int[] inp = new int[In];
            readonly uint[] at = new uint[In];
            int set;

            static readonly int[] Curve = { 1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047, 2549, 2994, 3348, 3607, 3785, 3901, 3975, 4022, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094 };
            static readonly int[] Rate = { 43690, 26214, 18724, 14563, 11915, 10082, 8738, 6553 };
            static int Squash(int d) {
                if (d > 2047) return 4095;
                if (d < -2047) return 1;
                int f = d & 127, i = (d >> 7) + 16;
                return (Curve[i] * (128 - f) + Curve[i + 1] * f + 64) >> 7;
            }

            internal Coder(int mode, int version, string[] prime, byte[] data, int length) {
                this.mode = mode;
                Reading = mode == 1;
                Version = version;
                b = data;
                cap = length;
                for (int i = 0; i < In; i++) {
                    p[i] = new ushort[Slots];
                    seen[i] = new byte[Slots];
                    for (int k = 0; k < Slots; k++) p[i][k] = 32768;
                    w[0][i] = w[1][i] = 24000;
                }
                for (int d = -2047, k = 0; d <= 2047; d++) for (int v = Squash(d); k <= v; k++) stretch[k] = (short)d;
                for (int i = 4095; i > 0 && stretch[i] == 0; i--) stretch[i] = 2047;
                now = 2;
                foreach (string s in prime) { string t = s; Text(ref t, 64); }
                now = mode;
                if (mode == 1) for (int i = 0; i < 4; i++) { x = x << 8 | (N < cap ? b[N] : 0u); if (N < cap) N++; }
            }

            int Bit(int bit, uint node) {
                unchecked {
                    long sum = 0;
                    int[] ws = w[set];
                    for (int i = 0; i < In; i++) {
                        uint h = (ctx[i] + node * 0x9E3779B1u) * 0x2545F491u;
                        at[i] = (h ^ (h >> 15)) & (Slots - 1);
                        inp[i] = stretch[p[i][at[i]] >> 4];
                        sum += (long)inp[i] * ws[i];
                    }
                    int d = (int)(sum / 65536);
                    d = d > 2047 ? 2047 : d < -2047 ? -2047 : d;
                    int pr = Squash(d);
                    if (now != 2) {
                        uint mid = lo + (uint)(((ulong)(hi - lo) * (uint)pr) >> 12);
                        if (now == 1) bit = x <= mid ? 1 : 0;
                        if (bit != 0) hi = mid; else lo = mid + 1;
                        while (((lo ^ hi) >> 24) == 0) {
                            if (now == 1) x = x << 8 | (N < cap ? b[N] : 0u);
                            else if (N < cap) b[N] = (byte)(hi >> 24);
                            else Bad = true;
                            if (N < cap) N++;
                            lo <<= 8;
                            hi = hi << 8 | 255;
                        }
                    }
                    int err = ((bit << 12) - pr) * 6;
                    for (int i = 0; i < In; i++) {
                        ws[i] += (inp[i] * err + 0x2000) / 0x4000;
                        int q = p[i][at[i]], n = seen[i][at[i]];
                        p[i][at[i]] = (ushort)(q + (int)((long)((bit != 0 ? 65535 : 0) - q) * Rate[n] / 65536));
                        if (n < 7) seen[i][at[i]]++;
                    }
                    return bit;
                }
            }
            static uint Mix(uint a, uint c) { unchecked { a = (a ^ c) * 0x9E3779B1u; return a ^ (a >> 13); } }
            void Context(int s, uint field, uint a, uint c, uint e) { set = s; ctx[0] = Mix(field, 1); ctx[1] = Mix(Mix(field, 2), a); ctx[2] = Mix(Mix(field, 3), c); ctx[3] = Mix(Mix(field, 4), e); }
            int Symbol(int v, int bits) {
                uint node = 1;
                for (int i = bits - 1; i >= 0; i--) node = node * 2 + (uint)Bit((v >> i) & 1, node);
                return (int)(node - (1u << bits));
            }
            int Raw(uint field, int v, int bits, uint a, uint c) { Context(1, field, a, c, Mix(a, c)); return Symbol(v, bits); }

            public override int Num(uint field, int v, int bits, uint a, uint c) {
                if (bits < 1 || bits > 16 || (!Reading && (v < 0 || v >> bits != 0))) { Bad = true; return 0; }
                return Raw(field, v, bits, a, c);
            }
            public override uint Word(uint field, uint v, uint like, uint a) {
                if (!Reading && v > 0xFFFF) { Bad = true; return 0; }
                uint h = (uint)Raw(field, (int)(v >> 8 & 255), 8, like >> 8, a), l = (uint)Raw(field + 32, (int)(v & 255), 8, h, Mix(a, h));
                return h << 8 | l;
            }
            public override uint Text(ref string s, int most) {
                unchecked {
                    var made = new StringBuilder();
                    uint h = 0, word = 0, all = 7;
                    if (most < 1) { Bad = true; return 0; }
                    for (int i = 0; ; i++) {
                        Context(0, 0, h & 0xFF, h & 0xFFFF, word);
                        int c = now == 1 || i >= s.Length ? 0 : s[i];
                        if (c > 0x7E) { Bad = true; return all; }
                        c = Symbol(c, 7);
                        if (c == 0) { if (now == 1) s = made.ToString(); return all; }
                        if (i >= most - 1 || c < 0x20 || c > 0x7E) { Bad = true; s = made.ToString(); return all; }
                        made.Append((char)c);
                        h = h << 8 | (uint)c;
                        all = Mix(all, (uint)c);
                        word = c == ' ' ? 0 : Mix(word + 1, (uint)c);
                    }
                }
            }
        }

        public static uint Crc(byte[] data, int from, int n) {
            uint c = 0xFFFFFFFFu;
            for (int i = 0; i < n; i++) { c ^= data[from + i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ ((c & 1) != 0 ? 0xEDB88320u : 0u); }
            return ~c;
        }

        // ---- letters and digits: 8 bytes are 11 characters, a shorter end has as many as it needs
        const string Abc = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        static readonly int[] Len = { 0, 2, 3, 5, 6, 7, 9, 10, 11 };
        static int Digit(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c >= 'a' && c <= 'z' ? c - 'a' + 36 : -1; }

        static string Letters(byte[] data, int n) {
            var made = new StringBuilder();
            for (int at = 0; at < n; at += 8) {
                int k = Math.Min(8, n - at);
                ulong v = 0;
                for (int i = 0; i < k; i++) v = v << 8 | data[at + i];
                var part = new char[Len[k]];
                for (int i = part.Length - 1; i >= 0; i--) { part[i] = Abc[(int)(v % 62)]; v /= 62; }
                made.Append(part);
            }
            return made.ToString();
        }

        static int Bytes(string s, byte[] to) {  // -1 = no code writes this
            int len = 0, n = s.Length, at = 0;
            while (n > 0) {
                int c = Math.Min(n, 11), k = 1;
                while (k < 8 && Len[k] != c) k++;
                if (Len[k] != c || len + k > to.Length) return -1;
                ulong v = 0;
                for (int i = 0; i < c; i++) {
                    ulong d = (ulong)Digit(s[at + i]);
                    if (v > (ulong.MaxValue - d) / 62) return -1;
                    v = v * 62 + d;
                }
                if (k < 8 && v >> (8 * k) != 0) return -1;
                for (int i = k - 1; i >= 0; i--) { to[len + i] = (byte)v; v >>= 8; }
                len += k; at += c; n -= c;
            }
            return len;
        }

        // The code, or null: too long, or a value the walk or the coder does not allow.
        public static string Write(ShareKind kind, Func<ShareCoder, bool> walk) {
            var data = new byte[DataMax];
            var x = new Coder(0, kind.Version, kind.Prime, data, DataMax);
            if (!walk(x) || x.Bad) return null;
            for (int i = 0; i <= 4; i++) {  // as few bytes as it takes to name a number in the range: what is not there reads as 0
                uint rest = i == 0 ? 0xFFFFFFFFu : (uint)((1UL << (32 - 8 * i)) - 1);
                ulong v = ((ulong)x.Lo + rest) & ~(ulong)rest;
                if (v > x.Hi) continue;
                if (x.N + i > DataMax) return null;
                for (int j = 0; j < i; j++) data[x.N++] = (byte)(v >> (24 - 8 * j));
                break;
            }
            return Pack(kind, data, x.N);
        }

        // The packed values with their checksum, in letters.
        internal static string Pack(ShareKind kind, byte[] data, int n) {
            var all = new byte[n + 4];
            uint c = Crc(data, 0, n);
            for (int i = 0; i < 4; i++) all[i] = (byte)(c >> (8 * i));
            Array.Copy(data, 0, all, 4, n);
            string body = Letters(all, all.Length);
            return body.Length > BodyMax ? null : "N3" + kind.Id + kind.Version.ToString(CultureInfo.InvariantCulture) + "-" + Abc[body.Length / 62] + Abc[body.Length % 62] + body;
        }

        static char At(string s, int i) { return i < s.Length ? s[i] : '\0'; }
        static bool Sign(char c) { return c < 128 && Digit(c) >= 0; }
        static int Next(string s, int i) { while (i < s.Length && !Sign(s[i])) i++; return i; }  // spaces, line breaks, code and quote marks ...

        // The first code of this kind in a text of any sort. Ok: the walk has allowed all of it.
        public static Read Parse(ShareKind kind, string text, Func<ShareCoder, bool> walk) {
            text = text ?? "";
            if (text.Length > PasteMax) text = text.Substring(0, PasteMax);
            string head = "N3" + kind.Id;
            int s = 0;
            for (; ; s++) {
                int q = s = Next(text, s), i = 0;
                if (s >= text.Length) return Read.NoCode;
                while (i < 4 && At(text, q) == head[i]) { i++; q = Next(text, q + 1); }
                if (i == 4 && At(text, q) >= '0' && At(text, q) <= '9') { s = q; break; }
            }
            int version = 0, n = 0;
            for (; At(text, s) >= '0' && At(text, s) <= '9'; s++) if (version < 100000) version = version * 10 + (text[s] - '0');
            if (s >= text.Length) return Read.Cut;
            if (Sign(text[s])) return Read.Broken;  // there is a dash, or whatever a chat program made of it
            if (version > kind.Version) return Read.Newer;
            if (version < 1) return Read.Broken;
            for (int i = 0; i < 2; i++, s++) { s = Next(text, s); if (s >= text.Length) return Read.Cut; n = n * 62 + Digit(text[s]); }
            var body = new StringBuilder();
            for (int i = 0; i < n; i++, s++) { s = Next(text, s); if (s >= text.Length) return Read.Cut; body.Append(text[s]); }
            var data = new byte[DataMax + 8];
            int len = Bytes(body.ToString(), data);
            if (len < 5 || Crc(data, 4, len - 4) != ((uint)data[0] | (uint)data[1] << 8 | (uint)data[2] << 16 | (uint)data[3] << 24)) return Read.Broken;
            var inside = new byte[len - 4];
            Array.Copy(data, 4, inside, 0, inside.Length);
            var x = new Coder(1, version, kind.Prime, inside, inside.Length);
            return walk(x) && !x.Bad ? Read.Ok : Read.Broken;
        }

        // ---- the message around a code: what it is and what to do with it, then the code as it is. The same ones as CcMessage in mod/shared/codes_calc.h, sign by sign; both tests
        // have them. Names come from strangers: letters, digits and a few signs, so nothing in one is a link, a mention, a path or a line break.
        public const int ItemMax = 40, NamesShown = 3;
        public static string Plain(string s, int most, string also) {
            var made = new StringBuilder();
            foreach (char sign in s ?? "") {
                if (made.Length == most) break;
                char c = Sign(sign) || "-+'(),!&".IndexOf(sign) >= 0 || also.IndexOf(sign) >= 0 ? sign : ' ';
                if (c == ' ' && (made.Length == 0 || made[made.Length - 1] == ' ')) continue;
                made.Append(c);
            }
            string t = made.ToString().TrimEnd(' ');
            return t.Any(Sign) ? t : "";
        }
        static readonly System.Text.RegularExpressions.Regex AnyCode = new System.Text.RegularExpressions.Regex("N3[A-Z]{2}[0-9]");
        static bool Words(string message, int head) {  // no reader, old or new, takes the first `head` characters for a code
            int signs = message.Take(head).Count(Sign);
            var m = AnyCode.Match(new string(message.Where(Sign).ToArray()));
            return !m.Success || m.Index >= signs;
        }
        public static int Long(string message) { return message.Length + message.Count(c => c == '\n'); }  // as the clipboard has it

        // names: the things' own names, or none. what: instead of the kind's name. note: a sentence that always stays, also when the message gets too long by it. Without a note
        // there are fewer words, at last none, when all of them make it too long for one chat message.
        public static string Message(ShareKind kind, string code, IEnumerable<string> names, string what, string note) {
            const string forge = "Mod Forge > ";
            string name = Plain(what ?? kind.Name, ItemMax, ""), where = Plain(kind.Where, 96, ">");
            bool app = where.StartsWith(forge, StringComparison.Ordinal);  // pasted there: all in one line, its box took only the first one before 3.0.3
            if (app) where = where.Substring(forge.Length);
            var all = (names ?? new string[0]).Select(n => Plain(n, ItemMax, "")).ToList();
            var items = all.Where(n => n.Length > 0).Take(NamesShown).ToList();
            string more = all.Count > items.Count ? " and " + (all.Count - items.Count) + " more" : "", end = app ? " " : "\n";
            string item = items.Count == 0 ? "" : ": " + string.Join(", ", items.Select(n => "\"" + n + "\"").ToArray()) + more;
            string use = where.Length == 0 ? "" : "To use it, copy this whole message, then in " + (app ? "Mod Forge" : "the game's mod menu") + " open " + where + (app ? "" : " and choose Paste") + "." + end;
            bool fits = code.Length <= MessageMax;                         // else the words do not make it worse
            if (name.Length == 0) return code;
            string last = null;
            for (int how = 0; how < 4; how++) {                            // all, no "To use it", no name, neither
                if ((how < 2 && item.Length == 0) || ((how & 1) == 0 && use.Length == 0)) continue;
                string head = "Nioh 3 " + name + (how < 2 ? item : "") + (app ? ". " : "\n") + (string.IsNullOrEmpty(note) ? "" : note + end) + ((how & 1) == 0 ? use : "");
                string made = head + (app ? "" : "\n") + code;
                if (!Words(made, head.Length)) continue;
                if (!fits || Long(made) <= MessageMax) return made;
                last = made;
            }
            return string.IsNullOrEmpty(note) || last == null ? code : last;
        }

        // What to tell the player when it is not a code of this kind.
        public static string Say(ShareKind kind, Read r, string text) {
            if (r == Read.NoCode) {
                foreach (var o in Known)
                    if (o.Id != kind.Id && HasHead(text ?? "", o.Id)) return "This is a " + o.Name + " code. Paste it " + (o.Where.StartsWith("Mod Forge", StringComparison.Ordinal) ? "here: " : "in the game: ") + o.Where + ".";
                return "There is no code for " + kind.Name + " in this text. Copy one first.";
            }
            if (r == Read.Cut) return "This code is cut off. Copy the whole message again.";
            if (r == Read.Newer) return "This code is from a newer version of " + kind.Name + ". Update Mod Forge.";
            return "This code is damaged. Copy the whole message again.";
        }
        static bool HasHead(string text, string id) {
            for (int i = text.IndexOf("N3" + id, StringComparison.Ordinal); i >= 0; i = text.IndexOf("N3" + id, i + 1, StringComparison.Ordinal))
                if (At(text, i + 4) >= '1' && At(text, i + 4) <= '9' && (i == 0 || !Sign(text[i - 1]))) return true;
            return false;
        }
    }
}
