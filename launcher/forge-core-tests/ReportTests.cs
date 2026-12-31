using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;

namespace Shrine {
    // Problem reports, sent to a made-up site on this PC only.
    static partial class Verify {
        // Local stand-in for the report site (/api/report): answers queued (status, json) replies, records each request.
        sealed class MockReportSite {
            public readonly System.Net.Sockets.TcpListener L = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            public readonly List<Tuple<string, Dictionary<string, string>, string>> Got = new List<Tuple<string, Dictionary<string, string>, string>>();
            public readonly Queue<Tuple<int, string>> Replies = new Queue<Tuple<int, string>>();
            public readonly List<byte[]> Raw = new List<byte[]>();
            public volatile string LeadTo = "";   // where a reply 302 leads to
            public int Port { get { return ((System.Net.IPEndPoint)L.LocalEndpoint).Port; } }
            public MockReportSite() {
                L.Start();
                var t = new System.Threading.Thread(Serve) { IsBackground = true };
                t.Start();
            }
            void Serve() {
                while (true) {
                    System.Net.Sockets.TcpClient c;
                    try { c = L.AcceptTcpClient(); } catch { return; }
                    using (c) {
                        try {
                            var ns = c.GetStream();
                            var head = new List<byte>();
                            while (head.Count < 4 || !(head[head.Count - 4] == 13 && head[head.Count - 3] == 10 && head[head.Count - 2] == 13 && head[head.Count - 1] == 10)) {
                                int b = ns.ReadByte();
                                if (b < 0) break;
                                head.Add((byte)b);
                            }
                            string[] lines = Encoding.ASCII.GetString(head.ToArray()).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries);
                            var hdr = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                            foreach (string l in lines.Skip(1)) { int i = l.IndexOf(':'); if (i > 0) hdr[l.Substring(0, i).Trim()] = l.Substring(i + 1).Trim(); }
                            int len = hdr.ContainsKey("Content-Length") ? int.Parse(hdr["Content-Length"]) : 0;
                            var body = new byte[len];
                            for (int got = 0; got < len;) { int n = ns.Read(body, got, len - got); if (n <= 0) break; got += n; }
                            Tuple<int, string> rep;
                            lock (this) { Raw.Add(body); Got.Add(Tuple.Create(lines.Length > 0 ? lines[0] : "", hdr, Encoding.UTF8.GetString(body))); rep = Replies.Count > 0 ? Replies.Dequeue() : Tuple.Create(500, "{}"); }
                            if (rep.Item1 == 0) continue;   // status 0 = hang up without an answer (connection dropped)
                            byte[] rb = Encoding.UTF8.GetBytes(rep.Item2);
                            byte[] rh = Encoding.ASCII.GetBytes("HTTP/1.1 " + rep.Item1 + " X" + (rep.Item1 == 302 ? "\r\nLocation: " + LeadTo : "") + "\r\nContent-Type: application/json\r\nContent-Length: " + rb.Length + "\r\nConnection: close\r\n\r\n");
                            ns.Write(rh, 0, rh.Length);
                            ns.Write(rb, 0, rb.Length);
                        } catch { }
                    }
                }
            }
        }

