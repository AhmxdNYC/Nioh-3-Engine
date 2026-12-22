using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;

namespace Shrine {
    // Mod Forge replaces its own program file, on Windows and Linux. A program cannot be sure that a new one works, and Windows does not
    // let a running one be replaced. So the new program does it, from beside the old one:
    //   1. The running Mod Forge downloads to <program>.new and starts that with --finish-update. It closes only when the new one has
    //      said that it runs (Begin). Until then nothing is changed.
    //   2. The new one waits for the old one to end, keeps it as <program>.old, puts a copy of itself in its place in one step and opens
    //      it (Finish). The window that opens says that it did (Started). Then .old goes.
    //   3. When no window opens, .old is put back and opened, and says what happened.
    // They talk through <program>.update: one line with how far it is, then a text for the player.
    public static class SelfUpdate {
        public const string Argument = "--finish-update";
        const long Largest = 400L * 1024 * 1024;
        const string Ready = "ready", Placed = "placed", Up = "started", Failed = "failed";
        const int Step = 200, ReadyWait = 60000, CloseWait = 120000, StartWait = 120000, FileWait = 20000;  // milliseconds

        internal static UpdatePrograms Programs = new UpdatePrograms();
        internal static Func<string, Uri> Address = url => new Uri(url);  // tests put a server of their own here

        // The file of a release for this system. The name on this PC may have more to it on Linux, where players rename such a file.
        public static string AssetName(bool windows) { return windows ? "Nioh3ModForge.exe" : "Nioh3ModForge-Linux"; }

        // Only a program that is Mod Forge itself may be replaced: not "dotnet", and not one that was started through a link.
        public static bool CanReplace(string exe) { return CanReplace(exe, ForgePath.Windows); }
        internal static bool CanReplace(string exe, bool windows) {
            if (string.IsNullOrEmpty(exe)) return false;
            string name = ForgePath.Name(exe);
            if (windows ? !name.Equals(AssetName(true), StringComparison.OrdinalIgnoreCase) : !name.StartsWith("Nioh3ModForge", StringComparison.OrdinalIgnoreCase)) return false;
            try { return File.Exists(exe) && !AtomicIo.IsLink(exe); } catch (IOException) { return false; } catch (UnauthorizedAccessException) { return false; }
        }

        // ---- 1. the running Mod Forge

        // The new program, downloaded and checked. It is not started yet.
        public static string Download(UpdateInfo update, string exe) {
            if (update == null || !UpdateChecker.IsTrustedReleaseDownloadUrl(update.AppAssetUrl)) throw new IOException("Untrusted update download URL.");
            if (!CanReplace(exe)) throw new IOException("This Mod Forge cannot replace itself.");
            var request = ForgeNet.Request(Address(update.AppAssetUrl));
            request.Method = "GET";
            request.UserAgent = "Nioh3-Mod-Forge";
            request.Timeout = 15000;
            request.ReadWriteTimeout = 30000;
            using (var answer = (HttpWebResponse)request.GetResponse())
            using (var from = answer.GetResponseStream()) return Save(from, exe, update.AppAssetSize, update.AppAssetDigest, ForgePath.Windows);
        }

        // size 0, digest empty: the release does not say.
        internal static string Save(Stream from, string exe, long size, string digest, bool windows) {
            string staged = exe + ".new", part = exe + ".part";
            try {
                long total = 0;
                string hash;
                var first = new byte[4];
                using (var sha = SHA256.Create())
                using (var to = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None)) {
                    var buffer = new byte[65536];
                    int read;
                    while ((read = from.Read(buffer, 0, buffer.Length)) > 0) {
                        for (int i = 0; i < read && total + i < first.Length; i++) first[total + i] = buffer[i];
                        total += read;
                        if (total > Largest) throw new IOException("The downloaded update is larger than " + Largest / 1024 / 1024 + " MB.");
                        sha.TransformBlock(buffer, 0, read, null, 0);
                        to.Write(buffer, 0, read);
                    }
                    sha.TransformFinalBlock(buffer, 0, 0);
                    hash = BitConverter.ToString(sha.Hash).Replace("-", "");
                    to.Flush(true);
                }
                if (size > 0 && total != size) throw new IOException("The download is not complete (" + total + " of " + size + " bytes).");
                if (!string.IsNullOrEmpty(digest) && digest.StartsWith("sha256:", StringComparison.OrdinalIgnoreCase) && !digest.Substring(7).Equals(hash, StringComparison.OrdinalIgnoreCase))
                    throw new IOException("The downloaded file is not the one of the release (its checksum is different).");
                bool program = windows ? first[0] == 'M' && first[1] == 'Z' : first[0] == 0x7F && first[1] == 'E' && first[2] == 'L' && first[3] == 'F';
                if (total < 4096 || !program) throw new IOException("The downloaded update is not a " + (windows ? "Windows" : "Linux") + " program.");
                ForgePath.MakeRunnable(part);
                AtomicIo.PutInPlace(part, staged);
                return staged;
            } finally { Remove(part); }
        }

