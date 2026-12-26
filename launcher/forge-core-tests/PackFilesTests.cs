using System;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Each mod of a pack gets its own files, the rest is counted, and deleting the mod removes them again.
    static partial class Verify {
        static void PackFilesTests(string temp) {
            string at = Path.Combine(temp, "packfiles");
            Func<string, string, string[], string> make = (kind, name, files) => {
                if (kind == "zip") {
                    string zip = Path.Combine(at, name + ".zip");
                    Directory.CreateDirectory(at);
                    WriteZip(zip, files, files.Select(f => Encoding.ASCII.GetBytes("new " + f)).ToArray());
                    return zip;
                }
                foreach (string f in files) {
                    string file = Path.Combine(at, name, ForgePath.Native(f));
                    Directory.CreateDirectory(Path.GetDirectoryName(file));
                    File.WriteAllText(file, "new " + f);
                }
                return Path.Combine(at, name);
            };
            Func<string, string[]> tree = game => Directory.GetFiles(game, "*", SearchOption.AllDirectories).Select(f => f.Substring(game.Length + 1).Replace('\\', '/'))
                .Where(f => !f.StartsWith(".", StringComparison.Ordinal) && !f.StartsWith("shrine-", StringComparison.Ordinal) && f != "Nioh3.exe").OrderBy(f => f, StringComparer.Ordinal).ToArray();
            Func<string, string, string> text = (game, rel) => { string f = Path.Combine(game, ForgePath.Native(rel)); return File.Exists(f) ? File.ReadAllText(f) : null; };
            Func<Library, string, Mod> mod = (lib, name) => lib.Read().First(m => m.Name == name);

            // one folder for each mod, each with data
            foreach (string kind in new[] { "folder", "zip" }) {
                string game = SkillGame(at, "per-mod-" + kind);
                File.WriteAllText(Path.Combine(game, "mine.txt"), "mine");
                var lib = new Library(game);
                string pack = make(kind, "Per Mod " + kind, new[] { "Alpha/Alpha.asi", "Alpha/Alpha.ini", "Alpha/Alpha/tables/a.bin", "Alpha/Alpha/tables/deep/b", "Beta/bin/Beta.asi", "Beta/bin/beta.dat", "Beta/BetaData/c.bin",
                    "readme.txt", "__MACOSX/Alpha/._Alpha.asi", "Thumbs.db" });
                var r = lib.ImportDrop(new[] { pack }, true);
                Check(r.Errors.Count == 0 && r.Mods == 2 && lib.Read().Count(m => m.PackName == "Per Mod " + kind && !m.Enabled) == 2, "a pack with one folder per mod is a pack (" + kind + "): " + r.LastNote + string.Join(" ", r.Errors.ToArray()));
                Check(tree(game).SequenceEqual(new[] { "Alpha.asi.shrine-off", "Alpha.ini", "Alpha/tables/a.bin", "Alpha/tables/deep/b", "Beta.asi.shrine-off", "BetaData/c.bin", "beta.dat", "mine.txt" }),
                    "each mod has its files where it looks for them (" + kind + "): " + string.Join(", ", tree(game)));
                Check(r.LastNote.Contains("2 mods") && r.LastNote.Contains("5 files of theirs") && r.LastNote.Contains("Not copied: 1 file that cannot be given to one mod (readme.txt)"), "the message counts the loose readme (" + kind + "): " + r.LastNote);
                lib.Toggle(mod(lib, "Alpha.asi"));
                Check(lib.PackFileCount(mod(lib, "Alpha.asi")) == 2 && lib.PackFileCount(mod(lib, "Beta.asi")) == 2, "the question can say how many files go with the mod (" + kind + ")");
                var removed = lib.Delete(mod(lib, "Alpha.asi"), true);
                Check(tree(game).SequenceEqual(new[] { "Beta.asi.shrine-off", "BetaData/c.bin", "beta.dat", "mine.txt" }) && !Directory.Exists(Path.Combine(game, "Alpha")),
                    "deleting a mod removes its files and folders, and no others (" + kind + "): " + string.Join(", ", tree(game)) + " / " + string.Join(", ", removed.ToArray()));
                lib.Delete(mod(lib, "Beta.asi"), false);
                Check(tree(game).SequenceEqual(new[] { "mine.txt" }) && !File.Exists(Path.Combine(game, Library.PackFilesFile)), "after the last mod nothing is left (" + kind + "): " + string.Join(", ", tree(game)));
            }

            // two mods in one folder with a shared data folder; a file or folder with a mod's name is that mod's
            {
                string game = SkillGame(at, "shared");
                var lib = new Library(game);
                string note = lib.ImportModPack(make("folder", "Shared", new[] { "Pack/One.asi", "Pack/One.ini", "Pack/One Plus.asi", "Pack/One Plus.json", "Pack/One/x.bin", "Pack/One_data/y.bin", "Pack/data/s1.bin", "Pack/data/s2.bin", "Pack/readme.txt",
                    "Pack/dinput8.dll", "Pack/Onerous.txt", "Pack/One.asi.bak", "top.txt" }));
                Check(tree(game).SequenceEqual(new[] { "One Plus.asi.shrine-off", "One Plus.json", "One.asi.bak", "One.asi.shrine-off", "One.ini", "One/x.bin", "One_data/y.bin", "Onerous.txt", "data/s1.bin", "data/s2.bin", "readme.txt" }), "what is one mod's and what they share is copied: " + string.Join(", ", tree(game)));
                Check(note.Contains("is deleted: 4 files (") && note.Contains("Not copied: 1 file that cannot be given to one mod.") && note.Contains("for safety: 1 file (dinput8.dll)"), "shared files, the loader and what lies beside the pack are counted: " + note);
                File.WriteAllText(Path.Combine(game, "One_data", "y.bin"), "changed by the player");
                var removed = lib.Delete(mod(lib, "One.asi"), false);
                Check(tree(game).SequenceEqual(new[] { "One Plus.asi.shrine-off", "One Plus.json", "One.ini", "One_data/y.bin", "Onerous.txt", "data/s1.bin", "data/s2.bin", "readme.txt" }),
                    "a changed file stays, and its .ini as for every mod: " + string.Join(", ", tree(game)));
                Check(removed.Any(t => t.Contains("kept 1 file changed since")), "and the message says so: " + string.Join(", ", removed.ToArray()));
            }

            // the pack that failed: 29 files, three mods side by side with one data folder. Every file is placed as it is, or named.
            foreach (string kind in new[] { "folder", "zip" }) {
                string game = SkillGame(at, "side-" + kind);
                var top = new[] { "Ann.asi", "Ann.ini", "Bob.asi", "Bob.ini", "Cid.asi", "Cid.ini" };
                var sharedFiles = new[] { "readme.txt" }.Concat(Enumerable.Range(1, 22).Select(i => i % 2 == 0 ? "data/s" + i + ".bin" : "data/deep/s" + i + ".bin")).ToArray();
                var lib = new Library(game);
                var r = lib.ImportDrop(new[] { make(kind, "Side " + kind, top.Concat(sharedFiles).ToArray()) }, true);
                Check(r.Errors.Count == 0 && r.Mods == 3 && top.Concat(sharedFiles).Count() == 29 && tree(game).Length == 29
                    && top.Concat(sharedFiles).All(f => text(game, f.EndsWith(".asi", StringComparison.Ordinal) ? f + ".shrine-off" : f) == "new " + f),
                    "all 29 files are there with the same bytes (" + kind + "): " + string.Join(", ", tree(game)));
                Check(r.LastNote.Contains("with 26 files of theirs") && r.LastNote.Contains("Shared by several of these mods, and kept until the last of them is deleted: 23 files (") && !r.LastNote.Contains("Not copied"),
                    "the message names the shared files (" + kind + "): " + r.LastNote);
                foreach (string name in new[] { "Bob.asi", "Ann.asi" }) {
                    Check(lib.PackFileCount(mod(lib, name)) == 0, "the question does not promise to remove what another mod shares (" + kind + ")");
                    lib.Delete(mod(lib, name), true);
                    Check(sharedFiles.All(f => text(game, f) == "new " + f), "without " + name + " the shared files stay (" + kind + "): " + string.Join(", ", tree(game)));
                }
                Check(lib.PackFileCount(mod(lib, "Cid.asi")) == 23, "the last mod takes them along (" + kind + ")");
                lib.Delete(mod(lib, "Cid.asi"), true);
                Check(tree(game).Length == 0 && !Directory.Exists(Path.Combine(game, "data")) && !File.Exists(Path.Combine(game, Library.PackFilesFile)), "and with it they go, folders too (" + kind + "): " + string.Join(", ", tree(game)));
            }

            // a shared file never replaces one that is there, and that one is never removed
            {
                string game = SkillGame(at, "side-taken");
                Directory.CreateDirectory(Path.Combine(game, "data"));
                File.WriteAllText(Path.Combine(game, "data", "mine.bin"), "player");
                File.WriteAllText(Path.Combine(game, "data", "same.bin"), "new data/same.bin");
                var lib = new Library(game);
                string note = lib.ImportModPack(make("folder", "Side taken", new[] { "Ann.asi", "Bob.asi", "data/mine.bin", "data/same.bin", "data/new.bin" }));
                Check(text(game, "data/mine.bin") == "player" && text(game, "data/new.bin") == "new data/new.bin" && note.Contains("another file has that name: 1 file (data/mine.bin)")
                    && note.Contains("is deleted: 1 file (data/new.bin)"), "the player's file stays and the message names it: " + note);
                foreach (string name in new[] { "Ann.asi", "Bob.asi" }) lib.Delete(mod(lib, name), true);
                Check(tree(game).SequenceEqual(new[] { "data/mine.bin", "data/same.bin" }), "what was there before the pack stays: " + string.Join(", ", tree(game)));
            }

            // shared files of a hostile zip: nothing outside the game folder, no game file, no loader under any name
            {
                string game = SkillGame(at, "side-hostile"), zip = Path.Combine(at, "Side hostile.zip");
                var names = new[] { "Ann.asi", "Bob.asi", "../escape.txt", "data/../../escape.txt", "/escape.txt", "data/ok.bin", "Nioh3.exe", "dinput8.dll", "dsound.dll", "plugins/load.dll" };
                byte[] loader = new byte[] { 0x4D, 0x5A }.Concat(Encoding.ASCII.GetBytes(" Ultimate ASI Loader ")).Concat(Encoding.Unicode.GetBytes("Ultimate ASI Loader")).ToArray();
                Check(Library.IsUltimateLoader(loader), "the test's loader is taken for one");
                WriteZip(zip, names, names.Select(n => n.EndsWith(".dll", StringComparison.Ordinal) ? loader : Encoding.ASCII.GetBytes("new " + n)).ToArray());
                var lib = new Library(game);
                string note = lib.ImportModPack(zip);
                Check(tree(game).SequenceEqual(new[] { "Ann.asi.shrine-off", "Bob.asi.shrine-off", "data/ok.bin" }) && new FileInfo(Path.Combine(game, "Nioh3.exe")).Length == 2
                    && !File.Exists(Path.Combine(at, "escape.txt")) && !File.Exists(Path.Combine(temp, "escape.txt")), "only the harmless shared file is placed: " + string.Join(", ", tree(game)));
                Check(note.Contains("Not copied for safety: 7 files (../escape.txt, "), "and the message counts the rest: " + note);
            }

            // what a later drop brought too is not the pack's alone any more
            {
                string game = SkillGame(at, "later");
                var lib = new Library(game);
                lib.ImportModPack(make("folder", "Later", new[] { "Ann/Ann.asi", "Ann/data/common.bin", "Ann/data/plain.bin", "Ann/data/own.bin", "Ann/plugins/Help.dll", "Bob/Bob.asi" }));
                string single = make("folder", "Later single", new[] { "Zed.asi", "data/common.bin" }), plain = make("folder", "Later plain/data", new[] { "plain.bin" }), plugin = make("folder", "Later plugin", new[] { "plugins/Help.dll" });
                File.WriteAllText(Path.Combine(single, "data", "common.bin"), "new Ann/data/common.bin");
                File.WriteAllText(Path.Combine(plain, "plain.bin"), "new Ann/data/plain.bin");
                File.WriteAllText(Path.Combine(plugin, "plugins", "Help.dll"), "new Ann/plugins/Help.dll");
                // Zed is alone in its folder, so it is no pack
                foreach (string drop in new[] { single, plain, plugin }) lib.ImportDrop(new[] { drop }, true);
                foreach (string name in new[] { "Ann.asi", "Bob.asi" }) lib.Delete(mod(lib, name), true);
                Check(text(game, "data/common.bin") == "new Ann/data/common.bin", "a file a single mod brought later stays when the pack goes: " + string.Join(", ", tree(game)));
                Check(text(game, "data/plain.bin") == "new Ann/data/plain.bin", "and one that was dropped without a mod: " + string.Join(", ", tree(game)));
                Check(text(game, "plugins/Help.dll.shrine-off") != null, "and a plugin that was dropped by itself: " + string.Join(", ", tree(game)));
                Check(text(game, "data/own.bin") == null, "the pack's own file goes: " + string.Join(", ", tree(game)));
                lib.Delete(mod(lib, "Zed.asi"), true);
                Check(tree(game).SequenceEqual(new[] { "data/plain.bin", "plugins/Help.dll.shrine-off" }), "with the single mod its file goes: " + string.Join(", ", tree(game)));
            }

            // "Also delete companion config file" is about that one file
            {
                string game = SkillGame(at, "tick");
                var lib = new Library(game);
                lib.ImportModPack(make("folder", "Tick", new[] { "Ann/Ann.asi", "Ann/Ann.ini", "Ann/save.dat", "Ann/plain.dat", "Bob/Bob.asi" }));
                foreach (string f in new[] { "Ann.ini", "save.dat" }) File.WriteAllText(Path.Combine(game, f), "changed by the player");
                var removed = lib.Delete(mod(lib, "Ann.asi"), true);
                Check(tree(game).SequenceEqual(new[] { "Bob.asi.shrine-off", "save.dat" }) && text(game, "save.dat") == "changed by the player", "the tick takes the config file and no other changed file: " + string.Join(", ", tree(game)));
                Check(removed.Contains("kept 1 file changed since"), "and the result counts what was kept: " + string.Join(", ", removed.ToArray()));
            }

            // nothing that runs by itself beside Nioh3.exe comes out of a pack, whatever loader name it has
            {
                string game = SkillGame(at, "loaders");
                var lib = new Library(game);
                string note = lib.ImportModPack(make("folder", "Loaders", new[] { "A/A.asi", "A/d3d11.dll", "A/dinput8Hooked.dll", "A/winhttp.dll", "A/xinput1_4.dll", "A/data/d3d11.dll", "A/helper.dll", "B/B.asi" }));
                Check(tree(game).SequenceEqual(new[] { "A.asi.shrine-off", "B.asi.shrine-off", "data/d3d11.dll", "helper.dll" }) && note.Contains("for safety: 4 files"), "no loader is active after the import: " + string.Join(", ", tree(game)) + " / " + note);
            }

            // a failed import leaves no record, and an older one as it was
            foreach (bool older in new[] { false, true }) {
                string game = SkillGame(at, "failed-" + older), record = Path.Combine(game, Library.PackFilesFile), packs = Path.Combine(game, ".shrine-packs.json");
                var lib = new Library(game);
                if (older) lib.ImportModPack(make("folder", "Before", new[] { "Old/Old.asi", "Old/old.bin", "Older/Older.asi" }));
                string was = older ? File.ReadAllText(record) : null;
                var files = tree(game);
                File.Delete(packs);
                Directory.CreateDirectory(packs);  // the pack cannot be registered
                bool failed = false;
                try { lib.ImportModPack(make("folder", "Failed", new[] { "Ann.asi", "Ann/own.bin", "Bob.asi", "data/x.bin" })); } catch (IOException) { failed = true; }
                Check(failed && tree(game).SequenceEqual(files) && (File.Exists(record) ? File.ReadAllText(record) : null) == was, "after a failed import nothing is recorded" + (older ? ", and the older record is as it was" : "") + ": " + string.Join(", ", tree(game)));
            }

            // loose files beside a single .asi go with it, also when other mods have folders of their own
            {
                string game = SkillGame(at, "beside");
                var lib = new Library(game);
                string note = lib.ImportModPack(make("folder", "Beside", new[] { "pack.ini", "Solo.asi", "readme.txt", "data/d.bin", "Other/Other.asi", "Other/readme.txt", "Other/plugins/Help.dll" }));
                Check(tree(game).SequenceEqual(new[] { "Other.asi.shrine-off", "Solo.asi.shrine-off", "data/d.bin", "plugins/Help.dll.shrine-off", "readme.txt" }) && text(game, "readme.txt") == "new readme.txt",
                    "the single .asi gets what lies beside it, and a plugin starts off: " + string.Join(", ", tree(game)));
                Check(note.Contains("another file has that name: 1 file (Other/readme.txt)"), "a second file of one name is not lost without a word: " + note);
                lib.Delete(mod(lib, "Other.asi"), false);
                Check(tree(game).SequenceEqual(new[] { "Solo.asi.shrine-off", "data/d.bin", "readme.txt" }), "and stays when the other mod goes: " + string.Join(", ", tree(game)));
            }

            // the same file from two mods goes with the last one; a file that was there before is never ours
            {
                string game = SkillGame(at, "same");
                Directory.CreateDirectory(Path.Combine(game, "lib"));
                File.WriteAllText(Path.Combine(game, "lib", "old.bin"), "OLD");
                File.WriteAllText(Path.Combine(game, "keep.cfg"), "player");
                string pack = make("folder", "Same", new[] { "A/A.asi", "A/lib/x.bin", "A/lib/old.bin", "A/keep.cfg", "B/B.asi", "B/lib/x.bin" });
                foreach (string f in new[] { "A", "B" }) File.WriteAllText(Path.Combine(pack, f, "lib", "x.bin"), "SAME");
                File.WriteAllText(Path.Combine(pack, "A", "lib", "old.bin"), "OLD");
                var lib = new Library(game);
                lib.ImportModPack(pack);
                lib.ImportModPack(pack);
                Check(text(game, "keep.cfg") == "player", "a file of the player is not replaced");
                lib.Delete(mod(lib, "A.asi"), true);
                Check(text(game, "lib/x.bin") == "SAME" && text(game, "keep.cfg") == "player", "what another mod needs too stays");
                lib.Delete(mod(lib, "B.asi"), true);
                Check(tree(game).SequenceEqual(new[] { "keep.cfg", "lib/old.bin" }), "with the last mod it goes, and what was there before stays: " + string.Join(", ", tree(game)));
            }

            // the same safety rules as every drop
            {
                string game = SkillGame(at, "safe");
                byte[] exe = File.ReadAllBytes(Path.Combine(game, "Nioh3.exe"));
                string pack = make("folder", "Safe", new[] { "A/A.asi", "A/Nioh3.exe", "A/dinput8.dll", "A/version.dll", "A/com1.txt", "A/ok.bin", "B/B.asi" });
                var lib = new Library(game);
                string note = lib.ImportModPack(pack);
                Check(tree(game).SequenceEqual(new[] { "A.asi.shrine-off", "B.asi.shrine-off", "ok.bin" }) && File.ReadAllBytes(Path.Combine(game, "Nioh3.exe")).SequenceEqual(exe) && note.Contains("for safety: 4 files"),
                    "no game file, loader or reserved name from a pack: " + string.Join(", ", tree(game)) + " / " + note);
                // a record someone changed cannot reach out of the game folder
                string outside = Path.Combine(at, "outside.txt");
                File.WriteAllText(outside, "O");
                File.AppendAllText(EngineLayout.At(game, Library.PackFilesFile), "A.asi\t../outside.txt\t" + Hash(outside) + "\nA.asi\tNioh3.exe\t" + Hash(Path.Combine(game, "Nioh3.exe")) + "\n");
                lib.Delete(mod(lib, "A.asi"), true);
                Check(File.Exists(outside) && File.Exists(Path.Combine(game, "Nioh3.exe")), "deleting never leaves the game folder and never takes the game");
            }

            // two versions of one mod are a choice, not a pack; folders a loader reads are the game's layout
            var any = new Library(SkillGame(at, "any"));
            Check(!any.LooksLikeMultiModPack(make("folder", "Choice", new[] { "Fast/Mod.asi", "Slow/Mod.asi" })), "two folders with the same .asi are no pack");
            Check(!any.LooksLikeMultiModPack(make("folder", "Layout", new[] { "plugins/P.asi", "scripts/S.asi" })), "plugins and scripts are no folders of mods");
        }
    }
}
