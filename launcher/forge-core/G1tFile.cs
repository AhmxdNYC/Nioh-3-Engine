using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;

namespace Shrine {
    // A Nioh 3 picture file (.g1t) with one texture. Only its pixels are ever replaced: size, format and mip levels stay the game's.
    public sealed class G1tFile {
        const int TileRow = 1024, TileRows = 64, TileBytes = TileRow * TileRows;
        const int MaxPixelBytes = 256 << 20;
        readonly byte[] d;
        readonly int data;           // where the pixels (or the packed stream) begin
        readonly bool tiled, packed;
        public readonly int W, H, Mips, Layers;
        public readonly PixelKind Kind;
        readonly byte[] pixels;
        int window, chunks, tail, table, body;

        public G1tFile(byte[] file) {
            d = file;
            if (d.Length < 64 || U(0) != 0x47315447) throw new IOException("Not a Nioh 3 picture.");
            int off = I(12), p = off + I(off);
            if (I(16) != 1) throw new IOException("This Nioh 3 picture holds more than one texture.");
            Mips = Math.Max(1, d[p] >> 4);
            switch (d[p + 1]) {
                case 0x59: Kind = PixelKind.Bc1; break;
                case 0x5A: Kind = PixelKind.Bc2; break;
                case 0x5B: Kind = PixelKind.Bc3; break;
                case 0x5C: Kind = PixelKind.Bc4; break;
                case 0x5D: Kind = PixelKind.Bc5; break;
                case 0x5F: Kind = PixelKind.Bc7; break;
                default: throw new IOException("This Nioh 3 picture has a format Mod Forge does not write.");
            }
            W = 1 << (d[p + 2] & 15); H = 1 << (d[p + 2] >> 4);
            int extra = I(p + 8);
            if (extra >= 16) W = I(p + 8 + 12);
            if (extra >= 20) H = I(p + 8 + 16);
            Layers = Math.Max(1, BitConverter.ToUInt16(d, p + 16) >> 4);
            int flags = BitConverter.ToUInt16(d, p + 18);
            tiled = (flags & 1) != 0;
            data = p + 8 + extra;
            packed = data + 36 < d.Length && U(data) == 0x30303030;
            pixels = packed ? Unpack() : Tail(d, data);
        }
        uint U(int o) { return BitConverter.ToUInt32(d, o); }
        int I(int o) { return BitConverter.ToInt32(d, o); }
        static byte[] Tail(byte[] b, int o) { var r = new byte[b.Length - o]; Buffer.BlockCopy(b, o, r, 0, r.Length); return r; }

        // The stream: a header of nine numbers, notes on the mip levels, a table of chunks, then the chunks (zlib, or plain if that is
        // no shorter), then the smallest mip levels plain.
        byte[] Unpack() {
            body = I(data + 4); window = I(data + 12); chunks = I(data + 20);
            bool hasTail = I(data + 28) != 0; tail = hasTail ? I(data + 32) : 0;
            table = 36;
            int end = chunks + (hasTail ? 1 : 0);
            while (table + 8 * end <= body && I(data + table) != data + body) table += 4;
            if (table + 8 * end > body || window < 1 || (long)window * chunks + tail > MaxPixelBytes) throw new IOException("A Nioh 3 picture could not be read.");
            var ms = new MemoryStream();
            for (int i = 0; i < end; i++) {
                int at = I(data + table + 8 * i), size = I(data + table + 8 * i + 4);
                if (at < 0 || size < 0 || (long)at + size > d.Length) throw new IOException("A Nioh 3 picture could not be read.");
                if (i == chunks || size >= window) { ms.Write(d, at, i == chunks ? size : window); continue; }
                using (var z = new DeflateStream(new MemoryStream(d, at + 6, size - 6), CompressionMode.Decompress)) z.CopyTo(ms);
                if (ms.Length > MaxPixelBytes) throw new IOException("A Nioh 3 picture could not be read.");
            }
            return ms.ToArray();
        }

        // Where each mip level begins; null when the sizes do not add up as known.
        long[] Levels() {
            foreach (int pad in new[] { 1, 4096 }) {
                var at = new long[Mips + 1];
                for (int m = 0; m < Mips; m++)
                    at[m + 1] = at[m] + (BlockCodec.Size(Kind, Math.Max(1, W >> m), Math.Max(1, H >> m)) + pad - 1) / pad * pad * Layers;
                if (at[Mips] == pixels.Length) return at;
            }
            return null;
        }
        public bool Known { get { return Levels() != null && Layers == 1; } }

