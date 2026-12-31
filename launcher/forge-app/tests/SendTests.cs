using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>
/// The real Send button, against a site that is this test. Nothing here may ever reach the real one, so every test gives the
/// core the address of this test through the setting the game has for it, and goes on only when the core would send there and nowhere else.
/// </summary>
public class SendTests {
    /// <summary>Throws unless the core would send to this address, which is on this PC, and may send nowhere else.</summary>
    static void OnlyHere(string root, string address) {
        Isolation.Check();
        string now = ReportSender.ReadConfig(root).Url;  // the core reads it again for every report
        if (now != address + "/api/report" || !Uri.TryCreate(now, UriKind.Absolute, out var to) || to.Scheme != "http" || to.Host != "127.0.0.1")
            throw new InvalidOperationException("The sending is not tested: the core would use " + now);
        if (Real.Append("http://192.0.2.1/api/report").Any(u => ForgeNet.Allowed(new Uri(u)))) throw new InvalidOperationException("The sending is not tested: the core could reach the internet.");
    }

    /// <summary>The real report site, and the ways to write it.</summary>
    static readonly string[] Real = [ReportSender.DefaultBase + "/api/report", ReportSender.DefaultBase.Replace("https://", "http://") + "/api/report", ReportSender.DefaultBase.ToUpperInvariant() + "/api/report-attach"];

    static void Point(MadeUpGame game, string setting) {
        string ini = game.At(Path.Combine("Mods", "Tools", "Reports", "Nioh3Reports.ini"));
        Directory.CreateDirectory(Path.GetDirectoryName(ini)!);
        File.WriteAllText(ini, "[Report]\n" + setting + "\n");
    }

    sealed record Asked(string Path, string Type, Dictionary<string, string> Headers, byte[] Body);

    /// <summary>The report site, on this PC only.</summary>
    sealed class Site : IDisposable {
        readonly HttpListener listener = new();
        public ConcurrentQueue<Asked> Got { get; } = [];
        public string Address { get; }

        /// <param name="answer">Status and text for the report itself. The parts of the logs are always taken.</param>
        public Site(int status, Func<string, string> answer) {
            Address = "http://127.0.0.1:" + FreePort();
            listener.Prefixes.Add(Address + "/");
            listener.Start();
            _ = Task.Run(async () => {
                while (listener.IsListening) {
                    HttpListenerContext it;
                    try { it = await listener.GetContextAsync(); } catch (Exception error) when (error is HttpListenerException or ObjectDisposedException) { return; }
                    using var body = new MemoryStream();
                    await it.Request.InputStream.CopyToAsync(body);
                    string path = it.Request.Url!.AbsolutePath;
                    Got.Enqueue(new Asked(path, it.Request.ContentType ?? "", it.Request.Headers.AllKeys.ToDictionary(k => k!, k => it.Request.Headers[k]!), body.ToArray()));
                    bool report = path == "/api/report";
                    byte[] reply = Encoding.UTF8.GetBytes(report ? answer(Address) : "{}");
                    it.Response.StatusCode = report ? status : 200;
                    it.Response.OutputStream.Write(reply);
                    it.Response.Close();
                }
            });
        }

        public void Dispose() => listener.Close();
    }

    static int FreePort() {
        var free = new TcpListener(IPAddress.Loopback, 0);
        free.Start();
        try { return ((IPEndPoint)free.LocalEndpoint).Port; } finally { free.Stop(); }
    }

    /// <summary>The core makes every request in ForgeNet.Request. It refuses the real site before there is a request, so nothing is sent here
    /// even when this test fails.</summary>
    [AvaloniaFact]
    public void The_real_report_site_cannot_be_called_from_the_tests() {
        Isolation.Check();
        Assert.All(Real, address => {
            var refused = Assert.Throws<WebException>(() => ForgeNet.Request(new Uri(address)));
            Assert.Equal(WebExceptionStatus.RequestCanceled, refused.Status);
            Assert.Contains("only reach this PC", refused.InnerException!.Message);
        });
        // The same through the sender itself, which is safe now: the lines above have shown that no request is made.
        var sent = ReportSender.Post(Real[0], "", "", "{}");
        Assert.False(sent.Ok);
        Assert.Contains("only reach this PC", sent.NetDetail);
    }

