using Avalonia.Collections;
using Avalonia.Controls;
using Shrine;

namespace Forge.App.Views;

/// <summary>
/// The menu of a group, a part or a mod: asked for when it opens, so it says how things are now. The one list stays: the drawn menu
/// is made before the opening is told, and it would not see another list.
/// </summary>
public sealed class EntryMenu : MenuFlyout {
    readonly AvaloniaList<ForgeMenuItem> entries = [];

    public EntryMenu() {
        ItemsSource = entries;
        Opening += (_, _) => {
            entries.Clear();
            if (Target is not { } owner) return;
            entries.AddRange(Clicks.Told(owner, owner.DataContext switch {
                ModGroup group => group.Menu(),
                ModPart part => part.Menu(),
                ModRow mod => mod.Menu(),
                _ => []
            }));
        };
    }
}
