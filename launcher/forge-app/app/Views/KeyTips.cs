using System;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;

namespace Forge.App.Views;

/// <summary>The tip of a control also opens when the keyboard or a pad rests on it, below the control. The next key closes it.</summary>
public static class KeyTips {
    public static readonly TimeSpan Rest = TimeSpan.FromSeconds(0.9);

    public static void Attach(Window window) {
        Control? at = null;
        var rest = new DispatcherTimer { Interval = Rest };
        void Close() {
            rest.Stop();
            if (at == null) return;
            at.SetCurrentValue(ToolTip.IsOpenProperty, false);
            at.ClearValue(ToolTip.PlacementProperty);
            at = null;
        }
        rest.Tick += (_, _) => {
            rest.Stop();
            if (at is not { IsKeyboardFocusWithin: true, IsEffectivelyVisible: true }) return;
            at.SetCurrentValue(ToolTip.PlacementProperty, PlacementMode.Bottom);
            at.SetCurrentValue(ToolTip.IsOpenProperty, true);
        };
        window.AddHandler(InputElement.GotFocusEvent, (_, e) => {
            Close();
            if (e.NavigationMethod is not (NavigationMethod.Directional or NavigationMethod.Tab) || e.Source is not Control control || ToolTip.GetTip(control) == null) return;
            at = control;
            rest.Start();
        }, RoutingStrategies.Bubble, true);
        window.AddHandler(InputElement.KeyDownEvent, (_, _) => Close(), RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.PointerPressedEvent, (_, _) => Close(), RoutingStrategies.Tunnel);
        window.Closed += (_, _) => Close();
    }
}
