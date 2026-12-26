using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    // Outfit mods, on made-up game folders: import, the overlay the game sees them through, the game's own files left alone, and the way back.
    static partial class Verify {
        static void OutfitOverlayTests(string temp) {
            var prevRun = LiveBridge.GameRunningOverride;
            LiveBridge.GameRunningOverride = () => false;
            try {
                Parts(temp, OutfitImportChecks, OutfitMaskChecks, OutfitReinstallChecks);
                OutfitPinChecks();
                Parts(temp, OutfitGroupChecks);
            } finally { LiveBridge.GameRunningOverride = prevRun; }
        }

        static void OutfitImportChecks(string temp) {
            // Native RDB & Loose-File Outfit / Skin Mod Engine (Yumia .yumiamod.json + .fdata AND nioh3modmanifest.json + loose .g1m/.g1t)
            string skinGame = Path.Combine(temp, "SkinGame");
            string skinPkg = Path.Combine(skinGame, "package");
            Directory.CreateDirectory(skinPkg);
            File.WriteAllBytes(Path.Combine(skinGame, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            byte[] origRdxBytes = BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) });
            byte[] origRdbBytes = BuildFakeRdb(new[] {
                Tuple.Create(0x8F33D76Du, 0x563BDEF1u, 20u, (ushort)0),
                Tuple.Create(0x5072E8D0u, 0x563BDEF1u, 20u, (ushort)0)
            });
            File.WriteAllBytes(Path.Combine(skinPkg, "root.rdx"), origRdxBytes);
            File.WriteAllBytes(Path.Combine(skinPkg, "root.rdb"), origRdbBytes);
            string origRdbHash = Hash(Path.Combine(skinPkg, "root.rdb"));
            string origRdxHash = Hash(Path.Combine(skinPkg, "root.rdx"));

            // 11a. Yumia RDB outfit mod zip (0x98989898.yumiamod.json + 0x98989898.fdata)
            byte[] yumiaFdata = BuildFakeFdata(0x8F33D76Du, 0x563BDEF1u, 20u, Encoding.ASCII.GetBytes("MODDED_DENIM_G1M"));
            string yumiaJson = "{\"fdata_hash\":2560137368,\"files\":[{\"filename\":\"0x8F33D76D.g1m\",\"name_hash\":2402539373,\"tkid_hash\":1446764273,\"entry_type\":20,\"string_size\":13,\"r_extradata\":\"" + Convert.ToBase64String(new byte[16]) + "\"}]}";
            string yumiaZip = Path.Combine(temp, "denim hot pants-106-1-01-1772904388.zip");
            WriteZip(yumiaZip,
                new[] { "0x98989898.yumiamod.json", "0x98989898.fdata" },
                new[] { Encoding.UTF8.GetBytes(yumiaJson), yumiaFdata });

            // 11b. Loose-file outfit mod zip (nioh3modmanifest.json + common/0x5072E8D0.g1m + BodyPartMask.ini)
            string aliceManifest = "{\"mod_manager_version\":\"1.0\",\"mod_name\":\"Alice SB X Nikke\",\"description\":\"Shinobi outfit\",\"common_files_dir\":\"common\"}";
            string aliceZip = Path.Combine(temp, "Alice SB X Nikke 198 1 2026-12-09T16-07Z Ug9If5tD6.zip");
            WriteZip(aliceZip,
                new[] { "nioh3modmanifest.json", "common/0x5072E8D0.g1m", "common/Alice-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes(aliceManifest), Encoding.ASCII.GetBytes("MODDED_ALICE_G1M"), Encoding.UTF8.GetBytes("[BodyPartMask]\r\nIndices=219\r\n") });

            // 11c. Second Yumia mod reusing the same fdata_hash 0x98989898 for another file (tests collision remap)
            string yumiaZip2 = Path.Combine(temp, "alternate-shorts-202-1-0-1772999999.zip");
            WriteZip(yumiaZip2,
                new[] { "0x98989898.yumiamod.json", "0x98989898.fdata" },
                new[] { Encoding.UTF8.GetBytes(yumiaJson.Replace("2402539373", "305419896").Replace("0x8F33D76D", "0x12345678")), BuildFakeFdata(0x12345678u, 0x563BDEF1u, 20u, Encoding.ASCII.GetBytes("OTHER_G1M")) });

            var slib = new Library(skinGame);
            Check(() => RdbSkins.IsYumiaInjectorTool("yumia_mod_insert_into_rdb (1).exe"),
                "Recognizes yumia_mod_insert_into_rdb.exe so UI can inform user it is not needed");
            Check(() => slib.LooksLikeSkinPack(yumiaZip) && slib.LooksLikeSkinPack(aliceZip),
                "Detects both Yumia RDB outfit zips and loose-file nioh3modmanifest outfit zips");

            var yRes = slib.ImportSkinPack(yumiaZip);
            var aRes = slib.ImportSkinPack(aliceZip);
            var yRes2 = slib.ImportSkinPack(yumiaZip2);
            var smods = slib.Read();
            Check(() => yRes.DisplayName == "Denim Hot Pants" && aRes.DisplayName == "Alice SB X Nikke"
                && smods.Count(m => m.IsSkin) == 3 && smods.All(m => !m.Enabled)
                && smods.Where(m => m.IsSkin).All(m => m.PackId == "pack:modded-outfits" && m.PackName == "Modded Outfits"),
                "Imports Yumia and loose outfit mods cleanly with polished display names, starting Off");

            var sCats = Arrangement.Read(skinGame, smods);
            var skinsGroup = sCats.FirstOrDefault(c => c.Name == Arrangement.DefaultSkins);
            Check(() => skinsGroup != null && skinsGroup.Mods.Count == 3,
                "Arrangement automatically places imported outfit/skin mods into the prebuilt Skins category");

            // Enable all 3 skins -> verifies RDB patching, colliding 0x98989898 auto-remap and BodyPartMask mirroring
            foreach (var sm in smods) slib.Toggle(sm);
            string ovPkg = OutfitOverlay.FileOf(skinGame, "package");
            Func<bool> gameClean = () => Hash(Path.Combine(skinPkg, "root.rdb")) == origRdbHash && Hash(Path.Combine(skinPkg, "root.rdx")) == origRdxHash && Directory.GetFiles(skinPkg).Length == 2;
            Check(() => gameClean() && Hash(Path.Combine(ovPkg, "root.rdb")) != origRdbHash
                && new FileInfo(Path.Combine(ovPkg, "root.rdx")).Length == origRdxBytes.Length + 24,
                "Enabling 3 skins leaves the game's package folder as it is; the overlay's root.rdx gets 3 non-colliding .fdata entries to root.rdx (remapping duplicate 0x98989898)");
            Check(() => Directory.GetFiles(ovPkg, "0x*.fdata").Length == 3 && !Directory.Exists(OutfitOverlay.FileOf(skinGame, "new"))
                && !Directory.Exists(Path.Combine(skinGame, "mods", "shrine-" + aRes.Slug))
                && RdbSkins.LastMaskSync != null && !RdbSkins.LastMaskSync.LayerActive
                && !File.Exists(Path.Combine(skinGame, "archive", "lfm_order_31.bin")),
                "Active skins deploy 3 unique .fdata files; BodyPartMask is native (no mods/ mirror, a mask with no rows writes nothing)");

            // Vanilla mode restores pristine vanilla root.rdb/rdx and RestoreMods re-applies enabled skins!
            var vEnter = VanillaLaunch.EnterVanillaMode(skinGame);
            Check(() => vEnter.IsVanilla
                && gameClean() && !Directory.Exists(OutfitOverlay.Dir(skinGame)),
                "VanillaLaunch.EnterVanillaMode: the game's files are the originals and the overlay is gone");
            var vRestore = VanillaLaunch.RestoreMods(skinGame);
            Check(() => !vRestore.IsVanilla && Directory.GetFiles(ovPkg, "0x*.fdata").Length == 3
                && Hash(Path.Combine(ovPkg, "root.rdb")) != origRdbHash && gameClean(),
                "VanillaLaunch.RestoreMods automatically re-applies enabled skins to the overlay");
            OutfitOverlayChecks(skinGame, slib, gameClean);

            // Turning all skins Off restores byte-identical vanilla root.rdb/rdx and cleans up package/ + mods/
            foreach (var sm in slib.Read()) slib.Toggle(sm);
            Check(() => gameClean() && !Directory.Exists(OutfitOverlay.Dir(skinGame))
                && !Directory.Exists(Path.Combine(skinGame, "mods", "shrine-" + aRes.Slug)),
                "Disabling all skins empties the overlay; the game's package folder never changed");

            // Deleting a skin removes its folder cleanly
            slib.Delete(slib.Read().First(m => m.Name == yRes2.ModName), false);
            Check(() => slib.Read().Count(m => m.IsSkin) == 2,
                "Library.Delete removes managed skin cleanly");
        }

        // Two outfits as a player downloads them. The second one hides and shows parts of the body under armor row 7.
        static List<string> OutfitZips(string dir) {
            Directory.CreateDirectory(dir);
            string plain = Path.Combine(dir, "plain.zip"), masked = Path.Combine(dir, "masked.zip");
            WriteZipDated(plain, new[] { "nioh3modmanifest.json", "common/0x5072E8D0.g1m" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Plain Outfit\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("PLAIN") }, new DateTime(2026, 12, 20, 12, 0, 0));
            WriteZipDated(masked, new[] { "nioh3modmanifest.json", "common/0x0BADF00D.g1m", "common/New-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Masked Outfit\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("MASKED"), Encoding.UTF8.GetBytes("[BodyPartMask]\nIndices=7\nShowRows=4,5\n") },
                new DateTime(2026, 12, 20, 12, 0, 0));
            return new List<string> { plain, masked };
        }
        // The game files those two are built on.
        static void OutfitGameFiles(FakeGame g) {
            Directory.CreateDirectory(g.At("package"));
            Directory.CreateDirectory(g.At("archive"));
            File.WriteAllBytes(g.At("package/root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(g.At("package/root.rdb"), BuildFakeRdb(new[] { Tuple.Create(0x5072E8D0u, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x0BADF00Du, 0x563BDEF1u, 20u, (ushort)0) }));
            var table = new byte[8 + 20 * 40];
            table[1] = 0x22; table[2] = 0x04; table[3] = 0x20; table[4] = 40;
            for (int i = 0; i < 40; i++) {
                BitConverter.GetBytes(0xA0000000u + (uint)i).CopyTo(table, 8 + 20 * i);
                BitConverter.GetBytes(0x3FF0u).CopyTo(table, 8 + 20 * i + 8);
            }
            WriteFakeLfm(g.At("archive"), 3, new[] { BodyPartMasks.TablePath }, new[] { table });
        }
        // A file LoaderVersion takes for an Ultimate ASI Loader of that version.
        static byte[] FakeLoader(int major) {
            return Encoding.ASCII.GetBytes("MZ IsUltimateASILoader ").Concat(new byte[] { 0xBD, 0x04, 0xEF, 0xFE, 0, 0, 1, 0, 1, 0, (byte)major, 0 }).Concat(new byte[8]).ToArray();
        }
        static string OutfitList(FakeGame g) { return File.Exists(OutfitOverlay.FileOf(g.Dir, OutfitOverlay.ListName)) ? File.ReadAllText(OutfitOverlay.FileOf(g.Dir, OutfitOverlay.ListName)) : ""; }

        static void OutfitMaskChecks(string temp) {
            var g = new FakeGame(temp, "outfit-masks");
            OutfitGameFiles(g);
            var before = Snapshot(g.At("archive"));
            var lib = new Library(g.Dir);
            foreach (string z in OutfitZips(Path.Combine(temp, "outfit-masks-zips"))) lib.ImportSkinPack(z);
            foreach (var m in lib.Read()) lib.Toggle(m);
            var seen = Lfm.Read(SeenArchive(g.Dir), BodyPartMasks.TablePath, 32);
            Check(() => seen != null && BodyPartMasks.RowMask(seen, 7) == (0x3FF0u & ~0x30u) && BodyPartMasks.RowMask(seen, 8) == 0x3FF0u, "Overlay: the body masks of an outfit are in the game's layer 31, only its own armor row changes");
            CheckSame(before, Snapshot(g.At("archive")), "Overlay: the game's archive folder is not written");
            Check(() => OutfitList(g).Contains("group\tmasks\n") && !BodyPartMasks.NeedsRefresh(g.Dir), "Overlay: the masks are a group of their own in the list");
            File.AppendAllText(g.At("archive/lfm_order_03.bin"), " ");
            bool old = BodyPartMasks.NeedsRefresh(g.Dir);
            RdbSkins.RefreshBodyMasksIfStale(g.Dir);
            Check(() => old && !BodyPartMasks.NeedsRefresh(g.Dir), "Overlay: a game update of the archive builds the masks again");
            g.Put("archive/lfm_order_31.bin", "another tool");
            RdbSkins.SyncPackageRdb(g.Dir, false);
            Check(() => !OutfitList(g).Contains("group\tmasks\n") && OutfitList(g).Contains("group\tpackage\n") && g.Get("archive/lfm_order_31.bin") == "another tool", "Overlay: another tool's layer 31 stays; the outfits work without masks");
        }

        // Uninstall with "keep my settings", install again; a game update; another loader. What Mod Forge says fits what the game shows.
        static void OutfitReinstallChecks(string temp) {
            var ours = UninstallScan.OurLoaders;
            byte[] loader = FakeLoader(10);
            string mine = HashBytes(loader), lastSaves = SaveSnapshotStore.GameFolder;
            ours.Add(mine);
            var sysWas = Uninstall.Sys;
            try {
                foreach (bool elsewhere in new[] { false, true }) {
                    string id = "outfit-again" + (elsewhere ? "-elsewhere" : ""), kind = elsewhere ? "Mods elsewhere: " : "";
                    var g = new FakeGame(temp, id);
                    Use(temp, id);
                    OutfitGameFiles(g);
                    g.Put("winmm.dll", "another author's");
                    var plain = Snapshot(g.Dir);
                    string mods = elsewhere ? Path.Combine(temp, id + "-mods", "Mods") : null;
                    Action install = delegate {
                        OurMods(g, true, mods);
                        string made = OutfitOverlay.Dir(g.Dir);  // the made-up install has an overlay; a new one has none
                        if (Directory.Exists(made)) Directory.Delete(made, true);
                        File.WriteAllBytes(g.At("dinput8.dll"), loader);
                        ActivityLog.Stopped = false;
                    };
                    install();
                    var lib = new Library(g.Dir);
                    foreach (string z in OutfitZips(Path.Combine(temp, id + "-zips"))) lib.ImportSkinPack(z);
                    foreach (var m in lib.Read().Where(m => m.IsSkin)) lib.Toggle(m);
                    string tsv = EngineLayout.At(g.Dir, OutfitWardrobe.FileName), plan = EngineLayout.At(g.Dir, BodyPlan.FileName), theirs = OutfitOverlay.FileOf(g.Dir, "theirs.txt");
                    File.WriteAllText(tsv, "# outfits that are on");
                    File.WriteAllText(plan, "# plan");
                    File.WriteAllText(theirs, "somebody else's");
                    Check(() => OutfitOverlay.Problem(g.Dir) == "" && OutfitList(g).Contains("file\tpackage\\root.rdb\t"), kind + "two outfits are on and the game can use them: " + OutfitOverlay.Problem(g.Dir));

                    var res = Remove(g, UninstallChoice.KeepSettings);
                    Check(() => res.Done && !File.Exists(g.At("dinput8.dll")) && g.Get("winmm.dll") == "another author's", kind + "uninstall takes our loader by its hash and leaves another author's: " + res.Text);
                    Check(() => Directory.GetFileSystemEntries(OutfitOverlay.Dir(g.Dir)).SequenceEqual(new[] { theirs }), kind + "uninstall empties the outfits' overlay folder, a file of somebody else in it stays");
                    Check(() => RdbSkins.ReadAll(g.Dir).Count(s => s.Enabled) == 2 && !File.Exists(tsv) && !File.Exists(plan), kind + "the outfits stay as they were, but not the lists that tell the game's menu they are on");
                    File.Delete(theirs);
                    Check(() => !plain.Except(Snapshot(g.Dir)).Any(), kind + "the game's own files are the same as before");

                    install();
                    string off = OutfitOverlay.Problem(g.Dir);
                    Check(() => off.Contains("not built since the last install") && !File.Exists(tsv), kind + "installed again: Mod Forge says the outfits do not show yet, the game's menu lists none as on: " + off);
                    LiveBridge.GameRunningOverride = () => true;  // Mod Forge is opened while the game runs: it cannot build them
                    var session = new ForgeSession(Path.Combine(temp, id + "-side", "state", "folder.txt"));
                    session.Prefs.LaunchWithGame = false;
                    session.Open(g.Dir, false);
                    Check(() => !Directory.Exists(OutfitOverlay.FileOf(g.Dir, "package")) && OutfitOverlay.Problem(g.Dir) == off && RdbSkins.TakeRefreshNote() == "", kind + "while the game runs that stays so");
                    Check(() => OutfitBadge(session) == "Not shown in the game|" + off + "|Warn|" + off, kind + "the outfit list shows it with the reason: " + OutfitBadge(session));
                    LiveBridge.GameRunningOverride = () => false;
                    session.Open(g.Dir, false);
                    string note = RdbSkins.TakeRefreshNote(), log = File.ReadAllText(ActivityLog.LogPath(g.Dir));
                    Check(() => OutfitOverlay.Problem(g.Dir) == "" && RdbSkins.LastRefreshError == "" && OutfitList(g).Contains("group\tpackage\n") && OutfitBadge(session).StartsWith("Auto addresses|") && OutfitBadge(session).EndsWith("|Normal|null"), kind + "opened with the game closed: the outfits are built and shown as usual " + OutfitOverlay.Problem(g.Dir) + RdbSkins.LastRefreshError);
                    Check(() => note.StartsWith("Outfits were off: they were not built since the last install") && log.Contains("OUTFITS_OFF") && log.Contains("OUTFITS_READY") && RdbSkins.TakeRefreshNote() == "", kind + "and Mod Forge says so once, on screen and in its log: " + note);

                    // a game update, with the game started before Mod Forge
                    File.WriteAllBytes(g.At("package/root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u), Tuple.Create((ushort)1, 0x55667788u) }));
                    byte[] updated = File.ReadAllBytes(g.At("package/root.rdx"));
                    off = OutfitOverlay.Problem(g.Dir);
                    RdbSkins.RefreshBodyMasksIfStale(g.Dir);
                    note = RdbSkins.TakeRefreshNote();
                    Check(() => off.Contains("the game was updated (package\\root.rdx changed)") && note.StartsWith("Outfits were off: the game was updated") && OutfitOverlay.Problem(g.Dir) == "" && File.ReadAllBytes(g.At("package/root.rdx")).SequenceEqual(updated), kind + "after a game update it says why outfits are off, builds them again and says that: " + off + " / " + note);

                    foreach (var kv in new Dictionary<string, byte[]> { { "belongs to another mod", Encoding.ASCII.GetBytes("MZ theirs") }, { "older version (9)", FakeLoader(9) } }) {
                        File.WriteAllBytes(g.At("dinput8.dll"), kv.Value);
                        Check(() => OutfitOverlay.Problem(g.Dir).Contains(kv.Key), kind + "another loader: " + OutfitOverlay.Problem(g.Dir));
                    }
                    res = Remove(g, UninstallChoice.Everything);
                    Check(() => res.Done && File.ReadAllBytes(g.At("dinput8.dll")).SequenceEqual(FakeLoader(9)), kind + "uninstall never takes a dinput8.dll that is not ours, also not another version of the same loader");
                    File.Delete(g.At("dinput8.dll"));
                    File.WriteAllBytes(g.At("package/root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
                    CheckSame(plain, Snapshot(g.Dir), kind + "everything uninstalled: the folder is as before the first install");
                }
            } finally {
                ours.Remove(mine);
                Uninstall.Sys = sysWas;
                SaveSnapshotStore.GameFolder = lastSaves;
                ActivityLog.Stopped = false;
            }
        }
        static string OutfitBadge(ForgeSession session) {
            var page = new ModsPage(session, new FakeHost()) { Worker = work => work() };
            page.Refresh();
            var group = page.Groups.FirstOrDefault(x => x.PackId == Library.PackSlug(Library.OutfitPack));
            return group == null ? "no outfit list" : group.Badge + "|" + group.BadgeTip + "|" + group.BadgeTone + "|" + (group.NotShownReason ?? "null");
        }

        // The headings Nioh 3, Nioh 2 and Nioh 1, what is said under an empty one, and two outfits on one armor.
        static void OutfitGroupChecks(string temp) {
            const string one = "[ShaderOverrideModel]\nhash = EE01E9072281E3C6\nrun = CommandListN2General\n";
            Check(() => OutfitOrigin.OfIni(one) == OutfitGame.Nioh1 && OutfitOrigin.OfIni(N2Shader) == OutfitGame.Nioh2 && OutfitOrigin.OfIni(one + N2Shader) == OutfitGame.Nioh2
                && OutfitOrigin.OfIni("run = CommandListN2General") == OutfitGame.Nioh2 && OutfitOrigin.OfIni("[TextureOverrideA]\nhash = 1\n") == OutfitGame.Other,
                "which game a mesh mod is for: a shader of Nioh 2 or Nioh 1 decides, then the command list");
            Check(() => OutfitOrigin.HeadingOf(OutfitGame.Nioh2).Name == "Nioh 2" && ("x" + OutfitOrigin.Nioh2Mark + Nioh2Convert.Label + ")").Contains(" (from Nioh 2, " + Nioh2Convert.Label + ")")
                && Enum.GetValues(typeof(OutfitGame)).Cast<OutfitGame>().All(x => OutfitOrigin.Load(OutfitOrigin.Saved(x)) == x), "the headings, and the game as skin.json keeps it");
            Func<string, string[], string> folder = (name, files) => {
                string dir = Path.Combine(temp, "origin", name);
                foreach (string f in files) { string p = Path.Combine(dir, ForgePath.Native(f)); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, f.EndsWith(".ini") ? (f.Contains("two") ? N2Shader : one) : "x"); }
                return dir;
            };
            string shrineMaid = folder("Shrine Maid", new[] { "mod/one.ini", "mod/body.ib", "mod/body.vb", "mod/body.fmt", "mod/Diffuse.dds" });
            Check(() => OutfitOrigin.OfFolder(shrineMaid) == OutfitGame.Nioh1
                && OutfitOrigin.OfFolder(folder("two", new[] { "two.ini", "a.ib", "a.vb" })) == OutfitGame.Nioh2
                && OutfitOrigin.OfFolder(folder("three", new[] { "common/0x5072E8D0.g1m", "Some-BodyPartMask.ini" })) == OutfitGame.Nioh3
                && OutfitOrigin.OfFolder(folder("yumia", new[] { "0x98989898.yumiamod.json", "0x98989898.fdata" })) == OutfitGame.Nioh3
                && OutfitOrigin.OfFolder(folder("off", new[] { "DISABLED x/one.ini", "a.ib", "a.vb" })) == OutfitGame.Other
                && OutfitOrigin.OfFolder(folder("nothing", new[] { "readme.txt", "one.ini" })) == OutfitGame.Other, "which game a download is for: Nioh 1, Nioh 2, Nioh 3, and none of them");

            foreach (bool tidy in new[] { false, true }) {
                string kind = tidy ? "tidy: " : "beside the game: ";
                var g = new FakeGame(temp, "outfit-groups-" + tidy);
                g.Put((tidy ? "Nioh3Engine/" : "") + "Common/Core.dll", "CORE");
                OutfitGameFiles(g);
                g.Put("other.asi", "OTHER");
                WithShell(temp, "outfit-groups-" + tidy, null, (shell, host) => {
                    shell.Session.Open(g.Dir, false);
                    var page = shell.Mods;
                    string outfits = Library.PackSlug(Library.OutfitPack);
                    Func<ModGroup> group = () => page.Groups.FirstOrDefault(x => x.PackId == outfits);
                    Func<string> shown = () => string.Join(" | ", group().Parts.Select(p => p.Name + ": " + (p.Empty ?? string.Join(", ", p.Rows.Select(r => r.Name + " " + r.SwitchText).ToArray()))).ToArray());
                    Check(() => group().Open && group().ActiveText == "Drop outfits here" && shown() == "Nioh 3: " + OutfitOrigin.Headings[0].Empty + " | Nioh 2: " + OutfitOrigin.Headings[1].Empty + " | Nioh 1: " + OutfitOrigin.Headings[2].Empty
                        && group().Parts.All(p => !p.HasMods && p.Menu().Count == 0) && page.ShowDropBox, kind + "no outfit at all: the three headings are there, open, and say how to add one: " + shown());
                    page.Search = "zz";
                    Check(() => group() == null, kind + "a search without a hit hides them");
                    page.Search = "";
                    page.SetCategory("Skins");
                    Check(() => page.Groups.Count == 1 && group().Parts.Count == 3, kind + "and they are in the Skins category");
                    page.SetFilter("all");

                    WriteOutfit(g.Dir, "a-old", "A Old", 5, 0x5072E8D0u, 0x0BADF00Du);
                    WriteOutfit(g.Dir, "b-new", "B New", 6, 0x5072E8D0u);
                    WriteOutfit(g.Dir, "c-red", "Red (from Nioh 2, experimental)", 7, 0x0BADF00Du);
                    WriteOutfit(g.Dir, "d-odd", "Odd One", 8, 77u);
                    foreach (var kv in new Dictionary<string, uint[]> { { "a-old", new[] { 0x5072E8D0u, 0x0BADF00Du } }, { "b-new", new[] { 0x5072E8D0u } }, { "c-red", new[] { 0x0BADF00Du } }, { "d-odd", new[] { 77u } } })
                        foreach (uint f in kv.Value) { string p = EngineLayout.At(g.Dir, RdbSkins.SkinsFolder, kv.Key, "files", "0x" + f.ToString("X8") + ".g1m"); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, "made up"); }
                    foreach (string slug in new[] { "a-old", "b-new", "c-red", "d-odd" }) {
                        string p = EngineLayout.At(g.Dir, RdbSkins.SkinsFolder, slug, RdbSkins.SkinManifestName);
                        File.WriteAllText(p, File.ReadAllText(p).Replace("\"enabled\":true", "\"enabled\":false"));
                    }
                    page.Refresh();
                    Check(() => shown() == "Nioh 3: A Old Off, B New Off | Nioh 2: Red (from Nioh 2, experimental) Off | Nioh 1: " + OutfitOrigin.Headings[2].Empty + " | Other: Odd One Off", kind + "older outfits find their heading, an unclear one is under Other: " + shown());

                    string keptAt = EngineLayout.At(g.Dir, RdbSkins.SkinsFolder, "shrine-maid");      // as Mod Forge for Linux leaves it
                    Directory.CreateDirectory(keptAt);
                    File.WriteAllText(Path.Combine(keptAt, RdbSkins.SkinManifestName), "{\"displayName\":\"Shrine Maid\",\"kind\":\"nioh1-source\",\"game\":\"nioh1\",\"bytes\":5}");
                    page.Refresh();
                    var maid = RowOf(page, "skins/shrine-maid");
                    Check(() => maid != null && !maid.CanSwitch && maid.WhyOff == OutfitOrigin.WhyKept && maid.Menu().All(i => i.Text != "Turn on") && shown().Contains("Nioh 1: Shrine Maid Off"), kind + "a Nioh 1 outfit that was kept as it came is listed and says why it stays off: " + shown());
                    maid.Toggle();
                    Check(() => Throws(() => RdbSkins.ToggleSkin(g.Dir, "shrine-maid")) && !RdbSkins.LoadSkin(g.Dir, "shrine-maid").Enabled, kind + "and nothing turns it on");

                    RowOf(page, "skins/a-old").Toggle();
                    RowOf(page, "skins/b-new").Toggle();
                    Check(() => shown().StartsWith("Nioh 3: A Old On, B New On |") && !host.Said.Contains("same armor") && group().Warning == null, kind + "two outfits that share one piece stay on, without a warning: " + shown());
                    RowOf(page, "skins/c-red").Toggle();
                    Check(() => shown().StartsWith("Nioh 3: A Old Off, B New On | Nioh 2: Red (from Nioh 2, experimental) On") && host.Said.Contains("A Old turned off (same armor)"), kind + "one with nothing left to show is turned off, and the message says so: " + shown() + " / " + host.Said);
                    RowOf(page, "skins/a-old").Toggle();
                    Check(() => shown().StartsWith("Nioh 3: A Old On, B New Off | Nioh 2: Red (from Nioh 2, experimental) Off"), kind + "turned on again it is the one that shows: " + shown());
                    var stale = shell.Session.Library.Read().First(m => m.Name == "skins/b-new");
                    stale.Enabled = true;
                    shell.Session.Library.SetEnabled(stale, false);
                    Check(() => !RdbSkins.LoadSkin(g.Dir, "b-new").Enabled, kind + "a list read before that does not turn it on by mistake");
                    byte[] rdx = File.ReadAllBytes(g.At("package/root.rdx"));
                    File.Delete(g.At("package/root.rdx"));
                    RowOf(page, "skins/b-new").Toggle();
                    RowOf(page, "skins/c-red").Toggle();
                    File.WriteAllBytes(g.At("package/root.rdx"), rdx);
                    page.Refresh();
                    Check(() => shown().StartsWith("Nioh 3: A Old On, B New Off | Nioh 2: Red (from Nioh 2, experimental) Off"), kind + "when the outfits cannot be built every switch is as before: " + shown());

                    page.Search = "old";
                    Check(() => shown() == "Nioh 3: A Old On", kind + "a search shows only headings with a hit: " + shown());
                    page.Search = "";
                    page.Drop(RowOf(page, "skins/b-new").Drag, RowOf(page, "skins/a-old").Place, false);
                    Check(() => shown().StartsWith("Nioh 3: B New Off, A Old On | Nioh 2:"), kind + "sorting works inside a heading: " + shown());
                    shell.Session.Library.TogglePack(shell.Session.Library.Read().Where(m => m.IsSkin).ToList(), false);
                });
            }
        }

        // The loader a release ships is one the uninstaller takes away again.
        static void OutfitPinChecks() {
            string py = FindRepoFile("release/asi_loader.py");
            if (py == null) { Note("SKIP release/asi_loader.py is not here"); return; }
            var pin = Regex.Match(File.ReadAllText(py), "DLL_SHA256 = \"([0-9a-f]{64})\"");
            Check(() => pin.Success && UninstallScan.OurLoaders.Contains(pin.Groups[1].Value), "the uninstaller knows the pinned loader of release/asi_loader.py");
        }

        // archive\ as the game sees it: its own files with the overlay's on top
        static string SeenArchive(string g) {
            string dir = g + "-seen";
            if (Directory.Exists(dir)) Directory.Delete(dir, true);
            Directory.CreateDirectory(dir);
            foreach (string from in new[] { Path.Combine(g, "archive"), OutfitOverlay.FileOf(g, "archive") })
                if (Directory.Exists(from)) foreach (string f in Directory.GetFiles(from)) File.Copy(f, Path.Combine(dir, Path.GetFileName(f)), true);
            return dir;
        }

        // Three outfits are on: game updates, damage, the old way's restore, a failed build, loader verdicts, and "delete our three items".
        static void OutfitOverlayChecks(string g, Library lib, Func<bool> gameClean) {
            string pkg = Path.Combine(g, "package"), rdb = Path.Combine(pkg, "root.rdb"), rdx = Path.Combine(pkg, "root.rdx"), list = OutfitOverlay.FileOf(g, OutfitOverlay.ListName);
            byte[] vRdb = File.ReadAllBytes(rdb), vRdx = File.ReadAllBytes(rdx);
            Func<string, byte[]> ov = n => File.ReadAllBytes(OutfitOverlay.FileOf(g, "package\\" + n));
            byte[] bRdb = ov("root.rdb"), bRdx = ov("root.rdx");
            Func<OutfitOverlay.Group> grp = () => OutfitOverlay.Read(g).First(x => x.Name == OutfitOverlay.PackageGroup);
            Check(() => OutfitOverlay.Stale(g, grp()) == "" && grp().Files.Count == 5 && File.ReadAllText(list).EndsWith("\nend\n"), "Overlay: the list names all five files and is current");
            File.SetLastWriteTimeUtc(rdb, new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc));
            Check(() => OutfitOverlay.Stale(g, grp()) == "", "Overlay: a new file time with the same content (Steam verify) is not a game update");

            // game update: root.rdb and root.rdx change; the overlay is built again from the new ones
            byte[] nRdx = vRdx.Concat(BuildFakeRdx(new[] { Tuple.Create((ushort)7, 0x77777777u) })).ToArray();
            File.WriteAllBytes(rdx, nRdx);
            string why = OutfitOverlay.Stale(g, grp());
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => why == "package\\root.rdx changed" && OutfitOverlay.Stale(g, grp()) == "" && ov("root.rdx").Take(nRdx.Length).SequenceEqual(nRdx) && ov("root.rdx").Length == nRdx.Length + 24
                && File.ReadAllBytes(rdx).SequenceEqual(nRdx), "Overlay: after a game update it is rebuilt from the new index at the next Mod Forge start");
            File.WriteAllBytes(rdx, vRdx);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => ov("root.rdb").SequenceEqual(bRdb) && ov("root.rdx").SequenceEqual(bRdx) && gameClean(), "Overlay: the same originals give the same overlay again");

            // the old way: outfits baked into the game's own files, originals beside them
            Func<byte[], string> sha = b => { using (var s = System.Security.Cryptography.SHA256.Create()) return BitConverter.ToString(s.ComputeHash(b)).Replace("-", ""); };
            string[] fd = grp().Files.Select(f => ForgePath.Name(f.Key)).Where(f => f.EndsWith(".fdata")).ToArray();
            string sp = Path.Combine(pkg, RdbSkins.StateFileName), oRdb = rdb + RdbSkins.OrigSuffix, oRdx = rdx + RdbSkins.OrigSuffix;
            Action<bool> bake = withState => {
                File.WriteAllBytes(rdb, bRdb); File.WriteAllBytes(rdx, bRdx); File.WriteAllBytes(oRdb, vRdb); File.WriteAllBytes(oRdx, vRdx);
                foreach (string f in fd) File.WriteAllBytes(Path.Combine(pkg, f), ov(f));
                if (withState) File.WriteAllText(sp, "{\"schema\":1,\"origRdbSha256\":\"" + sha(vRdb) + "\",\"origRdxSha256\":\"" + sha(vRdx) + "\",\"patchedRdbSha256\":\"" + sha(bRdb) + "\",\"patchedRdxSha256\":\"" + sha(bRdx)
                    + "\",\"managedFdatas\":[\"" + string.Join("\",\"", fd) + "\"],\"lookPlan\":1}");
            };
            Action clean = () => { foreach (string f in Directory.GetFiles(pkg)) File.Delete(f); File.WriteAllBytes(rdb, vRdb); File.WriteAllBytes(rdx, vRdx); };
            bake(true);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => gameClean() && !OldBake.Present(g) && ov("root.rdb").SequenceEqual(bRdb) && RdbSkins.LastRefreshError == "", "Old way: the originals are put back (checked by hash), copies and our data files go, outfits stay on through the overlay");
            bake(false);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => gameClean() && !OldBake.Present(g), "Old way with a lost state file: recognized by our own outfits' data files and put back");
            bake(true);
            byte[] steam = vRdb.Concat(new byte[4]).ToArray();
            File.WriteAllBytes(rdb, steam); File.WriteAllBytes(rdx, vRdx);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => File.ReadAllBytes(rdb).SequenceEqual(steam) && !OldBake.Present(g) && OutfitOverlay.Stale(g, grp()) == "", "Old way after a game update: the newer file is kept, the old saved original is not put over it");
            clean();
            foreach (string bad in new[] { "damaged", "gone", "foreign", "foreign root.rdb", "gone, state file lost" }) {
                bake(!bad.Contains("lost"));
                if (bad == "damaged") File.WriteAllBytes(oRdb, new byte[] { 1, 2, 3 });
                if (bad.StartsWith("gone")) File.Delete(oRdb);
                if (bad == "foreign root.rdb") File.WriteAllBytes(rdb, bRdb.Concat(new byte[4]).ToArray());
                if (bad == "foreign") File.WriteAllBytes(rdx, bRdx.Concat(BuildFakeRdx(new[] { Tuple.Create((ushort)99, 0x12121212u) })).ToArray());
                var before = Directory.GetFiles(pkg).ToDictionary(f => f, Hash);
                RdbSkins.RefreshBodyMasksIfStale(g);
                Check(() => RdbSkins.LastRefreshError.Contains("Verify integrity") && Directory.GetFiles(pkg).Length == before.Count && before.All(kv => Hash(kv.Key) == kv.Value),
                    "Old way, original " + bad + ": nothing is changed or deleted, the message says to verify in Steam");
                clean();
            }
            RdbSkins.RefreshBodyMasksIfStale(g);

            // a build that fails leaves the outfits of before
            var rec = RdbSkins.ReadAll(g).First(s => s.Kind == "yumia");
            string src = EngineLayout.At(g, RdbSkins.SkinsFolder, rec.Slug, "0x" + rec.FdataHash.ToString("x8") + ".yumiamod.json"), was = File.ReadAllText(list);
            File.Move(src, src + ".x");
            bool threw = false;
            try { RdbSkins.SyncPackageRdb(g, false); } catch (IOException) { threw = true; }
            File.Move(src + ".x", src);
            Check(() => threw && File.ReadAllText(list) == was && OutfitOverlay.Stale(g, grp()) == "" && !Directory.Exists(OutfitOverlay.FileOf(g, "new")), "Overlay: a failed build changes nothing");

            string failed = RdbSkins.LastRefreshError;
            RdbSkins.LastRefreshError = "the build failed";
            Check(() => OutfitOverlay.NotShownReason(g) == "the build failed", "Overlay: a failed build is the reason that is shown first");
            RdbSkins.LastRefreshError = failed;
            Check(() => OutfitOverlay.NotShownReason(g) == OutfitOverlay.Problem(g), "Overlay: else the reason is what the check found");
            Check(() => OutfitOverlay.Problem(g).Contains("Outfits mod is not installed"), "Overlay: says plainly that the Outfits mod is missing");
            Directory.CreateDirectory(EngineLayout.At(g, "Mods", "Outfits"));
            File.WriteAllText(EngineLayout.At(g, "Mods", "Outfits", "Nioh3Outfits.dll"), "x");
            File.WriteAllText(EngineLayout.At(g, "Mods", "Outfits", "manifest.ini"), "[Mod]\nName=Outfits\nVersion=1\nDll=Nioh3Outfits.dll\nOverlay=1\n");
            string p1 = OutfitOverlay.Problem(g);
            File.WriteAllText(Path.Combine(g, "dinput8.dll"), "another mod's");
            string p2 = OutfitOverlay.Problem(g), ini = EngineLayout.At(g, "Nioh3Engine.ini");
            byte[] iniWas = File.Exists(ini) ? File.ReadAllBytes(ini) : null;
            File.WriteAllText(ini, "[Mods]\r\nOutfits=0\r\n");
            Check(() => OutfitOverlay.Problem(g).Contains("switched off"), "Overlay: says plainly that the Outfits mod is switched off");
            if (iniWas != null) File.WriteAllBytes(ini, iniWas); else File.Delete(ini);
            Check(() => p1.Contains("dinput8.dll is missing") && p2.Contains("belongs to another mod"), "Overlay: says plainly that dinput8.dll is missing or another mod's");
            File.Delete(Path.Combine(g, "dinput8.dll"));
            File.Delete(EngineLayout.At(g, "Mods", "Outfits", "Nioh3Outfits.dll"));
            File.Delete(EngineLayout.At(g, "Mods", "Outfits", "manifest.ini"));
            Check(() => Path.GetFullPath(OutfitOverlay.Dir(g)).StartsWith(Path.GetFullPath(EngineLayout.Of(g).Mods), StringComparison.OrdinalIgnoreCase) && gameClean(),
                "Overlay: everything of ours is in the Mods folder; without it the game's package folder is the original");
        }

        static byte[] BuildFakeRdx(Tuple<ushort, uint>[] entries) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                foreach (var e in entries) {
                    bw.Write(e.Item1);
                    bw.Write((byte)0xFF);
                    bw.Write((byte)0xFF);
                    bw.Write(e.Item2);
                }
                return ms.ToArray();
            }
        }

        static byte[] BuildFakeRdb(Tuple<uint, uint, uint, ushort>[] entries) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(Encoding.ASCII.GetBytes("_DRK0000"));
                bw.Write((uint)32);
                bw.Write((uint)14);
                bw.Write((uint)entries.Length);
                bw.Write((uint)0xADD53B4Bu);
                bw.Write(Encoding.ASCII.GetBytes("data/\0\0\0"));
                foreach (var e in entries) {
                    byte[] rExtra = new byte[16];
                    byte[] loc = new byte[] { 0x01, 0x04, 0x10, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, (byte)(e.Item4 & 0xFF), (byte)(e.Item4 >> 8), 0x00 };
                    ulong esize = (ulong)(48 + rExtra.Length + loc.Length);
                    bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                    bw.Write(esize);
                    bw.Write((ulong)loc.Length);
                    bw.Write((ulong)128);
                    bw.Write(e.Item3);
                    bw.Write(e.Item1);
                    bw.Write(e.Item2);
                    bw.Write(0x00020000u);
                    bw.Write(rExtra);
                    bw.Write(loc);
                    int pad = (int)((4 - (esize % 4)) % 4);
                    for (int p = 0; p < pad; p++) bw.Write((byte)0);
                }
                return ms.ToArray();
            }
        }

        static byte[] BuildFakeFdata(uint nameHash, uint tkidHash, uint entryType, byte[] payload) {
            using (var ms = new MemoryStream())
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(Encoding.ASCII.GetBytes("PDRK0000"));
                bw.Write((uint)16);
                bw.Write((uint)0);
                byte[] fExtra = new byte[16];
                ulong esize = (ulong)(48 + fExtra.Length + payload.Length);
                bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                bw.Write(esize);
                bw.Write((ulong)payload.Length);
                bw.Write((ulong)payload.Length);
                bw.Write(entryType);
                bw.Write(nameHash);
                bw.Write(tkidHash);
                bw.Write((uint)0);
                bw.Write(fExtra);
                bw.Write(payload);
                int pad = (int)((4 - (ms.Position % 4)) % 4);
                for (int p = 0; p < pad; p++) bw.Write((byte)0);
                long end = ms.Position;
                ms.Seek(12, SeekOrigin.Begin);
                bw.Write((uint)end);
                return ms.ToArray();
            }
        }

        static void WriteZipDated(string path, string[] names, byte[][] payloads, DateTime when) {
            using (var stream = File.Create(path))
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Create)) {
                for (int i = 0; i < names.Length; i++) {
                    var entry = zip.CreateEntry(names[i]);
                    entry.LastWriteTime = new DateTimeOffset(when, TimeSpan.Zero);
                    using (var output = entry.Open()) output.Write(payloads[i], 0, payloads[i].Length);
                }
            }
        }

        // archive_NN.bin (entries zlib-chunked like the game's) + lfm_order_NN.bin
        static void WriteFakeLfm(string adir, int nn, string[] paths, byte[][] datas) {
            var blobs = new List<byte[]>();
            foreach (var d in datas) {
                var ms = new MemoryStream();
                for (int p = 0; p < d.Length; p += 0x4000) {
                    int len = Math.Min(0x4000, d.Length - p);
                    var z = new MemoryStream();
                    z.WriteByte(0x78); z.WriteByte(0x9C);
                    using (var ds = new DeflateStream(z, CompressionLevel.Optimal, true)) ds.Write(d, p, len);
                    z.Write(new byte[4], 0, 4);   // adler (not checked by the reader)
                    byte[] zb = z.ToArray();
                    ms.Write(BitConverter.GetBytes(0x8000u | (uint)zb.Length), 0, 4);
                    ms.Write(zb, 0, zb.Length);
                    while (ms.Length % 16 != 0) ms.WriteByte(0);
                }
                blobs.Add(ms.ToArray());
            }
            var arc = new MemoryStream();
            var w = new BinaryWriter(arc);
            w.Write(Encoding.ASCII.GetBytes("LFMB")); w.Write(0u); w.Write((uint)paths.Length); w.Write(0u); w.Write(0UL); w.Write(0x1000UL);
            long off = 0x1000;
            for (int i = 0; i < paths.Length; i++) {
                w.Write((ulong)off); w.Write((ulong)datas[i].Length); w.Write((ulong)blobs[i].Length); w.Write(1u); w.Write(0u);
                off += (blobs[i].Length + 0xFFF) & ~0xFFF;
            }
            for (int i = 0; i < paths.Length; i++) {
                while (arc.Length % 0x1000 != 0) arc.WriteByte(0);
                arc.Write(blobs[i], 0, blobs[i].Length);
            }
            File.WriteAllBytes(Path.Combine(adir, "archive_" + nn.ToString("00") + ".bin"), arc.ToArray());
            var o = new MemoryStream();
            var ow = new BinaryWriter(o);
            byte[] dirs = Encoding.ASCII.GetBytes("archive\0");
            int toff = 0x28, dirOff = toff + 12 * paths.Length, pathOff = dirOff + dirs.Length;
            ow.Write(Encoding.ASCII.GetBytes("LFMO")); ow.Write(1u); ow.Write((uint)paths.Length); ow.Write(0x20u); ow.Write((uint)toff); ow.Write((uint)dirOff); ow.Write((uint)pathOff); ow.Write(0u);
            ow.Write(0u); ow.Write((uint)dirOff);
            int so = pathOff;
            for (int i = 0; i < paths.Length; i++) { ow.Write(0u); ow.Write((uint)i); ow.Write((uint)so); so += paths[i].Length + 1; }
            ow.Write(dirs);
            foreach (var p in paths) ow.Write(Encoding.ASCII.GetBytes(p + "\0"));
            File.WriteAllBytes(Path.Combine(adir, "lfm_order_" + nn.ToString("00") + ".bin"), o.ToArray());
        }

        static void WriteZip(string path, string[] names, byte[][] payloads) {
            using (var stream = File.Create(path))
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Create)) {
                for (int i = 0; i < names.Length; i++) {
                    var entry = zip.CreateEntry(names[i]);
                    using (var output = entry.Open()) output.Write(payloads[i], 0, payloads[i].Length);
                }
            }
        }

        static string Hash(string path) {
            using (var sha = SHA256.Create())
            using (var stream = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
        }

        static string HashBytes(byte[] data) {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "");
        }
    }
}
