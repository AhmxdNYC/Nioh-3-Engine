using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

public class DialogTests {
    static readonly ForgeQuestion Delete = new() { Title = "Delete Boss Replay?", Text = "Its files are removed.", Yes = "Delete mod", Tone = Tone.Danger, OptionText = "Also delete BossReplay.txt" };
    static readonly ForgePackQuestion Pack = new() {
        Title = "New mod pack", Why = "Group mods.", Yes = "Create pack", Mods = [new() { File = "a", Text = "Frame Pacing" }, new() { File = "b", Text = "Combo Rank", Detail = "[in: Extras Pack]", IsIn = true }], Name = "Old name", CanUngroup = true, Check = (name, mods) => name.Length == 0 ? "Enter a pack name." : mods.Count < 2 ? "Select at least 2 mods for the Mod Pack." : null!
    };

    static (MainWindow, DialogService) Open() {
        var (window, _) = Setup.Open();
        var dialogs = new DialogService();
        dialogs.Attach(window);
        return (window, dialogs);
    }

    static T Settled<T>(Task<T> answer) {
        Setup.Settle();
        Assert.True(answer.IsCompleted, "the question is answered");
        return answer.Result;
    }

    static void ClickText(MainWindow window, string text) => Hands.Click(window, window.Dialogs.Seen<Button>().First(b => Equals(b.Content, text)));

    [AvaloniaFact]
    public void A_message_is_drawn_in_the_window_and_Enter_closes_it() {
        var (window, dialogs) = Open();
        var done = dialogs.Warn("Nioh 3 was not started", "The file is missing.");
        Setup.Settle();
        Assert.True(window.Shows("The file is missing."));
        Assert.Empty(window.OwnedWindows);
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(done.IsCompleted);
        Assert.False(window.Dialogs.IsVisible);
        window.Close();
    }

    [AvaloniaFact]
    public void Enter_on_a_new_question_changes_nothing() {
        var (window, dialogs) = Open();
        var answer = dialogs.Ask(Delete);
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.False(Settled(answer).Yes);
        window.Close();
    }

    [AvaloniaFact]
    public void Yes_brings_the_ticked_option_along() {
        var (window, dialogs) = Open();
        var answer = dialogs.Ask(Delete);
        Setup.Settle();
        Assert.Equal(Look.Find<Avalonia.Media.IBrush>("errorBgDelete"), window.Dialogs.Seen<Button>().First(b => Equals(b.Content, "Delete mod")).Background);
        Hands.Click(window, window.Dialogs.Seen<CheckBox>().Single());
        ClickText(window, "Delete mod");
        var given = Settled(answer);
        Assert.True(given.Yes && given.Option);
        window.Close();
    }

    [AvaloniaFact]
    public void Tab_stays_inside_and_the_keyboard_goes_back_afterwards() {
        var (window, dialogs) = Open();
        window.Named<Button>("ExpandAll").Focus();
        var answer = dialogs.Ask(Delete);
        Setup.Settle();
        for (int i = 0; i < 8; i++) {
            Assert.True(window.Dialogs.IsKeyboardFocusWithin);
            Hands.Press(window, PhysicalKey.Tab, i < 4 ? RawInputModifiers.None : RawInputModifiers.Shift);
        }
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        Assert.True(window.Dialogs.IsKeyboardFocusWithin);
        window.Named<TextBox>("Search").Focus();  // something behind takes it: the next key brings it back
        Hands.Press(window, PhysicalKey.Enter);
        Assert.False(answer.IsCompleted);
        Assert.True(window.Dialogs.IsKeyboardFocusWithin);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(Settled(answer).Yes);
        Assert.True(window.Named<Button>("ExpandAll").IsFocused);
        window.Close();
    }

    [AvaloniaFact]
    public void A_click_beside_the_card_reaches_nothing() {
        var (window, dialogs) = Open();
        var answer = dialogs.Ask(Delete);
        Setup.Settle();
        Hands.Click(window, window.Named<Button>("ExpandAll"));
        Assert.True(window.Shows("Expand all"));
        Assert.False(answer.IsCompleted);
        window.Close();
        Assert.False(Settled(answer).Yes);  // closing the window answers it too
    }

