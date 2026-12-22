using System;
using System.IO;
using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Dialogs;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What the player presses is in the activity log, once each, in the words of the old Windows app.</summary>
public class ClickTests {
    /// <summary>The clicks in the log that came while this was done, without the time.</summary>
    static string[] Told(Desk forge, Action act) {
        ActivityLog.ResetRateLimitForTest();
        int before = All(forge).Length;
        act();
        Setup.Settle();
        return All(forge)[before..];
    }
    static string[] All(Desk forge) => !File.Exists(forge.Game.At("shrine-activity.log")) ? [] :
        [.. File.ReadAllLines(forge.Game.At("shrine-activity.log")).Where(l => l.Contains("UI_CLICK")).Select(l => l[(l.IndexOf("UI_CLICK", StringComparison.Ordinal) + 8)..].TrimStart(' ', ']', ':', '|', '\t'))];
    static Button Called(MainWindow window, string name) => window.Seen<Button>().FirstOrDefault(b => AutomationProperties.GetName(b) == name) ?? throw new Exception(name + ": " + string.Join(" | ", window.Seen<Button>().Select(AutomationProperties.GetName)));

    [AvaloniaFact]
    public void A_button_is_told_once_by_mouse_and_by_keyboard() {
        var (window, forge) = Setup.Open(1280);
        Assert.Equal(["main: Expand all [ExpandAll]"], Told(forge, () => Hands.Click(window, window.Named<Button>("ExpandAll"))));
        string[] keys = Told(forge, () => { window.Named<Button>("ExpandAll").Focus(); Hands.Press(window, PhysicalKey.Enter); });
        Assert.Equal(["main: Collapse all [ExpandAll]"], keys);
        string hotkeys = forge.Shell.Pages.First(p => p.Id == ForgeLink.Hotkeys).Name, folders = forge.Shell.Pages.First(p => p.Id == ForgeLink.Folders).Name;
        Assert.Equal(["main: " + hotkeys + " 1"], Told(forge, () => Hands.Click(window, Called(window, hotkeys))));
        Assert.Equal(["main: " + folders], Told(forge, () => { Called(window, folders).Focus(); Hands.Press(window, PhysicalKey.Space); }));
        Assert.Equal(ForgeLink.Folders, forge.Shell.Page);
        window.Close();
    }

