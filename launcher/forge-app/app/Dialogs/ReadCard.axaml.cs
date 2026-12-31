using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Shrine;

namespace Forge.App.Dialogs;

/// <summary>A longer text to read or to copy.</summary>
public partial class ReadCard : Card {
    public ReadCard() => InitializeComponent();
    public ReadCard(ForgeText text) : this() {
        DataContext = text;
        AutomationProperties.SetName(this, text.Title);
    }

    public override Control First => Done;
    public override void Accept() => Close();

    async void Copy(object? sender, RoutedEventArgs e) {
        if (DataContext is ForgeText text && TopLevel.GetTopLevel(this)?.Clipboard is { } clipboard) await clipboard.SetTextAsync(text.Text);
    }
}
