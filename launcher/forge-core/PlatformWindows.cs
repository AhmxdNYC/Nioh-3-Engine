using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace Shrine {
    public sealed class WindowsGameProcess : IGameProcess {
        const uint EVENT_MODIFY_STATE = 0x0002;
        const uint PROCESS_QUERY_LIMITED_INFORMATION = 0x1000;
        const uint STILL_ACTIVE = 259;

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr OpenEventW(uint desiredAccess, bool inheritHandle, string name);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool SetEvent(IntPtr handle);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool CloseHandle(IntPtr handle);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern IntPtr OpenProcess(uint access, bool inherit, int pid);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool GetExitCodeProcess(IntPtr process, out uint exitCode);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool QueryFullProcessImageNameW(IntPtr process, int flags, StringBuilder name, ref int size);

        public bool HasSignal { get { return true; } }

        public bool Signal(string name) {
            IntPtr h = OpenEventW(EVENT_MODIFY_STATE, false, name);
            if (h == IntPtr.Zero) return false;
            try { return SetEvent(h); }
            finally { CloseHandle(h); }
        }

        public bool Listening(string name) {
            IntPtr h = OpenEventW(EVENT_MODIFY_STATE, false, name);
            if (h == IntPtr.Zero) return false;
            CloseHandle(h);
            return true;
        }

        // Windows lets nobody write to a DLL that is in use.
        public bool Uses(string root, string dll) {
            try { using (new FileStream(dll, FileMode.Open, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete)) return false; }
            catch (IOException) { return true; }
            catch (UnauthorizedAccessException) { return false; }
        }

        // Alive / image path via a limited-access handle (works for elevated games where MainModule throws).
        // Returns false when the PID is gone or has exited; exePath is null when the image name is not readable.
        static bool ProbePid(int pid, out string exePath) {
            exePath = null;
            IntPtr h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
            if (h == IntPtr.Zero) return true;  // cannot look inside (access): trust the process list
            try {
                uint code;
                if (GetExitCodeProcess(h, out code) && code != STILL_ACTIVE) return false;
                var sb = new StringBuilder(1024);
                int size = sb.Capacity;
                if (QueryFullProcessImageNameW(h, 0, sb, ref size)) exePath = sb.ToString(0, size);
                return true;
            } finally { CloseHandle(h); }
        }

        public bool IsGame(int pid) {
            try {
                string exe;
                if (!ProbePid(pid, out exe)) return false;
                if (exe != null) return string.Equals(ForgePath.Name(exe), "Nioh3.exe", StringComparison.OrdinalIgnoreCase);
                using (var p = Process.GetProcessById(pid))
                    return string.Equals(p.ProcessName, "Nioh3", StringComparison.OrdinalIgnoreCase);
            } catch { return false; }
        }

        public int[] Pids() {
            Process[] procs;
            try { procs = Process.GetProcessesByName("Nioh3"); } catch { return null; }
            var infos = new List<LiveBridge.GameProcInfo>();
            int self;
            using (var me = Process.GetCurrentProcess()) self = me.Id;
            foreach (var p in procs ?? new Process[0]) {
                try {
                    var info = new LiveBridge.GameProcInfo { Pid = p.Id, Name = p.ProcessName };
                    string exe;
                    info.Exited = !ProbePid(p.Id, out exe);
                    info.ExePath = exe;
                    infos.Add(info);
                } catch { }
                finally { p.Dispose(); }
            }
            return LiveBridge.FilterGamePids(infos, self);
        }
    }

    public sealed class WindowsPlaces : IForgePlaces {
        static string Local(params string[] below) {
            string dir = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            return string.IsNullOrEmpty(dir) ? null : Path.Combine(dir, Path.Combine(below));
        }
        // tests/finished_windows.py: Windows takes these two from the real account, also when all other folders of the program are made up
        // (OneDrive keeps them elsewhere). The program says in its log that it uses the test's.
        internal const string TestDesktop = "N3_TEST_DESKTOP", TestDocuments = "N3_TEST_DOCUMENTS";
        static string Test(string name) {
            string dir = Environment.GetEnvironmentVariable(name);
            return !string.IsNullOrEmpty(dir) && Path.IsPathRooted(dir) ? dir : null;
        }
        internal static bool UsesTests(IForgePlaces places) { return places is WindowsPlaces && Test(TestDesktop) != null && Test(TestDocuments) != null; }
        internal static string Documents { get { return Test(TestDocuments) ?? Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments); } }

        public string State { get { return Local("Nioh3Shrine"); } }
        public string Programs { get { return Environment.GetFolderPath(Environment.SpecialFolder.Programs); } }
        public string Desktop { get { return Test(TestDesktop) ?? Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory); } }
        public string Snapshots { get { return Local("Nioh3Shrine", "snapshots"); } }
        public IEnumerable<string> GameFolders() {
            yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam", "steamapps", "common", "Nioh3");
        }
        public string SaveRoot(string gameFolder) {
            string local = Local("KoeiTecmo", "NIOH3", "Savedata"), docs = Documents;
            if (local != null && Directory.Exists(local)) return local;
            docs = string.IsNullOrEmpty(docs) ? null : Path.Combine(docs, "KoeiTecmo", "NIOH3", "Savedata");
            return docs != null && Directory.Exists(docs) ? docs : local;
        }
        public string SaveLibrary(string gameFolder) { return Local("Nioh3SaveManager", "library"); }
    }
}
