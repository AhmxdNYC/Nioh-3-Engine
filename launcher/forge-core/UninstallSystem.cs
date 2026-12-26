using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace Shrine {
    // What the uninstaller needs from Windows or Linux: the Recycle Bin, shortcuts, and a helper that works after Mod Forge closed. The tests replace it.
    class UninstallSystem {
        // ---- Mod Forge itself
        internal virtual string OwnExe() { return ForgePlatform.ExePath(); }

        // Files this program has open as a program. Windows lets them be moved, but not deleted. Linux allows both.
        internal virtual List<string> LoadedFiles() {
            var files = new List<string>();
            if (!ForgePath.Windows) return files;
            files.Add(OwnExe());
            using (var me = Process.GetCurrentProcess())
                foreach (ProcessModule m in me.Modules) files.Add(m.FileName);
            return files;
        }
        internal virtual void AfterStep(int done) { }

        internal virtual void LoadParts() { ProgramParts.Load(); }

        // Mod Forge is one file. Before any of our code runs, .NET unpacks its graphics libraries into <base>/<program>/<build>: base is
        // ~/.net on Linux and %TEMP%\.net on Windows, or DOTNET_BUNDLE_EXTRACT_BASE_DIR. Other programs have their folders there too.
        internal virtual List<string> Unpacked() {
#if NET
            return UnpackedFor(AppContext.GetData("NATIVE_DLL_SEARCH_DIRECTORIES") as string, OwnExe(), Environment.GetEnvironmentVariable("DOTNET_BUNDLE_EXTRACT_BASE_DIR"));
#else
            return new List<string>();
#endif
        }

        // searched: where .NET says that it looks for libraries; the folder of this build is one of them. A folder counts only when it has the
        // name .NET gives it. With it go those of our earlier versions, and of the update: that runs as <program>.new (SelfUpdate).
        internal static List<string> UnpackedFor(string searched, string exe, string chosen) {
            var found = new List<string>();
            string file = string.IsNullOrEmpty(exe) ? "" : Path.GetFileName(exe), name = file.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) ? file.Substring(0, file.Length - 4) : file;
            if (name.Length == 0) return found;
            foreach (string dir in (searched ?? "").Split(new[] { Path.PathSeparator }, StringSplitOptions.RemoveEmptyEntries)) {
                if (!Path.IsPathRooted(dir)) continue;
                string build = Path.GetFullPath(dir).TrimEnd('/', '\\'), own = Path.GetDirectoryName(build), all = own == null ? null : Path.GetDirectoryName(own);
                if (all == null || !Uninstall.Comparer.Equals(Path.GetFileName(own), name)) continue;
                if (Path.GetFileName(all) != ".net" && (string.IsNullOrEmpty(chosen) || !Uninstall.Same(all, chosen))) continue;
                // Under a name the player gave the program, another program may be there as well.
                foreach (string d in name.StartsWith("Nioh3ModForge", StringComparison.OrdinalIgnoreCase) ? new[] { own, Path.Combine(all, file + ".new") } : new[] { build })
                    if (Directory.Exists(d) && !AtomicIo.IsLink(d) && !found.Contains(d, Uninstall.Comparer)) found.Add(d);
            }
            return found;
        }

        // ---- places
        internal virtual string StateFolder { get { return ForgePlatform.Places.State; } }
        internal virtual string SnapshotFolder { get { return ForgePlatform.Places.Snapshots; } }

        // Mod Forge's own folder outside the game, when nothing should stay there.
        internal IEnumerable<string> StateFolders(UninstallPlan plan) {
            if (plan.Choice == UninstallChoice.Everything && StateFolder != null) foreach (string d in new[] { StateFolder, Path.Combine(StateFolder, "crashes") }) yield return d;
            if (!ForgePath.Windows && SnapshotFolder != null) yield return Path.GetDirectoryName(SnapshotFolder);  // the icon of the menu entry was in there
        }

        // Where Setup and the updater keep the saves and files they replaced (setup.py saves_dir, install_mod.py --backup-root).
        internal virtual List<string> BackupFolders(string root) {
            var res = new List<string>();
            string saves = ForgePlatform.Places.SaveRoot(root);
            for (int i = 0; i < 2 && !string.IsNullOrEmpty(saves); i++) {
                saves = Path.GetDirectoryName(saves);
                if (!string.IsNullOrEmpty(saves)) res.Add(Path.Combine(saves, "NIOH3-mod-backups"));
            }
            if (!ForgePath.Windows) res.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".local", "share", "nioh3-mod", "NIOH3-mod-backups"));
            return res;
        }

        // The registry of the game's Proton prefix (Setup turns the loader on there); null on Windows.
        internal virtual string PrefixRegistry(string root) {
            if (ForgePath.Windows) return null;
            string common = Path.GetDirectoryName(Path.GetFullPath(root).TrimEnd('/')), apps = common == null ? null : Path.GetDirectoryName(common);
            return apps == null ? null : Path.Combine(apps, "compatdata", "3681010", "pfx", "user.reg");
        }

        // Start menu and desktop entries that start our programs in this game folder.
        internal virtual IEnumerable<string> Shortcuts(string root, string engine) {
            if (!ForgePath.Windows) {
                string menu = ForgePlatform.Places.Programs;
                return menu == null ? new string[0] : MenuEntry(menu, root, OwnExe());
            }
            var found = new List<string>();
            foreach (string dir in new[] { ForgePlatform.Places.Programs, ForgePlatform.Places.Desktop }) {
                if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir)) continue;
                foreach (string f in Directory.GetFiles(dir, "*.lnk")) if (IsOurTarget(LinkTarget(f), root)) found.Add(f);
            }
            string setup = Path.Combine(Path.GetTempPath(), "Nioh3-Setup-open-Mod-Forge.lnk");
            if (File.Exists(setup) && IsOurTarget(LinkTarget(setup), root)) found.Add(setup);
            return found;
        }
        // The entry in the list of programs on Linux, and its icon.
        internal static IEnumerable<string> MenuEntry(string programs, string root, string exe) {
            string f = Path.Combine(programs, LinuxDesktop.MenuFile);
            return File.Exists(f) && DesktopIsOurs(File.ReadAllText(f), root, exe) ? new[] { f, LinuxDesktop.Icon(programs) }.Where(File.Exists).ToArray() : new string[0];
        }
        internal static bool IsOurTarget(string target, string root) {
            string name = string.IsNullOrEmpty(target) ? "" : Path.GetFileName(target);
            return (name.Equals("Nioh3ModForge.exe", StringComparison.OrdinalIgnoreCase) || name.Equals("Nioh3Updater.exe", StringComparison.OrdinalIgnoreCase)) && ForgePath.Below(root, target);
        }
        internal static bool DesktopIsOurs(string text, string root, string exe) {
            string line = text.Split('\n').FirstOrDefault(l => l.StartsWith("Exec=", StringComparison.Ordinal)) ?? "";
            return line.Contains(ForgePath.Slash(root)) || !string.IsNullOrEmpty(exe) && line.Contains(exe);
        }
        static string LinkTarget(string lnk) {
            try {
                Type t = Type.GetTypeFromProgID("WScript.Shell");
                object shell = Activator.CreateInstance(t);
                object sc = t.InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell, new object[] { lnk });
                return sc.GetType().InvokeMember("TargetPath", System.Reflection.BindingFlags.GetProperty, null, sc, null) as string;
            } catch (Exception) { return null; }  // no scripting host: the entry stays, it is only a shortcut
        }

        // ---- the Recycle Bin
        internal virtual string TrashName { get { return ForgePath.Windows ? "Recycle Bin" : "trash"; } }

        // true = the folder is in the bin and can be restored from there. Never deletes: false leaves it where it is.
        internal virtual bool Trash(string folder) {
            if (ForgePlatform.TrashFolder != null) return LinuxTrash.Into(ForgePlatform.TrashFolder, folder, folder);
            if (!ForgePath.Windows) return LinuxTrash.Move(folder, Environment.GetEnvironmentVariable, Environment.GetFolderPath(Environment.SpecialFolder.UserProfile));
            bool ok = false;
            var t = new Thread(delegate () { try { ok = RecycleBin.Move(folder); } catch (Exception) { ok = false; } });  // COM not there, or the bin is off
            t.SetApartmentState(ApartmentState.STA);
            t.Start();
            t.Join();
            return ok && !Directory.Exists(folder);
        }

        // ---- after Mod Forge closed
        // Starts a helper without a window: it waits for this program, deletes `folders` (only files of Mod Forge are in them) and the empty ones.
        internal virtual bool FinishAfterClose(List<string> folders, List<string> empty) {
            int pid;
            using (var me = Process.GetCurrentProcess()) pid = me.Id;
            var info = ForgePath.Windows
                ? new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "WindowsPowerShell", "v1.0", "powershell.exe"), "-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + WindowsScript(pid, folders, empty) + "\"")
                : new ProcessStartInfo("/bin/sh");
            info.UseShellExecute = false;
            info.CreateNoWindow = true;
            info.WorkingDirectory = Path.GetTempPath();
