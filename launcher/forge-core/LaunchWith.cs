using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // "Launch with": how the Launch Nioh 3 button starts the game.
    // Steam (default), Nioh3.exe directly, or a program the player picks (Playnite, another launcher, a .bat or .lnk).
    // Nothing here runs on its own: a process is only started from Start(), which the Play click (and the
    // launch wrapper / vanilla / emergency capture paths) call.
    public enum LaunchMethod { Steam = 0, Direct = 1, Custom = 2 }

    public sealed class LaunchSettings {
        public LaunchMethod Method = LaunchMethod.Steam;
        public string DirectArgs = "";
        public string CustomPath = "";
        public string CustomArgs = "";
        public string CustomWorkDir = "";

        public LaunchSettings Copy() { return (LaunchSettings)MemberwiseClone(); }

        // Saved next to forge-prefs.json, in Mod Forge's own settings folder (never in Steam or the game folder).
        public static string PathFor(string settingsPath) {
            return Path.Combine(Path.GetDirectoryName(ForgePrefs.PathFor(settingsPath)), "launch-with.json");
        }

        public static LaunchSettings Load(string settingsPath) {
            try {
                string path = PathFor(settingsPath);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return new LaunchSettings();
                return Parse(File.ReadAllText(path, Encoding.UTF8));
            } catch { return new LaunchSettings(); }
        }

        // Unknown or broken values fall back to Steam, the current behaviour.
        // On Linux the file has the shape of the Python Mod Forge: {"method", "argv", "cwd"}.
        public static LaunchSettings Parse(string json) { return Parse(json, !ForgePath.Windows); }
        internal static LaunchSettings Parse(string json, bool linux) {
            var s = new LaunchSettings();
            try {
                var dict = new JavaScriptSerializer().DeserializeObject(json ?? "") as Dictionary<string, object>;
                if (dict == null) return s;
                object v;
                if (dict.TryGetValue("method", out v)) s.Method = GameLauncher.ParseMethod(v as string);
                if (linux) {
                    if (s.Method == LaunchMethod.Direct) s.Method = LaunchMethod.Steam;  // Nioh3.exe only runs inside Proton
                    var argv = dict.TryGetValue("argv", out v) ? v as object[] : null;
                    if (argv != null && argv.Length > 0 && argv.All(a => a is string)) {
                        s.CustomPath = (string)argv[0];
                        s.CustomArgs = LinuxLaunch.Join(argv.Skip(1).Cast<string>());
                    }
                    var alone = dict.TryGetValue("args", out v) ? v as object[] : null;
                    if (s.CustomPath.Length == 0 && alone != null && alone.All(a => a is string)) s.CustomArgs = LinuxLaunch.Join(alone.Cast<string>());
                    s.CustomWorkDir = Str(dict, "cwd");
                    return s;
                }
                s.DirectArgs = Str(dict, "directArgs");
                s.CustomPath = Str(dict, "customPath");
                s.CustomArgs = Str(dict, "customArgs");
                s.CustomWorkDir = Str(dict, "customWorkDir");
            } catch { return new LaunchSettings(); }
            return s;
        }

        static string Str(Dictionary<string, object> dict, string key) {
            object v;
            string text = dict.TryGetValue(key, out v) ? v as string : null;
            if (text == null) return "";
            return text.Length > GameLauncher.MaxFieldLength ? text.Substring(0, GameLauncher.MaxFieldLength) : text;
        }

        public string ToJson() { return ToJson(!ForgePath.Windows); }
        internal string ToJson(bool linux) {
            if (linux) {
                var words = LinuxLaunch.Words(this);
                bool alone = words.Count > 0 && LinuxLaunch.Program(this).Length == 0;  // the first of "argv" is the program: arguments without one are kept apart
                var file = new Dictionary<string, object> { { "method", GameLauncher.MethodId(Method) }, { "argv", alone ? new List<string>() : words }, { "cwd", CustomWorkDir ?? "" } };
                if (alone) file["args"] = words;
                return new JavaScriptSerializer().Serialize(file);
            }
            return new JavaScriptSerializer().Serialize(new Dictionary<string, object> {
                { "method", GameLauncher.MethodId(Method) },
                { "directArgs", DirectArgs ?? "" },
                { "customPath", CustomPath ?? "" },
                { "customArgs", CustomArgs ?? "" },
                { "customWorkDir", CustomWorkDir ?? "" }
            });
        }

        public void Save(string settingsPath) {
            string path = PathFor(settingsPath);
            string dir = Path.GetDirectoryName(path);
            if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
            string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try {
                AtomicIo.WriteBeside(temp, path, ToJson());
                AtomicIo.PutInPlace(temp, path);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }

    public sealed class LaunchPlan {
        public ProcessStartInfo StartInfo;
        public IList<string> Words;           // Linux, a program of its own: it and its arguments
        public IList<string> Variables = new string[0];  // what it finds set besides: NAME=value
        public IList<ForgeCommand> Commands;  // Steam: the ways to ask it; null for a program of its own
        public string Error;
        public string Note;                   // something in the command was left out, or null
        public string Description;
        public bool Ok { get { return Error == null; } }
    }

    public static class GameLauncher {
        public const string SteamUrl = "steam://rungameid/3681010";
        public const int MaxFieldLength = 2048;
        public static readonly string[] CustomExtensions = { ".exe", ".bat", ".cmd", ".lnk", ".url" };
        // Characters cmd.exe treats specially. A .bat/.cmd always runs through cmd.exe, so its arguments may not hold them.
        const string CmdMeta = "&|<>^%!";

        // Selftest hook: when set, Start() hands it the ProcessStartInfo instead of starting anything.
        public static Action<ProcessStartInfo> StartHook;

        public static LaunchMethod ParseMethod(string raw) {
            switch ((raw ?? "").Trim().ToLowerInvariant()) {
                case "direct": return LaunchMethod.Direct;
                case "custom": return LaunchMethod.Custom;
                default: return LaunchMethod.Steam;
            }
        }

        public static string MethodId(LaunchMethod m) {
            return m == LaunchMethod.Direct ? "direct" : m == LaunchMethod.Custom ? "custom" : "steam";
        }

        public static string MethodLabel(LaunchMethod m) {
            return m == LaunchMethod.Direct ? "Nioh3.exe directly" : m == LaunchMethod.Custom ? "Custom program" : "Steam";
        }

        // Players often paste paths from Explorer's "Copy as path", which wraps them in quotes.
        public static string CleanPath(string raw) {
            string p = (raw ?? "").Trim();
            if (p.Length >= 2 && p[0] == '"' && p[p.Length - 1] == '"') p = p.Substring(1, p.Length - 2).Trim();
            return p;
        }

        public static string ValidateArgs(string args, bool viaCmd) {
            if (string.IsNullOrEmpty(args)) return null;
            if (args.Length > MaxFieldLength) return "The arguments are too long.";
            foreach (char c in args)
                if (char.IsControl(c)) return "The arguments can't contain line breaks or control characters.";
            int quotes = 0;
            foreach (char c in args) if (c == '"') quotes++;
            if (quotes % 2 != 0) return "The arguments have an unmatched double quote (\").";
            if (viaCmd && args.IndexOfAny(CmdMeta.ToCharArray()) >= 0)
                return "Arguments for a .bat or .cmd file can't contain any of these characters: " + CmdMeta + "  (cmd.exe would treat them as commands).";
            return null;
        }

        // Builds what Play would start, without starting it. Error is set (and StartInfo null) when it can't start.
        public static LaunchPlan Plan(LaunchSettings s, string gameRoot) { return Plan(s, gameRoot, !ForgePath.Windows); }
        internal static LaunchPlan Plan(LaunchSettings s, string gameRoot, bool linux) {
            if (s == null) s = new LaunchSettings();
            var plan = new LaunchPlan();
            if (s.Method == LaunchMethod.Steam) {
                plan.Commands = ForgePlatform.Desktop.Open(SteamUrl);
                if (plan.Commands.Count == 0) { plan.Error = "Steam was not found. Start Nioh 3 from Steam; your mods are already set."; return plan; }
                plan.StartInfo = plan.Commands[0].Start;
                plan.Description = "Steam";
                return plan;
            }
            if (linux && s.Method == LaunchMethod.Direct) { plan.Error = "On Linux Nioh3.exe only runs inside Proton. Pick Steam or a custom program (Tools > Launch with)."; return plan; }
            if (linux) return LinuxLaunch.Plan(s);
            if (s.Method == LaunchMethod.Direct) {
                if (string.IsNullOrEmpty(gameRoot)) { plan.Error = "Choose the game folder first, so Mod Forge can find Nioh3.exe."; return plan; }
                string exe = EngineLayout.At(gameRoot, "Nioh3.exe");
                if (!File.Exists(exe)) { plan.Error = "Nioh3.exe was not found in " + gameRoot + ". Check the game folder, or switch Launch with back to Steam (Tools > Launch with)."; return plan; }
                string args = (s.DirectArgs ?? "").Trim();
                string bad = ValidateArgs(args, false);
                if (bad != null) { plan.Error = "Nioh3.exe arguments: " + bad; return plan; }
                plan.StartInfo = new ProcessStartInfo(exe, args) { UseShellExecute = false, WorkingDirectory = gameRoot };
                plan.Description = "Nioh3.exe";
                return plan;
            }

            string path = CleanPath(s.CustomPath);
            if (path.Length == 0) { plan.Error = "Pick the program to launch with first (Tools > Launch with > Custom program)."; return plan; }
            if (path.IndexOfAny(Path.GetInvalidPathChars()) >= 0 || !Path.IsPathRooted(path) || path.StartsWith("\\\\?\\", StringComparison.Ordinal)) {
                plan.Error = "Use the full path of the program, for example C:\\Games\\Playnite\\Playnite.DesktopApp.exe."; return plan;
            }
            try { path = Path.GetFullPath(path); } catch { plan.Error = "That program path isn't valid: " + path; return plan; }
            if (Directory.Exists(path)) { plan.Error = "That path is a folder. Pick the program file inside it."; return plan; }
            if (!File.Exists(path)) { plan.Error = "The program to launch with was not found: " + path; return plan; }
            string ext = Path.GetExtension(path).ToLowerInvariant();
            if (Array.IndexOf(CustomExtensions, ext) < 0) {
                plan.Error = "Mod Forge can launch .exe, .bat, .cmd, .lnk or .url files. \"" + Path.GetFileName(path) + "\" is not one of them."; return plan;
            }
            if (IsModForgeItself(path)) {
                plan.Error = "That is Mod Forge itself. Pick the launcher that starts Nioh 3 instead."; return plan;
            }
            string customArgs = (s.CustomArgs ?? "").Trim();
            bool viaCmd = ext == ".bat" || ext == ".cmd";
            string argErr = ValidateArgs(customArgs, viaCmd);
            if (argErr != null) { plan.Error = "Program arguments: " + argErr; return plan; }
            if (ext == ".url" && customArgs.Length > 0) { plan.Error = "Internet shortcuts (.url) can't take arguments. Clear the arguments box."; return plan; }

            string work = CleanPath(s.CustomWorkDir);
            if (work.Length > 0) {
                if (work.IndexOfAny(Path.GetInvalidPathChars()) >= 0 || !Path.IsPathRooted(work)) { plan.Error = "Use the full path for the working folder."; return plan; }
                if (!Directory.Exists(work)) { plan.Error = "The working folder was not found: " + work; return plan; }
            } else {
                work = Path.GetDirectoryName(path) ?? "";
            }

            // .exe/.bat/.cmd: CreateProcess with the arguments as given, no shell in between.
            // .lnk/.url: Windows has to resolve the shortcut, which only the shell can do.
            bool shell = ext == ".lnk" || ext == ".url";
            plan.StartInfo = new ProcessStartInfo(path, customArgs) { UseShellExecute = shell, WorkingDirectory = work };
            plan.Description = Path.GetFileName(path);
            return plan;
        }

        static bool IsModForgeItself(string path) {
            try {
                string self = Path.GetFullPath(ForgePlatform.ExePath());
                if (string.Equals(self, path, StringComparison.OrdinalIgnoreCase)) return true;
            } catch { }
            return Path.GetFileName(path).StartsWith("Nioh3ModForge", StringComparison.OrdinalIgnoreCase)
                && Path.GetExtension(path).Equals(".exe", StringComparison.OrdinalIgnoreCase);
        }

        // Starts the planned process. Returns null on success or a message for the player.
        public static string Start(LaunchPlan plan) {
            if (plan == null) return "Nothing to launch.";
            if (!plan.Ok) return plan.Error;
            if (StartHook != null) { StartHook(plan.StartInfo); return null; }
            try {
                if (plan.Commands != null) ForgePlatform.Run(plan.Commands, "Steam was not found.");
                else if (plan.Words != null) OwnSession.Start(plan);
                else using (Process.Start(plan.StartInfo)) { }
                return null;
            } catch (Exception error) {
                return "Could not start " + plan.Description + ": " + error.Message;
            }
        }
    }
}
