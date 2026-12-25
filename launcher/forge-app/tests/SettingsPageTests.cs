using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The Settings page on the real core: what a click does to the screen and to the settings files of the made-up mods.</summary>
public class SettingsPageTests {
    internal const string Pacing = "Manifest:FramePacingDemo", Camera = "Manifest:FreeCamera", Travel = "ThirdParty:QuickTravel.ini", Charts = "Charts:QuickTravel", Patches = "Nioh3EngineFix:Patches";

    internal static (MainWindow Window, Desk Forge, LongList List) Open(string? id = Pacing, double width = 1280, bool tidy = false) {
        var (window, forge) = Setup.Open(width, tidy: tidy);
        forge.Shell.Go(ForgeLink.Settings);
        if (id != null) forge.Settings.Select(id);
        Setup.Settle();
        return (window, forge, window.Named<Views.SettingsPage>("SettingsView").Named<LongList>("List"));
    }

    /// <summary>All settings of the largest page. New ones may join it; it only has to stay far longer than the screen.</summary>
    internal static (MainWindow Window, Desk Forge, LongList List) OpenLargest() {
        var (window, forge, list) = Open(Patches);
        forge.Settings.SetAdvanced(true);
        Setup.Settle();
        Assert.True(Rows(forge).Count >= 122);
        return (window, forge, list);
    }

    internal static T In<T>(LongList list, object row, string? name = null) where T : Control =>
        list.ContainerFromItem(row)!.Seen<T>().First(c => name == null || AutomationProperties.GetName(c) == name || (c as ContentControl)?.Content as string == name);

