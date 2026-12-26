using System;
using System.IO;
using System.Linq;

namespace Shrine {
    // Files out of an archive program are still there when the import begins, and nothing of them stays behind.
    static partial class Verify {
        static void DroppedFilesTests(string temp) {
            string temps = Path.Combine(temp, "dropped", "temp"), game = Path.Combine(temp, "dropped", "game");
            Directory.CreateDirectory(game);
            Func<string, string, string> put = (rel, text) => {
                string file = Path.Combine(temps, ForgePath.Native(rel));
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                File.WriteAllText(file, text);
                return file;
            };
            Func<string[]> ours = () => Directory.GetDirectories(temps, "nioh3-forge-drop-*");
            foreach (bool links in new[] { true, false }) {
                DroppedFiles.NoLinks = !links;
                try {
                    string way = links ? "" : " (a disk without hard links)";
                    string one = put("7zO1/one.asi", "ONE"), part = put("7zO1/one.part2.rar", "PART"), other = put("Rar$2/one.asi", "TWO"), folder = Path.GetDirectoryName(Path.GetDirectoryName(put("7zO3/A mod/sub/deep.txt", "DEEP")));
                    string said = null;
                    var kept = DroppedFiles.Keep(new[] { one, other, folder }, game, text => said = text, new[] { temps });
                    foreach (string gone in Directory.GetDirectories(temps).Except(ours())) Directory.Delete(gone, true);  // the archive program, right after the drop
                    Check(kept.Paths.Select(Path.GetFileName).SequenceEqual(new[] { "one.asi", "one.asi", "A mod" }) && File.ReadAllText(kept.Paths[0]) == "ONE" && File.ReadAllText(kept.Paths[1]) == "TWO"
                        && File.ReadAllText(Path.Combine(kept.Paths[2], "sub", "deep.txt")) == "DEEP", "the dropped files are still there, with their names" + way);
                    Check(File.Exists(Path.Combine(Path.GetDirectoryName(kept.Paths[0]), "one.part2.rar")) == links, "what lies beside them is there too, but not copied" + way);
                    Check(said == null, "small files are not worth a word" + way);
                    kept.Dispose();
                    Check(ours().Length == 0, "afterwards nothing of them is left" + way);

                    string big = put("7zO4/big.zip", "");
                    using (var f = File.OpenWrite(big)) f.SetLength(40L << 20);
                    using (DroppedFiles.Keep(new[] { big }, game, text => said = text, new[] { temps })) Check((said == null) == links, "something big that has to be copied is announced" + way + ": " + said);
                    Directory.Delete(Path.GetDirectoryName(big), true);
                } finally { DroppedFiles.NoLinks = false; }
            }
            string direct = put("download.zip", "Z"), missing = Path.Combine(temps, "7zO5", "gone.asi"), inGame = Path.Combine(game, "a.asi");
            File.WriteAllText(inGame, "A");
            using (var kept = DroppedFiles.Keep(new[] { direct, missing }, game, null, new[] { temps }))
            using (var own = DroppedFiles.Keep(new[] { inGame }, game, null, new[] { Path.GetDirectoryName(Path.GetDirectoryName(game)) }))
                Check(kept.Paths.SequenceEqual(new[] { direct, missing }) && own.Paths.Single() == inGame && ours().Length == 0, "files that stay are left where they are, and one that is gone is left to the import");

            string left = Path.Combine(temps, "nioh3-forge-drop-old"), late = Path.Combine(temps, "nioh3-forge-drop-new");
            Directory.CreateDirectory(left); Directory.CreateDirectory(late);
            Directory.SetLastWriteTimeUtc(left, DateTime.UtcNow.AddDays(-3));
            DroppedFiles.Keep(new[] { put("7zO6/x.asi", "X") }, game, null, new[] { temps }).Dispose();
            Check(!Directory.Exists(left) && Directory.Exists(late), "what a crash left goes with a later drop, that of a running Mod Forge does not");

            foreach (var pick in new[] { new[] { "My mod", "My mod" }, new[] { "7zO8", "Selection" }, new[] { "Rar$DR1.2", "Selection" } })
                using (var kept = DroppedFiles.Keep(new[] { put(pick[0] + "/x.asi", "X") }, game, null, new[] { temps }))
                    Check(Path.GetFileName(Path.GetDirectoryName(kept.Paths[0])) == pick[1], "files out of \"" + pick[0] + "\" are called \"" + pick[1] + "\" and not after our own folder");
            Contents(temps, game, ours);

            using (var f = new ShellFixture(temp, "dropped-shell", null)) {
                f.Shell.Start();
                f.Shell.Stop();
                string from = Path.Combine(Path.GetTempPath(), "7zO-forge-test-" + Guid.NewGuid().ToString("N"));  // the real temp folder: the shell looks there
                Func<string[]> all = () => Directory.GetDirectories(Path.GetTempPath(), "nioh3-forge-drop-*");
                var before = all();
                try {
                    Directory.CreateDirectory(from);
                    string good = Path.Combine(from, "dropped.asi"), bad = Path.Combine(from, "broken.zip");
                    File.WriteAllText(good, "MZ"); File.WriteAllText(bad, "no zip at all");
                    f.Shell.InstallDropped(new[] { bad }, null);
                    Check(f.Host.Said.Contains("skipped") && all().Except(before).Count() == 0, "nothing is left after an import that failed: " + f.Host.Said);
                    f.Shell.InstallDropped(new[] { good }, null);
                    Check(File.Exists(f.Game.At("dropped.asi.shrine-off")) && File.Exists(good) && all().Except(before).Count() == 0, "nor after one that worked, and the player's file stays: " + f.Host.Said);

                    // A pick out of a temp folder: called after that folder, and its two mods are two.
                    string a = Path.Combine(from, "Twin mods", "TwinA.asi"), b = Path.Combine(from, "Twin mods", "more", "TwinB.asi"), read = Path.Combine(from, "Twin mods", "about.txt");
                    Directory.CreateDirectory(Path.GetDirectoryName(b));
                    foreach (string file in new[] { a, b, read }) File.WriteAllText(file, "MZ " + file);
                    f.Shell.InstallDropped(new[] { a, Path.GetDirectoryName(b), read }, null);
                    string told = f.Host.Said + "\n" + string.Join("\n", f.Host.Notice.Lines.ToArray());
                    Check(told.Contains("Twin mods (copied as laid out in the pack)") && !told.Contains("nioh3-forge-drop"), "a drop from a temp folder does not show our own folder: " + told);
                    Check(f.Host.Said.StartsWith("2 mods brought in, off until you turn them on."), "two mods in one item are two mods: " + f.Host.Said);
                    string pack = Path.Combine(from, "A pack");
                    Directory.CreateDirectory(pack);
                    foreach (string name in new[] { "P1.asi", "P2.asi" }) File.WriteAllText(Path.Combine(pack, name), "MZ " + name);
                    File.WriteAllText(Path.Combine(from, "Single.asi"), "MZ single");
                    f.Shell.InstallDropped(new[] { pack, Path.Combine(from, "Single.asi") }, null);
                    Check(f.Host.Said.StartsWith("3 mods brought in"), "a pack of two and one more are three: " + f.Host.Said);

                    f.Shell.InstallDropped(new DroppedItem[0], null);
                    Check(f.Host.Said.StartsWith("Nothing was added.") && f.Host.Said.Contains("No file came with that drop"), "a drop without anything usable says so: " + f.Host.Said);
                } finally { Directory.Delete(from, true); }
            }
        }

