using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace Shrine {
    static partial class Verify {
        // A save replaces the file in one step (AtomicIo.PutInPlace): the running game reads Nioh3Engine.ini and must never find it gone.
        static void SaveTests(string temp) {
            var g = new FakeGame(temp, "saves");
            string ini = g.At("Nioh3Engine.ini");
            Action<string> save = text => AtomicIo.WriteBytesAtomic(g.Dir, ini, Encoding.UTF8.GetBytes(text), null);
            Func<bool> clean = () => Directory.GetFiles(g.Dir).Length == 2;  // Nioh3.exe and the ini, no temp file left

            save("[Mods]\r\nA=0\r\n");
            Check(g.Get("Nioh3Engine.ini") == "[Mods]\r\nA=0\r\n" && clean(), "a first save makes the file");

            int reads = 0, gone = 0, torn = 0;
            bool stop = false;
            var reader = new Thread(() => {
                while (!Volatile.Read(ref stop)) {
                    try {
                        using (var f = new FileStream(ini, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                        using (var r = new StreamReader(f)) if (!r.ReadToEnd().EndsWith("\r\n", StringComparison.Ordinal)) torn++;
                        reads++;
                    } catch (FileNotFoundException) { gone++; }
                    catch (IOException) { } catch (UnauthorizedAccessException) { }  // busy for a moment, but there
                }
            });
            reader.Start();
            string last = "";
            try { for (int i = 0; i < 300; i++) save(last = "[Mods]\r\nA=" + i + "\r\n"); }
            finally { Volatile.Write(ref stop, true); reader.Join(); }
            Check(reads > 0 && gone == 0 && torn == 0 && g.Get("Nioh3Engine.ini") == last && clean(),
                "300 saves while the file is read all the time: it is never missing or half written (" + (gone + torn == 0 ? "ok" : gone + " missing, " + torn + " half, " + reads + " read") + ")");

            if (ForgePath.Windows) {
                var held = new FileStream(ini, FileMode.Open, FileAccess.Read, FileShare.Read);
                var letGo = new Thread(() => { Thread.Sleep(120); held.Dispose(); });
                letGo.Start();
                string error = "";
                try { save("[Mods]\r\nA=held\r\n"); } catch (IOException e) { error = e.Message; } catch (UnauthorizedAccessException e) { error = e.Message; }
                letGo.Join();
                Check(error == "" && g.Get("Nioh3Engine.ini").Contains("A=held") && clean(), "a save waits for a program that has the file open for a moment");

                bool threw = false;
                using (new FileStream(ini, FileMode.Open, FileAccess.Read, FileShare.Read))
                    try { save("lost"); } catch (IOException) { threw = true; } catch (UnauthorizedAccessException) { threw = true; }
                Check(threw && g.Get("Nioh3Engine.ini").Contains("A=held") && clean(), "a file that stays locked: the save says so and the old file stays");

                var time = System.Diagnostics.Stopwatch.StartNew();
                using (new FileStream(ini, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) save("[Mods]\r\nA=shared\r\n");
                Check(g.Get("Nioh3Engine.ini").Contains("A=shared") && clean() && time.ElapsedMilliseconds < 400, "a file that stays open for sharing is saved at once, in one step (" + (time.ElapsedMilliseconds < 400 ? "ok" : time.ElapsedMilliseconds + " ms") + ")");

                File.SetAttributes(ini, FileAttributes.ReadOnly);
                threw = false;
                try { save("lost"); } catch (UnauthorizedAccessException) { threw = true; } catch (IOException) { threw = true; }
                File.SetAttributes(ini, FileAttributes.Hidden);
                Check(threw && g.Get("Nioh3Engine.ini").Contains("A=shared") && clean(), "a read-only file is left alone");

                var sid = new System.Security.Principal.SecurityIdentifier("S-1-5-32-546");  // Guests: a right of its own on this file
                var info = new FileInfo(ini);
                var acl = info.GetAccessControl();
                acl.AddAccessRule(new System.Security.AccessControl.FileSystemAccessRule(sid, System.Security.AccessControl.FileSystemRights.Read, System.Security.AccessControl.AccessControlType.Allow));
                info.SetAccessControl(acl);
                save("[Mods]\r\nA=rights\r\n");
                var rules = new FileInfo(ini).GetAccessControl().GetAccessRules(true, true, typeof(System.Security.Principal.SecurityIdentifier)).Cast<System.Security.AccessControl.FileSystemAccessRule>().ToList();
                Check(rules.Count(r => !r.IsInherited && r.IdentityReference.Equals(sid)) == 1 && rules.Any(r => r.IsInherited) && (File.GetAttributes(ini) & FileAttributes.Hidden) != 0,
                    "a save keeps the file's own rights and its hidden mark");
                File.SetAttributes(ini, FileAttributes.Normal);
            }

            string here = FindRepoFile("launcher/forge-core/AtomicIo.cs");
            if (here == null) return;  // the exe alone
            string launcher = Path.GetDirectoryName(Path.GetDirectoryName(here));
            var own = new[] { "forge-core", "shrine" }.SelectMany(d => Directory.GetFiles(Path.Combine(launcher, d), "*.cs"))
                .Where(f => Path.GetFileName(f) != "AtomicIo.cs" && System.Text.RegularExpressions.Regex.IsMatch(File.ReadAllText(f), @"(?<![\w.])File\.Replace\(")).Select(f => Path.GetFileName(f)).ToArray();
            Check(own.Length == 0, "every save goes through AtomicIo.PutInPlace" + (own.Length == 0 ? "" : ": not " + string.Join(", ", own)));
        }

        // A yaml file somebody indented with tabs: its settings are listed, a change and Reset touch the value alone.
        static void TabbedYamlTests(string temp) {
            const string spaced = "# Gr\u00f6\u00dfe\ngeneral:\n  menu_key: F5\t# key\n  spirit_hold: yes\n  scale:\t1.5\t\t# size\n  name: 'a # b'\n\nitems:\n  # CT 1 Group one\n  one:\n    enabled: on \t # CT 12 First\n    count: 3\n  two:\n    count: 4   # CT 13 Second\n";
            var layouts = new[] {
                Tuple.Create("tabs only", spaced.Replace("\n    ", "\n\t\t").Replace("\n  ", "\n\t")),
                Tuple.Create("one line with a tab", spaced.Replace("\n  menu_key", "\n\tmenu_key")),
                Tuple.Create("spaces, then tabs below", spaced.Replace("\n    ", "\n\t")),
                Tuple.Create("both in one line", spaced.Replace("\n    ", "\n  \t")),
            };
            var edits = new[] {
                Tuple.Create("general.spirit_hold", "spirit_hold: yes", "0", "spirit_hold: no"), Tuple.Create("general.scale", "scale:\t1.5", "2.25", "scale:\t2.25"),
                Tuple.Create("general.name", "'a # b'", "long name", "long name"), Tuple.Create("items.one.enabled", "enabled: on", "0", "enabled: off"),
                Tuple.Create("items.one.count", "count: 3", "12", "count: 12"), Tuple.Create("items.two.count", "count: 4", "5", "count: 5"),
            };
            int n = 0;
            foreach (var layout in layouts)
                foreach (string end in new[] { "\n", "\r\n" })
                    foreach (string file in new[] { "Nioh3SkillMod/SkillMod.yaml", "plugins/Other/Other.yaml" }) {
                        var g = new FakeGame(temp, "tabs" + n++);
                        g.Put("Nioh3SkillMod.asi", "S"); g.Put("plugins/Other.dll", "O");
                        string text = layout.Item2.Replace("\n", end), wrong = "";
                        byte[] before = new UTF8Encoding(false).GetBytes(text);
                        g.Put(file, "");
                        if (file.StartsWith("Nioh3SkillMod")) g.Put("Nioh3SkillMod/SkillMod.default.yaml", spaced);
                        File.WriteAllBytes(g.At(file), before);
                        Func<string, SettingItem> read = path => new SettingsStore(g.Dir).Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.IsSkillModYaml && i.YamlPathKey == path);
                        foreach (var e in edits) {
                            var item = read(e.Item1);
                            if (item == null) { wrong += " " + e.Item1 + " is not listed;"; continue; }
                            new SettingsStore(g.Dir).SetValue(item, e.Item3);
                            if (!File.ReadAllBytes(g.At(file)).SequenceEqual(new UTF8Encoding(false).GetBytes(text.Replace(e.Item2, e.Item4)))) wrong += " " + e.Item1 + " changed more or less than its value;";
                            new SettingsStore(g.Dir).ResetItem(read(e.Item1));
                            if (!File.ReadAllBytes(g.At(file)).SequenceEqual(before)) wrong += " " + e.Item1 + " after Reset;";
                            File.WriteAllBytes(g.At(file), before);
                        }
                        if (file.StartsWith("Nioh3SkillMod")) {
                            var keys = new KeybindStore(g.Dir); keys.Reload(new Library(g.Dir), new SettingsStore(g.Dir));
                            keys.RebindKeyboard(keys.Entries.First(k => k.Id == "Nioh3SkillMod:general.menu_key"), 0x78, false, true, false);
                            if (!File.ReadAllBytes(g.At(file)).SequenceEqual(new UTF8Encoding(false).GetBytes(text.Replace("menu_key: F5", "menu_key: shift+F9")))) wrong += " the menu key changed more or less than its value;";
                        }
                        Check(wrong == "", file + " with " + layout.Item1 + (end == "\n" ? "" : ", CRLF") + ": every setting is there, a change and Reset touch the value alone" + (wrong == "" ? "" : ":" + wrong));
                    }
        }

        // A change of one value in each kind of settings file: every other byte stays, and on Linux the rights of the file.
        static void KeptFileTests(string temp) {
            Encoding old = Encoding.GetEncoding(28591);  // one byte for each letter, as in a file an old editor saved
            var g = new FakeGame(temp, "kept");
            string ini = g.At("Mods/Other/Other.ini"), yaml = g.At("Mods/Other/Other.yaml"), engine = g.At("Nioh3Engine.ini"), cancel = g.At("cancel.ini");
            g.Put("Mods/Other/Other.dll", "OTHER"); g.Put("cancel.asi", "C"); g.Put("Nioh3Engine.asi", "ENGINE"); g.Put("Common/Core.dll", "CORE");
            var kinds = new[] {
                Tuple.Create(ini, "; caf\u00e9\n[O]\r\nA=1 ; f\u00fcr\nB=\u20ac \u00e9\r\nEnd=2", "A=1", "A=5", (Action)(() => IniFile.WriteAtomic(g.Dir, ini, new[] { new IniEdit { Section = "O", Key = "A", Value = "5" } }))),
                Tuple.Create(yaml, "# caf\u00e9\r\ng:\n  a: 1\r\n  b: \u00e9\n  end: 2", "a: 1", "a: 5", (Action)(() => SkillModYaml.WriteAtomic(g.Dir, yaml, null, new[] { Tuple.Create("g.a", "5") }))),
                Tuple.Create(engine, "; caf\u00e9\n[Mods]\r\nOther=1 ; f\u00fcr\nZ=1\r\n[Last]\nEnd=2", "Other=1", "Other=0", (Action)(() => { var lib = new Library(g.Dir); lib.SetEnabled(lib.Read().First(m => m.Name.Contains("Other")), false); })),
                Tuple.Create(cancel, "; caf\u00e9\n[cancel]\r\nenabled_at_start = 0 ; f\u00fcr\nZ=1\r\nEnd=2", "start = 0", "start = 1", (Action)(() => Library.EnableModAtStart(g.Dir, cancel, "cancel")))
            };
            foreach (var kind in kinds)
                foreach (string how in new[] { "UTF-8", "UTF-8 with a BOM", "an old code page", "both mixed" }) {
                    Func<string, byte[]> bytes = t => how == "an old code page" ? old.GetBytes(t.Replace('\u20ac', 'E')) : how == "both mixed" ? Encoding.UTF8.GetBytes(t).Concat(new byte[] { 0xE9, 0xFC, 0x80, 0xC3 }).ToArray()
                        : (how == "UTF-8" ? new byte[0] : new byte[] { 0xEF, 0xBB, 0xBF }).Concat(Encoding.UTF8.GetBytes(t)).ToArray();
                    g.Put(EngineLayout.Rel(g.Dir, kind.Item1).Replace('\\', '/'), "");
                    File.WriteAllBytes(kind.Item1, bytes(kind.Item2));
                    kind.Item5();
                    byte[] now = File.ReadAllBytes(kind.Item1);
                    Check(now.SequenceEqual(bytes(kind.Item2.Replace(kind.Item3, kind.Item4))), "one value changed, every other byte is as before: " + Path.GetFileName(kind.Item1) + ", " + how);
                }
#if NET
            if (ForgePath.Windows) return;
            foreach (int mode in new[] { 384, 416, 292, 436 }) {  // 0600, 0640, 0444, 0664
                string wrong = "";
                foreach (var kind in kinds) {
                    File.SetUnixFileMode(kind.Item1, UnixFileMode.UserRead | UnixFileMode.UserWrite);
                    File.WriteAllText(kind.Item1, kind.Item2);
                    File.SetUnixFileMode(kind.Item1, (UnixFileMode)mode);
                    kind.Item5();
                    if ((int)File.GetUnixFileMode(kind.Item1) != mode || !File.ReadAllText(kind.Item1).Contains(kind.Item4)) wrong += " " + Path.GetFileName(kind.Item1) + "=" + Convert.ToString((int)File.GetUnixFileMode(kind.Item1), 8);
                }
                Check(wrong == "", "a change keeps the rights of the file: " + Convert.ToString(mode, 8) + wrong);
            }
            string settings = Path.Combine(temp, "kept-state", "folder.txt"), prefs = ForgePrefs.PathFor(settings);
            new ForgePrefs().Save(settings);
            File.SetUnixFileMode(prefs, UnixFileMode.UserRead | UnixFileMode.UserWrite);
            new ForgePrefs { SoundEnabled = false }.Save(settings);
            Check(File.GetUnixFileMode(prefs) == (UnixFileMode.UserRead | UnixFileMode.UserWrite) && !ForgePrefs.Load(settings).SoundEnabled, "and those of Mod Forge's own files");
            File.Delete(ini);
            File.CreateSymbolicLink(ini, engine);
            string was = File.ReadAllText(engine);
            bool refused = false;
            try { kinds[0].Item5(); } catch (IOException) { refused = true; }
            Check(refused && File.ReadAllText(engine) == was && AtomicIo.IsLink(ini), "a link is still left alone");
#endif
        }
    }
}
