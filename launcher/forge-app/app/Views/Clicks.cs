using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using Forge.App.Dialogs;
using Shrine;

namespace Forge.App.Views;

/// <summary>
/// Tells the core about every button, switch and menu entry that is used, once each, however it was pressed. It hears of a click before
/// the button does what it is for, so the line in the activity log comes before the lines of what follows.
/// </summary>
public sealed class Clicks : AvaloniaObject {
    /// <summary>What the log says instead of the text on a button: that text may be a name the player typed, or there is none.
    /// Empty: nothing is told.</summary>
    public static readonly AttachedProperty<string?> SaysProperty = AvaloniaProperty.RegisterAttached<Clicks, Control, string?>("Says");
    /// <summary>This button is a switch, and its class "on" is what it stands at.</summary>
    public static readonly AttachedProperty<bool> SwitchProperty = AvaloniaProperty.RegisterAttached<Clicks, Control, bool>("Switch");

    public static string? GetSays(Control at) => at.GetValue(SaysProperty);
    public static void SetSays(Control at, string? value) => at.SetValue(SaysProperty, value);
    public static bool GetSwitch(Control at) => at.GetValue(SwitchProperty);
    public static void SetSwitch(Control at, bool value) => at.SetValue(SwitchProperty, value);

    static bool listening;

    /// <summary>From now on, for the whole program. A window before the main one has no core to tell.</summary>
    public static void Listen() {
        if (listening) return;
        listening = true;
        Button.ClickEvent.AddClassHandler<Button>(Pressed, handledEventsToo: true);
    }

    static void Pressed(Button button, RoutedEventArgs e) {
        // The ends of a scroll bar and of a slider are no buttons to the player. A number with + and - is told by the core, once it stands still.
        if (e.Source != button || button is RepeatButton || GetSays(button) == "") return;
        bool? on = button is ToggleButton toggle ? toggle.IsChecked : GetSwitch(button) ? !button.Classes.Contains("on") : null;
        Shell(button)?.Clicked(Where(button), Words(button), button.Name ?? "", on);
    }

    /// <summary>What the log calls this button. A switch has the word that was on it when it was pressed.</summary>
    public static string Words(Button button) => GetSays(button) ?? (GetSwitch(button) ? button.Classes.Contains("on") ? "On" : "Off"
        : button.DataContext is ForgeMenuItem entry ? entry.Text ?? "" : TextOf(button.Content));

    /// <summary>The entries of a menu, each telling that it was chosen before it does its work: a drawn menu tells of a click only
    /// after that. Entries below another one are names, some of them typed by the player, so only the entry above is told.</summary>
    public static IEnumerable<ForgeMenuItem> Told(Control owner, IEnumerable<ForgeMenuItem> entries, string? above = null) {
        foreach (var entry in entries) {
            if (entry.Run is { } run) entry.Run = () => { Shell(owner)?.Clicked(Where(owner), above ?? entry.Text, "", null); run(); };
            if (entry.Items is { } below) entry.Items = [.. Told(owner, below, above ?? entry.Text)];
            yield return entry;
        }
    }

    static ForgeShell? Shell(Control at) => TopLevel.GetTopLevel(at) is MainWindow { DataContext: Screens screens } ? screens.Shell : null;

    static string Where(Control at) => at.FindAncestorOfType<Card>() is { } card ? GetSays(card) ?? AutomationProperties.GetName(card) ?? "dialog"
        : at.FindAncestorOfType<FileDialogRoot>() != null ? "File dialog" : "main";

    static string TextOf(object? content) => content switch {
        string text => text,
        Visual { IsVisible: false } => "",
        TextBlock block => block.Text ?? "",
        Panel panel => string.Join(" ", panel.Children.Select(TextOf).Where(t => t.Length > 0)),
        Decorator { Child: { } child } => TextOf(child),
        ContentControl inner => TextOf(inner.Content),
        _ => ""
    };
}
