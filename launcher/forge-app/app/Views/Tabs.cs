using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Styling;
using Shrine;

namespace Forge.App.Views;

/// <summary>
/// A row of buttons, one of them is on: the sections of a long page, or the pictures of a mod. The core gives new entries after every
/// change; as long as they have the same names the buttons stay, and with them the keyboard.
/// </summary>
public sealed class Tabs : WrapPanel {
    public static readonly StyledProperty<IList<NavItem>?> ItemsProperty = AvaloniaProperty.Register<Tabs, IList<NavItem>?>(nameof(Items));

    string[] ids = [];

    public IList<NavItem>? Items { get => GetValue(ItemsProperty); set => SetValue(ItemsProperty, value); }

    /// <summary>The entry that was clicked, and where it stands.</summary>
    public event Action<NavItem, int>? Picked;

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == ItemsProperty) Fill(Items ?? []);
    }

    void Fill(IList<NavItem> items) {
        IsVisible = items.Count > 0;
        if (!ids.SequenceEqual(items.Select(i => i.Id))) {
            ids = [.. items.Select(i => i.Id)];
            Children.Clear();
            for (int i = 0; i < items.Count; i++) {
                int at = i;
                var button = new Button { Theme = Look.Find<ControlTheme>("SectionButton") };
                button.Click += (_, _) => { if (Items is { } now && at < now.Count) Picked?.Invoke(now[at], at); };
                Children.Add(button);
            }
        }
        for (int i = 0; i < items.Count; i++) {
            var button = (Button)Children[i];
            button.Content = items[i].Name;
            button.Classes.Set("on", items[i].Selected);
        }
    }
}
