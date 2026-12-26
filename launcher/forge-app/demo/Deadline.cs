using System;
using System.Threading;

namespace Forge.Demo;

/// <summary>Ends something that hangs: from another thread, because the one that hangs cannot do it.</summary>
public sealed class Deadline : IDisposable {
    readonly Timer timer;
    int over;

    /// <param name="late">Called once when the time is up before this is disposed.</param>
    public Deadline(TimeSpan time, Action late) => timer = new Timer(_ => { if (Interlocked.Exchange(ref over, 1) == 0) late(); }, null, time, Timeout.InfiniteTimeSpan);

    /// <returns>True when it was in time: nothing will be called any more.</returns>
    public bool Stop() { bool first = Interlocked.Exchange(ref over, 1) == 0; timer.Dispose(); return first; }

    public void Dispose() => Stop();

    /// <summary>Ends the program now, whatever its other threads do.</summary>
    public static void End(int code) => Environment.Exit(code);
}
