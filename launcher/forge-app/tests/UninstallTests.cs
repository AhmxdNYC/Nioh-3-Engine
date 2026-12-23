using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json;
using System.Threading;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The uninstaller in the app, on made-up game folders. The trash is the one of the made-up home folder; without it no test runs.</summary>
public class UninstallTests {
    static string Trash => Path.Combine(ForgePlatform.TrashFolder ?? throw new InvalidOperationException("The trash is the real one."), "files");

    static (MainWindow Window, Desk Forge, UninstallView View) Open(bool tidy = false, double width = 1280, double height = 800) {
        Isolation.Check();
        Assert.True(Isolation.IsOurs(Trash));
        var (window, forge) = Setup.Open(width, height, tidy: tidy);
        Assert.True(Isolation.IsOurs(forge.Game.Folder));
        forge.Shell.Menu.Choose("Uninstall...");
        Setup.Settle();
        return (window, forge, window.Named<UninstallView>("UninstallPage"));
    }

    /// <summary>Uninstall stands in the sidebar of every page, also without a game folder and in the smallest window: nobody has to look for it in a menu.</summary>
    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void Every_page_has_Uninstall_in_its_sidebar(double width, double height) {
        var (window, forge) = Setup.Open(width, height);
        var entry = window.Named<Sidebar>("Side").Named<ContentControl>("Uninstall");
        window.Named<Sidebar>("Side").ShowCategories(true);
        foreach (string page in forge.Shell.Pages.Select(p => p.Id)) {
            forge.Shell.Go(page);
            Setup.Settle();
            Assert.False(forge.Shell.UninstallEntry.Selected);
            Hands.Click(window, entry.Seen<Button>().Single());
            Assert.Equal(ForgeLink.Uninstall, forge.Shell.Page);
            Assert.True(window.Named<UninstallView>("UninstallPage").IsEffectivelyVisible);
            Assert.True(forge.Shell.UninstallEntry.Selected);
        }
    }

    static void Pick(Window window, UninstallView view, bool everything) => Hands.Click(window, view.Seen<Button>().Where(b => b.DataContext is UninstallOption).ElementAt(everything ? 1 : 0));

    static QuestionCard Ask(MainWindow window, UninstallView view) {
        Hands.Click(window, view.Named<Button>("Go"));
        return window.Dialogs.Seen<QuestionCard>().Single();
    }

