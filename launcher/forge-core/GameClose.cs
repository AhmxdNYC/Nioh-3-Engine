using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

namespace Shrine {
    // One X11 window, as far as closing needs it.
    internal sealed class XWindow {
        public IntPtr Id;
        public int Pid;          // _NET_WM_PID, 0 = not said
        public string Class;     // WM_CLASS, its parts separated by a space
        public bool Closes;      // understands WM_DELETE_WINDOW
        public bool Visible;
        public bool Owned;       // a dialog of another window
    }

    internal interface IXDisplay : IDisposable {
        List<XWindow> Windows();
        bool Close(XWindow window);  // false = the window was gone or the request was not sent
    }

    // Asks a program on Linux to close. SIGTERM ends a Windows program under Wine and Proton within milliseconds, without WM_CLOSE. So that
    // one is asked through its window: Wine turns WM_DELETE_WINDOW into WM_CLOSE. A native program gets SIGTERM, which it can handle.
    internal sealed class LinuxClose {
        const int Sigterm = 15;
        readonly string proc;
        readonly Func<string, string, IXDisplay> open;  // (DISPLAY, XAUTHORITY or null); null = cannot be opened
        readonly Action<int, int> signal;
        readonly Action<string> log;
        readonly Func<string, string> linkTarget;  // null = cannot be read

        public LinuxClose(string procRoot, Func<string, string> readLink, Func<string, string, IXDisplay> openDisplay, Action<int, int> sendSignal, Action<string> write) {
            proc = procRoot; linkTarget = readLink; open = openDisplay; signal = sendSignal; log = write;
        }

        public static LinuxClose Real(Action<string> write) {
            return new LinuxClose("/proc", LinkTarget, X11Display.Open, (pid, number) => kill(pid, number), write);
        }
        [DllImport("libc")] static extern int kill(int pid, int signal);
        [DllImport("libc")] static extern IntPtr readlink(string path, byte[] target, IntPtr size);
        static string LinkTarget(string path) {
            var target = new byte[4096];
            int n = readlink(path, target, new IntPtr(target.Length)).ToInt32();
            return n > 0 ? Encoding.UTF8.GetString(target, 0, n) : null;
        }

        // Only asks; the caller waits and looks whether the program is gone.
        public void Ask(int pid) {
            if (IsNative(linkTarget(Path.Combine(proc, Number(pid), "exe")))) { log("PID " + pid + ": sent SIGTERM"); signal(pid, Sigterm); return; }
            string problem;
            try { problem = AskWindows(pid); }
            catch (DllNotFoundException) { problem = "libX11 is missing"; }
            catch (Exception e) { problem = e.GetType().Name + ": " + e.Message; }
            if (problem == null) { log("PID " + pid + ": asked to close through its window"); return; }
            log("PID " + pid + ": could not be asked to close through its window (" + problem + "); sent SIGTERM");
            signal(pid, Sigterm);
        }

        // null = at least one window was asked, else why not.
        string AskWindows(int pid) {
            var env = Variables(Read(pid, "environ"));
            string display, authority;
            if (!env.TryGetValue("DISPLAY", out display) || display.Length == 0) return "it has no DISPLAY";
            if (!env.TryGetValue("XAUTHORITY", out authority) || authority.Length == 0) authority = null;
            else if (!File.Exists(authority)) {
                // Proton's container can have the file at a place of its own
                string inside = Path.Combine(proc, Number(pid), "root") + authority;
                if (File.Exists(inside)) authority = inside;
            }
            using (var x = open(display, authority)) {
                if (x == null) return "display " + display + " cannot be opened";
                var windows = Choose(x.Windows(), OwnPids(pid, Read(pid, "status")));
                if (windows.Count == 0) return "no window of it was found";
                int asked = 0;
                foreach (var w in windows) if (x.Close(w)) asked++;
                return asked > 0 ? null : "its window was gone";
            }
        }

        // The program's windows that can be closed: the visible ones, or the hidden ones if none is visible (minimised). `pids` = its PID from
        // our side to its own. A window says the PID the program sees itself. In a container that can be a small number another program has
        // too, so there the window's class must be the game's as well.
        internal static List<XWindow> Choose(IEnumerable<XWindow> all, int[] pids) {
            int own = pids[pids.Length - 1];
            var mine = all.Where(w => w.Closes && !w.Owned && w.Pid == own && (pids.Length == 1 || IsGameClass(w.Class))).ToList();
            var visible = mine.Where(w => w.Visible).ToList();
            return visible.Count > 0 ? visible : mine;
        }

        static bool IsGameClass(string name) {
            return (name ?? "").Split(' ').Any(p => p.Equals("steam_app_3681010", StringComparison.OrdinalIgnoreCase) || p.Equals("nioh3.exe", StringComparison.OrdinalIgnoreCase));
        }