#if NET
            if (!ForgePath.Windows) { info.ArgumentList.Add("-c"); info.ArgumentList.Add(LinuxScript(pid, folders, empty)); }
#endif
            if (ForgePlatform.StartHelper != null) return ForgePlatform.StartHelper(info);
            using (var p = Process.Start(info)) return p != null;
        }

        internal static string WindowsScript(int pid, List<string> folders, List<string> empty) {
            Func<string, string> q = s => "'" + s.Replace("'", "''") + "'";
            Func<List<string>, string> list = l => "@(" + string.Join(",", l.Select(q).ToArray()) + ")";
            return "$ErrorActionPreference='SilentlyContinue'; Wait-Process -Id " + pid.ToString(CultureInfo.InvariantCulture) + "; $a=" + list(folders) + "; $b=" + list(empty) + "; "
                + "for ($i=0; $i -lt 40; $i++) { $left=0; "
                + "foreach ($d in $a) { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force; if (Test-Path -LiteralPath $d) { $left++ } } }; "
                + "foreach ($d in $b) { if ((Test-Path -LiteralPath $d) -and -not (Get-ChildItem -LiteralPath $d -Force)) { Remove-Item -LiteralPath $d -Force; if (Test-Path -LiteralPath $d) { $left++ } } }; "
                + "if ($left -eq 0) { break }; Start-Sleep -Milliseconds 500 }";
        }
        internal static string LinuxScript(int pid, List<string> folders, List<string> empty) {
            Func<string, string> q = s => "'" + s.Replace("'", "'\\''") + "'";
            var sb = new StringBuilder("while kill -0 " + pid.ToString(CultureInfo.InvariantCulture) + " 2>/dev/null; do sleep 0.5; done;");
            foreach (string f in folders) sb.Append(" rm -rf -- ").Append(q(f)).Append(';');
            foreach (string f in empty) sb.Append(" rmdir -- ").Append(q(f)).Append(" 2>/dev/null;");
            return sb.Append(" true").ToString();
        }
    }

    // The trash of the freedesktop.org rules: every file manager on Linux shows it.
    static class LinuxTrash {
        [DllImport("libc")] static extern uint getuid();

        internal static bool Move(string folder, Func<string, string> env, string home) {
            string data = env("XDG_DATA_HOME");
            if (string.IsNullOrEmpty(data) || !data.StartsWith("/", StringComparison.Ordinal)) data = Path.Combine(home, ".local", "share");
            if (Into(Path.Combine(data, "Trash"), folder, folder)) return true;
            string top = MountOf(folder, File.Exists("/proc/self/mounts") ? File.ReadAllLines("/proc/self/mounts") : new string[0]);  // another disk has a trash of its own
            return top != null && Into(Path.Combine(top, ".Trash-" + getuid().ToString(CultureInfo.InvariantCulture)), folder, folder.Substring(top.TrimEnd('/').Length + 1));
        }

        internal static bool Into(string trash, string folder, string written) {
            string name = Path.GetFileName(folder), to = null, info = null;
            try {
                Directory.CreateDirectory(Path.Combine(trash, "files"));
                Directory.CreateDirectory(Path.Combine(trash, "info"));
                for (int n = 1; ; n++) {
                    to = Path.Combine(trash, "files", n == 1 ? name : name + " " + n);
                    info = Path.Combine(trash, "info", (n == 1 ? name : name + " " + n) + ".trashinfo");
                    if (!File.Exists(info) && !Directory.Exists(to)) break;
                }
                string path = string.Join("/", written.Split('/').Select(Uri.EscapeDataString).ToArray());
                File.WriteAllText(info, "[Trash Info]\nPath=" + path + "\nDeletionDate=" + DateTime.Now.ToString("yyyy-MM-ddTHH:mm:ss", CultureInfo.InvariantCulture) + "\n", new UTF8Encoding(false));
                Directory.Move(folder, to);  // on another disk this is an error, not a copy
                return true;
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            try { if (info != null && File.Exists(info) && !Directory.Exists(to)) File.Delete(info); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return false;
        }

        // The mount point a folder is on: the longest one that is above it.
        internal static string MountOf(string folder, string[] mounts) {
            string best = null;
            foreach (string line in mounts) {
                string[] w = line.Split(' ');
                if (w.Length < 2) continue;
                string at = w[1].Replace("\\040", " ").Replace("\\011", "\t").Replace("\\134", "\\");
                if ((at == "/" || folder.StartsWith(at + "/", StringComparison.Ordinal)) && (best == null || at.Length > best.Length)) best = at;
            }
            return best;
        }
    }

    // Moves a folder to the Recycle Bin without a window. When Windows would delete it for good (too big, or the bin is off), it stops.
    static class RecycleBin {
        const uint Flags = 0x40 | 0x10 | 0x4 | 0x400 | 0x00080000 | 0x00100000;  // allow undo, no questions, silent, no error window, recycle, stop at the first error
        const uint WouldRecycle = 0x80;

        [DllImport("shell32.dll", CharSet = CharSet.Unicode, PreserveSig = false)]
        static extern void SHCreateItemFromParsingName(string path, IntPtr context, [In] ref Guid riid, [MarshalAs(UnmanagedType.Interface)] out IShellItem item);

        internal static bool Move(string folder) {
            var id = typeof(IShellItem).GUID;
            IShellItem item;
            SHCreateItemFromParsingName(folder, IntPtr.Zero, ref id, out item);
            var op = (IFileOperation)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("3ad05575-8857-4850-9277-11b85bdb8e09")));
            var sink = new Sink();
            op.SetOperationFlags(Flags);
            op.DeleteItem(item, sink);
            op.PerformOperations();
            return sink.Recycled && !op.GetAnyOperationsAborted();
        }

        [ComImport, Guid("43826d1e-e718-42ee-bc55-a1e261c37bfe"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IShellItem { }

        [ComImport, Guid("947aab5f-0a5c-4c13-b4d6-4bf7836fc9f8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IFileOperation {
            uint Advise(ISink sink);
            void Unadvise(uint cookie);
            void SetOperationFlags(uint flags);
            void SetProgressMessage([MarshalAs(UnmanagedType.LPWStr)] string text);
            void SetProgressDialog(IntPtr dialog);
            void SetProperties(IntPtr properties);
            void SetOwnerWindow(IntPtr window);
            void ApplyPropertiesToItem(IShellItem item);
            void ApplyPropertiesToItems(IntPtr items);
            void RenameItem(IShellItem item, [MarshalAs(UnmanagedType.LPWStr)] string name, ISink sink);
            void RenameItems(IntPtr items, [MarshalAs(UnmanagedType.LPWStr)] string name);
            void MoveItem(IShellItem item, IShellItem to, [MarshalAs(UnmanagedType.LPWStr)] string name, ISink sink);
            void MoveItems(IntPtr items, IShellItem to);
            void CopyItem(IShellItem item, IShellItem to, [MarshalAs(UnmanagedType.LPWStr)] string name, ISink sink);
            void CopyItems(IntPtr items, IShellItem to);
            void DeleteItem(IShellItem item, ISink sink);
            void DeleteItems(IntPtr items);
            void NewItem(IShellItem to, uint attributes, [MarshalAs(UnmanagedType.LPWStr)] string name, [MarshalAs(UnmanagedType.LPWStr)] string template, ISink sink);
            void PerformOperations();
            [return: MarshalAs(UnmanagedType.Bool)] bool GetAnyOperationsAborted();
        }

        [ComImport, Guid("04b0f1a7-9490-44bc-96e1-4296a31252e2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface ISink {
            void StartOperations();
            void FinishOperations(int result);
            void PreRenameItem(uint flags, IShellItem item, IntPtr name);
            void PostRenameItem(uint flags, IShellItem item, IntPtr name, int result, IShellItem made);
            void PreMoveItem(uint flags, IShellItem item, IShellItem to, IntPtr name);
            void PostMoveItem(uint flags, IShellItem item, IShellItem to, IntPtr name, int result, IShellItem made);
            void PreCopyItem(uint flags, IShellItem item, IShellItem to, IntPtr name);
            void PostCopyItem(uint flags, IShellItem item, IShellItem to, IntPtr name, int result, IShellItem made);
            [PreserveSig] int PreDeleteItem(uint flags, IShellItem item);
            [PreserveSig] int PostDeleteItem(uint flags, IShellItem item, int result, IShellItem made);
            void PreNewItem(uint flags, IShellItem to, IntPtr name);
            void PostNewItem(uint flags, IShellItem to, IntPtr name, IntPtr template, uint attributes, int result, IShellItem made);
            void UpdateProgress(uint total, uint done);
            void ResetTimer();
            void PauseTimer();
            void ResumeTimer();
        }

        [ComVisible(true), ClassInterface(ClassInterfaceType.None)]
        sealed class Sink : ISink {
            internal bool Recycled;
            public int PreDeleteItem(uint flags, IShellItem item) { return (flags & WouldRecycle) != 0 ? 0 : unchecked((int)0x80004004); }  // E_ABORT
            public int PostDeleteItem(uint flags, IShellItem item, int result, IShellItem made) { if (result >= 0 && made != null) Recycled = true; return 0; }
            public void StartOperations() { }
            public void FinishOperations(int result) { }
            public void PreRenameItem(uint flags, IShellItem item, IntPtr name) { }
            public void PostRenameItem(uint flags, IShellItem item, IntPtr name, int result, IShellItem made) { }
            public void PreMoveItem(uint flags, IShellItem item, IShellItem to, IntPtr name) { }
            public void PostMoveItem(uint flags, IShellItem item, IShellItem to, IntPtr name, int result, IShellItem made) { }
            public void PreCopyItem(uint flags, IShellItem item, IShellItem to, IntPtr name) { }
            public void PostCopyItem(uint flags, IShellItem item, IShellItem to, IntPtr name, int result, IShellItem made) { }
            public void PreNewItem(uint flags, IShellItem to, IntPtr name) { }
            public void PostNewItem(uint flags, IShellItem to, IntPtr name, IntPtr template, uint attributes, int result, IShellItem made) { }
            public void UpdateProgress(uint total, uint done) { }
            public void ResetTimer() { }
            public void PauseTimer() { }
            public void ResumeTimer() { }
        }
    }
}