    /// <summary>Every file and folder with its time and its bytes. Only the log of clicks may grow, and with it the time of its folder.</summary>
    static List<string> All(params string[] folders) => [.. folders.Where(Directory.Exists).SelectMany(f => Directory.GetFileSystemEntries(f, "*", SearchOption.AllDirectories)).Where(p => !IsLog(p)).Order(StringComparer.Ordinal).Select(p =>
        p + " " + (File.Exists(Path.Combine(p, Log)) ? 0 : File.GetLastWriteTimeUtc(p).Ticks) + " " + (Directory.Exists(p) ? "" : Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(p)))))];
    const string Log = "shrine-activity.log";
    static bool IsLog(string path) => Path.GetFileName(path) == Log;
    /// <summary>The same without times: what an uninstall that was taken back has to bring back. The core's log of the day may grow.</summary>
    static List<string> Files(string folder) => [.. Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Where(p => !IsLog(p)).Order(StringComparer.Ordinal).Select(p => p + " " + Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(p))))];

    [AvaloniaTheory]
    [InlineData(false, false, false)]
    [InlineData(false, true, false)]
    [InlineData(true, false, false)]
    [InlineData(true, true, false)]
    [InlineData(false, true, true)]
    [InlineData(true, false, true)]
    public void The_mods_go_and_after_that_nothing_is_written(bool tidy, bool everything, bool keepFolder) {
        var (window, forge, view) = Open(tidy);
        ShellTests.Launch(forge);  // the core watches this launch for a while, and would write down what it finds
        forge.Shell.Go(ForgeLink.Uninstall);
        string[] others = ["Nioh3.exe", "PhotoFilters.addon64", "OldCameraTweak.asi", "QuickTravel.asi", "ReShade64.dll", Path.Combine("package", "root.rdb")];
        var before = others.ToDictionary(f => f, f => Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(Path.Combine(forge.Game.Folder, f)))));
        string own = forge.Game.At(Path.Combine("Mods", "Training", "Nioh3Training.dll")), ini = Path.ChangeExtension(own, ".ini");
        int trashed = Directory.Exists(Trash) ? Directory.GetDirectories(Trash).Length : 0;

        Pick(window, view, everything);
        Assert.Equal(everything ? UninstallChoice.Everything : UninstallChoice.KeepSettings, forge.Shell.Uninstaller.Choice);
        Assert.All(forge.Shell.Uninstaller.Groups, g => Assert.True(view.Shows(g.Title)));
        var card = Ask(window, view);
        Assert.StartsWith("Keep the removed files in a folder", card.Named<CheckBox>("Option").Content as string);
        if (keepFolder) Hands.Click(window, card.Named<CheckBox>("Option"));
        Hands.Click(window, card.Named<Button>("Yes"));

        var page = forge.Shell.Uninstaller;
        Assert.True(page.DoneText != null, page.NoticeText + page.BlockedText);
        Assert.True(view.Shows(page.DoneText!));
        Assert.Equal(["Leave"], view.Seen<Button>().Select(b => b.Name));
        Assert.Equal(["Leave"], window.Seen<Button>().Where(b => !IsIn<TitleBar>(b)).Select(b => b.Name));
        Assert.True(view.Named<Button>("Leave").IsFocused);

        Assert.False(File.Exists(own));
        Assert.False(File.Exists(Path.Combine(forge.Game.Folder, "Nioh3Engine.asi")));
        Assert.Equal(!everything, File.Exists(ini));
        Assert.All(before, f => Assert.Equal(f.Value, Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(Path.Combine(forge.Game.Folder, f.Key))))));
        Assert.Equal(keepFolder ? 1 : 0, Directory.GetDirectories(forge.Game.Folder, "Nioh3 mods removed *").Length);
        Assert.Equal(trashed + (keepFolder ? 0 : 1), Directory.Exists(Trash) ? Directory.GetDirectories(Trash).Length : 0);

        string[] places = [forge.Game.Folder, Path.GetDirectoryName(forge.Game.Settings)!, Isolation.Home];
        var still = All(places);
        for (int i = 0; i < 3; i++) { forge.Shell.SetActive(false); forge.Shell.SetActive(true); Setup.Settle(); Thread.Sleep(400); }
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        bool closed = false;
        forge.KeepsGame = true;
        window.Closed += (_, _) => closed = true;
        Hands.Click(window, view.Named<Button>("Leave"));
        Assert.True(closed);
        for (int i = 0; i < 3; i++) { Thread.Sleep(400); Setup.Settle(); }
        Assert.Equal(still, All(places));
        forge.Game.Dispose();
    }

    static bool IsIn<T>(Control c) where T : Control => Avalonia.VisualTree.VisualExtensions.FindAncestorOfType<T>(c) != null;

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_no_changes_nothing(bool tidy) {
        var (window, forge, view) = Open(tidy);
        Pick(window, view, true);
        Pick(window, view, false);
        var still = All(forge.Game.Folder, Path.GetDirectoryName(forge.Game.Settings)!);
        Ask(window, view);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(window.Dialogs.IsOpen);
        Assert.False(forge.Screens.IsUninstalling);
        Hands.Click(window, Ask(window, view).Named<Button>("No"));
        Assert.Equal(still, All(forge.Game.Folder, Path.GetDirectoryName(forge.Game.Settings)!));
        Assert.True(window.Named<Button>("Install").IsEffectivelyEnabled);
        Assert.True(view.Named<Button>("Go").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void What_is_in_the_way_is_said_and_the_button_is_off() {
        var (window, forge, view) = Open();
        string locked = Path.Combine(forge.Game.Folder, ".nioh3-mod-install.lock");
        void Again() { forge.Shell.Go(ForgeLink.Mods); forge.Shell.Go(ForgeLink.Uninstall); Setup.Settle(); }
        Assert.False(view.Named<Border>("Blocked").IsVisible);
        Isolation.WhileTheGameRuns(Again);
        Assert.True(view.Shows("Close Nioh 3 first."));
        Assert.False(view.Named<Button>("Go").IsEffectivelyEnabled);
        File.WriteAllText(locked, "");
        Again();
        Assert.StartsWith("An install is running", forge.Shell.Uninstaller.BlockedText);
        Assert.True(view.Shows(forge.Shell.Uninstaller.BlockedText!));
        Assert.False(view.Named<Button>("Verified").IsVisible);
        File.Delete(locked);
        Again();
        Assert.False(view.Named<Border>("Blocked").IsVisible);
        Assert.True(view.Named<Button>("Go").IsEffectivelyEnabled);
        window.Close();
    }

    /// <summary>A copy of a game file whose notes are gone: Mod Forge cannot know which one is the original.</summary>
    public static void Doubt(Desk forge) {
        File.WriteAllText(Path.Combine(forge.Game.Folder, "package", "root.rdb.shrine-orig"), "somebody's");
        forge.Shell.Go(ForgeLink.Uninstall);
        Setup.Settle();
    }

    [AvaloniaFact]
    public void The_player_can_say_that_Steam_verified_the_files() {
        var (window, forge, view) = Open();
        Doubt(forge);
        Assert.True(forge.Shell.Uninstaller.CanConfirmSteam, forge.Shell.Uninstaller.BlockedText);
        Assert.False(view.Named<Button>("Go").IsEffectivelyEnabled);
        Hands.Click(window, view.Named<Button>("Verified"));
        Assert.False(view.Named<Border>("Blocked").IsVisible);
        Assert.True(view.Named<Button>("Go").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void While_it_works_nothing_else_can_be_used_and_an_end_without_success_frees_the_window() {
        Isolation.Check();
        var (window, forge) = Setup.Open(1280);
        var work = new Queue<Action>();
        var dialogs = new DialogService();
        dialogs.Attach(window);
        var screens = new Screens(new ForgeStart { Root = forge.Game.Folder, SettingsPath = forge.Game.Settings }, dialogs, work.Enqueue);
        window.DataContext = screens;
        void Work() { while (work.TryDequeue(out var next)) { next(); Setup.Settle(); } }
        screens.Shell.Go(ForgeLink.Uninstall);  // no game folder was opened: the page does not need one
        Setup.Settle();
        var view = window.Named<UninstallView>("UninstallPage");
        Assert.False(screens.Shell.Session.Ready);
        Assert.True(view.Shows("Looking at the game folder"));
        Work();
        File.WriteAllText(forge.Game.At("Nioh3Engine_new.log"), "written since");  // the list is not right any more
        var files = Files(forge.Game.Folder);
        Hands.Click(window, Ask(window, view).Named<Button>("Yes"));
        Assert.True(screens.IsUninstalling);
        Assert.True(view.Named<StackPanel>("Working").IsVisible);
        foreach (string name in new[] { "Bar", "Side", "Foot" }) Assert.False(window.GetControl<Control>(name).IsEffectivelyEnabled, name);
        Assert.False(view.Named<Button>("Go").IsEffectivelyEnabled);
        Work();
        Assert.False(screens.IsUninstalling);
        Assert.StartsWith("The game folder changed since", screens.Shell.Uninstaller.NoticeText);
        Assert.True(view.Shows(screens.Shell.Uninstaller.NoticeText!));
        Assert.True(window.Named<Toolbar>("Bar").IsEffectivelyEnabled);
        Assert.True(view.Named<Button>("Go").IsFocused, "the keyboard is back on the button");
        Assert.Equal(files, Files(forge.Game.Folder));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_uninstall_that_was_cut_off_is_taken_back_at_the_next_start(bool tidy) {
        Isolation.Check();
        var (window, forge) = Setup.Open(tidy: tidy);
        var files = Files(forge.Game.Folder);
        // As a power cut leaves it: the list of moves is on the disk, two of three are done.
        string removed = Directory.CreateDirectory(Path.Combine(forge.Game.Folder, "Nioh3 mods removed 2026-01-02 03-04-05")).FullName, journal = Path.Combine(removed, "uninstall.json");
        string[] going = [Path.Combine(forge.Game.Folder, "Nioh3Engine.asi"), forge.Game.At(Path.Combine("Common", "Core.dll")), forge.Game.At("Nioh3Engine.ini")];
        string To(string file) => Path.Combine(removed, Path.GetRelativePath(forge.Game.Folder, file));
        File.WriteAllText(journal, JsonSerializer.Serialize(new { schema = 1, state = "moving", folders = new[] { removed },
            ops = going.Select(f => new Dictionary<string, string> { ["do"] = "move", ["name"] = Path.GetFileName(f), ["from"] = f, ["to"] = To(f), ["old"] = "", ["new"] = "" }) }));
        File.WriteAllText(Path.Combine(forge.Game.Folder, ".nioh3-mod-install.lock"), journal);
        foreach (string file in going.Take(2)) { Directory.CreateDirectory(Path.GetDirectoryName(To(file))!); File.Move(file, To(file)); }

        forge.Start();
        Setup.Settle();
        Assert.Equal("An uninstall was cut off. Every file is back where it was.", forge.Screens.Message);
        Assert.True(window.Shows(forge.Screens.Message!));
        Assert.True(forge.Session.Ready);
        Assert.Equal(files, Files(forge.Game.Folder));
        window.Close();
    }

    [AvaloniaFact]
    public void Without_a_game_folder_the_page_says_so() {
        var (window, forge) = Setup.Open(1280, open: false);
        forge.Shell.Menu.Choose("Uninstall...");
        Setup.Settle();
        var view = window.Named<UninstallView>("UninstallPage");
        Assert.True(view.Shows("Choose the game folder first."));
        Assert.False(view.Named<Button>("Go").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void It_is_used_with_keys_only(double width, double height) {
        var (window, forge, view) = Open(true, width, height);
        forge.Shell.Go(ForgeLink.Mods);
        Setup.Settle();
        string? Here() => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) ?? c.Name : null;
        void Until(Func<bool> there, PhysicalKey key) { for (int i = 0; i < 80 && !there(); i++) Hands.Press(window, key); Assert.True(there(), key + " got there, not to " + Here()); }
        window.Named<Button>("More").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Until(() => Here() == "Uninstall...", PhysicalKey.ArrowDown);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal(ForgeLink.Uninstall, forge.Shell.Page);
        var page = forge.Shell.Uninstaller;
        Until(() => Here() == page.Options[0].Name || Here() == page.Options[1].Name, PhysicalKey.ArrowDown);
        Until(() => Here() == page.Options[1].Name, PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal(UninstallChoice.Everything, page.Choice);
        Assert.Equal(page.Options[1].Name, Here());
        // Every line comes onto the screen on the way down.
        string last = page.Groups[^1].Rows[^1].Name;
        Until(() => Here() == last, PhysicalKey.ArrowDown);
        var line = (Control)window.FocusManager!.GetFocusedElement()!;
        Assert.True(new Rect(view.Named<ScrollViewer>("Scroll").Bounds.Size).Inflate(1).Contains(new Rect(line.TranslatePoint(default, view.Named<ScrollViewer>("Scroll"))!.Value, line.Bounds.Size)));
        Until(() => view.Named<Button>("Go").IsFocused, PhysicalKey.ArrowUp);
        Hands.Press(window, PhysicalKey.Enter);
        var card = window.Dialogs.Seen<QuestionCard>().Single();
        Until(() => card.Named<CheckBox>("Option").IsFocused, PhysicalKey.ArrowUp);
        Hands.Press(window, PhysicalKey.Space);
        Until(() => card.Named<Button>("Yes").IsFocused, PhysicalKey.Tab);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.NotNull(page.DoneText);
        Assert.Single(Directory.GetDirectories(forge.Game.Folder, "Nioh3 mods removed *"));
        bool closed = false;
        window.Closed += (_, _) => closed = true;
        window.KeyPressQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        Setup.Settle();
        Assert.True(closed);
    }
}
