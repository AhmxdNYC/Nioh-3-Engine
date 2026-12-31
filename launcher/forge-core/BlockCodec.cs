using System;
using System.IO;
using System.Threading.Tasks;

namespace Shrine {
    public enum PixelKind { Bc1, Bc2, Bc3, Bc4, Bc5, Bc7, Rgba8, Bgra8, Bgrx8, R8, Rg8, R11G11B10F }

    // A picture as 4 bytes a pixel (red, green, blue, alpha). One- and two-channel formats fill red (and green), blue 0 and alpha 255.
    public sealed class Picture {
        public int W, H;
        public byte[] Px;
        public Picture(int w, int h) { W = w; H = h; Px = new byte[checked(w * h * 4)]; }

        // Half the size, each pixel the mean of four.
        public Picture Half() {
            var r = new Picture(Math.Max(1, W / 2), Math.Max(1, H / 2));
            int sx = W > 1 ? 1 : 0, sy = H > 1 ? 1 : 0;
            Parallel.For(0, r.H, y => {
                for (int x = 0; x < r.W; x++)
                    for (int k = 0; k < 4; k++) {
                        int a = ((y << sy) * W + (x << sx)) * 4 + k, b = a + 4 * sx, c = a + 4 * W * sy, d = c + 4 * sx;
                        r.Px[(y * r.W + x) * 4 + k] = (byte)((Px[a] + Px[b] + Px[c] + Px[d] + 2) >> 2);
                    }
            });
            return r;
        }
    }

    // Decodes and encodes 4x4 block formats (BC1 to BC5 and BC7). BC7 is written with its mode 6 only: one line through colour and
    // alpha, 16 steps, which is close enough for cloth and skin.
    public static class BlockCodec {
        public static int BlockBytes(PixelKind f) { return f == PixelKind.Bc1 || f == PixelKind.Bc4 ? 8 : IsBlock(f) ? 16 : 0; }
        public static bool IsBlock(PixelKind f) { return f <= PixelKind.Bc7; }
        public static int PixelBytes(PixelKind f) { return f == PixelKind.R8 ? 1 : f == PixelKind.Rg8 ? 2 : 4; }
        public static long Size(PixelKind f, int w, int h) {
            return IsBlock(f) ? (long)Math.Max(1, (w + 3) / 4) * Math.Max(1, (h + 3) / 4) * BlockBytes(f) : (long)w * h * PixelBytes(f);
        }

        public static Picture Decode(PixelKind f, byte[] d, int at, int w, int h) {
            if (at < 0 || at + Size(f, w, h) > d.Length) throw new IOException("A picture is cut short.");
            var p = new Picture(w, h);
            if (!IsBlock(f)) {
                int n = PixelBytes(f);
                for (int i = 0; i < w * h; i++) Raw(f, d, at + i * n, p.Px, i * 4);
                return p;
            }
            int bw = Math.Max(1, (w + 3) / 4), bh = Math.Max(1, (h + 3) / 4), bb = BlockBytes(f);
            Parallel.For(0, bh, by => {
                var t = new byte[64];
                for (int bx = 0; bx < bw; bx++) {
                    DecodeBlock(f, d, at + (by * bw + bx) * bb, t);
                    for (int y = 0; y < 4 && by * 4 + y < h; y++)
                        for (int x = 0; x < 4 && bx * 4 + x < w; x++)
                            Buffer.BlockCopy(t, (y * 4 + x) * 4, p.Px, ((by * 4 + y) * w + bx * 4 + x) * 4, 4);
                }
            });
            return p;
        }

