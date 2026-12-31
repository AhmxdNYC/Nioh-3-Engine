using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

/// <summary>Updates, how the game is started, choices, profiles, the health check and support.</summary>
public partial class ToolsView : UserControl {
    public ToolsView() {
        InitializeComponent();
        ArrowKeys.LineByLine(this);
        ArrowKeys.ToTheEnds(Scroll);
    }

    void CheckUpdatesClicked(object? sender, RoutedEventArgs e) => (DataContext as ForgeShell)?.Updates.Check(true, "both");

    // The keyboard goes into the form when it opens, and back to the button that opened it when it closes.
    void EditClicked(object? sender, RoutedEventArgs e) => Go(sender, "EditName");
    void FormClosed(object? sender, RoutedEventArgs e) => Go(sender, "Edit");

    // A saved profile can be drawn again: its place in the list stays.
    void Go(object? inside, string name) {
        if ((inside as Visual)?.GetSelfAndVisualAncestors().OfType<Control>().FirstOrDefault(c => Profiles.IndexFromContainer(c) >= 0) is not { } line) return;
        int at = Profiles.IndexFromContainer(line);
        Dispatcher.UIThread.Post(() => {
            if (Profiles.ContainerFromIndex(at) is not { } row || row.GetVisualDescendants().OfType<InputElement>().First(c => c.Name == name) is not { IsEffectivelyVisible: true } to) return;
            to.Focus(NavigationMethod.Directional);
            row.BringIntoView();  // all of the form, not only its first box
        }, DispatcherPriority.Loaded);
    }

    void ProfileKeyDown(object? sender, KeyEventArgs e) {
        if (sender is not Border { DataContext: ProfileRow { Editing: true } row } line) return;
        if (e.Key != Key.Escape && !(e.Key == Key.Enter && e.Source is TextBox)) return;
        Go(line, "Edit");
        if (e.Key == Key.Escape) row.CancelEdit(); else row.SaveEdit();
        e.Handled = true;
    }
}
