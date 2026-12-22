using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Forge.App.Views;

public partial class TitleBar : UserControl {
    public TitleBar() => InitializeComponent();

    Window? Owner => TopLevel.GetTopLevel(this) as Window;

    void Minimize(object? sender, RoutedEventArgs e) { if (Owner is { } window) window.WindowState = WindowState.Minimized; }
    void Maximize(object? sender, RoutedEventArgs e) {
        if (Owner is { } window) window.WindowState = window.WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
    }
    void Close(object? sender, RoutedEventArgs e) => Owner?.Close();
}
