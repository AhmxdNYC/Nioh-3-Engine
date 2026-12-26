using Shrine;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Views;
using Xunit;

using static Forge.App.Tests.Hands;

namespace Forge.App.Tests;

public class ModsPageTests {
    static T Labelled<T>(Visual root, string label) where T : Control => root.Seen<T>().First(c => AutomationProperties.GetName(c) == label);

    [AvaloniaTheory]
    [InlineData(ForgeLink.Settings)]
    [InlineData(ForgeLink.Hotkeys)]
    [InlineData(ForgeLink.Saves)]
    [InlineData(ForgeLink.Folders)]
    [InlineData(ForgeLink.Tools)]
    public void A_page_opens_from_the_sidebar_and_leads_back(string page) {
        var (window, forge) = Setup.Open();
        forge.Shell.Go(ForgeLink.Tools);
        Setup.Settle();
        Click(window, Labelled<Button>(window, forge.Shell.Pages.First(p => p.Id == page).Name));
        Assert.Equal(page, forge.Shell.Page);
        Assert.Single(window.Seen<TextBlock>(), t => t.Text == forge.Shell.PageTitle && t.FontSize > 30);
        Assert.Empty(window.Seen<Views.ModsPage>());
        Click(window, Labelled<Button>(window, "Mods"));
        Assert.Single(window.Seen<Views.ModsPage>());
        window.Close();
    }

    [AvaloniaFact]
    public void Groups_start_closed_and_a_click_on_the_line_opens_and_closes_one() {
        var (window, _) = Setup.Open();
        Assert.DoesNotContain(window.Seen<Button>(), b => b.Classes.Contains("switch"));
        Assert.True(window.Named<Control>("DropBox").IsEffectivelyVisible);
        var title = window.Seen<TextBlock>().First(t => t.Text == "Smooth Frames Pack");
        Click(window, title);
        Assert.True(window.Shows("Frame Pacing"));
        Assert.False(window.Shows("Damage Numbers"));
        Assert.False(window.Named<Control>("DropBox").IsEffectivelyVisible);
        Click(window, title);
        Assert.False(window.Shows("Frame Pacing"));
        window.Close();
    }

    [AvaloniaFact]
    public void The_arrow_opens_its_group_once() {
        var (window, forge) = Setup.Open();
        Click(window, Labelled<Button>(window, "Show 5 mods"));
        Assert.True(forge.Group("Smooth Frames Pack").Open);
        Assert.True(window.Shows("Frame Pacing"));
        window.Close();
    }

    [AvaloniaFact]
    public void Expand_all_opens_every_group_and_then_closes_them() {
        var (window, forge) = Setup.Open();
        var button = window.Named<Button>("ExpandAll");
        Click(window, button);
        Assert.All(forge.Mods.Groups, g => Assert.True(g.Open));
        Assert.True(window.Shows("Collapse all"));
        Click(window, button);
        Assert.All(forge.Mods.Groups, g => Assert.False(g.Open));
        window.Close();
    }

