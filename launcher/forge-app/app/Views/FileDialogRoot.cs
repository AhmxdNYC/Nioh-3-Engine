using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Dialogs;
using Avalonia.Dialogs.Internal;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace Forge.App.Views;

/// <summary>What Avalonia's file dialog is drawn in: our colors, the keyboard goes to the files, and each disk is listed once.</summary>
public sealed class FileDialogRoot : ContentControl {
    // Linux mounts the system disk many times. These places hold the system; "/" and what the player plugged in stay in the list.
    static readonly string[] SystemPlaces = ["/boot", "/efi", "/etc", "/usr", "/var", "/sysroot", "/nix", "/snap", "/ostree", "/dev", "/proc", "/sys", "/run/user"];

    ManagedFileChooserViewModel? model;

    public FileDialogRoot() {
        Background = Look.Find<IBrush>("background");
        Foreground = Look.Find<IBrush>("text");
        KeyboardNavigation.SetTabNavigation(this, KeyboardNavigationMode.Cycle);
        ArrowKeys.Attach(this);
        ArrowKeys.KeepInside(this);
        AddHandler(KeyDownEvent, KeyFirst, RoutingStrategies.Tunnel);
    }

    protected override Type StyleKeyOverride => typeof(ContentControl);

    /// <summary>The disks that say nothing new.</summary>
    public static IEnumerable<ManagedFileChooserItemViewModel> Extra(IEnumerable<ManagedFileChooserItemViewModel> places) {
        var seen = new HashSet<string>();
        foreach (var it in places) {
            string path = it.Path ?? "";
            bool system = it.ItemType == ManagedFileChooserItemType.Volume && SystemPlaces.Any(p => path == p || path.StartsWith(p + "/", StringComparison.Ordinal));
            if (system || !seen.Add(path)) yield return it;
        }
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e) {
        base.OnAttachedToVisualTree(e);
        Dispatcher.UIThread.Post(Start, DispatcherPriority.Loaded);
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e) {
        if (model != null) model.QuickLinks.CollectionChanged -= PlacesChanged;
        model = null;
        base.OnDetachedFromVisualTree(e);
    }

    void Start() {
        if (this.GetVisualDescendants().OfType<ManagedFileChooser>().FirstOrDefault() is not { DataContext: ManagedFileChooserViewModel found } chooser) return;
        model = found;
        model.QuickLinks.CollectionChanged += PlacesChanged;
        Tidy();
        if (chooser.GetVisualDescendants().OfType<TextBox>().FirstOrDefault(b => b is { Name: not "Location", IsEffectivelyVisible: true, Text.Length: > 0 }) is { } name) name.Focus(NavigationMethod.Directional);  // Enter saves right away
        else FocusFirst();
    }

    void FocusFirst() {
        if (this.GetVisualDescendants().OfType<ManagedFileChooser>().FirstOrDefault() is not { } chooser) return;
        UpdateLayout();
        var lists = chooser.GetVisualDescendants().OfType<ListBox>().ToList();
        Control? first = lists.FirstOrDefault(l => l.Name == "PART_Files")?.ContainerFromIndex(0) ?? lists.FirstOrDefault()?.ContainerFromIndex(0);
        (first ?? chooser.GetVisualDescendants().OfType<Button>().FirstOrDefault())?.Focus(NavigationMethod.Directional);
    }

    // Avalonia's dialog needs a double click to open a folder or take a file. Enter does it here, Escape closes the dialog.
    void KeyFirst(object? sender, KeyEventArgs e) {
        if (model == null) return;
        if (e.Key == Key.Escape) model.Cancel();
        else if (e.Key == Key.Enter && (e.Source as Visual)?.FindAncestorOfType<ListBoxItem>(true)?.DataContext is ManagedFileChooserItemViewModel { Path: { } path } it) {
            if (it.ItemType == ManagedFileChooserItemType.File) {
                if (!model.SelectedItems.Contains(it)) model.SelectedItems.Add(it);
                if (model.CanOk(this)) model.Ok();
            } else {
                model.Navigate(path, null);
                Dispatcher.UIThread.Post(FocusFirst, DispatcherPriority.Loaded);
            }
        } else if (e.Key == Key.Enter && e.Source is TextBox { Name: not "Location" } && model.CanOk(this)) model.Ok();  // the name of a new file
        else return;
        e.Handled = true;
    }

    void PlacesChanged(object? sender, NotifyCollectionChangedEventArgs e) => Dispatcher.UIThread.Post(Tidy);

    void Tidy() {
        if (model == null) return;
        foreach (var it in Extra(model.QuickLinks).ToList()) model.QuickLinks.Remove(it);
    }
}
