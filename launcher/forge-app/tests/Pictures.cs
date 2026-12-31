using System;
using System.IO;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Dialogs;
using Forge.App.Views;
using Forge.Demo;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Draws the app off screen. The pictures are kept only when FORGE_SHOTS names a folder.</summary>
public class Pictures {
    const string Extras = "Extras Pack", Smooth = "Smooth Frames Pack", Outfits = "Modded Outfits", Other = "Other mods", Tool = "Menu & Overlay";
    internal static readonly string? Folder = Environment.GetEnvironmentVariable("FORGE_SHOTS");

    [AvaloniaTheory]
    [InlineData("mods", 1200, 800)]
    [InlineData("mods", 1280, 800)]
    [InlineData("mods", 1920, 1080)]
    [InlineData("group-open", 1200, 800)]
    [InlineData("group-open", 1280, 800)]
    [InlineData("group-open", 1920, 1080)]
    [InlineData("tool-open", 1280, 800)]
    [InlineData("details", 1280, 800)]
    [InlineData("details-files", 1280, 800)]
    [InlineData("details-files", 1000, 640)]
    [InlineData("outfits", 1280, 800)]
    [InlineData("outfits", 1920, 1080)]
    [InlineData("outfits-menu", 1280, 800)]
    [InlineData("outfits-paste", 1280, 800)]
    [InlineData("outfits-code", 1280, 800)]
    [InlineData("outfits-code", 1000, 640)]
    [InlineData("search", 1280, 800)]
    [InlineData("attention", 1200, 800)]
    [InlineData("attention", 1280, 800)]
    [InlineData("more-menu", 1200, 800)]
    [InlineData("more-menu", 1280, 800)]
    [InlineData("mod-menu", 1280, 800)]
    [InlineData("focus", 1280, 800)]
    [InlineData("settings", 1280, 800)]
    [InlineData("settings", 1920, 1080)]
    [InlineData("hotkeys", 1280, 800)]
    [InlineData("hotkeys", 1920, 1080)]
    [InlineData("hotkeys", 1000, 640)]
    [InlineData("hotkeys-capture", 1280, 800)]
    [InlineData("hotkeys-capture", 1000, 640)]
    [InlineData("hotkeys-refused", 1280, 800)]
    [InlineData("hotkeys-backspace", 1280, 800)]
    [InlineData("hotkeys-backspace", 1000, 640)]
    [InlineData("hotkeys-changed", 1280, 800)]
    [InlineData("hotkeys-search", 1280, 800)]
    [InlineData("settings", 1000, 640)]
    [InlineData("settings-large", 1280, 800)]
    [InlineData("settings-section", 1280, 800)]
    [InlineData("settings-search", 1280, 800)]
    [InlineData("settings-lit", 1280, 800)]
    [InlineData("settings-off", 1280, 800)]
    [InlineData("settings-charts", 1280, 800)]
    [InlineData("mods", 1000, 640)]
    [InlineData("dialog-warn", 1280, 800)]
    [InlineData("dialog-delete", 1280, 800)]
    [InlineData("dialog-rename", 1280, 800)]
    [InlineData("dialog-category", 1280, 800)]
    [InlineData("dialog-pack", 1280, 800)]
    [InlineData("dialog-icon", 1280, 800)]
    [InlineData("dialog-update-start", 1280, 800)]
    [InlineData("dialog-update-running", 1280, 800)]
    [InlineData("drag-mod", 1280, 800)]
    [InlineData("drag-category", 1280, 800)]
    [InlineData("drop-files", 1280, 800)]
    [InlineData("import-good", 1280, 800)]
    [InlineData("import-warning", 1280, 800)]
    [InlineData("trials-card", 1280, 800)]
    [InlineData("trials-card", 1000, 640)]
    [InlineData("trials-added", 1280, 800)]
    [InlineData("trials-refused", 1280, 800)]
    [InlineData("more-menu", 1000, 640)]
    [InlineData("updates", 1280, 800)]
    [InlineData("updates", 1000, 640)]
    [InlineData("update-failed", 1280, 800)]
    [InlineData("update-failed", 1000, 640)]
    [InlineData("update-blocked", 1280, 800)]
    [InlineData("crash", 1280, 800)]
    [InlineData("report", 1280, 800)]
    [InlineData("report-tip", 1280, 800)]
    [InlineData("share-question", 1280, 800)]
    [InlineData("share-question", 1000, 640)]
    [InlineData("last-launch", 1280, 800)]
    [InlineData("everything", 1000, 640)]
    [InlineData("uninstall", 1280, 800)]
    [InlineData("uninstall", 1920, 1080)]
    [InlineData("uninstall", 1000, 640)]
    [InlineData("uninstall-everything", 1280, 800)]
    [InlineData("uninstall-question", 1280, 800)]
    [InlineData("uninstall-blocked", 1280, 800)]
    [InlineData("uninstall-done", 1280, 800)]
    [InlineData("lit-row", 1280, 800)]
    [InlineData("outfit-body", 1280, 800)]
    [InlineData("own-icon", 1280, 800)]
    [InlineData("menu-low", 1200, 800)]
    [InlineData("menu-low", 1280, 800)]
    [InlineData("submenu", 1280, 800)]
    [InlineData("no-folder", 1280, 800)]
    [InlineData("no-folder", 1000, 640)]
    [InlineData("outfits-not-shown", 1280, 800)]
    [InlineData("outfits-not-shown", 1000, 640)]
    [InlineData("saves", 1280, 800)]
    [InlineData("saves", 1920, 1080)]
    [InlineData("saves", 1000, 640)]
    [InlineData("saves-empty", 1280, 800)]
    [InlineData("saves-empty", 1000, 640)]
    [InlineData("saves-busy", 1280, 800)]
    [InlineData("saves-busy", 1000, 640)]
    [InlineData("saves-running", 1280, 800)]
    [InlineData("saves-running", 1000, 640)]
    [InlineData("saves-lower", 1280, 800)]
    [InlineData("saves-question", 1280, 800)]
    [InlineData("saves-removes", 1280, 800)]
    [InlineData("saves-removes", 1000, 640)]
    [InlineData("saves-removes-many", 1000, 640)]
    [InlineData("tools", 1280, 800)]
    [InlineData("tools", 1920, 1080)]
    [InlineData("tools", 1000, 640)]
    [InlineData("tools-launch", 1280, 800)]
    [InlineData("tools-launch", 1000, 640)]
    [InlineData("tools-profiles", 1280, 800)]
    [InlineData("tools-profiles", 1920, 1080)]
    [InlineData("tools-profiles", 1000, 640)]
    [InlineData("tools-choices", 1280, 800)]
    [InlineData("tools-choices", 1000, 640)]
    [InlineData("tools-health", 1280, 800)]
    [InlineData("tools-health", 1000, 640)]
    [InlineData("tools-no-folder", 1280, 800)]
    [InlineData("folders", 1280, 800)]
    [InlineData("folders", 1920, 1080)]
    [InlineData("folders", 1000, 640)]
    [InlineData("folders-no-folder", 1280, 800)]
    [InlineData("dialog-delete-tidy", 1280, 800)]
    [InlineData("clash-long", 1280, 800)]
    [InlineData("clash-long", 1000, 640)]
    [InlineData("clash-focus", 1280, 800)]
    [InlineData("attention", 1000, 640)]
    [InlineData("details-all", 1280, 800)]
    [InlineData("tools-variables", 1280, 800)]
    [InlineData("card", 1280, 800)]
    [InlineData("card-open", 1280, 800)]
    [InlineData("card-open", 1000, 640)]
    public void Draw(string scene, int width, int height) {
        var (window, forge) = Setup.Open(width, height, tidy: scene.EndsWith("-tidy"), open: !scene.EndsWith("-folder"));
        Stage(scene, window, forge);
        Setup.Settle();
        using var picture = window.CaptureRenderedFrame();
        Assert.NotNull(picture);
        Assert.Equal(width, picture.PixelSize.Width);
        if (Folder != null) picture.Save(Path.Combine(Folder, scene + "-" + width + "x" + height + ".png"), Avalonia.Media.Imaging.PngBitmapEncoderOptions.Default);
        window.Close();
    }