        // Starts the downloaded program and waits until it says that it runs. null: it does, and the caller has to end now; it takes over from
        // there. Otherwise what went wrong: nothing is changed, and the caller stays. It can take seconds: not on the window's thread.
        // reopen: open the new window afterwards. Without it (started by Steam or the game) only the file is replaced.
        public static string Begin(string exe, string root, string settings, bool reopen) {
            string staged = exe + ".new";
            UpdateProgram next = null;
            try {
                if (!File.Exists(staged)) return "The downloaded update is gone. Download it again.";
                Remove(Note(exe));
                var words = new List<string> { Argument, Process.GetCurrentProcess().Id.ToString(CultureInfo.InvariantCulture), "--target", exe };
                if (reopen) words.Add("--reopen");
                words.AddRange(Same(root, settings));
                next = Programs.Start(staged, words);
                for (int waited = 0; waited < ReadyWait; waited += Step) {
                    string[] said = Read(exe);
                    if (said != null && said[0] == Ready) return null;
                    if (said != null && said[0] == Failed) { Remove(Note(exe)); return said[1]; }
                    if (next.Ended) return "The new Mod Forge does not start on this PC. Nothing was changed.";
                    Programs.Pause(Step);
                }
                next.End();
                return "The new Mod Forge did not answer. Nothing was changed.";
            } catch (Exception error) {
                if (next != null) next.End();
                return "The new Mod Forge could not be started: " + error.Message + " Nothing was changed.";
            }
        }

        static IEnumerable<string> Same(string root, string settings) {
            if (!string.IsNullOrEmpty(root)) { yield return "--root"; yield return root; }
            if (!string.IsNullOrEmpty(settings)) { yield return "--settings"; yield return settings; }
        }

        // ---- 2. the new program, in the place of a window. What to exit with, or null when it was not started for this.

        internal static int? Run(string[] args, string self, string root, string settings) {
            int at = Array.FindIndex(args, a => a.Equals(Argument, StringComparison.OrdinalIgnoreCase)), pid;
            if (at < 0) return null;
            int target = Array.FindIndex(args, a => a.Equals("--target", StringComparison.OrdinalIgnoreCase));
            if (at + 1 >= args.Length || !int.TryParse(args[at + 1], NumberStyles.None, CultureInfo.InvariantCulture, out pid) || target < 0 || target + 1 >= args.Length) return 2;
            string exe = args[target + 1];
            // Only the program this one was downloaded for.
            if (string.IsNullOrEmpty(self) || !ForgePath.Same(self, exe + ".new") || !CanReplace(exe)) return 2;
            try { return Finish(exe, pid, args.Contains("--reopen", StringComparer.OrdinalIgnoreCase), root, settings) ? 0 : 1; }
            catch (Exception) { return 1; }  // the version the player had is there and only did not open
        }

        static bool Finish(string exe, int pid, bool reopen, string root, string settings) {
            string old = exe + ".old";
            var before = Programs.Find(pid);  // before the answer: the number is surely still that program
            Write(exe, Ready, "");
            for (int waited = 0; before != null && !before.Ended; waited += Step) {
                if (reopen && waited >= CloseWait) { Write(exe, Failed, "Mod Forge was not updated, because its window stayed open. Try again."); return false; }
                Programs.Pause(Step);
            }
            var words = Same(root, settings).ToList();
            try {
                Copy(exe, old);
                Copy(exe + ".new", exe);
            } catch (Exception error) {
                Remove(old);
                Write(exe, Failed, "Mod Forge was not updated: " + error.Message + " The version you had is still there.");
                if (reopen) Programs.Start(exe, words);
                return false;
            }
            if (!reopen) { Remove(Note(exe)); return true; }  // .old stays until a window has opened (Started)

            UpdateProgram window = null;
            string wrong = null;
            try {
                Write(exe, Placed, "");
                window = Programs.Start(exe, words);
                for (int waited = 0; ; waited += Step) {
                    string[] said = Read(exe);
                    if (said != null && said[0] == Up) break;
                    if (window.Ended) { wrong = "it ended at its start"; break; }
                    if (waited >= StartWait) { wrong = "its window did not open"; window.End(); break; }
                    Programs.Pause(Step);
                }
            } catch (Exception error) { wrong = error.Message; if (window != null) window.End(); }
            if (wrong == null) {
                Remove(old);
                Remove(Note(exe));  // last: the new window waits for this and then removes .new
                return true;
            }
            try {
                Retry(() => AtomicIo.PutInPlace(old, exe));
                Write(exe, Failed, "The new Mod Forge did not start (" + wrong + "). The version you had is back.");
                Programs.Start(exe, words);
            } catch (Exception error) { Write(exe, Failed, "The new Mod Forge did not start (" + wrong + "), and the old one could not be put back: " + error.Message + " It is " + old + "."); }
            return false;
        }

