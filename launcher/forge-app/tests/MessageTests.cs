using Shrine;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Forge.App.Views;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What just happened is said in the footer: it never covers a page.</summary>
public class MessageTests {
    static Rect Place(Window window, Control what) => new(what.TranslatePoint(default, window)!.Value, what.Bounds.Size);

    [AvaloniaTheory]
    [InlineData(ForgeLink.Mods, "Page", 1000)]
    [InlineData(ForgeLink.Settings, "SettingsView", 1000)]
    [InlineData(ForgeLink.Hotkeys, "HotkeysView", 1000)]
    [InlineData(ForgeLink.Hotkeys, "HotkeysView", 1280)]
    public void A_message_has_its_own_place_below_the_page(string name, string view, double width) {
        var (window, forge) = Setup.Open(width, 640);
        forge.Shell.Go(name);
        var (page, toast, foot) = (window.Named<Control>(view), window.Named<Border>("Toast"), window.Named<Footer>("Foot"));
        var rows = 0d;
        foreach (var text in new[] { "Saved.", string.Join(" ", Enumerable.Repeat("A long message with a path in it: /games/Nioh3/Nioh3Engine/Mods/Training/Nioh3Training.ini.", 5)) }) {
            forge.Screens.Say(text, null);
            Setup.Settle();
            var (box, all, here) = (Place(window, toast), Place(window, foot), Place(window, page));
            Assert.True(toast.Shows(text));
            Assert.True(here.Bottom <= all.Top && all.Contains(box), text + ": page " + here + ", footer " + all + ", message " + box);
            Assert.Equal(640, all.Bottom);
            if (rows == 0) rows = here.Height;  // a short one moves nothing
            else Assert.True(here.Height > 250, "the page keeps its room: " + here);
        }
        Hands.Click(window, toast);
        Assert.False(toast.IsVisible);
        Assert.True(window.Named<TextBlock>("Version").IsVisible);
        Assert.Equal(rows, Place(window, page).Height);
        window.Close();
    }
}
