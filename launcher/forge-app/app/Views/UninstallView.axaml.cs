using Avalonia.Controls;
using Avalonia.Threading;

namespace Forge.App.Views;

/// <summary>Uninstall: what goes, what comes back and what stays, for both ways. After it only its result and the way out are left.</summary>
public partial class UninstallView : UserControl {
    public UninstallView() {
        InitializeComponent();
        ArrowKeys.LineByLine(Asks);  // also from the two ways up to the button at the right
        Done.PropertyChanged += (_, e) => { if (e.Property == IsVisibleProperty && Done.IsVisible) Dispatcher.UIThread.Post(() => Leave.Focus(), DispatcherPriority.Loaded); };
    }
}
