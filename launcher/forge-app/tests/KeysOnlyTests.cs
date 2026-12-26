using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Everything can be reached with the arrow keys alone: a handheld has no Tab key.</summary>
public class KeysOnlyTests {
    static readonly PhysicalKey[] Arrows = [PhysicalKey.ArrowUp, PhysicalKey.ArrowDown, PhysicalKey.ArrowLeft, PhysicalKey.ArrowRight];

    static bool CanHaveKeyboard(InputElement c) => c.Focusable && c.IsEffectivelyVisible && c.IsEffectivelyEnabled && KeyboardNavigation.GetIsTabStop(c);

    static string Called(InputElement c) => c.GetType().Name + " " + (AutomationProperties.GetName(c) ?? (c as ContentControl)?.Content as string ?? c.Name) + " in " + ((c.DataContext as ModRow)?.Name ?? (c.DataContext as SettingRow)?.Name ?? (c.DataContext as HotkeyRow)?.Name);

    /// <summary>What the arrows do not reach, starting at the control that has the keyboard.</summary>
    static List<string> Missed(MainWindow window, Avalonia.Visual within) {
        var start = Assert.IsAssignableFrom<InputElement>(window.FocusManager!.GetFocusedElement());
        var seen = new HashSet<InputElement> { start };
        var next = new Queue<InputElement>([start]);
        while (next.TryDequeue(out var from))
            foreach (var key in Arrows) {
                from.Focus(NavigationMethod.Directional);
                Hands.Press(window, key);
                if (!ReferenceEquals(within, window)) Assert.True(((Control)within).IsKeyboardFocusWithin, key + " left the dialog from " + Called(from));
                if (window.FocusManager!.GetFocusedElement() is InputElement to && seen.Add(to)) next.Enqueue(to);
            }
        return [.. within.GetVisualDescendants().OfType<InputElement>().Where(c => CanHaveKeyboard(c) && !seen.Contains(c)).Select(Called)];
    }

    [AvaloniaFact]
    public void The_arrows_reach_everything_on_the_closed_list() {
        var (window, _) = Setup.Open(1280);
        window.Named<Button>("ExpandAll").Focus();
        Assert.Empty(Missed(window, window));
        window.Close();
    }