    [AvaloniaFact]
    public void A_part_of_a_pack_closes_on_its_own() {
        var (window, _) = Setup.Open();
        Click(window, Labelled<Button>(window, "Show 8 mods"));
        Click(window, Labelled<Button>(window, "HUD & Meters"));
        Assert.False(window.Shows("Damage Numbers"));
        Assert.True(window.Shows("Boss Replay"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("Active", "Frame Pacing", "Crash Notes")]
    [InlineData("Disabled", "Crash Notes", "Frame Pacing")]
    [InlineData("Needs attention", "Damage Numbers", "Frame Pacing")]
    public void A_view_shows_only_its_mods(string view, string shown, string hidden) {
        var (window, _) = Setup.Open();
        Click(window, Labelled<Button>(window, view));
        Assert.Equal(view, window.Named<Views.ModsPage>("Page").Named<TextBlock>("Title").Text);
        Assert.True(window.Shows(shown));
        Assert.False(window.Shows(hidden));
        Click(window, Labelled<Button>(window, "All mods"));
        Assert.False(window.Shows(shown));  // the groups are closed again
        window.Close();
    }

    [AvaloniaFact]
    public void Typing_in_the_search_filters_and_Escape_clears_it() {
        var (window, forge) = Setup.Open();
        Press(window, PhysicalKey.F, RawInputModifiers.Control);
        window.KeyTextInput("camera");
        Setup.Settle();
        Assert.Equal("camera", forge.Mods.Search);
        Assert.True(window.Shows("Free Camera"));
        Assert.True(window.Shows("OldCameraTweak.asi"));
        Assert.False(window.Shows("Modded Outfits"));
        Assert.Equal("2 of 27 mods", window.Named<TextBlock>("Count").Text);
        window.KeyTextInput("zzz");
        Setup.Settle();
        Assert.True(window.Named<TextBlock>("EmptyNote").IsEffectivelyVisible);
        Press(window, PhysicalKey.Escape);
        Assert.Equal("", forge.Mods.Search);
        Assert.Equal(7, forge.Mods.Groups.Count);
        window.Close();
    }

    [AvaloniaFact]
    public void A_category_shows_only_its_groups() {
        var (window, _) = Setup.Open();
        Click(window, window.Named<Button>("Categories"));
        Click(window, Labelled<Button>(window, "Skins"));
        Assert.True(window.Shows("Crimson Kimono"));
        Assert.False(window.Shows("Extras Pack"));
        window.Close();
    }

    [AvaloniaFact]
    public void The_switch_asks_the_view_model_and_shows_what_it_answers() {
        var (window, forge) = Setup.Open();
        Click(window, Labelled<Button>(window, "Show 5 mods"));
        var mod = forge.Row("Frame Pacing");
        var button = Labelled<Button>(window, "Frame Pacing");
        Assert.Contains("on", button.Classes);
        Click(window, button);
        Assert.False(mod.On);
        Assert.DoesNotContain("on", button.Classes);
        Assert.Equal("3/5 active", forge.Group("Smooth Frames Pack").ActiveText);
        Assert.Contains("FramePacingDemo", File.ReadAllText(forge.Game.At("Nioh3Engine.ini")));
        Assert.Null(mod.Details);  // the click did not also open the line
        window.Close();
    }

    [AvaloniaFact]
    public void Two_copies_of_a_mod_have_a_tag_and_no_switch() {
        var (window, forge) = Setup.Open();
        forge.OpenGroup("Other mods");
        Assert.True(window.Shows("Conflict"));
        Assert.DoesNotContain(window.Seen<Button>(), b => b.Classes.Contains("switch") && AutomationProperties.GetName(b) == "QuickTravel.asi");
        window.Close();
    }

    [AvaloniaFact]
    public void A_warning_leads_to_its_mod() {
        var (window, forge) = Setup.Open();
        Click(window, Labelled<Button>(window, "2 warnings"));
        var mod = forge.Row("Damage Numbers");
        Assert.Contains(window.Seen<Glow>(), g => g.IsLit && g.DataContext == mod);
        Assert.True(window.Shows("Damage Numbers"));
        window.Close();
    }

    [AvaloniaFact]
    public void More_opens_a_menu_that_closes_after_a_choice() {
        var (window, forge) = Setup.Open();
        Click(window, window.Named<Button>("More"));
        Assert.True(window.Named<Button>("More").Flyout!.IsOpen);
        Click(window, Labelled<Button>(window, "Tools"));
        Assert.Equal(ForgeLink.Tools, forge.Shell.Page);
        Assert.False(window.Named<Button>("More").Flyout!.IsOpen);
        window.Close();
    }

    [AvaloniaFact]
    public void The_three_dots_open_the_menu_of_that_mod() {
        var (window, forge) = Setup.Open();
        Click(window, Labelled<Button>(window, "Show 5 mods"));
        var dots = Labelled<Button>(window, "More for Shader Warmup");
        dots.BringIntoView();
        Setup.Settle();
        Click(window, dots);
        Click(window, window.Seen<MenuItem>().First(i => Equals(i.Header, "Turn off")));
        Assert.False(forge.Row("Shader Warmup").On);
        window.Close();
    }

    /// <summary>Tab walks through everything that can be used, each once, and inside a line from left to right.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_keyboard_reaches_every_control_in_order(bool everythingOpen) {
        var (window, forge) = Setup.Open(1280, 8000);  // tall: nothing has to scroll
        if (everythingOpen) {
            window.Named<Sidebar>("Side").ShowCategories(true);
            forge.OpenAll();
            foreach (var mod in forge.Rows.ToList()) mod.FlipDetails();
            Setup.Settle();
        }
        var want = window.Seen<Control>().Where(c => c is Button or TextBox or ComboBox && c.Focusable && c.IsEffectivelyEnabled).ToHashSet();
        var reached = new List<Control>();
        for (int i = 0; i <= want.Count + 5; i++) {
            Press(window, PhysicalKey.Tab);
            var now = (Control)window.FocusManager!.GetFocusedElement()!;
            if (reached.Contains(now)) break;
            reached.Add(now);
        }
        Assert.Empty(want.Except(reached).Select(Tell));
        Assert.Empty(reached.Except(want).Select(Tell));
        var page = window.Named<Views.ModsPage>("Page");
        foreach (var part in new Visual[] { window.Named<Toolbar>("Bar"), window.Named<Sidebar>("Side"), page }) {
            var spots = reached.Where(c => part.IsVisualAncestorOf(c)).Select(c => (Who: c, At: c.TranslatePoint(new Point(0, c.Bounds.Height / 2), window)!.Value)).ToList();
            for (int i = 1; i < spots.Count; i++) {
                var (before, after) = (spots[i - 1], spots[i]);
                bool sameLine = System.Math.Abs(before.At.Y - after.At.Y) < 12;
                Assert.True(sameLine ? before.At.X < after.At.X : before.At.Y < after.At.Y, Tell(before.Who) + " comes before " + Tell(after.Who));
            }
        }
        window.Close();
    }

    static string Tell(Control c) => c.GetType().Name + " " + (AutomationProperties.GetName(c) ?? c.Name ?? (c as Button)?.Content as string);

    [AvaloniaFact]
    public void Every_button_has_a_name_for_a_screen_reader() {
        var (window, forge) = Setup.Open(1280, 2400);
        forge.OpenAll();
        Assert.Empty(window.Seen<Button>().Where(b => string.IsNullOrEmpty(AutomationProperties.GetName(b)) && b.Content is not string).Select(b => b.Name ?? b.ToString()));
        window.Close();
    }

    [AvaloniaFact]
    public void Every_group_and_sidebar_entry_draws_its_icon() {
        var (window, _) = Setup.Open();
        var icons = window.Seen<LineIcon>().ToList();
        Assert.Equal(7, icons.Count(i => i.Width == 37));
        Assert.All(icons, i => Assert.NotNull(i.Data));
        window.Close();
    }
}
