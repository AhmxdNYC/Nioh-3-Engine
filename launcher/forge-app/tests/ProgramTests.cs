using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Avalonia.Headless.XUnit;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The check of a build (--selftest), and the finished program itself where there is no display. It gets a home folder of its own, and
/// the only programs it can find are stand-ins that write down what they were asked.</summary>
public class ProgramTests {
    static List<string> Everything(string folder) => [.. Directory.GetFileSystemEntries(folder, "*", SearchOption.AllDirectories).Order(StringComparer.Ordinal)];

    static string? Look(Desk forge, DialogService dialogs) {
        var window = new MainWindow { DataContext = forge.Screens };
        dialogs.Attach(window);
        try { return SelfTest.Look(forge.Screens, window, forge.Game.FirstError); }
        finally { Assert.False(window.IsVisible); }
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_check_opens_every_page_and_shows_and_sends_nothing(bool tidy) {
        var dialogs = new DialogService();
        var forge = new Desk(dialogs, tidy);
        var opened = new List<string>();
        forge.Shell.PropertyChanged += (_, _) => { if (opened.LastOrDefault() != forge.Shell.Page) opened.Add(forge.Shell.Page); };
        Pretend.Opened.Clear();
        List<string> Around() => [.. Everything(Isolation.Home).Where(f => !f.StartsWith(forge.Game.Everything, StringComparison.Ordinal))];
        var before = Around();
        Assert.Null(Look(forge, dialogs));
        Assert.Equal(before, Around());
        Assert.Empty(Pretend.Opened);
        Assert.Superset(new HashSet<string> { ForgeLink.Settings, ForgeLink.Hotkeys, ForgeLink.Saves, ForgeLink.Folders, ForgeLink.Tools, ForgeLink.Uninstall }, opened.ToHashSet());
        forge.Game.Dispose();
    }

    [AvaloniaFact]
    public void A_page_that_throws_fails_the_check() {
        var dialogs = new DialogService();
        var forge = new Desk(dialogs);
        forge.Shell.PropertyChanged += (_, _) => { if (forge.Shell.Page == ForgeLink.Saves) throw new InvalidOperationException("made up"); };
        string wrong = Assert.IsType<string>(Look(forge, dialogs));
        Assert.StartsWith(ForgeLink.Saves + ": ", wrong);
        Assert.Contains("made up", wrong);
        forge.Game.Dispose();
    }

    [AvaloniaFact]
    public void An_error_the_core_only_wrote_down_fails_the_check_too() {
        var dialogs = new DialogService();
        var forge = new Desk(dialogs);
        ActivityLog.Record(forge.Session.Root, "ERROR", "made up: a page could not be read");
        Assert.Contains("a page could not be read", Look(forge, dialogs));
        forge.Game.Dispose();
    }

    [Fact]
    public void A_check_that_hangs_is_ended_from_outside_and_only_once() {
        int late = 0;
        using (var time = new Deadline(TimeSpan.FromMilliseconds(30), () => Interlocked.Increment(ref late))) {
            Assert.True(SpinWait.SpinUntil(() => Volatile.Read(ref late) == 1, 10000));
            Assert.False(time.Stop());
        }
        var ready = new Deadline(TimeSpan.FromMinutes(5), () => Interlocked.Increment(ref late));
        Assert.True(ready.Stop());
        Assert.Equal(1, late);
    }

    public static bool OnLinux => OperatingSystem.IsLinux();
    public static bool OnWindows => OperatingSystem.IsWindows();

    /// <summary>The program of this build, or the finished file of a release that FORGE_PROGRAM names.</summary>
    static string Finished => Environment.GetEnvironmentVariable("FORGE_PROGRAM") is { Length: > 0 } file ? Path.GetFullPath(file) : Path.Combine(AppContext.BaseDirectory, OnWindows ? "ForgeApp.exe" : "ForgeApp");

    /// <summary>Runs the real program on Linux without a display.</summary>
    static (int Code, string Said, string Wrong, string[] Asked, List<string> New) Run(params string[] args) {
        string box = Directory.CreateDirectory(Path.Combine(Isolation.Home, "program-" + Guid.NewGuid().ToString("N"))).FullName;
        string home = Directory.CreateDirectory(Path.Combine(box, "home")).FullName, bin = Directory.CreateDirectory(Path.Combine(box, "bin")).FullName, asked = Path.Combine(box, "asked");
        foreach (string name in new[] { "zenity", "kdialog", "notify-send", "steam", "xdg-open", "dbus-send", "dbus-launch", "flatpak" }) {
            File.WriteAllText(Path.Combine(bin, name), "#!/bin/sh\nfor a in \"$0\" \"$@\"; do echo \"$a\"; done >> '" + asked + "'\n");
            if (!OperatingSystem.IsWindows()) File.SetUnixFileMode(Path.Combine(bin, name), UnixFileMode.UserRead | UnixFileMode.UserExecute);
        }
        var start = new ProcessStartInfo(Finished) { RedirectStandardOutput = true, RedirectStandardError = true };
        foreach (string arg in args) start.ArgumentList.Add(arg);
        start.Environment.Clear();
        foreach (var (name, value) in new[] { ("HOME", home), ("PATH", bin), ("TMPDIR", box), ("XDG_RUNTIME_DIR", box), ("N3_NO_REAL_SEND", "1"), ("DOTNET_ROOT", Path.GetFullPath(Path.Combine(RuntimeEnvironment.GetRuntimeDirectory(), "..", "..", ".."))) })
            start.Environment[name] = value;
        var before = Everything(box);
        using var program = Process.Start(start)!;
        var (said, wrong) = (program.StandardOutput.ReadToEndAsync(), program.StandardError.ReadToEndAsync());
        if (!program.WaitForExit(40000)) { program.Kill(); throw new TimeoutException("The program did not end."); }
        List<string> after = [.. Everything(box).Except(before).Where(f => f != asked && !f.Contains("dotnet-diagnostic") && !f.Contains("clr-debug-pipe"))];
        return (program.ExitCode, said.Result, wrong.Result, File.Exists(asked) ? File.ReadAllLines(asked) : [], after);
    }

    /// <summary>Runs the real program on a desktop of Windows that nobody sees. All folders of the player are in a made-up home, with the
    /// one it unpacks itself into. When a window shows, it is closed after a moment, as with its X.</summary>
    /// <returns>Seen: the titles of all windows that showed. New: what is there after it has ended and was not before.</returns>
    static (int Code, string Said, string Wrong, List<string> Seen, List<string> New) RunHidden(params string[] args) {
        string box = Directory.CreateDirectory(Path.Combine(Isolation.Home, "program-" + Guid.NewGuid().ToString("N"))).FullName, home = Path.Combine(box, "home"), temp = Path.Combine(box, "temp");
        string Below(params string[] parts) => Directory.CreateDirectory(Path.Combine([home, .. parts])).FullName;
        string local = Below("AppData", "Local"), roaming = Below("AppData", "Roaming"), windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
        Below("Desktop"); Below("Documents"); Below("AppData", "Roaming", "Microsoft", "Windows", "Start Menu", "Programs");
        Directory.CreateDirectory(temp);
        string unpacked = Directory.CreateDirectory(Path.Combine(Isolation.Home, "unpacked")).FullName, said = Path.Combine(box, "said"), wrong = Path.Combine(box, "wrong");
        var variables = new Dictionary<string, string> {
            ["USERPROFILE"] = home, ["HOME"] = home, ["LOCALAPPDATA"] = local, ["APPDATA"] = roaming, ["TEMP"] = temp, ["TMP"] = temp, ["SystemRoot"] = windows, ["windir"] = windows, ["SystemDrive"] = windows[..2],
            ["PATH"] = Environment.SystemDirectory, ["N3_NO_REAL_SEND"] = "1", ["DOTNET_BUNDLE_EXTRACT_BASE_DIR"] = unpacked, ["DOTNET_ROOT"] = Path.GetFullPath(Path.Combine(RuntimeEnvironment.GetRuntimeDirectory(), "..", "..", ".."))
        };
        var before = Everything(box);
        var seen = new Dictionary<IntPtr, string>();  // a window that is just closing has no title any more
        using var desktop = new HiddenDesktop();
        var clock = Stopwatch.StartNew();
        using var program = desktop.Start(Finished, args, variables, said, wrong);
        TimeSpan? shown = null;
        while (!program.WaitForExit(20)) {
            var there = desktop.Windows();
            foreach (var (window, title) in there) if (title.Length > 0 || !seen.ContainsKey(window)) seen[window] = title;
            bool inFront = HiddenDesktop.InFront(program.Id) > 0;
            if (inFront || clock.Elapsed > TimeSpan.FromSeconds(60)) {
                program.Kill(true);
                throw new InvalidOperationException(inFront ? "The program opened a window in front of the player." : "The program did not end. Windows: " + string.Join(", ", seen.Values));
            }
            if (there.Count == 0) continue;
            shown ??= clock.Elapsed;
            if (clock.Elapsed - shown > TimeSpan.FromSeconds(2)) foreach (var (window, _) in there) HiddenDesktop.Close(window);
        }
        TestContext.Current.TestOutputHelper?.WriteLine(Path.GetFileName(Finished) + " " + string.Join(' ', args) + ": " + (shown is { } s ? "window after " + (int)s.TotalMilliseconds + " ms" : "ended after " + (int)clock.ElapsedMilliseconds + " ms"));
        return (program.ExitCode, File.ReadAllText(said), File.ReadAllText(wrong), [.. seen.Values], [.. Everything(box).Except(before).Where(f => f != said && f != wrong)]);
    }

    [Fact(Skip = "Only on Windows: a desktop that nobody sees is a thing of Windows.", SkipUnless = nameof(OnWindows))]
    public void On_Windows_the_check_of_the_program_is_in_order_shows_no_window_and_leaves_nothing_behind() {
        var it = RunHidden("--selftest");
        Assert.Equal("SELFTEST OK", it.Said.Trim());
        Assert.Equal("", it.Wrong);
        Assert.Equal(0, it.Code);
        Assert.Empty(it.Seen);
        Assert.Empty(it.New);
    }

    [Fact(Skip = "Only on Windows: a desktop that nobody sees is a thing of Windows.", SkipUnless = nameof(OnWindows))]
    public void On_Windows_the_demo_opens_its_window_and_nothing_else_and_leaves_nothing_behind() {
        var it = RunHidden("--demo");
        Assert.Equal("", it.Wrong);
        Assert.Equal(0, it.Code);
        Assert.Equal(["Nioh 3 Mod Forge"], it.Seen);  // no message beside it
        // The driver of the graphics card keeps what it has compiled for a window, whatever program opens it.
        string[] drivers = ["AMD", "NVIDIA", "NVIDIA Corporation", "Intel", "D3DSCache"];
        Assert.DoesNotContain(it.New, f => !drivers.Any(d => (f + @"\").Contains(@"\home\AppData\Local\" + d + @"\") || (f + @"\").Contains(@"\home\AppData\LocalLow\" + d + @"\")));
    }

    const string AlwaysAScreen = "Not on Windows: a program can always open a window there, also when nobody sees it, so this cannot happen.";

    [Fact(Skip = AlwaysAScreen, SkipUnless = nameof(OnLinux))]
    public void Without_a_display_the_check_says_that_it_needs_one_and_leaves_nothing_behind() {
        var it = Run("--selftest");
        Assert.Equal(1, it.Code);
        Assert.StartsWith("SELFTEST FAIL: no display could be opened", it.Said);
        Assert.Contains("Xvfb", it.Said);
        Assert.Single(it.Said.Trim().Split('\n'));
        Assert.Empty(it.Asked);  // no message on the desktop of the one who builds
        Assert.Empty(it.New);
    }

    [Fact(Skip = AlwaysAScreen, SkipUnless = nameof(OnLinux))]
    public void When_no_window_can_open_the_desktop_is_asked_to_say_so() {
        var it = Run();
        Assert.Equal(3, it.Code);
        Assert.Contains("could not open its window", it.Wrong);
        Assert.EndsWith("zenity", it.Asked[0]);
        Assert.Contains("--title=Nioh 3 Mod Forge", it.Asked);
        Assert.Contains(it.Asked, a => a.StartsWith("--text=Nioh 3 Mod Forge could not open its window: "));
        Assert.DoesNotContain(it.Asked, a => a.EndsWith("kdialog") || a.EndsWith("notify-send") || a.EndsWith("steam"));  // one message is enough
        string kept = File.ReadAllText(it.New.Single(f => Path.GetFileName(f) == CrashGuard.LastCrashFile));  // for the next start, and for a report
        Assert.Contains("\"activeTab\":\"startup\"", kept);
        Assert.DoesNotContain(it.New, f => Path.GetFileName(f) == "window-open");
    }

    [Fact(Skip = AlwaysAScreen, SkipUnless = nameof(OnLinux))]
    public void The_demo_asks_nothing_of_the_desktop() {
        var it = Run("--demo");
        Assert.Equal(3, it.Code);
        Assert.Contains("could not open its window", it.Wrong);
        Assert.Empty(it.Asked);
        Assert.Empty(it.New);
    }
}
