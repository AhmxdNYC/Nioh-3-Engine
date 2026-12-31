using System;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Shapes;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Shrine;
using Xunit;
using Path = System.IO.Path;

namespace Forge.App.Tests;

/// <summary>The window itself: its buttons, how long a message stays, and what the activity log says about all that was done.</summary>
public class WindowTests {
    static string Log(Desk forge) => forge.Game.At("shrine-activity.log") is var path && File.Exists(path) ? File.ReadAllText(path) : "";

    [AvaloniaFact]
    public void The_title_bar_minimizes_maximizes_and_closes() {
        var (window, _) = Setup.Open();
        Button Named(string name) => window.Seen<TitleBar>().Single().Seen<Button>().Single(b => AutomationProperties.GetName(b) == name);
        Assert.Equal(new Size(1000, 640), new Size(window.MinWidth, window.MinHeight));
        Assert.Equal(WindowStartupLocation.CenterScreen, window.WindowStartupLocation);
        Hands.Click(window, Named("Maximize"));
        Assert.Equal(WindowState.Maximized, window.WindowState);
        Hands.Click(window, Named("Restore"));
        Assert.Equal(WindowState.Normal, window.WindowState);
        Hands.Click(window, Named("Minimize"));
        Assert.Equal(WindowState.Minimized, window.WindowState);
        window.WindowState = WindowState.Normal;
        Setup.Settle();
        bool closed = false;
        window.Closed += (_, _) => closed = true;
        Hands.Click(window, Named("Close"));
        Assert.True(closed);
    }