        static void Raw(PixelKind f, byte[] d, int o, byte[] p, int q) {
            p[q + 3] = 255;
            switch (f) {
                case PixelKind.Rgba8: Buffer.BlockCopy(d, o, p, q, 4); break;
                case PixelKind.Bgra8: case PixelKind.Bgrx8:
                    p[q] = d[o + 2]; p[q + 1] = d[o + 1]; p[q + 2] = d[o];
                    if (f == PixelKind.Bgra8) p[q + 3] = d[o + 3];
                    break;
                case PixelKind.R8: p[q] = d[o]; break;
                case PixelKind.Rg8: p[q] = d[o]; p[q + 1] = d[o + 1]; break;
                case PixelKind.R11G11B10F:
                    uint v = BitConverter.ToUInt32(d, o);
                    p[q] = Small(v & 2047, 6); p[q + 1] = Small(v >> 11 & 2047, 6); p[q + 2] = Small(v >> 22, 5);
                    break;
            }
        }
        static byte Small(uint v, int bits) {   // unsigned float: 5 bits of exponent, then `bits`
            int e = (int)(v >> bits), m = (int)(v & ((1u << bits) - 1));
            double x = e == 0 ? m * Math.Pow(2, -14 - bits) : e == 31 ? 1 : (1 + m / Math.Pow(2, bits)) * Math.Pow(2, e - 15);
            return (byte)Math.Min(255, Math.Round(x * 255));
        }

        public static void DecodeBlock(PixelKind f, byte[] d, int o, byte[] t) {
            switch (f) {
                case PixelKind.Bc1: Colour(d, o, t, true); break;
                case PixelKind.Bc2:
                    Colour(d, o + 8, t, false);
                    for (int i = 0; i < 16; i++) t[i * 4 + 3] = (byte)((d[o + i / 2] >> (i % 2 * 4) & 15) * 17);
                    break;
                case PixelKind.Bc3: Colour(d, o + 8, t, false); Single(d, o, t, 3); break;
                case PixelKind.Bc4: Clear(t); Single(d, o, t, 0); break;
                case PixelKind.Bc5: Clear(t); Single(d, o, t, 0); Single(d, o + 8, t, 1); break;
                case PixelKind.Bc7: Seven(d, o, t); break;
            }
        }
        static void Clear(byte[] t) { for (int i = 0; i < 64; i++) t[i] = (byte)((i & 3) == 3 ? 255 : 0); }

        static void Colour(byte[] d, int o, byte[] t, bool one) {
            int a = d[o] | d[o + 1] << 8, b = d[o + 2] | d[o + 3] << 8;
            var c = new int[16];
            Wide(a, c, 0); Wide(b, c, 4);
            bool four = !one || a > b;
            for (int k = 0; k < 3; k++) {
                c[8 + k] = four ? (2 * c[k] + c[4 + k] + 1) / 3 : (c[k] + c[4 + k]) / 2;
                c[12 + k] = four ? (c[k] + 2 * c[4 + k] + 1) / 3 : 0;
            }
            c[3] = c[7] = c[11] = 255; c[15] = four ? 255 : 0;
            uint idx = BitConverter.ToUInt32(d, o + 4);
            for (int i = 0; i < 16; i++, idx >>= 2) for (int k = 0; k < 4; k++) t[i * 4 + k] = (byte)c[(idx & 3) * 4 + k];
        }
        static void Wide(int v, int[] c, int o) {
            int r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
            c[o] = r << 3 | r >> 2; c[o + 1] = g << 2 | g >> 4; c[o + 2] = b << 3 | b >> 2;
        }
        static void Single(byte[] d, int o, byte[] t, int ch) {
            int a = d[o], b = d[o + 1];
            ulong idx = 0;
            for (int i = 7; i >= 2; i--) idx = idx << 8 | d[o + i];
            for (int i = 0; i < 16; i++, idx >>= 3) t[i * 4 + ch] = (byte)Step(a, b, (int)(idx & 7));
        }
        static int Step(int a, int b, int i) {
            if (i < 2) return i == 0 ? a : b;
            if (a > b) return ((8 - i) * a + (i - 1) * b + 3) / 7;
            return i == 6 ? 0 : i == 7 ? 255 : ((6 - i) * a + (i - 1) * b + 2) / 5;
        }

