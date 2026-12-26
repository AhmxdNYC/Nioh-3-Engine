using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Dialogs;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The start: no folder, choosing one, the folder of last time. And what the real app says about pages the core does not have.</summary>
public class StartTests {
    [AvaloniaFact]  // on the one thread of the window tests: it changes for a moment what they all use
    public void The_tests_never_reach_a_real_folder() {
        Isolation.Check();
        Assert.True(Isolation.IsOurs(Path.Combine(Isolation.Home, "a", "b")));
        Assert.False(Isolation.IsOurs(Isolation.Home + "-other"));
        Assert.False(Isolation.IsOurs(Path.Combine(Isolation.Home, "..", "b")));
        Assert.False(Isolation.IsOurs("/home/player/Nioh3"));
        var places = ForgePlatform.Places;
        try {
            ForgePlatform.Places = new LinuxPlaces("/home/player", _ => null);
            Assert.Throws<InvalidOperationException>(Isolation.Check);
            Assert.Throws<InvalidOperationException>(() => new Desk(new DialogService()));
            ForgePlatform.Places = new WindowsPlaces();
            Assert.Throws<InvalidOperationException>(Isolation.Check);
        } finally { ForgePlatform.Places = places; }
        string[] names = ["TMPDIR", "TMP", "TEMP"];
        string temp = Path.Combine(Isolation.Home, "tmp");
        Assert.Equal(temp, Path.TrimEndingDirectorySeparator(Path.GetTempPath()));
        try {
            foreach (string name in names) Environment.SetEnvironmentVariable(name, Path.GetDirectoryName(Isolation.Home));
            Assert.Throws<InvalidOperationException>(Isolation.Check);
        } finally { foreach (string name in names) Environment.SetEnvironmentVariable(name, temp); }
        var start = GameLauncher.StartHook;
        try {
            GameLauncher.StartHook = null;
            Assert.Throws<InvalidOperationException>(Isolation.Check);
        } finally { GameLauncher.StartHook = start; }
        Isolation.Check();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Opening_every_page_and_closing_changes_no_file_but_its_own(bool tidy) {
        using var game = Isolation.Game(tidy);
        Isolation.Saves(game, null);
        string menu = game.At("Mods/Tools/Menu/Nioh3Menu.ini");
        Directory.CreateDirectory(Path.GetDirectoryName(menu)!);
        File.WriteAllText(menu, "[Update]\nLaunchModForge = 0 ; mine");
        Dictionary<string, string> Files() => Directory.GetFiles(game.Everything, "*", SearchOption.AllDirectories)
            .ToDictionary(f => Path.GetRelativePath(game.Everything, f).Replace('\\', '/'), f => Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(File.ReadAllBytes(f))));
        var before = Files();
        for (int start = 0; start < 2; start++) {
            var dialogs = new DialogService();
            var screens = new Screens(new ForgeStart { Root = game.Folder, SettingsPath = game.Settings }, dialogs, work => work());
            var window = new MainWindow { DataContext = screens, Width = 1280, Height = 800 };
            dialogs.Attach(window);
            window.Show();
            screens.Shell.Start();
            foreach (string page in new[] { ForgeLink.Mods, ForgeLink.Settings, ForgeLink.Hotkeys, ForgeLink.Saves, ForgeLink.Folders, ForgeLink.Tools }) { screens.Shell.Go(page); Setup.Settle(); }
            screens.Shell.Stop();
            window.Close();
        }
        var after = Files();
        var changed = before.Keys.Union(after.Keys).Where(f => before.GetValueOrDefault(f) != after.GetValueOrDefault(f)).Order().ToArray();
        // its activity log, and the icons it gives to mods that have none yet
        Assert.Equal(new[] { "shrine-activity.log", "shrine-icons.json" }.Select(f => Path.GetRelativePath(game.Everything, game.At(f)).Replace('\\', '/')), changed);
    }

