using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using Shrine;

namespace Forge.App.Views;

/// <summary>Files from outside, dropped anywhere on the window. "Release to install" is shown while they are held over it.</summary>
public static class FileDrop {
    public static void Attach(Window window, Control sign, TextBlock text, Func<Screens?> screens) {
        DragDrop.SetAllowDrop(window, true);
        bool Takes(DragEventArgs e) => e.DataTransfer.Contains(DataFormat.File) && screens()?.Shell.CanInstall == true;
        window.AddHandler(DragDrop.DragOverEvent, (_, e) => {
            sign.IsVisible = Takes(e);
            e.DragEffects = sign.IsVisible ? DragDropEffects.Copy : DragDropEffects.None;
            e.Handled = true;
        });
        window.AddHandler(DragDrop.DragLeaveEvent, (_, _) => sign.IsVisible = false);
        window.AddHandler(DragDrop.DropEvent, (_, e) => {
            e.Handled = true;
            string? usual = text.Text;
            IReadOnlyList<IStorageItem> items = [];
            try {
                if (!Takes(e)) return;
                items = e.DataTransfer.TryGetFiles() ?? [];
                screens()!.Shell.InstallDropped([.. items.Select(Dropped)], now => {
                    text.Text = now;
                    sign.IsVisible = true;
                    Dispatcher.UIThread.RunJobs(DispatcherPriority.Render);  // drawn before the window stands still
                });
            } finally {
                foreach (var item in items) item.Dispose();  // Explorer waits for each of them
                (text.Text, sign.IsVisible) = (usual, false);
            }
        });
    }

    // Out of Explorer's view into a zip there is no path, only a name and the contents. They are opened and read here, on this thread, while the drop goes on.
    static DroppedItem Dropped(IStorageItem item) => new() {
        Path = item.TryGetLocalPath(), Name = item.Name,
        Open = item is IStorageFile file ? () => file.OpenReadAsync().GetAwaiter().GetResult() : null,
    };
}
