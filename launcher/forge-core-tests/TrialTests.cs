using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    static partial class Verify {
        // Combo trials: small text files players send each other. test_shrine.py TrialTests does the same on the Linux side.
        const string TrialHead = "format = 1\ntitle = T\nweapon = Sword", TrialStep = "[step]\nname = A\ninput = 1\nwait = 0\ndelay = 0\nmove = 0x61CC";
        static string TrialText(string title) { return TrialHead.Replace("= T", "= " + title) + "\n" + TrialStep + "\n"; }

        static void TrialTests(string temp) { Parts(temp, TrialFormatTests, TrialLooksTests, TrialDropTests, TrialRefusedTests, TrialFolderTests); }

        static byte[] TrialCase(string text) {
            return Encoding.GetEncoding(28591).GetBytes(Regex.Replace(text, @"<(HEAD|STEP|[0-9A-F]{2})(?:\*(\d+))?>", m => {
                int n = m.Groups[2].Success ? int.Parse(m.Groups[2].Value) : 1;
                string what = m.Groups[1].Value;
                return what == "HEAD" || what == "STEP" ? string.Join("\n", Enumerable.Repeat(what == "HEAD" ? TrialHead : TrialStep, n)) : new string((char)Convert.ToInt32(what, 16), n);
            }));
        }

        static void TrialFormatTests(string temp) {
            string all = File.ReadAllText(FindRepoFile("launcher/forge-core-tests/trial_cases.txt")).Replace("\r\n", "\n");
            var wrong = new List<string>();
            int n = 0;
            foreach (string one in Regex.Split(all, "^=== ", RegexOptions.Multiline).Skip(1)) {
                int end = one.IndexOf('\n');
                string[] head = one.Substring(0, end).Split(new[] { " | " }, StringSplitOptions.None);
                string want = head[1] == "good" ? "good" : head[1] + " | " + head[2], got;
                try { TrialFile.Parse(TrialCase(one.Substring(end + 1))); got = "good"; } catch (TrialFile.Bad bad) { got = bad.Line + " | " + bad.Message; }
                if (got != want) wrong.Add(head[0] + ": " + got);
                n++;
            }
            Check(n > 40 && wrong.Count == 0, n + " trial files are read as the mod reads them: " + string.Join("; ", wrong.ToArray()));
        }

        static void TrialLooksTests(string temp) {
            Func<string, bool> looks = text => TrialFile.Looks(Encoding.UTF8.GetBytes(text));
            Check(looks(TrialText("A")) && looks("format = 7\nnew = 1\n[step]\n") && looks("; Combo trial for Nioh 3 (Combo Trials mod).\nbroken") && looks("title = A\n[step]\ninput = 1\nmove = 0x1\n")
                && looks("\tformat=1\r\ntitle=A\r\nweapon=x\r\n") && TrialFile.Looks(Encoding.Unicode.GetPreamble().Concat(Encoding.Unicode.GetBytes(TrialText("A"))).ToArray()), "a trial is known by what is in it, also a broken or newer one");
            Check(!looks("") && !looks("Install: copy the files into the game folder.\nformat = zip\ntitle = My mod\n") && !looks("[Main]\nformat = 1\ntitle = A\nweapon = Sword\n") && !looks("[step]\nStep one: open the zip.\n[step]\nmove = the files\n")
                && !looks("Combo trial for Nioh 3: how to\n1. press K") && !looks("steps\nname = A\ninput = 1\nmove = 2\n"), "a readme, a list of settings and a guide are none");
            var t = TrialFile.Parse(Encoding.UTF8.GetBytes(TrialText("My combo")));
            Func<string, string> stem = file => t.StemFor(file);
            Check(stem("Sword 1.txt") == "Sword 1" && stem("A.TXT") == "A" && new[] { "CON.txt", "nul.x.txt", "com1.txt", " a.txt", ".a.txt", "a..b.txt", "a..txt", "M\u00FCller.txt", "a%\u202Etxt.txt", new string('a', 71) + ".txt", ".txt" }.All(f => stem(f) == "My combo"),
                "a name the mod or Windows does not take gives way to the title");
            Check(TrialFile.Parse(Encoding.UTF8.GetBytes(TrialText(@"..\..\x"))).StemFor("\u00FC.txt") == "Sword trial", "and a title that is no name to the weapon");
        }

        // A shell on a made-up game with Combo Trials, and a folder of downloads.
        sealed class TrialDesk : IDisposable {
            public readonly ShellFixture F;
            public readonly string From;
            public TrialDesk(string temp, string name, bool installed = true) {
                F = new ShellFixture(temp, name, null);
                if (installed) F.Game.Module("ComboTrials");
                From = Path.Combine(temp, name + "-downloads");
                Directory.CreateDirectory(From);
                F.Shell.Start();
                F.Shell.Stop();
            }
            public string Put(string file, string text) { string path = Path.Combine(From, file); File.WriteAllText(path, text, new UTF8Encoding(false)); return path; }
            public string Folder { get { return F.Game.At("Mods/ComboTrials/trials"); } }
            public string There { get { return Directory.Exists(Folder) ? string.Join(", ", Directory.GetFileSystemEntries(Folder).Select(Path.GetFileName).OrderBy(n => n, StringComparer.Ordinal).ToArray()) : "none"; } }
            public string Drop(params string[] files) { F.Host.Notice = null; F.Shell.InstallDropped(files, null); return F.Host.Said; }
            public void Dispose() { F.Dispose(); }
        }

        static void TrialDropTests(string temp) {
            using (var d = new TrialDesk(temp, "trial-drop")) {
                var before = Everything(d.F.Game.Dir);
                string one = d.Put("Sword 1.txt", TrialText("Fast loop"));
                string said = d.Drop(one);
                Check(d.There == "Sword 1.txt" && File.ReadAllBytes(Path.Combine(d.Folder, "Sword 1.txt")).SequenceEqual(File.ReadAllBytes(one)), "a dropped trial is in the trials folder as it came: " + d.There);
                Check(said == "Added the combo \"Fast loop\" to Combo Trials (Sword 1.txt). In the game: Combo Trials tab, page Trials. No restart needed." && d.F.Host.Notice.Title == "Added to Combo Trials" && d.F.Host.Notice.Tone == Tone.Good, "and it says so: " + said);
                string changed = Changes(before, Everything(d.F.Game.Dir));
                Check(changed.Replace(" ~shrine-activity.log", "").Replace(" +shrine-activity.log", "") == "+Mods/ComboTrials/trials/Sword 1.txt", "nothing else in the game folder is changed: " + changed);

                d.Drop(d.Put("Sword 1.txt", TrialText("Second")));
                d.Drop(d.Put("sword 1.TXT", TrialText("Third")));
                Check(d.There.Split(new[] { ", " }, StringSplitOptions.None).Length == 3 && File.ReadAllText(Path.Combine(d.Folder, "Sword 1.txt")) == TrialText("Fast loop") && File.ReadAllText(Path.Combine(d.Folder, "Sword 1 (2).txt")) == TrialText("Second"),
                    "one with the same name gets a number, the old one stays: " + d.There);

                d.F.Host.Files = new[] { d.Put("Axe 1.txt", TrialText("Axe one")), d.Put("Axe 2.txt", TrialText("Axe two")) };
                d.F.Shell.Install();
                Check(d.F.Host.Said.StartsWith("Added 2 combos to Combo Trials: Axe 1.txt, Axe 2.txt.") && ForgeShell.ModFiles.Contains("txt"), "Install mod takes several: " + d.F.Host.Said);

                said = d.Drop(d.Put("Odachi 1.txt", TrialText("With a mod")), d.Put("New.asi", "MZ new"));
                Check(said == "1 mod brought in, off until you turn it on. Added the combo \"With a mod\" to Combo Trials (Odachi 1.txt). In the game: Combo Trials tab, page Trials. No restart needed."
                    && File.Exists(d.F.Game.At("New.asi.shrine-off")), "a mod in the same drop is brought in beside it: " + said);

                said = d.Drop(d.Put("Readme of a mod.txt", "Copy this into the game folder."));
                Check(!d.There.Contains("Readme") && File.Exists(d.F.Game.At("Readme of a mod.txt")) && d.F.Host.Notice.Lines.Any(l => l == "Note: Readme of a mod.txt is not a combo trial, so it is treated like any other file."),
                    "another text file is no trial and goes where it always went: " + string.Join(" / ", d.F.Host.Notice.Lines.ToArray()));

                d.F.Shell.Session.Library.Toggle(d.F.Shell.Session.Library.Read().First(Library.IsTrialsMod));
                Check((said = d.Drop(d.Put("Tonfa 1.txt", TrialText("Off")))).EndsWith("Combo Trials is off: turn it on to play it."), "when the mod is off it says so: " + said);
            }
        }

        static void TrialRefusedTests(string temp) {
            using (var d = new TrialDesk(temp, "trial-none", false)) {
                string said = d.Drop(d.Put("Sword 1.txt", TrialText("A")));
                Check(said.Contains("This is a combo trial, but Combo Trials is not installed. Install that mod first, then add the file again.") && !Directory.Exists(d.F.Game.At("Mods/ComboTrials")) && !File.Exists(d.F.Game.At("Sword 1.txt")),
                    "without the mod nothing is written, and it says why: " + said);
            }
            using (var d = new TrialDesk(temp, "trial-bad")) {
                string good = d.Put("Good.txt", TrialText("Good"));
                string said = d.Drop(d.Put("Bad.txt", TrialText("A").Replace("wait = 0", "wait = 99999")));
                Check(said == "Nothing was added. 1 skipped. Bad.txt \u2014 This combo trial has a mistake and was not added. Line 7: wait is no time from 0 to 60000." && d.F.Host.Notice.Title == "Could not import dropped item", "a broken one is refused with its line: " + said);
                said = d.Drop(d.Put("New.txt", "format = 2\nspeed = fast\n" + TrialText("A").Substring(11)));
                Check(said.EndsWith("New.txt \u2014 This trial was made with a newer version of Combo Trials (format 2). Update your mods, then add it again."), "a newer format says so: " + said);
                said = d.Drop(d.Put("Big.txt", TrialText("A") + new string('\n', 30000)));
                Check(said.EndsWith("The file is too big for a trial."), "one that is too big: " + said);
                Check(d.There == "none" && !File.Exists(d.F.Game.At("Bad.txt")) && !File.Exists(d.F.Game.At("New.txt")) && !File.Exists(d.F.Game.At("Big.txt")), "none of them is anywhere in the game folder");
                said = d.Drop(good, Path.Combine(d.From, "Bad.txt"));
                Check(d.There == "Good.txt" && said.StartsWith("Added the combo \"Good\" to Combo Trials (Good.txt).") && said.Contains(" 1 skipped. Bad.txt"), "a good one beside a bad one is added: " + said);
                said = d.Drop(Path.Combine(d.Folder, "Good.txt"));
                Check(d.There == "Good.txt" && said.EndsWith("It is in the trials folder already."), "one out of the trials folder is not doubled: " + said);
                for (int i = 1; i < TrialFile.MaxListed; i++) File.WriteAllText(Path.Combine(d.Folder, "n" + i + ".txt"), "");
                said = d.Drop(good);
                Check(said.Contains("already has 200 files") && !File.Exists(Path.Combine(d.Folder, "Good (2).txt")), "a full folder takes no more: " + said);
            }
        }

        static void TrialFolderTests(string temp) {
            using (var d = new TrialDesk(temp, "trial-folder")) {
                d.F.Shell.Mods.ShowAllDetails();
                var rows = d.F.Shell.Mods.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows).ToList();
                var card = rows.First(r => r.File == "Mods/ComboTrials").Details;
                Check(card.FolderText == "Open trials folder" && rows.Where(r => r.Details != null).Count(r => r.Details.FolderText != null) == 1, "only the card of Combo Trials has the button");
                card.OpenFolder();
                Check(Directory.Exists(d.Folder) && d.F.Host.Opened.Page == ForgeLink.Folder && ForgePath.Same(d.F.Host.Opened.Target, d.Folder), "it opens the folder, made when it was not there: " + d.F.Host.Opened.Target);
            }
        }
    }
}
