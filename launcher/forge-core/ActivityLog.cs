using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // Persistent, username-scrubbed, size-capped Shrine session/activity log for tracking mod incompatibilities & issues.
    public static class ActivityLog {
        public const string LogFileName = "shrine-activity.log";
        public const long MaxBytes = 512 * 1024;
        static readonly object Gate = new object();

        public static string LogPath(string root) {
            if (!string.IsNullOrEmpty(root) && Directory.Exists(root))
                return EngineLayout.At(root, LogFileName);
            string fallbackDir = CrashGuard.StateDir(null);
            return Path.Combine(fallbackDir, LogFileName);
        }

        internal static bool Stopped;  // after an uninstall Mod Forge writes nothing of its own any more: it would put a file back

        public static void Record(string root, string action, string detail) {
            if (Stopped) return;
            try {
                string path = LogPath(root);
                string dir = Path.GetDirectoryName(path);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir)) Directory.CreateDirectory(dir);
                if (!string.IsNullOrEmpty(dir) && AtomicIo.IsLink(dir)) return;
                if (File.Exists(path) && AtomicIo.IsLink(path)) return;

                string cleanAction = string.IsNullOrWhiteSpace(action) ? "EVENT" : action.Trim().ToUpperInvariant();
                string cleanDetail = ForgeScrub.Text(DiagnosticsBundle.ScrubSensitiveText((detail ?? "").Replace("\r", " ").Replace("\n", " ").Trim()));
                if (cleanDetail.Length > 500) cleanDetail = cleanDetail.Substring(0, 500) + "...";
                string stamp = DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
                string line = stamp + " [" + cleanAction + "] " + cleanDetail + "\r\n";

                lock (Gate) {
                    if (RateLimitOn && !Allowed(cleanAction + "|" + cleanDetail)) { dropped++; return; }
                    if (dropped > 0) {
                        line = stamp + " [LOG_THROTTLED] " + dropped + " lines dropped" + "\r\n" + line;
                        dropped = 0;
                    }
                    if (File.Exists(path) && new FileInfo(path).Length >= MaxBytes) {
                        string old = path + ".old";
                        if (File.Exists(old) && !AtomicIo.IsLink(old)) File.Delete(old);
                        File.Move(path, old);
                    }
                    File.AppendAllText(path, line, new UTF8Encoding(false));
                }
            } catch {
                // Logging is strictly fail-soft and never interrupts user actions.
            }
        }

        // Rate limit: the same ACTION + detail at most SamePerMinute times a minute, at most LinesPerMinute lines a minute in all.
        public const int SamePerMinute = 3, LinesPerMinute = 120;
        public static bool RateLimitOn = true;                         // the selftest turns it off except for its own check
        public static Func<DateTime> Clock = () => DateTime.UtcNow;   // selftest
        static readonly Queue<KeyValuePair<DateTime, string>> recent = new Queue<KeyValuePair<DateTime, string>>();
        static int dropped;

        static bool Allowed(string key) {
            DateTime now = Clock();
            while (recent.Count > 0 && (now - recent.Peek().Key).TotalSeconds >= 60) recent.Dequeue();
            if (recent.Count >= LinesPerMinute) return false;
            if (recent.Count(kv => kv.Value == key) >= SamePerMinute) return false;
            recent.Enqueue(new KeyValuePair<DateTime, string>(now, key));
            return true;
        }

        public static void ResetRateLimitForTest() { lock (Gate) { recent.Clear(); dropped = 0; } }

        // Lines (current file + .old) whose text matches, newest last.
        public static List<string> ReadMatching(string root, Func<string, bool> match, int maxLines) {
            var res = new List<string>();
            try {
                string path = LogPath(root);
                foreach (string p in new[] { path + ".old", path }) {
                    if (!File.Exists(p) || AtomicIo.IsLink(p)) continue;
                    string text;
                    using (var fs = new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                    using (var sr = new StreamReader(fs, Encoding.UTF8)) text = sr.ReadToEnd();
                    foreach (string l in text.Replace("\r", "").Split('\n')) if (l.Length > 0 && match(l)) res.Add(l);
                }
            } catch { }
            return res.Count > maxLines ? res.GetRange(res.Count - maxLines, maxLines) : res;
        }

        public static List<string> ReadRecent(string root, int maxLines) {
            var res = new List<string>();
            try {
                string path = LogPath(root);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return res;
                string[] lines = File.ReadAllLines(path, Encoding.UTF8);
                int start = Math.Max(0, lines.Length - Math.Max(1, maxLines));
                for (int i = start; i < lines.Length; i++)
                    res.Add(lines[i]);
            } catch { }
            return res;
        }
    }

    public sealed class CrashRecord {
        public string TimestampUtc;
        public string ExceptionType;
        public string Message;
        public string StackTrace;
        public string ActiveTab;
        public string CrashLogPath;
    }

    public static class CrashGuard {
        public const string LastCrashFile = "last-crash.json";
        public const string GameCrashLogFile = "shrine-crash-latest.log";

        public static string StateDir(string settingsPath) {
            string dir = string.IsNullOrEmpty(settingsPath) ? null : Path.GetDirectoryName(settingsPath);
            if (string.IsNullOrEmpty(dir)) dir = ForgePlatform.Places.State;
            if (string.IsNullOrEmpty(dir)) throw new IOException("Mod Forge found no folder for its own files: this user has no home folder.");
            return dir;
        }

        // What nobody catches: written down like every other crash, so the next start and a report know it. `where` is the open page, or null
        // before there is a window. A program that ends by it still ends.
        public static void Listen(string settingsPath, Func<string> gameRoot, Func<string> where) {
            AppDomain.CurrentDomain.UnhandledException += delegate(object s, UnhandledExceptionEventArgs e) {
                RecordSafely(settingsPath, gameRoot, where, "startup", e.ExceptionObject as Exception);
            };
            System.Threading.Tasks.TaskScheduler.UnobservedTaskException += delegate(object s, System.Threading.Tasks.UnobservedTaskExceptionEventArgs e) {
                e.SetObserved();
                RecordSafely(settingsPath, gameRoot, where, "background", e.Exception);
            };
        }

        const int RecordMs = 5000;
        // Never throws, and never holds up the end of the program for long: what broke may have a lock the record needs.
        public static bool RecordSafely(string settingsPath, Func<string> gameRoot, Func<string> where, string otherwise, Exception error) {
            if (ActivityLog.Stopped || error == null) return false;
            try {
                bool done = false;
                var writer = new System.Threading.Thread(delegate() {
                    try {
                        string root = null, page = null;
                        try { root = gameRoot(); page = where(); } catch { }
                        RecordCrash(settingsPath, root, page ?? otherwise, error);
                        done = true;
                    } catch { }
                }) { IsBackground = true, Name = "crash" };
                writer.Start();
                return writer.Join(RecordMs) && done;
            } catch { return false; }
        }

        public static CrashRecord RecordCrash(string settingsPath, string gameRoot, string activeTab, Exception ex) {
            if (ex == null) return null;
            string utc = DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
            string typeName = ex.GetType().FullName ?? ex.GetType().Name;
            string msg = DiagnosticsBundle.ScrubSensitiveText(WindowsLines.Of(ex.Message));
            string stack = DiagnosticsBundle.ScrubSensitiveText(WindowsLines.Of(ex.ToString()));
            string dir = StateDir(settingsPath);
            string crashDir = Path.Combine(dir, "crashes");
            string logName = "shrine-crash-" + DateTime.UtcNow.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + ".log";
            string crashLogPath = Path.Combine(crashDir, logName);

            var sb = new StringBuilder();
            sb.Line("Nioh 3 Mod Forge — Unhandled Exception Crash Report");
            sb.Line("UTC Time:   " + utc);
            sb.Line("OS:         " + GameFacts.Os(gameRoot));
            sb.Line(".NET CLR:   " + Environment.Version);
            sb.Line("Active Tab: " + (activeTab ?? "unknown"));
            sb.Line("Exception:  " + typeName);
            sb.Line("Message:    " + msg);
            sb.Line();
            sb.Line("--- Stack Trace ---");
            sb.Line(stack);
            var recent = ActivityLog.ReadRecent(gameRoot, 25);
            if (recent.Count > 0) {
                sb.Line();
                sb.Line("--- Recent Activity Log ---");
                foreach (string line in recent) sb.Line(line);
            }
            string reportText = DiagnosticsBundle.ScrubSensitiveText(sb.ToString());

            try {
                Directory.CreateDirectory(crashDir);
                File.WriteAllText(crashLogPath, reportText, new UTF8Encoding(false));
            } catch { }
            try {
                if (!string.IsNullOrEmpty(gameRoot) && Directory.Exists(gameRoot) && !AtomicIo.IsLink(gameRoot)) {
                    string gameCopy = EngineLayout.At(gameRoot, GameCrashLogFile);
                    if (!File.Exists(gameCopy) || !AtomicIo.IsLink(gameCopy))
                        File.WriteAllText(gameCopy, reportText, new UTF8Encoding(false));
                }
            } catch { }

            var rec = new CrashRecord {
                TimestampUtc = utc,
                ExceptionType = typeName,
                Message = msg,
                StackTrace = stack.Length > 2000 ? stack.Substring(0, 2000) : stack,
                ActiveTab = activeTab ?? "",
                CrashLogPath = crashLogPath
            };
            try {
                Directory.CreateDirectory(dir);
                string json = new JavaScriptSerializer().Serialize(new Dictionary<string, object> {
                    { "timestampUtc", rec.TimestampUtc },
                    { "exceptionType", rec.ExceptionType },
                    { "message", rec.Message },
                    { "stackTrace", rec.StackTrace },
                    { "activeTab", rec.ActiveTab },
                    { "crashLogPath", rec.CrashLogPath }
                });
                File.WriteAllText(Path.Combine(dir, LastCrashFile), json, new UTF8Encoding(false));
            } catch { }
            ActivityLog.Record(gameRoot, "CRASH_CAUGHT", typeName + ": " + msg);
            return rec;
        }

        public static CrashRecord LoadPendingCrash(string settingsPath) {
            try {
                string path = Path.Combine(StateDir(settingsPath), LastCrashFile);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return null;
                var d = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (d == null) return null;
                return new CrashRecord {
                    TimestampUtc = Str(d, "timestampUtc"),
                    ExceptionType = Str(d, "exceptionType"),
                    Message = Str(d, "message"),
                    StackTrace = Str(d, "stackTrace"),
                    ActiveTab = Str(d, "activeTab"),
                    CrashLogPath = Str(d, "crashLogPath")
                };
            } catch { return null; }
        }

        public static void ClearPendingCrash(string settingsPath) {
            try {
                string path = Path.Combine(StateDir(settingsPath), LastCrashFile);
                if (File.Exists(path) && !AtomicIo.IsLink(path)) File.Delete(path);
            } catch { }
        }

        static string Str(Dictionary<string, object> d, string k) {
            object v;
            return d.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : "";
        }
    }
}
