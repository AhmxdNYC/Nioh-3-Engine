using System;
using System.IO;

namespace Shrine {
    // One save file of the game: is it whole, and whose is it? The same format as in mod/common/save_crypt.h (and re/scripts_re/savecrypt.py),
    // which the game's own Saves page uses: a header of 0x158 bytes, then the body, both hidden with the game's own kind of AES.
    // Only read here, never written. The Steam account is in the header, and the game opens no save of another account.
    public static class SaveFile {
        public const int Head = 0x158, Body = 0x900058;
        const int Records = 0x190, Seed = 0x900190;
        const string Box =
              "1c2f0353a30149daa6cde08a19a704d4061ada4908e2f6b29ee12249ce7b7e5ea0092a63af49ce707b3c2380fa1747f262626c5910cc299cb54658c74413e738"
            + "d5af2783d4d5a09ee3763b8504d9d6986066d47853eaca0e8d565344e2efbda99b100aa11393f0430b7c398a47dfd3c50e3431a6ae5ab8e7e63143c0aa0fe082"
            + "124cd1df8ba5ac70c53d1b8e93174d794ece63c4330e1457f0d8195b9b6171f22b337efd2c0bb62320b9d491199404a430138af1d005ec5eac4ad4d6a5177ff9"
            + "e5f60029d7932d5e2cf181a3b7633957c233872da83f02cc08677460d8f0da6740648755bb7ff210c90314b58066cb91f61f795888bc95c2065fe90932ed9b85";
        static readonly byte[] Sub = Hex(Box);
        static readonly uint[][] Mix = Tables();
        static readonly byte[][] HeadKeys = { Hex("35311fcdf8524ea279cc51924b5848fe"), Hex("1bdfdd5727cbce873aeac29ee05b2925"), Hex("0e8c95cd6329f6c253ecfa34d5b47f5e"), Hex("fd4c40a28ece198b7701bc0c14b757bd") };

        internal static byte[] Hex(string text) {
            var bytes = new byte[text.Length / 2];
            for (int i = 0; i < bytes.Length; i++) bytes[i] = Convert.ToByte(text.Substring(i * 2, 2), 16);
            return bytes;
        }
        static uint Twice(uint a) { a <<= 1; return (a & 0x100) != 0 ? (a ^ 0x11b) & 0xff : a; }
        static uint Big(byte[] b, int i) { return (uint)b[i] << 24 | (uint)b[i + 1] << 16 | (uint)b[i + 2] << 8 | b[i + 3]; }
        static uint[][] Tables() {
            var t = new[] { new uint[256], new uint[256], new uint[256], new uint[256] };
            for (int x = 0; x < 256; x++) {
                uint s = Sub[x], s2 = Twice(s), s3 = s2 ^ s;
                t[0][x] = s2 << 24 | s << 16 | s << 8 | s3;
                t[1][x] = s3 << 24 | s2 << 16 | s << 8 | s;
                t[2][x] = s << 24 | s3 << 16 | s2 << 8 | s;
                t[3][x] = s << 24 | s << 16 | s3 << 8 | s2;
            }
            return t;
        }

        // Counts up in the last four bytes of iv. The same call hides and shows.
        static void Stream(byte[] key, byte[] iv, byte[] data, int at, int n) {
            uint[] k = new uint[44], t0 = Mix[0], t1 = Mix[1], t2 = Mix[2], t3 = Mix[3];
            uint rc = 1;
            for (int i = 0; i < 4; i++) k[i] = Big(key, 4 * i);
            for (int i = 4; i < 44; i++) {
                uint t = k[i - 1];
                if (i % 4 == 0) {
                    t = t << 8 | t >> 24;
                    t = Last(t, t, t, t) ^ rc << 24;
                    rc = Twice(rc);
                }
                k[i] = k[i - 4] ^ t;
            }
            uint a = Big(iv, 0), b = Big(iv, 4), c = Big(iv, 8), count = Big(iv, 12);
            var o = new uint[4];
            for (int off = 0; off < n; off += 16, count++) {
                uint s0 = a ^ k[0], s1 = b ^ k[1], s2 = c ^ k[2], s3 = count ^ k[3];
                for (int r = 4; r < 40; r += 4) {
                    uint x0 = t0[s0 >> 24] ^ t1[s1 >> 16 & 255] ^ t2[s2 >> 8 & 255] ^ t3[s3 & 255] ^ k[r];
                    uint x1 = t0[s1 >> 24] ^ t1[s2 >> 16 & 255] ^ t2[s3 >> 8 & 255] ^ t3[s0 & 255] ^ k[r + 1];
                    uint x2 = t0[s2 >> 24] ^ t1[s3 >> 16 & 255] ^ t2[s0 >> 8 & 255] ^ t3[s1 & 255] ^ k[r + 2];
                    uint x3 = t0[s3 >> 24] ^ t1[s0 >> 16 & 255] ^ t2[s1 >> 8 & 255] ^ t3[s2 & 255] ^ k[r + 3];
                    s0 = x0; s1 = x1; s2 = x2; s3 = x3;
                }
                o[0] = Last(s0, s1, s2, s3) ^ k[40]; o[1] = Last(s1, s2, s3, s0) ^ k[41]; o[2] = Last(s2, s3, s0, s1) ^ k[42]; o[3] = Last(s3, s0, s1, s2) ^ k[43];
                int m = Math.Min(16, n - off);
                for (int i = 0; i < m; i++) data[at + off + i] ^= (byte)(o[i >> 2] >> (24 - 8 * (i & 3)));
            }
        }
        static uint Last(uint p, uint q, uint r, uint s) { return (uint)Sub[p >> 24] << 24 | (uint)Sub[q >> 16 & 255] << 16 | (uint)Sub[r >> 8 & 255] << 8 | Sub[s & 255]; }