    [AvaloniaFact]
    public void No_report_is_tried_when_the_core_would_send_it_elsewhere() {
        using var game = Isolation.Game(false);
        const string Here = "http://127.0.0.1:9";
        void Refused(string address = Here) => Assert.Throws<InvalidOperationException>(() => OnlyHere(game.Folder, address));
        Refused();  // no setting: the core would use the real site
        foreach (string elsewhere in new[] { ReportSender.DefaultBase, "http://127.0.0.1.example.com", "http://127.0.0.1:9@example.com", "https://127.0.0.1:9" }) {
            Point(game, "ReportUrl=" + elsewhere + "/api/report");
            Refused();
            Refused(elsewhere);  // also when it is the one that was asked for
        }
        Point(game, "ReportUrl=http://127.0.0.1:8/api/report");  // another program on this PC
        Refused();
        Point(game, "ReportUrl=" + Here + "/api/report");
        OnlyHere(game.Folder, Here);
    }

    /// <summary>What the made-up game knows about its player. None of it may be in a report.</summary>
    static readonly string[] Private = ["/home/tomoe.gozen", @"C:\Users\Tomoe", "76561198000000001", Isolation.Home, Environment.UserName, Environment.MachineName];

    /// <summary>The form with a text in it, one click before it is sent to this address.</summary>
    static (MainWindow Window, Desk Forge, ReportCard Card, ReportForm Form) Ready(string address) {
        var (window, forge) = Setup.Open(1280);
        Point(forge.Game, "ReportUrl=" + address + "/api/report");
        File.AppendAllText(forge.Game.At("Nioh3Engine.log"), string.Concat(Private.Select(p => "[00:00:03] Loader: made up, found at " + p + "/mods\n")));
        OnlyHere(forge.Session.Root, address);
        var form = ShellTests.OpenReport(window, forge);
        var card = window.Dialogs.Seen<ReportCard>().Single();
        if (!form.Share) Hands.Click(window, card.Named<CheckBox>("Share"));
        card.Named<TextBox>("Problem").Focus();  // the click on the box took the keyboard
        window.KeyTextInput("The camera turns.");
        Setup.Settle();
        return (window, forge, card, form);
    }

    static void Press(MainWindow window, ReportCard card) => Hands.Click(window, card.Named<Button>("Send"));