    [AvaloniaFact]
    public void A_switch_says_what_it_is_now_and_not_whose_it_is() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenGroup("Smooth Frames Pack");
        bool on = forge.Row("Memory Guard").On;
        string[] first = Told(forge, () => Hands.ClickFar(window, Called(window, "Memory Guard"))), second = Told(forge, () => Hands.ClickFar(window, Called(window, "Memory Guard")));
        string[] both = ["main: Off -> on", "main: On -> off"];
        Assert.Equal([both[on ? 1 : 0]], first);
        Assert.Equal([both[on ? 0 : 1]], second);
        Assert.Equal(on, forge.Row("Memory Guard").On);
        window.Close();
    }

    [AvaloniaFact]
    public void A_line_comes_before_what_the_click_does() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenGroup("Smooth Frames Pack");
        ActivityLog.ResetRateLimitForTest();
        int before = File.Exists(forge.Game.At("shrine-activity.log")) ? File.ReadAllLines(forge.Game.At("shrine-activity.log")).Length : 0;
        Hands.ClickFar(window, Called(window, "Memory Guard"));
        string[] lines = File.ReadAllLines(forge.Game.At("shrine-activity.log"))[before..];
        Assert.Contains("UI_CLICK", lines[0]);
        Assert.True(lines.Length > 1, "the core tells of the mod too");
        window.Close();
    }

    [AvaloniaFact]
    public void Menus_and_cards_are_told_without_any_name() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenGroup("Smooth Frames Pack");
        Assert.Equal(["main: Menu"], Told(forge, () => Hands.ClickFar(window, Called(window, "More for Memory Guard"))));
        Assert.Equal(["main: Rename"], Told(forge, () => Hands.Click(window, window.Seen<MenuItem>().First(i => Equals(i.Header, "Rename")))));
        window.Dialogs.Named<TextBox>("Input").SelectAll();
        window.KeyTextInput("Secret Teapot");
        Assert.Equal(["Rename: Save [Save]"], Told(forge, () => Hands.Click(window, window.Dialogs.Named<Button>("Save"))));
        Assert.Equal("Secret Teapot", forge.Rows.First(r => r.Name == "Secret Teapot").Name);

        // The name a player typed is in the title of these two, and in the names of the categories.
        forge.Row("Secret Teapot").PickIcon();
        Setup.Settle();
        Assert.Equal(["Choose icon: Cancel"], Told(forge, () => Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "Cancel")))));
        forge.Row("Secret Teapot").Menu().Choose("Delete...");
        Assert.Equal([$"Question: {window.Dialogs.Named<Button>("No").Content} [No]"], Told(forge, () => Hands.Click(window, window.Dialogs.Named<Button>("No"))));
        forge.OpenAll();
        string[] category = Told(forge, () => {
            MenuTests.OpenMove(window);
            Hands.Click(window, window.Seen<MenuItem>().First(i => i is { Parent: MenuItem, IsEffectivelyEnabled: true, DataContext: ForgeMenuItem { Text.Length: > 0 } }));
        });
        Assert.Equal(["main: Move to category"], category);
        Assert.DoesNotContain("Teapot", string.Join("\n", All(forge)));
        window.Close();
    }

    [AvaloniaFact]
    public void The_More_menu_tells_the_entry_without_the_game_folder() {
        var (window, forge) = Setup.Open(1280);
        Assert.Equal(["main: More [More]"], Told(forge, () => Hands.Click(window, window.Named<Button>("More"))));
        var entry = window.Seen<Button>().First(b => b.DataContext is ForgeMenuItem { Text: "Saves" or "Uninstall..." or "Folders" });
        Assert.Equal(["main: " + ((ForgeMenuItem)entry.DataContext!).Text], Told(forge, () => Hands.Click(window, entry)));
        Assert.DoesNotContain(All(forge), l => l.Contains(forge.Game.Folder));
        window.Close();
    }

    [AvaloniaFact]
    public void Every_button_of_every_page_has_words_or_a_name() {
        var (window, forge) = Setup.Open(1280, 2600);
        forge.OpenAll();
        foreach (var page in forge.Shell.Pages.ToList()) {
            forge.Shell.Go(page.Id);
            Setup.Settle();
            foreach (var button in window.Seen<Button>().Where(b => b is not RepeatButton && b.IsEffectivelyEnabled && Clicks.GetSays(b) != "").ToList())
                Assert.True(Clicks.Words(button).Trim().Length > 0, page.Id + ": " + AutomationProperties.GetName(button));
        }
        window.Close();
    }

    /// <summary>The core tells of a number once it stands still for a second, or when the window closes before that.</summary>
    [AvaloniaFact]
    public void A_number_changed_just_before_the_window_closes_is_in_the_log_once() {
        var (window, forge, _) = SettingsPageTests.Open(SettingsPageTests.Pacing);
        forge.KeepsGame = true;
        ActivityLog.ResetRateLimitForTest();
        var row = forge.Settings.Groups.SelectMany(g => g.Rows).First(r => r.Kind == SettingKind.Number && r.Number < r.Max - 3 * r.Step);
        string log = forge.Game.At("shrine-activity.log");
        string[] Lines() => File.Exists(log) ? File.ReadAllLines(log) : [];
        int before = Lines().Length;
        string old = row.Text;
        for (int i = 0; i < 3; i++) Hands.ClickFar(window, Called(window, "More " + row.Name));
        Assert.NotEqual(old, row.Text);
        Assert.Empty(Lines()[before..]);
        window.Close();
        string line = Assert.Single(Lines()[before..]);
        Assert.Contains("[SETTING_CHANGE]", line);
        forge.Game.Dispose();
    }

    [AvaloniaFact]
    public void A_list_is_told_once_by_the_core() {
        var (window, forge, _) = SettingsPageTests.Open(SettingsPageTests.Pacing);
        var row = forge.Settings.Groups.SelectMany(g => g.Rows).First(r => r.Kind == SettingKind.Choice && r.Values.Count > 1);
        ActivityLog.ResetRateLimitForTest();
        string log = forge.Game.At("shrine-activity.log");
        int before = File.Exists(log) ? File.ReadAllLines(log).Length : 0;
        var box = window.Seen<ComboBox>().First(b => AutomationProperties.GetName(b) == row.Name);
        box.Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Hands.Press(window, row.Selected == 0 ? PhysicalKey.ArrowDown : PhysicalKey.ArrowUp);
        Hands.Press(window, PhysicalKey.Enter);
        string line = Assert.Single(File.ReadAllLines(log)[before..]);
        Assert.Contains("[SETTING_CHANGE]", line);
        window.Close();
    }
}