        // Explorer's view into a zip gives names and contents, no files.
        static void Contents(string temps, string game, Func<string[]> ours) {
            Func<string, string, DroppedItem> item = (name, text) => new DroppedItem { Name = name, Open = () => new MemoryStream(System.Text.Encoding.UTF8.GetBytes(text)) };
            int had = ours().Length;
            var kept = DroppedFiles.Keep(new[] { item("Pack", ""), item("Pack\\a.asi", "A"), item("Pack\\sub\\deep.txt", "DEEP"), item("b.asi", "B"), item("empty\\", "") }, game, null, new[] { temps });
            Check(kept.Paths.Select(Path.GetFileName).SequenceEqual(new[] { "Pack", "b.asi" }) && File.ReadAllText(Path.Combine(kept.Paths[0], "a.asi")) == "A" && File.ReadAllText(Path.Combine(kept.Paths[0], "sub", "deep.txt")) == "DEEP"
                && File.ReadAllText(kept.Paths[1]) == "B" && Path.GetFileName(Path.GetDirectoryName(kept.Paths[1])) == "Selection", "contents out of a zip view become files, in their folders");
            kept.Dispose();
            Check(ours().Length == had, "and nothing of them is left");

            Func<DroppedItem[], string> refused = items => { try { DroppedFiles.Keep(items, game, null, new[] { temps }).Dispose(); return null; } catch (IOException e) { return e.Message; } };
            var before = Directory.GetFileSystemEntries(temps);
            foreach (string bad in new[] { "..\\x.asi", "a\\..\\..\\x.asi", "../x.asi", "\\x.asi", "/x.asi", "\\\\pc\\share\\x.asi", "C:\\x.asi", "C:x.asi", "a\\.. \\x.asi", ".", "x.asi:hidden", "a\\\\x.asi", "", null })
                Check((refused(new[] { item("good.asi", "G"), item(bad, "X") }) ?? "").Contains("not a safe file name"), "refused as a name: " + (bad ?? "none"));
            Check((refused(new[] { item("x.asi", "1"), item("x.asi", "2") }) ?? "").Contains("twice"), "refused: the same name twice");
            Check((refused(Enumerable.Range(0, 20001).Select(i => item(i + ".txt", "")).ToArray()) ?? "").Contains("more than 20000 files"), "refused: too many files");
            Check((refused(new[] { item("good.asi", "G"), new DroppedItem { Name = "x.asi", Open = () => { throw new InvalidOperationException("no stream"); } } }) ?? "").Contains("could not be read out of the archive (no stream)"), "refused: contents that cannot be read");
            Check(Directory.GetFileSystemEntries(temps).SequenceEqual(before), "a refused drop leaves nothing in the temp folder");
            string said = null;
            DroppedFiles.Keep(new[] { new DroppedItem { Name = "big.zip", Open = () => new MemoryStream(new byte[40 << 20]) } }, game, text => said = text, new[] { temps }).Dispose();
            Check(said == "Unpacking what was dropped...", "something big is announced: " + said);
            long most = DroppedFiles.MostBytes;
            try {
                DroppedFiles.MostBytes = 5;
                Check((refused(new[] { item("a.txt", "1234"), item("b.txt", "56") }) ?? "").Contains("larger than 4 GB"), "refused: more than the import takes in all");
            } finally { DroppedFiles.MostBytes = most; }
        }
    }
}