    [AvaloniaFact]
    public void The_arrows_reach_everything_with_groups_and_details_open_and_change_nothing() {
        var (window, forge) = Setup.Open(1280);
        window.Named<Sidebar>("Side").ShowCategories(true);
        forge.OpenAll();
        ModRow outfit = forge.Row("Crimson Kimono"), second = forge.Row("Snow Monk Robe");
        outfit.FlipDetails();
        second.FlipDetails();
        Setup.Settle();
        Hands.Click(window, Scrolled(window, window.Seen<Button>().Last(b => b.Name == "BodyTab")));
        foreach (var fold in window.Seen<Avalonia.Controls.Primitives.ToggleButton>().Where(b => b.Name == "FilesFlip").ToList()) fold.IsChecked = true;
        Setup.Settle();
        window.Named<Button>("ExpandAll").Focus();
        Assert.Empty(Missed(window, window));
        Assert.Equal(["Gold", "Long"], outfit.Details.Options.Select(o => o.Values[o.Selected]));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(SettingsPageTests.Pacing)]
    [InlineData(SettingsPageTests.Patches)]
    [InlineData(SettingsPageTests.Travel)]
    [InlineData(SettingsPageTests.Charts)]
    public void The_arrows_reach_everything_on_a_settings_page_and_change_nothing(string id) {
        var (window, forge, _) = SettingsPageTests.Open(id);
        string files = SettingsPageTests.Files(forge);
        window.Named<Button>("Advanced").Focus();
        Assert.Empty(Missed(window, window));
        Assert.Equal(files, SettingsPageTests.Files(forge));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_arrows_reach_everything_on_the_hotkeys_page_and_change_nothing(bool listening) {
        var (window, forge, _) = HotkeysPageTests.Open();
        forge.Hotkeys.SetShowDisabled(true);
        Setup.Settle();
        string files = SettingsPageTests.Files(forge);
        window.Named<Button>("Disabled").Focus();
        if (listening) {  // the arrows are keys then: nothing moves, and Escape gives them back
            HotkeysPageTests.Key(forge, HotkeysPageTests.Camera).Listen();
            Setup.Settle();
            var at = window.FocusManager!.GetFocusedElement();
            foreach (var key in Arrows) Hands.Press(window, key);
            Assert.Same(at, window.FocusManager.GetFocusedElement());
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Null(forge.Hotkeys.Capture);
        }
        Assert.Empty(Missed(window, window));
        Assert.Equal(files, SettingsPageTests.Files(forge));
        window.Close();
    }

    /// <summary>A page with nothing but what a pad sends: the arrows and the bumpers (Tab) reach all of it, and the keyboard is never nowhere.</summary>
    internal static void ReachesEverything(MainWindow window, Control page, InputElement first) {
        first.Focus(NavigationMethod.Directional);
        Assert.Empty(Missed(window, window));
        foreach (var with in new[] { RawInputModifiers.None, RawInputModifiers.Shift }) {
            first.Focus(NavigationMethod.Tab);
            var seen = new HashSet<InputElement>();
            while (window.FocusManager!.GetFocusedElement() is InputElement at && seen.Add(at)) {
                Assert.True(at != window && at.IsEffectivelyVisible, "Tab leads nowhere");
                Hands.Press(window, PhysicalKey.Tab, with);
            }
            Assert.Empty(page.GetVisualDescendants().OfType<InputElement>().Where(c => CanHaveKeyboard(c) && !seen.Contains(c)).Select(Called));
        }
    }

    [AvaloniaTheory]
    [InlineData(true, 1280, 800)]
    [InlineData(true, 1000, 640)]
    [InlineData(false, 1000, 640)]
    public void The_folders_page_is_reached_with_keys_only(bool open, double width, double height) {
        var (window, forge) = Setup.Open(width, height, open: open);
        forge.Shell.Go(ForgeLink.Folders);
        Setup.Settle();
        ReachesEverything(window, window.Named<FoldersView>("FoldersPage"), window.Named<Button>("Again", "FoldersPage"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("snapshots", 1280, 800)]
    [InlineData("snapshots", 1000, 640)]
    [InlineData("running", 1000, 640)]
    [InlineData("busy", 1000, 640)]
    [InlineData("empty", 1000, 640)]
    [InlineData("no folder", 1000, 640)]
    public void The_saves_page_is_reached_with_keys_only(string state, double width, double height) {
        var (window, forge) = Setup.Open(width, height, open: state != "no folder");
        if (state == "empty") { forge.Game.ForgetSaves(); forge.Shell.Go(ForgeLink.Saves); }
        else if (state == "no folder") forge.Shell.Go(ForgeLink.Saves);
        else SavesPageTests.WithSnapshots(forge);
        if (state == "running") ShellTests.WithGame([4242], () => { forge.Shell.Saves.Refresh(); Setup.Settle(); });
        if (state == "busy") { forge.Hold(); forge.Shell.Saves.Take(); }
        Setup.Settle();
        ReachesEverything(window, window.Named<SavesView>("SavesPage"), window.Named<Button>("Again", "SavesPage"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("plain", 1280, 800)]
    [InlineData("everything", 1280, 800)]
    [InlineData("everything", 1000, 640)]
    [InlineData("no folder", 1000, 640)]
    public void The_tools_page_is_reached_with_keys_only_and_nothing_changes(string state, double width, double height) {
        var (window, forge) = Setup.Open(width, height, open: state != "no folder");
        forge.Shell.Go(ForgeLink.Tools);
        if (state == "everything") {  // updates to install, the fields of an own program, and an open form
            ShellTests.FindUpdates(forge);
            forge.Shell.Tools.Launch.Selected = forge.Shell.Tools.Launch.Methods[^1];
            forge.Shell.Tools.Profiles[1].FlipEdit();
        }
        Setup.Settle();
        string files = SettingsPageTests.Files(forge);
        var way = forge.Shell.Tools.Launch.Selected;
        ReachesEverything(window, window.Named<ToolsView>("ToolsPage"), window.Named<Button>("CheckUpdates"));
        Assert.Equal(files, SettingsPageTests.Files(forge));
        Assert.Same(way, forge.Shell.Tools.Launch.Selected);
        window.Close();
    }

    [AvaloniaFact]
    public void The_tip_of_a_button_opens_when_the_keyboard_rests_on_it_and_goes_with_the_next_key() {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(ForgeLink.Tools);
        Setup.Settle();
        var button = window.Named<Button>("Report", "ToolsPage");
        button.Focus();  // as with the mouse: no tip
        System.Threading.Thread.Sleep(KeyTips.Rest + System.TimeSpan.FromMilliseconds(200));
        Setup.Settle();
        Assert.False(ToolTip.GetIsOpen(button));
        window.Named<Button>("SupportZip").Focus();
        button.Focus(NavigationMethod.Directional);
        System.Threading.Thread.Sleep(KeyTips.Rest + System.TimeSpan.FromMilliseconds(200));
        Setup.Settle();
        Assert.True(ToolTip.GetIsOpen(button));
        Hands.Press(window, PhysicalKey.ArrowLeft);
        Assert.False(ToolTip.GetIsOpen(button));
        window.Close();
    }

    static Control Scrolled(MainWindow window, Control what) {
        what.BringIntoView();
        Setup.Settle();
        return what;
    }

    [AvaloniaFact]
    public void Down_and_up_go_through_an_open_group_line_by_line() {
        var (window, forge) = Setup.Open(1280);
        int at = forge.Mods.Groups.ToList().FindIndex(g => g.Name == "Smooth Frames Pack");
        forge.Mods.Groups[at].Flip();
        Setup.Settle();
        string? Here() => (window.FocusManager!.GetFocusedElement() as Control)?.DataContext switch { ModRow mod => mod.Name, ModGroup group => group.Name, _ => null };
        window.GetVisualDescendants().OfType<Button>().First(b => AutomationProperties.GetName(b) == forge.Mods.Groups[at].ArrowText).Focus();
        string[] lines = [forge.Mods.Groups[at].Name, .. forge.Mods.Groups[at].Parts.SelectMany(p => p.Rows).Select(m => m.Name), forge.Mods.Groups[at + 1].Name];
        foreach (string line in lines.Skip(1)) { Hands.Press(window, PhysicalKey.ArrowDown); Assert.Equal(line, Here()); }
        foreach (string line in lines.Reverse().Skip(1)) { Hands.Press(window, PhysicalKey.ArrowUp); Assert.Equal(line, Here()); }
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("question")]
    [InlineData("text")]
    [InlineData("pack")]
    [InlineData("icon")]
    [InlineData("update")]
    [InlineData("read")]
    [InlineData("report")]
    public void The_arrows_reach_everything_in_a_dialog_and_stay_inside(string kind) {
        var (window, forge) = Setup.Open(1280);
        var dialogs = new DialogService();
        dialogs.Attach(window);
        _ = kind switch {
            "question" => dialogs.Ask(new ForgeQuestion { Title = "Sure?", Text = "Text", Yes = "Yes", OptionText = "Also this" }),
            "text" => dialogs.AskText(new ForgeTextQuestion { Title = "Name", Label = "Name", Yes = "Save", Text = "some text" }),
            "pack" => dialogs.EditPack(new ForgePackQuestion { Title = "Pack", Why = "Why", Yes = "Save", Mods = [.. Enumerable.Range(1, 20).Select(i => new ForgePackMod { File = "" + i, Text = "Mod " + i })], Name = "Pack", CanUngroup = true }),
            "icon" => dialogs.PickIcon(new ForgeIconQuestion { Title = "Icon", Current = "", Groups = [new() { Title = "One", Icons = ["⭐", "🔥", "⚡"] }, new() { Title = "Two", Icons = ["🚀", "🔧"] }] }),
            "read" => dialogs.Read(new ForgeText { Title = "Text", Text = string.Join("\n", Enumerable.Range(1, 80)) }),
            "report" => System.Threading.Tasks.Task.FromResult(ShellTests.OpenReport(window, forge).Text = "made up"),
            _ => (System.Threading.Tasks.Task)dialogs.AskUpdate(new UpdateQuestion(["One"], ["Two"], true))
        };
        Setup.Settle();
        Assert.Empty(Missed(window, window.Dialogs));
        Assert.True(window.Dialogs.IsKeyboardFocusWithin);
        window.Close();
    }

    [AvaloniaFact]
    public void A_mod_is_switched_and_its_menu_used_with_keys_only() {
        var (window, forge) = Setup.Open(1280);
        window.Named<Button>("ExpandAll").Focus();
        void Until(System.Func<bool> there, PhysicalKey key) { for (int i = 0; i < 12 && !there(); i++) Hands.Press(window, key); Assert.True(there(), key + " got there"); }
        string? Here() => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) : null;
        Hands.Press(window, PhysicalKey.ArrowDown);
        Until(() => Here() == "Show 4 mods", PhysicalKey.ArrowLeft);
        Until(() => Here() == "Show 8 mods", PhysicalKey.ArrowDown);
        Hands.Press(window, PhysicalKey.Enter);
        Until(() => Here() == "More for Extras Pack", PhysicalKey.ArrowRight);
        Until(() => Here() == "More for Boss Replay", PhysicalKey.ArrowDown);
        Until(() => Here() == "Boss Replay", PhysicalKey.ArrowLeft);
        Hands.Press(window, PhysicalKey.Space);
        Assert.False(forge.Row("Boss Replay").On);
        Until(() => Here() == "More for Boss Replay", PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Turn on", (window.FocusManager!.GetFocusedElement() as MenuItem)?.Header as string);  // the menu opens on its first line
        Hands.Press(window, PhysicalKey.ArrowDown);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.NotNull(forge.Row("Boss Replay").Details);
        Assert.Equal("More for Boss Replay", Here());
        window.Close();
    }

    /// <summary>X on the pad is the menu key.</summary>
    [AvaloniaTheory]
    [InlineData("More for Extras Pack")]
    [InlineData("Boss Replay")]
    public void The_menu_key_opens_the_menu_of_the_line(string where) {
        var (window, forge) = Setup.Open(1280);
        forge.OpenGroup("Extras Pack");
        var from = window.GetVisualDescendants().OfType<Control>().First(c => c.Focusable && AutomationProperties.GetName(c) == where);
        from.Focus();
        Hands.Press(window, PhysicalKey.ContextMenu);
        Assert.IsType<MenuItem>(window.FocusManager!.GetFocusedElement());
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(from.IsFocused);
        window.Close();
    }

    /// <summary>Tab goes through a page as it is read: line by line, in a line from the left to the right, and one column after the other.</summary>
    [AvaloniaTheory]
    [InlineData(ForgeLink.Mods, "Page")]
    [InlineData(ForgeLink.Settings, "SettingsView")]
    [InlineData(ForgeLink.Hotkeys, "HotkeysView")]
    [InlineData(ForgeLink.Saves, "SavesPage")]
    [InlineData(ForgeLink.Folders, "FoldersPage")]
    [InlineData(ForgeLink.Tools, "ToolsPage")]
    [InlineData(ForgeLink.Uninstall, "UninstallPage")]
    public void Tab_goes_through_a_page_in_reading_order(string page, string view) {
        var (window, forge) = Setup.Open(1280);
        forge.Shell.Go(page);
        if (page == ForgeLink.Mods) forge.OpenGroup("Smooth Frames Pack");
        Setup.Settle();
        var within = window.Named<Control>(view);
        var scroll = within.GetVisualDescendants().OfType<ScrollViewer>().ToList();
        InputElement? At() => window.FocusManager!.GetFocusedElement() as InputElement;
        // Where it is when nothing is scrolled.
        Avalonia.Rect Place(InputElement c) => new(c.TranslatePoint(default, within)!.Value + c.GetVisualAncestors().OfType<ScrollViewer>().Aggregate(default(Avalonia.Vector), (sum, v) => sum + v.Offset), c.Bounds.Size);
        within.GetVisualDescendants().OfType<InputElement>().First(CanHaveKeyboard).Focus(NavigationMethod.Tab);
        var wrong = new List<string>();
        var seen = new HashSet<InputElement>();
        for (var from = At()!; seen.Add(from);) {
            var was = Place(from);
            Hands.Press(window, PhysicalKey.Tab);
            if (At() is not { } to || !within.IsVisualAncestorOf(to) || seen.Contains(to)) break;
            var now = Place(to);
            bool sameLine = now.Center.Y > was.Top && now.Center.Y < was.Bottom || was.Center.Y > now.Top && was.Center.Y < now.Bottom;
            if (sameLine ? now.Left <= was.Left : now.Top < was.Top && now.Left < was.Right) wrong.Add(Called(from) + " " + was + " -> " + Called(to) + " " + now);
            from = to;
        }
        Assert.True(seen.Count > 3, "Tab went through the page");
        Assert.Empty(wrong);
        window.Close();
    }
}