        // ---- BC7 (the tables are the format's own) ----
        static readonly int[,] Mode = {   // parts, partition bits, rotation, index choice, colour, alpha, own p-bit, shared p-bit, index, second index
            { 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 }, { 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 }, { 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 }, { 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 },
            { 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 }, { 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 }, { 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 }, { 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 } };
        static readonly int[][] Weights = { null, null, new[] { 0, 21, 43, 64 }, new[] { 0, 9, 18, 27, 37, 46, 55, 64 }, new[] { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 } };
        static readonly ushort[] Two = {
            0xCCCC,0x8888,0xEEEE,0xECC8,0xC880,0xFEEC,0xFEC8,0xEC80,0xC800,0xFFEC,0xFE80,0xE800,0xFFE8,0xFF00,0xFFF0,0xF000,0xF710,0x8E,0x7100,0x8CE,0x8C,0x7310,0x3100,0x8CCE,0x88C,0x3110,0x6666,0x366C,0x17E8,0xFF0,0x718E,0x399C,
            0xAAAA,0xF0F0,0x5A5A,0x33CC,0x3C3C,0x55AA,0x9696,0xA55A,0x73CE,0x13C8,0x324C,0x3BDC,0x6996,0xC33C,0x9966,0x660,0x272,0x4E4,0x4E40,0x2720,0xC936,0x936C,0x39C6,0x639C,0x9336,0x9CC6,0x817E,0xE718,0xCCF0,0xFCC,0x7744,0xEE22 };
        static readonly uint[] Three = {
            0xAA685050u,0x6A5A5040u,0x5A5A4200u,0x5450A0A8u,0xA5A50000u,0xA0A05050u,0x5555A0A0u,0x5A5A5050u,0xAA550000u,0xAA555500u,0xAAAA5500u,0x90909090u,0x94949494u,0xA4A4A4A4u,0xA9A59450u,0x2A0A4250u,
            0xA5945040u,0xA425054u,0xA5A5A500u,0x55A0A0A0u,0xA8A85454u,0x6A6A4040u,0xA4A45000u,0x1A1A0500u,0x50A4A4u,0xAAA59090u,0x14696914u,0x69691400u,0xA08585A0u,0xAA821414u,0x50A4A450u,0x6A5A0200u,
            0xA9A58000u,0x5090A0A8u,0xA8A09050u,0x24242424u,0xAA5500u,0x24924924u,0x24499224u,0x50A50A50u,0x500AA550u,0xAAAA4444u,0x66660000u,0xA5A0A5A0u,0x50A050A0u,0x69286928u,0x44AAAA44u,0x66666600u,
            0xAA444444u,0x54A854A8u,0x95809580u,0x96969600u,0xA85454A8u,0x80959580u,0xAA141414u,0x96960000u,0xAAAA1414u,0xA05050A0u,0xA0A5A5A0u,0x96000000u,0x40804080u,0xA9A8A9A8u,0xAAAAAA44u,0x2A4A5254u };
        static readonly byte[] First2 = { 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,2,8,2,2,8,8,15,2,8,2,2,8,8,2,2,15,15,6,8,2,8,15,15,2,8,2,2,2,15,15,6,6,2,6,8,15,15,2,2,15,15,15,15,15,2,2,15 };
        static readonly byte[] First3A = { 3,3,15,15,8,3,15,15,8,8,6,6,6,5,3,3,3,3,8,15,3,3,6,10,5,8,8,6,8,5,15,15,8,15,3,5,6,10,8,15,15,3,15,5,15,15,15,15,3,15,5,5,5,8,5,10,5,10,8,13,15,12,3,3 };
        static readonly byte[] First3B = { 15,8,8,3,15,15,3,8,15,15,15,15,15,15,15,8,15,8,15,3,15,8,15,8,3,15,6,10,15,15,10,8,15,3,15,10,10,8,9,10,6,15,8,15,3,6,6,8,15,3,15,15,15,15,15,15,15,15,15,15,3,15,15,8 };

        struct Bits {
            byte[] d; int o, p;
            public Bits(byte[] d, int o) { this.d = d; this.o = o; p = 0; }
            public int Take(int n) {
                int v = 0;
                for (int i = 0; i < n; i++, p++) v |= (d[o + (p >> 3)] >> (p & 7) & 1) << i;
                return v;
            }
        }

