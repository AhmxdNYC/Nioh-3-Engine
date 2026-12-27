using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Decides for every file whether it goes, comes back or stays. Reads only.
    // Ours is: a name we ship or write (same rules as release/clean_install.py), or a file an install receipt lists with the bytes it
    // still has. Everything else stays. Links are never followed.
    sealed class UninstallScan {
        internal const string Programs = "Programs", Personal = "Settings and records", Outfits = "Outfits", Originals = "Original game files",
            Loader = "Mod loader", Shortcuts = "Shortcuts", Others = "Other mods and files", Kept = "Kept on purpose";
        // The dinput8.dll we ship (Ultimate ASI Loader). Another copy of the same loader is somebody else's.
        internal static readonly HashSet<string> OurLoaders = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "6203c5a0ba1f8c5c77c7c12c33be178a5057063ef1da265eb0a546495c6e6a4e", "badc560e509eb3dc416b9c0aa9d17541ab297fb38d2fdfae52d9699d8c8aed1b" };  // 9.7.0, and 10.1.4 (release/asi_loader.py)

        const string Parked = @"(?:\.(?:mod-off|shrine-off|shrine-vanilla-off)(?:\.\d+)?)?";
        static readonly string StemText = string.Join("|", EngineLayout.Stems.Where(s => s != "SaveSlots").Concat(new[] { "Nioh3Outfits", ModCatalog.MenuStem }).OrderByDescending(s => s.Length).Select(Regex.Escape));
        static readonly Regex Stem = Rx("^(?:" + StemText + @")(?=$|[._-])"), Code = Rx(@"^(?:" + StemText + @")\.(?:asi|dll)" + Parked + "$");
        static readonly Regex AnyCode = Rx(@"\.(?:asi|dll)" + Parked + "$"), Asi = Rx(@"\.asi$");
        static readonly Regex Forge = Rx(@"^(?:\.?shrine-.*|\.(?:nioh3|forge)-.*|\.Nioh3(?:ModForge|Updater)\.exe\..*\.old)$");
        static readonly HashSet<string> TopNames = Names("Nioh3 Mod Website.url", "SaveSlots-after-exit.pyz", "Restore Vanilla Game.cmd", "Put the mod back.cmd", "restore-vanilla.sh", "put-mod-back.sh",
            "update-linux.sh", "update nioh3 mod.bat", "install-mod.cmd", "install-mod.sh", "LICENSE-UltimateASILoader.txt");
        static readonly HashSet<string> Docs = Names("install.txt", "sha256sums.txt", "user_guide.md", "first_time_install.md", "install_mod.py", "engine_layout.py");  // ours only when the text says so
        // shrine-outfits.tsv and shrine-outfit-body.tsv are not here: Mod Forge makes them from the outfits, and left alone they would tell the game's menu
        // that outfits are on when nothing serves them.
        // What the player made: outfits, names, icons, profiles, scores, lists. Shipped tables have other names (a test compares them with the installer's list).
        static readonly Regex PersonalTop = Rx(@"^(?:Nioh3Outfits\.state|shrine-(?:names|icons|layout|defaults)\.json|\.shrine-packs\.json|\.shrine-pack-files\.tsv|shrine-profiles|Backup)$");
        static readonly Regex PersonalData = Rx(@"^(?:(?!Nioh3Training_action_records\.).*_(?:scores|records|lists|favorites|learned|flags|verified|bossrush)\.(?:tsv|txt|ini)|Nioh3BossRematch_arenas\.tsv)$");
        static readonly HashSet<string> OwnFolders = new HashSet<string>(ModCatalog.Shipped.Select(m => m.Dir).Concat(ModCatalog.Replaced.Select(r => "Mods/" + r[0])).Concat(new[] { ModCatalog.MenuDir, "Mods/TokoyamiWatch", "Mods/PlayerLog" }), StringComparer.OrdinalIgnoreCase);
        static readonly HashSet<string> ModParts = Names("manifest.ini", "overlay", "save_helpers", "Selawik-OFL.txt");

        static Regex Rx(string s) { return new Regex(s, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant); }
        static HashSet<string> Names(params string[] n) { return new HashSet<string>(n, StringComparer.OrdinalIgnoreCase); }

        const string Verify = "In Steam, right-click Nioh 3 > Properties > Installed Files > Verify integrity of game files. Steam puts the original files back. Then open this page again.";

        readonly string root;
        readonly bool keep, steam;
        readonly UninstallPlan plan;
        readonly EngineLayout lay;
        readonly HashSet<string> seen = new HashSet<string>(Uninstall.Comparer);
        List<Receipt> receipts;
        string doubt;

        internal UninstallScan(string gameRoot, UninstallChoice choice, bool steamVerified) {
            root = gameRoot;
            keep = choice == UninstallChoice.KeepSettings;
            steam = steamVerified;
            plan = new UninstallPlan { Root = root, Choice = choice, SteamVerified = steamVerified };
            lay = EngineLayout.Of(root);
        }

        internal UninstallPlan Run() {
            if (string.IsNullOrEmpty(root) || !File.Exists(ForgePath.Join(root, "Nioh3.exe"))) { plan.Blocked = "Choose the game folder first."; return plan; }
            if (lay.MissingMods != null) {
                plan.Blocked = "The Mods folder " + (ForgePath.FromGame(lay.MissingMods) ?? lay.MissingMods) + ForgePath.Shown(" is not there. Connect that drive, or delete the ModsFolder line in Nioh3Engine\\Nioh3Engine.ini. Then open this page again.");
                return plan;
            }
            plan.Areas.Add(Path.GetFullPath(root));
            if (!ForgePath.Below(root, lay.Mods)) plan.Areas.Add(Path.GetFullPath(lay.Mods));
            receipts = Receipt.Read(root, Uninstall.Sys.BackupFolders(root));
            foreach (string d in new[] { lay.Engine, lay.Mods, ForgePath.Join(root, "package"), ForgePath.Join(root, "archive"), ForgePath.Join(root, "shader_dx12") })
                if (!Uninstall.Same(d, root) && Directory.Exists(d) && AtomicIo.IsLink(d)) Block(d + " is a link to another folder. Mod Forge does not change files behind a link. Put the real folder there, then open this page again.");
            if (plan.Blocked == null) {
                Package();
                BodyMasks();
                ShaderFilesBack();
            }
            LoaderFiles();
            Top(root);
            string engine = ForgePath.Join(root, EngineLayout.FolderName);  // also when only a part of a tidy install is left
            if (Directory.Exists(engine)) { if (AtomicIo.IsLink(engine)) Stays(engine, Kept, "a link; the folder behind it is not touched"); else Top(engine); }
            if (plan.Areas.Count > 1) Tree(lay.Mods, "Mods");
            Outside();
            plan.Files = plan.Files.OrderBy(f => f.Fate).ThenBy(f => f.Group, StringComparer.Ordinal).ThenBy(f => f.Name, StringComparer.OrdinalIgnoreCase).ToList();
            if (doubt != null && plan.Blocked == null && !steam) { plan.Blocked = doubt; plan.CanConfirmSteam = true; }
            if (File.Exists(ForgePath.Join(root, Uninstall.LockFile))) plan.Blocked = "An install is running or was cut off. Let it finish, or run Nioh3-Setup once more. Then open this page again.";
            if (LiveBridge.IsGameRunning()) plan.Blocked = "Close Nioh 3 first.";
            return plan;
        }

        void Block(string why) { if (plan.Blocked == null) plan.Blocked = why; }

        // ---- lists

        string Shown(string path) {
            string rel = EngineLayout.Inside(root, path) ? EngineLayout.Rel(root, path) : null;
            return rel != null ? rel.Replace('\\', '/') : path;
        }
        static long Size(string path) { try { return new FileInfo(path).Length; } catch (IOException) { return 0; } catch (UnauthorizedAccessException) { return 0; } }

        void Goes(string path, string group, int order = 5) {
            if (!File.Exists(path) || !seen.Add(Path.GetFullPath(path))) return;
            if (AtomicIo.IsLink(path)) { seen.Remove(Path.GetFullPath(path)); Stays(path, Kept, "a link; the file behind it is not touched"); return; }
            plan.Files.Add(new UninstallFile { Name = Shown(path), Path = path, Group = group, Why = "", Bytes = Size(path), Fate = UninstallFate.GoesAway });
            plan.Ops.Add(new UninstallOp { Do = "move", From = path, Name = Shown(path), Order = order });
        }
        void Stays(string path, string group, string why) {
            if (seen.Add(Path.GetFullPath(path)))
                plan.Files.Add(new UninstallFile { Name = Shown(path), Path = path, Group = group, Why = why, Bytes = File.Exists(path) ? Size(path) : 0, Fate = UninstallFate.Stays });
        }
        void Place(string from, string to, string sha, string group, string why, int order) {
            seen.Add(Path.GetFullPath(to));
            plan.Files.Add(new UninstallFile { Name = Shown(to), Path = to, Group = group, Why = why, Bytes = Size(from), Fate = UninstallFate.GivenBack });
            plan.Ops.Add(new UninstallOp { Do = "place", From = from, To = to, Sha = sha.ToLowerInvariant(), Name = Shown(to), Order = order });
        }
        void Rename(string from, string to, string why, int order) {
            seen.Add(Path.GetFullPath(from));
            plan.Files.Add(new UninstallFile { Name = Shown(to), Path = from, Group = Loader, Why = why, Bytes = Size(from), Fate = UninstallFate.GivenBack });
            plan.Ops.Add(new UninstallOp { Do = "move", From = from, To = to, Name = Shown(from), Order = order });
        }

        // Every file below a folder of ours.
        void Whole(string dir, string group, Func<string, string> kind) {
            if (AtomicIo.IsLink(dir)) { Stays(dir, Kept, "a link; the folder behind it is not touched"); return; }
            if (!keep || group == Programs) plan.Folders.Add(dir);
            foreach (string p in Directory.GetFileSystemEntries(dir)) {
                if (Directory.Exists(p)) Whole(p, group, kind); else Sort(p, kind == null ? group : kind(p));
            }
        }
        // The player's own files go only when everything has to go.
        void Sort(string path, string group) {
            if (keep && (group == Personal || group == Outfits)) Stays(path, group, "yours; a new install uses it again");
            else Goes(path, group, Path.GetFileName(path).StartsWith("Nioh3Engine.asi", StringComparison.OrdinalIgnoreCase) ? 1 : 5);  // the loader first: a cut-off run then starts the plain game
        }

        static bool OursByName(string name) { return AnyCode.IsMatch(name) ? Code.IsMatch(name) : Stem.IsMatch(name); }
        internal static bool KnownPart(string name) { return OursByName(name) || ModParts.Contains(name); }
        internal static bool KnownTop(string name) { return name == "dinput8.dll" || name == "Common/Core.dll" || TopNames.Contains(name) || OursByName(name); }
        internal static bool KnownFolder(string rel) { return OwnFolders.Contains(rel); }
        internal static string KindOf(string name) {
            if (name.Equals("shrine-skins", StringComparison.OrdinalIgnoreCase)) return Outfits;
            if (PersonalTop.IsMatch(name) || PersonalData.IsMatch(name)) return Personal;
            return name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) && !name.Equals("manifest.ini", StringComparison.OrdinalIgnoreCase) ? Personal : Programs;
        }

        // ---- the game folder, and Nioh3Engine

        void Top(string dir) {
            bool engine = !Uninstall.Same(dir, root);
            foreach (string p in Directory.GetFileSystemEntries(dir)) {
                string name = Path.GetFileName(p);
                bool folder = Directory.Exists(p);
                if (name.StartsWith(Uninstall.RemovedPrefix, StringComparison.Ordinal)) { Stays(p, Kept, "files an earlier uninstall removed; delete it when you do not need it"); continue; }
                if (name.Equals(Uninstall.LockFile, StringComparison.OrdinalIgnoreCase)) continue;
                if (folder && (name.Equals("Mods", StringComparison.OrdinalIgnoreCase) || name.Equals("Performance", StringComparison.OrdinalIgnoreCase))) { Tree(p, name); continue; }
                if (folder && name.Equals("Common", StringComparison.OrdinalIgnoreCase)) {
                    if (AtomicIo.IsLink(p)) { Stays(p, Kept, "a link; the folder behind it is not touched"); continue; }
                    foreach (string f in Directory.GetFileSystemEntries(p)) {
                        if (File.Exists(f) && Path.GetFileName(f).StartsWith("Core.dll", StringComparison.OrdinalIgnoreCase)) Sort(f, Programs);
                        else if (engine) Stays(f, Others, "not ours");
                    }
                    continue;
                }
                if (folder && !engine && name.Equals(EngineLayout.FolderName, StringComparison.OrdinalIgnoreCase)) continue;  // its own turn
                if (folder && !engine && Regex.IsMatch(name, "^(?:scripts|plugins|update)$", RegexOptions.IgnoreCase) && !AtomicIo.IsLink(p)) {
                    foreach (string f in ForgePath.Files(p, "*")) {
                        string n = Path.GetFileName(f);
                        if (Code.IsMatch(n) && n.IndexOf(".asi", StringComparison.OrdinalIgnoreCase) > 0) Sort(f, Programs);
                        else if (Asi.IsMatch(n)) Stays(f, Others, "another mod");
                    }
                    continue;
                }
                if (name.StartsWith("dinput8.dll", StringComparison.OrdinalIgnoreCase) || Regex.IsMatch(name, @"^(?:winmm|version)\.dll\.", RegexOptions.IgnoreCase)) continue;  // LoaderFiles
                if (name.Equals("shrine-coexist-backup", StringComparison.OrdinalIgnoreCase)) { Stays(p, Kept, "loader files of other mods that Mod Forge saved"); continue; }
                bool ours = TopNames.Contains(name) || Forge.IsMatch(name) || OursByName(name) || engine && (name.Equals("Backup", StringComparison.OrdinalIgnoreCase) || name.Equals("catalog.json", StringComparison.OrdinalIgnoreCase))
                    || !folder && (Docs.Contains(name) && SaysOurs(p) || Listed(p));
                if (ours && folder) Whole(p, KindOf(name), null);
                else if (ours) Sort(p, KindOf(name));
                else if (engine) Stays(p, Others, "not ours");
                else if (!folder && (Asi.IsMatch(name) || ClashReport.LoaderNames.Contains(name) || Regex.IsMatch(name, @"\.asi\.shrine-off|\.addon", RegexOptions.IgnoreCase)))
                    Stays(p, Others, name.IndexOf(".shrine-off", StringComparison.OrdinalIgnoreCase) > 0 ? "another mod, switched off in Mod Forge; take .shrine-off away from its name to use it" : "another mod");
            }
        }

        static bool SaysOurs(string path) {
            using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                var b = new byte[65536];
                string t = Encoding.ASCII.GetString(b, 0, f.Read(b, 0, b.Length));
                return t.Contains("Nioh3EngineFix") || t.Contains("Nioh3Engine.asi");
            }
        }

        // An install put it there, and it still has those bytes.
        bool Listed(string path) {
            string rel = (EngineLayout.Rel(root, path) ?? "").Replace('\\', '/');
            var known = receipts.Where(r => r.After.ContainsKey(rel)).Select(r => r.After[rel]).ToList();
            return known.Count > 0 && known.Contains(Uninstall.Hash(path), StringComparer.OrdinalIgnoreCase);
        }

        // Mods, Mods/Tools and Performance: our module folders, and other authors' things beside them.
        void Tree(string dir, string rel) {
            if (!Directory.Exists(dir)) return;
            if (AtomicIo.IsLink(dir)) { Stays(dir, Kept, "a link; the folder behind it is not touched"); return; }
            foreach (string p in Directory.GetFileSystemEntries(dir)) {
                string name = Path.GetFileName(p), below = rel + "/" + name;
                if (name.StartsWith(Uninstall.RemovedPrefix, StringComparison.Ordinal)) { Stays(p, Kept, "files an earlier uninstall removed; delete it when you do not need it"); continue; }
                if (!Directory.Exists(p)) { if (OursByName(name) || Forge.IsMatch(name)) Sort(p, KindOf(name)); else Stays(p, Others, "not ours"); continue; }
                if (below.Equals("Mods/Tools", StringComparison.OrdinalIgnoreCase)) { Tree(p, "Mods/Tools"); continue; }
                if (Forge.IsMatch(name)) { Whole(p, Programs, null); continue; }  // body masks an old Mod Forge copied there
                if (!OwnFolders.Contains(below)) { Stays(p, Others, File.Exists(ForgePath.Join(p, "manifest.ini")) ? "another author's mod; it needs our loader to run" : "another author's files"); continue; }
                if (AtomicIo.IsLink(p)) { Stays(p, Kept, "a link; the folder behind it is not touched"); continue; }
                plan.Folders.Add(p);
                foreach (string f in Directory.GetFileSystemEntries(p)) {
                    string n = Path.GetFileName(f);
                    bool folder = Directory.Exists(f);
                    if (folder && (n.Equals("marks", StringComparison.OrdinalIgnoreCase) || n.Equals(Library.TrialsFolder, StringComparison.OrdinalIgnoreCase) && below.Equals("Mods/ComboTrials", StringComparison.OrdinalIgnoreCase))) Whole(f, Personal, null);
                    else if (folder && n.Equals("overlay", StringComparison.OrdinalIgnoreCase) && below.Equals("Mods/Outfits", StringComparison.OrdinalIgnoreCase)) Overlay(f, "");
                    else if (OursByName(n) || Forge.IsMatch(n) || ModParts.Contains(n) || n.StartsWith("manifest.ini.", StringComparison.OrdinalIgnoreCase) || !folder && Listed(f)) { if (folder) Whole(f, Programs, null); else Sort(f, KindOf(n)); }
                    else Stays(f, Others, "not ours");
                }
            }
        }

        // The outfits' overlay: the files Mod Forge built there, by name.
        void Overlay(string dir, string below) {
            if (AtomicIo.IsLink(dir)) { Stays(dir, Kept, "a link; the folder behind it is not touched"); return; }
            foreach (string p in Directory.GetFileSystemEntries(dir)) {
                string rel = below + Path.GetFileName(p);
                if (Directory.Exists(p)) Overlay(p, rel + "/");
                else if (OutfitOverlay.IsOurs(rel)) Goes(p, Programs);
                else Stays(p, Others, "not ours");
            }
        }

        // ---- the original game files

        // package\root.rdb and root.rdx with outfits baked in (RdbSkins). The original is used only when it is the one whose hash was written down.
        void Package() {
            string dir = ForgePath.Join(root, "package");
            if (!Directory.Exists(dir)) return;
            string rdb = Path.Combine(dir, "root.rdb"), rdx = Path.Combine(dir, "root.rdx"), rdb0 = rdb + RdbSkins.OrigSuffix, rdx0 = rdx + RdbSkins.OrigSuffix, statePath = Path.Combine(dir, RdbSkins.StateFileName);
            foreach (string t in Directory.GetFiles(dir, ".shrine-*.tmp")) Goes(t, Programs);
            if (!File.Exists(rdb0) && !File.Exists(rdx0) && !File.Exists(statePath)) return;
            var st = RdbSkins.LoadRdbState(statePath);
            var baked = st.ManagedFdatas.Where(f => Regex.IsMatch(f, @"^0x[0-9a-fA-F]{8}\.fdata$")).ToList();
            var hashes = new HashSet<uint>(baked.Select(f => uint.Parse(f.Substring(2, 8), NumberStyles.HexNumber, CultureInfo.InvariantCulture)));
            string nowB = Uninstall.Hash(rdb), nowX = Uninstall.Hash(rdx), origB = Uninstall.Hash(rdb0), origX = Uninstall.Hash(rdx0);
            bool origGood = Eq(origB, st.OrigRdbSha256) && Eq(origX, st.OrigRdxSha256) && !Names(rdx0, hashes);  // an "original" that names our files was copied too late
            bool gameB = !Ours(nowB, st.PatchedRdbSha256, st.OrigRdbSha256) && nowB.Length > 0, gameX = !Ours(nowX, st.PatchedRdxSha256, st.OrigRdxSha256) && nowX.Length > 0 && !Names(rdx, hashes);
            if (!gameB || !gameX) {
                bool newer = gameB && !Eq(nowB, origB) || gameX && !Eq(nowX, origX);  // one of the two came with a game update: the old pair does not fit it
                bool edited = nowX.Length > 0 && !Eq(nowX, st.PatchedRdxSha256) && !Eq(nowX, st.OrigRdxSha256) && Names(rdx, hashes);  // another tool changed the baked file: its work would be lost
                if (!origGood || newer || edited) Block("Outfits are built into the game's own files, and the saved originals are missing or do not fit. " + Verify + " Nothing was changed.");
                else {
                    if (nowB != origB) Place(rdb0, rdb, origB, Originals, "outfits were built into it", 0);
                    if (nowX != origX) Place(rdx0, rdx, origX, Originals, "outfits were built into it", 0);
                }
            } else if (st.OrigRdbSha256.Length == 0 && (File.Exists(rdb0) && nowB != origB || File.Exists(rdx0) && nowX != origX))
                doubt = ForgePath.Shown("Mod Forge cannot tell if the game's outfit files (package\\root.rdb, root.rdx) are the original ones: its notes about them are gone. ") + Verify;
            foreach (string f in baked) if (gameX && gameB || origGood) Goes(Path.Combine(dir, f), Outfits);
            foreach (string f in new[] { rdb0, rdx0, statePath }) Goes(f, Programs);
            foreach (string f in new[] { rdb + ".original", rdx + ".original" }) if (File.Exists(f)) Stays(f, Others, "a backup another outfit tool made");
        }
        static bool Eq(string a, string b) { return !string.IsNullOrEmpty(a) && string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }
        static bool Ours(string now, string patched, string orig) { return Eq(now, patched) && !Eq(patched, orig); }
        // Does this root.rdx list one of our packed files? 8 bytes an entry: number, FF FF, name.
        static bool Names(string rdx, HashSet<uint> hashes) {
            if (hashes.Count == 0 || !File.Exists(rdx)) return false;
            byte[] b = File.ReadAllBytes(rdx);
            for (int i = b.Length % 8; i + 8 <= b.Length; i += 8) if (hashes.Contains(BitConverter.ToUInt32(b, i + 4))) return true;
            return false;
        }

        // archive\*_31.bin: a layer of our own on top of the game's files. Without it the game reads its own again.
        void BodyMasks() {
            foreach (string f in BodyPartMasks.OwnFiles(root)) Goes(f, Outfits, 2);
            string order = ForgePath.Join(root, "archive/lfm_order_31.bin");
            if (File.Exists(order)) Stays(order, Others, "game data another tool added");  // ours is in the list above already
        }

        // shader_dx12\*.file swapped by the Shader Optimizer; its table has the hash of the game's file and of ours.
        void ShaderFilesBack() {
            foreach (string store in new[] { ForgePath.Join(root, "Nioh3Mod_shader_dx12"), EngineLayout.At(root, "Nioh3Mod_shader_dx12") }.Distinct(Uninstall.Comparer)) {
                string table = Path.Combine(store, "shaders.txt");
                if (!File.Exists(table) || AtomicIo.IsLink(store) || AtomicIo.IsLink(table)) continue;
                foreach (string line in File.ReadAllLines(table)) {
                    string[] w = line.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                    if (w.Length == 0 || w[0].StartsWith("#", StringComparison.Ordinal)) continue;
                    if (w.Length < 3 || !Regex.IsMatch(w[0], @"\A0x[0-9a-fA-F]+\.file\z")) {
                        doubt = "Mod Forge cannot read its list of changed shader files (" + Shown(table) + "). " + Verify;
                        continue;
                    }
                    string game = ForgePath.Join(root, "shader_dx12/" + w[0]), orig = Path.Combine(store, "original", w[0]), now = Uninstall.Hash(game);
                    if (now.Length > 0 && !Eq(now, w[2]) || Eq(now, w[1])) continue;  // the game's own, or a newer one from a game update
                    if (Eq(Uninstall.Hash(orig), w[1])) { if (!seen.Contains(Path.GetFullPath(game))) Place(orig, game, w[1], Originals, "the Shader Optimizer had swapped it", 0); }
                    else Block("The game's own shader file " + w[0] + " was swapped, and the saved original is missing or not right. " + Verify + " Nothing was changed.");
                }
            }
        }

        // ---- the ASI loader (dinput8.dll) and loaders of others that we renamed

        void LoaderFiles() {
            string active = ForgePath.Join(root, "dinput8.dll");
            var after = new HashSet<string>(OurLoaders, StringComparer.OrdinalIgnoreCase);
            foreach (var r in receipts) if (r.After.ContainsKey("dinput8.dll")) after.Add(r.After["dinput8.dll"]);
            var here = ForgePath.Files(root, "dinput8.dll*").Where(p => Regex.IsMatch(Path.GetFileName(p), @"^dinput8\.dll" + Parked + "$", RegexOptions.IgnoreCase)).OrderBy(p => p.Length).ToList();
            // Our first install found the very same loader in a folder without our mods: it is somebody else's.
            bool wasHere = receipts.Count > 0 && !receipts.Any(r => r.After.ContainsKey("dinput8.dll")) && receipts[0].After.ContainsKey("Nioh3Engine.asi") && receipts[0].Before["Nioh3Engine.asi"] == null
                && !Directory.Exists(ForgePath.Join(root, "Nioh3Engine/Backup"));
            var ours = here.Where(p => !wasHere && !AtomicIo.IsLink(p) && after.Contains(Uninstall.Hash(p))).ToList();
            var foreign = here.Except(ours).ToList();
            foreach (string p in ForgePath.Files(root, "dinput8.dll*").Except(here)) Stays(p, Others, "not ours");

            // What was dinput8.dll before ours came?
            var first = receipts.LastOrDefault(r => r.After.ContainsKey("dinput8.dll") && (r.Before["dinput8.dll"] == null || !after.Contains(r.Before["dinput8.dll"])));
            string before = first == null ? null : first.Before["dinput8.dll"], renamed = null, saved = null;
            if (ours.Count > 0 && foreign.Count == 0 && before != null && !after.Contains(before)) {
                if (first.ProxyName != null && Eq(first.ProxySha, before)) {
                    string p = ForgePath.Join(root, first.ProxyName);
                    if (Eq(Uninstall.Hash(p), before) && !AtomicIo.IsLink(p)) renamed = p;
                } else {
                    string p = Path.Combine(first.Folder, "mods-before", "dinput8.dll");
                    if (Eq(Uninstall.Hash(p), before)) saved = p;
                }
            }

            // Loaders we switched off get their names back.
            bool otherLoader = foreign.Count > 0 || saved != null;
            foreach (string name in new[] { "winmm.dll", "version.dll" }) {
                string to = ForgePath.Join(root, name);
                bool free = !File.Exists(to);
                if (!free) otherLoader = otherLoader || IsAsiLoader(to);
                foreach (string p in ForgePath.Files(root, name + ".*").OrderBy(x => x.Length)) {
                    string n = Path.GetFileName(p);
                    bool byVanilla = n.Equals(name + VanillaLaunch.ParkedSuffix, StringComparison.OrdinalIgnoreCase);
                    bool byUs = byVanilla || n.StartsWith(name + ".shrine-off", StringComparison.OrdinalIgnoreCase) && foreign.Count == 0 && (receipts.Any(r => r.ParkedLoaders.Contains(name)) || ours.Count > 0 && IsAsiLoader(p));
                    if (byUs && free && !AtomicIo.IsLink(p)) { free = false; otherLoader = otherLoader || IsAsiLoader(p); Rename(p, to, "another mod's file; it gets its name back", 3); }
                    else Stays(p, Others, "another mod's file, switched off");
                }
            }
            foreach (string p in foreign) {
                bool byUs = Regex.IsMatch(p, @"\.(?:mod-off|shrine-vanilla-off)$", RegexOptions.IgnoreCase);
                if (byUs && !File.Exists(active) && !AtomicIo.IsLink(p) && !plan.Ops.Any(o => o.To == active)) Rename(p, active, "another mod's loader; it gets its name back", 3);
                else Stays(p, Others, "another mod's loader; it did not come from us");
            }
            var needs = OtherAsi(renamed);
            bool stays = needs.Count > 0 && !otherLoader && renamed == null;
            foreach (string p in ours) {
                if (stays && p == ours[0]) {
                    string why = "the mod loader; " + string.Join(", ", needs.Take(3).ToArray()) + (needs.Count > 3 ? " and others need it" : needs.Count == 1 ? " needs it" : " need it");
                    if (Uninstall.Same(p, active)) Stays(p, Loader, why); else Rename(p, active, why, 3);
                } else if (saved != null && Uninstall.Same(p, active)) Place(saved, active, before, Loader, "the file that was here before our mods", 2);
                else Goes(p, Loader, 2);
            }
            if (renamed != null) Rename(renamed, active, "it had this name before our mods", 3);
            else if (saved != null && !File.Exists(active)) Place(saved, active, before, Loader, "the file that was here before our mods", 3);
        }

        static bool IsAsiLoader(string path) {
            byte[] b = File.ReadAllBytes(path);
            string t = Encoding.GetEncoding(28591).GetString(b);
            return t.Contains("Ultimate-ASI-Loader") || t.Contains("IsUltimateASILoader") || t.Contains("ThirteenAG") || t.Contains(Encoding.GetEncoding(28591).GetString(Encoding.Unicode.GetBytes("Ultimate ASI Loader")));
        }

        // Mods of others that an ASI loader starts.
        List<string> OtherAsi(string renamed) {
            var res = new List<string>();
            foreach (string sub in new[] { "", "scripts", "plugins", "update" }) {
                string d = ForgePath.Join(root, sub);
                if (!Directory.Exists(d) || sub.Length > 0 && AtomicIo.IsLink(d)) continue;
                res.AddRange(ForgePath.Files(d, "*.asi").Where(p => Asi.IsMatch(p) && !Code.IsMatch(Path.GetFileName(p)) && !Uninstall.Same(p, renamed)).Select(p => Path.GetFileName(p)));
            }
            return res;
        }

        // ---- outside the game folder: shortcuts, Mod Forge's own small files, the Linux loader setting

        void Outside() {
            var sys = Uninstall.Sys;
            foreach (string s in sys.Shortcuts(root, lay.Engine)) Goes(s, Shortcuts);
            string reg = sys.PrefixRegistry(root), regBak = reg == null ? null : reg + ".nioh3-setup.bak";
            if (reg != null && File.Exists(regBak)) {
                string now = Latin(reg), text = WithoutOverride(now, Latin(regBak));
                bool loaderLeft = plan.Files.Any(f => f.Fate != UninstallFate.GoesAway && Path.GetFileName(f.Name).Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase));
                if (!loaderLeft && text != now) {
                    byte[] b = Encoding.GetEncoding(28591).GetBytes(text);
                    seen.Add(reg);
                    plan.Files.Add(new UninstallFile { Name = reg, Path = reg, Group = Originals, Why = "Proton's setting for dinput8.dll as it was", Bytes = b.Length, Fate = UninstallFate.GivenBack });
                    using (var sha = System.Security.Cryptography.SHA256.Create())
                        plan.Ops.Add(new UninstallOp { Do = "place", From = regBak, To = reg, Data = b, Sha = BitConverter.ToString(sha.ComputeHash(b)).Replace("-", "").ToLowerInvariant(), Name = reg, Order = 2 });
                }
                if (!loaderLeft) Goes(regBak, Programs);
            }
            string state = sys.StateFolder, snapshots = sys.SnapshotFolder;
            if (snapshots != null && Directory.Exists(snapshots)) Stays(snapshots, Kept, "backups of your saves");
            foreach (string b in sys.BackupFolders(root)) if (Directory.Exists(b)) Stays(b, Kept, "backups of your saves and of replaced files");
            if (state == null || !Directory.Exists(state) || AtomicIo.IsLink(state)) return;
            foreach (string p in Directory.GetFileSystemEntries(state)) {
                string name = Path.GetFileName(p);
                if (Uninstall.Same(p, snapshots)) continue;
                if (name.Equals("coexist-backup", StringComparison.OrdinalIgnoreCase)) Stays(p, Kept, "loader files of other mods that Mod Forge saved");
                else if (Directory.Exists(p)) { if (AtomicIo.IsLink(p)) Stays(p, Kept, "a link"); else if (name == "crashes") Whole(p, Personal, null); else Stays(p, Kept, "not ours"); }
                else Sort(p, Personal);
            }
        }

        static string Latin(string path) { return File.Exists(path) ? File.ReadAllText(path, Encoding.GetEncoding(28591)) : ""; }

        // user.reg with the dinput8 line Setup wrote (tools/setup/setup.py enable_loader) as it was in the copy made before.
        internal static string WithoutOverride(string now, string before) {
            const string key = "[Software\\\\Wine\\\\DllOverrides]", ours = "\"dinput8\"=\"native,builtin\"";
            string had = Override(before, key);
            if (Override(now, key) != ours || had == ours) return now;
            int at = now.IndexOf(ours, now.IndexOf(key, StringComparison.Ordinal), StringComparison.Ordinal);
            int end = at + ours.Length;
            if (had != null) return now.Substring(0, at) + had + now.Substring(end);
            if (end < now.Length && now[end] == '\r') end++;
            if (end < now.Length && now[end] == '\n') end++;
            return now.Substring(0, at) + now.Substring(end);
        }
        static string Override(string text, string key) {
            bool here = false;
            foreach (string line in text.Split('\n').Select(l => l.TrimEnd('\r'))) {
                if (line.StartsWith("[", StringComparison.Ordinal)) here = line.StartsWith(key, StringComparison.Ordinal);
                else if (here && line.StartsWith("\"dinput8\"=", StringComparison.OrdinalIgnoreCase)) return line;
            }
            return null;
        }

        // What an install wrote down (install_mod.py receipt.json), oldest first.
        internal sealed class Receipt {
            public string Folder, Created, ProxyName, ProxySha;
            public Dictionary<string, string> Before = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase), After = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            public HashSet<string> ParkedLoaders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

            internal static List<Receipt> Read(string root, IEnumerable<string> folders) {
                var all = new List<Receipt>();
                foreach (string dir in folders.Where(Directory.Exists))
                    foreach (string d in Directory.GetDirectories(dir)) {
                        string file = Path.Combine(d, "receipt.json");
                        if (!File.Exists(file)) continue;
                        try {
                            var o = new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(File.ReadAllText(file, Encoding.UTF8)) as Dictionary<string, object>;
                            if (o == null || Str(o, "status") != "installed" || !Uninstall.Same(Str(o, "game"), root)) continue;
                            var r = new Receipt { Folder = d, Created = Str(o, "created_utc") };
                            foreach (var op in ((o.ContainsKey("ops") ? o["ops"] as object[] : null) ?? new object[0]).OfType<Dictionary<string, object>>()) {
                                if (Str(op, "after") == null || Str(op, "path") == null) continue;
                                r.Before[Str(op, "path")] = Str(op, "before");
                                r.After[Str(op, "path")] = Str(op, "after");
                            }
                            var proxy = o.ContainsKey("preserved_proxy") ? o["preserved_proxy"] as Dictionary<string, object> : null;
                            if (proxy != null && Regex.IsMatch(Str(proxy, "name") ?? "", @"^(?:(?:cancel|nioh3fps|dinput8Proxy)(?:-\d+)?\.asi|dinput8Hooked\.dll)$")) { r.ProxyName = Str(proxy, "name"); r.ProxySha = Str(proxy, "sha256"); }
                            var parked = o.ContainsKey("parked_loaders") ? o["parked_loaders"] as object[] : null;
                            if (parked != null) foreach (object p in parked) r.ParkedLoaders.Add(Convert.ToString(p, CultureInfo.InvariantCulture));
                            all.Add(r);
                        } catch (IOException) { } catch (UnauthorizedAccessException) { } catch (ArgumentException) { } catch (InvalidOperationException) { } catch (FormatException) { } catch (NotSupportedException) { }
                    }
                return all.OrderBy(r => r.Created, StringComparer.Ordinal).ToList();
            }
            static string Str(Dictionary<string, object> o, string key) { return o.ContainsKey(key) && o[key] != null ? Convert.ToString(o[key], CultureInfo.InvariantCulture) : null; }
        }
    }
}
