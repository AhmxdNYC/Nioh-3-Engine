using System;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Forge.App.Dialogs;

/// <summary>One question on the screen. Its answer starts as the one that changes nothing, so closing it is always safe.</summary>
public abstract class Card : UserControl {
    public event EventHandler? Closed;

    /// <summary>Has the keyboard when the card opens.</summary>
    public abstract Control First { get; }

    /// <summary>Enter, when the button that has the keyboard did not take it.</summary>
    public virtual void Accept() { }

    /// <summary>False while something still runs that must not be left alone.</summary>
    public virtual bool CanClose => true;

    public void Close() { if (CanClose) Closed?.Invoke(this, EventArgs.Empty); }

    protected void Cancel(object? sender, RoutedEventArgs e) => Close();
    protected void Accept(object? sender, RoutedEventArgs e) => Accept();
}
