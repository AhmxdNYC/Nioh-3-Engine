using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Paths that work on Windows and Linux. Names of files in the game folder ("Mods\X\X.dll", "Mods/X/X.ini") may hold either slash;
    // only Join makes a real path of one. The game (Windows, or Wine on Linux) does not care about upper and lower case, so on Linux
    // Join and Files find "mods" where the code says "Mods".
    public static class ForgePath {
        public static readonly bool Windows = Path.DirectorySeparatorChar == '\\';
        // What Windows does not allow in a file name. The game reads these files as a Windows program, so it holds on Linux too.
        public static readonly char[] BadNameChars = "\"<>|:*?\\/".ToCharArray().Concat(Enumerable.Range(0, 32).Select(i => (char)i)).ToArray();

        // A name of the player's own as the name of a file.
        public static string SafeName(string text) {
            string name = new string((text ?? "").Select(c => BadNameChars.Contains(c) ? '_' : c).ToArray()).Trim(' ', '.');
            return name.Length == 0 ? "_" : name;
        }

        static readonly char[] Slashes = { '\\', '/' };

        // The slashes of this system.
        public static string Native(string rel) {
            return (rel ?? "").Replace(Windows ? '/' : '\\', Path.DirectorySeparatorChar);
        }

        // A name in the game folder as the player reads it: Rel and what is saved have "\" on Linux too.
        public static string Shown(string rel) { return Shown(rel, Windows); }
        internal static string Shown(string rel, bool windows) { return windows ? rel : (rel ?? "").Replace('\\', '/'); }

        // A real folder and a name below it -> the real path; on Linux the way it is really written there, when it exists.
        public static string Join(string dir, string rel) {
            string clean = Native(rel).TrimStart(Path.DirectorySeparatorChar);
            if (Windows || clean.Length == 0) return clean.Length == 0 ? dir : Path.Combine(dir, clean);
            return FindCase(dir, clean, p => File.Exists(p) || Directory.Exists(p), NamesIn);
        }

        static string[] NamesIn(string dir) {
            try { return Directory.Exists(dir) ? Directory.GetFileSystemEntries(dir).Select(p => Path.GetFileName(p)).ToArray() : new string[0]; }
            catch (IOException) { return new string[0]; } catch (UnauthorizedAccessException) { return new string[0]; }
        }

        // Each part: as written when that is there, else the first name that differs only in case, else as written.
        internal static string FindCase(string dir, string rel, Func<string, bool> there, Func<string, string[]> namesIn) {
            string all = Path.Combine(dir, rel);
            if (there(all)) return all;
            string at = dir;
            bool lost = false;
            foreach (string part in rel.Split(Slashes, StringSplitOptions.RemoveEmptyEntries)) {
                string next = Path.Combine(at, part);
                if (!lost && part != "." && part != ".." && !there(next)) {
                    string other = namesIn(at).Where(n => n.Equals(part, StringComparison.OrdinalIgnoreCase)).OrderBy(n => n, StringComparer.Ordinal).FirstOrDefault();
                    if (other == null) lost = true;
                    else next = Path.Combine(at, other);
                }
                at = next;
            }
            return at;
        }

        // The last part of a name with either slash, and the part before it ("" when there is none).
        public static string Name(string rel) {
            string t = rel ?? "";
            return t.Substring(t.LastIndexOfAny(Slashes) + 1);
        }
        public static string Parent(string rel) {
            int cut = (rel ?? "").LastIndexOfAny(Slashes);
            return cut < 0 ? "" : rel.Substring(0, cut);
        }

        static StringComparison Case { get { return Windows ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal; } }

        // A full folder path with exactly one slash at its end.
        public static string Slash(string folder) { return Path.GetFullPath(folder).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar; }
        public static bool Below(string folder, string path) { return Path.GetFullPath(path).StartsWith(Slash(folder), Case); }
        public static bool Same(string a, string b) { return Slash(a).Equals(Slash(b), Case); }

        // Directory.GetFiles / GetDirectories with a pattern, upper and lower case the same on Linux too.
        public static string[] Files(string dir, string pattern) {
#if NET
            if (!Windows) return Directory.GetFiles(dir, pattern, AnyCase);
#endif
            return Directory.GetFiles(dir, pattern);
        }
        public static string[] Folders(string dir, string pattern) {
#if NET
            if (!Windows) return Directory.GetDirectories(dir, pattern, AnyCase);
#endif
            return Directory.GetDirectories(dir, pattern);
        }
#if NET
        static readonly EnumerationOptions AnyCase = new EnumerationOptions { MatchCasing = MatchCasing.CaseInsensitive, MatchType = MatchType.Win32, AttributesToSkip = 0, IgnoreInaccessible = false };
#endif

        // The arguments of a program as one text, split the same way again on Windows and Linux.
        public static string CommandLine(IEnumerable<string> words) { return string.Join(" ", words.Select(Quote).ToArray()); }
        static string Quote(string word) {
            if (word.Length > 0 && word.IndexOfAny(new[] { ' ', '\t', '\n', '\v', '"' }) < 0) return word;
            var text = new System.Text.StringBuilder("\"");
            int slashes = 0;
            foreach (char c in word) {
                if (c == '"') text.Append('\\', slashes + 1);  // before a quote each \ counts double
                slashes = c == '\\' ? slashes + 1 : 0;
                text.Append(c);
            }
            return text.Append('\\', slashes).Append('"').ToString();
        }

        // Linux: a file that may be started, and a program that is found by its name alone.
        public static bool CanRun(string file) {
            if (!File.Exists(file)) return false;
#if NET
            if (!OperatingSystem.IsWindows()) return (File.GetUnixFileMode(file) & (UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute)) != 0;
#endif
            return true;
        }
        public static void MakeRunnable(string file) {
#if NET
            if (!OperatingSystem.IsWindows()) File.SetUnixFileMode(file, File.GetUnixFileMode(file) | UnixFileMode.UserRead | UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute);
#endif
        }
        public static bool OnPath(string program) {
            return (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator).Any(d => d.Length > 0 && CanRun(Path.Combine(d, program)));
        }

        // A folder as the game writes it ("Z:\home\me\Mods") -> the folder on this system; null = a Wine drive that cannot be looked up from here.
        public static string FromGame(string folder) {
            if (Windows || string.IsNullOrEmpty(folder)) return folder;
            return FromZ(folder);
        }
        internal static string FromZ(string path) { return path.StartsWith("Z:\\", StringComparison.OrdinalIgnoreCase) ? "/" + path.Substring(3).Replace('\\', '/') : null; }

        // Where a path really is: Steam's folder is often reached through a link (~/.steam/steam), and Linux itself names the real one.
        public static string Real(string path) {
            string full = Path.GetFullPath(path);
#if NET
            if (Windows) return full;
            string at = "/";
            try {
                foreach (string part in full.Split(Slashes, StringSplitOptions.RemoveEmptyEntries)) {
                    at = Path.Combine(at, part);
                    var link = Directory.ResolveLinkTarget(at, true);
                    if (link != null) at = Real(link.FullName);
                }
                return at;
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
#endif
            return full;
        }
        public static string ToGame(string folder) { return Windows ? folder : "Z:" + folder.Replace('/', '\\'); }
    }
}
