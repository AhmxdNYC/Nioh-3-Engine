using System;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

public class SortingTests {
    static Control Row(MainWindow window, string name) =>
        window.Seen<Control>().First(c => c.Classes.Contains("drop") && c.DataContext is var it && (it is ModRow m ? m.Name : it is ModGroup g ? g.Name : it is NavItem n ? n.Name : null) == name);

    static Point At(MainWindow window, Control row, double share) => row.TranslatePoint(new Point(300 > row.Bounds.Width ? 20 : 300, row.Bounds.Height * share), window)!.Value;

    /// <summary>Picks a row up and holds it over another one.</summary>
    public static Point Hold(MainWindow window, string what, string over, double share) {
        var from = At(window, Row(window, what), 0.5);
        window.MouseMove(from);
        window.MouseDown(from, MouseButton.Left);
        window.MouseMove(from + new Vector(0, 6), RawInputModifiers.LeftMouseButton);
        var to = At(window, Row(window, over), share);
        window.MouseMove(to, RawInputModifiers.LeftMouseButton);
        Setup.Settle();
        return to;
    }

    static void Drag(MainWindow window, string what, string over, double share) {
        window.MouseUp(Hold(window, what, over, share), MouseButton.Left);
        Setup.Settle();
    }

    static (MainWindow, Desk) Open(params string[] groups) {
        var (window, forge) = Setup.Open();
        foreach (string name in groups) forge.OpenGroup(name);
        return (window, forge);
    }

    const string Smooth = "Smooth Frames Pack", Extras = "Extras Pack", Outfits = "Modded Outfits", Other = "Other mods", Graphics = "Graphics & Overlays";
    static string[] Names(Desk forge, string group) => [.. forge.Group(group).Parts.SelectMany(p => p.Rows).Select(m => m.Name)];
    static Border Mark(MainWindow window) => window.Named<Border>("DropMark");

    [AvaloniaFact]
    public void A_mod_goes_above_or_below_another_one() {
        var (window, forge) = Open(Smooth);
        Drag(window, "Shader Warmup", "Faster Loading", 0.2);
        Assert.Equal(["Crash Notes", "Shader Warmup", "Faster Loading", "Frame Pacing", "Memory Guard"], Names(forge, Smooth));
        Drag(window, "Crash Notes", "Frame Pacing", 0.8);
        Assert.Equal(["Shader Warmup", "Faster Loading", "Frame Pacing", "Crash Notes", "Memory Guard"], Names(forge, Smooth));
        Assert.All(forge.Rows, m => Assert.Null(m.Details));  // letting go is no click
        Assert.False(Mark(window).IsVisible);
        window.Close();
    }

    [AvaloniaFact]
    public void The_gold_line_shows_where_it_lands() {
        var (window, _) = Open(Smooth);
        Hold(window, "Crash Notes", "Faster Loading", 0.2);
        var row = Row(window, "Faster Loading");
        double top = row.TranslatePoint(default, window)!.Value.Y;
        Assert.True(Mark(window).IsVisible);
        Assert.Equal(top, Mark(window).TranslatePoint(default, window)!.Value.Y, 1.0);
        window.MouseMove(At(window, row, 0.9), RawInputModifiers.LeftMouseButton);
        Setup.Settle();
        Assert.Equal(top + row.Bounds.Height - 2, Mark(window).TranslatePoint(default, window)!.Value.Y, 1.0);
        window.Close();
    }

    [AvaloniaFact]
    public void An_open_pack_only_takes_its_own_mods() {
        var (window, forge) = Open(Smooth, Other);
        window.Height = 1300;
        Setup.Settle();
        Hold(window, "RenoDX — PhotoFilters", "Memory Guard", 0.5);
        Assert.True(window.Sorting.IsDragging);
        Assert.False(Mark(window).IsVisible);
        window.MouseUp(At(window, Row(window, "Memory Guard"), 0.5), MouseButton.Left);
        Setup.Settle();
        Assert.Contains("RenoDX — PhotoFilters", Names(forge, Other));
        window.Close();
    }

