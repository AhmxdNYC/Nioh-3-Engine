using System;
using System.Collections.Generic;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace Forge.App.Views;

/// <summary>
/// While the Hotkeys page waits for a key, every key goes there and to nothing else: not to the arrow navigation, not to a button and not to
/// Ctrl+F. It must be attached to the window before all of those. A key counts once: the Enter that started the waiting is not the new
/// key while it is still down, and the new key does nothing else until it is let go.
/// </summary>
public sealed class KeyListener {
    readonly Func<Shrine.HotkeysPage?> waiting;
    readonly HashSet<Key> down = [], taken = [];

    public KeyListener(Window window, Func<Shrine.HotkeysPage?> waiting) {
        this.waiting = waiting;
        window.AddHandler(InputElement.KeyDownEvent, KeyDown, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.KeyUpEvent, KeyUp, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.TextInputEvent, (_, e) => e.Handled |= waiting() != null || taken.Count > 0, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.PointerPressedEvent, PointerPressed, RoutingStrategies.Tunnel);
        window.Deactivated += (_, _) => { down.Clear(); taken.Clear(); };  // the other window gets the "up"
    }

    void KeyDown(object? sender, KeyEventArgs e) {
        bool first = down.Add(e.Key);
        if (waiting() is not { } page) { e.Handled |= taken.Contains(e.Key); return; }
        e.Handled = true;
        if (!first) return;
        taken.Add(e.Key);
        page.PressKey(VirtualKeys.Of(e.Key) ?? 0, e.KeyModifiers.HasFlag(KeyModifiers.Control), e.KeyModifiers.HasFlag(KeyModifiers.Shift), e.KeyModifiers.HasFlag(KeyModifiers.Alt));
    }

    void KeyUp(object? sender, KeyEventArgs e) {
        down.Remove(e.Key);
        e.Handled |= taken.Remove(e.Key);
    }

    void PointerPressed(object? sender, PointerPressedEventArgs e) {
        int? code = e.GetCurrentPoint(null).Properties.PointerUpdateKind switch {
            PointerUpdateKind.XButton1Pressed => VirtualKeys.Mouse4, PointerUpdateKind.XButton2Pressed => VirtualKeys.Mouse5, _ => null
        };
        if (code is not { } button || waiting() is not { } page) return;
        page.PressKey(button, false, false, false);
        e.Handled = true;
    }
}
