using System;
using System.Windows.Input;

namespace Forge.App;

/// <summary>Lets a button run what the core gives it: an Action.</summary>
public sealed class Do(Action run) : ICommand {
    public event EventHandler? CanExecuteChanged { add { } remove { } }
    public bool CanExecute(object? parameter) => true;
    public void Execute(object? parameter) => run();
}