        internal static void TurnHead(byte[] file) { for (int i = 0; i < 4; i += 2) Stream(HeadKeys[i], HeadKeys[i + 1], file, 0, Head); }
        internal static void TurnBody(byte[] file) {  // needs the readable header
            byte[] ke = Hex("545b5ebdfd7843557c7d7c7274c74491"), iv = Hex("57077871dfece8e48762c77e69f9045d");
            var k = new byte[4][];
            for (int i = 0; i < 4; i++) { k[i] = new byte[16]; Buffer.BlockCopy(file, 0x49 + 16 * i, k[i], 0, 16); }
            Stream(ke, iv, k[0], 0, 16);
            Stream(ke, iv, k[1], 0, 16);
            Stream(k[0], k[1], k[2], 0, 16);
            Stream(k[0], k[1], k[3], 0, 16);
            Stream(k[2], k[3], file, Head, file.Length - Head);
            Stream(k[0], k[1], file, Head, file.Length - Head);
        }
        internal static uint Sum(byte[] shown) {  // of a readable character save
            ulong seed = BitConverter.ToUInt32(shown, Seed), all = 0;
            unchecked {
                for (int at = Records; at < Records + 9216 * 1024; at += 1024) {
                    ulong s = 0;
                    for (int i = 0; i < 1024; i += 8) s += BitConverter.ToUInt64(shown, at + i);
                    all = (s + all) ^ seed;
                }
                return (uint)(all / 0xFFFFFFFFUL + all);
            }
        }

        static bool Starts(byte[] b, string text) {
            for (int i = 0; i < text.Length; i++) if (b[i] != text[i]) return false;
            return true;
        }

        public sealed class Header { public bool Character; public string Account; public DateTime SavedUtc; }  // Account: only a character's has one

        // null: this is no save of the game.
        public static Header ReadHeader(string path) {
            var head = new byte[Head];
            using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                for (int n = 0, got; n < Head; n += got) if ((got = f.Read(head, n, Head - n)) <= 0) return null;
            TurnHead(head);
            return Read(head);
        }
        static Header Read(byte[] head) {
            bool character = Starts(head, "RNNUSR");
            if (!character && !Starts(head, "RNNSYS")) return null;
            ulong at = BitConverter.ToUInt64(head, 0x20);
            return new Header {
                Character = character,
                Account = character ? BitConverter.ToUInt64(head, 0x10).ToString(System.Globalization.CultureInfo.InvariantCulture) : null,
                SavedUtc = character && at > 1500000000UL && at < 5000000000UL ? new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddSeconds(at) : DateTime.MinValue
            };
        }

        // Reads all of a character save, every byte of it goes into the sum. null: it is whole and of this account.
        public static string ProblemOf(string path, string account) {
            if (new FileInfo(path).Length != Head + Body) return "it does not have the size of a Nioh 3 save";
            byte[] file = File.ReadAllBytes(path);
            TurnHead(file);
            var head = Read(file);
            if (head == null || !head.Character) return "it is no Nioh 3 save";
            if (BitConverter.ToUInt32(file, 0x1C) != Body) return "it is damaged";
            if (head.Account != account) return "it belongs to another Steam account than its folder says";
            TurnBody(file);
            return Sum(file) == BitConverter.ToUInt32(file, Seed + 4) ? null : "it is damaged";
        }
    }
}
