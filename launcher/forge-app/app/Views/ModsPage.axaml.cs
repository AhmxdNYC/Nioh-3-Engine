using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

public partial class ModsPage : UserControl {
    public ModsPage() {
        InitializeComponent();
        ArrowKeys.LineByLine(Groups);
        // With a button of a line, all of the line comes onto the screen: it may say why the outfits are not shown.
        Groups.AddHandler(GotFocusEvent, (_, e) => {
            if (e.NavigationMethod is NavigationMethod.Directional or NavigationMethod.Tab) (e.Source as Visual)?.GetVisualAncestors().OfType<Panel>().FirstOrDefault(p => p.Classes.Contains("line"))?.BringIntoView();
        });
    }

    /// <summary>The list of mods, for scrolling while a mod is dragged.</summary>
    public ScrollViewer List => Library;

    Screens? Screens => TopLevel.GetTopLevel(this)?.DataContext as Screens;

    /// <summary>Lights up these mods. The first one comes onto the screen and gets the keyboard.</summary>
    public void Light(IReadOnlyList<string> files) => Dispatcher.UIThread.Post(() => {  // after their groups have opened
        Groups.UpdateLayout();
        foreach (var glow in Groups.GetVisualDescendants().OfType<Glow>().ToList())
            if (glow.DataContext is ModRow row) glow.Shine(files.Contains(row.File, StringComparer.OrdinalIgnoreCase), string.Equals(row.File, files[0], StringComparison.OrdinalIgnoreCase));
    }, DispatcherPriority.Loaded);

    void DropBoxTapped(object? sender, TappedEventArgs e) => Screens?.Shell.Install();

    void ChooseClicked(object? sender, RoutedEventArgs e) => Screens?.Shell.ChooseGameFolder();

    void ImportNoteDone(object? sender, EventArgs e) => Screens?.ShowImport(null);

    // A click anywhere on a line opens or closes it. A click on a button in the line belongs to that button.
    // The second of two quick clicks arrives as a double tap, so both events lead here.
    void LineTapped(object? sender, TappedEventArgs e) {
        if (e.Source is Visual source && source.FindAncestorOfType<Button>(true) != null) return;
        switch ((sender as Control)?.DataContext) {
            case ModGroup group: group.Flip(); break;
            case ModPart part: part.Flip(); break;
            case ModRow mod: mod.FlipDetails(); break;
        }
    }
}
