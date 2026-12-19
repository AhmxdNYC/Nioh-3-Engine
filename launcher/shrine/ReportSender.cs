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
            public string BundleCopy;  // game-folder-relative path of the local zip, or null
            public bool BundleSent;
            public string AttachUrl, AttachToken;
            public int AttachPartBytes = 3000000;
            public long AttachMaxBytes = 10L * 1024 * 1024;
            public long BundleBytes;
            public string BundleError = "";
        }

        // How the report was filed (Source line + REPORT_OPEN / REPORT_SEND detail).
        public sealed class Origin {
            public string Window = "Report a problem window";
            public string Button = "";
            public string Settings;    // settings path (Mod Forge state dir); null = default
            public override string ToString() { return Window + (string.IsNullOrEmpty(Button) ? "" : " (" + Button + ")"); }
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
        public static string Scrub(string s) { return ForgeScrub.Text(s); }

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
            return BuildSnapshot(root, library, keybinds, crash, category, null, null);
        }

        public static string BuildSnapshot(string root, Library library, KeybindStore keybinds, CrashRecord crash, string category, Origin origin, string preview) {
            origin = origin ?? new Origin();
            var sb = new StringBuilder();
            sb.AppendLine("Nioh 3 Mod Forge report");
            sb.AppendLine("Mod Forge: " + UpdateChecker.ForgeAppVersion + "   category: " + (category ?? Categories[0]));
            sb.AppendLine("Source: Mod Forge Windows - " + origin);
            sb.AppendLine("OS: " + Environment.OSVersion + " (" + (Environment.Is64BitOperatingSystem ? "64-bit" : "32-bit") + ", " + Environment.ProcessorCount + " logical CPUs, .NET " + Environment.Version + ")"
                + (Environment.GetEnvironmentVariable("WINEPREFIX") != null ? " under Wine" : ""));
            sb.AppendLine("Local time: " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture) + " (UTC " + DateTime.UtcNow.ToString("HH:mm", CultureInfo.InvariantCulture) + ")");
            List<Mod> mods = null;
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) {
                sb.AppendLine("Game folder: not chosen yet");
            } else {
                sb.AppendLine("Game folder: " + root);
                sb.AppendLine("Game build: Nioh3.exe " + GameFacts.Build(root));
                sb.AppendLine("Folder layout: " + GameFacts.Layout(root));
                sb.AppendLine("Vanilla mode: " + (VanillaLaunch.IsVanillaMode(root) ? "ON" : "off"));
            }
            if (!string.IsNullOrEmpty(preview)) {
                sb.AppendLine();
                sb.AppendLine("-- included (what the player saw before sending) --");
                sb.AppendLine(preview);
            }
            try {
                var ls = LaunchTracker.Load(origin.Settings);
                sb.AppendLine();
                sb.AppendLine("-- last launch --");
                if (ls == null) sb.AppendLine("(no launch from Mod Forge recorded yet)");
                else {
                    if (!string.IsNullOrEmpty(root)) LaunchTracker.Evaluate(root, ls, DateTime.UtcNow);
                    sb.AppendLine(ls.Summary);
                    foreach (string d in ls.Details) sb.AppendLine(d);
                }
            } catch (Exception ex) { sb.AppendLine("(last launch failed: " + ex.Message + ")"); }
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
                try {
                    mods = library.Read();
                    foreach (var m in mods) {
                        string v = m.IsSkin || m.IsFeature ? "" : GameFacts.ModVersion(root, m);
                        sb.AppendLine("  [" + (m.Enabled ? "ON " : "OFF") + "] " + m.Name + (v.Length > 0 ? "  " + v : "") + (m.Conflict ? " (CONFLICT" + (string.IsNullOrEmpty(m.ClashWith) ? "" : " with " + m.ClashWith) + ")" : ""));
                    }
                } catch (Exception ex) { sb.AppendLine("(mod list failed: " + ex.Message + ")"); }
                try {
                    sb.AppendLine("-- clash / loader state --");
                    var comp = ModCompat.InspectAll(root, mods ?? new List<Mod>());
                    sb.AppendLine("  ASI loaders: " + (comp.AllUalLoaders.Count > 0 ? string.Join(", ", comp.AllUalLoaders.ToArray()) : "none")
                        + (string.IsNullOrEmpty(comp.PrimaryLoader) ? "" : "; primary " + comp.PrimaryLoader)
                        + (comp.DuplicateLoaders.Count > 0 ? "; DUPLICATES " + string.Join(", ", comp.DuplicateLoaders.ToArray()) : ""));
                    var clashes = ClashReport.Read(root);
                    sb.AppendLine("  clashes: " + (clashes.Count == 0 ? "none" : ""));
                    foreach (var c in clashes) sb.AppendLine("    " + c.Left + " <-> " + c.Right + ": " + c.Why);
                    foreach (var o in comp.EnabledOutdated) sb.AppendLine("  outdated: " + o.ModName + " - " + o.ShortReason);
                    foreach (var o in comp.EnabledPrePatch) sb.AppendLine("  built before the game patch: " + o.ModName + " - " + o.ShortReason);
                    foreach (string n in new[] { "dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll" }) {
                        string off = Path.Combine(root, n + ".shrine-off");
                        if (File.Exists(off)) sb.AppendLine("  parked loader: " + n + ".shrine-off");
                    }
                } catch (Exception ex) { sb.AppendLine("(clash check failed: " + ex.Message + ")"); }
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
            try {
                var imports = ActivityLog.ReadMatching(root, l => Regex.IsMatch(l, @"\[(DROP|IMPORT_[A-Z]+|MOD_IMPORT|SKIN_IMPORT|OVERLAY_IMPORT)\]"), 40);
                sb.AppendLine();
                sb.AppendLine("-- last import attempts (UTC) --");
                if (imports.Count == 0) sb.AppendLine("(none recorded)");
                foreach (string l in imports) sb.AppendLine(l);
            } catch { }
            try {
                string cd = Path.Combine(CrashGuard.StateDir(origin.Settings), "crashes");
                var cl = Directory.Exists(cd) && !AtomicIo.IsLink(cd) ? Directory.GetFiles(cd, "shrine-crash-*.log").OrderByDescending(x => x, StringComparer.OrdinalIgnoreCase).ToList() : new List<string>();
                sb.AppendLine();
                sb.AppendLine("-- Mod Forge crash logs (" + cl.Count + " in %LOCALAPPDATA%\\Nioh3Shrine\\crashes, newest 3) --");
                foreach (string f in cl.Take(3)) {
                    sb.AppendLine("[" + Path.GetFileName(f) + "]");
                    sb.AppendLine(Tail(f, 4000));
                }
            } catch { }
            if (!string.IsNullOrEmpty(root) && Directory.Exists(root)) {
                string ini = EngineFixIni(root);
                var files = new List<Tuple<string, int>> {
                    Tuple.Create(Path.Combine(root, ActivityLog.LogFileName), 16000),
                    Tuple.Create(Path.Combine(root, "Nioh3Engine.log"), 24000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix.log"), 40000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix-prev.log"), 20000),  // #292: the session before (hang + Alt+F4 kept)
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix-report-latest.txt"), 30000),
                    Tuple.Create(Path.Combine(root, "Nioh3EngineFix-crash-latest.txt"), 18000),
                    Tuple.Create(Path.Combine(root, CrashGuard.GameCrashLogFile), 12000),
                };
                if (ini != null) {
                    string d = Path.GetDirectoryName(ini);
                    if (!string.Equals(d.TrimEnd('\\'), root.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) {
                        files.Add(Tuple.Create(Path.Combine(d, "Nioh3EngineFix.log"), 40000));
                        files.Add(Tuple.Create(Path.Combine(d, "Nioh3EngineFix-prev.log"), 20000));  // #292
                        files.Add(Tuple.Create(Path.Combine(d, "Nioh3EngineFix-report-latest.txt"), 30000));
                    }
                }
                foreach (var f in files) {
                    string t = Tail(f.Item1, f.Item2);
                    if (t == null) continue;
                    sb.AppendLine();
                    sb.AppendLine("-- " + RelTo(root, f.Item1) + (f.Item1.EndsWith(ActivityLog.LogFileName, StringComparison.OrdinalIgnoreCase) ? " (Mod Forge activity, UTC," : " (") + " last part) --");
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

        // One HTTP POST. Returns the status (-1 = no connection) and the reply text.
        static int Http(Uri u, string contentType, Dictionary<string, string> headers, byte[] bytes, out string reply) {
            reply = "";
            try {
                ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // TLS 1.2
                var req = (HttpWebRequest)WebRequest.Create(u);
                req.Method = "POST";
                req.ContentType = contentType;
                req.UserAgent = "Nioh3ModForge/report";
                req.ServicePoint.Expect100Continue = false;
                req.KeepAlive = false;
                foreach (var kv in headers) req.Headers[kv.Key] = kv.Value;
                req.Timeout = 60000;
                req.ReadWriteTimeout = 60000;
                req.ContentLength = bytes.Length;
                using (var s = req.GetRequestStream()) s.Write(bytes, 0, bytes.Length);
                using (var resp = (HttpWebResponse)req.GetResponse()) {
                    int code = (int)resp.StatusCode;
                    using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd();
                    return code;
                }
            } catch (WebException wex) {
                var resp = wex.Response as HttpWebResponse;
                if (resp == null) return -1;
                try { using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd(); } catch { }
                return (int)resp.StatusCode;
            } catch { return -1; }
        }

        public static Result Post(string url, string bypass, string installId, string body) {
            var r = new Result { Body = body };
            Uri u;
            if (!Uri.TryCreate(url, UriKind.Absolute, out u) || (u.Scheme != "https" && u.Scheme != "http")) { r.Code = -2; return r; }
            if (Encoding.UTF8.GetByteCount(body) > BodyCap) { r.Code = -3; return r; }
            var h = new Dictionary<string, string> { { "X-Nioh3-Install", installId ?? "" } };
            if (!string.IsNullOrEmpty(bypass)) h["x-vercel-protection-bypass"] = bypass;
            string reply;
            r.Code = Http(u, "application/json", h, new UTF8Encoding(false).GetBytes(body), out reply);
            if (r.Code == -1) return r;
            try {
                var obj = new JavaScriptSerializer().DeserializeObject(reply) as Dictionary<string, object>;
                if (obj != null) {
                    if (obj.ContainsKey("ref")) r.Ref = Convert.ToString(obj["ref"], CultureInfo.InvariantCulture) ?? "";
                    if (obj.ContainsKey("error")) r.Error = Convert.ToString(obj["error"], CultureInfo.InvariantCulture) ?? "";
                    var at = obj.ContainsKey("attach") ? obj["attach"] as Dictionary<string, object> : null;
                    if (at != null) {
                        Func<string, string> g = k => at.ContainsKey(k) && at[k] != null ? Convert.ToString(at[k], CultureInfo.InvariantCulture) : "";
                        Uri au;
                        if (g("url").Length > 0 && Uri.TryCreate(u, g("url"), out au) && (au.Scheme == "https" || au.Scheme == "http") && au.Host == u.Host) r.AttachUrl = au.ToString();
                        r.AttachToken = g("token");
                        long pb, mb;
                        if (long.TryParse(g("part_bytes"), NumberStyles.Integer, CultureInfo.InvariantCulture, out pb) && pb >= 64 * 1024) r.AttachPartBytes = (int)Math.Min(pb, 4L * 1024 * 1024);
                        if (long.TryParse(g("max_bytes"), NumberStyles.Integer, CultureInfo.InvariantCulture, out mb) && mb > 0) r.AttachMaxBytes = mb;
                    }
                }
            } catch { }
            r.Ok = r.Code >= 200 && r.Code < 300;
            return r;
        }

        // Upload the zip in parts to the site's /api/report-attach (spec: D:\uo-scratch\forgerep\SPEC.txt E). Returns "" or why not.
        public static string UploadBundle(Result r, string bypass, string installId, byte[] zip) {
            if (string.IsNullOrEmpty(r.AttachUrl) || string.IsNullOrEmpty(r.AttachToken)) return "the report site does not take attachments yet";
            if (zip.LongLength > r.AttachMaxBytes) return "bundle is larger than the site allows";
            string sha;
            using (var h = System.Security.Cryptography.SHA256.Create()) sha = BitConverter.ToString(h.ComputeHash(zip)).Replace("-", "").ToLowerInvariant();
            int part = Math.Max(64 * 1024, r.AttachPartBytes);
            int n = (int)Math.Max(1, (zip.LongLength + part - 1) / part);
            for (int i = 0; i < n; i++) {
                int off = i * part, len = (int)Math.Min(part, zip.LongLength - off);
                var chunk = new byte[len];
                Buffer.BlockCopy(zip, off, chunk, 0, len);
                var hd = new Dictionary<string, string> {
                    { "X-Nioh3-Install", installId ?? "" }, { "X-Attach-Token", r.AttachToken }, { "X-Attach-Part", (i + 1) + "/" + n }, { "X-Attach-Sha256", sha }
                };
                if (!string.IsNullOrEmpty(bypass)) hd["x-vercel-protection-bypass"] = bypass;
                string reply = "";
                int code = -1;
                for (int tries = 0; tries < 2 && (code < 200 || code >= 300); tries++) code = Http(new Uri(r.AttachUrl), "application/zip", hd, chunk, out reply);
                if (code < 200 || code >= 300) {
                    string err = "";
                    try { var o = new JavaScriptSerializer().DeserializeObject(reply) as Dictionary<string, object>; if (o != null && o.ContainsKey("error")) err = ": " + o["error"]; } catch { }
                    return code == -1 ? "no connection while uploading part " + (i + 1) + "/" + n : "site answered " + code + err + " on part " + (i + 1) + "/" + n;
                }
            }
            return "";
        }

        // Nioh3Reports\report-<stamp>-modforge.zip beside the json copy.
        public static string SaveBundleCopy(string root, string jsonCopy, byte[] zip) {
            try {
                if (string.IsNullOrEmpty(root) || !Directory.Exists(root) || zip == null) return null;
                string ini = EngineFixIni(root);
                string dir = Path.Combine(ini != null ? Path.GetDirectoryName(ini) : root, "Nioh3Reports");
                if (Directory.Exists(dir) && AtomicIo.IsLink(dir)) return null;
                Directory.CreateDirectory(dir);
                string name = jsonCopy != null ? Path.GetFileNameWithoutExtension(jsonCopy) + ".zip" : "report-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "-modforge.zip";
                string path = Path.Combine(dir, name);
                AtomicIo.WriteBytesAtomic(root, path, zip, "Report bundle path is a link.");
                // keep the newest 5 bundles only (they can be MBs each)
                foreach (string old in Directory.GetFiles(dir, "report-*-modforge.zip").OrderByDescending(x => x, StringComparer.OrdinalIgnoreCase).Skip(5)) {
                    try { if (!AtomicIo.IsLink(old)) File.Delete(old); } catch { }
                }
                return RelTo(root, path);
            } catch { return null; }
        }

        static string SizeText(long bytes) {
            return bytes >= 1024 * 1024 ? (bytes / (1024.0 * 1024.0)).ToString("0.0", CultureInfo.InvariantCulture) + " MB" : Math.Max(1, bytes / 1024) + " KB";
        }

        // What the Report window shows before Send (also built again at send time).
        public static ReportBundle Prepare(string root, Library library, KeybindStore keybinds, CrashRecord crash, string category, Origin origin) {
            origin = origin ?? new Origin();
            int modCount = 0;
            try { if (library != null) modCount = library.Read().Count; } catch { }
            string snap = BuildSnapshot(root, library, keybinds, crash, category, origin, null);
            return ReportBundleBuilder.Build(root, origin.Settings, snap, modCount);
        }

        // The whole flow (call off the UI thread). share = the player ticked "attach logs" (in-game: Share data).
        public static Result Send(string root, Library library, KeybindStore keybinds, string category, string text, string contact, CrashRecord crash, bool share) {
            return Send(root, library, keybinds, category, text, contact, crash, share, null, null);
        }

        public static Result Send(string root, Library library, KeybindStore keybinds, string category, string text, string contact, CrashRecord crash, bool share, Origin origin, string preview) {
            if (string.IsNullOrWhiteSpace(text)) return new Result { Status = "Type what went wrong first." };
            if (!share) return new Result { Status = "Not sent: tick 'Attach logs and diagnostics' first (needed to send, like 'Share data' in the game menu)." };
            origin = origin ?? new Origin();
            var cfg = ReadConfig(root);
            string id = EnsureInstallId(root, cfg);
            // logged before the snapshot is built, so the report itself shows how it was filed
            try { ActivityLog.Record(root, "REPORT_SEND_START", origin + "; category " + (category ?? Categories[0]) + "; text " + (text ?? "").Trim().Length + " chars"); } catch { }
            string snap = BuildSnapshot(root, library, keybinds, crash, category, origin, preview);
            string body = BuildBody(id, Scrub(ComposeText(category, text, contact)), snap);
            string copy = SaveLocalCopy(root, body);
            var r = Post(cfg.Url, cfg.Bypass, id, body);
            r.LocalCopy = copy;
            ReportBundle bundle = null;
            try {
                int modCount = 0;
                try { if (library != null) modCount = library.Read().Count; } catch { }
                bundle = ReportBundleBuilder.Build(root, origin.Settings, snap, modCount);
                r.BundleBytes = bundle.Zip.LongLength;
            } catch (Exception ex) { r.BundleError = "bundle failed: " + ex.Message; }
            if (r.Ok) {
                if (bundle != null) {
                    r.BundleError = UploadBundle(r, cfg.Bypass, id, bundle.Zip);
                    r.BundleSent = r.BundleError.Length == 0;
                }
                if (bundle != null && !r.BundleSent) r.BundleCopy = SaveBundleCopy(root, copy, bundle.Zip);
                r.Status = "Sent. Thank you!" + (r.Ref.Length > 0 ? " Reference " + r.Ref : "")
                    + (r.BundleSent ? " (+ logs bundle " + SizeText(r.BundleBytes) + ")"
                        : r.BundleCopy != null ? " (logs bundle saved locally: " + r.BundleCopy + "; " + r.BundleError + ")"
                        : r.BundleError.Length > 0 ? " (logs bundle not sent: " + r.BundleError + ")" : "")
                    + (copy != null || string.IsNullOrEmpty(root) ? "" : " (local copy failed)");
            } else {
                if (bundle != null) r.BundleCopy = SaveBundleCopy(root, copy, bundle.Zip);
                string why = r.Code == -1 ? "no connection to the report site" : r.Code == -2 ? "bad [Report] ReportUrl" : r.Code == -3 ? "report too large"
                    : r.Code == 429 ? "too many reports, try again in a few minutes"
                    : "site answered " + r.Code + (r.Error.Length > 0 ? ": " + r.Error : "");
                r.Status = "Not sent: " + why + ". " + (copy != null ? "Saved a copy: " + copy : "Copy not saved") + (r.BundleCopy != null ? " (+ logs bundle " + r.BundleCopy + ")" : "");
            }
            try {
                ActivityLog.Record(root, "REPORT_SEND", "http=" + r.Code + " ref=" + r.Ref + " bytes=" + Encoding.UTF8.GetByteCount(body) + (copy != null ? " copy=" + copy : "")
                    + " bundle=" + SizeText(r.BundleBytes) + (r.BundleSent ? " uploaded" : r.BundleCopy != null ? " kept " + r.BundleCopy : "") + (r.BundleError.Length > 0 ? " (" + r.BundleError + ")" : "")
                    + " from " + origin);
            } catch { }
            return r;
        }
    }
}