    /// <summary>However it became so: Windows' own keys, a snap or a double click do not go through the button.</summary>
    [AvaloniaFact]
    public void A_maximized_window_offers_to_be_restored() {
        var (window, _) = Setup.Open();
        var bar = window.Seen<TitleBar>().Single();
        var button = bar.Named<Button>("SizeButton");
        (string?, object?, string, string?) Now() => (AutomationProperties.GetName(button), ToolTip.GetTip(button), Clicks.Words(button), bar.Named<Avalonia.Controls.Shapes.Path>("SizeIcon").Data?.ToString());
        var small = Now();
        double drawn = bar.Named<Avalonia.Controls.Shapes.Path>("SizeIcon").Data!.Bounds.Height;
        Assert.Equal(("Maximize", "Maximize", "Maximize"), (small.Item1, small.Item2, small.Item3));
        byte[] one = Drawn(window, button);
        window.WindowState = WindowState.Maximized;
        Setup.Settle();
        var full = Now();
        Assert.Equal(("Restore", "Restore", "Restore"), (full.Item1, full.Item2, full.Item3));
        Assert.True(Drawn(window, button).Zip(one).Any(p => p.First != p.Second), "it still has the picture with one square");
        window.WindowState = WindowState.Normal;
        Setup.Settle();
        Assert.Equal(small, Now());
        Assert.Equal(drawn, bar.Named<Avalonia.Controls.Shapes.Path>("SizeIcon").Data!.Bounds.Height);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void The_header_shows_the_logo(double width, double height) {
        var (window, _) = Setup.Open(width, height);
        Assert.NotNull(window.Icon);
        var logo = window.Seen<TitleBar>().Single().Named<Image>("HeaderLogo");
        Assert.True(logo.IsEffectivelyVisible && logo.Source is { Size: { Width: >= 27, Height: >= 27 } }, "the picture is loaded: " + logo.Source?.Size);
        Assert.Equal(new Size(27, 27), logo.Bounds.Size);
        // It is really drawn: without it that place looks different.
        byte[] with = Drawn(window, logo);
        logo.Opacity = 0;
        Setup.Settle();
        Assert.True(Drawn(window, logo).Zip(with).Count(p => p.First != p.Second) > 27 * 27, "the logo is not drawn");
        window.Close();
    }
    static byte[] Drawn(Window window, Visual what) {
        using var all = window.CaptureRenderedFrame()!;
        var at = what.TranslatePoint(default, window)!.Value;
        var part = new PixelRect((int)at.X, (int)at.Y, (int)what.Bounds.Width, (int)what.Bounds.Height);
        var bytes = new byte[part.Width * part.Height * 4];
        var pin = System.Runtime.InteropServices.GCHandle.Alloc(bytes, System.Runtime.InteropServices.GCHandleType.Pinned);
        try { all.CopyPixels(part, pin.AddrOfPinnedObject(), bytes.Length, part.Width * 4); } finally { pin.Free(); }
        return bytes;
    }

    /// <summary>What marks the focused control, wherever it is drawn.</summary>
    static int Rings(Window window) => window.Seen<AdornerLayer>().SelectMany(l => l.Children).Count(c => c.IsVisible && AdornerLayer.GetAdornedElement(c) != null && c.GetSelfAndVisualDescendants().OfType<Rectangle>().Any(r => r.Stroke != null));

    [AvaloniaFact]
    public void A_clicked_button_keeps_no_ring_and_the_arrows_show_one() {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(ForgeLink.Folders);
        Setup.Settle();
        Control Here() => (Control)window.FocusManager!.GetFocusedElement()!;
        void Clean(string when) => Assert.True(Rings(window) == 0, "a ring is left " + when + ", around " + (Here() is { } it ? it.Name ?? AutomationProperties.GetName(it) : "nothing"));
        Clean("at the start");
        var refresh = window.Named<Button>("Again");
        Hands.Click(window, refresh);
        Clean("after a click");
        Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.NotSame(refresh, Here());
        Assert.Equal(1, Rings(window));
        Assert.Contains(":focus-visible", Here().Classes);
        Hands.Click(window, refresh);
        Clean("when the mouse is used again");
        Hands.Press(window, PhysicalKey.Tab);
        Hands.Press(window, PhysicalKey.Tab, RawInputModifiers.Shift);
        Assert.Same(refresh, Here());
        Assert.Equal(1, Rings(window));
        Hands.Click(window, refresh);
        Clean("after a click on the button that had it");
        Assert.Same(refresh, Here());
        Assert.Equal("Folder list refreshed.", forge.Screens.Message);
        Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.Equal(1, Rings(window));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void What_was_repaired_in_the_loader_files_is_said_at_the_start(bool tidy) {
        var (window, forge) = Setup.Open(tidy: tidy, args: game => { File.Copy(Path.Combine(game.Folder, "dinput8.dll"), Path.Combine(game.Folder, "winmm.dll")); return []; });
        const string Said = "Fixed: two ASI loaders. Kept dinput8.dll, parked winmm.dll as *.shrine-off (rename it back to undo).";
        Assert.Contains(Said, forge.Screens.Message);
        var toast = window.Named<Border>("Toast");
        Assert.True(toast.IsEffectivelyVisible && toast.Shows(forge.Screens.Message!), forge.Screens.Message);
        Assert.False(File.Exists(Path.Combine(forge.Game.Folder, "winmm.dll")));
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "winmm.dll.shrine-off")));
        window.Close();
        (window, forge) = Setup.Open(tidy: tidy);  // nothing to repair, nothing said about it
        Assert.DoesNotContain("Fixed", forge.Screens.Message);
        window.Close();
    }

    /// <summary>In real time: a short one is gone after four seconds, a long one is not, and none goes while the mouse is on it.</summary>
    [AvaloniaFact(Timeout = 60000)]
    public async Task A_longer_message_stays_longer_and_one_under_the_mouse_stays() {
        var windows = new[] { "Saved.", "Saved.", string.Join(" ", Enumerable.Repeat("A long message.", 12)) }.Select(text => {
            var (window, forge) = Setup.Open();
            forge.Screens.Say(text, null);
            Setup.Settle();
            return window;
        }).ToArray();
        bool Seen(int i) => windows[i].Named<Border>("Toast").IsVisible;
        windows[1].MouseMove(Hands.Middle(windows[1], windows[1].Named<Border>("Toast")));
        Setup.Settle();
        await Task.Delay(TimeSpan.FromSeconds(5), TestContext.Current.CancellationToken);
        Setup.Settle();
        Assert.Equal([false, true, true], [Seen(0), Seen(1), Seen(2)]);
        windows[1].MouseMove(new Point(600, 300));
        await Task.Delay(TimeSpan.FromSeconds(7.5), TestContext.Current.CancellationToken);
        Setup.Settle();
        Assert.Equal([false, false, false], [Seen(0), Seen(1), Seen(2)]);
        foreach (var window in windows) window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void What_is_done_and_what_goes_wrong_is_in_the_activity_log(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        forge.Screens.CatchErrors();
        ActivityLog.ResetRateLimitForTest();  // the other tests did the same things a moment ago
        forge.OpenAll();
        void Logged(string what, Action act) {
            int before = Log(forge).Length;
            act();
            Setup.Settle();
            Assert.Contains(what, Log(forge)[before..]);
        }
        Logged("BossReplay", () => forge.Row("Boss Replay").Toggle());
        Logged("snow-monk-robe", () => forge.Row("Snow Monk Robe").Toggle());
        Logged("New.asi", () => forge.Shell.InstallFiles([forge.Game.Download("New.asi")]));
        Logged("LAUNCH_GAME", forge.Shell.Launch);
        forge.Shell.Go(ForgeLink.Settings);
        forge.Settings.Select(SettingsPageTests.Pacing);
        Logged("EvenFrames=0", () => SettingsPageTests.Setting(forge, "Even frames").Toggle());
        Logged("REPORT_OPEN", () => forge.Shell.Tools.Report());
        Hands.Press(window, PhysicalKey.Escape);
        Logged("made-up mistake", () => Avalonia.Threading.Dispatcher.UIThread.Post(() => { if (forge.Shell.Crash == null) throw new InvalidOperationException("made-up mistake"); }));
        Assert.DoesNotContain(Isolation.Home, Log(forge));
        window.Close();
    }
}
