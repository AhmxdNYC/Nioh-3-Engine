using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Forge.App.Views;
using Shrine;
using Xunit;

namespace Forge.App.Tests;

/// <summary>Opening the largest page and typing in the search. The time is from the click or key to the drawn picture.</summary>
public class SpeedTests(ITestOutputHelper output) {
    /// <summary>Far above what it takes (see the output), far below what a page without virtual rows takes on a slow machine.</summary>
    const double Limit = 400;

    double Time(MainWindow window, string what, Action act) {
        var clock = Stopwatch.StartNew();
        act();
        Setup.Settle();
        double laidOut = clock.Elapsed.TotalMilliseconds;
        using var picture = window.CaptureRenderedFrame();
        double all = clock.Elapsed.TotalMilliseconds;
        output.WriteLine($"{what}: {laidOut:0} ms, with drawing {all:0} ms");
        return all;
    }

    static double Middle(List<double> times) => times.Order().ElementAt(times.Count / 2);

    [AvaloniaFact]
    public void The_largest_settings_page_and_the_search_are_quick() {
        var (window, forge, _) = SettingsPageTests.OpenLargest();
        var page = forge.Settings;
        var opens = new List<double>();
        for (int i = 0; i < 7; i++) {
            page.Select(SettingsPageTests.Camera);
            Setup.Settle();
            opens.Add(Time(window, "all settings", () => page.Select(SettingsPageTests.Patches)));
        }
        Assert.True(Middle(opens) < Limit);
        var row = SettingsPageTests.Rows(forge).First(r => r.Kind == SettingKind.Toggle);
        var changes = new List<double>();
        for (int i = 0; i < 5; i++) changes.Add(Time(window, "a changed switch", row.Toggle));
        Assert.True(Middle(changes) < Limit);

        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        var keys = new List<double>();
        foreach (char key in "particle amount") keys.Add(Time(window, "key " + key + " (" + SettingsPageTests.Rows(forge).Count + " rows before)", () => window.KeyTextInput(key.ToString())));
        keys.Add(Time(window, "Escape", () => Hands.Press(window, PhysicalKey.Escape)));
        Assert.True(Middle(keys) < Limit);
        window.Close();
    }

    [AvaloniaFact]
    public void The_hotkeys_page_and_its_search_are_quick() {
        var (window, forge) = Setup.Open(1280);
        forge.Hotkeys.SetShowDisabled(true);
        var times = new List<double>();
        for (int i = 0; i < 5; i++) {
            forge.Shell.Go(ForgeLink.Tools);
            Setup.Settle();
            times.Add(Time(window, HotkeysPageTests.Rows(forge).Length + " hotkeys", () => forge.Shell.Go(ForgeLink.Hotkeys)));
        }
        Hands.Press(window, PhysicalKey.F, RawInputModifiers.Control);
        foreach (char key in "conflict") times.Add(Time(window, "key " + key, () => window.KeyTextInput(key.ToString())));
        times.Add(Time(window, "Escape", () => Hands.Press(window, PhysicalKey.Escape)));
        Assert.True(Middle(times) < Limit);
        window.Close();
    }

    /// <summary>From the Mods page to each of the other three, and back.</summary>
    [AvaloniaTheory, InlineData(ForgeLink.Folders), InlineData(ForgeLink.Saves), InlineData(ForgeLink.Tools)]
    public void A_page_opens_quickly(string page) {
        var (window, forge) = Setup.Open(1280);
        Time(window, page + " for the first time", () => forge.Shell.Go(page));
        var times = new List<double>();
        for (int i = 0; i < 7; i++) {
            forge.Shell.Go(ForgeLink.Mods);
            Setup.Settle();
            times.Add(Time(window, page, () => forge.Shell.Go(page)));
        }
        Assert.True(Middle(times) < Limit);
        window.Close();
    }
}