    [AvaloniaFact]
    public void Two_questions_are_answered_newest_first() {
        var (window, dialogs) = Open();
        var first = dialogs.Ask(Delete);
        Setup.Settle();
        var second = dialogs.Warn("Second", "On top.");
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(second.IsCompleted);
        Assert.False(first.IsCompleted);
        Assert.True(window.Dialogs.IsKeyboardFocusWithin);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.False(Settled(first).Yes);
        window.Close();
    }

    [AvaloniaFact]
    public void A_text_is_checked_before_it_is_taken() {
        var (window, dialogs) = Open();
        var answer = dialogs.AskText(new ForgeTextQuestion { Title = "New category", Label = "Category name", Yes = "Add", Text = "Taken", Check = t => t == "Taken" ? "That one exists." : null! });
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(window.Shows("That one exists."));
        Assert.False(answer.IsCompleted);
        HeadlessWindowExtensions.KeyTextInput(window, "Camera");  // the old text is selected: typing replaces it
        Hands.Press(window, PhysicalKey.Enter);
        Assert.Equal("Camera", Settled(answer));
        window.Close();
    }

    /// <summary>Ctrl + V in a text question.</summary>
    static async Task<string> Pasted(string text, bool lines) {
        var (window, dialogs) = Open();
        var answer = dialogs.AskText(new ForgeTextQuestion { Title = "Paste outfits code", Label = "Message", Yes = "Look at it", MaxLength = ShareCode.PasteMax, Lines = lines });
        Setup.Settle();
        await window.Clipboard!.SetTextAsync(text);
        Hands.Press(window, PhysicalKey.V, RawInputModifiers.Control);
        Hands.Press(window, PhysicalKey.Enter);
        string got = Settled(answer)!;
        window.Close();
        return got;
    }

    // Mod Forge 3.0.0 - 3.0.2 takes only the first line of what is pasted, so an outfit message has one line; now any message may have more.
    [AvaloniaFact]
    public async Task A_pasted_message_arrives_whole() {
        var outfits = new OutfitCode { Outfits = [new() { Name = "Red samurai", Print = 5 }] };
        string message = outfits.Message(outfits.Write(out _));
        Assert.Equal(message, await Pasted(message, false));
        Assert.Equal(message, await Pasted(message, true));
        Assert.Equal("hello", await Pasted("hello\r\n" + message, false));
        string chat = await Pasted("hello\r\n> " + message + "\n> bye", true);
        Assert.Equal("hello > " + message + " > bye", chat);
        Assert.NotNull(OutfitCode.Read(chat, out _));
    }

    [AvaloniaFact]
    public void Escape_in_a_text_question_is_no_text() {
        var (window, dialogs) = Open();
        var answer = dialogs.AskText(new ForgeTextQuestion { Title = "New category", Label = "Category name", Yes = "Add" });
        Setup.Settle();
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Null(Settled(answer));
        window.Close();
    }

    [AvaloniaFact]
    public void A_pack_needs_two_mods() {
        var (window, dialogs) = Open();
        var answer = dialogs.EditPack(Pack);
        Setup.Settle();
        ClickText(window, "Create pack");
        Assert.True(window.Shows("Select at least 2 mods for the Mod Pack."));
        Hands.Click(window, window.Dialogs.Seen<CheckBox>().First());
        ClickText(window, "Create pack");
        var pack = Settled(answer)!;
        Assert.Equal("Old name", pack.Name);
        Assert.Equal(["a", "b"], pack.Files);
        Assert.False(pack.Ungroup);
        window.Close();
    }

