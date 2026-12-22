using System;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Platform.Storage;

namespace Forge.App.Views;

/// <summary>Files from outside, dropped anywhere on the window. "Release to install" is shown while they are held over it.</summary>
public static class FileDrop {
    public static void Attach(Window window, Control sign, Func<Screens?> screens) {
        DragDrop.SetAllowDrop(window, true);
        bool Takes(DragEventArgs e) => e.DataTransfer.Contains(DataFormat.File) && screens()?.Shell.CanInstall == true;
        window.AddHandler(DragDrop.DragOverEvent, (_, e) => {
            sign.IsVisible = Takes(e);
            e.DragEffects = sign.IsVisible ? DragDropEffects.Copy : DragDropEffects.None;
            e.Handled = true;
        });
        window.AddHandler(DragDrop.DragLeaveEvent, (_, _) => sign.IsVisible = false);
        window.AddHandler(DragDrop.DropEvent, (_, e) => {
            sign.IsVisible = false;
            e.Handled = true;
            if (!Takes(e)) return;
            var paths = e.DataTransfer.TryGetFiles()?.Select(f => f.TryGetLocalPath()).OfType<string>().ToList();
            if (paths is { Count: > 0 }) screens()!.Shell.InstallFiles(paths);
        });
    }
}
