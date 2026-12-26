using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What Install mod and a drop do with files of every kind. Nothing of it is a real mod.</summary>
public class InstallTests {
    static string[] All(string folder) => [.. Directory.GetFileSystemEntries(folder, "*", SearchOption.AllDirectories).Where(f => !f.EndsWith("shrine-activity.log")).Order()];
    static string[] Files(Desk forge) => [.. All(forge.Game.Folder).Where(File.Exists)];

    static string Zip(Desk forge, string name, params string[] files) {
        string path = Path.Combine(forge.Game.Outside, name);
        using var zip = ZipFile.Open(path, ZipArchiveMode.Create);
        foreach (string file in files) zip.CreateEntryFromFile(forge.Game.Download("part.tmp"), file);
        return path;
    }

    static void Install(Desk forge, params string[] paths) { forge.Shell.InstallFiles(paths); Setup.Settle(); }

    [AvaloniaTheory]
    [InlineData(false, "New.asi", "New.asi.shrine-off")]
    [InlineData(true, "New.asi", "New.asi.shrine-off")]
    [InlineData(false, "helper.dll", "helper.dll")]
    [InlineData(false, "Colors.addon64", "Colors.addon64")]
    [InlineData(true, "Colors.addon64", "Colors.addon64")]
    public void A_single_file_lands_where_it_belongs(bool tidy, string name, string lands) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        var before = All(forge.Game.Folder);
        Install(forge, forge.Game.Download(name));
        Assert.True(forge.Screens.Import!.Tone != Tone.Warn, string.Join("\n", forge.Screens.Import.Lines));
        var added = All(forge.Game.Folder).Except(before).ToList();
        Assert.True(added.Any(f => Path.GetFileName(f).StartsWith(lands.Split('.')[0])), string.Join("\n", added));
        if (name.EndsWith(".asi")) Assert.Contains(lands, added.Select(Path.GetFileName));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_zip_and_a_folder_with_one_mod_are_installed(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        Install(forge, Zip(forge, "Zipped.zip", "Zipped.asi"));
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Zipped.asi.shrine-off")), forge.Screens.Message);
        string folder = Directory.CreateDirectory(Path.Combine(forge.Game.Outside, "Foldered")).FullName;
        File.Copy(forge.Game.Download("Foldered.asi"), Path.Combine(folder, "Foldered.asi"));
        File.WriteAllText(Path.Combine(folder, "readme.txt"), "made up");
        Install(forge, folder);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Foldered.asi.shrine-off")), forge.Screens.Message);
        forge.OpenAll();
        Assert.All(new[] { "Zipped.asi", "Foldered.asi" }, n => Assert.False(forge.Row(n).On));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Several_mods_in_one_drop_become_a_pack_with_its_name(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        Install(forge, Zip(forge, "Combat Set.zip", "Parry.asi", "Dodge.asi", "Sprint.asi"));
        var pack = forge.Group("Combat Set");
        Assert.Equal("0/3 active", pack.ActiveText);
        Assert.True(window.Shows("Combat Set"));
        pack.Menu().Choose("Turn all on");
        Assert.Equal("3/3 active", forge.Group("Combat Set").ActiveText);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Parry.asi")));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_outfit_is_added_turned_on_and_shown(bool tidy) {
        var (window, forge) = Setup.Open(1280, 1000, tidy);
        string folder = Directory.CreateDirectory(Path.Combine(forge.Game.Outside, "Plum Coat")).FullName;
        File.WriteAllText(Path.Combine(folder, "0x5548953F.g1m"), "made up");
        Install(forge, folder);
        Assert.True(forge.Group("Modded Outfits").Open, string.Join("\n", forge.Screens.Import?.Lines ?? []));
        var row = forge.Row("Plum Coat");
        Assert.False(row.On);
        string overlay = forge.Game.At(Path.Combine("Mods", "Outfits", "overlay"));
        string[] Archives() => Directory.GetFiles(Path.Combine(overlay, "package"), "*.fdata");
        var archives = Archives();
        row.Toggle();
        Setup.Settle();
        Assert.True(forge.Row("Plum Coat").On, forge.Screens.Message);
        // The loose file has become an archive of the game, and the list the game's loader reads names it.
        string archive = Path.GetFileName(Assert.Single(Archives().Except(archives)));
        Assert.Contains("package\\" + archive, File.ReadAllText(Path.Combine(overlay, "overlay.txt")));
        Assert.Null(forge.Group("Modded Outfits").NotShownReason);
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(false, "../outside.txt")]
    [InlineData(true, "../outside.txt")]
    [InlineData(false, "a/../../outside.txt")]
    public void A_zip_that_points_out_of_the_game_folder_changes_nothing(bool tidy, string bad) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        var (inside, around) = (All(forge.Game.Folder), All(forge.Game.Everything));
        string zip = Zip(forge, "Bad.zip", "fine.txt", bad);
        File.Delete(Path.Combine(forge.Game.Outside, "part.tmp"));
        Install(forge, zip);
        Assert.Equal(Tone.Warn, forge.Screens.Import!.Tone);
        Assert.Equal(inside, All(forge.Game.Folder));
        Assert.Equal(around.Append(zip).Append(forge.Game.Outside).Distinct().Order(), All(forge.Game.Everything).Where(f => !f.EndsWith(".log")).Concat(around.Where(f => f.EndsWith(".log"))).Distinct().Order());
        window.Close();
    }

