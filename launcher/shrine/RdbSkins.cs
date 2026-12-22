using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class SkinRecord {
        public string Slug;
        public string DisplayName;
        public string Description;
        public string Kind; // "yumia" or "loose"
        public bool Enabled;
        public long EnabledAt; // UTC ticks of the last turn-On: on assets two enabled outfits share, the later one wins
        public uint FdataHash;
        public int AssetCount;
        public List<uint> AssetHashes = new List<uint>();
        public List<string> BodyPartMasks = new List<string>();
        public string MaskEra; // BodyPartMasks.EraLegacy / EraCurrent: row numbering the mask files were written for
        public List<SkinFeature> Features = new List<SkinFeature>();
        public long Bytes;
        public uint BodyHide;  // player overrides (Body sub-tab, BodyRegions): bits forced hidden / shown on this outfit's mask rows
        public uint BodyShow;
        public bool HasBodyOverrides { get { return (BodyHide | BodyShow) != 0; } }
    }

    // nioh3modmanifest.json "features": the mod ships <directory>/<option>/ subfolders; exactly one option is used
    // (or none when optional). Stored under shrine-skins/<slug>/options/<feature index>/<option>/.
    public sealed class SkinFeature {
        public string Name;
        public string Directory;
        public bool Optional;
        public List<string> Options = new List<string>();
        public string Choice; // one of Options, or "" = none (only when Optional)
    }

    public sealed class SkinImportResult {
        public string Slug;
        public string ModName;
        public string DisplayName;
        public string Kind;
        public int AssetCount;
        public int BodyPartMaskCount;
        public string Message;
    }

    public sealed class SkinOverlapInfo {
        public string OtherName, OtherMod;  // OtherMod = its name in the mod list
        public int SharedAssets;
        public bool Wins; // this outfit's copy of the shared assets is the one in the game (turned On later)
    }

    // Native, zero-dependency Koei Tecmo RDB/RDX/.fdata + loose-file (.g1m/.g1t) outfit/skin mod engine.
    // Supports dragging & dropping .zip, .rar, .7z, or folders containing either:
    //   1) Yumia RDB mods (*.yumiamod.json + *.fdata), OR
    //   2) Loose-file outfit mods (nioh3modmanifest.json + common/0xXXXXXXXX.g1m/.g1t + optional *-BodyPartMask.ini), OR
    //   3) Raw folders/archives of 0xXXXXXXXX.g1m/.g1t/.g1a/.g1e asset files.
    // All changes to package/root.rdb + package/root.rdx are atomic, reversible, and Steam-patch-safe.
    public static class RdbSkins {
        public const string SkinPrefix = "skins/";
        public const string SkinsFolder = "shrine-skins";
        public const string SkinManifestName = "skin.json";
        public const string StateFileName = "shrine-rdb-state.json";
        public const string OrigSuffix = ".shrine-orig";
        const long MaxArchiveEntryBytes = 256L * 1024 * 1024;
        const uint FlagExternalFdata = 0x00020000u;
        const uint FlagCompressionMask = 0x03F00000u;

        static readonly Regex HexAssetFileRx = new Regex(
            @"^0x([0-9A-Fa-f]{1,8})\.(g1m|g1t|g1ts|g1a|g1e|g1h|g1n|g1p|g1s|g1co|g1em|g1mx|g1es|g1cox|ktid|rigbin|kscl|sclshape|oidex|kidsobjdb|file)$",
            RegexOptions.IgnoreCase);
        static readonly Regex YumiaJsonRx = new Regex(@"^(?:0x)?([0-9A-Fa-f]{1,8})\.yumiamod\.json$", RegexOptions.IgnoreCase);
        static readonly Regex ValidSlugRx = new Regex(@"^[a-z0-9][a-z0-9_-]{0,63}$");

        public static bool IsSkinModName(string name) {
            return !string.IsNullOrEmpty(name) && name.StartsWith(SkinPrefix, StringComparison.OrdinalIgnoreCase);
        }

        public static string TryParseSlug(string modName) {
            if (!IsSkinModName(modName)) return null;
            string slug = modName.Substring(SkinPrefix.Length);
            return ValidSlugRx.IsMatch(slug) ? slug : null;
        }

        public static bool IsYumiaInjectorTool(string path) {
            if (string.IsNullOrWhiteSpace(path)) return false;
            string fn = Path.GetFileName(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
            return fn.IndexOf("yumia_mod_insert", StringComparison.OrdinalIgnoreCase) >= 0
                && fn.EndsWith(".exe", StringComparison.OrdinalIgnoreCase);
        }

        public static bool IsSupportedArchive(string path) {
            if (string.IsNullOrWhiteSpace(path) || !File.Exists(path)) return false;
            return path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)
                || path.EndsWith(".rar", StringComparison.OrdinalIgnoreCase)
                || path.EndsWith(".7z", StringComparison.OrdinalIgnoreCase);
        }

        // Safely extracts .zip (native ZipArchive) or .rar/.7z (Windows built-in tar.exe / bsdtar, fallback 7z.exe).
        public static void ExtractArchiveSafe(string archivePath, string destDir) {
            if (string.IsNullOrWhiteSpace(archivePath) || !File.Exists(archivePath) || AtomicIo.IsLink(archivePath))
                throw new IOException("Archive not found or is a link.");
            Directory.CreateDirectory(destDir);
            string destFull = Path.GetFullPath(destDir).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;

            if (archivePath.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                using (var zip = ZipFile.OpenRead(archivePath)) {
                    foreach (var entry in zip.Entries) {
                        if (string.IsNullOrEmpty(entry.Name)) continue;
                        string rel = entry.FullName.Replace('/', Path.DirectorySeparatorChar).TrimStart(Path.DirectorySeparatorChar);
                        string target = Path.GetFullPath(Path.Combine(destDir, rel));
                        if (!target.StartsWith(destFull, StringComparison.OrdinalIgnoreCase))
                            throw new IOException("Archive contains an unsafe path leaving the folder.");
                        if (entry.Length > MaxArchiveEntryBytes)
                            throw new IOException("Archive entry exceeds 256 MB size limit.");
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        using (var src = entry.Open())
                        using (var dst = new FileStream(target, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                            CopyBounded(src, dst, MaxArchiveEntryBytes);
                        }
                        // keep the entry time: BodyPartMask row numbering is chosen by when the mask was written
                        try { File.SetLastWriteTimeUtc(target, entry.LastWriteTime.UtcDateTime); } catch { }
                    }
                }
                return;
            }

            // .rar or .7z via Windows built-in tar.exe (bsdtar on Win10/11) or 7z.exe fallback
            string tarExe = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "tar.exe");
            bool extracted = false;
            string lastErr = null;
            if (File.Exists(tarExe)) {
                string args = "-xf \"" + archivePath + "\" -C \"" + destDir + "\"";
                int rc = RunTool(tarExe, args, out lastErr);
                if (rc == 0) extracted = true;
            }
            if (!extracted) {
                string sevenZ = FindSevenZip();
                if (sevenZ != null) {
                    string args = "x -y \"-o" + destDir + "\" \"" + archivePath + "\"";
                    int rc = RunTool(sevenZ, args, out lastErr);
                    if (rc == 0) extracted = true;
                }
            }
            if (!extracted) {
                throw new IOException("Could not extract " + Path.GetFileName(archivePath)
                    + " (requires Windows tar.exe or 7-Zip)." + (string.IsNullOrEmpty(lastErr) ? "" : (" " + lastErr)));
            }

            // Post-extraction security audit: reject symlinks, traversal, or oversized files
            foreach (string entry in Directory.EnumerateFileSystemEntries(destDir, "*", SearchOption.AllDirectories)) {
                string full = Path.GetFullPath(entry);
                if (!full.StartsWith(destFull, StringComparison.OrdinalIgnoreCase) || AtomicIo.IsLink(full))
                    throw new IOException("Archive contained an unsafe link or path.");
                if (File.Exists(full)) {
                    var fi = new FileInfo(full);
                    if (fi.Length > MaxArchiveEntryBytes)
                        throw new IOException("Archive contains a file larger than 256 MB.");
                }
            }
        }

        static string FindSevenZip() {
            string[] cands = new[] {
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "7-Zip", "7z.exe"),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "7-Zip", "7z.exe")
            };
            foreach (string c in cands)
                if (File.Exists(c)) return c;
            return null;
        }

        static int RunTool(string exe, string args, out string err) {
            err = null;
            try {
                var psi = new ProcessStartInfo {
                    FileName = exe,
                    Arguments = args,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardError = true,
                    RedirectStandardOutput = true
                };
                using (var proc = Process.Start(psi)) {
                    string stderr = proc.StandardError.ReadToEnd();
                    if (!proc.WaitForExit(60000)) {
                        try { proc.Kill(); } catch { }
                        err = "Timed out while extracting archive.";
                        return -1;
                    }
                    err = (stderr ?? "").Trim();
                    return proc.ExitCode;
                }
            } catch (Exception ex) {
                err = ex.Message;
                return -1;
            }
        }

        static void CopyBounded(Stream src, Stream dst, long maxBytes) {
            byte[] buf = new byte[65536];
            long total = 0;
            int n;
            while ((n = src.Read(buf, 0, buf.Length)) > 0) {
                total += n;
                if (total > maxBytes) throw new IOException("Archive entry exceeds 256 MB size limit.");
                dst.Write(buf, 0, n);
            }
        }

        sealed class DetectedSkinSource {
            public string Kind; // "yumia" or "loose"
            public string DisplayName;
            public string Description;
            public string YumiaJsonPath;
            public string YumiaFdataPath;
            public List<string> LooseAssetFiles = new List<string>();
            public List<string> BodyPartMasks = new List<string>();
            public List<DetectedFeature> Features = new List<DetectedFeature>();
            public List<string> Skipped = new List<string>();   // files left out, for the import notice
        }

        sealed class DetectedFeature {
            public SkinFeature Info;
            public List<string> OptionDirs = new List<string>();  // parallel to Info.Options
        }

        // Asset-looking name (0x<hex>.<ext>) whose extension Mod Forge does not know: reported, never silently dropped.
        static readonly Regex HexAnyExtRx = new Regex(@"^0x[0-9A-Fa-f]{1,8}\.[A-Za-z0-9]+$");
        static readonly HashSet<string> HarmlessExt = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".txt", ".md", ".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".json", ".bat", ".cmd", ".url", ".html", ".htm", ".pdf", ".ini"
        };

        static List<string> FilesUnder(string dir) {
            var list = new List<string>();
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return list;
            foreach (string f in Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories))
                if (!AtomicIo.IsLink(f)) list.Add(f);
            return list;
        }

        static bool IsMaskIni(string f) {
            return Path.GetFileName(f).IndexOf("BodyPartMask", StringComparison.OrdinalIgnoreCase) >= 0
                && f.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) && !Shrine.BodyPartMasks.IsPluginFile(f);
        }

        static void NoteUnknown(IEnumerable<string> files, string baseDir, List<string> skipped) {
            foreach (string f in files) {
                string fn = Path.GetFileName(f);
                if (HexAssetFileRx.IsMatch(fn) || IsMaskIni(f) || fn.Equals("nioh3modmanifest.json", StringComparison.OrdinalIgnoreCase)) continue;
                if (Shrine.BodyPartMasks.IsPluginFile(f)) { skipped.Add(RelPath(baseDir, f) + " (BodyPartMask plugin file: not needed, Mod Forge applies the mask)"); continue; }
                if (HexAnyExtRx.IsMatch(fn) || !HarmlessExt.Contains(Path.GetExtension(fn)))
                    skipped.Add(RelPath(baseDir, f) + " (unknown file type)");
            }
        }

        static string RelPath(string baseDir, string f) {
            string b = Path.GetFullPath(baseDir).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string full = Path.GetFullPath(f);
            return full.StartsWith(b, StringComparison.OrdinalIgnoreCase) ? full.Substring(b.Length).Replace('\\', '/') : Path.GetFileName(f);
        }

        static string SafeSubdir(string baseDir, string rel) {
            if (string.IsNullOrWhiteSpace(rel)) return null;
            string full = Path.GetFullPath(Path.Combine(baseDir, rel.Replace('/', Path.DirectorySeparatorChar)));
            string b = Path.GetFullPath(baseDir).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (!full.StartsWith(b, StringComparison.OrdinalIgnoreCase) || !Directory.Exists(full) || AtomicIo.IsLink(full)) return null;
            return full;
        }

        public static bool LooksLikeSkinPack(string path) {
            string owned = null;
            try {
                return DetectSkinSource(path, out owned) != null;
            } catch {
                return false;
            } finally {
                if (owned != null) DeleteDirSafe(owned);
            }
        }

        static DetectedSkinSource DetectSkinSource(string path, out string ownedTemp) {
            ownedTemp = null;
            if (string.IsNullOrWhiteSpace(path)) return null;
            path = Path.GetFullPath(path);
            if (AtomicIo.IsLink(path)) return null;

            string dir = path;
            if (File.Exists(path)) {
                string fn = Path.GetFileName(path);
                if (IsSupportedArchive(path)) {
                    ownedTemp = Path.Combine(Path.GetTempPath(), "shrine-skin-" + Guid.NewGuid().ToString("N"));
                    ExtractArchiveSafe(path, ownedTemp);
                    dir = ownedTemp;
                } else if (YumiaJsonRx.IsMatch(fn) || fn.EndsWith(".fdata", StringComparison.OrdinalIgnoreCase)) {
                    dir = Path.GetDirectoryName(path);
                    if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir)) return null;
                    return InspectDirAsSkin(dir, path, true);
                } else {
                    return null;
                }
            } else if (!Directory.Exists(path)) {
                return null;
            }

            return InspectDirAsSkin(dir, path, false);
        }

        static DetectedSkinSource InspectDirAsSkin(string dir, string originalDropPath, bool singleYumiaFileDrop) {
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return null;

            // Never misclassify ASI/DLL/plugin/overlay packs as skins!
            var allFiles = new List<string>();
            try {
                foreach (string f in Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories)) {
                    if (AtomicIo.IsLink(f)) continue;
                    allFiles.Add(f);
                }
            } catch {
                return null;
            }
            if (!singleYumiaFileDrop) {
                if (allFiles.Any(f => f.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)
                    || (f.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) && !Shrine.BodyPartMasks.IsPluginFile(f))))
                    return null;
            }

            // 1. Check Yumia / RDB format (*.yumiamod.json + matching *.fdata)
            var yumiaJsons = allFiles.Where(f => YumiaJsonRx.IsMatch(Path.GetFileName(f))).ToList();
            if (singleYumiaFileDrop && originalDropPath.EndsWith(".yumiamod.json", StringComparison.OrdinalIgnoreCase)) {
                yumiaJsons = new List<string> { originalDropPath };
            }
            foreach (string yj in yumiaJsons) {
                string yDir = Path.GetDirectoryName(yj);
                string mHex = YumiaJsonRx.Match(Path.GetFileName(yj)).Groups[1].Value;
                string fdata = Directory.EnumerateFiles(yDir, "*.fdata")
                    .FirstOrDefault(f => Path.GetFileNameWithoutExtension(f).EndsWith(mHex, StringComparison.OrdinalIgnoreCase));
                if (fdata == null) {
                    // Fallback: read fdata_hash from JSON and locate 0x<hex>.fdata in same folder
                    try {
                        var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(yj, Encoding.UTF8)) as Dictionary<string, object>;
                        if (obj != null && obj.ContainsKey("fdata_hash")) {
                            uint fh = Convert.ToUInt32(obj["fdata_hash"], CultureInfo.InvariantCulture);
                            string expect = "0x" + fh.ToString("x8", CultureInfo.InvariantCulture) + ".fdata";
                            fdata = Directory.EnumerateFiles(yDir, "*.fdata")
                                .FirstOrDefault(f => Path.GetFileName(f).Equals(expect, StringComparison.OrdinalIgnoreCase));
                        }
                    } catch { }
                }
                if (fdata != null && File.Exists(fdata) && !AtomicIo.IsLink(fdata)) {
                    return new DetectedSkinSource {
                        Kind = "yumia",
                        DisplayName = CleanSkinDisplayName(Path.GetFileNameWithoutExtension(originalDropPath.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar))),
                        Description = "RDB outfit archive",
                        YumiaJsonPath = yj,
                        YumiaFdataPath = fdata
                    };
                }
            }

            // 2. Loose-file outfit format (nioh3modmanifest.json and/or 0xXXXXXXXX.g1m/.g1t/.g1ts files)
            string manifestPath = allFiles.Where(f => Path.GetFileName(f).Equals("nioh3modmanifest.json", StringComparison.OrdinalIgnoreCase))
                .OrderBy(f => f.Length).FirstOrDefault();
            Dictionary<string, object> manifest = null;
            if (manifestPath != null) {
                try { manifest = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(manifestPath, Encoding.UTF8)) as Dictionary<string, object>; } catch { }
            }
            var det = new DetectedSkinSource { Kind = "loose" };
            string displayName = null;
            string description = null;
            if (manifest != null) {
                if (manifest.ContainsKey("mod_name") && manifest["mod_name"] != null)
                    displayName = CleanSkinDisplayName(Convert.ToString(manifest["mod_name"], CultureInfo.InvariantCulture));
                if (manifest.ContainsKey("description") && manifest["description"] != null)
                    description = CleanText(Convert.ToString(manifest["description"], CultureInfo.InvariantCulture), 140);
            }

            List<string> commonFiles;
            string modDir = manifestPath != null ? Path.GetDirectoryName(manifestPath) : dir;
            var used = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (manifest != null && (manifest.ContainsKey("common_files_dir") || manifest.ContainsKey("features"))) {
                // Nexus "Nioh 3 Mod Manager" layout: common_files_dir always, plus one option folder per feature.
                string commonRel = manifest.ContainsKey("common_files_dir") ? Convert.ToString(manifest["common_files_dir"], CultureInfo.InvariantCulture) : null;
                string commonDir = SafeSubdir(modDir, commonRel);
                commonFiles = commonDir != null ? FilesUnder(commonDir) : new List<string>();
                var feats = manifest.ContainsKey("features") ? manifest["features"] as object[] : null;
                if (feats != null) {
                    foreach (var fo in feats) {
                        var fd = fo as Dictionary<string, object>;
                        if (fd == null) continue;
                        string fdir = fd.ContainsKey("directory") ? Convert.ToString(fd["directory"], CultureInfo.InvariantCulture) : null;
                        string featDir = SafeSubdir(modDir, fdir);
                        if (featDir == null) continue;
                        var info = new SkinFeature {
                            Name = CleanText(fd.ContainsKey("name") ? Convert.ToString(fd["name"], CultureInfo.InvariantCulture) : fdir, 60),
                            Directory = fdir,
                            Optional = fd.ContainsKey("optional") && fd["optional"] is bool && (bool)fd["optional"]
                        };
                        var df = new DetectedFeature { Info = info };
                        foreach (string od in Directory.EnumerateDirectories(featDir).Where(d => !AtomicIo.IsLink(d))
                                     .OrderBy(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)) {
                            var of = FilesUnder(od);
                            if (!of.Any(f => HexAssetFileRx.IsMatch(Path.GetFileName(f)) || IsMaskIni(f))) continue;
                            info.Options.Add(Path.GetFileName(od));
                            df.OptionDirs.Add(od);
                            foreach (string f in of) used.Add(f);
                            NoteUnknown(of, modDir, det.Skipped);
                        }
                        if (info.Options.Count == 0) continue;
                        // Same default as the manager's first radio button: the first option folder (sorted), "none" only if nothing else
                        info.Choice = info.Options[0];
                        det.Features.Add(df);
                    }
                }
                foreach (string f in commonFiles) used.Add(f);
                foreach (string f in allFiles)
                    if (!used.Contains(f) && HexAnyExtRx.IsMatch(Path.GetFileName(f)))
                        det.Skipped.Add(RelPath(modDir, f) + " (outside common_files_dir and the feature folders)");
            } else {
                commonFiles = allFiles;
            }
            NoteUnknown(commonFiles, modDir, det.Skipped);

            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string f in commonFiles.Where(f => HexAssetFileRx.IsMatch(Path.GetFileName(f))).OrderBy(f => f, StringComparer.OrdinalIgnoreCase)) {
                if (!seen.Add(Path.GetFileName(f))) { det.Skipped.Add(RelPath(modDir, f) + " (duplicate of another file with the same name)"); continue; }
                det.LooseAssetFiles.Add(f);
            }
            det.BodyPartMasks = commonFiles.Where(IsMaskIni).ToList();
            if (det.LooseAssetFiles.Count == 0 && det.Features.Count == 0) return null;

            if (string.IsNullOrEmpty(displayName)) {
                displayName = CleanSkinDisplayName(Path.GetFileNameWithoutExtension(
                    originalDropPath.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)));
            }
            det.DisplayName = displayName;
            det.Description = description ?? "";
            return det;
        }

        static string CleanText(string raw, int maxLen) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            var sb = new StringBuilder();
            foreach (char c in raw)
                sb.Append(c < 32 ? ' ' : c);
            string s = Regex.Replace(sb.ToString().Trim(), @"\s+", " ");
            return s.Length > maxLen ? s.Substring(0, maxLen).Trim() : s;
        }

        static string CleanSkinDisplayName(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "Outfit Mod";
            string s = raw;
            // Strip Nexus Mods download suffixes like "-106-1-01-1772904388 (1)" or " 198 1 2026-12-09T16-07Z Ug9If5tD6"
            s = Regex.Replace(s, @"\s*\(\d+\)\s*$", "");
            s = Regex.Replace(s, @"\s+\d{1,6}\s+\d+(?:\.\d+)*\s+\d{4}-\d{2}-\d{2}T\d{2}-\d{2}Z(?:\s+[A-Za-z0-9_-]{6,})?$", "");
            s = Regex.Replace(s, @"-\d{1,6}-\d+(?:-\d+)*-\d{9,}$", "");
            s = s.Replace('_', ' ').Trim();
            if (string.IsNullOrEmpty(s)) s = raw.Trim();
            s = CleanText(s, 70);
            // Title-case all-lowercase names like "denim hot pants" -> "Denim Hot Pants"
            if (s.Length > 0 && s == s.ToLowerInvariant()) {
                s = CultureInfo.InvariantCulture.TextInfo.ToTitleCase(s);
            }
            return s;
        }

        static string MakeSlug(string displayName, string skinsRoot) {
            string baseSlug = Regex.Replace((displayName ?? "skin").ToLowerInvariant(), @"[^a-z0-9]+", "-").Trim('-');
            if (string.IsNullOrEmpty(baseSlug)) baseSlug = "skin";
            if (baseSlug.Length > 48) baseSlug = baseSlug.Substring(0, 48).TrimEnd('-');
            string cand = baseSlug;
            int n = 2;
            while (Directory.Exists(Path.Combine(skinsRoot, cand))) {
                cand = baseSlug + "-" + n;
                n++;
            }
            return cand;
        }

        static uint ComputeDeterministicSkinFdataHash(string slug, HashSet<uint> forbidden) {
            // Pick a deterministic FNV-1a hash in 0xF0000000..0xFEFFFFFF avoiding vanilla root.rdx & existing skins
            uint h = 2166136261u;
            byte[] bytes = Encoding.UTF8.GetBytes("shrine-skin:" + (slug ?? "").ToLowerInvariant());
            for (int i = 0; i < bytes.Length; i++) {
                h ^= bytes[i];
                h *= 16777619u;
            }
            uint cand = 0xF0000000u | (h & 0x0EFFFFFFu);
            while (cand == 0 || (forbidden != null && forbidden.Contains(cand))) {
                cand = 0xF0000000u | ((cand + 1u) & 0x0EFFFFFFu);
            }
            return cand;
        }

        // Asset files (common + every option) whose hash the game's root.rdb does not have: the bake cannot place them.
        public static List<string> NotInGame(string root, string skinDir) {
            var res = new List<string>();
            try {
                string pkg = EngineLayout.At(root, "package"), rdb = Path.Combine(pkg, "root.rdb");
                if (File.Exists(rdb + OrigSuffix) && !AtomicIo.IsLink(rdb + OrigSuffix)) rdb += OrigSuffix;
                if (!File.Exists(rdb) || AtomicIo.IsLink(rdb)) return res;
                var byHash = new SortedDictionary<uint, string>();
                foreach (string f in Directory.GetFiles(skinDir, "*", SearchOption.AllDirectories)) {
                    string fn = Path.GetFileName(f);
                    Match hm = HexAssetFileRx.Match(fn);
                    if (!hm.Success) continue;
                    uint h = Convert.ToUInt32(hm.Groups[1].Value, 16);
                    if (!byHash.ContainsKey(h)) byHash[h] = fn;
                }
                if (byHash.Count == 0) return res;
                var found = IndexVanillaRdbEntries(File.ReadAllBytes(rdb), new HashSet<uint>(byHash.Keys));
                foreach (var kv in byHash) if (!found.ContainsKey(kv.Key)) res.Add(kv.Value);
            } catch { }
            return res;
        }

        public static SkinImportResult ImportSkin(string root, string sourcePath) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the Nioh 3 game folder first.");
            string owned = null;
            DetectedSkinSource det = DetectSkinSource(sourcePath, out owned);
            try {
                if (det == null)
                    throw new IOException("No Nioh 3 outfit/skin files (.yumiamod.json + .fdata or 0xXXXXXXXX.g1m/.g1t) found.");

                string skinsRoot = EngineLayout.At(root, SkinsFolder);
                Directory.CreateDirectory(skinsRoot);
                string slug = MakeSlug(det.DisplayName, skinsRoot);
                string skinDir = Path.Combine(skinsRoot, slug);
                Directory.CreateDirectory(skinDir);

                var rec = new SkinRecord {
                    Slug = slug,
                    DisplayName = det.DisplayName,
                    Description = det.Description ?? "",
                    Kind = det.Kind,
                    Enabled = false
                };

                try {
                    if (det.Kind == "yumia") {
                        var parsed = ParseYumiaJson(det.YumiaJsonPath);
                        rec.FdataHash = parsed.FdataHash;
                        foreach (var f in parsed.Files)
                            if (!rec.AssetHashes.Contains(f.NameHash)) rec.AssetHashes.Add(f.NameHash);
                        rec.AssetCount = rec.AssetHashes.Count;

                        string hexName = "0x" + parsed.FdataHash.ToString("x8", CultureInfo.InvariantCulture);
                        File.Copy(det.YumiaJsonPath, Path.Combine(skinDir, hexName + ".yumiamod.json"), false);
                        File.Copy(det.YumiaFdataPath, Path.Combine(skinDir, hexName + ".fdata"), false);
                        rec.Bytes = new FileInfo(det.YumiaFdataPath).Length;
                    } else {
                        string filesDir = Path.Combine(skinDir, "files");
                        Directory.CreateDirectory(filesDir);
                        long totalBytes = 0;
                        foreach (string src in det.LooseAssetFiles) {
                            File.Copy(src, Path.Combine(filesDir, Path.GetFileName(src)), false);
                            totalBytes += new FileInfo(src).Length;
                        }
                        DateTime newest = DateTime.MinValue;
                        if (det.BodyPartMasks.Count > 0) {
                            string maskDir = Path.Combine(skinDir, "masks");
                            Directory.CreateDirectory(maskDir);
                            foreach (string mf in det.BodyPartMasks) {
                                string mn = Path.GetFileName(mf);
                                string dst = Path.Combine(maskDir, mn);
                                if (!File.Exists(dst)) {
                                    File.Copy(mf, dst, false);
                                    rec.BodyPartMasks.Add(mn);
                                    DateTime t = File.GetLastWriteTimeUtc(mf);
                                    if (t > newest) newest = t;
                                }
                            }
                        }
                        for (int fi = 0; fi < det.Features.Count; fi++) {
                            var df = det.Features[fi];
                            for (int oi = 0; oi < df.Info.Options.Count; oi++) {
                                string optDir = Path.Combine(skinDir, "options", fi.ToString(CultureInfo.InvariantCulture), df.Info.Options[oi]);
                                Directory.CreateDirectory(optDir);
                                foreach (string src in FilesUnder(df.OptionDirs[oi])) {
                                    string fn = Path.GetFileName(src);
                                    if (!HexAssetFileRx.IsMatch(fn) && !IsMaskIni(src)) continue;
                                    string dst = Path.Combine(optDir, fn);
                                    if (File.Exists(dst)) continue;
                                    File.Copy(src, dst, false);
                                    if (HexAssetFileRx.IsMatch(fn)) totalBytes += new FileInfo(src).Length;
                                    else { DateTime t = File.GetLastWriteTimeUtc(src); if (t > newest) newest = t; }
                                }
                            }
                            rec.Features.Add(df.Info);
                        }
                        if (rec.BodyPartMasks.Count > 0 || det.Features.Count > 0) rec.MaskEra = BodyPartMasks.EraFromTime(newest);
                        rec.Bytes = totalBytes;
                        RecomputeActiveAssets(skinDir, rec);
                        if (rec.AssetCount == 0) throw new IOException("No outfit files found in " + Path.GetFileName(sourcePath) + ".");

                        var forbidden = ReadAllUsedFdataHashes(root);
                        rec.FdataHash = ComputeDeterministicSkinFdataHash(slug, forbidden);
                    }

                    SaveSkinRecord(skinDir, rec);
                } catch {
                    DeleteDirSafe(skinDir);
                    throw;
                }

                string kindDesc = rec.Kind == "yumia" ? "RDB outfit" : "loose-file outfit";
                string msg = "Imported \"" + rec.DisplayName + "\" (" + kindDesc + ", " + rec.AssetCount
                    + " asset" + (rec.AssetCount == 1 ? "" : "s")
                    + (rec.BodyPartMasks.Count > 0 ? ", " + rec.BodyPartMasks.Count + " BodyPartMask config" : "")
                    + (rec.Features.Count > 0 ? ", options: " + string.Join("; ", rec.Features.Select(f => f.Name + " = " + (string.IsNullOrEmpty(f.Choice) ? "none" : f.Choice)).ToArray()) : "")
                    + ") into Skins — starts Off, toggle On to activate."
                    + (ArmorIndex.Summary(rec.AssetHashes).Length > 0 ? " " + ArmorIndex.Summary(rec.AssetHashes) + "." : "")
                    + (det.Skipped != null && det.Skipped.Count > 0
                        ? " Not used: " + string.Join(", ", det.Skipped.Take(6).ToArray()) + (det.Skipped.Count > 6 ? " (+" + (det.Skipped.Count - 6) + " more)" : "") + "."
                        : "");
                var absent = rec.Kind == "loose" ? NotInGame(root, skinDir) : new List<string>();
                if (absent.Count > 0)
                    msg += " Not in this game version (skipped): " + string.Join(", ", absent.Take(6).ToArray()) + (absent.Count > 6 ? " (+" + (absent.Count - 6) + " more)" : "") + ".";
                return new SkinImportResult {
                    Slug = slug,
                    ModName = SkinPrefix + slug,
                    DisplayName = rec.DisplayName,
                    Kind = rec.Kind,
                    AssetCount = rec.AssetCount,
                    BodyPartMaskCount = rec.BodyPartMasks.Count,
                    Message = msg
                };
            } finally {
                if (owned != null) DeleteDirSafe(owned);
            }
        }

        public static List<SkinRecord> ReadAll(string root) {
            var list = new List<SkinRecord>();
            if (string.IsNullOrEmpty(root)) return list;
            string skinsRoot = EngineLayout.At(root, SkinsFolder);
            if (!Directory.Exists(skinsRoot) || AtomicIo.IsLink(skinsRoot)) return list;

            foreach (string dir in Directory.EnumerateDirectories(skinsRoot).OrderBy(d => Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)) {
                if (AtomicIo.IsLink(dir)) continue;
                string slug = Path.GetFileName(dir);
                if (string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug)) continue;
                var rec = LoadSkinRecord(dir, slug);
                if (rec != null) list.Add(rec);
            }
            return list;
        }

        public static Dictionary<string, List<SkinOverlapInfo>> DetectOverlaps(IList<SkinRecord> skins) {
            var result = new Dictionary<string, List<SkinOverlapInfo>>(StringComparer.OrdinalIgnoreCase);
            if (skins == null) return result;
            var enabled = skins.Where(s => s != null && s.Enabled && s.AssetHashes.Count > 0).ToList();
            for (int i = 0; i < enabled.Count; i++) {
                var a = enabled[i];
                var setA = new HashSet<uint>(a.AssetHashes);
                for (int j = i + 1; j < enabled.Count; j++) {
                    var b = enabled[j];
                    int shared = 0;
                    foreach (uint h in b.AssetHashes)
                        if (setA.Contains(h)) shared++;
                    if (shared > 0) {
                        bool bWins = BakeOrder(new[] { a, b }).Last() == b;
                        AddOverlap(result, SkinPrefix + a.Slug, SkinPrefix + b.Slug, b.DisplayName, shared, !bWins);
                        AddOverlap(result, SkinPrefix + b.Slug, SkinPrefix + a.Slug, a.DisplayName, shared, bWins);
                    }
                }
            }
            return result;
        }

        static void AddOverlap(Dictionary<string, List<SkinOverlapInfo>> map, string modName, string otherMod, string otherName, int shared, bool wins) {
            List<SkinOverlapInfo> lst;
            if (!map.TryGetValue(modName, out lst)) {
                lst = new List<SkinOverlapInfo>();
                map[modName] = lst;
            }
            lst.Add(new SkinOverlapInfo { OtherMod = otherMod, OtherName = otherName, SharedAssets = shared, Wins = wins });
        }

        public static bool ToggleSkin(string root, string slug) {
            if (string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug))
                throw new IOException("Invalid skin identifier.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before toggling outfit/skin mods.");
            string skinDir = EngineLayout.At(root, SkinsFolder, slug);
            var rec = LoadSkinRecord(skinDir, slug);
            if (rec == null) throw new IOException("Skin metadata not found.");
            long oldAt = rec.EnabledAt;
            rec.Enabled = !rec.Enabled;
            if (rec.Enabled) rec.EnabledAt = Math.Max(DateTime.UtcNow.Ticks, ReadAll(root).Max(o => (long?)o.EnabledAt).GetValueOrDefault() + 1);
            SaveSkinRecord(skinDir, rec);
            try {
                SyncPackageRdb(root, false);
            } catch {
                // Rollback enabled bit if RDB sync failed
                rec.Enabled = !rec.Enabled;
                rec.EnabledAt = oldAt;
                SaveSkinRecord(skinDir, rec);
                throw;
            }
            return rec.Enabled;
        }

        public static List<string> DeleteSkin(string root, string slug) {
            if (string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug))
                throw new IOException("Invalid skin identifier.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before deleting outfit/skin mods.");
            string skinDir = EngineLayout.At(root, SkinsFolder, slug);
            if (!Directory.Exists(skinDir) || AtomicIo.IsLink(skinDir))
                throw new IOException("Skin folder not found.");
            var rec = LoadSkinRecord(skinDir, slug);
            bool wasEnabled = rec != null && rec.Enabled;
            DeleteDirSafe(skinDir);
            CleanMirroredMasks(root, slug);
            if (wasEnabled) SyncPackageRdb(root, false);
            return new List<string> { SkinPrefix + slug };
        }

        // Called by VanillaLaunch.EnterVanillaMode (forceVanilla=true) and RestoreMods (forceVanilla=false),
        // as well as whenever any skin is toggled On/Off.
        public static void SyncPackageRdb(string root, bool forceVanilla) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return;
            string pkgDir = EngineLayout.At(root, "package");
            string rdbPath = Path.Combine(pkgDir, "root.rdb");
            string rdxPath = Path.Combine(pkgDir, "root.rdx");
            if (!Directory.Exists(pkgDir) || !File.Exists(rdbPath) || !File.Exists(rdxPath)) {
                var all = ReadAll(root);
                if (!forceVanilla && all.Any(s => s.Enabled))
                    throw new IOException("Nioh 3 package\\root.rdb / root.rdx not found. Select the full Nioh 3 installation folder.");
                return;
            }

            var skins = ReadAll(root);
            var enabledSkins = forceVanilla ? new List<SkinRecord>() : BakeOrder(skins.Where(s => s.Enabled)).ToList();

            string origRdb = rdbPath + OrigSuffix;
            string origRdx = rdxPath + OrigSuffix;
            string statePath = Path.Combine(pkgDir, StateFileName);
            var state = LoadRdbState(statePath);

            // If no skins have ever been applied and none are enabled now, don't touch package/ at all!
            if (enabledSkins.Count == 0 && !File.Exists(origRdb) && !File.Exists(origRdx) && state.ManagedFdatas.Count == 0) {
                SyncAllBodyPartMasks(root, skins, forceVanilla);
                return;
            }

            // Ensure untouched vanilla baseline (.shrine-orig), automatically refreshing if Steam updated root.rdb/root.rdx!
            EnsureCleanOriginals(pkgDir, rdbPath, rdxPath, origRdb, origRdx, state);

            if (enabledSkins.Count == 0) {
                // Restore pristine vanilla root.rdb & root.rdx and remove managed skin .fdata files
                AtomicIo.WriteBytesAtomic(pkgDir, rdbPath, File.ReadAllBytes(origRdb), "root.rdb is a link.");
                AtomicIo.WriteBytesAtomic(pkgDir, rdxPath, File.ReadAllBytes(origRdx), "root.rdx is a link.");
                foreach (string fn in state.ManagedFdatas) {
                    string fp = Path.Combine(pkgDir, fn);
                    if (File.Exists(fp) && !AtomicIo.IsLink(fp)) {
                        try { File.Delete(fp); } catch { }
                    }
                }
                state.ManagedFdatas.Clear();
                state.PatchedRdbSha256 = state.OrigRdbSha256;
                state.PatchedRdxSha256 = state.OrigRdxSha256;
                SaveRdbState(pkgDir, statePath, state);
                SyncAllBodyPartMasks(root, skins, forceVanilla);
                return;
            }

            // 1. Parse vanilla root.rdx
            byte[] rdxOrigBytes = File.ReadAllBytes(origRdx);
            var rdxEntries = ParseRdx(rdxOrigBytes);
            ushort maxIdx = 0;
            var vanillaFdataHashes = new HashSet<uint>();
            var rdxByIndex = new Dictionary<ushort, string>();
            foreach (var e in rdxEntries) {
                if (e.Item1 > maxIdx) maxIdx = e.Item1;
                vanillaFdataHashes.Add(e.Item2);
                rdxByIndex[e.Item1] = "0x" + e.Item2.ToString("x8", CultureInfo.InvariantCulture) + ".fdata";
            }

            // 2. Load vanilla root.rdb once so we can inspect/replace entries
            byte[] rdbOrigBytes = File.ReadAllBytes(origRdb);
            Dictionary<uint, VanillaRdbEntry> neededVanilla = null;
            var looseHashesNeeded = new HashSet<uint>();
            foreach (var sk in enabledSkins) {
                if (sk.Kind == "loose")
                    foreach (uint h in sk.AssetHashes) looseHashesNeeded.Add(h);
            }
            if (looseHashesNeeded.Count > 0) {
                neededVanilla = IndexVanillaRdbEntries(rdbOrigBytes, looseHashesNeeded);
            }

            // 2b. One outfit per look (LookPlan): never bake one mod's model with another mod's textures
            var lookPlan = PlanLooks(enabledSkins, root, h => sIsLooseInGame(neededVanilla, enabledSkins, h));

            // 3. Build/copy each enabled skin's .fdata into package/ and collect all IDRK replacements
            var newRdxAppends = new List<Tuple<ushort, uint>>();
            var newManagedFdatas = new List<string>();
            var replacements = new Dictionary<uint, RdbReplacement>();
            var usedFdataHashes = new HashSet<uint>(vanillaFdataHashes);

            foreach (var sk in enabledSkins) {
                string skinDir = EngineLayout.At(root, SkinsFolder, sk.Slug);
                ushort fdataIdx = ++maxIdx;
                // Auto-remap colliding fdata_hash (e.g. multiple Nexus authors reusing 0x98989898) so they coexist cleanly!
                uint fHash = sk.FdataHash;
                if (fHash == 0 || usedFdataHashes.Contains(fHash)) {
                    fHash = ComputeDeterministicSkinFdataHash(sk.Slug, usedFdataHashes);
                }
                usedFdataHashes.Add(fHash);
                string fdataFileName = "0x" + fHash.ToString("x8", CultureInfo.InvariantCulture) + ".fdata";
                string dstFdata = Path.Combine(pkgDir, fdataFileName);

                if (sk.Kind == "yumia") {
                    string origHex = "0x" + sk.FdataHash.ToString("x8", CultureInfo.InvariantCulture);
                    string srcJson = Path.Combine(skinDir, origHex + ".yumiamod.json");
                    string srcFdata = Path.Combine(skinDir, origHex + ".fdata");
                    if (!File.Exists(srcJson) || !File.Exists(srcFdata))
                        throw new IOException("Skin \"" + sk.DisplayName + "\" is missing its .yumiamod.json or .fdata file.");

                    if (!File.Exists(dstFdata) || new FileInfo(dstFdata).Length != new FileInfo(srcFdata).Length)
                        File.Copy(srcFdata, dstFdata, true);

                    var yMod = ParseYumiaJson(srcJson);
                    var fdataLocs = ScanFdataIdrks(dstFdata);
                    int matched = 0;
                    foreach (var yf in yMod.Files) {
                        FdataIdrkLoc loc;
                        if (!fdataLocs.TryGetValue(yf.NameHash, out loc)) continue;
                        matched++;
                        if (!lookPlan.Bakes(sk.Slug, yf.NameHash)) continue;  // that look is shown whole by another outfit
                        replacements[yf.NameHash] = new RdbReplacement {
                            NameHash = yf.NameHash,
                            TkidHash = yf.TkidHash,
                            EntryType = yf.EntryType,
                            UncSize = loc.UncSize,
                            RdbFlags = (loc.Flags & FlagCompressionMask) | FlagExternalFdata,
                            RExtraData = yf.RExtraData,
                            FdataIndex = fdataIdx,
                            FdataOffset = loc.Offset,
                            FdataEntrySize = loc.EntrySize
                        };
                    }
                    if (matched == 0)
                        throw new IOException("Skin \"" + sk.DisplayName + "\" has no valid IDRK entries in its .fdata archive.");
                } else {
                    // Loose-file outfit mod -> compile clean native PDRK0000/IDRK0000 .fdata directly!
                    var looseReps = BuildLooseSkinFdata(sk, skinDir, pkgDir, dstFdata, fdataIdx, neededVanilla, rdxByIndex, h => lookPlan.Bakes(sk.Slug, h));
                    if (looseReps.Count == 0 && !ActiveLooseFiles(skinDir, sk).Keys.Any(h => neededVanilla != null && neededVanilla.ContainsKey(h)))
                        throw new IOException("None of \"" + sk.DisplayName + "\"'s asset hashes matched package\\root.rdb.");
                    foreach (var rep in looseReps)
                        replacements[rep.NameHash] = rep;
                }

                newRdxAppends.Add(Tuple.Create(fdataIdx, fHash));
                newManagedFdatas.Add(fdataFileName);
            }

            // 4. Write rebuilt root.rdx and root.rdb atomically
            byte[] rebuiltRdx = BuildRebuiltRdx(rdxOrigBytes, newRdxAppends);
            byte[] rebuiltRdb = BuildRebuiltRdb(rdbOrigBytes, replacements);

            AtomicIo.WriteBytesAtomic(pkgDir, rdxPath, rebuiltRdx, "root.rdx is a link.");
            AtomicIo.WriteBytesAtomic(pkgDir, rdbPath, rebuiltRdb, "root.rdb is a link.");

            // 5. Remove any previously-managed .fdata files no longer enabled
            var keepSet = new HashSet<string>(newManagedFdatas, StringComparer.OrdinalIgnoreCase);
            foreach (string oldFn in state.ManagedFdatas) {
                if (keepSet.Contains(oldFn)) continue;
                string fp = Path.Combine(pkgDir, oldFn);
                if (File.Exists(fp) && !AtomicIo.IsLink(fp)) {
                    try { File.Delete(fp); } catch { }
                }
            }

            state.ManagedFdatas = newManagedFdatas;
            state.LookPlan = 1;
            state.PatchedRdbSha256 = Sha256Bytes(rebuiltRdb);
            state.PatchedRdxSha256 = Sha256Bytes(rebuiltRdx);
            SaveRdbState(pkgDir, statePath, state);
            SyncAllBodyPartMasks(root, skins, forceVanilla);
        }

        // BodyPartMask.ini support is native (BodyPartMasks.cs: LFM layer 31 overriding the body mesh mask table). Older
        // builds mirrored the ini into mods\shrine-<slug>\ for a third-party plugin; those copies are removed.
        public static BodyPartMasks.SyncResult LastMaskSync;
        // The package was baked one-mod-per-look (or nothing is baked). An older bake can mix two mods in one look: the
        // Outfits tab offers nothing from it and the next Mod Forge start with the game closed re-bakes.
        public static bool BakedWithLookPlan(string root) {
            try {
                string pkgDir = EngineLayout.At(root, "package");
                var st = LoadRdbState(Path.Combine(pkgDir, StateFileName));
                return st.LookPlan >= 1 || st.ManagedFdatas.Count == 0;
            } catch {
                return false;
            }
        }

        static bool sIsLooseInGame(Dictionary<uint, VanillaRdbEntry> vanilla, List<SkinRecord> skins, uint h) {
            if (vanilla != null && vanilla.ContainsKey(h)) return true;
            return skins.Any(s => s.Kind != "loose" && s.AssetHashes.Contains(h));  // packed (.fdata) mods: their own entries
        }

        static LookPlan.Result PlanLooks(List<SkinRecord> bakeOrder, string root, Func<uint, bool> inGame) {
            var input = new List<LookPlan.Skin>();
            foreach (var sk in bakeOrder) {
                var s = new LookPlan.Skin { Slug = sk.Slug, Name = sk.DisplayName };
                if (sk.Kind == "loose") foreach (var kv in ActiveLooseFiles(EngineLayout.At(root, SkinsFolder, sk.Slug), sk)) s.Files[kv.Key] = kv.Value;
                else foreach (uint h in sk.AssetHashes) s.Files[h] = "";
                input.Add(s);
            }
            return LookPlan.Plan(input, ArmorIndex.LooksOf, ArmorIndex.ModelLooks, inGame, ArmorIndex.Label);
        }

        // The look plan of the outfits that are on now (the bake and the Outfits tab file use the same one). null when the
        // game's root.rdb can't be read.
        public static LookPlan.Result PlanLooks(string root, IEnumerable<SkinRecord> enabled) {
            try {
                string pkgDir = EngineLayout.At(root, "package");
                string orig = Path.Combine(pkgDir, "root.rdb" + OrigSuffix);
                string rdb = File.Exists(orig) ? orig : Path.Combine(pkgDir, "root.rdb");
                if (!File.Exists(rdb)) return null;
                var on = BakeOrder(enabled.Where(s => s.Enabled)).ToList();
                var want = new HashSet<uint>();
                foreach (var sk in on) if (sk.Kind == "loose") foreach (uint h in ActiveLooseFiles(EngineLayout.At(root, SkinsFolder, sk.Slug), sk).Keys) want.Add(h);
                byte[] bytes;
                using (var fs = new FileStream(rdb, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    bytes = new byte[fs.Length];
                    int got = 0;
                    while (got < bytes.Length) { int r = fs.Read(bytes, got, bytes.Length - got); if (r <= 0) break; got += r; }
                }
                var vanilla = want.Count > 0 ? IndexVanillaRdbEntries(bytes, want) : new Dictionary<uint, VanillaRdbEntry>();
                return PlanLooks(on, root, h => sIsLooseInGame(vanilla, on, h));
            } catch {
                return null;
            }
        }

        // Bake order: oldest turn-On first, so on shared assets/mask rows the outfit turned On last wins.
        public static IEnumerable<SkinRecord> BakeOrder(IEnumerable<SkinRecord> skins) {
            return skins.OrderBy(s => s.EnabledAt).ThenBy(s => s.Slug, StringComparer.OrdinalIgnoreCase);
        }

        static uint ParseUInt(object o) {
            uint v;
            return uint.TryParse(Convert.ToString(o, CultureInfo.InvariantCulture), NumberStyles.Integer, CultureInfo.InvariantCulture, out v) ? v : 0u;
        }

        static long ParseLong(object o) {
            long v;
            return long.TryParse(Convert.ToString(o, CultureInfo.InvariantCulture), NumberStyles.Integer, CultureInfo.InvariantCulture, out v) ? v : 0L;
        }

        // An outfit that can put something in the mask layer: its own mask files, options (may carry masks) or Body overrides.
        static bool HasMaskInput(SkinRecord sk) {
            return (sk.BodyPartMasks != null && sk.BodyPartMasks.Count > 0) || sk.Features.Count > 0 || sk.HasBodyOverrides;
        }

        // Body sub-tab: save one outfit's Hide/Show overrides (BodyRegions bits) and, when it is On, rebuild only the mask
        // layer (root.rdb is not touched). Returns false when nothing changed.
        public static bool SetBodyOverrides(string root, string slug, uint hide, uint show) {
            if (string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug)) throw new IOException("Invalid skin identifier.");
            string skinDir = EngineLayout.At(root, SkinsFolder, slug);
            var rec = LoadSkinRecord(skinDir, slug);
            if (rec == null) throw new IOException("Skin metadata not found.");
            BodyRegions.Normalize(ref hide, ref show);
            if (rec.BodyHide == hide && rec.BodyShow == show) return false;
            bool vanilla = VanillaLaunch.IsVanillaMode(root);
            bool live = false;
            if (rec.Enabled && !vanilla && LiveBridge.IsGameRunning()) {
                // the Outfits mod watches skin.json and the plan file and applies a change by itself (mod/outfits/of_run.h Files);
                // the layer is rebuilt at the next Mod Forge start with the game closed (BodyPlan.Stale)
                if (!new Library(root).ModuleRuns("Outfits") || !File.Exists(BodyPlan.PathOf(root)))
                    throw new IOException("Close Nioh 3 before changing body parts of an outfit that is On. (With the Outfits mod on in the game, this works while you play.)");
                live = true;
            }
            uint oldHide = rec.BodyHide, oldShow = rec.BodyShow;
            rec.BodyHide = hide;
            rec.BodyShow = show;
            SaveSkinRecord(skinDir, rec);
            if (live || !rec.Enabled || vanilla) return true;   // used when the outfit is turned On / mods are restored
            try {
                SyncAllBodyPartMasks(root, ReadAll(root), false);
            } catch {
                rec.BodyHide = oldHide;
                rec.BodyShow = oldShow;
                SaveSkinRecord(skinDir, rec);
                throw;
            }
            return true;
        }

        static void SyncAllBodyPartMasks(string root, List<SkinRecord> skins, bool forceVanilla) {
            var enabled = new List<BodyPartMasks.SkinMasks>();
            var on = new List<BodyPartMasks.SkinMasks>();   // every outfit that is On (BodyPlan: the in-game Body page)
            foreach (var sk in BakeOrder(skins)) {
                CleanMirroredMasks(root, sk.Slug);
                if (forceVanilla || !sk.Enabled) continue;
                var sm = BodyPartMasks.LoadSkinMasks(EngineLayout.At(root, SkinsFolder, sk.Slug), sk);
                on.Add(sm);
                if (HasMaskInput(sk)) enabled.Add(sm);
            }
            var res = BodyPartMasks.Sync(root, enabled);
            LastMaskSync = res;
            // the plan must describe what the game will load: our layer, or no layer when nothing changes the table
            BodyPlan.Write(root, res.LayerActive || res.RowsChanged == 0 && !res.Notes.Any(n => n.Contains("skipped")) ? BodyPartMasks.BaseTable(root) : null, on);
            OutfitWardrobe.Write(root, skins, forceVanilla);  // in-game Outfits tab (mod/outfits/outfits.h)
            if (res.LayerActive || res.Notes.Count > 0) {
                try {
                    ActivityLog.Record(root, "BODY_MASKS", (res.LayerActive ? res.RowsChanged + " body mesh row set(s) applied" : "no body mask layer")
                        + (res.Notes.Count > 0 ? "; " + string.Join("; ", res.Notes) : ""));
                } catch { }
            }
        }

        // Mod Forge start: rebuild the mask layer when the game loader paused it, a game patch changed the shipped table or
        // the other layer files, or an older Mod Forge left enabled masked skins without a layer (or a mods\shrine-* mirror).
        // Vanilla mode keeps everything off.
        public static void RefreshBodyMasksIfStale(string root) {
            try {
                if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return;
                bool vanilla = VanillaLaunch.IsVanillaMode(root);
                if (LiveBridge.IsGameRunning()) {
                    // The game holds the archives: leave root.rdb and the mask layer alone. shrine-outfits.tsv is a plain file
                    // next to the exe that only the in-game Outfits tab reads (it rereads it when the tab opens), so an old
                    // one (no looks column, unvalidated hints) is still rewritten here; the archives are only read.
                    if (!vanilla && OutfitWardrobe.Stale(root)) {
                        var all = ReadAll(root);
                        if (all.Any(sk => sk.Enabled)) OutfitWardrobe.Write(root, all, false);
                    }
                    return;
                }
                bool need = BodyPartMasks.NeedsRefresh(root);
                if (!need) {
                    var skins = ReadAll(root);
                    bool masked = skins.Any(sk => sk.Enabled && HasMaskInput(sk));
                    bool mirror = skins.Any(sk => Directory.Exists(Path.Combine(root, "mods", "shrine-" + sk.Slug)));
                    // body parts changed in the in-game menu since the last bake (skin.json), or no plan for it yet
                    need = mirror || (!vanilla && BodyPlan.Stale(root, skins)) || (vanilla ? BodyPartMasks.LayerPresent(root) : masked && !BodyPartMasks.LayerPresent(root));
                }
                if (!vanilla && !BakedWithLookPlan(root) && ReadAll(root).Any(sk => sk.Enabled)) {
                    SyncPackageRdb(root, false);  // test7 and older bakes: one look could hold two mods' files (YoRHa crash)
                    return;
                }
                if (need) SyncAllBodyPartMasks(root, ReadAll(root), vanilla);
                else if (!vanilla && OutfitWardrobe.Stale(root) && ReadAll(root).Any(sk => sk.Enabled))
                    OutfitWardrobe.Write(root, ReadAll(root), false);  // installs from before the Outfits tab / before the looks column
            } catch { }
        }

        static void CleanMirroredMasks(string root, string slug) {
            string dstDir = Path.Combine(root, "mods", "shrine-" + slug);
            if (Directory.Exists(dstDir) && !AtomicIo.IsLink(dstDir)) {
                DeleteDirSafe(dstDir);
            }
        }

        static void EnsureCleanOriginals(string pkgDir, string rdbPath, string rdxPath, string origRdb, string origRdx, RdbState state) {
            if (!File.Exists(origRdb) || !File.Exists(origRdx)) {
                // Respect legacy yumia_mod_insert_into_rdb.exe *.original backups if present!
                string legacyRdb = rdbPath + ".original";
                string legacyRdx = rdxPath + ".original";
                string srcRdb = (File.Exists(legacyRdb) && !AtomicIo.IsLink(legacyRdb)) ? legacyRdb : rdbPath;
                string srcRdx = (File.Exists(legacyRdx) && !AtomicIo.IsLink(legacyRdx)) ? legacyRdx : rdxPath;
                File.Copy(srcRdb, origRdb, true);
                File.Copy(srcRdx, origRdx, true);
                state.OrigRdbSha256 = Sha256File(origRdb);
                state.OrigRdxSha256 = Sha256File(origRdx);
                return;
            }

            // Detect external Steam game update / Verify Integrity on root.rdb or root.rdx!
            string curRdbHash = Sha256File(rdbPath);
            string curRdxHash = Sha256File(rdxPath);
            bool rdbExternalChange = !string.Equals(curRdbHash, state.PatchedRdbSha256, StringComparison.OrdinalIgnoreCase)
                && !string.Equals(curRdbHash, state.OrigRdbSha256, StringComparison.OrdinalIgnoreCase);
            bool rdxExternalChange = !string.Equals(curRdxHash, state.PatchedRdxSha256, StringComparison.OrdinalIgnoreCase)
                && !string.Equals(curRdxHash, state.OrigRdxSha256, StringComparison.OrdinalIgnoreCase);

            if (rdbExternalChange) {
                File.Copy(rdbPath, origRdb, true);
                state.OrigRdbSha256 = curRdbHash;
            }
            if (rdxExternalChange) {
                File.Copy(rdxPath, origRdx, true);
                state.OrigRdxSha256 = curRdxHash;
            }
        }

        sealed class VanillaRdbEntry {
            public uint NameHash;
            public uint TkidHash;
            public uint EntryType;
            public byte[] RExtraData;
            public ushort OrigFdataIndex;
            public long OrigFdataOffset;
            public bool HasOrigLoc;
        }

        sealed class FdataIdrkLoc {
            public long Offset;
            public long EntrySize;
            public ulong UncSize;
            public uint Flags;
        }

        sealed class RdbReplacement {
            public uint NameHash;
            public uint TkidHash;
            public uint EntryType;
            public ulong UncSize;
            public uint RdbFlags;
            public byte[] RExtraData;
            public ushort FdataIndex;
            public long FdataOffset;
            public long FdataEntrySize;
        }

        static Dictionary<uint, VanillaRdbEntry> IndexVanillaRdbEntries(byte[] rdb, HashSet<uint> wanted) {
            var found = new Dictionary<uint, VanillaRdbEntry>();
            if (rdb == null || rdb.Length < 32) return found;
            uint hdrSize = BitConverter.ToUInt32(rdb, 8);
            long off = hdrSize;
            while (off + 48 <= rdb.Length && found.Count < wanted.Count) {
                if (rdb[off] != (byte)'I' || rdb[off + 1] != (byte)'D' || rdb[off + 2] != (byte)'R' || rdb[off + 3] != (byte)'K')
                    break;
                ulong entrySize = BitConverter.ToUInt64(rdb, (int)off + 8);
                ulong stringSize = BitConverter.ToUInt64(rdb, (int)off + 16);
                uint entryType = BitConverter.ToUInt32(rdb, (int)off + 32);
                uint nameHash = BitConverter.ToUInt32(rdb, (int)off + 36);
                uint tkidHash = BitConverter.ToUInt32(rdb, (int)off + 40);

                if (wanted.Contains(nameHash)) {
                    int extraLen = (int)entrySize - 48 - (int)stringSize;
                    byte[] rExtra = new byte[Math.Max(0, extraLen)];
                    if (extraLen > 0 && off + 48 + extraLen <= rdb.Length)
                        Buffer.BlockCopy(rdb, (int)off + 48, rExtra, 0, extraLen);

                    var ve = new VanillaRdbEntry {
                        NameHash = nameHash,
                        TkidHash = tkidHash,
                        EntryType = entryType,
                        RExtraData = rExtra
                    };
                    int locOff = (int)off + 48 + Math.Max(0, extraLen);
                    int locLen = (int)stringSize;
                    if (locLen >= 13 && locOff + locLen <= rdb.Length && rdb[locOff] == 0x01) {
                        ushort fidx;
                        long foff;
                        if (TryDecodeLocationOffsetAndIndex(rdb, locOff, locLen, out foff, out fidx)) {
                            ve.HasOrigLoc = true;
                            ve.OrigFdataOffset = foff;
                            ve.OrigFdataIndex = fidx;
                        }
                    }
                    found[nameHash] = ve;
                }
                long step = ((long)entrySize + 3L) & ~3L;
                if (step <= 0) break;
                off += step;
            }
            return found;
        }

        static bool TryDecodeLocationOffsetAndIndex(byte[] buf, int locOff, int locLen, out long fdataOffset, out ushort fdataIndex) {
            fdataOffset = 0;
            fdataIndex = 0;
            if (locLen == 13) {
                fdataOffset = BitConverter.ToUInt32(buf, locOff + 2);
                fdataIndex = BitConverter.ToUInt16(buf, locOff + 10);
                return true;
            }
            if (locLen == 17) {
                uint hi = BitConverter.ToUInt32(buf, locOff + 2) & 0x7FFFFFFFu;
                uint lo = BitConverter.ToUInt32(buf, locOff + 6);
                fdataOffset = ((long)hi << 32) | (long)lo;
                fdataIndex = BitConverter.ToUInt16(buf, locOff + 14);
                return true;
            }
            return false;
        }

        static byte[] ReadVanillaFExtraPrefix4(string pkgDir, Dictionary<ushort, string> rdxByIndex, VanillaRdbEntry ve) {
            if (!ve.HasOrigLoc || rdxByIndex == null) return null;
            string fn;
            if (!rdxByIndex.TryGetValue(ve.OrigFdataIndex, out fn)) return null;
            string full = Path.Combine(pkgDir, fn);
            if (!File.Exists(full) || AtomicIo.IsLink(full)) return null;
            try {
                using (var fs = File.OpenRead(full)) {
                    if (ve.OrigFdataOffset < 0 || ve.OrigFdataOffset + 52 > fs.Length) return null;
                    fs.Seek(ve.OrigFdataOffset, SeekOrigin.Begin);
                    byte[] hdr = new byte[52];
                    if (fs.Read(hdr, 0, 52) != 52) return null;
                    if (hdr[0] != (byte)'I' || hdr[1] != (byte)'D' || hdr[2] != (byte)'R' || hdr[3] != (byte)'K') return null;
                    return new[] { hdr[48], hdr[49], hdr[50], hdr[51] };
                }
            } catch {
                return null;
            }
        }

        // hash -> file for what a loose skin bakes: files/ (common) then the chosen option of each feature (wins on the same hash).
        public static Dictionary<uint, string> ActiveLooseFiles(string skinDir, SkinRecord rec) {
            var map = new Dictionary<uint, string>();
            var dirs = new List<string> { Path.Combine(skinDir, "files") };
            if (rec != null)
                for (int fi = 0; fi < rec.Features.Count; fi++) {
                    string c = rec.Features[fi].Choice;
                    if (!string.IsNullOrEmpty(c) && rec.Features[fi].Options.Contains(c))
                        dirs.Add(Path.Combine(skinDir, "options", fi.ToString(CultureInfo.InvariantCulture), c));
                }
            foreach (string d in dirs) {
                if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                foreach (string f in Directory.EnumerateFiles(d).OrderBy(x => Path.GetFileName(x), StringComparer.OrdinalIgnoreCase)) {
                    if (AtomicIo.IsLink(f)) continue;
                    var m = HexAssetFileRx.Match(Path.GetFileName(f));
                    if (!m.Success) continue;
                    map[uint.Parse(m.Groups[1].Value, NumberStyles.HexNumber, CultureInfo.InvariantCulture)] = f;
                }
            }
            return map;
        }

        // Mask inis of the chosen options (common ones live in masks/).
        public static List<string> ActiveOptionMasks(string skinDir, SkinRecord rec) {
            var list = new List<string>();
            for (int fi = 0; fi < rec.Features.Count; fi++) {
                string c = rec.Features[fi].Choice;
                if (string.IsNullOrEmpty(c) || !rec.Features[fi].Options.Contains(c)) continue;
                string d = Path.Combine(skinDir, "options", fi.ToString(CultureInfo.InvariantCulture), c);
                if (Directory.Exists(d) && !AtomicIo.IsLink(d))
                    list.AddRange(Directory.EnumerateFiles(d).Where(f => IsMaskIni(f) && !AtomicIo.IsLink(f)).OrderBy(f => f, StringComparer.OrdinalIgnoreCase));
            }
            return list;
        }

        static void RecomputeActiveAssets(string skinDir, SkinRecord rec) {
            rec.AssetHashes = ActiveLooseFiles(skinDir, rec).Keys.OrderBy(h => h).ToList();
            rec.AssetCount = rec.AssetHashes.Count;
        }

        // Pick an option for one feature of a loose skin ("" = none, only for optional features); re-bakes if the skin is On.
        public static void SetFeatureChoice(string root, string slug, int featureIndex, string choice) {
            if (string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug)) throw new IOException("Invalid skin identifier.");
            string skinDir = EngineLayout.At(root, SkinsFolder, slug);
            var rec = LoadSkinRecord(skinDir, slug);
            if (rec == null) throw new IOException("Skin metadata not found.");
            if (featureIndex < 0 || featureIndex >= rec.Features.Count) throw new IOException("Unknown option.");
            var f = rec.Features[featureIndex];
            choice = choice ?? "";
            if (choice.Length == 0 ? !f.Optional : !f.Options.Contains(choice)) throw new IOException("\"" + choice + "\" is not a choice for " + f.Name + ".");
            if (string.Equals(f.Choice ?? "", choice, StringComparison.Ordinal)) return;
            if (rec.Enabled && LiveBridge.IsGameRunning()) throw new IOException("Close Nioh 3 before changing outfit options.");
            string old = f.Choice;
            f.Choice = choice;
            RecomputeActiveAssets(skinDir, rec);
            SaveSkinRecord(skinDir, rec);
            if (!rec.Enabled) return;
            try {
                SyncPackageRdb(root, false);
            } catch {
                f.Choice = old;
                RecomputeActiveAssets(skinDir, rec);
                SaveSkinRecord(skinDir, rec);
                throw;
            }
        }

        public static SkinRecord LoadSkin(string root, string slug) {
            if (string.IsNullOrEmpty(root) || string.IsNullOrEmpty(slug) || !ValidSlugRx.IsMatch(slug)) return null;
            return LoadSkinRecord(EngineLayout.At(root, SkinsFolder, slug), slug);
        }

        static List<RdbReplacement> BuildLooseSkinFdata(
            SkinRecord skinRec, string skinDir, string pkgDir, string dstFdataPath, ushort fdataIndex,
            Dictionary<uint, VanillaRdbEntry> vanillaMap, Dictionary<ushort, string> rdxByIndex, Func<uint, bool> bake) {
            var reps = new List<RdbReplacement>();
            string filesDir = Path.Combine(skinDir, "files");
            if (!Directory.Exists(filesDir)) return reps;

            string tempPath = dstFdataPath + ".shrine-tmp-" + Guid.NewGuid().ToString("N");
            try {
                using (var fs = new FileStream(tempPath, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                using (var bw = new BinaryWriter(fs)) {
                    // 16-byte PDRK0000 header (payload size patched at end)
                    bw.Write(Encoding.ASCII.GetBytes("PDRK0000"));
                    bw.Write((uint)16);
                    bw.Write((uint)0);

                    foreach (var kv in ActiveLooseFiles(skinDir, skinRec).OrderBy(k => k.Key)) {
                        string src = kv.Value;
                        uint nh = kv.Key;
                        VanillaRdbEntry ve;
                        if (vanillaMap == null || !vanillaMap.TryGetValue(nh, out ve)) continue;
                        if (bake != null && !bake(nh)) continue;  // LookPlan: that look is shown whole by another outfit

                        byte[] payload = File.ReadAllBytes(src);
                        byte[] fExtra = new byte[ve.RExtraData.Length];
                        Buffer.BlockCopy(ve.RExtraData, 0, fExtra, 0, fExtra.Length);
                        if (fExtra.Length >= 4) {
                            byte[] prefix4 = ReadVanillaFExtraPrefix4(pkgDir, rdxByIndex, ve);
                            if (prefix4 != null) Buffer.BlockCopy(prefix4, 0, fExtra, 0, 4);
                        }

                        long entryOffset = fs.Position;
                        long fdataEntrySize = 48L + fExtra.Length + payload.Length;
                        bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                        bw.Write((ulong)fdataEntrySize);
                        bw.Write((ulong)payload.Length);
                        bw.Write((ulong)payload.Length);
                        bw.Write(ve.EntryType);
                        bw.Write(ve.NameHash);
                        bw.Write(ve.TkidHash);
                        bw.Write((uint)0); // uncompressed
                        bw.Write(fExtra);
                        bw.Write(payload);

                        int pad = (int)((4 - (fs.Position % 4)) % 4);
                        for (int p = 0; p < pad; p++) bw.Write((byte)0);

                        reps.Add(new RdbReplacement {
                            NameHash = ve.NameHash,
                            TkidHash = ve.TkidHash,
                            EntryType = ve.EntryType,
                            UncSize = (ulong)payload.Length,
                            RdbFlags = FlagExternalFdata,
                            RExtraData = ve.RExtraData,
                            FdataIndex = fdataIndex,
                            FdataOffset = entryOffset,
                            FdataEntrySize = fdataEntrySize
                        });
                    }

                    long endPos = fs.Position;
                    fs.Seek(12, SeekOrigin.Begin);
                    bw.Write((uint)Math.Min(endPos, (long)uint.MaxValue));
                }

                if (File.Exists(dstFdataPath)) File.Replace(tempPath, dstFdataPath, null);
                else File.Move(tempPath, dstFdataPath);
            } finally {
                if (File.Exists(tempPath)) {
                    try { File.Delete(tempPath); } catch { }
                }
            }
            return reps;
        }

        static Dictionary<uint, FdataIdrkLoc> ScanFdataIdrks(string fdataPath) {
            var map = new Dictionary<uint, FdataIdrkLoc>();
            using (var fs = File.OpenRead(fdataPath))
            using (var br = new BinaryReader(fs)) {
                if (fs.Length < 16) return map;
                string magic = Encoding.ASCII.GetString(br.ReadBytes(8));
                if (magic != "PDRK0000") throw new IOException("Invalid .fdata header (expected PDRK0000).");
                uint hdrSize = br.ReadUInt32();
                fs.Seek(hdrSize, SeekOrigin.Begin);
                while (fs.Position + 48 <= fs.Length) {
                    long start = fs.Position;
                    byte[] m = br.ReadBytes(8);
                    if (m[0] != (byte)'I' || m[1] != (byte)'D' || m[2] != (byte)'R' || m[3] != (byte)'K') {
                        // Advance to next 4-byte aligned IDRK0000 if padding/header present
                        fs.Seek(start + 4, SeekOrigin.Begin);
                        continue;
                    }
                    ulong entrySize = br.ReadUInt64();
                    br.ReadUInt64(); // compressed/string size
                    ulong uncSize = br.ReadUInt64();
                    br.ReadUInt32(); // entry_type
                    uint nameHash = br.ReadUInt32();
                    br.ReadUInt32(); // tkid_hash
                    uint flags = br.ReadUInt32();
                    map[nameHash] = new FdataIdrkLoc {
                        Offset = start,
                        EntrySize = (long)entrySize,
                        UncSize = uncSize,
                        Flags = flags
                    };
                    long next = start + (((long)entrySize + 3L) & ~3L);
                    if (next <= start || next > fs.Length) break;
                    fs.Seek(next, SeekOrigin.Begin);
                }
            }
            return map;
        }

        static List<Tuple<ushort, uint>> ParseRdx(byte[] rdxBytes) {
            var list = new List<Tuple<ushort, uint>>();
            for (int i = 0; i + 8 <= rdxBytes.Length; i += 8) {
                ushort idx = BitConverter.ToUInt16(rdxBytes, i);
                uint hash = BitConverter.ToUInt32(rdxBytes, i + 4);
                list.Add(Tuple.Create(idx, hash));
            }
            return list;
        }

        static byte[] BuildRebuiltRdx(byte[] origRdx, List<Tuple<ushort, uint>> appends) {
            using (var ms = new MemoryStream(origRdx.Length + appends.Count * 8))
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(origRdx);
                foreach (var a in appends) {
                    bw.Write(a.Item1);
                    bw.Write((byte)0xFF);
                    bw.Write((byte)0xFF);
                    bw.Write(a.Item2);
                }
                return ms.ToArray();
            }
        }

        static void WriteVarInt(BinaryWriter bw, long val) {
            if (val >= 0 && val < 0x80000000L) {
                bw.Write((uint)val);
            } else {
                uint hi = (uint)((val >> 32) & 0x7FFFFFFFL) | 0x80000000u;
                uint lo = (uint)(val & 0xFFFFFFFFL);
                bw.Write(hi);
                bw.Write(lo);
            }
        }

        static byte[] BuildRdbLocation(long fdataOffset, long fdataEntrySize, ushort fdataIndex) {
            using (var ms = new MemoryStream(20))
            using (var bw = new BinaryWriter(ms)) {
                bw.Write((byte)0x01);
                bw.Write((byte)0x04);
                WriteVarInt(bw, fdataOffset);
                WriteVarInt(bw, fdataEntrySize);
                bw.Write(fdataIndex);
                bw.Write((byte)0x00);
                return ms.ToArray();
            }
        }

        static byte[] BuildRebuiltRdb(byte[] origRdb, Dictionary<uint, RdbReplacement> replacements) {
            if (origRdb.Length < 32) throw new IOException("package\\root.rdb is truncated.");
            uint hdrSize = BitConverter.ToUInt32(origRdb, 8);
            using (var ms = new MemoryStream(origRdb.Length + 65536))
            using (var bw = new BinaryWriter(ms)) {
                bw.Write(origRdb, 0, (int)hdrSize);
                long off = hdrSize;
                while (off + 48 <= origRdb.Length) {
                    if (origRdb[off] != (byte)'I' || origRdb[off + 1] != (byte)'D' || origRdb[off + 2] != (byte)'R' || origRdb[off + 3] != (byte)'K') {
                        bw.Write(origRdb, (int)off, origRdb.Length - (int)off);
                        break;
                    }
                    ulong entrySize = BitConverter.ToUInt64(origRdb, (int)off + 8);
                    uint nameHash = BitConverter.ToUInt32(origRdb, (int)off + 36);
                    long step = ((long)entrySize + 3L) & ~3L;
                    if (step <= 0 || off + step > origRdb.Length) {
                        bw.Write(origRdb, (int)off, origRdb.Length - (int)off);
                        break;
                    }

                    RdbReplacement rep;
                    if (replacements.TryGetValue(nameHash, out rep)) {
                        byte[] loc = BuildRdbLocation(rep.FdataOffset, rep.FdataEntrySize, rep.FdataIndex);
                        byte[] rExtra = rep.RExtraData ?? new byte[0];
                        ulong newEntrySize = (ulong)(48 + rExtra.Length + loc.Length);
                        bw.Write(Encoding.ASCII.GetBytes("IDRK0000"));
                        bw.Write(newEntrySize);
                        bw.Write((ulong)loc.Length);
                        bw.Write(rep.UncSize);
                        bw.Write(rep.EntryType);
                        bw.Write(rep.NameHash);
                        bw.Write(rep.TkidHash);
                        bw.Write(rep.RdbFlags);
                        bw.Write(rExtra);
                        bw.Write(loc);
                        int pad = (int)((4 - (newEntrySize % 4)) % 4);
                        for (int p = 0; p < pad; p++) bw.Write((byte)0);
                    } else {
                        bw.Write(origRdb, (int)off, (int)step);
                    }
                    off += step;
                }
                return ms.ToArray();
            }
        }

        sealed class YumiaFileEntry {
            public uint NameHash;
            public uint TkidHash;
            public uint EntryType;
            public byte[] RExtraData;
        }

        sealed class YumiaModJson {
            public uint FdataHash;
            public List<YumiaFileEntry> Files = new List<YumiaFileEntry>();
        }

        static YumiaModJson ParseYumiaJson(string jsonPath) {
            var ser = new JavaScriptSerializer { MaxJsonLength = 32 * 1024 * 1024 };
            var obj = ser.DeserializeObject(File.ReadAllText(jsonPath, Encoding.UTF8)) as Dictionary<string, object>;
            if (obj == null || !obj.ContainsKey("fdata_hash") || !obj.ContainsKey("files"))
                throw new IOException("Invalid .yumiamod.json metadata.");
            var res = new YumiaModJson {
                FdataHash = Convert.ToUInt32(obj["fdata_hash"], CultureInfo.InvariantCulture)
            };
            var files = obj["files"] as object[];
            if (files != null) {
                foreach (var item in files) {
                    var f = item as Dictionary<string, object>;
                    if (f == null) continue;
                    string rB64 = f.ContainsKey("r_extradata") ? Convert.ToString(f["r_extradata"], CultureInfo.InvariantCulture) : "";
                    res.Files.Add(new YumiaFileEntry {
                        NameHash = Convert.ToUInt32(f["name_hash"], CultureInfo.InvariantCulture),
                        TkidHash = Convert.ToUInt32(f["tkid_hash"], CultureInfo.InvariantCulture),
                        EntryType = Convert.ToUInt32(f["entry_type"], CultureInfo.InvariantCulture),
                        RExtraData = string.IsNullOrEmpty(rB64) ? new byte[0] : Convert.FromBase64String(rB64)
                    });
                }
            }
            return res;
        }

        static HashSet<uint> ReadAllUsedFdataHashes(string root) {
            var used = new HashSet<uint>();
            try {
                string rdx = EngineLayout.At(root, "package", "root.rdx");
                if (File.Exists(rdx) && !AtomicIo.IsLink(rdx)) {
                    foreach (var e in ParseRdx(File.ReadAllBytes(rdx))) used.Add(e.Item2);
                }
            } catch { }
            foreach (var sk in ReadAll(root)) used.Add(sk.FdataHash);
            return used;
        }

        static void SaveSkinRecord(string skinDir, SkinRecord rec) {
            var dict = new Dictionary<string, object> {
                { "schema", 1 },
                { "slug", rec.Slug },
                { "displayName", rec.DisplayName ?? rec.Slug },
                { "description", rec.Description ?? "" },
                { "kind", rec.Kind ?? "loose" },
                { "enabled", rec.Enabled },
                { "enabledAt", rec.EnabledAt.ToString(CultureInfo.InvariantCulture) },
                { "fdataHash", rec.FdataHash },
                { "assetCount", rec.AssetCount },
                { "assetHashes", rec.AssetHashes.Select(h => (object)h).ToArray() },
                { "bodyPartMasks", rec.BodyPartMasks.Select(m => (object)m).ToArray() },
                { "maskEra", rec.MaskEra ?? "" },
                { "features", rec.Features.Select(f => (object)new Dictionary<string, object> {
                    { "name", f.Name ?? "" }, { "directory", f.Directory ?? "" }, { "optional", f.Optional },
                    { "options", f.Options.Select(o => (object)o).ToArray() }, { "choice", f.Choice ?? "" } }).ToArray() },
                { "bytes", rec.Bytes },
                { "bodyHide", rec.BodyHide },
                { "bodyShow", rec.BodyShow }
            };
            string json = new JavaScriptSerializer().Serialize(dict);
            AtomicIo.WriteBytesAtomic(skinDir, Path.Combine(skinDir, SkinManifestName),
                new UTF8Encoding(false).GetBytes(json), "skin.json is a link.");
        }

        static SkinRecord LoadSkinRecord(string skinDir, string slug) {
            string path = Path.Combine(skinDir, SkinManifestName);
            if (!File.Exists(path) || AtomicIo.IsLink(path)) return null;
            try {
                var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (obj == null) return null;
                var rec = new SkinRecord {
                    Slug = slug,
                    DisplayName = obj.ContainsKey("displayName") ? Convert.ToString(obj["displayName"], CultureInfo.InvariantCulture) : slug,
                    Description = obj.ContainsKey("description") ? Convert.ToString(obj["description"], CultureInfo.InvariantCulture) : "",
                    Kind = obj.ContainsKey("kind") ? Convert.ToString(obj["kind"], CultureInfo.InvariantCulture) : "loose",
                    Enabled = obj.ContainsKey("enabled") && Convert.ToBoolean(obj["enabled"], CultureInfo.InvariantCulture),
                    EnabledAt = obj.ContainsKey("enabledAt") ? ParseLong(obj["enabledAt"]) : 0L,
                    FdataHash = obj.ContainsKey("fdataHash") ? Convert.ToUInt32(obj["fdataHash"], CultureInfo.InvariantCulture) : 0u,
                    AssetCount = obj.ContainsKey("assetCount") ? Convert.ToInt32(obj["assetCount"], CultureInfo.InvariantCulture) : 0,
                    Bytes = obj.ContainsKey("bytes") ? Convert.ToInt64(obj["bytes"], CultureInfo.InvariantCulture) : 0L
                };
                var ah = obj.ContainsKey("assetHashes") ? obj["assetHashes"] as object[] : null;
                if (ah != null) foreach (var x in ah) rec.AssetHashes.Add(Convert.ToUInt32(x, CultureInfo.InvariantCulture));
                var bm = obj.ContainsKey("bodyPartMasks") ? obj["bodyPartMasks"] as object[] : null;
                if (bm != null) foreach (var x in bm) rec.BodyPartMasks.Add(Convert.ToString(x, CultureInfo.InvariantCulture));
                if (obj.ContainsKey("maskEra")) rec.MaskEra = Convert.ToString(obj["maskEra"], CultureInfo.InvariantCulture);
                var feats = obj.ContainsKey("features") ? obj["features"] as object[] : null;
                if (feats != null) {
                    foreach (var fo in feats) {
                        var fd = fo as Dictionary<string, object>;
                        if (fd == null) continue;
                        var f = new SkinFeature {
                            Name = fd.ContainsKey("name") ? Convert.ToString(fd["name"], CultureInfo.InvariantCulture) : "",
                            Directory = fd.ContainsKey("directory") ? Convert.ToString(fd["directory"], CultureInfo.InvariantCulture) : "",
                            Optional = fd.ContainsKey("optional") && Convert.ToBoolean(fd["optional"], CultureInfo.InvariantCulture),
                            Choice = fd.ContainsKey("choice") ? Convert.ToString(fd["choice"], CultureInfo.InvariantCulture) : ""
                        };
                        var opts = fd.ContainsKey("options") ? fd["options"] as object[] : null;
                        if (opts != null) foreach (var o in opts) {
                            string on = Convert.ToString(o, CultureInfo.InvariantCulture);
                            if (!string.IsNullOrEmpty(on) && on.IndexOfAny(Path.GetInvalidFileNameChars()) < 0 && on != "." && on != "..") f.Options.Add(on);
                        }
                        rec.Features.Add(f);
                    }
                }
                if (rec.AssetCount == 0) rec.AssetCount = rec.AssetHashes.Count;
                uint bh = obj.ContainsKey("bodyHide") ? ParseUInt(obj["bodyHide"]) : 0u, bs = obj.ContainsKey("bodyShow") ? ParseUInt(obj["bodyShow"]) : 0u;
                BodyRegions.Normalize(ref bh, ref bs);
                rec.BodyHide = bh; rec.BodyShow = bs;
                return rec;
            } catch {
                return null;
            }
        }

        sealed class RdbState {
            public string OrigRdbSha256 = "";
            public string OrigRdxSha256 = "";
            public string PatchedRdbSha256 = "";
            public string PatchedRdxSha256 = "";
            public List<string> ManagedFdatas = new List<string>();
            public int LookPlan;  // 1: baked one-mod-per-look (2.0.11-test8+); 0: an older bake that may mix two mods in a look
        }

        static RdbState LoadRdbState(string path) {
            var st = new RdbState();
            if (!File.Exists(path) || AtomicIo.IsLink(path)) return st;
            try {
                var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (obj == null) return st;
                if (obj.ContainsKey("origRdbSha256")) st.OrigRdbSha256 = Convert.ToString(obj["origRdbSha256"], CultureInfo.InvariantCulture) ?? "";
                if (obj.ContainsKey("origRdxSha256")) st.OrigRdxSha256 = Convert.ToString(obj["origRdxSha256"], CultureInfo.InvariantCulture) ?? "";
                if (obj.ContainsKey("patchedRdbSha256")) st.PatchedRdbSha256 = Convert.ToString(obj["patchedRdbSha256"], CultureInfo.InvariantCulture) ?? "";
                if (obj.ContainsKey("patchedRdxSha256")) st.PatchedRdxSha256 = Convert.ToString(obj["patchedRdxSha256"], CultureInfo.InvariantCulture) ?? "";
                if (obj.ContainsKey("lookPlan")) st.LookPlan = Convert.ToInt32(obj["lookPlan"], CultureInfo.InvariantCulture);
                var mf = obj.ContainsKey("managedFdatas") ? obj["managedFdatas"] as object[] : null;
                if (mf != null) foreach (var x in mf) st.ManagedFdatas.Add(Convert.ToString(x, CultureInfo.InvariantCulture));
            } catch { }
            return st;
        }

        static void SaveRdbState(string pkgDir, string path, RdbState st) {
            var dict = new Dictionary<string, object> {
                { "schema", 1 },
                { "origRdbSha256", st.OrigRdbSha256 ?? "" },
                { "origRdxSha256", st.OrigRdxSha256 ?? "" },
                { "patchedRdbSha256", st.PatchedRdbSha256 ?? "" },
                { "patchedRdxSha256", st.PatchedRdxSha256 ?? "" },
                { "managedFdatas", st.ManagedFdatas.Select(x => (object)x).ToArray() },
                { "lookPlan", st.LookPlan }
            };
            string json = new JavaScriptSerializer().Serialize(dict);
            AtomicIo.WriteBytesAtomic(pkgDir, path, new UTF8Encoding(false).GetBytes(json), "shrine-rdb-state.json is a link.");
        }

        static string Sha256File(string path) {
            using (var sha = SHA256.Create())
            using (var fs = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "");
        }

        static string Sha256Bytes(byte[] data) {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "");
        }

        static void DeleteDirSafe(string dir) {
            try {
                if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return;
                Directory.Delete(dir, true);
            } catch { }
        }
    }
}
