using System;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Input.Raw;
using Avalonia.Platform.Storage;
using Avalonia.VisualTree;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Dropped files, the notes above the list, the light on a row, and the details of an outfit.</summary>
public class NoteTests {
    static void ClickText(MainWindow window, string text) => Hands.Click(window, window.Seen<Button>().First(b => Equals(b.Content, text)));

    static async Task<DataTransfer> Files(MainWindow window, string path) {
        var data = new DataTransfer();
        data.Add(DataTransferItem.CreateFile((await window.StorageProvider.TryGetFileFromPathAsync(path))!));
        return data;
    }

    [AvaloniaFact]
    public async Task Files_held_over_the_window_say_so_and_are_installed_when_let_go() {
        var (window, forge) = Setup.Open();
        var sign = window.Named<Border>("DropSign");
        var data = await Files(window, forge.Game.Download("DroppedMod.asi"));
        window.DragDrop(new Point(600, 400), RawDragEventType.DragEnter, data, DragDropEffects.Copy);
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        Assert.True(sign.IsVisible);
        window.DragDrop(new Point(610, 400), RawDragEventType.DragLeave, data, DragDropEffects.Copy);
        Assert.False(sign.IsVisible);
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        window.DragDrop(new Point(610, 400), RawDragEventType.Drop, data, DragDropEffects.Copy);
        Assert.False(sign.IsVisible);
        Setup.Settle();
        Assert.Contains(forge.Rows, r => r.File == "DroppedMod.asi" && !r.On);
        Assert.NotEmpty(Directory.GetFiles(forge.Game.Folder, "DroppedMod.asi*"));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("LOUD MOD.ASI", "LOUD MOD.ASI")]
    [InlineData("LOUD PACK.ZIP", "Inside.ASI")]
    [InlineData("LOUD PLUGIN.DLL", "LOUD PLUGIN.DLL")]
    public async Task A_name_in_capitals_is_dropped_like_any_other(string name, string lands) {
        var (window, forge) = Setup.Open();
        string file = forge.Game.Download(name);
        if (name.EndsWith("ZIP")) {
            File.Delete(file);
            using var zip = System.IO.Compression.ZipFile.Open(file, System.IO.Compression.ZipArchiveMode.Create);
            System.IO.Compression.ZipFileExtensions.CreateEntryFromFile(zip, forge.Game.Download(lands), lands);
        }
        var data = await Files(window, file);
        window.DragDrop(new Point(600, 400), RawDragEventType.DragEnter, data, DragDropEffects.Copy);
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        Assert.True(window.Named<Border>("DropSign").IsVisible);
        window.DragDrop(new Point(610, 400), RawDragEventType.Drop, data, DragDropEffects.Copy);
        Setup.Settle();
        Assert.NotEqual(Tone.Warn, forge.Screens.Import!.Tone);
        Assert.NotEmpty(Directory.GetFiles(forge.Game.Folder, lands + "*", SearchOption.AllDirectories));
        window.Close();
    }

    [AvaloniaFact]
    public async Task Without_a_game_folder_the_window_takes_no_files() {
        var (window, forge) = Setup.Open(open: false);
        var sign = window.Named<Border>("DropSign");
        var data = await Files(window, forge.Game.Download("DroppedMod.asi"));
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        Assert.False(sign.IsVisible);
        window.DragDrop(new Point(610, 400), RawDragEventType.Drop, data, DragDropEffects.Copy);
        Setup.Settle();
        Assert.Null(forge.Screens.Import);
        Assert.Empty(Directory.GetFiles(forge.Game.Folder, "DroppedMod.asi*"));
        window.Close();
    }

