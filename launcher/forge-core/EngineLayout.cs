using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // Where our files live in a Nioh 3 folder. Twins: mod/common/engine_paths_calc.h (the DLLs) and release/engine_layout.py
    // (Setup, updater, Linux Mod Forge); the selftest runs release/tests/engine_layout_vectors.tsv.
    //   classic: all in the game folder.  tidy: <game>\Nioh3Engine\ holds everything of ours but dinput8.dll + the .asi files.
    // Mod Forge keeps talking about "Mods/X/X.dll" or "shrine-names.json" below the game folder in either layout (names in
    // profiles, rules and logs stay the same): At() turns such a name into the real path, Rel() a real path into the name.
    public sealed class EngineLayout {
        public const string FolderName = "Nioh3Engine";
        public const int ModsMax = 180;
        public string Game, Engine, Mods;   // no trailing backslash
        public bool Tidy;
        public string MissingMods;          // the folder ModsFolder names, when it is not there (the game then uses Engine\Mods)

        // Our own names start with one of these and end there or go on with . _ -: every module's file name (ModCatalog) and the rest here.
        static readonly string[] OtherStems = new[] {
            "Nioh3Engine", "Nioh3ModForge", "Nioh3Updater", "Nioh3ModEvents", "Nioh3CrashReports", "Nioh3Reports",
            "Nioh3FightRecorder", "Nioh3Mod", "Nioh3-Mod-Forge", "Nioh3-old-asi-backup", "Nioh3-Emergency-Report", "nioh3-update", "SaveSlots",
        };
        public static readonly string[] Stems = ModCatalog.Shipped.Select(m => m.Stem).Concat(ModCatalog.Replaced.Select(r => "Nioh3" + r[0])).Concat(OtherStems).ToArray();
        static readonly Regex OwnFile = new Regex(@"^(?:(?:" + string.Join("|", Stems.Select(Regex.Escape)) + @")(?=$|[._-])|\.?shrine-|\.nioh3-|\.forge-|Nioh3 Mod Website\.url$"
            + @"|Restore Vanilla Game\.cmd$|Put the mod back\.cmd$|restore-vanilla\.sh$|put-mod-back\.sh$|update-linux\.sh$|catalog\.json$)", RegexOptions.IgnoreCase | RegexOptions.Compiled);
        // Loaders and .asi mods stay beside Nioh3.exe, switched off or not: that is where the ASI loader looks.
        static readonly Regex GameSide = new Regex(@"\.(?:asi|addon|addon64)(?:\..*)?$|^dinput8\.dll", RegexOptions.IgnoreCase | RegexOptions.Compiled);

        static bool IsFolder(string first) {
            return first.Equals("Performance", StringComparison.OrdinalIgnoreCase) || first.Equals("Common", StringComparison.OrdinalIgnoreCase)
                || first.Equals("UI", StringComparison.OrdinalIgnoreCase);
        }

        public static bool IsTidy(bool classicCore, bool tidyCore, bool tidyIni) { return !classicCore && (tidyCore || tidyIni); }

        public static EngineLayout Of(string root) {
            var l = new EngineLayout { Game = root, Engine = root, Mods = "Mods" };
            if (string.IsNullOrEmpty(root)) return l;
            l.Mods = ForgePath.Join(root, "Mods");
            string home = ForgePath.Join(root, FolderName), ini = ForgePath.Join(home, "Nioh3Engine.ini");
            if (!Directory.Exists(home) || !IsTidy(File.Exists(ForgePath.Join(root, "Common/Core.dll")), File.Exists(ForgePath.Join(home, "Common/Core.dll")), File.Exists(ini)))
                return l;
            l.Tidy = true;
            l.Engine = home;
            l.Mods = ForgePath.Join(home, "Mods");
            string named = DecodeModsFolder(ReadIni(ini, "Paths", "ModsFolder"));
            if (named == null) return l;
            string here = ForgePath.FromGame(named);
            if (here != null && Directory.Exists(here)) l.Mods = here;
            else l.MissingMods = named;
            return l;
        }

        // The game folder for a Mod Forge that lies in `start`: start itself, or its parent when start is <game>\Nioh3Engine.
        public static string FindGame(string start) {
            if (string.IsNullOrEmpty(start)) return null;
            string dir = start.TrimEnd('\\', '/');
            if (File.Exists(ForgePath.Join(start, "Nioh3.exe"))) return start;
            string up = Path.GetDirectoryName(dir);
            return Path.GetFileName(dir).Equals(FolderName, StringComparison.OrdinalIgnoreCase) && !string.IsNullOrEmpty(up)
                && File.Exists(ForgePath.Join(up, "Nioh3.exe")) ? up : null;
        }

        // The game this Mod Forge lies in: beside it, or up to four folders up (<game>\Nioh3Engine\Nioh3ModForge on Linux). A link to the
        // program counts as where the program is. null: it is in no game folder.
        public static string FindGameOf(string program) {
            if (string.IsNullOrEmpty(program)) return null;
            foreach (string file in new[] { program, ForgePath.Real(program) }) {
                string dir = Path.GetDirectoryName(file);
                for (int up = 0; up < 4 && !string.IsNullOrEmpty(dir); up++) {
                    string game = FindGame(dir);
                    if (game != null) return game;
                    dir = Path.GetDirectoryName(dir);
                }
            }
            return null;
        }

        // A name below the game folder ("Mods/Training/Nioh3Training.ini", "package/root.rdb") -> the real path.
        public string Path_(string rel) {
            rel = (rel ?? "").Replace('/', '\\');
            if (!Tidy || rel.Length == 0) return ForgePath.Join(Game, rel);
            int cut = rel.IndexOf('\\');
            string first = cut < 0 ? rel : rel.Substring(0, cut);
            if (first.Equals("Mods", StringComparison.OrdinalIgnoreCase)) return cut < 0 ? Mods : ForgePath.Join(Mods, rel.Substring(cut + 1));
            if (IsFolder(first) || (!first.Equals(FolderName, StringComparison.OrdinalIgnoreCase) && OwnFile.IsMatch(first) && !(cut < 0 && GameSide.IsMatch(first)))) return ForgePath.Join(Engine, rel);
            return ForgePath.Join(Game, rel);
        }
        // The exact rule for a package file (engine_paths_calc.h N3P_Target).
        public string Target(string rel) {
            rel = rel.Replace('/', '\\');
            if (rel.StartsWith("Mods\\", StringComparison.OrdinalIgnoreCase)) return ForgePath.Join(Mods, rel.Substring(5));
            return ForgePath.Join(rel.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase) || rel.Equals("Nioh3Engine.asi", StringComparison.OrdinalIgnoreCase) ? Game : Engine, rel);
        }

        public static string At(string root, params string[] parts) {
            return Of(root).Path_(string.Join("\\", parts.Where(p => !string.IsNullOrEmpty(p)).ToArray()));
        }

        // A real path -> its name below the game folder ("Mods\X\X.dll", with \ on Linux too), null when it is in none of our places.
        public static string Rel(string root, string path) {
            var l = Of(root);
            string full = Path.GetFullPath(path);
            if (l.Tidy && ForgePath.Below(l.Mods, full)) return "Mods\\" + Below(l.Mods, full);
            if (l.Tidy && ForgePath.Below(l.Engine, full)) return Below(l.Engine, full);
            return ForgePath.Below(root, full) ? Below(root, full) : null;
        }

        static string Below(string folder, string full) { return full.Substring(ForgePath.Slash(folder).Length).Replace('/', '\\'); }

        // Inside the game folder or the Mods folder that belongs to it.
        public static bool Inside(string root, string path) {
            string full = Path.GetFullPath(path);
            return ForgePath.Below(root, full) || ForgePath.Below(Of(root).Mods, full);
        }

        // Folders whose files belong to the game folder's top level: the game folder, and Nioh3Engine in tidy.
        public static string[] Roots(string root) {
            var l = Of(root);
            return l.Tidy ? new[] { root, l.Engine } : new[] { root };
        }
        // Linux: Mods and mods can both be there. A Windows program under Wine then gets exactly the one it asks for: our DLLs Mods, the
        // Loose File Loader mods. A link from one to the other is no second folder.
        public const string TwoModsText = "There are two folders, Mods and mods. The game sees them as different, so some mods may not load.";
        internal static Func<string, string[]> FolderNames = ForgePath.Windows ? (Func<string, string[]>)(dir => new string[0]) : dir => {
            try { return Directory.GetDirectories(dir).Where(d => !AtomicIo.IsLink(d)).Select(d => Path.GetFileName(d)).ToArray(); }
            catch (IOException) { return new string[0]; } catch (UnauthorizedAccessException) { return new string[0]; }
        };
        public static bool TwoModsFolders(string root) {
            return Roots(root).Any(dir => FolderNames(dir).Count(n => n.Equals("Mods", StringComparison.OrdinalIgnoreCase)) > 1);
        }

        public static IEnumerable<string> TopFiles(string root, string pattern = "*") {
            return Roots(root).SelectMany(d => ForgePath.Files(d, pattern));
        }

        public static string DecodeModsFolder(string raw) {
            string t = (raw ?? "").Trim(' ', '\t', '"');
            var sb = new StringBuilder();
            try {
                for (int i = 0; i < t.Length; ) {
                    Match m = Regex.Match(t.Substring(i), "^(?:%[0-9A-Fa-f]{2})+");
                    if (!m.Success) { sb.Append(t[i++]); continue; }
                    var bytes = new byte[m.Length / 3];
                    for (int k = 0; k < bytes.Length; k++) bytes[k] = Convert.ToByte(m.Value.Substring(k * 3 + 1, 2), 16);
                    sb.Append(new UTF8Encoding(false, true).GetString(bytes));
                    i += m.Length;
                }
            } catch (ArgumentException) { return null; }
            string s = sb.ToString();
            if (s.Any(c => c < 0x20)) return null;
            s = s.Replace('/', '\\');
            s = (s.StartsWith("\\\\") ? "\\" : "") + Regex.Replace(s, @"\\+", "\\");
            s = s.TrimEnd('\\');
            if (s.Length < 4 || s.Length > ModsMax) return null;
            if (!Regex.IsMatch(s, @"^(?:[A-Za-z]:\\|\\\\[^\\])")) return null;
            return s.Split('\\').Contains("..") ? null : s;
        }

        public static string EncodeModsFolder(string folder) {
            var sb = new StringBuilder();
            foreach (byte b in Encoding.UTF8.GetBytes(folder))
                if (b >= 0x20 && b < 0x7F && b != (byte)'%') sb.Append((char)b); else sb.Append('%').Append(b.ToString("X2"));
            return sb.ToString();
        }

        static string ReadIni(string path, string section, string key) {
            try {
                Encoding e;
                bool here = false;
                foreach (string line in AtomicIo.DecodeBytes(File.ReadAllBytes(path), out e).Split('\n')) {
                    string t = line.Trim();
                    if (t.StartsWith("[")) { here = t.TrimStart('[').Split(']')[0].Trim().Equals(section, StringComparison.OrdinalIgnoreCase); continue; }
                    int eq = t.IndexOf('=');
                    if (here && eq > 0 && t[0] != ';' && t.Substring(0, eq).Trim().Equals(key, StringComparison.OrdinalIgnoreCase)) return t.Substring(eq + 1).Trim();
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return "";
        }
    }
}
