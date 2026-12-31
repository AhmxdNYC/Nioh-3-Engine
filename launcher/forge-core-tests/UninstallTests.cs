using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // The uninstaller, on made-up game folders only. FakeSystem stands in for the Recycle Bin, shortcuts and everything outside the folder.
    static partial class Verify {
        sealed class FakeSystem : UninstallSystem {
            public readonly string Side;
            public string Exe = "", Registry;
            public List<string> Loaded = new List<string>(), Links = new List<string>(), Later, LaterEmpty, Libraries = new List<string>();
            public bool BinWorks = true;
            public int CutAfter = -1;
            public FakeSystem(string side) { Side = side; Directory.CreateDirectory(side); }
            public string Bin { get { return Path.Combine(Side, "bin"); } }
            public string Backups { get { return Path.Combine(Side, "backups"); } }
            internal override string OwnExe() { return Exe; }
            internal override List<string> LoadedFiles() { return Loaded; }
            internal override List<string> Unpacked() { return Libraries; }
            internal override string StateFolder { get { return Path.Combine(Side, "state"); } }
            internal override string SnapshotFolder { get { return Path.Combine(Side, "state", "snapshots"); } }
            internal override List<string> BackupFolders(string root) { return new List<string> { Backups }; }
            internal override string PrefixRegistry(string root) { return Registry; }
            internal override IEnumerable<string> Shortcuts(string root, string engine) { return Links; }
            internal override bool Trash(string folder) {
                if (!BinWorks) return false;
                Directory.CreateDirectory(Bin);
                Directory.Move(folder, Path.Combine(Bin, Directory.GetDirectories(Bin).Length + " " + Path.GetFileName(folder)));
                return true;
            }
            internal override bool FinishAfterClose(List<string> folders, List<string> empty) { Later = folders; LaterEmpty = empty; return true; }
            internal override void AfterStep(int done) { if (done == CutAfter) throw new UninstallCut(); }
        }

        // Every file and folder with its bytes, as one text for each.
        static List<string> Snapshot(string dir) {
            return Directory.GetFileSystemEntries(dir, "*", SearchOption.AllDirectories).Select(p => p.Substring(dir.Length + 1).Replace('\\', '/') + "|" + (Directory.Exists(p) ? "folder" : Uninstall.Hash(p))).OrderBy(x => x, StringComparer.Ordinal).ToList();
        }
        static string Differences(List<string> before, List<string> after) { return string.Join("; ", before.Except(after).Select(x => "-" + x).Concat(after.Except(before).Select(x => "+" + x)).Take(6).ToArray()); }
        static void CheckSame(List<string> before, List<string> after, string name) { string d = Differences(before, after); Check(d.Length == 0, name + (d.Length == 0 ? "" : ": " + d)); }

        static string ShaText(string text) { using (var s = SHA256.Create()) return BitConverter.ToString(s.ComputeHash(new UTF8Encoding(false).GetBytes(text))).Replace("-", ""); }

        // The folder without our mods: the game, and what other authors put there.
        static FakeGame PlainGame(string temp, string name) {
            var g = new FakeGame(temp, name);
            g.Put("package/root.rdb", "GAME RDB");
            g.Put("package/root.rdx", "GAME RDX PADDED TO 8 ");
            g.Put("package/0x11111111.fdata", "GAME DATA");
            g.Put("archive/archive_00.bin", "GAME ARCHIVE");
            g.Put("shader_dx12/0x0104840c.file", "GAME SHADER");
            return g;
        }
        static void OtherMods(FakeGame g) {
            g.Put("cancel.asi", "CANCEL MOD");
            g.Put("cancel.ini", "[x]");
            g.Put("Nioh3SkillMod.asi", "SKILL");
            g.Put("Nioh3SkillMod/skills.ini", "s");
            g.Put("scripts/Nioh3Training-extra.asi", "someone else's");
            g.Put("plugins/Yokai.dll", "y");
            g.Put("winmm.dll", "PROXY");
            g.Put("README.md", "readme");
        }
        // What an install leaves, in either layout. `at` maps "Mods/..." and the rest to the real place.
        static void OurMods(FakeGame g, bool tidy, string mods) {
            string e = tidy ? "Nioh3Engine/" : "";
            Action<string, string> put = (rel, text) => {
                if (mods != null && rel.StartsWith("Mods/")) {
                    string p = Path.Combine(mods, rel.Substring(5).Replace('/', Path.DirectorySeparatorChar));
                    Directory.CreateDirectory(Path.GetDirectoryName(p));
                    File.WriteAllText(p, text);
                } else g.Put(e + rel, text);
            };
            g.Put("Nioh3Engine.asi", "ENGINE");
            put("Nioh3Engine.ini", "[Paths]\r\n" + (mods == null ? "" : "ModsFolder=" + EngineLayout.EncodeModsFolder(ForgePath.ToGame(mods)) + "\r\n"));
            put("Common/Core.dll", "CORE");
            foreach (var m in ModCatalog.Shipped) {
                put(m.Dir + "/" + m.Dll, "DLL " + m.Name);
                put(m.Dir + "/manifest.ini", "[Mod]\r\nName=" + m.Name + "\r\n");
                put(m.Dir + "/" + m.Stem + ".log", "log");
            }
            put("Mods/Training/Nioh3Training_action_records.tsv", "shipped");
            put("Mods/Training/Nioh3Training.ini.default", "shipped");
            put("Mods/Tools/MenuUi/Selawik-OFL.txt", "licence");
            put("Mods/Saves/save_helpers/SaveSlots-after-exit.pyz", "helper");
            put("Mods/Outfits/overlay/overlay.txt", "N3OVERLAY\t1\nend\n");
            put("Mods/Outfits/overlay/package/root.rdb", "OVERLAY RDB");
            put("Performance/EngineFix/Nioh3EngineFix_pj/pj.bin", "cache");
            foreach (string f in new[] { "Nioh3ModForge.exe", "Nioh3Updater.exe", "Nioh3 Mod Website.url", "Restore Vanilla Game.cmd", "put-mod-back.sh", "SaveSlots-after-exit.pyz",
                "Nioh3-Mod-Forge-Linux.tar.gz", "Nioh3Engine.log", "shrine-activity.log", "shrine-mod-version.txt", "Nioh3CrashReports/a.txt", "nioh3-update-backups/x/journal.json", "Nioh3ModForge/linux/shrine.sh" }) put(f, "ours " + f);
            Directory.CreateDirectory(g.At(e + "Nioh3ModForge/empty"));  // an install that could not unpack leaves such folders
            Directory.CreateDirectory(g.At(e + "Performance/Diagnostics/Nioh3Diagnostics_dumps"));
        }
        static readonly string[] PersonalFiles = { "Mods/Tools/Menu/Nioh3Menu.ini", "Mods/Training/Nioh3Training.ini", "Mods/Training/Nioh3Training_learned.ini", "Mods/Training/marks/m.jpg", "Mods/ComboTrials/trials/Sword 1.txt", "Mods/BossRush/Nioh3BossRush_records.tsv",
            "Performance/EngineFix/Nioh3EngineFix.ini", "shrine-skins/kimono/skin.json", "shrine-names.json", "shrine-profiles/a.json", "Nioh3Outfits.state" };

        static FakeSystem Use(string temp, string name) {
            var sys = new FakeSystem(Path.Combine(temp, name + "-side"));
            Uninstall.Sys = sys;
            ActivityLog.Stopped = false;
            return sys;
        }
        static UninstallResult Remove(FakeGame g, UninstallChoice choice) { return Uninstall.Run(Uninstall.Plan(g.Dir, choice), false); }
        static bool Gone(FakeGame g) { return !Directory.GetDirectories(g.Dir, Uninstall.RemovedPrefix + "*").Any() && !File.Exists(g.At(".nioh3-mod-install.lock")); }

        static void UninstallTests(string temp) {
            var over = LiveBridge.GameRunningOverride;
            var sys = Uninstall.Sys;
            try {
                LiveBridge.GameRunningOverride = () => false;
                UninstallLayouts(temp);
                UninstallLoader(temp);
                UninstallOriginals(temp);
                UninstallForeignLayer(temp);
                UninstallTrouble(temp);
                UninstallPageTests(temp);
                UninstallNames();
                UninstallHelpers(temp);
            } finally {
                LiveBridge.GameRunningOverride = over;
                Uninstall.Sys = sys;
                ActivityLog.Stopped = false;
            }
        }

        static void UninstallLayouts(string temp) {
            foreach (string kind in new[] { "classic", "tidy", "tidy with the mods elsewhere" }) {
                string id = "uninstall-" + kind.Replace(' ', '-');
                var g = PlainGame(temp, id);
                var fake = Use(temp, id);
                OtherMods(g);
                var before = Snapshot(g.Dir);
                string mods = kind.EndsWith("elsewhere") ? Path.Combine(temp, id + "-mods", "Mods") : null;
                OurMods(g, kind != "classic", mods);
                Check(EngineLayout.Of(g.Dir).Tidy == (kind != "classic") && (mods == null || EngineLayout.Of(g.Dir).Mods == mods), kind + ": the made-up install is recognised");
                var full = Snapshot(g.Dir);
                var plan = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
                CheckSame(full, Snapshot(g.Dir), kind + ": making the list changes nothing");
                Check(plan.Blocked == null && plan.Files.Any(f => f.Name == "cancel.asi" && f.Fate == UninstallFate.Stays) && plan.Files.Any(f => f.Name == "Mods/Training/Nioh3Training.dll" && f.Fate == UninstallFate.GoesAway), kind + ": the list says what goes and what stays " + plan.Blocked);
                var res = Uninstall.Run(plan, false);
                Check(res.Done && res.Folders.Count == 0, kind + ": uninstalled: " + res.Text);
                CheckSame(before, Snapshot(g.Dir), kind + ": the folder is the same as before the install");
                Check(mods == null || !Directory.Exists(mods), kind + ": no Mods folder is left");
                Check(Directory.GetDirectories(fake.Bin).Length == (mods == null ? 1 : 2) && Directory.GetFiles(fake.Bin, "*", SearchOption.AllDirectories).Count(f => Path.GetFileName(f) == "Nioh3Training.dll") == 1, kind + ": the removed files are in the bin");
                var again = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
                ActivityLog.Stopped = false;
                Check(again.Nothing && Uninstall.Run(again, false).Done, kind + ": a second time does nothing");
                CheckSame(before, Snapshot(g.Dir), kind + ": and changes nothing");

                // Keep my settings; another author's mod for our loader and a file of somebody else are in our folders.
                id += "-keep";
                g = PlainGame(temp, id);
                fake = Use(temp, id);
                mods = mods == null ? null : Path.Combine(temp, id + "-mods", "Mods");
                OurMods(g, kind != "classic", mods);
                foreach (string f in PersonalFiles.Concat(new[] { "Mods/CoolMod/manifest.ini", "Mods/CoolMod/Cool.dll", "Mods/Training/theirs.txt" })) {
                    string p = EngineLayout.At(g.Dir, f);
                    Directory.CreateDirectory(Path.GetDirectoryName(p));
                    File.WriteAllText(p, "mine " + f);
                }
                Directory.CreateDirectory(Path.Combine(fake.StateFolder, "snapshots"));
                File.WriteAllText(Path.Combine(fake.StateFolder, "snapshots", "save.zip"), "SAVES");
                File.WriteAllText(Path.Combine(fake.StateFolder, "forge-prefs.json"), "{}");
                string iniFile = EngineLayout.Of(g.Dir).Engine + Path.DirectorySeparatorChar + "Nioh3Engine.ini";
                var wanted = PersonalFiles.Concat(new[] { "Mods/CoolMod/manifest.ini", "Mods/CoolMod/Cool.dll", "Mods/Training/theirs.txt" }).Select(f => EngineLayout.At(g.Dir, f)).Concat(new[] { iniFile }).ToList();
                res = Remove(g, UninstallChoice.KeepSettings);
                var left = Directory.GetFiles(g.Dir, "*", SearchOption.AllDirectories).Concat(mods == null ? new string[0] : Directory.GetFiles(mods, "*", SearchOption.AllDirectories))
                    .Where(f => !Regex.IsMatch(f.Substring(g.Dir.Length < f.Length ? g.Dir.Length : 0), @"^.(?:Nioh3\.exe|package.|archive.|shader_dx12.)")).OrderBy(f => f, StringComparer.Ordinal).ToList();
                CheckSame(wanted.OrderBy(f => f, StringComparer.Ordinal).ToList(), left, kind + ": only the settings and other people's files stay");
                Check(res.Done && File.Exists(Path.Combine(fake.StateFolder, "forge-prefs.json")), kind + ": Mod Forge's own settings stay too");

                ActivityLog.Stopped = false;
                g.Put("Nioh3Engine.asi", "ENGINE");
                string cool = EngineLayout.At(g.Dir, "Mods/CoolMod/Cool.dll");
                res = Remove(g, UninstallChoice.Everything);
                Check(res.Done && File.Exists(cool) && !Directory.Exists(g.At("shrine-skins")) && !Directory.Exists(g.At("Nioh3Engine/shrine-skins")), kind + ": everything of ours goes, not the other author's mod");
                Check(File.Exists(Path.Combine(fake.StateFolder, "snapshots", "save.zip")) && !File.Exists(Path.Combine(fake.StateFolder, "forge-prefs.json")), kind + ": the save backups stay");
            }
        }

        // A receipt as install_mod.py writes it. before null: the file was not there.
        static string PutReceipt(FakeSystem sys, FakeGame g, string stamp, string before, string after, string more) {
            string dir = Path.Combine(sys.Backups, stamp);
            Directory.CreateDirectory(Path.Combine(dir, "mods-before"));
            var js = new System.Web.Script.Serialization.JavaScriptSerializer();
            File.WriteAllText(Path.Combine(dir, "receipt.json"), "{\"status\":\"installed\",\"created_utc\":\"" + stamp + "\",\"game\":" + js.Serialize(g.Dir)
                + ",\"ops\":[{\"path\":\"dinput8.dll\",\"before\":" + (before == null ? "null" : "\"" + before.ToLowerInvariant() + "\"") + ",\"after\":\"" + after.ToLowerInvariant() + "\"}]" + more + "}");
            return dir;
        }

        static void UninstallLoader(string temp) {
            const string loader = "MZ Ultimate-ASI-Loader ours";
            Func<string, FakeGame> game = name => { var x = PlainGame(temp, name); OurMods(x, true, null); return x; };
            var sys = Use(temp, "loader-foreign");
            var g = game("loader-foreign");
            g.Put("dinput8.dll", "MZ Ultimate-ASI-Loader of another mod manager");
            Check(Remove(g, UninstallChoice.Everything).Done && g.Get("dinput8.dll").EndsWith("manager"), "a loader that did not come from us stays");

            sys = Use(temp, "loader-ours");
            g = game("loader-ours");
            g.Put("dinput8.dll", loader);
            PutReceipt(sys, g, "20260101", null, ShaText(loader), "");
            Check(Remove(g, UninstallChoice.Everything).Done && !File.Exists(g.At("dinput8.dll")), "our loader goes");

            sys = Use(temp, "loader-needed");
            g = game("loader-needed");
            g.Put("dinput8.dll", loader);
            g.Put("cancel.asi", "CANCEL MOD");
            PutReceipt(sys, g, "20260101", null, ShaText(loader), "");
            var plan = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
            Check(plan.Files.Any(f => f.Name == "dinput8.dll" && f.Fate == UninstallFate.Stays && f.Why.Contains("cancel.asi")) && Uninstall.Run(plan, false).Done && g.Get("dinput8.dll") == loader, "our loader stays while another mod needs it");

            sys = Use(temp, "loader-proxy");
            g = PlainGame(temp, "loader-proxy");
            g.Put("dinput8.dll", "CANCEL-MOD PROXY");
            g.Put("winmm.dll", "MZ Ultimate-ASI-Loader second");
            var before = Snapshot(g.Dir);
            OurMods(g, true, null);
            File.Move(g.At("dinput8.dll"), g.At("cancel.asi"));
            File.Move(g.At("winmm.dll"), g.At("winmm.dll.shrine-off"));
            g.Put("dinput8.dll", loader);
            PutReceipt(sys, g, "20260101", ShaText("CANCEL-MOD PROXY"), ShaText(loader), ",\"preserved_proxy\":{\"name\":\"cancel.asi\",\"sha256\":\"" + ShaText("CANCEL-MOD PROXY").ToLowerInvariant() + "\"},\"parked_loaders\":[\"winmm.dll\"]");
            var res = Remove(g, UninstallChoice.Everything);
            Check(res.Done, "loaders that were renamed: " + res.Text);
            CheckSame(before, Snapshot(g.Dir), "loaders that were renamed by the install get their names back");

            sys = Use(temp, "loader-replaced");
            g = PlainGame(temp, "loader-replaced");
            g.Put("dinput8.dll", "MZ Ultimate-ASI-Loader older");
            before = Snapshot(g.Dir);
            OurMods(g, false, null);
            string dir = PutReceipt(sys, g, "20260101", ShaText("MZ Ultimate-ASI-Loader older"), ShaText(loader), "");
            File.Move(g.At("dinput8.dll"), Path.Combine(dir, "mods-before", "dinput8.dll"));
            g.Put("dinput8.dll", loader);
            Check(Remove(g, UninstallChoice.Everything).Done && File.Exists(Path.Combine(dir, "mods-before", "dinput8.dll")), "a loader that the install replaced: done, and its backup is still there");
            CheckSame(before, Snapshot(g.Dir), "a loader that the install replaced comes back");

            // Vanilla mode, and the scripts that switch the mod off.
            foreach (string off in new[] { ".shrine-vanilla-off", ".mod-off" }) {
                sys = Use(temp, "vanilla" + off);
                g = PlainGame(temp, "vanilla" + off);
                g.Put("dinput8.dll", "OTHER LOADER");
                g.Put("version.dll", "OTHER VERSION");
                before = Snapshot(g.Dir);
                OurMods(g, true, null);
                foreach (string n in new[] { "Nioh3Engine.asi", "dinput8.dll" }) File.Move(g.At(n), g.At(n + off));
                if (off != ".mod-off") { File.Move(g.At("version.dll"), g.At("version.dll" + off)); g.Put("Nioh3Engine/shrine-vanilla.json", "{}"); }
                Check(Remove(g, UninstallChoice.Everything).Done, "switched off with " + off + ": uninstalled");
                CheckSame(before, Snapshot(g.Dir), "switched off with " + off + ": the other loader has its name back");
            }
        }

        // The old outfit bake, body masks and shader files on top of the plain game.
        static void Bake(FakeGame g) {
            string rdb = g.Get("package/root.rdb"), rdx = g.Get("package/root.rdx");
            g.Put("package/root.rdb.shrine-orig", rdb);
            g.Put("package/root.rdx.shrine-orig", rdx);
            byte[] orig = File.ReadAllBytes(g.At("package/root.rdx"));
            File.WriteAllBytes(g.At("package/root.rdx"), orig.Concat(new byte[] { 9, 0, 0xFF, 0xFF, 0x22, 0x22, 0x22, 0x22 }).ToArray());
            g.Put("package/root.rdb", "BAKED RDB");
            g.Put("package/0x22222222.fdata", "OUTFIT");
            g.Put("package/shrine-rdb-state.json", "{\"schema\":1,\"origRdbSha256\":\"" + ShaText(rdb) + "\",\"origRdxSha256\":\"" + ShaText(rdx) + "\",\"patchedRdbSha256\":\"" + ShaText("BAKED RDB")
                + "\",\"patchedRdxSha256\":\"" + Uninstall.Hash(g.At("package/root.rdx")) + "\",\"managedFdatas\":[\"0x22222222.fdata\",\"..\\\\..\\\\evil.fdata\"],\"lookPlan\":1}");
            byte[] a, o, i;
            Lfm.BuildLayer(BodyPartMasks.TablePath, new byte[64], out a, out o, out i);
            File.WriteAllBytes(g.At("archive/archive_31.bin"), a);
            File.WriteAllBytes(g.At("archive/lfm_order_31.bin"), o);
            File.WriteAllBytes(g.At("archive/load_inf_31.bin"), i);
            g.Put("archive/shrine-bodymask.fp", "x");
            g.Put("archive/shrine-bodymask.json", "{\"archiveSha256\":\"" + Uninstall.Hash(g.At("archive/archive_31.bin")) + "\",\"orderSha256\":\"" + Uninstall.Hash(g.At("archive/lfm_order_31.bin")) + "\",\"infSha256\":\"" + Uninstall.Hash(g.At("archive/load_inf_31.bin")) + "\"}");
        }
        static void SwapShader(FakeGame g, string store) {
            g.Put(store + "/original/0x0104840c.file", "GAME SHADER");
            g.Put(store + "/shaders.txt", "# table\n0x0104840c.file " + ShaText("GAME SHADER").ToLowerInvariant() + " " + ShaText("FAST SHADER").ToLowerInvariant() + "\n");
            g.Put("shader_dx12/0x0104840c.file", "FAST SHADER");
        }

        static void UninstallOriginals(string temp) {
            foreach (bool tidy in new[] { false, true }) foreach (var choice in new[] { UninstallChoice.KeepSettings, UninstallChoice.Everything }) {
                string id = "baked-" + tidy + "-" + choice;
                Use(temp, id);
                var g = PlainGame(temp, id);
                var before = Snapshot(g.Dir);
                OurMods(g, tidy, null);
                Bake(g);
                SwapShader(g, tidy ? "Nioh3Engine/Nioh3Mod_shader_dx12" : "Nioh3Mod_shader_dx12");
                var plan = Uninstall.Plan(g.Dir, choice);
                var res = Uninstall.Run(plan, false);
                Check(plan.Count(UninstallFate.GivenBack) == 3 && res.Done, id + ": " + res.Text);
                if (choice == UninstallChoice.KeepSettings) foreach (string p in new[] { "Nioh3Engine.ini", "Nioh3Engine/Nioh3Engine.ini" }) { File.Delete(g.At(p)); if (tidy && !Directory.EnumerateFileSystemEntries(g.At("Nioh3Engine")).Any()) { Directory.Delete(g.At("Nioh3Engine")); break; } if (!tidy) break; }
                CheckSame(before, Snapshot(g.Dir), id + ": the original game files are back, and nothing of ours is left in package, archive and shader_dx12");
            }

            Action<string, Action<FakeGame>, bool, string> stopped = (name, change, doubt, text) => {
                Use(temp, "stop-" + name);
                var g = PlainGame(temp, "stop-" + name);
                OurMods(g, false, null);
                Bake(g);
                SwapShader(g, "Nioh3Mod_shader_dx12");
                change(g);
                var before = Snapshot(g.Dir);
                var plan = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
                Check(plan.Blocked != null && plan.Blocked.Contains("Verify integrity of game files") && plan.CanConfirmSteam == doubt && !Uninstall.Run(plan, false).Done, text);
                CheckSame(before, Snapshot(g.Dir), text + ": nothing is touched");
                if (doubt) {
                    var sure = Uninstall.Plan(g.Dir, UninstallChoice.Everything, true);
                    Check(sure.Blocked == null && Uninstall.Run(sure, false).Done && !File.Exists(g.At("Nioh3Engine.asi")), text + ": the player's word that Steam checked the files is enough");
                }
            };
            stopped("no-backup", g => File.Delete(g.At("package/root.rdb.shrine-orig")), false, "a missing original stops the uninstall");
            stopped("wrong-backup", g => g.Put("package/root.rdb.shrine-orig", "CHANGED"), false, "a changed original stops the uninstall");
            stopped("late-backup", g => {
                File.Copy(g.At("package/root.rdx"), g.At("package/root.rdx.shrine-orig"), true);  // copied after the bake, and written down as the original
                string s = g.Get("package/shrine-rdb-state.json");
                g.Put("package/shrine-rdb-state.json", Regex.Replace(s, "\"origRdxSha256\":\"[^\"]*\"", "\"origRdxSha256\":\"" + Uninstall.Hash(g.At("package/root.rdx")) + "\""));
            }, false, "an original that was copied after the bake is not trusted");
            stopped("half-update", g => g.Put("package/root.rdb", "NEW GAME RDB"), false, "one new and one baked file do not fit together");
            stopped("edited-bake", g => File.WriteAllBytes(g.At("package/root.rdx"), File.ReadAllBytes(g.At("package/root.rdx")).Concat(new byte[] { 10, 0, 0xFF, 0xFF, 0x33, 0x33, 0x33, 0x33 }).ToArray()), false, "a baked file that another tool changed stops the uninstall");
            stopped("no-shader", g => File.Delete(g.At("Nioh3Mod_shader_dx12/original/0x0104840c.file")), false, "a missing original shader stops the uninstall");
            stopped("no-notes", g => File.Delete(g.At("package/shrine-rdb-state.json")), true, "lost notes about the originals");

            // Steam put new files there: they are the game's own, and the old originals only go away.
            Use(temp, "steam-updated");
            var u = PlainGame(temp, "steam-updated");
            OurMods(u, true, null);
            Bake(u);
            SwapShader(u, "Nioh3Engine/Nioh3Mod_shader_dx12");
            u.Put("package/root.rdb", "NEW GAME RDB");
            u.Put("package/root.rdx", "NEW GAME RDX");
            u.Put("shader_dx12/0x0104840c.file", "NEW SHADER");
            var r = Remove(u, UninstallChoice.Everything);
            Check(r.Done && u.Get("package/root.rdb") == "NEW GAME RDB" && u.Get("package/root.rdx") == "NEW GAME RDX" && u.Get("shader_dx12/0x0104840c.file") == "NEW SHADER"
                && Directory.GetFiles(u.At("package")).Length == 3 && Directory.GetFiles(u.At("archive")).Length == 1, "after a game update the new game files stay: " + r.Text);
        }

        static void UninstallForeignLayer(string temp) {
            Use(temp, "foreign-layer");
            var g = PlainGame(temp, "foreign-layer");
            OurMods(g, true, null);
            g.Put("archive/lfm_order_31.bin", "ANOTHER TOOL");
            var plan = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
            Check(plan.Files.Any(f => f.Name == "archive/lfm_order_31.bin" && f.Fate == UninstallFate.Stays) && Uninstall.Run(plan, false).Done && g.Get("archive/lfm_order_31.bin") == "ANOTHER TOOL", "an archive layer of another tool stays and is listed");
        }

        static void UninstallTrouble(string temp) {
            var sys = Use(temp, "trouble");
            var g = PlainGame(temp, "trouble");
            var plain = Snapshot(g.Dir);
            OurMods(g, true, null);
            Bake(g);
            SwapShader(g, "Nioh3Engine/Nioh3Mod_shader_dx12");
            var full = Snapshot(g.Dir);
            var plan = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
            int steps = plan.Ops.Count;

            LiveBridge.GameRunningOverride = () => true;
            var running = Uninstall.Plan(g.Dir, UninstallChoice.Everything);
            Check(running.Blocked == "Close Nioh 3 first." && !Uninstall.Run(running, false).Done, "not while the game runs");
            int asked = 0;
            LiveBridge.GameRunningOverride = () => ++asked > 2;
            Check(!Uninstall.Run(plan, false).Done, "the game is started during the uninstall");
            LiveBridge.GameRunningOverride = () => false;
            CheckSame(full, Snapshot(g.Dir), "the game is started during the uninstall: everything is put back");

            if (ForgePath.Windows) {  // Linux lets a file in use be moved
                using (new FileStream(g.At("Nioh3Engine/Mods/Training/Nioh3Training.dll"), FileMode.Open, FileAccess.Read, FileShare.Read)) {
                    var res = Uninstall.Run(plan, false);
                    Check(!res.Done && res.Text.Contains("Nioh3Training.dll") && res.Text.Contains("Everything is back") && res.Folders.Count == 0, "a locked file: " + res.Text.Replace("\n", " "));
                }
                CheckSame(full, Snapshot(g.Dir), "a locked file: everything is put back");
            }

            int bad = 0;
            foreach (int cut in new[] { 1, 2, 3, 4, 7, steps / 2, steps - 1, steps }) {
                sys.CutAfter = cut;
                try { Uninstall.Run(plan, false); bad++; } catch (UninstallCut) { }
                sys.CutAfter = -1;
                if (!Uninstall.Plan(g.Dir, UninstallChoice.Everything).Blocked.Contains("cut off")) bad++;
                string text = Uninstall.Recover(g.Dir), diff = Differences(full, Snapshot(g.Dir));
                if (text == null || diff.Length > 0 || Uninstall.Recover(g.Dir) != null) { bad++; Note("  cut after " + cut + ": " + text + " " + diff); }
            }
            Check(bad == 0, "a power cut at any point: the next start puts everything back");

            Directory.CreateDirectory(g.At("Nioh3Engine/Mods/Empty"));
            g.Put(".nioh3-mod-install.lock", "C:/another/receipt.json");
            Check(Uninstall.Plan(g.Dir, UninstallChoice.Everything).Blocked.StartsWith("An install is running"), "not while an install runs");
            Check(Uninstall.Recover(g.Dir) == null && File.Exists(g.At(".nioh3-mod-install.lock")), "another program's lock is left alone");
            File.Delete(g.At(".nioh3-mod-install.lock"));
            g.Put("Nioh3Engine/Mods/Training/Nioh3Training.dat", "new");
            Check(Uninstall.Run(plan, false).Text.StartsWith("The game folder changed"), "a folder that changed since the list was shown is shown again");
            File.Delete(g.At("Nioh3Engine/Mods/Training/Nioh3Training.dat"));
            Directory.Delete(g.At("Nioh3Engine/Mods/Empty"));

            // No Recycle Bin, Mod Forge itself is running, shortcuts and Proton's registry.
            sys.BinWorks = false;
            sys.Exe = g.At("Nioh3Engine/Nioh3ModForge.exe");
            sys.Loaded.Add(sys.Exe);
            string unpacked = Path.Combine(sys.Side, ".net", "Nioh3ModForge");
            sys.Libraries.Add(unpacked);
            string lnk = Path.Combine(sys.Side, "Programs", "Nioh 3 Mod Forge.lnk");
            Directory.CreateDirectory(Path.GetDirectoryName(lnk));
            File.WriteAllText(lnk, "link");
            sys.Links.Add(lnk);
            sys.Registry = Path.Combine(sys.Side, "user.reg");
            string old = "WINE\n[Software\\\\Wine\\\\DllOverrides] 1\n#time=1\n\"xaudio\"=\"native\"\n[Other]\n";
            File.WriteAllText(sys.Registry + ".nioh3-setup.bak", old);
            File.WriteAllText(sys.Registry, old.Replace("#time=1\n", "#time=1\n\"dinput8\"=\"native,builtin\"\n") + "later=1\n");
            var end = Uninstall.Run(Uninstall.Plan(g.Dir, UninstallChoice.Everything), false);
            Check(end.Done && end.CloseNow && end.Folders.Count == 1 && end.Text.Contains(end.Folders[0]) && File.Exists(Path.Combine(end.Folders[0], "Nioh3Engine.asi")), "no Recycle Bin: the files stay in a dated folder: " + end.Text.Replace("\n", " "));
            Check(sys.Later != null && sys.Later.Count == 2 && sys.Later[1] == unpacked && sys.LaterEmpty.Contains(Path.GetDirectoryName(unpacked)) && Directory.GetFiles(sys.Later[0], "*", SearchOption.AllDirectories).Select(f => Path.GetFileName(f)).SequenceEqual(new[] { "Nioh3ModForge.exe" }), "Mod Forge itself and what .NET unpacked for it are left for after it closed");
            Check(!File.Exists(lnk) && File.ReadAllText(sys.Registry) == old + "later=1\n" && !File.Exists(sys.Registry + ".nioh3-setup.bak"), "the shortcut is gone, and Proton's dinput8 line too");
            Directory.Delete(end.Folders[0], true);
            Directory.Delete(sys.Later[0], true);
            CheckSame(plain, Snapshot(g.Dir), "without those two folders the game folder is as before");
            ActivityLog.Record(g.Dir, "TEST", "x");
            CheckSame(plain, Snapshot(g.Dir), "Mod Forge writes no log into it any more");

            // The numbers it says are those of the files that are there: with a Recycle Bin, and while the program itself runs from the folder.
            foreach (bool open in new[] { false, true }) {
                string id = "said-" + open;
                var c = PlainGame(temp, id);
                sys = Use(temp, id);
                OurMods(c, true, null);
                if (open) { sys.Exe = c.At("Nioh3Engine/Nioh3ModForge.exe"); if (!File.Exists(sys.Exe)) File.WriteAllText(sys.Exe, "MZ"); sys.Loaded.Add(sys.Exe); }
                var said = Remove(c, UninstallChoice.Everything);
                var own = new[] { Uninstall.JournalFile, Uninstall.NoteFile };
                int there = Directory.GetFiles(sys.Bin, "*", SearchOption.AllDirectories).Count(p => !own.Contains(Path.GetFileName(p)));
                Check(there > 1 && said.Text.StartsWith("The mods are removed: " + there + " files in the "), "it says how many files are in the Recycle Bin (" + there + "): " + said.Text.Replace("\n", " "));
                Check(said.Text.Contains("Its own program file is deleted then.") == open && (sys.Later != null) == open, "and that Mod Forge itself is not among them, when it is open");
            }

            // Links are never followed.
            var l = PlainGame(temp, "links");
            Use(temp, "links");
            OurMods(l, true, null);
            string outside = Path.Combine(temp, "links-outside");
            Directory.CreateDirectory(outside);
            File.WriteAllText(Path.Combine(outside, "Nioh3Training.log"), "not ours");
            if (MakeFolderLink(l.At("Nioh3Engine/Mods/Training/Nioh3Training_link"), outside)) {
                var done = Remove(l, UninstallChoice.Everything);
                Check(done.Done && File.Exists(Path.Combine(outside, "Nioh3Training.log")) && Directory.Exists(l.At("Nioh3Engine/Mods/Training/Nioh3Training_link")), "a link in our folder stays, and what is behind it");
                Directory.Delete(l.At("Nioh3Engine/Mods/Training/Nioh3Training_link"));
            } else Note("NOTE no folder link could be made here");

            // The Mods folder is on a drive that is not there.
            var m = PlainGame(temp, "no-drive");
            Use(temp, "no-drive");
            OurMods(m, true, null);
            m.Put("Nioh3Engine/Nioh3Engine.ini", "[Paths]\r\nModsFolder=" + EngineLayout.EncodeModsFolder(ForgePath.ToGame(Path.Combine(temp, "not-there", "Mods"))) + "\r\n");
            Check((Uninstall.Plan(m.Dir, UninstallChoice.Everything).Blocked ?? "").Contains("Connect that drive"), "a Mods folder that is not there has to be connected first");
        }

        static bool MakeFolderLink(string at, string to) {
            var info = ForgePath.Windows ? new System.Diagnostics.ProcessStartInfo("cmd.exe", "/c mklink /J \"" + at + "\" \"" + to + "\"") : new System.Diagnostics.ProcessStartInfo("/bin/ln", "-s \"" + to + "\" \"" + at + "\"");
            info.UseShellExecute = false;
            info.CreateNoWindow = true;
            info.RedirectStandardOutput = true;
            using (var p = System.Diagnostics.Process.Start(info)) { p.StandardOutput.ReadToEnd(); p.WaitForExit(); }
            return Directory.Exists(at);
        }

        static void UninstallPageTests(string temp) {
            var sys = Use(temp, "uninstall-page");
            var g = PlainGame(temp, "uninstall-page");
            var plain = Snapshot(g.Dir);
            OurMods(g, true, null);
            g.Put("Nioh3Engine/shrine-names.json", "{broken");
            var host = new FakeHost { Answer = new ForgeAnswer { Yes = false } };
            var session = new ForgeSession(Path.Combine(temp, "uninstall-page-state", "folder.txt"));  // never opened: the mods may be broken
            var page = new UninstallPage(session, host, g.Dir) { Worker = work => work() };
            int closed = 0;
            page.CloseWanted += () => closed++;
            Check(!page.CanUninstall && page.Choice == UninstallChoice.KeepSettings, "the uninstall page starts with keeping the settings");
            page.Refresh();
            Check(page.CanUninstall && page.BusyText == null && page.Groups.Count == 2 && page.Groups[0].Fate == UninstallFate.GoesAway && page.Groups[1].Rows.Any(r => r.Name == "Settings and records"), "the uninstall page works without an open session");
            int away = page.Plan.Count(UninstallFate.GoesAway);
            page.Options[1].Pick();
            Check(page.Choice == UninstallChoice.Everything && page.Plan.Count(UninstallFate.GoesAway) > away && page.Groups.Count == 1, "the other choice shows more files that go");
            var full = Snapshot(g.Dir);
            page.Start();
            Check(host.Asked != null && host.Asked.Tone == Tone.Danger && host.Asked.Text.Contains(page.Plan.Count(UninstallFate.GoesAway).ToString("N0", System.Globalization.CultureInfo.InvariantCulture)), "it asks first, with the number of files");
            CheckSame(full, Snapshot(g.Dir), "a No changes nothing");
            host.Answer = new ForgeAnswer { Yes = true, Option = true };
            page.Start();
            string kept = Directory.GetDirectories(g.Dir, Uninstall.RemovedPrefix + "*").FirstOrDefault();
            Check(page.DoneText != null && !page.CanUninstall && kept != null && !Directory.Exists(sys.Bin), "the player can keep the removed files in a folder: " + (page.DoneText ?? page.NoticeText ?? "").Replace("\n", " "));
            page.Close();
            Check(closed == 1, "the page asks the window to close Mod Forge");
            if (kept != null) Directory.Delete(kept, true);
            CheckSame(plain, Snapshot(g.Dir), "the uninstall page leaves the plain game");
        }

        // Every file the installer can put there is known, and none of the shipped tables counts as the player's.
        static void UninstallNames() {
            string file = FindRepoFile("release/install_mod.py");
            if (file == null) { Note("NOTE release/install_mod.py is not here: the shipped names were not compared"); return; }
            string text = File.ReadAllText(file);
            string data = text.Substring(text.IndexOf("MODULE_DATA = {", StringComparison.Ordinal));
            data = data.Substring(0, data.IndexOf("\n}", StringComparison.Ordinal));
            string roots = text.Substring(text.IndexOf("ROOT_FILES = (", StringComparison.Ordinal));
            roots = roots.Substring(0, roots.IndexOf(")", StringComparison.Ordinal));
            var unknown = new List<string>();
            foreach (Match m in Regex.Matches(data, "\"([^\"]+\\.[A-Za-z]+)\"")) {
                string n = m.Groups[1].Value;
                if (!UninstallScan.KnownPart(n.Split('/')[0]) || n.EndsWith(".tsv") && UninstallScan.KindOf(n) != UninstallScan.Programs) unknown.Add(n);
            }
            foreach (Match m in Regex.Matches(roots, "\"([^\"]+)\"")) if (!UninstallScan.KnownTop(m.Groups[1].Value)) unknown.Add(m.Groups[1].Value);
            foreach (Match m in Regex.Matches(text, "\\(\"\\w+\", \"((?:Mods|Performance)/[^\"]+)/[^/\"]+\\.dll\"\\)")) if (!UninstallScan.KnownFolder(m.Groups[1].Value)) unknown.Add(m.Groups[1].Value);
            Check(unknown.Count == 0, "the uninstaller knows every file the installer ships" + (unknown.Count == 0 ? "" : ": " + string.Join(", ", unknown.ToArray())));
        }

        static void UninstallHelpers(string temp) {
            Check(LinuxTrash.MountOf("/run/media/a b/Steam/Nioh3", new[] { "x / ext4", "y /run/media/a\\040b btrfs", "z /run/media/a\\040bc btrfs" }) == "/run/media/a b", "the disk a folder is on");
            string dir = Path.Combine(temp, "trash-me", "Nioh3 mods removed 1"), trash = Path.Combine(temp, "Trash");
            Directory.CreateDirectory(dir);
            File.WriteAllText(Path.Combine(dir, "a"), "a");
            Check(LinuxTrash.Into(trash, dir, "/games/a b/Nioh3 mods removed 1") && File.Exists(Path.Combine(trash, "files", "Nioh3 mods removed 1", "a"))
                && File.ReadAllText(Path.Combine(trash, "info", "Nioh3 mods removed 1.trashinfo")).StartsWith("[Trash Info]\nPath=/games/a%20b/Nioh3%20mods%20removed%201\nDeletionDate="), "the Linux trash keeps where the folder was");
            Check(UninstallSystem.DesktopIsOurs("[Desktop Entry]\nExec=sh \"" + ForgePath.Slash(temp) + "Nioh3Engine/x.sh\"\n", temp, null) && !UninstallSystem.DesktopIsOurs("Exec=sh \"/other/shrine.sh\"\n", temp, null), "a desktop entry of another folder stays");
            Check(UninstallSystem.IsOurTarget(Path.Combine(temp, "Nioh3Engine", "Nioh3ModForge.exe"), temp) && !UninstallSystem.IsOurTarget(Path.Combine(temp, "Nioh3.exe"), temp) && !UninstallSystem.IsOurTarget(null, temp), "only shortcuts to our programs in this folder are ours");

            // What .NET unpacks for a program that is one file: ~/.net or %TEMP%\.net, with the folders of other programs.
            string net = Path.Combine(temp, "a user", ".net"), sep = Path.PathSeparator.ToString(), slash = Path.DirectorySeparatorChar.ToString();
            string own = Path.Combine(net, "Nioh3ModForge-Linux"), update = own + ".new", theirs = Path.Combine(net, "OtherProgram"), renamed = Path.Combine(net, "forge");
            foreach (string d in new[] { Path.Combine(own, "BUILD1"), Path.Combine(own, "BUILD2"), Path.Combine(update, "BUILD2"), Path.Combine(theirs, "X"), Path.Combine(renamed, "BUILD2"), Path.Combine(renamed, "X") }) {
                Directory.CreateDirectory(d);
                File.WriteAllText(Path.Combine(d, "lib"), "x");
            }
            Func<string, string, string, string> unpacked = (searched, exe, chosen) => string.Join("|", UninstallSystem.UnpackedFor(searched, exe, chosen).Select(d => d.Substring(net.Length + 1).Replace('\\', '/')).ToArray());
            string game = Path.Combine(temp, "game", "Nioh3Engine", "Nioh3ModForge"), run = Path.Combine(game, "Nioh3ModForge-Linux"), here = Path.Combine(own, "BUILD2") + slash;
            Check(unpacked(here + sep + game + slash, run, null) == "Nioh3ModForge-Linux|Nioh3ModForge-Linux.new", "the folders .NET unpacked Mod Forge into, of every version and of an update: " + unpacked(here + sep + game + slash, run, null));
            Check(unpacked(Path.Combine(renamed, "BUILD2") + slash, Path.Combine(game, "forge"), null) == "forge/BUILD2", "under another name only the folder of this build");
            Check(unpacked(Path.Combine(theirs, "X") + slash, run, null) == "" && unpacked(net + slash, run, null) == "" && unpacked(game + slash, run, null) == "" && unpacked(null, run, null) == "" && unpacked(here, null, null) == "" && unpacked("Nioh3ModForge-Linux", run, null) == "",
                "never the folder of another program, or the one with all of them");
            string elsewhere = Path.Combine(temp, "chosen", "Nioh3ModForge");
            Directory.CreateDirectory(Path.Combine(elsewhere, "B"));
            Check(UninstallSystem.UnpackedFor(Path.Combine(elsewhere, "B"), Path.Combine(game, "Nioh3ModForge.exe"), Path.GetDirectoryName(elsewhere)).SequenceEqual(new[] { elsewhere })
                && UninstallSystem.UnpackedFor(Path.Combine(elsewhere, "B"), Path.Combine(game, "Nioh3ModForge.exe"), null).Count == 0, "also where the player told .NET to unpack, and without .exe in its name");

            // The real helper, on a program that ends at once: it deletes the folder with Mod Forge's files, and only an empty folder.
            string later = Path.Combine(temp, "it's later"), empty = Path.Combine(temp, "empty one"), notEmpty = Path.Combine(temp, "not empty");
            foreach (string d in new[] { later, empty, notEmpty }) Directory.CreateDirectory(d);
            File.WriteAllText(Path.Combine(later, "Nioh3ModForge.exe"), "x");
            File.WriteAllText(Path.Combine(notEmpty, "mine"), "x");
            var folders = new List<string> { later, own, update };
            var empties = new List<string> { empty, notEmpty, net };
            const int nobody = 2147483646;
            var info = ForgePath.Windows ? new System.Diagnostics.ProcessStartInfo("powershell.exe", "-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + UninstallSystem.WindowsScript(nobody, folders, empties) + "\"")
                : new System.Diagnostics.ProcessStartInfo("/bin/sh");
            info.UseShellExecute = false;
            info.CreateNoWindow = true;
#if NET
            if (!ForgePath.Windows) { info.ArgumentList.Add("-c"); info.ArgumentList.Add(UninstallSystem.LinuxScript(nobody, folders, empties)); }
#endif
            using (var p = System.Diagnostics.Process.Start(info)) p.WaitForExit(60000);
            Check(!Directory.Exists(later) && !Directory.Exists(empty) && File.Exists(Path.Combine(notEmpty, "mine")), "the helper cleans up after Mod Forge closed");
            Check(!Directory.Exists(own) && !Directory.Exists(update) && File.Exists(Path.Combine(theirs, "X", "lib")) && File.Exists(Path.Combine(renamed, "X", "lib")), "and leaves what .NET unpacked for other programs");
        }

        // For release/tests/test_uninstall.py: uninstalls a game folder that the real installer filled. `side` holds the backups and the bin.
        static int UninstallMadeUpGame(string root, string choice, string side) {
            if (File.Exists(Path.Combine(root, "steam_api64.dll"))) { Note("this looks like the real game"); return 2; }
            LiveBridge.GameRunningOverride = () => false;
            ForgePlatform.Places = new FakePlaces();  // no folder of this PC
            var sys = new FakeSystem(side);
            Uninstall.Sys = sys;
            var plan = Uninstall.Plan(root, choice == "keep" ? UninstallChoice.KeepSettings : UninstallChoice.Everything);
            foreach (var f in plan.Files.Where(f => f.Fate == UninstallFate.Stays)) Note("STAYS " + f.Name + " | " + f.Why);
            var res = Uninstall.Run(plan, false);
            Note((res.Done ? "DONE " : "NOT DONE ") + res.Text);
            return res.Done ? 0 : 1;
        }
    }
}
