using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

/// <summary>
/// Sorting with the mouse, inside the window (no drag and drop of the system, so it is the same everywhere). A control with the
/// class "drag" can be picked up, one with the class "drop" can take it. The page says what goes where.
/// </summary>
public sealed class RowDrag {
    const double Threshold = 4, Edge = 24, Step = 16;

    readonly Window window;
    readonly Border mark;
    readonly Func<Shrine.ModsPage?> page;
    readonly ScrollViewer list;
    readonly DispatcherTimer scroll;
    DragUnit? what;
    DropPlace? place;
    Control? onto;
    bool below;
    Point start, now;

    public RowDrag(Window window, ScrollViewer list, Border mark, Func<Shrine.ModsPage?> page) {
        (this.window, this.list, this.mark, this.page) = (window, list, mark, page);
        scroll = new DispatcherTimer(TimeSpan.FromMilliseconds(30), DispatcherPriority.Background, (_, _) => ScrollAtEdge());
        scroll.Stop();
        window.AddHandler(InputElement.PointerPressedEvent, Pressed);  // a press on a button never gets here
        window.AddHandler(InputElement.PointerMovedEvent, Moved, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.PointerReleasedEvent, Released, RoutingStrategies.Tunnel);
        window.AddHandler(InputElement.PointerCaptureLostEvent, (_, _) => { if (IsDragging) Stop(); });
        window.AddHandler(InputElement.KeyDownEvent, KeyDown, RoutingStrategies.Tunnel);
    }

    public bool IsDragging { get; private set; }

    static Control? With(string name, object? from) => (from as Visual)?.GetSelfAndVisualAncestors().OfType<Control>().FirstOrDefault(c => c.Classes.Contains(name));

    void Pressed(object? sender, PointerPressedEventArgs e) {
        what = null;
        if (e.Pointer.Type != PointerType.Mouse || !e.GetCurrentPoint(window).Properties.IsLeftButtonPressed) return;
        if (With("drag", e.Source)?.DataContext switch { ModRow mod => mod.Drag, ModGroup group => group.Drag, _ => null } is { } unit) (what, start) = (unit, e.GetPosition(window));
    }

    void Moved(object? sender, PointerEventArgs e) {
        if (what == null) return;
        now = e.GetPosition(window);
        if (!IsDragging) {
            if (Math.Abs(now.X - start.X) < Threshold && Math.Abs(now.Y - start.Y) < Threshold) return;
            IsDragging = true;
            e.Pointer.Capture(window);
            scroll.Start();
        }
        Look();
    }

    // What is under the mouse, and the gold line above or below it.
    void Look() {
        onto = With("drop", window.InputHitTest(now));
        place = onto?.DataContext switch { ModRow mod => mod.Place, ModGroup group => group.Place, NavItem category => category.Place, _ => null };
        if (page()?.CanDrop(what, place) != true) onto = null;
        mark.IsVisible = onto != null;
        window.Cursor = new Cursor(onto == null ? StandardCursorType.No : StandardCursorType.DragMove);
        if (onto == null || mark.Parent is not Visual over) return;
        double y = window.TranslatePoint(now, onto)!.Value.Y;
        below = place!.File != null && y >= onto.Bounds.Height / 2;
        var corner = onto.TranslatePoint(new Point(0, below ? onto.Bounds.Height - mark.Height : 0), over)!.Value;
        mark.Width = onto.Bounds.Width;
        mark.Margin = new Thickness(corner.X, Math.Max(0, corner.Y), 0, 0);
    }

    void ScrollAtEdge() {
        double y = window.TranslatePoint(now, list)?.Y ?? -1, room = list.Bounds.Height;
        double by = y < 0 || y > room ? 0 : y < Edge ? -Step : y > room - Edge ? Step : 0;
        if (by == 0) return;
        list.Offset = new Vector(list.Offset.X, Math.Clamp(list.Offset.Y + by, 0, Math.Max(0, list.Extent.Height - list.Viewport.Height)));
        list.UpdateLayout();
        Look();
    }

    void Released(object? sender, PointerReleasedEventArgs e) {
        if (!IsDragging) { what = null; return; }
        var (moved, target, under) = (what, onto == null ? null : place, below);
        Stop();
        e.Pointer.Capture(null);
        e.Handled = true;
        if (moved != null && target != null) page()?.Drop(moved, target, under);
    }

    void KeyDown(object? sender, KeyEventArgs e) {
        if (!IsDragging || e.Key != Key.Escape) return;
        Stop();
        e.Handled = true;
    }

    void Stop() {
        (what, place, onto, IsDragging) = (null, null, null, false);
        scroll.Stop();
        mark.IsVisible = false;
        window.Cursor = null;
    }
}
