using System.Collections.Generic;
using Avalonia.Input;

namespace Forge.App;

/// <summary>
/// The Windows virtual key code of a key, on every system: the mods and their files use these codes. A key without one here (media keys,
/// keys Avalonia has no name for) has null, never a guess.
/// </summary>
public static class VirtualKeys {
    public const int Mouse4 = 0x05, Mouse5 = 0x06;

    static readonly Dictionary<Key, int> Codes = Fill();

    public static int? Of(Key key) => Codes.TryGetValue(key, out int code) ? code : null;

    static Dictionary<Key, int> Fill() {
        var codes = new Dictionary<Key, int> {
            [Key.Back] = 0x08, [Key.Tab] = 0x09, [Key.Enter] = 0x0D, [Key.Pause] = 0x13, [Key.CapsLock] = 0x14, [Key.Escape] = 0x1B, [Key.Space] = 0x20,
            [Key.PageUp] = 0x21, [Key.PageDown] = 0x22, [Key.End] = 0x23, [Key.Home] = 0x24, [Key.Left] = 0x25, [Key.Up] = 0x26, [Key.Right] = 0x27, [Key.Down] = 0x28,
            [Key.PrintScreen] = 0x2C, [Key.Insert] = 0x2D, [Key.Delete] = 0x2E, [Key.Apps] = 0x5D,
            [Key.LWin] = 0x5B, [Key.RWin] = 0x5C, [Key.LeftShift] = 0xA0, [Key.RightShift] = 0xA1, [Key.LeftCtrl] = 0xA2, [Key.RightCtrl] = 0xA3, [Key.LeftAlt] = 0xA4, [Key.RightAlt] = 0xA5,
            [Key.Multiply] = 0x6A, [Key.Add] = 0x6B, [Key.Separator] = 0x6C, [Key.Subtract] = 0x6D, [Key.Decimal] = 0x6E, [Key.Divide] = 0x6F, [Key.NumLock] = 0x90, [Key.Scroll] = 0x91,
            [Key.OemSemicolon] = 0xBA, [Key.OemPlus] = 0xBB, [Key.OemComma] = 0xBC, [Key.OemMinus] = 0xBD, [Key.OemPeriod] = 0xBE, [Key.OemQuestion] = 0xBF, [Key.OemTilde] = 0xC0,
            [Key.OemOpenBrackets] = 0xDB, [Key.OemPipe] = 0xDC, [Key.OemCloseBrackets] = 0xDD, [Key.OemQuotes] = 0xDE, [Key.OemBackslash] = 0xE2
        };
        void Row(Key first, Key last, int code) { for (var key = first; key <= last; key++) codes[key] = code++; }
        Row(Key.D0, Key.D9, 0x30);
        Row(Key.A, Key.Z, 0x41);
        Row(Key.NumPad0, Key.NumPad9, 0x60);
        Row(Key.F1, Key.F24, 0x70);
        return codes;
    }
}
