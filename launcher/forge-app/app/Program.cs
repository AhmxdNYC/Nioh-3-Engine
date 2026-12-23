using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Threading;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;

namespace Forge.App;

static class Program {
    [STAThread]
    static int Main(string[] args) {
        if (args.Contains("--selftest")) return Check();
        // The demo is a made-up game folder behind the real core. It is gone when the app ends, and nothing leaves it.
        using var demo = args.Contains("--demo") ? new MadeUpGame(args.Contains("--tidy")) : null;
        Screens? screens = null;
        if (demo != null) Pretend.Begin(demo.Home, () => Dispatcher.UIThread.Post(() => DispatcherTimer.RunOnce(() => {  // after the core has said that it asked for the start
            demo.Started();
            screens?.Say("This is the demo: nothing is started.", null);
        }, TimeSpan.FromSeconds(1))));
        if (demo != null) Pretend.Prepare(demo);
        ForgeStart start;
        try {
            start = demo == null ? ForgeStart.Of(args) : new ForgeStart { Root = demo.Folder, SettingsPath = demo.Settings };
            if (demo != null) start.ReadView(args);
        }
        catch (Exception error) {
            Tell(error.Message);
            return 2;
        }

        // A question before the main window closes its own window again, and that must not end the app: it ends by itself only later.
        var ui = new UiThread(() => AppBuilder.Configure<App>().UsePlatformDetect().ForForge()
            .SetupWithClassicDesktopLifetime(args, life => life.ShutdownMode = ShutdownMode.OnExplicitShutdown));
        var dialogs = new DialogService();
        CoreHooks.Install(ui, dialogs);

        string? Folder() => screens?.Shell.Session.Root ?? start.Root;
        string? Page() => screens?.Shell.Page;
        if (demo == null) CrashGuard.Listen(start.SettingsPath, Folder, Page);

        if (start.RunWithoutWindow(args) is { } code) return code;

        using var open = demo == null ? WindowLock.Take(start.SettingsPath) : null;
        try { ui.Start(); }
        catch (Exception error) {
            if (demo == null) CrashGuard.RecordSafely(start.SettingsPath, Folder, Page, "startup", error);
            Tell("Nioh 3 Mod Forge could not open its window: " + error.Message);
            return 3;
        }
        if (Application.Current?.ApplicationLifetime is not ClassicDesktopStyleApplicationLifetime life) return 3;
        screens = new Screens(start, dialogs);
        screens.CatchErrors();
        var window = new MainWindow { DataContext = screens };
        dialogs.Attach(window);
        window.Opened += (_, _) => {
            screens.Shell.Start();
            ProgramParts.LoadSoon();
            if (start.Shot is { } file) DispatcherTimer.RunOnce(() => {
                string? wrong = Shot.Take(window, file);
                if (wrong != null) Console.Error.WriteLine("The picture was not made: " + wrong);
                life.Shutdown(wrong == null ? 0 : 1);
            }, TimeSpan.FromMilliseconds(400));
        };
        // "Maximized" does nothing in the Game Mode of a handheld, full screen does.
        if (args.Contains("--fullscreen") || ForgePlatform.IsGameMode()) window.WindowState = WindowState.FullScreen;
        life.MainWindow = window;
        life.ShutdownMode = ShutdownMode.OnLastWindowClose;
        return life.Start(args);
    }

    // There is no window to say it in. Started from Steam or a menu nobody sees the error output either, so the desktop is asked too.
    static void Tell(string text) {
        Console.Error.WriteLine(text);
        ForgePlatform.Tell("Nioh 3 Mod Forge", text);
    }

    /// <summary>--selftest: is this build in order? One line, and 0 or 1. Works on a made-up game, starts nothing, sends nothing, shows nothing.</summary>
    static int Check() {
        using var game = new MadeUpGame();
        static int Say(string? wrong) {
            Console.WriteLine(wrong == null ? "SELFTEST OK" : "SELFTEST FAIL: " + string.Join(" ", wrong.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries)));
            return wrong == null ? 0 : 1;
        }
        string doing = "the start";
        using var time = new Deadline(TimeSpan.FromSeconds(30), () => {
            int code = Say("it did not end within 30 seconds, during " + doing);
            game.Dispose();
            Deadline.End(code);
        });
        string? wrong;
        try {
            Pretend.Begin(game.Home, () => { });
            Pretend.Alone();
            Pretend.Prepare(game);
            doing = "the start of the window toolkit";
            try { AppBuilder.Configure<App>().UsePlatformDetect().ForForge(plain: true).SetupWithoutStarting(); }
            catch (Exception error) when (OperatingSystem.IsLinux()) {
                return time.Stop() ? Say("no display could be opened (" + error.Message + "). On Linux this check needs an X display, also when nothing is shown: without a desktop run it under Xvfb.") : 1;
            }
            doing = "the pages";
            var dialogs = new DialogService();
            var screens = new Screens(new ForgeStart { Root = game.Folder, SettingsPath = game.Settings }, dialogs, work => work());
            var window = new MainWindow { DataContext = screens };
            dialogs.Attach(window);
            wrong = SelfTest.Look(screens, window, game.FirstError);
        } catch (Exception error) { wrong = error.GetType().Name + ": " + error.Message; }
        return time.Stop() ? Say(wrong) : 1;
    }
}
