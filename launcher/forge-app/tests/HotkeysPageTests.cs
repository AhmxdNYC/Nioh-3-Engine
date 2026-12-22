using System;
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
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The Hotkeys page on the real core: what a key press does to the screen and to the settings files of the made-up mods.</summary>
public class HotkeysPageTests {
    internal const string Menu = "Open in-game Mod Menu", Pad = "Open Mod Menu (controller)", Second = "Open Mod Menu (second keyboard key)", Again = "Boss Replay again", Numbers = "Damage Numbers on or off", Camera = "Free Camera on or off", Still = "Boss stand still";

    internal static (MainWindow Window, Desk Forge, LongList List) Open(double width = 1280, bool tidy = false) {
        var (window, forge) = Setup.Open(width, tidy: tidy);
        forge.Shell.Go(ForgeLink.Hotkeys);
        Setup.Settle();
        return (window, forge, window.Named<Views.HotkeysPage>("HotkeysView").Named<LongList>("List"));
    }

    internal static HotkeyRow[] Rows(Desk forge) => [.. forge.Hotkeys.Groups.SelectMany(g => g.Rows)];
    internal static HotkeyRow Key(Desk forge, string name) => Rows(forge).First(k => k.Name == name);
    static T In<T>(LongList list, object row, string? name = null) where T : Control {
        if (list.ContainerFromItem(row) == null) { list.Reveal(row); Setup.Settle(); }
        list.ContainerFromItem(row)!.BringIntoView();
        Setup.Settle();
        return SettingsPageTests.In<T>(list, row, name);
    }
    static string? Here(Window window) => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) : null;
    static bool OnScreen(LongList list, object row) =>
        list.ContainerFromItem(row) is { } it && it.TranslatePoint(default, list)!.Value.Y is var y && y >= -1 && y + it.Bounds.Height <= list.Bounds.Height + 8;
    static bool Lit(LongList list, object row) => list.ContainerFromItem(row)!.Seen<Glow>().Single().IsLit;
    static string Ini(Desk forge, string mod) => File.ReadAllText(forge.Game.At(Path.Combine("Mods", mod, (mod == "Training" ? "Nioh3" : "") + mod + ".ini")));
    static Border Note(Window window) => window.Named<Border>("CaptureNote");

    [AvaloniaFact]
    public void While_a_key_is_waited_for_there_is_no_second_message() {
        var (window, forge, _) = Open();
        var toast = window.Named<Border>("Toast");
        forge.Screens.Say("Something before", null);
        Setup.Settle();
        Assert.True(toast.IsVisible);
        Key(forge, Menu).Listen();
        Setup.Settle();
        Assert.True(Note(window).IsVisible);
        Assert.False(toast.IsVisible);
        forge.Hotkeys.Cancel();
        Setup.Settle();
        Assert.False(Note(window).IsVisible);
        Assert.True(toast.Shows("Hotkey change cancelled."));
        window.Close();
    }

    [AvaloniaFact]
    public void The_keys_of_every_mod_are_listed_and_the_mod_menu_comes_first() {
        var (window, forge, list) = Open();
        Assert.Equal([(Menu, "F10"), (Pad, "Start ×3"), (Second, "Esc ×3")], Rows(forge).Take(3).Select(k => (k.Name, k.KeyText)));
        Assert.Equal("Start ×3", In<ComboBox>(list, Key(forge, Pad)).SelectedItem);
        Assert.True(list.ContainerFromItem(Key(forge, Pad))!.Shows("Gamepad"));
        Assert.Equal(["Mod Menu", "Training", "Boss Replay", "Damage Numbers", "Free Camera", "ReShade", "QuickTravel"], forge.Hotkeys.Groups.Select(g => g.Name));
        Assert.True(window.Shows(forge.Hotkeys.SummaryText));
        var overlay = forge.Hotkeys.Groups.First(g => g.Name == "ReShade");
        list.Reveal(overlay.Rows[0]);
        Setup.Settle();
        Assert.True(window.Shows("Graphics overlay"));
        var fixedKey = Rows(forge).First(k => !k.CanEdit);  // one the mod does not let anybody change
        list.Reveal(fixedKey);
        Setup.Settle();
        Assert.All(list.ContainerFromItem(fixedKey)!.Seen<Button>(), b => Assert.False(b.IsEffectivelyEnabled));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_new_key_is_pressed_and_saved_and_the_row_says_what_changed(bool tidy) {
        var (window, forge, list) = Open(tidy: tidy);
        var row = Key(forge, Again);
        Hands.Click(window, In<Button>(list, row, "Rebind " + Again));
        Assert.True(window.Shows("Press the new key for Boss Replay › " + Again));
        Assert.True(window.Shows("Keys that work: " + forge.Hotkeys.Capture.Allowed));
        Assert.Equal("Press key…", In<Button>(list, row, Again).Content);
        Hands.Press(window, PhysicalKey.F4);
        Assert.Null(forge.Hotkeys.Capture);
        Assert.Equal("F4", In<Button>(list, row, Again).Content);
        Assert.Contains("Hotkey1=115", Ini(forge, "BossReplay"));
        Assert.True(window.Shows("Changed · F7 → F4"));
        Assert.False(Note(window).IsEffectivelyVisible);
        forge.Hotkeys.ForgetChanges();  // the page calls it after some seconds
        Setup.Settle();
        Assert.False(window.Shows("Changed · F7 → F4"));
        window.Close();
    }

    [AvaloniaFact]
    public void Escape_cancels_backspace_turns_off_and_a_second_click_cancels() {
        var (window, forge, list) = Open();
        var row = Key(forge, Again);
        var key = In<Button>(list, row, Again);
        Hands.Click(window, key);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("F7", row.KeyText);
        Assert.True(window.Shows("Hotkey change cancelled."));
        Hands.Click(window, key);
        Hands.Click(window, key);
        Assert.Null(forge.Hotkeys.Capture);
        Hands.Click(window, key);
        Hands.Press(window, PhysicalKey.Backspace);
        Assert.Equal("Off", row.KeyText);
        Assert.Contains("Hotkey1=0", Ini(forge, "BossReplay"));
        Assert.False(row.CanTurnOff);
        Hands.Click(window, In<Button>(list, row, "Reset " + Again));
        Assert.Equal("F7", row.KeyText);
        Hands.Click(window, In<Button>(list, row, "Turn off " + Again));
        Assert.Equal("Off", row.KeyText);
        window.Close();
    }

    [AvaloniaFact]
    public void The_waiting_wins_over_every_other_use_of_a_key() {
        var (window, forge, list) = Open();
        const string Effects = "ReShade toggle effects";  // one that takes Ctrl, Shift and Alt
        var row = Key(forge, Effects);
        In<Button>(list, row, "Rebind " + Effects).Focus();
        Setup.Settle();

        // Enter starts it. While it is held it repeats, and that is not the new key.
        window.KeyPressQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        window.KeyPressQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        Setup.Settle();
        Assert.NotNull(forge.Hotkeys.Capture);
        window.KeyReleaseQwerty(PhysicalKey.Enter, RawInputModifiers.None);

        // Arrows: refused with a reason, and the keyboard stays where it is.
        string? at = Here(window);
        Hands.Press(window, PhysicalKey.ArrowDown);
        Assert.Equal(at, Here(window));
        Assert.EndsWith(" does not work here.", window.Named<TextBlock>("CaptureWrong").Text);
        Assert.Contains("any key except the arrow keys", window.Named<TextBlock>("Allowed").Text);
        Assert.NotNull(forge.Hotkeys.Capture);

        // Ctrl alone is only the start. Ctrl+F is a key and not the search.
        window.KeyPressQwerty(PhysicalKey.ControlLeft, RawInputModifiers.Control);
        Assert.NotNull(forge.Hotkeys.Capture);
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        window.KeyReleaseQwerty(PhysicalKey.ControlLeft, RawInputModifiers.None);
        Assert.Equal("Ctrl + F", row.KeyText);
        Assert.NotEqual("Search hotkeys", Here(window));

        // Enter as the new key does not press the button again when it repeats.
        Hands.Click(window, In<Button>(list, row, "Rebind " + Effects));
        window.KeyPressQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        window.KeyPressQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        window.KeyReleaseQwerty(PhysicalKey.Enter, RawInputModifiers.None);
        Setup.Settle();
        Assert.Equal("Enter", row.KeyText);
        Assert.Null(forge.Hotkeys.Capture);

        // Space as the new key: its release does not press the button either.
        Hands.Click(window, In<Button>(list, row, "Rebind " + Effects));
        Hands.Press(window, PhysicalKey.Space);
        Assert.Equal("Space", row.KeyText);
        Assert.Null(forge.Hotkeys.Capture);
        window.Close();
    }

    [AvaloniaFact]
    public void A_key_the_mod_cannot_use_is_refused_and_the_page_goes_on_waiting() {
        var (window, forge, list) = Open();
        var row = Key(forge, Menu);
        row.Listen();
        Setup.Settle();
        Hands.Press(window, PhysicalKey.K);
        Assert.Equal("F10", Key(forge, Menu).IsListening ? "F10" : row.KeyText);
        Assert.Equal("K does not work here.", window.Named<TextBlock>("CaptureWrong").Text);
        Assert.StartsWith("Keys that work: F1–F12", window.Named<TextBlock>("Allowed").Text);
        Assert.True(window.Named<TextBlock>("CaptureWrong").IsEffectivelyVisible);
        Assert.NotNull(forge.Hotkeys.Capture);
        Hands.Press(window, PhysicalKey.F3, RawInputModifiers.Shift);
        Assert.Equal("F3", row.KeyText);  // this one takes no Shift

        foreach (var any in Rows(forge).Where(k => k.CanEdit && !k.IsPad)) {  // a controller layout that sends arrows must not end up as a key
            any.Listen();
            foreach (var arrow in new[] { PhysicalKey.ArrowUp, PhysicalKey.ArrowDown, PhysicalKey.ArrowLeft, PhysicalKey.ArrowRight }) Hands.Press(window, arrow);
            Assert.NotNull(forge.Hotkeys.Capture!.ErrorText);
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Null(forge.Hotkeys.Capture);
        }
        window.Close();
    }

    [AvaloniaFact]
    public void Keys_that_mean_something_else_here_are_offered_as_buttons() {
        var (window, forge, list) = Open();
        Button InNote(string text) => Note(window).Seen<Button>().First(b => (string?)b.Content == text);
        var menu = Key(forge, Second);
        menu.TurnOff();
        Assert.Equal("Off", menu.KeyText);
        menu.Listen();
        Setup.Settle();
        Hands.Click(window, InNote("Use Esc"));
        Assert.Equal("Esc ×3", menu.KeyText);

        var still = Key(forge, Still);
        still.Listen();
        Setup.Settle();
        Hands.Click(window, InNote("Mouse 5"));
        Assert.EndsWith("Mouse 5", still.KeyText);
        Assert.Contains("BossKeyStill=6", Ini(forge, "Training").Replace(" ", ""));
        still.Listen();
        Setup.Settle();
        var middle = Hands.Middle(window, list);
        window.MouseDown(middle, MouseButton.XButton1);
        window.MouseUp(middle, MouseButton.XButton1);
        Assert.EndsWith("Mouse 4", still.KeyText);
        still.Listen();
        Setup.Settle();
        Hands.Click(window, InNote("Turn off (Backspace)"));
        Assert.Equal("Off", still.KeyText);
        still.Listen();
        Setup.Settle();
        Hands.Click(window, InNote("Cancel (Esc)"));
        Assert.Null(forge.Hotkeys.Capture);
        window.Close();
    }

    [AvaloniaFact]
    public void The_page_is_read_again_only_when_a_file_has_changed() {
        var (window, forge, list) = Open();
        int drawn = 0;
        forge.Hotkeys.PropertyChanged += (_, _) => drawn++;
        forge.Shell.SetActive(false);
        forge.Shell.SetActive(true);
        Setup.Settle();
        Assert.Equal(0, drawn);
        string ini = forge.Game.At(Path.Combine("Mods", "Tools", "Menu", "Nioh3Menu.ini"));
        forge.Shell.SetActive(false);
        File.WriteAllText(ini, "[Menu]\r\nKey = Insert\r\n");
        forge.Shell.SetActive(true);
        Setup.Settle();
        Assert.NotEqual(0, drawn);
        Assert.StartsWith("Ins", Key(forge, Menu).KeyText);
        window.Close();
    }

    [AvaloniaFact]
    public void The_keys_of_a_mod_lead_to_their_row() {
        var (window, forge, list) = Open();
        forge.Shell.Go(ForgeLink.Mods);
        forge.OpenAll();
        forge.Row("Free Camera").FlipDetails();
        Setup.Settle();
        Hands.ClickFar(window, window.Seen<Button>().First(b => b.Content is string text && text == forge.Row("Free Camera").Details.KeysText));
        Assert.Equal(ForgeLink.Hotkeys, forge.Shell.Page);
        Assert.True(Lit(list, Key(forge, Camera)));
        Assert.True(OnScreen(list, Key(forge, Camera)));
        window.Close();
    }

    [AvaloniaFact]
    public void A_mod_that_always_needs_a_key_has_no_way_to_turn_it_off() {
        var (window, forge, list) = Open();
        string ini = forge.Game.At(Path.Combine("Mods", "BossRematch", "Nioh3BossRematch.ini"));
        forge.Shell.SetActive(false);
        Directory.CreateDirectory(Path.GetDirectoryName(ini)!);
        File.WriteAllText(ini, "[Menu]\r\nHotkey=F7\r\n");
        forge.Shell.SetActive(true);
        forge.Hotkeys.SetShowDisabled(true);
        var row = Key(forge, "Boss Rematch menu hotkey");
        row.Listen();
        Setup.Settle();
        Assert.False(forge.Hotkeys.Capture.CanTurnOff);
        Assert.DoesNotContain(Note(window).Seen<Button>(), b => (string?)b.Content == "Turn off (Backspace)");
        Hands.Press(window, PhysicalKey.Backspace);
        Assert.Contains("cannot be turned off here", window.Named<TextBlock>("CaptureWrong").Text);
        window.Close();
    }

    [AvaloniaFact]
    public void A_conflict_leads_to_the_other_row_and_back() {
        var (window, forge, list) = Open();
        Assert.Equal("1", forge.Shell.HotkeysEntry.Badge);
        var numbers = Key(forge, Numbers);
        var camera = Key(forge, Camera);
        Hands.Click(window, In<Button>(list, numbers, "Conflict of " + Numbers));
        Assert.Same(camera, forge.Hotkeys.Shown);
        Assert.True(Lit(list, camera));
        Assert.True(OnScreen(list, camera));
        Assert.Same(camera, (window.FocusManager!.GetFocusedElement() as Control)?.DataContext);
        list.Scroll!.Offset = default;
        Setup.Settle();
        Hands.Click(window, In<Button>(list, camera, "Conflict of " + Camera));
        Assert.True(Lit(list, numbers));
        Assert.True(OnScreen(list, numbers));
        forge.Hotkeys.LightIsOut();  // the page calls it when the light has faded
        Setup.Settle();
        Assert.Null(forge.Hotkeys.Shown);
        Assert.False(Lit(list, numbers));

        var slot = Key(forge, "Boss infinite Ki");
        slot.Listen();
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Digit1);
        Assert.Equal("Shift + 1", slot.KeyText);  // this mod wants Shift with it
        Assert.Equal(2, forge.Hotkeys.Conflicts.Count);
        Assert.Equal("2", forge.Shell.HotkeysEntry.Badge);
        Assert.True(window.Shows("Shift + 1 is used by Training twice"));
        window.Close();
    }

    [AvaloniaFact]
    public void A_conflict_can_be_changed_from_its_note_and_all_at_once() {
        var (window, forge, list) = Open();
        var note = window.Named<Border>("ConflictNote");
        Assert.True(window.Shows("F8 is used by Damage Numbers and Free Camera"));
        Hands.Click(window, note.Seen<Button>().First(b => (string?)b.Content == "Change Free Camera"));
        Assert.Contains("Resolves conflict with: Damage Numbers", forge.Hotkeys.Capture.Text);
        Assert.True(OnScreen(list, Key(forge, Camera)));
        Assert.Contains(note.Seen<Button>(), b => (string?)b.Content == "Press a key…");
        Hands.Press(window, PhysicalKey.F5);
        Assert.False(window.Shows("F8 is used by Damage Numbers and Free Camera"));
        Assert.False(note.IsEffectivelyVisible);
        Assert.Null(forge.Shell.HotkeysEntry.Badge);
        Assert.False(window.Named<Button>("Resolve").IsEnabled);

        Key(forge, Camera).Reset();
        forge.Hotkeys.Search = "open";
        Setup.Settle();
        window.Named<Button>("Resolve").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Empty(forge.Hotkeys.Conflicts);
        Assert.Equal("", forge.Hotkeys.Search);
        Assert.False(window.Named<Button>("Resolve").IsEnabled);
        var changed = Assert.Single(Rows(forge), k => k.ChangedText != null);
        Assert.Same(changed, forge.Hotkeys.Shown);
        Assert.True(OnScreen(list, changed));
        Assert.True(Lit(list, changed));
        Assert.NotNull(window.FocusManager!.GetFocusedElement());
        window.Close();
    }

    [AvaloniaFact]
    public void A_controller_button_is_chosen_from_a_list() {
        var (window, forge, list) = Open();
        var row = Key(forge, Pad);
        string Ini() => File.ReadAllText(forge.Game.At(Path.Combine("Mods", "Tools", "Menu", "Nioh3Menu.ini")));
        In<ComboBox>(list, row).SelectedItem = "L3 ×3";
        Setup.Settle();
        Assert.Equal("L3 ×3", row.KeyText);
        Assert.Contains("HoldButton=L3", Ini().Replace(" ", ""));
        Hands.Click(window, In<Button>(list, row, "Turn off " + Pad));
        Assert.Equal("Off", In<ComboBox>(list, row).SelectedItem);
        Hands.Click(window, In<Button>(list, row, "Reset " + Pad));
        Assert.Equal("Start ×3", In<ComboBox>(list, row).SelectedItem);
        window.Close();
    }

    [AvaloniaFact]
    public void The_keys_of_one_mod_and_of_all_mods_are_reset() {
        var (window, forge, list) = Open();
        void Press(string name, PhysicalKey key) { Key(forge, name).Listen(); Setup.Settle(); Hands.Press(window, key); }
        Press(Again, PhysicalKey.F3);
        Press(Menu, PhysicalKey.F2);
        Press(Still, PhysicalKey.G);
        Hands.Click(window, In<Button>(list, forge.Hotkeys.Groups.First(g => g.Name == "Boss Replay"), "Reset the hotkeys of Boss Replay"));
        Assert.Equal("F7", Key(forge, Again).KeyText);
        Assert.Equal("F2", Key(forge, Menu).KeyText);
        window.Named<Button>("ResetAll").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal(["F10", "Shift + 1"], new[] { Menu, Still }.Select(k => Key(forge, k).KeyText));
        Assert.DoesNotContain(Rows(forge), k => k.CanReset && k.Name != "Diagnostic bug mark");
        Assert.False(window.Named<Button>("ResetAll").IsEnabled);
        Assert.Equal("Disabled mods", Here(window));  // the button is off now, the keyboard is beside it
        window.Close();
    }

    [AvaloniaFact]
    public void Keys_of_disabled_mods_are_shown_on_request_or_by_a_search() {
        var (window, forge, list) = Open();
        forge.OpenAll();
        forge.Row("Boss Replay").Toggle();
        string ini = forge.Game.At(Path.Combine("Mods", "Training", "Nioh3Training.ini"));
        forge.Shell.SetActive(false);
        File.WriteAllText(ini, File.ReadAllText(ini).Replace("BossHotkeys=1", "BossHotkeys=0"));
        forge.Shell.SetActive(true);
        Setup.Settle();
        Assert.DoesNotContain(Rows(forge), k => k.TagText is "Mod off" or "Feature off");
        Assert.Equal("Disabled mods: Off", window.Named<Button>("Disabled").Content);
        Hands.Click(window, window.Named<Button>("Disabled"));
        Assert.Equal("Disabled mods: On", window.Named<Button>("Disabled").Content);
        Assert.Equal("Feature off", Key(forge, Still).TagText);
        Assert.Equal("Mod off", Key(forge, Again).TagText);
        In<Button>(list, Key(forge, Again), Again);
        Assert.True(window.Shows("Mod off"));
        Hands.Click(window, window.Named<Button>("Disabled"));
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        window.KeyTextInput("replay");
        Setup.Settle();
        Assert.All(Rows(forge), k => Assert.Equal("Mod off", k.TagText));
        forge.Hotkeys.Search = "conflict";
        Assert.All(Rows(forge), k => Assert.Equal("Conflict", k.TagText));
        forge.Hotkeys.Search = "F11";
        Assert.Equal("Diagnostic bug mark", Assert.Single(Rows(forge)).Name);
        forge.Hotkeys.Search = "freeze";
        Assert.Equal("Practice Freeze toggle", Assert.Single(Rows(forge)).Name);
        forge.Hotkeys.Search = "nothing like this";
        Setup.Settle();
        Assert.True(window.Shows("No shortcuts match \"nothing like this\". Press Esc to clear."));
        window.Close();
    }

    [AvaloniaFact]
    public void Another_page_ends_the_waiting_and_links_lead_to_the_page_and_to_a_key() {
        var (window, forge) = Setup.Open(1280);
        forge.OpenAll();
        forge.Row("Boss Replay").Menu().Choose("Hotkeys (F6, F7)");
        Assert.True(window.Named<Views.HotkeysPage>("HotkeysView").IsEffectivelyVisible);
        Assert.Null(forge.Hotkeys.Shown);
        var row = Key(forge, Again);
        row.Listen();
        forge.Shell.Go(ForgeLink.Mods);
        Assert.Null(forge.Hotkeys.Capture);
        Assert.False(row.IsListening);

        forge.Shell.Go(ForgeLink.Settings);
        forge.Settings.Select(SettingsPageTests.Camera);
        Setup.Settle();
        var list = window.Named<Views.SettingsPage>("SettingsView").Named<LongList>("List");
        var setting = SettingsPageTests.Setting(forge, Camera);
        Hands.Click(window, SettingsPageTests.In<Button>(list, setting, "Hotkey of " + Camera));
        var keys = window.Named<Views.HotkeysPage>("HotkeysView").Named<LongList>("List");
        Assert.Same(Key(forge, Camera), forge.Hotkeys.Shown);
        Assert.True(OnScreen(keys, Key(forge, Camera)));
        Assert.True(Lit(keys, Key(forge, Camera)));

        forge.Shell.Go(ForgeLink.Mods);
        forge.Mods.Groups.First(g => g.Menu().Any(m => m.Text == "Fix hotkey conflict...")).Menu().Choose("Fix hotkey conflict...");
        Assert.True(window.Named<Views.HotkeysPage>("HotkeysView").IsEffectivelyVisible);
        Assert.True(Lit(keys, Key(forge, Camera)) || Lit(keys, Key(forge, Numbers)));
        window.Close();
    }

    /// <summary>Both pages keep the same files: neither may go on with what was there before a change of the other.</summary>
    [AvaloniaFact]
    public void A_setting_that_is_changed_again_and_again_shows_its_value_and_so_does_the_other_page() {
        var (window, forge, list) = SettingsPageTests.Open();
        var number = SettingsPageTests.Setting(forge, "Highest frame rate");
        for (int i = 1; i <= 4; i++) {
            Hands.Click(window, SettingsPageTests.In<Button>(list, number, "+"));
            Assert.Equal((120 + 5 * i).ToString(), SettingsPageTests.In<ValueBox>(list, number).Text);
        }
        forge.Settings.Select(SettingsPageTests.Camera);
        Setup.Settle();
        var key = SettingsPageTests.Setting(forge, Camera);
        SettingsPageTests.In<ComboBox>(list, key).SelectedItem = "F5";
        Setup.Settle();
        Assert.Equal("F5", Key(forge, Camera).KeyText);
        Assert.Null(forge.Shell.HotkeysEntry.Badge);
        forge.Shell.Go(ForgeLink.Hotkeys);
        Key(forge, Camera).Listen();
        Hands.Press(window, PhysicalKey.F9);
        forge.Shell.Go(ForgeLink.Settings);
        Setup.Settle();
        Assert.Equal("F9", SettingsPageTests.In<ComboBox>(list, key).SelectedItem);
        forge.Shell.Go(ForgeLink.Mods);
        Setup.Settle();
        forge.OpenAll();
        Assert.Contains(forge.Row("Free Camera").Menu(), m => m.Text == "Hotkeys (F9)");
        window.Close();
    }

    /// <summary>The core reads the names of keys with a table of its own. Where both know a key they must agree.</summary>
    [Fact]
    public void Every_key_has_the_code_the_core_gives_it() {
        int same = 0;
        foreach (var key in Enum.GetValues<Key>().Distinct()) {
            if (!KeyMap.TryParseVkToken(Enum.GetName(key), out int code) || code == 0) continue;
            Assert.Equal((key, code), (key, VirtualKeys.Of(key) ?? 0));
            same++;
        }
        Assert.InRange(same, 60, 110);
        Assert.Equal((0x26, 0xBA, 0x87), (VirtualKeys.Of(Avalonia.Input.Key.Up), VirtualKeys.Of(Avalonia.Input.Key.OemSemicolon), VirtualKeys.Of(Avalonia.Input.Key.F24)));
        Assert.Null(VirtualKeys.Of(Avalonia.Input.Key.MediaPlayPause));
        Assert.Null(VirtualKeys.Of(Avalonia.Input.Key.None));
    }

    /// <summary>A mod that also reads keys which elsewhere mean something else: Ctrl, Shift or Alt alone, and Backspace. Its first key.</summary>
    internal static HotkeyRow LoneKeys(Desk forge) {
        string folder = Directory.CreateDirectory(Path.Combine(forge.Session.Root, "plugins")).FullName;
        File.WriteAllText(Path.Combine(folder, "YokaiMorphRevival.dll"), "made up");
        File.WriteAllText(Path.Combine(folder, "YokaiMorphRevival.ini"), "[General]\r\n");
        forge.Shell.Go(ForgeLink.Hotkeys);
        forge.Hotkeys.Refresh();
        forge.Hotkeys.SetShowDisabled(true);
        Setup.Settle();
        return Rows(forge).First(r => r.Id.StartsWith("YokaiMorphRevival:General."));
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void Ctrl_and_Shift_alone_and_Backspace_go_to_a_mod_that_reads_them(int width, int height) {
        var (window, forge) = Setup.Open(width, height);
        string id = LoneKeys(forge).Id, file = Path.Combine(forge.Session.Root, "plugins", "YokaiMorphRevival.ini");
        HotkeyRow Row() => Rows(forge).First(r => r.Id == id);
        void Listen() { Row().Listen(); Setup.Settle(); }
        foreach (var (key, shown) in new[] { (PhysicalKey.ControlLeft, "Left Ctrl"), (PhysicalKey.ShiftRight, "Right Shift") }) {
            Listen();
            window.KeyPressQwerty(key, key == PhysicalKey.ControlLeft ? RawInputModifiers.Control : RawInputModifiers.Shift);
            window.KeyReleaseQwerty(key, RawInputModifiers.None);
            Setup.Settle();
            Assert.True(forge.Hotkeys.Capture == null, forge.Hotkeys.Capture?.ErrorText);
            Assert.Equal(shown, Row().KeyText);
        }
        Listen();
        var note = window.Named<Border>("CaptureNote");
        Assert.Contains("Ctrl, Shift or Alt alone", note.Named<TextBlock>("Allowed").Text);
        // Every button is whole and inside the window, and the text beside them is not squeezed.
        var area = new Rect(window.ClientSize);
        var buttons = note.Seen<Button>().ToList();
        Assert.All(buttons, b => Assert.True(area.Contains(new Rect(b.TranslatePoint(default, window)!.Value, b.Bounds.Size)) && b.Bounds.Width >= b.DesiredSize.Width - b.Margin.Left - b.Margin.Right - 1, b.Content + ""));
        Assert.True(note.Named<TextBlock>("Allowed").Bounds.Width > 380, "" + note.Named<TextBlock>("Allowed").Bounds.Width);
        Hands.Click(window, buttons.Single(b => Equals(b.Content, "Use Backspace")));
        Assert.Null(forge.Hotkeys.Capture);
        Assert.Equal("Backspace", Row().KeyText);
        string set = File.ReadAllText(file);
        Assert.Contains("BACK", set.ToUpperInvariant());

        Listen();
        Hands.Press(window, PhysicalKey.Backspace);
        Assert.Null(forge.Hotkeys.Capture);
        Assert.Equal("Off", Row().KeyText);
        Assert.NotEqual(set, File.ReadAllText(file));
        window.Close();
    }

    [AvaloniaFact]
    public void A_mod_that_does_not_read_them_is_not_offered_them() {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(ForgeLink.Hotkeys);
        Setup.Settle();
        Key(forge, Menu).Listen();
        Setup.Settle();
        window.KeyPressQwerty(PhysicalKey.ControlLeft, RawInputModifiers.Control);
        window.KeyReleaseQwerty(PhysicalKey.ControlLeft, RawInputModifiers.None);
        Setup.Settle();
        Assert.NotNull(forge.Hotkeys.Capture);
        Assert.Null(forge.Hotkeys.Capture.ErrorText);
        Assert.DoesNotContain(window.Named<Border>("CaptureNote").Seen<Button>(), b => Equals(b.Content, "Use Backspace"));
        window.Close();
    }
}
