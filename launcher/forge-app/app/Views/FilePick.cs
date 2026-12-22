using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Platform.Storage;
using Shrine;

namespace Forge.App.Views;

/// <summary>The dialogs that pick something outside the game. Null: closed without an answer.</summary>
public static class FilePick {
    public static async Task<IList<string>?> Files(IStorageProvider from, ForgeFileQuestion question) {
        List<FilePickerFileType> kinds = question.Types == null ? [] : [new(question.TypeName) { Patterns = [.. question.Types.Select(t => "*." + t)] }];
        var files = await from.OpenFilePickerAsync(new FilePickerOpenOptions { Title = question.Title, AllowMultiple = question.Many, FileTypeFilter = [.. kinds, new("All files") { Patterns = ["*"] }] });
        var paths = files.Select(f => f.TryGetLocalPath()).OfType<string>().ToList();
        return paths.Count == 0 ? null : paths;
    }

    /// <summary>The dialog of Windows asks by itself before a file is replaced. Avalonia's own dialog would open a second window for it, which the Game Mode
    /// of a handheld does not show: there the answer says that somebody has to ask.</summary>
    public static async Task<(string Path, bool Replaces)?> Save(IStorageProvider to, ForgeSaveQuestion question) {
        bool asks = !Platform.FileDialogIsInWindow;
        var file = await to.SaveFilePickerAsync(new FilePickerSaveOptions {
            Title = question.Title, SuggestedFileName = question.Name, DefaultExtension = question.Type, ShowOverwritePrompt = asks, FileTypeChoices = [new(question.TypeName) { Patterns = ["*." + question.Type] }]
        });
        return file?.TryGetLocalPath() is { } path ? (path, !asks && (await file.GetBasicPropertiesAsync()).Size != null) : null;
    }

    public static async Task<string?> Folder(IStorageProvider from, string title) =>
        (await from.OpenFolderPickerAsync(new FolderPickerOpenOptions { Title = title })).FirstOrDefault()?.TryGetLocalPath();
}