    [AvaloniaFact]
    public void A_whole_path_in_a_zip_stays_inside_the_game_folder() {
        var (window, forge) = Setup.Open(1280);
        string elsewhere = Path.Combine(Isolation.Home, "elsewhere-" + Guid.NewGuid().ToString("N"), "file.txt");
        Install(forge, Zip(forge, "Whole.zip", elsewhere));
        Assert.False(Path.Exists(Path.GetDirectoryName(elsewhere)));
        window.Close();
    }

    /// <summary>The last file cannot be written, a file has the name of its folder: the others go again, and what was there comes back.</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void An_install_that_fails_half_way_is_taken_back(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        File.WriteAllText(Path.Combine(forge.Game.Folder, "zz"), "a file");
        string data = Directory.CreateDirectory(Path.Combine(forge.Game.Folder, "aa")).FullName;
        File.WriteAllText(Path.Combine(data, "old.bin"), "what was there");
        var before = All(forge.Game.Folder);
        string zip = Zip(forge, "Half.zip", "aa/new.bin", "aa/old.bin", "reshade-shaders/x.fx", "zz/late.bin");
        Install(forge, zip);
        Assert.True(forge.Screens.Import!.Tone == Tone.Warn, string.Join("\n", forge.Screens.Import.Lines));
        Assert.Equal(before, All(forge.Game.Folder));  // no empty folder either
        Assert.Equal("what was there", File.ReadAllText(Path.Combine(data, "old.bin")));
        window.Close();
    }

    [AvaloniaTheory]
    [InlineData(true)]
    [InlineData(false)]
    public void A_mod_that_brings_its_own_dinput8_is_made_to_fit_only_when_the_switch_is_on(bool on) {
        var (window, forge) = Setup.Open(1280);
        if (!on) forge.Shell.Menu.First(m => m.Text?.StartsWith("Auto-fix ASI") == true).Run();
        string loader = Path.Combine(forge.Game.Folder, "dinput8.dll");
        byte[] was = File.ReadAllBytes(loader);
        var before = All(forge.Game.Folder);
        string folder = Directory.CreateDirectory(Path.Combine(forge.Game.Outside, "Proxy Mod")).FullName;
        File.Copy(forge.Game.Download("dinput8.dll"), Path.Combine(folder, "dinput8.dll"));
        Install(forge, folder);
        Assert.Equal(was, File.ReadAllBytes(loader));  // the loader that shows the mods stays
        if (on) {
            Assert.Equal(Tone.Accent, forge.Screens.Import!.Tone);
            Assert.Contains(All(forge.Game.Folder).Except(before), f => f.Contains(".asi"));
        } else {
            Assert.Contains("Auto-fix ASI / dinput8 is Off", string.Join("\n", forge.Screens.Import!.Lines));
            Assert.Equal(before, All(forge.Game.Folder));
        }
        window.Close();
    }

    // A made-up trial, and Combo Trials as it is installed. NoteTests drops files; here they come from the file picker's side.
    internal static string Trial(Forge.Demo.MadeUpGame game, string file, string title, string wait = "0") {
        string path = Path.Combine(game.Outside, file);
        File.WriteAllText(path, "format = 1\ntitle = " + title + "\nweapon = Sword\n[step]\nname = Swallow Slice\ninput = 1\nwait = " + wait + "\ndelay = 80\nmove = 0x61CC\n");
        return path;
    }
    internal static ModRow WithComboTrials(Desk forge) {
        string dir = forge.Game.At(Path.Combine("Mods", "ComboTrials"));
        Directory.CreateDirectory(dir);
        File.WriteAllBytes(Path.Combine(dir, "Nioh3ComboTrials.dll"), new byte[90_000]);
        File.WriteAllText(Path.Combine(dir, "manifest.ini"), "[Mod]\nName=ComboTrials\nDll=Nioh3ComboTrials.dll\nDisplayName=Combo Trials\nDescription=Record a combo and play it back step by step: too early, too late and wrong moves are shown. A trial is a small file you can share\n");
        forge.Mods.Refresh();
        Setup.Settle();
        forge.OpenAll();
        var row = forge.Rows.First(r => r.File == "Mods/ComboTrials");
        row.FlipDetails();
        Setup.Settle();
        return row;
    }

    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void A_combo_trial_goes_to_its_mod_and_the_card_opens_the_folder(bool tidy) {
        var (window, forge) = Setup.Open(1280, 800, tidy);
        WithComboTrials(forge);
        string folder = forge.Game.At(Path.Combine("Mods", "ComboTrials", "trials"));
        Install(forge, Trial(forge.Game, "Sword 1.txt", "Fast loop"));
        Assert.True(File.Exists(Path.Combine(folder, "Sword 1.txt")), forge.Screens.Message);
        Assert.Equal("Added to Combo Trials", forge.Screens.Import!.Title);
        Install(forge, Trial(forge.Game, "Bad.txt", "Bad", "soon"));
        Assert.Contains("Line 7: wait is no time from 0 to 60000.", forge.Screens.Message);
        Assert.Single(Directory.GetFiles(folder));
        Assert.Equal("Open trials folder", window.Seen<Button>().Single(b => Equals(b.Content, "Open trials folder") && b.Command!.CanExecute(null)).Content);
        window.Close();
    }

    /// <summary>Files dropped on the icon come as arguments, after "--".</summary>
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void Files_the_program_is_started_with_are_installed(bool tidy) {
        string[] Dropped(Forge.Demo.MadeUpGame game) {
            string odd = game.Download("-odd.asi");
            return ["--", game.Download("Dropped.asi"), Path.Combine(Path.GetDirectoryName(odd)!, "-odd.asi")];
        }
        var (window, forge) = Setup.Open(1280, 800, tidy, args: Dropped);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "Dropped.asi.shrine-off")), forge.Screens.Message);
        Assert.True(File.Exists(Path.Combine(forge.Game.Folder, "-odd.asi.shrine-off")), forge.Screens.Message);
        Assert.True(window.Named<Forge.App.Views.ImportNoteView>("ImportNote").IsEffectivelyVisible);
        forge.OpenAll();
        Assert.False(forge.Row("Dropped.asi").On);
        window.Close();
    }
}
