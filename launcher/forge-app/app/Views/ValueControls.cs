using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows.Input;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Avalonia.Metadata;

namespace Forge.App.Views;

/// <summary>A slider that saves only when it is let go. While it moves, only the text beside it follows.</summary>
public sealed class ValueSlider : Slider {
    bool held;

    public ValueSlider() {
        AddHandler(PointerPressedEvent, (_, e) => held = e.GetCurrentPoint(this).Properties.IsLeftButtonPressed, RoutingStrategies.Tunnel);
        AddHandler(PointerReleasedEvent, (_, _) => Release(), RoutingStrategies.Tunnel | RoutingStrategies.Bubble, true);
        AddHandler(PointerCaptureLostEvent, (_, _) => Release(), RoutingStrategies.Bubble | RoutingStrategies.Direct, true);
    }

    public event EventHandler? Moved;
    public event EventHandler? LetGo;
    protected override Type StyleKeyOverride => typeof(Slider);

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == ValueProperty && held) Moved?.Invoke(this, EventArgs.Empty);
    }

    void Release() {
        if (!held) return;
        held = false;
        LetGo?.Invoke(this, EventArgs.Empty);
    }
}

/// <summary>A list to choose from that tells a choice of the player from a value that was changed elsewhere: only the first one is saved. A plain
/// ComboBox chooses its old entry again when it gets a new list, and that would undo the change.</summary>
public sealed class ChoiceBox : ComboBox {
    public static readonly StyledProperty<IList<string>?> ChoicesProperty = AvaloniaProperty.Register<ChoiceBox, IList<string>?>(nameof(Choices));
    public static readonly StyledProperty<int> ChosenProperty = AvaloniaProperty.Register<ChoiceBox, int>(nameof(Chosen), -1);

    bool showing;

    public ChoiceBox() => SelectionChanged += (_, _) => {
        if (showing || SelectedIndex < 0 || SelectedIndex == Chosen) return;
        Picked?.Invoke(this, SelectedIndex);
        Show();  // what is really chosen, also when it could not be saved
    };

    public event EventHandler<int>? Picked;
    public IList<string>? Choices { get => GetValue(ChoicesProperty); set => SetValue(ChoicesProperty, value); }
    public int Chosen { get => GetValue(ChosenProperty); set => SetValue(ChosenProperty, value); }
    protected override Type StyleKeyOverride => typeof(ComboBox);

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == ChoicesProperty || change.Property == ChosenProperty) Show();
    }

    void Show() {
        showing = true;
        if (Choices != null && !(ItemsSource is IEnumerable<string> old && old.SequenceEqual(Choices))) ItemsSource = Choices;
        SelectedIndex = Chosen < ItemCount ? Chosen : -1;
        showing = false;
    }
}

/// <summary>A text box for one value: Enter or a click elsewhere saves, Escape brings the old value back. After that it shows the value
/// there is, also when the new one was refused. Save gets the new text; without it Value itself is set.</summary>
public sealed class ValueBox : TextBox {
    public static readonly StyledProperty<string?> ValueProperty = AvaloniaProperty.Register<ValueBox, string?>(nameof(Value));
    public static readonly StyledProperty<ICommand?> SaveProperty = AvaloniaProperty.Register<ValueBox, ICommand?>(nameof(Save));

    // Kept from the moment it is there: a box that is taken off the screen has lost its binding when it loses the keyboard.
    ICommand? save;

    public string? Value { get => GetValue(ValueProperty); set => SetValue(ValueProperty, value); }
    public ICommand? Save { get => GetValue(SaveProperty); set => SetValue(SaveProperty, value); }
    protected override Type StyleKeyOverride => typeof(TextBox);

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == ValueProperty && DataContext != null) Text = Value;
        if (change.Property == SaveProperty && Save != null) save = Save;
    }

    protected override void OnKeyDown(KeyEventArgs e) {
        if (e.Key == Key.Enter) { Commit(); SelectAll(); e.Handled = true; }
        else if (e.Key == Key.Escape && Text != Value) { Text = Value; SelectAll(); e.Handled = true; }
        base.OnKeyDown(e);
    }

    protected override void OnLostFocus(FocusChangedEventArgs e) {
        base.OnLostFocus(e);
        Commit();
    }

    void Commit() {
        if (Text == Value) return;
        if (save != null) save.Execute(Text ?? ""); else SetCurrentValue(ValueProperty, Text ?? "");
        Text = Value;
    }
}

/// <summary>The controls for each kind of value.</summary>
public sealed class Kinds { [Content] public Dictionary<string, IDataTemplate> All { get; } = []; }

/// <summary>Makes only the controls a row needs, and other ones when the kind of its value changes. Not before the row is in the window: controls
/// made earlier would miss the styles that depend on the page around them.</summary>
public sealed class ByKind : Decorator {
    public static readonly StyledProperty<object?> KindProperty = AvaloniaProperty.Register<ByKind, object?>(nameof(Kind));

    public object? Kind { get => GetValue(KindProperty); set => SetValue(KindProperty, value); }
    public Kinds? Of { get; set; }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if (change.Property == KindProperty && ((ILogical)this).IsAttachedToLogicalTree) Make();
    }

    protected override void OnAttachedToLogicalTree(LogicalTreeAttachmentEventArgs e) {
        base.OnAttachedToLogicalTree(e);
        if (Child == null) Make();
    }

    void Make() => Child = Kind == null ? null : Of?.All[Kind.ToString()!].Build(DataContext);
}
