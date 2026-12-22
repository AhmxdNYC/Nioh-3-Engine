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
    }
}
