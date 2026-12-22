using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Tests;
using Forge.App.Views;
using Forge.Demo;
using Shrine;

[assembly: AvaloniaTestApplication(typeof(Setup))]

namespace Forge.App.Tests;

/// <summary>One window with the real core on a made-up game folder. The folder goes away with the window.</summary>
public sealed class Desk {
    /// <param name="tidy">Where the mods are: beside the game, or in Nioh3Engine\.</param>
    /// <param name="args">What the program was started with; the folder and the settings are always the made-up ones.</param>
    public Desk(DialogService dialogs, bool tidy = false, bool open = true, Func<MadeUpGame, string[]>? args = null) {
        Isolation.Check();
        // After an uninstall the core writes nothing more, until the next start of the program. This is one.
        typeof(ActivityLog).GetField("Stopped", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic)!.SetValue(null, false);
        ActivityLog.ResetRateLimitForTest();  // a start of its own: what other tests wrote in the last minute does not count
        Game = Isolation.Game(tidy);
        Isolation.Saves(Game, null);
        var start = ForgeStart.Of(args?.Invoke(Game) ?? []);
        (start.Root, start.SettingsPath) = (open ? Game.Folder : null, Game.Settings);
        Screens = new Screens(start, dialogs, Work);
        if (!Isolation.IsOurs(Game.Folder) || !Isolation.IsOurs(Session.SettingsPath)) throw new InvalidOperationException("The tests do not run: this is no made-up game folder.");
        Session.Opened += () => { if (!Isolation.IsOurs(Session.Root)) throw new InvalidOperationException("A test opened a real folder."); Isolation.Saves(Game, Session.Root); };
        Start();
        if (open != Session.Ready) throw new InvalidOperationException("The made-up game does not open: " + Screens.Message);
    }

    public MadeUpGame Game { get; }
    /// <summary>The folder stays when the window has closed: a test still looks into it, and removes it.</summary>
    public bool KeepsGame { get; set; }
    /// <summary>Slow work waits from now on, until it is let go: what the app shows meanwhile.</summary>
    public void Hold() => held ??= [];
    public void LetGo() {
        while (held is { Count: > 0 } work) { held = []; foreach (var it in work) it(); Setup.Settle(); }
        held = null;
    }
    /// <summary>Work that waits is never done: a test must not do it.</summary>
    public int Drop() { int n = held?.Count ?? 0; held = null; return n; }
    List<Action>? held;
    void Work(Action work) { if (held == null) work(); else held.Add(work); }
    public Screens Screens { get; }
    public Shrine.SettingsPage Settings => Screens.Settings;
    public Shrine.HotkeysPage Hotkeys => Screens.Hotkeys;
    public ForgeShell Shell => Screens.Shell;
    public ForgeSession Session => Shell.Session;
    public Shrine.ModsPage Mods => Screens.Mods;

    public IEnumerable<ModRow> Rows => Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows);
    /// <summary>A row on the page; its group has to be open.</summary>
    public ModRow Row(string name) => Rows.First(r => r.Name == name);
    public ModGroup Group(string name) => Mods.Groups.First(g => g.Name == name);
    public void OpenGroup(string name) { if (!Group(name).Open) Group(name).Flip(); Setup.Settle(); }
    public void OpenAll() { foreach (var group in Mods.Groups.Where(g => g.CanOpen && !g.Open)) group.Flip(); Setup.Settle(); }
    /// <summary>What the app does when its window is there. The clock stands still: a test calls Tick itself.</summary>
    public void Start() { Shell.Start(); Shell.Stop(); }
    /// <summary>Another Mod Forge on the same made-up game.</summary>
    public ForgeShell Another() {
        var other = new Screens(new ForgeStart { SettingsPath = Game.Settings, Root = Game.Folder }, new DialogService(), work => work()).Shell;
        other.Start();
        other.Stop();
        return other;
    }
    public ForgeMenuItem More(string entry) => Shell.Menu.First(m => m.Text == entry);
}

public static class Setup {
    public static AppBuilder BuildAvaloniaApp() => AppBuilder.Configure<App>()
        .UseSkia().UseHarfBuzz().ForForge().FileDialogInWindow().UseHeadless(new AvaloniaHeadlessPlatformOptions { UseHeadlessDrawing = false });

    /// <summary>The whole window with the made-up mods, drawn off screen.</summary>
    public static (MainWindow Window, Desk Forge) Open(double width = 1200, double height = 800, bool tidy = false, bool open = true, Func<MadeUpGame, string[]>? args = null) {
        var dialogs = new DialogService();
        var desk = new Desk(dialogs, tidy, open, args);
        var window = new MainWindow { DataContext = desk.Screens, Width = width, Height = height };
        dialogs.Attach(window);
        window.Closed += (_, _) => { if (!desk.KeepsGame) desk.Game.Dispose(); };
        window.Show();
        Settle();
        return (window, desk);
    }

    public static void Settle() => Dispatcher.UIThread.RunJobs();

    /// <summary>One entry of a menu of the core, as if it was clicked.</summary>
    public static void Choose(this IEnumerable<ForgeMenuItem> menu, string entry) {
        var item = menu.First(m => m.Text == entry);
        if (!item.Enabled) throw new InvalidOperationException(entry + " cannot be clicked.");
        item.Run();
        Settle();
    }

    public static IEnumerable<T> Seen<T>(this Visual root) where T : Control =>
        root.GetVisualDescendants().OfType<T>().Where(c => c.IsEffectivelyVisible);

    public static T Named<T>(this Visual root, string name) where T : Control => root.GetVisualDescendants().OfType<T>().First(c => c.Name == name);

    public static T Named<T>(this Visual root, string name, string within) where T : Control => root.Named<Control>(within).Named<T>(name);

    public static bool Shows(this Visual root, string text) => root.Seen<TextBlock>().Any(t => t.Text == text);
}
