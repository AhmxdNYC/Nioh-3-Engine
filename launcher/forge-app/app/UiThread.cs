using System;
using System.Threading;
using System.Threading.Tasks;
using Avalonia.Threading;

namespace Forge.App;

/// <summary>
/// Waits for an answer from the screen, from any thread, and never forever. The first question may come before there is any
/// window: then the screen is started here, on the thread the program started on. When the screen cannot answer (none there, it
/// is closing, or it is stuck) the caller goes on with the answer it gave as "otherwise".
/// </summary>
public sealed class UiThread(Action start) {
    readonly Thread home = Thread.CurrentThread;
    readonly ManualResetEventSlim up = new();
    volatile bool closing;

    /// <summary>How long another thread waits for the screen to take its question. The player then has all the time he wants.</summary>
    public TimeSpan Patience { get; init; } = TimeSpan.FromSeconds(10);

    /// <summary>Starts the screen when it is not there yet. Only on the thread the program started on.</summary>
    public void Start() {
        if (up.IsSet) return;
        start();
        Dispatcher.UIThread.ShutdownStarted += (_, _) => closing = true;
        up.Set();
    }

    public T Wait<T>(Func<Task<T>> ask, T otherwise) {
        try { return Thread.CurrentThread == home ? WaitHere(ask, otherwise) : WaitElsewhere(ask, otherwise); }
        catch (Exception error) {
            Console.Error.WriteLine("Mod Forge could not ask on the screen: " + error.Message);
            return otherwise;
        }
    }

    // The screen goes on working while this thread waits: it runs its loop here until the answer is there.
    T WaitHere<T>(Func<Task<T>> ask, T otherwise) {
        Start();
        if (closing) return otherwise;
        var answer = ask();
        if (!answer.IsCompleted) {
            var loop = new DispatcherFrame();
            answer.ContinueWith(_ => loop.Continue = false, TaskScheduler.Default);
            Dispatcher.UIThread.PushFrame(loop);
        }
        if (!closing) Dispatcher.UIThread.RunJobs();  // the closed window is off the screen before the caller goes on
        return answer.IsCompleted ? answer.GetAwaiter().GetResult() : otherwise;
    }

    T WaitElsewhere<T>(Func<Task<T>> ask, T otherwise) {
        if (!up.Wait(Patience)) return otherwise;
        var ui = Dispatcher.UIThread;
        var answer = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
        void Closing(object? sender, EventArgs e) => answer.TrySetResult(otherwise);
        using var taken = new ManualResetEventSlim();
        int claims = 0;
        ui.ShutdownStarted += Closing;
        try {
            if (closing) return otherwise;
            ui.Post(async () => {
                if (Interlocked.Increment(ref claims) != 1) return;  // the caller has given up
                taken.Set();
                try { answer.TrySetResult(await ask()); }
                catch (Exception error) { answer.TrySetException(error); }
            });
            if (!taken.Wait(Patience) && Interlocked.Increment(ref claims) == 1) return otherwise;
            return answer.Task.GetAwaiter().GetResult();
        } finally { ui.ShutdownStarted -= Closing; }
    }
}
