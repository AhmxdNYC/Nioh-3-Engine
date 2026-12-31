using Avalonia.Controls;
using Avalonia.Input;

namespace Forge.App.Views;

/// <summary>The game's saves, named backups of them, and the slots of the save manager in the game.</summary>
public partial class SavesView : UserControl {
    public SavesView() {
        InitializeComponent();
        ArrowKeys.LineByLine(this);
        ArrowKeys.ToTheEnds(Scroll);
    }

    void NameKeyDown(object? sender, KeyEventArgs e) {
        if (e.Key != Key.Enter) return;
        (DataContext as Shrine.SavesPage)?.Take();
        e.Handled = true;
    }
}