    [AvaloniaTheory(Timeout = 20000)]
    [InlineData(false)]
    [InlineData(true)]
    public async Task Without_a_folder_the_player_chooses_one_in_the_window_and_it_is_remembered(bool tidy) {
        var (window, forge) = Setup.Open(1280, tidy: tidy, open: false, args: game => tidy ? [game.Download("Dropped.asi")] : []);
        string before = Directory.GetCurrentDirectory();
        try {
            Assert.False(forge.Session.Ready);
            if (tidy) Assert.Equal("Choose the game folder first. Then Dropped.asi is added.", forge.Screens.Message);  // started with a file dropped on the icon
            else Assert.True(window.Shows("No game folder yet"));
            Assert.False(File.Exists(forge.Game.Settings));
            Assert.False(window.Named<Button>("Launch").IsEffectivelyEnabled);
            Assert.Empty(forge.Mods.Groups);
            Directory.SetCurrentDirectory(Path.GetDirectoryName(forge.Game.Folder)!);  // the dialog starts here
            var choose = window.Named<Button>("ChooseFolder");
            Assert.True(choose.IsEffectivelyVisible);
            Hands.Click(window, choose);
            ManagedFileChooser? chooser = null;
            for (int i = 0; i < 200 && chooser?.IsKeyboardFocusWithin != true; i++) {
                await Task.Delay(20, TestContext.Current.CancellationToken);
                Setup.Settle();
                chooser = window.GetVisualDescendants().OfType<ManagedFileChooser>().FirstOrDefault();
            }
            Assert.Empty(window.OwnedWindows);
            string? Here() => ((window.FocusManager!.GetFocusedElement() as Control)?.DataContext as Avalonia.Dialogs.Internal.ManagedFileChooserItemViewModel)?.DisplayName;
            for (int i = 0; i < 10 && Here() != "Nioh3"; i++) Hands.Press(window, PhysicalKey.ArrowDown);
            Assert.Equal("Nioh3", Here());
            Hands.Press(window, PhysicalKey.Enter);
            Hands.Click(window, chooser!.Seen<Button>().First(b => Equals(b.Content, "OK")));
            for (int i = 0; i < 100 && !forge.Session.Ready; i++) { await Task.Delay(20, TestContext.Current.CancellationToken); Setup.Settle(); }
            Assert.Equal(forge.Game.Folder, forge.Session.Root);
            Assert.True(tidy == File.Exists(Path.Combine(forge.Game.Folder, "Dropped.asi.shrine-off")), "the file it was started with is added now: " + forge.Screens.Message);
            Assert.True(window.Shows("Extras Pack"));
            Assert.False(choose.IsEffectivelyVisible);
            Assert.True(window.Named<Button>("Launch").IsEffectivelyEnabled);

            var next = new Screens(new ForgeStart { SettingsPath = forge.Game.Settings }, new DialogService(), work => work()).Shell;  // the next start
            next.Start();
            next.Stop();
            Assert.Equal(forge.Game.Folder, next.Session.Root);
        } finally {
            Directory.SetCurrentDirectory(before);
            window.Close();
        }
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task Another_folder_is_chosen_in_the_menu() {
        var (window, forge) = Setup.Open(1280);
        using var other = new MadeUpGame(false, forge.Game.Everything, "other");  // inside the first one: only its saves may be used
        string before = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(other.Folder);
            forge.Shell.Menu.First(m => m.Text?.StartsWith("Choose game folder") == true).Run();
            FileDialogTests.Shown(window);
            var chooser = window.GetVisualDescendants().OfType<ManagedFileChooser>().First();
            Hands.Click(window, chooser.Seen<Button>().First(b => Equals(b.Content, "OK")));  // the folder it starts in
            for (int i = 0; i < 100 && forge.Session.Root != other.Folder; i++) { await Task.Delay(20, TestContext.Current.CancellationToken); Setup.Settle(); }
            Assert.Equal(other.Folder, forge.Session.Root);
            Assert.Equal(other.Folder, File.ReadAllText(forge.Game.Settings).Trim());
        } finally { Directory.SetCurrentDirectory(before); }
        window.Close();
    }

    [AvaloniaFact]
    public void The_game_in_the_players_Steam_folder_is_found_without_asking() {
        var (window, forge) = Setup.Open(open: false);
        string home = Directory.CreateDirectory(Path.Combine(Isolation.Home, "with-steam")).FullName, game = Path.Combine(home, ".local", "share", "Steam", "steamapps", "common", "Nioh3");
        var places = ForgePlatform.Places;
        try {
            Directory.CreateDirectory(Path.GetDirectoryName(game)!);
            Directory.Move(forge.Game.Folder, game);
            ForgePlatform.Places = new LinuxPlaces(home, _ => null);
            Isolation.Check();
            forge.Start();
            Setup.Settle();
            Assert.Equal(game, forge.Session.Root);
            Assert.True(window.Shows("Extras Pack"));
        } finally {
            ForgePlatform.Places = places;
            window.Close();
            Directory.Delete(home, true);
        }
    }

    [AvaloniaFact]
    public void A_folder_without_the_game_is_refused_with_a_reason() {
        var (window, forge) = Setup.Open(open: false);
        var other = new Screens(new ForgeStart { Root = forge.Game.Outside, SettingsPath = forge.Game.Settings }, new DialogService(), work => work());
        other.Shell.Start();
        other.Shell.Stop();
        Assert.False(other.Shell.Session.Ready);
        Assert.False(string.IsNullOrEmpty(other.Message));
        window.DataContext = other;
        Setup.Settle();
        Assert.True(window.Shows(other.Message!));
        Assert.False(File.Exists(forge.Game.Settings));
        Assert.True(window.Named<Button>("ChooseFolder").IsEffectivelyVisible);
        window.Close();
    }

    [AvaloniaFact]
    public void The_launch_button_hands_the_games_start_to_the_core() {
        var (window, forge) = Setup.Open();
        var hook = GameLauncher.StartHook;
        ProcessStartInfo? started = null;
        try {
            GameLauncher.StartHook = what => started = what;
            Hands.Click(window, window.Named<Button>("Launch"));
            Assert.NotNull(started);
            Assert.StartsWith("Launching anyway. Clashing mods: QuickTravel.asi (two copies). Launch requested", forge.Screens.Message);
        } finally { GameLauncher.StartHook = hook; }
        window.Close();
    }

    [AvaloniaFact]
    public void The_menu_tells_the_games_version_and_the_key_of_the_menu_in_the_game() {
        var (window, forge) = Setup.Open();
        Hands.Click(window, window.Named<Border>("Toast"));  // it takes the place of the version while it is there
        Assert.True(window.Shows("Installed version: DLC2 v3.00.02  (game: v3.00.02)"));
        Assert.Equal("DLC2 v3.00.02", Assert.Single(forge.Shell.GameVersions, v => v.Mine).Name);
        Hands.Click(window, window.Named<Button>("More"));
        Assert.True(window.Shows("✓ DLC2 v3.00.02  ·  your game"));
        Assert.True(window.Shows("F10 or Start ×3"));
        window.Close();
    }
}
