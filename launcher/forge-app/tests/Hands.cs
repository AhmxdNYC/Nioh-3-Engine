using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;

namespace Forge.App.Tests;

/// <summary>Mouse and keyboard.</summary>
public static class Hands {
    public static Point Middle(Window window, Visual target) => target.TranslatePoint(new Point(target.Bounds.Width / 2, target.Bounds.Height / 2), window)!.Value;

    public static void Click(Window window, Visual target) {
        var at = Middle(window, target);
        window.MouseMove(at);
        window.MouseDown(at, MouseButton.Left);
        window.MouseUp(at, MouseButton.Left);
        Setup.Settle();
    }

    /// <summary>Scrolls there first.</summary>
    public static void ClickFar(Window window, Control target) {
        target.BringIntoView();
        Setup.Settle();
        Click(window, target);
    }

    /// <summary>Another window is in front now. Without a desktop nothing tells a window so.</summary>
    public static void Leave(Window window) {
        typeof(WindowBase).GetMethod("HandleDeactivated", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!.Invoke(window, null);
        Setup.Settle();
    }

    public static void Press(Window window, PhysicalKey key, RawInputModifiers with = RawInputModifiers.None) {
        window.KeyPressQwerty(key, with);
        window.KeyReleaseQwerty(key, with);
        Setup.Settle();
    }
}
