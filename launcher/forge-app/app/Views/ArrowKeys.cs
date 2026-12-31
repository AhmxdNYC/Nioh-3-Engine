using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace Forge.App.Views;

/// <summary>The arrow keys (and the pad of a handheld, which sends them) go from control to control, not only Tab.</summary>
public static class ArrowKeys {
    public static void Attach(Control root) {
        XYFocus.SetNavigationModes(root, XYFocusNavigationModes.Enabled);
        root.AddHandler(InputElement.KeyDownEvent, KeyDown, RoutingStrategies.Tunnel);
    }

    /// <summary>The arrows never leave this control. For a question, while the rest of the window is still behind it.</summary>
    public static void KeepInside(Control root) {
        root.Classes.Add(Closed);
        root.AddHandler(InputElement.KeyDownEvent, (_, e) => {
            if (e.KeyModifiers != KeyModifiers.None || Way(e.Key) is not { } way) return;
            Move(root, way);
            e.Handled = true;
        });
        // Before the text scrolls by itself: that would take the arrow at its end too.
        root.AddHandler(InputElement.KeyDownEvent, (_, e) => {
            if (Down(e) is not { } down || e.Source is not ScrollViewer text) return;
            if (!Scroll(text, down) && Center(text, root) is { } here) NextLine(root, here, down)?.Focus(NavigationMethod.Directional);
            e.Handled = true;
        }, RoutingStrategies.Tunnel);
    }

    /// <summary>The first and the last control of a page that scrolls bring its first and last lines with them: these may be only text.</summary>
    public static void ToTheEnds(ScrollViewer page) => page.AddHandler(InputElement.GotFocusEvent, (_, e) => {
        if (e.NavigationMethod is not (NavigationMethod.Directional or NavigationMethod.Tab) || e.Source is not Control at || page.Content is not Control all || Center(at, all) is not { } here) return;
        bool first = NextLine(all, here, -1) == null, last = NextLine(all, here, 1) == null;
        if (first || last) Dispatcher.UIThread.Post(() => { if (first) page.ScrollToHome(); else page.ScrollToEnd(); }, DispatcherPriority.Loaded);
    });

    const string Closed = "keeps-arrows";

    static bool Move(Control from, NavigationDirection way) {
        var inside = from.GetSelfAndVisualAncestors().OfType<Control>().FirstOrDefault(c => c.Classes.Contains(Closed));
        var focus = TopLevel.GetTopLevel(from)?.FocusManager;
        return focus != null && (inside == null ? focus.TryMoveFocus(way) : focus.TryMoveFocus(way, new FindNextElementOptions { SearchRoot = inside }));
    }

    /// <summary>Up and Down go to the next line of this list, however far to the side its nearest control is. Without this, Down on the
    /// arrow of an open group skips its mods, because their controls are all at the right.</summary>
    public static void LineByLine(Control list) => Lines(list, (from, down) => Center(from, list) is { } here ? NextLine(list, here, down) : null);

    /// <summary>Up and Down in this list ask here for the next control. None: this is the first or last line, and the arrow goes on to
    /// what is above or below the list.</summary>
    public static void Lines(Control list, Func<Control, int, InputElement?> next) {
        list.Classes.Add(HasLines);
        list.AddHandler(InputElement.KeyDownEvent, (_, e) => {
            if (Down(e) is not { } down || e.Source is not Control from) return;
            if (from is ScrollViewer text && Scroll(text, down)) e.Handled = true;
            else if (next(from, down) is { } to) e.Handled = to.Focus(NavigationMethod.Directional);
            else if (from is ComboBox) { Move(from, Way(e.Key)!.Value); e.Handled = true; }
        }, RoutingStrategies.Tunnel);
    }

    /// <summary>A long text that has the keyboard: the arrows go through it first, and leave it at its end.</summary>
    static bool Scroll(ScrollViewer text, int down) {
        double most = Math.Max(0, text.Extent.Height - text.Viewport.Height), to = Math.Clamp(text.Offset.Y + down * Step, 0, most);
        if (Math.Abs(to - text.Offset.Y) < 1) return false;
        text.Offset = text.Offset.WithY(to);
        return true;
    }

    const double Step = 48;
    const string HasLines = "has-lines";

    // An open choice box uses the arrows itself.
    static int? Down(KeyEventArgs e) =>
        e.KeyModifiers != KeyModifiers.None || e.Source is ComboBox { IsDropDownOpen: true } or ComboBoxItem ? null : e.Key switch { Key.Down => 1, Key.Up => -1, _ => null };

    /// <summary>The control on the next line below or above a point of the list, as straight as possible.</summary>
    public static InputElement? NextLine(Control list, Point here, int down) {
        var beyond = list.GetVisualDescendants().OfType<InputElement>()
            .Where(CanHaveKeys)
            .Select(c => (Control: c, At: Center(c, list))).Where(c => c.At is { } at && (at.Y - here.Y) * down > SameLine)
            .Select(c => (c.Control, At: c.At!.Value)).ToList();
        if (beyond.Count == 0) return null;
        double line = beyond.Min(c => (c.At.Y - here.Y) * down);
        return beyond.Where(c => (c.At.Y - here.Y) * down <= line + SameLine).MinBy(c => Math.Abs(c.At.X - here.X)).Control;
    }

    /// <summary>Controls whose middles are this close in height stand on one line.</summary>
    const double SameLine = 8;

    public static Point? Center(Visual of, Visual list) => of.TranslatePoint(new Point(of.Bounds.Width / 2, of.Bounds.Height / 2), list);

    public static bool CanHaveKeys(InputElement c) => c.Focusable && c.IsEffectivelyVisible && c.IsEffectivelyEnabled && KeyboardNavigation.GetIsTabStop(c);

    static NavigationDirection? Way(Key key) => key switch {
        Key.Left => NavigationDirection.Left, Key.Right => NavigationDirection.Right, Key.Up => NavigationDirection.Up, Key.Down => NavigationDirection.Down, _ => null
    };

    static void KeyDown(object? sender, KeyEventArgs e) {
        if (e.KeyModifiers != KeyModifiers.None || e.Source is not Control from) return;
        var to = Way(e.Key);
        bool sideways = to is NavigationDirection.Left or NavigationDirection.Right;
        // A list keeps Left and Right for itself although it has no use for them; a closed choice box would change its value.
        bool stuck = from.FindAncestorOfType<ListBox>(true) != null && sideways || from is ComboBox { IsDropDownOpen: false } && (sideways || !from.GetVisualAncestors().OfType<Control>().Any(c => c.Classes.Contains(HasLines)))
            || from is TextBox box && AtEnd(box, e.Key);
        if (stuck && to is { } way) e.Handled = Move(from, way) || from is ComboBox;
    }

    /// <summary>The caret cannot go further this way: the arrow leads out of the box.</summary>
    static bool AtEnd(TextBox box, Key key) =>
        box.SelectionStart == box.SelectionEnd && (key == Key.Left ? box.CaretIndex == 0 : key == Key.Right && box.CaretIndex >= (box.Text?.Length ?? 0));
}