    internal static List<SettingRow> Rows(Desk forge) => [.. forge.Settings.Groups.SelectMany(g => g.Rows)];
    internal static SettingRow Setting(Desk forge, string name) => Rows(forge).First(s => s.Name == name);
    /// <summary>Everything that is in the settings files.</summary>
    internal static string Files(Desk forge) => string.Join("\n", Directory.EnumerateFiles(forge.Game.Folder, "*.ini", SearchOption.AllDirectories).Order().Select(File.ReadAllText));
    static string PacingFile(Desk forge) => File.ReadAllText(forge.Game.At(Path.Combine("Mods", "FramePacingDemo", "FramePacingDemo.ini")));
    static string TravelFile(Desk forge) => File.ReadAllText(Path.Combine(forge.Game.Folder, "QuickTravel.ini"));
    static string? Here(Window window) => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) : null;
    static int Made(LongList list) => list.GetRealizedContainers().Count();
    static Button Nav(Window window, string name) {
        var button = window.Named<ItemsControl>("PageNav").Seen<Button>().First(b => AutomationProperties.GetName(b) == name);
        button.BringIntoView();
        Setup.Settle();
        return button;
    }
    static Button Section(Window window, string name) => window.Named<Tabs>("Sections").Seen<Button>().First(b => (string?)b.Content == name);

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Every_kind_has_its_control_and_changes_the_file(bool tidy) {
        var (window, forge, list) = Open(tidy: tidy);
        var toggle = Setting(forge, "Even frames");
        var switchButton = In<Button>(list, toggle, "Even frames");
        Hands.Click(window, switchButton);
        Assert.False(toggle.On);
        Assert.Contains("EvenFrames=0", PacingFile(forge));
        Assert.DoesNotContain("on", switchButton.Classes);
        Assert.True(In<Button>(list, toggle, "Reset").IsVisible);
        Assert.StartsWith("Even frames = Off", window.Named<Border>("Toast").Seen<TextBlock>().Single().Text);

        var choice = Setting(forge, "Waiting style");
        In<ComboBox>(list, choice).SelectedIndex = 0;
        Setup.Settle();
        Assert.Equal("Save power", choice.Values[choice.Selected]);
        Assert.Equal(0, In<ComboBox>(list, choice).SelectedIndex);
        Assert.Contains("Waiting=0", PacingFile(forge));

        var number = Setting(forge, "Highest frame rate");
        Hands.Click(window, In<Button>(list, number, "+"));
        Assert.Contains("MaxFps=125", PacingFile(forge));
        Hands.Click(window, In<Button>(list, number, "−"));
        Hands.Click(window, In<Button>(list, number, "−"));
        Assert.Contains("MaxFps=115", PacingFile(forge));
        Assert.Equal("115", In<ValueBox>(list, number).Text);
        Assert.Equal(115, In<ValueSlider>(list, number).Value);

        forge.Settings.Select(Travel);
        Setup.Settle();
        var color = Setting(forge, "Marker Color");
        In<ValueBox>(list, color).Focus();
        In<ValueBox>(list, color).SelectAll();
        window.KeyTextInput("CD7F32");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Contains("MarkerColor=CD7F32", TravelFile(forge));
        window.Close();
    }

    [AvaloniaFact]
    public void A_setting_that_is_only_shown_says_where_it_is_changed() {
        var (window, forge, list) = Open("Nioh3EngineFix:Menu");
        forge.Settings.SetAdvanced(true);
        forge.Settings.PickSection("Menu");
        var row = Rows(forge).First(r => r.Kind == SettingKind.Manual);
        list.Reveal(row);
        Setup.Settle();
        var line = list.ContainerFromItem(row)!;
        Assert.Empty(line.Seen<Button>());
        Assert.Empty(line.Seen<ValueBox>());
        Assert.True(line.Shows(row.Text));
        Assert.StartsWith("Mod Forge only shows this one. Change it in ", row.WhyNot);
        Assert.True(line.Shows(row.WhyNot));
        window.Close();
    }

    [AvaloniaFact]
    public void The_slider_shows_the_value_while_it_moves_and_saves_when_it_is_let_go() {
        var (window, forge, list) = Open();
        var number = Setting(forge, "Highest frame rate");
        var slider = In<ValueSlider>(list, number);
        var from = Hands.Middle(window, slider);
        var before = slider.TranslatePoint(new Point(2, slider.Bounds.Height / 2), window)!.Value;
        window.MouseMove(from);
        window.MouseDown(slider.TranslatePoint(new Point(7 + (slider.Bounds.Width - 14) * 90 / 210, slider.Bounds.Height / 2), window)!.Value, MouseButton.Left);
        window.MouseMove(from);
        window.MouseMove(before);
        Setup.Settle();
        Assert.Equal("30", In<ValueBox>(list, number).Text);
        Assert.Contains("MaxFps=120", PacingFile(forge));
        window.MouseUp(before, MouseButton.Left);
        Setup.Settle();
        Assert.Contains("MaxFps=30", PacingFile(forge));
        Assert.Equal("30", In<ValueBox>(list, number).Text);
        Hands.Click(window, slider);
        Assert.InRange(number.Number, 125, 145);
        window.Close();
    }

    [AvaloniaFact]
    public void A_wrong_text_says_why_and_changes_nothing() {
        var (window, forge, list) = Open();
        var number = Setting(forge, "Highest frame rate");
        var box = In<ValueBox>(list, number);
        box.Focus();
        box.SelectAll();
        window.KeyTextInput("fast");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Contains("MaxFps=120", PacingFile(forge));
        Assert.Equal("120", box.Text);  // the core's way: the box goes back, the reason names what was typed
        Assert.Contains("wrong", box.Classes);
        Assert.True(window.Shows("\"fast\" is not a number. It goes from 30 to 240."));
        Assert.True(box.IsFocused);

        window.KeyTextInput("999");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("240", box.Text);  // as near as it can go
        Assert.Contains("MaxFps=240", PacingFile(forge));
        Assert.DoesNotContain("wrong", box.Classes);

        box.SelectAll();
        window.KeyTextInput("61");
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("240", box.Text);
        Assert.Contains("MaxFps=240", PacingFile(forge));
        window.Close();
    }

    [AvaloniaFact]
    public void A_text_that_is_being_typed_is_saved_when_another_page_opens() {
        var (window, forge, list) = Open(Travel);
        In<ValueBox>(list, Setting(forge, "Marker Color")).Focus();
        window.KeyTextInput("A");
        Hands.Click(window, Nav(window, "Free Camera"));
        Assert.Contains("MarkerColor=A", TravelFile(forge));
        Assert.Equal("Free Camera", forge.Settings.Title);
        forge.Settings.Select(Travel);
        Setup.Settle();
        In<ValueBox>(list, Setting(forge, "Marker Color")).Focus();
        window.KeyTextInput("B");
        forge.Settings.Select(Camera);
        Setup.Settle();
        Assert.Contains("B", TravelFile(forge).Split("MarkerColor=")[1].Split("\r\n")[0]);
        In<Button>(list, Rows(forge)[0]).Focus();
        forge.Settings.Select(Travel);
        Setup.Settle();
        In<ValueBox>(list, Setting(forge, "Marker Color")).Focus();
        window.KeyTextInput("C");
        forge.Shell.Go(ForgeLink.Mods);
        Setup.Settle();
        Assert.Contains("C", TravelFile(forge).Split("MarkerColor=")[1].Split("\r\n")[0]);
        window.Close();
    }

    [AvaloniaFact]
    public void One_setting_and_the_whole_page_go_back_to_the_default_and_the_keyboard_stays_in_the_row() {
        var (window, forge, list) = Open();
        var number = Setting(forge, "Highest frame rate");
        var reset = In<Button>(list, number, "Reset");
        Assert.Equal("Reset Highest frame rate to default (60)", ToolTip.GetTip(reset));
        reset.Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Contains("MaxFps=60", PacingFile(forge));
        Assert.False(reset.IsVisible);
        Assert.Equal("Highest frame rate", Here(window));
        Assert.Contains(Rows(forge), r => r.CanReset);
        Assert.False(window.Named<Button>("ResetPage").IsEffectivelyVisible);  // no sections: one button does it all
        Assert.Equal("Reset page", window.Named<Button>("Reset").Content);
        Hands.Click(window, window.Named<Button>("Reset"));
        Assert.True(window.Shows("1 setting of Frame Pacing goes back to its default."));
        Answer(window, null);
        Assert.Contains("Sharp=0.75", PacingFile(forge));
        Hands.Click(window, window.Named<Button>("Reset"));
        Answer(window, "Reset 1 setting");
        Assert.DoesNotContain(Rows(forge), r => r.CanReset);
        Assert.Contains("Sharp=0.50", PacingFile(forge));
        window.Close();
    }

    /// <summary>Clicks this button of the question; null: the one that changes nothing.</summary>
    static void Answer(MainWindow window, string? yes) {
        Assert.True(window.Dialogs.IsVisible);
        if (yes == null) Hands.Press(window, PhysicalKey.Escape);
        else Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, yes)));
        Setup.Settle();
        Assert.False(window.Dialogs.IsVisible);
    }

    [AvaloniaFact]
    public void Reset_section_leaves_the_other_sections_alone_and_Reset_page_takes_them_all() {
        var (window, forge, list) = Open("Manifest:ComboRank");
        string Ini() => File.ReadAllText(forge.Game.At(Path.Combine("Mods", "ComboRank", "ComboRank.ini")));
        void Change(string section, int row, int to) { forge.Settings.PickSection(section); Rows(forge)[row].SetNumber(to); }
        Change("Sword", 0, 11);
        Change("Bow", 7, 88);
        Change("Axe", 0, 12);
        Change("Axe", 1, 23);
        Setup.Settle();
        var reset = window.Named<Button>("Reset");
        var page = window.Named<Button>("ResetPage");
        Assert.Equal("Reset section", reset.Content);
        Assert.StartsWith("Reset the settings of Axe", (string?)ToolTip.GetTip(reset));
        Assert.True(page.IsEffectivelyVisible);

        Hands.Click(window, reset);
        Assert.True(window.Shows("Reset section?"));
        Assert.True(window.Shows("2 settings of Axe (Combo Rank) go back to their defaults."));
        Answer(window, null);
        Assert.Contains("AxeRank1=12", Ini());
        Hands.Click(window, reset);
        Answer(window, "Reset 2 settings");
        Assert.Contains("AxeRank1=10\r\n", Ini());
        Assert.Contains("AxeRank2=20", Ini());
        Assert.Contains("SwordRank1=11", Ini());
        Assert.Contains("BowRank8=88", Ini());
        Assert.Equal("10", In<ValueBox>(list, Rows(forge)[0]).Text);

        Hands.Click(window, page);
        Assert.True(window.Shows("2 settings of Combo Rank go back to their defaults."));
        Answer(window, "Reset 2 settings");
        Assert.Contains("SwordRank1=10\r\n", Ini());
        Assert.Contains("BowRank8=80", Ini());
        Hands.Click(window, reset);  // nothing left to ask about
        Assert.False(window.Dialogs.IsVisible);
        Assert.Contains("already has its default values", forge.Screens.Message);

        forge.Settings.PickSection(forge.Settings.Sections[^1].Id);
        Setup.Settle();
        Assert.Equal("Reset page", reset.Content);
        Assert.False(page.IsEffectivelyVisible);
        window.Close();
    }

    [AvaloniaFact]
    public void Reset_says_when_it_also_takes_advanced_settings_that_are_not_on_screen() {
        var (window, forge, _) = Open(Patches);
        forge.Settings.SetAdvanced(true);
        var hidden = Rows(forge).First(r => r.IsAdvanced && r.Kind == SettingKind.Toggle && !r.CanReset);
        hidden.Toggle();
        forge.Settings.SetAdvanced(false);
        Setup.Settle();
        Hands.Click(window, window.Named<Button>("Reset"));
        var text = window.Dialogs.Seen<TextBlock>().Select(t => t.Text ?? "").First(t => t.Contains("advanced"));
        Assert.Contains("not on screen now", text);
        Answer(window, (string)window.Dialogs.Seen<Button>().First(b => (b.Content as string)?.StartsWith("Reset ") == true).Content!);
        forge.Settings.SetAdvanced(true);
        Assert.DoesNotContain(Rows(forge), r => r.CanReset);
        window.Close();
    }

    [AvaloniaFact]
    public void The_tag_says_live_and_next_launch_only_while_the_game_runs() {
        var (window, forge, list) = Open(Camera);
        List<string> Tags() => [.. list.ContainerFromItem(Rows(forge)[0])!.Seen<Border>().Where(b => b.Classes.Contains("pill")).Select(b => ((TextBlock)b.Child!).Text ?? "")];
        Assert.Empty(Tags());
        Isolation.WhileTheGameRuns(() => {
            forge.Settings.Refresh();
            Setup.Settle();
            Assert.Equal(["NEXT LAUNCH"], Tags());
        });
        forge.Settings.Select(Pacing);
        Setup.Settle();
        Assert.Equal(["LIVE"], Tags());
        window.Close();
    }

    [AvaloniaFact]
    public void A_link_leads_to_a_setting_far_down_on_another_page_and_lights_it() {
        var (window, forge, list) = OpenLargest();
        var target = Rows(forge)[100];
        forge.Settings.SetAdvanced(false);
        forge.Settings.Select(Pacing);
        forge.Settings.Search = "camera";
        forge.Shell.Go(ForgeLink.Mods);
        forge.Screens.Open(new ForgeLink { Page = ForgeLink.Settings, Target = Patches, Files = [target.Id] });
        Setup.Settle();
        Assert.True(window.Named<Views.SettingsPage>("SettingsView").IsEffectivelyVisible);
        Assert.Equal("", forge.Settings.Search);
        var row = list.ContainerFromItem(target)!;
        double top = row.TranslatePoint(default, list)!.Value.Y;
        Assert.InRange(top, 0, list.Bounds.Height - row.Bounds.Height);
        Assert.Same(target, (window.FocusManager!.GetFocusedElement() as Control)?.DataContext);
        Assert.True(row.Seen<Glow>().First().IsLit);
        Assert.Contains("on", Nav(window, forge.Settings.Nav.SelectMany(n => n.Pages).Single(n => n.Selected).Name).Classes);
        window.Close();
    }

    [AvaloniaFact]
    public void The_menu_and_the_details_of_a_mod_open_its_own_settings() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenAll();
        forge.Row("Boss Replay").Menu().Choose("Settings (12)");
        Assert.True(window.Named<Views.SettingsPage>("SettingsView").IsEffectivelyVisible);
        Assert.Equal("Boss Replay", forge.Settings.Title);
        forge.Shell.Go(ForgeLink.Mods);
        forge.Row("Free Camera").FlipDetails();
        Setup.Settle();
        window.Seen<Button>().First(b => (b.Content as string)?.StartsWith("Settings") == true && b.DataContext is ModDetails).RaiseEvent(new Avalonia.Interactivity.RoutedEventArgs(Button.ClickEvent));
        Setup.Settle();
        Assert.Equal("Free Camera", forge.Settings.Title);
        window.Close();
    }

    [AvaloniaFact]
    public void The_search_looks_on_every_page_and_escape_ends_it() {
        var (window, forge, list) = Open();
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        window.KeyTextInput("camera option 2");
        Setup.Settle();
        Assert.StartsWith("Installed Mods › Free Camera", Assert.Single(forge.Settings.Groups).Title);
        Assert.True(window.Shows(forge.Settings.Groups[0].Title));
        Assert.Equal(["Free Camera option 2"], Rows(forge).Select(r => r.Name));
        Assert.True(window.Shows("1 match"));
        Assert.False(window.Named<Button>("Reset").IsEnabled);
        Assert.Equal(["Free Camera"], forge.Settings.Nav.Select(n => n.Name));
        window.KeyTextInput("zzz");
        Setup.Settle();
        Assert.True(window.Shows("No settings match \"camera option 2zzz\". Try toggling Advanced: On or press Esc to clear."));
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("", forge.Settings.Search);
        Assert.Equal("Frame Pacing", forge.Settings.Title);  // the page that was open before the search
        Assert.Equal("Search settings", Here(window));
        window.Close();
    }

    [AvaloniaFact]
    public void Advanced_settings_and_their_keys_are_shown_on_request() {
        var (window, forge, _) = Open(Patches);
        int before = Rows(forge).Count;
        Assert.DoesNotContain(Rows(forge), r => r.IsAdvanced);
        Hands.Click(window, window.Named<Button>("Advanced"));
        Assert.Equal("Advanced: On", window.Named<Button>("Advanced").Content);
        Assert.True(Rows(forge).Count > before);
        Assert.Contains(Rows(forge), r => r.IsAdvanced);
        Setup.Settle();
        Assert.Contains(window.Seen<TextBlock>(), t => t.Text?.StartsWith("[Patches] ") == true);
        Assert.True(window.Shows("Advanced"));
        Hands.Click(window, window.Named<Button>("Advanced"));
        Assert.DoesNotContain(Rows(forge), r => r.IsAdvanced);
        window.Close();
    }

    [AvaloniaFact]
    public void Pages_open_under_their_mod() {
        var (window, forge, _) = Open();
        Hands.Click(window, Nav(window, "Training"));
        Assert.Equal("Training  ›  Practice", forge.Settings.Title);
        Assert.Contains("on", Nav(window, "Practice").Classes);
        Nav(window, "Summon").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal(["Summon Distance"], Rows(forge).Select(r => r.Name));
        Assert.Equal("Summon", Here(window));  // the list on the left stays as it is
        Hands.Click(window, Nav(window, "Training"));
        Assert.DoesNotContain(window.Named<ItemsControl>("PageNav").Seen<Button>(), b => AutomationProperties.GetName(b) == "Summon");
        window.Close();
    }

    [AvaloniaFact]
    public void Settings_of_a_mod_that_is_off_say_so_and_are_dim_also_in_a_search() {
        var (window, forge, list) = Open(null);
        forge.OpenAll();
        forge.Row("Free Camera").Toggle();
        forge.Settings.Select(Camera);
        Setup.Settle();
        bool Dim() => list.ContainerFromItem(Rows(forge)[0])!.Classes.Contains("dim");
        var note = window.Named<Views.SettingsPage>("SettingsView").Named<TextBlock>("Note");
        Assert.StartsWith("Free Camera is off, so these settings do nothing in game.", note.Text);
        Assert.True(note.IsEffectivelyVisible);
        Assert.True(Dim());
        forge.Settings.Search = "camera option";
        Setup.Settle();
        Assert.False(note.IsEffectivelyVisible);
        Assert.True(Dim());
        Assert.True(list.Shows(forge.Settings.Groups[0].OffNote));
        forge.Settings.Search = "";
        forge.Row("Free Camera").Toggle();
        Setup.Settle();
        Assert.False(note.IsEffectivelyVisible);
        Assert.False(Dim());
        window.Close();
    }

    [AvaloniaFact]
    public void A_number_of_a_mod_the_core_does_not_know_has_a_slider() {
        var (window, forge, list) = Open(Travel);
        var number = Setting(forge, "Map Scale");
        var slider = In<ValueSlider>(list, number);
        Assert.Equal(1.5, slider.Value);
        window.MouseDown(slider.TranslatePoint(new Point(slider.Bounds.Width - 20, slider.Bounds.Height / 2), window)!.Value, MouseButton.Left);
        window.MouseUp(slider.TranslatePoint(new Point(slider.Bounds.Width - 20, slider.Bounds.Height / 2), window)!.Value, MouseButton.Left);
        Setup.Settle();
        Assert.True(number.Number > 1.5);
        Assert.Equal(number.Number, slider.Value);
        Assert.Contains("MapScale=" + number.Text, TravelFile(forge));
        window.Close();
    }

    [AvaloniaFact]
    public void A_number_nobody_describes_takes_what_is_typed_and_its_slider_stretches() {
        var (window, forge, list) = Open(Travel);
        var number = Setting(forge, "Map Scale");
        string before = TravelFile(forge);
        double max = number.Max;
        foreach (string text in new[] { "75", "-20.125" }) {
            Type(number, text);
            Assert.Equal(before.Replace("MapScale=1.5", "MapScale=" + text), TravelFile(forge));
            Assert.Equal((text, number.Number), (In<ValueBox>(list, number).Text, In<ValueSlider>(list, number).Value));
        }
        Assert.True(max < 75 && In<ValueSlider>(list, number).Maximum >= 75 && In<ValueSlider>(list, number).Minimum <= -20.125);
        Type(number, "auto");  // no number: a text from now on, and the keyboard stays in its box
        Assert.Equal(before.Replace("MapScale=1.5", "MapScale=auto"), TravelFile(forge));
        Assert.Equal(SettingKind.Text, number.Kind);
        Assert.Equal("auto", In<ValueBox>(list, number).Text);
        Assert.True(In<ValueBox>(list, number).IsFocused);
        Type(number, "1.5");
        Assert.Equal(before, TravelFile(forge));
        Assert.Equal(1.5, In<ValueSlider>(list, number).Value);

        forge.Settings.Select(Pacing);  // open other pages, change something there, come back
        Setup.Settle();
        Type(Setting(forge, "Highest frame rate"), "90");
        Assert.Equal(before, TravelFile(forge));
        window.Close();

        void Type(SettingRow row, string text) {
            In<ValueBox>(list, row).Focus();
            In<ValueBox>(list, row).SelectAll();
            window.KeyTextInput(text);
            Hands.Press(window, PhysicalKey.Enter);
        }
    }

    /// <summary>1,5 is saved as 1.5 and the box says so at once, with Enter and when the player goes on to another box. A number set to 1 is
    /// still a box with a slider when the files are read again, and a switch is still a switch.</summary>
    [AvaloniaFact]
    public void The_box_shows_what_was_saved_and_a_number_set_to_1_stays_a_number() {
        var (window, forge, list) = Open(null);
        string path = Path.Combine(forge.Game.Folder, "QuickTravel.ini");
        File.WriteAllText(path, TravelFile(forge) + "Speed=2\r\n");  // unlike "Map Scale", nothing in its name says that it is a number
        forge.Settings.Refresh();
        forge.Settings.Select(Travel);
        Setup.Settle();
        SettingRow Speed() => Setting(forge, "Speed");
        void Write(string text) {
            In<ValueBox>(list, Speed()).Focus();
            In<ValueBox>(list, Speed()).SelectAll();
            window.KeyTextInput(text);
        }
        Write("2,5");
        Assert.Equal("2,5", In<ValueBox>(list, Speed()).Text);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("2.5", In<ValueBox>(list, Speed()).Text);
        Assert.Contains("\nSpeed=2.5\r\n", TravelFile(forge));
        Write("1,5");
        In<ValueBox>(list, Setting(forge, "Marker Color")).Focus();
        Setup.Settle();
        Assert.Equal("1.5", In<ValueBox>(list, Speed()).Text);
        Assert.Equal(1.5, In<ValueSlider>(list, Speed()).Value);
        Assert.Contains("\nSpeed=1.5\r\n", TravelFile(forge));

        Write("1");
        Hands.Press(window, PhysicalKey.Enter);
        Hands.Click(window, In<Button>(list, Setting(forge, "Show Rivers"), "Show Rivers"));
        forge.Settings.Refresh();
        Setup.Settle();
        Assert.Contains("\nSpeed=1\r\n", TravelFile(forge));
        Assert.Contains("ShowRivers=false", TravelFile(forge));
        Assert.Equal(SettingKind.Toggle, Setting(forge, "Show Rivers").Kind);
        Assert.Equal(SettingKind.Number, Speed().Kind);
        Assert.Equal(("1", 1.0), (In<ValueBox>(list, Speed()).Text, In<ValueSlider>(list, Speed()).Value));
        Write("2");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Contains("\nSpeed=2\r\n", TravelFile(forge));
        window.Close();
    }

    /// <summary>Comments, order, unknown lines and the player's own spacing stay; only the value is another one.</summary>
    [AvaloniaFact]
    public void Only_the_value_changes_in_the_file_of_another_mod() {
        var (window, forge, list) = Open(null);
        string path = Path.Combine(forge.Game.Folder, "QuickTravel.ini");
        string text = "; made by somebody\r\n\r\n[Map]\r\n# the color: RRGGBB\r\nMarkerColor = 84DFB0   ; green\r\nthis line is no setting\r\nShowRivers=true\r\n\r\n[Other]\r\nWords = yes, NO & maybe\r\nMapScale=1.5\r\n";
        File.WriteAllText(path, text);
        forge.Settings.Refresh();
        forge.Settings.Select(Travel);
        Setup.Settle();
        Hands.Click(window, In<Button>(list, Setting(forge, "Show Rivers"), "Show Rivers"));
        Assert.Equal(text.Replace("ShowRivers=true", "ShowRivers=false"), File.ReadAllText(path));
        Setting(forge, "Marker Color").SetText("CD7F32");
        Assert.Equal(text.Replace("ShowRivers=true", "ShowRivers=false").Replace("84DFB0", "CD7F32"), File.ReadAllText(path));
        Assert.DoesNotContain(Directory.EnumerateFiles(forge.Game.Folder), f => Path.GetFileName(f) != "QuickTravel.ini" && Path.GetFileName(f).StartsWith("QuickTravel.ini"));
        window.Close();
    }

    /// <summary>The page is open and another program writes: what it wrote stays when the player then changes something else.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_change_of_another_program_stays_when_the_player_changes_something_else(bool tidy) {
        var (window, forge, list) = Open(tidy: tidy);
        string path = forge.Game.At(Path.Combine("Mods", "FramePacingDemo", "FramePacingDemo.ini"));
        File.WriteAllText(path, PacingFile(forge).Replace("MaxFps=120", "MaxFps=75").Replace("[Log]", "[Log]\r\nByTheGame=7"));
        Hands.Click(window, In<Button>(list, Setting(forge, "Even frames"), "Even frames"));
        Assert.Contains("EvenFrames=0", PacingFile(forge));
        Assert.Contains("MaxFps=75", PacingFile(forge));
        Assert.Contains("ByTheGame=7", PacingFile(forge));
        window.Close();
    }

    [AvaloniaFact]
    public void Settings_of_a_mod_that_needs_one_that_is_off_name_it() {
        var (window, forge, list) = Open(null);
        string manifest = forge.Game.At(Path.Combine("Mods", "FreeCamera", "manifest.ini"));
        File.WriteAllText(manifest, File.ReadAllText(manifest).Replace("[Mod]", "[Mod]\r\nRequires=WeatherPicker"));
        forge.Shell.Go(ForgeLink.Mods);
        forge.Mods.Refresh();
        forge.Settings.Refresh();
        forge.Shell.Go(ForgeLink.Settings);
        forge.Settings.Select(Camera);
        Setup.Settle();
        var note = window.Named<Views.SettingsPage>("SettingsView").Named<TextBlock>("Note");
        Assert.StartsWith("Free Camera needs Weather Picker, which is off, so these settings do nothing in game.", note.Text);
        Assert.True(note.IsEffectivelyVisible);
        Assert.Contains("dim", list.ContainerFromItem(Rows(forge)[0])!.Classes);
        window.Close();
    }

    [AvaloniaFact]
    public void A_colour_shows_what_it_looks_like_and_has_sliders_for_an_own_one() {
        var (window, forge, _) = Open(null);
        string dir = forge.Game.At(Path.Combine("Mods", "Paint")), ini = Path.Combine(dir, "Paint.ini");
        Directory.CreateDirectory(dir);
        File.WriteAllText(Path.Combine(dir, "Paint.dll"), "DLL");
        string Row(string key, string label) => $"[Row]\nType=color\nLabel={label}\nSection=Paint\nKey={key}\nDefault=0\nItems=Off (game's own)\nHelp=The colour of the {label.ToLowerInvariant()}.\n";
        File.WriteAllText(Path.Combine(dir, "manifest.ini"), "[Mod]\nName=Paint\nDisplayName=Paint\nDll=Paint.dll\nIni=Paint.ini\n" + Row("Sword", "Sword") + Row("Glow", "Glow") + Row("Trail", "Trail") + Row("Spark", "Spark"));
        File.WriteAllText(ini, "[Paint]\r\nSword=3\r\nTrail=6\r\n");
        forge.Settings.Refresh();
        forge.Settings.Select("Manifest:Paint");
        Setup.Settle();
        var list = window.Named<Views.SettingsPage>("SettingsView").Named<LongList>("List");
        Border Patch(string name) => list.ContainerFromItem(Setting(forge, name))!.GetVisualDescendants().OfType<Border>().Single(b => b.Classes.Contains("swatch"));
        int Shown(string name) => (int)(((Avalonia.Media.ISolidColorBrush)Patch(name).Background!).Color.ToUInt32() & 0xFFFFFF);
        Assert.Equal(["Sword", "Glow", "Trail", "Spark"], Rows(forge).Select(r => r.Name));
        Assert.Equal(0xFFC619, Shown("Sword"));
        Assert.Equal(0x1966FF, Shown("Trail"));
        Assert.False(Patch("Glow").IsVisible);

        Setting(forge, "Glow").Pick(Setting(forge, "Glow").Values.IndexOf("My own colour"));
        Setup.Settle();
        Assert.Equal(["Sword", "Glow", "Hue", "Saturation", "Brightness", "Trail", "Spark"], Rows(forge).Select(r => r.Name));
        Assert.Contains("Glow=10", File.ReadAllText(ini));
        Assert.Equal(0x33BBFF, Shown("Glow"));
        Border Card(string name) => list.ContainerFromItem(Setting(forge, name))!.GetVisualDescendants().OfType<Border>().Single(b => b.Classes.Contains("row"));
        Assert.Equal((Card("Glow").Padding, Card("Glow").BorderThickness, Card("Glow").CornerRadius), (Card("Hue").Padding, Card("Hue").BorderThickness, Card("Hue").CornerRadius));  // as any row, a step to the right
        Assert.Equal(Card("Glow").Margin.Left + 22, Card("Hue").Margin.Left);
        Setting(forge, "Hue").SetNumber(120);
        Setup.Settle();
        Assert.Contains("GlowHue=120", File.ReadAllText(ini));
        Assert.Equal(0x33FF33, Shown("Glow"));
        if (Pictures.Folder != null) window.CaptureRenderedFrame()!.Save(Path.Combine(Pictures.Folder, "settings-colors.png"), Avalonia.Media.Imaging.PngBitmapEncoderOptions.Default);
        window.Close();
    }

    [AvaloniaFact]
    public void A_long_page_has_a_button_for_each_section() {
        var (window, forge, _) = Open("Nioh3BossRush:Rematch");
        Assert.False(window.Named<Tabs>("Sections").IsVisible);
        forge.Settings.SetAdvanced(true);
        forge.Settings.Select("Manifest:ComboRank");
        Setup.Settle();
        var sections = forge.Settings.Sections;
        Assert.Equal(["Sword", "Spear", "Axe", "Bow", "All (32)"], sections.Select(x => x.Name));
        var second = Section(window, sections[1].Name);
        second.Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.All(Rows(forge), r => Assert.Contains("[" + sections[1].Name + "]", r.Tip));
        Assert.True(second.IsFocused);
        Assert.Contains("on", second.Classes);
        Hands.Click(window, Section(window, sections[^1].Name));
        Assert.StartsWith("All (", sections[^1].Name);
        Assert.Equal(sections.Count - 1, forge.Settings.Groups.Count);
        Assert.True(window.Shows(forge.Settings.Groups[0].Title));
        Assert.True(window.Shows(forge.Settings.CountText));
        window.Close();
    }

    [AvaloniaFact]
    public void Only_the_rows_on_screen_are_made_and_a_new_page_starts_at_the_top() {
        var (window, forge, list) = OpenLargest();
        Assert.InRange(Made(list), 5, 25);
        list.Scroll!.Offset = new Vector(0, 3000);
        Setup.Settle();
        Assert.InRange(Made(list), 5, 25);
        Assert.True(list.Scroll.Offset.Y > 2000);
        double at = list.Scroll.Offset.Y;
        list.GetRealizedContainers().Select(c => list.ItemFromContainer(c)).OfType<SettingRow>().First(r => r.Kind == SettingKind.Toggle).Toggle();
        Setup.Settle();
        Assert.Equal(at, list.Scroll.Offset.Y);  // a changed value keeps the place
        forge.Settings.Search = "a";
        Setup.Settle();
        Assert.True(Rows(forge).Count > 300);
        Assert.Equal(0, list.Scroll.Offset.Y);
        Assert.InRange(Made(list), 5, 25);
        window.Close();
    }

    [AvaloniaFact]
    public void Down_goes_through_all_settings_and_up_goes_back_and_nothing_changes() {
        var (window, forge, list) = OpenLargest();
        string files = Files(forge);
        var rows = Rows(forge).Where(r => r.CanChange).ToList();
        In<Control>(list, rows[0], rows[0].Name).Focus();
        SettingRow? At() => (window.FocusManager!.GetFocusedElement() as Control)?.DataContext as SettingRow;
        void OnScreen() {
            double y = list.ContainerFromItem(At()!)!.TranslatePoint(default, list)!.Value.Y;
            Assert.InRange(y, -1, list.Bounds.Height - 30);
        }
        foreach (var row in rows.Skip(1)) { Hands.Press(window, PhysicalKey.ArrowDown); Assert.Same(row, At()); OnScreen(); }
        foreach (var row in Enumerable.Reverse(rows).Skip(1)) { Hands.Press(window, PhysicalKey.ArrowUp); Assert.Same(row, At()); OnScreen(); }
        Assert.Equal(files, Files(forge));
        window.Close();
    }

    [AvaloniaFact]
    public void A_row_that_leaves_the_screen_and_comes_back_shows_and_keeps_its_own_value() {
        var (window, forge, list) = OpenLargest();
        string files = Files(forge);
        for (double y = 0; y < 9000; y += 250) { list.Scroll!.Offset = new Vector(0, y); Setup.Settle(); }
        for (double y = 9000; y >= 0; y -= 400) { list.Scroll!.Offset = new Vector(0, y); Setup.Settle(); }
        Assert.Equal(files, Files(forge));
        int seen = 0;
        foreach (var line in list.GetRealizedContainers()) {
            if (list.ItemFromContainer(line) is not SettingRow row) continue;
            if (row.Kind == SettingKind.Choice) Assert.Equal(row.Selected, line.Seen<ComboBox>().Single().SelectedIndex);
            else if (row.Kind == SettingKind.Toggle) Assert.Equal(row.On, line.Seen<Button>().First().Classes.Contains("on"));
            else if (row.Kind == SettingKind.Number) Assert.Equal((row.Text, row.Number), (line.Seen<ValueBox>().Single().Text, line.Seen<ValueSlider>().Single().Value));
            seen++;
        }
        Assert.True(seen > 4);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1000, false)]
    [InlineData(1280, true)]
    public void The_sliders_make_room_for_the_names_in_a_small_window(double width, bool sliders) {
        var (window, forge, list) = Open(width: width);
        var row = list.ContainerFromItem(Setting(forge, "Highest frame rate"))!;
        Assert.Equal(sliders, row.Seen<ValueSlider>().Any());
        Assert.InRange(row.Bounds.Height, 40, 100);
        window.Close();
    }

    [AvaloniaFact]
    public void Charts_are_shown_fitted_or_larger_and_a_broken_one_says_so() {
        var (window, forge, list) = Open(Charts);
        var view = window.Seen<Views.ChartView>().Single();
        var picture = view.Named<Image>("Picture");
        Assert.False(list.IsEffectivelyVisible);
        Assert.True(picture.Bounds.Width <= view.Bounds.Width);
        Hands.Click(window, view.Seen<Button>().First(b => (string?)b.Content == "150%"));
        Assert.Equal(1440, picture.Bounds.Width);
        var shown = picture.Source;
        Hands.Click(window, view.Seen<Button>().First(b => (string?)b.Content == "ninja routes"));
        Assert.NotNull(picture.Source);
        Assert.NotSame(shown, picture.Source);
        Hands.Click(window, view.Seen<Button>().First(b => (string?)b.Content == "old routes"));
        Assert.Null(picture.Source);
        Assert.StartsWith("This picture cannot be shown: ", view.Named<TextBlock>("Wrong").Text);
        File.Delete(Path.Combine(forge.Game.Folder, "QuickTravel", "samurai_routes.png"));
        Hands.Click(window, view.Seen<Button>().First(b => (string?)b.Content == "samurai routes"));
        Assert.True(window.Shows("The picture samurai_routes.png is not there any more."));
        window.Close();
    }

    [AvaloniaFact]
    public void The_settings_file_and_a_chart_are_opened_by_the_core() {
        var (window, forge, _) = Open();
        Pretend.Opened.Clear();
        Hands.Click(window, window.Named<Button>("OpenFile"));
        Assert.EndsWith("FramePacingDemo.ini", Pretend.Opened[0]);
        Assert.StartsWith("Could not open FramePacingDemo.ini: ", forge.Screens.Message);
        forge.Settings.Select(Charts);
        Setup.Settle();
        Hands.Click(window, window.Seen<Views.ChartView>().Single().Seen<Button>().First(b => (string?)b.Content == "Open file"));
        Assert.EndsWith("samurai_routes.png", Pretend.Opened[1]);
        window.Close();
    }

    [AvaloniaFact]
    public void What_the_game_wrote_meanwhile_is_read_when_the_page_opens_and_when_the_window_comes_back() {
        var (window, forge, list) = Open();
        void Write(string value) {
            string path = forge.Game.At(Path.Combine("Mods", "FramePacingDemo", "FramePacingDemo.ini"));
            File.WriteAllText(path, File.ReadAllText(path).Replace("MaxFps=" + Setting(forge, "Highest frame rate").Text, "MaxFps=" + value));
        }
        forge.Shell.Go(ForgeLink.Tools);
        Write("1" + "00");
        File.SetLastWriteTimeUtc(forge.Game.At(Path.Combine("Mods", "FramePacingDemo", "FramePacingDemo.ini")), DateTime.UtcNow.AddMinutes(1));
        forge.Shell.Go(ForgeLink.Settings);
        Setup.Settle();
        Assert.Equal("100", In<ValueBox>(list, Setting(forge, "Highest frame rate")).Text);
        forge.Shell.SetActive(false);
        Write("90");
        forge.Shell.SetActive(true);  // the window calls it when it is in front again
        Setup.Settle();
        Assert.Equal("90", In<ValueBox>(list, Setting(forge, "Highest frame rate")).Text);
        window.Close();
    }

    [AvaloniaFact]
    public void A_number_that_the_core_takes_for_a_switch_later_gets_the_controls_of_a_switch() {
        var (window, forge, list) = Open(Travel);
        var row = Setting(forge, "Map Scale");
        Assert.NotEmpty(list.ContainerFromItem(row)!.Seen<ValueSlider>());
        string path = Path.Combine(forge.Game.Folder, "QuickTravel.ini");
        forge.Shell.SetActive(false);
        File.WriteAllText(path, File.ReadAllText(path).Replace("MapScale=1.5", "MapScale=true"));
        forge.Shell.SetActive(true);
        Setup.Settle();
        Assert.Equal(SettingKind.Toggle, row.Kind);
        Assert.Empty(list.ContainerFromItem(row)!.Seen<ValueSlider>());
        Assert.Contains("on", In<Button>(list, row, "Map Scale").Classes);
        window.Close();
    }
}