        public Picture Decode() {
            var lv = Levels();
            if (lv == null) throw new IOException("A Nioh 3 picture could not be read.");
            var b = new byte[BlockCodec.Size(Kind, W, H)];
            Buffer.BlockCopy(pixels, 0, b, 0, b.Length);
            return BlockCodec.Decode(Kind, Tile(b, W, H, false), 0, W, H);
        }

        // The picture must have this file's size. Smaller mip levels are made from it.
        public byte[] WithPicture(Picture p) {
            if (p.W != W || p.H != H || !Known) throw new IOException("The picture does not fit.");
            var lv = Levels();
            var px = new byte[pixels.Length];
            for (int m = 0; m < Mips; m++) {
                byte[] b = Tile(BlockCodec.Encode(Kind, p), p.W, p.H, true);
                Buffer.BlockCopy(b, 0, px, (int)lv[m], b.Length);
                if (m + 1 < Mips) p = p.Half();
            }
            return Pack(px);
        }

        // One colour everywhere, whatever the layers and levels are.
        public byte[] WithColour(byte r, byte g, byte b, byte a) {
            var t = new byte[64];
            for (int i = 0; i < 64; i += 4) { t[i] = r; t[i + 1] = g; t[i + 2] = b; t[i + 3] = a; }
            int n = BlockCodec.BlockBytes(Kind);
            var block = new byte[n];
            BlockCodec.EncodeBlock(Kind, t, block, 0);
            var px = new byte[pixels.Length];
            for (int i = 0; i < px.Length; i++) px[i] = block[i % n];
            return Pack(px);
        }

        // Large levels lie in tiles of 64 KB.
        byte[] Tile(byte[] b, int w, int h, bool to) {
            if (!tiled || b.Length <= TileBytes) return b;
            int row = Math.Max(1, (w + 3) / 4) * BlockCodec.BlockBytes(Kind), rows = Math.Max(1, (h + 3) / 4), p = 0;
            var r = new byte[b.Length];
            for (int y = 0; y < rows; y += TileRows)
                for (int x = 0; x < row; x += TileRow)
                    for (int k = y; k < Math.Min(rows, y + TileRows); k++) {
                        int n = Math.Min(TileRow, row - x), flat = k * row + x;
                        Buffer.BlockCopy(b, to ? flat : p, r, to ? p : flat, n);
                        p += n;
                    }
            return r;
        }

        byte[] Pack(byte[] px) {
            var ms = new MemoryStream();
            if (!packed) { ms.Write(d, 0, data); ms.Write(px, 0, px.Length); return Sized(ms.ToArray()); }
            ms.Write(d, 0, data + body);
            var entries = new List<int>();
            int plain = px.Length - tail;
            for (int i = 0; i < chunks; i++) {
                int from = i * window, n = Math.Min(window, plain - from);
                byte[] z = Zlib(px, from, n);
                entries.Add((int)ms.Position);
                if (z.Length + 4 >= window) { entries.Add(window); ms.Write(px, from, n); }
                else { entries.Add(z.Length + 4); ms.Write(BitConverter.GetBytes(z.Length), 0, 4); ms.Write(z, 0, z.Length); }
            }
            if (tail > 0) { entries.Add((int)ms.Position); entries.Add(tail); ms.Write(px, plain, tail); }
            byte[] all = ms.ToArray();
            for (int i = 0; i < entries.Count; i++) Buffer.BlockCopy(BitConverter.GetBytes(entries[i]), 0, all, data + table + 4 * i, 4);
            return Sized(all);
        }
        static byte[] Sized(byte[] b) { Buffer.BlockCopy(BitConverter.GetBytes(b.Length), 0, b, 8, 4); return b; }

        static byte[] Zlib(byte[] b, int o, int n) {
            var ms = new MemoryStream();
            ms.WriteByte(0x78); ms.WriteByte(0x9C);
            using (var z = new DeflateStream(ms, CompressionLevel.Optimal, true)) z.Write(b, o, n);
            uint a = 1, c = 0;
            for (int i = o; i < o + n; i++) { a = (a + b[i]) % 65521; c = (c + a) % 65521; }
            uint s = c << 16 | a;
            for (int k = 24; k >= 0; k -= 8) ms.WriteByte((byte)(s >> k));
            return ms.ToArray();
        }
    }
}
