using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using Avalonia.Headless.XUnit;
using Forge.App.Dialogs;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What the program does with its arguments, and at the start of the game. The start of the game and all answers are made up.</summary>
public class CommandLineTests {
    /// <summary>What was started, and how often there was a question.</summary>
    static (List<ProcessStartInfo> Started, int Asked) With(string answer, Action act) {
        var (hook, ask) = (GameLauncher.StartHook, LaunchGuard.AskUpdate);
        var started = new List<ProcessStartInfo>();
        int asked = 0;
        try {
            GameLauncher.StartHook = started.Add;
            LaunchGuard.AskUpdate = (_, _) => { asked++; return answer; };
            act();
        } finally { (GameLauncher.StartHook, LaunchGuard.AskUpdate) = (hook, ask); }
        return (started, asked);
    }

    static void Choice(Desk forge, Action<ForgePrefs> change) {
        var prefs = ForgePrefs.Load(forge.Game.Settings);
        change(prefs);
        prefs.Save(forge.Game.Settings);
    }

    [AvaloniaFact]
    public void The_folder_the_settings_and_the_time_of_an_update_come_from_the_arguments() {
        var (window, forge) = Setup.Open();
        var start = ForgeStart.Of(["--root", forge.Game.Folder, "--settings", forge.Game.Settings, "--after-update", "638000000000000000"]);
        Assert.Equal((forge.Game.Folder, forge.Game.Settings, 638000000000000000L), (start.Root, start.SettingsPath, start.AfterUpdate));
        Assert.Equal(forge.Game.Folder, start.FindGame());
        Assert.Null(start.RunWithoutWindow([]));  // the window opens
        var plain = ForgeStart.Of([]);
        Assert.True(plain.Root == null && plain.AfterUpdate == null && Isolation.IsOurs(plain.SettingsPath));
        window.Close();
    }

