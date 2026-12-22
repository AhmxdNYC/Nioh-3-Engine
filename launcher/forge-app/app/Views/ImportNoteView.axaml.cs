using System;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Threading;
using Shrine;

namespace Forge.App.Views;

/// <summary>What an install brought. It goes away by itself; the countdown waits while the mouse or the keyboard is on it.</summary>
public partial class ImportNoteView : UserControl {
    const double Seconds = 8;
    static readonly TimeSpan Beat = TimeSpan.FromMilliseconds(50);
    readonly DispatcherTimer timer;
    readonly ScaleTransform left = new();

    /// <summary>The note goes away: by the button or by the clock.</summary>
    public event EventHandler? Done;

    public ImportNoteView() {
        InitializeComponent();
        Bar.RenderTransform = left;
        timer = new DispatcherTimer(Beat, DispatcherPriority.Background, (_, _) => Pass(Beat));
        timer.Stop();
    }

    public double SecondsLeft { get; private set; }

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        timer.Stop();
        if (DataContext is not ImportNotice note) return;
        Box.Classes.Set("good", note.Tone == Tone.Good);
        Box.Classes.Set("warning", note.Tone is Tone.Warn or Tone.Danger);
        SecondsLeft = Seconds;
        left.ScaleX = 1;
        timer.Start();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e) {
        timer.Stop();
        base.OnDetachedFromVisualTree(e);
    }

    public void Pass(TimeSpan time) {
        if (DataContext is not ImportNotice) return;
        if (IsPointerOver || IsKeyboardFocusWithin) { SecondsLeft = Math.Max(0.5, SecondsLeft); return; }
        SecondsLeft -= time.TotalSeconds;
        left.ScaleX = Math.Clamp(SecondsLeft / Seconds, 0, 1);
        if (SecondsLeft <= 0) Dismiss(null, null);
    }

    void Dismiss(object? sender, RoutedEventArgs? e) {
        timer.Stop();
        Done?.Invoke(this, EventArgs.Empty);
    }
}
