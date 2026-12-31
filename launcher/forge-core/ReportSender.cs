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
    // Mod Forge "Report" = the in-game Report box (mod/tools/reports/src/reportsend.cpp): same JSON body
    // (kind=player, id, ver, via, t, player_text, snapshot, events, input), same endpoint ([Report] ReportUrl, else
    // [Report] Url + /api/report), same X-Nioh3-Install / bypass headers, same local copy (Nioh3Reports\report-*.json)
    // and the same status lines, so reports land in the same inbox. via = "modforge", on Linux "modforge-linux" (tools/triage/schema.md).
    public static class ReportSender {
        public const string DefaultBase = "https://nioh3-mod-feedback.vercel.app";
        public static string Via { get { return ForgePath.Windows ? "modforge" : "modforge-linux"; } }
        public const int TextCap = 1000;               // site player_text limit (in-game kTextCap)
        public const int SnapshotCap = 220 * 1024;     // site MAX_SNAPSHOT
        public const int BodyCap = 256 * 1024;         // site body limit
        public static readonly string[] Categories = {
            "Something else", "Bug", "Game crash or freeze", "A mod is not working", "Outfit / skin mod", "Performance / FPS", "Feature idea", "Mod Forge app"
        };

        public sealed class Config {
            public string Url;
            public string Bypass = "";
            public string IniPath;     // the Reports tool's ini (ReportsIni), may be null
            public string InstallId;   // 32 lowercase hex, or null until EnsureInstallId
        }

        public sealed class Result {
            public bool Ok;
            public int Code;           // HTTP status, -1 no HTTP answer (NetReason says why), -2 bad URL, -3 too large, 0 not attempted
            public string NetReason = ""; // Code -1: why, in plain words ("secure connection failed (...)")
            public string NetDetail = ""; // Code -1: WebExceptionStatus + inner exception type/message (activity log)
            public string AttachNetDetail = "";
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

        internal static string SourceLine(bool windows, Origin origin) { return "Source: Mod Forge " + (windows ? "Windows" : "Linux") + " - " + origin; }

        // A folder without the name of the player in it.
        internal static string Short(string dir) {
            return ForgePath.Windows ? Short(dir, Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "%LOCALAPPDATA%") : Short(dir, Environment.GetEnvironmentVariable("HOME"), "$HOME");
        }
        internal static string Short(string dir, string home, string name) {
            home = (home ?? "").TrimEnd('/', '\\');
            return home.Length > 0 && dir.Length > home.Length && ForgePath.Same(dir.Substring(0, home.Length), home) && (dir[home.Length] == '/' || dir[home.Length] == '\\') ? name + dir.Substring(home.Length) : dir;
        }

        public static string EngineFixIni(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string l2 = EngineLayout.At(root, ForgeNames.Main.Dir, ForgeNames.Main.Stem + ".ini");
            if (File.Exists(l2) && !AtomicIo.IsLink(l2)) return l2;
            string l1 = EngineLayout.At(root, ForgeNames.Main.Stem + ".ini");
            return File.Exists(l1) && !AtomicIo.IsLink(l1) ? l1 : null;
        }

        // The game's Reports tool owns Share data, the site address and the install id. Null without it: the defaults, and nothing is stored.
        public static string ReportsIni(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string p = EngineLayout.At(root, ForgeNames.Reports.Dir, ForgeNames.Reports.Stem + ".ini");
            return File.Exists(p) && !AtomicIo.IsLink(p) ? p : null;
        }

        public static Config ReadConfig(string root) {
            var c = new Config { IniPath = ReportsIni(root) };
            string url = "", baseUrl = DefaultBase;
            if (c.IniPath != null) {
                try {
                    var ini = IniFile.Read(c.IniPath);
                    Func<string, string> get = what => {  // the first of its keys that has a value
                        foreach (string[] k in SettingsCatalog.Uses(what)) {
                            Dictionary<string, string> section;
                            string v;
                            if (ini.TryGetValue(k[0], out section) && section.TryGetValue(k[1], out v) && !string.IsNullOrWhiteSpace(v)) return v.Trim();
                        }
                        return "";
                    };
                    url = get("reportUrl");
                    if (get("reportSite").Length > 0) baseUrl = get("reportSite");
                    c.Bypass = get("reportBypass");
                    string id = get("installId").ToLowerInvariant();
                    if (Regex.IsMatch(id, "^[0-9a-f]{32}$")) c.InstallId = id;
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
                string[] at = SettingsCatalog.Uses("installId")[0];
                try { IniFile.WriteAtomic(root, c.IniPath, new[] { new IniEdit { Section = at[0], Key = at[1], Value = c.InstallId } }); } catch { }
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
            ForgeScrub.Game = root ?? "";
            origin = origin ?? new Origin();
            var sb = new StringBuilder();
            sb.Line("Nioh 3 Mod Forge report");
            sb.Line("Mod Forge: " + UpdateChecker.ForgeAppVersion + "   category: " + (category ?? Categories[0]));
            sb.Line(SourceLine(ForgePath.Windows, origin));
            sb.Line("OS: " + GameFacts.Os(root) + " (" + (Environment.Is64BitOperatingSystem ? "64-bit" : "32-bit") + ", " + Environment.ProcessorCount + " logical CPUs, .NET " + Environment.Version + ")"
                + (Environment.GetEnvironmentVariable("WINEPREFIX") != null ? " under Wine" : ""));
            sb.Line("Local time: " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture) + " (UTC " + DateTime.UtcNow.ToString("HH:mm", CultureInfo.InvariantCulture) + ")");
            List<Mod> mods = null;
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) {
                sb.Line("Game folder: not chosen yet");
            } else {
                sb.Line("Game folder: " + root);
                sb.Line("Game build: Nioh3.exe " + GameFacts.Build(root));
                sb.Line("Folder layout: " + GameFacts.Layout(root));
                if (EngineLayout.TwoModsFolders(root)) sb.Line(EngineLayout.TwoModsText);
                sb.Line("Vanilla mode: " + (VanillaLaunch.IsVanillaMode(root) ? "ON" : "off"));
            }
            if (!string.IsNullOrEmpty(preview)) {
                sb.Line();
                sb.Line("-- included (what the player saw before sending) --");
                sb.Line(preview);
            }
            try {
                var ls = LaunchTracker.Load(origin.Settings);
                sb.Line();
                sb.Line("-- last launch --");
                if (ls == null) sb.Line("(no launch from Mod Forge recorded yet)");
                else {
                    if (!string.IsNullOrEmpty(root)) LaunchTracker.Evaluate(root, ls, DateTime.UtcNow);
                    sb.Line(ls.Summary);
                    foreach (string d in ls.Details) sb.Line(d);
                }
            } catch (Exception ex) { sb.Line("(last launch failed: " + ex.Message + ")"); }
            if (crash != null) {
                sb.Line();
                sb.Line("-- Mod Forge crash (" + crash.TimestampUtc + " UTC, tab " + (crash.ActiveTab ?? "?") + ") --");
                sb.Line(crash.ExceptionType + ": " + crash.Message);
                sb.Line(crash.StackTrace ?? "");
            }
            if (library != null && !string.IsNullOrEmpty(root)) {
                sb.Line();
                sb.Line("-- health + mods --");
                try { sb.Line(DiagnosticsBundle.BuildIssueMarkdown(root, library, keybinds, null)); } catch (Exception ex) { sb.Line("(health check failed: " + ex.Message + ")"); }
                sb.Line("-- installed mods --");
                try {
                    mods = library.Read();
                    foreach (var m in mods) {
                        string v = m.IsSkin || m.IsFeature || m.IsAudio ? "" : GameFacts.ModVersion(root, m);
                        sb.Line("  [" + (m.Enabled ? "ON " : "OFF") + "] " + m.Name + (v.Length > 0 ? "  " + v : "") + (m.Conflict ? " (CONFLICT" + (string.IsNullOrEmpty(m.ClashWith) ? "" : " with " + m.ClashWith) + ")" : ""));
                    }
                } catch (Exception ex) { sb.Line("(mod list failed: " + ex.Message + ")"); }
                try {
                    sb.Line("-- clash / loader state --");
                    var comp = ModCompat.InspectAll(root, mods ?? new List<Mod>());
                    sb.Line("  ASI loaders: " + (comp.AllUalLoaders.Count > 0 ? string.Join(", ", comp.AllUalLoaders.ToArray()) : "none")
                        + (string.IsNullOrEmpty(comp.PrimaryLoader) ? "" : "; primary " + comp.PrimaryLoader)
                        + (comp.DuplicateLoaders.Count > 0 ? "; DUPLICATES " + string.Join(", ", comp.DuplicateLoaders.ToArray()) : ""));
                    var clashes = ClashReport.Read(root);
                    sb.Line("  clashes: " + (clashes.Count == 0 ? "none" : ""));
                    foreach (var c in clashes) sb.Line("    " + c.Left + " <-> " + c.Right + ": " + c.Why);
                    foreach (var o in comp.EnabledOutdated) sb.Line("  outdated: " + o.ModName + " - " + o.ShortReason);
                    foreach (var o in comp.EnabledPrePatch) sb.Line("  built before the game patch: " + o.ModName + " - " + o.ShortReason);
                    foreach (string n in new[] { "dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll" }) {
                        string off = EngineLayout.At(root, n + ".shrine-off");
                        if (File.Exists(off)) sb.Line("  parked loader: " + n + ".shrine-off");
                    }
                } catch (Exception ex) { sb.Line("(clash check failed: " + ex.Message + ")"); }
                try {
                    var skins = RdbSkins.ReadAll(root);
                    if (skins.Count > 0) {
                        sb.Line("-- outfits --");
                        foreach (var sk in RdbSkins.BakeOrder(skins)) {
                            sb.Line("  [" + (sk.Enabled ? "ON " : "OFF") + "] " + sk.DisplayName + " (" + sk.Kind + ", " + sk.AssetCount + " assets, masks " + sk.BodyPartMasks.Count
                                + (sk.Features.Count > 0 ? ", options " + string.Join("; ", sk.Features.Select(f => f.Name + "=" + (string.IsNullOrEmpty(f.Choice) ? "none" : f.Choice)).ToArray()) : "") + ") "
                                + ArmorIndex.Summary(sk.AssetHashes));
                        }
                        string op = OutfitOverlay.Problem(root), os = OutfitOverlay.FileOf(root, OutfitOverlay.StatusName);
                        sb.Line("  overlay: " + (op.Length > 0 ? op : "no problem seen") + "; last game start: " + (File.Exists(os) ? File.ReadAllText(os, Encoding.UTF8).Trim().Replace("\r", "").Replace("\n", " | ").Replace("\t", " ") : "no status"));
                        var ms = RdbSkins.LastMaskSync;
                        if (ms != null) sb.Line("  body masks: " + (ms.LayerActive ? ms.RowsChanged + " row(s)" : "no layer") + (ms.Notes.Count > 0 ? "; " + string.Join("; ", ms.Notes.ToArray()) : ""));
                        sb.Line("  mask layer 31 present: " + BodyPartMasks.LayerPresent(root) + ", still in archive\\ (old way): " + BodyPartMasks.OldLayerPresent(root));
                    }
                } catch { }
            }
            try {
                var imports = ActivityLog.ReadMatching(root, l => Regex.IsMatch(l, @"\[(DROP|IMPORT_[A-Z]+|MOD_IMPORT|SKIN_IMPORT|OVERLAY_IMPORT)\]"), 40);
                sb.Line();
                sb.Line("-- last import attempts (UTC) --");
                if (imports.Count == 0) sb.Line("(none recorded)");
                foreach (string l in imports) sb.Line(l);
            } catch { }
            try {
                string cd = Path.Combine(CrashGuard.StateDir(origin.Settings), "crashes");
                var cl = Directory.Exists(cd) && !AtomicIo.IsLink(cd) ? ForgePath.Files(cd, "shrine-crash-*.log").OrderByDescending(x => x, StringComparer.OrdinalIgnoreCase).ToList() : new List<string>();
                sb.Line();
                sb.Line("-- Mod Forge crash logs (" + cl.Count + " in " + Short(cd) + ", newest 3) --");
                foreach (string f in cl.Take(3)) {
                    sb.Line("[" + Path.GetFileName(f) + "]");
                    sb.Line(Tail(f, 4000));
                }
            } catch { }
            if (!string.IsNullOrEmpty(root) && Directory.Exists(root)) {
                sb.Line();
                sb.Append(DiagnosticsBundle.OwnInisActive(root));  // before the logs: a report that is too long loses its end
                string ini = EngineFixIni(root);
                var files = new List<Tuple<string, int>> {
                    Tuple.Create(EngineLayout.At(root, ActivityLog.LogFileName), 16000),
                    Tuple.Create(EngineLayout.At(root, "Nioh3Engine.log"), 24000),
                    Tuple.Create(EngineLayout.At(root, ForgeNames.Main.Stem + ".log"), 40000),
                    Tuple.Create(EngineLayout.At(root, ForgeNames.Main.Stem + "-prev.log"), 20000),  // #292: the session before (hang + Alt+F4 kept)
                    Tuple.Create(EngineLayout.At(root, ForgeNames.Main.Stem + "-report-latest.txt"), 30000),
                    Tuple.Create(EngineLayout.At(root, ForgeNames.Main.Stem + "-crash-latest.txt"), 18000),
                    Tuple.Create(EngineLayout.At(root, CrashGuard.GameCrashLogFile), 12000),
                };
                if (ini != null) {
                    string d = Path.GetDirectoryName(ini);
                    if (!ForgePath.Same(d, root)) {
                        files.Add(Tuple.Create(Path.Combine(d, ForgeNames.Main.Stem + ".log"), 40000));
                        files.Add(Tuple.Create(Path.Combine(d, ForgeNames.Main.Stem + "-prev.log"), 20000));  // #292
                    }
                }
                var have = new HashSet<string>(files.Select(f => Path.GetFullPath(f.Item1)), StringComparer.OrdinalIgnoreCase);
                Action<string, int, int> add = (path, chars, lines) => {
                    string t = Tail(path, chars);
                    if (t == null) return;
                    if (lines > 0) {
                        var all = t.TrimEnd().Split('\n');
                        if (all.Length > lines) t = "...(older lines left out)\r\n" + string.Join("\n", all.Skip(all.Length - lines).ToArray());
                    }
                    sb.Line();
                    sb.Line("-- " + RelTo(root, path) + (path.EndsWith(ActivityLog.LogFileName, StringComparison.OrdinalIgnoreCase) ? " (Mod Forge activity, UTC," : " (") + " last part) --");
                    sb.Line(t);
                };
                // The newest lines of every installed module, tools included. First: a report that is too long loses its end.
                foreach (var log in Library.ModuleLogs(root)) if (have.Add(Path.GetFullPath(log.Key))) add(log.Key, 6000, log.Value);
                foreach (var f in files) add(f.Item1, f.Item2, 0);
            }
            string snap = Scrub(sb.ToString());
            if (Encoding.UTF8.GetByteCount(snap) > SnapshotCap) {
                while (Encoding.UTF8.GetByteCount(snap) > SnapshotCap - 64) snap = snap.Substring(0, snap.Length * 9 / 10);
                snap += "\r\n...(cut to fit 220 KB)";
            }
            return snap;
        }

        static string RelTo(string root, string p) {
            return EngineLayout.Rel(root, p) ?? Path.GetFileName(p);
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
                snapshot = snapshot.Substring(0, snapshot.Length * 8 / 10) + "\r\n...(cut to fit 256 KB)";
                d["snapshot"] = snapshot;
                json = ser.Serialize(d);
            }
            return json;
        }

        // Nioh3Reports\report-<stamp>.json in the engine folder (where the game keeps its copies).
        public static string SaveLocalCopy(string root, string body) {
            try {
                if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
                string dir = EngineLayout.At(root, "Nioh3Reports");
                if (Directory.Exists(dir) && AtomicIo.IsLink(dir)) return null;
                Directory.CreateDirectory(dir);
                string path = Path.Combine(dir, "report-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "-modforge.json");
                AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(body), "Report copy path is a link.");
                return RelTo(root, path);
            } catch { return null; }
        }

        // Wait before the one automatic retry of a transient failure (selftest sets 0).
        internal static int RetryDelayMs = 2000;

        // One HTTP POST with one automatic retry: after RetryDelayMs on a transient failure (timeout, connection reset or
        // dropped), at once with TLS 1.3 off on a secure-channel failure (antivirus/proxy HTTPS scanning that mangles 1.3).
        // Known: when the connection is cut after the site stored the report, the second try leaves a second copy there. Nothing in a
        // report tells the two apart ("id" is the install's). A report number, made once in Send and the same for both tries, would go in
        // the header X-Nioh3-Report in Post, beside X-Nioh3-Install: today's site ignores a header it does not know, but answers 400 to
        // an unknown field in the body (FIELDS in site/feedback-api/report_api.py). The site would need a change to use it: handle()
        // there gets no headers now, and has to look for the number and answer with the first report's ref instead of storing again.
        // Returns the status (-1 = no HTTP answer; fail = why, in plain words, + the technical detail) and the reply text.
        static int Http(Uri u, string contentType, Dictionary<string, string> headers, byte[] bytes, out string reply, out ForgeNet.Failure fail) {
            int code = HttpOnce(u, contentType, headers, bytes, out reply, out fail);
            if (code != -1) return code;
            bool tlsRetry = fail.Status == WebExceptionStatus.SecureChannelFailure && ForgeNet.Tls13On;
            if (!fail.Transient && !tlsRetry) return code;
            if (tlsRetry) ForgeNet.DisableTls13();
            else if (RetryDelayMs > 0) System.Threading.Thread.Sleep(RetryDelayMs);
            var first = fail;
            code = HttpOnce(u, contentType, headers, bytes, out reply, out fail);
            if (code == -1) fail.Detail += "; retried" + (tlsRetry ? " without TLS 1.3" : "") + " after " + first.Status;
            return code;
        }

        static int HttpOnce(Uri u, string contentType, Dictionary<string, string> headers, byte[] bytes, out string reply, out ForgeNet.Failure fail) {
            reply = "";
            fail = null;
            try {
                var req = ForgeNet.Request(u);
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
                using (var resp = ForgeNet.Answer(req)) {
                    int code = (int)resp.StatusCode;
                    using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd();
                    return code;
                }
            } catch (WebException wex) {
                var resp = wex.Response as HttpWebResponse;
                if (resp == null) { fail = ForgeNet.Describe(wex); return -1; }
                try { using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) reply = sr.ReadToEnd(); } catch { }
                return (int)resp.StatusCode;
            } catch (Exception ex) { fail = ForgeNet.Describe(ex); return -1; }
        }

        public static Result Post(string url, string bypass, string installId, string body) {
            var r = new Result { Body = body };
            Uri u;
            if (!Uri.TryCreate(url, UriKind.Absolute, out u) || (u.Scheme != "https" && u.Scheme != "http")) { r.Code = -2; return r; }
            if (Encoding.UTF8.GetByteCount(body) > BodyCap) { r.Code = -3; return r; }
            var h = new Dictionary<string, string> { { "X-Nioh3-Install", installId ?? "" } };
            if (!string.IsNullOrEmpty(bypass)) h["x-vercel-protection-bypass"] = bypass;
            string reply;
            ForgeNet.Failure fail;
            r.Code = Http(u, "application/json", h, new UTF8Encoding(false).GetBytes(body), out reply, out fail);
            if (r.Code == -1) { r.NetReason = fail.Reason; r.NetDetail = fail.Detail; return r; }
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
                ForgeNet.Failure fail = null;
                for (int tries = 0; tries < 2 && (code < 200 || code >= 300); tries++) code = Http(new Uri(r.AttachUrl), "application/zip", hd, chunk, out reply, out fail);
                if (code < 200 || code >= 300) {
                    string err = "";
                    try { var o = new JavaScriptSerializer().DeserializeObject(reply) as Dictionary<string, object>; if (o != null && o.ContainsKey("error")) err = ": " + o["error"]; } catch { }
                    if (code == -1 && fail != null) { r.AttachNetDetail = fail.Detail; return "couldn't reach the report site while uploading part " + (i + 1) + "/" + n + ": " + fail.Reason; }
                    return "site answered " + code + err + " on part " + (i + 1) + "/" + n;
                }
            }
            return "";
        }

        // Nioh3Reports\report-<stamp>-modforge.zip beside the json copy.
        public static string SaveBundleCopy(string root, string jsonCopy, byte[] zip) {
            try {
                if (string.IsNullOrEmpty(root) || !Directory.Exists(root) || zip == null) return null;
                string dir = EngineLayout.At(root, "Nioh3Reports");
                if (Directory.Exists(dir) && AtomicIo.IsLink(dir)) return null;
                Directory.CreateDirectory(dir);
                string name = jsonCopy != null ? Path.GetFileNameWithoutExtension(ForgePath.Name(jsonCopy)) + ".zip" : "report-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "-modforge.zip";
                string path = Path.Combine(dir, name);
                AtomicIo.WriteBytesAtomic(root, path, zip, "Report bundle path is a link.");
                // keep the newest 5 bundles only (they can be MBs each)
                foreach (string old in ForgePath.Files(dir, "report-*-modforge.zip").OrderByDescending(x => x, StringComparer.OrdinalIgnoreCase).Skip(5)) {
                    try { if (!AtomicIo.IsLink(old)) File.Delete(old); } catch { }
                }
                return RelTo(root, path);
            } catch { return null; }
        }

        public const int SummaryCap = 6 * 1024;
        public const string SummaryHeader = "-- report summary (REPORT_INDEX.json in the logs bundle) --";

        // The SUMMARY.md text as the first section of the report text (cut to SummaryCap). Its file:line refs point into the
        // logs bundle (report.txt there is the text without this section, so its line numbers stay right).
        public static string WithSummary(string snapshot, string summaryMd) {
            if (string.IsNullOrEmpty(summaryMd)) return snapshot;
            string sm = summaryMd.Replace("\r\n", "\n").Replace("\n", "\r\n").TrimEnd();
            if (sm.Length > SummaryCap) {
                int cut = sm.LastIndexOf("\r\n", SummaryCap, StringComparison.Ordinal);
                sm = sm.Substring(0, cut > 0 ? cut : SummaryCap) + "\r\n...(summary cut; the whole one is SUMMARY.md in the logs bundle)";
            }
            string all = SummaryHeader + "\r\n" + sm + "\r\n\r\n" + (snapshot ?? "");
            if (Encoding.UTF8.GetByteCount(all) > SnapshotCap) {  // the site's cap: the end goes (as in BuildSnapshot)
                while (Encoding.UTF8.GetByteCount(all) > SnapshotCap - 64) all = all.Substring(0, all.Length * 9 / 10);
                all += "\r\n...(cut to fit 220 KB)";
            }
            return all;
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
            return ReportBundleBuilder.Build(root, origin.Settings, snap, modCount, null, ReportBundleBuilder.MaxZipBytes, false);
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
            // The logs bundle first: its REPORT_INDEX.json / SUMMARY.md (built from the whole logs) goes on top of the report
            // text, so the issue itself opens with versions, mods, likely area and file:line refs into the zip.
            ReportBundle bundle = null;
            string bundleError = "";
            try {
                int modCount = 0;
                try { if (library != null) modCount = library.Read().Count; } catch { }
                bundle = ReportBundleBuilder.Build(root, origin.Settings, snap, modCount, text, ReportBundleBuilder.MaxZipBytes);
            } catch (Exception ex) { bundleError = "bundle failed: " + ex.Message; }
            snap = WithSummary(snap, bundle != null ? bundle.SummaryMd : null);
            string body = BuildBody(id, Scrub(ComposeText(category, text, contact)), snap);
            string copy = SaveLocalCopy(root, body);
            var r = Post(cfg.Url, cfg.Bypass, id, body);
            r.LocalCopy = copy;
            r.BundleError = bundleError;
            if (bundle != null) r.BundleBytes = bundle.Zip.LongLength;
            if (r.Ok) {
                if (bundle != null) {
                    r.BundleError = UploadBundle(r, cfg.Bypass, id, bundle.Zip);
                    r.BundleSent = r.BundleError.Length == 0;
                }
                if (bundle != null && !r.BundleSent) r.BundleCopy = SaveBundleCopy(root, copy, bundle.Zip);
                r.Status = "Sent. Thank you!" + (r.Ref.Length > 0 ? " Reference " + r.Ref : "")
                    + (r.BundleSent ? " (+ logs bundle " + SizeText(r.BundleBytes) + ")"
                        : r.BundleCopy != null ? " (logs bundle saved locally: " + ForgePath.Shown(r.BundleCopy) + "; " + r.BundleError + ")"
                        : r.BundleError.Length > 0 ? " (logs bundle not sent: " + r.BundleError + ")" : "")
                    + (copy != null || string.IsNullOrEmpty(root) ? "" : " (local copy failed)");
            } else {
                if (bundle != null) r.BundleCopy = SaveBundleCopy(root, copy, bundle.Zip);
                string why = r.Code == -1 ? "couldn't reach the report site: " + (r.NetReason.Length > 0 ? r.NetReason : "no connection") : r.Code == -2 ? "bad [" + SettingsCatalog.Uses("reportUrl")[0][0] + "] " + SettingsCatalog.Uses("reportUrl")[0][1] : r.Code == -3 ? "report too large"
                    : r.Code == 429 ? "too many reports, try again in a few minutes"
                    : "site answered " + r.Code + (r.Error.Length > 0 ? ": " + r.Error : "");
                r.Status = "Not sent: " + why + ". " + (copy != null ? "Saved a copy: " + ForgePath.Shown(copy) : "Copy not saved") + (r.BundleCopy != null ? " (+ logs bundle " + ForgePath.Shown(r.BundleCopy) + ")" : "");
            }
            try {
                ActivityLog.Record(root, "REPORT_SEND", "http=" + r.Code + " ref=" + r.Ref + " bytes=" + Encoding.UTF8.GetByteCount(body) + (copy != null ? " copy=" + copy : "")
                    + " bundle=" + SizeText(r.BundleBytes) + (r.BundleSent ? " uploaded" : r.BundleCopy != null ? " kept " + r.BundleCopy : "") + (r.BundleError.Length > 0 ? " (" + r.BundleError + ")" : "")
                    + " from " + origin
                    + (r.NetDetail.Length > 0 ? " net=" + r.NetDetail : "") + (r.AttachNetDetail.Length > 0 ? " attach_net=" + r.AttachNetDetail : "")
                    + " tls=" + ForgeNet.TlsText());
            } catch { }
            return r;
        }
    }


    // Mod Forge's HTTPS setup and network-failure wording, shared by every request it makes (report, report-attach
    // upload, emergency freeze report, update check / downloads).
    public static class ForgeNet {
        const int Tls12 = 3072, Tls13 = 12288;
        static readonly object gate = new object();
        static bool tls13Off;

        // No test may reach the real report site. Every request calls this first. In a test run (--selftest, or
        // N3_NO_REAL_SEND in the environment) only this PC may be reached, so an address that was not set or not read
        // is refused here and does not fall through to the default site. Same rule as mod/shared/send_gate.h.
        static readonly bool testRun = Environment.GetCommandLineArgs().Any(a => a.Equals("--selftest", StringComparison.OrdinalIgnoreCase))
            || Environment.GetEnvironmentVariable("N3_NO_REAL_SEND") != null;
        public static bool Allowed(Uri u) { return !testRun || (u != null && u.IsLoopback && !u.IsFile); }
        public static HttpWebRequest Request(Uri u) {
            EnsureTls();
            if (!Allowed(u)) throw new WebException("blocked", new InvalidOperationException("a test run may only reach this PC"), WebExceptionStatus.RequestCanceled, null);
            var req = (HttpWebRequest)WebRequest.Create(u);
            if (testRun) req.AllowAutoRedirect = false;  // Answer follows it: .NET would not ask Allowed
            return req;
        }

        // The answer to a request. In a test run every address a redirect leads to has to be allowed too. Otherwise .NET has followed it.
        public static HttpWebResponse Answer(HttpWebRequest req) {
            var answer = (HttpWebResponse)req.GetResponse();
            for (int hops = 0; !req.AllowAutoRedirect && (int)answer.StatusCode / 100 == 3 && !string.IsNullOrEmpty(answer.Headers["Location"]); hops++) {
                Uri to = new Uri(answer.ResponseUri, answer.Headers["Location"]);
                answer.Close();
                if (hops == 10) throw new WebException("too many redirects", WebExceptionStatus.ProtocolError);
                var next = Request(to);
                next.UserAgent = req.UserAgent;
                next.Timeout = req.Timeout;
                next.ReadWriteTimeout = req.ReadWriteTimeout;
                answer = (HttpWebResponse)next.GetResponse();
            }
            return answer;
        }

        // Call before every request (SecurityProtocol is process-wide and other code may have changed it).
        // SystemDefault (0) stays as is: Windows then picks, TLS 1.3 included where it has it. Otherwise TLS 1.2 is
        // always added, and TLS 1.3 only on Windows 11 / Server 2022+ (Windows 10's client TLS 1.3 is off or
        // experimental) when this .NET knows the value; otherwise TLS 1.2 alone, never a throw.
        public static void EnsureTls() {
            lock (gate) {
                try {
                    int p = (int)ServicePointManager.SecurityProtocol;
                    if (p == 0 && !tls13Off) return;
                    if (p == 0) p = Tls12;
                    int want = p | Tls12;
                    if (tls13Off) want &= ~Tls13;
                    else if (OsHasTls13()) want |= Tls13;
                    if (want == p) return;
                    try { ServicePointManager.SecurityProtocol = (SecurityProtocolType)want; }
                    catch { ServicePointManager.SecurityProtocol = (SecurityProtocolType)((want & ~Tls13) | Tls12); }
                } catch { }
            }
        }

        // TLS 1.3 may be in use: asked for, or SystemDefault on an OS that has it.
        internal static void ResetForTest() { lock (gate) tls13Off = false; }

        public static bool Tls13On {
            get {
                try { int p = (int)ServicePointManager.SecurityProtocol; return p == 0 ? OsHasTls13() : (p & Tls13) != 0; } catch { return false; }
            }
        }

        // After a secure-channel failure with TLS 1.3 on: stay on TLS 1.2 for the rest of this run.
        public static void DisableTls13() {
            lock (gate) {
                tls13Off = true;
                try {
                    int p = (int)ServicePointManager.SecurityProtocol;
                    if (p == 0) p = Tls12;   // SystemDefault: pin TLS 1.2
                    ServicePointManager.SecurityProtocol = (SecurityProtocolType)((p & ~Tls13) | Tls12);
                } catch { }
            }
        }

        public static string TlsText() {
            try {
                int p = (int)ServicePointManager.SecurityProtocol;
                if (p == 0) return "system-default";
                var parts = new List<string>();
                if ((p & 48) != 0) parts.Add("ssl3");
                if ((p & 192) != 0) parts.Add("1.0");
                if ((p & 768) != 0) parts.Add("1.1");
                if ((p & Tls12) != 0) parts.Add("1.2");
                if ((p & Tls13) != 0) parts.Add("1.3");
                return string.Join("+", parts.ToArray());
            } catch { return "?"; }
        }

        internal static int? OsBuildOverride;   // selftest
        public static bool OsHasTls13() {
            int build = OsBuildOverride ?? OsBuild();
            return build >= 20348;  // Server 2022 = 20348, Windows 11 = 22000+
        }

        static int OsBuild() {
            try {
                using (var k = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows NT\CurrentVersion")) {
                    int b;
                    if (k != null && int.TryParse(Convert.ToString(k.GetValue("CurrentBuildNumber"), CultureInfo.InvariantCulture), out b)) return b;
                }
            } catch { }
            try { return Environment.OSVersion.Version.Build; } catch { return 0; }
        }

        public sealed class Failure {
            public WebExceptionStatus Status = WebExceptionStatus.UnknownError;
            public string Reason = "";    // plain words for the player
            public string Detail = "";    // status + inner exception type: message, for the activity log
            public bool Transient;        // worth one automatic retry (timeout, connection reset / dropped)
        }

        // Why a request got no HTTP answer. Wording: "couldn't reach the report site: " + Reason.
        public static Failure Describe(Exception ex) {
            var f = new Failure();
            var wex = ex as WebException;
            var sock = FindInner<System.Net.Sockets.SocketException>(ex);
            if (wex == null) {
                f.Status = WebExceptionStatus.UnknownError;
                f.Reason = sock != null ? SocketReason(sock, out f.Transient) : "unexpected error (" + ex.GetType().Name + ": " + OneLine(ex.Message) + ")";
            } else {
                f.Status = StatusOf(wex, sock);
                switch (f.Status) {
                    case WebExceptionStatus.NameResolutionFailure:
                        f.Reason = "DNS lookup failed (no internet, or DNS blocked)"; break;
                    case WebExceptionStatus.ProxyNameResolutionFailure:
                        f.Reason = "the proxy server's name could not be found (check Windows proxy settings)"; break;
                    case WebExceptionStatus.ConnectFailure:
                        f.Reason = sock != null ? SocketReason(sock, out f.Transient) : "could not connect (no internet, or a firewall/antivirus blocked it?)"; break;
                    case WebExceptionStatus.Timeout:
                        f.Reason = "timed out (slow or unstable connection?)"; f.Transient = true; break;
                    case WebExceptionStatus.TrustFailure:
                        f.Reason = "the site's certificate was not trusted (antivirus/proxy HTTPS scanning, or a wrong PC clock?)"; break;
                    case WebExceptionStatus.SecureChannelFailure:
                        f.Reason = "secure connection failed (antivirus/proxy HTTPS scanning?)"; break;
                    case WebExceptionStatus.ConnectionClosed:
                    case WebExceptionStatus.KeepAliveFailure:
                    case WebExceptionStatus.ReceiveFailure:
                    case WebExceptionStatus.SendFailure:
                    case WebExceptionStatus.PipelineFailure:
                        f.Reason = sock != null && sock.SocketErrorCode == System.Net.Sockets.SocketError.ConnectionReset
                            ? "connection was reset (network, firewall or antivirus?)" : "connection dropped (network, firewall or antivirus?)";
                        f.Transient = true; break;
                    case WebExceptionStatus.ServerProtocolViolation:
                        f.Reason = "the reply was not a valid web reply (a proxy or antivirus in the way?)"; break;
                    case WebExceptionStatus.RequestProhibitedByProxy:
                        f.Reason = "a proxy server blocked it"; break;
                    case WebExceptionStatus.RequestCanceled:
                        f.Reason = "the request was canceled"; break;
                    default:
                        f.Reason = "network error (" + f.Status + ")"; break;
                }
            }
            var d = new StringBuilder(wex != null ? f.Status.ToString() : "NotWeb");
            for (Exception e = wex != null ? ex.InnerException : ex; e != null && d.Length < 600; e = e.InnerException) {
                d.Append(" | ").Append(e.GetType().Name);
                var se = e as System.Net.Sockets.SocketException;
                if (se != null) d.Append("(").Append(se.SocketErrorCode).Append(")");
                d.Append(": ").Append(OneLine(e.Message));
            }
            f.Detail = d.Length > 600 ? d.ToString(0, 600) : d.ToString();
            return f;
        }

        // .NET 10 (the new app) often says UnknownError: what happened is only in the errors inside.
        static WebExceptionStatus StatusOf(WebException wex, System.Net.Sockets.SocketException sock) {
            if (wex.Status != WebExceptionStatus.UnknownError) return wex.Status;
            if (FindInner<System.Security.Authentication.AuthenticationException>(wex) != null) return WebExceptionStatus.SecureChannelFailure;
            if (FindInner<TimeoutException>(wex) != null) return WebExceptionStatus.Timeout;
            if (sock == null) return FindInner<IOException>(wex) != null ? WebExceptionStatus.ReceiveFailure : wex.Status;
            bool reset = sock.SocketErrorCode == System.Net.Sockets.SocketError.ConnectionReset || sock.SocketErrorCode == System.Net.Sockets.SocketError.ConnectionAborted;
            return reset ? WebExceptionStatus.ReceiveFailure : WebExceptionStatus.ConnectFailure;
        }

        static string SocketReason(System.Net.Sockets.SocketException s, out bool transient) {
            transient = false;
            switch (s.SocketErrorCode) {
                case System.Net.Sockets.SocketError.ConnectionRefused: return "connection refused (a firewall/antivirus or proxy blocked it?)";
                case System.Net.Sockets.SocketError.TimedOut: transient = true; return "timed out (slow or unstable connection?)";
                case System.Net.Sockets.SocketError.ConnectionReset:
                case System.Net.Sockets.SocketError.ConnectionAborted: transient = true; return "connection was reset (network, firewall or antivirus?)";
                case System.Net.Sockets.SocketError.NetworkUnreachable:
                case System.Net.Sockets.SocketError.NetworkDown:
                case System.Net.Sockets.SocketError.HostUnreachable: return "no route to the site (no internet?)";
                case System.Net.Sockets.SocketError.HostNotFound:
                case System.Net.Sockets.SocketError.TryAgain:
                case System.Net.Sockets.SocketError.NoData: return "DNS lookup failed (no internet, or DNS blocked)";
                case System.Net.Sockets.SocketError.AccessDenied: return "access denied by a firewall/antivirus";
                default: return "could not connect (" + s.SocketErrorCode + ")";
            }
        }

        static T FindInner<T>(Exception ex) where T : Exception {
            for (Exception e = ex; e != null; e = e.InnerException) { var t = e as T; if (t != null) return t; }
            return null;
        }

        static string OneLine(string s) { return Regex.Replace(s ?? "", @"\s+", " ").Trim(); }
    }
}
