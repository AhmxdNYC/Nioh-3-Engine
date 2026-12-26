using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Views;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Menus are drawn inside the window, so they have to fit in it.</summary>
public class MenuTests {
    static void Open(Button button) {
        button.Focus();
        button.Flyout!.ShowAt(button);
        Setup.Settle();
    }

    public static void OpenLowest(MainWindow window) {
        double bottom = window.Named<ScrollViewer>("Library").TranslatePoint(new Point(0, window.Named<ScrollViewer>("Library").Bounds.Height), window)!.Value.Y;
        Open(window.Seen<Button>().Where(b => b.Flyout != null && b.TranslatePoint(new Point(0, b.Bounds.Height), window)!.Value.Y < bottom).MaxBy(b => b.TranslatePoint(default, window)!.Value.Y)!);
    }

    public static void OpenMove(MainWindow window) {
        Open(window.Seen<Button>().First(b => Equals(ToolTip.GetTip(b), "More for Boss Replay")));
        for (int i = 0; i < 12 && (window.FocusManager!.GetFocusedElement() as MenuItem)?.DataContext is not Shrine.ForgeMenuItem { Text: "Move to category" }; i++) Hands.Press(window, PhysicalKey.ArrowDown);
        Hands.Press(window, PhysicalKey.ArrowRight);
    }

    static void Fits(MainWindow window, int popups) {
        var hosts = window.GetVisualDescendants().OfType<OverlayPopupHost>().ToList();
        Assert.Equal(popups, hosts.Count);
        Assert.All(hosts, host => {
            var at = host.TranslatePoint(default, window)!.Value;
            var area = new Rect(at, host.Bounds.Size);
            Assert.True(new Rect(window.ClientSize).Contains(area), "the menu at " + area + " is inside the window");
            Assert.All(host.GetVisualDescendants().OfType<ScrollViewer>(), s => Assert.True(s.Extent.Height <= s.Viewport.Height + 1, "nothing of the menu is cut off"));
        });
    }

    [AvaloniaTheory]
    [InlineData(1200)]
    [InlineData(1280)]
    public void Every_menu_fits(int width) {
        var (window, forge) = Setup.Open(width);
        Open(window.Named<Button>("More"));
        Fits(window, 1);
        Hands.Press(window, PhysicalKey.Escape);
        forge.Mods.ExpandAll();
        Setup.Settle();
        OpenLowest(window);
        Fits(window, 1);
        Hands.Press(window, PhysicalKey.Escape);
        OpenMove(window);
        Fits(window, 2);
        window.Close();
    }

    [AvaloniaFact]
    public void The_whole_More_menu_fits_1280_x_800() {
        var (window, _) = Setup.Open(1280, 800);
        Open(window.Named<Button>("More"));
        var host = window.GetVisualDescendants().OfType<OverlayPopupHost>().Single();
        double bottom = host.TranslatePoint(new Point(0, host.Bounds.Height), window)!.Value.Y;
        Assert.True(bottom <= 800, "the menu ends at " + bottom);
        var list = window.GetVisualDescendants().OfType<ScrollViewer>().First(s => s.Name == "MoreList");
        Assert.True(list.Extent.Height <= list.Viewport.Height, "nothing has to be scrolled");
        window.Close();
    }

    [AvaloniaFact]
    public void All_mods_have_an_entry_for_on_for_off_and_for_their_settings() {
        var (window, forge) = Setup.Open(1280, 800);
        Button Entry(string text) {
            if (!window.GetVisualDescendants().OfType<OverlayPopupHost>().Any()) Open(window.Named<Button>("More"));
            return window.GetVisualDescendants().OfType<OverlayPopupHost>().Single().Seen<Button>().First(b => (b.DataContext as Shrine.ForgeMenuItem)?.Text == text);
        }
        Assert.True(Entry("Enable all mods").IsEffectivelyEnabled);
        Hands.Click(window, Entry("Disable all mods"));
        Setup.Settle();
        Assert.False(Entry("Disable all mods").IsEffectivelyEnabled);
        Hands.Click(window, Entry("Enable all mods"));
        Setup.Settle();
        Assert.False(Entry("Enable all mods").IsEffectivelyEnabled);
        Assert.True(Entry("Disable all mods").IsEffectivelyEnabled);
        Hands.Click(window, Entry("Reset all mods..."));
        Setup.Settle();
        Assert.True(window.Shows("Reset all mods?"));
        Hands.Click(window, window.Dialogs.Seen<Button>().First(b => (b.Content as string)?.StartsWith("Reset ") == true));
        Setup.Settle();
        Assert.StartsWith("Reset ", forge.Screens.Message);
        Assert.Contains("to default", forge.Screens.Message);
        window.Close();
    }

    [AvaloniaFact]
    public void In_the_smallest_window_the_long_menu_scrolls_to_its_last_line() {
        var (window, _) = Setup.Open(1000, 640);
        Open(window.Named<Button>("More"));
        var host = window.GetVisualDescendants().OfType<OverlayPopupHost>().Single();
        Assert.True(host.TranslatePoint(new Point(0, host.Bounds.Height), window)!.Value.Y <= 640);
        var last = host.Seen<Button>().Last(b => b.IsEffectivelyEnabled);
        for (int i = 0; i < 40 && !last.IsFocused; i++) Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.True(last.IsFocused);
        Assert.InRange(last.TranslatePoint(default, window)!.Value.Y, 0, 640 - last.Bounds.Height);
        window.Close();
    }

    [AvaloniaFact]
    public void Turn_all_on_says_what_stays_off_and_is_grey_when_nothing_else_is_left() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenAll();
        var part = forge.Group("Extras Pack").Parts.First(p => p.Name == "HUD & Meters");  // Frame Meter in it is off by default
        MenuItem TurnAllOn() {
            var line = window.Seen<Button>().First(b => b.DataContext == part && b.Flyout is EntryMenu);
            line.BringIntoView();
            Setup.Settle();
            Hands.Click(window, line);
            return window.Seen<MenuItem>().First(i => Equals(i.Header, "Turn all on"));
        }
        part.Menu().Choose("Turn all off");
        Assert.True(TurnAllOn().IsEffectivelyEnabled);
        Hands.Press(window, PhysicalKey.Escape);
        part.Menu().Choose("Turn all on");
        var entry = TurnAllOn();
        Assert.False(entry.IsEffectivelyEnabled);
        Assert.Equal("Mods that are off by default stay off", ToolTip.GetTip(entry));
        Assert.True(ToolTip.GetShowOnDisabled(entry));
        window.Close();
    }
}