    static void Stage(string scene, MainWindow window, Desk forge) {
        void Open(params string[] groups) { foreach (string name in groups) forge.OpenGroup(name); }
        void Choose(string entry) { Open(Extras); forge.Row("Boss Replay").Menu().Choose(entry); }
        void More(string entry) => forge.Shell.Menu.Choose(entry);
        void Listen(string key) { forge.Shell.Go(ForgeLink.Hotkeys); Setup.Settle(); HotkeysPageTests.Key(forge, key).Listen(); Setup.Settle(); }
        void Sheet(string id) { forge.Shell.Go(ForgeLink.Settings); forge.Settings.Select(id); Setup.Settle(); }
        var dialogs = new DialogService();
        dialogs.Attach(window);
        switch (scene) {
            case "group-open": Open(Extras); break;
            case "tool-open": Open(Tool); break;
            case "details":
                Open(Extras);
                forge.Row("Boss Replay").FlipDetails();
                break;
            case "details-files":
                OneModTests.ManyFiles(forge, "Crimson Kimono", 40);
                Open(Outfits, Other);
                forge.Row("Crimson Kimono").FlipDetails();
                Setup.Settle();
                window.Seen<ModDetailsView>().Single().Named<ToggleButton>("FilesFlip").IsChecked = true;
                Setup.Settle();
                window.Seen<ScrollViewer>().First(s => s.Name == "FileList").Focus(NavigationMethod.Directional);
                break;
            case "outfits":
                Open(Outfits, Other);
                forge.Row("Crimson Kimono").FlipDetails();
                break;
            case "outfits-menu":
                var outfitDots = window.Seen<Button>().First(b => Equals(ToolTip.GetTip(b), "More for " + Outfits));
                outfitDots.Flyout!.ShowAt(outfitDots);
                break;
            case "outfits-paste" or "outfits-code":  // a friend's: one outfit this game does not have, and other choices
                var shared = OutfitCode.Now(forge.Session.Root, 2);
                shared.Outfits[0].Choices = [OutfitCode.ChoiceMark("sash", "Black"), OutfitCode.ChoiceMark("sleeves", "Short")];
                shared.Outfits.Add(new SharedOutfit { Name = "Autumn Traveler", Print = 7, Slots = 6, Sex = 2 });
                forge.Mods.Groups.First(g => g.Name == Outfits).Menu().Choose("Paste outfits code...");
                Setup.Settle();
                window.KeyTextInput(shared.Write(out _));
                Setup.Settle();
                if (scene == "outfits-code") Hands.Press(window, Avalonia.Input.PhysicalKey.Enter);
                break;
            case "search": forge.Mods.Search = "fra"; break;
            case "attention": forge.Mods.SetFilter("attention"); window.Named<Sidebar>("Side").ShowCategories(true); break;
            case "more-menu": window.Named<Button>("More").Flyout!.ShowAt(window.Named<Button>("More")); break;
            case "mod-menu":
                Open(Extras);
                var dots = window.Seen<Button>().First(b => Equals(ToolTip.GetTip(b), "More for Boss Replay"));
                dots.Flyout!.ShowAt(dots);
                break;
            case "focus":
                Open(Extras);
                window.Seen<Button>().First(b => b.Classes.Contains("switch")).Focus(Avalonia.Input.NavigationMethod.Tab);
                break;
            case "dialog-warn": dialogs.Warn("Nioh 3 Mod Forge", "Nioh 3 was not started: the demo has no game folder. Choose the folder first, then launch again."); break;
            case "dialog-delete" or "dialog-delete-tidy": Choose("Delete..."); break;
            case "dialog-rename": Choose("Rename"); break;
            case "dialog-category":
                More("New category...");
                Setup.Settle();
                window.KeyTextInput("skins");
                Hands.Press(window, Avalonia.Input.PhysicalKey.Enter);
                break;
            case "dialog-pack": More("New mod pack..."); break;
            case "dialog-icon": Choose("Change icon..."); break;
            case "dialog-update-start": dialogs.AskUpdate(new UpdateQuestion(["Mod Suite (Engine Fix): v0.9.0 → v1.0.0", "Nioh 3 Mod Forge: v0.9.0 → v1.0.0"], DemoUpdate.Notes, false)); break;
            case "dialog-update-running": dialogs.AskUpdate(new UpdateQuestion(["Mod Suite (Engine Fix): v0.9.0 → v1.0.0"], DemoUpdate.Notes, true)); break;
            case "drag-mod":
                Open(Smooth);
                SortingTests.Hold(window, "Crash Notes", "Faster Loading", 0.8);
                break;
            case "drag-category":
                Open(Other);
                window.Named<Sidebar>("Side").ShowCategories(true);
                Setup.Settle();
                SortingTests.Hold(window, "LootFilter.asi", "Skins", 0.5);
                break;
            case "no-folder": break;
            case "clash-long": ShellTests.MoreClashes(forge); break;
            case "clash-focus": window.Named<Button>("Clashes").Focus(NavigationMethod.Directional); break;
            case "card" or "card-open":
                ModListTests.WithCard(forge);
                if (scene == "card-open") forge.Row("Training").FlipDetails();
                break;
            case "details-all": forge.Mods.ShowAllDetails(); break;
            case "tools-variables":
                forge.Shell.Go(ForgeLink.Tools);
                forge.Shell.Tools.Launch.Selected = forge.Shell.Tools.Launch.Methods[^1];
                forge.Shell.Tools.Launch.CustomPath = "sh";
                forge.Shell.Tools.Launch.CustomArgs = "MANGOHUD=1 start-nioh";
                ToolsPageTests.ShowTop(window, "LaunchWith");
                break;
            case "outfits-not-shown": OutfitTests.Break(forge); break;
            case "saves": SavesPageTests.WithSnapshots(forge); break;
            case "saves-lower": SavesPageTests.WithSnapshots(forge); Setup.Settle(); window.Named<ScrollViewer>("Scroll", "SavesPage").ScrollToEnd(); break;
            case "saves-empty": forge.Game.ForgetSaves(); forge.Shell.Go(ForgeLink.Saves); break;
            case "saves-busy": SavesPageTests.WithSnapshots(forge); forge.Hold(); forge.Shell.Saves.Take(); break;
            case "saves-running": SavesPageTests.WithSnapshots(forge); ShellTests.WithGame([4242], () => { forge.Shell.Saves.Refresh(); Setup.Settle(); }); break;
            case "saves-removes" or "saves-removes-many": SavesPageTests.WithSnapshots(forge); SavesPageTests.NewSlots(forge, scene == "saves-removes" ? 3 : 60); forge.Shell.Saves.Snapshots[0].Restore(); break;
            case "saves-question": SavesPageTests.WithSnapshots(forge); forge.Shell.Saves.Snapshots[0].Restore(); break;
            case "tools" or "tools-no-folder": ShellTests.FindUpdates(forge); forge.Shell.Go(ForgeLink.Tools); break;
            case "tools-launch":
                forge.Shell.Go(ForgeLink.Tools);
                forge.Shell.Tools.Launch.Selected = forge.Shell.Tools.Launch.Methods[^1];
                ToolsPageTests.ShowTop(window, "LaunchWith");
                break;
            case "tools-profiles":
                forge.Shell.Go(ForgeLink.Tools);
                forge.Shell.Tools.NewProfileName = "Boss practice";
                forge.Shell.Tools.SaveProfile();
                Setup.Settle();
                ToolsPageTests.ShowTop(window, "ProfilesHead");
                window.Seen<Button>().First(b => Avalonia.Automation.AutomationProperties.GetName(b) == "Edit Boss practice").Focus();
                Hands.Press(window, Avalonia.Input.PhysicalKey.Enter);
                break;
            case "tools-choices": forge.Shell.Go(ForgeLink.Tools); ToolsPageTests.ShowTop(window, "PreferencesHead"); break;
            case "tools-health": forge.Shell.Go(ForgeLink.Tools); ToolsPageTests.ShowTop(window, "HealthHead"); break;
            case "folders" or "folders-no-folder": forge.Shell.Go(ForgeLink.Folders); break;
            case "drop-files": window.Named<Border>("DropSign").IsVisible = true; break;
            case "import-good": forge.Shell.InstallFiles([forge.Game.Download("New Camera.asi")]); break;
            case "import-warning": forge.Shell.InstallFiles([forge.Game.At("not-there.zip")]); break;
            case "trials-card" or "trials-added" or "trials-refused":
                InstallTests.WithComboTrials(forge);
                string good = InstallTests.Trial(forge.Game, "Sword 1.txt", "Fast loop");
                if (scene == "trials-added") forge.Shell.InstallFiles([good]);
                string newer = Path.Combine(forge.Game.Outside, "New.txt");
                File.WriteAllText(newer, "format = 2\n[step]\n");
                if (scene == "trials-refused") forge.Shell.InstallFiles([InstallTests.Trial(forge.Game, "Bad.txt", "Bad", "soon"), newer, good]);
                Setup.Settle();
                window.Seen<ModDetailsView>().First().BringIntoView();
                break;
            case "updates": ShellTests.FindUpdates(forge); Hands.Click(window, window.Named<Button>("ChangesButton")); break;
            case "update-failed": ShellTests.FailUpdate(forge, "The new Mod Forge did not start (it ended at its start). The version you had is back."); break;
            case "update-blocked":
                ShellTests.FindUpdates(forge);
                ShellTests.WithGame([4242], () => { forge.Shell.Updates.RunBanner(); Setup.Settle(); });
                break;
            case "crash": forge.Shell.Caught(new InvalidOperationException("this is only the demo")); break;
            case "share-question": ShellTests.WithReports(forge.Game.Folder); forge.Shell.TipAtStart(); break;
            case "report-tip": forge.Shell.TipAtStart(); break;
            case "report":
                var form = ShellTests.OpenReport(window, forge);
                form.Text = "The camera turns by itself after a boss fight.";
                form.Share = true;
                break;
            case "last-launch": ShellTests.Launch(forge); Hands.Click(window, window.Named<Button>("LastLaunch")); break;
            case "everything":
                ShellTests.Launch(forge);
                ShellTests.FindUpdates(forge);
                break;
            case "uninstall": More("Uninstall..."); break;
            case "uninstall-everything": More("Uninstall..."); forge.Shell.Uninstaller.Options[1].Pick(); break;
            case "uninstall-question": More("Uninstall..."); forge.Shell.Uninstaller.Start(); break;
            case "uninstall-blocked": UninstallTests.Doubt(forge); break;
            case "uninstall-done":
                Isolation.Check();
                More("Uninstall...");
                forge.Shell.Uninstaller.Start();
                Setup.Settle();
                Hands.Click(window, window.Dialogs.Seen<QuestionCard>().Single().Named<Button>("Yes"));
                break;
            case "lit-row": forge.Group("Other mods").Warning.Go(); break;
            case "outfit-body":
                Open(Outfits);
                var outfit = forge.Row("Crimson Kimono");
                outfit.FlipDetails();
                Setup.Settle();
                Hands.Click(window, window.Seen<Button>().First(b => b.Name == "BodyTab"));
                outfit.Details.Body.Groups[1].Parts[3].Pick(1);
                Setup.Settle();
                outfit.Details.Body.Groups[2].Parts[2].Pick(2);
                break;
            case "own-icon":
                Open(Extras);
                forge.Mods.SetIcon(forge.Row("Boss Replay").File, "⚔️");
                forge.Row("Boss Replay").FlipDetails();
                break;
            case "menu-low":
                forge.OpenAll();
                MenuTests.OpenLowest(window);
                break;
            case "submenu":
                Open(Extras);
                MenuTests.OpenMove(window);
                break;
            case "settings":
                Sheet(SettingsPageTests.Pacing);
                var number = window.Seen<ValueBox>().First();
                number.Focus();
                number.SelectAll();
                window.KeyTextInput("fast");
                Hands.Press(window, Avalonia.Input.PhysicalKey.Enter);
                break;
            case "hotkeys": forge.Shell.Go(ForgeLink.Hotkeys); break;
            case "hotkeys-capture": Listen(HotkeysPageTests.Still); break;
            case "hotkeys-refused": Listen(HotkeysPageTests.Menu); Hands.Press(window, Avalonia.Input.PhysicalKey.K); break;
            case "hotkeys-backspace": HotkeysPageTests.LoneKeys(forge).Listen(); break;
            case "hotkeys-changed": forge.Shell.Go(ForgeLink.Hotkeys); forge.Hotkeys.ResolveAll(); break;
            case "hotkeys-search": forge.Shell.Go(ForgeLink.Hotkeys); forge.Hotkeys.Search = "camera"; break;
            case "settings-large": Sheet(SettingsPageTests.Patches); forge.Settings.SetAdvanced(true); break;
            case "settings-section": Sheet("Manifest:ComboRank"); forge.Settings.PickSection("Axe"); break;
            case "settings-search": Sheet(SettingsPageTests.Pacing); forge.Settings.Search = "color"; break;
            case "settings-lit":
                Sheet(SettingsPageTests.Camera);
                forge.Screens.Open(new ForgeLink { Page = ForgeLink.Settings, Files = [SettingsPageTests.Rows(forge)[1].Id] });
                break;
            case "settings-off": forge.OpenAll(); forge.Row("Free Camera").Toggle(); Sheet(SettingsPageTests.Camera); break;
            case "settings-charts": Sheet(SettingsPageTests.Charts); break;
        }
    }
}
