using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Ctrl+F goes to the search of the page, and Escape ends it from anywhere on the page, unless something nearer wants that key.</summary>
public class SearchTests {
    static string Typed(Desk forge) => forge.Shell.Page switch { ForgeLink.Mods => forge.Mods.Search, ForgeLink.Settings => forge.Settings.Search, _ => forge.Hotkeys.Search };

    /// <summary>The page with "camera" in its search.</summary>
    static (MainWindow, Desk, TextBox) Open(string page) {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(page);
        Setup.Settle();
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        var box = window.Named<Toolbar>("Bar").Seen<TextBox>().Single();
        Assert.True(box.IsFocused);
        window.KeyTextInput("camera");
        Setup.Settle();
        Assert.Equal("camera", Typed(forge));
        return (window, forge, box);
    }

    [AvaloniaTheory]
    [InlineData(ForgeLink.Mods)]
    [InlineData(ForgeLink.Settings)]
    [InlineData(ForgeLink.Hotkeys)]
    public void Escape_ends_the_search_from_anywhere_on_the_page(string page) {
        var (window, forge, box) = Open(page);
        Hands.Press(window, PhysicalKey.Escape);  // in the box itself
        Assert.Equal("", Typed(forge));
        foreach (string? start in new[] { "Launch", "More", null }) {
            box.Text = "camera";
            Setup.Settle();
            if (start == null) window.FocusManager!.Focus(null); else window.Named<Button>(start).Focus();
            Hands.Press(window, PhysicalKey.Escape);
            Assert.True(Typed(forge) == "" && string.IsNullOrEmpty(box.Text), start + ": " + Typed(forge));
            if (start != null) Assert.True(window.Named<Button>(start).IsFocused, "the keyboard stays");
        }
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(ForgeLink.Saves)]
    [InlineData(ForgeLink.Folders)]
    [InlineData(ForgeLink.Tools)]
    public void Typing_on_a_page_without_a_search_of_its_own_leads_to_the_mods(string page) {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(page);
        Setup.Settle();
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        var box = window.Named<Toolbar>("Bar").Seen<TextBox>().Single();
        Assert.True(box.IsFocused);
        Assert.Equal(page, forge.Shell.Page);  // the box alone changes nothing
        window.KeyTextInput("cam");
        Setup.Settle();
        Assert.Equal(ForgeLink.Mods, forge.Shell.Page);
        Assert.True(box.IsFocused, "the keyboard stays in the box");
        window.KeyTextInput("era");
        Setup.Settle();
        Assert.Equal("camera", forge.Mods.Search);
        Assert.True(window.Shows("Free Camera"));
        forge.Shell.Go(page);
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal(("", page), (forge.Mods.Search, forge.Shell.Page));  // an ended search stays where it is
        window.Close();
    }

    [AvaloniaFact]
    public void The_page_to_remove_everything_has_no_search() {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(ForgeLink.Uninstall);
        Setup.Settle();
        Assert.Empty(window.Named<Toolbar>("Bar").Seen<TextBox>());
        window.Close();
    }

    [AvaloniaFact]
    public void A_group_closed_during_a_search_does_not_hide_the_next_hit() {
        var (window, forge, box) = Open(ForgeLink.Mods);
        var group = forge.Mods.Groups.First(g => g.Parts.SelectMany(p => p.Rows).Any(r => r.Name == "Free Camera"));
        group.Flip();
        Setup.Settle();
        Assert.False(window.Shows("Free Camera"));
        box.Text = "free cam";
        Setup.Settle();
        Assert.True(window.Shows("Free Camera"));
        window.Close();
    }

    [AvaloniaFact]
    public void Escape_in_the_list_ends_the_search_and_leaves_the_keyboard_on_the_page() {
        var (window, forge, _) = Open(ForgeLink.Mods);
        var on = window.Seen<Button>().First(b => AutomationProperties.GetName(b) == "Free Camera" && b.Classes.Contains("switch"));
        on.Focus();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("", forge.Mods.Search);
        Assert.True(window.FocusManager!.GetFocusedElement() is Control { IsEffectivelyVisible: true });
        window.Close();
    }

    [AvaloniaFact]
    public void What_is_open_over_the_page_gets_Escape_first() {
        var (window, forge, _) = Open(ForgeLink.Mods);
        void Once(string what) {
            Hands.Press(window, PhysicalKey.Escape);
            Assert.True(forge.Mods.Search == "camera", what + " wanted that Escape");
        }
        forge.Row("Free Camera").Menu().Choose("Rename");
        Once("a card");
        Assert.False(window.Dialogs.IsOpen);

        var more = window.Named<Button>("More");
        Hands.Click(window, more);
        Assert.True(more.Flyout!.IsOpen);
        Once("the menu");
        Assert.False(more.Flyout.IsOpen);

        var dots = window.Seen<Button>().First(b => AutomationProperties.GetName(b) == "More for Free Camera");
        Hands.Click(window, dots);
        Assert.True(dots.Flyout!.IsOpen);
        Once("the menu of a mod");
        Assert.False(dots.Flyout.IsOpen);

        window.Named<Sidebar>("Side").ShowCategories(true);
        window.Named<Sidebar>("Side").AskCategory();
        Setup.Settle();
        Once("the box for a category");
        Assert.False(window.Named<TextBox>("CategoryName").IsEffectivelyVisible);

        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("", forge.Mods.Search);
        window.Close();
    }

    [AvaloniaFact]
    public void A_key_that_is_waited_for_and_an_open_list_get_Escape_first() {
        var (window, forge, _) = Open(ForgeLink.Hotkeys);
        HotkeysPageTests.Key(forge, HotkeysPageTests.Camera).Listen();
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Null(forge.Hotkeys.Capture);
        Assert.Equal("camera", forge.Hotkeys.Search);

        forge.Shell.Go(ForgeLink.Settings);
        forge.Settings.Search = "Waiting";
        Setup.Settle();
        var list = window.Named<Control>("SettingsView").Seen<ComboBox>().First();
        list.Focus();
        list.IsDropDownOpen = true;
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(list.IsDropDownOpen);
        Assert.Equal("Waiting", forge.Settings.Search);

        forge.Settings.Search = "Highest";
        Setup.Settle();
        var number = window.Named<Control>("SettingsView").Seen<ValueBox>().First(b => b.DataContext is Shrine.SettingRow { Name: "Highest frame rate" });
        number.Focus();
        number.SelectAll();
        window.KeyTextInput("77");
        Hands.Press(window, PhysicalKey.Escape);  // the old value first
        Assert.Equal("120", number.Text);
        Assert.Equal("Highest", forge.Settings.Search);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("", forge.Settings.Search);
        window.Close();
    }
}
