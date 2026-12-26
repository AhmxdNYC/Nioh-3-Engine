using System.Collections;
using System.Collections.ObjectModel;
using System.Linq;
using Avalonia;
using Avalonia.Controls;

namespace Forge.App.Views;

/// <summary>
/// The items of a list, where a new list with the same objects in it leaves their rows on the screen as they are. The core gives a new
/// list when one row comes or goes; without this every row would be built again and the keyboard would lose its place.
/// </summary>
public static class Same {
    public static readonly AttachedProperty<IEnumerable?> ItemsProperty = AvaloniaProperty.RegisterAttached<ItemsControl, IEnumerable?>("Items", typeof(Same));

    static Same() => ItemsProperty.Changed.AddClassHandler<ItemsControl>((list, _) => Fill(list));

    public static IEnumerable? GetItems(ItemsControl list) => list.GetValue(ItemsProperty);
    public static void SetItems(ItemsControl list, IEnumerable? value) => list.SetValue(ItemsProperty, value);

    static void Fill(ItemsControl list) {
        if (list.ItemsSource is not ObservableCollection<object> shown) list.ItemsSource = shown = [];
        var want = GetItems(list)?.Cast<object>().ToList() ?? [];
        for (int i = shown.Count - 1; i >= 0; i--) if (!want.Contains(shown[i])) shown.RemoveAt(i);
        for (int i = 0; i < want.Count; i++) {
            if (i < shown.Count && ReferenceEquals(shown[i], want[i])) continue;
            int at = shown.IndexOf(want[i]);
            if (at >= 0) shown.Move(at, i); else shown.Insert(i, want[i]);
        }
    }
}
