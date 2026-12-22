using System;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;

namespace Forge.App.Views;

/// <summary>The game, how many mods are on, and between them what just happened.</summary>
public partial class Footer : UserControl {
    readonly DispatcherTimer reading;
    Screens? screens;

    public Footer() {
        InitializeComponent();
        reading = new DispatcherTimer(TimeSpan.FromSeconds(4), DispatcherPriority.Background, (_, _) => { if (!Toast.IsPointerOver) HideToast(); });
        reading.Stop();
        DetachedFromVisualTree += (_, _) => { reading.Stop(); Listen(null); };
    }

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        Listen(DataContext as Screens);
    }

    void Listen(Screens? next) {
        if (screens != null) screens.Said -= ShowToast;
        screens = next;
        if (screens == null) return;
        screens.Said += ShowToast;
        ShowToast();  // what was said before there was a window
    }

    // A longer text stays longer; under the mouse it is still being read. While a key is waited for, the box on top of the page says it all.
    void ShowToast() {
        HideToast();
        if (screens is not { Message: { } text, Hotkeys.Capture: null }) return;
        Show(true);
        reading.Interval = TimeSpan.FromSeconds(Math.Min(12, 4 + text.Length / 25.0));
        reading.Start();
    }

    void HideToast() {
        reading.Stop();
        Show(false);
    }

    // The version makes room for the message.
    void Show(bool message) => (Toast.IsVisible, Version.IsVisible) = (message, !message);

    void ToastTapped(object? sender, TappedEventArgs e) => HideToast();
}
