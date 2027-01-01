using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The frame of the core on the screen: the More menu, updates, a crash, a report and the last launch. All answers are made up.</summary>
public class ShellTests {
    static void ClickText(Window window, string text) => Hands.Click(window, window.Seen<Button>().First(b => Equals(b.Content, text)));
    static Rect Place(Window window, Control what) => new(what.TranslatePoint(default, window)!.Value, what.Bounds.Size);
    static string? Here(Window window) => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) : null;
    static string State(Desk forge, string file) => Path.Combine(Path.GetDirectoryName(forge.Game.Settings)!, file);

    public static void FindUpdates(Desk forge) { forge.Shell.Updates.Check(true, "both"); Setup.Settle(); }

    /// <summary>The game was started through Mod Forge, and its loader has written what it loaded.</summary>
    public static void Launch(Desk forge) {
        forge.Shell.Launch();
        Setup.Settle();
        forge.Game.Started();
        forge.Shell.Tick();
        Setup.Settle();
    }

    /// <summary>These programs are said to be the game while something is done.</summary>
    public static void WithGame(int[] pids, Action act) {
        var before = LiveBridge.GamePidsOverride;
        try { LiveBridge.GamePidsOverride = () => pids; act(); }
        finally { LiveBridge.GamePidsOverride = before; }
    }

    // ---- the More menu

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void The_whole_menu_is_used_with_keys_only(double width, double height) {
        var (window, forge) = Setup.Open(width, height);
        window.Named<Button>("More").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        var want = forge.Shell.Menu.Where(m => !m.IsLine && m.Enabled).Select(m => m.Text).ToList();
        var found = new List<string>();
        for (int i = 0; i < 60 && found.Count < want.Count; i++) {
            if (Here(window) is { } name && !found.Contains(name) && want.Contains(name)) found.Add(name);
            Hands.Press(window, PhysicalKey.ArrowDown);
        }
        Assert.Equal(want, found);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.DoesNotContain(window.Seen<Button>(), b => b.DataContext is ForgeMenuItem);
        Assert.True(window.Named<Button>("More").IsFocused);
        window.Close();
    }

    [AvaloniaFact]
    public void Auto_fix_and_sound_leave_the_menu_open_with_the_keyboard_on_their_line() {
        var (window, forge) = Setup.Open(1280);
        window.Named<Button>("More").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Button Line(string start) => window.Seen<Button>().First(b => b.DataContext is ForgeMenuItem m && m.Text.StartsWith(start));
        foreach (string start in new[] { "Auto-fix ASI / dinput8: ", "Sound: " }) {
            Line(start).Focus();
            Hands.Press(window, PhysicalKey.Enter);
            Assert.Equal(start + "Off", Here(window));
            Assert.Equal(Look.Find<Avalonia.Media.IBrush>("textDim"), Line(start).Seen<TextBlock>().First().Foreground);
            Hands.Press(window, PhysicalKey.Enter);
            Assert.Equal(start + "On", Here(window));
            Hands.Click(window, Line(start));
            Assert.Equal(start + "Off", ((ForgeMenuItem)Line(start).DataContext!).Text);
        }
        var saved = ForgePrefs.Load(forge.Game.Settings);
        Assert.False(saved.AutoFixLoader || saved.SoundEnabled);
        Hands.Click(window, Line("Refresh list"));  // the others close it
        Assert.DoesNotContain(window.Seen<Button>(), b => b.DataContext is ForgeMenuItem);
        window.Close();
    }

    [AvaloniaFact]
    public void The_menu_key_leads_to_its_row_and_the_folder_and_the_source_are_opened() {
        var (window, forge) = Setup.Open(1280);
        Pretend.Opened.Clear();
        Hands.Click(window, window.Named<Button>("More"));
        Assert.True(window.Shows(forge.Game.Folder));
        Hands.Click(window, window.Seen<Button>().First(b => AutomationProperties.GetName(b) == "In-game menu:"));
        Assert.Equal(ForgeLink.Hotkeys, forge.Shell.Page);
        Assert.Equal(HotkeysPageTests.Menu, forge.Hotkeys.Shown.Name);
        Assert.True(window.Named<Views.HotkeysPage>("HotkeysView").Named<LongList>("List").ContainerFromItem(forge.Hotkeys.Shown)!.Seen<Glow>().Single().IsLit);
        forge.Shell.Menu.Choose("Open game folder");
        forge.Shell.Menu.Choose("Source");
        Assert.Equal([forge.Game.Folder, "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge"], Pretend.Opened);
        window.Close();
    }

    [AvaloniaFact]
    public void Without_a_game_folder_the_menu_says_so() {
        var (window, forge) = Setup.Open(1280, open: false);
        Hands.Click(window, window.Named<Button>("More"));
        Assert.True(window.Shows("No Nioh 3 folder selected — click Choose folder"));
        Assert.False(window.Seen<Button>().First(b => AutomationProperties.GetName(b) == "Launch Vanilla").IsEffectivelyEnabled);
        Assert.False(window.Shows(forge.Shell.GameVersionsTitle));
        Assert.False(window.Named<Button>("Install").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void Launch_Vanilla_sets_the_loader_aside_and_Restore_Mods_brings_it_back() {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Menu.Choose("Launch Vanilla");
        Assert.False(File.Exists(Path.Combine(forge.Game.Folder, "Nioh3Engine.asi")), forge.Screens.Message);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Nioh3Engine.asi.shrine-vanilla-off")));  // the names the old apps use too
        Assert.True(File.Exists(forge.Game.At("shrine-vanilla.json")));
        Hands.Click(window, window.Named<Button>("More"));
        var back = window.Seen<TextBlock>().First(t => t.Text == "Restore Mods");
        Assert.Equal(Look.Find<Avalonia.Media.IBrush>("warnTag"), back.Foreground);
        Hands.Click(window, back);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Nioh3Engine.asi")), forge.Screens.Message);
        Assert.False(File.Exists(forge.Game.At("shrine-vanilla.json")));
        Assert.Contains(forge.Shell.Menu, m => m.Text == "Launch Vanilla");
        window.Close();
    }

    // ---- updates

    /// <summary>What the core does when an update of Mod Forge fails.</summary>
    internal static void FailUpdate(Desk forge, string why) {
        typeof(ForgeUpdates).GetMethod("Failed", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.DeclaredOnly)!.Invoke(forge.Shell.Updates, [why]);
        Setup.Settle();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void A_failed_update_says_why_under_its_title_until_it_is_closed(double width, double height) {
        const string why = "The new Mod Forge did not start (it ended at its start). The version you had is back.";
        var (window, forge) = Setup.Open(width, height);
        var banner = window.Named<Border>("UpdateBanner");
        FailUpdate(forge, why);
        Setup.Settle();
        Assert.True(banner.Shows("Mod Forge was not updated"));
        Assert.True(banner.Shows(why));
        Assert.False(window.Named<Button>("ChangesButton").IsVisible);  // there are none
        Assert.All(banner.Seen<Button>(), b => Assert.True(new Rect(window.ClientSize).Contains(Place(window, b)), b.Content + " is inside the window"));
        Hands.Click(window, banner.Seen<Button>().First(b => Equals(b.Content, "Dismiss")));
        Assert.False(banner.IsVisible);
        FindUpdates(forge);  // an offer has changes and no reason
        Setup.Settle();
        Assert.True(window.Named<Button>("ChangesButton").IsVisible);
        Assert.False(banner.Shows(why));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void The_update_banner_has_both_updates_and_the_changes(double width, double height) {
        var (window, forge) = Setup.Open(width, height);
        var banner = window.Named<Border>("UpdateBanner");
        Assert.False(banner.IsVisible);
        Hands.Click(window, window.Named<Button>("More"));
        Hands.Click(window, window.Seen<Button>().First(b => AutomationProperties.GetName(b) == "Check updates"));
        Assert.True(banner.Shows("Mod Suite update available: v1.0.0  (installed: v0.9.0)"));
        Assert.True(banner.Shows(forge.Shell.Updates.Banner.SecondTitle));
        Assert.Contains("v" + DemoUpdate.LatestForge, forge.Shell.Updates.Banner.SecondTitle);
        Assert.Contains(forge.Shell.Menu, m => m is { Text: "2 Updates", Tone: Tone.Accent });
        ClickText(window, "Changelog");
        Assert.All(DemoUpdate.Notes, note => Assert.True(banner.Shows("• " + note)));
        Assert.All(banner.Seen<Button>(), b => Assert.True(new Rect(window.ClientSize).Contains(Place(window, b)), b.Content + " is inside the window"));
        Assert.True(Place(window, banner).Bottom <= Place(window, window.Named<Views.ModsPage>("Page")).Top + 1);
        ClickText(window, "Hide changelog");
        Assert.False(banner.Shows("• " + DemoUpdate.Notes[0]));

        Pretend.Opened.Clear();
        foreach (var open in banner.Seen<Button>().Where(b => Equals(b.Content, "Open Release")).ToList()) Hands.Click(window, open);
        Assert.Equal(["https://releases.invalid/v1.0.0", "https://releases.invalid/forge-v" + DemoUpdate.LatestForge], Pretend.Opened);
        Assert.Contains("nothing is opened in the demo", forge.Screens.Message);  // not "Opened ..."
        Hands.Click(window, banner.Seen<Button>().First(b => Equals(b.Content, "Dismiss")));
        Assert.False(banner.IsVisible);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void An_update_waits_for_the_game_and_ending_it_asks_first(double width, double height) {
        var (window, forge) = Setup.Open(width, height);
        FindUpdates(forge);
        var kill = LiveBridge.KillOverride;
        var pids = LiveBridge.GamePidsOverride;
        int[] runs = [4242];
        var ended = new List<int>();
        try {
            LiveBridge.GamePidsOverride = () => runs;
            LiveBridge.KillOverride = pid => { ended.Add(pid); runs = []; };
            Pretend.Opened.Clear();
            forge.Shell.Updates.RunBanner();
            Setup.Settle();
            var blocked = window.Named<Border>("BlockedBanner");
            Assert.True(blocked.Shows(forge.Shell.Updates.BlockedText));
            Assert.True(new Rect(window.ClientSize).Contains(Place(window, blocked)));
            Assert.Empty(Pretend.Opened);

            Hands.Click(window, window.Named<Button>("EndGame"));
            Assert.True(window.Dialogs.Shows("End Nioh 3?"));
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Empty(ended);
            Assert.True(blocked.IsVisible);

            Hands.Click(window, window.Named<Button>("KeepGame"));  // not now
            Assert.False(blocked.IsVisible);
            Assert.Empty(ended);
            Assert.Empty(Pretend.Opened);
            forge.Shell.Updates.RunBanner();
            Setup.Settle();

            Hands.Click(window, window.Named<Button>("EndGame"));
            Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "End Nioh 3")));
            Assert.Equal([4242], ended);
            Assert.False(blocked.IsVisible);
            Assert.Single(Pretend.Opened);  // and the update goes on
        } finally { (LiveBridge.KillOverride, LiveBridge.GamePidsOverride) = (kill, pids); }
        window.Close();
    }

    // ---- a crash, and a report

    [AvaloniaFact]
    public void An_unexpected_error_is_said_over_every_page_and_can_be_reported() {
        var (window, forge) = Setup.Open(1280);
        forge.Screens.CatchErrors();
        Dispatcher.UIThread.Post(() => { if (forge.Shell.Crash == null) throw new InvalidOperationException("made up"); });
        Setup.Settle();
        var banner = window.Named<Border>("CrashBanner");
        Assert.True(banner.IsVisible);
        Assert.Contains("InvalidOperationException: made up", forge.Shell.Crash.Detail);
        forge.Shell.Go(ForgeLink.Settings);
        Setup.Settle();
        Assert.True(banner.Shows(forge.Shell.Crash.Detail));

        Assert.StartsWith("Mod Forge recovered from a crash", forge.Another().Crash.Title);  // the next start says it too
        ClickText(window, "Report Crash");
        Assert.False(banner.IsVisible);
        Assert.True(window.Dialogs.Shows("Report this Mod Forge crash"));
        Assert.Equal("Mod Forge app", window.Dialogs.Named<ComboBox>("About").SelectedItem);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(window.Dialogs.IsOpen);
        Assert.Null(forge.Another().Crash);
        window.Close();
    }

    [AvaloniaFact]
    public void A_crash_can_be_dismissed() {
        var (window, forge) = Setup.Open();
        forge.Shell.Caught(new InvalidOperationException("made up"));
        Setup.Settle();
        ClickText(window, "Dismiss");
        Assert.False(window.Named<Border>("CrashBanner").IsVisible);
        Assert.False(File.Exists(State(forge, CrashGuard.LastCrashFile)));
        window.Close();
    }

    public static ReportForm OpenReport(MainWindow window, Desk forge) {
        forge.Shell.Menu.Choose("Report issue");
        return (ReportForm)window.Dialogs.Seen<ReportCard>().Single().DataContext!;
    }

    [AvaloniaFact]
    public void A_report_is_filled_in_and_says_what_is_missing() {
        var (window, forge) = Setup.Open(1000, 640);
        var form = OpenReport(window, forge);
        var card = window.Dialogs.Seen<ReportCard>().Single();
        T Part<T>(string name) where T : Control => card.Named<T>(name);
        Assert.True(new Rect(window.ClientSize).Contains(Place(window, card)), "it fits: " + Place(window, card));
        Assert.True(Part<TextBox>("Problem").IsFocused);
        Assert.Equal(form.Categories, Part<ComboBox>("About").Items.Cast<string>());
        Assert.StartsWith("Included: ", Part<TextBlock>("Included").Text);
        if (Part<CheckBox>("Share").IsChecked != true) Hands.Click(window, Part<CheckBox>("Share"));
        Part<TextBox>("Problem").Focus();
        Assert.Equal("Type what went wrong first.", Part<TextBlock>("Status").Text);
        window.KeyTextInput("The camera");
        Hands.Press(window, PhysicalKey.Enter);  // a new line, not Send
        window.KeyTextInput("turns.");
        Setup.Settle();
        Assert.False(form.Sending || form.Sent);
        Assert.Equal(["The camera", "turns."], form.Text.Split('\n').Select(l => l.Trim()));
        Assert.Equal(form.Text.Length + " / 900", Part<TextBlock>("Count").Text);
        Assert.True(Part<Button>("Send").IsEffectivelyEnabled);
        Hands.Click(window, Part<CheckBox>("Share"));
        Assert.False(Part<Button>("Send").IsEffectivelyEnabled);
        Assert.StartsWith("Tick 'Attach logs", Part<TextBlock>("Status").Text);
        Part<ComboBox>("About").SelectedIndex = 1;
        Part<TextBox>("Contact").Text = "somebody";
        Assert.Equal((form.Categories[1], "somebody"), (form.Category, form.Contact));
        Part<TextBox>("Problem").Text = new string('x', 2000);
        Setup.Settle();
        Assert.Equal("900 / 900", Part<TextBlock>("Count").Text);
        Assert.Equal(900, Part<TextBox>("Problem").Text!.Length);
        Hands.Click(window, Part<Button>("Done"));
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    /// <summary>The settings file of the game's Reports tool, as it ships.</summary>
    internal static string WithReports(string folder, string text = "[Report]\r\nShareData = 0\r\nShareAsked = 0\r\nUrl = https://example.invalid\r\n") {
        string ini = EngineLayout.At(folder, Path.Combine("Mods", "Tools", "Reports"), "Nioh3Reports.ini"), dir = Path.GetDirectoryName(ini)!;
        Directory.CreateDirectory(dir);
        File.WriteAllText(ini, text);
        Assert.Equal(ini, ReportSender.ReportsIni(folder));
        return ini;
    }

    [AvaloniaFact]
    public void An_update_that_closes_the_question_is_no_answer() {
        var (window, forge) = Setup.Open(1000, 640);
        forge.KeepsGame = true;
        string ini = WithReports(forge.Game.Folder);
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.Single(window.Dialogs.Seen<QuestionCard>());
        Assert.False(ShareChoice.Due(forge.Game.Folder));
        forge.Shell.Updates.Leave();
        Setup.Settle();
        Assert.True(ShareChoice.Due(forge.Game.Folder));  // the next start asks
        Assert.False(ShareChoice.On(forge.Game.Folder));
        Assert.Contains("Url = https://example.invalid", File.ReadAllText(ini));
        forge.Game.Dispose();
    }

    [AvaloniaTheory]
    [InlineData("yes")]
    [InlineData("no")]
    public void An_update_keeps_the_answer(string how) {
        var (window, forge) = Setup.Open(1000, 640);
        forge.KeepsGame = true;
        WithReports(forge.Game.Folder);
        forge.Shell.TipAtStart();
        Setup.Settle();
        Hands.Click(window, window.Dialogs.Seen<QuestionCard>().Single().Named<Button>(how == "yes" ? "Yes" : "No"));
        Setup.Settle();
        forge.Shell.Updates.Leave();
        Setup.Settle();
        Assert.False(ShareChoice.Due(forge.Game.Folder));
        Assert.Equal(how == "yes", ShareChoice.On(forge.Game.Folder));
        forge.Game.Dispose();
    }

    [AvaloniaTheory]
    [InlineData("yes")]
    [InlineData("no")]
    [InlineData("escape")]
    [InlineData("enter")]
    public void The_question_about_data_is_asked_once(string how) {
        var (window, forge) = Setup.Open(1000, 640);
        string ini = WithReports(forge.Game.Folder);
        forge.Shell.TipAtStart();
        Setup.Settle();
        var card = window.Dialogs.Seen<QuestionCard>().Single();
        Assert.True(new Rect(window.ClientSize).Contains(Place(window, card)), "it fits: " + Place(window, card));
        Assert.Equal("Share crash and bug data?", ((ForgeQuestion)card.DataContext!).Title);
        Button yes = card.Named<Button>("Yes"), no = card.Named<Button>("No");
        Assert.Equal((yes.Bounds.Size, yes.Theme), (no.Bounds.Size, no.Theme));  // two equal buttons, none chosen
        Assert.False(yes.IsFocused || no.IsFocused);
        Assert.Contains("ShareAsked=1", File.ReadAllText(ini).Replace(" ", ""));  // before any answer: a killed program is a no
        Assert.False(ShareChoice.On(forge.Game.Folder));
        if (how == "enter") {
            Hands.Press(window, PhysicalKey.Enter);  // nothing is chosen: Enter answers nothing
            Assert.Same(card, window.Dialogs.Seen<QuestionCard>().Single());
        }
        if (how is "yes" or "no") Hands.Click(window, how == "yes" ? yes : no); else Hands.Press(window, PhysicalKey.Escape);
        Setup.Settle();
        Assert.Equal(how == "yes", ShareChoice.On(forge.Game.Folder));
        Assert.Contains("Url = https://example.invalid", File.ReadAllText(ini));
        Assert.Equal("How to report", ((ForgeQuestion)window.Dialogs.Seen<QuestionCard>().Single().DataContext!).Title);  // then the tip
        Hands.Press(window, PhysicalKey.Escape);
        Setup.Settle();
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("[Report]\nShareData = 0\nShareAsked = 1\n")]  // the game asked, the answer was no
    [InlineData("[Report]\nShareData = 1\n")]                  // a yes from before the question existed
    public void The_question_about_data_is_not_asked_again(string text) {
        var (window, forge) = Setup.Open(1000, 640);
        string ini = WithReports(forge.Game.Folder, text);
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.Equal("How to report", ((ForgeQuestion)window.Dialogs.Seen<QuestionCard>().Single().DataContext!).Title);
        Assert.Equal(text, File.ReadAllText(ini));
        window.Close();
    }

    static bool TipKept(Desk forge) => ForgePrefs.Load(forge.Game.Settings).ReportTipShown;

    [AvaloniaTheory]
    [InlineData(PhysicalKey.Enter)]
    [InlineData(PhysicalKey.Escape)]
    [InlineData(null)]
    public void How_to_report_is_shown_once_at_the_start(PhysicalKey? key) {
        var (window, forge) = Setup.Open(1000, 640);
        Assert.False(window.Dialogs.IsOpen);  // a program without a player (tests, --selftest, --shot) has none
        forge.Shell.TipAtStart();
        Setup.Settle();
        var card = window.Dialogs.Seen<QuestionCard>().Single();
        Assert.True(new Rect(window.ClientSize).Contains(Place(window, card)), "it fits: " + Place(window, card));
        Assert.Equal(("How to report", "Got it"), (((ForgeQuestion)card.DataContext!).Title, card.Named<Button>("No").Content));
        Assert.False(card.Named<Button>("Yes").IsVisible);
        foreach (string type in new[] { "Bug", "Performance / FPS", "Feature idea" }) {
            Assert.Contains(type, ReportSender.Categories);
            Assert.Contains(type, ((ForgeQuestion)card.DataContext!).Text);
        }
        Assert.Contains(forge.Shell.Menu, m => m.Text == "Report issue");  // where the text says
        Assert.False(TipKept(forge));
        if (key is { } k) Hands.Press(window, k); else Hands.Click(window, card.Named<Button>("No"));
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);
        Assert.True(TipKept(forge));
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    [AvaloniaFact]
    public void How_to_report_waits_for_a_quiet_start() {
        var (window, forge) = Setup.Open(open: false);  // no game folder
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
        foreach (string[] args in new[] { new[] { "--after-update", "1" }, ["--shot", "x.png"] }) {
            (window, forge) = Setup.Open(args: _ => args);
            forge.Shell.TipAtStart();
            Setup.Settle();
            Assert.False(window.Dialogs.IsOpen);
            Assert.False(TipKept(forge));
            window.Close();
        }
        (window, forge) = Setup.Open();
        forge.Shell.Caught(new InvalidOperationException("made up"));
        forge.Shell.TipAtStart();
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    [AvaloniaFact]
    public void How_to_report_is_also_in_the_report() {
        var (window, forge) = Setup.Open(1280);
        var form = OpenReport(window, forge);
        form.Text = "made up";
        var card = window.Dialogs.Seen<ReportCard>().Single();
        for (int i = 0; i < 2; i++) {
            Hands.Click(window, card.Named<Button>("HowTo"));
            Assert.Single(window.Dialogs.Seen<QuestionCard>());
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Empty(window.Dialogs.Seen<QuestionCard>());
        }
        Assert.Equal("made up", form.Text);
        Assert.Single(window.Dialogs.Seen<ReportCard>());
        window.Close();
    }

    /// <summary>The work of sending is taken away from the core before the button is pressed: it never runs. Its end is played.</summary>
    [AvaloniaFact]
    public void While_a_report_is_sent_it_cannot_be_closed() {
        Isolation.Check();
        var (window, forge) = Setup.Open(1280);
        var waiting = new List<Action>();
        var screens = new Screens(new ForgeStart { Root = forge.Game.Folder, SettingsPath = forge.Game.Settings }, Attached(window), waiting.Add);
        screens.Shell.Menu.Choose("Report issue");
        var card = window.Dialogs.Seen<ReportCard>().Single();
        var form = (ReportForm)card.DataContext!;
        (form.Share, form.Text) = (true, "made up");
        Setup.Settle();
        waiting.Clear();
        Hands.Click(window, card.Named<Button>("Send"));
        Assert.Single(waiting);
        Assert.True(form.Sending);
        Assert.StartsWith("Sending", card.Named<TextBlock>("Status").Text);
        Assert.False(card.Named<Button>("Done").IsEffectivelyEnabled);
        Assert.False(card.Named<TextBox>("Problem").IsEffectivelyEnabled);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(window.Dialogs.IsOpen);
        waiting.Clear();
        window.Close();
    }

    sealed class Stuck : Card {
        public bool Runs = true;
        public Stuck() => Content = new Button { Name = "Only", Content = "Only" };
        public override Control First => (Button)Content!;
        public override bool CanClose => !Runs;
    }

    /// <summary>The core closes the window for an update, and the new program waits until this one has ended.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_window_closes_for_an_update_also_when_a_card_is_in_the_way(bool stuck) {
        var (window, forge) = Setup.Open(1280);
        bool closed = false;
        window.Closed += (_, _) => closed = true;
        var card = new Stuck { Runs = stuck };
        _ = window.Dialogs.Show(card);
        ((IForgeWindow)forge.Screens).Close();
        Setup.Settle();
        Assert.Equal(!stuck, closed);
        card.Runs = false;
        if (!closed) {  // the window's own loop runs: only there do timers tick
            var loop = new DispatcherFrame();
            window.Closed += (_, _) => loop.Continue = false;
            using var enough = new System.Threading.Timer(_ => loop.Continue = false, null, 5000, System.Threading.Timeout.Infinite);
            Dispatcher.UIThread.PushFrame(loop);
        }
        Assert.True(closed);
    }

    static DialogService Attached(MainWindow window) { var dialogs = new DialogService(); dialogs.Attach(window); return dialogs; }

    // ---- the last launch

    [AvaloniaTheory]
    [InlineData(1280, 800, false)]
    [InlineData(1000, 640, false)]
    [InlineData(1280, 800, true)]
    public void The_last_launch_is_in_the_footer_and_opens_its_text(double width, double height, bool tidy) {
        var (window, forge) = Setup.Open(width, height, tidy);
        File.WriteAllText(forge.Game.At("Nioh3Engine.log"), "[00:00:01] Loader: done: 9 of 9 modules loaded\n");  // of an older start
        var last = window.Named<Button>("LastLaunch");
        Assert.False(last.IsVisible);
        Launch(forge);
        Assert.Equal("2/3 loaded · 1 failed", forge.Shell.LastLaunchText);
        Assert.True(last.Shows("Last launch: 2/3 loaded · 1 failed"));
        Assert.Equal(Look.Find<Avalonia.Media.IBrush>("warnTag"), last.Seen<TextBlock>().Single().Foreground);
        Assert.True(new Rect(window.ClientSize).Contains(Place(window, last)));
        Hands.Click(window, last);
        var card = window.Dialogs.Seen<ReadCard>().Single();
        Assert.True(new Rect(window.ClientSize).Contains(Place(window, card)));
        string text = card.Named<TextBox>("Body").Text!;
        Assert.Contains("FAILED  WeatherPicker - load failed, error 126", text);
        Assert.DoesNotContain(Isolation.Home, text);
        ClickText(window, "Copy");
        Assert.Equal(text, window.Clipboard!.TryGetTextAsync().GetAwaiter().GetResult());
        ClickText(window, "Close");
        Assert.False(window.Dialogs.IsOpen);
        Assert.Equal("2/3 loaded · 1 failed", forge.Another().LastLaunchText);  // also after the next start
        window.Close();
    }

    internal const string LongMod = "An outfit pack with a very long name that somebody gave it before they put it on the net, version 12 (final, fixed).asi";
    /// <summary>A mod with a long name twice, two loader files, and mods for an older game.</summary>
    internal static void MoreClashes(Desk forge) {
        forge.Shell.SetAutoFix(false);
        foreach (string file in new[] { LongMod, LongMod + ".shrine-off", "dxgi.dll", "d3d12.dll" }) File.Copy(forge.Game.Download("made up.asi"), Path.Combine(forge.Game.Folder, file), true);
        File.Copy(forge.Game.Download("Nioh3SkillMod.asi", MadeUpGame.LongBefore), Path.Combine(forge.Game.Folder, "Nioh3SkillMod.asi"));
        forge.Mods.Refresh();
        Setup.Settle();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800, false)]
    [InlineData(1280, 800, true)]
    [InlineData(1000, 640, false)]
    [InlineData(1000, 640, true)]
    public void What_clashes_is_named_at_the_launch_button_and_never_in_its_way(double width, double height, bool many) {
        var (window, forge) = Setup.Open(width, height);
        if (many) MoreClashes(forge);
        var (launch, clashes, text) = (window.Named<Button>("Launch"), window.Named<Button>("Clashes"), window.Named<TextBlock>("ClashText"));
        foreach (string page in new[] { ForgeLink.Mods, ForgeLink.Settings, ForgeLink.Tools }) {
            forge.Shell.Go(page);
            Setup.Settle();
            Assert.True(launch.Shows("Launch anyway"));
            Assert.Contains("QuickTravel.asi (two copies)", text.Text);
            if (many) Assert.True(text.Text!.StartsWith("Clashes: An outfit pack") && text.Text.Contains("dxgi.dll / d3d12.dll; May need an update: ") && !text.TextLayout.TextLines.Any(l => l.HasCollapsed), "every name is there to read: " + text.Text);
            Rect bar = Place(window, window.Named<Toolbar>("Bar")), at = Place(window, clashes), button = Place(window, launch), words = Place(window, text);
            Assert.True(bar.Contains(at) && at.Top >= button.Bottom && at.Top - button.Bottom < 20, "right under the button: " + at + " " + button);
            Assert.True(at.Contains(words) && words.Height < 50 && words.Right <= at.Right, "at most two lines: " + words);
            Assert.True(bar.Height < 140 && Math.Abs(button.Height - 43) < 0.1 && button.Right <= width, "the bar keeps its shape: " + bar);
        }
        launch.Focus(NavigationMethod.Directional);
        Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.True(clashes.IsFocused, "a pad gets there");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(forge.Mods.ShowNotices);
        if (many) Assert.True(window.Named<ItemsControl>("Notices").Shows(LongMod + " and " + LongMod + ".shrine-off"));  // the whole name

        foreach (string file in Directory.GetFiles(forge.Game.Folder, "*.shrine-off").Concat(new[] { "dxgi.dll", "d3d12.dll", "Nioh3SkillMod.asi" }.Select(f => Path.Combine(forge.Game.Folder, f)))) File.Delete(file);
        forge.Mods.Refresh();
        Setup.Settle();
        Assert.False(clashes.IsVisible, forge.Shell.ClashText);
        Assert.True(launch.Shows("Launch Nioh 3"));
        window.Close();
    }

    [AvaloniaFact]
    public void Everything_in_the_footer_has_room_in_the_smallest_window() {
        var (window, forge) = Setup.Open(1000, 640);
        Launch(forge);
        FindUpdates(forge);
        var later = new Queue<Action>();
        forge.Mods.Worker = later.Enqueue;
        forge.OpenGroup("Modded Outfits");
        Isolation.WhileTheGameRuns(() => { forge.Shell.SetActive(true); Setup.Settle(); });
        Assert.Equal("Nioh 3 running · Next launch", forge.Shell.GameText);
        forge.Row("Snow Monk Robe").Toggle();
        Setup.Settle();
        var (foot, page) = (window.Named<Footer>("Foot"), window.Named<Views.ModsPage>("Page"));
        void Look() {
            Assert.True(Place(window, page).Bottom <= Place(window, foot).Top);
            Assert.True(Place(window, page).Height > 200, "the page keeps its room");
            var parts = foot.Seen<TextBlock>().Where(t => !string.IsNullOrEmpty(t.Text)).Select(t => (t.Text, At: Place(window, t))).ToList();
            Assert.All(parts, p => Assert.True(Place(window, foot).Contains(p.At), p.Text + " is in the footer: " + p.At));
            foreach (var a in parts) foreach (var b in parts) if (a.Text != b.Text) Assert.False(a.At.Deflate(1).Intersects(b.At.Deflate(1)), a.Text + " is over " + b.Text);
        }
        Look();
        Assert.True(window.Named<Border>("Busy").IsVisible, forge.Screens.Message);
        forge.Screens.Say("A message with a path in it: /games/Nioh3/Nioh3Engine/Mods/Training/Nioh3Training.ini.", null);
        Setup.Settle();
        Look();
        later.Dequeue()();
        window.Close();
    }

    [AvaloniaFact]
    public void A_start_here_and_in_the_demo_writes_no_menu_entry_and_asks_nobody_for_updates() {
        var (window, forge) = Setup.Open();
        var fetch = UpdateChecker.FetchReleasesListOverride;
        int asked = 0;
        try {
            UpdateChecker.FetchReleasesListOverride = () => { asked++; return DemoUpdate.Releases; };
            Assert.True(forge.Session.Prefs.AutoUpdateOnStartup);
            forge.Start();
            Assert.Equal(0, asked);
            Assert.False(Directory.Exists(ForgePlatform.Places.Programs));
            Assert.Null(forge.Shell.Updates.Banner);
        } finally { UpdateChecker.FetchReleasesListOverride = fetch; }
        window.Close();
    }

    // ---- the window tells the core

    [AvaloniaFact]
    public void A_running_game_is_seen_when_the_window_comes_back_and_not_while_it_is_minimized() {
        var (window, forge) = Setup.Open();
        window.WindowState = WindowState.Minimized;
        Isolation.WhileTheGameRuns(() => {
            forge.Shell.Tick();
            Setup.Settle();
            Assert.False(forge.Shell.GameRuns);
            window.WindowState = WindowState.Normal;
            Setup.Settle();
            Assert.True(forge.Shell.GameRuns);
        });
        Assert.True(window.Shows("Nioh 3 running · Next launch"));
        window.Close();
    }

    // ---- a game that hangs

    /// <summary>Launch while the game runs. The programs and their end are made up: nothing real is asked to close.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Launch_offers_to_end_a_game_that_hangs_and_starts_it_again(bool stays) {
        ActivityLog.ResetRateLimitForTest();
        var (window, forge) = Setup.Open(1280);
        forge.Shell.LaunchWith.Method = LaunchMethod.Custom;
        string program = Path.Combine(forge.Game.Outside, OperatingSystem.IsWindows() ? "runner.exe" : "runner");
        File.WriteAllText(program, "made up, never started");
        if (OperatingSystem.IsLinux()) File.SetUnixFileMode(program, UnixFileMode.UserRead | UnixFileMode.UserExecute);
        forge.Shell.LaunchWith.CustomPath = program;
        var (kill, pids, start) = (LiveBridge.KillOverride, LiveBridge.GamePidsOverride, GameLauncher.StartHook);
        int[] runs = [4242];
        var ended = new List<int>();
        int started = 0;
        try {
            LiveBridge.GamePidsOverride = () => runs;
            LiveBridge.KillOverride = pid => { ended.Add(pid); if (!stays) runs = []; };
            GameLauncher.StartHook = _ => started++;
            Hands.Click(window, window.Named<Button>("Launch"));
            Assert.True(window.Dialogs.Shows("End Nioh 3?"), forge.Screens.Message);
            Assert.True(window.Dialogs.Named<Button>("No").IsFocused);
            Hands.Press(window, PhysicalKey.Enter);
            Assert.False(window.Dialogs.IsOpen);
            Assert.Equal((0, 0), (ended.Count, started));
            Assert.Equal("Nioh 3 is already running.", forge.Screens.Message);

            Hands.Click(window, window.Named<Button>("Launch"));
            Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "End Nioh 3")));
            Assert.Equal([4242], ended);
            Assert.Equal(stays ? 0 : 1, started);
            if (stays) Assert.Equal(LiveBridge.DidNotEnd([4242]), forge.Screens.Message);
            Assert.Contains("[END_GAME]", File.ReadAllText(forge.Game.At("shrine-activity.log")));
        } finally { (LiveBridge.KillOverride, LiveBridge.GamePidsOverride, GameLauncher.StartHook) = (kill, pids, start); }
        window.Close();
    }

    /// <summary>The launch button while the game runs, with a game started outside of Mod Forge.</summary>
    [AvaloniaTheory]
    [InlineData(1280, 800, false)]
    [InlineData(1000, 640, true)]
    public void While_the_game_runs_the_launch_button_stops_it(double width, double height, bool stays) {
        ActivityLog.ResetRateLimitForTest();
        var (window, forge) = Setup.Open(width, height);
        var launch = window.Named<Button>("Launch");
        string before = launch.Shows("Launch anyway") ? "Launch anyway" : "Launch Nioh 3";
        var color = launch.Background;
        var (kill, pids, start) = (LiveBridge.KillOverride, LiveBridge.GamePidsOverride, GameLauncher.StartHook);
        int[] runs = [4242];
        int ended = 0, started = 0;
        try {
            LiveBridge.GamePidsOverride = () => runs;
            LiveBridge.KillOverride = pid => { Assert.Equal(4242, pid); ended++; if (!stays) runs = []; };
            GameLauncher.StartHook = _ => started++;
            forge.Shell.Tick();
            Setup.Settle();
            Assert.True(launch.Shows("Stop Nioh 3") && launch.IsEffectivelyEnabled);
            Assert.NotEqual(color, launch.Background);
            Assert.Equal("Stop Nioh 3", Avalonia.Automation.AutomationProperties.GetName(launch));

            Hands.Click(window, launch);
            Assert.True(window.Dialogs.Shows("Stop Nioh 3?") && window.Dialogs.Shows("Progress since your last save is lost."));
            Assert.True(window.Dialogs.Named<Button>("No").IsFocused);
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Equal(0, ended);
            Assert.True(launch.Shows("Stop Nioh 3"));

            Hands.Click(window, launch);
            Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "Stop Nioh 3")));
            Setup.Settle();
            Assert.Equal((1, 0), (ended, started));
            Assert.True(launch.Shows(stays ? "Stop Nioh 3" : before));
            Assert.Equal(stays ? LiveBridge.DidNotEnd([4242]) : "Nioh 3 did not close by itself, so Mod Forge ended it.", forge.Screens.Message);
            if (!stays) Assert.Equal(color, launch.Background);
            Assert.Contains("[STOP_GAME]", File.ReadAllText(forge.Game.At("shrine-activity.log")));
        } finally { (LiveBridge.KillOverride, LiveBridge.GamePidsOverride, GameLauncher.StartHook) = (kill, pids, start); }
        window.Close();
    }

    [AvaloniaFact]
    public void A_page_picked_in_the_sidebar_has_its_sound() {
        var (window, forge) = Setup.Open();
        var heard = new System.Collections.Generic.List<ForgeSound>();
        ForgeAudio.Heard = heard.Add;
        try {
            foreach (string name in new[] { "Hotkeys", "Saves", "Tools", "Uninstall", "Mods" }) {
                heard.Clear();
                Hands.Click(window, window.Named<Sidebar>("Side").Seen<Button>().First(b => Avalonia.Automation.AutomationProperties.GetName(b) == name));
                Assert.Equal(name, forge.Shell.PageTitle.Split(' ')[0]);
                Assert.Equal([ForgeSound.Tab], heard);
            }
            forge.Shell.Go(ForgeLink.Tools);  // nobody picked it
            Assert.Single(heard);
        } finally { ForgeAudio.Heard = null; }
        window.Close();
    }
}
