using System;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace Forge.App.Views;

/// <summary>
/// The light around a mod after a warning led there. When it goes on, the row comes onto the screen and gets the keyboard; the
/// style lets it fade, and then it is out.
/// </summary>
public sealed class Glow : Border {
    public static readonly StyledProperty<bool> IsLitProperty = AvaloniaProperty.Register<Glow, bool>(nameof(IsLit));
    /// <summary>As long as the fade in the style: 2.6 s on, 0.9 s fading.</summary>
    public static readonly TimeSpan Life = TimeSpan.FromSeconds(3.5);

    /// <summary>False in a list that brings its rows onto the screen by itself.</summary>
    public static readonly StyledProperty<bool> LeadsProperty = AvaloniaProperty.Register<Glow, bool>(nameof(Leads), true);

    DispatcherTimer? timer;

    public bool IsLit { get => GetValue(IsLitProperty); set => SetValue(IsLitProperty, value); }

    public bool Leads { get => GetValue(LeadsProperty); set => SetValue(LeadsProperty, value); }

    /// <summary>Lights up, again when it is lit already.</summary>
    public void Shine(bool lit, bool leads) {
        IsLit = false;
        Leads = leads;
        IsLit = lit;
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property != IsLitProperty) return;
        Classes.Set("lit", IsLit);
        timer?.Stop();
        if (!IsLit) return;
        timer = new DispatcherTimer(Life, DispatcherPriority.Background, (_, _) => { timer?.Stop(); SetCurrentValue(IsLitProperty, false); });
        timer.Start();
        if (Leads) Dispatcher.UIThread.Post(Show, DispatcherPriority.Loaded);  // after the group has opened
    }

    void Show() {
        if (!IsLit || this.FindAncestorOfType<ScrollViewer>() is not { } list || Parent is not Control row) return;
        list.UpdateLayout();
        double top = row.TranslatePoint(default, list)?.Y ?? 0, room = list.Viewport.Height, height = row.Bounds.Height;
        if (top < 0 || top + height > room) list.Offset = new Vector(list.Offset.X, Math.Max(0, list.Offset.Y + top - Math.Max(0, (room - height) / 2)));
        row.Focusable = true;
        KeyboardNavigation.SetIsTabStop(row, false);
        row.Focus(NavigationMethod.Pointer);
    }
}
