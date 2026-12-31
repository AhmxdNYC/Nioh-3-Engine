using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace Shrine {
    // "Launch with" on Linux: Steam, or a command of the player (Faugus, Lutris, Heroic, a script). It runs without a shell in between.
    // Same rules and same file as the Python Mod Forge (linux/shrine_launch.py):
    // - %command% is a word of Steam's launch options: it is left out. Words after it are plain arguments.
    // - Another word before it that looks like NAME=value is set as an environment variable. The first word left is the program.
    // - WINEDLLOVERRIDES gets dinput8=n,b, or the mods do not load. A value that names dinput8 already stays as it is.
    public static class LinuxLaunch {
        const int MaxWords = 64;
        const string DllVariable = "WINEDLLOVERRIDES", DllOverride = "dinput8=n,b";
        static readonly string[] Own = { "shrine.sh", "shrine_tk.py", "shrine_web.py", "nioh3modforge", "nioh3-mod-forge" };

        // What the plan asks the system. A test answers itself.
        internal static Func<string, string> Env = Environment.GetEnvironmentVariable;
        internal static Func<string, bool> OnPath = ForgePath.OnPath, CanRun = ForgePath.CanRun;

        // Words of a line, with the quotes of a shell. An unmatched quote is an error.
        public static List<string> Split(string line) {
            var words = new List<string>();
            var word = new StringBuilder();
            bool open = false;
            char quote = '\0';
            string text = line ?? "";
            for (int i = 0; i < text.Length; i++) {
                char c = text[i];
                if (quote == '\'') { if (c == quote) quote = '\0'; else word.Append(c); }
                else if (c == '\\' && i + 1 == text.Length) throw new IOException("The arguments end with a \\.");
                else if (c == '\\' && (quote == '\0' || text[i + 1] == '"' || text[i + 1] == '\\')) { word.Append(text[++i]); open = true; }
                else if (quote == '"') { if (c == quote) quote = '\0'; else word.Append(c); }
                else if (c == '"' || c == '\'') { quote = c; open = true; }
                else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { if (open) words.Add(word.ToString()); word.Length = 0; open = false; }
                else { word.Append(c); open = true; }
            }
            if (quote != '\0') throw new IOException("The arguments have an unmatched quote.");
            if (open) words.Add(word.ToString());
            return words;
        }

        public static string Join(IEnumerable<string> words) {
            return string.Join(" ", words.Select(w => w.Length > 0 && w.All(c => c < 128 && char.IsLetterOrDigit(c) || "@%_-+=:,./".IndexOf(c) >= 0) ? w : "'" + w.Replace("'", "'\"'\"'") + "'").ToArray());
        }

        static bool IsVariable(string word, out string name, out string value) {
            int eq = word.IndexOf('=');
            name = eq > 0 ? word.Substring(0, eq) : null;
            value = eq > 0 ? word.Substring(eq + 1) : null;
            return name != null && !char.IsDigit(name[0]) && name.All(c => c == '_' || c < 128 && char.IsLetterOrDigit(c));
        }

        static bool IsSteamWord(string word) { return word.Trim().Equals("%command%", StringComparison.OrdinalIgnoreCase); }

        // The words to run; the variables among them go to `env`.
        internal static List<string> Take(IEnumerable<string> words, IDictionary<string, string> env) {
            var run = new List<string>();
            bool after = false;
            foreach (string word in words) {
                string name, value;
                if (IsSteamWord(word)) after = true;
                else if (!after && IsVariable(word, out name, out value)) env[name] = value;
                else run.Add(word);
            }
            return run;
        }

        internal static string MergeOverride(string value) {
            value = value ?? "";
            foreach (string entry in value.Split(';'))
                foreach (string name in entry.Split('=')[0].Split(',')) {
                    string n = name.Trim().ToLowerInvariant();
                    if (n == "dinput8" || n == "dinput8.dll") return value;
                }
            value = value.Trim().TrimEnd(';');
            return value.Length > 0 ? value + ";" + DllOverride : DllOverride;
        }

        static string Home(string path) {
            if (path != "~" && !path.StartsWith("~/", StringComparison.Ordinal)) return path;
            string home = Env("HOME");
            return string.IsNullOrEmpty(home) ? path : home.TrimEnd('/') + path.Substring(1);
        }

        internal static LaunchPlan Plan(LaunchSettings s) {
            var plan = new LaunchPlan();
            var env = new Dictionary<string, string>();
            List<string> words;
            try { words = Words(s); } catch (IOException error) { plan.Error = error.Message; return plan; }
            if (words.Count > MaxWords) { plan.Error = "Too many arguments."; return plan; }
            if (words.Any(w => w.Length > GameLauncher.MaxFieldLength || w.IndexOfAny(new[] { '\0', '\r', '\n' }) >= 0)) { plan.Error = "The command can't contain line breaks or control characters."; return plan; }
            var run = Take(words, env);
            if (Program(s).Length == 0 || run.Count == 0 || run[0].Trim().Length == 0) { plan.Error = "Pick the program to launch with first (Tools > Launch with > Custom program)."; return plan; }
            string program = run[0], cwd = Home((s.CustomWorkDir ?? "").Trim());
            if (Own.Contains(ForgePath.Name(program).ToLowerInvariant())) { plan.Error = "That is Mod Forge itself. Pick the launcher that starts Nioh 3 instead."; return plan; }
            if (program.IndexOf('/') >= 0 || program[0] == '~') {
                program = Home(program);
                if (!Path.IsPathRooted(program)) plan.Error = "Use the full path of the program, for example /usr/bin/lutris.";
                else if (Directory.Exists(program)) plan.Error = "That path is a folder. Pick the program file inside it.";
                else if (!File.Exists(program)) plan.Error = "The program to launch with was not found: " + program;
                else if (!CanRun(program)) plan.Error = "That file is not executable: " + program + " (run chmod +x on it, or put bash in front of it).";
                if (cwd.Length == 0) cwd = Path.GetDirectoryName(program) ?? "";
            } else if (!OnPath(program)) plan.Error = "The program to launch with was not found on PATH: " + program;
            if (plan.Error == null && !string.IsNullOrEmpty(s.CustomWorkDir)) {
                if (!Path.IsPathRooted(cwd)) plan.Error = "Use the full path for the working folder.";
                else if (!Directory.Exists(cwd)) plan.Error = "The working folder was not found: " + cwd;
            }
            if (plan.Error != null) return plan;
            string have;
            if (!env.TryGetValue(DllVariable, out have)) have = Env(DllVariable);
            env[DllVariable] = MergeOverride(have);
            plan.StartInfo = new ProcessStartInfo(program, ForgePath.CommandLine(run.Skip(1))) { UseShellExecute = false, WorkingDirectory = cwd };
            foreach (var pair in env) plan.StartInfo.EnvironmentVariables[pair.Key] = pair.Value;
            plan.Variables = env.Select(p => p.Key + "=" + Join(new[] { p.Value })).ToList();
            plan.Words = new[] { program }.Concat(run.Skip(1)).ToList();
            plan.Description = ForgePath.Name(program);
            if (words.Any(IsSteamWord)) plan.Note = "%command% is only for Steam launch options; removed.";
            return plan;
        }

        internal static string Program(LaunchSettings s) {
            string program = (s.CustomPath ?? "").Trim();
            return program.Length >= 2 && program[0] == program[program.Length - 1] && (program[0] == '"' || program[0] == '\'') ? program.Substring(1, program.Length - 2).Trim() : program;
        }

        // The command as the file keeps it: the program and its arguments, one text each.
        internal static List<string> Words(LaunchSettings s) {
            string program = Program(s);
            var words = Split(s.CustomArgs);
            if (program.Length > 0) words.Insert(0, program);
            return words;
        }

        // A tip for the launcher that is named in the command.
        public static string Hint(LaunchSettings s) {
            string line = ((s.CustomPath ?? "") + " " + (s.CustomArgs ?? "")).ToLowerInvariant();
            if (line.Contains("faugus")) return "Faugus: program faugus-launcher, arguments --game <id> (the id is the game's title in lower case with dashes, for example nioh-3; it is the gameid in ~/.local/share/faugus-launcher/games.json). Faugus passes this environment on to the game. If the mods still don't load (for example the game's runner in Faugus is Steam), also add WINEDLLOVERRIDES=dinput8=n,b to Launch Arguments in the game's settings in Faugus.";
            if (line.Contains("lutris")) return "Lutris: program lutris, arguments lutris:rungame/<slug>. If Lutris is already open it may start the game with its own environment, so also add dinput8 = n,b under the game's Configure > Runner options > DLL overrides.";
            if (line.Contains("heroic")) return "Heroic: program heroic, arguments --no-gui --no-sandbox \"heroic://launch/...\". If Heroic is already open it may start the game with its own environment, so also add WINEDLLOVERRIDES=dinput8=n,b to the game's environment variables in Heroic.";
            return "Any launcher that starts Nioh 3 through Wine or Proton works. Words like NAME=value are set as environment variables, %command% isn't needed, and WINEDLLOVERRIDES gets dinput8=n,b for the mods.";
        }
    }

    // Starts a program in a session of its own, with nothing to read and its output thrown away: closing Mod Forge or the terminal it was
    // started from does not end it, and it writes nothing there. As linux/shrine_launch.py. The system's own call does it (posix_spawn): it
    // needs no other program, and says when the program cannot be started.
    static class OwnSession {
        const short DefaultSignals = 0x04, SignalMask = 0x08, NewSession = 0x80;
        const int ReadOnly = 0, WriteOnly = 1, Room = 1024;  // more than any system needs for these

        [DllImport("libc")] static extern int posix_spawnp(out int pid, string file, IntPtr actions, IntPtr attributes, IntPtr[] args, IntPtr[] env);
        [DllImport("libc")] static extern int posix_spawn_file_actions_init(IntPtr actions);
        [DllImport("libc")] static extern int posix_spawn_file_actions_addopen(IntPtr actions, int file, string path, int how, uint rights);
        [DllImport("libc")] static extern int posix_spawn_file_actions_addchdir_np(IntPtr actions, string folder);
        [DllImport("libc")] static extern int posix_spawn_file_actions_destroy(IntPtr actions);
        [DllImport("libc")] static extern int posix_spawnattr_init(IntPtr attributes);
        [DllImport("libc")] static extern int posix_spawnattr_setflags(IntPtr attributes, short flags);
        [DllImport("libc")] static extern int posix_spawnattr_setsigdefault(IntPtr attributes, IntPtr signals);
        [DllImport("libc")] static extern int posix_spawnattr_setsigmask(IntPtr attributes, IntPtr signals);
        [DllImport("libc")] static extern int posix_spawnattr_destroy(IntPtr attributes);
        [DllImport("libc")] static extern int sigemptyset(IntPtr signals);
        [DllImport("libc")] static extern int sigfillset(IntPtr signals);
        [DllImport("libc")] static extern int waitpid(int pid, IntPtr status, int how);

        internal static void Start(LaunchPlan plan) {
            int pid;
            try { pid = Spawn(plan.StartInfo.WorkingDirectory, plan.Words, plan.StartInfo.EnvironmentVariables); }
            catch (EntryPointNotFoundException) { using (Process.Start(plan.StartInfo)) { } return; }  // a system too old for it: started as any program
            catch (DllNotFoundException) { using (Process.Start(plan.StartInfo)) { } return; }
            new Thread(delegate() { waitpid(pid, IntPtr.Zero, 0); }) { IsBackground = true, Name = "Launched program" }.Start();  // or it stays in the list of processes when it has ended
        }

        static int Spawn(string folder, IList<string> words, System.Collections.Specialized.StringDictionary env) {
            var texts = new List<IntPtr>();
            Func<IEnumerable<string>, IntPtr[]> list = all => {
                var made = all.Select(t => Marshal.StringToHGlobalAnsi(t)).ToList();
                texts.AddRange(made);
                made.Add(IntPtr.Zero);
                return made.ToArray();
            };
            IntPtr actions = Marshal.AllocHGlobal(Room), attributes = Marshal.AllocHGlobal(Room), signals = Marshal.AllocHGlobal(Room);
            bool hasActions = false, hasAttributes = false;
            try {
                Need(posix_spawn_file_actions_init(actions));
                hasActions = true;
                for (int file = 0; file <= 2; file++) Need(posix_spawn_file_actions_addopen(actions, file, "/dev/null", file == 0 ? ReadOnly : WriteOnly, 0));
                if (!string.IsNullOrEmpty(folder)) Need(posix_spawn_file_actions_addchdir_np(actions, folder));
                Need(posix_spawnattr_init(attributes));
                hasAttributes = true;
                Need(posix_spawnattr_setflags(attributes, (short)(DefaultSignals | SignalMask | NewSession)));
                sigfillset(signals);  // .NET ignores some; a program inherits that
                Need(posix_spawnattr_setsigdefault(attributes, signals));
                sigemptyset(signals);
                Need(posix_spawnattr_setsigmask(attributes, signals));
                int pid;
                Need(posix_spawnp(out pid, words[0], actions, attributes, list(words), list(env.Cast<System.Collections.DictionaryEntry>().Select(e => e.Key + "=" + e.Value))));
                return pid;
            } finally {
                if (hasActions) posix_spawn_file_actions_destroy(actions);
                if (hasAttributes) posix_spawnattr_destroy(attributes);
                foreach (var room in texts.Concat(new[] { actions, attributes, signals })) Marshal.FreeHGlobal(room);
            }
        }

        static void Need(int error) { if (error != 0) throw new Win32Exception(error); }
    }
}
