using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace Shrine {
    // Text that is sent or read back has the line ends of Windows on both systems (AppendLine and Environment.NewLine follow the system).
    static class WindowsLines {
        public static StringBuilder Line(this StringBuilder text, string line = "") { return text.Append(line).Append("\r\n"); }
        public static string Of(string text) { return (text ?? "").Replace("\r\n", "\n").Replace("\n", "\r\n"); }
    }

    // Shared safe file I/O helpers (BOM preservation, symlink/reparse-point refusal, atomic temp+replace).
    public static class AtomicIo {
        public static bool IsLink(string path) {
            return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0;
        }

        public static void EnsureInsideRoot(string root, string target, string message) {
            if (!EngineLayout.Inside(root, target))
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
            int bom = raw.Length >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF ? 3 : 0;
            encoding = new UTF8Encoding(bom > 0);
            try { return new UTF8Encoding(false, true).GetString(raw, bom, raw.Length - bom); } catch (DecoderFallbackException) { }
            encoding = new LooseUtf8(bom > 0, encoding.GetString(raw, bom, raw.Length - bom));  // letters of an old Windows code page in it
            return encoding.GetString(raw, bom, raw.Length - bom);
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

        // The new content of a file, in a new file beside it. On Linux it has the rights of the file it is for from the start on (Windows
        // does that in PutInPlace): nobody can read it who could not read the old one, and a change does not change them.
        internal static void WriteBeside(string temp, string target, byte[] payload) {
#if NET
            UnixFileMode? had = !OperatingSystem.IsWindows() && File.Exists(target) ? File.GetUnixFileMode(target) : (UnixFileMode?)null;
            var make = new FileStreamOptions { Mode = FileMode.CreateNew, Access = FileAccess.Write, Share = FileShare.None };
            if (had != null) make.UnixCreateMode = had;
            using (var output = new FileStream(temp, make)) {
#else
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
#endif
                try {
                    output.Write(payload, 0, payload.Length);
                    output.Flush(true);
#if NET
                    if (had != null && !OperatingSystem.IsWindows()) File.SetUnixFileMode(output.SafeFileHandle, had.Value);  // also what the umask took
#endif
                } catch {
                    output.Dispose();
                    File.Delete(temp);
                    throw;
                }
            }
        }
        internal static void WriteBeside(string temp, string target, string text) { WriteBeside(temp, target, new UTF8Encoding(false).GetBytes(text)); }

        // A finished file next to its target -> the target, in one step: whoever reads it (the game reads Nioh3Engine.ini while it runs)
        // finds the old file or the new one, never none. File.Replace is two steps on Windows and leaves a moment without a file.
        // A reader that shares the file is no problem for RenameOver. For any other one the rename is tried for about half a second. Then
        // File.Replace has the last word: it says what is wrong. The caller removes temp when this throws.
        internal static void PutInPlace(string temp, string target) {
            if (ForgePath.Windows && LikeTarget(temp, target)) {
                for (int i = 0; i < 30; i++) {
                    if (i > 0) Thread.Sleep(i < 10 ? 2 : 25);
                    if (RenameOver(temp, target)) return;
                    if (MoveFileExW(temp, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
                    int error = Marshal.GetLastWin32Error();
                    if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) break;
                }
            }
            if (File.Exists(target)) File.Replace(temp, target, null);
            else File.Move(temp, target);
        }

        // A rename brings the new file's own attributes and rights: give it the target's first. False = leave it to File.Replace.
        static bool LikeTarget(string temp, string target) {
            try {
                if (!File.Exists(target)) return true;
                FileAttributes a = File.GetAttributes(target);
                if ((a & FileAttributes.ReadOnly) != 0) return false;
                FileAttributes keep = a & (FileAttributes.Hidden | FileAttributes.System);
                if (keep != 0) File.SetAttributes(temp, File.GetAttributes(temp) | keep);
                FileSecurity had = new FileInfo(target).GetAccessControl(AccessControlSections.Access);
                if (!had.AreAccessRulesProtected && had.GetAccessRules(true, false, typeof(SecurityIdentifier)).Count == 0) return true;  // only the folder's
                var rights = new FileSecurity();
                rights.SetSecurityDescriptorBinaryForm(had.GetSecurityDescriptorBinaryForm(), AccessControlSections.Access);
                new FileInfo(temp).SetAccessControl(rights);
                return true;
            } catch (SystemException) { return false; }  // no right to read them, or a file system without them
        }

        // The rename of Windows 10 and later that also works while others have the target open: they keep the old file. False = not possible here.
        static bool RenameOver(string temp, string target) {
            byte[] name = Encoding.Unicode.GetBytes(Path.GetFullPath(target));
            int head = IntPtr.Size * 2 + 4;  // FILE_RENAME_INFO: flags, folder, length of the name, name
            byte[] info = new byte[head + name.Length + 2];
            BitConverter.GetBytes(FILE_RENAME_REPLACE_IF_EXISTS | FILE_RENAME_POSIX_SEMANTICS).CopyTo(info, 0);
            BitConverter.GetBytes(name.Length).CopyTo(info, IntPtr.Size * 2);
            name.CopyTo(info, head);
            using (var file = CreateFileW(temp, DELETE, FileShare.ReadWrite | FileShare.Delete, IntPtr.Zero, FileMode.Open, 0, IntPtr.Zero))
                return !file.IsInvalid && SetFileInformationByHandle(file, FileRenameInfoEx, info, info.Length);
        }

        const int FILE_RENAME_REPLACE_IF_EXISTS = 1, FILE_RENAME_POSIX_SEMANTICS = 2, FileRenameInfoEx = 22;
        const uint DELETE = 0x10000;
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string path, uint access, FileShare share, IntPtr security, FileMode mode, uint flags, IntPtr template);
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool SetFileInformationByHandle(Microsoft.Win32.SafeHandles.SafeFileHandle file, int kind, byte[] info, int size);

        const uint MOVEFILE_REPLACE_EXISTING = 1, MOVEFILE_WRITE_THROUGH = 8;
        const int ERROR_ACCESS_DENIED = 5, ERROR_SHARING_VIOLATION = 32;
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool MoveFileExW(string from, string to, uint flags);

        public static void WriteBytesAtomic(string root, string targetPath, byte[] payload, string linkMessage) {
            EnsureInsideRoot(root, targetPath, "The target path leaves the game folder.");
            if (Directory.Exists(targetPath) || (File.Exists(targetPath) && IsLink(targetPath)))
                throw new IOException(linkMessage ?? (Path.GetFileName(targetPath) + " is a link. It was left alone."));
            string dir = Path.GetDirectoryName(targetPath);
            if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
            if (IsLink(dir))
                throw new IOException("Target folder is a link. It was left alone.");

            string temp = Path.Combine(dir, ".shrine-" + Guid.NewGuid().ToString("N") + ".tmp");
            WriteBeside(temp, targetPath, payload);
            try {
                if (File.Exists(targetPath) && IsLink(targetPath))
                    throw new IOException(linkMessage ?? (Path.GetFileName(targetPath) + " is a link. It was left alone."));
                PutInPlace(temp, targetPath);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }

    // UTF-8 for a file that is not all UTF-8: every byte that does not fit becomes a character nobody uses (one of 128 that are not in the
    // text) and is that byte again when the text is written. Everything else is as in UTF-8.
    sealed class LooseUtf8 : Encoding {
        static readonly Encoding Utf8 = new UTF8Encoding(false);
        readonly bool bom;
        readonly int first;
        public LooseUtf8(bool bom, string text) {
            this.bom = bom;
            for (first = 0xE000; first < 0xF880; first += 0x80) {
                bool used = false;
                foreach (char c in text) if (c >= first && c < first + 0x80) { used = true; break; }
                if (!used) break;
            }
        }
        public override byte[] GetPreamble() { return bom ? new byte[] { 0xEF, 0xBB, 0xBF } : new byte[0]; }

        // How long the UTF-8 character at i is, 0: it is none.
        static int Length(byte[] b, int i, int end) {
            int c = b[i], n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
            if (i + n > end) return 0;
            for (int k = 1; k < n; k++) if ((b[i + k] & 0xC0) != 0x80) return 0;
            if ((c == 0xE0 && b[i + 1] < 0xA0) || (c == 0xED && b[i + 1] > 0x9F) || (c == 0xF0 && b[i + 1] < 0x90) || (c == 0xF4 && b[i + 1] > 0x8F)) return 0;
            return n;
        }
        string Read(byte[] bytes, int index, int count) {
            var text = new StringBuilder(count);
            int from = index, end = index + count;
            for (int i = index; i < end;) {
                int n = Length(bytes, i, end);
                if (n > 0) { i += n; continue; }
                text.Append(Utf8.GetString(bytes, from, i - from)).Append((char)(first + bytes[i] - 0x80));
                from = ++i;
            }
            return text.Append(Utf8.GetString(bytes, from, end - from)).ToString();
        }
        byte[] Write(char[] chars, int index, int count) {
            using (var bytes = new MemoryStream(count + 16)) {
                int from = index, end = index + count;
                for (int i = index; i <= end; i++) {
                    if (i < end && (chars[i] < first || chars[i] >= first + 0x80)) continue;
                    byte[] part = Utf8.GetBytes(chars, from, i - from);
                    bytes.Write(part, 0, part.Length);
                    if (i < end) bytes.WriteByte((byte)(chars[i] - first + 0x80));
                    from = i + 1;
                }
                return bytes.ToArray();
            }
        }

        public override int GetByteCount(char[] chars, int index, int count) { return Write(chars, index, count).Length; }
        public override int GetBytes(char[] chars, int index, int count, byte[] bytes, int at) {
            byte[] made = Write(chars, index, count);
            made.CopyTo(bytes, at);
            return made.Length;
        }
        public override int GetCharCount(byte[] bytes, int index, int count) { return Read(bytes, index, count).Length; }
        public override int GetChars(byte[] bytes, int index, int count, char[] chars, int at) {
            string made = Read(bytes, index, count);
            made.CopyTo(0, chars, at, made.Length);
            return made.Length;
        }
        public override int GetMaxByteCount(int count) { return count * 3 + 3; }
        public override int GetMaxCharCount(int count) { return count + 1; }
    }
}
