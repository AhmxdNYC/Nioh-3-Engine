using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // Unpacks .rar and .7z with a program that is already on this PC. Windows has tar.exe for it, which is bsdtar; on Linux it is mostly bsdtar too.
    static class ArchiveTools {
        // The programs that can do it, the best one first. bsdtar is the last one for .rar, and never for one in several parts: it gives wrong
        // files for that without an error.
        internal static IList<ForgeCommand> For(string archive, string folder, bool parts, bool windows, Func<string, bool> has) {
            var list = new List<ForgeCommand>();
            Action<string, string[]> add = (program, words) => { if (has(program)) list.Add(ForgeCommand.Of(program, words)); };
            bool rar = IsRar(archive);
            // -p-: no question for a password.
            string[] tar = { "-xf", archive, "-C", folder }, seven = { "x", "-y", "-p-", "-o" + folder, archive },
                unrar = { "x", "-y", "-p-", archive, folder.TrimEnd('/', '\\') + (windows ? "\\" : "/") };
            Action addTar = () => add(windows ? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "tar.exe") : "bsdtar", tar);
            string[] programs = new[] { Environment.SpecialFolder.ProgramFiles, Environment.SpecialFolder.ProgramFilesX86 }.Select(f => Environment.GetFolderPath(f)).Distinct().ToArray();
            if (!rar) addTar();
            else if (!windows) add("unrar", unrar);
            else foreach (string place in programs) add(Path.Combine(place, "WinRAR", "UnRAR.exe"), unrar);
            foreach (string name in windows ? programs.Select(f => Path.Combine(f, "7-Zip", "7z.exe")).ToArray() : new[] { "7z", "7zz", "7za" }) add(name, seven);
            if (rar && !parts) addTar();
            return list;
        }

        static bool IsRar(string archive) { return archive.EndsWith(".rar", StringComparison.OrdinalIgnoreCase); }

        // What the player can do. tried: the programs that are here and could not unpack it.
        internal static string Advice(string archive, bool parts, bool windows, IList<string> tried) {
            Func<string, bool> had = name => tried.Any(t => t.EndsWith(name, StringComparison.OrdinalIgnoreCase));
            string install = windows ? (had("7z.exe") ? "" : (parts ? "Windows cannot unpack a .rar in several parts: " : "") + "install 7-Zip, or ")
                : IsRar(archive) ? (had("unrar") ? "" : "install unrar, or ") : tried.Count > 0 ? "" : "install bsdtar or 7z, or ";
            return install + "unpack it yourself and drop the folder";
        }

        internal const string PasswordText = "This archive has a password. Unpack it yourself and drop the folder.";

        internal static void Unpack(string archive, string folder) {
            archive = Path.GetFullPath(archive);  // a name that starts with a - would be read as an option
            folder = Path.GetFullPath(folder);
            string name = Path.GetFileName(archive), wrong = null;
            var rar = IsRar(archive) ? RarFile.Open(archive) : null;
            bool parts = rar != null && rar.HasParts;
            if (rar != null && rar.Password) throw new IOException(PasswordText);
            if (rar != null) archive = rar.Parts[0];
            var commands = For(archive, folder, parts, ForgePath.Windows, ForgePath.Windows ? File.Exists : (Func<string, bool>)ForgePath.OnPath);
            foreach (var command in commands) {
                string error = Run(command);
                if (error == null && (rar == null || rar.CameOut(folder))) return;
                if (error != null && Regex.IsMatch(error, "password|encrypt", RegexOptions.IgnoreCase)) throw new IOException(PasswordText);
                if (error == null) error = "The files that came out are not the ones in the archive. Download it again.";
                if (wrong == null) wrong = error;
                Empty(folder);  // nothing of it for the next program
            }
            throw new IOException("Could not extract " + name + " (" + Advice(archive, parts, ForgePath.Windows, commands.Select(c => c.Start.FileName).ToList()) + ")." + (string.IsNullOrEmpty(wrong) ? "" : " " + wrong));
        }

        static void Empty(string folder) {
            foreach (string path in Directory.GetFileSystemEntries(folder)) {
                if (!Directory.Exists(path)) File.Delete(path);
                else Directory.Delete(path, !AtomicIo.IsLink(path));
            }
        }

        // Without a UTF-8 locale bsdtar and unrar cannot write names with other letters than English ones.
        internal static void Locale(ProcessStartInfo info) {
            var set = info.EnvironmentVariables;
            string locale = new[] { "LC_ALL", "LC_CTYPE", "LANG" }.Where(n => set.ContainsKey(n)).Select(n => set[n]).FirstOrDefault(v => !string.IsNullOrEmpty(v)) ?? "";
            if (locale.IndexOf("utf-8", StringComparison.OrdinalIgnoreCase) < 0 && locale.IndexOf("utf8", StringComparison.OrdinalIgnoreCase) < 0) set["LC_ALL"] = "C.UTF-8";
        }

        // Waits for it. What went wrong, or null.
        static string Run(ForgeCommand command) {
            var info = command.Start;
            info.CreateNoWindow = true;
            info.RedirectStandardError = true;
            info.RedirectStandardOutput = true;
            info.RedirectStandardInput = true;
            if (!ForgePath.Windows) Locale(info);
            var said = new StringBuilder();
            try {
                using (var p = new Process { StartInfo = info }) {
                    // Both are read all the time: a program that lists every file stops when nobody reads it.
                    p.OutputDataReceived += delegate { };
                    p.ErrorDataReceived += (s, e) => { if (e.Data != null) lock (said) if (said.Length < 2000) said.AppendLine(e.Data); };
                    p.Start();
                    p.StandardInput.Close();  // a program that asks something gets no answer, and does not wait for one
                    p.BeginOutputReadLine();
                    p.BeginErrorReadLine();
                    if (!p.WaitForExit(60000)) {
                        try { p.Kill(); } catch (InvalidOperationException) { }
                        return "Timed out while extracting archive.";
                    }
                    p.WaitForExit();  // until the last line has arrived
                    if (p.ExitCode == 0) return null;
                    string text;
                    lock (said) text = said.ToString().Trim();
                    return text.Length > 0 ? text : Path.GetFileName(info.FileName) + " ended with error " + p.ExitCode + ".";
                }
            } catch (Exception error) { return error.Message; }
        }

        // What came out: no links, nothing outside the folder, no file that is too large. Never looks behind a link.
        internal static void Check(string folder, long largest) {
            foreach (string path in Directory.GetFileSystemEntries(folder)) {
                if (AtomicIo.IsLink(path)) throw new IOException("Archive contained an unsafe link or path.");
                if (Directory.Exists(path)) Check(path, largest);
                else if (new FileInfo(path).Length > largest) throw new IOException("Archive contains a file larger than " + largest / 1048576 + " MB.");
            }
        }
    }
}