    [AvaloniaFact]
    public void An_old_shortcut_opens_the_window_and_installs_nothing() {
        var (window, forge) = Setup.Open(args: game => ["--tab", "settings", "--search", "boss", "--shot", "a.png", "--nobody-knows", "this"]);
        Assert.DoesNotContain(forge.Rows, r => r.Name is "settings" or "boss" or "this");
        Assert.Equal("Ready — changes save automatically to disk.", forge.Screens.Message);
        Assert.Single(File.ReadAllLines(ActivityLog.LogPath(forge.Game.Folder)), l => l.Contains("[START_OPTIONS] Ignored, Mod Forge has no such option: --tab, --search, --shot, --nobody-knows"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("launch", 1, 0)]
    [InlineData("open", 0, null)]  // the window opens, and the game does not start
    public void At_the_start_of_the_game_an_update_is_asked_about_first(string answer, int starts, int? code) {
        var (window, forge) = Setup.Open();
        string[] args = ["--launch-game", "--root", forge.Game.Folder, "--settings", forge.Game.Settings, "--", Path.Combine(forge.Game.Folder, "Nioh3.exe"), "-made", "up"];
        int? got = -1;
        var (started, asked) = With(answer, () => got = ForgeStart.Of(args).RunWithoutWindow(args));
        Assert.Equal((1, starts, code), (asked, started.Count, got));
        if (starts > 0) Assert.Equal((args[6], "-made up"), (started[0].FileName, started[0].Arguments));  // what Steam gave it
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Without_an_update_or_without_the_switch_the_game_starts_right_away(bool switchedOff) {
        var (window, forge) = Setup.Open();
        var releases = UpdateChecker.FetchReleasesListOverride;
        string[] args = ["--launch-game", "--root", forge.Game.Folder, "--settings", forge.Game.Settings];
        try {
            if (switchedOff) Choice(forge, p => p.AutoUpdateOnStartup = false);
            else UpdateChecker.FetchReleasesListOverride = () => "[]";
            var (started, asked) = With("open", () => Assert.Equal(0, ForgeStart.Of(args).RunWithoutWindow(args)));
            Assert.Equal((0, 1), (asked, started.Count));
        } finally { UpdateChecker.FetchReleasesListOverride = releases; }
        window.Close();
    }

    [AvaloniaFact]
    public void Beside_the_game_only_the_question_comes_and_the_switch_turns_it_off() {
        var (window, forge) = Setup.Open();
        string[] args = ["--check-update-prompt", "--root", forge.Game.Folder, "--settings", forge.Game.Settings];
        int? Run() => ForgeStart.Of(args).RunWithoutWindow(args);
        var (started, asked) = With("launch", () => Assert.Equal(0, Run()));
        Assert.Equal((1, 0), (asked, started.Count));
        With("open", () => Assert.Null(Run()));
        Choice(forge, p => p.LaunchWithGame = false);
        (started, asked) = With("open", () => Assert.Equal(0, Run()));
        Assert.Equal((0, 0), (asked, started.Count));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("{\"ok\":true,\"version\":\"1.0.0\",\"changed\":3}", "Nioh3Updater.exe updated 3 files to v1.0.0; installed Mod Suite v" + DemoUpdate.Installed + ".")]
    [InlineData("{\"ok\":false,\"error\":\"made-up reason\"}", "Nioh3Updater.exe stopped: made-up reason; installed Mod Suite v" + DemoUpdate.Installed + ".")]
    public void After_an_update_the_new_start_says_how_it_went(string result, string text) {
        var (window, forge) = Setup.Open(1280);
        long since = DateTime.UtcNow.Ticks;
        File.WriteAllText(forge.Game.At("nioh3-update-result.json"), result);
        var next = new Screens(ForgeStart.Of(["--root", forge.Game.Folder, "--settings", forge.Game.Settings, "--after-update", since.ToString()]), new DialogService(), work => work());
        next.Shell.Start();
        next.Shell.Stop();
        window.DataContext = next;
        Setup.Settle();
        Assert.True(window.Shows(text), next.Message);
        Assert.Contains(text, File.ReadAllText(forge.Game.At("shrine-activity.log")));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_old_copy_of_a_mod_of_ours_is_set_aside_at_the_start(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        string old = Path.Combine(Directory.CreateDirectory(Path.Combine(forge.Game.Folder, "scripts")).FullName, "Nioh3Training.asi");
        File.Copy(forge.Game.Download("part.tmp"), old);
        File.SetLastWriteTimeUtc(old, DateTime.UtcNow.AddYears(-1));
        forge.Another();
        Assert.False(File.Exists(old));
        Assert.Single(Directory.GetFiles(forge.Game.At("Nioh3-old-asi-backup"), "Nioh3Training.asi", SearchOption.AllDirectories));
        window.Close();
    }

    [AvaloniaFact(Skip = "Only on Linux: there variables may stand before the arguments, and Proton gets the mods' loader through one.", SkipUnless = nameof(ProgramTests.OnLinux), SkipType = typeof(ProgramTests))]
    public void An_own_command_takes_variables_and_loads_the_mods() {
        var (window, forge) = Setup.Open();
        string program = Path.Combine(forge.Game.Outside, "my launcher");
        File.WriteAllText(program, "made up");
        if (!OperatingSystem.IsWindows()) File.SetUnixFileMode(program, UnixFileMode.UserRead | UnixFileMode.UserExecute);
        var launch = forge.Shell.Tools.Launch;
        launch.Selected = launch.Methods.First(m => m.Method == LaunchMethod.Custom);
        launch.CustomPath = program;
        launch.CustomFolder = forge.Game.Outside;
        launch.CustomArgs = "MADE_UP=\"two words\" WINEDLLOVERRIDES=xaudio2_7=n --fast 'a b'";
        var (started, _) = With("", forge.Shell.Launch);
        var one = Assert.Single(started);
        Assert.Equal((program, forge.Game.Outside), (one.FileName, one.WorkingDirectory));
        Assert.Equal("--fast \"a b\"", one.Arguments);
        Assert.Equal(("two words", "xaudio2_7=n;dinput8=n,b"), (one.Environment["MADE_UP"], one.Environment["WINEDLLOVERRIDES"]));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_crash_of_the_game_is_counted_in_the_last_launch(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        forge.Shell.Launch();
        Setup.Settle();
        forge.Game.Started();
        File.WriteAllText(Path.Combine(Directory.CreateDirectory(forge.Game.At("Nioh3CrashReports")).FullName, "crash-made-up.txt"), "made up");
        forge.Shell.Tick();
        Setup.Settle();
        Assert.Equal("2/3 loaded · 1 failed · 1 crash", forge.Shell.LastLaunchText);
        Hands.Click(window, window.Named<Avalonia.Controls.Button>("LastLaunch"));
        Assert.Contains("crash-made-up.txt", window.Dialogs.Seen<ReadCard>().Single().Named<Avalonia.Controls.TextBox>("Body").Text);
        window.Close();
    }
}
