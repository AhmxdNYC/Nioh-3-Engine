using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace Shrine {
    static partial class Verify {
        // The programs of an update, made up: a file is what it says ("OLD", "NEW"), and starting it does what the test wants.
        sealed class FakePrograms : UpdatePrograms {
            public sealed class One : UpdateProgram {
                public bool Over;
                public override bool Ended { get { return Over; } }
                public override void End() { Over = true; }
            }
            public readonly List<string> Started = new List<string>();  // "file: words"
            public readonly List<One> All = new List<One>();
            public readonly One Before = new One();                     // the Mod Forge that asked for the update
            public Action<string, One> OnStart = delegate { };
            public Action<int> OnPause = delegate { };
            int time;
            public override UpdateProgram Start(string file, IList<string> words) {
                Started.Add(File.ReadAllText(file).Substring(0, 3).TrimEnd() + ": " + ForgePath.CommandLine(words));
                All.Add(new One());
                OnStart(file, All.Last());
                return All.Last();
            }
            public override UpdateProgram Find(int pid) { return pid == 4711 ? Before : null; }
            public override void Pause(int milliseconds) { OnPause(time += milliseconds); }
        }

        // A web server on this PC: /release leads to /file, as the release page does. Way: "cut" ends in the middle, "gone" has no file.
        sealed class LocalServer : IDisposable {
            readonly System.Net.Sockets.TcpListener listener = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            readonly byte[] file;
            public volatile string Way = "", Asked;
            public string Url { get { return "http://127.0.0.1:" + ((System.Net.IPEndPoint)listener.LocalEndpoint).Port + "/"; } }
            public LocalServer(byte[] file) {
                this.file = file;
                listener.Start();
                new System.Threading.Thread(Serve) { IsBackground = true }.Start();
            }
            void Serve() {
                for (;;) {
                    try {
                        using (var client = listener.AcceptTcpClient())
                        using (var stream = client.GetStream()) {
                            var lines = new StreamReader(stream, Encoding.ASCII);
                            string first = lines.ReadLine();
                            while (!string.IsNullOrEmpty(lines.ReadLine())) { }
                            if (first == null) continue;
                            Asked = first.Split(' ')[1];
                            bool lead = Asked == "/release" && Way != "gone";
                            string head = lead ? "HTTP/1.1 302 Found\r\nLocation: " + Url + "file\r\nContent-Length: 0" : Way == "gone" ? "HTTP/1.1 404 Not Found\r\nContent-Length: 0" : "HTTP/1.1 200 OK\r\nContent-Length: " + file.Length;
                            byte[] text = Encoding.ASCII.GetBytes(head + "\r\nConnection: close\r\n\r\n");
                            stream.Write(text, 0, text.Length);
                            if (!lead && Way != "gone") stream.Write(file, 0, Way == "cut" ? file.Length / 2 : file.Length);
                        }
                    } catch (IOException) { } catch (System.Net.Sockets.SocketException) { return; } catch (ObjectDisposedException) { return; } catch (InvalidOperationException) { return; }
                }
            }
            public void Dispose() { listener.Stop(); }
        }

        static void SelfUpdateTests(string temp) {
            string dir = Path.Combine(temp, "self update"), exe = Path.Combine(dir, SelfUpdate.AssetName(ForgePath.Windows)), note = exe + ".update", next = exe + ".new";
            Directory.CreateDirectory(dir);
            var real = SelfUpdate.Programs;
            Action<string, string> put = (file, text) => File.WriteAllText(file, text);
            Func<string> files = () => string.Join(" ", Directory.GetFiles(dir).Select(f => f == exe ? "exe=" + File.ReadAllText(f) : f.Substring(exe.Length)).OrderBy(n => n, StringComparer.Ordinal).ToArray());
            Func<FakePrograms> begin = delegate {
                foreach (string f in Directory.GetFiles(dir)) File.Delete(f);
                put(exe, "OLD");
                put(next, "NEW");
                var made = new FakePrograms();
                SelfUpdate.Programs = made;
                return made;
            };
            Func<string, string[]> finish = more => (SelfUpdate.Argument + "|4711|--target|" + exe + more).Split('|');
            Action<Action> now = work => work();
            try {
                // ---- the download
                Func<byte[], long, string, bool, string> save = delegate(byte[] data, long size, string digest, bool windows) {
                    string error = null;
                    try { using (var from = new MemoryStream(data)) SelfUpdate.Save(from, exe, size, digest, windows); } catch (IOException e) { error = e.Message; }
                    return error;
                };
                byte[] mz = Enumerable.Repeat((byte)7, 200000).ToArray(), elf = (byte[])mz.Clone();
                mz[0] = (byte)'M'; mz[1] = (byte)'Z';
                elf[0] = 0x7F; elf[1] = (byte)'E'; elf[2] = (byte)'L'; elf[3] = (byte)'F';
                string hash;
                using (var sha = SHA256.Create()) hash = "sha256:" + BitConverter.ToString(sha.ComputeHash(mz)).Replace("-", "").ToLowerInvariant();
                begin();
                Check(save(mz, mz.Length, hash, true) == null && File.ReadAllBytes(next).SequenceEqual(mz) && save(mz, 0, "", true) == null && save(elf, 0, null, false) == null && ForgePath.CanRun(next),
                    "the new Mod Forge is downloaded beside this one, and Linux may start it");
                begin();
                string cut = save(mz.Take(150000).ToArray(), mz.Length, hash, true), other = save(elf, 0, hash, false);
                Check(cut.Contains("not complete") && other.Contains("checksum") && save(mz, 0, "", false).Contains("Linux program") && save(elf, 0, "", true).Contains("Windows program")
                    && save(Encoding.ASCII.GetBytes("<html>"), 0, "", true) != null && save(new byte[0], 0, "", true) != null && files() == ".new exe=OLD" && File.ReadAllText(next) == "NEW",
                    "a download that was cut off, is another file or is no program for this system changes nothing");
                Check(ErrorOf(() => SelfUpdate.Download(new UpdateInfo { AppAssetUrl = "https://example.invalid/x" }, exe)) != null
                    && SelfUpdate.CanReplace(exe) && !SelfUpdate.CanReplace(Path.Combine(dir, "dotnet")) && !SelfUpdate.CanReplace(null), "only a file of the release page, and only over Mod Forge itself");

                // ---- the running one
                var pc = begin();
                pc.OnStart = delegate { put(note, "ready\n"); };
                Check(SelfUpdate.Begin(exe, "C:\\My Games", "s.txt", true) == null && pc.Started.Single() == "NEW: --finish-update " + System.Diagnostics.Process.GetCurrentProcess().Id
                    + " --target " + ForgePath.CommandLine(new[] { exe }) + " --reopen --root \"C:\\My Games\" --settings s.txt" && !pc.All[0].Over, "Mod Forge ends when the new one says that it runs");
                pc = begin();
                pc.OnStart = (file, one) => one.Over = true;
                Check(SelfUpdate.Begin(exe, null, null, true).Contains("does not start") && files() == ".new exe=OLD", "a new one that does not start on this PC: the old one stays open");
                pc = begin();
                Check(SelfUpdate.Begin(exe, null, null, true).Contains("did not answer") && pc.All[0].Over && files() == ".new exe=OLD", "a new one that says nothing is ended, and the old one stays open");
                pc = begin();
                pc.OnStart = delegate { throw new System.ComponentModel.Win32Exception(5); };
                Check(SelfUpdate.Begin(exe, null, null, true).Contains("could not be started"), "a new one that Windows does not let start is an error text");

                // ---- the new one
                pc = begin();
                string atPlacing = null;
                pc.OnPause = delegate(int time) { if (time == 1000) { atPlacing = files(); pc.Before.Over = true; } };
                pc.OnStart = delegate { put(note, File.ReadAllText(note).StartsWith("placed") ? "started\n" : "wrong"); };
                Check(SelfUpdate.Run(finish("|--reopen"), next, "/game", "s.txt") == 0 && atPlacing == ".new .update exe=OLD" && pc.Started.Single() == "NEW: --root /game --settings s.txt"
                    && files() == ".new exe=NEW", "the new one waits until the old one has ended, takes its place and opens; the old one goes when the window is there");
                Check(SelfUpdate.Started(exe, now) == null && files() == "exe=NEW", "the window removes the downloaded file");

                pc = begin();
                pc.Before.Over = true;
                string during = null;
                pc.OnStart = delegate(string file, FakePrograms.One one) { if (during == null) { during = files(); one.Over = true; } };
                Check(SelfUpdate.Run(finish("|--reopen"), next, null, null) == 1 && during == ".new .old .update exe=NEW" && files() == ".new .update exe=OLD" && pc.Started.Count == 2 && pc.Started[1].StartsWith("OLD"),
                    "a new one that ends at its start: the old one is back and opens");
                string told = SelfUpdate.Started(exe, now);
                Check(told != null && told.Contains("The version you had is back") && files() == "exe=OLD" && SelfUpdate.Started(exe, now) == null, "it says once what happened");

                pc = begin();
                pc.Before.Over = true;
                Check(SelfUpdate.Run(finish("|--reopen"), next, null, null) == 1 && pc.All[0].Over && !pc.All[1].Over && files() == ".new .update exe=OLD", "a new one whose window never opens is ended, and the old one is back");

                pc = begin();
                Check(SelfUpdate.Run(finish("|--reopen"), next, null, null) == 1 && pc.Started.Count == 0 && files() == ".new .update exe=OLD" && SelfUpdate.Started(exe, now).Contains("stayed open"), "an old one that never ends is not replaced");

                pc = begin();
                pc.Before.Over = true;
                File.Delete(next);
                Check(SelfUpdate.Run(finish("|--reopen"), next, null, null) == 1 && files() == ".update exe=OLD" && pc.Started.Single().StartsWith("OLD") && SelfUpdate.Started(exe, now).Contains("still there"),
                    "when the file cannot be put there, the old one opens again");

                pc = begin();
                pc.OnPause = delegate(int time) { if (time == 3600000) pc.Before.Over = true; };
                Check(SelfUpdate.Run(finish(""), next, null, null) == 0 && pc.Started.Count == 0 && files() == ".new .old exe=NEW" && SelfUpdate.Started(exe, now) == null && files() == "exe=NEW",
                    "started by Steam: it waits for the end of the game, opens nothing, and keeps the old one until a window has opened");

                // ---- what may not happen
                pc = begin();
                Check(SelfUpdate.Run(finish(""), exe, null, null) == 2 && SelfUpdate.Run(finish(""), Path.Combine(dir, "other.new"), null, null) == 2 && SelfUpdate.Run(new[] { SelfUpdate.Argument }, next, null, null) == 2
                    && SelfUpdate.Run(new[] { "--root", "x" }, next, null, null) == null && files() == ".new exe=OLD", "only the downloaded program replaces, and only the one it was downloaded for");
                put(note, "ready\n");
                SelfUpdate.Started(exe, now);
                Check(files() == ".new .update exe=OLD", "a second window leaves an update alone that waits for the first one");
                File.SetLastWriteTimeUtc(note, DateTime.UtcNow.AddHours(-1));
                put(exe + ".old.part", "half");
                SelfUpdate.Started(exe, now);
                Check(files() == "exe=OLD", "what an update left that was cut off by a power loss is removed at the next start");
                begin();
                put(exe, "NEW");
                put(exe + ".old", "OLD");
                put(note, "placed\n");
                Check(SelfUpdate.Started(exe, now) == null && files() == "exe=NEW", "cut off after the new one was in place: the next start is with the new one");
            } finally { SelfUpdate.Programs = real; }

            // ---- the Update button, with a server on this PC in the place of the release page
            var address = SelfUpdate.Address;
            // A full-install zip with both new programs in it is 136 MB; without Nioh3Updater.exe (always on Linux) it comes from here.
            try {
                byte[] zip;
                using (var made = new MemoryStream()) {
                    using (var z = new System.IO.Compression.ZipArchive(made, System.IO.Compression.ZipArchiveMode.Create, true))
                        using (var to = z.CreateEntry("Mods/Large/Large.dll", System.IO.Compression.CompressionLevel.NoCompression).Open()) to.Write(new byte[140 * 1024 * 1024], 0, 140 * 1024 * 1024);
                    zip = made.ToArray();
                }
                using (var server = new LocalServer(zip))
                using (var f = new ShellFixture(temp, "large zip", null)) {
                    SelfUpdate.Address = url => new Uri(server.Url + "release");
                    var done = UpdateChecker.DownloadAndInstallModZip(f.Game.Dir, "https://github.com/AhmxdNYC/x/full-install.zip", "90.0.0");
                    Check(done.FilesUpdated == 1 && new FileInfo(f.Game.At("Mods/Large/Large.dll")).Length == 140L * 1024 * 1024, "a mod update of 140 MB is installed");
                }
            } finally { SelfUpdate.Address = address; }
            var program = new byte[300000];
            program[0] = ForgePath.Windows ? (byte)'M' : (byte)0x7F; program[1] = ForgePath.Windows ? (byte)'Z' : (byte)'E'; program[2] = (byte)'L'; program[3] = (byte)'F';
            try {
                using (var server = new LocalServer(program))
                using (var f = new ShellFixture(temp, "update button", null)) {
                    string asked = null;
                    SelfUpdate.Address = url => { asked = url; return new Uri(server.Url + "release"); };
                    var updates = f.Shell.Updates;
                    updates.Program = exe;
                    var release = new UpdateInfo { UpdateAvailable = true, LatestVersion = "90.0.0", InstalledVersion = "2.0.0", AppAssetUrl = "https://github.com/AhmxdNYC/x/new", AppAssetSize = program.Length };
                    Action offer = () => updates.Apply(new DualUpdateStatus { ForgeUpdate = release }, true, "both");
                    Func<string, bool> stays = text => {
                        offer();  // another check does not take it away
                        f.Host.Say("something else", null);
                        return updates.Banner != null && updates.Banner.Title == "Mod Forge was not updated" && updates.Banner.Reason.Contains(text) && updates.Banner.Changes.Count == 0 && !f.Host.Closed;
                    };
                    var made = begin();
                    File.Delete(next);
                    offer();
                    made.OnStart = delegate { put(note, "ready\n"); };
                    updates.RunBanner();
                    Check(f.Host.Closed && asked == release.AppAssetUrl && server.Asked == "/file" && File.ReadAllBytes(next).SequenceEqual(program) && made.Started.Single().Contains("--reopen"),
                        "the Update button downloads the new Mod Forge (also over a redirect), starts it and closes the window");

                    f.Host.Closed = false;
                    made = begin();
                    offer();
                    made.OnStart = (name, one) => one.Over = true;
                    updates.UpdateApp();
                    Check(stays("does not start on this PC"), "a failed update stays in the banner until the player closes it: " + (updates.Banner == null ? "no banner" : updates.Banner.Title));
                    updates.Dismiss();
                    Check(updates.Banner != null && updates.Banner.Title.Contains("90.0.0") && updates.Banner.Reason == null && updates.Banner.ActionText == "Update Forge", "closed: the update is offered again");

                    foreach (var way in new[] { Tuple.Create("cut", "Forge download failed: "), Tuple.Create("gone", "404") }) {
                        server.Way = way.Item1;
                        made = begin();
                        updates.UpdateApp();
                        Check(stays(way.Item2) && made.Started.Count == 0 && files() == ".new exe=OLD", "a download that is " + way.Item1 + " starts nothing and is said: " + (updates.Banner == null ? "" : updates.Banner.Reason));
                        updates.Dismiss();
                    }

                    begin();
                    put(note, "failed\nThe new Mod Forge did not start (x). The version you had is back.");
                    updates.WindowWorks();
                    Check(stays("The version you had is back"), "the old version that is back says why, until the player closes it");
                    updates.RunBanner();
                    Check(f.Host.Said.StartsWith("Could not open https://github.com/"), "its button opens the release page");
                }
            } finally { SelfUpdate.Programs = real; SelfUpdate.Address = address; }

            // ---- which file of a release
            Func<string, string> asset = name => "{\"name\":\"" + name + "\",\"size\":77,\"digest\":\"sha256:ab\",\"browser_download_url\":\"https://github.com/AhmxdNYC/x/" + name + "\"}";
            var list = UpdateChecker.FetchReleasesListOverride;
            try {
                UpdateChecker.FetchReleasesListOverride = () => "[{\"tag_name\":\"forge-v90.0.0\",\"assets\":[" + asset("Nioh3ModForge.exe") + "," + asset("Nioh3ModForge-Linux") + "]}]";
                var found = UpdateChecker.CheckForgeUpdates();
                Check(found.AppAssetUrl.EndsWith("/" + SelfUpdate.AssetName(ForgePath.Windows)) && found.AppAssetSize == 77 && found.AppAssetDigest == "sha256:ab", "each system takes its own file of the release");
                UpdateChecker.FetchReleasesListOverride = () => "[{\"tag_name\":\"forge-v90.0.0\",\"assets\":[" + asset("Nioh3ModForge.exe") + "]}]";
                found = UpdateChecker.CheckForgeUpdates();
                Check(found.UpdateAvailable && (found.AppAssetUrl != null) == ForgePath.Windows, "without a file for Linux it still says that there is an update, and opens the page");
            } finally { UpdateChecker.FetchReleasesListOverride = list; }
        }
    }
}
