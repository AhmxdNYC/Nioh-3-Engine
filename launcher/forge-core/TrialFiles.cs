using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace Shrine {
    // A combo trial of the Combo Trials mod: a small text file one player sends to another. It comes from strangers, so it is read exactly as strictly
    // as the mod reads it (mod/combotrials/ct_trial_calc.h CtParse; same limits, order and reasons). launcher/shrine/linux/trial_files.py is the same
    // in Python. test_shrine.py TrialFormatTests compares both with the mod's headers; trial_cases.txt has the examples both have to agree on.
    public sealed class TrialFile {
        public static readonly string Module = ForgeNames.Trials.Name, Shown = ForgeNames.Trials.Shown;
        public const int Format = 1, MaxSteps = 64, MaxAlso = 8, MaxIds = 8, MaxBytes = 24 * 1024, MaxLine = 160, TitleSize = 48, NameSize = 44, MaxMs = 60000, FileNameSize = 80, MaxListed = 200;
        public static readonly string[] Weapons = { "Spear", "Sword", "Switchglaive", "Dual Swords", "Axe", "Odachi", "Caestus", "Hoko and Shield", "Ninja Sword", "Ninja Dual Swords", "Kusarigama", "Tonfa",
            "Hatchets", "Splitstaff", "Talons", "Ninja Hoko and Shield" };
        public static readonly string[] Buttons = { "light", "heavy", "dodge", "ki-pulse", "stance", "block", "style", "jump" };
        public static readonly string[] Sticks = { "forward", "back", "left", "right" };
        public static readonly string[] Stances = { "low", "mid", "high", "ninja" };
        static readonly string[] HeadKeys = { "format", "title", "weapon" };
        static readonly string[] StepKeys = { "weapon", "button", "input", "with", "stick", "name", "wait", "delay", "hold", "stance", "move", "skill", "also" };
        static readonly string[] StepMust = { "input", "name", "wait", "delay", "move" };

        public string Title { get; private set; }
        public string Weapon { get; private set; }
        public int Steps { get; private set; }

        // What is wrong with a file. Line 0: with the whole of it.
        public sealed class Bad : IOException {
            public readonly int Line;
            public Bad(int line, string why) : base(why) { Line = line; }
        }

        // ---- is it one at all?

        static readonly Encoding Bytes = Encoding.GetEncoding(28591);  // one character for each byte

        // The content of a .txt file that is meant to be a trial, also of a broken one or of a newer format; one byte too much of a file that is too
        // big. Null: anything else. Read once: what is checked is what is written.
        public static byte[] Read(string path) {
            try {
                if (string.IsNullOrEmpty(path) || !path.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) || !File.Exists(path) || AtomicIo.IsLink(path)) return null;
                using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    var data = new byte[MaxBytes + 1];
                    int n = 0, got;
                    while (n < data.Length && (got = file.Read(data, n, data.Length - n)) > 0) n += got;
                    Array.Resize(ref data, n);
                    return Looks(data) ? data : null;
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return null;
        }

        // By what is in it: the mod's own first line, or the three settings at the top, or steps with what a step has.
        internal static bool Looks(byte[] data) {
            var head = new HashSet<string>();
            var step = new HashSet<string>();
            HashSet<string> now = head;
            foreach (string raw in Lines(data)) {
                string line = raw.Trim(' ', '\t');
                if (line.StartsWith(";", StringComparison.Ordinal) && line.Contains("Combo trial for Nioh 3")) return true;
                if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                if (line[0] == '[') { now = line == "[step]" ? step : null; if (now != null) step.Add("[step]"); continue; }
                int at = line.IndexOf('=');
                if (at > 0 && now != null) now.Add(line.Substring(0, at).Trim(' ', '\t'));
            }
            return HeadKeys.All(head.Contains) || step.Count > 0 && (head.Contains("format") || step.Contains("move") && step.Contains("input"));
        }

        // For looking only: a file saved as "Unicode" reads like any other here.
        static IEnumerable<string> Lines(byte[] data) {
            return Bytes.GetString(data).Replace("\0", "").TrimStart('\u00EF', '\u00BB', '\u00BF', '\u00FF', '\u00FE').Split('\n').Select(l => l.TrimEnd('\r'));
        }

        // The number in "format = 2", 0: none.
        static int FormatOf(byte[] data) {
            foreach (string line in Lines(data).Select(l => l.Trim(' ', '\t')).TakeWhile(l => !l.StartsWith("[", StringComparison.Ordinal))) {
                var m = Regex.Match(line, "^format[ \t]*=[ \t]*([0-9]{1,4})$");
                if (m.Success) return int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture);
            }
            return 0;
        }

        // ---- the whole of it

        // Parse, with a reason a player can use.
        public static TrialFile Check(byte[] data) {
            int format = FormatOf(data);
            if (format > Format) throw new IOException("This trial was made with a newer version of " + Shown + " (format " + format + "). Update your mods, then add it again.");
            try { return Parse(data); }
            catch (Bad bad) { throw new IOException("This combo trial has a mistake and was not added. " + (bad.Line > 0 ? "Line " + bad.Line + ": " + bad.Message : char.ToUpperInvariant(bad.Message[0]) + bad.Message.Substring(1)) + "."); }
        }

        public static TrialFile Parse(byte[] data) {
            var trial = new TrialFile();
            if (data.Length > MaxBytes) throw new Bad(0, "the file is too big for a trial");
            string text = Bytes.GetString(data);
            if (text.StartsWith("\u00EF\u00BB\u00BF", StringComparison.Ordinal)) text = text.Substring(3);
            HashSet<string> seen = new HashSet<string>(), head = seen;
            List<string> buttons = new List<string>(), inputs = new List<string>();  // of each step, as the file has them
            var lines = text.Split('\n').ToList();
            if (lines[lines.Count - 1].Length == 0) lines.RemoveAt(lines.Count - 1);
            for (int i = 0; i < lines.Count; i++) {
                int at = i + 1;
                string line = lines[i].EndsWith("\r", StringComparison.Ordinal) ? lines[i].Substring(0, lines[i].Length - 1) : lines[i];
                if (line.Length > MaxLine) throw new Bad(at, "the line is too long");
                if (line.IndexOf('\0') >= 0) throw new Bad(at, "not a text file");
                line = line.Replace('\t', ' ').Trim(' ');
                if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                if (!Plain(line)) throw new Bad(at, "only plain letters, digits and signs are allowed");
                if (line == "[step]") {
                    StepDone(trial, seen, at);
                    if (trial.Steps >= MaxSteps) throw new Bad(at, "too many steps");
                    trial.Steps++;
                    buttons.Add(null);
                    inputs.Add(null);
                    seen = new HashSet<string>();
                    continue;
                }
                int q = line.IndexOf('=');
                if (q < 0) throw new Bad(at, "not a line of a trial");
                string key = line.Substring(0, q).TrimEnd(' '), value = line.Substring(q + 1).TrimStart(' ');
                if (!(trial.Steps > 0 ? StepKeys : HeadKeys).Contains(key)) throw new Bad(at, "not a setting of a trial here");
                if (seen.Contains(key)) throw new Bad(at, "said twice");
                if (value.Length == 0) throw new Bad(at, "nothing after the =");
                seen.Add(key);
                string wrong = trial.Set(key, value);
                if (wrong != null) throw new Bad(at, wrong);
                if (key == "button") buttons[trial.Steps - 1] = value;
                if (key == "input") inputs[trial.Steps - 1] = value;
            }
            StepDone(trial, seen, lines.Count);
            if (head.Count != HeadKeys.Length) throw new Bad(0, "a trial needs format, title and weapon at the top");
            if (trial.Steps == 0) throw new Bad(0, "there is no step in it");
            if (inputs[0] == "none") throw new Bad(0, "step 1 has no button. Record it again");
            for (int i = 0; i < trial.Steps; i++)
                if (Odd(buttons[i], inputs[i])) throw new Bad(0, "step " + (i + 1) + " has the wrong button. Record it again");
            return trial;
        }

        // A trial nobody could pass (CtOdd in ct_trial_calc.h): called light, but it is heavy or the Ki Pulse; or the other way round.
        static bool Odd(string button, string input) {
            if (button != "light" && button != "heavy" || input == "none") return false;
            int own = button == "heavy" ? 1 : 0;
            var ids = input.Split(' ').Select(x => Number(x, 255)).ToList();
            return !ids.Contains(own) && (ids.Contains(1 - own) || ids.Contains(23));
        }

        static void StepDone(TrialFile trial, HashSet<string> seen, int line) {
            if (trial.Steps > 0 && !StepMust.All(seen.Contains)) throw new Bad(line, "a step needs name, input, wait, delay and move");
        }

        static bool Plain(string text) { return text.All(c => c >= ' ' && c <= '~'); }

        // What is wrong with a value, or null.
        string Set(string key, string v) {
            switch (key) {
                case "format": return Number(v, 9999) == Format ? null : "made for another version of the mod (format)";
                case "title": if (v.Length >= TitleSize) return "the title is too long"; Title = v; return null;
                case "weapon": if (!Weapons.Contains(v)) return "no such weapon"; if (Steps == 0) Weapon = v; return null;
                case "button": return Buttons.Contains(v) ? null : "no such button";
                case "input": return v == "none" || Ids(v) ? null : "input is no list of up to 8 numbers from 0 to 255";
                case "with": return Ids(v) ? null : "with is no list of up to 8 numbers from 0 to 255";
                case "stick": return Sticks.Contains(v) ? null : "stick is forward, back, left or right";
                case "name": return v.Length < NameSize ? null : "the move's name is too long";
                case "wait": case "delay": case "hold": return Number(v, MaxMs) >= 0 ? null : key + " is no time from 0 to 60000";
                case "stance": return Stances.Contains(v) ? null : "no such stance";
                case "move": return Id(v) ? null : "move is no id like 0x61CC";
                case "skill": return Id(v) ? null : "skill is no id like 0x4A8E";
                default:
                    string[] ids = v.Split(' ');
                    for (int i = 0; i < ids.Length; i++) {
                        if (i >= MaxAlso) return "too many ids in also";
                        if (!Id(ids[i])) return "also is no list of ids";
                    }
                    return null;
            }
        }

        static int Number(string v, int most) {  // -1: none
            if (v.Length == 0 || v.Length > 6 || !v.All(c => c >= '0' && c <= '9')) return -1;
            int n = int.Parse(v, CultureInfo.InvariantCulture);
            return n <= most ? n : -1;
        }
        static bool Ids(string v) {
            var ids = v.Split(' ').Select(x => x.Length <= 3 ? Number(x, 255) : -1).ToList();
            return ids.Count <= MaxIds && !ids.Contains(-1) && ids.Distinct().Count() == ids.Count;
        }
        static readonly Regex IdShape = new Regex(@"^0x[0-9A-Fa-f]{1,4}\z");
        static bool Id(string v) {
            if (!IdShape.IsMatch(v)) return false;
            int n = int.Parse(v.Substring(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture);
            return n > 0 && n < 0xFFFF;
        }

        // ---- its name

        static readonly Regex Reserved = new Regex(@"^(?:con|prn|aux|nul|com[0-9]|lpt[0-9])(?:[. ]|$)", RegexOptions.IgnoreCase);

        // The name of the file it came as, when that is one the mod takes (ct_files.h CtFileOk) with room for a number; else its title, else its weapon.
        public string StemFor(string file) {
            return new[] { file.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) ? file.Substring(0, file.Length - 4) : file, Title }.FirstOrDefault(StemOk) ?? Weapon + " trial";
        }
        internal static bool StemOk(string stem) {
            return stem.Length > 0 && stem.Length + " (999).txt".Length < FileNameSize && stem[0] != ' ' && stem[0] != '.' && Plain(stem) && stem.IndexOfAny(ForgePath.BadNameChars) < 0 && !(stem + ".txt").Contains("..") && !Reserved.IsMatch(stem);
        }
    }

    public sealed partial class DropResult {
        public readonly List<string> Trials = new List<string>();  // the files as they are called in the trials folder now
        public string TrialNote;                                   // what the player reads about them; null: none came
        public bool OnlyTrials { get { return Trials.Count > 0 && Mods == 0; } }
        // The sentence about the mods of a drop, with the one about its trials.
        internal string WithTrials(string mods) { return TrialNote == null ? mods : OnlyTrials ? TrialNote : mods + " " + TrialNote; }
    }

    public sealed partial class Library {
        // The trials of a drop go to the mod that plays them; the rest of the drop is judged without them.
        string[] TakeTrials(string[] paths, DropResult r) {
            var rest = new List<string>();
            string title = null;
            Mod mod = null;
            foreach (string path in paths) {
                byte[] data = TrialFile.Read(path);
                if (data == null) { rest.Add(path); continue; }
                string file = Path.GetFileName(path);
                try {
                    var trial = TrialFile.Check(data);
                    mod = mod ?? Read().FirstOrDefault(IsTrialsMod);
                    if (mod == null) throw new IOException("This is a combo trial, but " + TrialFile.Shown + " is not installed. Install that mod first, then add the file again.");
                    string name = AddTrial(mod, path, data, trial);
                    title = trial.Title;
                    r.Trials.Add(name);
                    r.Ok++;
                    ActivityLog.Record(Root, "TRIAL_IMPORT", file + " -> " + name);
                } catch (Exception error) { r.Errors.Add(file + " — " + error.Message); }
            }
            if (r.Trials.Count > 0) {
                r.TrialNote = (r.Trials.Count == 1 ? "Added the combo \"" + title + "\" to " + TrialFile.Shown + " (" + r.Trials[0] + ")." : "Added " + r.Trials.Count + " combos to " + TrialFile.Shown + ": " + string.Join(", ", r.Trials.Take(10).ToArray()) + (r.Trials.Count > 10 ? ", ..." : "") + ".")
                    + (mod.Enabled ? " In the game: " + TrialFile.Shown + " tab, page Trials. No restart needed." : " " + TrialFile.Shown + " is off: turn it on to play " + (r.Trials.Count == 1 ? "it." : "them."));
                r.Notes.Add(r.TrialNote);
            }
            if (rest.Count > 0 && rest.All(p => p != null && p.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) && File.Exists(p)))
                r.Soft.Add(rest.Count == 1 ? Path.GetFileName(rest[0]) + " is not a combo trial, so it is treated like any other file." : "None of the other " + rest.Count + " text files is a combo trial, so they are treated like any other files.");
            return rest.ToArray();
        }

        public static bool IsTrialsMod(Mod mod) { return mod.IsModule && !mod.IsFeature && mod.ModuleKey.Equals(TrialFile.Module, StringComparison.OrdinalIgnoreCase); }

        // Beside the mod's DLL, where it looks for them. Made when it is not there yet, as the mod does with its first recording.
        public string OpenTrialsFolder(Mod mod) {
            string dir = Path.Combine(EngineLayout.At(Root, mod.Name.Replace('/', '\\')), TrialsFolder);
            AtomicIo.EnsureInsideRoot(Root, dir, null);
            Directory.CreateDirectory(dir);
            return dir;
        }

        string AddTrial(Mod mod, string path, byte[] data, TrialFile trial) {
            string dir = OpenTrialsFolder(mod);
            if (AtomicIo.IsLink(dir)) throw new IOException("The trials folder is a link. Nothing was written there.");
            if (ForgePath.Same(Path.GetDirectoryName(Path.GetFullPath(path)), dir)) throw new IOException("It is in the trials folder already.");
            var there = new HashSet<string>(Directory.GetFileSystemEntries(dir).Select(Path.GetFileName), StringComparer.OrdinalIgnoreCase);
            if (there.Count(n => n.EndsWith(".txt", StringComparison.OrdinalIgnoreCase)) >= TrialFile.MaxListed)
                throw new IOException("The trials folder already has " + TrialFile.MaxListed + " files, and the game lists no more. Take some out first.");
            string stem = trial.StemFor(Path.GetFileName(path)), temp = Path.Combine(dir, ".shrine-" + Guid.NewGuid().ToString("N") + ".tmp");
            AtomicIo.WriteBeside(temp, temp, data);
            try {
                for (int i = 1; i < 1000; i++) {
                    string name = stem + (i == 1 ? "" : " (" + i + ")") + ".txt", target = Path.Combine(dir, name);
                    if (there.Contains(name)) continue;
                    for (int again = 0; ; again++) {  // a virus scanner often holds a new file for a moment
                        try { File.Move(temp, target); return name; }  // never over one that is there
                        catch (IOException) { if (File.Exists(target)) break; if (again >= 20) throw; }
                        catch (UnauthorizedAccessException) { if (again >= 20) throw; }
                        Thread.Sleep(25);
                    }
                }
                throw new IOException("There are too many trials with that name.");
            } finally { if (File.Exists(temp)) File.Delete(temp); }
        }
    }
}
