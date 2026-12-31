using System;
using System.ComponentModel;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

public partial class Toolbar : UserControl {
    public Toolbar() {
        InitializeComponent();
        ArrowKeys.KeepInside(MoreList);  // the page is right behind the menu
    }

    public void FocusSearch() {
        if (Searches.Children.OfType<TextBox>().FirstOrDefault(b => b.IsVisible) is not { } box) return;
        box.Focus();
        box.SelectAll();
    }

    /// <summary>False: the page has no search, or nothing is typed there.</summary>
    public bool ClearSearch() {
        if (Searches.Children.OfType<TextBox>().FirstOrDefault(b => b.IsVisible) is not { Text.Length: > 0 } box) return false;
        box.Text = "";
        return true;
    }

    void SearchKeyDown(object? sender, KeyEventArgs e) {
        if (e.Key != Key.Escape || sender is not TextBox box) return;
        box.Text = "";
        e.Handled = true;
    }

    ForgeShell? shell;

    // The menu is drawn inside the window: what does not fit under the button is scrolled to.
    void MoreOpening(object? sender, EventArgs e) {
        const double Frame = 20;
        shell = (DataContext as Screens)?.Shell;
        if (shell != null) shell.PropertyChanged += DrawMenu;
        DrawMenu(null, null);
        if (TopLevel.GetTopLevel(this) is { } top && More.TranslatePoint(new Point(0, More.Bounds.Height), top) is { } under)
            MoreList.MaxHeight = Math.Max(120, top.ClientSize.Height - under.Y - Frame);
    }

    void MoreClosed(object? sender, EventArgs e) {
        if (shell != null) shell.PropertyChanged -= DrawMenu;
        shell = null;
    }

    // The core gives a new menu when a line in it is different. The keyboard stays on its line.
    void DrawMenu(object? sender, PropertyChangedEventArgs? e) {
        if (shell == null || ReferenceEquals(MoreItems.ItemsSource, shell.Menu)) return;
        int at = MoreItems.GetRealizedContainers().Where(c => c.IsKeyboardFocusWithin).Select(MoreItems.IndexFromContainer).DefaultIfEmpty(-1).First();
        MoreItems.ItemsSource = shell.Menu;
        if (at < 0) return;
        MoreList.UpdateLayout();
        MoreItems.ContainerFromIndex(at)?.GetVisualDescendants().OfType<Button>().FirstOrDefault()?.Focus(NavigationMethod.Directional);
    }

    // Later, not now: a closed menu has no commands any more, and the click runs its command after this.
    void MenuRowClicked(object? sender, RoutedEventArgs e) {
        if (e.Source is not Button { DataContext: ForgeMenuItem { StaysOpen: true } }) Dispatcher.UIThread.Post(() => More.Flyout?.Hide());
    }
}
