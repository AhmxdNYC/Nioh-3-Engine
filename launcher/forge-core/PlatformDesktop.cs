using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // A program to start outside Mod Forge.
    public sealed class ForgeCommand {
        public ProcessStartInfo Start;
        public bool CanFail;  // look for a moment whether it ends with an error; then the next command is tried

        internal static ForgeCommand Of(string program, params string[] words) {
            return new ForgeCommand { Start = new ProcessStartInfo(program, ForgePath.CommandLine(words)) { UseShellExecute = false }, CanFail = true };
        }
    }

    // What the player's desktop does for Mod Forge. Each gives the commands to try, the best one first; none: this desktop cannot.
    public interface IForgeDesktop {
        IList<ForgeCommand> Show(string path, bool isFile);  // a folder in the file manager, or a file selected in its folder
        IList<ForgeCommand> Open(string target);             // a document, a web page or a steam:// link, with the program for it
    }

    public sealed class WindowsDesktop : IForgeDesktop {
        // explorer.exe "<folder>" opens a folder; explorer.exe /select,"<file>" opens its folder with the file selected.
        public IList<ForgeCommand> Show(string path, bool isFile) {
            if (path.IndexOf('"') >= 0) throw new IOException("That path cannot be opened.");
            string explorer = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "explorer.exe");
            if (!File.Exists(explorer)) explorer = "explorer.exe";
            return new[] { new ForgeCommand { Start = new ProcessStartInfo(explorer, (isFile ? "/select," : "") + "\"" + path + "\"") { UseShellExecute = false } } };
        }
        public IList<ForgeCommand> Open(string target) {
            return new[] { new ForgeCommand { Start = new ProcessStartInfo(target) { UseShellExecute = true } } };
        }
    }

    public sealed class LinuxDesktop : IForgeDesktop {
        readonly Func<string, bool> has;
        public LinuxDesktop(Func<string, bool> onPath) { has = onPath; }

        IList<ForgeCommand> Found(params ForgeCommand[] commands) { return commands.Where(c => has(c.Start.FileName)).ToList(); }

        // Only the file manager itself can select a file. Without one that answers, xdg-open shows the folder.
        public IList<ForgeCommand> Show(string path, bool isFile) {
            if (!isFile) return Open(path);
            var select = ForgeCommand.Of("dbus-send", "--session", "--print-reply", "--reply-timeout=2000", "--dest=org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                "org.freedesktop.FileManager1.ShowItems", "array:string:" + Address(path), "string:");
            return Found(select, ForgeCommand.Of("xdg-open", Path.GetDirectoryName(path)));
        }

        public IList<ForgeCommand> Open(string target) {
            return target.StartsWith("steam:", StringComparison.Ordinal)
                ? Found(ForgeCommand.Of("steam", target), ForgeCommand.Of("xdg-open", target), ForgeCommand.Of("flatpak", "run", "com.valvesoftware.Steam", target))
                : Found(ForgeCommand.Of("xdg-open", target));
        }

        // A message of its own (ForgePlatform.Tell). notify-send reads its text as markup.
        internal IList<ForgeCommand> Tell(string title, string text) {
            return Found(ForgeCommand.Of("zenity", "--error", "--no-markup", "--title=" + title, "--text=" + text), ForgeCommand.Of("kdialog", "--title", title, "--error", text),
                ForgeCommand.Of("notify-send", "--urgency=critical", "--", title, text.Replace("&", "&amp;").Replace("<", "&lt;").Replace(">", "&gt;")));
        }

        // file:///... with everything escaped, the comma too: dbus-send separates the texts of a list with it.
        internal static string Address(string path) { return "file://" + string.Join("/", path.Split('/').Select(Uri.EscapeDataString).ToArray()).Replace(",", "%2C"); }

        // The entry in the list of programs, as the Start menu shortcut on Windows. GNOME looks for the program under the name as it is
        // written here, and a % is written %%: so such a program is started by env. %F: files dropped on the entry.
        internal static string MenuEntry(string exe, string icon) {
            var quoted = new StringBuilder();
            foreach (char c in exe) quoted.Append(c == '\\' ? "\\\\\\\\" : c == '"' || c == '`' || c == '$' ? "\\\\" + c : c == '%' ? "%%" : c.ToString());
            return "[Desktop Entry]\nType=Application\nName=Nioh 3 Mod Forge\nComment=Mod Manager, Settings & Hotkeys\nExec=" + (exe.IndexOf('%') >= 0 ? "env " : "") + "\"" + quoted + "\" -- %F\nIcon=" + icon.Replace("\\", "\\\\") + "\nTerminal=false\nCategories=Game;\n";
        }

        internal const string MenuFile = "nioh3-mod-forge.desktop";
        internal static string Icon(string programs) { return Path.Combine(Path.GetDirectoryName(programs), "nioh3-shrine", "icon.png"); }

        internal static void WriteMenuEntry(string programs, string exe) {
            string icon = Icon(programs);
            string file = Path.Combine(programs, MenuFile), text = MenuEntry(exe, icon);
            if (!File.Exists(icon)) {
                Directory.CreateDirectory(Path.GetDirectoryName(icon));
                using (var from = typeof(LinuxDesktop).Assembly.GetManifestResourceStream("Shrine.icon.png"))
                using (var to = File.Create(icon)) from.CopyTo(to);
            }
            if (File.Exists(file) && (AtomicIo.IsLink(file) || File.ReadAllText(file) == text)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllText(file, text, new UTF8Encoding(false));
        }
    }
}