    [AvaloniaFact]
    public void Packs_change_places_and_a_group_that_is_a_category_stays() {
        var (window, forge) = Open();
        Drag(window, Smooth, Extras, 0.2);
        Assert.Equal([Smooth, Extras], forge.Mods.Groups.Skip(1).Take(2).Select(g => g.Name));
        Hold(window, Other, Extras, 0.2);
        Assert.False(window.Sorting.IsDragging);
        window.Close();
    }

    [AvaloniaFact]
    public void A_category_in_the_sidebar_takes_a_mod() {
        var (window, forge) = Open(Other);
        window.Named<Sidebar>("Side").ShowCategories(true);
        Setup.Settle();
        Row(window, "LootFilter.asi").BringIntoView();
        Setup.Settle();
        Drag(window, "LootFilter.asi", Graphics, 0.5);
        Assert.Equal("2", forge.Mods.Categories.First(c => c.Name == Graphics).Count);
        Assert.Equal(Graphics, forge.Row("LootFilter.asi").Category);
        window.Close();
    }

    [AvaloniaFact]
    public void Escape_ends_a_drag_and_a_small_move_is_still_a_click() {
        var (window, forge) = Open(Smooth);
        var before = Names(forge, Smooth);
        var at = Hold(window, "Crash Notes", "Faster Loading", 0.2);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(window.Sorting.IsDragging);
        window.MouseUp(at, MouseButton.Left);
        Setup.Settle();
        Assert.Equal(before, Names(forge, Smooth));

        var on = At(window, Row(window, "Memory Guard"), 0.5);
        window.MouseMove(on);
        window.MouseDown(on, MouseButton.Left);
        window.MouseMove(on + new Vector(2, 0), RawInputModifiers.LeftMouseButton);
        window.MouseUp(on + new Vector(2, 0), MouseButton.Left);
        Setup.Settle();
        Assert.NotNull(forge.Row("Memory Guard").Details);
        window.Close();
    }

    [AvaloniaFact]
    public void A_press_on_a_switch_never_drags() {
        var (window, forge) = Open(Smooth);
        var at = Hands.Middle(window, Row(window, "Faster Loading").Seen<Button>().First(b => b.Classes.Contains("switch")));
        window.MouseDown(at, MouseButton.Left);
        window.MouseMove(at + new Vector(0, 60), RawInputModifiers.LeftMouseButton);
        Assert.False(window.Sorting.IsDragging);
        window.MouseUp(at + new Vector(0, 60), MouseButton.Left);
        window.Close();
    }

    [AvaloniaFact(Timeout = 60000)]  // about 4 seconds, much longer on a busy machine
    public async Task The_list_scrolls_while_a_mod_is_held_at_its_edge() {
        var (window, _) = Open(Smooth, Extras, Outfits);
        var list = window.Named<ScrollViewer>("Library");
        Hold(window, "Combo Rank", "Boss Replay", 0.5);
        var low = list.TranslatePoint(new Point(300, list.Bounds.Height - 8), window)!.Value;
        window.MouseMove(low, RawInputModifiers.LeftMouseButton);
        for (int i = 0; i < 100 && list.Offset.Y < 60; i++) await Task.Delay(20, TestContext.Current.CancellationToken);
        Assert.True(list.Offset.Y >= 60);
        var high = list.TranslatePoint(new Point(300, 8), window)!.Value;
        window.MouseMove(high, RawInputModifiers.LeftMouseButton);
        for (int i = 0; i < 100 && list.Offset.Y > 0; i++) await Task.Delay(20, TestContext.Current.CancellationToken);
        Assert.Equal(0, list.Offset.Y);
        Hands.Press(window, PhysicalKey.Escape);
        window.Close();
    }

    [AvaloniaFact]
    public void The_menu_moves_a_mod_without_a_mouse() {
        var (window, forge) = Open(Other);
        forge.Row("LootFilter.asi").Menu().First(e => e.Text == "Move to category").Items.Choose(Graphics);
        Assert.Equal(Graphics, forge.Row("LootFilter.asi").Category);
        window.Close();
    }
}
