using System;
using System.IO;
using System.Text;

namespace Shrine {
    // Shared safe file I/O helpers (BOM preservation, symlink/reparse-point refusal, atomic temp+replace).
    public static class AtomicIo {
        public static bool IsLink(string path) {
            return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0;
        }

        public static void EnsureInsideRoot(string root, string target, string message) {
            string fullRoot = Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string fullTarget = Path.GetFullPath(target);
            if (!fullTarget.StartsWith(fullRoot, StringComparison.OrdinalIgnoreCase))
                throw new IOException(string.IsNullOrEmpty(message) ? "The path leaves the game folder." : message);
        }

        public static string DecodeBytes(byte[] raw, out Encoding encoding) {
            if (raw.Length >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
                encoding = new UnicodeEncoding(false, true);
                return encoding.GetString(raw, 2, raw.Length - 2);
            }
            if (raw.Length >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
                encoding = new UnicodeEncoding(true, true);
                return encoding.GetString(raw, 2, raw.Length - 2);
            }
            if (raw.Length >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) {
                encoding = new UTF8Encoding(true);
                return encoding.GetString(raw, 3, raw.Length - 3);
            }
            encoding = new UTF8Encoding(false);
            return encoding.GetString(raw);
        }

        public static byte[] EncodeText(string text, Encoding encoding) {
            byte[] preamble = encoding.GetPreamble();
            byte[] body = encoding.GetBytes(text);
            if (preamble == null || preamble.Length == 0) return body;
            byte[] combined = new byte[preamble.Length + body.Length];
            Buffer.BlockCopy(preamble, 0, combined, 0, preamble.Length);
            Buffer.BlockCopy(body, 0, combined, preamble.Length, body.Length);
            return combined;
        }

        public static void WriteBytesAtomic(string root, string targetPath, byte[] payload, string linkMessage) {
            EnsureInsideRoot(root, targetPath, "The target path leaves the game folder.");
            if (Directory.Exists(targetPath) || (File.Exists(targetPath) && IsLink(targetPath)))
                throw new IOException(linkMessage ?? (Path.GetFileName(targetPath) + " is a link. It was left alone."));
            string dir = Path.GetDirectoryName(targetPath);
            if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
            if (IsLink(dir))
                throw new IOException("Target folder is a link. It was left alone.");

            string temp = Path.Combine(dir, ".shrine-" + Guid.NewGuid().ToString("N") + ".tmp");
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                try {
                    output.Write(payload, 0, payload.Length);
                    output.Flush(true);
                } catch {
                    output.Dispose();
                    File.Delete(temp);
                    throw;
                }
            }
            try {
                if (File.Exists(targetPath) && IsLink(targetPath))
                    throw new IOException(linkMessage ?? (Path.GetFileName(targetPath) + " is a link. It was left alone."));
                if (File.Exists(targetPath)) File.Replace(temp, targetPath, null);
                else File.Move(temp, targetPath);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }
}