        internal static int[] OwnPids(int pid, string status) {
            foreach (string line in status.Split('\n')) {
                if (!line.StartsWith("NSpid:", StringComparison.Ordinal)) continue;
                var found = new List<int>();
                foreach (string part in line.Substring(6).Split(new[] { ' ', '\t', '\r' }, StringSplitOptions.RemoveEmptyEntries)) {
                    int n;
                    if (int.TryParse(part, out n)) found.Add(n);
                }
                if (found.Count > 0) return found.ToArray();
            }
            return new[] { pid };
        }

        // The name says nothing: a Linux program can be called Nioh3.exe too. What really runs a Windows program is Wine's loader (wine64,
        // wine64-preloader, ...). Not known counts as a Windows program: that way ends with SIGTERM too when it has no window.
        internal static bool IsNative(string runs) {
            return !string.IsNullOrEmpty(runs) && ForgePath.Name(runs).IndexOf("wine", StringComparison.OrdinalIgnoreCase) < 0;
        }

        internal static Dictionary<string, string> Variables(string environ) {
            var found = new Dictionary<string, string>();
            foreach (string entry in environ.Split('\0')) {
                int at = entry.IndexOf('=');
                if (at > 0 && !found.ContainsKey(entry.Substring(0, at))) found[entry.Substring(0, at)] = entry.Substring(at + 1);
            }
            return found;
        }

        static string Number(int pid) { return pid.ToString(System.Globalization.CultureInfo.InvariantCulture); }