    /// <summary>Everything that can be read in a request: its headers, its text, and every file of its zip.</summary>
    static string Read(Asked it) {
        var all = new StringBuilder(it.Path + "\n" + string.Join("\n", it.Headers.Select(h => h.Key + ": " + h.Value)) + "\n");
        if (it.Type != "application/zip") return all.Append(Regular(Encoding.UTF8.GetString(it.Body))).ToString();
        using var zip = new ZipArchive(new MemoryStream(it.Body));
        foreach (var entry in zip.Entries) {
            using var text = new StreamReader(entry.Open());
            all.Append(entry.FullName + "\n" + Regular(text.ReadToEnd()) + "\n");
        }
        return all.ToString();
    }
    static string Regular(string text) => text.Replace(@"\\", @"\").Replace(@"\/", "/");

    [AvaloniaFact]
    public void A_report_is_sent_and_nothing_in_it_tells_who_the_player_is() {
        using var site = new Site(200, own => "{\"ref\":\"N3-4242\",\"attach\":{\"url\":\"" + own + "/api/report-attach\",\"token\":\"made-up\",\"part_bytes\":3000000,\"max_bytes\":10000000}}");
        var (window, forge, card, form) = Ready(site.Address);
        window.Dialogs.Named<TextBox>("Contact").Text = "a made-up contact";
        forge.Hold();
        Press(window, card);
        Assert.True(form.Sending);
        Assert.StartsWith("Sending", card.Named<TextBlock>("Status").Text);
        Assert.False(card.Named<Button>("Send").IsEffectivelyEnabled);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(window.Dialogs.IsOpen);
        Assert.Empty(site.Got);
        forge.LetGo();

        Assert.True(form.Sent, form.StatusText);
        Assert.StartsWith("Sent. Thank you! Reference N3-4242 (+ logs bundle ", form.StatusText);
        Assert.Equal(form.StatusText, card.Named<TextBlock>("Status").Text);
        Assert.Equal("Sent", card.Named<Button>("Send").Content);
        Assert.False(card.Named<Button>("Send").IsEffectivelyEnabled);
        Assert.Equal(form.StatusText, forge.Screens.Message);

        var got = site.Got.ToArray();
        Assert.Equal(["/api/report", "/api/report-attach"], got.Select(g => g.Path));
        using (var body = JsonDocument.Parse(got[0].Body)) {
            string said = body.RootElement.GetProperty("player_text").GetString()!;
            Assert.Contains("The camera turns.", said);
            Assert.Contains("a made-up contact", said);
            Assert.Equal(OperatingSystem.IsWindows() ? "modforge" : "modforge-linux", body.RootElement.GetProperty("via").GetString());
        }
        string all = string.Join("\n", got.Select(Read));
        Assert.Contains("Loader: made up, found at", all);  // the log with the names in it did go along
        foreach (string name in Private.Where(n => n.Length > 0)) {
            int at = all.IndexOf(name, StringComparison.OrdinalIgnoreCase);
            Assert.True(at < 0, "\"" + name + "\" is in what was sent: ..." + (at < 0 ? "" : all[Math.Max(0, at - 80)..Math.Min(all.Length, at + 80)]));
        }
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    static void Kept(Desk forge, string status) {
        string copy = status.Split("Saved a copy: ")[1].Split(' ')[0].TrimEnd('.');
        string file = Assert.Single(Directory.GetFiles(forge.Game.Folder, "report-*-modforge.json", SearchOption.AllDirectories));
        Assert.EndsWith(Path.GetFileName(file), copy.Replace('\\', '/'));
        Assert.Contains("The camera turns.", File.ReadAllText(file));
        Assert.Contains("(+ logs bundle ", status);
        Assert.Single(Directory.GetFiles(Path.GetDirectoryName(file)!, "*report-*-modforge.zip"));  // on Linux the core puts "Nioh3Reports\" into its name
    }

    [AvaloniaTheory]
    [InlineData(500, "{\"error\":\"made-up trouble\"}", "Not sent: site answered 500: made-up trouble. Saved a copy: ")]
    [InlineData(429, "{}", "Not sent: too many reports, try again in a few minutes. Saved a copy: ")]
    public void A_site_that_answers_with_an_error_is_said_and_the_report_is_kept(int status, string answer, string says) {
        using var site = new Site(status, _ => answer);
        var (window, forge, card, form) = Ready(site.Address);
        Press(window, card);
        Assert.False(form.Sent);
        Assert.StartsWith(says, card.Named<TextBlock>("Status").Text);
        Assert.Equal("/api/report", Assert.Single(site.Got).Path);
        Kept(forge, form.StatusText);
        Assert.True(card.Named<Button>("Send").IsEffectivelyEnabled);  // it can be tried again
        Assert.Contains("The camera turns.", form.Text);
        window.Close();
    }

    [AvaloniaFact]
    public void A_site_that_is_not_there_is_said_and_the_report_is_kept() {
        var (window, forge, card, form) = Ready("http://127.0.0.1:" + FreePort());
        Press(window, card);
        Assert.False(form.Sent);
        Assert.StartsWith("Not sent: couldn't reach the report site: ", card.Named<TextBlock>("Status").Text);
        Kept(forge, form.StatusText);
        Assert.Equal(form.StatusText, forge.Screens.Message);
        window.Close();
    }

    [AvaloniaFact]
    public void Without_sharing_nothing_is_sent() {
        using var site = new Site(200, _ => "{}");
        var (window, forge, card, form) = Ready(site.Address);
        Hands.Click(window, card.Named<CheckBox>("Share"));
        Assert.False(form.Share);
        Assert.False(card.Named<Button>("Send").IsEffectivelyEnabled);
        Press(window, card);
        form.Send();
        Setup.Settle();
        Assert.StartsWith("Tick 'Attach logs and diagnostics' to send", card.Named<TextBlock>("Status").Text);
        Assert.False(form.Sent || form.Sending);
        Assert.Empty(site.Got);
        Assert.Empty(Directory.GetFiles(forge.Game.Folder, "report-*", SearchOption.AllDirectories));
        window.Close();
    }
}
