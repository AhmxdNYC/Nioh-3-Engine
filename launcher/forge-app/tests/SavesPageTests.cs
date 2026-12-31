using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>The Saves page on made-up saves. Without those no page opens at all (Isolation.Saves).</summary>
public class SavesPageTests {
    const string First = "Before the twins", Second = "Pre-DLC2";

    static (MainWindow Window, Desk Forge, SavesView View) Open(bool tidy = false, bool open = true, bool saves = true, double width = 1280, double height = 800) {
        var (window, forge) = Setup.Open(width, height, tidy, open);
        if (!saves) forge.Game.ForgetSaves();
        forge.Shell.Go(ForgeLink.Saves);
        Setup.Settle();
        return (window, forge, window.Named<SavesView>("SavesPage"));
    }

    /// <summary>Opens the page with two snapshots on it.</summary>
    internal static void WithSnapshots(Desk forge) {
        forge.Shell.Go(ForgeLink.Saves);
        Setup.Settle();
        foreach (string name in new[] { First, Second }) {
            forge.Shell.Saves.NewName = name;
            forge.Shell.Saves.Take();
            Setup.Settle();
        }
        Assert.Equal(2, forge.Shell.Saves.Snapshots.Count);
    }

    static Button Button(SavesView view, string name) => view.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);
    static List<string> Files(string folder) => !Directory.Exists(folder) ? [] : [.. Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Order(StringComparer.Ordinal).Select(p => Path.GetRelativePath(folder, p) + " " + Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(p))))];
    static string Everything(Desk forge) => string.Join("\n", [.. Files(forge.Game.SaveRoot), "-", .. Files(forge.Game.SaveLibrary), "-", .. Files(forge.Game.Snapshots)]);
    static string Live(Desk forge) => Path.Combine(forge.Game.SaveRoot, "10000000000000001", "SAVEDATA00", "SAVEDATA.BIN");
    internal static void Answer(MainWindow window, string button) => Hands.Click(window, window.Dialogs.Seen<QuestionCard>().Single().Named<Button>(button));

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_saves_the_slots_and_the_library_are_shown_and_opened(bool tidy) {
        var (window, forge, view) = Open(tidy);
        var page = forge.Shell.Saves;
        Assert.StartsWith(forge.Game.SaveRoot, page.FolderText);
        Assert.Equal(["Character Save Slot 1", "Character Save Slot 2", "System Settings Save", "Game Auto-Backup (03)"], page.Slots.Select(s => s.Name).OrderBy(n => n[0] == 'G' ? 3 : n[0] == 'S' ? 2 : 1).ThenBy(n => n));
        Assert.All(page.Slots, s => Assert.True(view.Shows(s.Name) && view.Shows(s.Text) && view.Shows(s.Size) && view.Shows("Steam account folder: " + s.AccountText)));
        Assert.Equal([("Main story", true), ("Ninja build", false)], page.LibrarySlots.Select(s => (s.Name, s.Active)).Order());
        Assert.Single(view.Named<ItemsControl>("Library").Seen<TextBlock>(), t => t.Text == "Active");
        foreach (string text in new[] { page.GameText, page.FolderText, page.SnapshotText, page.NoSnapshotsText }) Assert.True(view.Shows(text));
        Assert.False(view.Named<Control>("Locked").IsEffectivelyVisible);

        int opened = Pretend.Opened.Count;
        Hands.Click(window, view.Named<Button>("OpenSaves"));
        Hands.ClickFar(window, Button(view, "Open the folder of Character Save Slot 1"));
        Hands.ClickFar(window, view.Named<Button>("OpenLibrary"));
        Assert.Equal([forge.Game.SaveRoot, Path.GetDirectoryName(Live(forge)), forge.Game.SaveLibrary], Pretend.Opened.Skip(opened));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_snapshot_is_taken_opened_exported_and_deleted(bool tidy) {
        var (window, forge, view) = Open(tidy);
        var live = Files(forge.Game.SaveRoot);
        view.Named<TextBox>("NewName").BringIntoView();
        view.Named<TextBox>("NewName").Focus();
        window.KeyTextInput("  Before  Respec ");
        Hands.ClickFar(window, view.Named<Button>("Take"));
        var row = Assert.Single(forge.Shell.Saves.Snapshots);
        Assert.Equal("Before Respec", row.Name);
        Assert.StartsWith("Saved snapshot \"Before Respec\"", forge.Screens.Message);
        Assert.True(string.IsNullOrEmpty(view.Named<TextBox>("NewName").Text));
        Assert.True(view.Shows(row.Name) && view.Shows(row.Text));
        Assert.Equal(live, Files(Path.Combine(row.Folder, "Savedata")));

        int opened = Pretend.Opened.Count;
        Hands.ClickFar(window, Button(view, "Open the folder of Before Respec"));
        Assert.Equal(row.Folder, Pretend.Opened.Skip(opened).Single());

        // The file dialog itself: FileDialogTests. Here its answer.
        string before = Everything(forge);
        Hands.ClickFar(window, Button(view, "Export Before Respec"));
        FileDialogTests.Close(window);
        Assert.Equal(before, Everything(forge));
        Assert.True(Button(view, "Export Before Respec").IsFocused);
        string zip = Path.Combine(forge.Game.Outside, "saves.zip");
        Hands.ClickFar(window, Button(view, "Export Before Respec"));
        FileDialogTests.SaveAs(window, zip);
        Assert.Equal("Exported save snapshot to saves.zip.", forge.Screens.Message);
        using (var packed = ZipFile.OpenRead(zip)) Assert.Equal(live.Count, packed.Entries.Count(e => e.FullName.EndsWith(".BIN")));

        Hands.ClickFar(window, Button(view, "Export Before Respec"));
        File.WriteAllText(zip, "something else");
        FileDialogTests.SaveAs(window, zip);
        Answer(window, "No");  // back to the dialog
        Assert.Equal("something else", File.ReadAllText(zip));
        FileDialogTests.SaveAs(window, zip);
        Answer(window, "Yes");
        using (var packed = ZipFile.OpenRead(zip)) Assert.Equal(live.Count, packed.Entries.Count(e => e.FullName.EndsWith(".BIN")));

        Hands.ClickFar(window, Button(view, "Delete Before Respec"));
        Answer(window, "No");
        Assert.Equal(before, Everything(forge));
        Hands.ClickFar(window, Button(view, "Delete Before Respec"));
        Answer(window, "Yes");
        Assert.Empty(forge.Shell.Saves.Snapshots);
        Assert.False(Directory.Exists(row.Folder));
        Assert.Equal(live, Files(forge.Game.SaveRoot));
        Assert.True(view.Shows(forge.Shell.Saves.NoSnapshotsText));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_snapshot_is_restored_after_a_question_and_a_backup(bool tidy) {
        var (window, forge, view) = Open(tidy);
        WithSnapshots(forge);
        var old = Files(forge.Game.SaveRoot);
        File.WriteAllText(Live(forge), "made up: played on");
        var played = Files(forge.Game.SaveRoot);
        string before = Everything(forge);
        Hands.ClickFar(window, Button(view, "Restore " + First));
        Answer(window, "No");
        Assert.Equal(before, Everything(forge));
        Assert.True(Button(view, "Restore " + First).IsFocused);
        Hands.ClickFar(window, Button(view, "Restore " + First));
        Answer(window, "Yes");
        Assert.StartsWith("Restored \"" + First + "\"", forge.Screens.Message);
        Assert.Equal(old, Files(forge.Game.SaveRoot));
        var backup = Assert.Single(forge.Shell.Saves.Snapshots, s => s.Name == "Auto-backup before restore");
        Assert.True(view.Shows(backup.Name));
        Assert.Equal(played, Files(Path.Combine(backup.Folder, "Savedata")));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_slot_of_the_library_is_switched_after_a_question_and_a_backup(bool tidy) {
        var (window, forge, view) = Open(tidy);
        string before = Everything(forge), slot = Path.Combine(forge.Game.SaveLibrary, "slots", "Ninja build", "data", "Savedata", "10000000000000001", "SAVEDATA00", "SAVEDATA.BIN");
        byte[] live = File.ReadAllBytes(Live(forge));
        Hands.ClickFar(window, Button(view, "Switch to Ninja build"));
        Answer(window, "No");
        Assert.Equal(before, Everything(forge));
        Hands.ClickFar(window, Button(view, "Switch to Ninja build"));
        Answer(window, "Yes");
        Assert.StartsWith("Switched live saves to library slot \"Ninja build\"", forge.Screens.Message);
        Assert.Equal(File.ReadAllBytes(slot), File.ReadAllBytes(Live(forge)));
        Assert.Equal("Ninja build", Assert.Single(forge.Shell.Saves.LibrarySlots, s => s.Active).Name);
        var backup = Assert.Single(forge.Shell.Saves.Snapshots);
        Assert.Equal(live, File.ReadAllBytes(Path.Combine(backup.Folder, "Savedata", "10000000000000001", "SAVEDATA00", "SAVEDATA.BIN")));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void While_the_game_runs_only_a_backup_can_be_made(bool tidy) {
        var (window, forge, view) = Open(tidy);
        WithSnapshots(forge);
        string live = string.Join("\n", Files(forge.Game.SaveRoot)), library = string.Join("\n", Files(forge.Game.SaveLibrary));
        ShellTests.WithGame([4242], () => {
            Hands.Click(window, view.Named<Button>("Again"));
            Assert.True(view.Shows("Nioh 3 running · Restore locked (backup OK)"));
            Assert.True(view.Named<Control>("Locked").IsEffectivelyVisible);
            var off = view.Seen<Button>().Where(b => !b.IsEffectivelyEnabled).Select(b => b.Content as string).ToList();
            Assert.Equal(["Restore", "Restore", "Switch to slot", "Switch to slot"], off.Order());
            forge.Shell.Saves.Snapshots[0].Restore();
            forge.Shell.Saves.LibrarySlots[1].Switch();
            Setup.Settle();
            Assert.False(window.Dialogs.IsOpen);
            Hands.ClickFar(window, view.Named<Button>("Take"));
            Assert.Equal(3, forge.Shell.Saves.Snapshots.Count);
        });
        Hands.ClickFar(window, view.Named<Button>("Again"));
        Hands.ClickFar(window, Button(view, "Restore " + First));  // the game starts while the question is open
        ShellTests.WithGame([4242], () => {
            Answer(window, "Yes");
            Assert.Contains("Close Nioh 3 before restoring", forge.Screens.Message);
        });
        Assert.Equal(live, string.Join("\n", Files(forge.Game.SaveRoot)));
        Assert.Equal(library, string.Join("\n", Files(forge.Game.SaveLibrary)));
        window.Close();
    }

    [AvaloniaFact]
    public void A_copy_that_runs_is_shown_and_locks_the_others() {
        var (window, forge, view) = Open();
        WithSnapshots(forge);
        view.Named<Button>("Take").Focus(NavigationMethod.Directional);
        forge.Hold();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(view.Named<Control>("Working").IsEffectivelyVisible);
        Assert.False(view.Named<Control>("State").IsEffectivelyVisible);
        string[] free = ["Refresh", "Open folder", "Open", "Open library"];
        Assert.All(view.Seen<Button>(), b => Assert.Equal(free.Contains(b.Content as string), b.IsEffectivelyEnabled));
        var meanwhile = window.FocusManager!.GetFocusedElement() as Control;
        Assert.True(meanwhile is { IsEffectivelyEnabled: true, IsEffectivelyVisible: true } and not Window, "the keyboard is somewhere");
        forge.LetGo();
        Assert.Equal(3, forge.Shell.Saves.Snapshots.Count);
        Assert.True(view.Named<Control>("State").IsEffectivelyVisible);
        Assert.True(view.Named<Button>("Take").IsFocused);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(true)]
    [InlineData(false)]
    public void Without_saves_or_a_game_folder_every_list_says_why_it_is_empty(bool open) {
        var (window, forge, view) = Open(open: open, saves: false);
        var page = forge.Shell.Saves;
        foreach (string text in new[] { page.NoSlotsText, page.NoSnapshotsText, page.NoLibraryText, page.FolderText }) Assert.True(view.Shows(text), text);
        Assert.False(view.Named<Button>("Take").IsEffectivelyEnabled);
        Assert.False(view.Named<Button>("OpenSaves").IsEffectivelyEnabled);
        Hands.ClickFar(window, view.Named<Button>("OpenLibrary"));
        Assert.StartsWith("In-game Save Manager library will appear", forge.Screens.Message);
        view.Named<TextBox>("NewName").Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Empty(page.Snapshots);
        window.Close();
    }

    [AvaloniaFact]
    public void A_backup_that_is_not_whole_is_refused_and_said() {
        var (window, forge, view) = Open();
        WithSnapshots(forge);
        string live = string.Join("\n", Files(forge.Game.SaveRoot));
        File.Delete(Directory.GetFiles(forge.Shell.Saves.Snapshots.First(s => s.Name == First).Folder, "*.BIN", SearchOption.AllDirectories)[0]);
        Hands.ClickFar(window, Button(view, "Restore " + First));
        Answer(window, "Yes");
        Assert.Contains("The backup \"" + First + "\"", forge.Screens.Message);
        Assert.Equal(live, string.Join("\n", Files(forge.Game.SaveRoot)));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(1280, 800)]
    [InlineData(1000, 640)]
    public void A_player_with_only_a_pad_takes_restores_and_deletes(double width, double height) {
        var (window, forge, view) = Open(width: width, height: height);
        string? Here() => window.FocusManager!.GetFocusedElement() is Control c ? AutomationProperties.GetName(c) ?? c.Name : null;
        void Until(string there, PhysicalKey key) { for (int i = 0; i < 25 && Here() != there; i++) Hands.Press(window, key); Assert.Equal(there, Here()); }
        Hands.Press(window, PhysicalKey.ArrowDown);  // nothing had the keyboard: it starts somewhere in sight
        Assert.NotNull(Here());
        view.Named<Button>("Again").Focus(NavigationMethod.Directional);
        Until("Take", PhysicalKey.ArrowDown);
        Until("Label of the new snapshot", PhysicalKey.ArrowLeft);
        window.KeyTextInput("Pad");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Pad", Assert.Single(forge.Shell.Saves.Snapshots).Name);
        Assert.Equal("Label of the new snapshot", Here());
        Hands.Press(window, PhysicalKey.ArrowDown);
        Until("Restore Pad", PhysicalKey.ArrowLeft);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(window.Dialogs.IsOpen);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Equal("Restore Pad", Here());
        Hands.Press(window, PhysicalKey.Enter);
        for (int i = 0; i < 4 && Here() != "Yes"; i++) Hands.Press(window, PhysicalKey.Tab);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal(2, forge.Shell.Saves.Snapshots.Count);
        Assert.Equal("Restore Pad", Here());
        Until("Delete Pad", PhysicalKey.ArrowRight);
        Hands.Press(window, PhysicalKey.Enter);
        for (int i = 0; i < 4 && Here() != "Yes"; i++) Hands.Press(window, PhysicalKey.Tab);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Auto-backup before restore", Assert.Single(forge.Shell.Saves.Snapshots).Name);
        Assert.Equal("Delete Auto-backup before restore", Here());  // its row is gone: the next one, same place
        Assert.Contains(":focus-visible", ((Control)window.FocusManager!.GetFocusedElement()!).Classes);
        window.Close();
    }

    /// <summary>The player has gone on after the backups: slots they do not have, all newer.</summary>
    internal static void NewSlots(Desk forge, int count) {
        for (int i = 0; i < count; i++) {
            string folder = Directory.CreateDirectory(Path.Combine(forge.Game.SaveRoot, "10000000000000001", i == 0 ? "RECENT_BACKUP_07" : $"SAVEDATA{i + 1:00}")).FullName;
            File.WriteAllText(Path.Combine(folder, "SAVEDATA.BIN"), "made up: new " + i);
            File.SetLastWriteTimeUtc(Path.Combine(folder, "SAVEDATA.BIN"), DateTime.UtcNow.AddMinutes(5));
        }
    }

    [AvaloniaTheory]
    [InlineData(1280, 800, 3)]
    [InlineData(1000, 640, 3)]
    [InlineData(1000, 640, 60)]
    public void The_restore_question_names_the_slots_it_removes_and_all_of_it_can_be_read(double width, double height, int slots) {
        var (window, forge) = Setup.Open(width, height);
        WithSnapshots(forge);
        NewSlots(forge, slots);
        forge.Shell.Saves.Snapshots[0].Restore();
        Setup.Settle();
        var card = window.Dialogs.Seen<QuestionCard>().Single();
        var asked = (ForgeQuestion)card.DataContext!;
        Assert.Contains("This removes ", asked.Text);
        Assert.Contains("Character Save Slot 3", asked.Text);
        Assert.Contains("Game Auto-Backup (07)", asked.Text);
        Assert.Contains("newer than this backup", asked.Text);
        Assert.True(card.Shows(asked.Text), "the words of the core as they are");
        var frame = card.Seen<Border>().First();
        Assert.True(new Rect(window.ClientSize).Contains(new Rect(frame.TranslatePoint(default, window)!.Value, frame.Bounds.Size)), "the whole question is in the window");
        var words = card.Named<ScrollViewer>("Words");
        bool cut = words.Extent.Height > words.Viewport.Height + 1;
        Assert.Equal(slots > 10, cut);
        if (cut) {
            Assert.True(card.Named<Button>("No").IsFocused);
            Hands.Press(window, PhysicalKey.ArrowUp);
            Assert.True(words.IsFocused);
            for (int i = 0; i < 60 && words.IsFocused; i++) Hands.Press(window, PhysicalKey.ArrowDown);
            Assert.Equal(words.Extent.Height - words.Viewport.Height, words.Offset.Y, 1.0);
            Assert.True(card.Named<Button>("No").IsFocused || card.Named<Button>("Yes").IsFocused);
        } else Assert.False(words.Focusable);
        string before = Everything(forge);
        Answer(window, "No");
        Assert.Equal(before, Everything(forge));
        window.Close();
    }
}
