using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Privacy scrub for everything a Mod Forge report sends (snapshot text, bundle files, file paths). The rules are the ones of the
    // Reports DLL (mod/tools/reports/src/scrub_calc.h says them), and mod/tools/reports/tests/scrub_cases.json runs through both:
    // change that file first. After the mail addresses all rules are one pattern, so the first that fits at a place wins and
    // nothing is looked at twice.
    public static class ForgeScrub {
        public static string UserOverride, PcOverride, ProfileOverride;   // selftest only
        public static string Game = "";   // the game folder of the report that is being made

        public static string Text(string s) {
            if (string.IsNullOrEmpty(s)) return s ?? "";
            s = Secrets(s);
            bool real = UserOverride == null && ProfileOverride == null;
            return Apply(s, Game, new[] { ProfileOverride ?? Environment.GetEnvironmentVariable("USERPROFILE"), real ? Environment.GetEnvironmentVariable("HOME") : null },
                new[] { UserOverride ?? Environment.UserName }, PcOverride ?? Environment.MachineName);
        }

        // Our own replacements stay as they are: with an account named "User", text scrubbed twice read "<<user>>".
        internal const string Placeholders = @"<user>|<pc>|<steamid>|<mail>|<game>|<redacted>|%USERPROFILE%|\$HOME(?![A-Za-z0-9_])";
        const string NotWord = @"(?<![A-Za-z0-9_])", WordEnd = @"(?![A-Za-z0-9_])";
        // a word starts here, also behind "\n" or "\u00e9" of JSON text
        const string WordStart = @"(?:" + NotWord + @"|(?<=(?<!\\)\\[nrtbf])|(?<=(?<!\\)\\\\\\[nrtbf])|(?<=(?<!\\)\\u[0-9A-Fa-f]{4}))";
        const string Local = @"A-Za-z0-9._%+\-'\u0080-\uFFFF";
        const string Mail = "(?<![" + Local + @"])(?<k1>(?:(?<=(?<!\\)\\)(?:u[0-9A-Fa-f]{4}|[nrtbf]))?)(?<mail>[" + Local + @"]+@(?![.\-])(?:[A-Za-z0-9\-\u0080-\uFFFF]*\.)+[A-Za-z\u0080-\uFFFF]{2,})";
        const string Root = @"(?<![A-Za-z0-9_.\-)\\/\u0080-\uFFFF])";   // before a \media\ that is the one of the system
        const string Folders = @"(?<k2>(?:(?<![\\/])[\\/]+(?:users|home)|(?:(?<![\\/])[\\/]+|" + WordStart + @")run[\\/]+media|" + Root + @"[\\/]+media)[\\/]+)(?<name>(?:\\u[0-9A-Fa-f]{4}|[^\\/""<>|:*\r\n\t])+)";
        const string SteamIds = @"(?<k3>(?<![\\/])[\\/]+userdata[\\/]+)(?<sid>[0-9]{5,})|(?<![0-9])(?<sid>7656119[0-9]{10})(?![0-9])";

        static readonly Regex MailRule = new Regex(Mail, RegexOptions.CultureInvariant);
        static readonly object cacheLock = new object();
        static string cacheKey;
        static Regex cache;

        public static string Apply(string s, string game, string[] profiles, string[] users, string pc) {
            if (string.IsNullOrEmpty(s)) return s ?? "";
            string key = game + "\n" + string.Join("\n", profiles) + "\n\n" + string.Join("\n", users) + "\n" + pc;
            Regex r;
            lock (cacheLock) {
                if (cacheKey != key) { cache = Build(game, profiles, users, pc); cacheKey = key; }
                r = cache;
            }
            if (s.IndexOf('@') >= 0) s = MailRule.Replace(s, "${k1}<mail>");
            return r.Replace(s, m => {
                if (m.Groups["own"].Success) return m.Value;
                string keep = m.Groups["k2"].Value + m.Groups["k3"].Value;
                return keep + (m.Groups["game"].Success ? "<game>" : m.Groups["sid"].Success ? "<steamid>"
                    : m.Groups["pc"].Success ? "<pc>" : "<user>");
            });
        }

        static Regex Build(string game, string[] profiles, string[] users, string pc) {
            var paths = new List<KeyValuePair<string, string>>();
            var names = new List<KeyValuePair<string, string>>();
            Action<List<KeyValuePair<string, string>>, string, string> add = (to, value, kind) => {
                value = (value ?? "").TrimEnd('\\', '/');
                if (Encoding.UTF8.GetByteCount(value) >= 3 && !to.Any(x => x.Key == value)) to.Add(new KeyValuePair<string, string>(value, kind));
            };
            Action<string, string> path = (value, kind) => {
                value = (value ?? "").TrimEnd('\\', '/');
                bool owned = false;
                foreach (Match m in Regex.Matches(value, Folders, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)) {
                    owned = true;   // its owner may have another name than the account
                    if (!m.Groups["name"].Value.Equals("public", StringComparison.OrdinalIgnoreCase)) add(names, m.Groups["name"].Value, "user");
                }
                if ((kind == "home" && owned) || value.Length < 4 || value.IndexOfAny(new[] { '\\', '/' }) < 0) return;
                add(paths, value, kind);
                if (Regex.IsMatch(value, @"^[zZ]:[\\/]")) add(paths, value.Substring(2), kind);   // Proton's drive for "/"
            };
            path(game, "game");
            foreach (string p in profiles) path(p, "home");
            foreach (string u in users) add(names, u, "user");
            add(names, pc, "pc");
            var all = new List<string> { "(?<own>" + Placeholders + ")" };
            foreach (var p in paths.OrderByDescending(x => x.Key.Length))
                all.Add((p.Key[0] == '\\' || p.Key[0] == '/' ? @"(?<![A-Za-z0-9_\\/])" : "") + "(?<" + p.Value + ">" + Value(p.Key) + ")" + WordEnd);
            all.Add(Folders);
            foreach (var n in names.OrderByDescending(x => x.Key.Length))
                all.Add(WordStart + "(?<" + n.Value + ">" + Value(n.Key) + ")" + WordEnd);
            all.Add(SteamIds);
            // most places of a text need no look at all these
            string first = string.Concat(paths.Concat(names).Select(x => "\\u" + ((int)x.Key[0]).ToString("x4", CultureInfo.InvariantCulture)).Distinct().ToArray());
            return new Regex(@"(?=[<%$\\/r7?\uFFFD" + first + "])(?:" + string.Join("|", all.ToArray()) + ")", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        }

        // Any slashes, any number of them (JSON text); a letter outside ASCII also fits what a log makes of it.
        static string Value(string value) {
            bool lossy = value.Count(c => c < 128 && char.IsLetterOrDigit(c)) >= 3;
            return Regex.Replace(value, @"[\\/]+|[\u0080-\uFFFF]+|[^\\/\u0080-\uFFFF]+", m => {
                char c = m.Value[0];
                if (c == '\\' || c == '/') return @"[\\/]+";
                if (c < 128) return Regex.Escape(m.Value);
                return lossy ? "(?:" + m.Value + @"|(?:[?\uFFFD]|\\u[0-9A-Fa-f]{4}){1," + m.Length * 4 + "})" : m.Value;
            });
        }

        static readonly Lazy<Regex> secretLines = new Lazy<Regex>(() => new Regex(@"(?im)^[ \t]*""?("
            + string.Join("|", SettingsCatalog.Uses("installId").Concat(SettingsCatalog.Uses("reportBypass")).Select(k => Regex.Escape(k[1])).ToArray()) + @")""?[ \t]*[=:].*$"));

        // ini/yaml/json lines that must never leave the PC
        public static string DropSecrets(string text) {
            if (string.IsNullOrEmpty(text)) return text ?? "";
            text = secretLines.Value.Replace(text, "$1 = (removed)");
            text = SecretJson.Replace(text, "$1\"(removed)\"");
            return SecretLine.Replace(text, m => m.Groups[1].Value + " = (removed)" + (m.Value.EndsWith("\r", StringComparison.Ordinal) ? "\r" : ""));
        }

        // Reports are public. Settings of any mod whose name says that they are a key, a password or somebody's name; a plain switch stays.
        // The same patterns are in linux/shrine_report.py; mod/tools/reports/tests/secret_cases.json runs through both.
        const string SecretKey = @"[A-Za-z0-9_.\-]*?(?:token|secret|passw(?:or)?d|passphrase|api[_\-]?key|(?:access|auth|private|license)[_\-]?key|webhook|cookie|credential|session[_\-]?(?:id|key)|user[_\-]?name|account[_\-]?(?:name|id)|nick[_\-]?name|(?:player|persona|character|char)[_\-]?name|steam[_\-]?id|e[_\-]?mail)[A-Za-z0-9_.\-]*";
        static readonly Regex SecretJson = new Regex(@"(""" + SecretKey + @"""\s*:\s*)(?!(?:[01]|true|false|on|off|yes|no|null)?\s*(?:[,}\]\r\n]|$)|""\(removed\)"")(?:""(?:[^""\\\r\n]|\\.)*""|[^,}\]\s]+)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly Regex SecretLine = new Regex(@"^[ \t;#\-]*(?:local[ \t]+)?""?(" + SecretKey + @")""?[ \t]*[=:](?![ \t]*(?:(?:[01]|true|false|on|off|yes|no|null)?[ \t]*(?:[;#,].*)?\r?$|""\(removed\)"")).*$", RegexOptions.IgnoreCase | RegexOptions.Multiline | RegexOptions.CultureInvariant);
        // The same in any text, a log line too: only what looks like nothing else.
        static readonly Regex SecretShape = new Regex(@"(?:https?://)?(?:[a-z0-9.\-]*discord(?:app)?\.com/api/webhooks|hooks\.slack\.com)/[^\s'<>`,;]+|\b(?:gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|xox[abprs]-[A-Za-z0-9\-]{10,}|AKIA[0-9A-Z]{16}|eyJ[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{10,}\.[A-Za-z0-9_\-]{5,})", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly Regex SecretAfter = new Regex(@"(?:(\bbearer[ \t]+)[A-Za-z0-9._~+/=\-]{16,}|([a-z]://)[^/\s:@'<>]+:[^/\s@'<>]+(?=@)|([?&](?:key|token|api_?key|access_token|auth|sig|signature|password)=)[^&\s'<>]+|(\b(?:password|passwd|api_?key|access_token|auth_token|client_secret)[ \t]*[=:][ \t]*)(?!\(removed\)|<)[^\s,;]+)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        public static string Secrets(string s) {
            if (string.IsNullOrEmpty(s)) return s ?? "";
            return SecretAfter.Replace(SecretShape.Replace(s, "<secret>"), "$1$2$3$4<secret>");
        }
    }

    // Game folder facts for the report header.
    public static class GameFacts {
        public static readonly string[] LoaderNames = { "dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll", "Nioh3Engine.asi" };

        public static string Build(string root) {
            try {
                string exe = Path.Combine(root ?? "", "Nioh3.exe");
                if (!File.Exists(exe)) return "Nioh3.exe not found";
                string ver = System.Diagnostics.FileVersionInfo.GetVersionInfo(exe).FileVersion ?? "?";
                uint ts;
                string stamp = ModCompat.TryReadPeTimestamp(exe, out ts) ? "0x" + ts.ToString("X8", CultureInfo.InvariantCulture) : "?";
                string known = stamp == "?" ? "unknown" : GameBuilds.Short(ts);
                return ver + ", PE stamp " + stamp + " (" + known + "), file date " + new FileInfo(exe).LastWriteTimeUtc.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture);
            } catch (Exception ex) { return "(read failed: " + ex.Message + ")"; }
        }

        // The system, for a report: Windows as .NET names it; Linux "Bazzite, kernel 6.17.7, Proton 10.0-2". No PC name, no user name.
        public static string Os(string root) {
            if (ForgePath.Windows) return Environment.OSVersion.ToString();
            return LinuxOs("/etc/os-release", "/proc/sys/kernel/osrelease", root, Environment.GetEnvironmentVariable);
        }

        public static string LinuxOs(string releaseFile, string kernelFile, string root, Func<string, string> env) {
            string distro = "", like = "", kernel = "", proton = "";
            foreach (string l in SmallLines(releaseFile))
                if (l.StartsWith("PRETTY_NAME=", StringComparison.Ordinal)) distro = OsWord(l.Substring(12).Trim().Trim('"', '\''));
                else if (l.StartsWith("ID_LIKE=", StringComparison.Ordinal)) like = OsWord(l.Substring(8).Trim().Trim('"', '\''));
            // On Bazzite the account is often called "bazzite" too, and that name leaves every report: then what the system is built on.
            if (ForgeScrub.Text(distro) != distro) distro = like == "" || ForgeScrub.Text(like) != like ? "" : "Linux like " + like;
            kernel = OsWord(SmallLines(kernelFile).FirstOrDefault());
            try {  // <library>/steamapps/common/Nioh3 -> <library>/steamapps/compatdata/<game>/version, written by the Proton that ran it last
                string apps = string.IsNullOrEmpty(root) ? null : Path.GetDirectoryName(Path.GetDirectoryName(Path.GetFullPath(root).TrimEnd('/', '\\')));
                if (!string.IsNullOrEmpty(apps)) proton = OsWord(SmallLines(Path.Combine(apps, "compatdata", SteamAppId, "version")).FirstOrDefault());
            } catch { }
            if (proton == "") proton = OsWord(((env("STEAM_COMPAT_TOOL_PATHS") ?? "").Split(':')[0]).TrimEnd('/').Split('/').Last());
            if (proton == "") proton = OsWord(env("PROTON_VERSION"));
            if (proton != "" && proton.IndexOf("proton", StringComparison.OrdinalIgnoreCase) < 0) proton = "Proton " + proton;
            return (distro != "" ? distro : "Linux") + (kernel != "" ? ", kernel " + kernel : "") + (proton != "" ? ", " + proton : "");
        }

        const string SteamAppId = "3681010";
        static string OsWord(string s) { s = Regex.Replace(s ?? "", @"[^\x20-\x7E]", "").Trim(); return s.Length > 60 ? s.Substring(0, 60) : s; }
        static string[] SmallLines(string file) {
            try { return File.Exists(file) && new FileInfo(file).Length < 64 * 1024 ? File.ReadAllLines(file) : new string[0]; } catch { return new string[0]; }
        }

        public static string Layout(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return "no game folder chosen";
            var parts = new List<string>();
            bool l2 = Directory.Exists(EngineLayout.At(root, ForgeNames.Main.Dir));
            var where = EngineLayout.Of(root);
            parts.Add(l2 ? "layout 2 (" + ForgeNames.Main.Dir.Replace('/', '\\') + ")" : File.Exists(EngineLayout.At(root, ForgeNames.Main.Stem + ".asi")) ? "layout 1 (root .asi)" : "no " + ForgeNames.Main.Shown);
            parts.Add(where.Tidy ? "tidy (all in " + EngineLayout.FolderName + "\\" + (where.Mods != Path.Combine(where.Engine, "Mods") ? ", own Mods folder" : "") + (where.MissingMods != null ? ", ModsFolder NOT FOUND" : "") + ")" : "classic (game folder)");
            var loaders = LoaderNames.Where(n => File.Exists(EngineLayout.At(root, n))).ToList();
            parts.Add("loader files: " + (loaders.Count > 0 ? string.Join(", ", loaders.ToArray()) : "none"));
            foreach (string d in new[] { "plugins", "Mods", "Performance", "Feature", "scripts", "update", "shrine-skins" }) {
                string p = EngineLayout.At(root, d);
                if (!Directory.Exists(p) || AtomicIo.IsLink(p)) continue;
                int n = 0;
                try { n = Directory.GetFileSystemEntries(p).Length; } catch { }
                parts.Add(d + "\\ " + n + " entries");
            }
            try { parts.Add(ForgePath.Files(root, "*.asi").Length + " root .asi"); } catch { }
            return string.Join("; ", parts.ToArray());
        }

        // version of a mod: Version= of its manifest.ini, else FileVersion and PE build date of its file
        public static string ModVersion(string root, Mod m) {
            try {
                string rel = string.IsNullOrEmpty(m.SourceFile) ? m.Name : m.SourceFile;   // a name in the game folder ("Mods/X/X.dll")
                if (string.IsNullOrEmpty(rel) || string.IsNullOrEmpty(root)) return "";
                string f = EngineLayout.At(root, rel);
                string folder = Directory.Exists(f) ? f : m.IsModule ? Path.GetDirectoryName(f) : null;
                string man = folder == null ? null : ForgePath.Join(folder, "manifest.ini");
                if (man != null && File.Exists(man)) {
                    foreach (string l in File.ReadAllLines(man)) {
                        var mm = Regex.Match(l, @"(?i)^\s*version\s*=\s*(.+)$");
                        if (mm.Success) return "v" + mm.Groups[1].Value.Trim();
                    }
                }
                if (Directory.Exists(f)) {
                    var dll = ForgePath.Files(f, "*.dll").FirstOrDefault();
                    if (dll == null) return "";
                    f = dll;
                }
                if (!File.Exists(f)) {
                    if (File.Exists(f + ".shrine-off")) f = f + ".shrine-off"; else return "";
                }
                string fv = null;
                try { fv = System.Diagnostics.FileVersionInfo.GetVersionInfo(f).FileVersion; } catch { }
                uint ts;
                string date = ModCompat.TryReadPeTimestamp(f, out ts) && ts > 0 ? "built " + ModCompat.FormatUtcDate(ts) : "";
                var bits = new List<string>();
                if (!string.IsNullOrEmpty(fv)) bits.Add("v" + fv.Trim());
                if (date.Length > 0) bits.Add(date);
                return string.Join(", ", bits.ToArray());
            } catch { return ""; }
        }
    }

    // ---- last launch: what the loader / mods / crash files say after a Mod Forge launch (reads files only) --------------
    public sealed class LaunchState {
        public int V = 1;
        public string Platform = ForgePath.Windows ? "windows" : "linux";
        public string StartedUtc = "";
        public string StartedLocal = "";
        public string Method = "";
        public bool Vanilla;
        public List<string> Enabled = new List<string>();
        public long EngineLogSize;
        public string Status = "waiting";       // waiting | done | incomplete | no-loader-log | vanilla
        public string Summary = "";
        public List<string> Details = new List<string>();
        public int Loaded = -1, Total = -1;
        public List<string> Failed = new List<string>();      // "name: reason"
        public List<string> SkippedFeatures = new List<string>();
        public List<string> ModLogs = new List<string>();
        public List<string> Crashes = new List<string>();
        public List<string> Unmet = new List<string>();       // report #304: "StyleMeter needs Training" (loader WRN lines)
        public bool ResultLogged;
        public List<string> CrashesLogged = new List<string>();

        public DateTime StartUtc() {
            DateTime t;
            return DateTime.TryParseExact(StartedUtc, "yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture,
                DateTimeStyles.AdjustToUniversal | DateTimeStyles.AssumeUniversal, out t) ? t : DateTime.MinValue;
        }

        public Dictionary<string, object> ToDict() {
            return new Dictionary<string, object> {
                { "v", V }, { "platform", Platform }, { "started_utc", StartedUtc }, { "started_local", StartedLocal }, { "method", Method },
                { "vanilla", Vanilla }, { "enabled", Enabled.ToArray() }, { "engine_log_size", EngineLogSize }, { "status", Status },
                { "summary", Summary }, { "details", Details.ToArray() }, { "loaded", Loaded }, { "total", Total }, { "failed", Failed.ToArray() },
                { "skipped_features", SkippedFeatures.ToArray() }, { "mod_logs", ModLogs.ToArray() }, { "crashes", Crashes.ToArray() },
                { "unmet", Unmet.ToArray() }, { "result_logged", ResultLogged }, { "crashes_logged", CrashesLogged.ToArray() }
            };
        }

        public static LaunchState FromDict(Dictionary<string, object> d) {
            var s = new LaunchState();
            if (d == null) return null;
            Func<string, string> str = k => d.ContainsKey(k) && d[k] != null ? Convert.ToString(d[k], CultureInfo.InvariantCulture) : "";
            Func<string, List<string>> list = k => {
                var r = new List<string>();
                var a = d.ContainsKey(k) ? d[k] as object[] : null;
                if (a == null && d.ContainsKey(k) && d[k] is System.Collections.ArrayList) a = ((System.Collections.ArrayList)d[k]).ToArray();
                if (a != null) foreach (object o in a) if (o != null) r.Add(Convert.ToString(o, CultureInfo.InvariantCulture));
                return r;
            };
            Func<string, long> num = k => { long v; return long.TryParse(str(k), NumberStyles.Integer, CultureInfo.InvariantCulture, out v) ? v : -1; };
            s.Platform = str("platform"); s.StartedUtc = str("started_utc"); s.StartedLocal = str("started_local"); s.Method = str("method");
            s.Vanilla = str("vanilla").Equals("True", StringComparison.OrdinalIgnoreCase);
            s.Enabled = list("enabled"); s.EngineLogSize = Math.Max(0, num("engine_log_size")); s.Status = str("status"); s.Summary = str("summary");
            s.Details = list("details"); s.Loaded = (int)num("loaded"); s.Total = (int)num("total"); s.Failed = list("failed");
            s.SkippedFeatures = list("skipped_features"); s.ModLogs = list("mod_logs"); s.Crashes = list("crashes"); s.Unmet = list("unmet");
            s.ResultLogged = str("result_logged").Equals("True", StringComparison.OrdinalIgnoreCase); s.CrashesLogged = list("crashes_logged");
            return s;
        }
    }

    public static class LaunchTracker {
        public const string StateFileName = "last-launch.json";
        public static readonly TimeSpan Settle = TimeSpan.FromSeconds(20);
        public static readonly TimeSpan LoaderTimeout = TimeSpan.FromMinutes(4);
        public static readonly TimeSpan CrashWatch = TimeSpan.FromMinutes(10);
        const string SkipPrefix = "skipped, pattern not found: ";

        public static string StatePath(string settingsPath) { return Path.Combine(CrashGuard.StateDir(settingsPath), StateFileName); }

        public static LaunchState Load(string settingsPath) {
            try {
                string p = StatePath(settingsPath);
                if (!File.Exists(p) || AtomicIo.IsLink(p)) return null;
                return LaunchState.FromDict(new JavaScriptSerializer().DeserializeObject(File.ReadAllText(p, Encoding.UTF8)) as Dictionary<string, object>);
            } catch { return null; }
        }

        public static void Save(string settingsPath, LaunchState s) {
            if (ActivityLog.Stopped) return;
            try {
                string p = StatePath(settingsPath);
                string dir = Path.GetDirectoryName(p);
                Directory.CreateDirectory(dir);
                if (File.Exists(p) && AtomicIo.IsLink(p)) return;
                string tmp = p + ".tmp";
                File.WriteAllText(tmp, new JavaScriptSerializer().Serialize(s.ToDict()), new UTF8Encoding(false));
                if (File.Exists(p)) File.Delete(p);
                File.Move(tmp, p);
            } catch { }
        }

        public static LaunchState Begin(string settingsPath, string root, string method, bool vanilla, IEnumerable<string> enabledMods, DateTime nowUtc) {
            var s = new LaunchState {
                StartedUtc = nowUtc.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture),
                StartedLocal = nowUtc.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture),
                Method = method ?? "", Vanilla = vanilla, Status = vanilla ? "vanilla" : "waiting"
            };
            if (enabledMods != null) s.Enabled.AddRange(enabledMods);
            try {
                string log = EngineLayout.At(root, "Nioh3Engine.log");  // the one Evaluate reads: lines from before this launch do not count
                s.EngineLogSize = File.Exists(log) ? new FileInfo(log).Length : 0;
            } catch { }
            s.Summary = "Last launch (" + s.Method + ", " + nowUtc.ToLocalTime().ToString("HH:mm", CultureInfo.InvariantCulture) + "): waiting for the mod loader...";
            Save(settingsPath, s);
            ActivityLog.Record(root, "LAUNCH", s.Method + (vanilla ? " vanilla" : "") + "; enabled " + s.Enabled.Count + ": " + string.Join(", ", s.Enabled.ToArray()));
            return s;
        }

        public static bool Final(LaunchState s) { return s != null && s.Status != "waiting"; }

        // Re-read the files and fill the result. Returns true when anything worth saving changed.
        public static bool Evaluate(string root, LaunchState s, DateTime nowUtc) {
            if (s == null || string.IsNullOrEmpty(root) || !Directory.Exists(root)) return false;
            DateTime start = s.StartUtc();
            if (start == DateTime.MinValue) return false;
            DateTime since = start.AddSeconds(-5);
            string before = s.Summary + "|" + s.Status + "|" + s.Crashes.Count;
            var details = new List<string>();
            details.Add("Launched " + s.StartedLocal + " (local) via " + s.Method + (s.Vanilla ? ", vanilla mode" : "") + "; " + s.Enabled.Count + " mods enabled");

            bool doneLine = false, loaderSeen = false;
            int loaded = 0, total = 0, offCount = 0;
            var failed = new List<string>();
            var unmet = new List<string>();
            var modLines = new List<string>();
            string doneText = null, pluginsText = null;
            if (!s.Vanilla) {
                string newText = ReadFrom(EngineLayout.At(root, "Nioh3Engine.log"), s.EngineLogSize, 1024 * 1024);
                var lines = (newText ?? "").Replace("\r", "").Split('\n');
                int startIdx = 0;
                for (int i = 0; i < lines.Length; i++) if (lines[i].Contains("Loader: Nioh3Engine loader, Core API")) { startIdx = i; loaderSeen = true; }
                for (int i = startIdx; i < lines.Length; i++) {
                    string l = lines[i];
                    if (l.Contains("Nioh3Engine Loader ERROR:")) { loaderSeen = true; failed.Add("loader: " + l.Substring(l.IndexOf("ERROR:") + 6).Trim()); modLines.Add("  FAILED  " + l.Trim()); continue; }
                    int k = l.IndexOf("] Loader: ");
                    if (k < 0) continue;
                    loaderSeen = true;
                    string msg = l.Substring(k + 10).Trim();
                    Match m;
                    if ((m = Regex.Match(msg, @"^done: (\d+) of (\d+) modules loaded")).Success) {
                        doneLine = true; doneText = msg;
                        loaded = int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture); total = int.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture);
                    } else if ((m = Regex.Match(msg, @"^plugins: (\d+) of (\d+) loaded")).Success) {
                        pluginsText = msg;
                    } else if ((m = Regex.Match(msg, @"^(\S+) needs (\S+), which (.+?): ")).Success) {
                        // report #304: loaded without a mod it Requires= (it does nothing this launch)
                        string u = m.Groups[1].Value + " needs " + m.Groups[2].Value;
                        if (!unmet.Contains(u)) unmet.Add(u);
                        modLines.Add("  NEEDS   " + m.Groups[1].Value + " - needs " + m.Groups[2].Value + ", which " + m.Groups[3].Value + " (it did nothing)");
                    } else if ((m = Regex.Match(msg, @"^(.+?) (load failed, error .+|load faulted .+|Nioh3Mod_Init faulted.*)$")).Success) {
                        failed.Add(m.Groups[1].Value + ": " + m.Groups[2].Value); modLines.Add("  FAILED  " + m.Groups[1].Value + " - " + m.Groups[2].Value);
                    } else if ((m = Regex.Match(msg, @"^(.+?): (nioh3_plugin_initialize (?:false|faulted).*)$")).Success) {
                        failed.Add(m.Groups[1].Value + ": " + m.Groups[2].Value); modLines.Add("  FAILED  " + m.Groups[1].Value + " - " + m.Groups[2].Value);
                    } else if ((m = Regex.Match(msg, @"^(\S+) (missing \(.*\), skipped|skipped.*)$")).Success && !msg.StartsWith("manifest ")) {
                        failed.Add(m.Groups[1].Value + ": " + m.Groups[2].Value); modLines.Add("  SKIPPED " + m.Groups[1].Value + " - " + m.Groups[2].Value);
                    } else if ((m = Regex.Match(msg, @"^manifest (.+)$")).Success && msg.Contains("skipped")) {
                        failed.Add("manifest " + m.Groups[1].Value); modLines.Add("  SKIPPED manifest " + m.Groups[1].Value);
                    } else if ((m = Regex.Match(msg, @"^(\S+) off \((.+)\)$")).Success) {
                        offCount++; modLines.Add("  OFF     " + m.Groups[1].Value + " (" + m.Groups[2].Value + ")");
                    } else if ((m = Regex.Match(msg, @"^(.+?) (loaded(?: from manifest)?(?: \+ (?:plugin )?init)?(?: \(.*\))?)$")).Success) {
                        modLines.Add("  OK      " + m.Groups[1].Value + " (" + m.Groups[2].Value + ")");
                    } else if (l.Contains("[ERR]") || l.Contains("[WRN]") || l.Contains("][err][") || l.Contains("][warn][")) {
                        modLines.Add("  NOTE    " + msg);
                    }
                }
            }

            // skipped features: *.skipped.txt written since the launch + "<TAG>: ... not installed" in mod logs
            var skipped = new List<string>();
            var skipDetail = new List<string>();
            foreach (string f in SkipFiles(root)) {
                try {
                    if (File.GetLastWriteTimeUtc(f) < since) continue;
                    foreach (string raw in ReadLinesShared(f, 64 * 1024)) {
                        int p = raw.IndexOf(SkipPrefix, StringComparison.Ordinal);
                        if (p < 0) continue;
                        string feat = raw.Substring(p + SkipPrefix.Length).Trim();
                        string id = FeatureId(feat);
                        if (!skipped.Contains(id)) skipped.Add(id);
                        skipDetail.Add("  " + RelTo(root, f) + ": " + feat);
                    }
                } catch { }
            }
            var modLogs = new List<string>();
            foreach (string f in ModLogFiles(root)) {
                try {
                    if (File.GetLastWriteTimeUtc(f) < since) continue;
                    string tail = ReadTail(f, 512 * 1024);
                    var ls = tail.Replace("\r", "").Split('\n');
                    int head = -1;
                    for (int i = ls.Length - 1; i >= 0; i--) {
                        if (Regex.IsMatch(ls[i], @"Nioh3\w*\s+v?\d+\.\d+(\.\d+)?\b") || ls[i].Contains("(built ")) { head = i; break; }
                    }
                    int sk = 0;
                    for (int i = Math.Max(0, head); i < ls.Length; i++) {
                        var tm = Regex.Match(ls[i], @"^\[[\d:.]+\]\s+(?:\[[^\]\[\s]{1,24}\]){0,3}\s*([A-Z][A-Z0-9_]{1,15}):.*\bnot installed\b");
                        if (tm.Success) {
                            sk++;
                            if (!skipped.Contains(tm.Groups[1].Value)) { skipped.Add(tm.Groups[1].Value); skipDetail.Add("  " + RelTo(root, f) + ": " + ls[i].Trim()); }
                        } else if (ls[i].Contains(SkipPrefix)) sk++;
                    }
                    string headText = head >= 0 ? Regex.Replace(ls[head], @"^\[[\d:.]+\]\s*(?:\[[^\]\[\s]{1,24}\]){0,3}\s*", "") : (ls.Length > 0 ? ls[0] : "");
                    if (headText.Length > 160) headText = headText.Substring(0, 160) + "...";
                    modLogs.Add(RelTo(root, f) + ": " + headText + (sk > 0 ? " (" + sk + " not installed/skipped)" : ""));
                } catch { }
            }

            var crashes = new List<string>();
            foreach (string f in CrashFiles(root)) {
                try { if (File.GetLastWriteTimeUtc(f) >= since) crashes.Add(RelTo(root, f) + (f.EndsWith(".dmp", StringComparison.OrdinalIgnoreCase) ? " (dump, " + new FileInfo(f).Length / 1024 + " KB)" : "")); } catch { }
            }

            TimeSpan age = nowUtc - start;
            string status;
            if (s.Vanilla) status = "vanilla";
            else if (doneLine && age >= Settle) status = "done";
            else if (doneLine) status = "waiting";
            else if (age >= LoaderTimeout) status = loaderSeen ? "incomplete" : "no-loader-log";
            else status = "waiting";

            s.Loaded = doneLine ? loaded : -1;
            s.Total = doneLine ? total : -1;
            s.Failed = failed;
            s.Unmet = unmet;
            s.SkippedFeatures = skipped;
            s.ModLogs = modLogs;
            s.Crashes = crashes;
            s.Status = status;
            s.Summary = Summarize(s, nowUtc);

            if (s.Vanilla) details.Add("Vanilla launch: the mod loader is set aside, so no module results are expected.");
            else if (doneText != null) details.Add("Loader: " + doneText + (pluginsText != null ? "; " + pluginsText : "") + (offCount > 0 ? "; " + offCount + " switched off in settings" : ""));
            else if (loaderSeen) details.Add("Loader: started but has not written its 'done' line" + (status == "incomplete" ? " (the game may have closed or hung during start-up)" : " yet"));
            else details.Add(status == "no-loader-log" ? "Loader: Nioh3Engine.log got no new lines after the launch - the mod loader did not run (missing dinput8.dll / Nioh3Engine.asi, antivirus, or the game did not start)"
                : "Loader: no new lines in Nioh3Engine.log yet");
            details.AddRange(modLines);
            details.Add(skipped.Count == 0 ? "Features skipped: none" : "Features skipped (" + skipped.Count + "):");
            details.AddRange(skipDetail.Take(80));
            details.Add(modLogs.Count == 0 ? "Mod logs written since the launch: none" : "Mod logs written since the launch:");
            foreach (string ml in modLogs) details.Add("  " + ml);
            details.Add(crashes.Count == 0 ? "Crash files since the launch: none" : "Crash files since the launch (" + crashes.Count + "):");
            foreach (string c in crashes) details.Add("  " + c);
            s.Details = details;
            return before != s.Summary + "|" + s.Status + "|" + s.Crashes.Count;
        }

        public static string Summarize(LaunchState s, DateTime nowUtc) {
            if (s == null) return "";
            string when = s.StartUtc() == DateTime.MinValue ? "" : s.StartUtc().ToLocalTime().ToString("HH:mm", CultureInfo.InvariantCulture);
            string crashes = s.Crashes.Count + (s.Crashes.Count == 1 ? " crash" : " crashes");
            if (s.Vanilla) return "Last launch (vanilla, " + when + ") · " + crashes;
            if (s.Status == "no-loader-log") return "Last launch (" + s.Method + ", " + when + "): the mod loader did not write its log - mods did not load · " + crashes;
            if (s.Loaded < 0) {
                if (s.Status == "incomplete") return "Last launch (" + s.Method + ", " + when + "): the mod loader started but never finished (" + s.Failed.Count + " failed) · " + crashes;
                return "Last launch (" + s.Method + ", " + when + "): waiting for the mod loader..." + (s.Crashes.Count > 0 ? " · " + crashes : "");
            }
            var sb = new StringBuilder("Last launch: " + s.Loaded + "/" + s.Total + " loaded");
            if (s.Failed.Count > 0) {
                var names = s.Failed.Select(f => { int c = f.IndexOf(": "); return c > 0 ? f.Substring(0, c) : f; }).Distinct().ToList();
                sb.Append(" (" + s.Failed.Count + " failed: " + string.Join(", ", names.Take(3).ToArray()) + (names.Count > 3 ? ", ..." : "") + ")");
            }
            if (s.Unmet.Count > 0) sb.Append(" · " + string.Join(", ", s.Unmet.Take(3).ToArray()) + (s.Unmet.Count > 3 ? ", ..." : "") + " (off)");
            sb.Append(" · " + s.SkippedFeatures.Count + (s.SkippedFeatures.Count == 1 ? " feature" : " features") + " skipped");
            if (s.SkippedFeatures.Count > 0) sb.Append(" (" + string.Join(", ", s.SkippedFeatures.Take(4).ToArray()) + (s.SkippedFeatures.Count > 4 ? ", ..." : "") + ")");
            sb.Append(" · " + crashes);
            return sb.ToString();
        }

        // The footer line: counts only. Names, skipped features and logs are behind "What loaded" (Summary + Details).
        public static string Short(LaunchState s) {
            if (s == null || string.IsNullOrEmpty(s.Summary)) return "";
            string line;
            if (s.Vanilla) line = "vanilla";
            else if (s.Status == "no-loader-log") line = "mods did not load";
            else if (s.Loaded < 0) line = s.Status == "incomplete" ? "mods did not finish loading" : "waiting for mods...";
            else {
                line = s.Loaded + "/" + s.Total + " loaded";
                if (s.Failed.Count > 0) line += " · " + s.Failed.Count + " failed";
                if (s.Unmet.Count > 0) line += " · " + s.Unmet.Count + (s.Unmet.Count == 1 ? " needs" : " need") + " a mod that is off";
            }
            if (s.Crashes.Count > 0) line += " · " + s.Crashes.Count + (s.Crashes.Count == 1 ? " crash" : " crashes");
            return "Last launch: " + line;
        }

        // Called on a timer: evaluate, save, write LAUNCH_RESULT once and LAUNCH_CRASH per new crash file.
        // Returns false when there is nothing left to watch.
        public static bool Tick(string settingsPath, string root, LaunchState s, DateTime nowUtc) {
            if (s == null) return false;
            bool changed = Evaluate(root, s, nowUtc);
            if (Final(s) && !s.ResultLogged) {
                s.ResultLogged = true;
                changed = true;
                ActivityLog.Record(root, "LAUNCH_RESULT", s.Summary + (s.Failed.Count > 0 ? "; failed: " + string.Join("; ", s.Failed.Take(8).ToArray()) : ""));
            }
            foreach (string c in s.Crashes) {
                if (s.CrashesLogged.Contains(c)) continue;
                s.CrashesLogged.Add(c);
                changed = true;
                ActivityLog.Record(root, "LAUNCH_CRASH", c);
            }
            if (changed) Save(settingsPath, s);
            return !Final(s) || nowUtc - s.StartUtc() < CrashWatch;
        }

        // "EngineFix P12 (unknown game build)" -> "P12"; "BossRematch soulcore.pick (no ini key)" -> "soulcore.pick"
        public static string FeatureId(string feature) {
            string f = feature ?? "";
            int paren = f.IndexOf(" (", StringComparison.Ordinal);
            if (paren > 0) f = f.Substring(0, paren);
            f = f.Trim();
            var words = f.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            if (words.Length >= 2 && Regex.IsMatch(words[0], ForgeNames.Text("logOwner"))) f = string.Join(" ", words.Skip(1).ToArray());
            return f.Length > 40 ? f.Substring(0, 40) : f;
        }

        static IEnumerable<string> SubDirs(string root) {
            foreach (string top in EngineLayout.Roots(root)) yield return top;
            foreach (string d in new[] { "Performance", "Mods", "Feature" }) {
                string p = EngineLayout.At(root, d);
                if (!Directory.Exists(p) || AtomicIo.IsLink(p)) continue;
                yield return p;
                string[] subs;
                try { subs = Directory.GetDirectories(p); } catch { continue; }
                foreach (string s in subs) if (!AtomicIo.IsLink(s)) yield return s;
            }
            foreach (string d in new[] { "scripts", "plugins", "update" }) {
                string p = EngineLayout.At(root, d);
                if (Directory.Exists(p) && !AtomicIo.IsLink(p)) yield return p;
            }
        }

        static IEnumerable<string> SkipFiles(string root) {
            foreach (string d in SubDirs(root)) {
                string[] fs;
                try { fs = ForgePath.Files(d, "*.skipped.txt"); } catch { continue; }
                foreach (string f in fs) if (!AtomicIo.IsLink(f)) yield return f;
            }
        }

        // Every mod log in the places mods write them: game root, Performance\<mod>\, Mods\<mod>\, Feature\<mod>\, scripts\,
        // plugins\, update\ (per-mod names since 2.0.28: Nioh3Jumpscare.log, Nioh3DarkRealm.log, ...; not just Nioh3Training.log).
        // withOld adds rotated generations (*.old.log, *.log.old). Links are skipped; nothing outside the game folder is read.
        public static List<string> AllLogFiles(string root, bool withOld) {
            var list = new List<string>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return list;
            foreach (string d in SubDirs(root)) {
                string[] fs;
                try { fs = Directory.GetFiles(d); } catch { continue; }
                foreach (string f in fs) {
                    string n = Path.GetFileName(f);
                    if (AtomicIo.IsLink(f) || !ReportBundleBuilder.IsLogName(n)) continue;
                    if (!withOld && (n.EndsWith(".old.log", StringComparison.OrdinalIgnoreCase) || n.EndsWith(".log.old", StringComparison.OrdinalIgnoreCase))) continue;
                    list.Add(f);
                }
            }
            return list.Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        }

        // Nioh3PlayerLog.txt + .txt.old (mod/playerlog, always on since 2.0.28; written next to its ASI: game root, Mods\<mod>\,
        // scripts\ ...). Found by name in the mod folders, not by the file walk, so the report always carries it.
        public static List<string> PlayerLogFiles(string root) {
            var list = new List<string>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return list;
            foreach (string d in SubDirs(root))
                foreach (string n in new[] { ReportBundleBuilder.PlayerLogName, ReportBundleBuilder.PlayerLogName + ".old" }) {
                    string f = Path.Combine(d, n);
                    try { if (File.Exists(f) && !AtomicIo.IsLink(f)) list.Add(f); } catch { }
                }
            return list.Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        }

        static IEnumerable<string> ModLogFiles(string root) {
            foreach (string d in SubDirs(root)) {
                string[] fs;
                try { fs = ForgePath.Files(d, "Nioh3*.log"); } catch { continue; }
                foreach (string f in fs) {
                    if (AtomicIo.IsLink(f) || Path.GetFileName(f).Equals("Nioh3Engine.log", StringComparison.OrdinalIgnoreCase)) continue;
                    yield return f;
                }
            }
        }

        public static List<string> CrashFiles(string root) {
            var list = new List<string>();
            foreach (string d in EngineLayout.Roots(root)) {
                try {
                    if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                    list.AddRange(ForgePath.Files(d, ForgeNames.Main.Stem + "-crash-*.txt").Where(f => !f.EndsWith("-latest.txt", StringComparison.OrdinalIgnoreCase)));
                    list.AddRange(ForgePath.Files(d, "*.dmp"));
                } catch { }
            }
            foreach (string d in new[] { EngineLayout.At(root, "Nioh3CrashReports") }) {
                try {
                    if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                    list.AddRange(ForgePath.Files(d, "*.txt"));
                    list.AddRange(ForgePath.Files(d, "*.dmp"));
                } catch { }
            }
            return list.Where(f => !AtomicIo.IsLink(f)).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        }

        public static string ReadFrom(string path, long offset, int maxBytes) {
            try {
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return null;
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    long len = fs.Length;
                    if (offset > len) offset = 0;   // the log was replaced
                    if (len - offset > maxBytes) offset = len - maxBytes;
                    fs.Seek(offset, SeekOrigin.Begin);
                    var buf = new byte[len - offset];
                    int got = 0;
                    while (got < buf.Length) { int n = fs.Read(buf, got, buf.Length - got); if (n <= 0) break; got += n; }
                    return Encoding.UTF8.GetString(buf, 0, got);
                }
            } catch { return null; }
        }

        public static string ReadTail(string path, int maxBytes) {
            try {
                long len = new FileInfo(path).Length;
                return ReadFrom(path, Math.Max(0, len - maxBytes), maxBytes) ?? "";
            } catch { return ""; }
        }

        static IEnumerable<string> ReadLinesShared(string path, int maxBytes) {
            return (ReadFrom(path, 0, maxBytes) ?? "").Replace("\r", "").Split('\n');
        }

        public static string RelTo(string root, string p) {
            return (string.IsNullOrEmpty(root) ? null : EngineLayout.Rel(root, p)) ?? Path.GetFileName(p);
        }
    }

    // ---- the zip that goes with a report: whole game-folder picture -------------------------------------------------------
    public sealed class ReportBundle {
        public byte[] Zip;
        public string Preview = "";
        public string Manifest = "";
        public string IndexJson = "";    // REPORT_INDEX.json (tools/triage/schema.md)
        public string SummaryMd = "";    // SUMMARY.md, also put at the top of the report text the site gets
        public string LogsTsv = "";
        public int TreeFiles, Hashed, Configs, Logs, CrashLogs, Dumps, ModCount, TrimmedLogs;
        internal readonly List<string> TreePaths = new List<string>();  // tree.tsv paths: REPORT_INDEX.json "modules" (third-party, duplicates)
        public bool Cut;
    }

    public static class ReportBundleBuilder {
        public const long MaxZipBytes = 10L * 1024 * 1024;
        public const int MaxTreeRows = 30000;
        public const long HashBudget = 1536L * 1024 * 1024;
        public const long HashMaxFile = 64L * 1024 * 1024;
        // Logs ship whole (attempt 0). Only when the zip would pass the upload limit are logs cut to head + tail, a step at a
        // time; every cut is listed in logs.tsv and REPORT_INDEX.json "trimmed". Above FullLogsMaxTotal of raw log bytes the
        // whole-log attempt is skipped (memory: every text is held once for the index).
        public const long FullLogsMaxTotal = 512L * 1024 * 1024;
        static readonly long[][] LogLadder = {   // {head, tail} bytes per log; -1 = whole file
            new long[] { -1, -1 }, new long[] { 256 * 1024, 2 * 1024 * 1024 }, new long[] { 8 * 1024, 64 * 1024 },
            new long[] { 4 * 1024, 21 * 1024 }, new long[] { 2 * 1024, 7 * 1024 } };
        // Nioh3PlayerLog.txt (always on, up to 20 MB per part): never whole. Its newest bytes per LogLadder attempt; the .txt.old
        // (the session / part before) gets half. Same in shrine_report.py PLAYER_LOG_TAIL.
        public static readonly string PlayerLogName = ForgeNames.Text("playerLog");
        static readonly long[] PlayerLogTail = { 2048 * 1024, 1024 * 1024, 256 * 1024, 64 * 1024, 16 * 1024 };
        static readonly string[] GameDataDirs = { "archive", "package", "shader_dx12", "movie", "sound", ForgeNames.Text("shaderStore") };
        static readonly HashSet<string> ConfigExt = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { ".ini", ".yaml", ".yml", ".json", ".toml", ".cfg", ".lua" };
        static readonly HashSet<string> ModTextExt = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { ".asi", ".dll", ".ini", ".yaml", ".yml", ".lua", ".json", ".toml", ".cfg", ".txt" };
        static readonly Dictionary<string, string> HashCache = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        static Dictionary<string, string> catalogDefaults;

        // Shipped defaults ("Section.Key" -> value) from the embedded catalog.json (= mod/settings/catalog.json).
        static Dictionary<string, string> CatalogDefaults() {
            if (catalogDefaults != null) return catalogDefaults;
            var d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try {
                using (var st = typeof(ReportBundleBuilder).Assembly.GetManifestResourceStream("Shrine.catalog.json"))
                    if (st != null) using (var r = new StreamReader(st, Encoding.UTF8)) d = ReportIndex.DefaultsFromCatalog(r.ReadToEnd());
            } catch { }
            return catalogDefaults = d;
        }

        static bool InGameData(string rel) {
            int s = rel.IndexOf('\\');
            if (s <= 0) return false;
            string top = rel.Substring(0, s);
            return GameDataDirs.Any(g => g.Equals(top, StringComparison.OrdinalIgnoreCase));
        }

        static bool WantHash(string rel, long size) {
            if (size > HashMaxFile) return false;
            string name = ForgePath.Name(rel);
            if (!InGameData(rel)) return true;
            return ModTextExt.Contains(Path.GetExtension(rel)) || name.StartsWith("shrine", StringComparison.OrdinalIgnoreCase)
                || name.StartsWith("lfm_order_", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".shrine-off", StringComparison.OrdinalIgnoreCase)
                || name.IndexOf(".bak", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        static string Sha256(string path, long size, DateTime mtime) {
            string key = path + "|" + size + "|" + mtime.Ticks;
            lock (HashCache) { string h; if (HashCache.TryGetValue(key, out h)) return h; }
            using (var sha = SHA256.Create())
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                string h = BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "").ToLowerInvariant();
                lock (HashCache) { if (HashCache.Count > 50000) HashCache.Clear(); HashCache[key] = h; }
                return h;
            }
        }

        static IEnumerable<string> Walk(string root, List<string> notes) {
            var stack = new Stack<string>();
            string mods = EngineLayout.Of(root).Mods;
            if (Directory.Exists(mods) && !ForgePath.Below(root, mods)) stack.Push(mods);  // the player's own Mods folder
            stack.Push(root);
            while (stack.Count > 0) {
                string d = stack.Pop();
                string[] files, dirs;
                try { files = Directory.GetFiles(d); dirs = Directory.GetDirectories(d); } catch (Exception ex) { notes.Add("could not list " + d + ": " + ex.Message); continue; }
                Array.Sort(files, StringComparer.OrdinalIgnoreCase);
                foreach (string f in files) yield return f;
                Array.Sort(dirs, StringComparer.OrdinalIgnoreCase);
                for (int i = dirs.Length - 1; i >= 0; i--) {
                    if (AtomicIo.IsLink(dirs[i])) { notes.Add("link not followed: " + dirs[i]); continue; }
                    stack.Push(dirs[i]);
                }
            }
        }

        static string ReadHead(string path, long n) {
            try {
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    var buf = new byte[Math.Min(n, fs.Length)];
                    int got = 0;
                    while (got < buf.Length) { int k = fs.Read(buf, got, buf.Length - got); if (k <= 0) break; got += k; }
                    return Encoding.UTF8.GetString(buf, 0, got);
                }
            } catch { return ""; }
        }

        // A log for the zip: whole (head < 0 or it fits) or first head + last tail bytes. included / trimmed = bytes of the file.
        static string ReadLog(string path, long head, long tail, out long size, out long included) {
            size = new FileInfo(path).Length;
            if (head < 0 || size <= head + tail) {
                string all = LaunchTracker.ReadFrom(path, 0, (int)Math.Min(size + (1 << 20), int.MaxValue)) ?? "";
                included = size;
                return all;
            }
            string h = ReadHead(path, head);
            string t = LaunchTracker.ReadFrom(path, size - tail, (int)tail) ?? "";
            included = head + tail;
            return h + "\r\n...(" + (size - head - tail) + " bytes cut to fit the 10 MB upload limit; whole file on the player's PC)...\r\n" + t;
        }

        // The newest tail bytes of a player log, from the first whole line on, under a note saying how much older text was left out.
        static string ReadPlayerLog(string path, long tail, out long size, out long included) {
            size = new FileInfo(path).Length;
            if (size <= tail) {
                included = size;
                return LaunchTracker.ReadFrom(path, 0, (int)Math.Min(size + (1 << 20), int.MaxValue)) ?? "";
            }
            string t = LaunchTracker.ReadFrom(path, size - tail, (int)tail) ?? "";
            int nl = t.IndexOf('\n');
            if (nl >= 0) t = t.Substring(nl + 1);
            included = Math.Min(size, Encoding.UTF8.GetByteCount(t));
            return "...(" + (size - included) + " older bytes left out: the report carries the newest " + tail / 1024 + " KB of the player log; whole file on the player's PC)...\r\n" + t;
        }

        static string Iso(DateTime utc) { return utc.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture); }

        // The report text as an index source: only its own sections, not the log tails it quotes (those are in logs/ whole;
        // counting them twice would double every error). A prefix, so report.txt:N refs stay right.
        static string SnapshotHead(string snap) {
            var m = Regex.Match(snap ?? "", @"(?m)^-- \S*(\.log|-latest\.txt)\b");
            return m.Success ? snap.Substring(0, m.Index) : (snap ?? "");
        }

        // The same for a crash log of Mod Forge: without the activity lines it quotes (they are in activity/).
        static string CrashHead(string text) {
            int at = text.IndexOf("--- Recent Activity Log ---", StringComparison.Ordinal);
            return at < 0 ? text : text.Substring(0, at);
        }

        sealed class Entry { public string Name, Text; public long Size = -1, Trimmed; public string Mtime = "", Kind = ""; public bool Index; }

        // Build the bundle. snapshot = the report text. playerText = what the player typed (REPORT_INDEX.json player_text).
        public static ReportBundle Build(string root, string settingsPath, string snapshot, int modCount) {
            return Build(root, settingsPath, snapshot, modCount, null, MaxZipBytes);
        }

        public static ReportBundle Build(string root, string settingsPath, string snapshot, int modCount, string playerText, long maxZip) {
            return Build(root, settingsPath, snapshot, modCount, playerText, maxZip, true);
        }

        // withIndex false = the Report window's "Included: ..." preview (counts only; the index is made at Send).
        public static ReportBundle Build(string root, string settingsPath, string snapshot, int modCount, string playerText, long maxZip, bool withIndex) {
            ForgeScrub.Game = root ?? "";
            string stateDir = CrashGuard.StateDir(settingsPath);
            ReportBundle b = null;
            List<Entry> entries = null;
            int first = 0;
            try {  // whole logs only while the raw total stays sane (every text is held in memory once for the index)
                long total = 0;
                if (!string.IsNullOrEmpty(root) && Directory.Exists(root))
                    foreach (string f in LaunchTracker.AllLogFiles(root, true)) { try { total += new FileInfo(f).Length; } catch { } }
                if (total > FullLogsMaxTotal) first = 1;
            } catch { }
            const long indexRoom = 512 * 1024;  // REPORT_INDEX.json + SUMMARY.md go in after the size check
            for (int attempt = first; attempt < LogLadder.Length; attempt++) {
                b = BuildOnce(root, stateDir, settingsPath, snapshot, modCount, attempt, out entries);
                b.Zip = WriteZip(entries, null, null);
                b.Cut = attempt > 0;
                if (b.Zip.LongLength + indexRoom <= maxZip) break;
            }
            if (!withIndex) {
                // preview only: sizes as built (the index adds well under indexRoom)
            } else {
                // still too big with every log cut: only the report text, its index and the summary go along, made from everything that was read
                bool textOnly = b.Zip.LongLength + indexRoom > maxZip;
                string limit = (maxZip / (1024 * 1024)) + " MB";
                try {
                    var srcs = new List<IndexSource>();
                    foreach (var e in entries.Where(x => x.Index))
                        srcs.Add(new IndexSource(e.Name, e.Name == "report.txt" ? SnapshotHead(e.Text) : e.Name.StartsWith("crashes/mod-forge/", StringComparison.Ordinal) ? CrashHead(e.Text) : e.Text, e.Size, e.Mtime, e.Trimmed, e.Kind) {
                            Listed = e.Name == "report.txt" });  // it tells of errors that the logs beside it count already
                    var meta = new Dictionary<string, string> {
                        { "forge_version", UpdateChecker.ForgeAppVersion }, { "via", ReportSender.Via }, { "made_utc", Iso(DateTime.UtcNow) },
                        { "player_text", ForgeScrub.Text(playerText ?? "") },
                        { "limit_note", textOnly ? "the files made a zip over " + limit + ", so only the report text is in it; the files named here are on the player's PC"
                            : b.Cut ? "whole logs made a zip over " + limit + ", so logs were cut to head + tail (see logs.tsv)" : "" } };
                    if (!ForgePath.Windows) meta["os"] = ForgeScrub.Text(GameFacts.Os(root));  // whole: the index cuts the line of the report text
                    var idx = ReportIndex.Build(srcs, meta, CatalogDefaults(), b.TreePaths);
                    b.IndexJson = ReportIndex.ToJson(idx);
                    b.SummaryMd = ReportIndex.RenderSummary(idx);
                } catch (Exception ex) {
                    b.SummaryMd = "# Report summary\n\n- (index failed: " + ex.GetType().Name + ": " + ex.Message + ")\n";
                    b.IndexJson = "{\"schema\": " + ReportIndex.Schema + ", \"error\": \"index failed\"}\n";
                }
                if (textOnly) {
                    int start = b.SummaryMd.IndexOf("\n- ", StringComparison.Ordinal) + 1;
                    b.SummaryMd = b.SummaryMd.Insert(start, "- TOO BIG: the files made a zip over " + limit + ", so only the report text is in it; the files named here are on the player's PC\n");
                    entries = entries.Where(e => e.Name == "report.txt" || e.Name == "manifest.txt").ToList();
                    entries.First(e => e.Name == "manifest.txt").Text += "\r\nbundle cut to the report text and its summary: still over " + limit + "\r\n";
                }
                b.Zip = WriteZip(entries, b.SummaryMd, b.IndexJson);
            }
            double mb = b.Zip.LongLength / (1024.0 * 1024.0);
            b.Preview = "Included: system + game build, " + modCount + " mods (versions), last launch, activity log (UTC), "
                + b.CrashLogs + " crash logs, " + b.Dumps + " dump names, " + b.TreeFiles.ToString("N0", CultureInfo.InvariantCulture) + "-file list ("
                + b.Hashed.ToString("N0", CultureInfo.InvariantCulture) + " hashed), " + b.Configs + " config files, " + b.Logs + " logs ("
                + (b.TrimmedLogs > 0 ? b.TrimmedLogs + " cut to fit the 10 MB upload limit" : "whole") + ") + a summary index - about "
                + (mb >= 0.1 ? mb.ToString("0.0", CultureInfo.InvariantCulture) + " MB" : Math.Max(1, b.Zip.LongLength / 1024) + " KB") + " zip"
                + ". Your user name, PC name and Steam id are removed.";
            return b;
        }

        // Zip in reading order: SUMMARY.md and REPORT_INDEX.json first. Texts are scrubbed already.
        static byte[] WriteZip(List<Entry> entries, string summary, string index) {
            var ms = new MemoryStream();
            using (var zip = new ZipArchive(ms, ZipArchiveMode.Create, true)) {
                Action<string, string> put = (name, text) => {
                    var e = zip.CreateEntry(name.Replace('\\', '/'), CompressionLevel.Optimal);
                    using (var w = new StreamWriter(e.Open(), new UTF8Encoding(false))) w.Write(text ?? "");
                };
                if (summary != null) put("SUMMARY.md", summary);
                if (index != null) put("REPORT_INDEX.json", index);
                foreach (var e in entries) put(e.Name, e.Text);
            }
            return ms.ToArray();
        }

        static ReportBundle BuildOnce(string root, string stateDir, string settingsPath, string snapshot, int modCount, int attempt, out List<Entry> entries) {
            var b = new ReportBundle { ModCount = modCount };
            var notes = new List<string>();
            bool haveRoot = !string.IsNullOrEmpty(root) && Directory.Exists(root);
            var list = new List<Entry>();
            entries = list;
            Func<string, string, Entry> addText = (name, text) => {
                var e = new Entry { Name = name.Replace('\\', '/'), Text = ForgeScrub.Text(text ?? "") };
                list.Add(e);
                return e;
            };
            long logHead = LogLadder[attempt][0], logTail = LogLadder[attempt][1];
            var manEntry = addText("manifest.txt", "");
            var rep = addText("report.txt", snapshot);
            rep.Index = true; rep.Kind = "snapshot";
            var tsvEntry = addText("logs.tsv", "");
            var tree = new StringBuilder("path\tsize\tmodified_utc\tsha256\r\n");
            var dumps = new StringBuilder("path\tsize\tmodified_utc\r\n");
            var logsTsv = new StringBuilder("path\tsize\tmodified_utc\tincluded_bytes\ttrimmed_bytes\r\n");
            long hashedBytes = 0;
            bool budgetHit = false;
            var configs = new List<string>();
            var logs = new List<string>();
            var crashes = new List<string>();
            if (haveRoot) {
                foreach (string f in Walk(root, notes)) {
                    if (b.TreeFiles >= MaxTreeRows) { notes.Add("file list stopped at " + MaxTreeRows + " rows"); break; }
                    if (AtomicIo.IsLink(f)) { notes.Add("link skipped: " + LaunchTracker.RelTo(root, f)); continue; }
                    string rel = LaunchTracker.RelTo(root, f);
                    long size; DateTime mt;
                    try { var fi = new FileInfo(f); size = fi.Length; mt = fi.LastWriteTimeUtc; } catch { continue; }
                    string hash = "";
                    if (WantHash(rel, size)) {
                        if (hashedBytes + size > HashBudget) { hash = "-"; budgetHit = true; }
                        else { try { hash = Sha256(f, size, mt); hashedBytes += size; b.Hashed++; } catch { hash = "(locked)"; } }
                    }
                    tree.Append(rel).Append('\t').Append(size.ToString(CultureInfo.InvariantCulture)).Append('\t').Append(Iso(mt)).Append('\t').Append(hash).Append("\r\n");
                    b.TreeFiles++;
                    b.TreePaths.Add(rel);
                    string ext = Path.GetExtension(f);
                    string name = Path.GetFileName(f);
                    bool gameData = InGameData(rel) || Regex.IsMatch(rel, @"(?i)^Backup\\|(^|\\)(Nioh3Reports|n3bak|nioh3-update-backups|Nioh3-old-asi-backup|shrine-(?:import|settings)-backup-[^\\]*)\\");
                    if (ext.Equals(".dmp", StringComparison.OrdinalIgnoreCase)) {
                        dumps.Append(rel).Append('\t').Append(size).Append('\t').Append(Iso(mt)).Append("\r\n");
                        b.Dumps++;
                    } else if (ConfigExt.Contains(ext) && size <= 512 * 1024 && (!gameData || name.StartsWith("shrine", StringComparison.OrdinalIgnoreCase))) {
                        configs.Add(f);
                    } else if (IsLogName(name) && !gameData) {
                        logs.Add(f);
                    } else if (!gameData && ext.Equals(".txt", StringComparison.OrdinalIgnoreCase)
                               && (Regex.IsMatch(name, "(?i)^" + Regex.Escape(ForgeNames.Main.Stem) + @"-crash-.*\.txt$") || rel.IndexOf("Nioh3CrashReports\\", StringComparison.OrdinalIgnoreCase) >= 0)) {
                        crashes.Add(f);
                    }
                }
                if (budgetHit) notes.Add("hash budget (1.5 GB) used up: later files show '-' instead of a hash");
                foreach (string f in LaunchTracker.PlayerLogFiles(root)) if (!logs.Contains(f, StringComparer.OrdinalIgnoreCase)) logs.Add(f);
            }
            addText("tree.tsv", tree.ToString());
            addText("dumps.tsv", dumps.ToString());
            foreach (string f in configs) {
                try {
                    var e = addText("configs/" + LaunchTracker.RelTo(root, f), ForgeScrub.DropSecrets(LaunchTracker.ReadFrom(f, 0, 512 * 1024) ?? ""));
                    if (f.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)) { e.Index = true; e.Kind = "config"; }
                    b.Configs++;
                } catch { }
            }
            // Mod Forge's own state files
            foreach (string f in new[] { ForgePrefs.PathFor(settingsPath), LaunchSettings.PathFor(settingsPath), LaunchTracker.StatePath(settingsPath),
                                         Path.Combine(stateDir, CrashGuard.LastCrashFile), settingsPath }) {
                try {
                    if (string.IsNullOrEmpty(f) || !File.Exists(f) || AtomicIo.IsLink(f) || new FileInfo(f).Length > 512 * 1024) continue;
                    addText("configs/forge-state/" + Path.GetFileName(f), ForgeScrub.DropSecrets(File.ReadAllText(f)));
                    b.Configs++;
                } catch { }
            }
            long logBudget = attempt < 2 ? long.MaxValue : 6L * 1024 * 1024 / attempt;
            long logUsed = 0;
            foreach (string f in logs.OrderByDescending(f => { try { return File.GetLastWriteTimeUtc(f); } catch { return DateTime.MinValue; } })) {
                if (Path.GetFileName(f).StartsWith("shrine-activity", StringComparison.OrdinalIgnoreCase)) continue;
                string rel = LaunchTracker.RelTo(root, f);
                try {
                    long size, inc;
                    DateTime mt = File.GetLastWriteTimeUtc(f);
                    bool player = IsPlayerLogName(Path.GetFileName(f));
                    string t = player ? ReadPlayerLog(f, PlayerLogTail[attempt] / (f.EndsWith(".old", StringComparison.OrdinalIgnoreCase) ? 2 : 1), out size, out inc)
                                      : ReadLog(f, logHead, logTail, out size, out inc);
                    if (logUsed + t.Length > logBudget) {
                        notes.Add("log left out (size): " + rel);
                        logsTsv.Append("logs/" + rel.Replace('\\', '/')).Append('\t').Append(size).Append('\t').Append(Iso(mt)).Append("\t0\t").Append(size).Append("\r\n");
                        continue;
                    }
                    logUsed += t.Length;
                    var e = addText("logs/" + rel, t);
                    e.Index = true; e.Size = size; e.Mtime = Iso(mt); e.Trimmed = size - inc;
                    logsTsv.Append(e.Name).Append('\t').Append(size).Append('\t').Append(e.Mtime).Append('\t').Append(inc).Append('\t').Append(size - inc).Append("\r\n");
                    b.Logs++;
                    if (size > inc && !player) b.TrimmedLogs++;
                } catch { }
            }
            foreach (string f in crashes.OrderByDescending(f => { try { return File.GetLastWriteTimeUtc(f); } catch { return DateTime.MinValue; } }).Take(attempt == 0 ? 200 : 40)) {
                try {
                    long size, inc;
                    DateTime mt = File.GetLastWriteTimeUtc(f);
                    var e = addText("crashes/" + LaunchTracker.RelTo(root, f), ReadLog(f, 128 * 1024, 128 * 1024, out size, out inc));
                    e.Index = true; e.Kind = "crash"; e.Size = size; e.Mtime = Iso(mt); e.Trimmed = size - inc;
                    logsTsv.Append(e.Name).Append('\t').Append(size).Append('\t').Append(e.Mtime).Append('\t').Append(inc).Append('\t').Append(size - inc).Append("\r\n");
                    b.CrashLogs++;
                } catch { }
            }
            try {
                string cd = Path.Combine(stateDir, "crashes");
                if (Directory.Exists(cd) && !AtomicIo.IsLink(cd)) {
                    foreach (string f in ForgePath.Files(cd, "shrine-crash-*.log").OrderByDescending(x => x, StringComparer.OrdinalIgnoreCase).Take(20)) {
                        if (AtomicIo.IsLink(f)) continue;
                        long size, inc;
                        DateTime mt = File.GetLastWriteTimeUtc(f);
                        var e = addText("crashes/mod-forge/" + Path.GetFileName(f), ReadLog(f, 64 * 1024, 64 * 1024, out size, out inc));
                        e.Index = true; e.Size = size; e.Mtime = Iso(mt); e.Trimmed = size - inc;
                        logsTsv.Append(e.Name).Append('\t').Append(size).Append('\t').Append(e.Mtime).Append('\t').Append(inc).Append('\t').Append(size - inc).Append("\r\n");
                        b.CrashLogs++;
                    }
                }
            } catch { }
            if (haveRoot) {
                foreach (string n in new[] { ActivityLog.LogFileName + ".old", ActivityLog.LogFileName }) {
                    string f = EngineLayout.At(root, n);
                    try {
                        if (!File.Exists(f) || AtomicIo.IsLink(f)) continue;
                        var e = addText("activity/" + n, LaunchTracker.ReadTail(f, 600 * 1024));
                        e.Index = true; e.Kind = "activity";
                    } catch { }
                }
            }
            try {
                string fb = ActivityLog.LogPath(null);
                if (File.Exists(fb) && !AtomicIo.IsLink(fb)) addText("activity/no-game-folder-" + ActivityLog.LogFileName, LaunchTracker.ReadTail(fb, 200 * 1024));
            } catch { }
            b.LogsTsv = logsTsv.ToString();
            tsvEntry.Text = ForgeScrub.Text(b.LogsTsv);
            var man = new StringBuilder();
            man.Line("Nioh 3 Mod Forge report bundle");
            man.Line("Mod Forge " + UpdateChecker.ForgeAppVersion + ", made " + DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture) + " UTC");
            man.Line("SUMMARY.md      start here: versions, mods, likely area, top errors with file:line, where to look");
            man.Line("REPORT_INDEX.json  the same as data (schema: tools/triage/schema.md in the mod repo)");
            man.Line("report.txt      the report text (same as the JSON snapshot)");
            man.Line("logs.tsv        every log / crash file: path in this zip, size, modified (UTC), bytes included, bytes cut");
            man.Line("tree.tsv        " + b.TreeFiles + " files under the game folder: path, size, modified (UTC), sha256 (" + b.Hashed + " hashed; the game's own package files have no hash)");
            man.Line("dumps.tsv       " + b.Dumps + " crash dump names and sizes (never their contents)");
            man.Line("configs/        " + b.Configs + " config files (.ini .yaml .json .toml .cfg .lua) + Mod Forge state (" + SettingsCatalog.Uses("installId")[0][1] + " / bypass keys removed)");
            man.Line("logs/           " + b.Logs + " logs and *.skipped.txt (game root, Mods\\<mod>\\, Performance\\<mod>\\ ...), "
                + (logHead < 0 ? "whole" : b.TrimmedLogs + " cut to the first " + logHead / 1024 + " KB + last " + logTail / 1024 + " KB to fit the 10 MB upload limit"));
            man.Line("                " + PlayerLogName + " (+ .old): the player log (always on; button presses, actions, fps on one timeline), always its newest "
                + PlayerLogTail[attempt] / 1024 + " KB (.old " + PlayerLogTail[attempt] / 2048 + " KB); REPORT_INDEX tags its lines [playerlog]");
            man.Line("crashes/        " + b.CrashLogs + " crash reports (game + Mod Forge)");
            man.Line("activity/       Mod Forge activity log (UTC)");
            man.Line("Privacy: names of user folders and accounts -> <user>, PC name -> <pc>, mail addresses -> <mail>, Steam ids -> <steamid>.");
            foreach (string n in notes.Take(200)) man.Line("note: " + n);
            if (notes.Count > 200) man.Line("note: ... " + (notes.Count - 200) + " more");
            b.Manifest = man.ToString();
            manEntry.Text = ForgeScrub.Text(b.Manifest);
            return b;
        }

        // Nioh3PlayerLog.txt, Nioh3PlayerLog.txt.old
        public static bool IsPlayerLogName(string name) {
            return string.Equals(name, PlayerLogName, StringComparison.OrdinalIgnoreCase) || string.Equals(name, PlayerLogName + ".old", StringComparison.OrdinalIgnoreCase);
        }

        // *.log, *.old.log, *.log.old, *.skipped.txt
        public static bool IsLogName(string name) {
            return name.EndsWith(".log", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".skipped.txt", StringComparison.OrdinalIgnoreCase)
                || name.EndsWith(".log.old", StringComparison.OrdinalIgnoreCase);
        }
    }
}
