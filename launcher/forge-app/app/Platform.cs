using System;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Dialogs;
using Avalonia.Media;
using Forge.App.Views;

namespace Forge.App;

/// <summary>How the window toolkit is set up. The Game Mode of a handheld shows one window at a time, so nothing opens a second one there.</summary>
public static class Platform {
    /// <param name="plain">For a check without a window: no graphics card and no message bus, which both write files into the home folder.</param>
    public static AppBuilder ForForge(this AppBuilder app, bool plain = false) {
        app = app.WithInterFont()
            // Without this the app needs a font of the system, and ends at the start when there is none.
            .With(new FontManagerOptions { DefaultFamilyName = "fonts:Inter#Inter" })
            .With(plain ? new X11PlatformOptions { OverlayPopups = true, UseDBusFilePicker = false, UseDBusMenu = false, EnableIme = false, EnableSessionManagement = false, RenderingMode = [X11RenderingMode.Software] }
                : new X11PlatformOptions { OverlayPopups = true, UseDBusFilePicker = false })
            .With(plain ? new Win32PlatformOptions { OverlayPopups = true, RenderingMode = [Win32RenderingMode.Software] } : new Win32PlatformOptions { OverlayPopups = true });
        return OperatingSystem.IsLinux() ? app.FileDialogInWindow() : app;
    }

    /// <summary>Avalonia's own file dialog, inside the window. Windows keeps the dialog of the system.</summary>
    public static AppBuilder FileDialogInWindow(this AppBuilder app) {
        if (!OperatingSystem.IsLinux() && !OperatingSystem.IsWindows()) return app;
        FileDialogIsInWindow = true;
        return app.With(new ManagedFileDialogOptions { ContentRootFactory = () => new FileDialogRoot() }).UseManagedSystemDialogs();
    }
    public static bool FileDialogIsInWindow { get; private set; }
}
