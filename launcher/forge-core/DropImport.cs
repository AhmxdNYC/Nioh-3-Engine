using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace Shrine {
    // Files dropped out of an archive program lie in a folder of its own below the temp folder, and it deletes them as soon as the drop has
    // returned; the import runs later. So they get a second name (a hard link: at once, for any size), or where that does not work a copy.
    public sealed partial class DroppedFiles : IDisposable {
        const string Prefix = "nioh3-forge-drop-";
        const long SlowBytes = 32L << 20;
        const int MaxBeside = 200;
        internal static bool NoLinks;  // a test: a disk without hard links

        public IList<string> Paths { get; private set; }
        readonly List<string> folders = new List<string>();
        DroppedFiles() { }

        // To be called while the drop is still going on. `slow` gets what to show before something big is copied. What cannot be kept is
        // passed on as it is: the import says what is wrong with it.
        public static DroppedFiles Keep(IList<string> paths, string gameRoot, Action<string> slow) { return Keep(paths, gameRoot, slow, TempFolders()); }
        internal static DroppedFiles Keep(IList<string> paths, string gameRoot, Action<string> slow, IList<string> temps) {
            var it = new DroppedFiles { Paths = paths.ToList() };
            try {
                var inTemp = new Dictionary<int, string>();
                for (int i = 0; i < it.Paths.Count; i++) {
                    string temp = TempOf(it.Paths[i], temps, gameRoot);
                    if (temp != null) inTemp[i] = temp;
                }
                if (inTemp.Count == 0) return it;
                foreach (string temp in inTemp.Values.Distinct().ToList()) RemoveOld(temp);
                long copied = 0;
                bool told = false;
                // One folder for each folder they come from: files that belong together stay side by side.
                foreach (var from in inTemp.GroupBy(p => Path.GetDirectoryName(Full(it.Paths[p.Key])))) {
                    string to = Path.Combine(it.NewFolder(from.First().Value), PickName(from.Key));
                    Directory.CreateDirectory(to);
                    foreach (var one in from) {
                        string source = Full(it.Paths[one.Key]), target = Path.Combine(to, Path.GetFileName(source));
                        try {
                            Take(source, target, delegate(long size) {
                                copied += size;
                                if (told || copied < SlowBytes || slow == null) return;
                                told = true;
                                slow("Copying from the archive program...");
                            });
                            it.Paths[one.Key] = target;
                        } catch (IOException) { } catch (UnauthorizedAccessException) { }
                    }
                    // What was not dropped but lies beside it, like the other parts of an archive or an .ini: there as before, but never copied.
                    foreach (string beside in Directory.EnumerateFiles(from.Key).Take(MaxBeside)) {
                        string target = Path.Combine(to, Path.GetFileName(beside));
                        if (!File.Exists(target)) Linked(beside, target);
                    }
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return it;
        }

        string NewFolder(string temp) {
            string to = Path.Combine(temp, Prefix + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(to);
            folders.Add(to);
            return to;
        }

        // Files picked together are named after their folder, in the messages and sometimes in the game folder. So ours is called as theirs was,
        // unless that is only a number an archive program made up.
        static readonly string[] MadeUpNames = { "7zO", "7zE", "Rar$", "nioh3-forge-", "shrine-" };
        static string PickName(string folder) {
            string name = Path.GetFileName(folder);
            return string.IsNullOrEmpty(name) || name[0] == '.' || MadeUpNames.Any(m => name.StartsWith(m, StringComparison.OrdinalIgnoreCase)) ? Library.UnnamedPick : name;
        }

        static string Full(string path) { return Path.GetFullPath(path).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar); }

        static IList<string> TempFolders() {
            var list = new List<string> { Path.GetTempPath() };
            if (ForgePath.Windows) list.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Temp"));
            else {
                string cache = Environment.GetEnvironmentVariable("XDG_CACHE_HOME");
                list.AddRange(new[] { "/tmp", "/var/tmp", Path.IsPathRooted(cache ?? "") ? cache : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".cache") });
            }
            return list.Where(Path.IsPathRooted).Select(Full).Distinct().ToList();
        }

        // The temp folder this one is in, in a folder of some program. Right in the temp folder nobody clears it at once.
        static string TempOf(string path, IList<string> temps, string gameRoot) {
            try {
                string full = Full(path), parent = Path.GetDirectoryName(full);
                if (parent == null || !File.Exists(full) && !Directory.Exists(full) || AtomicIo.IsLink(full) || gameRoot != null && EngineLayout.Inside(gameRoot, full)) return null;
                return temps.FirstOrDefault(t => ForgePath.Below(t, parent) && !ForgePath.Same(t, parent));
            } catch (ArgumentException) { } catch (NotSupportedException) { } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return null;
        }

        static void Take(string source, string target, Action<long> copies) {
            if (!Directory.Exists(source)) {
                if (Linked(source, target)) return;
                copies(new FileInfo(source).Length);
                File.Copy(source, target);
                return;
            }
            Directory.CreateDirectory(target);
            foreach (string inside in Directory.EnumerateFileSystemEntries(source))
                if (!AtomicIo.IsLink(inside)) Take(inside, Path.Combine(target, Path.GetFileName(inside)), copies);
        }

        static bool Linked(string source, string target) {
            if (NoLinks) return false;
            try {
                if (ForgePath.Windows) return (File.GetAttributes(source) & (FileAttributes.ReadOnly | FileAttributes.ReparsePoint)) == 0 && CreateHardLinkW(target, source, IntPtr.Zero);  // read-only: its second name could not be deleted
                return !AtomicIo.IsLink(source) && link(System.Text.Encoding.UTF8.GetBytes(source + "\0"), System.Text.Encoding.UTF8.GetBytes(target + "\0")) == 0;
            } catch (IOException) { return false; } catch (UnauthorizedAccessException) { return false; }
        }
        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode, SetLastError = true)]
        static extern bool CreateHardLinkW(string name, string there, IntPtr security);
        [System.Runtime.InteropServices.DllImport("libc")] static extern int link(byte[] there, byte[] name);

        // Of a Mod Forge that ended before its import did.
        static void RemoveOld(string temp) {
            foreach (string old in Directory.GetDirectories(temp, Prefix + "*"))
                try { if (Directory.GetLastWriteTimeUtc(old) < DateTime.UtcNow.AddDays(-1)) Remove(old); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        static void Remove(string folder) {
            if (!Directory.Exists(folder) || AtomicIo.IsLink(folder)) return;
            if (ForgePath.Windows)
                foreach (string file in Directory.GetFiles(folder, "*", SearchOption.AllDirectories))
                    if ((File.GetAttributes(file) & FileAttributes.ReadOnly) != 0) File.SetAttributes(file, FileAttributes.Normal);  // a copy
            Directory.Delete(folder, true);
        }

        public void Dispose() {
            foreach (string folder in folders) try { Remove(folder); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            folders.Clear();
        }
    }

    // What one drop did. Errors are real refusals (safety rules); Soft lines are notes that never block an import.
    public sealed partial class DropResult {
        public int Ok;     // items of the drop
        public int Mods;   // what was in them: one item can hold several
        public bool AnyAutoFix;
        public string LastNote;
        public readonly List<string> Notes = new List<string>();
        public readonly List<string> Soft = new List<string>();
        public readonly List<string> Errors = new List<string>();
        public readonly List<string> AddedAsi = new List<string>();
    }

    // Drag-and-drop of any mod layout. Recognised packs (skins, Skill Mod, proxy, overlay, plugins, multi-mod) keep their
    // own importers. Anything else is mirrored into the game folder as laid out in the pack: every file type is accepted.
    // Safety rules for every placed file:
    //   - never leaves the game folder (no "..", rooted or link paths; links are skipped);
    //   - an existing different file is moved to shrine-import-backup-<time>\ first (the game's .exe files are never replaced);
    //   - your own config/text files that already exist (.ini .yaml .cfg .txt ...) are kept, not replaced;
    //   - .asi and plugins\*.dll land off (.shrine-off); an update keeps the on/off state;
    //   - only one Ultimate ASI Loader is kept; nothing from a drop is ever run.
    public sealed partial class Library {
        public const string ImportBackupPrefix = "shrine-import-backup-";
        internal const string UnnamedPick = "Selection";
        internal const int MaxDropFiles = 20000;
        internal const long MaxDropBytes = 4L * 1024 * 1024 * 1024;

        // Types Mod Forge knows what to do with or that are plainly mod data/docs. Anything else is copied with a soft note.
        static readonly HashSet<string> KnownTypes = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".asi", ".dll", ".ini", ".txt", ".md", ".json", ".yaml", ".yml", ".toml", ".cfg", ".conf", ".xml", ".csv", ".log",
            ".lua", ".py", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".dds", ".tga", ".pdf", ".html", ".htm", ".url",
            ".fx", ".fxh", ".addon", ".addon64", ".g1m", ".g1t", ".g1ts", ".g1a", ".g2a", ".fdata", ".rdb", ".ktid", ".kidsobjdb",
            ".wav", ".ogg", ".mp3", ".srsa", ".srst", ".ktsl2asbin", ".ktsl2stbin", ".txtm", ".default"
        };
        // Copied like anything else; called out so nobody thinks Mod Forge ran them.
        static readonly HashSet<string> ProgramTypes = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".exe", ".bat", ".cmd", ".ps1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".msi", ".scr", ".com", ".reg", ".lnk", ".sh", ".jar"
        };
        // Files a player edits. An existing copy is kept (unless its name says it is a default).
        static readonly HashSet<string> KeepExistingTypes = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".ini", ".yaml", ".yml", ".toml", ".cfg", ".conf", ".txt", ".md"
        };
        static readonly HashSet<string> JunkNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".DS_Store", "Thumbs.db", "desktop.ini"
        };
        static readonly string[] RootLoaderNames = { "dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "d3d12.dll" };

        // ---- the drop dispatcher (ModsView.Import is a thin UI wrapper around this) -------------------------------
        public DropResult ImportDrop(string[] paths, bool autoFixLoader) {
            var r = new DropResult();
            if (paths == null || paths.Length == 0) return r;
            ActivityLog.Record(Root, "DROP", paths.Length + " item(s): " + string.Join(", ", paths.Select(p => {
                string n = Path.GetFileName((p ?? "").TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
                try { return Directory.Exists(p) ? n + "\\" : File.Exists(p) ? n + " (" + new FileInfo(p).Length / 1024 + " KB)" : n + " (missing)"; } catch { return n; }
            }).Take(20).ToArray()) + (paths.Length > 20 ? ", ..." : "") + "; auto-fix " + (autoFixLoader ? "on" : "off"));
            string staged = null;
            paths = RarFile.WithoutLaterParts(paths);
            try {
                string[] items = GroupSelection(TakeTrials(paths, r), out staged);
                var handledDirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (string path in items) {
                    string dropName = Path.GetFileName(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
                    int before = r.Ok, asis = r.AddedAsi.Count, inPack = 1;
                    try {
                        if (File.Exists(path) && path.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
                            && handledDirs.Contains(Path.GetDirectoryName(Path.GetFullPath(path)) ?? ""))
                            continue;
                        if (RdbSkins.IsYumiaInjectorTool(path)) {
                            r.Notes.Add(dropName + " — You don't need yumia_mod_insert_into_rdb.exe! Mod Forge patches Nioh 3's RDB natively & reversibly. Just drop the outfit .zip/.rar/.7z or folder here.");
                            r.AnyAutoFix = true;
                            continue;
                        }
                        if (AudioMods.IsAudioManagerTool(path)) {
                            string note = AudioMods.AudioManagerToolNote(dropName);
                            r.LastNote = note;
                            r.Notes.Add(note);
                            r.AnyAutoFix = true;
                            continue;
                        }
                        int rdbAudioTracks;
                        if (AudioMods.LooksLikeRdbAudioPack(path, out rdbAudioTracks)) {
                            string note = AudioMods.RdbAudioPackNote(dropName, rdbAudioTracks);
                            r.LastNote = note;
                            r.Notes.Add(note);
                            r.AnyAutoFix = true;
                            continue;
                        }
                        if (AudioMods.LooksLikeAudioModPack(path)) {
                            var audioRes = AudioMods.ImportAudioModPack(Root, path);
                            r.LastNote = audioRes.Message;
                            r.AnyAutoFix = true;
                            r.Notes.Add(audioRes.DisplayName + " (Audio mod — added to mods\\, starts Off): " + audioRes.Message);
                            ActivityLog.Record(Root, "AUDIO_IMPORT", audioRes.Folder + " banks=" + audioRes.BankCount + " loader=" + (audioRes.HasLooseLoader ? "yes" : "no"));
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikeSkinPack(path)) {
                            var skinRes = ImportSkinPack(path);
                            r.LastNote = skinRes.Message;
                            r.AnyAutoFix = true;
                            if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                            r.Notes.Add(skinRes.DisplayName + " (Outfit / Skin — added to Skins, starts Off): " + skinRes.Message);
                            ActivityLog.Record(Root, "SKIN_IMPORT", skinRes.Slug + " kind=" + skinRes.Kind + " assets=" + skinRes.AssetCount);
                            r.Ok++;
                            continue;
                        }
                        SkinImportResult fromNioh2;
                        Nioh2Convert.Report converted;
                        if (TryImportNioh2(path, out fromNioh2, out converted)) {
                            r.LastNote = converted.Text();
                            r.Notes.Add(fromNioh2.DisplayName + " (" + Nioh2Convert.NameOf(converted.Game) + " outfit, " + Nioh2Convert.Label + " — added to Skins, starts Off): " + converted.Text());
                            ActivityLog.Record(Root, "NIOH2_CONVERT", fromNioh2.Slug + " game=" + converted.Game + " size=" + converted.Size.ToString(System.Globalization.CultureInfo.InvariantCulture) + " sex=" + converted.Sex + " " + string.Join(" ", converted.Pieces.Select(p => p.Slot + "=0x" + p.Target.Model.ToString("X8") + ":" + p.Points).ToArray())
                                + " left=" + converted.LeftOut.Count + " missing=" + converted.Missing.Count);
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikeSkillPack(path)) {
                            if (!autoFixLoader) {
                                r.Errors.Add(dropName + " — Auto-fix ASI / dinput8 is Off (turn it On to auto-configure Skill Mod loader DLLs).");
                                continue;
                            }
                            string note = ImportSkillPack(path, r.Soft);
                            r.LastNote = note;
                            r.AnyAutoFix = true;
                            r.Notes.Add(dropName + " (Skill Mod pack — auto-configured): " + note);
                            ActivityLog.Record(Root, "MOD_IMPORT", "SkillPack: " + dropName + " -> " + note);
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikeProxyModPack(path)) {
                            if (!autoFixLoader) {
                                r.Errors.Add(dropName + " — Auto-fix ASI / dinput8 is Off (standalone dinput8.dll left untouched; turn Auto-fix On to convert to .asi).");
                                continue;
                            }
                            string note = ImportProxyModPack(path);
                            r.LastNote = note;
                            r.AnyAutoFix = true;
                            if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                            r.Notes.Add(dropName + " (standalone dinput8.dll proxy — auto-fixed to avoid overwriting your ASI loader): " + note);
                            ActivityLog.Record(Root, "MOD_IMPORT", "ProxyPack: " + dropName + " -> " + note);
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikeGraphicsOverlayPack(path)) {
                            string note = ImportGraphicsOverlayPack(path, autoFixLoader);
                            r.LastNote = note;
                            r.AnyAutoFix = true;
                            if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                            r.Notes.Add(dropName + " (Graphics overlay — configured for coexistence): " + note);
                            ActivityLog.Record(Root, "OVERLAY_IMPORT", dropName + " -> " + note);
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikePluginPack(path)) {
                            string note = ImportPluginPack(path, out inPack);
                            r.LastNote = note;
                            r.AnyAutoFix = true;
                            r.Notes.Add(dropName + " (Plugin pack — auto-routed to plugins\\): " + note);
                            ActivityLog.Record(Root, "MOD_IMPORT", "PluginPack: " + dropName + " -> " + note);
                            r.Ok++;
                            continue;
                        }
                        if (LooksLikeMultiModPack(path)) {
                            string note = ImportModPack(path, out inPack);
                            r.LastNote = note;
                            r.AnyAutoFix = true;
                            r.Notes.Add(dropName + " (Mod Pack — grouped as a collapsible pack): " + note);
                            ActivityLog.Record(Root, "MOD_IMPORT", "ModPack: " + dropName + " -> " + note);
                            r.Ok++;
                            continue;
                        }
                        if (IsSingleAsiDrop(path)) {
                            string added = Import(path);
                            r.AddedAsi.Add(added);
                            ActivityLog.Record(Root, "MOD_IMPORT", added);
                            r.Ok++;
                            continue;
                        }
                        // Any other layout or file type: mirror it into the game folder.
                        string loose = ImportLoose(path, r);
                        r.LastNote = loose;
                        r.Notes.Add(dropName + " (copied as laid out in the pack): " + loose);
                        ActivityLog.Record(Root, "MOD_IMPORT", "Loose: " + dropName + " -> " + loose);
                        r.Ok++;
                    } catch (Exception error) {
                        r.Errors.Add(dropName + " — " + error.Message);
                    } finally {
                        if (r.Ok > before) r.Mods += Math.Max(inPack, r.AddedAsi.Count - asis);
                    }
                }
            } finally {
                if (staged != null) DeleteCreated(staged);
                LogDropResult(r);
            }
            return r;
        }

        // One line per refusal and per skipped/soft-noted file (capped), then the totals.
        void LogDropResult(DropResult r) {
            try {
                foreach (string e in r.Errors.Take(30)) ActivityLog.Record(Root, "IMPORT_REJECT", e);
                foreach (string n in r.Soft.Take(30)) ActivityLog.Record(Root, "IMPORT_SKIP", n);
                foreach (string n in r.Notes.Take(10)) ActivityLog.Record(Root, "IMPORT_NOTE", n);
                ActivityLog.Record(Root, "IMPORT_RESULT", "ok=" + r.Ok + " errors=" + r.Errors.Count + " skipped/notes=" + r.Soft.Count
                    + (r.AddedAsi.Count > 0 ? " asi=" + string.Join(",", r.AddedAsi.Take(10).ToArray()) : "")
                    + (r.Errors.Count > 30 || r.Soft.Count > 30 ? " (more lines left out)" : ""));
            } catch { }
        }

        static bool IsSingleAsiDrop(string path) {
            if (!File.Exists(path)) return false;
            if (path.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)) return true;
            if (!path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) return false;
            try {
                using (var zip = ZipFile.OpenRead(path)) {
                    var files = zip.Entries.Where(e => e.Name.Length > 0 && !IsJunkRel(e.FullName.Replace('\\', '/'))).ToList();
                    return files.Count == 1 && files[0].Name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase);
                }
            } catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
        }

        // Several items picked from one extracted folder (e.g. dinput8.dll + Nioh3SkillMod.asi + README.txt + Nioh3SkillMod\)
        // are one mod: stage them together so they are judged as the pack they came from. Only when the pick has loose
        // non-.asi, non-archive files, so dropping several .asi files or several outfit zips/folders keeps working per item.
        string[] GroupSelection(string[] paths, out string staged) {
            staged = null;
            if (paths.Length < 2) return paths;
            string[] full;
            try {
                full = paths.Select(p => Path.GetFullPath(p.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar))).ToArray();
            } catch { return paths; }
            string parent = Path.GetDirectoryName(full[0]);
            if (string.IsNullOrEmpty(parent)) return paths;
            if (!full.All(p => string.Equals(Path.GetDirectoryName(p), parent, StringComparison.OrdinalIgnoreCase))) return paths;
            if (IsAtOrUnderRoot(parent) || IsAtOrUnderPath(Root, parent)) return paths;
            if (full.Any(p => IsLink(p) || (!File.Exists(p) && !Directory.Exists(p)))) return paths;
            bool loose = full.Any(p => File.Exists(p) && !p.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)
                && !RdbSkins.IsSupportedArchive(p) && !RdbSkins.IsYumiaInjectorTool(p));
            if (!loose) return paths;
            staged = Path.Combine(Path.GetTempPath(), "shrine-sel-" + Guid.NewGuid().ToString("N"));
            string folder = Path.GetFileName(parent);
            if (string.IsNullOrEmpty(folder) || folder.IndexOfAny(ForgePath.BadNameChars) >= 0) folder = UnnamedPick;
            string inner = Path.Combine(staged, folder);
            try {
                Directory.CreateDirectory(inner);
                foreach (string p in full) {
                    string dest = Path.Combine(inner, Path.GetFileName(p));
                    if (Directory.Exists(p)) { CopyTree(p, dest); continue; }
                    if (new FileInfo(p).Length > MaxBytes) throw new IOException("Choose a mod between 1 byte and 256 MB.");
                    File.Copy(p, dest, false);
                }
            } catch {
                DeleteCreated(staged);
                staged = null;
                return paths;
            }
            return new[] { inner };
        }

        bool IsAtOrUnderRoot(string path) { return IsAtOrUnderPath(path, Root) || IsAtOrUnderPath(path, EngineLayout.Of(Root).Mods); }

        static bool IsAtOrUnderPath(string path, string baseDir) {
            string p = Path.GetFullPath(path).TrimEnd(Path.DirectorySeparatorChar);
            string b = Path.GetFullPath(baseDir).TrimEnd(Path.DirectorySeparatorChar);
            return p.Equals(b, StringComparison.OrdinalIgnoreCase)
                || p.StartsWith(b + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
        }

        // ---- the generic mirror ----------------------------------------------------------------------------------
        // A dropped archive's top level is the game folder (one wrapper folder around game-root files is stripped).
        // A dropped folder with game-root files (.asi, a loader, plugins\ with dlls ...) is the game folder too;
        // any other folder lands as itself (dropping "Nioh3SkillMod" gives <game>\Nioh3SkillMod\...). A lone file goes to the game folder.
        public string ImportLoose(string path, DropResult r) {
            if (string.IsNullOrWhiteSpace(path)) throw new IOException("Drop a mod file.");
            path = Path.GetFullPath(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
            if (IsLink(path)) throw new IOException("Links are not imported.");
            if (IsAtOrUnderRoot(path) || IsAtOrUnderPath(Root, path)) throw new IOException("Drop the mod from outside the game folder.");
            string owned = null;
            try {
                string srcBase, prefix = "";
                List<string> files;
                string label = Path.GetFileName(path);
                if (File.Exists(path)) {
                    if (RdbSkins.IsSupportedArchive(path)) {
                        owned = Path.Combine(Path.GetTempPath(), "shrine-loose-" + Guid.NewGuid().ToString("N"));
                        RdbSkins.ExtractArchiveSafe(path, owned);
                        srcBase = UnwrapToGameRoot(owned);
                        files = ListFiles(srcBase);
                    } else {
                        srcBase = Path.GetDirectoryName(path);
                        files = new List<string> { path };
                    }
                } else if (Directory.Exists(path)) {
                    string unwrapped = UnwrapToGameRoot(path);
                    if (HasGameRootMarker(unwrapped)) srcBase = unwrapped;
                    else { srcBase = path; prefix = Path.GetFileName(path); }
                    files = ListFiles(srcBase);
                } else {
                    throw new IOException("Drop a mod file.");
                }
                return Mirror(srcBase, files, prefix, label, r != null ? r.Soft : new List<string>(), r != null ? r.AddedAsi : null);
            } finally {
                if (owned != null) DeleteCreated(owned);
            }
        }

        static List<string> ListFiles(string dir) {
            var list = new List<string>();
            var stack = new Stack<string>();
            stack.Push(dir);
            while (stack.Count > 0) {
                string d = stack.Pop();
                foreach (string f in Directory.GetFiles(d)) {
                    list.Add(f);
                    if (list.Count > MaxDropFiles) throw new IOException("That drop has more than " + MaxDropFiles + " files. It does not look like one mod.");
                }
                foreach (string s in Directory.GetDirectories(d)) {
                    if (IsLink(s)) { list.Add(s); continue; }   // reported as a skipped link
                    stack.Push(s);
                }
            }
            list.Sort(StringComparer.OrdinalIgnoreCase);
            return list;
        }

        static bool IsJunkRel(string rel) {
            string[] parts = rel.Split('/');
            if (parts.Any(p => p.Equals("__MACOSX", StringComparison.OrdinalIgnoreCase))) return true;
            return JunkNames.Contains(parts[parts.Length - 1]);
        }

        // Game-root content: an .asi, an ASI/proxy loader dll, Nioh3.exe, plugins\ or scripts\ or update\ holding .asi/.dll,
        // Mods\ Performance\ UI\ holding module dlls, or reshade-shaders\.
        static bool HasGameRootMarker(string dir) {
            try {
                foreach (string f in Directory.GetFiles(dir)) {
                    string n = Path.GetFileName(f);
                    if (n.EndsWith(".asi", StringComparison.OrdinalIgnoreCase) || n.Equals("Nioh3.exe", StringComparison.OrdinalIgnoreCase)
                        || RootLoaderNames.Any(l => l.Equals(n, StringComparison.OrdinalIgnoreCase)))
                        return true;
                }
                foreach (string s in Directory.GetDirectories(dir)) {
                    if (IsLink(s)) continue;
                    string n = Path.GetFileName(s);
                    if (n.Equals("reshade-shaders", StringComparison.OrdinalIgnoreCase)) return true;
                    if (n.Equals("plugins", StringComparison.OrdinalIgnoreCase) || n.Equals("scripts", StringComparison.OrdinalIgnoreCase)
                        || n.Equals("update", StringComparison.OrdinalIgnoreCase)) {
                        if (ForgePath.Files(s, "*.asi").Length > 0 || ForgePath.Files(s, "*.dll").Length > 0) return true;
                    }
                    if (ModuleDirs.Any(m => m.Equals(n, StringComparison.OrdinalIgnoreCase))) {
                        foreach (string mod in Directory.GetDirectories(s))
                            if (!IsLink(mod) && ForgePath.Files(mod, "*.dll").Length > 0) return true;
                    }
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return false;
        }

        // Strip lone wrapper folders (up to 4 deep) when they lead to game-root content; otherwise keep the layout as is.
        static string UnwrapToGameRoot(string dir) {
            string cur = dir;
            for (int depth = 0; depth < 5; depth++) {
                if (HasGameRootMarker(cur)) return cur;
                var files = Directory.GetFiles(cur).Where(f => !JunkNames.Contains(Path.GetFileName(f))).ToArray();
                var subs = Directory.GetDirectories(cur).Where(s => !IsLink(s) && !Path.GetFileName(s).Equals("__MACOSX", StringComparison.OrdinalIgnoreCase)).ToArray();
                if (files.Length != 0 || subs.Length != 1) break;
                cur = subs[0];
            }
            return HasGameRootMarker(cur) ? cur : dir;
        }

        enum Placed { Added, Updated, Same, Kept, Skipped }

        internal sealed class MirrorJournal {
            public readonly List<string> Created = new List<string>();
            public readonly List<string> CreatedDirs = new List<string>();
            public readonly List<KeyValuePair<string, string>> Moved = new List<KeyValuePair<string, string>>();  // original -> backup
            readonly List<KeyValuePair<string, byte[]>> before = new List<KeyValuePair<string, byte[]>>();  // a list of ours -> its text, null = there was none
            public string BackupDir;
            public string LoaderPlaced;
            public void Remember(string path) { before.Add(new KeyValuePair<string, byte[]>(path, File.Exists(path) ? File.ReadAllBytes(path) : null)); }
            public void Rollback() {
                for (int i = Created.Count - 1; i >= 0; i--) DeleteCreated(Created[i]);
                for (int i = Moved.Count - 1; i >= 0; i--) {
                    try { if (!File.Exists(Moved[i].Key)) File.Move(Moved[i].Value, Moved[i].Key); } catch { }
                }
                foreach (var f in before) {
                    try {
                        if (IsLink(f.Key)) continue;
                        if (f.Value == null) File.Delete(f.Key); else File.WriteAllBytes(f.Key, f.Value);
                    } catch (IOException) { } catch (UnauthorizedAccessException) { }
                }
                for (int i = CreatedDirs.Count - 1; i >= 0; i--) {
                    try { if (Directory.Exists(CreatedDirs[i]) && !Directory.EnumerateFileSystemEntries(CreatedDirs[i]).Any()) Directory.Delete(CreatedDirs[i]); } catch { }
                }
                if (BackupDir != null) DeleteEmpty(BackupDir);
            }

            // A backup that could not be put back is the only copy: a folder with a file in it stays.
            static void DeleteEmpty(string dir) {
                try {
                    if (!Directory.Exists(dir) || IsLink(dir)) return;
                    foreach (string sub in Directory.GetDirectories(dir)) DeleteEmpty(sub);
                    if (!Directory.EnumerateFileSystemEntries(dir).Any()) Directory.Delete(dir);
                } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
        }

        // Places every file of a pack under the game folder. Returns the summary sentence; soft notes go to `soft`.
        // What a drop has in its mods\ folder: modules (manifest.ini / .dll) are ours and go into Mods; the rest is for the Loose File Loader,
        // which reads <game>\mods itself. On Windows that is one folder, and the drop is one kind or the other.
        Func<string, bool> looseMods = rel => false;

        internal static Func<string, bool> LooseFiles(IEnumerable<string> drop, bool perFolder) {
            Func<string, string> folder = rel => {  // "mods/X/a/b" -> "X", "mods/a" -> ""
                string[] part = rel.Split('/');
                return perFolder && part.Length > 2 ? part[1] : "";
            };
            Func<string, bool> inMods = rel => rel != null && rel.StartsWith("mods/", StringComparison.OrdinalIgnoreCase);
            var modules = new HashSet<string>(drop.Where(r => inMods(r) && (r.EndsWith("/" + ManifestFile, StringComparison.OrdinalIgnoreCase) || r.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)))
                .Select(folder), StringComparer.OrdinalIgnoreCase);
            return rel => inMods(rel) && !modules.Contains(folder(rel));
        }

        // Whatever the drop calls the folder: the game asks for exactly these two names, and with both there (Linux) they are different
        // folders. With one there, ForgePath.Join takes that one.
        internal static string ModsName(string destRel, bool loose) {
            return destRel.StartsWith("mods/", StringComparison.OrdinalIgnoreCase) ? (loose ? "mods" : "Mods") + destRel.Substring(4) : destRel;
        }

        string Mirror(string srcBase, List<string> files, string prefix, string label, List<string> soft, List<string> addedSwitchable) {
            var j = new MirrorJournal();
            looseMods = LooseFiles(files.Select(f => string.IsNullOrEmpty(prefix) ? RelUnder(srcBase, f) : prefix + "/" + RelUnder(srcBase, f)).ToList(), !ForgePath.Windows);
            j.BackupDir = EngineLayout.At(Root, ImportBackupPrefix + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture));
            if (Directory.Exists(j.BackupDir)) j.BackupDir += "-" + Guid.NewGuid().ToString("N").Substring(0, 6);
            int added = 0, updated = 0, same = 0, kept = 0;
            var skipped = new List<string>();
            var keptNames = new List<string>();
            var unknown = new SortedDictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            var programs = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            var movedUp = new List<string>();
            long total = 0;
            List<string> brought = new List<string>(), mods = new List<string>();
            try {
                foreach (string file in files) {
                    string rel = RelUnder(srcBase, file);
                    if (rel == null || IsJunkRel(rel)) continue;
                    if (IsLink(file)) { skipped.Add(rel + " (link)"); continue; }
                    var info = new FileInfo(file);
                    if (info.Length > MaxBytes) { skipped.Add(rel + " (over 256 MB)"); continue; }
                    total += info.Length;
                    if (total > MaxDropBytes) throw new IOException("That drop is larger than 4 GB. It does not look like one mod.");
                    string destRel = string.IsNullOrEmpty(prefix) ? rel : prefix + "/" + rel;
                    string why;
                    Placed res = PlaceFile(file, destRel, j, soft, addedSwitchable, movedUp, out why);
                    switch (res) {
                        case Placed.Added: added++; break;
                        case Placed.Updated: updated++; break;
                        case Placed.Same: same++; break;
                        case Placed.Kept: kept++; keptNames.Add(destRel); break;
                        default: skipped.Add(destRel + " (" + why + ")"); break;
                    }
                    if (res != Placed.Skipped) {
                        if (destRel.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)) mods.Add(ForgePath.Name(destRel));
                        else brought.Add(ModsName(destRel, looseMods(destRel)));
                    }
                    if (res == Placed.Added || res == Placed.Updated) {
                        string ext = Path.GetExtension(file);
                        if (ProgramTypes.Contains(ext)) programs.Add(ext.ToLowerInvariant());
                        else if (!KnownTypes.Contains(ext)) {
                            string key = string.IsNullOrEmpty(ext) ? "(no extension)" : ext.ToLowerInvariant();
                            int n; unknown.TryGetValue(key, out n); unknown[key] = n + 1;
                        }
                    }
                }
                if (added + updated + same + kept == 0)
                    throw new IOException(skipped.Count > 0 ? "Nothing in it could be placed safely: " + skipped[0] + "." : "It has no files.");
                AlsoBrought(brought, mods);
            } catch {
                j.Rollback();
                throw;
            }

            if (unknown.Count > 0)
                soft.Add(label + ": copied file types Mod Forge has no special handling for, laid out as in the pack ("
                    + string.Join(", ", unknown.Select(kv => kv.Key + (kv.Value > 1 ? " ×" + kv.Value : "")).ToArray()) + ").");
            if (programs.Count > 0)
                soft.Add(label + ": includes program/script files (" + string.Join(", ", programs.ToArray()) + "). They were copied only; Mod Forge never runs them.");
            if (movedUp.Count > 0)
                soft.Add(label + ": " + string.Join(", ", movedUp.ToArray()) + " placed next to Nioh3.exe so it can be switched on here.");
            if (keptNames.Count > 0)
                soft.Add(label + ": kept your existing " + Shorten(keptNames) + " (the pack's copy was not applied).");
            if (skipped.Count > 0)
                soft.Add(label + ": left out " + Shorten(skipped) + ".");

            var parts = new List<string>();
            if (added > 0) parts.Add(added + " new file" + (added == 1 ? "" : "s"));
            if (updated > 0) parts.Add(updated + " updated (old copies in " + Path.GetFileName(j.BackupDir) + ")");
            if (same > 0) parts.Add(same + " already up to date");
            if (kept > 0) parts.Add(kept + " of your own kept");
            string sentence = "Placed in the game folder: " + string.Join(", ", parts.ToArray()) + ".";
            if (addedSwitchable != null && addedSwitchable.Count > 0) sentence += " New mods start off until you turn them on.";
            return sentence;
        }

        static string Shorten(List<string> items) {
            if (items.Count <= 3) return string.Join(", ", items.ToArray());
            return string.Join(", ", items.Take(3).ToArray()) + " and " + (items.Count - 3) + " more";
        }

        static string RelUnder(string baseDir, string file) {
            string b = Path.GetFullPath(baseDir).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string f = Path.GetFullPath(file);
            if (!f.StartsWith(b, StringComparison.OrdinalIgnoreCase)) return null;
            return f.Substring(b.Length).Replace('\\', '/');
        }

        // Resolves a pack-relative path under the game folder, or null when it would leave it or uses a reserved name.
        string SafeDest(string destRel) {
            if (string.IsNullOrEmpty(destRel) || destRel.StartsWith("/") || destRel.IndexOf(':') >= 0) return null;
            string[] parts = destRel.Split('/');
            foreach (string p in parts) {
                if (p.Length == 0 || p == "." || p == ".." || p.IndexOfAny(ForgePath.BadNameChars) >= 0) return null;
                if (p.EndsWith(".", StringComparison.Ordinal) || p.EndsWith(" ", StringComparison.Ordinal)) return null;
                if (System.Text.RegularExpressions.Regex.IsMatch(p, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\..*)?$", System.Text.RegularExpressions.RegexOptions.IgnoreCase)) return null;
            }
            bool loose = looseMods(destRel);
            string rel = ModsName(destRel, loose);
            string full = Path.GetFullPath(loose ? ForgePath.Join(Root, rel) : EngineLayout.At(Root, rel.Replace('/', Path.DirectorySeparatorChar)));
            if (!EngineLayout.Inside(Root, full)) return null;
            string root = Root.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (!full.StartsWith(root, StringComparison.OrdinalIgnoreCase)) root = EngineLayout.Of(Root).Mods + Path.DirectorySeparatorChar;
            // no link anywhere between the game folder and the target
            string walk = Path.GetDirectoryName(full);
            while (walk != null && walk.Length >= root.Length) {
                if (Directory.Exists(walk) && IsLink(walk)) return null;
                walk = Path.GetDirectoryName(walk);
            }
            return full;
        }

        Placed PlaceFile(string src, string destRel, MirrorJournal j, List<string> soft, List<string> addedSwitchable, List<string> movedUp, out string why) {
            why = null;
            string name = destRel.Substring(destRel.LastIndexOf('/') + 1);
            string dirRel = destRel.Length > name.Length ? destRel.Substring(0, destRel.Length - name.Length - 1) : "";
            string ext = Path.GetExtension(name);

            if (ext.Equals(".asi", StringComparison.OrdinalIgnoreCase)) {
                try { Validate(name); } catch (IOException) { why = "not a valid .asi name"; return Placed.Skipped; }
                Placed p = PlaceSwitchable(src, EngineLayout.At(Root, name), destRel, j, out why);
                if (p == Placed.Added && addedSwitchable != null) addedSwitchable.Add(name);
                if ((p == Placed.Added || p == Placed.Updated) && dirRel.Length > 0) movedUp.Add(destRel);
                return p;
            }

            string dest = SafeDest(destRel);
            if (dest == null) { why = "path leaves the game folder"; return Placed.Skipped; }

            if (dirRel.Length == 0 && ext.Equals(".dll", StringComparison.OrdinalIgnoreCase)
                && new[] { "dinput8.dll", "winmm.dll", "version.dll" }.Any(l => l.Equals(name, StringComparison.OrdinalIgnoreCase))) {
                byte[] bytes = File.ReadAllBytes(src);
                if (IsUltimateLoader(bytes)) return PlaceLoader(bytes, name, j, soft, out why);
            }

            if (dirRel.Equals("plugins", StringComparison.OrdinalIgnoreCase) && ext.Equals(".dll", StringComparison.OrdinalIgnoreCase)) {
                try { ValidatePlugin(name); } catch (IOException) { why = "not a valid plugin name"; return Placed.Skipped; }
                byte[] bytes = File.ReadAllBytes(src);
                if (IsUltimateLoader(bytes)) { why = "a second ASI loader is not needed"; return Placed.Skipped; }
                Placed p = PlaceSwitchable(src, dest, destRel, j, out why);
                if (p == Placed.Added && addedSwitchable != null) addedSwitchable.Add(PluginPrefix + name);
                return p;
            }

            return PlaceGeneric(src, dest, destRel, j, out why);
        }

        // The Ultimate ASI Loader: keep the one already there (any name), else use the first free of dinput8/winmm/version.
        Placed PlaceLoader(byte[] bytes, string name, MirrorJournal j, List<string> soft, out string why) {
            why = null;
            if (j.LoaderPlaced != null) return Placed.Same;
            var have = ModCompat.ScanUalLoaders(Root);
            if (have.Count > 0) {
                j.LoaderPlaced = have[0];
                return Placed.Same;   // any UAL version loads the new .asi; a second copy would load every .asi twice
            }
            string dest;
            try { dest = LoaderDestination(); } catch (IOException e) { why = e.Message; return Placed.Skipped; }
            if (dest == null) return Placed.Same;
            string full = EngineLayout.At(Root, dest);
            WriteNew(full, bytes);
            j.Created.Add(full);
            j.LoaderPlaced = dest;
            if (!dest.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase))
                soft.Add("The pack's ASI loader was placed as " + dest + " because dinput8.dll belongs to another mod (kept as is).");
            return Placed.Added;
        }

        // .asi / plugins\*.dll: new ones land off; an existing one is updated in place and keeps its on/off state.
        Placed PlaceSwitchable(string src, string active, string destRel, MirrorJournal j, out string why) {
            why = null;
            string parked = active + Parked;
            bool on = File.Exists(active), off = File.Exists(parked);
            if (Directory.Exists(active) || Directory.Exists(parked)) { why = "a folder has that name"; return Placed.Skipped; }
            if (on && off) { why = "both the on and off copies exist; resolve that conflict first"; return Placed.Skipped; }
            string target = on ? active : parked;
            if (!on && !off) {
                EnsureDir(Path.GetDirectoryName(parked), j);
                File.Copy(src, parked, false);
                j.Created.Add(parked);
                return Placed.Added;
            }
            if (IsLink(target)) { why = "link left alone"; return Placed.Skipped; }
            if (SameBytes(src, target)) return Placed.Same;
            BackupExisting(target, destRel + (on ? "" : Parked), j);
            File.Copy(src, target, false);
            j.Created.Add(target);
            return Placed.Updated;
        }

        Placed PlaceGeneric(string src, string dest, string destRel, MirrorJournal j, out string why) {
            why = null;
            string name = Path.GetFileName(dest);
            string ext = Path.GetExtension(name);
            if (Directory.Exists(dest)) { why = "a folder has that name"; return Placed.Skipped; }
            if (!File.Exists(dest)) {
                if (name.Equals("Nioh3.exe", StringComparison.OrdinalIgnoreCase)) { why = "the game's Nioh3.exe is never replaced"; return Placed.Skipped; }
                EnsureDir(Path.GetDirectoryName(dest), j);
                File.Copy(src, dest, false);
                j.Created.Add(dest);
                return Placed.Added;
            }
            if (IsLink(dest)) { why = "link left alone"; return Placed.Skipped; }
            if (SameBytes(src, dest)) return Placed.Same;
            bool rootLevel = string.Equals(Path.GetDirectoryName(dest).TrimEnd(Path.DirectorySeparatorChar), Root.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase);
            if (name.Equals("Nioh3.exe", StringComparison.OrdinalIgnoreCase) || (rootLevel && ext.Equals(".exe", StringComparison.OrdinalIgnoreCase))) {
                why = "the game's " + name + " is never replaced";
                return Placed.Skipped;
            }
            if (rootLevel && RootLoaderNames.Any(l => l.Equals(name, StringComparison.OrdinalIgnoreCase))) return Placed.Kept;  // another mod's loader/proxy stays
            if (KeepExistingTypes.Contains(ext) && name.IndexOf("default", StringComparison.OrdinalIgnoreCase) < 0) return Placed.Kept;
            BackupExisting(dest, destRel, j);
            File.Copy(src, dest, false);
            j.Created.Add(dest);
            return Placed.Updated;
        }

        void BackupExisting(string path, string backupRel, MirrorJournal j) {
            string target = Path.Combine(j.BackupDir, backupRel.Replace('/', Path.DirectorySeparatorChar));
            Directory.CreateDirectory(Path.GetDirectoryName(target));
            File.Move(path, target);
            j.Moved.Add(new KeyValuePair<string, string>(path, target));
        }

        void EnsureDir(string dir, MirrorJournal j) {
            if (string.IsNullOrEmpty(dir) || Directory.Exists(dir)) return;
            var chain = new List<string>();
            string d = dir;
            while (!string.IsNullOrEmpty(d) && !Directory.Exists(d)) { chain.Add(d); d = Path.GetDirectoryName(d); }
            Directory.CreateDirectory(dir);
            for (int i = chain.Count - 1; i >= 0; i--) j.CreatedDirs.Add(chain[i]);
        }

        static bool SameBytes(string a, string b) {
            var fa = new FileInfo(a); var fb = new FileInfo(b);
            if (fa.Length != fb.Length) return false;
            using (var sa = fa.OpenRead())
            using (var sb = fb.OpenRead()) {
                byte[] ba = new byte[81920], bb = new byte[81920];
                while (true) {
                    int na = sa.Read(ba, 0, ba.Length);
                    int nb = sb.Read(bb, 0, na);
                    while (nb < na) { int more = sb.Read(bb, nb, na - nb); if (more <= 0) return false; nb += more; }
                    if (na == 0) return true;
                    for (int i = 0; i < na; i++) if (ba[i] != bb[i]) return false;
                }
            }
        }
    }
}
