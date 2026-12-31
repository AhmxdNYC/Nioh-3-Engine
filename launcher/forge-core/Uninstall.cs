using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // Takes our mods out of the game folder. UninstallPlan.cs decides what goes and what stays, this file does it:
    //   1. the original game files come back, checked by their hashes, before anything is taken away;
    //   2. everything of ours is moved (never deleted) into "<game>\Nioh3 mods removed <date>", with a list of all moves on the disk
    //      before the first one. An error puts every file back; after a power cut the next start does (Recover);
    //   3. that folder goes to the Recycle Bin. Where that is not possible, it stays and the player is told where it is.
    // Files of ours that are in use because they are Mod Forge itself are moved too, and deleted by a hidden helper after it closed.
    public enum UninstallChoice { KeepSettings, Everything }
    public enum UninstallFate { GoesAway, GivenBack, Stays }

    // One file, or one folder that is not looked into.
    public sealed class UninstallFile {
        public string Name { get; internal set; }    // as the player knows it: "Mods/Training/Nioh3Training.dll"
        public string Path { get; internal set; }
        public string Group { get; internal set; }   // what it belongs to: "Programs", "Settings and records", ...
        public string Why { get; internal set; }
        public long Bytes { get; internal set; }
        public UninstallFate Fate { get; internal set; }
    }

    public sealed class UninstallPlan {
        public string Root { get; internal set; }
        public UninstallChoice Choice { get; internal set; }
        public IList<UninstallFile> Files { get; internal set; }
        public string Blocked { get; internal set; }        // why it cannot start now, or null
        public bool CanConfirmSteam { get; internal set; }  // Blocked is only a doubt: after "Verify integrity" in Steam the player may say so
        public bool Nothing { get { return !Files.Any(f => f.Fate != UninstallFate.Stays); } }
        public int Count(UninstallFate fate) { return Files.Count(f => f.Fate == fate); }
        public long Bytes(UninstallFate fate) { return Files.Where(f => f.Fate == fate).Sum(f => f.Bytes); }
        internal List<UninstallOp> Ops = new List<UninstallOp>();
        internal List<string> Areas = new List<string>();  // folders with a "removed" folder of their own: the game folder, and a Mods folder elsewhere
        internal List<string> Folders = new List<string>();  // folders of ours: they go when they are empty, also when they were empty before
        internal bool SteamVerified;

        public UninstallPlan() { Files = new List<UninstallFile>(); }
    }

    // "move": From -> To.  "place": the bytes of From, checked against Sha, become To; what was there goes to Old.
    sealed class UninstallOp {
        public string Do, From, To, Old, Sha, Name;
        public byte[] Data;    // "place": these bytes instead of From
        public int Order;      // small first
        public bool Later;     // in use by this program: deleted after it closed
    }

    public sealed class UninstallResult {
        public bool Done { get; internal set; }
        public string Text { get; internal set; }
        public IList<string> Folders { get; internal set; }  // where the removed files are, when they are not in the Recycle Bin
        public bool CloseNow { get; internal set; }          // Mod Forge itself was removed: close without writing anything

        public UninstallResult() { Folders = new List<string>(); }
    }

    public static class Uninstall {
        public const string RemovedPrefix = "Nioh3 mods removed ";
        internal const string JournalFile = "uninstall.json", NoteFile = "READ ME - removed mod files.txt", LaterSuffix = " - Mod Forge", LockFile = ".nioh3-mod-install.lock";
        internal static UninstallSystem Sys = new UninstallSystem();

        // What would happen. Reads only.
        public static UninstallPlan Plan(string root, UninstallChoice choice, bool steamVerified = false) {
            return new UninstallScan(root, choice, steamVerified).Run();
        }

        // keepFolder: leave the removed files in their folder instead of the Recycle Bin. progress gets short texts, on this thread.
        public static UninstallResult Run(UninstallPlan shown, bool keepFolder, Action<string> progress = null) {
            Action<string> say = progress ?? (t => { });
            string root = shown.Root;
            var plan = Plan(root, shown.Choice, shown.SteamVerified);  // the folder as it is now
            if (plan.Blocked != null) return Failed(plan.Blocked);
            if (plan.Nothing) return new UninstallResult { Done = true, Text = "Nothing of our mods is in the game folder." };
            if (!Going(plan).SequenceEqual(Going(shown)))
                return Failed("The game folder changed since this list was made. Look at the new list and try again. Nothing was changed.");

            string stamp = FreeStamp(plan.Areas);
            var removed = plan.Areas.Select(a => Path.Combine(a, RemovedPrefix + stamp)).ToList();
            var own = Sys.LoadedFiles();
            foreach (var op in plan.Ops) {
                string from = op.Do == "move" ? op.From : op.To;
                op.Later = op.Do == "move" && op.To == null && own.Contains(from, Comparer);
                string target = Target(plan.Areas, removed, from, op.Later);
                if (op.Do == "move" && op.To == null) op.To = target;
                else if (op.Do == "place") op.Old = target;
                if (op.Later) op.Order = Same(from, Sys.OwnExe()) ? 9 : 8;  // Mod Forge itself last: it can still undo a run that was cut off
            }
            plan.Ops = plan.Ops.OrderBy(o => o.Order).ToList();

            string home = removed[0], journal = Path.Combine(home, JournalFile), lockPath = Path.Combine(root, LockFile);
            bool locked = false;
            if (plan.Ops.Any(o => o.Do == "move" && Same(o.From, Sys.OwnExe()))) Sys.LoadParts();
            try {
                try {
                    foreach (string r in removed) Directory.CreateDirectory(r);
                    using (var f = new FileStream(lockPath, FileMode.CreateNew, FileAccess.Write)) {
                        byte[] b = Encoding.UTF8.GetBytes(journal);
                        f.Write(b, 0, b.Length);
                    }
                    locked = true;
                    File.WriteAllText(Path.Combine(home, NoteFile), Note(stamp), new UTF8Encoding(true));
                    Save(journal, "moving", plan.Ops, removed);
                } catch (UnauthorizedAccessException) {
                    throw new IOException("Windows does not let Mod Forge write in the game folder. Start Mod Forge as administrator and try again.");
                }
                int n = 0;
                bool originals = false;
                foreach (var op in plan.Ops) {
                    if (op.Order > 0 && !originals) { originals = true; CheckPlaced(plan.Ops.Where(o => o.Order == 0)); }  // the game is whole before anything goes
                    if (n % 50 == 0) {
                        if (LiveBridge.IsGameRunning()) throw new IOException("Nioh 3 was started.");
                        say((op.Order == 0 ? "Putting the original game files back" : "Removing the mods") + " (" + n + " of " + plan.Ops.Count + ")");
                    }
                    Step(op, plan.Areas);
                    n++;
                    Sys.AfterStep(n);
                }
                if (LiveBridge.IsGameRunning()) throw new IOException("Nioh 3 was started.");
                CheckPlaced(plan.Ops);
                Save(journal, "done", plan.Ops, removed);
            } catch (UninstallCut) { throw; }
            catch (Exception e) {
                if (!(e is IOException) && !(e is UnauthorizedAccessException)) ActivityLog.Record(root, "UNINSTALL_ERROR", e.ToString());
                var left = File.Exists(journal) ? Undo(journal) : new List<string>();
                if (left.Count == 0) {
                    foreach (string r in removed) DropFolder(r);
                    if (locked) File.Delete(lockPath);
                    return Failed(e.Message.TrimEnd() + "\nEverything is back where it was and the mods still work. Close other programs that use the game folder and try again.");
                }
                return new UninstallResult { Folders = removed, Text = e.Message.TrimEnd() + "\nThese files could not be put back yet:\n" + string.Join("\n", left.Take(10).ToArray())
                    + "\nClose other programs that use the game folder, then open this page again: Mod Forge finishes putting them back. They are safe in " + home + "." };
            }
            return Finish(plan, removed, lockPath, keepFolder, say);
        }

        // An uninstall that was cut off (power, crash) is taken back. null = there was none; else what happened, for the player.
        public static string Recover(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
            string text = null;
            foreach (string home in Directory.GetDirectories(root, RemovedPrefix + "*")) {
                string journal = Path.Combine(home, JournalFile);
                if (AtomicIo.IsLink(home) || !File.Exists(journal)) continue;
                var data = Read(journal);
                string state = data == null ? "" : Convert.ToString(data["state"], CultureInfo.InvariantCulture), lockPath = Path.Combine(root, LockFile);
                bool ownLock = File.Exists(lockPath) && Same(File.ReadAllText(lockPath).Trim(), journal);
                if (state == "done") { if (ownLock) File.Delete(lockPath); continue; }
                if (state != "moving") continue;
                if (LiveBridge.IsGameRunning()) return "An uninstall was cut off. Close Nioh 3, then open Mod Forge again: it puts the files back.";
                var folders = Texts(data, "folders");
                var left = Undo(journal);
                if (left.Count > 0) return "An uninstall was cut off, and these files could not be put back yet:\n" + string.Join("\n", left.Take(10).ToArray()) + "\nClose other programs that use the game folder and try again. The files are safe in " + home + ".";
                foreach (string f in folders) DropFolder(f);
                if (ownLock) File.Delete(lockPath);
                text = "An uninstall was cut off. Every file is back where it was.";
            }
            return text;
        }

        // Our own log may be new since: it is written while the player looks.
        static IEnumerable<string> Going(UninstallPlan plan) {
            return plan.Files.Where(f => f.Fate != UninstallFate.Stays && !Path.GetFileName(f.Path).StartsWith(ActivityLog.LogFileName, StringComparison.OrdinalIgnoreCase)).Select(f => f.Path);
        }

        static UninstallResult Failed(string why) { return new UninstallResult { Text = why }; }

        static UninstallResult Finish(UninstallPlan plan, List<string> removed, string lockPath, bool keepFolder, Action<string> say) {
            say("Cleaning up");
            ActivityLog.Stopped = true;
            Quiet(() => File.Delete(lockPath));
            Quiet(() => { if (plan.Areas.Any(a => ForgePath.Below(a, Environment.CurrentDirectory))) Environment.CurrentDirectory = Path.GetTempPath(); });
            var res = new UninstallResult { Done = true, CloseNow = plan.Ops.Any(o => o.Do == "move" && Same(o.From, Sys.OwnExe())) };
            var binned = new List<string>();
            foreach (string r in removed) {
                if (!Directory.Exists(r)) continue;
                if (!Directory.EnumerateFileSystemEntries(r).Any()) { Quiet(() => Directory.Delete(r)); continue; }
                bool gone = false;
                if (!keepFolder) Quiet(() => gone = Sys.Trash(r));
                if (gone) binned.Add(r);
                else if (Directory.Exists(r)) res.Folders.Add(r);
            }
            var busy = EmptyFolders(plan);
            var later = removed.Select(r => r + LaterSuffix).Where(Directory.Exists).ToList();
            var unpacked = new List<string>();  // in use until Mod Forge has ended; when the program itself stays, so do they
            if (res.CloseNow) Quiet(() => unpacked = Sys.Unpacked());
            foreach (string all in unpacked.Select(Path.GetDirectoryName).Where(d => Path.GetFileName(d) == ".net").Distinct(Comparer)) busy.Add(all);  // goes only when it is empty
            bool started = false;
            if (later.Count > 0 || busy.Count > 0 || unpacked.Count > 0) {
                Quiet(() => started = Sys.FinishAfterClose(later.Concat(unpacked).ToList(), busy));
                if (!started) foreach (string l in later) res.Folders.Add(l);
            }
            // Said is what is true: what this program still uses is in no Recycle Bin, it is deleted after it closed.
            int back = plan.Count(UninstallFate.GivenBack), closing = started ? plan.Ops.Count(o => o.Later) : 0;
            int away = binned.Count == 0 ? plan.Count(UninstallFate.GoesAway) - closing : plan.Ops.Count(o => o.Do == "move" && binned.Any(b => ForgePath.Below(b, o.To)));
            res.Text = "The mods are removed: " + Files(away) + (binned.Count == 0 ? "" : " in the " + Sys.TrashName) + "."
                + (back > 0 ? " " + Files(back) + " of the original game " + (back == 1 ? "is" : "are") + " back." : "")
                + (res.Folders.Count > 0 ? (binned.Count == 0 ? "\nThe removed files are in " : "\nThe other removed files are in ") + string.Join(" and ", res.Folders.ToArray()) + ". You can delete " + (res.Folders.Count == 1 ? "that folder." : "those folders.") : "")
                + (plan.Choice == UninstallChoice.KeepSettings ? "\nYour settings, records and outfits are still in the game folder. A new install uses them again." : "")
                + (res.CloseNow ? (closing > 0 ? "\nMod Forge closes now. Its own program file is deleted then." : "\nMod Forge closes now.") : "");
            return res;
        }

        internal static string Files(int n) { return n.ToString("N0", CultureInfo.InvariantCulture) + (n == 1 ? " file" : " files"); }

        // ---- the moves

        static void Step(UninstallOp op, List<string> areas) {
            if (op.Do == "move") {
                CheckWay(op.From, areas);
                Directory.CreateDirectory(Path.GetDirectoryName(op.To));
                try { File.Move(op.From, op.To); }
                catch (Exception e) {
                    if (!(e is IOException) && !(e is UnauthorizedAccessException)) throw;
                    throw new IOException(op.Name + " could not be moved: " + e.Message, e);
                }
                return;
            }
            CheckWay(op.To, areas);
            string tmp = op.To + ".nioh3-new";
            try {
                if (op.Data != null) File.WriteAllBytes(tmp, op.Data); else File.Copy(op.From, tmp, true);
                if (Hash(tmp) != op.Sha) throw new IOException(op.Name + ": the copy of the original file is not right.");
                if (File.Exists(op.To)) {  // keep what is there now, then the original takes its place in one step
                    Directory.CreateDirectory(Path.GetDirectoryName(op.Old));
                    File.Copy(op.To, op.Old + ".nioh3-new", true);
                    if (Hash(op.Old + ".nioh3-new") != Hash(op.To)) throw new IOException(op.Name + ": the copy of the changed file is not right.");
                    File.Move(op.Old + ".nioh3-new", op.Old);
                }
                AtomicIo.PutInPlace(tmp, op.To);
            } finally { if (File.Exists(tmp)) File.Delete(tmp); }
        }

        // No folder on the way to the file may be a link: it could lead out of our folders.
        static void CheckWay(string file, List<string> areas) {
            string stop = areas.FirstOrDefault(a => ForgePath.Below(a, file));
            if (AtomicIo.IsLink(file) && stop != null) throw new IOException(file + " is a link.");
            for (string d = Path.GetDirectoryName(file); stop != null && d != null && !Same(d, stop); d = Path.GetDirectoryName(d))
                if (AtomicIo.IsLink(d)) throw new IOException(d + " is a link.");
        }

        static void CheckPlaced(IEnumerable<UninstallOp> ops) {
            foreach (var op in ops.Where(o => o.Do == "place"))
                if (Hash(op.To) != op.Sha) throw new IOException(op.Name + " could not be put back.");
        }

        // Puts every file back, last one first. Can be repeated. Returns what is not back yet.
        static List<string> Undo(string journal) {
            var left = new List<string>();
            var data = Read(journal);
            var ops = data == null ? null : data["ops"] as object[];
            if (ops == null) return new List<string> { journal + " cannot be read" };
            foreach (Dictionary<string, object> o in ops.Reverse()) {
                string from = Text(o, "from"), to = Text(o, "to"), old = Text(o, "old"), name = Text(o, "name");
                try {
                    if (Text(o, "do") == "move") {
                        if (!File.Exists(to)) continue;
                        if (File.Exists(from)) {
                            if (Path.GetFileName(from).StartsWith("shrine-activity.log", StringComparison.OrdinalIgnoreCase)) File.Delete(from);  // written since
                            else throw new IOException("a file with that name is there again");
                        }
                        Directory.CreateDirectory(Path.GetDirectoryName(from));
                        File.Move(to, from);
                    } else {
                        foreach (string half in new[] { to + ".nioh3-new", old + ".nioh3-new" }) if (File.Exists(half)) File.Delete(half);
                        if (File.Exists(old)) AtomicIo.PutInPlace(old, to);
                        else if (Text(o, "new") == "1" && File.Exists(to)) File.Delete(to);
                    }
                } catch (Exception e) {
                    if (!(e is IOException) && !(e is UnauthorizedAccessException)) throw;
                    left.Add(name + ": " + e.Message);
                }
            }
            return left;
        }

        static void Save(string journal, string state, List<UninstallOp> ops, List<string> folders) {
            var data = new Dictionary<string, object> {
                { "schema", 1 }, { "state", state }, { "folders", folders.Select(f => (object)f).ToArray() },
                { "ops", ops.Select(o => (object)new Dictionary<string, object> {
                    { "do", o.Do }, { "name", o.Name }, { "from", o.From }, { "to", o.To }, { "old", o.Old ?? "" }, { "new", o.Do == "place" && !File.Exists(o.To) ? "1" : "" } }).ToArray() },
            };
            byte[] bytes = new UTF8Encoding(false).GetBytes(new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(data));
            using (var f = new FileStream(journal + ".new", FileMode.Create, FileAccess.Write)) { f.Write(bytes, 0, bytes.Length); f.Flush(true); }
            AtomicIo.PutInPlace(journal + ".new", journal);
        }
        static Dictionary<string, object> Read(string journal) {
            try { return new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(File.ReadAllText(journal, Encoding.UTF8)) as Dictionary<string, object>; }
            catch (ArgumentException) { return null; } catch (InvalidOperationException) { return null; } catch (FormatException) { return null; }
        }
        static string Text(Dictionary<string, object> o, string key) { return o.ContainsKey(key) ? Convert.ToString(o[key], CultureInfo.InvariantCulture) : ""; }
        static List<string> Texts(Dictionary<string, object> o, string key) {
            var a = o.ContainsKey(key) ? o[key] as object[] : null;
            return a == null ? new List<string>() : a.Select(x => Convert.ToString(x, CultureInfo.InvariantCulture)).ToList();
        }

        // ---- folders

        static string FreeStamp(List<string> areas) {
            string stamp = DateTime.Now.ToString("yyyy-MM-dd HH-mm-ss", CultureInfo.InvariantCulture), s = stamp;
            for (int n = 2; areas.Any(a => Directory.Exists(Path.Combine(a, RemovedPrefix + s)) || Directory.Exists(Path.Combine(a, RemovedPrefix + s + LaterSuffix))); n++) s = stamp + " (" + n + ")";
            return s;
        }

        static string Target(List<string> areas, List<string> removed, string from, bool later) {
            for (int i = areas.Count - 1; i >= 0; i--)  // a Mods folder elsewhere before the game folder
                if (ForgePath.Below(areas[i], from))
                    return Path.Combine(removed[i] + (later ? LaterSuffix : ""), Path.GetFullPath(from).Substring(ForgePath.Slash(areas[i]).Length));
            string name = Path.Combine(removed[0] + (later ? LaterSuffix : ""), "Outside the game folder", Path.GetFileName(Path.GetDirectoryName(from)), Path.GetFileName(from));
            return name;
        }

        // Removes the folders our files left empty. Returns those that are empty but in use (Mod Forge runs in them).
        static List<string> EmptyFolders(UninstallPlan plan) {
            var dirs = new HashSet<string>(Comparer);
            foreach (string start in plan.Ops.Where(o => o.Do == "move").Select(o => Path.GetDirectoryName(o.From)).Concat(plan.Folders)) {
                string stop = plan.Root;
                for (string d = start; d != null && !Same(d, stop) && (ForgePath.Below(plan.Root, d) || plan.Areas.Skip(1).Any(a => Same(a, d) || ForgePath.Below(a, d))); d = Path.GetDirectoryName(d)) dirs.Add(d);
            }
            foreach (string d in Sys.StateFolders(plan)) dirs.Add(d);
            var busy = new List<string>();
            foreach (string d in dirs.OrderByDescending(x => x.Length)) {
                try {
                    if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                    var inside = Directory.GetFileSystemEntries(d);
                    if (inside.Length == 0) { Directory.Delete(d); continue; }
                    if (inside.All(x => busy.Contains(x, Comparer) || x.EndsWith(LaterSuffix, StringComparison.Ordinal))) busy.Add(d);
                } catch (IOException) { busy.Add(d); } catch (UnauthorizedAccessException) { busy.Add(d); }
            }
            return busy;
        }

        // Our own folder after everything in it went back: only our note, the list and empty folders may be in it.
        static void DropFolder(string dir) {
            Quiet(() => {
                foreach (string d in new[] { dir, dir + LaterSuffix }) {
                    if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                    foreach (string f in new[] { JournalFile, JournalFile + ".new", NoteFile }) if (File.Exists(Path.Combine(d, f))) File.Delete(Path.Combine(d, f));
                    if (!Directory.EnumerateFiles(d, "*", SearchOption.AllDirectories).Any()) Directory.Delete(d, true);
                }
            });
        }

        static string Note(string stamp) {
            return string.Join("\r\n", new[] {
                "The Nioh 3 mod files that Mod Forge removed on " + stamp + ".", "",
                "Nothing here is used by the game. You can delete this folder.", "",
                "To get the mods back, run Nioh3-Setup again. To get your old settings back, close the game and copy the .ini files",
                "to the same places in the game folder.", "",
                "If the uninstall was cut off (power, crash): open Mod Forge again, it puts everything back. If Mod Forge does not",
                "start any more, run Nioh3-Setup, and in Steam choose Nioh 3 > Properties > Installed Files > Verify integrity of game files.", "" });
        }

        static void Quiet(Action act) { try { act(); } catch (IOException) { } catch (UnauthorizedAccessException) { } }

        internal static readonly StringComparer Comparer = ForgePath.Windows ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal;
        internal static bool Same(string a, string b) { return !string.IsNullOrEmpty(a) && !string.IsNullOrEmpty(b) && ForgePath.Same(a, b); }
        internal static string Hash(string path) {  // lower-case hex, "" when it is not there
            if (!File.Exists(path)) return "";
            using (var sha = SHA256.Create())
            using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) return BitConverter.ToString(sha.ComputeHash(f)).Replace("-", "").ToLowerInvariant();
        }
    }

    // Tests stop a run in the middle with it, as a power cut would: nothing is put back.
    sealed class UninstallCut : Exception { }
}
