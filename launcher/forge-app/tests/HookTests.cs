using System;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Threading;
using Forge.App.Dialogs;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The core's questions wait for an answer. Every test ends by itself when a wait would never end.</summary>
public class HookTests {
    static readonly DualUpdateStatus Updates = new() {
        ModUpdate = new UpdateInfo { InstalledVersion = "1.0", LatestVersion = "1.1", UpdateAvailable = true, Highlights = ["one", "two", "three", "four", "five"] },
        ForgeUpdate = new UpdateInfo { InstalledVersion = "2.0", LatestVersion = "2.0", UpdateAvailable = false }
    };

    static (UiThread Ui, DialogService Dialogs) Install(Action? start = null) {
        var ui = new UiThread(start ?? (() => { })) { Patience = TimeSpan.FromMilliseconds(400) };
        var dialogs = new DialogService();
        CoreHooks.Install(ui, dialogs);
        return (ui, dialogs);
    }

    /// <summary>Does something as soon as a window with this button is there.</summary>
    static void WhenThereIs(string button, Func<Window?> where, Action<Button> then) {
        var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(20) };
        timer.Tick += (_, _) => {
            if (where()?.Seen<Button>().FirstOrDefault(b => Equals(b.Content, button)) is not { } found) return;
            timer.Stop();
            then(found);
        };
        timer.Start();
    }

    static void Push(Button button) => button.RaiseEvent(new Avalonia.Interactivity.RoutedEventArgs(Button.ClickEvent));

    [Fact]
    public void The_question_has_the_same_words_as_on_Windows() {
        var question = CoreHooks.Question(Updates, true);
        Assert.Equal(["Mod Suite (Engine Fix): v1.0 → v1.1"], question.Lines);
        Assert.Equal(["one", "two", "three", "four"], question.Notes);
        Assert.True(question.GameHasStarted);
    }

    [AvaloniaTheory(Timeout = 20000)]
    [InlineData("Open Mod Forge", false, "open")]
    [InlineData("Launch Now", false, "launch")]
    [InlineData("Update & Launch", false, "update")]
    [InlineData("Update After Exit", true, "after-exit")]
    [InlineData("Dismiss", true, "launch")]
    public Task Before_a_main_window_the_question_starts_the_screen_and_has_a_window_of_its_own(string button, bool beside, string word) {
        int starts = 0;
        DialogWindow? shown = null;
        Install(() => starts++);
        using var watch = Window.WindowOpenedEvent.AddClassHandler<DialogWindow>((w, _) => shown = w);
        WhenThereIs(button, () => shown, b => { Assert.True(shown!.IsKeyboardFocusWithin); Push(b); });
        Assert.Equal(word, LaunchGuard.AskUpdate(Updates, beside));  // this thread is the one the program started on
        Assert.Equal(1, starts);
        Assert.False(shown!.IsVisible);
        return Task.CompletedTask;
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task From_a_worker_thread_the_question_is_drawn_in_the_main_window() {
        var (window, _) = Setup.Open();
        var (ui, dialogs) = Install();
        ui.Start();
        dialogs.Attach(window);
        WhenThereIs("Update & Launch", () => window, Push);
        Assert.Equal("update", await Task.Run(() => LaunchGuard.AskUpdate(Updates, false)));
        WhenThereIs("OK", () => window, Push);
        await Task.Run(() => LaunchGuard.Warn("Nioh 3 was not started."));
        Assert.False(window.Dialogs.IsOpen);
        window.Close();
    }

    [AvaloniaFact(Timeout = 20000)]
    public Task On_the_screen_s_own_thread_the_window_goes_on_working_while_it_waits() {
        var (window, forge) = Setup.Open();
        var (_, dialogs) = Install();
        dialogs.Attach(window);
        WhenThereIs("Launch Now", () => window, b => { forge.Mods.Search = "camera"; Hands.Press(window, PhysicalKey.Escape); });
        Assert.Equal("launch", LaunchGuard.AskUpdate(Updates, false));
        Assert.True(window.Shows("Free Camera"));
        window.Close();
        return Task.CompletedTask;
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task Closing_the_window_answers_a_waiting_worker() {
        var (window, _) = Setup.Open();
        var (ui, dialogs) = Install();
        ui.Start();
        dialogs.Attach(window);
        WhenThereIs("Launch Now", () => window, _ => window.Close());
        Assert.Equal("launch", await Task.Run(() => LaunchGuard.AskUpdate(Updates, false)));
    }

    [AvaloniaFact(Timeout = 20000)]
    public void A_worker_goes_on_when_the_screen_is_stuck_waiting_for_it() {
        var (window, _) = Setup.Open();
        var (ui, dialogs) = Install();
        ui.Start();
        dialogs.Attach(window);
        var worker = Task.Run(() => LaunchGuard.AskUpdate(Updates, false));
#pragma warning disable xUnit1031 // the point of this test: the screen's thread is blocked
        Assert.True(worker.Wait(TimeSpan.FromSeconds(10)));
        Assert.Equal("launch", worker.Result);
#pragma warning restore xUnit1031
        Setup.Settle();
        Assert.False(window.Dialogs.IsOpen);  // and the question does not come up late
        window.Close();
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task A_worker_goes_on_when_there_is_no_screen_yet() {
        Install();
        Assert.Equal("launch", await Task.Run(() => LaunchGuard.AskUpdate(Updates, false)));
    }

    [AvaloniaFact(Timeout = 20000)]
    public void The_game_still_starts_when_the_screen_cannot() {
        Install(() => throw new InvalidOperationException("no display"));
        Assert.Equal("launch", LaunchGuard.AskUpdate(Updates, false));
        LaunchGuard.Warn("nobody sees this");
    }
}