        static void Seven(byte[] d, int o, byte[] t) {
            int mode = 0;
            while (mode < 8 && (d[o] >> mode & 1) == 0) mode++;
            if (mode == 8) { Array.Clear(t, 0, 64); return; }
            var b = new Bits(d, o);
            b.Take(mode + 1);
            int ns = Mode[mode, 0], part = b.Take(Mode[mode, 1]), rot = b.Take(Mode[mode, 2]), sel = b.Take(Mode[mode, 3]), cb = Mode[mode, 4], ab = Mode[mode, 5];
            var e = new int[6 * 4];   // end point * 4 + channel
            for (int k = 0; k < 3; k++) for (int i = 0; i < ns * 2; i++) e[i * 4 + k] = b.Take(cb);
            if (ab > 0) for (int i = 0; i < ns * 2; i++) e[i * 4 + 3] = b.Take(ab);
            bool pb = Mode[mode, 6] + Mode[mode, 7] > 0;
            if (pb) {
                for (int i = 0; i < ns * 2; i++) {
                    if (Mode[mode, 7] > 0 && (i & 1) == 1) { for (int k = 0; k < 4; k++) e[i * 4 + k] = e[i * 4 + k] << 1 | (e[(i - 1) * 4 + k] & 1); continue; }
                    int bit = b.Take(1);
                    for (int k = 0; k < 4; k++) e[i * 4 + k] = e[i * 4 + k] << 1 | bit;
                }
                cb++; if (ab > 0) ab++;
            }
            for (int i = 0; i < ns * 2; i++) {
                for (int k = 0; k < 3; k++) e[i * 4 + k] = Spread(e[i * 4 + k], cb);
                e[i * 4 + 3] = ab > 0 ? Spread(e[i * 4 + 3], ab) : 255;
            }
            int i1 = Mode[mode, 8], i2 = Mode[mode, 9];
            var a = new int[16]; var c = new int[16]; var own = new int[16];
            for (int i = 0; i < 16; i++) {
                own[i] = ns == 1 ? 0 : ns == 2 ? Two[part] >> i & 1 : (int)(Three[part] >> 2 * i & 3);
                bool anchor = i == 0 || ns == 2 && i == First2[part] || ns == 3 && (i == First3A[part] || i == First3B[part]);
                a[i] = b.Take(anchor ? i1 - 1 : i1);
            }
            if (i2 > 0) for (int i = 0; i < 16; i++) c[i] = b.Take(i == 0 ? i2 - 1 : i2);
            for (int i = 0; i < 16; i++) {
                int s = own[i] * 8, wc = Weights[i1][a[i]], wa = i2 > 0 ? Weights[i2][c[i]] : wc;
                if (sel == 1) { int x = wc; wc = wa; wa = x; }
                for (int k = 0; k < 4; k++) { int w = k == 3 ? wa : wc; t[i * 4 + k] = (byte)(((64 - w) * e[s + k] + w * e[s + 4 + k] + 32) >> 6); }
                if (rot > 0) { byte x = t[i * 4 + 3]; t[i * 4 + 3] = t[i * 4 + rot - 1]; t[i * 4 + rot - 1] = x; }
            }
        }
        static int Spread(int v, int bits) { v <<= 8 - bits; return v | v >> bits; }

        // ---- encoding ----
        public static bool CanEncode(PixelKind f) { return IsBlock(f) && f != PixelKind.Bc2; }

        public static byte[] Encode(PixelKind f, Picture p) {
            int bw = Math.Max(1, (p.W + 3) / 4), bh = Math.Max(1, (p.H + 3) / 4), bb = BlockBytes(f);
            var r = new byte[bw * bh * bb];
            Parallel.For(0, bh, by => {
                var t = new byte[64];
                for (int bx = 0; bx < bw; bx++) {
                    for (int i = 0; i < 16; i++) {
                        int x = Math.Min(p.W - 1, bx * 4 + (i & 3)), y = Math.Min(p.H - 1, by * 4 + (i >> 2));
                        Buffer.BlockCopy(p.Px, (y * p.W + x) * 4, t, i * 4, 4);
                    }
                    EncodeBlock(f, t, r, (by * bw + bx) * bb);
                }
            });
            return r;
        }

        public static void EncodeBlock(PixelKind f, byte[] t, byte[] d, int o) {
            switch (f) {
                case PixelKind.Bc1: PutColour(t, d, o); break;
                case PixelKind.Bc3: PutSingle(t, 3, d, o); PutColour(t, d, o + 8); break;
                case PixelKind.Bc4: PutSingle(t, 0, d, o); break;
                case PixelKind.Bc5: PutSingle(t, 0, d, o); PutSingle(t, 1, d, o + 8); break;
                case PixelKind.Bc7: PutSeven(t, d, o); break;
                default: throw new IOException("This picture format cannot be written.");
            }
        }

