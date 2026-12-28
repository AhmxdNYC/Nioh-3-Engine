using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What the list of mods tells and refuses, with the real core on the made-up game.</summary>
public class ModListTests {
    const string Outfits = "Modded Outfits", Kimono = "Crimson Kimono", Robe = "Snow Monk Robe";

    static Button Named(MainWindow window, string name) => window.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);
    static void Note(MainWindow window, string name) { Hands.ClickFar(window, Named(window, name)); }
    static string Skin(Desk forge, string slug) => File.ReadAllText(forge.Game.At(Path.Combine("shrine-skins", slug, "skin.json")));

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Packs_own_categories_outfits_and_the_rest_are_groups_with_their_numbers(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        Assert.Equal(["Menu & Overlay", "Extras Pack", "Smooth Frames Pack", "Engine Fix Side Mods", "Mod Packs", Outfits, "Other mods"], forge.Mods.Groups.Select(g => g.Name));
        forge.Mods.AddCategory("Favorites");
        Setup.Settle();
        Assert.Equal("Drop mods here", forge.Group("Favorites").ActiveText);
        forge.OpenGroup("Other mods");
        forge.Row("LootFilter.asi").Menu().First(m => m.Text == "Move to category").Items.Choose("Favorites");
        Assert.Equal("0/1 active", forge.Group("Favorites").ActiveText);
        forge.OpenGroup("Other mods");
        Assert.DoesNotContain(forge.Group("Other mods").Parts.SelectMany(p => p.Rows), r => r.File.StartsWith("LootFilter"));
        // ReShade and other overlays have a category; without one of their own in the list they are with the other mods.
        Assert.Contains(forge.Mods.Categories, c => c.Name == "Graphics & Overlays" && c.Count != "0");
        Assert.All(forge.Mods.Groups, g => Assert.True(window.Shows(g.Name) && window.Shows(g.ActiveText), g.Name));
        window.Close();
    }

    [AvaloniaFact]
    public void A_group_closed_in_a_view_stays_closed_there_and_nowhere_else() {
        var (window, forge) = Setup.Open(1280, 1200);
        Assert.All(forge.Mods.Groups, g => Assert.False(g.Open));
        Hands.Click(window, Named(window, "Active"));
        Assert.All(forge.Mods.Groups, g => Assert.True(g.Open));
        forge.Group("Extras Pack").Flip();
        Setup.Settle();
        Assert.False(window.Shows("Boss Replay"));
        forge.Row("Frame Pacing").Toggle();  // the list is drawn again
        Setup.Settle();
        Assert.False(forge.Group("Extras Pack").Open);
        Assert.True(forge.Group("Smooth Frames Pack").Open);
        Hands.Click(window, Named(window, "Disabled"));
        Assert.True(forge.Group("Extras Pack").Open);
        Hands.Click(window, Named(window, "All mods"));
        Assert.All(forge.Mods.Groups, g => Assert.False(g.Open));
        window.Named<TextBox>("Search").Text = "camera";
        Setup.Settle();
        Assert.All(forge.Mods.Groups, g => Assert.True(g.Open));
        window.Close();
    }

    /// <summary>The card Training and the mods beside it as we ship them, in an open group.</summary>
    public static void WithCard(Desk forge) {
        forge.Game.BossesAndTraining(file => {
            var at = new DirectoryInfo(AppContext.BaseDirectory);
            while (at != null && !File.Exists(Path.Combine(at.FullName, file))) at = at.Parent;
            return Path.Combine(at!.FullName, file);
        });
        forge.Mods.Refresh();
        Setup.Settle();
        forge.OpenGroup("Engine Fix Side Mods");
        Setup.Settle();
    }

    [AvaloniaFact]
    public void Boss_Practice_and_Combo_Trials_are_one_card_with_a_switch_for_each() {
        var (window, forge) = Setup.Open(1280, 1200);
        WithCard(forge);
        var card = forge.Row("Training");
        Assert.True(card.IsCard && window.Shows(card.CardText));
        Assert.False(window.Shows("Combo Trials"));
        Assert.All(new[] { "Boss Rush", "Roguelike" }, name => Assert.True(window.Shows(name) && !forge.Row(name).InCard, name));  // a line of their own
        card.FlipDetails();
        Setup.Settle();
        Assert.All(new[] { "Training", "Combo Trials" }, name => Assert.True(window.Shows(name) && forge.Rows.Any(r => r.Name == name && r.InCard), name));
        if (!card.On) card.Toggle();
        forge.Row("Combo Trials").Toggle();
        Setup.Settle();
        Assert.True(card.On && window.Shows("1 of 2 on"));
        card.Toggle();
        Setup.Settle();
        Assert.True(window.Shows("0 of 2 on"));
        Assert.All(new[] { "Training", "Combo Trials" }, name => Assert.False(forge.Rows.First(r => r.Name == name && r.InCard).On, name));
        card.Toggle();
        Setup.Settle();
        Assert.True(window.Shows("2 of 2 on"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_switch_inside_a_mod_says_when_the_running_game_has_it_already(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        forge.OpenGroup("Menu & Overlay");
        forge.Row("Input History").Toggle();
        Assert.Equal("Input History disabled.", forge.Screens.Message);
        Isolation.WhileTheGameRuns(() => forge.Row("Input History").Toggle());
        Setup.Settle();
        Assert.Equal("Input History enabled — applied live in-game.", forge.Screens.Message);
        Assert.Contains("InputDisplay", File.ReadAllText(forge.Game.At(Path.Combine("Mods", "Tools", "Overlay", "Overlay.ini"))));
        forge.Row("Input History").FlipDetails();
        Setup.Settle();
        Assert.Contains("Live in-game", forge.Row("Input History").Details.MetaText);
        Assert.True(window.Shows(forge.Row("Input History").Details.MetaText));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Two_outfits_on_the_same_armor_need_no_warning(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        forge.OpenGroup(Outfits);
        foreach (string last in new[] { Kimono, Robe }) {
            string other = last == Kimono ? Robe : Kimono;
            forge.Row(last).Toggle();
            Setup.Settle();
            forge.Row(last).Toggle();
            Setup.Settle();
            Assert.True(forge.Row(last).On && forge.Row(other).On);  // each still shows a piece of its own
            Assert.Empty(forge.Row(last).Problems);
            Assert.Empty(forge.Row(other).Problems);
            Assert.Null(forge.Group(Outfits).Warning);
        }
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Each_kind_of_warning_has_its_tag_and_leads_to_its_place(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        // A feature whose mod is off, and a mod that waits for a key in the game.
        string dir = forge.Game.At(Path.Combine("Mods", "FreeCamera"));
        File.AppendAllText(Path.Combine(dir, "manifest.ini"), "[Feature]\r\nId=Zoom\r\nDisplayName=Camera Zoom\r\nSection=Main\r\nKey=Zoom\r\nDefault=0\r\n");
        File.AppendAllText(Path.Combine(dir, "FreeCamera.ini"), "Zoom=1\r\n");
        string cancel = Path.Combine(forge.Game.Folder, "LateStart.asi");
        File.Copy(forge.Game.Download("LateStart.asi"), cancel);
        File.WriteAllText(Path.ChangeExtension(cancel, ".ini"), "[cancel]\r\nenabled_at_start=0\r\nhotkey=0x77\r\n");
        forge.Shell.Menu.Choose("Refresh list");
        forge.OpenAll();

        string[] Tags(string mod) => [.. forge.Row(mod).Problems.Select(p => p.Text)];
        Assert.Equal(["F8 conflict"], Tags("Free Camera"));
        Assert.Contains("Starts off in-game", Tags("LateStart.asi"));
        Assert.Equal(["Pre-DLC2 build"], Tags("OldCameraTweak.asi"));
        forge.Row("Free Camera").Toggle();
        Setup.Settle();
        Assert.Equal(["Needs FreeCamera on"], Tags("Camera Zoom"));

        bool Lit(string mod) => window.Seen<Glow>().Any(g => g.IsLit && g.DataContext is ModRow r && r.Name == mod);
        Note(window, "Needs FreeCamera on");
        Assert.True(Lit("Free Camera"));
        Note(window, "Starts off in-game");
        Assert.True(Lit("LateStart.asi"));
        Hands.ClickFar(window, window.Seen<Button>().First(b => Equals(b.Content, "Start it on")));
        Assert.Contains("enabled_at_start=1", File.ReadAllText(Path.ChangeExtension(cancel, ".ini")));
        Assert.DoesNotContain("Starts off in-game", Tags("LateStart.asi"));
        Note(window, "Pre-DLC2 build");
        Assert.True(Lit("OldCameraTweak.asi"));
        Hands.ClickFar(window, window.Seen<Button>().First(b => Equals(b.Content, "Turn it off")));
        Assert.False(forge.Row("OldCameraTweak.asi").On);
        forge.Row("Free Camera").Toggle();
        Setup.Settle();
        Note(window, "F8 conflict");
        Assert.Equal(ForgeLink.Hotkeys, forge.Shell.Page);
        Assert.Contains("F8", forge.Hotkeys.Shown.KeyText);
        window.Close();
    }

    [AvaloniaFact]
    public void A_warning_opens_its_group_and_ends_a_search_that_hides_it() {
        var (window, forge) = Setup.Open(1280, 800);
        window.Named<TextBox>("Search").Text = "camera";
        Setup.Settle();
        forge.Mods.Reveal(ByName(forge, "Damage Numbers"));
        Setup.Settle();
        Assert.Equal("", forge.Mods.Search);
        Assert.True(forge.Group("Extras Pack").Open);
        Assert.Contains(window.Seen<Glow>(), g => g.IsLit && g.DataContext is ModRow { Name: "Damage Numbers" });
        window.Close();
    }

    static string ByName(Desk forge, string name) { var other = forge.Another(); other.Mods.ExpandAll(); return other.Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows).First(r => r.Name == name).File; }

    [AvaloniaFact]
    public void The_details_of_every_mod_open_with_one_click_and_close_with_another() {
        var (window, forge) = Setup.Open();
        var button = window.Named<Button>("AllDetails");
        Assert.Equal("Show details", button.Content);
        button.Focus(NavigationMethod.Directional);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Hide details", button.Content);
        Assert.All(forge.Mods.Groups, g => Assert.True(g.Open || !g.CanOpen));
        Assert.Equal(forge.Mods.Filters[0].Count, forge.Rows.Count().ToString());
        Assert.All(forge.Rows, r => Assert.True(r.DetailsOpen && r.Details != null, r.Name));
        Assert.NotEmpty(window.Seen<ModDetailsView>());
        forge.Row("Boss Replay").FlipDetails();
        Assert.Equal("Show details", forge.Mods.AllDetailsText);  // not all any more
        Hands.Click(window, button);
        Assert.True(forge.Row("Boss Replay").DetailsOpen);
        Hands.Click(window, button);
        Assert.All(forge.Rows, r => Assert.False(r.DetailsOpen));
        Assert.Empty(window.Seen<ModDetailsView>());
        forge.Mods.Search = "camera";  // only what the list shows
        forge.Mods.ShowAllDetails();
        forge.Mods.Search = "";
        Assert.False(forge.Row("Boss Replay").DetailsOpen);
        Assert.True(forge.Row("Free Camera").DetailsOpen);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_notice_is_put_off_until_the_next_launch_or_done(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1000, tidy);
        // Two loaders that load every mod twice. The player does not want Mod Forge to settle that by itself.
        forge.Shell.Menu.First(m => m.Text?.StartsWith("Auto-fix ASI") == true).Run();
        string old = Path.Combine(forge.Game.Folder, "Nioh3SkillMod.asi");
        File.Copy(forge.Game.Download("Nioh3SkillMod.asi", MadeUpGame.LongBefore), old);
        File.Copy(Path.Combine(forge.Game.Folder, "dinput8.dll"), Path.Combine(forge.Game.Folder, "winmm.dll"));
        forge.Shell.Menu.Choose("Refresh list");
        Hands.Click(window, Named(window, "Needs attention"));
        var notices = window.Named<ItemsControl>("Notices");
        ModNotice Extra() => forge.Mods.Notices.First(n => n.Title.StartsWith("Duplicate ASI loader"));
        ModNotice Old() => forge.Mods.Notices.First(n => n.Title.StartsWith("A mod may not"));
        void Click(ModNotice notice, string button) => Hands.ClickFar(window, notices.Seen<Button>().First(b => b.DataContext == notice && Equals(b.Content, button)));
        Assert.True(notices.Shows(Extra().Title) && notices.Shows(Extra().Text) && notices.Shows(Old().Text));

        Click(Old(), "Not now");
        Assert.Equal("Hidden until the next launch.", forge.Screens.Message);
        Assert.DoesNotContain(forge.Mods.Notices, n => n.Title.StartsWith("A mod may not"));
        forge.Shell.Launch();
        Setup.Settle();
        Click(Old(), "Turn it off");
        Assert.Equal("Turned off 1 mod made for an older game version.", forge.Screens.Message);
        Assert.True(File.Exists(old + ".shrine-off") && !File.Exists(old));

        Click(Extra(), "Remove extra loader");
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "dinput8.dll")) && File.Exists(Path.Combine(forge.Game.Folder, "winmm.dll.shrine-off")), forge.Screens.Message);
        Assert.False(File.Exists(Path.Combine(forge.Game.Folder, "winmm.dll")));
        Assert.DoesNotContain(forge.Mods.Notices, n => n.Title.StartsWith("Duplicate ASI loader"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_outfit_and_a_delete_wait_for_the_game_to_end(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        forge.OpenAll();
        string skin = Skin(forge, "crimson-kimono");
        var files = Directory.GetFiles(forge.Game.Folder, "*", SearchOption.AllDirectories).Where(f => !f.EndsWith(".log")).Order().ToList();
        Isolation.WhileTheGameRuns(() => {
            forge.Row(Kimono).Toggle();
            Setup.Settle();
            Assert.Contains("Nioh 3", forge.Screens.Message);
            Assert.True(forge.Row(Kimono).On);
            forge.Row("Memory Guard").Menu().Choose("Delete...");
            Assert.False(window.Dialogs.IsOpen);
            Assert.Equal("Close Nioh 3 before deleting mod files.", forge.Screens.Message);
        });
        Assert.Equal(skin, Skin(forge, "crimson-kimono"));
        Assert.Equal(files, Directory.GetFiles(forge.Game.Folder, "*", SearchOption.AllDirectories).Where(f => !f.EndsWith(".log")).Order());
        window.Close();
    }
}
