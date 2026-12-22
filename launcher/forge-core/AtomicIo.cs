using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace Shrine {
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
                PutInPlace(temp, targetPath);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }
}
