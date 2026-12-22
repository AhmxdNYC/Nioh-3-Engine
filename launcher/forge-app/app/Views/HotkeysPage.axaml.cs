using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Shrine;

namespace Forge.App.Views;

public partial class HotkeysPage : UserControl {
    readonly DispatcherTimer light, news;
    Shrine.HotkeysPage? page;
    HotkeyRow? shown;
    string changes = "", conflicts = "";

    public HotkeysPage() {
        InitializeComponent();
        light = Once(Glow.Life, () => page?.LightIsOut());
        news = Once(TimeSpan.FromSeconds(8), () => page?.ForgetChanges());
        AddHandler(Button.ClickEvent, (_, _) => Dispatcher.UIThread.Post(KeepFocus, DispatcherPriority.Background), handledEventsToo: true);
    }

    static DispatcherTimer Once(TimeSpan after, Action act) {
        var timer = new DispatcherTimer { Interval = after };
        timer.Tick += (_, _) => { timer.Stop(); act(); };
        return timer;
    }

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        light.Stop();
        news.Stop();
        if (page != null) page.Changed -= Draw;
        page = DataContext as Shrine.HotkeysPage;
        if (page == null) return;
        page.Changed += Draw;
        Draw();
    }

    // One long list of mods and keys: only that way the list can leave out what is not on screen.
    void Draw() {
        List.Show([.. page!.Groups.SelectMany(g => g.Rows.Prepend<object>(g))]);
        // The core gives new conflicts every time. The same ones stay on the screen, with the keyboard.
        if (New(ref conflicts, page.Conflicts.SelectMany(c => c.Choices.Select(i => c.Title + i.Text + i.Enabled)))) ConflictList.ItemsSource = page.Conflicts;
        if (New(ref changes, page.Groups.SelectMany(g => g.Rows).Where(r => r.ChangedText != null).Select(r => r.Id + r.ChangedText))) Again(news, changes != "");
        if (page.Shown == shown) return;
        shown = page.Shown;
        Again(light, shown != null);
        if (shown is { } row) Dispatcher.UIThread.Post(() => List.Reveal(row), DispatcherPriority.Loaded);  // after the list and the notes above it have changed
    }

    static bool New(ref string before, IEnumerable<string> now) {
        string was = before;
        before = string.Join("\n", now);
        return before != was;
    }

    static void Again(DispatcherTimer timer, bool on) {
        timer.Stop();
        if (on) timer.Start();
    }

    void PadPicked(object? sender, int index) => ((sender as ChoiceBox)?.DataContext as HotkeyRow)?.PickPad(index);

    // "Reset all" and the buttons of a conflict go away with their use: the keyboard goes on in the list.
    void KeepFocus() {
        if (!IsEffectivelyVisible || TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() is InputElement { IsEffectivelyVisible: true, IsEffectivelyEnabled: true } at && at is not TopLevel) return;
        Disabled.Focus(NavigationMethod.Directional);
    }
}
