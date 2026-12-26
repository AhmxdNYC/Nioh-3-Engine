using System.Linq;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Shrine;

namespace Forge.App.Views;

public partial class Sidebar : UserControl {
    public Sidebar() => InitializeComponent();

    Screens? Screens => DataContext as Screens;

    // The lists of the Mods page, and the pages themselves.
    void NavClicked(object? sender, RoutedEventArgs e) {
        if (sender is not Button { DataContext: NavItem item } || Screens is not { } screens) return;
        if (screens.Mods.Filters.Contains(item)) screens.Mods.SetFilter(item.Id);
        else screens.Shell.GoTo(item.Id);
    }

    void CategoryClicked(object? sender, RoutedEventArgs e) { if (sender is Button { DataContext: NavItem item }) Screens?.Mods.SetCategory(item.Id); }

    void FlipCategories(object? sender, RoutedEventArgs e) => ShowCategories(!CategoryList.IsVisible);

    public void ShowCategories(bool open) {
        CategoryList.IsVisible = open;
        Arrow.Classes.Set("open", open);
    }

    /// <summary>Opens the box for the name of a new category.</summary>
    public void AskCategory() {
        ShowCategories(true);
        Edit(true);
    }

    void Edit(bool open) {
        NewCategory.IsVisible = !open;
        CategoryEditor.IsVisible = open;
        CategoryName.Text = "";
        (open ? CategoryName : (Control)NewCategory).Focus();
    }

    void StartCategory(object? sender, RoutedEventArgs e) => AskCategory();
    void CancelCategory(object? sender, RoutedEventArgs e) => Edit(false);
    // The core says what is wrong with a name; the box stays open then.
    void SaveCategory(object? sender, RoutedEventArgs e) { if (Screens?.Mods.AddCategory(CategoryName.Text) == true) Edit(false); }

    void CategoryKeyDown(object? sender, KeyEventArgs e) {
        if (e.Key == Key.Enter) SaveCategory(sender, e);
        else if (e.Key == Key.Escape) Edit(false);
        else return;
        e.Handled = true;
    }
}
