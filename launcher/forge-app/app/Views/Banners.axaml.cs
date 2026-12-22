using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Forge.App.Views;

public partial class Banners : UserControl {
    public Banners() => InitializeComponent();

    void FlipChanges(object? sender, RoutedEventArgs e) {
        Changes.IsVisible = !Changes.IsVisible;
        ChangesButton.Content = Changes.IsVisible ? "Hide changelog" : "Changelog";
    }
}
