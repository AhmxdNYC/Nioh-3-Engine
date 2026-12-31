using System;
using System.Collections.Generic;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;
using Forge.App.Dialogs;
using Shrine;

namespace Forge.App.Views;

public partial class MainWindow : Window {
    Screens? screens;

    public MainWindow() {
        InitializeComponent();
        Clicks.Listen();
        _ = new KeyListener(this, () => !Layer.IsOpen && screens?.Hotkeys is { Capture: not null } page ? page : null);  // first: a key that is waited for goes nowhere else
        ArrowKeys.Attach(this);
        _ = new FocusKeeper(this, () => Layer.IsOpen);
        KeyTips.Attach(this);
        Sorting = new RowDrag(this, Page.List, DropMark, () => screens?.Mods);
        FileDrop.Attach(this, DropSign, DropText, () => Layer.IsOpen || screens?.IsUninstalling == true ? null : screens);
        Closing += (_, e) => e.Cancel = e.CloseReason == WindowCloseReason.WindowClosing && (!Layer.CanClose || screens?.Shell.Uninstaller.Running == true);
        Closing += (_, e) => { if (!e.Cancel) FocusManager?.Focus(null); };  // a text that is still being written is saved when its box loses the keyboard
        Closed += (_, _) => { screens?.Shell.Stop(); Listen(null); };
        Activated += (_, _) => screens?.Shell.SetActive(true);
        Deactivated += (_, _) => screens?.Shell.SetActive(false);
    }

    /// <summary>Closes now, or as soon as what still runs may be left alone: the new Mod Forge of an update waits for the end of this one.</summary>
    public void CloseSoon() {
        Close();
        if (!IsVisible) return;
        var again = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
        again.Tick += (_, _) => { if (IsVisible) Close(); if (!IsVisible) again.Stop(); };
        again.Start();
    }

    public RowDrag Sorting { get; }

    /// <summary>What is beside the sidebar: the open page.</summary>
    public Panel PageArea => Pages;
    /// <summary>Where questions are drawn.</summary>
    public DialogLayer Dialogs => Layer;

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        Listen(DataContext as Screens);
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == WindowStateProperty) screens?.Shell.SetHidden(WindowState == WindowState.Minimized);
    }

    void Listen(Screens? next) {
        if (screens != null) {
            screens.Lit -= Light;
            screens.CategoryAsked -= AskCategory;
        }
        screens = next;
        if (screens == null) return;
        screens.Lit += Light;
        screens.CategoryAsked += AskCategory;
    }

    void Light(IReadOnlyList<string> rows) {
        if (screens?.Shell.Page == ForgeLink.Settings) SettingsView.Light(rows);
        else Page.Light(rows);
    }
    void AskCategory() => Dispatcher.UIThread.Post(Side.AskCategory, DispatcherPriority.Loaded);  // after a menu has closed

    protected override void OnKeyDown(KeyEventArgs e) {
        if (!Layer.IsOpen && screens?.IsUninstalling == false && e.Key == Key.F && e.KeyModifiers == KeyModifiers.Control) {
            Bar.FocusSearch();
            e.Handled = true;
        } else if (!Layer.IsOpen && screens?.IsUninstalling == false && e.Key == Key.Escape) e.Handled = Bar.ClearSearch();  // nothing under the keyboard wanted it
        base.OnKeyDown(e);
    }
}
