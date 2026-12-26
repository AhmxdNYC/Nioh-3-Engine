using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Metadata;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace Forge.App.Views;

/// <summary>
/// A list that only makes the rows that are on screen, so a page with hundreds of them opens at once. It scrolls by itself, the arrow keys
/// go line by line through all of it, and a new list starts at the top.
/// </summary>
public sealed class LongList : ItemsControl {
    public LongList() {
        ArrowKeys.Lines(this, NextLine);
        AddHandler(Button.ClickEvent, (_, _) => KeepFocus(), handledEventsToo: true);
    }

    public ScrollViewer? Scroll { get; private set; }

    protected override void OnApplyTemplate(Avalonia.Controls.Primitives.TemplateAppliedEventArgs e) {
        base.OnApplyTemplate(e);
        Scroll = e.NameScope.Find<ScrollViewer>("PART_ScrollViewer");
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == ItemsSourceProperty && Scroll != null) Scroll.Offset = default;
    }

    /// <summary>Shows these lines. The same ones as before stay as they are, with their place and the keyboard.</summary>
    public void Show(IReadOnlyList<object> lines) {
        if (ItemsSource is not IReadOnlyList<object> now || !now.SequenceEqual(lines)) ItemsSource = lines;
    }

    /// <summary>Lets these lines light up, as far as they are on screen. The first one comes there and gets the keyboard.</summary>
    public void Light(IReadOnlyList<object> lines) {
        if (lines.Count == 0) return;
        UpdateLayout();
        Reveal(lines[0]);
        foreach (object line in lines) if (ContainerFromItem(line) is { } row) foreach (var glow in row.GetVisualDescendants().OfType<Glow>()) glow.Shine(true, false);
    }

    /// <summary>Brings a row to the middle of the list, unless it is on screen already, and gives it the keyboard.</summary>
    public void Reveal(object item) {
        int at = Items.IndexOf(item);
        if (at < 0 || Scroll == null) return;
        ScrollIntoView(at);
        UpdateLayout();
        if (ContainerFromIndex(at) is not { } row || row.TranslatePoint(default, Scroll) is not { } where) return;
        double room = Scroll.Viewport.Height, height = row.Bounds.Height;
        if (where.Y < height || where.Y + height > room - height) Scroll.Offset = new Vector(0, Math.Max(0, Scroll.Offset.Y + where.Y - Math.Max(0, (room - height) / 2)));
        FocusRow(row, NavigationMethod.Pointer);
    }

    static bool CanFocus(Visual v) => v is InputElement { Focusable: true, IsEffectivelyVisible: true, IsEffectivelyEnabled: true } c && KeyboardNavigation.GetIsTabStop(c);

    static void FocusRow(Control row, NavigationMethod how) => row.GetVisualDescendants().Where(CanFocus).OfType<InputElement>().FirstOrDefault()?.Focus(how);

    // Like ArrowKeys.LineByLine, but the next row may not be there yet, and making it can make the row the keyboard is in again.
    InputElement? NextLine(Control from, int down) {
        if (RowOf(from) is not { } row || ArrowKeys.Center(from, row) is not { } here) return null;
        var to = ArrowKeys.NextLine(row, here, down);
        for (int next = IndexFromContainer(row) + down; to == null && next >= 0 && next < ItemCount; next += down) {  // past the headings
            ScrollIntoView(next);
            UpdateLayout();
            if (ContainerFromIndex(next) is { } made) to = ArrowKeys.NextLine(made, new Point(here.X, down * -1e6), down);
        }
        return to;
    }

    // "Reset" goes away after a click on it: the keyboard stays in its row.
    void KeepFocus() {
        if (RowOf(TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement()) is not { } row) return;
        Dispatcher.UIThread.Post(() => {
            if (TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() is not Visual now || !CanFocus(now)) FocusRow(row, NavigationMethod.Directional);
        }, DispatcherPriority.Loaded);
    }

    Control? RowOf(object? inside) => (inside as Visual)?.GetSelfAndVisualAncestors().OfType<Control>().FirstOrDefault(c => IndexFromContainer(c) >= 0);
}

/// <summary>Picks the template for an item and builds it anew each time. A row that is used again for another item would
/// send the values of the old one to the new one while its controls change over.</summary>
public sealed class FreshRows : IDataTemplate {
    [Content] public List<IDataTemplate> Templates { get; } = [];
    public bool Match(object? data) => Templates.Any(t => t.Match(data));
    public Control? Build(object? data) => Templates.First(t => t.Match(data)).Build(data);
}
