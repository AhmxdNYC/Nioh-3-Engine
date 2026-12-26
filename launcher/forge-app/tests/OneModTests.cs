using System;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What can be done with one mod: its details, name, icon, menus and its end. The files are looked at each time.</summary>
public class OneModTests {
    static Button Named(Visual where, string name) => where.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);
    static void Text(MainWindow window, string content) => Hands.ClickFar(window, window.Seen<Button>().First(b => Equals(b.Content, content)));
    static string[] All(string folder) => [.. Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Where(f => Path.GetFileName(f) is not ("shrine-activity.log" or "shrine-names.json")).Order()];

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_details_tell_the_type_the_text_the_file_and_the_size(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1600, tidy);
        forge.OpenAll();
        foreach (var (mod, type, about, size) in new[] {
            ("Boss Replay", "Module", "Fight a boss again from the shrine, with its own rules and a result card.", "1.3 MB"),
            ("OldCameraTweak.asi", "ASI", null, "93 KB"), ("RenoDX — PhotoFilters", "Overlay", null, "2.1 MB"), ("Crimson Kimono", "Skin", null, "MB"),
            ("Controller Overlay", "Built-in", "Shows a controller with the buttons that are pressed.", null)
        }) {
            var row = forge.Row(mod);
            row.FlipDetails();
            Setup.Settle();
            var details = window.Seen<ModDetailsView>().Single(v => v.IsEffectivelyVisible);
            Assert.True(details.Shows(type), mod + " is " + row.Details.TypeText);
            if (about != null) Assert.True(details.Shows(about), mod);
            Assert.True(details.Shows(row.Details.MetaText), mod);
            if (size != null) Assert.True(row.Details.MetaText.Contains(size), row.Details.MetaText);
            row.FlipDetails();
            Setup.Settle();
        }
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_mod_gets_another_name_and_its_own_back(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        forge.OpenGroup("Smooth Frames Pack");
        void Rename(string row, string name) {
            Hands.ClickFar(window, Named(window, "More for " + row));
            Hands.Click(window, window.Seen<MenuItem>().First(i => Equals(i.Header, "Rename")));
            var box = window.Dialogs.Named<TextBox>("Input");
            Assert.True(box.IsFocused);
            box.SelectAll();
            if (name == "") Hands.Press(window, PhysicalKey.Delete); else window.KeyTextInput(name);
            Hands.Press(window, PhysicalKey.Enter);
            Assert.False(window.Dialogs.IsOpen);
        }
        Rename("Memory Guard", "Teapot");
        Assert.True(window.Shows("Teapot"));
        Assert.False(window.Shows("Memory Guard"));
        var next = forge.Another();
        next.Mods.ExpandAll();
        Assert.Contains(next.Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows), r => r.Name == "Teapot");
        Rename("Teapot", "");
        Assert.True(window.Shows("Memory Guard"));
        window.Close();
    }

    [AvaloniaFact]
    public void An_icon_is_picked_typed_or_taken_away_and_is_there_at_the_next_start() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenGroup("Smooth Frames Pack");
        void Open() { forge.Row("Memory Guard").Menu().Choose("Change icon..."); }
        string Icon() => forge.Another().Session.Icons.Get(forge.Row("Memory Guard").File);
        Open();
        Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "⚔️")));
        Assert.Equal("⚔️", Icon());
        Open();
        var own = window.Dialogs.Named<TextBox>("Own");
        own.Focus();
        own.SelectAll();
        window.KeyTextInput("🐙");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("🐙", Icon());
        Assert.Equal("Updated icon for Memory Guard.", forge.Screens.Message);
        Open();
        Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "Clear")));
        Assert.Equal("Cleared icon for Memory Guard.", forge.Screens.Message);
        Assert.Equal("", forge.Session.Icons.Get(forge.Row("Memory Guard").File));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false, false)]
    [InlineData(false, true)]
    [InlineData(true, false)]
    [InlineData(true, true)]
    public void A_mod_is_deleted_after_a_question_with_its_settings_or_without(bool tidy, bool settingsToo) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        // Two mods of other people, each with a settings file: one is deleted, the other stays.
        foreach (string name in new[] { "Goner", "Stayer" }) {
            File.Copy(forge.Game.Download(name + ".asi"), Path.Combine(forge.Game.Folder, name + ".asi"));
            File.WriteAllText(Path.Combine(forge.Game.Folder, name + ".ini"), "[Main]\r\nOn=1\r\n");
        }
        forge.Shell.Menu.Choose("Refresh list");
        forge.OpenGroup("Other mods");
        var before = All(forge.Game.Folder);
        void Ask() {
            Hands.ClickFar(window, Named(window, "More for Goner.asi"));
            Hands.Click(window, window.Seen<MenuItem>().First(i => Equals(i.Header, "Delete...")));
        }
        Ask();
        Hands.Click(window, window.Dialogs.Named<Button>("No"));
        Assert.Equal(before, All(forge.Game.Folder));
        Ask();
        var option = window.Dialogs.Named<CheckBox>("Option");
        Assert.Equal("Also delete companion config file (Goner.ini)", option.Content);
        if (option.IsChecked != settingsToo) Hands.Click(window, option);
        Hands.Click(window, window.Dialogs.Named<Button>("Yes"));
        string[] gone = settingsToo ? ["Goner.asi", "Goner.ini"] : ["Goner.asi"];
        Assert.Equal(before.Where(f => !gone.Contains(Path.GetFileName(f))), All(forge.Game.Folder));
        Assert.StartsWith("Deleted Goner.asi", forge.Screens.Message);
        Assert.DoesNotContain(forge.Rows, r => r.Name == "Goner.asi");
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_module_and_an_outfit_are_deleted_with_their_folders(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1200, tidy);
        forge.OpenAll();
        foreach (var (mod, folder) in new[] { ("Memory Guard", Path.Combine("Mods", "MemoryGuard")), ("Night Heron Armor", Path.Combine("shrine-skins", "night-heron-armor")) }) {
            string there = forge.Game.At(folder);
            Assert.True(Directory.Exists(there));
            forge.Row(mod).Menu().Choose("Delete...");
            if (window.Dialogs.Seen<CheckBox>().FirstOrDefault() is { } option) option.IsChecked = true;
            Hands.Click(window, window.Dialogs.Named<Button>("Yes"));
            Assert.False(Directory.Exists(there), forge.Screens.Message);
            Assert.DoesNotContain(forge.Rows, r => r.Name == mod);
        }
        window.Close();
    }

    /// <summary>The right button of the mouse opens the same menu as the three dots.</summary>
    [AvaloniaFact]
    public void The_right_button_and_the_dots_open_the_same_menu() {
        var (window, forge) = Setup.Open(1280, 1600);
        forge.OpenAll();
        string[] Entries() => [.. window.Seen<MenuItem>().Select(i => i.Header as string ?? "-")];
        void Right(Visual what) {
            var at = Hands.Middle(window, what);
            window.MouseMove(at);
            window.MouseDown(at, MouseButton.Right);
            window.MouseUp(at, MouseButton.Right);
            Setup.Settle();
        }
        foreach (string name in new[] { "Extras Pack", "HUD & Meters", "Boss Replay" }) {
            var dots = window.Seen<Button>().Last(b => AutomationProperties.GetName(b) == "More for " + name);
            Hands.ClickFar(window, dots);
            var byDots = Entries();
            Assert.True(byDots.Length >= 2, name);
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Empty(Entries());
            Right(window.Seen<TextBlock>().Last(t => t.Text == name && t.DataContext == dots.DataContext));
            Assert.Equal(byDots, Entries());
            Hands.Press(window, PhysicalKey.Escape);
        }
        window.Close();
    }

    [AvaloniaFact]
    public void The_keys_in_the_details_lead_to_the_first_of_them_on_the_hotkeys_page() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenAll();
        forge.Row("Boss Replay").FlipDetails();
        Setup.Settle();
        Text(window, forge.Row("Boss Replay").Details.KeysText);
        Assert.Contains("F6", forge.Row("Boss Replay").Details.KeysText);
        Assert.Equal(ForgeLink.Hotkeys, forge.Shell.Page);
        Assert.Contains(window.Seen<Glow>(), g => g.IsLit && (g.DataContext as HotkeyRow)?.KeyText == "F6");
        window.Close();
    }

    static string OnDisk(Desk forge, string file) => Path.Combine([forge.Session.Root, .. file.Split('\\', '/')]);

    /// <summary>The mod gets more files, in the folder where it has its own.</summary>
    internal static void ManyFiles(Desk forge, string mod, int count) {
        forge.OpenAll();
        var row = forge.Row(mod);
        row.FlipDetails();
        string folder = Path.GetDirectoryName(OnDisk(forge, row.Details.Files[0]))!;
        row.FlipDetails();
        for (int i = 0; i < count; i++) File.WriteAllText(Path.Combine(folder, $"extra-{i:00}.txt"), "made up");
        forge.Mods.Refresh();
        Setup.Settle();
    }

    [AvaloniaFact]
    public void The_files_are_folded_away_and_a_long_list_scrolls_with_the_arrows_and_lets_them_out_again() {
        var (window, forge) = Setup.Open(1000, 640);
        ManyFiles(forge, "Crimson Kimono", 40);
        forge.Row("Crimson Kimono").FlipDetails();
        Setup.Settle();
        var details = window.Seen<ModDetailsView>().Single();
        var files = forge.Row("Crimson Kimono").Details.Files;
        Assert.True(files.Count > 40);
        Assert.All(files, f => Assert.True(File.Exists(OnDisk(forge, f)), f));
        Assert.True(details.Shows(files.Count + " files"));
        Assert.DoesNotContain(details.Seen<ScrollViewer>(), s => s.Name == "FileList");

        var fold = details.Named<ToggleButton>("FilesFlip");
        fold.Focus(NavigationMethod.Directional);
        Hands.Press(window, PhysicalKey.Enter);
        var list = details.Seen<ScrollViewer>().Single(s => s.Name == "FileList");
        Assert.All(files, f => Assert.Contains(f, ((TextBlock)list.Content!).Text));
        Assert.InRange(list.Bounds.Height, 60, 150);
        Assert.True(list.Extent.Height > list.Viewport.Height * 2);

        Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.True(list.IsFocused);
        int steps = 0;
        for (; steps < 60 && list.IsFocused; steps++) Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.Equal(list.Extent.Height - list.Viewport.Height, list.Offset.Y, 1.0);
        Assert.False(list.IsFocused, "the arrow leaves the list at its end");
        list.Focus(NavigationMethod.Directional);
        for (int i = 0; i < 60 && list.IsFocused; i++) Hands.Press(window, PhysicalKey.ArrowUp);
        Assert.Equal(0, list.Offset.Y);
        Assert.True(fold.IsFocused);

        // New details of the same mod: the list stays open.
        forge.Row("Crimson Kimono").Toggle();
        Setup.Settle();
        Assert.Contains(details.Seen<ScrollViewer>(), s => s.Name == "FileList");
        fold.Focus();
        Hands.Press(window, PhysicalKey.Space);
        Assert.DoesNotContain(details.Seen<ScrollViewer>(), s => s.Name == "FileList");
        window.Close();
    }

    [AvaloniaFact]
    public void A_mod_of_one_file_says_one_file_and_a_built_in_one_says_nothing() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenAll();
        foreach (var (mod, text) in new[] { ("OldCameraTweak.asi", "1 file"), ("Controller Overlay", null) }) {
            forge.Row(mod).FlipDetails();
            Setup.Settle();
            Assert.Equal(text, forge.Row(mod).Details.FilesText);
            Assert.Equal(text != null, window.Seen<ModDetailsView>().Single().Seen<ToggleButton>().Any(b => b.Name == "FilesFlip"));
            forge.Row(mod).FlipDetails();
        }
        window.Close();
    }
}
