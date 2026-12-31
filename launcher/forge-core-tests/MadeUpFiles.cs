using System;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Files the check groups make up.
    static partial class Verify {
        // Folders of made-up players, joined when the test runs: written out, they would sit in the shipped exe like a real one.
        static readonly string Home = "C:\\Users\\", HomeD = "D:\\Users\\";

        static void WriteOutfit(string game, string slug, string name, long at, params uint[] assets) {
            string dir = EngineLayout.At(game, RdbSkins.SkinsFolder, slug);
            Directory.CreateDirectory(dir);
            File.WriteAllText(Path.Combine(dir, RdbSkins.SkinManifestName), "{\"schema\":1,\"slug\":\"" + slug + "\",\"displayName\":\"" + name + "\",\"kind\":\"loose\",\"enabled\":true,\"enabledAt\":\""
                + at + "\",\"assetCount\":" + assets.Length + ",\"assetHashes\":[" + string.Join(",", assets.Select(a => a.ToString()).ToArray()) + "]}", new UTF8Encoding(false));
        }

        static void WriteSized(string path, int size, byte seed) {
            var data = new byte[size];
            for (int i = 0; i < data.Length; i++) data[i] = (byte)(seed + i);
            File.WriteAllBytes(path, data);
        }

        static void WriteFakePe(string path, uint timestamp, uint imageSize) {
            byte[] buf = new byte[0x200];
            buf[0] = 0x4D; buf[1] = 0x5A; // MZ
            BitConverter.GetBytes(0x80).CopyTo(buf, 0x3C);
            buf[0x80] = 0x50; buf[0x81] = 0x45; // PE\0\0
            BitConverter.GetBytes(timestamp).CopyTo(buf, 0x80 + 8);
            BitConverter.GetBytes(imageSize).CopyTo(buf, 0x80 + 24 + 56);
            File.WriteAllBytes(path, buf);
        }

        static void WriteFakePe(string path, uint timeDateStamp) {
            var buf = new byte[0x120];
            buf[0] = (byte)'M'; buf[1] = (byte)'Z';
            BitConverter.GetBytes(0x80).CopyTo(buf, 0x3C);
            buf[0x80] = (byte)'P'; buf[0x81] = (byte)'E'; buf[0x82] = 0; buf[0x83] = 0;
            BitConverter.GetBytes(timeDateStamp).CopyTo(buf, 0x88);
            BitConverter.GetBytes(0x00100000u).CopyTo(buf, 0x80 + 24 + 56);
            File.WriteAllBytes(path, buf);
        }
    }
}
