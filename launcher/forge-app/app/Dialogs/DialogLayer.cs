using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Threading;
using Forge.App.Views;

namespace Forge.App.Dialogs;

/// <summary>
/// Shows cards over the rest of a window. The newest card has the keyboard: Tab stays inside, Escape closes it, and when it is
/// gone the keyboard is back where it was.
/// </summary>
public sealed class DialogLayer : Panel {
    sealed record Shown(Card Card, Control Frame, IInputElement? Before, TaskCompletionSource Done);

    readonly List<Shown> open = [];
    TopLevel? top;

    public DialogLayer() => IsVisible = false;

    public bool IsOpen => open.Count > 0;
    /// <summary>False while a card must stay.</summary>
    public bool CanClose => open.All(it => it.Card.CanClose);

    public Task Show(Card card) {
        var frame = new Border { Child = card, Classes = { "veil" } };
        card.HorizontalAlignment = HorizontalAlignment.Center;
        card.VerticalAlignment = VerticalAlignment.Center;
        KeyboardNavigation.SetTabNavigation(card, KeyboardNavigationMode.Cycle);
        ArrowKeys.KeepInside(card);
        var it = new Shown(card, frame, top?.FocusManager?.GetFocusedElement(), new TaskCompletionSource());
        open.Add(it);
        Children.Add(frame);
        IsVisible = true;
        card.Closed += (_, _) => Remove(it);
        card.First.Focus();
        Dispatcher.UIThread.Post(() => { if (IsOpen && open[^1] == it && !card.IsKeyboardFocusWithin) card.First.Focus(); }, DispatcherPriority.Loaded);
        return it.Done.Task;
    }

    void Remove(Shown it) {
        if (!open.Remove(it)) return;
        Children.Remove(it.Frame);
        IsVisible = IsOpen;
        if (IsOpen) open[^1].Card.First.Focus();
        if (it.Before is Control { IsEffectivelyVisible: true } before) before.Focus();
        it.Done.TrySetResult();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e) {
        base.OnAttachedToVisualTree(e);
        top = TopLevel.GetTopLevel(this);
        top?.AddHandler(KeyDownEvent, KeyFirst, RoutingStrategies.Tunnel);
        top?.AddHandler(KeyDownEvent, KeyLast);
    }

    // The window goes away: nobody may wait for an answer any more.
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e) {
        top?.RemoveHandler(KeyDownEvent, KeyFirst);
        top?.RemoveHandler(KeyDownEvent, KeyLast);
        top = null;
        foreach (var it in open.ToList()) Remove(it);
        base.OnDetachedFromVisualTree(e);
    }

    // Before anything else in the window sees a key.
    void KeyFirst(object? sender, KeyEventArgs e) {
        if (!IsOpen) return;
        var card = open[^1].Card;
        if (e.Key == Key.Escape) card.Close();
        else if (!card.IsKeyboardFocusWithin) card.First.Focus();
        else return;
        e.Handled = true;
    }

    void KeyLast(object? sender, KeyEventArgs e) {
        if (!IsOpen || e.Handled || e.Key != Key.Enter) return;
        e.Handled = true;
        open[^1].Card.Accept();
    }
}
