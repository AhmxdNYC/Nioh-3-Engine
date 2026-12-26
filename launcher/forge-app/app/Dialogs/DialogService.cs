using System.Collections.Generic;
using System.Threading.Tasks;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Layout;
using Forge.App.Views;
using Shrine;

namespace Forge.App.Dialogs;

/// <summary>Draws every question inside the main window. Only while there is no main window does a question get a window of its own.</summary>
public sealed class DialogService {
    DialogLayer? main;
    MainWindow? window;

    /// <summary>From now on questions are drawn in this window.</summary>
    public void Attach(MainWindow window) {
        this.window = window;
        main = window.Dialogs;
        window.Closed += (_, _) => { if (this.window == window) (this.window, main) = (null, null); };
    }

    public void CloseWindow() => window?.CloseSoon();
    /// <summary>Null: closed without one.</summary>
    public Task<string?> PickFolder(string title) => window == null ? Task.FromResult<string?>(null) : FilePick.Folder(window.StorageProvider, title);
    /// <summary>Null: closed without one.</summary>
    public Task<IList<string>?> PickFiles(ForgeFileQuestion question) => window == null ? Task.FromResult<IList<string>?>(null) : FilePick.Files(window.StorageProvider, question);
    /// <summary>Null: closed without one.</summary>
    public async Task<string?> PickSave(ForgeSaveQuestion question) {
        while (window != null && await FilePick.Save(window.StorageProvider, question) is { } file) {
            if (!file.Replaces) return file.Path;
            if ((await Ask(new ForgeQuestion { Title = "Replace the file?", Text = file.Path + " is there already.", Yes = "Replace", Tone = Tone.Danger })).Yes) return file.Path;
        }
        return null;
    }
    /// <summary>Null: copied. Else what went wrong.</summary>
    public async Task<string?> Copy(string text) {
        if (window?.Clipboard is not { } clipboard) return "there is no clipboard.";
        await clipboard.SetTextAsync(text);
        return null;
    }
    public Task Read(ForgeText text) => Show(new ReadCard(text));
    public Task Report(ReportForm form) => Show(new ReportCard(form));

    public Task Warn(string title, string text) => Show(new MessageCard(title, text));
    /// <summary>Not null: closing the question is a "no".</summary>
    public async Task<ForgeAnswer> Ask(ForgeQuestion question) => (await Show(new QuestionCard(question))).Result;
    /// <summary>Null: cancelled.</summary>
    public async Task<string?> AskText(ForgeTextQuestion question) => (await Show(new TextCard(question))).Result;
    /// <summary>Null: cancelled.</summary>
    public async Task<ForgePackAnswer?> EditPack(ForgePackQuestion question) => (await Show(new PackCard(question))).Result;
    /// <summary>Null: cancelled. An empty text: no icon.</summary>
    public async Task<string?> PickIcon(ForgeIconQuestion question) => (await Show(new IconCard(question))).Result;
    public async Task<UpdateChoice> AskUpdate(UpdateQuestion question) => (await Show(new UpdateCard(question))).Result;

    async Task<T> Show<T>(T card) where T : Card {
        if (main != null) {
            await main.Show(card);
            return card;
        }
        var layer = new DialogLayer();
        var window = new DialogWindow { Content = layer };
        var gone = new TaskCompletionSource();
        window.Closed += (_, _) => gone.TrySetResult();
        var answered = layer.Show(card);  // before the window is there, so it opens in its final size
        window.Show();
        await answered;
        window.Close();
        await gone.Task;
        return card;
    }
}
