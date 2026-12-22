using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace Forge.App.Tests;

/// <summary>A desktop of Windows that nobody sees. A program started on it opens its windows there, never in front of the player.</summary>
sealed class HiddenDesktop : IDisposable {
    readonly string name = "forge-app-tests-" + Guid.NewGuid().ToString("N");
    readonly IntPtr desktop;

    public HiddenDesktop() {
        desktop = CreateDesktopW(name, 0, 0, 0, 0x10000000, 0);  // GENERIC_ALL
        if (desktop == 0) throw new Win32Exception();
    }
    public void Dispose() => CloseDesktop(desktop);

    /// <summary>Starts it here with only these variables. What it says goes into the two files.</summary>
    public Process Start(string file, IEnumerable<string> words, IEnumerable<KeyValuePair<string, string>> variables, string said, string wrong) {
        using var output = Open(said);
        using var errors = Open(wrong);
        var how = new StartupInfo { Size = Marshal.SizeOf<StartupInfo>(), Desktop = name, Flags = 0x100, Output = output.DangerousGetHandle(), Errors = errors.DangerousGetHandle() };  // STARTF_USESTDHANDLES
        string line = string.Join(' ', words.Prepend(file).Select(w => '"' + w + '"')), all = string.Concat(variables.OrderBy(v => v.Key, StringComparer.OrdinalIgnoreCase).Select(v => v.Key + "=" + v.Value + "\0")) + "\0";
        if (!CreateProcessW(file, new StringBuilder(line), 0, 0, true, 0x400, all, Path.GetDirectoryName(file), ref how, out var made)) throw new Win32Exception();  // CREATE_UNICODE_ENVIRONMENT
        try { var program = Process.GetProcessById(made.Id); _ = program.SafeHandle; return program; }  // with it Windows keeps the exit code
        finally { CloseHandle(made.Thread); CloseHandle(made.Process); }
    }
    static SafeFileHandle Open(string file) => File.OpenHandle(file, FileMode.Create, FileAccess.Write, FileShare.ReadWrite | FileShare.Inheritable);

    /// <summary>The windows that can be seen on this desktop: their handles and titles.</summary>
    public List<(IntPtr Handle, string Title)> Windows() {
        var found = new List<(IntPtr, string)>();
        EnumDesktopWindows(desktop, (window, _) => {
            // Windows itself puts the sign for the keyboard language on such a desktop, as windows of the program without any size.
            if (!IsWindowVisible(window) || !GetWindowRect(window, out var at) || at.Right <= at.Left || at.Bottom <= at.Top) return true;
            var text = new StringBuilder(500);
            GetWindowTextW(window, text, text.Capacity);
            found.Add((window, text.ToString()));
            return true;
        }, 0);
        return found;
    }

    /// <summary>How many windows this program has on the desktop of the tests: the one the player may be looking at.</summary>
    public static int InFront(int program) {
        int count = 0;
        EnumWindows((window, _) => { _ = GetWindowThreadProcessId(window, out int owner); if (owner == program) count++; return true; }, 0);
        return count;
    }

    /// <summary>As if its X was clicked.</summary>
    public static void Close(IntPtr window) => PostMessageW(window, 0x10, 0, 0);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo {
        public int Size;
        public string? Reserved, Desktop, Title;
        public int X, Y, Width, Height, Columns, Rows, Fill, Flags;
        public short Show, Reserved2;
        public IntPtr Reserved3, Input, Output, Errors;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct Made { public IntPtr Process, Thread; public int Id, ThreadId; }

    [StructLayout(LayoutKind.Sequential)]
    struct Box { public int Left, Top, Right, Bottom; }

    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktopW(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("user32")] static extern bool EnumDesktopWindows(IntPtr desktop, Each each, IntPtr data);
    [DllImport("user32")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr window, out Box at);
    [DllImport("user32")] static extern int GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int most);
    [DllImport("user32")] static extern bool PostMessageW(IntPtr window, int message, IntPtr a, IntPtr b);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcessW(string file, StringBuilder line, IntPtr process, IntPtr thread, bool inherit, int flags, string variables, string? folder, ref StartupInfo how, out Made made);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
}