        static void PutSingle(byte[] t, int ch, byte[] d, int o) {
            int lo = 255, hi = 0;
            for (int i = 0; i < 16; i++) { int v = t[i * 4 + ch]; lo = Math.Min(lo, v); hi = Math.Max(hi, v); }
            d[o] = (byte)hi; d[o + 1] = (byte)lo;
            ulong idx = 0;
            if (hi > lo) for (int i = 15; i >= 0; i--) {
                int n = ((hi - t[i * 4 + ch]) * 14 + (hi - lo)) / (2 * (hi - lo));   // 0 = hi ... 7 = lo
                idx = idx << 3 | (uint)(n == 0 ? 0 : n == 7 ? 1 : n + 1);
            }
            for (int i = 0; i < 6; i++) d[o + 2 + i] = (byte)(idx >> 8 * i);
        }

        // The ends of the line along which the block's colours spread most.
        static void Line(byte[] t, int n, double[] a, double[] b) {
            var mean = new double[4];
            for (int i = 0; i < 16; i++) for (int k = 0; k < n; k++) mean[k] += t[i * 4 + k] / 16.0;
            var cov = new double[4, 4];
            for (int i = 0; i < 16; i++) for (int k = 0; k < n; k++) for (int j = 0; j < n; j++) cov[k, j] += (t[i * 4 + k] - mean[k]) * (t[i * 4 + j] - mean[j]);
            var v = new double[4];
            int big = 0;
            for (int k = 1; k < n; k++) if (cov[k, k] > cov[big, big]) big = k;
            for (int k = 0; k < n; k++) v[k] = cov[k, big];
            for (int it = 0; it < 6; it++) {
                var w = new double[4]; double len = 0;
                for (int k = 0; k < n; k++) { for (int j = 0; j < n; j++) w[k] += cov[k, j] * v[j]; len += w[k] * w[k]; }
                if (len < 1e-9) break;
                len = Math.Sqrt(len);
                for (int k = 0; k < n; k++) v[k] = w[k] / len;
            }
            double l2 = 0, lo = double.MaxValue, hi = double.MinValue;
            for (int k = 0; k < n; k++) l2 += v[k] * v[k];
            if (l2 < 1e-9) { for (int k = 0; k < n; k++) a[k] = b[k] = mean[k]; return; }
            for (int i = 0; i < 16; i++) { double s = 0; for (int k = 0; k < n; k++) s += (t[i * 4 + k] - mean[k]) * v[k]; s /= l2; lo = Math.Min(lo, s); hi = Math.Max(hi, s); }
            for (int k = 0; k < n; k++) { a[k] = Math.Max(0, Math.Min(255, mean[k] + lo * v[k])); b[k] = Math.Max(0, Math.Min(255, mean[k] + hi * v[k])); }
        }

        static int Pack565(double[] c) { return (int)Math.Round(c[0] * 31 / 255) << 11 | (int)Math.Round(c[1] * 63 / 255) << 5 | (int)Math.Round(c[2] * 31 / 255); }
        static void PutColour(byte[] t, byte[] d, int o) {   // always the four-colour kind: no holes
            var a = new double[4]; var b = new double[4];
            Line(t, 3, a, b);
            int x = Pack565(a), y = Pack565(b);
            if (x < y) { int s = x; x = y; y = s; }
            d[o] = (byte)x; d[o + 1] = (byte)(x >> 8); d[o + 2] = (byte)y; d[o + 3] = (byte)(y >> 8);
            uint idx = 0;
            if (x != y) {
                var c = new int[16];
                Wide(x, c, 0); Wide(y, c, 4);
                for (int k = 0; k < 3; k++) { c[8 + k] = (2 * c[k] + c[4 + k] + 1) / 3; c[12 + k] = (c[k] + 2 * c[4 + k] + 1) / 3; }
                for (int i = 15; i >= 0; i--) {
                    int best = int.MaxValue; uint at = 0;
                    for (uint q = 0; q < 4; q++) {
                        int e = 0;
                        for (int k = 0; k < 3; k++) { int z = t[i * 4 + k] - c[q * 4 + k]; e += z * z; }
                        if (e < best) { best = e; at = q; }
                    }
                    idx = idx << 2 | at;
                }
            }
            for (int i = 0; i < 4; i++) d[o + 4 + i] = (byte)(idx >> 8 * i);
        }

