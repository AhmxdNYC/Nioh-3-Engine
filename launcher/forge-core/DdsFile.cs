using System;
using System.IO;

namespace Shrine {
    // Reads the .dds pictures mods come with. Very large ones are read from a smaller mip level.
    public static class DdsFile {
        const long MaxBytes = 400L << 20;
        const int MaxSide = 16384, MaxPixels = 4096 * 4096;

        public static Picture Read(string path, int wantSide) {
            if (new FileInfo(path).Length > MaxBytes) throw new IOException(Path.GetFileName(path) + " is too big.");
            try { return Read(File.ReadAllBytes(path), wantSide); }
            catch (IOException e) { throw new IOException(Path.GetFileName(path) + ": " + e.Message); }
        }

        public static Picture Read(byte[] d, int wantSide) {
            if (d.Length < 128 || BitConverter.ToUInt32(d, 0) != 0x20534444) throw new IOException("not a .dds picture");
            int h = BitConverter.ToInt32(d, 12), w = BitConverter.ToInt32(d, 16), mips = Math.Max(1, BitConverter.ToInt32(d, 28)), at;
            if (w < 1 || h < 1 || w > MaxSide || h > MaxSide) throw new IOException("the picture has an impossible size");
            PixelKind f = Kind(d, out at);
            for (int m = 0; ; m++) {
                long size = BlockCodec.Size(f, w, h);
                bool more = m + 1 < mips && at + size + BlockCodec.Size(f, Math.Max(1, w / 2), Math.Max(1, h / 2)) <= d.Length;
                if (!more || Math.Max(w, h) / 2 < wantSide && (long)w * h <= MaxPixels) {
                    if ((long)w * h > MaxPixels * 4L) throw new IOException("the picture is too big");
                    return BlockCodec.Decode(f, d, at, w, h);
                }
                at += (int)size; w = Math.Max(1, w / 2); h = Math.Max(1, h / 2);
            }
        }

        static PixelKind Kind(byte[] d, out int at) {
            at = 128;
            uint four = BitConverter.ToUInt32(d, 84);
            switch (four) {
                case 0x31545844: return PixelKind.Bc1;                       // DXT1
                case 0x33545844: return PixelKind.Bc2;                       // DXT3
                case 0x35545844: return PixelKind.Bc3;                       // DXT5
                case 0x31495441: case 0x55344342: return PixelKind.Bc4;      // ATI1, BC4U
                case 0x32495441: case 0x55354342: return PixelKind.Bc5;      // ATI2, BC5U
                case 0x30315844:                                             // DX10
                    if (d.Length < 148) break;
                    at = 148;
                    int g = BitConverter.ToInt32(d, 128);
                    if (g >= 70 && g <= 72) return PixelKind.Bc1;
                    if (g >= 73 && g <= 75) return PixelKind.Bc2;
                    if (g >= 76 && g <= 78) return PixelKind.Bc3;
                    if (g == 79 || g == 80) return PixelKind.Bc4;
                    if (g == 82 || g == 83) return PixelKind.Bc5;
                    if (g >= 97 && g <= 99) return PixelKind.Bc7;
                    if (g >= 27 && g <= 29) return PixelKind.Rgba8;
                    if (g == 87 || g == 90 || g == 91) return PixelKind.Bgra8;
                    if (g == 88 || g == 92 || g == 93) return PixelKind.Bgrx8;
                    if (g == 61) return PixelKind.R8;
                    if (g == 49) return PixelKind.Rg8;
                    if (g == 26) return PixelKind.R11G11B10F;
                    throw new IOException("picture format " + g + " is not supported");
                case 0:
                    int bits = BitConverter.ToInt32(d, 88);
                    uint r = BitConverter.ToUInt32(d, 92), a = BitConverter.ToUInt32(d, 104);
                    if (bits == 32 && r == 0xFF) return PixelKind.Rgba8;
                    if (bits == 32 && r == 0xFF0000) return a != 0 ? PixelKind.Bgra8 : PixelKind.Bgrx8;
                    if (bits == 8) return PixelKind.R8;
                    if (bits == 16 && r == 0xFF) return PixelKind.Rg8;
                    break;
            }
            throw new IOException("this picture format is not supported");
        }
    }
}
