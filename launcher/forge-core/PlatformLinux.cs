using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // The game under Proton / Wine, read from /proc (twin: linux/shrine_settings.py is_game_process).
    public sealed class LinuxGameProcess : IGameProcess {
        const string GameExe = "nioh3.exe";
        // Programs whose command line names Nioh3.exe without being the game: Steam's reaper, Proton's script, the containers (#292).
        static readonly HashSet<string> Wrappers = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "reaper", "steam", "steam.sh", "steamlaunch", "steamwebhelper", "python", "python3", "proton", "pressure-vessel-wrap",
            "pressure-vessel-adverb", "pressure-vessel-launcher", "srt-bwrap", "bwrap", "wineserver", "sh", "bash", "env",
        };
        static readonly HashSet<string> Loaders = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "wine", "wine64", "wine-preloader", "wine64-preloader" };

        readonly string proc;
        public LinuxGameProcess(string procRoot) { proc = procRoot; }

        public bool HasSignal { get { return false; } }
        public bool Signal(string name) { return false; }
        public bool Listening(string name) { int[] p = Pids(); return p != null && p.Length > 0; }

        public int[] Pids() {
            string[] dirs;
            try { dirs = Directory.GetDirectories(proc); } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }
            var found = new List<int>();
            foreach (string d in dirs) {
                int pid;
                if (int.TryParse(Path.GetFileName(d), out pid) && IsGame(pid)) found.Add(pid);
            }
            found.Sort();
            return found.ToArray();
        }

        public bool IsGame(int pid) {
            string dir = Path.Combine(proc, pid.ToString(System.Globalization.CultureInfo.InvariantCulture));
            return IsGame(Read(dir, "cmdline"), Read(dir, "stat"), Read(dir, "comm"));
        }

        // Linux lets anybody write to a DLL that is in use, so a write says nothing. The game loads its modules once, at its start: a module
        // that is on counts as loaded when the running game was started from this folder.
        public bool Uses(string root, string dll) {
            string exe = ForgePath.Real(ForgePath.Join(root, "Nioh3.exe"));
            return (Pids() ?? new int[0]).Any(pid => RunsFrom(pid, exe));
        }

        // The command line names the program as Wine writes it (Z:\home\...), or as Linux does. Proton may use another drive letter, or the
        // name alone: then the files the process has open in memory tell it.
        bool RunsFrom(int pid, string exe) {
            string dir = Path.Combine(proc, pid.ToString(System.Globalization.CultureInfo.InvariantCulture));
            string named = Read(dir, "cmdline").Split(new[] { '\0' }, StringSplitOptions.RemoveEmptyEntries).Select(w => w.Trim()).FirstOrDefault(IsExe);
            string path = named == null ? null : named[0] == '/' ? named : ForgePath.FromZ(named);
            if (path != null) return SameFile(path, exe);
            try {
                foreach (string line in File.ReadLines(Path.Combine(dir, "maps"))) {
                    int at = line.IndexOf('/');
                    if (at >= 0 && IsExe(line) && SameFile(line.Substring(at), exe)) return true;
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return false;
        }
        static bool IsExe(string path) { return ForgePath.Name(path).Equals(GameExe, StringComparison.OrdinalIgnoreCase); }
        static bool SameFile(string path, string exe) { return ForgePath.Real(path).Equals(exe, StringComparison.OrdinalIgnoreCase); }

        // argv[0] is Nioh3.exe, or a Wine loader that already carries the game's name; not a zombie, not a wrapper.
        internal static bool IsGame(string cmdline, string stat, string comm) {
            string[] tail = stat.Substring(stat.LastIndexOf(')') + 1).Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            if (tail.Length > 0 && (tail[0] == "Z" || tail[0] == "X" || tail[0] == "x")) return false;
            string first = cmdline.Split(new[] { '\0' }, StringSplitOptions.RemoveEmptyEntries).FirstOrDefault();
            if (first == null) return false;
            string name = ForgePath.Name(first.Trim());
            if (Wrappers.Contains(name)) return false;
            if (name.Equals(GameExe, StringComparison.OrdinalIgnoreCase)) return true;
            return Loaders.Contains(name) && comm.Trim().Equals(GameExe, StringComparison.OrdinalIgnoreCase);
        }

        static string Read(string dir, string name) {
            try {
                using (var f = new FileStream(Path.Combine(dir, name), FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) {
                    var b = new byte[8192];
                    int n = f.Read(b, 0, b.Length);
                    return Encoding.UTF8.GetString(b, 0, n);
                }
            } catch (IOException) { return ""; } catch (UnauthorizedAccessException) { return ""; }
        }
    }

    public sealed class LinuxPlaces : IForgePlaces {
        const string AppId = "3681010";
        readonly string home;
        readonly Func<string, string> env;
        public LinuxPlaces(string homeFolder, Func<string, string> environment) { home = homeFolder; env = environment; }

        // An XDG folder, or its place in the home folder. A relative one is ignored, as the XDG rules say.
        string Base(string variable, params string[] below) {
            string set = env(variable);
            if (!string.IsNullOrEmpty(set) && Path.IsPathRooted(set)) return set;
            string h = Home();
            return h == null ? null : Path.Combine(new[] { h }.Concat(below).ToArray());
        }
        string Home() {
            string h = env("HOME");
            if (string.IsNullOrEmpty(h)) h = home;
            return !string.IsNullOrEmpty(h) && Path.IsPathRooted(h) ? h : null;
        }
        static string Sub(string dir, params string[] below) { return dir == null ? null : Path.Combine(new[] { dir }.Concat(below).ToArray()); }

        public string State { get { return Sub(Base("XDG_CONFIG_HOME", ".config"), "nioh3-shrine"); } }  // as the Python Mod Forge
        public string Programs { get { return Sub(Base("XDG_DATA_HOME", ".local", "share"), "applications"); } }
        public string Desktop { get { return null; } }  // Mod Forge puts nothing there on Linux
        public string Snapshots { get { return Sub(Base("XDG_DATA_HOME", ".local", "share"), "nioh3-shrine", "snapshots"); } }

        IEnumerable<string> SteamRoots() {
            string h = Home();
            if (h == null) yield break;
            yield return Path.Combine(h, ".steam", "steam");
            yield return Path.Combine(h, ".local", "share", "Steam");
            yield return Path.Combine(h, ".var", "app", "com.valvesoftware.Steam", ".local", "share", "Steam");
            yield return Path.Combine(h, "snap", "steam", "common", ".local", "share", "Steam");
        }
        public IEnumerable<string> GameFolders() { return SteamRoots().SelectMany(Libraries).Distinct().Select(r => Path.Combine(r, "steamapps", "common", "Nioh3")); }

        // Steam's own folder, and the ones on other disks (an SD card), as steamapps/libraryfolders.vdf lists them: "path"  "/run/media/..."
        static IEnumerable<string> Libraries(string steam) {
            var found = new List<string> { steam };
            try {
                string file = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
                if (File.Exists(file)) foreach (string line in File.ReadAllLines(file)) {
                    string[] part = line.Split('"');
                    if (part.Length == 5 && part[1] == "path" && Path.IsPathRooted(part[3])) found.Add(part[3]);
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return found;
        }

        // C:\Users\<player> of the game: steamapps/common/Nioh3 -> steamapps/compatdata/<app>/pfx, else the same in Steam's own folders.
        string PlayerFolder(string gameFolder) {
            var apps = new List<string>();
            if (!string.IsNullOrEmpty(gameFolder)) {
                string common = Path.GetDirectoryName(Path.GetFullPath(gameFolder).TrimEnd(Path.DirectorySeparatorChar));
                if (common != null && Path.GetDirectoryName(common) != null) apps.Add(Path.GetDirectoryName(common));
            }
            apps.AddRange(SteamRoots().Select(r => Path.Combine(r, "steamapps")));
            foreach (string a in apps) {
                string users = Path.Combine(a, "compatdata", AppId, "pfx", "drive_c", "users");
                if (!Directory.Exists(users)) continue;
                string steam = Path.Combine(users, "steamuser");
                if (Directory.Exists(steam)) return steam;
                string other = Directory.GetDirectories(users).Where(d => !Path.GetFileName(d).Equals("Public", StringComparison.OrdinalIgnoreCase))
                    .OrderBy(d => d, StringComparer.Ordinal).FirstOrDefault();
                if (other != null) return other;
            }
            return null;
        }

        public string SaveRoot(string gameFolder) {
            string user = PlayerFolder(gameFolder);
            if (user == null) return null;
            string local = Path.Combine(user, "AppData", "Local", "KoeiTecmo", "NIOH3", "Savedata");
            string docs = Path.Combine(user, "Documents", "KoeiTecmo", "NIOH3", "Savedata");
            return !Directory.Exists(local) && Directory.Exists(docs) ? docs : local;
        }
        public string SaveLibrary(string gameFolder) { return Sub(PlayerFolder(gameFolder), "AppData", "Local", "Nioh3SaveManager", "library"); }
    }
}
