using System;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Shrine;

namespace Forge.App.Dialogs;

public partial class TextCard : Card {
    readonly ForgeTextQuestion? question;

    public TextCard() => InitializeComponent();
    public TextCard(ForgeTextQuestion question) : this() {
        DataContext = this.question = question;
        Input.Text = question.Text;
        Input.SelectAll();
        AutomationProperties.SetName(this, question.Title);
    }

    public string? Result { get; private set; }
    public override Control First => Input;

    public override void Accept() {
        string text = Input.Text ?? "";
        Wrong.Text = question?.Check?.Invoke(text);
        Wrong.IsVisible = Wrong.Text != null;
        if (Wrong.IsVisible) { Input.Focus(); return; }
        Result = text;
        Close();
    }

    // A box of one line takes only the first line of a pasted text. A message with a code in it has several.
    async void Pasting(object? sender, RoutedEventArgs e) {
        if (question?.Lines != true) return;
        e.Handled = true;
        try {
            if (TopLevel.GetTopLevel(this)?.Clipboard is { } clipboard && await clipboard.TryGetTextAsync() is { } text) Input.SelectedText = text.ReplaceLineEndings(" ");
        } catch (Exception) { }  // another program has the clipboard: nothing is pasted, as without this
    }

    void Typed(object? sender, TextChangedEventArgs e) => Wrong.IsVisible = false;
}
