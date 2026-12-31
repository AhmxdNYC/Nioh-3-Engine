using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class AudioModRecord {
        public string Folder;        // folder name under <game>/mods/<Folder>/
        public string DisplayName;
        public string Author;
        public string Version;
        public string Description;
        public string Category;
        public bool Enabled;
        public int BankCount;
        public List<string> Banks = new List<string>(); // normalized lowercase 0x<8hex>.srsa / .srst
        public long Bytes;
        public string ClashWith;
        public bool HasLooseLoader;
    }

    public sealed class AudioImportResult {
        public string Folder;
        public string ModName;
        public string DisplayName;
        public int BankCount;
        public long Bytes;
        public bool HasLooseLoader;
        public string Message;
    }

    // Native support for Nioh 3 audio bank mods (.srsa / .srst) installed in <game>/mods/<Folder>/
    // (interoperable with LooseFileLoader and Nioh3AudioModManager by Shadow78).
    // Reads metadata from manifest.ini ([Mod]) as well as mod.json, manifest.json, and nioh3modmanifest.json.
    // Toggling renames bank files between 0x<hex>.srsa/.srst and .shrine-off so LooseFileLoader skips them safely.
    public static class AudioMods {
        public const string AudioPrefix = "audio/";
        public const string ModsFolder = "mods";
        public const string DisabledSuffix = ".shrine-off";

        static readonly Regex BankRx = new Regex(
            @"^(?:0x)?([0-9a-fA-F]{8})\.(srsa|srst)$",
            RegexOptions.IgnoreCase);
        static readonly Regex ValidFolderRx = new Regex(@"^[^\\/:*?""<>|]{1,80}$");
        static readonly string[] MetadataJsonNames = { "mod.json", "manifest.json", "nioh3modmanifest.json" };
        static readonly string[] ReservedWindowsNames = {
            "CON", "PRN", "AUX", "NUL",
            "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
            "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
        };

        public static bool IsAudioModName(string name) {
            return !string.IsNullOrEmpty(name) && name.StartsWith(AudioPrefix, StringComparison.OrdinalIgnoreCase);
        }

        public static string TryParseFolder(string modName) {
            if (!IsAudioModName(modName)) return null;
            string folder = modName.Substring(AudioPrefix.Length);
            if (string.IsNullOrWhiteSpace(folder) || folder == "." || folder == ".."
                || folder.IndexOf('/') >= 0 || folder.IndexOf('\\') >= 0 || !ValidFolderRx.IsMatch(folder))
                return null;
            return folder;
        }

        public static string TryNormalizeBankName(string fileName) {
            if (string.IsNullOrEmpty(fileName)) return null;
            string clean = fileName;
            if (clean.EndsWith(DisabledSuffix, StringComparison.OrdinalIgnoreCase))
                clean = clean.Substring(0, clean.Length - DisabledSuffix.Length);
            var m = BankRx.Match(clean);
            if (!m.Success) return null;
            return "0x" + m.Groups[1].Value.ToLowerInvariant() + "." + m.Groups[2].Value.ToLowerInvariant();
        }

        public static bool HasLooseFileLoader(string root) {
            if (string.IsNullOrWhiteSpace(root)) return false;
            string[] candidates = {
                Path.Combine(root, "plugins", "LooseFileLoader.dll"),
                Path.Combine(root, "LooseFileLoader.dll"),
                Path.Combine(root, "plugins", "LooseFileLoader", "LooseFileLoader.dll")
            };
            foreach (string p in candidates) {
                try { if (File.Exists(p)) return true; } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
            return false;
        }

        // Detects the standalone Nioh3AudioModManager desktop app (Python portable zip or exe folder)
        // so Mod Forge does not dump Python tool files into the game folder.
        public static bool IsAudioManagerTool(string path) {
            if (string.IsNullOrWhiteSpace(path)) return false;
            try {
                if (File.Exists(path)) {
                    string fn = Path.GetFileName(path);
                    if (fn.IndexOf("Nioh3AudioModManager", StringComparison.OrdinalIgnoreCase) >= 0
                        && (fn.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) || RdbSkins.IsSupportedArchive(path))) {
                        if (fn.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) return true;
                        if (fn.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                            using (var z = ZipFile.OpenRead(path)) {
                                foreach (var e in z.Entries) {
                                    string n = (e.FullName ?? "").Replace('\\', '/');
                                    if (n.EndsWith("nioh3amm/__init__.py", StringComparison.OrdinalIgnoreCase)
                                        || n.EndsWith("Nioh3AudioModManager.spec", StringComparison.OrdinalIgnoreCase)
                                        || n.EndsWith("Nioh3AudioModManager.exe", StringComparison.OrdinalIgnoreCase))
                                        return true;
                                }
                            }
                        }
                    }
                    if (path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                        using (var z = ZipFile.OpenRead(path)) {
                            foreach (var e in z.Entries) {
                                string n = (e.FullName ?? "").Replace('\\', '/');
                                if (n.EndsWith("nioh3amm/__init__.py", StringComparison.OrdinalIgnoreCase)
                                    || n.EndsWith("Nioh3AudioModManager.spec", StringComparison.OrdinalIgnoreCase))
                                    return true;
                            }
                        }
                    }
                    return false;
                }
                if (Directory.Exists(path) && !AtomicIo.IsLink(path)) {
                    if (File.Exists(Path.Combine(path, "nioh3amm", "__init__.py"))
                        || File.Exists(Path.Combine(path, "Nioh3AudioModManager.spec"))
                        || File.Exists(Path.Combine(path, "Nioh3AudioModManager.exe")))
                        return true;
                    foreach (string sub in Directory.GetDirectories(path)) {
                        if (AtomicIo.IsLink(sub)) continue;
                        if (File.Exists(Path.Combine(sub, "nioh3amm", "__init__.py"))
                            || File.Exists(Path.Combine(sub, "Nioh3AudioModManager.spec"))
                            || File.Exists(Path.Combine(sub, "Nioh3AudioModManager.exe")))
                            return true;
                    }
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { } catch (InvalidDataException) { }
            return false;
        }

        public static string AudioManagerToolNote(string dropName) {
            return dropName + " is the Nioh 3 Audio Mod Manager companion app (not a game DLL mod). Extract it outside the Nioh 3 folder and run run.bat (or run.sh). Any Nioh 3 audio bank mod (.srsa/.srst .zip or folder) it builds can be dropped straight into Mod Forge, and audio mods installed in mods\\ show up here automatically.";
        }

        // Detects an exported Mods/RDB BGM swap package (manifest.json with format="nioh3-rdb-bgm-mod" + package/root.rdb).
        // Never blindly overwrites package/root.rdb via ImportLoose because that clashes with Mod Forge's outfit overlay.
        public static bool LooksLikeRdbAudioPack(string path, out int trackCount) {
            trackCount = 0;
            if (string.IsNullOrWhiteSpace(path)) return false;
            try {
                if (File.Exists(path) && path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                    using (var z = ZipFile.OpenRead(path)) {
                        ZipArchiveEntry manifestEntry = null;
                        bool hasRootRdb = false;
                        foreach (var e in z.Entries) {
                            string n = (e.FullName ?? "").Replace('\\', '/');
                            if (n.EndsWith("/")) continue;
                            if (n.Equals("manifest.json", StringComparison.OrdinalIgnoreCase)
                                || n.EndsWith("/manifest.json", StringComparison.OrdinalIgnoreCase))
                                manifestEntry = e;
                            if (n.EndsWith("package/root.rdb", StringComparison.OrdinalIgnoreCase)
                                || n.Equals("root.rdb", StringComparison.OrdinalIgnoreCase))
                                hasRootRdb = true;
                        }
                        if (manifestEntry != null && hasRootRdb && manifestEntry.Length <= 512 * 1024) {
                            using (var sr = new StreamReader(manifestEntry.Open(), Encoding.UTF8))
                                return ParseRdbAudioManifest(sr.ReadToEnd(), out trackCount);
                        }
                    }
                    return false;
                }
                if (Directory.Exists(path) && !AtomicIo.IsLink(path)) {
                    string mf = Path.Combine(path, "manifest.json");
                    string rdb = Path.Combine(path, "package", "root.rdb");
                    if (File.Exists(mf) && File.Exists(rdb) && new FileInfo(mf).Length <= 512 * 1024)
                        return ParseRdbAudioManifest(File.ReadAllText(mf, Encoding.UTF8), out trackCount);
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { } catch (InvalidDataException) { }
            return false;
        }

        static bool ParseRdbAudioManifest(string json, out int trackCount) {
            trackCount = 0;
            try {
                var d = new JavaScriptSerializer().DeserializeObject(json) as Dictionary<string, object>;
                if (d == null) return false;
                object fmt;
                if (!d.TryGetValue("format", out fmt) || !string.Equals(Convert.ToString(fmt, CultureInfo.InvariantCulture), "nioh3-rdb-bgm-mod", StringComparison.OrdinalIgnoreCase))
                    return false;
                object tracks;
                if (d.TryGetValue("tracks", out tracks) && tracks is object[])
                    trackCount = ((object[])tracks).Length;
                return true;
            } catch {
                return false;
            }
        }

        public static string RdbAudioPackNote(string dropName, int trackCount) {
            string what = trackCount > 0 ? trackCount + (trackCount == 1 ? " BGM track" : " BGM tracks") : "RDB BGM swaps";
            return dropName + " is a direct RDB audio swap package (" + what + ") containing a pre-built package\\root.rdb. Mod Forge did not overwrite your game's root.rdb because that clashes with Mod Forge's reversible outfit overlay. Install it with Nioh 3 Audio Mod Manager (Mods/RDB tab) while outfits are off, or export a LooseFileLoader (.srsa/.srst) audio mod zip and drop it here.";
        }

        // True when the dropped file/archive/folder contains Nioh 3 audio bank files (.srsa/.srst) and no DLL/ASI/outfit binaries.
        public static bool LooksLikeAudioModPack(string path) {
            if (string.IsNullOrWhiteSpace(path)) return false;
            try {
                if (File.Exists(path)) {
                    if (TryNormalizeBankName(Path.GetFileName(path)) != null) return true;
                    if (!RdbSkins.IsSupportedArchive(path)) return false;
                    if (path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                        int banks = 0;
                        using (var z = ZipFile.OpenRead(path)) {
                            foreach (var e in z.Entries) {
                                if (string.IsNullOrEmpty(e.Name)) continue;
                                if (IsDisqualifyingFile(e.Name)) return false;
                                if (TryNormalizeBankName(e.Name) != null) banks++;
                            }
                        }
                        return banks > 0;
                    }
                    // .rar / .7z: inspect after safe extraction into temp
                    string tmp = Path.Combine(Path.GetTempPath(), "shrine-audio-peek-" + Guid.NewGuid().ToString("N"));
                    try {
                        RdbSkins.ExtractArchiveSafe(path, tmp);
                        return FolderHasOnlyAudioBanks(tmp);
                    } finally {
                        TryDeleteDir(tmp);
                    }
                }
                if (Directory.Exists(path) && !AtomicIo.IsLink(path))
                    return FolderHasOnlyAudioBanks(path);
            } catch (IOException) { } catch (UnauthorizedAccessException) { } catch (InvalidDataException) { }
            return false;
        }

        static bool IsDisqualifyingFile(string fileName) {
            string ext = Path.GetExtension(fileName ?? "");
            return ext.Equals(".asi", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".dll", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".exe", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".g1m", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".g1t", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".fdata", StringComparison.OrdinalIgnoreCase)
                || ext.Equals(".rdb", StringComparison.OrdinalIgnoreCase);
        }

        static bool FolderHasOnlyAudioBanks(string dir) {
            int banks = 0;
            var stack = new Stack<string>();
            stack.Push(dir);
            while (stack.Count > 0) {
                string d = stack.Pop();
                foreach (string f in Directory.GetFiles(d)) {
                    string name = Path.GetFileName(f);
                    if (IsDisqualifyingFile(name)) return false;
                    if (TryNormalizeBankName(name) != null) banks++;
                }
                foreach (string sub in Directory.GetDirectories(d)) {
                    if (AtomicIo.IsLink(sub)) continue;
                    string sn = Path.GetFileName(sub);
                    if (sn.Equals("__MACOSX", StringComparison.OrdinalIgnoreCase)) continue;
                    stack.Push(sub);
                }
            }
            return banks > 0;
        }

        // Import a dropped .srsa/.srst file, archive (.zip/.rar/.7z), or folder into <game>/mods/<FolderName>/.
        // Starts Off (.shrine-off) so dropping a mod never causes surprise conflicts until the player switches it On.
        public static AudioImportResult ImportAudioModPack(string root, string path) {
            if (string.IsNullOrWhiteSpace(root)) throw new IOException("Set the Nioh 3 game folder first.");
            if (string.IsNullOrWhiteSpace(path)) throw new IOException("Drop an audio mod file or folder.");
            path = Path.GetFullPath(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
            if (AtomicIo.IsLink(path)) throw new IOException("Links are not imported.");

            string owned = null;
            try {
                string scanDir;
                string fallbackName;
                if (File.Exists(path)) {
                    if (TryNormalizeBankName(Path.GetFileName(path)) != null) {
                        owned = Path.Combine(Path.GetTempPath(), "shrine-audio-" + Guid.NewGuid().ToString("N"));
                        Directory.CreateDirectory(owned);
                        File.Copy(path, Path.Combine(owned, Path.GetFileName(path)));
                        scanDir = owned;
                        fallbackName = Path.GetFileNameWithoutExtension(path);
                    } else if (RdbSkins.IsSupportedArchive(path)) {
                        owned = Path.Combine(Path.GetTempPath(), "shrine-audio-" + Guid.NewGuid().ToString("N"));
                        RdbSkins.ExtractArchiveSafe(path, owned);
                        scanDir = UnwrapSingleDir(owned);
                        fallbackName = Path.GetFileNameWithoutExtension(path);
                    } else {
                        throw new IOException("Not a supported Nioh 3 audio mod file.");
                    }
                } else if (Directory.Exists(path)) {
                    scanDir = UnwrapSingleDir(path);
                    fallbackName = Path.GetFileName(path);
                } else {
                    throw new IOException("Audio mod path not found.");
                }

                var banks = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase); // normalized -> source path
                var metadataFiles = new List<KeyValuePair<string, string>>(); // filename -> source path
                CollectAudioFiles(scanDir, banks, metadataFiles);
                if (banks.Count == 0)
                    throw new IOException("No Nioh 3 audio bank files (.srsa / .srst) were found.");

                var meta = ReadMetadataFromFolder(scanDir, metadataFiles);
                string displayName = !string.IsNullOrWhiteSpace(meta.DisplayName) ? meta.DisplayName.Trim() : fallbackName;
                string folderName = SanitizeFolderName(displayName);
                string modsRoot = Path.Combine(root, ModsFolder);
                Directory.CreateDirectory(modsRoot);
                string destDir = Path.Combine(modsRoot, folderName);
                if (Directory.Exists(destDir) && AtomicIo.IsLink(destDir))
                    throw new IOException("Target audio mod folder is a link and cannot be overwritten.");

                // Preserve existing enabled state if updating the same folder; brand-new drops start Off (.shrine-off).
                bool keepOn = false;
                if (Directory.Exists(destDir)) {
                    foreach (string existing in Directory.GetFiles(destDir)) {
                        string en = Path.GetFileName(existing);
                        if (!en.EndsWith(DisabledSuffix, StringComparison.OrdinalIgnoreCase) && TryNormalizeBankName(en) != null) {
                            keepOn = true;
                            break;
                        }
                    }
                } else {
                    Directory.CreateDirectory(destDir);
                }

                long totalBytes = 0;
                foreach (var kv in banks) {
                    string norm = kv.Key;
                    string src = kv.Value;
                    string onTarget = Path.Combine(destDir, norm);
                    string offTarget = onTarget + DisabledSuffix;
                    string dst = keepOn ? onTarget : offTarget;
                    string other = keepOn ? offTarget : onTarget;
                    if (File.Exists(other)) File.Delete(other);
                    File.Copy(src, dst, true);
                    totalBytes += new FileInfo(dst).Length;
                }
                foreach (var mf in metadataFiles) {
                    string dst = Path.Combine(destDir, mf.Key);
                    if (!File.Exists(dst) || mf.Key.Equals("manifest.ini", StringComparison.OrdinalIgnoreCase))
                        File.Copy(mf.Value, dst, true);
                }

                bool hasLoader = HasLooseFileLoader(root);
                string sizeStr = FormatSize(totalBytes);
                string note = "Installed into " + ModsFolder + "\\" + folderName + " (" + banks.Count
                    + (banks.Count == 1 ? " audio bank" : " audio banks") + ", " + sizeStr
                    + (keepOn ? "; updated in place" : "; starts Off — toggle On in Mod Forge") + ").";
                if (!hasLoader)
                    note += " Note: install LooseFileLoader in plugins\\ so Nioh 3 loads loose .srsa/.srst banks.";

                return new AudioImportResult {
                    Folder = folderName,
                    ModName = AudioPrefix + folderName,
                    DisplayName = displayName,
                    BankCount = banks.Count,
                    Bytes = totalBytes,
                    HasLooseLoader = hasLoader,
                    Message = note
                };
            } finally {
                if (owned != null) TryDeleteDir(owned);
            }
        }

        public static List<AudioModRecord> ReadAll(string root) {
            var list = new List<AudioModRecord>();
            if (string.IsNullOrWhiteSpace(root)) return list;
            string modsDir = Path.Combine(root, ModsFolder);
            if (!Directory.Exists(modsDir) || AtomicIo.IsLink(modsDir)) return list;

            bool hasLoader = HasLooseFileLoader(root);
            string[] dirs;
            try { dirs = Directory.GetDirectories(modsDir); }
            catch (IOException) { return list; }
            catch (UnauthorizedAccessException) { return list; }

            Array.Sort(dirs, StringComparer.OrdinalIgnoreCase);
            foreach (string dir in dirs) {
                if (AtomicIo.IsLink(dir)) continue;
                string folder = Path.GetFileName(dir);
                if (string.IsNullOrEmpty(folder) || folder.StartsWith(".", StringComparison.Ordinal)) continue;

                var active = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var parked = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                long bytes = 0;
                try {
                    foreach (string f in Directory.GetFiles(dir)) {
                        if (AtomicIo.IsLink(f)) continue;
                        string fn = Path.GetFileName(f);
                        string norm = TryNormalizeBankName(fn);
                        if (norm == null) continue;
                        if (fn.EndsWith(DisabledSuffix, StringComparison.OrdinalIgnoreCase)) parked.Add(norm);
                        else active.Add(norm);
                        try { bytes += new FileInfo(f).Length; } catch (IOException) { }
                    }
                } catch (IOException) { continue; } catch (UnauthorizedAccessException) { continue; }

                if (active.Count == 0 && parked.Count == 0) continue;

                var allBanks = active.Union(parked, StringComparer.OrdinalIgnoreCase).OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToList();
                var meta = ReadMetadataFromFolder(dir, null);
                list.Add(new AudioModRecord {
                    Folder = folder,
                    DisplayName = !string.IsNullOrWhiteSpace(meta.DisplayName) ? meta.DisplayName : folder,
                    Author = meta.Author,
                    Version = meta.Version,
                    Description = meta.Description,
                    Category = meta.Category,
                    Enabled = active.Count > 0,
                    BankCount = allBanks.Count,
                    Banks = allBanks,
                    Bytes = bytes,
                    HasLooseLoader = hasLoader
                });
            }

            // Detect bank hash clashes across enabled audio mods.
            var bankOwners = new Dictionary<string, List<AudioModRecord>>(StringComparer.OrdinalIgnoreCase);
            foreach (var rec in list) {
                if (!rec.Enabled) continue;
                foreach (string b in rec.Banks) {
                    List<AudioModRecord> owners;
                    if (!bankOwners.TryGetValue(b, out owners)) {
                        owners = new List<AudioModRecord>();
                        bankOwners[b] = owners;
                    }
                    owners.Add(rec);
                }
            }
            foreach (var kv in bankOwners) {
                if (kv.Value.Count < 2) continue;
                foreach (var rec in kv.Value) {
                    var others = kv.Value.Where(o => o != rec).Select(o => o.DisplayName).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
                    if (others.Length > 0 && string.IsNullOrEmpty(rec.ClashWith))
                        rec.ClashWith = string.Join(", ", others) + " (" + kv.Key + ")";
                }
            }
            return list;
        }

        public static bool ToggleAudioMod(string root, string folder) {
            if (string.IsNullOrWhiteSpace(root)) throw new IOException("Set the Nioh 3 game folder first.");
            string clean = TryParseFolder(AudioPrefix + folder);
            if (clean == null) throw new IOException("Choose an audio mod with a valid folder name.");
            string dir = Path.Combine(root, ModsFolder, clean);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir))
                throw new IOException("Audio mod folder not found: " + ModsFolder + "\\" + clean);

            var files = Directory.GetFiles(dir).Where(f => !AtomicIo.IsLink(f) && TryNormalizeBankName(Path.GetFileName(f)) != null).ToList();
            if (files.Count == 0)
                throw new IOException("No audio bank files (.srsa/.srst) found in " + ModsFolder + "\\" + clean + ".");

            bool anyOn = files.Any(f => !Path.GetFileName(f).EndsWith(DisabledSuffix, StringComparison.OrdinalIgnoreCase));
            bool targetOn = !anyOn;
            foreach (string f in files) {
                string fn = Path.GetFileName(f);
                bool isOff = fn.EndsWith(DisabledSuffix, StringComparison.OrdinalIgnoreCase);
                if (targetOn && isOff) {
                    string dst = f.Substring(0, f.Length - DisabledSuffix.Length);
                    if (File.Exists(dst)) File.Delete(dst);
                    File.Move(f, dst);
                } else if (!targetOn && !isOff) {
                    string dst = f + DisabledSuffix;
                    if (File.Exists(dst)) File.Delete(dst);
                    File.Move(f, dst);
                }
            }
            return targetOn;
        }

        public static List<string> DeleteAudioMod(string root, string folder) {
            var removed = new List<string>();
            if (string.IsNullOrWhiteSpace(root)) throw new IOException("Set the Nioh 3 game folder first.");
            string clean = TryParseFolder(AudioPrefix + folder);
            if (clean == null) throw new IOException("Choose an audio mod with a valid folder name.");
            string dir = Path.Combine(root, ModsFolder, clean);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir))
                return removed;
            foreach (string f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories))
                removed.Add(EngineLayout.Rel(root, f));
            Directory.Delete(dir, true);
            return removed;
        }

        public static string BuildMetaLine(AudioModRecord rec) {
            var parts = new List<string>();
            parts.Add(rec.BankCount + (rec.BankCount == 1 ? " audio bank" : " audio banks"));
            if (!string.IsNullOrWhiteSpace(rec.Version)) parts.Add("v" + rec.Version.TrimStart('v', 'V'));
            if (!string.IsNullOrWhiteSpace(rec.Author)) parts.Add("by " + rec.Author);
            parts.Add("LooseFileLoader");
            if (!rec.HasLooseLoader) parts.Add("Needs LooseFileLoader in plugins\\");
            if (!string.IsNullOrWhiteSpace(rec.ClashWith)) parts.Add("Shares bank with " + rec.ClashWith);
            return string.Join(" · ", parts.ToArray());
        }

        // ---- helpers --------------------------------------------------------------------------------------------

        sealed class AudioMeta {
            public string DisplayName, Author, Version, Description, Category;
        }

        static AudioMeta ReadMetadataFromFolder(string dir, List<KeyValuePair<string, string>> stagedMeta) {
            var meta = new AudioMeta();
            // 1. manifest.ini takes priority (Mod Forge creator manifest)
            string iniPath = FindMetaFile(dir, stagedMeta, "manifest.ini");
            if (iniPath != null) ReadManifestIni(iniPath, meta);

            // 2. Fill any missing fields from mod.json / manifest.json / nioh3modmanifest.json
            foreach (string jname in MetadataJsonNames) {
                string jp = FindMetaFile(dir, stagedMeta, jname);
                if (jp != null) ReadMetadataJson(jp, meta);
            }
            return meta;
        }

        static string FindMetaFile(string dir, List<KeyValuePair<string, string>> stagedMeta, string fileName) {
            if (stagedMeta != null) {
                foreach (var kv in stagedMeta)
                    if (kv.Key.Equals(fileName, StringComparison.OrdinalIgnoreCase) && File.Exists(kv.Value))
                        return kv.Value;
            }
            string direct = Path.Combine(dir, fileName);
            return File.Exists(direct) && !AtomicIo.IsLink(direct) ? direct : null;
        }

        static void ReadManifestIni(string path, AudioMeta meta) {
            try {
                if (new FileInfo(path).Length > 256 * 1024) return;
                bool inMod = false;
                foreach (string raw in File.ReadAllLines(path, Encoding.UTF8)) {
                    string line = raw.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[') {
                        int end = line.IndexOf(']');
                        inMod = end > 1 && line.Substring(1, end - 1).Trim().Equals("Mod", StringComparison.OrdinalIgnoreCase);
                        continue;
                    }
                    if (!inMod) continue;
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string k = line.Substring(0, eq).Trim();
                    string v = line.Substring(eq + 1).Trim();
                    if (v.Length == 0) continue;
                    if (k.Equals("DisplayName", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.DisplayName)) meta.DisplayName = v;
                    else if (k.Equals("Name", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.DisplayName)) meta.DisplayName = v;
                    else if (k.Equals("Author", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.Author)) meta.Author = v;
                    else if (k.Equals("Version", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.Version)) meta.Version = v;
                    else if (k.Equals("Description", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.Description)) meta.Description = v;
                    else if (k.Equals("Category", StringComparison.OrdinalIgnoreCase) && string.IsNullOrEmpty(meta.Category)) meta.Category = v;
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        static void ReadMetadataJson(string path, AudioMeta meta) {
            try {
                if (new FileInfo(path).Length > 2 * 1024 * 1024) return;
                var d = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (d == null) return;
                if (string.IsNullOrEmpty(meta.DisplayName)) meta.DisplayName = PickStr(d, "mod_name", "name", "display_name");
                if (string.IsNullOrEmpty(meta.Author)) meta.Author = PickStr(d, "author");
                if (string.IsNullOrEmpty(meta.Version)) meta.Version = PickStr(d, "version");
                if (string.IsNullOrEmpty(meta.Description)) meta.Description = PickStr(d, "description", "summary");
                if (string.IsNullOrEmpty(meta.Category)) meta.Category = PickStr(d, "category");
            } catch { }
        }

        static string PickStr(Dictionary<string, object> d, params string[] keys) {
            foreach (string k in keys) {
                object v;
                if (!d.TryGetValue(k, out v) || v == null || v is bool) continue;
                string s = Convert.ToString(v, CultureInfo.InvariantCulture).Trim();
                if (s.Length > 0) return s;
            }
            return null;
        }

        static void CollectAudioFiles(string dir, Dictionary<string, string> banks, List<KeyValuePair<string, string>> meta) {
            var stack = new Stack<string>();
            stack.Push(dir);
            while (stack.Count > 0) {
                string d = stack.Pop();
                foreach (string f in Directory.GetFiles(d)) {
                    if (AtomicIo.IsLink(f)) continue;
                    string fn = Path.GetFileName(f);
                    string norm = TryNormalizeBankName(fn);
                    if (norm != null) {
                        if (!banks.ContainsKey(norm)) banks[norm] = f;
                        continue;
                    }
                    if (fn.Equals("manifest.ini", StringComparison.OrdinalIgnoreCase)
                        || MetadataJsonNames.Any(m => m.Equals(fn, StringComparison.OrdinalIgnoreCase))) {
                        if (!meta.Any(kv => kv.Key.Equals(fn, StringComparison.OrdinalIgnoreCase)))
                            meta.Add(new KeyValuePair<string, string>(fn, f));
                    }
                }
                foreach (string sub in Directory.GetDirectories(d)) {
                    if (AtomicIo.IsLink(sub)) continue;
                    string sn = Path.GetFileName(sub);
                    if (sn.Equals("__MACOSX", StringComparison.OrdinalIgnoreCase)) continue;
                    stack.Push(sub);
                }
            }
        }

        static string UnwrapSingleDir(string dir) {
            string cur = dir;
            for (int depth = 0; depth < 4; depth++) {
                var files = Directory.GetFiles(cur).Where(f => {
                    string n = Path.GetFileName(f);
                    return !n.Equals(".DS_Store", StringComparison.OrdinalIgnoreCase)
                        && !n.Equals("Thumbs.db", StringComparison.OrdinalIgnoreCase);
                }).ToArray();
                var subs = Directory.GetDirectories(cur).Where(s => !AtomicIo.IsLink(s)
                    && !Path.GetFileName(s).Equals("__MACOSX", StringComparison.OrdinalIgnoreCase)).ToArray();
                if (files.Length != 0 || subs.Length != 1) break;
                cur = subs[0];
            }
            return cur;
        }

        static string SanitizeFolderName(string name) {
            var sb = new StringBuilder();
            foreach (char c in (name ?? "").Trim()) {
                if (c < 0x20 || "\\/:*?\"<>|".IndexOf(c) >= 0) sb.Append('_');
                else sb.Append(c);
            }
            string clean = sb.ToString().Trim(' ', '.');
            if (clean.Length > 64) clean = clean.Substring(0, 64).Trim(' ', '.');
            if (clean.Length == 0 || ReservedWindowsNames.Contains(clean.ToUpperInvariant())) clean = "AudioMod";
            return clean;
        }

        static string FormatSize(long bytes) {
            if (bytes >= 1048576) return (bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
            return Math.Max(1, bytes / 1024) + " KB";
        }

        static void TryDeleteDir(string dir) {
            try { if (Directory.Exists(dir)) Directory.Delete(dir, true); } catch { }
        }
    }
}
