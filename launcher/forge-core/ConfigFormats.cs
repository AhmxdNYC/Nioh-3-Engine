using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class IniEdit {
        public string Section;
        public string Key;
        public string Value;
    }

    public sealed class SaveOutcome {
        public bool GameRunning;
        public bool AppliedLive;
        public bool SignaledEvent;
        public bool WroteTrigger;
        public string Message;
    }

    public static class IniFile {
        static bool IsLink(string path) { return AtomicIo.IsLink(path); }

        public static string DecodeBytes(byte[] raw, out Encoding encoding) {
            return AtomicIo.DecodeBytes(raw, out encoding);
        }

        public static byte[] EncodeText(string text, Encoding encoding) {
            return AtomicIo.EncodeText(text, encoding);
        }

        static string StripInlineComment(string raw) {
            if (string.IsNullOrEmpty(raw)) return "";
            string s = raw.Trim();
            for (int i = 0; i < s.Length; i++) {
                if ((s[i] == ';' || s[i] == '#') && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '\t'))
                    return s.Substring(0, i).TrimEnd();
            }
            return s;
        }

        public static Dictionary<string, Dictionary<string, string>> Read(string path) {
            var data = new Dictionary<string, Dictionary<string, string>>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrEmpty(path) || !File.Exists(path) || IsLink(path)) return data;
            try {
                Encoding enc;
                return Parse(DecodeBytes(File.ReadAllBytes(path), out enc));
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return data;
        }

        internal static Dictionary<string, Dictionary<string, string>> Parse(string text) {
            var data = new Dictionary<string, Dictionary<string, string>>(StringComparer.OrdinalIgnoreCase);
            string currentSec = "";
            foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                string line = rawLine.Trim();
                if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                if (line[0] == '[') {
                    int close = line.IndexOf(']');
                    if (close > 0) currentSec = line.Substring(1, close - 1).Trim();
                    continue;
                }
                int eq = line.IndexOf('=');
                if (eq <= 0) continue;
                string key = line.Substring(0, eq).Trim();
                if (key.Length == 0) continue;
                string val = StripInlineComment(line.Substring(eq + 1));
                Dictionary<string, string> secMap;
                if (!data.TryGetValue(currentSec, out secMap)) {
                    secMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                    data[currentSec] = secMap;
                }
                if (!secMap.ContainsKey(key)) secMap[key] = val;
            }
            return data;
        }

        public static string ReplaceLineValue(string line, string newValue) {
            int eq = line.IndexOf('=');
            if (eq < 0) return line;
            string prefix = line.Substring(0, eq + 1);
            string rest = line.Substring(eq + 1);
            int lead = 0;
            while (lead < rest.Length && (rest[lead] == ' ' || rest[lead] == '\t')) lead++;
            int comment = -1;
            for (int i = lead; i < rest.Length; i++) {
                if ((rest[i] == ';' || rest[i] == '#') && (i == lead || rest[i - 1] == ' ' || rest[i - 1] == '\t')) {
                    comment = i;
                    break;
                }
            }
            string tail = "";
            if (comment >= 0) {
                int ws = comment;
                while (ws > lead && (rest[ws - 1] == ' ' || rest[ws - 1] == '\t')) ws--;
                tail = rest.Substring(ws);
            }
            return prefix + rest.Substring(0, lead) + newValue + tail;
        }

        public static string UpdateIniText(string text, string section, string key, string value, string nl) {
            if (string.IsNullOrEmpty(text))
                return "[" + section + "]" + nl + key + "=" + value + nl;

            List<string> ends;
            var lines = SplitLines(text, out ends);

            bool inSec = false;
            bool sawKeyInSec = false;
            bool sawBlankInSec = false;
            int secHeader = -1;
            int secInsertAt = -1;
            var matched = new List<int>();
            for (int i = 0; i < lines.Count; i++) {
                string trimmed = lines[i].Trim();
                if (trimmed.Length == 0) {
                    if (inSec) sawBlankInSec = true;
                    continue;
                }
                if (trimmed[0] == ';' || trimmed[0] == '#') {
                    if (inSec && !sawBlankInSec && !sawKeyInSec) secInsertAt = i + 1;
                    continue;
                }
                if (trimmed[0] == '[') {
                    int close = trimmed.IndexOf(']');
                    if (close > 0) {
                        string sec = trimmed.Substring(1, close - 1).Trim();
                        bool isTarget = sec.Equals(section, StringComparison.OrdinalIgnoreCase);
                        if (isTarget && secHeader < 0) {
                            secHeader = i;
                            secInsertAt = i + 1;
                            sawKeyInSec = false;
                            sawBlankInSec = false;
                        }
                        inSec = isTarget;
                        continue;
                    }
                }
                if (!inSec) continue;
                sawKeyInSec = true;
                sawBlankInSec = false;
                secInsertAt = i + 1;
                int eq = trimmed.IndexOf('=');
                if (eq > 0) {
                    string k = trimmed.Substring(0, eq).Trim();
                    if (k.Equals(key, StringComparison.OrdinalIgnoreCase)) matched.Add(i);
                }
            }

            if (matched.Count > 0) {
                foreach (int idx in matched)
                    lines[idx] = ReplaceLineValue(lines[idx], value);
            } else if (secHeader >= 0) {
                lines.Insert(secInsertAt, key + "=" + value);
                ends.Insert(secInsertAt, nl);
            } else {
                if (lines.Count > 0 && lines[lines.Count - 1].Trim().Length > 0)
                    lines.Add("");
                lines.Add("[" + section + "]");
                lines.Add(key + "=" + value);
            }
            return JoinLines(lines, ends, nl);
        }

        // The lines of a file and what ends each of them ("" for a last line without an end), so that a change leaves the other lines as they are.
        internal static List<string> SplitLines(string text, out List<string> ends) {
            var lines = new List<string>();
            ends = new List<string>();
            for (int from = 0; from < text.Length;) {
                int at = text.IndexOfAny(new[] { '\r', '\n' }, from);
                if (at < 0) at = text.Length;
                int end = at == text.Length ? 0 : text[at] == '\r' && at + 1 < text.Length && text[at + 1] == '\n' ? 2 : 1;
                lines.Add(text.Substring(from, at - from));
                ends.Add(text.Substring(at, end));
                from = at + end;
            }
            return lines;
        }

        // Lines that came to the end have no `ends` yet: they get nl. A line in the middle always has an end.
        internal static string JoinLines(List<string> lines, List<string> ends, string nl) {
            var text = new StringBuilder();
            for (int i = 0; i < lines.Count; i++)
                text.Append(lines[i]).Append(i >= ends.Count || (ends[i].Length == 0 && i < lines.Count - 1) ? nl : ends[i]);
            return text.ToString();
        }

        public static void WriteAtomic(string root, string path, IList<IniEdit> edits) {
            if (edits == null || edits.Count == 0) return;
            AtomicIo.EnsureInsideRoot(root, path, "The INI path leaves the game folder.");
            if (Directory.Exists(path) || (File.Exists(path) && AtomicIo.IsLink(path)))
                throw new IOException(Path.GetFileName(path) + " is a link. It was left alone.");

            Encoding encoding = new UTF8Encoding(false);
            string nl = "\r\n";
            string text = "";
            if (File.Exists(path)) {
                text = AtomicIo.DecodeBytes(File.ReadAllBytes(path), out encoding);
                if (text.IndexOf("\r\n", StringComparison.Ordinal) >= 0) nl = "\r\n";
                else if (text.IndexOf('\n') >= 0) nl = "\n";
            }
            foreach (var edit in edits) {
                if (string.IsNullOrWhiteSpace(edit.Section) || string.IsNullOrWhiteSpace(edit.Key)) continue;
                text = UpdateIniText(text, edit.Section.Trim(), edit.Key.Trim(), edit.Value ?? "", nl);
            }
            byte[] payload = AtomicIo.EncodeText(text, encoding);
            AtomicIo.WriteBytesAtomic(root, path, payload, Path.GetFileName(path) + " is a link. It was left alone.");
        }
    }

    public static class IniDefaultsCache {
        const string FileName = "shrine-defaults.json";

        static string CacheKey(string iniDisplay, string section, string key) {
            return (iniDisplay ?? "").Replace('\\', '/').ToLowerInvariant()
                + "|" + (section ?? "").Trim().ToLowerInvariant()
                + "|" + (key ?? "").Trim().ToLowerInvariant();
        }

        public static Dictionary<string, string> Load(string root) {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrEmpty(root)) return map;
            try {
                string path = EngineLayout.At(root, FileName);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return map;
                var raw = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (raw == null) return map;
                foreach (var kv in raw) {
                    if (kv.Value != null) map[kv.Key] = Convert.ToString(kv.Value, CultureInfo.InvariantCulture);
                }
            } catch { }
            return map;
        }

        public static string Lookup(Dictionary<string, string> map, string iniDisplay, string section, string key, string fallback) {
            if (map == null) return fallback;
            string found;
            return map.TryGetValue(CacheKey(iniDisplay, section, key), out found) ? found : fallback;
        }

        // A value other than 0, 1 and the words for on and off that a setting had once: a line of its own beside the first value, which the
        // Linux app (ini_defaults.py) keeps and does not look at.
        const string Other = "|number";
        public static string LookupOther(Dictionary<string, string> map, string iniDisplay, string section, string key) { return Lookup(map, iniDisplay, section, key + Other, null); }
        public static void RecordOther(string root, string iniDisplay, string section, string key, string value) { RecordIfMissing(root, iniDisplay, section, key + Other, value); }

        public static void RecordIfMissing(string root, string iniDisplay, string section, string key, string originalDefault) {
            if (string.IsNullOrEmpty(root) || string.IsNullOrEmpty(iniDisplay) || string.IsNullOrEmpty(key)) return;
            try {
                var map = Load(root);
                string ck = CacheKey(iniDisplay, section, key);
                if (map.ContainsKey(ck)) return;
                map[ck] = originalDefault ?? "";
                string path = EngineLayout.At(root, FileName);
                string json = new JavaScriptSerializer().Serialize(map);
                AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(json), FileName + " is a link.");
            } catch { }
        }
    }

    public static class SkillModYaml {
        // How far a line is indented. Players edit these files by hand: a tab counts to the next multiple of 8, so a line with one is below
        // a parent that is indented with a few spaces. start = where its text begins. Every reader and the writer use this one.
        internal static int Indent(string raw, out int start) {
            int column = 0;
            for (start = 0; start < raw.Length && (raw[start] == ' ' || raw[start] == '\t'); start++) column = raw[start] == '\t' ? (column / 8 + 1) * 8 : column + 1;
            return column;
        }

        static int FindInlineCommentStart(string text, int startIndex) {
            bool inSingle = false, inDouble = false;
            for (int i = startIndex; i < text.Length; i++) {
                char c = text[i];
                if (c == '\'' && !inDouble) inSingle = !inSingle;
                else if (c == '"' && !inSingle) inDouble = !inDouble;
                else if (c == '#' && !inSingle && !inDouble && (i == startIndex || text[i - 1] == ' ' || text[i - 1] == '\t'))
                    return i;
            }
            return -1;
        }

        public static string UpdateYamlText(string text, IDictionary<string, string> editsByPath, string nl) {
            if (string.IsNullOrEmpty(text) || editsByPath == null || editsByPath.Count == 0) return text;
            List<string> ends;
            var lines = IniFile.SplitLines(text, out ends);

            var stack = new List<Tuple<int, string>>();
            for (int i = 0; i < lines.Count; i++) {
                string raw = lines[i];
                int start, indent = Indent(raw, out start);
                string trimmed = raw.Substring(start).TrimEnd();
                if (trimmed.Length == 0 || trimmed[0] == '#') continue;

                int colon = trimmed.IndexOf(':');
                if (colon <= 0) continue;
                string key = trimmed.Substring(0, colon).Trim();
                if (key.Length == 0) continue;

                while (stack.Count > 0 && stack[stack.Count - 1].Item1 >= indent)
                    stack.RemoveAt(stack.Count - 1);

                int rawColon = start + colon;
                int afterColon = rawColon + 1;
                int commentIdx = FindInlineCommentStart(raw, afterColon);
                string valSlice = (commentIdx >= 0 ? raw.Substring(afterColon, commentIdx - afterColon) : raw.Substring(afterColon)).Trim();

                if (valSlice.Length == 0) {
                    stack.Add(Tuple.Create(indent, key));
                    continue;
                }

                string pathKey = stack.Count > 0
                    ? string.Join(".", stack.Select(s => s.Item2).ToArray()) + "." + key
                    : key;
                string newVal;
                if (editsByPath.TryGetValue(pathKey, out newVal)) {
                    int valStart = afterColon;
                    while (valStart < raw.Length && (raw[valStart] == ' ' || raw[valStart] == '\t')) valStart++;
                    string prefix = valStart == afterColon ? raw.Substring(0, afterColon) + " " : raw.Substring(0, valStart);
                    string tail = "";
                    if (commentIdx >= 0) {
                        int oldValEnd = commentIdx;
                        while (oldValEnd > valStart && (raw[oldValEnd - 1] == ' ' || raw[oldValEnd - 1] == '\t')) oldValEnd--;
                        int oldLen = Math.Max(0, oldValEnd - valStart);
                        int pad = Math.Max(2, (commentIdx - oldValEnd) + (oldLen - newVal.Length));
                        string gap = raw.Substring(oldValEnd, commentIdx - oldValEnd);
                        tail = (gap.IndexOf('\t') >= 0 ? gap : new string(' ', pad)) + raw.Substring(commentIdx);  // tabs stay tabs
                    }
                    lines[i] = prefix + newVal + tail;
                }
            }
            return IniFile.JoinLines(lines, ends, nl);
        }

        public static void WriteAtomic(string root, string targetPath, string fallbackPath, IList<Tuple<string, string>> edits) {
            if (edits == null || edits.Count == 0) return;
            AtomicIo.EnsureInsideRoot(root, targetPath, "The YAML path leaves the game folder.");
            if (Directory.Exists(targetPath) || (File.Exists(targetPath) && AtomicIo.IsLink(targetPath)))
                throw new IOException(Path.GetFileName(targetPath) + " is a link. It was left alone.");

            string sourcePath = File.Exists(targetPath) ? targetPath : fallbackPath;
            if (string.IsNullOrEmpty(sourcePath) || !File.Exists(sourcePath) || AtomicIo.IsLink(sourcePath))
                throw new IOException("Cannot locate SkillMod YAML file to update.");

            Encoding encoding;
            string text = AtomicIo.DecodeBytes(File.ReadAllBytes(sourcePath), out encoding);
            string nl = text.IndexOf("\r\n", StringComparison.Ordinal) >= 0 ? "\r\n" : "\n";
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var e in edits) {
                if (!string.IsNullOrEmpty(e.Item1)) map[e.Item1] = e.Item2 ?? "";
            }
            string updated = UpdateYamlText(text, map, nl);
            byte[] payload = AtomicIo.EncodeText(updated, encoding);
            AtomicIo.WriteBytesAtomic(root, targetPath, payload, Path.GetFileName(targetPath) + " is a link. It was left alone.");
        }
    }

    public static class LiveBridge {
        public const string ReloadEventName = "Local\\Nioh3Engine_ShrineReload";
        public const string ReloadTriggerFile = ".shrine-reload";

        public static Func<bool> GameRunningOverride;
        public static string EventNameOverride;

        static string ActiveEventName() {
            return string.IsNullOrEmpty(EventNameOverride) ? ReloadEventName : EventNameOverride;
        }

        public static bool TrySignalEvent() {
            return ForgePlatform.Game.Signal(ActiveEventName());
        }

        public static bool IsLiveEventListening() {
            return ForgePlatform.Game.Listening(ActiveEventName());
        }

        public static bool IsGameRunning() {
            return IsGameRunning(false);
        }

        // #292: the reload event alone never means "running". Under Proton/Wine (and after a crash) the named event
        // can outlive the game, so a Nioh3.exe process must exist. fastEventOnly=true (timer ticks) stays cheap: no
        // event -> not running; event -> re-verify the last seen game PID with two kernel calls before enumerating.
        public static bool IsGameRunning(bool fastEventOnly) {
            if (GameRunningOverride != null) return GameRunningOverride();
            if (GamePidsOverride != null) return GetGamePids().Length > 0;
            if (fastEventOnly) {
                if (ForgePlatform.Game.HasSignal && !IsLiveEventListening()) return false;
                int last = lastGamePid;
                if (last > 0 && ForgePlatform.Game.IsGame(last)) return true;
            }
            int[] pids = ForgePlatform.Game.Pids();
            if (pids == null) return IsLiveEventListening();  // enumeration failed: the event is all there is
            lastGamePid = pids.Length > 0 ? pids[0] : 0;
            return pids.Length > 0;
        }

        // For a look every two seconds: a game that was there a moment ago costs two kernel calls. Unlike the quick check it also knows a game
        // without our loader (vanilla), which has no reload event.
        public static bool SeesGame() {
            int last = lastGamePid;
            if (GameRunningOverride == null && GamePidsOverride == null && last > 0 && ForgePlatform.Game.IsGame(last)) return true;
            return IsGameRunning();
        }

        // Tests: GamePidsOverride replaces the process scan, KillOverride replaces Process.Kill, CloseOverride replaces the request to close.
        public static Func<int[]> GamePidsOverride;
        public static Action<int> KillOverride;
        internal static Action<int> CloseOverride;
        internal static int CloseWaitMs = 3000;  // how long the game has to close by itself
        static int lastGamePid;

        public sealed class GameProcInfo {
            public int Pid;
            public string Name;      // Process.ProcessName ("Nioh3")
            public string ExePath;   // full image path when readable, else null
            public bool Exited;
        }

        // PIDs of the game Nioh3.exe; empty when not running (or when only GameRunningOverride is set).
        public static int[] GetGamePids() {
            if (GamePidsOverride != null) {
                int[] o = GamePidsOverride() ?? new int[0];
                return o.Distinct().OrderBy(p => p).ToArray();
            }
            if (GameRunningOverride != null) return new int[0];
            return ForgePlatform.Game.Pids() ?? new int[0];
        }

        public static string DescribePids(int[] pids) {
            if (pids == null || pids.Length == 0) return "";
            return (pids.Length == 1 ? "PID " : "PIDs ") + string.Join(", ", pids.Select(p => p.ToString(CultureInfo.InvariantCulture)));
        }

        public static string RunningBlockMessage(string action) {
            string who = DescribePids(GetGamePids());
            return "Close Nioh 3 before " + action + "." + (who.Length > 0 ? " Mod Forge still sees Nioh 3 running (" + who + ")." : "");
        }

        // Pure filter: process name Nioh3, image (when known) named Nioh3.exe, still alive, not Mod Forge itself.
        public static int[] FilterGamePids(IEnumerable<GameProcInfo> procs, int selfPid) {
            var found = new List<int>();
            if (procs == null) return found.ToArray();
            foreach (var p in procs) {
                if (p == null || p.Exited || p.Pid <= 0 || p.Pid == selfPid) continue;
                string name = p.Name ?? "";
                if (name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) name = name.Substring(0, name.Length - 4);
                if (!string.Equals(name, "Nioh3", StringComparison.OrdinalIgnoreCase)) continue;
                if (!string.IsNullOrEmpty(p.ExePath) && !string.Equals(ForgePath.Name(p.ExePath), "Nioh3.exe", StringComparison.OrdinalIgnoreCase)) continue;
                if (!found.Contains(p.Pid)) found.Add(p.Pid);
            }
            found.Sort();
            return found.ToArray();
        }

        // End Nioh 3: only those of `pids` that are the game right now. They are asked to close first and have
        // CloseWaitMs for it; only what is still there after that is killed. That gives the game time to finish a save it is writing, but it
        // is no promise: what Nioh 3 itself does with WM_CLOSE is not known. `root` is for the activity log. Returns the game PIDs still
        // alive afterwards (empty = ended).
        public static int[] EndGame(int[] pids, int waitMs, string root) {
            bool forced;
            return EndGame(pids, waitMs, root, out forced);
        }

        // `forced`: one of them did not close by itself and was killed.
        public static int[] EndGame(int[] pids, int waitMs, string root, out bool forced) {
            forced = false;
            if (pids == null || pids.Length == 0) return GetGamePids();
            var now = new HashSet<int>(GetGamePids());
            var targets = pids.Where(now.Contains).Distinct().ToArray();
            foreach (int pid in targets) try { AskToClose(pid, root); } catch { }
            foreach (int pid in StillThere(targets, CloseWaitMs)) {
                try {
                    if (KillOverride != null) KillOverride(pid);
                    else using (var p = Process.GetProcessById(pid)) {
                        p.Kill();
                        p.WaitForExit(Math.Max(0, waitMs));
                    }
                    forced = true;
                    if (root != null) ActivityLog.Record(root, "GAME_CLOSE", "PID " + pid + ": did not close within " + (CloseWaitMs / 1000.0).ToString("0.#", CultureInfo.InvariantCulture) + " s and was ended");
                } catch { }
            }
            var left = StillThere(targets, waitMs);
            lastGamePid = 0;
            return left;
        }

        static int[] StillThere(int[] pids, int waitMs) {
            var sw = Stopwatch.StartNew();
            while (true) {
                var left = GetGamePids().Where(pids.Contains).ToArray();
                if (left.Length == 0 || sw.ElapsedMilliseconds >= waitMs) return left;
                System.Threading.Thread.Sleep(100);
            }
        }

        static void AskToClose(int pid, string root) {
            if (CloseOverride != null) { CloseOverride(pid); return; }
            if (KillOverride != null) return;  // no test asks a real process
            if (!ForgePath.Windows) { LinuxClose.Real(text => ActivityLog.Record(root, "GAME_CLOSE", text)).Ask(pid); return; }
            using (var p = Process.GetProcessById(pid)) p.CloseMainWindow();
        }

        public static string DidNotEnd(int[] pids) {
            return "Nioh 3 (" + DescribePids(pids) + ") did not end. Close it from " + (ForgePath.Windows ? "Task Manager" : "your system monitor") + ", then try again.";
        }

        public static bool WriteTriggerFile(string root, string engineIniPath, string section, string key) {
            string dir = Path.GetDirectoryName(engineIniPath);
            if (string.IsNullOrEmpty(dir)) return false;
            string trig = Path.GetFullPath(Path.Combine(dir, ReloadTriggerFile));
            if (!EngineLayout.Inside(root, trig)) return false;
            if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
            if ((File.GetAttributes(dir) & FileAttributes.ReparsePoint) != 0) return false;
            if (File.Exists(trig) && (File.GetAttributes(trig) & FileAttributes.ReparsePoint) != 0) return false;

            string content = "seq=" + DateTime.UtcNow.Ticks.ToString(CultureInfo.InvariantCulture)
                + "\nsection=" + (section ?? "")
                + "\nkey=" + (key ?? "") + "\n";
            byte[] payload = new UTF8Encoding(false).GetBytes(content);
            string temp = Path.Combine(dir, ".shrine-" + Guid.NewGuid().ToString("N") + ".tmp");
            using (var fs = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                try {
                    fs.Write(payload, 0, payload.Length);
                    fs.Flush(true);
                } catch {
                    fs.Dispose();
                    File.Delete(temp);
                    throw;
                }
            }
            try {
                AtomicIo.PutInPlace(temp, trig);
                return true;
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }
}
