using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Media;

namespace Forge.App.Views;

public partial class TitleBar : UserControl {
    static readonly Geometry One = Geometry.Parse("M0.5,0.5 H13.5 V13.5 H0.5 Z"), Two = Geometry.Parse("M0.5,3.5 H10.5 V13.5 H0.5 Z M3.5,3.5 V0.5 H13.5 V10.5 H10.5");
    Window? watched;

    public TitleBar() => InitializeComponent();

    Window? Owner => TopLevel.GetTopLevel(this) as Window;

    // The window is also maximized without this button: by snapping it, a double click on the bar, or Windows' own keys.
    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e) {
        base.OnAttachedToVisualTree(e);
        if ((watched = Owner) == null) return;
        watched.PropertyChanged += Changed;
        Show(watched.WindowState);
    }
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e) {
        base.OnDetachedFromVisualTree(e);
        if (watched != null) watched.PropertyChanged -= Changed;
        watched = null;
    }
    void Changed(object? sender, AvaloniaPropertyChangedEventArgs e) { if (e.Property == Window.WindowStateProperty) Show(watched!.WindowState); }

    void Show(WindowState state) {
        bool full = state == WindowState.Maximized;
        string says = full ? "Restore" : "Maximize";
        SizeIcon.Data = full ? Two : One;
        ToolTip.SetTip(SizeButton, says);
        AutomationProperties.SetName(SizeButton, says);
        Clicks.SetSays(SizeButton, says);
    }

    void Minimize(object? sender, RoutedEventArgs e) { if (Owner is { } window) window.WindowState = WindowState.Minimized; }
    void Maximize(object? sender, RoutedEventArgs e) {
        if (Owner is { } window) window.WindowState = window.WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
    }
    void Close(object? sender, RoutedEventArgs e) => Owner?.Close();
}