    [AvaloniaFact]
    public void The_result_of_an_install_goes_by_itself_and_waits_under_the_mouse() {
        var (window, forge) = Setup.Open();
        forge.Shell.InstallFiles([forge.Game.Download("New Mod.asi")]);
        Setup.Settle();
        var note = window.Named<ImportNoteView>("ImportNote");
        Assert.True(window.Shows("Imported cleanly (starts Off — toggle On when ready)"));
        note.Pass(TimeSpan.FromSeconds(7));
        window.MouseMove(Hands.Middle(window, note));
        note.Pass(TimeSpan.FromSeconds(7));
        Assert.NotNull(forge.Screens.Import);
        window.MouseMove(new Point(5, 5));
        note.Pass(TimeSpan.FromSeconds(2));
        Assert.Null(forge.Screens.Import);
        Setup.Settle();
        Assert.False(note.IsVisible);

        forge.Shell.InstallFiles([forge.Game.At("not-there.zip")]);  // the next one starts with the full time
        Setup.Settle();
        Assert.True(note.SecondsLeft > 7);
        Assert.True(window.Shows("Could not import dropped item"));
        ClickText(window, "Dismiss");
        Assert.Null(forge.Screens.Import);
        window.Close();
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task A_warning_leads_to_its_mod_and_the_light_fades() {
        var (window, forge) = Setup.Open(1000, 640);
        forge.OpenAll();
        forge.Group("Other mods").Warning.Go();  // far below the edge of the screen
        Setup.Settle();
        var list = window.Named<ScrollViewer>("Library");
        var glow = window.Seen<Glow>().Single(g => g.IsLit);
        var row = (Control)glow.Parent!;
        double top = row.TranslatePoint(default, list)!.Value.Y;
        Assert.InRange(top, 0, list.Viewport.Height - row.Bounds.Height + 1);
        Assert.True(list.Offset.Y > 0);
        Assert.True(row.IsFocused);
        double Drawn() { window.CaptureRenderedFrame()?.Dispose(); return glow.Opacity; }
        Assert.Equal(1, Drawn());
        var ends = DateTime.UtcNow + Glow.Life + TimeSpan.FromSeconds(3);
        bool faded = false;
        while (glow.IsLit && DateTime.UtcNow < ends) {
            await Task.Delay(30, TestContext.Current.CancellationToken);
            faded |= Drawn() is > 0.02 and < 0.98;
        }
        Assert.True(faded, "it fades and does not just go");
        Assert.False(glow.IsLit);
        Assert.Equal(0, Drawn(), 0.05);

        forge.Group("Other mods").Warning.Go();  // and lights up again
        Setup.Settle();
        Assert.True(Drawn() > 0.9);
        window.Close();
    }

    const string Replaces = "Heir's Shinobi Garment / Shadowstep Vest / Thief's Cuirass";
    static bool SaysWhat(MainWindow window) => window.Seen<TextBlock>().Any(t => t.Text?.StartsWith("Replaces: " + Replaces) == true);
    static OutfitBodyPart Part(ModRow outfit, string name) => outfit.Details.Body.Groups.SelectMany(g => g.Parts).First(p => p.Name == name);

    static (MainWindow, ModRow) Outfit(bool tidy = false) {
        var (window, forge) = Setup.Open(height: 1400, tidy: tidy);
        forge.OpenGroup("Modded Outfits");
        var outfit = forge.Row("Crimson Kimono");
        outfit.FlipDetails();
        Setup.Settle();
        return (window, outfit);
    }

    static Button Named(MainWindow window, string name) => window.Seen<Button>().First(b => AutomationProperties.GetName(b) == name);

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_outfit_has_a_tab_for_the_body(bool tidy) {
        var (window, outfit) = Outfit(tidy);
        Assert.True(SaysWhat(window));
        ClickText(window, "Body");
        Assert.False(SaysWhat(window));
        Assert.Null(outfit.Details.Body.Warning);
        Hands.Click(window, Named(window, "Neck: Hide"));
        Assert.Equal("Hide", Part(outfit, "Neck").Modes[Part(outfit, "Neck").Selected]);
        Assert.Contains("on", Named(window, "Neck: Hide").Classes);
        Assert.DoesNotContain("on", Named(window, "Neck: Auto").Classes);
        Hands.Click(window, Named(window, "Hands: Show"));
        Assert.Contains(window.Seen<Button>(), b => Equals(b.Content, "Body · 2"));
        Hands.Click(window, Named(window, "Neck: Reset"));
        Assert.Equal(0, Part(outfit, "Neck").Selected);
        ClickText(window, "Reset all to mod default");
        Assert.False(outfit.Details.Body.CanResetAll);
        ClickText(window, "Outfit");
        Assert.True(SaysWhat(window));
        window.Close();
    }

    [AvaloniaFact]
    public void The_unknown_body_parts_are_closed_until_asked_for() {
        var (window, _) = Outfit();
        ClickText(window, "Body");
        Assert.False(window.Shows("Other (bit 7)"));
        window.Seen<Button>().First(b => b.IsEffectivelyVisible && AutomationProperties.GetName(b)?.StartsWith("Advanced: body rows") == true).Focus();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(window.Shows("Other (bit 7)"));
        window.Close();
    }

    [AvaloniaFact]
    public void The_icon_in_the_details_is_a_button() {
        var (window, outfit) = Outfit();
        Hands.Click(window, Named(window, "Change icon"));
        Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "⚔️")));
        Assert.Equal("⚔️", outfit.Details.Icon);
        Assert.Contains(Named(window, "Change icon").Seen<TextBlock>(), t => t.Text == "⚔️");
        Assert.True(Named(window, "Change icon").IsFocused);
        window.Close();
    }

    [AvaloniaFact]
    public void Other_mods_have_no_tabs() {
        var (window, forge) = Setup.Open();
        forge.OpenGroup("Extras Pack");
        forge.Row("Boss Replay").FlipDetails();
        Setup.Settle();
        Assert.DoesNotContain(window.Seen<Button>(), b => b.Name == "BodyTab");
        window.Close();
    }
}
