using System;
using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

/// <summary>What is under a mod's line. The core gives new details after every change: the open tab and the keyboard stay where they were.</summary>
public partial class ModDetailsView : UserControl {
    string? hadKeyboard;

    public ModDetailsView() {
        InitializeComponent();
        ShowTab(false);
        AddHandler(GotFocusEvent, (_, e) => hadKeyboard = e.Source is Control c ? AutomationProperties.GetName(c) : null);
    }

    ModDetails? Mod => DataContext as ModDetails;
    Shrine.ModsPage? Page => (TopLevel.GetTopLevel(this)?.DataContext as Screens)?.Mods;

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        ShowTab(Mod?.Body?.Open == true);
        if (Mod != null && hadKeyboard is { Length: > 0 }) Dispatcher.UIThread.Post(GiveBack, DispatcherPriority.Loaded);
    }

    // The button that was pressed may be a new one now, or gone ("Reset"): then its neighbor of the same body part gets the keyboard.
    void GiveBack() {
        if (hadKeyboard is not { } name || TopLevel.GetTopLevel(this) is not { FocusManager: { } focus } top) return;
        if (focus.GetFocusedElement() is Control { IsEffectivelyVisible: true } now && now != top && TopLevel.GetTopLevel(now) != null) return;
        UpdateLayout();
        var there = this.GetVisualDescendants().OfType<Control>().Where(c => c is { Focusable: true, IsEffectivelyVisible: true, IsEffectivelyEnabled: true }).ToList();
        string Name(Control c) => AutomationProperties.GetName(c) ?? "";
        (there.FirstOrDefault(c => Name(c) == name) ?? there.FirstOrDefault(c => Name(c).Split(": ")[0] == name.Split(": ")[0]))?.Focus(NavigationMethod.Directional);
    }

    void ShowTab(bool body) {
        (BodyView.IsVisible, OutfitView.IsVisible) = (body, !body);
        BodyTab.Classes.Set("on", body);
        OutfitTab.Classes.Set("on", !body);
    }

    void PickIcon(object? sender, RoutedEventArgs e) => (Parent?.DataContext as ModRow)?.PickIcon();
    void OpenKeys(object? sender, RoutedEventArgs e) => Page?.Follow(Mod?.KeysLink);
    void OpenSettings(object? sender, RoutedEventArgs e) => Page?.Follow(Mod?.SettingsLink);
    void ShowOutfit(object? sender, RoutedEventArgs e) => PickTab(false);
    void ShowBody(object? sender, RoutedEventArgs e) => PickTab(true);

    void PickTab(bool body) {
        if (Mod?.Body is { } tab) tab.Open = body;
        ShowTab(body);
    }

    void OptionPicked(object? sender, SelectionChangedEventArgs e) {
        if (sender is not ComboBox { DataContext: ModOption option } box || box.SelectedIndex < 0 || box.SelectedIndex == option.Selected || Page is not { } page) return;
        // When the core could not do it, the list goes back to what is really chosen.
        void Settled() {
            if (page.BusyText != null) return;
            page.Changed -= Settled;
            box.SetCurrentValue(ComboBox.SelectedIndexProperty, option.Selected);
        }
        page.Changed += Settled;
        option.Pick(box.SelectedIndex);
    }
}
