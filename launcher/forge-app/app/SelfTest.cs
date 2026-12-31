using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Forge.App.Views;
using Shrine;

namespace Forge.App;

/// <summary>The check of a finished build (--selftest): every page of the real window is built and measured once, without showing it.</summary>
public static class SelfTest {
    /// <param name="wrong">What the core wrote down as an error so far; null: nothing.</param>
    /// <returns>Why the window is not in order; null: it is.</returns>
    public static string? Look(Screens screens, MainWindow window, Func<string?> wrong) {
        var shell = screens.Shell;
        Exception? thrown = null;
        void Caught(object? sender, DispatcherUnhandledExceptionEventArgs e) { thrown ??= e.Exception; e.Handled = true; }
        Dispatcher.UIThread.UnhandledException += Caught;
        try {
            shell.Start();
            shell.Stop();  // no clock: this is over in a moment
            if (!shell.Session.Ready) return "the made-up game folder does not open: " + screens.Message;
            foreach (string page in shell.Pages.Select(p => p.Id).Append(ForgeLink.Uninstall).ToList()) {
                try {
                    shell.Go(page);
                    Draw(window);
                } catch (Exception error) { thrown ??= error; }
                if (thrown != null) return page + ": " + thrown.GetType().Name + ": " + thrown.Message;
                if (wrong() is { } line) return page + ": " + line;
                if (shell.Page != page) return page + ": the page does not open";
                int words = window.PageArea.GetVisualDescendants().OfType<TextBlock>().Count(t => t.Bounds.Width > 0 && t.GetSelfAndVisualAncestors().TakeWhile(a => a != window).All(a => a.IsVisible));
                if (words < Fewest) return page + ": the page is empty (" + words + " texts)";
            }
            // .NET unpacked the libraries of a finished build. When the uninstaller does not find them, they would stay on the player's PC.
            if (string.IsNullOrEmpty(typeof(UninstallSystem).Assembly.Location) && new UninstallSystem().Unpacked().Count == 0) return "the folder this program was unpacked into is not found";
            return null;
        } finally { Dispatcher.UIThread.UnhandledException -= Caught; }
    }

    const int Fewest = 5;

    // A window that is not shown is not laid out by itself.
    static void Draw(Window window) {
        var size = new Size(window.Width, window.Height);
        for (int i = 0; i < 3; i++) {
            Dispatcher.UIThread.RunJobs();
            foreach (var part in window.GetSelfAndVisualDescendants().OfType<Layoutable>()) part.InvalidateMeasure();
            window.Measure(size);
            window.Arrange(new Rect(size));
        }
    }
}
