using System;
using System.Collections.Generic;
using System.ComponentModel;
using Avalonia.Threading;
using Forge.App.Dialogs;
using Shrine;

namespace Forge.App;

/// <summary>
/// The window's side of the core's frame: it asks, shows and picks what the core wants to know. It keeps only what belongs to the
/// window: the message shown now, the note of the last install, and which rows light up.
/// </summary>
public sealed class Screens : IForgeWindow, INotifyPropertyChanged {
    readonly DialogService dialogs;

    /// <param name="worker">Runs slow work; null: beside the window's thread.</param>
    public Screens(ForgeStart start, DialogService dialogs, Action<Action>? worker = null) {
        this.dialogs = dialogs;
        Shell = worker == null ? new ForgeShell(start, this) : new ForgeShell(start, this, worker);
        Shell.Uninstaller.Changed += () => Tell(nameof(IsUninstalling));
    }

    public ForgeShell Shell { get; }
    public ModsPage Mods => Shell.Mods;
    public SettingsPage Settings => Shell.Settings;
    public HotkeysPage Hotkeys => Shell.Hotkeys;

    /// <summary>The mods are going, or gone: only the Uninstall page is left.</summary>
    public bool IsUninstalling => Shell.Uninstaller is { Running: true } or { DoneText: not null };

    public string? Message { get; private set; }
    public string? MessageTip { get; private set; }
    public ImportNotice? Import { get; private set; }

    public event PropertyChangedEventHandler? PropertyChanged;
    /// <summary>A message came, also when it is the same as before.</summary>
    public event Action? Said;
    /// <summary>These rows of the open page come onto the screen and light up, the first one above all.</summary>
    public event Action<IReadOnlyList<string>>? Lit;
    public event Action? CategoryAsked;

    void Tell(string name) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));

    /// <summary>An error nobody expected does not end the app: the core writes it down and says it over the page.</summary>
    public void CatchErrors() => Dispatcher.UIThread.UnhandledException += (_, e) => {
        e.Handled = true;
        try { Shell.Caught(e.Exception); } catch (Exception) { }  // no folder to write into: the window stays all the same
    };

    // ---- what the core asks for. Every answer comes on the window's thread.

    public void Post(Action action) => Dispatcher.UIThread.Post(action);

    public void Say(string text, string? tip) {
        (Message, MessageTip) = (string.IsNullOrEmpty(text) ? null : text, tip);
        Tell(nameof(Message));
        Tell(nameof(MessageTip));
        Said?.Invoke();
    }

    public void ShowImport(ImportNotice? notice) {
        Import = notice;
        Tell(nameof(Import));
    }

    public void Open(ForgeLink link) {
        bool done = Shell.Follow(link);
        if (!done && link.Page == ForgeLink.NewCategory) {
            Shell.Go(ForgeLink.Mods);
            CategoryAsked?.Invoke();
        } else if (link.Files is { Length: > 0 } rows && link.Page is ForgeLink.Mods or ForgeLink.Settings) Lit?.Invoke(rows);  // the Hotkeys page lights its rows itself
    }

    public async void Ask(ForgeQuestion question, Action<ForgeAnswer> then) => then(await dialogs.Ask(question));
    public async void AskText(ForgeTextQuestion question, Action<string> then) => then((await dialogs.AskText(question))!);
    public async void PickIcon(ForgeIconQuestion question, Action<string> then) => then((await dialogs.PickIcon(question))!);
    public async void EditPack(ForgePackQuestion question, Action<ForgePackAnswer> then) => then((await dialogs.EditPack(question))!);
    public async void ShowText(ForgeText text) => await dialogs.Read(text);
    public async void ShowReport(ReportForm form) => await dialogs.Report(form);

    public async void PickFolder(string title, Action<string> then) {
        string? folder = null;
        try { folder = await dialogs.PickFolder(title); } catch (Exception error) { Say("The folder dialog could not open: " + error.Message, null); }
        then(folder!);
    }

    public async void PickFiles(ForgeFileQuestion question, Action<IList<string>> then) {
        IList<string>? files = null;
        try { files = await dialogs.PickFiles(question); } catch (Exception error) { Say("The file dialog could not open: " + error.Message, null); }
        then(files!);
    }

    public async void PickSave(ForgeSaveQuestion question, Action<string> then) {
        string? file = null;
        try { file = await dialogs.PickSave(question); } catch (Exception error) { Say("The file dialog could not open: " + error.Message, null); }
        then(file!);
    }

    public async void Copy(string text, Action<string> then) {
        string? wrong;
        try { wrong = await dialogs.Copy(text); } catch (Exception error) { wrong = error.Message; }
        then(wrong!);
    }

    public void Close() => dialogs.CloseWindow();
}
