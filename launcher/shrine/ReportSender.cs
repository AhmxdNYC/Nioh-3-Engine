using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Mod Forge "Report" = the in-game Report box (mod/Nioh3EngineFix/src/reportsend.cpp): same JSON body
    // (kind=player, id, ver, via, t, player_text, snapshot, events, input), same endpoint ([Report] ReportUrl, else
    // [Report] Url + /api/report), same X-Nioh3-Install / bypass headers, same local copy (Nioh3Reports\report-*.json)
    // and the same status lines, so reports land in the same inbox. via = "modforge".
    public static class ReportSender {
        public const string DefaultBase = "https://nioh3-mod-feedback.vercel.app";
        public const string Via = "modforge";
        public const int TextCap = 1000;               // site player_text limit (in-game kTextCap)
        public const int SnapshotCap = 220 * 1024;     // site MAX_SNAPSHOT
        public const int BodyCap = 256 * 1024;         // site body limit
        public static readonly string[] Categories = {
            "Something else", "Game crash or freeze", "A mod is not working", "Outfit / skin mod", "Performance / FPS", "Mod Forge app"
        };

        public sealed class Config {
            public string Url;
            public string Bypass = "";
            public string IniPath;     // EngineFix ini (holds [Report] InstallId), may be null
            public string InstallId;   // 32 lowercase hex, or null until EnsureInstallId
        }

        public sealed class Result {
            public bool Ok;
            public int Code;           // HTTP status, -1 no connection, -2 bad URL, -3 too large, 0 not attempted
            public string Ref = "";
            public string Error = "";
            public string Status = ""; // the line shown to the player
            public string LocalCopy;   // game-folder-relative path of the saved copy, or null
            public string Body;
        }

        public static string EngineFixIni(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string l2 = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.ini");
            if (File.Exists(l2) && !AtomicIo.IsLink(l2)) return l2;
            string l1 = Path.Combine(root, "Nioh3EngineFix.ini");
            return File.Exists(l1) && !AtomicIo.IsLink(l1) ? l1 : null;
        }

        public static Config ReadConfig(string root) {
            var c = new Config { IniPath = EngineFixIni(root) };
            string url = "", baseUrl = DefaultBase;
            if (c.IniPath != null) {
                try {
                    var ini = IniFile.Read(c.IniPath);
                    Dictionary<string, string> rep = null;
                    foreach (var kv in ini) if (string.Equals(kv.Key, "Report", StringComparison.OrdinalIgnoreCase)) rep = kv.Value;
                    if (rep != null) {
                        Func<string, string> get = k => {
                            foreach (var kv in rep) if (string.Equals(kv.Key, k, StringComparison.OrdinalIgnoreCase)) return (kv.Value ?? "").Trim();
                            return "";
                        };
                        url = get("ReportUrl");
                        if (get("Url").Length > 0) baseUrl = get("Url");
                        c.Bypass = get("ReportBypass");
                        if (c.Bypass.Length == 0) c.Bypass = get("CrashBypass");
                        string id = get("InstallId").ToLowerInvariant();
                        if (Regex.IsMatch(id, "^[0-9a-f]{32}$")) c.InstallId = id;
                    }
                } catch { }
            }
            if (c.Bypass.Any(ch => ch < 32 || ch == ':')) c.Bypass = "";   // header injection guard (as in-game)
            c.Url = url.Length > 0 ? url : baseUrl.TrimEnd('/') + "/api/report";
            return c;
        }

        // Same install id as the game's reports: reuse [Report] InstallId, else create one and store it there.
        public static string EnsureInstallId(string root, Config c) {
            if (!string.IsNullOrEmpty(c.InstallId)) return c.InstallId;
            c.InstallId = Guid.NewGuid().ToString("N");
            if (c.IniPath != null) {
                try { IniFile.WriteAtomic(root, c.IniPath, new[] { new IniEdit { Section = "Report", Key = "InstallId", Value = c.InstallId } }); } catch { }
            }
            return c.InstallId;
        }

        public static string ComposeText(string category, string text, string contact) {
            string t = (text ?? "").Replace("\r\n", "\n").Trim();
            var head = new List<string>();
            if (!string.IsNullOrWhiteSpace(category) && category != Categories[0]) head.Add("[" + category.Trim() + "]");
            string s = (head.Count > 0 ? string.Join(" ", head.ToArray()) + " " : "") + t;
            if (!string.IsNullOrWhiteSpace(contact)) s += "\nContact: " + contact.Trim();
            return s.Length > TextCap ? s.Substring(0, TextCap) : s;
        }

        // In-game Scrub(): any path part after \Users\ or /home/, the profile path, user and PC names, 17-digit Steam ids.
        public static string Scrub(string s) {
            if (string.IsNullOrEmpty(s)) return "";
            s = Regex.Replace(s, @"(?i)([\\/](?:users|home)[\\/])[^\\/""'<>|\r\n\t]+", "$1<user>");
            string profile = Environment.GetEnvironmentVariable("USERPROFILE") ?? "";
            if (profile.Length >= 3) s = Regex.Replace(s, Regex.Escape(profile), "<user>", RegexOptions.IgnoreCase);
            string user = Environment.UserName ?? "";
            if (user.Length >= 3) s = Regex.Replace(s, Regex.Escape(user), "<user>", RegexOptions.IgnoreCase);
            string pc = Environment.MachineName ?? "";
            if (pc.Length >= 3) s = Regex.Replace(s, Regex.Escape(pc), "<pc>", RegexOptions.IgnoreCase);
            s = Regex.Replace(s, @"(?<!\d)7656119\d{10}(?!\d)", "<steamid>");
            return s;
        }

        static string Tail(string path, int maxChars) {
            try {
                if (string.IsNullOrEmpty(path) || !File.Exists(path) || AtomicIo.IsLink(path)) return null;
                string raw;
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    long start = Math.Max(0, fs.Length - maxChars * 2L);
                    fs.Seek(start, SeekOrigin.Begin);
                    using (var sr = new StreamReader(fs, Encoding.UTF8)) raw = sr.ReadToEnd();
                }
                if (raw.Length > maxChars) {
                    raw = raw.Substring(raw.Length - maxChars);
                    int nl = raw.IndexOf('\n');
                    if (nl >= 0 && nl < 400) raw = raw.Substring(nl + 1);
                    raw = "...(older lines left out)\r\n" + raw;
                }
                return raw;
            } catch (Exception ex) { return "(read failed: " + ex.Message + ")"; }
        }

        public static string BuildSnapshot(string root, Library library, KeybindStore keybinds, CrashRecord crash, string category) {
            var sb = new StringBuilder();
            sb.AppendLine("Nioh 3 Mod Forge report");
            sb.AppendLine("Mod Forge: " + UpdateChecker.ForgeAppVersion + "   category: " + (category ?? Categories[0]));
            sb.AppendLine("OS: " + Environment.OSVersion + " (" + Environment.ProcessorCount + " logical CPUs)");
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) {
                sb.AppendLine("Game folder: not chosen yet");
            } else {
                try {
                    string exe = Path.Combine(root, "Nioh3.exe");
                    if (File.Exists(exe)) sb.AppendLine("Nioh3.exe: " + (System.Diagnostics.FileVersionInfo.GetVersionInfo(exe).FileVersion ?? "?")
                        + ", " + new FileInfo(exe).LastWriteTimeUtc.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture));
                } catch { }
                sb.AppendLine("Vanilla mode: " + (VanillaLaunch.IsVanillaMode(root) ? "ON" : "off"));
            }
            if (crash != null) {
                sb.AppendLine();
                sb.AppendLine("-- Mod Forge crash (" + crash.TimestampUtc + " UTC, tab " + (crash.ActiveTab ?? "?") + ") --");
                sb.AppendLine(crash.ExceptionType + ": " + crash.Message);
                sb.AppendLine(crash.StackTrace ?? "");
            }
            if (library != null && !string.IsNullOrEmpty(root)) {
                sb.AppendLine();
                sb.AppendLine("-- health + mods --");
                try { sb.AppendLine(DiagnosticsBundle.BuildIssueMarkdown(root, library, keybinds, null)); } catch (Exception ex) { sb.AppendLine("(health check failed: " + ex.Message + ")"); }
                sb.AppendLine("-- installed mods --");
                try { foreach (var m in library.Read()) sb.AppendLine("  [" + (m.Enabled ? "ON " : "OFF") + "] " + m.Name + (m.Conflict ? " (CONFLICT)" : "")); } catch { }
                try {
                    var skins = RdbSkins.ReadAll(root);
                    if (skins.Count > 0) {
                        sb.AppendLine("-- outfits --");
                        foreach (var sk in RdbSkins.BakeOrder(skins)) {
                            sb.AppendLine("  [" + (sk.Enabled ? "ON " : "OFF") + "] " + sk.DisplayName + " (" + sk.Kind + ", " + sk.AssetCount + " assets, masks " + sk.BodyPartMasks.Count
                                + (sk.Features.Count > 0 ? ", options " + string.Join("; ", sk.Features.Select(f => f.Name + "=" + (string.IsNullOrEmpty(f.Choice) ? "none" : f.Choice)).ToArray()) : "") + ") "
                                + ArmorIndex.Summary(sk.AssetHashes));
                        }
                        var ms = RdbSkins.LastMaskSync;
                        if (ms != null) sb.AppendLine("  body masks: " + (ms.LayerActive ? ms.RowsChanged + " row(s)" : "no layer") + (ms.Notes.Count > 0 ? "; " + string.Join("; ", ms.Notes.ToArray()) : ""));
                        sb.AppendLine("  mask layer 31 present: " + BodyPartMasks.LayerPresent(root) + ", paused copy: " + File.Exists(Path.Combine(root, "archive", "lfm_order_31.bin.stale")));
                    }
                } catch { }
            }
            if (!string.IsNullOrEmpty(root) && Directory.Exists(root)) {
                string ini = EngineFixIni(root);
                var files = new List<Tuple<string, int>> {
                    Tuple.Create(Path.Combine(root, ActivityLog.LogFileName), 12000),
                    Tuple.Create(Path.Combine(root, "Nioh3Engine.log"), 24000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix.log"), 40000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix-report-latest.txt"), 30000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix-crash-latest.txt"), 18000),
                    Tuple.Create(Path.Combine(root, CrashGuard.GameCrashLogFile), 12000),
                };
                if (ini != null) {
                    string d = Path.GetDirectoryName(ini);
                    if (!string.Equals(d.TrimEnd('\\'), root.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) {
                        files.Add(Tuple.Create(Path.Combine(d, "Nioh3EngineFix.log"), 40000));
                        files.Add(Tuple.Create(Path.Combine(d, "Nioh3EngineFix-report-latest.txt"), 30000));
                    }
                }
                foreach (var f in files) {
                    string t = Tail(f.Item1, f.Item2);
                    if (t == null) continue;
                    sb.AppendLine();
                    sb.AppendLine("-- " + RelTo(root, f.Item1) + " (last part) --");
                    sb.AppendLine(t);
                }
                if (ini != null) {
                    try {
                        sb.AppendLine();
                        sb.AppendLine("-- mod settings (" + RelTo(root, ini) + ", active keys) --");
                        foreach (string l in File.ReadAllLines(ini)) {
                            string t = l.Trim();
                            if (t.Length == 0 || t.StartsWith(";") || t.StartsWith("#")) continue;
                            if (Regex.IsMatch(t, @"(?i)^(InstallId|ReportBypass|CrashBypass)\s*=")) continue;   // never echo the id / secrets
                            sb.AppendLine(t);
                        }
                    } catch { }
                }
            }
            string snap = Scrub(sb.ToString());
            if (Encoding.UTF8.GetByteCount(snap) > SnapshotCap) {
                while (Encoding.UTF8.GetByteCount(snap) > SnapshotCap - 64) snap = snap.Substring(0, snap.Length * 9 / 10);
                snap += "\n...(cut to fit 220 KB)";
            }
            return snap;
        }

        static string RelTo(string root, string p) {
            string r = root.TrimEnd('\\') + "\\";
            return p.StartsWith(r, StringComparison.OrdinalIgnoreCase) ? p.Substring(r.Length) : Path.GetFileName(p);
        }

        public static string BuildBody(string id, string text, string snapshot) {
            var d = new Dictionary<string, object> {
                { "kind", "player" }, { "id", id }, { "ver", UpdateChecker.ForgeAppVersion }, { "via", Via },
                { "t", DateTime.Now.ToString("yyyy-MM-dd'T'HH:mm:ss", CultureInfo.InvariantCulture) },
                { "player_text", text }, { "snapshot", snapshot },
                { "event_count", 0 }, { "events", new object[0] }, { "input_count", 0 }, { "input", new object[0] }
            };
            var ser = new JavaScriptSerializer { MaxJsonLength = 4 * 1024 * 1024 };
            string json = ser.Serialize(d);
            while (Encoding.UTF8.GetByteCount(json) > BodyCap && snapshot.Length > 1000) {
                snapshot = snapshot.Substring(0, snapshot.Length * 8 / 10) + "\n...(cut to fit 256 KB)";
                d["snapshot"] = snapshot;
                json = ser.Serialize(d);
            }
            return json;
        }

        // Nioh3Reports\report-<stamp>.json next to the EngineFix ini (where the game keeps its copies).
        public static string SaveLocalCopy(string root, string body) {
            try {
                if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
                string ini = EngineFixIni(root);
                string baseDir = ini != null ? Path.GetDirectoryName(ini) : root;
                string dir = Path.Combine(baseDir, "Nioh3Reports");
                if (Directory.Exists(dir) && AtomicIo.IsLink(dir)) return null;
                Directory.CreateDirectory(dir);
                string path = Path.Combine(dir, "report-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "-modforge.json");
                AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(body), "Report copy path is a link.");
                return RelTo(root, path);
            } catch { return null; }
        }

        public static Result Post(string url, string bypass, string installId, string body) {
            var r = new Result { Body = body };
            Uri u;
            if (!Uri.TryCreate(url, UriKind.Absolute, out u) || (u.Scheme != "https" && u.Scheme != "http")) { r.Code = -2; return r; }
            if (Encoding.UTF8.GetByteCount(body) > BodyCap) { r.Code = -3; return r; }
            string reply = "";
            try {
                ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // TLS 1.2
                var req = (HttpWebRequest)WebRequest.Create(u);
                req.Method = "POST";
                req.ContentType = "application/json";
                req.UserAgent = "Nioh3ModForge/report";
                req.ServicePoint.Expect100Continue = false;
                req.KeepAlive = false;
                req.Headers["X-Nioh3-Install"] = installId ?? "";
                if (!string.IsNullOrEmpty(bypass)) req.Headers["x-vercel-protection-bypass"] = bypass;
                req.Timeout = 20000;
                req.ReadWriteTimeout = 20000;
                byte[] bytes = new UTF8Encoding(false).GetBytes(body);
                req.ContentLength = bytes.Length;
                using (var s = req.GetRequestStream()) s.Write(bytes, 0, bytes.Length);
                using (var resp = (HttpWebResponse)req.GetResponse()) {
                    r.Code = (int)resp.StatusCode;
                    using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd();
                }
            } catch (WebException wex) {
                var resp = wex.Response as HttpWebResponse;
                if (resp == null) { r.Code = -1; return r; }
                r.Code = (int)resp.StatusCode;
                try { using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd(); } catch { }
            } catch { r.Code = -1; return r; }
            try {
                var obj = new JavaScriptSerializer().DeserializeObject(reply) as Dictionary<string, object>;
                if (obj != null) {
                    if (obj.ContainsKey("ref")) r.Ref = Convert.ToString(obj["ref"], CultureInfo.InvariantCulture) ?? "";
                    if (obj.ContainsKey("error")) r.Error = Convert.ToString(obj["error"], CultureInfo.InvariantCulture) ?? "";
                }
            } catch { }
            r.Ok = r.Code >= 200 && r.Code < 300;
            return r;
        }

        // The whole flow (call off the UI thread). share = the player ticked "attach logs" (in-game: Share data).
        public static Result Send(string root, Library library, KeybindStore keybinds, string category, string text, string contact, CrashRecord crash, bool share) {
            if (string.IsNullOrWhiteSpace(text)) return new Result { Status = "Type what went wrong first." };
            if (!share) return new Result { Status = "Not sent: tick 'Attach logs and diagnostics' first (needed to send, like 'Share data' in the game menu)." };
            var cfg = ReadConfig(root);
            string id = EnsureInstallId(root, cfg);
            string body = BuildBody(id, Scrub(ComposeText(category, text, contact)), BuildSnapshot(root, library, keybinds, crash, category));
            string copy = SaveLocalCopy(root, body);
            var r = Post(cfg.Url, cfg.Bypass, id, body);
            r.LocalCopy = copy;
            if (r.Ok) {
                r.Status = "Sent. Thank you!" + (r.Ref.Length > 0 ? " Reference " + r.Ref : "") + (copy != null || string.IsNullOrEmpty(root) ? "" : " (local copy failed)");
            } else {
                string why = r.Code == -1 ? "no connection to the report site" : r.Code == -2 ? "bad [Report] ReportUrl" : r.Code == -3 ? "report too large"
                    : r.Code == 429 ? "too many reports, try again in a few minutes"
                    : "site answered " + r.Code + (r.Error.Length > 0 ? ": " + r.Error : "");
                r.Status = "Not sent: " + why + ". " + (copy != null ? "Saved a copy: " + copy : "Copy not saved");
            }
            try { ActivityLog.Record(root, "REPORT_SEND", "http=" + r.Code + " ref=" + r.Ref + " bytes=" + Encoding.UTF8.GetByteCount(body) + (copy != null ? " copy=" + copy : "")); } catch { }
            return r;
        }
    }
}
