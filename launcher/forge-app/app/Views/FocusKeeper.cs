using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace Forge.App.Views;

/// <summary>
/// The keyboard is always somewhere, or a player without a mouse is lost. When the control that has it goes away, the one with the same name
/// gets it: its row was only drawn again. Else the nearest one, first in the same row, then in the same list, then on the page. One that was
/// only off while its own work ran gets it back, unless the player went on meanwhile.
/// </summary>
public sealed class FocusKeeper {
    readonly Window window;
    readonly Func<bool> asking;
    InputElement? last, stand;           // had the keyboard by the player's will; got it instead
    List<Visual> around = [];
    string? name;
    NavigationMethod how;
    Point at;
    bool looks, moving;

    /// <param name="asking">A question is open: it keeps the keyboard itself.</param>
    public FocusKeeper(Window window, Func<bool> asking) {
        this.window = window;
        this.asking = asking;
        window.AddHandler(InputElement.GotFocusEvent, Note, RoutingStrategies.Bubble, true);
        window.AddHandler(InputElement.LostFocusEvent, (_, _) => Later(), RoutingStrategies.Bubble, true);
        window.AddHandler(InputElement.KeyDownEvent, FirstKey, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.PointerPressedEvent, MouseNow, RoutingStrategies.Tunnel);
        window.LayoutUpdated += (_, _) => { if (Now == null) Later(); else if (last is { } control) Place(control); };
    }

    InputElement? Now => window.FocusManager?.GetFocusedElement() is InputElement { IsEffectivelyVisible: true, IsEffectivelyEnabled: true } now && now != window && now.IsAttachedToVisualTree() ? now : null;

    void Note(object? sender, FocusChangedEventArgs e) {
        if (moving || e.Source is not InputElement control || control == window) return;
        if (last != null) last.PropertyChanged -= Changed;
        (last, stand, how) = (control, null, e.NavigationMethod);
        name = AutomationProperties.GetName(control);
        last.PropertyChanged += Changed;
        around = [.. control.GetVisualAncestors()];
        Place(control);
    }

    void Changed(object? sender, AvaloniaPropertyChangedEventArgs e) {
        if (e.Property == InputElement.IsEffectivelyEnabledProperty) Later();
    }

    void Place(InputElement control) {
        if (stand == null && control.IsAttachedToVisualTree() && ArrowKeys.Center(control, window) is { } here) at = here;
    }

    // Once everything that comes with the change is there: a list may come back with other rows, a dialog may open.
    void Later() {
        if (looks) return;
        looks = true;
        Dispatcher.UIThread.Post(() => { looks = false; Look(); }, DispatcherPriority.Input);
    }

    void Look() {
        if (last == null || asking() || !window.IsVisible) return;
        var now = Now;
        if (now != null && now != stand) return;
        if (last.IsAttachedToVisualTree() && ArrowKeys.CanHaveKeys(last)) Give(last);
        else if (now == null && Nearest() is { } near) Give(stand = near);
    }

    InputElement? Nearest() => around.Where(a => a.IsAttachedToVisualTree() && a.IsEffectivelyVisible)
        .Select(a => a.GetVisualDescendants().OfType<InputElement>().Where(ArrowKeys.CanHaveKeys).MinBy(c => (name == null || AutomationProperties.GetName(c) != name, Far(c)))).FirstOrDefault(c => c != null);

    // A row further away is worse than a column further away.
    double Far(InputElement c) => ArrowKeys.Center(c, window) is { } there ? Math.Abs(there.Y - at.Y) * 4 + Math.Abs(there.X - at.X) : double.MaxValue;

    void Give(InputElement control) {
        moving = true;
        control.Focus(how == NavigationMethod.Unspecified ? NavigationMethod.Directional : how);
        moving = false;
        if (control == last) stand = null;
    }

    // The mouse presses the button the keyboard is on: it keeps the keyboard, but the gold ring is only for who uses the keys.
    void MouseNow(object? sender, PointerPressedEventArgs e) {
        if (Now is not Button button || !button.Classes.Contains(":focus-visible") || e.Source is not Visual source || source != button && !button.IsVisualAncestorOf(source)) return;
        window.FocusManager!.Focus(null);  // who has it already is not asked how it came
        button.Focus(NavigationMethod.Pointer);
    }

    // Nothing had the keyboard yet: the first arrow only shows where it starts.
    void FirstKey(object? sender, KeyEventArgs e) {
        if (Now != null || asking() || e.KeyModifiers != KeyModifiers.None || e.Key is not (Key.Up or Key.Down or Key.Left or Key.Right)) return;
        window.GetVisualDescendants().OfType<InputElement>().FirstOrDefault(ArrowKeys.CanHaveKeys)?.Focus(NavigationMethod.Directional);
        e.Handled = true;
    }
}
