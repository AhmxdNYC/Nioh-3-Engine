using System;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Media;
using Forge.App.Dialogs;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Whether the outfits reach the game: the tag and the reason at their group, and the one message when they work again.</summary>
public class OutfitTests {
    const string Outfits = "Modded Outfits";

    static string Overlay(Desk forge) => forge.Game.At(Path.Combine("Mods", "Outfits", "overlay"));

    /// <summary>What the core built for the game is gone, as after a new install.</summary>
    internal static void Break(Desk forge) {
        Directory.Delete(Overlay(forge), true);
        forge.Shell.Menu.Choose("Refresh list");
    }

    static T Of<T>(MainWindow window, string name) where T : Control => window.Named<Views.ModsPage>("Page").Named<ItemsControl>("Groups").Seen<T>().First(c => c.Name == name && c.DataContext is ModGroup { Name: Outfits });
    static bool There(MainWindow window, string name) => window.Named<Views.ModsPage>("Page").Named<ItemsControl>("Groups").Seen<Control>().Any(c => c.Name == name && c.DataContext is ModGroup { Name: Outfits });

    static void Readable(MainWindow window, TextBlock text) {
        Assert.False(text.TextLayout.TextLines.Any(l => l.HasCollapsed || l.HasOverflowed), text.Text + " is cut");
        Assert.True(text.Bounds.Width >= text.TextLayout.Width - 1, text.Text + " has no room");
        for (Visual? up = text; up != null && up != window; up = Avalonia.VisualTree.VisualExtensions.GetVisualParent(up))
            if (up.ClipToBounds && up is not ScrollViewer) Assert.True(new Rect(up.Bounds.Size).Inflate(1).Contains(new Rect(text.TranslatePoint(default, up)!.Value, text.Bounds.Size)), text.Text + " is cut by " + up);
    }

    [AvaloniaTheory]
    [InlineData(false, 1280, 800)]
    [InlineData(true, 1280, 800)]
    [InlineData(false, 1000, 640)]
    [InlineData(true, 1000, 640)]
    public void Outfits_the_game_does_not_show_say_so_and_why(bool tidy, double width, double height) {
        var (window, forge) = Setup.Open(width, height, tidy);
        Assert.True(File.Exists(Path.Combine(Overlay(forge), "overlay.txt")));
        Assert.Null(forge.Group(Outfits).NotShownReason);
        Assert.False(There(window, "NotShown"));
        Of<Border>(window, "GroupTag").BringIntoView();
        Setup.Settle();
        Readable(window, (TextBlock)Of<Border>(window, "GroupTag").Child!);  // "Auto addresses" was an empty pill at 1000 x 640

        Break(forge);
        foreach (bool open in new[] { false, true }) {
            if (open) forge.OpenGroup(Outfits);
            var tag = Of<Border>(window, "GroupTag");
            window.Named<Button>("ExpandAll").Focus();
            for (int i = 0; i < 30 && (window.FocusManager!.GetFocusedElement() as Control)?.DataContext is not ModGroup { Name: Outfits }; i++) Hands.Press(window, Avalonia.Input.PhysicalKey.ArrowDown);  // as with a pad
            var text = Assert.IsType<TextBlock>(tag.Child);
            Assert.Equal("Not shown in the game", text.Text);
            Assert.Equal(Look.Find<IBrush>("warnTag"), text.Foreground);
            Readable(window, text);
            var why = Of<TextBlock>(window, "NotShown");
            Assert.Equal(forge.Group(Outfits).NotShownReason, why.Text);
            Assert.Contains("they were not built since the last install", why.Text);
            Readable(window, why);
        }
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_headings_are_there_without_any_outfit(bool tidy) {
        var (window, forge) = Setup.Open(1280, 900, tidy, args: game => { Directory.Delete(game.At("shrine-skins"), true); return []; });
        Assert.True(forge.Group(Outfits).Open);
        Assert.Equal(["Nioh 3", "Nioh 2", "Nioh 1"], forge.Group(Outfits).Parts.Select(p => p.Name));
        foreach (var part in forge.Group(Outfits).Parts) {
            Assert.True(window.Shows(part.Name) && window.Shows(part.Empty), part.Name);
            Assert.False(part.HasMods);
        }
        Picture(window, "outfits-none");
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Outfits_are_under_the_game_they_were_made_for(bool tidy) {
        var (window, forge) = Setup.Open(1280, 900, tidy, args: game => {
            string Skin(string slug) => game.At(Path.Combine("shrine-skins", slug, "skin.json"));
            string robe = File.ReadAllText(Skin("snow-monk-robe"));
            File.WriteAllText(Skin("snow-monk-robe"), robe.Replace("Snow Monk Robe", "Snow Monk Robe (from Nioh 2, experimental)"));
            Directory.CreateDirectory(Path.GetDirectoryName(Skin("fox-mask-coat"))!);
            File.WriteAllText(Skin("fox-mask-coat"), "{\"displayName\":\"Fox Mask Coat\",\"kind\":\"nioh1-source\",\"game\":\"nioh1\",\"bytes\":9000000}");
            return [];
        });
        forge.OpenGroup(Outfits);
        Assert.Equal(["Nioh 3: Crimson Kimono, Night Heron Armor", "Nioh 2: Snow Monk Robe (from Nioh 2, experimental)", "Nioh 1: Fox Mask Coat"],
            forge.Group(Outfits).Parts.Select(p => p.Name + ": " + string.Join(", ", p.Rows.Select(r => r.Name))));
        Assert.True(window.Shows(OutfitOrigin.WhyKept));
        Assert.Equal(["Fox Mask Coat"], window.Seen<Button>().Where(b => b.Classes.Contains("switch") && !b.IsEffectivelyEnabled).Select(b => ((ModRow)b.DataContext!).Name));
        Picture(window, "outfits-grouped");
        window.Close();
    }

    static void Picture(MainWindow window, string name) {
        if (Pictures.Folder is not { } folder) return;
        Setup.Settle();
        using var picture = window.CaptureRenderedFrame();
        picture!.Save(Path.Combine(folder, name + ".png"), Avalonia.Media.Imaging.PngBitmapEncoderOptions.Default);
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Outfits_that_are_ready_again_are_said_once(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        Break(forge);
        Screens Again() {
            RdbSkins.OpenFolder(Isolation.Home);  // another folder in between: the core looks once at each
            var next = new Screens(new ForgeStart { Root = forge.Game.Folder, SettingsPath = forge.Game.Settings }, new DialogService(), work => work());
            window.DataContext = next;
            next.Shell.Start();
            next.Shell.Stop();
            Setup.Settle();
            return next;
        }
        var again = Again();
        Assert.StartsWith("Outfits were off: they were not built since the last install.", again.Message);
        Assert.True(window.Named<Footer>("Foot").Shows(again.Message!));
        Assert.Null(again.Mods.Groups.First(g => g.Name == Outfits).NotShownReason);
        Assert.False(There(window, "NotShown"));
        Assert.Equal("Ready — changes save automatically to disk.", Again().Message);
        window.Close();
    }
}
