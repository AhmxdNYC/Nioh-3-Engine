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
        bool faded = false;  // heard from the light itself: on a busy machine the whole fade can go by while one frame is drawn
        glow.PropertyChanged += (_, e) => faded |= e.Property == Visual.OpacityProperty && glow.IsLit && glow.Opacity is > 0.02 and < 0.98;
        while (glow.IsLit && DateTime.UtcNow < ends) {
            await Task.Delay(30, TestContext.Current.CancellationToken);
            Drawn();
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
    /// <summary>An archive program deletes what it unpacked as soon as the drop is over; the import begins later.</summary>
    [AvaloniaFact]
    public void Files_out_of_an_archive_program_may_be_gone_right_after_the_drop() {
        var (window, forge) = Setup.Open();
        string folder = Directory.CreateDirectory(Path.Combine(Path.GetTempPath(), "7zO-forge-app-" + Guid.NewGuid().ToString("N"))).FullName, file = Path.Combine(folder, "FromArchive.asi");
        File.Copy(forge.Game.Download("FromArchive.asi"), file);
        var data = new DataTransfer();
        data.Add(DataTransferItem.CreateFile(window.StorageProvider.TryGetFileFromPathAsync(new Uri(file)).GetAwaiter().GetResult()!));
        forge.Hold();
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        window.DragDrop(new Point(610, 400), RawDragEventType.Drop, data, DragDropEffects.Copy);
        Directory.Delete(folder, true);
        forge.LetGo();
        Setup.Settle();
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "FromArchive.asi.shrine-off")), forge.Screens.Message);
        Assert.Equal(("Release to install", false), (window.Named<TextBlock>("DropText").Text, window.Named<Control>("DropSign").IsVisible));
        window.Close();
    }

    /// <summary>What Avalonia makes of a drop out of Explorer's view into a zip: a name with folders, contents, and no path. Its interface may
    /// not be written out by hand, so it is made here while the test runs.</summary>
    public class InZip : System.Reflection.DispatchProxy {
        string name = "";
        string? text;
        public int Opened, Ended;
        public static InZip Of(string name, string? text) {
            var made = (InZip)(object)Create<IStorageFile, InZip>();
            (made.name, made.text) = (name, text);
            return made;
        }
        protected override object? Invoke(System.Reflection.MethodInfo? method, object?[]? args) {
            switch (method!.Name) {
                case "get_Name": return name;
                case "get_Path": return new Uri("virtual-file:///" + Uri.EscapeDataString(name));
                case "Dispose": Ended++; return null;
                case "OpenReadAsync":
                    Opened++;
                    if (Ended > 0 || text == null) throw new InvalidOperationException("closed");
                    return Task.FromResult<Stream>(new MemoryStream(System.Text.Encoding.UTF8.GetBytes(text)));
                default: throw new NotSupportedException(method.Name);
            }
        }
    }

    static void DropOutOfZip(MainWindow window, params InZip[] files) {
        var data = new DataTransfer();
        foreach (var file in files) data.Add(DataTransferItem.CreateFile((IStorageFile)(object)file));
        window.DragDrop(new Point(610, 400), RawDragEventType.DragOver, data, DragDropEffects.Copy);
        window.DragDrop(new Point(610, 400), RawDragEventType.Drop, data, DragDropEffects.Copy);
    }

    [AvaloniaFact]
    public void Files_out_of_Explorers_zip_view_are_installed() {
        var (window, forge) = Setup.Open();
        InZip[] files = [InZip.Of("Zipped.asi", "MZ one"), InZip.Of("Zipped data\\deep\\look.txt", "deep")];
        forge.Hold();
        DropOutOfZip(window, files);
        Assert.All(files, f => Assert.Equal((1, 1), (f.Opened, f.Ended)));  // read and given back before the drop is over
        forge.LetGo();
        Setup.Settle();
        Assert.Equal("MZ one", File.ReadAllText(Path.Combine(forge.Game.Folder, "Zipped.asi.shrine-off")));
        Assert.Contains(Directory.GetFiles(forge.Game.Folder, "look.txt", SearchOption.AllDirectories), f => f.EndsWith(Path.Combine("Zipped data", "deep", "look.txt")));
        Assert.NotEqual(Tone.Warn, forge.Screens.Import!.Tone);
        Assert.Equal(("Release to install", false), (window.Named<TextBlock>("DropText").Text, window.Named<Control>("DropSign").IsVisible));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData("..\\Bad.asi", "MZ", "safe file name")]
    [InlineData("Locked.asi", null, "could not be read")]
    public void A_drop_that_brings_nothing_usable_says_so(string name, string? text, string says) {
        var (window, forge) = Setup.Open();
        InZip[] files = [InZip.Of("Fine.asi", "MZ"), InZip.Of(name, text)];
        DropOutOfZip(window, files);
        Setup.Settle();
        Assert.All(files, f => Assert.Equal(1, f.Ended));
        Assert.Contains(says, forge.Screens.Message);
        Assert.True(window.Shows("Could not import dropped item"));
        Assert.Empty(Directory.GetFiles(forge.Game.Folder, "Fine.asi*", SearchOption.AllDirectories));
        window.Close();
    }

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
    public void The_open_tab_of_an_outfit_is_remembered() {
        var (window, outfit) = Outfit();
        ClickText(window, "Body");
        void Again() {
            outfit.FlipDetails();
            Setup.Settle();
            Assert.DoesNotContain(window.Seen<Button>(), b => b.Name == "BodyTab");
            outfit.FlipDetails();
            Setup.Settle();
        }
        Again();
        Assert.False(SaysWhat(window));
        Assert.True(window.Shows("Neck"));
        ClickText(window, "Outfit");
        Again();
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
