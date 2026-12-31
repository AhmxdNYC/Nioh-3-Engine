using Avalonia.Controls;
using Forge.App.Views;

namespace Forge.App.Dialogs;

/// <summary>The window around a question that is asked before the main window exists.</summary>
public partial class DialogWindow : Window {
    public DialogWindow() {
        InitializeComponent();
        ArrowKeys.Attach(this);
    }
}
