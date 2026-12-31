using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Interactivity;
using Shrine;

namespace Forge.App.Views;

public partial class OutfitBodyView : UserControl {
    /// <summary>The places of the three choices in the core's list.</summary>
    public static readonly object Auto = 0, Hide = 1, Show = 2;

    bool? open;  // what the player did with the closed group: it stays so when the core gives a new body

    public OutfitBodyView() => InitializeComponent();

    void FlipLoaded(object? sender, RoutedEventArgs e) { if (open != null && sender is ToggleButton { DataContext: OutfitBodyGroup { Advanced: true } } flip) flip.IsChecked = open; }
    void Flipped(object? sender, RoutedEventArgs e) => open = (sender as ToggleButton)?.IsChecked;
    void Pick(object? sender, RoutedEventArgs e) { if (sender is Button { DataContext: OutfitBodyPart part, Tag: int choice }) part.Pick(choice); }
}