        // A whole file under its name in one step, or no change at all.
        static void Copy(string from, string to) {
            string part = to + ".part";
            try {
                using (var source = new FileStream(from, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var target = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None)) {
                    source.CopyTo(target);
                    target.Flush(true);
                }
                ForgePath.MakeRunnable(part);
                Retry(() => AtomicIo.PutInPlace(part, to));
            } finally { Remove(part); }
        }

        // A program that has just ended, or a virus scanner, holds its file a moment longer.
        static void Retry(Action work) {
            for (int waited = 0; ; waited += Step) {
                try { work(); return; }
                catch (IOException) { if (waited >= FileWait) throw; }
                catch (UnauthorizedAccessException) { if (waited >= FileWait) throw; }
                Programs.Pause(Step);
            }
        }

        // ---- 3. the window that opened

        // Every Mod Forge calls this once its window works. Tells the program that waits for it, removes what an update left, and returns
        // what the player should know about an update that failed (null: nothing). later runs the work that can take seconds.
        public static string Started(string exe, Action<Action> later) {
            if (!CanReplace(exe)) return null;
            string text = null;
            try {
                string[] said = Read(exe);
                bool recent = said != null && DateTime.UtcNow - File.GetLastWriteTimeUtc(Note(exe)) < TimeSpan.FromMinutes(10);
                if (said != null && said[0] == Ready && recent) return null;  // an update waits for another window to close
                if (said != null && said[0] == Placed) Write(exe, Up, "");
                if (said != null && said[0] == Failed) { text = said[1]; Remove(Note(exe)); }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            later(delegate {
                for (int waited = 0; waited < FileWait && File.Exists(Note(exe)) && Left(exe).Any(); waited += Step) Programs.Pause(Step);
                for (int waited = 0; waited < FileWait; waited += Step) {  // the program that did it may still be ending
                    foreach (string file in Left(exe)) Remove(file);
                    if (!Left(exe).Any()) break;
                    Programs.Pause(Step);
                }
                Remove(Note(exe));
            });
            return text;
        }

        static IEnumerable<string> Left(string exe) {
            return new[] { ".new", ".old", ".part", ".new.part", ".old.part" }.Select(end => exe + end).Where(File.Exists);
        }

        // ---- the note between them

        static string Note(string exe) { return exe + ".update"; }

        static string[] Read(string exe) {
            try {
                string[] lines = File.ReadAllText(Note(exe)).Split(new[] { '\n' }, 2);
                return new[] { lines[0], lines.Length > 1 ? lines[1] : "" };
            } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }
        }

        // A note that cannot be written is one that is not read: the other program gives up waiting, and the old version stays.
        static void Write(string exe, string state, string text) {
            try { AtomicIo.WriteBytesAtomic(Path.GetDirectoryName(exe), Note(exe), Encoding.UTF8.GetBytes(state + "\n" + text), null); }
            catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        static void Remove(string file) {
            try { File.Delete(file); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }
    }

    // The programs an update starts and waits for. Tests put made-up ones here.
    class UpdatePrograms {
        public virtual UpdateProgram Start(string file, IList<string> words) {
            var start = new ProcessStartInfo(file, ForgePath.CommandLine(words)) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(file) };
            foreach (string name in new[] { "APPIMAGE", "APPDIR", "ARGV0", "OWD" }) start.EnvironmentVariables.Remove(name);  // those of this program, not of that one
            return new RunningProgram(Process.Start(start));
        }

        // null: it has ended already.
        public virtual UpdateProgram Find(int pid) {
            try { return new RunningProgram(Process.GetProcessById(pid)); } catch (ArgumentException) { return null; }
        }

        public virtual void Pause(int milliseconds) { System.Threading.Thread.Sleep(milliseconds); }

        sealed class RunningProgram : UpdateProgram {
            readonly Process process;
            public RunningProgram(Process process) { this.process = process; }
            public override bool Ended { get { return process.HasExited; } }
            public override void End() {
                try { process.Kill(); process.WaitForExit(5000); } catch (InvalidOperationException) { } catch (System.ComponentModel.Win32Exception) { }
            }
        }
    }

    abstract class UpdateProgram {
        public abstract bool Ended { get; }
        public abstract void End();
    }
}
