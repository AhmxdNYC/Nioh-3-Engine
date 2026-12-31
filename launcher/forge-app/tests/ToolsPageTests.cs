using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

public class ToolsPageTests {
    static (MainWindow Window, Desk Forge, ToolsView View) Open(bool tidy = false, bool open = true, double width = 1280, double height = 800) {
        var (window, forge) = Setup.Open(width, height, tidy, open);
        forge.Shell.Go(ForgeLink.Tools);
        Setup.Settle();
        return (window, forge, window.Named<ToolsView>("ToolsPage"));
    }

    internal static void ShowTop(MainWindow window, string name) {
        Setup.Settle();
        var scroll = window.Named<ScrollViewer>("Scroll", "ToolsPage");
        scroll.Offset = new Vector(0, scroll.Offset.Y + window.Named<Border>(name).TranslatePoint(default, scroll)!.Value.Y);
        Setup.Settle();
    }

    static Button Button(ToolsView view, string name) => view.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);
    static LaunchSettings Saved(Desk forge) => LaunchSettings.Load(forge.Game.Settings);
    static ProfileRow Profile(Desk forge, string name) => forge.Shell.Tools.Profiles.First(p => p.Name == name);

    // ---- updates

    [AvaloniaFact]
    public void The_update_lines_show_what_is_installed_and_what_is_new() {
        var (window, forge, view) = Open();
        Assert.True(view.Named<Border>("ModUpdate").Shows("Installed: v" + DemoUpdate.Installed));
        Hands.Click(window, view.Named<Button>("CheckUpdates"));
        foreach (var (row, line) in new[] { ("ModUpdate", forge.Shell.Updates.ModLine), ("AppUpdate", forge.Shell.Updates.AppLine) }) {
            Assert.StartsWith("Update available: v", line.Text);
            Assert.True(view.Named<Border>(row).Shows(line.Text));
            Assert.Equal(line.ButtonText, view.Named<Border>(row).Seen<Button>().Single().Content);
        }
        Pretend.Opened.Clear();
        Hands.Click(window, view.Named<Border>("ModUpdate").Seen<Button>().Single());
        Hands.Click(window, view.Named<Border>("AppUpdate").Seen<Button>().Single());
        Assert.Equal(["https://releases.invalid/v" + DemoUpdate.Latest, "https://releases.invalid/forge-v" + DemoUpdate.LatestForge], Pretend.Opened);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("ModUpdate", "Check the Mod Suite for updates")]
    [InlineData("AppUpdate", "Check Mod Forge for updates")]
    public void Each_update_line_can_be_checked_by_itself(string row, string name) {
        var (window, forge, view) = Open();
        var (updates, mods) = (forge.Shell.Updates, row == "ModUpdate");
        var button = Button(view, name);
        Assert.Equal("Check", button.Content);
        Assert.Same(button, view.Named<Border>(row).Seen<Button>().Single());
        forge.Hold();
        Hands.Click(window, button);
        Assert.False(button.IsEffectivelyEnabled);  // one check at a time
        Assert.False(view.Named<Button>("CheckUpdates").IsEffectivelyEnabled);
        forge.LetGo();
        var (asked, other) = mods ? (updates.ModLine, updates.AppLine) : (updates.AppLine, updates.ModLine);
        Assert.StartsWith("Update available: v", asked.Text);
        Assert.Equal(asked.ButtonText, button.Content);
        Assert.StartsWith("Installed: v", other.Text);
        Assert.DoesNotContain("Up to date", other.Text);  // nobody looked
        Assert.Equal("Check", other.ButtonText);
        window.Close();
    }

    // ---- launch with

    static void PickCustom(MainWindow window, ToolsView view) {
        view.Named<ComboBox>("Method").BringIntoView();
        view.Named<ComboBox>("Method").Focus(NavigationMethod.Directional);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(view.Named<ComboBox>("Method").IsDropDownOpen);
        for (int i = 1; i < view.Named<ComboBox>("Method").ItemCount; i++) Hands.Press(window, PhysicalKey.ArrowDown);  // the last one; Windows has one more before it
        Hands.Press(window, PhysicalKey.Enter);
        Assert.False(view.Named<ComboBox>("Method").IsDropDownOpen);
    }

    [AvaloniaFact]
    public void Another_way_to_launch_is_chosen_with_keys_and_shows_its_fields_and_what_is_missing() {
        var (window, forge, view) = Open();
        var launch = forge.Shell.Tools.Launch;
        Assert.True(view.Shows(launch.Text));
        Assert.False(view.Named<TextBox>("CustomPath").IsEffectivelyVisible);
        view.Named<ComboBox>("Method").Focus(NavigationMethod.Directional);
        Hands.Press(window, PhysicalKey.Enter);
        Hands.Press(window, PhysicalKey.ArrowDown);
        Hands.Press(window, PhysicalKey.Escape);  // B leaves the list as it was
        Assert.Equal(LaunchMethod.Steam, launch.Selected.Method);
        Assert.True(view.Named<ComboBox>("Method").IsKeyboardFocusWithin);
        PickCustom(window, view);
        Assert.Equal(LaunchMethod.Custom, launch.Selected.Method);
        Assert.Equal(LaunchMethod.Custom, Saved(forge).Method);
        Assert.Equal("Launch Nioh 3 now starts the game with Custom program.", forge.Screens.Message);
        Assert.True(view.Named<TextBox>("CustomPath").IsEffectivelyVisible);
        Assert.Equal(Tone.Warn, launch.Tone);
        Assert.Equal(Look.Find<Avalonia.Media.IBrush>("warnTag"), view.Named<TextBlock>("Plan").Foreground);
        Assert.True(view.Shows(launch.Text) && view.Shows(launch.Hint));
        window.Close();
    }

    [AvaloniaFact(Skip = "Only on Linux: there variables may stand before the arguments.", SkipUnless = nameof(ProgramTests.OnLinux), SkipType = typeof(ProgramTests))]
    public void The_variables_a_program_finds_are_shown() {
        var (window, forge, view) = Open();
        PickCustom(window, view);
        forge.Shell.Tools.Launch.CustomPath = "sh";
        forge.Shell.Tools.Launch.CustomArgs = "MANGOHUD=1 start-nioh";
        Setup.Settle();
        Assert.Equal("Launch Nioh 3 starts sh start-nioh\nIt sets MANGOHUD=1 WINEDLLOVERRIDES=dinput8=n,b", view.Named<TextBlock>("Plan").Text);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("tab")]
    [InlineData("arrow")]
    [InlineData("enter")]
    [InlineData("page")]
    [InlineData("window")]
    [InlineData("escape")]
    public void A_field_is_saved_when_the_player_is_done_with_it_and_not_before(string how) {
        var (window, forge, view) = Open();
        PickCustom(window, view);
        forge.Shell.Tools.Launch.CustomPath = "my-launcher";  // on Linux the core keeps the arguments only behind a program
        Setup.Settle();
        var box = view.Named<ValueBox>("CustomArgs");
        box.BringIntoView();
        box.Focus();
        window.KeyTextInput("--game nioh");
        Setup.Settle();
        Assert.True(string.IsNullOrEmpty(Saved(forge).CustomArgs), "not per key");
        forge.KeepsGame = true;
        switch (how) {
            case "tab": Hands.Press(window, PhysicalKey.Tab); break;
            case "arrow": Hands.Press(window, PhysicalKey.ArrowDown); break;
            case "enter": Hands.Press(window, PhysicalKey.Enter); Assert.True(box.IsFocused); break;
            case "page": forge.Shell.Go(ForgeLink.Folders); Setup.Settle(); break;
            case "window": window.Close(); break;
            case "escape": Hands.Press(window, PhysicalKey.Escape); Assert.True(string.IsNullOrEmpty(box.Text)); break;
        }
        Assert.Equal(how == "escape" ? "" : "--game nioh", Saved(forge).CustomArgs ?? "");
        Assert.Equal(how == "escape" ? "" : "--game nioh", forge.Shell.Tools.Launch.CustomArgs);
        if (how != "window") window.Close();
        forge.Game.Dispose();
    }

    [AvaloniaFact]
    public void The_program_and_its_folder_are_picked_in_the_dialog() {
        var (window, forge, view) = Open();
        PickCustom(window, view);
        string launcher = OperatingSystem.IsWindows() ? "my-launcher.exe" : "my-launcher", before = Directory.GetCurrentDirectory();  // Windows starts only what ends like a program
        File.WriteAllText(Path.Combine(forge.Game.Outside, launcher), "made up");
        try {
            Directory.SetCurrentDirectory(forge.Game.Outside);  // the dialog starts here
            Hands.ClickFar(window, view.Named<Button>("PickProgram"));
            FileDialogTests.Shown(window);
            Hands.Press(window, PhysicalKey.Enter);  // the only file
            Setup.Settle();
            Assert.Equal(Path.Combine(forge.Game.Outside, launcher), Saved(forge).CustomPath);
            Assert.Equal(Saved(forge).CustomPath, view.Named<ValueBox>("CustomPath").Text);
            Hands.ClickFar(window, view.Named<Button>("PickFolder"));
            FileDialogTests.Close(window);  // closed without one: nothing changes
            Assert.True(string.IsNullOrEmpty(Saved(forge).CustomWorkDir));
        } finally { Directory.SetCurrentDirectory(before); }
        window.Close();
    }

    // ---- choices

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Every_choice_is_switched_shown_and_saved(bool tidy) {
        var (window, forge, view) = Open(tidy);
        bool Read(string id, ForgePrefs p) => id switch { "AutoFix" => p.AutoFixLoader, "Sound" => p.SoundEnabled, "LaunchWithGame" => p.LaunchWithGame, "AutoUpdate" => p.AutoUpdateOnStartup, "AskBeforeGame" => p.AsksBeforeGame, _ => ShareChoice.On(forge.Game.Folder) };
        ShellTests.WithReports(forge.Game.Folder);
        Assert.Equal(6, forge.Shell.Tools.Switches.Count);
        foreach (var it in forge.Shell.Tools.Switches) {
            Assert.True(view.Shows(it.Title) && view.Shows(it.Text));
            var button = Button(view, it.Title);
            foreach (bool on in new[] { !it.On, it.On }) {
                Hands.ClickFar(window, button);
                Assert.Equal(on, it.On);
                Assert.Equal(on, button.Classes.Contains("on"));
                Assert.Equal(on, Read(it.Id, ForgePrefs.Load(forge.Game.Settings)));
                if (it.Id == "LaunchWithGame") Assert.Equal(on, LaunchGuard.ReadGameLaunchSetting(forge.Game.Folder, !on));
            }
        }
        window.Close();
    }

    [AvaloniaFact]
    public async Task The_steam_option_is_copied() {
        var (window, forge, view) = Open();
        Hands.ClickFar(window, view.Named<Button>("CopyOption"));
        Assert.StartsWith("Copied Steam Launch Option!", forge.Screens.Message);
        Assert.EndsWith(" --launch-game -- %command%", await window.Clipboard!.TryGetTextAsync());
        window.Close();
    }

    // ---- profiles

    static bool On(Desk forge, string file) => new Library(forge.Game.Folder).Read().First(m => m.Name.Contains(file)).Enabled;

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_profile_is_saved_applied_exported_deleted_and_imported(bool tidy) {
        var (window, forge, view) = Open(tidy);
        Assert.All(forge.Shell.Tools.Profiles, p => Assert.True(view.Shows(p.Name)));
        view.Named<TextBox>("NewProfile").BringIntoView();
        view.Named<TextBox>("NewProfile").Focus();
        window.KeyTextInput("Boss runs");
        Hands.ClickFar(window, view.Named<Button>("SaveProfile"));
        Assert.Equal("Saved custom profile \"Boss runs\".", forge.Screens.Message);
        Assert.True(string.IsNullOrEmpty(view.Named<TextBox>("NewProfile").Text));
        Assert.Equal("Custom", Profile(forge, "Boss runs").Badge);

        bool was = On(forge, "BossReplay");
        forge.OpenAll();
        forge.Row("Boss Replay").Toggle();
        Setup.Settle();
        Assert.NotEqual(was, On(forge, "BossReplay"));
        Hands.ClickFar(window, Button(view, "Apply Boss runs"));
        SavesPageTests.Answer(window, "No");  // what is on now is in no profile
        Assert.NotEqual(was, On(forge, "BossReplay"));
        Hands.ClickFar(window, Button(view, "Apply Boss runs"));
        SavesPageTests.Answer(window, "Yes");
        Assert.Equal(was, On(forge, "BossReplay"));

        string file = Path.Combine(forge.Game.Outside, "boss.json");
        Hands.ClickFar(window, Button(view, "Export Boss runs"));
        FileDialogTests.Close(window);
        Assert.False(File.Exists(file));
        Hands.ClickFar(window, Button(view, "Export Boss runs"));
        FileDialogTests.SaveAs(window, file);
        Assert.Contains("Boss runs", File.ReadAllText(file));

        Hands.ClickFar(window, Button(view, "Delete Boss runs"));
        SavesPageTests.Answer(window, "No");
        Assert.True(view.Shows("Boss runs"));
        Hands.ClickFar(window, Button(view, "Delete Boss runs"));
        SavesPageTests.Answer(window, "Yes");
        Assert.DoesNotContain(forge.Shell.Tools.Profiles, p => p.Name == "Boss runs");
        Assert.False(view.Shows("Boss runs"));

        string before = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(forge.Game.Outside);
            Hands.ClickFar(window, view.Named<Button>("ImportProfile"));
            FileDialogTests.Shown(window);
            Hands.Press(window, PhysicalKey.Enter);
        } finally { Directory.SetCurrentDirectory(before); }
        Assert.StartsWith("Imported custom profile", forge.Screens.Message);
        Assert.Contains(forge.Shell.Tools.Profiles, p => p.Name.StartsWith("Boss runs"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_preset_is_edited_deleted_and_brought_back(bool tidy) {
        var (window, forge, view) = Open(tidy);
        var preset = forge.Shell.Tools.Profiles[0];
        var other = forge.Shell.Tools.Profiles[1];
        string name = preset.Name;
        Assert.False(view.Named<Button>("RestoreProfiles").IsEffectivelyVisible);
        Hands.ClickFar(window, Button(view, "Edit " + other.Name));
        Hands.ClickFar(window, Button(view, "Edit " + name));
        Assert.True(preset.Editing && !other.Editing);  // only one form is open
        var form = view.Seen<StackPanel>().Single(p => p.Name == "Form");
        Assert.True(form.Named<TextBox>("EditName").IsFocused);
        Assert.Equal((preset.Name, preset.Text), (form.Named<TextBox>("EditName").Text, form.Named<TextBox>("EditText").Text));
        form.Named<TextBox>("EditName").SelectAll();
        window.KeyTextInput("My preset");
        form.Named<TextBox>("EditText").Focus();
        form.Named<TextBox>("EditText").SelectAll();
        window.KeyTextInput("made up");
        Hands.ClickFar(window, form.Named<CheckBox>("Overwrite"));
        Hands.ClickFar(window, form.Named<Button>("SaveEdit"));
        Assert.Equal("Saved profile \"My preset\" with current mods & settings.", forge.Screens.Message);
        var edited = Profile(forge, "My preset");
        Assert.Equal(("made up", "Edited"), (edited.Text, edited.Badge));
        Assert.False(edited.Editing);
        Hands.ClickFar(window, Button(view, "Delete " + other.Name));
        Assert.DoesNotContain(forge.Shell.Tools.Profiles, p => p.Name == other.Name);
        Hands.ClickFar(window, view.Named<Button>("RestoreProfiles"));
        Assert.Contains(forge.Shell.Tools.Profiles, p => p.Name == name && p.Badge == "Preset");
        Assert.Contains(forge.Shell.Tools.Profiles, p => p.Name == other.Name);
        Assert.False(view.Named<Button>("RestoreProfiles").IsEffectivelyVisible);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void A_player_with_only_a_pad_makes_edits_and_deletes_a_profile(double width, double height) {
        var (window, forge, view) = Open(width: width, height: height);
        string? Here() => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) ?? c.Name : null;
        void Until(string there, PhysicalKey key) { for (int i = 0; i < 60 && Here() != there; i++) Hands.Press(window, key); Assert.Equal(there, Here()); }
        view.Named<Button>("CheckUpdates").Focus(NavigationMethod.Directional);
        Until("Name of the new profile", PhysicalKey.Tab);  // the bumper
        window.KeyTextInput("Pad");
        Until("SaveProfile", PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.NotNull(Profile(forge, "Pad"));
        Assert.Equal("SaveProfile", Here());
        Until("Edit Pad", PhysicalKey.Tab);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Name of the profile", Here());
        Hands.Press(window, PhysicalKey.Escape);  // B closes the form, and nothing else
        Assert.False(Profile(forge, "Pad").Editing);
        Assert.Equal("Edit Pad", Here());
        Hands.Press(window, PhysicalKey.Enter);
        window.KeyTextInput("My ");
        Until("Description of the profile", PhysicalKey.ArrowDown);
        window.KeyTextInput("text");
        Until("CancelEdit", PhysicalKey.ArrowDown);
        Until("SaveEdit", PhysicalKey.ArrowLeft);
        Hands.Press(window, PhysicalKey.Enter);
        var edited = forge.Shell.Tools.Profiles.Single(p => p.Text.Contains("text") && p.Badge == "Custom");
        Assert.Equal("Edit " + edited.Name, Here());
        Until("Delete " + edited.Name, PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        Hands.Press(window, PhysicalKey.Escape);  // B answers no
        Assert.Contains(forge.Shell.Tools.Profiles, p => p.Name == edited.Name);
        Assert.Equal("Delete " + edited.Name, Here());
        Hands.Press(window, PhysicalKey.Enter);
        Until("Yes", PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.DoesNotContain(forge.Shell.Tools.Profiles, p => p.Name == edited.Name);
        Assert.StartsWith("Delete ", Here());  // the row beside it
        window.Close();
    }

    // ---- health and support

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_health_check_is_shown_and_done_again(bool tidy) {
        var (window, forge, view) = Open(tidy);
        var tools = forge.Shell.Tools;
        Assert.StartsWith("Patch: ", tools.HealthText);
        Assert.True(view.Shows(tools.HealthText));
        Assert.NotEmpty(tools.Health);
        var rows = view.Named<ItemsControl>("Health");
        Assert.All(tools.Health, h => Assert.True(rows.Shows(h.Title) && rows.Shows(h.Text)));
        Assert.Equal(tools.Health.Count(h => h.Badge != null), rows.Seen<Border>().Count(b => b.Classes.Contains("pill")));
        var button = view.Named<Button>("CheckHealth");
        button.BringIntoView();
        button.Focus(NavigationMethod.Directional);
        forge.Hold();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.False(button.IsEffectivelyEnabled);
        Assert.Equal("Health check refreshed.", forge.Screens.Message);
        forge.LetGo();
        Assert.True(button.IsFocused);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_support_zip_is_made_of_the_made_up_game(bool tidy) {
        var (window, forge, view) = Open(tidy);
        Pretend.Opened.Clear();
        forge.Hold();
        Hands.ClickFar(window, view.Named<Button>("SupportZip"));
        Assert.False(view.Named<Button>("SupportZip").IsEffectivelyEnabled);
        forge.LetGo();
        string zip = Assert.Single(Directory.GetFiles(forge.Game.Folder, "Nioh3-Support-*.zip", SearchOption.AllDirectories));
        Assert.Contains(zip, Pretend.Opened);
        using (var packed = ZipFile.OpenRead(zip)) Assert.NotEmpty(packed.Entries);
        Assert.True(view.Named<Button>("SupportZip").IsEffectivelyEnabled);
        window.Close();
    }

    /// <summary>The program that is watched is this test itself, its seconds take no time, and the report cannot leave this PC.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_freeze_capture_watches_for_30_seconds_and_says_how_it_went(bool leaves) {
        var (window, forge, view) = Open();
        Assert.False(ForgeNet.Allowed(new Uri(ReportSender.DefaultBase)));
        Hands.ClickFar(window, view.Named<Button>("Capture"));
        Assert.Contains("auto-uploads a diagnostic report", string.Join("\n", window.Dialogs.Seen<TextBlock>().Select(t => t.Text)));
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(view.Named<Button>("Capture").IsFocused);
        Assert.True(view.Named<Button>("Capture").IsEffectivelyEnabled);

        int seconds = 0;
        var said = new List<string>();
        forge.Screens.Said += () => said.Add(forge.Screens.Message ?? "");
        forge.Shell.Tools.CaptureSecond = () => {
            seconds++;
            Setup.Settle();
            if (leaves && seconds == 12) { forge.Shell.Go(ForgeLink.Saves); Setup.Settle(); }
            if (forge.Shell.Page == ForgeLink.Tools) Assert.False(view.Named<Button>("Capture").IsEffectivelyEnabled);
        };
        ShellTests.WithGame([Environment.ProcessId], () => {
            forge.Hold();
            Hands.Click(window, view.Named<Button>("Capture"));
            window.KeyTextInput("black screen");
            Hands.Press(window, PhysicalKey.Enter);
            Assert.Equal("Capturing (30s)...", view.Named<Button>("Capture").Content);
            Assert.StartsWith("Emergency Capture started", forge.Screens.Message);
            forge.LetGo();
        });
        Assert.Equal(30, seconds);
        Assert.Equal(new[] { 1, 5, 10, 15, 20, 25, 30 }.Select(s => "Emergency Capture: monitoring Nioh3.exe (" + s + "/30s)..."), said.Where(t => t.Contains("monitoring Nioh3.exe")));
        Assert.StartsWith("Upload failed (", forge.Screens.Message);  // the block of the tests
        string file = forge.Screens.Message!.Split("report saved: ")[1];
        string report = File.ReadAllText(Assert.Single(Directory.GetFiles(forge.Game.Folder, file, SearchOption.AllDirectories)));
        Assert.Contains("still running at t=30s", report);
        Assert.True(window.Shows(forge.Screens.Message), "said on whatever page is open");
        Assert.Equal(leaves ? ForgeLink.Saves : ForgeLink.Tools, forge.Shell.Page);
        forge.Shell.Go(ForgeLink.Tools);
        Setup.Settle();
        Assert.Equal("Freeze capture (30s)", view.Named<Button>("Capture").Content);
        Assert.True(view.Named<Button>("Capture").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void The_freeze_capture_says_when_the_game_does_not_start() {
        var (window, forge, view) = Open();
        int seconds = 0;
        forge.Shell.Tools.CaptureSecond = () => seconds++;
        ShellTests.WithGame([], () => {
            Hands.ClickFar(window, view.Named<Button>("Capture"));
            Hands.Press(window, PhysicalKey.Enter);
        });
        Assert.Equal(45, seconds);
        string file = forge.Screens.Message!.Split("report saved: ")[1];
        Assert.Contains("did not start within 45s", File.ReadAllText(Assert.Single(Directory.GetFiles(forge.Game.Folder, file, SearchOption.AllDirectories))));
        Assert.True(view.Named<Button>("Capture").IsEffectivelyEnabled);
        window.Close();
    }

    [AvaloniaFact]
    public void Report_issue_opens_the_form() {
        var (window, _, view) = Open();
        Hands.ClickFar(window, view.Named<Button>("Report"));
        Assert.Single(window.Dialogs.Seen<ReportCard>());
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(window.Dialogs.IsOpen);
        Assert.True(view.Named<Button>("Report").IsFocused);
        window.Close();
    }

    [AvaloniaFact]
    public void Without_a_game_folder_the_page_says_what_is_missing_and_fills_when_one_is_opened() {
        var (window, forge, view) = Open(open: false);
        Assert.True(view.Named<Border>("NoGame").IsEffectivelyVisible);
        Assert.True(view.Shows(forge.Shell.Tools.HealthText));
        foreach (string off in new[] { "SaveProfile", "ImportProfile", "CheckHealth", "Capture", "SupportZip", "Report" }) Assert.False(view.Named<Button>(off).IsEffectivelyEnabled, off);
        Assert.All(forge.Shell.Tools.Profiles, p => Assert.True(view.Shows(p.Name) && !Button(view, "Apply " + p.Name).IsEffectivelyEnabled && Button(view, "Export " + p.Name).IsEffectivelyEnabled));
        Hands.Click(window, view.Named<Button>("ChooseGame"));
        FileDialogTests.Close(window);
        forge.Session.Open(forge.Game.Folder, false);
        Setup.Settle();
        Assert.False(view.Named<Border>("NoGame").IsEffectivelyVisible);
        Assert.True(view.Named<Button>("SaveProfile").IsEffectivelyEnabled);
        Assert.NotEmpty(forge.Shell.Tools.Health);
        window.Close();
    }
}
