using System;
using System.IO;
using System.IO.Compression;

namespace Forge.Demo;

/// <summary>A chart that says nothing: a few colored bars, as a PNG file.</summary>
static class MadeUpChart {
    public static byte[] Draw(int width, int height, int seed) {
        const int Bars = 12;
        var rows = new byte[height * (width * 3 + 1)];  // every line starts with a zero: it is stored as it is
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++) {
                int bar = x * Bars / width, tall = 80 + (bar * 53 + seed * 97) % (height - 120), low = height - 1 - y, at = y * (width * 3 + 1) + 1 + x * 3;
                bool inBar = x * Bars % width > width / 5 && low > 20 && low < tall, line = low % 70 == 20;
                (rows[at], rows[at + 1], rows[at + 2]) = inBar ? ((byte)(240 - bar * 9), (byte)185, (byte)(70 + bar * 6)) : line ? ((byte)54, (byte)56, (byte)60) : ((byte)19, (byte)20, (byte)22);
            }
        using var file = new MemoryStream();
        file.Write([0x89, (byte)'P', (byte)'N', (byte)'G', 13, 10, 26, 10]);
        Part(file, "IHDR"u8, [.. Big(width), .. Big(height), 8, 2, 0, 0, 0]);
        using var packed = new MemoryStream();
        using (var zip = new ZLibStream(packed, CompressionLevel.Fastest, true)) zip.Write(rows);
        Part(file, "IDAT"u8, packed.ToArray());
        Part(file, "IEND"u8, []);
        return file.ToArray();
    }

    static byte[] Big(int n) => [(byte)(n >> 24), (byte)(n >> 16), (byte)(n >> 8), (byte)n];

    static void Part(Stream file, ReadOnlySpan<byte> name, byte[] data) {
        file.Write(Big(data.Length));
        file.Write(name);
        file.Write(data);
        uint sum = uint.MaxValue;
        foreach (byte b in (byte[])[.. name, .. data]) {
            sum ^= b;
            for (int i = 0; i < 8; i++) sum = (sum & 1) == 0 ? sum >> 1 : sum >> 1 ^ 0xEDB88320;
        }
        file.Write(Big((int)~sum));
    }
}
