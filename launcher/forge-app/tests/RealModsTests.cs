using Forge.Demo;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Views;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What the Mods page changes on the disk and what the core answers, in both layouts of a game folder.</summary>
public class RealModsTests {
    static Button Named(MainWindow window, string name) => window.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_switch_is_still_so_after_the_next_start(bool tidy) {
        var (window, forge) = Setup.Open(tidy: tidy);
        forge.OpenAll();
        foreach (string name in new[] { "Boss Replay", "LootFilter.asi", "Night Heron Armor" }) {
            bool was = forge.Row(name).On;
            forge.Row(name).Toggle();
            Setup.Settle();
            Assert.True(!was == forge.Row(name).On, name + ": " + forge.Screens.Message);
        }
        var next = forge.Another();
        next.Mods.ExpandAll();
        bool On(string name) => next.Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows).First(r => r.Name == name).On;
        Assert.False(On("Boss Replay"));
        Assert.True(On("LootFilter.asi"));
        Assert.True(On("Night Heron Armor"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Turning_off_a_mod_that_another_one_needs_asks_first(bool tidy) {
        var (window, forge) = Setup.Open(tidy: tidy);
        forge.OpenGroup("Extras Pack");
        forge.Row("Practice Dummy").Toggle();
        forge.Row("Slow Motion").Toggle();
        Setup.Settle();
        Assert.True(forge.Row("Practice Dummy").On);  // it is needed, so it came on too
        forge.Row("Practice Dummy").Toggle();
        Setup.Settle();
        Assert.True(window.Dialogs.IsOpen);
        Assert.Contains(window.Dialogs.Seen<TextBlock>(), t => t.Text?.Contains("Slow Motion") == true);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(forge.Row("Practice Dummy").On);
        forge.Row("Practice Dummy").Toggle();
        Setup.Settle();
        Hands.Click(window, window.Dialogs.Seen<Button>().Last());
        Assert.False(forge.Row("Practice Dummy").On);
        Assert.False(forge.Row("Slow Motion").On);
        window.Close();
    }

    [AvaloniaFact]
    public void Slow_work_says_what_it_does_and_nothing_else_starts_meanwhile() {
        var (window, forge) = Setup.Open();
        forge.OpenGroup("Modded Outfits");
        var later = new Queue<Action>();
        forge.Mods.Worker = later.Enqueue;
        Named(window, "Snow Monk Robe").BringIntoView();
        Setup.Settle();
        Hands.Click(window, Named(window, "Snow Monk Robe"));
        Assert.NotNull(forge.Mods.BusyText);
        Assert.True(window.Shows(forge.Mods.BusyText));
        Assert.False(forge.Mods.CanInstall);
        Hands.Click(window, Named(window, "Crimson Kimono"));
        Assert.StartsWith("Wait a moment", forge.Screens.Message);
        Assert.Single(later);
        later.Dequeue()();
        Setup.Settle();
        Assert.Null(forge.Mods.BusyText);
        Assert.False(forge.Row("Snow Monk Robe").On, forge.Screens.Message);
        Assert.True(forge.Row("Crimson Kimono").On);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_change_from_another_program_is_seen_when_the_window_comes_back(bool tidy) {
        var (window, forge) = Setup.Open(tidy: tidy);
        var other = new Window();
        other.Show();
        other.Activate();
        Hands.Leave(window);
        var elsewhere = forge.Another();
        elsewhere.Mods.ExpandAll();
        elsewhere.Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows).First(r => r.Name == "Boss Replay").Toggle();
        Assert.Equal("18", forge.Mods.Filters[1].Count);
        bool came = false;
        window.Activated += (_, _) => came = true;
        window.Activate();
        Setup.Settle();
        Assert.True(came);
        Assert.Equal("17", forge.Mods.Filters[1].Count);
        other.Close();
        window.Close();
    }

    [AvaloniaFact]
    public void Two_copies_say_where_their_files_are() {
        var (window, forge) = Setup.Open();
        forge.OpenGroup("Other mods");
        forge.Row("QuickTravel.asi").FlipDetails();
        Setup.Settle();
        var show = window.Seen<Button>().First(b => Equals(b.Content, "Show the files"));
        show.BringIntoView();
        Setup.Settle();
        Pretend.Opened.Clear();
        Hands.Click(window, show);
        Assert.EndsWith("QuickTravel.asi", Assert.Single(Pretend.Opened));
        Assert.StartsWith("Could not open QuickTravel.asi: ", forge.Screens.Message);  // the demo opens nothing, and the player is told
        window.Close();
    }

    [AvaloniaFact]
    public void Needs_attention_has_the_notices_and_tells_each_kind_of_warning() {
        var (window, forge) = Setup.Open(height: 1600);
        Assert.False(window.Named<ItemsControl>("Notices").IsVisible);
        Hands.Click(window, Named(window, "Needs attention"));
        Assert.True(window.Named<ItemsControl>("Notices").IsVisible);
        Assert.NotEmpty(forge.Mods.Notices);
        var said = forge.Rows.SelectMany(r => r.Problems).Select(p => p.Text).ToList();
        Assert.All(new[] { "Two copies", "F8 conflict", "Pre-DLC2 build" }, text => Assert.Contains(text, said));
        Assert.All(said, text => Assert.True(window.Shows(text), text));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_outfit_option_is_kept_and_the_list_keeps_the_keyboard(bool tidy) {
        var (window, forge) = Setup.Open(height: 1400, tidy: tidy);
        forge.OpenGroup("Modded Outfits");
        forge.Row("Crimson Kimono").FlipDetails();
        Setup.Settle();
        var sleeves = window.Seen<ComboBox>().Last();
        sleeves.Focus();
        foreach (var key in new[] { PhysicalKey.Enter, PhysicalKey.ArrowDown, PhysicalKey.Enter }) Hands.Press(window, key);
        var now = forge.Row("Crimson Kimono").Details.Options.Last();
        Assert.True(now.Selected == 1, forge.Screens.Message + " / " + sleeves.SelectedIndex);
        Assert.Equal("Short", now.Values[now.Selected]);
        Assert.Contains("\"Short\"", File.ReadAllText(forge.Game.At(Path.Combine("shrine-skins", "crimson-kimono", "skin.json"))).Split("choice").Last());
        Setup.Settle();
        Assert.Equal(1, Assert.IsType<ComboBox>(window.FocusManager!.GetFocusedElement()).SelectedIndex);
        window.Close();
    }

    [AvaloniaFact]
    public void A_group_a_part_and_all_mods_have_one_switch() {
        var (window, forge) = Setup.Open();
        forge.OpenAll();
        var part = forge.Group("Extras Pack").Parts.First(p => p.Name == "HUD & Meters");
        part.Menu().Choose("Turn all off");
        Assert.All(part.Rows, r => Assert.False(r.On));
        part.Menu().Choose("Turn all on");
        Assert.All(part.Rows, r => Assert.Equal(r.Name != "Frame Meter", r.On));  // that one is off by default: only its own switch turns it on
        forge.Group("Smooth Frames Pack").Menu().Choose("Turn all off");
        Assert.True(window.Shows("0/5 active"));
        forge.Shell.Menu.Choose("Disable all mods");
        Assert.All(forge.Rows, r => Assert.False(r.On && !r.Conflict));
        Assert.False(forge.Shell.Menu.First(i => i.Text == "Disable all mods").Enabled);
        forge.Shell.Menu.Choose("Enable all mods");
        string[] byHand = ["Crash Notes", "Weather Picker", "Frame Meter", "Slow Motion", "Clean Screen", "Controller Overlay"];  // off by default: only their own switch turns them on
        Assert.All(forge.Rows, r => Assert.True(r.Conflict || r.On != byHand.Contains(r.Name), r.Name + ": " + forge.Screens.Message));
        Assert.Contains("6 mods that are off by default stay off.", forge.Screens.Message);
        Assert.False(forge.Shell.Menu.First(i => i.Text == "Enable all mods").Enabled);
        window.Close();
    }

    [AvaloniaFact]
    public void The_search_finds_a_nickname_and_a_file_name() {
        var (window, forge) = Setup.Open();
        forge.OpenAll();
        forge.Mods.Rename(forge.Row("Memory Guard").File, "Teapot");
        foreach (string text in new[] { "teap", "memoryg" }) {
            window.Named<TextBox>("Search").Text = text;
            Setup.Settle();
            Assert.Equal(["Teapot"], forge.Rows.Select(r => r.Name));
            Assert.Equal("1 of 27 mods", window.Named<TextBlock>("Count").Text);
        }
        window.Close();
    }

    [AvaloniaFact]
    public void Refresh_list_finds_a_file_that_was_put_there_by_hand() {
        var (window, forge) = Setup.Open();
        File.Copy(forge.Game.Download("LateMod.asi"), Path.Combine(forge.Game.Folder, "LateMod.asi"));
        forge.Shell.Menu.Choose("Refresh list");
        Assert.Equal("28", forge.Mods.Filters[0].Count);
        window.Close();
    }

    [AvaloniaFact]
    public void Bonus_lines_with_other_mods_are_lit_only_while_the_other_one_is_on() {
        var (window, forge) = Setup.Open(height: 1400);
        forge.OpenGroup("Extras Pack");
        forge.Row("Boss Replay").FlipDetails();
        Assert.Equal([true, false], forge.Row("Boss Replay").Details.Combos.Select(c => c.Lit));
        forge.Row("Combo Rank").Toggle();
        Setup.Settle();
        Assert.All(forge.Row("Boss Replay").Details.Combos, c => Assert.False(c.Lit));
        window.Close();
    }

    [AvaloniaFact]
    public void The_category_box_in_the_sidebar_makes_one_and_tells_why_not() {
        var (window, forge) = Setup.Open();
        void Type(string text) { Avalonia.Headless.HeadlessWindowExtensions.KeyTextInput(window, text); Hands.Press(window, PhysicalKey.Enter); }
        forge.Shell.Menu.Choose("New category...");
        Assert.True(window.Named<TextBox>("CategoryName").IsKeyboardFocusWithin);
        Type("Favorites");
        Assert.Contains(forge.Mods.Categories, c => c.Name == "Favorites");
        Assert.True(window.Shows("Favorites"));
        forge.Shell.Menu.Choose("New category...");
        Type("Favorites");
        Assert.Single(forge.Mods.Categories, c => c.Name == "Favorites");
        Assert.False(string.IsNullOrEmpty(forge.Screens.Message));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_tool_is_a_group_of_its_switches_and_each_writes_its_own_settings_file(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        string ini = forge.Game.At(Path.Combine("Mods", "Tools", "Overlay", "Overlay.ini"));
        Assert.DoesNotContain(forge.Mods.Groups, g => g.Name.Contains("Quiet"));
        forge.OpenGroup("Menu & Overlay");
        Assert.Equal(4, forge.Group("Menu & Overlay").Parts.Sum(p => p.Rows.Count));
        foreach (string text in new[] { "Menu & Overlay", "2/4 active", "Controller Overlay", "Input History", "Clean Screen", "Hide Overlays in Menus" }) Assert.True(window.Shows(text), text);
        Assert.Contains("ControllerDisplay = 0", File.ReadAllText(ini));
        string rest = File.ReadAllText(ini);
        var button = window.Seen<Button>().Single(b => b.Classes.Contains("switch") && Avalonia.Automation.AutomationProperties.GetName(b) == "Controller Overlay");
        Hands.ClickFar(window, button);
        Assert.True(forge.Row("Controller Overlay").On);
        Assert.True(window.Shows("3/4 active"));
        Assert.Equal(rest.Replace("ControllerDisplay = 0", "ControllerDisplay = 1"), File.ReadAllText(ini).Replace("ControllerDisplay=1", "ControllerDisplay = 1"));
        forge.Row("Controller Overlay").FlipDetails();
        Setup.Settle();
        Assert.True(window.Shows("Shows a controller with the buttons that are pressed."));
        window.Close();
    }

    /// <summary>The in-game menu is one of our own mods: it is no group, and its switches are with our other mods.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_switches_of_the_in_game_menu_are_with_our_mods(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        string menu = forge.Game.At(Path.Combine("Mods", "Tools", "Menu")), ini = Path.Combine(menu, "Nioh3Menu.ini");
        forge.OpenGroup("Engine Fix Side Mods");
        int before = forge.Group("Engine Fix Side Mods").Parts.Sum(p => p.Rows.Count);
        File.AppendAllLines(Path.Combine(menu, "manifest.ini"), ["[Feature]", "Id=InputDisplay", "DisplayName=Key History", "Category=HUD & Meters", "Section=Menu", "Key=InputDisplay", "Default=0", "Live=1"]);
        forge.Shell.Menu.Choose("Refresh list");
        Setup.Settle();
        Assert.DoesNotContain(forge.Mods.Groups, g => g.Name == "Mod Menu");
        Assert.Equal(before + 1, forge.Group("Engine Fix Side Mods").Parts.Sum(p => p.Rows.Count));
        Assert.True(window.Shows("Key History"));
        Assert.False(forge.Row("Key History").On);
        Hands.ClickFar(window, window.Seen<Button>().Single(b => b.Classes.Contains("switch") && AutomationProperties.GetName(b) == "Key History"));
        Assert.True(forge.Row("Key History").On);
        Assert.Contains("InputDisplay=1", File.ReadAllText(ini).Replace(" ", ""));
        Assert.Contains("Key=F10", File.ReadAllText(ini).Replace(" ", ""));
        window.Close();
    }
}