        // The whole file: Steam gives a game more than 8 KB of variables.
        string Read(int pid, string name) {
            try {
                using (var f = new FileStream(Path.Combine(proc, Number(pid), name), FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                using (var all = new MemoryStream()) {
                    f.CopyTo(all);
                    return Encoding.UTF8.GetString(all.ToArray());
                }
            } catch (IOException) { return ""; } catch (UnauthorizedAccessException) { return ""; }
        }
    }

    // A connection of our own to an X server. Only for 64-bit Linux, like the game.
    internal sealed class X11Display : IXDisplay {
        const string X11 = "libX11.so.6";
        const int ClientMessage = 33, IsViewable = 2, MapStateAt = 92;  // map_state in XWindowAttributes
        static readonly object Gate = new object();
        static readonly ErrorHandler Ignore = CountError;  // kept here: X calls it
        static int errors;

        IntPtr display;
        IntPtr handlerBefore;

        // An error (a window that has just closed) must not reach the default handler: that one ends Mod Forge.
        static int CountError(IntPtr d, IntPtr error) { errors++; return 0; }

        public static IXDisplay Open(string name, string authority) {
            System.Threading.Monitor.Enter(Gate);  // the error handler and XAUTHORITY belong to the whole process; Dispose lets go
            bool opened = false;
            try {
                // libX11 reads the C environment, which Environment.SetEnvironmentVariable does not change
                IntPtr d;
                if (authority == null) d = XOpenDisplay(name);
                else {
                    string before = Marshal.PtrToStringAnsi(getenv("XAUTHORITY"));
                    setenv("XAUTHORITY", authority, 1);
                    try { d = XOpenDisplay(name); }
                    finally { if (before == null) unsetenv("XAUTHORITY"); else setenv("XAUTHORITY", before, 1); }
                }
                if (d == IntPtr.Zero) return null;
                opened = true;
                return new X11Display { display = d, handlerBefore = XSetErrorHandler(Marshal.GetFunctionPointerForDelegate(Ignore)) };
            } finally { if (!opened) System.Threading.Monitor.Exit(Gate); }
        }

        public void Dispose() {
            if (display == IntPtr.Zero) return;
            try {
                XCloseDisplay(display);
                XSetErrorHandler(handlerBefore);
            } finally {
                display = IntPtr.Zero;
                System.Threading.Monitor.Exit(Gate);
            }
        }

        IntPtr Atom(string name) { return XInternAtom(display, name, 0); }

        public List<XWindow> Windows() {
            var found = new List<XWindow>();
            IntPtr pid = Atom("_NET_WM_PID"), type = Atom("WM_CLASS"), protocols = Atom("WM_PROTOCOLS"), delete = Atom("WM_DELETE_WINDOW"), owner = Atom("WM_TRANSIENT_FOR");
            var open = new Stack<IntPtr>();
            for (int s = 0; s < XScreenCount(display); s++) open.Push(XRootWindow(display, s));
            while (open.Count > 0) {
                IntPtr w = open.Pop();
                var says = Numbers(w, pid);
                if (says.Length > 0) found.Add(new XWindow {
                    Id = w,
                    Pid = (int)says[0].ToInt64(),
                    Class = Text(w, type),
                    Closes = Numbers(w, protocols).Contains(delete),
                    Owned = Numbers(w, owner).Any(o => o != IntPtr.Zero),
                    Visible = Viewable(w),
                });
                else foreach (IntPtr child in Children(w)) open.Push(child);  // a window manager puts a program's window into a frame of its own
            }
            return found;
        }

        public bool Close(XWindow window) {
            var e = new ClientMessageEvent {
                Type = ClientMessage, Window = window.Id, MessageType = Atom("WM_PROTOCOLS"), Format = 32, Data0 = Atom("WM_DELETE_WINDOW"),  // Data1 = 0: CurrentTime
            };
            errors = 0;
            int sent = XSendEvent(display, window.Id, 0, IntPtr.Zero, ref e);
            XSync(display, 0);  // until the server has it, and has said if the window is gone
            return sent != 0 && errors == 0;
        }

        IntPtr[] Children(IntPtr w) {
            IntPtr root, parent, list;
            uint count;
            if (XQueryTree(display, w, out root, out parent, out list, out count) == 0 || list == IntPtr.Zero) return new IntPtr[0];
            try { return Longs(list, (int)count); } finally { XFree(list); }
        }

        bool Viewable(IntPtr w) {
            IntPtr buffer = Marshal.AllocHGlobal(256);
            try { return XGetWindowAttributes(display, w, buffer) != 0 && Marshal.ReadInt32(buffer, MapStateAt) == IsViewable; }
            finally { Marshal.FreeHGlobal(buffer); }
        }

        IntPtr[] Numbers(IntPtr w, IntPtr property) {
            return Property(w, property, 32, Longs) ?? new IntPtr[0];
        }
        string Text(IntPtr w, IntPtr property) {
            return Property(w, property, 8, (data, count) => {
                var bytes = new byte[count];
                Marshal.Copy(data, bytes, 0, count);
                return Encoding.UTF8.GetString(bytes).Replace('\0', ' ').Trim();
            }) ?? "";
        }

        T Property<T>(IntPtr w, IntPtr property, int bits, Func<IntPtr, int, T> read) where T : class {
            IntPtr type, count, more, data;
            int format;
            if (XGetWindowProperty(display, w, property, IntPtr.Zero, new IntPtr(64), 0, IntPtr.Zero, out type, out format, out count, out more, out data) != 0 || data == IntPtr.Zero) return null;
            try { return format == bits ? read(data, count.ToInt32()) : null; } finally { XFree(data); }
        }

        // X gives 32-bit values and window ids as C longs.
        static IntPtr[] Longs(IntPtr data, int count) {
            var all = new IntPtr[count];
            Marshal.Copy(data, all, 0, count);
            return all;
        }

        [StructLayout(LayoutKind.Sequential, Size = 192)]  // the size of XEvent
        struct ClientMessageEvent {
            public int Type;
            public IntPtr Serial;
            public int SendEvent;
            public IntPtr Display, Window, MessageType;
            public int Format;
            public IntPtr Data0, Data1, Data2, Data3, Data4;
        }
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int ErrorHandler(IntPtr display, IntPtr error);

        [DllImport(X11)] static extern IntPtr XOpenDisplay(string name);
        [DllImport(X11)] static extern int XCloseDisplay(IntPtr d);
        [DllImport(X11)] static extern IntPtr XSetErrorHandler(IntPtr handler);
        [DllImport(X11)] static extern int XScreenCount(IntPtr d);
        [DllImport(X11)] static extern IntPtr XRootWindow(IntPtr d, int screen);
        [DllImport(X11)] static extern IntPtr XInternAtom(IntPtr d, string name, int onlyIfExists);
        [DllImport(X11)] static extern int XQueryTree(IntPtr d, IntPtr w, out IntPtr root, out IntPtr parent, out IntPtr children, out uint count);
        [DllImport(X11)] static extern int XGetWindowAttributes(IntPtr d, IntPtr w, IntPtr attributes);
        [DllImport(X11)] static extern int XGetWindowProperty(IntPtr d, IntPtr w, IntPtr property, IntPtr offset, IntPtr length, int delete, IntPtr wanted, out IntPtr type, out int format, out IntPtr count, out IntPtr more, out IntPtr data);
        [DllImport(X11)] static extern int XSendEvent(IntPtr d, IntPtr w, int propagate, IntPtr mask, ref ClientMessageEvent e);
        [DllImport(X11)] static extern int XSync(IntPtr d, int discard);
        [DllImport(X11)] static extern int XFree(IntPtr data);
        [DllImport("libc")] static extern IntPtr getenv(string name);
        [DllImport("libc")] static extern int setenv(string name, string value, int overwrite);
        [DllImport("libc")] static extern int unsetenv(string name);
    }
}