        // Mod Forge Report window backend: same body / endpoint / headers / status lines as the in-game Report box. Local mock only.
        static void ReportChecks(string temp) {
            string g = Path.Combine(temp, "ReportGame");
            string rpDir = Path.Combine(g, "Mods", "Tools", "Reports");   // no Engine Fix in this folder: reports must not need it
            Directory.CreateDirectory(rpDir);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            var site = new MockReportSite();
            string ini = Path.Combine(rpDir, "Nioh3Reports.ini");
            // up to 2.0.27 these were in Engine Fix's ini; nobody reads them there any more
            File.WriteAllText(Path.Combine(g, "Nioh3EngineFix.ini"), "[Report]\r\nReportUrl=http://127.0.0.1:1/old\r\nInstallId=ffffffffffffffffffffffffffffffff\r\n");
            Check(() => ReportSender.ReadConfig(g).InstallId == null && ReportSender.ReadConfig(g).Url == "https://nioh3-mod-feedback.vercel.app/api/report",
                "Report settings in Engine Fix's ini are not read");
            File.Delete(Path.Combine(g, "Nioh3EngineFix.ini"));
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\nReportBypass=testbypass\r\n");
            string shipped = File.ReadAllText(ini);
            foreach (var c in new[] { Tuple.Create("ShareData=1", true, false), Tuple.Create("ShareData = 1 \r\nShareData=0", true, false), Tuple.Create("ShareData=0\r\nShareAsked=1", false, false),
                Tuple.Create("ShareData=0", false, true), Tuple.Create("", false, true), Tuple.Create("ShareData=1 ; yes", false, true), Tuple.Create("ShareData=yes", false, true), Tuple.Create(";ShareData=1", false, true),
                Tuple.Create("[Other]\r\nShareData=1", false, true) }) {
                File.WriteAllText(ini, "[Report]\r\n" + c.Item1 + "\r\n");
                Check(() => ShareChoice.On(g) == c.Item2 && ShareChoice.Due(g) == c.Item3, "Share data is read as the game reads it: " + c.Item1);
            }
            File.WriteAllText(ini, "[Report]\r\nUrl=x\r\n");
            Check(() => ShareChoice.Ask(g) && !ShareChoice.On(g) && !ShareChoice.Ask(g) && !ShareChoice.Due(g), "the question is noted as it appears, off, and never asked again");
            Check(() => ShareChoice.Set(g, true) && ShareChoice.On(g) && ShareChoice.Set(g, false) && !ShareChoice.On(g) && File.ReadAllText(ini).Contains("Url=x"), "the switch writes the game's value and nothing else");
            Check(() => !ShareChoice.Due(Path.Combine(g, "none")) && !ShareChoice.Ask(null) && !ShareChoice.Set(null, true), "without the Reports tool there is no question and no yes");
            File.WriteAllText(ini, shipped);
            string user = Environment.UserName, pc = Environment.MachineName;
            File.WriteAllText(Path.Combine(g, "Nioh3Engine.log"), "loaded from C:\\Users\\" + user + "\\AppData\\x.dll on " + pc + " steam 76561198012345678\r\nok\r\n");
            var lib = new Library(g);

            // the default address, with the real sender: refused before a request exists
            string goneReply;
            bool blocked = !ForgeNet.Allowed(new Uri(ReportSender.DefaultBase + "/api/report"));   // first: a broken block must not send
            var real = !blocked ? new ReportSender.Result() : ReportSender.Post(ReportSender.DefaultBase + "/api/report", "", new string('0', 32), "{}");
            Check(() => blocked && !real.Ok && real.Code == -1 && real.NetDetail.Contains("a test run may only reach this PC")
                && !DiagnosticsBundle.SubmitEmergencyFreezeReport("{}", out goneReply)
                && !ForgeNet.Allowed(new Uri("http://127.0.0.1.example.com/")) && !ForgeNet.Allowed(null) && ForgeNet.Allowed(new Uri("http://127.0.0.1:1/")),
                "A test run cannot reach the real report site, only this PC");
            // 192.0.2.1 belongs to nobody (RFC 5737): when this check fails, nothing is sent to anyone.
            site.LeadTo = "http://192.0.2.1/api/report";
            site.Replies.Enqueue(Tuple.Create(302, ""));
            var away = ReportSender.Post("http://127.0.0.1:" + site.Port + "/api/report", "", new string('0', 32), "{}");
            Check(() => away.Code == -1 && away.NetDetail.Contains("a test run may only reach this PC") && site.Got.Count == 1, "A test run does not follow a redirect that leads away from this PC: " + away.Code + " " + away.NetDetail);
            site.LeadTo = "/api/moved";
            site.Replies.Enqueue(Tuple.Create(302, ""));
            site.Replies.Enqueue(Tuple.Create(200, "{\"ref\":\"moved\"}"));
            var moved = ReportSender.Post("http://127.0.0.1:" + site.Port + "/api/report", "", new string('0', 32), "{}");
            Check(() => moved.Ok && moved.Ref == "moved" && site.Got.Count == 3 && site.Got[2].Item1.Contains("/api/moved"), "but one that stays on it");
            site.Got.Clear();
            site.Raw.Clear();
            var none = ReportSender.Send(g, lib, null, "Something else", "it broke", "", null, false);
            var empty = ReportSender.Send(g, lib, null, "Something else", "   ", "", null, true);
            Check(() => !none.Ok && none.Status.StartsWith("Not sent: tick") && empty.Status == "Type what went wrong first." && site.Got.Count == 0
                && !File.ReadAllText(ini).Contains("InstallId"),
                "Report refuses to send without text or without the attach-logs consent (nothing leaves the PC, no install id made)");

            site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"stored\":1,\"ref\":\"mf-ref-1\"}"));
            var ok = ReportSender.Send(g, lib, null, "Outfit / skin mod", "Outfit shows the body through the coat", "kai#1234", null, true);
            var req = site.Got.Count > 0 ? site.Got[0] : null;
            var body = req != null ? new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 22 }.DeserializeObject(req.Item3) as Dictionary<string, object> : null;
            var allowed = new HashSet<string> { "kind", "id", "ver", "via", "t", "player_text", "snapshot", "event_count", "events", "input_count", "input", "perf" };
            string id = ReportSender.ReadConfig(g).InstallId;
            string snap = body != null ? Convert.ToString(body["snapshot"]) : "";
            Check(() => ok.Ok && ok.Status.StartsWith("Sent. Thank you! Reference mf-ref-1 (logs bundle saved locally: Nioh3Reports" + Path.DirectorySeparatorChar + "report-")
                && ok.Status.Contains("does not take attachments yet") && ok.BundleCopy != null && File.Exists(EngineLayout.At(g, ok.BundleCopy)) && req.Item1.StartsWith("POST /api/report ")
                && body != null && body.Keys.All(allowed.Contains) && (string)body["kind"] == "player" && (string)body["via"] == (ForgePath.Windows ? "modforge" : "modforge-linux")
                && id != null && (string)body["id"] == id && req.Item2["X-Nioh3-Install"] == id && req.Item2["x-vercel-protection-bypass"] == "testbypass"
                && (string)body["player_text"] == "[Outfit / skin mod] Outfit shows the body through the coat\nContact: kai#1234"
                && System.Text.RegularExpressions.Regex.IsMatch((string)body["t"], @"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d$"),
                "Report sends the in-game JSON (kind player, via modforge or modforge-linux, install id stored in the Reports tool's ini + X-Nioh3-Install, bypass header) and shows the reference");
            Check(() => snap.Contains("Nioh3Engine.log") && (snap.Contains("<user>")) && snap.Contains("<steamid>")
                && !ShowsName(snap, user) && !ShowsName(snap, pc)
                && !snap.Contains("testbypass") && !snap.Contains(id) && snap.Contains("ShareData=1"),
                "Report snapshot carries the logs + active settings with user/PC names and Steam ids removed (never the install id or bypass)");
            string[] zips = Enumerable.Range(1, 7).Select(i => ReportSender.SaveBundleCopy(g, "Nioh3Reports\\report-2001010" + i + "-120000-modforge.json", new byte[] { 1 })).ToArray();
            string[] kept = Directory.GetFiles(Path.Combine(g, "Nioh3Reports"), "*.zip").Select(Path.GetFileName).OrderBy(n => n, StringComparer.Ordinal).ToArray();
            Check(() => zips[6] == "Nioh3Reports\\report-20010107-120000-modforge.zip" && kept.Length == 5 && kept[0] == "report-20010104-120000-modforge.zip" && kept.All(n => n.StartsWith("report-", StringComparison.Ordinal)),
                "Report bundles lie in Nioh3Reports under their own names, and only the newest 5 stay: " + string.Join(", ", kept));
            CrashRecord made;
            try { throw new InvalidOperationException("two\nlines"); } catch (Exception ex) { made = CrashGuard.RecordCrash(Path.Combine(temp, "crlf-state", "game-folder.txt"), g, "mods", ex); }
            Func<string, bool> windows = t => t.Contains("\r\n") && !t.Replace("\r\n", "").Contains("\n");
            Check(() => windows(File.ReadAllText(EngineLayout.At(g, ActivityLog.LogFileName))) && windows(File.ReadAllText(made.CrashLogPath)) && windows(made.StackTrace)
                && windows(ReportSender.BuildSnapshot(g, lib, null, made, "Something else")), "Reports, the activity log and a crash log have the line ends of Windows on both systems");
            Check(() => ok.LocalCopy != null && File.Exists(EngineLayout.At(g, ok.LocalCopy)) && ok.LocalCopy.StartsWith("Nioh3Reports\\report-")
                && File.ReadAllText(EngineLayout.At(g, ok.LocalCopy)) == req.Item3,
                "Report keeps a local copy next to the game's own (Nioh3Reports\\report-*.json)");

            site.Replies.Enqueue(Tuple.Create(429, "{\"ok\":false,\"error\":\"too many reports from this address, try again in a few minutes\"}"));
            var busy = ReportSender.Send(g, lib, null, "Something else", "again", "", null, true);
            site.Replies.Enqueue(Tuple.Create(400, "{\"ok\":false,\"error\":\"bad json\"}"));
            var bad = ReportSender.Send(g, lib, null, "Something else", "again", "", null, true);
            Check(() => !busy.Ok && busy.Status.StartsWith("Not sent: too many reports, try again in a few minutes. Saved a copy: Nioh3Reports" + Path.DirectorySeparatorChar)
                && !bad.Ok && bad.Status.StartsWith("Not sent: site answered 400: bad json.") && site.Got.Count == 3
                && site.Got.All(x => x.Item2["X-Nioh3-Install"] == id),
                "Report failures say why like the game does (rate limit, site error) and keep the same install id");

            site.L.Stop();
            var off = ReportSender.Send(g, lib, null, "Something else", "offline", "", null, true);
            Check(() => !off.Ok && off.Code == -1 && off.Status.StartsWith("Not sent: couldn't reach the report site: connection refused (a firewall/antivirus or proxy blocked it?). Saved a copy: ")
                && off.NetDetail.StartsWith("ConnectFailure | ") && off.NetDetail.Contains("SocketException(ConnectionRefused): "),
                "Report with the site unreachable says why in plain words (connection refused) and keeps the technical detail (" + off.NetDetail + ")");
            string offLog = File.ReadAllText(Path.Combine(g, ActivityLog.LogFileName));
            Check(() => offLog.Contains("[REPORT_SEND] http=-1 ") && offLog.Contains(" net=ConnectFailure | ") && offLog.Contains("SocketException(ConnectionRefused)") && offLog.Contains(" tls="),
                "Report network failure reason + TLS setup land in the Mod Forge activity log");
            ReportNetChecks(temp, g, ini, lib);

            File.WriteAllText(ini, "[Report]\r\nUrl=https://example.invalid/\r\n");
            string u1 = ReportSender.ReadConfig(g).Url;
            File.Delete(ini);
            string u2 = ReportSender.ReadConfig(g).Url;
            Check(() => u1 == "https://example.invalid/api/report" && u2 == "https://nioh3-mod-feedback.vercel.app/api/report"
                && ReportSender.ComposeText("Something else", new string('x', 1500), "").Length == 1000,
                "Report endpoint follows [Report] ReportUrl / Url like the game (default nioh3-mod-feedback); text capped at 1000");
        }

        // Network failure wording (no more one-size "no connection"), the one transient retry, and the TLS setup.
        static void ReportNetChecks(string temp, string g, string ini, Library lib) {
            Func<WebExceptionStatus, Exception, ForgeNet.Failure> d = (st, inner) => ForgeNet.Describe(new WebException("x", inner, st, null));
            var sock = new System.Net.Sockets.SocketException(10061);
            var cases = new[] {
                Tuple.Create(d(WebExceptionStatus.NameResolutionFailure, null), "DNS lookup failed (no internet, or DNS blocked)", false),
                Tuple.Create(d(WebExceptionStatus.ProxyNameResolutionFailure, null), "the proxy server's name could not be found (check Windows proxy settings)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, sock), "connection refused (a firewall/antivirus or proxy blocked it?)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, null), "could not connect (no internet, or a firewall/antivirus blocked it?)", false),
                Tuple.Create(d(WebExceptionStatus.ConnectFailure, new System.Net.Sockets.SocketException(10051)), "no route to the site (no internet?)", false),
                Tuple.Create(d(WebExceptionStatus.Timeout, null), "timed out (slow or unstable connection?)", true),
                Tuple.Create(d(WebExceptionStatus.TrustFailure, new System.Security.Authentication.AuthenticationException("The remote certificate is invalid according to the validation procedure.")),
                    "the site's certificate was not trusted (antivirus/proxy HTTPS scanning, or a wrong PC clock?)", false),
                Tuple.Create(d(WebExceptionStatus.SecureChannelFailure, new System.Security.Authentication.AuthenticationException("A call to SSPI failed")),
                    "secure connection failed (antivirus/proxy HTTPS scanning?)", false),
                Tuple.Create(d(WebExceptionStatus.ReceiveFailure, new IOException("Unable to read", new System.Net.Sockets.SocketException(10054))),
                    "connection was reset (network, firewall or antivirus?)", true),
                Tuple.Create(d(WebExceptionStatus.ConnectionClosed, null), "connection dropped (network, firewall or antivirus?)", true),
                Tuple.Create(d(WebExceptionStatus.ServerProtocolViolation, null), "the reply was not a valid web reply (a proxy or antivirus in the way?)", false),
                Tuple.Create(d(WebExceptionStatus.MessageLengthLimitExceeded, null), "network error (MessageLengthLimitExceeded)", false),
                Tuple.Create(ForgeNet.Describe(new NullReferenceException("Object reference not set")), "unexpected error (NullReferenceException: Object reference not set)", false),
                Tuple.Create(ForgeNet.Describe(new System.Net.Sockets.SocketException(10060)), "timed out (slow or unstable connection?)", true),
            };
            var wrong = cases.Where(c => c.Item1.Reason != c.Item2 || c.Item1.Transient != c.Item3).Select(c => c.Item1.Status + "=" + c.Item1.Reason).ToList();
            Check(() => wrong.Count == 0, "Report network failures map to plain reasons (DNS, proxy, refused, no route, timeout, certificate, secure channel, reset, dropped, bad reply, code bug); only timeout/reset/dropped retry" + (wrong.Count > 0 ? " WRONG: " + string.Join("; ", wrong) : ""));
            var tf = cases[6].Item1;
            Check(() => tf.Detail == "TrustFailure | AuthenticationException: The remote certificate is invalid according to the validation procedure."
                && cases[8].Item1.Detail.StartsWith("ReceiveFailure | IOException: Unable to read | SocketException(ConnectionReset): ")
                && cases[12].Item1.Detail == "NotWeb | NullReferenceException: Object reference not set",
                "Report failure detail keeps the WebExceptionStatus + inner exception types/messages for the activity log (" + tf.Detail + ")");

            // one automatic retry of a dropped connection (delay 0 here; 2 s for players)
            var site = new MockReportSite();
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\n");
            int oldDelay = ReportSender.RetryDelayMs;
            ReportSender.RetryDelayMs = 0;
            try {
                site.Replies.Enqueue(Tuple.Create(0, ""));
                site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"ref\":\"mf-retry\"}"));
                var again = ReportSender.Send(g, lib, null, "Something else", "retry me", "", null, true);
                Check(() => again.Ok && again.Ref == "mf-retry" && site.Got.Count(x => x.Item1.StartsWith("POST /api/report ")) == 2,
                    "Report retries once on its own when the connection drops, then sends (" + again.Status + ")");
                site.Replies.Enqueue(Tuple.Create(0, ""));
                site.Replies.Enqueue(Tuple.Create(0, ""));
                var dropped = ReportSender.Send(g, lib, null, "Something else", "retry me twice", "", null, true);
                Check(() => !dropped.Ok && dropped.Status.StartsWith("Not sent: couldn't reach the report site: connection dropped (network, firewall or antivirus?). ")
                    && dropped.NetDetail.Contains("; retried after ") && site.Got.Count(x => x.Item1.StartsWith("POST /api/report ")) == 4,
                    "Report gives up after one retry and says the connection dropped (" + dropped.Status + " / " + dropped.NetDetail + ")");
            } finally { ReportSender.RetryDelayMs = oldDelay; site.L.Stop(); }

            // TLS setup: TLS 1.2 always; TLS 1.3 only on Windows 11 / Server 2022+; SystemDefault left to Windows; 1.3 off after a secure-channel failure
            var saved = ServicePointManager.SecurityProtocol;
            try {
                ForgeNet.ResetForTest();
                ForgeNet.OsBuildOverride = 19045;   // Windows 10 22H2
                ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls;
                ForgeNet.EnsureTls();
                int w10 = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.OsBuildOverride = 22631;   // Windows 11 23H2
                ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls;
                ForgeNet.EnsureTls();
                int w11 = (int)ServicePointManager.SecurityProtocol;
                bool on11 = ForgeNet.Tls13On;
                ForgeNet.DisableTls13();
                ForgeNet.EnsureTls();
                int after = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.ResetForTest();
                ServicePointManager.SecurityProtocol = 0;
                ForgeNet.EnsureTls();
                int sys = (int)ServicePointManager.SecurityProtocol;
                ForgeNet.DisableTls13();
                int sysOff = (int)ServicePointManager.SecurityProtocol;
                Check(() => w10 == (192 | 3072) && (w11 == (192 | 3072 | 12288) || w11 == (192 | 3072)) && (w11 != (192 | 3072) || !on11)
                    && after == (192 | 3072) && sys == 0 && sysOff == 3072,
                    "Mod Forge TLS: 1.2 always added, 1.3 only on Windows 11+ (not Windows 10), SystemDefault left to Windows, 1.3 dropped after a secure-channel failure ("
                    + w10 + "/" + w11 + "/" + after + "/" + sys + "/" + sysOff + ")");
            } finally { ForgeNet.OsBuildOverride = null; ForgeNet.ResetForTest(); ServicePointManager.SecurityProtocol = saved; }
        }

        // Is this account or PC name still readable in a report? Our own placeholders are taken out first: "<user>" is not the name of an
        // account called "User". A name of 3+ letters, as a whole word in any case (what ForgeScrub removes).
        static bool ShowsName(string text, string name) {
            string s = System.Text.RegularExpressions.Regex.Replace(text ?? "", ForgeScrub.Placeholders, "\0", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
            return name.Length >= 3 && System.Text.RegularExpressions.Regex.IsMatch(s, @"(?i)(?<![A-Za-z0-9_])" + System.Text.RegularExpressions.Regex.Escape(name) + @"(?![A-Za-z0-9_])");
        }

        // Reports are public. A made-up game with everything private in it that other mods keep in their files, sent to a made-up site: nothing
        // of it is in the report, and nothing in the zip.
        static void ReportSecretChecks(string temp) {
            string g = Path.Combine(temp, "SecretGame");
            var game = new FakeGame(g, "");
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            var site = new MockReportSite();
            string own = "[Report]\r\nShareData=1\r\nInstallId=0123456789abcdef0123456789abcdef\r\nReportBypass=byp-77\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\n";
            game.Put("Mods/Tools/Reports/Nioh3Reports.ini", own);
            game.Put("Mods/Online/manifest.ini", "[Mod]\nName=Online\nDisplayName=Online Thing\nVersion=1.2\nEntry=Online.dll\nLogName=Online.log\n");
            game.Put("Mods/Online/Online.dll", "MZ-online");
            game.Put("Mods/Online/Online.ini", "[Online]\r\nEnabled=1\r\nToken=tok-Zz91\r\nUserName=Kaelenor77\r\nPassword=hunter2x\r\nCharacterName=Onryoki Fan\r\nSaves=" + Home + "Kaelenor\\Documents\\76561198012345678\r\n");
            game.Put("Mods/Online/online.json", "{\"webhook\":\"https://discord.com/api/webhooks/1234567890/WhK-secret_1\",\"rain\":1,\"email\":\"made.up@example.com\"}");
            string line = "[10:00:00.000] [online][err][net] failed: password=hunter2x by Kaelenor on PCOF1, made.up@example.com, https://discord.com/api/webhooks/1234567890/WhK-secret_1 76561198012345678 " + "/home/" + "kaelenor/x\n";
            game.Put("Mods/Online/Online.log", line);
            game.Put("Performance/EngineFix/Nioh3EngineFix.log", line);
            ForgeScrub.UserOverride = "Kaelenor"; ForgeScrub.PcOverride = "PCOF1"; ForgeScrub.ProfileOverride = Home + "Kaelenor";
            try {
                site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"ref\":\"#1\",\"attach\":{\"url\":\"/api/report-attach\",\"token\":\"t\",\"max_bytes\":10485760,\"part_bytes\":4000000}}"));
                site.Replies.Enqueue(Tuple.Create(200, "{\"ok\":true}"));
                var sent = ReportSender.Send(g, new Library(g), null, "Bug", "it broke at " + Home + "Kaelenor\\x, password=hunter2x", "made.up@example.com", null, true);
                Check(() => sent.Ok && sent.BundleSent && site.Got.Count == 2, "made-up private data: the report and its zip are sent to the made-up site (" + sent.Status + ")");
                var texts = new Dictionary<string, string> { { "report", site.Got[0].Item3 } };
                using (var z = new ZipArchive(new MemoryStream(site.Raw[1]), ZipArchiveMode.Read))
                    foreach (var e in z.Entries) using (var r = new StreamReader(e.Open(), Encoding.UTF8)) texts["zip " + e.FullName] = r.ReadToEnd();
                string ini = texts["zip configs/Mods/Online/Online.ini"], json = texts["zip configs/Mods/Online/online.json"];
                Check(() => ini.Contains("Enabled=1") && ini.Contains("Token = (removed)") && json.Contains("\"rain\":1") && texts["zip logs/Mods/Online/Online.log"].Contains("failed: ") && texts["report"].Contains("[online][err][net] failed: "),
                    "made-up private data: the settings and logs of the mod are there, so the next check means something");
                foreach (string secret in new[] { "tok-Zz91", "hunter2x", "Kaelenor", "Onryoki", "WhK-secret_1", "made.up@", "PCOF1", "76561198012345678", "byp-77" }) {
                    var where = texts.Where(t => t.Value.IndexOf(secret, StringComparison.OrdinalIgnoreCase) >= 0).Select(t => t.Key).ToArray();
                    Check(() => where.Length == 0, "made-up private data: '" + secret + "' is in no part of a report (" + string.Join(", ", where) + ")");
                }
            } finally { site.L.Stop(); ForgeScrub.UserOverride = ForgeScrub.PcOverride = ForgeScrub.ProfileOverride = null; }
        }

        // Reports from accounts called User / user / a made-up name: never the name, the placeholders whole, and the check itself catches a real one.
        static void ReportNameChecks(string temp) {
            foreach (string name in new[] { "User", "user", "Kaelenor" }) {
                string g = Path.Combine(temp, "NameGame-" + name + (name == "user" ? "2" : "")), raw = Home + name + "\\x.dll from " + name + " on PCOF1, " + HomeD + "Bob\\y";
                Directory.CreateDirectory(Path.Combine(g, "Mods", "Weather"));
                File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
                new FakeGame(g, "").Put("Performance/EngineFix/Nioh3EngineFix.log", "[10:00:00.000] [enginefix][err][crash] failed: " + raw + "\n");
                File.WriteAllText(Path.Combine(g, "Mods", "Weather", "Weather.yaml"), "path: " + raw + "\nrain: 1\n");
                ForgeScrub.UserOverride = name; ForgeScrub.PcOverride = "PCOF1"; ForgeScrub.ProfileOverride = Home + name;
                try {
                    string once = ForgeScrub.Text(raw);
                    Check(() => once == "C:\\Users\\<user>\\x.dll from <user> on <pc>, D:\\Users\\<user>\\y" && ForgeScrub.Text(once) == once && ForgeScrub.Text("<USER>") == "<USER>",
                        "Report scrub, account '" + name + "': the name is gone and a second scrub changes nothing (" + ForgeScrub.Text(once) + ")");
                    Check(() => ShowsName(raw, name) && ShowsName("by " + name.ToUpperInvariant() + ".", name) && ShowsName("<user> is " + name, name) && !ShowsName(once, name),
                        "Report name check, account '" + name + "': a name left in is caught, our placeholder is not");
                    var b = ReportBundleBuilder.Build(g, Path.Combine(g, "settings.json"), "it broke for " + name, 1);
                    bool clean = true, whole = true; int n = 0;
                    using (var z = new ZipArchive(new MemoryStream(b.Zip), ZipArchiveMode.Read))
                        foreach (var e in z.Entries)
                            using (var r = new StreamReader(e.Open(), Encoding.UTF8)) {
                                string t = r.ReadToEnd();
                                n++;
                                clean &= !ShowsName(t, name) && !ShowsName(t, "PCOF1") && (name != "Kaelenor" || t.IndexOf(name, StringComparison.OrdinalIgnoreCase) < 0);
                                whole &= !t.Contains("<<user>>");
                            }
                    Check(() => n > 5 && clean && whole, "Report bundle, account '" + name + "': built, and no file in it shows the account or PC name (" + n + " files)");
                } finally { ForgeScrub.UserOverride = ForgeScrub.PcOverride = ForgeScrub.ProfileOverride = null; }
            }
        }

        // Complete Mod Forge reports: scrub, activity rate limit, import lines, last-launch results, the zip bundle and its upload.
        static void ForgeReportChecks(string temp) {
            // scrub: whole words only (all rules: mod/tools/reports/tests/scrub_cases.json)
            ForgeScrub.UserOverride = "aus"; ForgeScrub.PcOverride = "GAMERPC"; ForgeScrub.ProfileOverride = "C:\\Users\\aus";
            string sc = ForgeScrub.Text("paused at " + Home + "aus\\AppData\\Local\\x.log on GAMERPC by aus, " + HomeD + "Bob\\m.dll /home/deck/.steam id 76561198012345678");
            ForgeScrub.UserOverride = ForgeScrub.PcOverride = ForgeScrub.ProfileOverride = null;
            Check(() => sc == "paused at C:\\Users\\<user>\\AppData\\Local\\x.log on <pc> by <user>, D:\\Users\\<user>\\m.dll /home/<user>/.steam id <steamid>",
                "Report scrub: user folders -> <user>, user/PC names only as whole words ('paused' stays 'paused'), other user folders and Steam ids removed (" + sc + ")");
            Check(() => ForgeScrub.DropSecrets("[Report]\r\nInstallId=abc\r\nShareData=1\r\n\"ReportBypass\": \"x\"").Contains("ShareData=1")
                && !ForgeScrub.DropSecrets("InstallId=abc123").Contains("abc123") && !ForgeScrub.DropSecrets("\"ReportBypass\": \"zz9\"").Contains("zz9"),
                "Report bundle configs drop InstallId / ReportBypass / CrashBypass values");
            Check(ForgeScrub.DropSecrets("a=1\r\n  crashbypass = q8\nInstallId: 5\n; ReportBypass is empty\nOther=2") == "a=1\r\ncrashbypass = (removed)\nInstallId = (removed)\n; ReportBypass is empty\nOther=2",
                "each of the three names in any case, and only a line that sets it");
            string cf = Path.Combine(temp, "ReportConf"), cfIni = Path.Combine(cf, "Mods", "Tools", "Reports", "Nioh3Reports.ini");
            Directory.CreateDirectory(Path.GetDirectoryName(cfIni));
            File.WriteAllText(cfIni, "[Other]\r\nReportUrl=x\r\n[Report]\r\nUrl=http://a.invalid/\r\nReportUrl=\r\nReportBypass=\r\nCrashBypass=old\r\nInstallId=0123456789ABCDEF0123456789abcdef\r\n");
            var conf = ReportSender.ReadConfig(cf);
            Check(conf.Url == "http://a.invalid/api/report" && conf.Bypass == "old" && conf.InstallId == "0123456789abcdef0123456789abcdef", "the Reports tool's ini: the site, the older name of the bypass, the install id");

            // activity log rate limit
            string rl = Path.Combine(temp, "RateGame");
            Directory.CreateDirectory(rl);
            DateTime clock = new DateTime(2026, 12, 18, 12, 0, 0, DateTimeKind.Utc);
            ActivityLog.Clock = () => clock;
            ActivityLog.ResetRateLimitForTest();
            ActivityLog.RateLimitOn = true;
            for (int i = 0; i < 5; i++) ActivityLog.Record(rl, "UI_CLICK", "main: Launch Nioh 3 [Play]");
            for (int i = 0; i < 130; i++) ActivityLog.Record(rl, "MOD_TOGGLE", "mod" + i + " -> ON");
            clock = clock.AddSeconds(61);
            ActivityLog.Record(rl, "UI_CLICK", "main: Launch Nioh 3 [Play]");
            ActivityLog.RateLimitOn = false;
            ActivityLog.Clock = () => DateTime.UtcNow;
            ActivityLog.ResetRateLimitForTest();
            var rlLines = File.ReadAllLines(Path.Combine(rl, ActivityLog.LogFileName));
            int rlClicks = rlLines.Count(l => l.Contains("[UI_CLICK]")), rlToggles = rlLines.Count(l => l.Contains("[MOD_TOGGLE]"));
            int rlDropped = rlLines.Select(l => System.Text.RegularExpressions.Regex.Match(l, @"\[LOG_THROTTLED\] (\d+) lines dropped$")).Where(m => m.Success).Sum(m => int.Parse(m.Groups[1].Value));
            string rlThrottle = rlDropped.ToString();
            Check(() => rlClicks == 4 && rlToggles >= 100 && rlToggles <= 117 && rlDropped == 135 - 3 - rlToggles,
                "Activity log is rate-limited (same line 3x a minute, 120 lines a minute) and says how many lines it dropped (" + rlClicks + " clicks, " + rlToggles + " toggles, '" + rlThrottle + "')");

            // drop import result lines
            string g = Path.Combine(temp, "ReportGame");
            var lib = new Library(g);
            string inside = Path.Combine(g, "inside-mod");
            Directory.CreateDirectory(inside);
            File.WriteAllText(Path.Combine(inside, "a.txt"), "x");
            lib.ImportDrop(new[] { inside }, true);
            string act = File.ReadAllText(Path.Combine(g, ActivityLog.LogFileName));
            Check(() => act.Contains("[DROP] 1 item(s): inside-mod\\") && act.Contains("[IMPORT_REJECT] inside-mod") && act.Contains("[IMPORT_RESULT] ok=0 errors=1"),
                "Drops log what was dropped, each refusal with its reason, and the totals");

            // last launch: loader log + mod log + skipped.txt + crash file written after the launch
            string lg = Path.Combine(temp, "LaunchGame");
            string ef = Path.Combine(lg, "Performance", "EngineFix");
            Directory.CreateDirectory(ef);
            File.WriteAllBytes(Path.Combine(lg, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllText(Path.Combine(lg, "Nioh3Engine.log"), "10:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n10:00:00.100 [INF] Loader: done: 5 of 9 modules loaded (0 from manifests)\n");
            string settings = Path.Combine(temp, "LaunchState", "settings.txt");
            DateTime t0 = DateTime.UtcNow.AddSeconds(-2);
            var st = LaunchTracker.Begin(settings, lg, "Steam", false, new[] { "Mods/Weather", "Performance/EngineFix" }, t0);
            File.AppendAllText(Path.Combine(lg, "Nioh3Engine.log"),
                "11:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                + "11:00:00.010 [INF] Loader: plugins: 1 of 2 loaded\n"
                + "11:00:00.011 [WRN] Loader: plugins\\Bad.dll: nioh3_plugin_initialize false, unloaded (game 3.0.2.0)\n"
                + "11:00:00.020 [INF] Loader: EngineFix loaded (0)\n"
                + "11:00:00.030 [INF] Loader: ColorFilters loaded + init (7)\n"
                + "11:00:00.040 [ERR] Loader: Weather load failed, error 126\n"
                + "11:00:00.050 [INF] Loader: DpsMeter off ([Mods] DpsMeter=0)\n"
                + "11:00:00.060 [INF] Loader: done: 20 of 21 modules loaded (0 from manifests)\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.log"), "[11:00:00.001] Nioh3EngineFix 2.0.16 (built Dec 18 2026) - native port\n[11:00:00.002] CBU: SynFlushCbvTables differ - not installed\n[11:00:00.003] PCM: installed\n");
            File.WriteAllText(Path.Combine(ef, "Nioh3EngineFix.skipped.txt"), "pid=1234\nskipped, pattern not found: EngineFix P1E7 (unknown game build) ([Patches] P1E7)\n");
            File.WriteAllText(Path.Combine(lg, "Nioh3EngineFix-crash-20261218-120000.txt"), "crash");
            File.WriteAllText(Path.Combine(lg, "Nioh3EngineFix-crash-20200101-000000.txt"), "old crash");
            File.SetLastWriteTimeUtc(Path.Combine(lg, "Nioh3EngineFix-crash-20200101-000000.txt"), t0.AddHours(-3));
            bool waiting = LaunchTracker.Evaluate(lg, st, t0.AddSeconds(5)) && st.Status == "waiting";
            LaunchTracker.Tick(settings, lg, st, t0.AddSeconds(30));
            var back = LaunchTracker.Load(settings);
            string lgAct = File.ReadAllText(Path.Combine(lg, ActivityLog.LogFileName));
            Check(() => waiting && st.Status == "done" && st.Loaded == 20 && st.Total == 21
                && st.Summary == "Last launch: 20/21 loaded (2 failed: plugins\\Bad.dll, Weather) · 2 features skipped (P1E7, CBU) · 1 crash"
                && st.Details.Any(d => d.Contains("FAILED  Weather - load failed, error 126")) && st.Details.Any(d => d.Contains("OFF     DpsMeter"))
                && st.Details.Any(d => d.Contains("OK      ColorFilters")) && st.Details.Any(d => d.Contains("Nioh3EngineFix 2.0.16 (built Dec 18 2026)"))
                && back != null && back.Summary == st.Summary && back.ResultLogged
                && lgAct.Contains("[LAUNCH] Steam; enabled 2: Mods/Weather, Performance/EngineFix") && lgAct.Contains("[LAUNCH_RESULT] Last launch: 20/21 loaded")
                && lgAct.Contains("[LAUNCH_CRASH] Nioh3EngineFix-crash-20261218-120000.txt") && !lgAct.Contains("20200101"),
                "Last launch reads the loader log (only lines after the launch), mod log headers, *.skipped.txt and new crash files into '" + st.Summary + "'");
            Check(() => LaunchTracker.Short(st) == "Last launch: 20/21 loaded · 2 failed · 1 crash", "the footer shows only counts for the last launch ('" + LaunchTracker.Short(st) + "')");
            var none = LaunchTracker.Begin(settings, lg, "Nioh3.exe directly", false, new string[0], DateTime.UtcNow.AddMinutes(-5));
            LaunchTracker.Evaluate(lg, none, DateTime.UtcNow);
            Check(() => none.Status == "no-loader-log" && none.Summary.Contains("the mod loader did not write its log - mods did not load")
                && none.Details.Any(d => d.Contains("Nioh3Engine.log got no new lines")),
                "Last launch with no new loader lines after 4 minutes says the mod loader did not run");
            Check(() => LaunchTracker.Short(none) == "Last launch: mods did not load · 1 crash", "the footer says it plainly when the mod loader did not run ('" + LaunchTracker.Short(none) + "')");
            // report #304: the loader's Requires warning shows in Last launch (summary + a NEEDS detail line)
            var stReq = LaunchTracker.Begin(settings, lg, "Steam", false, new[] { "Mods/StyleMeter" }, DateTime.UtcNow.AddSeconds(-40));
            File.AppendAllText(Path.Combine(lg, "Nioh3Engine.log"),
                "12:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                + "12:00:00.010 [INF] Loader: Training off ([Mods] Training=0)\n"
                + "12:00:00.020 [INF] Loader: StyleMeter loaded + init (7)\n"
                + "12:00:00.030 [WRN] Loader: StyleMeter needs Training, which is off ([Mods] Training=0): StyleMeter does nothing this launch. Turn on Training in Mod Forge and restart\n"
                + "12:00:00.040 [INF] Loader: done: 1 of 2 modules loaded (0 from manifests)\n");
            LaunchTracker.Evaluate(lg, stReq, DateTime.UtcNow);
            Check(() => stReq.Unmet.SequenceEqual(new[] { "StyleMeter needs Training" }) && stReq.Summary.Contains("· StyleMeter needs Training (off) ·")
                && stReq.Details.Any(d => d.Contains("NEEDS   StyleMeter - needs Training, which is off ([Mods] Training=0) (it did nothing)"))
                && LaunchState.FromDict(stReq.ToDict()).Unmet.Count == 1,
                "Last launch shows a mod that loaded without what it Requires ('" + stReq.Summary + "')");

            // bundle: file tree with hashes (not for game package files), configs without secrets, dumps by name only, no user name
            Directory.CreateDirectory(Path.Combine(g, "Mods", "Weather"));
            File.WriteAllBytes(Path.Combine(g, "Mods", "Weather", "Weather.dll"), Encoding.ASCII.GetBytes("MZ-weather"));
            Directory.CreateDirectory(Path.Combine(g, "archive"));
            File.WriteAllBytes(Path.Combine(g, "archive", "archive_00.bin"), new byte[4096]);
            File.WriteAllBytes(Path.Combine(g, "Nioh3CrashDump.dmp"), new byte[2048]);
            File.WriteAllText(Path.Combine(g, "Mods", "Weather", "Weather.yaml"), "path: C:\\Users\\" + Environment.UserName + "\\x\nrain: 1\n");
            Directory.CreateDirectory(Path.Combine(g, "Performance", "EngineFix"));
            File.WriteAllText(Path.Combine(g, "Performance", "EngineFix", "Nioh3EngineFix.ini"), "[Report]\r\nInstallId=0123456789abcdef0123456789abcdef\r\nShareData=1\r\n");
            File.WriteAllText(Path.Combine(g, "Performance", "EngineFix", "Nioh3EngineFix-prev.log"), "[10:30:00.000] STALL: #1 no game frame for 30 s\n");  // #292
            var bundle = ReportBundleBuilder.Build(g, settings, "report text " + Environment.MachineName, 3);
            var entries = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(bundle.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) entries[e.FullName] = rd.ReadToEnd();
            string tree = entries.ContainsKey("tree.tsv") ? entries["tree.tsv"] : "";
            string weatherHash;
            using (var sha = System.Security.Cryptography.SHA256.Create()) weatherHash = BitConverter.ToString(sha.ComputeHash(Encoding.ASCII.GetBytes("MZ-weather"))).Replace("-", "").ToLowerInvariant();
            string engIni = entries.Keys.FirstOrDefault(k => k.EndsWith("Nioh3EngineFix.ini", StringComparison.OrdinalIgnoreCase));
            Check(() => !entries["manifest.txt"].Contains("%USERPROFILE%") && entries["manifest.txt"].Contains("mail addresses -> <mail>"),
                "manifest.txt names the marks the report really uses");
            Check(() => entries.ContainsKey("manifest.txt") && entries.ContainsKey("report.txt") && entries.ContainsKey("dumps.tsv")
                && tree.Contains("Mods\\Weather\\Weather.dll\t10\t") && tree.Contains(weatherHash)
                && System.Text.RegularExpressions.Regex.IsMatch(tree, @"archive\\archive_00\.bin\t4096\t[^\t]+\t\r\n")
                && entries["dumps.tsv"].Contains("Nioh3CrashDump.dmp\t2048") && !entries.Keys.Any(k => k.EndsWith(".dmp"))
                && entries.ContainsKey("configs/Mods/Weather/Weather.yaml") && entries["configs/Mods/Weather/Weather.yaml"].Contains("rain: 1")
                && engIni != null && !entries[engIni].Contains("0123456789abcdef0123456789abcdef") && entries[engIni].Contains("ShareData=1")
                && entries.ContainsKey("logs/Nioh3Engine.log") && entries.Keys.Any(k => k.StartsWith("activity/"))
                && entries.Keys.Any(k => k.EndsWith("Nioh3EngineFix-prev.log", StringComparison.OrdinalIgnoreCase) && entries[k].Contains("STALL: #1"))  // #292
                && entries.Values.All(v => !ShowsName(v, Environment.UserName) && !ShowsName(v, Environment.MachineName))
                && bundle.Preview.StartsWith("Included: system + game build, 3 mods (versions), last launch") && bundle.Preview.Contains("hashed")
                && bundle.Zip.LongLength <= ReportBundleBuilder.MaxZipBytes,
                "Report bundle: whole file tree with size/date and sha256 for mod files (none for game packages), configs without secrets, logs, dump names only, scrubbed, preview line");

            // whole logs (every mod's own log + its rotated .old.log under Mods\<mod>\), logs.tsv, REPORT_INDEX.json + SUMMARY.md
            string jsDir = Path.Combine(g, "Mods", "Jumpscare");
            Directory.CreateDirectory(jsDir);
            var jsLog = new StringBuilder();
            for (int i = 0; i < 3000; i++) jsLog.Append("[10:00:").Append((i % 60).ToString("00")).Append(".000] [jumpscare][info][rush] tick ").Append(i).Append("\n");
            jsLog.Append("[10:59:00.000] [jumpscare][warn][rush] spawn failed: boss table missing (C:\\Users\\" + Environment.UserName + "\\x)\n");
            File.WriteAllText(Path.Combine(jsDir, "Nioh3Jumpscare.log"), jsLog.ToString());
            File.WriteAllText(Path.Combine(jsDir, "Nioh3Jumpscare.old.log"), "[09:00:00.000] older generation\n");
            var b2 = ReportBundleBuilder.Build(g, settings, "report text", 3, "the boss rush spawn is broken", ReportBundleBuilder.MaxZipBytes);
            var e2 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var order2 = new List<string>();
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b2.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) { e2[e.FullName] = rd.ReadToEnd(); order2.Add(e.FullName); }
            string jsZip = "logs/Mods/Jumpscare/Nioh3Jumpscare.log";
            Dictionary<string, object> idx2 = null;
            try { idx2 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.DeserializeObject(e2["REPORT_INDEX.json"]) as Dictionary<string, object>; } catch { }
            var areaTab2 = idx2 != null && idx2.ContainsKey("area_table") ? idx2["area_table"] as object[] : null;
            var modTab2 = idx2 != null && idx2.ContainsKey("mod_table") ? idx2["mod_table"] as object[] : null;
            var third2 = idx2 != null && idx2.ContainsKey("modules") ? ((Dictionary<string, object>)idx2["modules"])["third_party"] as object[] : null;
            Check(() => order2.Count > 2 && order2[0] == "SUMMARY.md" && order2[1] == "REPORT_INDEX.json" && idx2 != null && Convert.ToInt32(idx2["schema"]) == 1
                && !idx2.ContainsKey("areas_ranked")
                && areaTab2 != null && areaTab2.Cast<Dictionary<string, object>>().Any(r => Convert.ToString(r["area"]) == "rush" && Convert.ToInt32(r["warnings"]) >= 1)
                && modTab2 != null && modTab2.Cast<Dictionary<string, object>>().Any(r => Convert.ToString(r["mod"]).Equals("jumpscare", StringComparison.OrdinalIgnoreCase) && Convert.ToInt32(r["warnings"]) >= 1)
                && third2 != null && third2.Cast<object>().Any(x => Convert.ToString(x) == "Mods/Weather/Weather.dll")
                && e2.ContainsKey(jsZip) && e2[jsZip].Length > 100000 && !e2[jsZip].Contains("bytes cut") && e2[jsZip].Contains("tick 0\n") && e2[jsZip].Contains("spawn failed")
                && e2.ContainsKey("logs/Mods/Jumpscare/Nioh3Jumpscare.old.log")
                && e2["logs.tsv"].StartsWith("path\tsize\tmodified_utc\tincluded_bytes\ttrimmed_bytes")
                && System.Text.RegularExpressions.Regex.IsMatch(e2["logs.tsv"], "(?m)^" + System.Text.RegularExpressions.Regex.Escape(jsZip) + "\t(\\d+)\t[^\t]+\t\\1\t0\r?$")
                && e2["SUMMARY.md"].Contains("\n| rush | ") && e2["SUMMARY.md"].Contains("## Counts by mod") && e2["REPORT_INDEX.json"].Contains("\"" + jsZip + ":3001\"") && !b2.Cut && b2.TrimmedLogs == 0
                && !ShowsName(e2["REPORT_INDEX.json"], Environment.UserName) && !ShowsName(e2["SUMMARY.md"], Environment.UserName),
                "Report bundle: every mod log whole (Mods\\Jumpscare\\Nioh3Jumpscare.log + .old.log), logs.tsv, SUMMARY.md + REPORT_INDEX.json first, counts by area/mod, third-party modules from the file tree, no user name");
            // over the upload limit: the big log is cut to head + tail and that is said in logs.tsv, the index and the summary
            var rnd = new Random(7);
            var big = new StringBuilder();
            while (big.Length < 4 * 1024 * 1024) { big.Append("[11:00:00.000] FileLinger: "); for (int i = 0; i < 24; i++) big.Append(rnd.Next().ToString("x8")); big.Append('\n'); }
            File.WriteAllText(Path.Combine(g, "Nioh3Big.log"), big.ToString());
            long cap = 2300L * 1024;
            var b3 = ReportBundleBuilder.Build(g, settings, "report text", 3, "", cap);
            var e3 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b3.Zip)))
                foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) e3[e.FullName] = rd.ReadToEnd();
            var bigRow = e3.ContainsKey("logs.tsv") ? e3["logs.tsv"].Split('\n').FirstOrDefault(l => l.StartsWith("logs/Nioh3Big.log\t")) : null;
            string[] bigCols = bigRow != null ? bigRow.TrimEnd('\r').Split('\t') : new string[0];
            Check(() => b3.Cut && b3.Zip.LongLength <= cap && b3.TrimmedLogs >= 1 && e3.ContainsKey("logs/Nioh3Big.log") && e3["logs/Nioh3Big.log"].Contains("bytes cut to fit the 10 MB upload limit")
                && bigCols.Length == 5 && long.Parse(bigCols[4]) > 0 && long.Parse(bigCols[3]) == 256 * 1024 + 2 * 1024 * 1024
                && e3.ContainsKey("REPORT_INDEX.json") && e3["REPORT_INDEX.json"].Contains("\"logs/Nioh3Big.log\"") && e3["REPORT_INDEX.json"].Contains("\"any\": true")
                && e3["SUMMARY.md"].Contains("TRIMMED to fit the upload limit: logs/Nioh3Big.log") && e3[jsZip].Contains("tick 0\n") && !e3[jsZip].Contains("bytes cut")
                && b3.Preview.Contains("cut to fit the 10 MB upload limit") && e3["manifest.txt"].Contains("cut to the first 256 KB + last 2048 KB"),
                "Report bundle over the upload limit: only the big log is cut (head 256 KB + tail 2 MB), listed in logs.tsv, REPORT_INDEX.json trimmed and SUMMARY.md; small logs stay whole");
            if (!b3.Cut || b3.Zip.LongLength > cap || !e3.ContainsKey("SUMMARY.md"))
                Note("  big-log bundle: cut=" + b3.Cut + " zip=" + b3.Zip.LongLength + " trimmed=" + b3.TrimmedLogs + " row=" + bigRow + " entries=" + string.Join(",", e3.Keys.Take(12).ToArray()));
            File.Delete(Path.Combine(g, "Nioh3Big.log"));

            // 2.0.28: Nioh3PlayerLog.txt (+ .txt.old) always rides along, only its newest part, its lines tagged [playerlog]
            {
                var pl = new StringBuilder();
                for (int i = 0; pl.Length < 3 * 1024 * 1024; i++)
                    pl.Append("12:").Append((i / 60 % 60).ToString("00")).Append(':').Append((i % 60).ToString("00")).Append(".000  +").Append((i * 1000).ToString().PadRight(7)).Append(" PAD  down A  | 61 fps 16.4 ms\n");
                pl.Append("12:59:59.000  +1       LOG  the newest line\n");
                File.WriteAllText(Path.Combine(g, "Nioh3PlayerLog.txt"), pl.ToString());
                File.WriteAllText(Path.Combine(g, "Nioh3PlayerLog.txt.old"), "11:00:00.000  +0       HITSTOP  start  act 0x61D7  speed 0.30  | fps 80\n");
                var b4 = ReportBundleBuilder.Build(g, settings, "report text", 3);
                var e4 = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                using (var zr = new System.IO.Compression.ZipArchive(new MemoryStream(b4.Zip)))
                    foreach (var e in zr.Entries) using (var rd = new StreamReader(e.Open())) e4[e.FullName] = rd.ReadToEnd();
                string plZip = "logs/Nioh3PlayerLog.txt", plOld = "logs/Nioh3PlayerLog.txt.old";
                Dictionary<string, object> idx4 = null;
                try { idx4 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.DeserializeObject(e4["REPORT_INDEX.json"]) as Dictionary<string, object>; } catch { }
                var files4 = idx4 != null && idx4.ContainsKey("files") ? ((object[])idx4["files"]).Cast<Dictionary<string, object>>().ToList() : new List<Dictionary<string, object>>();
                var plRow = e4.ContainsKey("logs.tsv") ? e4["logs.tsv"].Split('\n').FirstOrDefault(l => l.StartsWith(plZip + "\t")) : null;
                string[] plCols = plRow != null ? plRow.TrimEnd('\r').Split('\t') : new string[0];
                Check(() => e4.ContainsKey(plZip) && e4[plZip].StartsWith("...(") && e4[plZip].TrimEnd().EndsWith("LOG  the newest line")
                    && Encoding.UTF8.GetByteCount(e4[plZip]) <= 2048 * 1024 + 400
                    && e4.ContainsKey(plOld) && e4[plOld].Contains("HITSTOP  start")
                    && plCols.Length == 5 && long.Parse(plCols[3]) + long.Parse(plCols[4]) == long.Parse(plCols[1]) && long.Parse(plCols[4]) > 0
                    && files4.Count(f => Convert.ToString(f["path"]).Contains("Nioh3PlayerLog.txt") && Convert.ToString(f["mod"]) == "playerlog") == 2
                    && files4.Where(f => Convert.ToString(f["path"]).Contains("Nioh3PlayerLog.txt")).All(f => Convert.ToInt32(f["errors"]) + Convert.ToInt32(f["warnings"]) == 0)
                    && e4["manifest.txt"].Contains("Nioh3PlayerLog.txt (+ .old)") && !b4.Cut && b4.TrimmedLogs == 0 && e4[jsZip].Contains("tick 0\n")
                    && b4.Zip.LongLength <= ReportBundleBuilder.MaxZipBytes,
                    "Report bundle: Nioh3PlayerLog.txt + .txt.old (game root) always included, newest 2 MB only from a whole line, logs.tsv, index mod 'playerlog', other logs stay whole");
                if (!e4.ContainsKey(plZip)) Note("  player-log bundle entries: " + string.Join(",", e4.Keys.Take(20).ToArray()));
                File.Delete(Path.Combine(g, "Nioh3PlayerLog.txt"));
                File.Delete(Path.Combine(g, "Nioh3PlayerLog.txt.old"));
            }

            // send with a site that takes attachments: report json, then the zip in parts with token + sha headers
            var site = new MockReportSite();
            string ini = Path.Combine(g, "Mods", "Tools", "Reports", "Nioh3Reports.ini");
            Directory.CreateDirectory(Path.GetDirectoryName(ini));
            File.WriteAllText(ini, "[Report]\r\nShareData=1\r\nReportUrl=http://127.0.0.1:" + site.Port + "/api/report\r\n");
            site.Replies.Enqueue(Tuple.Create(202, "{\"ok\":true,\"stored\":1,\"ref\":\"#900\",\"attach\":{\"url\":\"/api/report-attach\",\"token\":\"#900.1.abc\",\"max_bytes\":10485760,\"part_bytes\":65536}}"));
            for (int i = 0; i < 200; i++) site.Replies.Enqueue(Tuple.Create(200, "{\"ok\":true}"));
            var origin = new ReportSender.Origin { Window = "Report a problem window", Button = "header Report issue button", Settings = settings };
            var sent = ReportSender.Send(g, lib, null, "Something else", "game froze", "", null, true, origin, "Included: test preview");
            site.L.Stop();
            var parts = site.Got.Skip(1).ToList();
            var rawParts = site.Raw.Skip(1).ToList();
            byte[] joined = rawParts.SelectMany(x => x).ToArray();
            var body0 = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 22 }.DeserializeObject(site.Got[0].Item3) as Dictionary<string, object>;
            string snap = body0 != null ? Convert.ToString(body0["snapshot"]) : "";
            Check(() => sent.Ok && sent.BundleSent && sent.Status.StartsWith("Sent. Thank you! Reference #900 (+ logs bundle ") && parts.Count >= 1
                && parts.All(x => x.Item1.StartsWith("POST /api/report-attach ") && x.Item2["X-Attach-Token"] == "#900.1.abc" && x.Item2["X-Attach-Part"].EndsWith("/" + parts.Count)
                    && x.Item2["X-Nioh3-Install"] == site.Got[0].Item2["X-Nioh3-Install"] && x.Item2["Content-Type"] == "application/zip")
                && rawParts.All(x => x.Length <= 65536) && joined.Length == sent.BundleBytes && joined.Length > 4 && joined[0] == (byte)'P' && joined[1] == (byte)'K',
                "Report uploads the logs bundle in parts to /api/report-attach with the token, part and sha256 headers (" + parts.Count + " parts)");
            Check(() => snap.Contains("Source: Mod Forge " + (ForgePath.Windows ? "Windows" : "Linux") + " - Report a problem window (header Report issue button)") && snap.Contains("Game build: Nioh3.exe")
                && snap.Contains("Folder layout: layout 2") && snap.Contains("-- included (what the player saw before sending) --\r\nIncluded: test preview")
                && snap.Contains("-- last launch --") && snap.Contains("-- clash / loader state --") && snap.Contains("-- last import attempts (UTC) --")
                && snap.Contains("[IMPORT_REJECT] inside-mod") && snap.Contains("[REPORT_SEND_START] Report a problem window (header Report issue button)")
                && snap.Contains("-- Mod Forge crash logs") && snap.StartsWith(ReportSender.SummaryHeader + "\r\n# Report summary")
                && snap.Contains("\r\n\r\nNioh 3 Mod Forge report\r\n"),
                "Report text opens with the bundle's SUMMARY.md, says where it was filed from and carries build, layout, last launch, clash/loader state, import attempts and the report's own filing");
        }

        // What a report says about the PC and the mods, in classic and tidy.
        static void ReportFactChecks(string temp) {
            byte[] pe = new byte[0x60];  // the smallest file with a build date: 2021-01-14
            pe[0] = (byte)'M'; pe[1] = (byte)'Z'; pe[0x3C] = 0x40; pe[0x40] = (byte)'P'; pe[0x41] = (byte)'E';
            BitConverter.GetBytes(1610600000u).CopyTo(pe, 0x48);
            foreach (string layout in new[] { "", "Nioh3Engine/" }) {
                var game = new FakeGame(temp, "FactGame" + layout.Trim('/'));
                game.Put("Nioh3Engine.asi", "loader");
                game.Put(layout + "Common/Core.dll", "CORE");
                foreach (string mod in new[] { "Stated", "Dated" }) {
                    game.Put(layout + "Mods/" + mod + "/" + mod + ".dll", "");
                    File.WriteAllBytes(game.At(layout + "Mods/" + mod + "/" + mod + ".dll"), pe);
                    game.Put(layout + "Mods/" + mod + "/manifest.ini", "[Mod]\r\nName=" + mod + "\r\nDll=" + mod + ".dll\r\n" + (mod == "Stated" ? "Version = 1.5.6\r\n" : ""));
                }
                File.WriteAllBytes(game.At("LootFilter.asi.shrine-off"), pe);
                string text = ReportSender.BuildSnapshot(game.Dir, new Library(game.Dir), null, null, null);
                Check(() => text.Contains("] Mods/Stated  v1.5.6\r\n") && text.Contains("] Mods/Dated  built 2021-01-14\r\n") && text.Contains("[OFF] LootFilter.asi  built 2021-01-14\r\n"),
                    "Report: every mod with its version or build date, found from the game folder (" + (layout == "" ? "classic" : "tidy") + ")");
            }
        }

        // What is in a built bundle: name -> text, in the order of the zip.
        static List<KeyValuePair<string, string>> Unzip(byte[] zip) {
            var all = new List<KeyValuePair<string, string>>();
            using (var z = new ZipArchive(new MemoryStream(zip), ZipArchiveMode.Read))
                foreach (var e in z.Entries)
                    using (var r = new StreamReader(e.Open(), Encoding.UTF8)) all.Add(new KeyValuePair<string, string>(e.FullName, r.ReadToEnd()));
            return all;
        }

        // SUMMARY.md and REPORT_INDEX.json: a crash of Mod Forge counts, what the report text itself says does not.
        static void ReportCountChecks(string temp) {
            var game = new FakeGame(temp, "CountGame");
            string settings = Path.Combine(temp, "count-state", "game-folder.txt");
            string own = "Nioh 3 Mod Forge report\n[10:00:00.000] [enginefix][err][crash] failed: only told in the report text\n";
            var none = Unzip(ReportBundleBuilder.Build(game.Dir, settings, own, 0).Zip).ToDictionary(e => e.Key, e => e.Value);
            Check(() => none["REPORT_INDEX.json"].Contains("\"via\": \"" + (ForgePath.Windows ? "modforge" : "modforge-linux") + "\""), "Report index: via tells the Windows and the Linux Mod Forge apart");
            Check(() => none["report.txt"].Contains("only told in the report text") && none["REPORT_INDEX.json"].Contains("\"report.txt\"")
                && !none["REPORT_INDEX.json"].Contains("only told") && !none["SUMMARY.md"].Contains("only told"),
                "Report index: an error told in the report text itself is not counted, also when there is no log");
            CrashRecord made;
            try { throw new InvalidOperationException("the made-up window broke"); } catch (Exception ex) { made = CrashGuard.RecordCrash(settings, null, "mods", ex); }
            string name = "crashes/mod-forge/" + Path.GetFileName(made.CrashLogPath);
            var one = Unzip(ReportBundleBuilder.Build(game.Dir, settings, own, 0).Zip).ToDictionary(e => e.Key, e => e.Value);
            Check(() => one[name].Contains("the made-up window broke") && one["logs.tsv"].Contains(name + "\t" + new FileInfo(made.CrashLogPath).Length + "\t")
                && one["REPORT_INDEX.json"].Contains("\"" + name + ":") && one["REPORT_INDEX.json"].Contains("System.InvalidOperationException")
                && one["SUMMARY.md"].Contains("System.InvalidOperationException (`" + name + ":"), "Report index: Mod Forge's own crash logs are counted, with file and line, and listed in logs.tsv");
            File.AppendAllText(made.CrashLogPath, "--- Recent Activity Log ---\r\n2026-01-02 03:04:05 [ERROR] an error of another day\r\n");
            var two = Unzip(ReportBundleBuilder.Build(game.Dir, settings, own, 0).Zip).ToDictionary(e => e.Key, e => e.Value);
            Check(() => two[name].Contains("an error of another day") && two["REPORT_INDEX.json"].Contains("System.InvalidOperationException") && !two["REPORT_INDEX.json"].Contains("an error of another day"),
                "Report index: the activity lines a crash log quotes are not counted a second time");
        }

        // The system line: distro, kernel and Proton on Linux, each only when it is known; never the PC's name.
        static void ReportSystemChecks(string temp) {
            var pc = new FakeGame(temp, "SystemLine");
            pc.Put("os-release", "NAME=Koi\nPRETTY_NAME=\"Koi Linux 43\"\nID=koi\nID_LIKE=\"carp\"\n");
            pc.Put("kernel", "6.17.7-koi1.x86_64\n");
            pc.Put("steamapps/common/Nioh3/Nioh3.exe", "EXE");
            string root = pc.At("steamapps/common/Nioh3"), release = pc.At("os-release"), kernel = pc.At("kernel"), version = "steamapps/compatdata/3681010/version";
            var set = new Dictionary<string, string>();
            Func<string, string> env = n => { string v; return set.TryGetValue(n, out v) ? v : null; };
            Func<string> line = () => GameFacts.LinuxOs(release, kernel, root, env);
            string bare = line(), nothing = GameFacts.LinuxOs(pc.At("none"), pc.At("none"), null, env);
            set["PROTON_VERSION"] = "9.0-4"; string named = line();
            set["STEAM_COMPAT_TOOL_PATHS"] = "/games/Steam/common/Proton - Experimental:/games/Steam/common/Runtime"; string tool = line();
            pc.Put(version, "10.0-2\n"); string prefix = line();
            pc.Put(version, "GE-Proton10-25\n"); string ge = line();
            Check(() => bare == "Koi Linux 43, kernel 6.17.7-koi1.x86_64" && nothing == "Linux" && named == bare + ", Proton 9.0-4" && tool == bare + ", Proton - Experimental"
                && prefix == bare + ", Proton 10.0-2" && ge == bare + ", GE-Proton10-25",
                "Report system line on Linux: distro, kernel, and the Proton that ran the game when it is known (" + ge + ")");
            ForgeScrub.UserOverride = "koi";
            string same = line();
            ForgeScrub.UserOverride = null;
            Check(() => same == "Linux like carp, kernel 6.17.7-koi1.x86_64, GE-Proton10-25", "Report system line: an account named like the system still gives no name away (" + same + ")");
            if (ForgePath.Windows) return;
            string os = GameFacts.Os(root), text = ReportSender.BuildSnapshot(root, new Library(root), null, null, null);
            string index = Unzip(ReportBundleBuilder.Build(root, Path.Combine(temp, "system-state", "game-folder.txt"), text, 0).Zip).First(e => e.Key == "REPORT_INDEX.json").Value;
            CrashRecord made;
            try { throw new InvalidOperationException("made up"); } catch (Exception ex) { made = CrashGuard.RecordCrash(Path.Combine(temp, "system-state", "game-folder.txt"), root, "mods", ex); }
            Check(() => os.EndsWith(", GE-Proton10-25") && text.Contains("\r\nOS: " + os + " (64-bit, ") && index.Contains("\"os\": \"" + os + "\"") && File.ReadAllText(made.CrashLogPath).Contains("OS:         " + os + "\r\n")
                && !ShowsName(os, Environment.MachineName),
                "Report, its index and a crash log name the Linux system, without the PC's name");
        }

        // Over the limit even with every log cut: the summary and the index are what a reader needs first, so they stay.
        static void ReportTooBigChecks(string temp) {
            var game = new FakeGame(temp, "BigReport");
            game.Put("Performance/EngineFix/Nioh3EngineFix.log", "[10:00:00.000] [enginefix][err][crash] failed: the made-up bridge\n");
            var b = ReportBundleBuilder.Build(game.Dir, Path.Combine(temp, "big-state", "game-folder.txt"), "the report text", 0, "it broke", 100 * 1024);
            var all = Unzip(b.Zip);
            Check(() => string.Join(" ", all.Select(e => e.Key)) == "SUMMARY.md REPORT_INDEX.json manifest.txt report.txt" && b.Zip.LongLength < 100 * 1024 && b.Cut
                && all[0].Value.Contains("the made-up bridge") && all[0].Value.Contains("only the report text is in it") && all[1].Value.Contains("the made-up bridge") && all[1].Value.Contains("\"player_text\": \"it broke\"")
                && all[2].Value.Contains("bundle cut to the report text and its summary") && all[3].Value == "the report text",
                "Report over the limit with every log cut: SUMMARY.md and REPORT_INDEX.json still come first, made from the logs that had to stay out");
        }
    }
}