        static void PutSeven(byte[] t, byte[] d, int o) {
            var a = new double[4]; var b = new double[4];
            Line(t, 4, a, b);
            int[] qa, qb, ia = null, ib;
            int pa, pb;
            End(a, out qa, out pa); End(b, out qb, out pb);
            ib = new int[16];
            long err = Fit(t, qa, qb, ib);
            // one round of least squares on the chosen steps
            double aa = 0, ab = 0, bb = 0; var xa = new double[4]; var xb = new double[4];
            for (int i = 0; i < 16; i++) {
                double w = Weights[4][ib[i]] / 64.0, u = 1 - w;
                aa += u * u; ab += u * w; bb += w * w;
                for (int k = 0; k < 4; k++) { xa[k] += u * t[i * 4 + k]; xb[k] += w * t[i * 4 + k]; }
            }
            double det = aa * bb - ab * ab;
            if (err > 0 && det > 1e-6) {
                for (int k = 0; k < 4; k++) {
                    a[k] = Math.Max(0, Math.Min(255, (xa[k] * bb - xb[k] * ab) / det));
                    b[k] = Math.Max(0, Math.Min(255, (xb[k] * aa - xa[k] * ab) / det));
                }
                int[] q2, q3; int p2, p3;
                End(a, out q2, out p2); End(b, out q3, out p3);
                ia = new int[16];
                if (Fit(t, q2, q3, ia) < err) { qa = q2; qb = q3; pa = p2; pb = p3; ib = ia; }
            }
            if (ib[0] > 7) {   // the first step must fit three bits
                var q = qa; qa = qb; qb = q; int p = pa; pa = pb; pb = p;
                for (int i = 0; i < 16; i++) ib[i] = 15 - ib[i];
            }
            ulong lo = 1UL << 6, hi = 0; int at = 7;
            for (int k = 0; k < 4; k++) { lo |= (ulong)(qa[k] >> 1) << at; at += 7; lo |= (ulong)(qb[k] >> 1) << at; at += 7; }
            lo |= (ulong)pa << 63;
            hi = (ulong)pb; at = 1;
            for (int i = 0; i < 16; i++) { hi |= (ulong)ib[i] << at; at += i == 0 ? 3 : 4; }
            for (int i = 0; i < 8; i++) { d[o + i] = (byte)(lo >> 8 * i); d[o + 8 + i] = (byte)(hi >> 8 * i); }
        }
        // 7 bits a channel and one bit all four share
        static void End(double[] c, out int[] q, out int p) {
            q = null; p = 0;
            double best = double.MaxValue;
            for (int bit = 0; bit < 2; bit++) {
                var r = new int[4]; double e = 0;
                for (int k = 0; k < 4; k++) { int v = Math.Max(0, Math.Min(127, (int)Math.Round((c[k] - bit) / 2))); r[k] = v << 1 | bit; e += (r[k] - c[k]) * (r[k] - c[k]); }
                if (c[3] >= 254.5 && bit == 0) e += 1000;   // what has no holes stays without holes
                if (e < best) { best = e; q = r; p = bit; }
            }
        }
        static long Fit(byte[] t, int[] a, int[] b, int[] idx) {
            long total = 0;
            int len = 0;
            for (int k = 0; k < 4; k++) len += (b[k] - a[k]) * (b[k] - a[k]);
            for (int i = 0; i < 16; i++) {
                int dot = 0;
                for (int k = 0; k < 4; k++) dot += (t[i * 4 + k] - a[k]) * (b[k] - a[k]);
                int g = len == 0 ? 0 : Math.Max(0, Math.Min(15, (int)Math.Round(15.0 * dot / len)));
                long best = long.MaxValue;
                for (int n = Math.Max(0, g - 1); n <= Math.Min(15, g + 1); n++) {
                    int w = Weights[4][n]; long e = 0;
                    for (int k = 0; k < 4; k++) { int z = t[i * 4 + k] - (((64 - w) * a[k] + w * b[k] + 32) >> 6); e += z * z; }
                    if (e < best) { best = e; idx[i] = n; }
                }
                total += best;
            }
            return total;
        }
    }
}