    [AvaloniaFact]
    public void A_pack_can_be_ungrouped() {
        var (window, dialogs) = Open();
        var answer = dialogs.EditPack(Pack);
        Setup.Settle();
        ClickText(window, "Ungroup pack");
        Assert.True(Settled(answer)!.Ungroup);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false, "Open Mod Forge", UpdateChoice.Open)]
    [InlineData(false, "Launch Now", UpdateChoice.Launch)]
    [InlineData(false, "Update & Launch", UpdateChoice.Update)]
    [InlineData(true, "Dismiss", UpdateChoice.Launch)]
    [InlineData(true, "Open Mod Forge", UpdateChoice.Open)]
    [InlineData(true, "Update After Exit", UpdateChoice.AfterExit)]
    [InlineData(true, "Update & Relaunch", UpdateChoice.Update)]
    public void Every_choice_of_the_update_prompt_is_there(bool gameHasStarted, string button, UpdateChoice choice) {
        var (window, dialogs) = Open();
        var answer = dialogs.AskUpdate(new UpdateQuestion(["Mod Suite: v1 → v2"], ["Faster"], gameHasStarted));
        Setup.Settle();
        Assert.Equal(gameHasStarted ? 4 : 3, window.Dialogs.Seen<Button>().Count());
        var card = window.Dialogs.Seen<Border>().First(b => b.Classes.Contains("card"));
        Assert.All(window.Dialogs.Seen<Button>(), b => Assert.True(b.TranslatePoint(new Avalonia.Point(b.Bounds.Width, 0), card)!.Value.X < card.Bounds.Width));
        ClickText(window, button);
        Assert.Equal(choice, Settled(answer));
        window.Close();
    }

    static MainWindow Asked(Desk forge, MainWindow window, string mod, string entry) {
        forge.Row(mod).Menu().Choose(entry);
        return window;
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void The_menus_of_the_page_ask_with_these_dialogs(bool tidy) {
        var (window, forge) = Setup.Open(tidy: tidy);
        forge.OpenAll();
        Asked(forge, window, "Weather Picker", "Rename");
        HeadlessWindowExtensions.KeyTextInput(window, "Rain Maker");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(window.Shows("Rain Maker"));

        Asked(forge, window, "Rain Maker", "Rename");  // empty: the original name again
        HeadlessWindowExtensions.KeyTextInput(window, " ");
        Hands.Press(window, PhysicalKey.Enter);
        Assert.True(window.Shows("Weather Picker"));

        Asked(forge, window, "Weather Picker", "Change icon...");
        ClickText(window, "⚔️");
        forge.Row("Weather Picker").FlipDetails();
        Assert.Equal("⚔️", forge.Row("Weather Picker").Details.Icon);

        string folder = forge.Game.At(Path.Combine("Mods", "WeatherPicker"));
        Asked(forge, window, "Weather Picker", "Delete...");
        Hands.Press(window, PhysicalKey.Escape);
        Assert.True(Directory.Exists(folder));
        Asked(forge, window, "Weather Picker", "Delete...");
        ClickText(window, "Delete mod");
        Assert.False(window.Shows("Weather Picker"));
        Assert.False(Directory.Exists(folder));

        forge.Shell.Menu.Choose("New mod pack...");
        HeadlessWindowExtensions.KeyTextInput(window, "Favorites");
        foreach (var box in window.Dialogs.Seen<CheckBox>().Take(2).ToList()) Hands.Click(window, box);
        ClickText(window, "Create pack");
        Assert.EndsWith("/2 active", forge.Group("Favorites").ActiveText);
        forge.OpenGroup("Favorites");
        Assert.Equal(2, forge.Group("Favorites").Parts.Sum(p => p.Rows.Count));

        forge.Group("Favorites").Menu().Choose("Edit, rename or ungroup...");
        Hands.Press(window, PhysicalKey.A, RawInputModifiers.Control);
        HeadlessWindowExtensions.KeyTextInput(window, "Best");
        ClickText(window, "Save pack");
        forge.Group("Best").Menu().Choose("Edit, rename or ungroup...");
        ClickText(window, "Ungroup pack");
        Assert.DoesNotContain(forge.Mods.Groups, g => g.Name is "Best" or "Favorites");
        window.Close();
    }
}
