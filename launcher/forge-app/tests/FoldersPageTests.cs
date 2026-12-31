using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

public class FoldersPageTests {
    static (MainWindow Window, Desk Forge, FoldersView View) Open(bool tidy = false, bool open = true, double width = 1280, double height = 800) {
        var (window, forge) = Setup.Open(width, height, tidy, open);
        forge.Shell.Go(ForgeLink.Folders);
        Setup.Settle();
        return (window, forge, window.Named<FoldersView>("FoldersPage"));
    }

    static IEnumerable<FolderRow> Rows(Desk forge) => forge.Shell.Folders.Groups.SelectMany(g => g.Rows);
    static Button Button(FoldersView view, string name) => view.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task Every_place_is_listed_opened_and_copied(bool tidy) {
        var (window, forge, view) = Open(tidy);
        Assert.True(view.Shows(forge.Shell.Folders.Text));
        Assert.All(forge.Shell.Folders.Groups, g => Assert.True(view.Shows(g.Name)));
        Assert.All(Rows(forge), r => Assert.True(view.Shows(r.Name) && view.Shows(r.Text)));
        string fix = Path.Combine("Performance", "EngineFix");  // written as this system does, also in what is said
        Assert.Contains(Rows(forge), r => r.Name == fix);
        if (!OperatingSystem.IsWindows()) Assert.DoesNotContain(view.Seen<TextBlock>(), t => t.Text?.Contains('\\') == true);
        Assert.All(Rows(forge).Where(r => !r.Exists), r => Assert.True(view.Shows(r.OpenTip) && !Button(view, "Open " + r.Name).IsEffectivelyEnabled));
        // The program of the tests itself is the only place outside the made-up home.
        Assert.All(Rows(forge).Where(r => r.Path != null && r.Name != "Mod Forge program"), r => Assert.True(Isolation.IsOurs(r.Path), r.Name));
        Assert.Equal(forge.Game.At("Mods"), Rows(forge).First(r => r.Name == "Mods").Path);
        Assert.True(Rows(forge).First(r => r.Name == "Nioh 3 save folder").Exists);

        int opened = Pretend.Opened.Count;
        Hands.ClickFar(window, Button(view, "Open Nioh 3 game folder"));
        Assert.Equal(forge.Game.Folder, Pretend.Opened.Skip(opened).Single());
        Assert.Equal("Could not open Nioh 3 game folder: nothing is opened in the demo.", forge.Screens.Message);
        Hands.ClickFar(window, Button(view, "Open " + fix));
        Assert.Equal("Could not open " + fix + ": nothing is opened in the demo.", forge.Screens.Message);

        Hands.ClickFar(window, Button(view, "Copy the path of Mods"));
        Assert.Equal("Copied: " + forge.Game.At("Mods"), forge.Screens.Message);
        Assert.Equal(forge.Game.At("Mods"), await window.Clipboard!.TryGetTextAsync());
        window.Close();
    }

    [AvaloniaFact]
    public void Refresh_sees_what_changed_and_keeps_the_rest() {
        var (window, forge, view) = Open();
        Hands.Click(window, view.Named<Button>("Again"));  // the first click also begins the log, which is in the list
        var before = forge.Shell.Folders.Groups;
        Hands.Click(window, view.Named<Button>("Again"));
        Assert.Equal("Folder list refreshed.", forge.Screens.Message);
        Assert.Same(before, forge.Shell.Folders.Groups);
        Directory.CreateDirectory(Path.Combine(forge.Game.Folder, "scripts"));
        Assert.False(Button(view, "Open scripts").IsEffectivelyEnabled);
        Hands.Click(window, view.Named<Button>("Again"));
        Assert.True(Button(view, "Open scripts").IsEffectivelyEnabled);
        Directory.Delete(Path.Combine(forge.Game.Folder, "scripts"));
        Hands.ClickFar(window, Button(view, "Open scripts"));  // gone since the list was drawn
        Assert.StartsWith("scripts was not found", forge.Screens.Message);
        Assert.False(Button(view, "Open scripts").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void Without_a_game_folder_it_says_so_and_fills_when_one_is_opened() {
        var (window, forge, view) = Open(open: false);
        Assert.StartsWith("Choose the game folder to see the mod folders.", view.Named<TextBlock>("Summary").Text);
        Assert.True(view.Shows("Choose the Nioh 3 folder first"));
        forge.Session.Open(forge.Game.Folder, false);
        Setup.Settle();
        Assert.False(view.Shows("Choose the Nioh 3 folder first"));
        Assert.True(Button(view, "Open Nioh 3 game folder").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void Browse_files_asks_for_files_to_install() {
        var (window, _, view) = Open();
        Hands.Click(window, view.Named<Button>("Browse"));
        FileDialogTests.Close(window);
        Assert.True(view.Named<Button>("Browse").IsFocused);
        window.Close();
    }

    [AvaloniaFact]
    public void A_failed_copy_is_said() {
        var (window, forge, _) = Open();
        string? wrong = "";
        new Screens(new ForgeStart { SettingsPath = forge.Game.Settings }, new Dialogs.DialogService(), work => work()).Copy("text", w => wrong = w);
        Assert.Equal("there is no clipboard.", wrong);
        window.Close();
    }
}
