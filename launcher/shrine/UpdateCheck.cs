using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class UpdateInfo {
        public string Channel;          // "mods" or "forge"
        public string InstalledVersion;
        public string LatestVersion;
        public string ReleaseUrl;
        public string ForgeAssetUrl;
        public string UpdaterAssetUrl;
        public string ModZipAssetUrl;
        public List<string> Highlights = new List<string>();
        public bool UpdateAvailable;
    }

    public sealed class DualUpdateStatus {
        public UpdateInfo ModUpdate;
        public UpdateInfo ForgeUpdate;
        public bool AnyAvailable {
            get {
                return (ModUpdate != null && ModUpdate.UpdateAvailable)
                    || (ForgeUpdate != null && ForgeUpdate.UpdateAvailable);
            }
        }
        public int AvailableCount {
            get {
                int n = 0;
                if (ModUpdate != null && ModUpdate.UpdateAvailable) n++;
                if (ForgeUpdate != null && ForgeUpdate.UpdateAvailable) n++;
                return n;
            }
        }
    }

    public sealed class ModUpdateInstallResult {
        public int FilesUpdated;
        public int IniFilesPreserved;
        public string BackupDir;
        public string Message;
    }

    public static class UpdateChecker {
        public const string LatestReleaseApi = "https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine/releases/latest";
        public const string ReleasesListApi = "https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine/releases?per_page=10";
        public const string FallbackInstalledVersion = "1.9.33";
        public const string ForgeAppVersion = "2.0.28";
        public static Func<string> FetchJsonOverride;
        public static Func<string> FetchReleasesListOverride;

        // #287: the installed Engine Fix binary carries "Nioh3EngineFix X.Y.Z (built ...)". The updater (and every other
        // installer) replaces that binary, but writes no version text file, and the Engine Fix log only changes when the game
        // next runs, so reading the log kept Mod Forge offering the update it had just installed. The binary wins.
        static readonly Regex BinaryBanner = new Regex(@"Nioh3EngineFix (\d+\.\d+\.\d+)(?:-[^\x00 ]+)? \(built ", RegexOptions.CultureInvariant);
        static readonly Dictionary<string, KeyValuePair<string, string>> BannerCache = new Dictionary<string, KeyValuePair<string, string>>(StringComparer.OrdinalIgnoreCase);

        public static string DetectInstalledBinaryVersion(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string best = null;
            foreach (string rel in new[] { @"Performance\EngineFix\Nioh3EngineFix.dll", "Nioh3EngineFix.asi" }) {
                string p = EngineLayout.At(root, rel);
                try {
                    if (!File.Exists(p) || AtomicIo.IsLink(p)) continue;
                    var fi = new FileInfo(p);
                    if (fi.Length > 64L * 1024 * 1024) continue;
                    string key = fi.LastWriteTimeUtc.Ticks + ":" + fi.Length;
                    string ver;
                    KeyValuePair<string, string> hit;
                    lock (BannerCache) {
                        ver = BannerCache.TryGetValue(p, out hit) && hit.Key == key ? hit.Value : null;
                    }
                    if (ver == null) {
                        byte[] data;
                        using (var fs = new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                            data = new byte[fs.Length];
                            int off = 0, n;
                            while (off < data.Length && (n = fs.Read(data, off, data.Length - off)) > 0) off += n;
                        }
                        ver = "";
                        foreach (Match m in BinaryBanner.Matches(Encoding.GetEncoding(28591).GetString(data)))
                            if (ver.Length == 0 || CompareSemver(m.Groups[1].Value, ver) > 0) ver = m.Groups[1].Value;
                        lock (BannerCache) BannerCache[p] = new KeyValuePair<string, string>(key, ver);
                    }
                    if (ver.Length > 0 && (best == null || CompareSemver(ver, best) > 0)) best = ver;
                } catch { }
            }
            return best;
        }

        public static string DetectInstalledVersion(string root) {
            if (!string.IsNullOrEmpty(root)) {
                string fromBinary = DetectInstalledBinaryVersion(root);
                if (fromBinary != null) return fromBinary;
                string bestVer = null;
                DateTime bestTime = DateTime.MinValue;
                foreach (string rel in new[] { "shrine-mod-version.txt", "shrine-version.txt", "Performance\\EngineFix\\Nioh3EngineFix.log", "Nioh3EngineFix.log" }) {
                    string p = EngineLayout.At(root, rel);
                    try {
                        if (!File.Exists(p) || AtomicIo.IsLink(p)) continue;
                        string head = ReadHead(p, 4096);
                        var m = Regex.Match(head, @"\bv?(\d+\.\d+\.\d+)\b");
                        if (!m.Success) continue;
                        DateTime mtime = File.GetLastWriteTimeUtc(p);
                        if (bestVer == null || mtime > bestTime) {
                            bestVer = m.Groups[1].Value;
                            bestTime = mtime;
                        }
                    } catch { }
                }
                if (bestVer != null) return bestVer;
            }
            return FallbackInstalledVersion;
        }

        public static string DetectInstalledForgeVersion() {
            try {
                string exeDir = Path.GetDirectoryName(typeof(UpdateChecker).Assembly.Location);
                if (!string.IsNullOrEmpty(exeDir)) {
                    string verFile = Path.Combine(exeDir, "forge-version.txt");
                    if (File.Exists(verFile) && !AtomicIo.IsLink(verFile)) {
                        var m = Regex.Match(ReadHead(verFile, 256), @"\bv?(\d+\.\d+\.\d+)\b");
                        if (m.Success) return m.Groups[1].Value;
                    }
                }
            } catch { }
            return ForgeAppVersion;
        }

        public static int CompareSemver(string a, string b) {
            int[] pa = ParseSemver(a), pb = ParseSemver(b);
            for (int i = 0; i < 3; i++) {
                if (pa[i] != pb[i]) return pa[i].CompareTo(pb[i]);
            }
            return 0;
        }

        static int[] ParseSemver(string v) {
            var res = new int[3];
            if (string.IsNullOrWhiteSpace(v)) return res;
            var m = Regex.Match(v.Trim(), @"(\d+)\.(\d+)(?:\.(\d+))?");
            if (!m.Success) return res;
            int.TryParse(m.Groups[1].Value, out res[0]);
            int.TryParse(m.Groups[2].Value, out res[1]);
            if (m.Groups[3].Success) int.TryParse(m.Groups[3].Value, out res[2]);
            return res;
        }

        public static UpdateInfo Check(string root) {
            return CheckModUpdates(root);
        }

        public static UpdateInfo CheckModUpdates(string root) {
            string installed = DetectInstalledVersion(root);
            string listJson = FetchReleasesListOverride != null ? FetchReleasesListOverride() : null;
            if (!string.IsNullOrWhiteSpace(listJson)) {
                var dual = ParseReleasesList(installed, DetectInstalledForgeVersion(), listJson);
                if (dual.ModUpdate != null) return dual.ModUpdate;
            }
            string json = FetchJsonOverride != null ? FetchJsonOverride() : FetchUrl(LatestReleaseApi);
            if (string.IsNullOrWhiteSpace(json)) return null;
            return ParseReleaseJson(installed, json);
        }

        public static UpdateInfo CheckForgeUpdates() {
            string installedForge = DetectInstalledForgeVersion();
            string listJson = FetchReleasesListOverride != null ? FetchReleasesListOverride() : FetchUrl(ReleasesListApi);
            if (!string.IsNullOrWhiteSpace(listJson)) {
                var dual = ParseReleasesList(FallbackInstalledVersion, installedForge, listJson);
                if (dual.ForgeUpdate != null) return dual.ForgeUpdate;
            }
            string json = FetchJsonOverride != null ? FetchJsonOverride() : FetchUrl(LatestReleaseApi);
            if (string.IsNullOrWhiteSpace(json)) return null;
            return ParseForgeReleaseJson(installedForge, json);
        }

        public static DualUpdateStatus CheckBoth(string root) {
            string installedMod = DetectInstalledVersion(root);
            string installedForge = DetectInstalledForgeVersion();
            string listJson = FetchReleasesListOverride != null ? FetchReleasesListOverride() : FetchUrl(ReleasesListApi);
            if (!string.IsNullOrWhiteSpace(listJson)) {
                var parsed = ParseReleasesList(installedMod, installedForge, listJson);
                if (parsed.ModUpdate != null || parsed.ForgeUpdate != null) return parsed;
            }
            string latestJson = FetchJsonOverride != null ? FetchJsonOverride() : FetchUrl(LatestReleaseApi);
            if (string.IsNullOrWhiteSpace(latestJson)) return new DualUpdateStatus();
            return new DualUpdateStatus {
                ModUpdate = ParseReleaseJson(installedMod, latestJson),
                ForgeUpdate = ParseForgeReleaseJson(installedForge, latestJson)
            };
        }

        public static DualUpdateStatus ParseReleasesList(string installedModVersion, string installedForgeVersion, string listJson) {
            var res = new DualUpdateStatus();
            try {
                var arr = new JavaScriptSerializer().DeserializeObject(listJson) as object[];
                if (arr == null) return res;
                foreach (object item in arr) {
                    var obj = item as Dictionary<string, object>;
                    if (obj == null) continue;
                    bool isDraft = false, isPre = false;
                    object dv, pv;
                    if (obj.TryGetValue("draft", out dv) && dv is bool) isDraft = (bool)dv;
                    if (obj.TryGetValue("prerelease", out pv) && pv is bool) isPre = (bool)pv;
                    if (isDraft || isPre) continue;

                    string tag = Str(obj, "tag_name").Trim();
                    bool isForgeTag = tag.StartsWith("forge-", StringComparison.OrdinalIgnoreCase)
                        || tag.StartsWith("modforge-", StringComparison.OrdinalIgnoreCase)
                        || tag.StartsWith("launcher-", StringComparison.OrdinalIgnoreCase);

                    if (isForgeTag) {
                        var candidate = ParseReleaseDict(installedForgeVersion, obj, "forge");
                        if (candidate != null && !string.IsNullOrEmpty(candidate.ForgeAssetUrl)
                            && (res.ForgeUpdate == null || CompareSemver(candidate.LatestVersion, res.ForgeUpdate.LatestVersion) >= 0))
                            res.ForgeUpdate = candidate;
                    } else {
                        var modCand = ParseReleaseDict(installedModVersion, obj, "mods");
                        if (modCand != null && (res.ModUpdate == null || CompareSemver(modCand.LatestVersion, res.ModUpdate.LatestVersion) > 0))
                            res.ModUpdate = modCand;
                        // If a mod release also bundles Nioh3ModForge.exe, compare against best Forge release found so far
                        var forgeCand = ParseReleaseDict(installedForgeVersion, obj, "forge");
                        if (forgeCand != null && !string.IsNullOrEmpty(forgeCand.ForgeAssetUrl)
                            && (res.ForgeUpdate == null || CompareSemver(forgeCand.LatestVersion, res.ForgeUpdate.LatestVersion) > 0))
                            res.ForgeUpdate = forgeCand;
                    }
                }
            } catch { }
            return res;
        }

        public static UpdateInfo ParseReleaseJson(string installedVersion, string json) {
            var obj = new JavaScriptSerializer().DeserializeObject(json) as Dictionary<string, object>;
            return ParseReleaseDict(installedVersion, obj, "mods");
        }

        public static UpdateInfo ParseForgeReleaseJson(string installedForgeVersion, string json) {
            var obj = new JavaScriptSerializer().DeserializeObject(json) as Dictionary<string, object>;
            var info = ParseReleaseDict(installedForgeVersion, obj, "forge");
            if (info == null) return null;
            // Only flag a Forge update from a generic release if it actually ships Nioh3ModForge.exe or has a forge-* tag
            string tag = obj != null ? Str(obj, "tag_name").Trim() : "";
            bool isForgeTag = tag.StartsWith("forge-", StringComparison.OrdinalIgnoreCase)
                || tag.StartsWith("modforge-", StringComparison.OrdinalIgnoreCase)
                || tag.StartsWith("launcher-", StringComparison.OrdinalIgnoreCase);
            if (!isForgeTag && string.IsNullOrEmpty(info.ForgeAssetUrl)) {
                info.LatestVersion = installedForgeVersion;
                info.UpdateAvailable = false;
            }
            return info;
        }

        static UpdateInfo ParseReleaseDict(string installedVersion, Dictionary<string, object> obj, string channel) {
            if (obj == null) return null;
            string tag = Str(obj, "tag_name");
            if (string.IsNullOrEmpty(tag)) return null;
            var vm = Regex.Match(tag, @"(\d+\.\d+(?:\.\d+)?)");
            string latest = vm.Success ? vm.Groups[1].Value : tag.Trim().TrimStart('v', 'V');
            string url = Str(obj, "html_url");
            if (string.IsNullOrEmpty(url)) url = "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest";
            string body = Str(obj, "body");

            var info = new UpdateInfo {
                Channel = channel,
                InstalledVersion = installedVersion,
                LatestVersion = latest,
                ReleaseUrl = url,
                UpdateAvailable = CompareSemver(latest, installedVersion) > 0
            };
            object assetsObj;
            int bestZipRank = 0;
            if (obj.TryGetValue("assets", out assetsObj) && assetsObj is object[]) {
                foreach (object item in (object[])assetsObj) {
                    var ad = item as Dictionary<string, object>;
                    if (ad == null) continue;
                    string aname = Str(ad, "name");
                    string durl = Str(ad, "browser_download_url");
                    if (string.IsNullOrEmpty(aname) || string.IsNullOrEmpty(durl)) continue;
                    if (!IsTrustedReleaseDownloadUrl(durl)) continue;
                    if (aname.Equals("Nioh3ModForge.exe", StringComparison.OrdinalIgnoreCase))
                        info.ForgeAssetUrl = durl;
                    else if (aname.Equals("Nioh3Updater.exe", StringComparison.OrdinalIgnoreCase))
                        info.UpdaterAssetUrl = durl;
                    else if (aname.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)
                        && aname.IndexOf("source", StringComparison.OrdinalIgnoreCase) < 0
                        && aname.IndexOf("forge", StringComparison.OrdinalIgnoreCase) < 0) {
                        int rank = 0;
                        if (aname.IndexOf("full-install", StringComparison.OrdinalIgnoreCase) >= 0) rank = 3;
                        else if (aname.IndexOf("-win.zip", StringComparison.OrdinalIgnoreCase) >= 0) rank = 2;
                        else if (aname.IndexOf("linux", StringComparison.OrdinalIgnoreCase) < 0
                            && aname.IndexOf("combined", StringComparison.OrdinalIgnoreCase) < 0
                            && aname.IndexOf("setup", StringComparison.OrdinalIgnoreCase) < 0) rank = 1;
                        if (rank > bestZipRank) {
                            bestZipRank = rank;
                            info.ModZipAssetUrl = durl;
                        }
                    }
                }
            }
            foreach (string raw in (body ?? "").Split(new[] { "\r\n", "\n" }, StringSplitOptions.RemoveEmptyEntries)) {
                string line = raw.Trim();
                if (line.StartsWith("- ", StringComparison.Ordinal) || line.StartsWith("* ", StringComparison.Ordinal)) {
                    string clean = line.Substring(2).Replace("**", "").Trim();
                    if (clean.Length > 0) info.Highlights.Add(clean);
                    if (info.Highlights.Count >= 5) break;
                }
            }
            return info;
        }

        public static bool IsTrustedReleaseDownloadUrl(string url) {
            if (string.IsNullOrWhiteSpace(url)) return false;
            return url.StartsWith("https://github.com/AhmxdNYC/", StringComparison.OrdinalIgnoreCase)
                || url.StartsWith("https://objects.githubusercontent.com/", StringComparison.OrdinalIgnoreCase);
        }

        public static ModUpdateInstallResult DownloadAndInstallModZip(string root, string downloadUrl, string newVersion) {
            if (!IsTrustedReleaseDownloadUrl(downloadUrl))
                throw new IOException("Untrusted mod update download URL.");
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the Nioh 3 folder first.");
            if (LiveBridge.IsGameRunning())
                throw new IOException(LiveBridge.RunningBlockMessage("updating mod files"));

            string tempZip = Path.Combine(Path.GetTempPath(), "nioh3-mod-update-" + Guid.NewGuid().ToString("N") + ".zip");
            try {
                var req = ForgeNet.Request(new Uri(downloadUrl));
                req.Method = "GET";
                req.UserAgent = "Nioh3-Mod-Forge";
                req.Timeout = 15000;
                req.ReadWriteTimeout = 60000;
                using (var resp = (HttpWebResponse)req.GetResponse())
                using (var stream = resp.GetResponseStream())
                using (var fs = File.Create(tempZip)) {
                    byte[] buf = new byte[32768];
                    int read;
                    long total = 0;
                    while ((read = stream.Read(buf, 0, buf.Length)) > 0) {
                        total += read;
                        if (total > 128L * 1024 * 1024) throw new IOException("Mod update archive exceeds 128 MB safety limit.");
                        fs.Write(buf, 0, read);
                    }
                }
                return ApplyModZipUpdate(root, tempZip, newVersion);
            } finally {
                try { if (File.Exists(tempZip)) File.Delete(tempZip); } catch { }
            }
        }

        // Safely installs an Engine Fix / Rewrite release ZIP into the game folder:
        // - Backs up overwritten binaries to shrine-update-backup-<timestamp>/
        // - Preserves ALL existing user .ini files (never wipes user settings!)
        // - Supports both Layout-1 root .asi files and Layout-2 Performance/Mods/UI/Common folders
        public static ModUpdateInstallResult ApplyModZipUpdate(string root, string zipPath, string newVersion) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the Nioh 3 folder first.");
            if (string.IsNullOrEmpty(zipPath) || !File.Exists(zipPath))
                throw new IOException("Mod update zip was not found.");

            var where = EngineLayout.Of(root);
            string backupDir = EngineLayout.At(root, "shrine-update-backup-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture));
            int updated = 0, iniPreserved = 0;
            bool createdBackup = false;
            string proxyNote = null;

            using (var zip = ZipFile.OpenRead(zipPath)) {
                // Detect optional single top-level wrapper folder (e.g. Nioh3-Engine-v1.9.25/)
                var fileEntries = zip.Entries.Where(e => !string.IsNullOrEmpty(e.Name)).ToList();
                string stripPrefix = DetectCommonRootPrefix(fileEntries);
                Func<ZipArchiveEntry, string> normRel = e => {
                    string r = e.FullName.Replace('/', '\\').TrimStart('\\');
                    if (!string.IsNullOrEmpty(stripPrefix) && r.StartsWith(stripPrefix, StringComparison.OrdinalIgnoreCase))
                        r = r.Substring(stripPrefix.Length);
                    return r;
                };
                bool isLayout2 = fileEntries.Any(e => normRel(e).Equals("Nioh3Engine.asi", StringComparison.OrdinalIgnoreCase))
                    && fileEntries.Any(e => normRel(e).Equals(@"Common\Core.dll", StringComparison.OrdinalIgnoreCase));

                // When upgrading from Layout 1 (root .asi) to Layout 2 (Nioh3Engine.asi + Performance/Mods),
                // move existing root user INIs/data into their module folders and archive old root .asi/.tsv files
                // so Nioh3Engine.asi loads all new Layout-2 modules cleanly without deferring to stale v1.x files.
                if (isLayout2) {
                    var legacyPlayerMoves = new[] {
                        new[] { "Nioh3EngineFix.ini", @"Performance\EngineFix\Nioh3EngineFix.ini" },
                        new[] { "Nioh3BossRematch.ini", @"Mods\BossRematch\Nioh3BossRematch.ini" },
                        new[] { "Nioh3BossRematch_favorites.txt", @"Mods\BossRematch\Nioh3BossRematch_favorites.txt" },
                        new[] { "Nioh3BossRematch_arenas.tsv", @"Mods\BossRematch\Nioh3BossRematch_arenas.tsv" },
                        new[] { "Nioh3Training.ini", @"Mods\Training\Nioh3Training.ini" },
                        new[] { "Nioh3Training_learned.ini", @"Mods\Training\Nioh3Training_learned.ini" },
                        new[] { "Nioh3CamKiProbe.ini", @"Mods\CamKi\Nioh3CamKiProbe.ini" }
                    };
                    foreach (var mv in legacyPlayerMoves) {
                        string oldP = EngineLayout.At(root, mv[0]);
                        string newP = EngineLayout.At(root, mv[1]);
                        if (!File.Exists(oldP) || AtomicIo.IsLink(oldP)) continue;
                        string bTarget = Path.Combine(backupDir, mv[0]);
                        Directory.CreateDirectory(backupDir);
                        File.Copy(oldP, bTarget, true);
                        createdBackup = true;
                        if (!File.Exists(newP)) {
                            string npDir = Path.GetDirectoryName(newP);
                            if (!string.IsNullOrEmpty(npDir)) Directory.CreateDirectory(npDir);
                            File.Copy(oldP, newP, false);
                        }
                        try { File.Delete(oldP); } catch { }
                    }
                    var legacyShipped = new[] {
                        "Nioh3EngineFix.asi", "Nioh3BossRematch.asi", "Nioh3Training.asi",
                        "Nioh3CamKiProbe.asi", "Nioh3CamKiProbe.dll",
                        "Nioh3BossRematch_bosses.tsv", "Nioh3Training_action_records.tsv",
                        "Nioh3Training_actionsets.tsv", "Nioh3Training_arenas.tsv", "Nioh3Training_bgm.tsv"
                    };
                    // The ASI loader also loads *.asi from scripts\, plugins\ and update\ (Clash.AsiDirs); an old .asi left
                    // there makes Nioh3Engine.asi skip that module (#163962), keeping the player on the old build.
                    var legacyRels = new List<string>(legacyShipped);
                    foreach (string oldName in legacyShipped)
                        if (oldName.EndsWith(".asi", StringComparison.OrdinalIgnoreCase))
                            foreach (string sub in new[] { "scripts", "plugins", "update" })
                                legacyRels.Add(Path.Combine(sub, oldName));
                    foreach (string oldRel in legacyRels) {
                        string oldP = EngineLayout.At(root, oldRel);
                        if (!File.Exists(oldP) || AtomicIo.IsLink(oldP)) continue;
                        string bTarget = Path.Combine(backupDir, oldRel);
                        Directory.CreateDirectory(Path.GetDirectoryName(bTarget));
                        File.Copy(oldP, bTarget, true);
                        createdBackup = true;
                        try { File.Delete(oldP); } catch { }
                    }
                }

                foreach (var entry in fileEntries) {
                    string rel = normRel(entry);
                    if (string.IsNullOrWhiteSpace(rel) || rel.Contains("..")) continue;
                    // Never overwrite the launcher itself or unpack installer/docs from a mod zip
                    string baseName = Path.GetFileName(rel);
                    if (rel.Equals("Nioh3ModForge.exe", StringComparison.OrdinalIgnoreCase)
                        || baseName.Equals("install_mod.py", StringComparison.OrdinalIgnoreCase)
                        || baseName.Equals("engine_layout.py", StringComparison.OrdinalIgnoreCase)
                        || baseName.StartsWith("Nioh3-Setup", StringComparison.OrdinalIgnoreCase)
                        || baseName.StartsWith("README", StringComparison.OrdinalIgnoreCase)) continue;

                    string dest = Path.GetFullPath(where.Target(rel));
                    if (!EngineLayout.Inside(root, dest)) continue;
                    if (File.Exists(dest) && AtomicIo.IsLink(dest)) continue;

                    // Preserve existing user INI configs (manifest.ini is a shipped UI descriptor and updates with the mod)
                    if (dest.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
                        && !baseName.Equals("manifest.ini", StringComparison.OrdinalIgnoreCase)
                        && File.Exists(dest)) {
                        iniPreserved++;
                        continue;
                    }

                    byte[] payload;
                    using (var es = entry.Open())
                    using (var ms = new MemoryStream()) {
                        es.CopyTo(ms);
                        payload = ms.ToArray();
                    }

                    // If incoming file is Ultimate ASI Loader dinput8.dll and existing dinput8.dll is a standalone proxy mod
                    // (e.g. Cancel Mod or nioh3fps), preserve it as cancel.asi / nioh3fps.asi before updating dinput8.dll!
                    if (rel.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase) && File.Exists(dest)) {
                        string note = Library.PreserveStandaloneProxyBeforeUal(root, payload);
                        if (!string.IsNullOrEmpty(note)) proxyNote = note;
                    }

                    if (File.Exists(dest)) {
                        string bTarget = Path.Combine(backupDir, rel);
                        string bParent = Path.GetDirectoryName(bTarget);
                        if (!string.IsNullOrEmpty(bParent)) Directory.CreateDirectory(bParent);
                        File.Copy(dest, bTarget, true);
                        createdBackup = true;
                    }
                    AtomicIo.WriteBytesAtomic(root, dest, payload, Path.GetFileName(dest) + " is a link.");
                    updated++;
                }
            }

            if (!string.IsNullOrWhiteSpace(newVersion)) {
                string verPath = EngineLayout.At(root, "shrine-mod-version.txt");
                AtomicIo.WriteBytesAtomic(root, verPath, new UTF8Encoding(false).GetBytes(newVersion.Trim() + "\r\n"), "Version file is a link.");
            }

            return new ModUpdateInstallResult {
                FilesUpdated = updated,
                IniFilesPreserved = iniPreserved,
                BackupDir = createdBackup ? backupDir : null,
                Message = "Updated mod files to v" + (newVersion ?? "latest") + " (" + updated + " file" + (updated == 1 ? "" : "s")
                    + " updated" + (iniPreserved > 0 ? (", " + iniPreserved + " INI config" + (iniPreserved == 1 ? "" : "s") + " preserved") : "") + ")."
                    + (proxyNote != null ? (" " + proxyNote) : "")
            };
        }

        static string DetectCommonRootPrefix(List<ZipArchiveEntry> entries) {
            if (entries.Count == 0) return "";
            string firstSeg = null;
            foreach (var e in entries) {
                string norm = e.FullName.Replace('/', '\\').TrimStart('\\');
                int slash = norm.IndexOf('\\');
                if (slash <= 0) return "";
                string seg = norm.Substring(0, slash + 1);
                if (firstSeg == null) firstSeg = seg;
                else if (!firstSeg.Equals(seg, StringComparison.OrdinalIgnoreCase)) return "";
            }
            // Don't strip real game subfolders like Performance\, Mods\, UI\, Common\, plugins\
            string trimmed = (firstSeg ?? "").TrimEnd('\\');
            foreach (string keep in new[] { "Performance", "Mods", "UI", "Common", "plugins", "Nioh3SkillMod" }) {
                if (trimmed.Equals(keep, StringComparison.OrdinalIgnoreCase)) return "";
            }
            return firstSeg ?? "";
        }

        public static string DownloadSelfUpdate(string downloadUrl, string currentExePath) {
            if (!IsTrustedReleaseDownloadUrl(downloadUrl))
                throw new IOException("Untrusted update download URL.");
            if (string.IsNullOrEmpty(currentExePath) || !File.Exists(currentExePath) || AtomicIo.IsLink(currentExePath))
                throw new IOException("Cannot locate current executable for self-update.");
            string dir = Path.GetDirectoryName(currentExePath);
            string staged = Path.Combine(dir, "Nioh3ModForge.exe.new");
            var req = ForgeNet.Request(new Uri(downloadUrl));
            req.Method = "GET";
            req.UserAgent = "Nioh3-Mod-Forge";
            req.Timeout = 15000;
            req.ReadWriteTimeout = 30000;
            using (var resp = (HttpWebResponse)req.GetResponse())
            using (var stream = resp.GetResponseStream())
            using (var ms = new MemoryStream()) {
                byte[] buf = new byte[16384];
                int read;
                long total = 0;
                while ((read = stream.Read(buf, 0, buf.Length)) > 0) {
                    total += read;
                    if (total > 32L * 1024 * 1024) throw new IOException("Downloaded update exceeds 32 MB safety limit.");
                    ms.Write(buf, 0, read);
                }
                byte[] data = ms.ToArray();
                if (data.Length < 4096 || data[0] != 0x4D || data[1] != 0x5A)
                    throw new IOException("Downloaded update is not a valid Windows executable.");
                AtomicIo.WriteBytesAtomic(dir, staged, data, "Staged update path is a link.");
            }
            return staged;
        }

        public static bool LaunchSelfUpdateSwap(string currentExePath, string stagedExePath, string gameRoot, bool relaunchGui = true) {
            if (string.IsNullOrEmpty(currentExePath) || string.IsNullOrEmpty(stagedExePath) || !File.Exists(stagedExePath))
                return false;
            string dir = Path.GetDirectoryName(currentExePath);
            string bat = Path.Combine(dir, ".forge-selfupdate.cmd");
            string rootArg = string.IsNullOrEmpty(gameRoot) ? "" : (" --root \"" + gameRoot.Replace("\"", "") + "\"");
            string relaunchLine = relaunchGui ? ("start \"\" \"" + currentExePath + "\"" + rootArg + "\r\n") : "";
            string script = "@echo off\r\n"
                + "ping 127.0.0.1 -n 2 >nul\r\n"
                + "move /y \"" + stagedExePath + "\" \"" + currentExePath + "\" >nul\r\n"
                + relaunchLine
                + "del \"%~f0\" >nul 2>&1\r\n";
            File.WriteAllText(bat, script, Encoding.ASCII);
            Process.Start(new ProcessStartInfo("cmd.exe", "/c \"" + bat + "\"") {
                CreateNoWindow = true,
                WindowStyle = ProcessWindowStyle.Hidden,
                UseShellExecute = false
            });
            return true;
        }

        static string FetchUrl(string url) {
            try {
                var req = ForgeNet.Request(new Uri(url));
                req.Method = "GET";
                req.UserAgent = "Nioh3-Mod-Forge";
                req.Timeout = 4500;
                req.ReadWriteTimeout = 4500;
                using (var resp = (HttpWebResponse)req.GetResponse())
                using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                    return sr.ReadToEnd();
            } catch {
                return null;
            }
        }

        static string ReadHead(string path, int maxBytes) {
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                int toRead = (int)Math.Min(fs.Length, maxBytes);
                byte[] buf = new byte[toRead];
                int n = fs.Read(buf, 0, toRead);
                return Encoding.UTF8.GetString(buf, 0, n);
            }
        }

        static string Str(Dictionary<string, object> d, string k) {
            object v;
            return d.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : "";
        }
    }

    // Pre-launch Steam wrapper (`--launch-game -- %command%`) & silent update prompt (`--check-update-prompt`).
    // Ensures players who forget to open Mod Forge still get automatic update prompts when launching Nioh 3!
    public static class LaunchGuard {
        public static string BuildSteamLaunchOption(string exePath) {
            if (string.IsNullOrWhiteSpace(exePath)) exePath = typeof(LaunchGuard).Assembly.Location;
            return "\"" + Path.GetFullPath(exePath) + "\" --launch-game -- %command%";
        }

        // The inis the game reads [Update] LaunchModForge from: its owner's (SettingsStore.IniOf), or Engine Fix's in either layout.
        static List<string> LaunchInis(string gameRoot) {
            string owner = new SettingsStore(gameRoot).IniOf("Nioh3EngineFix", "Update", "LaunchModForge");
            if (!Path.GetFileName(owner).Equals("Nioh3EngineFix.ini", StringComparison.OrdinalIgnoreCase))
                return new List<string> { owner }.Where(f => Directory.Exists(Path.GetDirectoryName(f))).ToList();
            string rootIni = EngineLayout.At(gameRoot, "Nioh3EngineFix.ini"), l2Ini = EngineLayout.At(gameRoot, "Performance", "EngineFix", "Nioh3EngineFix.ini");
            if (!File.Exists(l2Ini) || AtomicIo.IsLink(l2Ini)) return new List<string> { rootIni };
            return File.Exists(rootIni) ? new List<string> { l2Ini, rootIni } : new List<string> { l2Ini };
        }

        // Writes [Update] LaunchModForge=1/0 (preserving all other keys/comments)
        // and records standalone Mod Forge exe path in shrine-forge-path.txt so the mod can find it.
        public static void SyncGameLaunchSetting(string gameRoot, bool enabled, string exePath) {
            try {
                if (string.IsNullOrWhiteSpace(gameRoot) || !Directory.Exists(gameRoot)) return;
                foreach (string ini in LaunchInis(gameRoot)) {
                    if (File.Exists(ini) && AtomicIo.IsLink(ini)) continue;
                    WriteIniKeyAtomic(gameRoot, ini, "Update", "LaunchModForge", enabled ? "1" : "0");
                }
                if (!string.IsNullOrWhiteSpace(exePath) && File.Exists(exePath)) {
                    string fullExe = Path.GetFullPath(exePath);
                    string tempDir = Path.GetFullPath(Path.GetTempPath());
                    if (!fullExe.StartsWith(tempDir, StringComparison.OrdinalIgnoreCase)
                        && fullExe.EndsWith("Nioh3ModForge.exe", StringComparison.OrdinalIgnoreCase)) {
                        string ptr = EngineLayout.At(gameRoot, "shrine-forge-path.txt");
                        if (!File.Exists(ptr) || !AtomicIo.IsLink(ptr))
                            AtomicIo.WriteBytesAtomic(gameRoot, ptr, new UTF8Encoding(false).GetBytes(fullExe + "\r\n"), "Forge path pointer is a link.");
                    }
                }
            } catch { }
        }

        public static bool ReadGameLaunchSetting(string gameRoot, bool fallback) {
            try {
                if (string.IsNullOrWhiteSpace(gameRoot)) return fallback;
                foreach (string ini in LaunchInis(gameRoot)) {
                    if (!File.Exists(ini) || AtomicIo.IsLink(ini)) continue;
                    bool inUpdate = false;
                    foreach (string raw in File.ReadAllLines(ini, Encoding.UTF8)) {
                        string line = raw.Trim();
                        if (line.StartsWith("[") && line.EndsWith("]")) {
                            inUpdate = line.Substring(1, line.Length - 2).Trim().Equals("Update", StringComparison.OrdinalIgnoreCase);
                            continue;
                        }
                        if (!inUpdate) continue;
                        int eq = line.IndexOf('=');
                        if (eq <= 0) continue;
                        string key = line.Substring(0, eq).Trim();
                        if (key.Equals("LaunchModForge", StringComparison.OrdinalIgnoreCase)) {
                            string val = line.Substring(eq + 1).Trim();
                            return val != "0" && !val.Equals("false", StringComparison.OrdinalIgnoreCase);
                        }
                    }
                }
            } catch { }
            return fallback;
        }

        static void WriteIniKeyAtomic(string root, string iniPath, string section, string key, string value) {
            var lines = File.Exists(iniPath) ? File.ReadAllLines(iniPath, Encoding.UTF8).ToList() : new List<string>();
            int secIdx = -1, nextSecIdx = lines.Count, keyIdx = -1;
            for (int i = 0; i < lines.Count; i++) {
                string t = lines[i].Trim();
                if (t.StartsWith("[") && t.EndsWith("]")) {
                    string name = t.Substring(1, t.Length - 2).Trim();
                    if (secIdx < 0 && name.Equals(section, StringComparison.OrdinalIgnoreCase)) {
                        secIdx = i;
                    } else if (secIdx >= 0) {
                        nextSecIdx = i;
                        break;
                    }
                } else if (secIdx >= 0) {
                    int eq = t.IndexOf('=');
                    if (eq > 0 && t.Substring(0, eq).Trim().Equals(key, StringComparison.OrdinalIgnoreCase)) {
                        keyIdx = i;
                        break;
                    }
                }
            }
            string kv = key + "=" + value;
            if (keyIdx >= 0) lines[keyIdx] = kv;
            else if (secIdx >= 0) lines.Insert(nextSecIdx, kv);
            else {
                if (lines.Count > 0 && !string.IsNullOrWhiteSpace(lines[lines.Count - 1])) lines.Add("");
                lines.Add("[" + section + "]");
                lines.Add(kv);
            }
            string parent = Path.GetDirectoryName(iniPath);
            if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
            string text = string.Join("\r\n", lines.ToArray()) + "\r\n";
            AtomicIo.WriteBytesAtomic(root, iniPath, new UTF8Encoding(false).GetBytes(text), Path.GetFileName(iniPath) + " is a link.");
        }

        // Registers "%APPDATA%\Microsoft\Windows\Start Menu\Programs\Nioh 3 Mod Forge.lnk"
        // so pressing Win and typing "Nioh 3 Mod Forge" finds the app immediately in Windows Search.
        public static void EnsureStartMenuShortcut(string exePath) {
            try {
                if (string.IsNullOrWhiteSpace(exePath) || !File.Exists(exePath)) return;
                string fullExe = Path.GetFullPath(exePath);
                // Don't register throwaway temp/selftest paths
                string tempDir = Path.GetFullPath(Path.GetTempPath());
                if (fullExe.StartsWith(tempDir, StringComparison.OrdinalIgnoreCase)) return;

                string programs = Environment.GetFolderPath(Environment.SpecialFolder.Programs);
                if (string.IsNullOrEmpty(programs) || !Directory.Exists(programs)) return;
                string lnkPath = Path.Combine(programs, "Nioh 3 Mod Forge.lnk");

                Type shellType = Type.GetTypeFromProgID("WScript.Shell");
                if (shellType == null) return;
                object shell = Activator.CreateInstance(shellType);
                object sc = shellType.InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell, new object[] { lnkPath });
                Type scType = sc.GetType();
                string existingTarget = scType.InvokeMember("TargetPath", System.Reflection.BindingFlags.GetProperty, null, sc, null) as string;
                if (File.Exists(lnkPath) && string.Equals(existingTarget, fullExe, StringComparison.OrdinalIgnoreCase)) return;

                scType.InvokeMember("TargetPath", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { fullExe });
                scType.InvokeMember("WorkingDirectory", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { Path.GetDirectoryName(fullExe) });
                scType.InvokeMember("IconLocation", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { fullExe + ",0" });
                scType.InvokeMember("Description", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { "Nioh 3 Mod Forge — Mod Manager, Settings & Hotkeys" });
                scType.InvokeMember("Save", System.Reflection.BindingFlags.InvokeMethod, null, sc, null);
            } catch { }
        }

        public static string[] ExtractPassthroughCommand(string[] args) {
            if (args == null) return new string[0];
            for (int i = 0; i < args.Length; i++) {
                if (args[i] == "--") {
                    var rest = new string[args.Length - i - 1];
                    Array.Copy(args, i + 1, rest, 0, rest.Length);
                    return rest;
                }
            }
            return new string[0];
        }

        public static string ResolveGameRoot(string explicitRoot, string settingsPath, string[] passthroughCmd) {
            explicitRoot = EngineLayout.FindGame(explicitRoot) ?? explicitRoot;
            if (!string.IsNullOrWhiteSpace(explicitRoot) && File.Exists(EngineLayout.At(explicitRoot, "Nioh3.exe")))
                return Path.GetFullPath(explicitRoot);
            if (passthroughCmd != null && passthroughCmd.Length > 0 && !string.IsNullOrWhiteSpace(passthroughCmd[0])) {
                try {
                    string pDir = Path.GetDirectoryName(Path.GetFullPath(passthroughCmd[0]));
                    if (!string.IsNullOrEmpty(pDir) && File.Exists(Path.Combine(pDir, "Nioh3.exe"))) return pDir;
                } catch { }
            }
            try {
                if (!string.IsNullOrEmpty(settingsPath) && File.Exists(settingsPath)) {
                    string saved = File.ReadAllText(settingsPath, Encoding.UTF8).Trim();
                    if (!string.IsNullOrEmpty(saved) && File.Exists(Path.Combine(saved, "Nioh3.exe")))
                        return Path.GetFullPath(saved);
                }
            } catch { }
            try {
                string exeDir = Path.GetDirectoryName(typeof(LaunchGuard).Assembly.Location);
                string near = EngineLayout.FindGame(exeDir);
                if (near != null) return near;
            } catch { }
            return null;
        }

        public static void LaunchPassthroughOrSteam(string[] passthroughCmd) {
            if (passthroughCmd != null && passthroughCmd.Length > 0 && !string.IsNullOrWhiteSpace(passthroughCmd[0])) {
                string file = passthroughCmd[0];
                string argStr = string.Join(" ", passthroughCmd.Skip(1).Select(QuoteArg).ToArray());
                var psi = new ProcessStartInfo(file, argStr) {
                    UseShellExecute = false,
                    WorkingDirectory = Path.GetDirectoryName(Path.GetFullPath(file)) ?? Environment.CurrentDirectory
                };
                psi.EnvironmentVariables["NIOH3_FORGE_CHECKED"] = "1";
                using (var proc = Process.Start(psi)) {
                    if (proc != null) proc.WaitForExit();
                }
                return;
            }
            Process.Start(new ProcessStartInfo("steam://rungameid/3681010") { UseShellExecute = true });
        }

        // `--launch-game` with no `-- %command%` (e.g. a desktop shortcut): start the game the way Tools > Launch with says.
        public static void LaunchPassthroughOrConfigured(string[] passthroughCmd, string settingsPath, string gameRoot) {
            if (passthroughCmd != null && passthroughCmd.Length > 0 && !string.IsNullOrWhiteSpace(passthroughCmd[0])) {
                LaunchPassthroughOrSteam(passthroughCmd);
                return;
            }
            string err = GameLauncher.Start(GameLauncher.Plan(LaunchSettings.Load(settingsPath), gameRoot));
            if (err != null) {
                try { System.Windows.MessageBox.Show("Nioh 3 was not started.\n\n" + err, "Nioh 3 Mod Forge", System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning); } catch { }
            }
        }

        static string QuoteArg(string a) {
            if (string.IsNullOrEmpty(a)) return "\"\"";
            if (a.IndexOfAny(new[] { ' ', '\t', '"' }) < 0) return a;
            return "\"" + a.Replace("\"", "\\\"") + "\"";
        }

        // Returns 0 if game launched or prompt handled, 99 if user clicked "Open Mod Forge"
        public static int RunLaunchWrapper(string settingsPath, string explicitRoot, string[] args, bool postLaunchPrompt) {
            string[] pass = ExtractPassthroughCommand(args);
            string gameRoot = ResolveGameRoot(explicitRoot, settingsPath, pass);
            var prefs = ForgePrefs.Load(settingsPath);

            if (postLaunchPrompt) {
                if (!prefs.LaunchWithGame || !ReadGameLaunchSetting(gameRoot, true)) return 0;
                // If the user already has the interactive Mod Forge window open, don't pop a duplicate checker.
                try {
                    System.Threading.Mutex existing;
                    if (System.Threading.Mutex.TryOpenExisting("Local\\Nioh3ModForgeInteractive", out existing)) {
                        existing.Dispose();
                        return 0;
                    }
                } catch { }
            }

            DualUpdateStatus dual = null;
            bool shouldCheck = postLaunchPrompt ? prefs.LaunchWithGame : prefs.AutoUpdateOnStartup;
            if (shouldCheck && !string.IsNullOrEmpty(gameRoot)) {
                try { dual = UpdateChecker.CheckBoth(gameRoot); } catch { }
            }

            bool modUp = dual != null && dual.ModUpdate != null && dual.ModUpdate.UpdateAvailable;
            bool forgeUp = dual != null && dual.ForgeUpdate != null && dual.ForgeUpdate.UpdateAvailable;

            if (!modUp && !forgeUp) {
                if (!postLaunchPrompt) LaunchPassthroughOrConfigured(pass, settingsPath, gameRoot);
                return 0;
            }

            var app = new System.Windows.Application();
            string choice = ShowUpdatePromptDialog(dual, postLaunchPrompt);
            if (choice == "open") return 99;

            if (choice == "update") {
                try {
                    if (postLaunchPrompt && LiveBridge.IsGameRunning()) {
                        // Only the PIDs that are really Nioh3.exe (#292), never anything else named alike.
                        foreach (int pid in LiveBridge.GetGamePids()) {
                            try { using (var p = Process.GetProcessById(pid)) p.CloseMainWindow(); } catch { }
                        }
                        for (int i = 0; i < 20 && LiveBridge.IsGameRunning(); i++)
                            System.Threading.Thread.Sleep(250);
                        if (LiveBridge.IsGameRunning())
                            LiveBridge.EndGame(LiveBridge.GetGamePids(), 5000);
                        System.Threading.Thread.Sleep(1500);
                    }
                    if (modUp && !LiveBridge.IsGameRunning()) {
                        if (!string.IsNullOrEmpty(dual.ModUpdate.ModZipAssetUrl))
                            UpdateChecker.DownloadAndInstallModZip(gameRoot, dual.ModUpdate.ModZipAssetUrl, dual.ModUpdate.LatestVersion);
                        else {
                            string updater = UpdaterRun.UpdaterPath(gameRoot);
                            if (updater != null) {
                                long since = DateTime.UtcNow.Ticks;
                                int code = int.MinValue;
                                ActivityLog.Record(gameRoot, "MOD_UPDATE_LAUNCH", "Nioh3Updater.exe (launch prompt)");
                                foreach (string id in UpdaterRun.PreparedBackups(gameRoot))
                                    using (var rb = Process.Start(new ProcessStartInfo(updater, "--no-pause --rollback " + id) { WorkingDirectory = gameRoot, UseShellExecute = false, CreateNoWindow = true }))
                                        if (rb != null) rb.WaitForExit();
                                using (var up = Process.Start(new ProcessStartInfo(updater) { WorkingDirectory = gameRoot, UseShellExecute = true }))
                                    if (up != null) { up.WaitForExit(); code = up.ExitCode; }
                                ActivityLog.Record(gameRoot, "MOD_UPDATE_RESULT", UpdaterRun.Describe(UpdaterRun.Read(gameRoot, since, code), dual.ModUpdate.LatestVersion));
                            }
                        }
                    }
                    if (forgeUp && !string.IsNullOrEmpty(dual.ForgeUpdate.ForgeAssetUrl)) {
                        string exe = typeof(LaunchGuard).Assembly.Location;
                        string staged = UpdateChecker.DownloadSelfUpdate(dual.ForgeUpdate.ForgeAssetUrl, exe);
                        UpdateChecker.LaunchSelfUpdateSwap(exe, staged, gameRoot, false);
                    }
                } catch { }
                LaunchPassthroughOrConfigured(pass, settingsPath, gameRoot);
                return 0;
            }

            if (choice == "after-exit" && postLaunchPrompt) {
                while (LiveBridge.IsGameRunning()) System.Threading.Thread.Sleep(2000);
                try {
                    if (modUp && !string.IsNullOrEmpty(dual.ModUpdate.ModZipAssetUrl))
                        UpdateChecker.DownloadAndInstallModZip(gameRoot, dual.ModUpdate.ModZipAssetUrl, dual.ModUpdate.LatestVersion);
                    if (forgeUp && !string.IsNullOrEmpty(dual.ForgeUpdate.ForgeAssetUrl)) {
                        string exe = typeof(LaunchGuard).Assembly.Location;
                        string staged = UpdateChecker.DownloadSelfUpdate(dual.ForgeUpdate.ForgeAssetUrl, exe);
                        UpdateChecker.LaunchSelfUpdateSwap(exe, staged, gameRoot, false);
                    }
                } catch { }
                return 0;
            }

            if (!postLaunchPrompt) LaunchPassthroughOrConfigured(pass, settingsPath, gameRoot);
            return 0;
        }

        static string ShowUpdatePromptDialog(DualUpdateStatus dual, bool postLaunchPrompt) {
            string result = "launch";
            var bg = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Ink));
            var panel = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.PanelDeep));
            var gold = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Accent));
            var border = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Edge));
            var fg = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Text));
            var muted = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.TextMuted));
            var btnBg = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.PanelRaised));
            var primaryBg = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Accent));
            var darkInk = new System.Windows.Media.SolidColorBrush((System.Windows.Media.Color)System.Windows.Media.ColorConverter.ConvertFromString(Theme.Ink));

            var win = new System.Windows.Window {
                Title = "Nioh 3 Mod Forge — Update Available",
                Width = 490, SizeToContent = System.Windows.SizeToContent.Height,
                WindowStartupLocation = System.Windows.WindowStartupLocation.CenterScreen,
                ResizeMode = System.Windows.ResizeMode.NoResize,
                Background = bg, Foreground = fg, Topmost = true
            };

            var stack = new System.Windows.Controls.StackPanel { Margin = new System.Windows.Thickness(20) };
            stack.Children.Add(new System.Windows.Controls.TextBlock {
                Text = "NIOH 3 MOD FORGE · UPDATE READY", Foreground = gold,
                FontSize = Theme.FontTiny, FontWeight = System.Windows.FontWeights.Bold, Margin = new System.Windows.Thickness(0, 0, 0, 6)
            });

            var lines = new List<string>();
            if (dual.ModUpdate != null && dual.ModUpdate.UpdateAvailable)
                lines.Add("• Mod Suite (Engine Fix): v" + dual.ModUpdate.InstalledVersion + " → v" + dual.ModUpdate.LatestVersion);
            if (dual.ForgeUpdate != null && dual.ForgeUpdate.UpdateAvailable)
                lines.Add("• Nioh 3 Mod Forge: v" + dual.ForgeUpdate.InstalledVersion + " → v" + dual.ForgeUpdate.LatestVersion);
            stack.Children.Add(new System.Windows.Controls.TextBlock {
                Text = string.Join("\n", lines.ToArray()), Foreground = fg,
                FontSize = Theme.FontBase, FontWeight = System.Windows.FontWeights.SemiBold, TextWrapping = System.Windows.TextWrapping.Wrap,
                Margin = new System.Windows.Thickness(0, 0, 0, 8)
            });

            var notes = (dual.ModUpdate != null && dual.ModUpdate.Highlights.Count > 0) ? dual.ModUpdate.Highlights
                : (dual.ForgeUpdate != null ? dual.ForgeUpdate.Highlights : new List<string>());
            if (notes.Count > 0) {
                var noteBox = new System.Windows.Controls.Border {
                    Background = panel, BorderBrush = border, BorderThickness = new System.Windows.Thickness(1),
                    CornerRadius = new System.Windows.CornerRadius(Theme.RadiusChip), Padding = new System.Windows.Thickness(10, 8, 10, 8),
                    Margin = new System.Windows.Thickness(0, 0, 0, 14)
                };
                noteBox.Child = new System.Windows.Controls.TextBlock {
                    Text = string.Join("\n", notes.Take(4).Select(n => "– " + n).ToArray()),
                    Foreground = muted, FontSize = Theme.FontNote, TextWrapping = System.Windows.TextWrapping.Wrap
                };
                stack.Children.Add(noteBox);
            }

            var btnRow = new System.Windows.Controls.StackPanel {
                Orientation = System.Windows.Controls.Orientation.Horizontal,
                HorizontalAlignment = System.Windows.HorizontalAlignment.Right,
                Margin = new System.Windows.Thickness(0, 6, 0, 0)
            };

            Func<string, bool, string, System.Windows.Controls.Button> mkBtn = (label, primary, tag) => {
                var b = new System.Windows.Controls.Button {
                    Content = label, Padding = new System.Windows.Thickness(12, 7, 12, 7),
                    Margin = new System.Windows.Thickness(6, 0, 0, 0),
                    Background = primary ? primaryBg : btnBg,
                    Foreground = primary ? darkInk : fg,
                    BorderBrush = primary ? gold : border,
                    FontWeight = primary ? System.Windows.FontWeights.Bold : System.Windows.FontWeights.Normal,
                    Cursor = System.Windows.Input.Cursors.Hand
                };
                b.Click += delegate { result = tag; win.Close(); };
                return b;
            };

            if (postLaunchPrompt) {
                btnRow.Children.Add(mkBtn("Dismiss", false, "launch"));
                btnRow.Children.Add(mkBtn("Open Mod Forge", false, "open"));
                btnRow.Children.Add(mkBtn("Update After Exit", false, "after-exit"));
                btnRow.Children.Add(mkBtn("Update & Relaunch", true, "update"));
            } else {
                btnRow.Children.Add(mkBtn("Open Mod Forge", false, "open"));
                btnRow.Children.Add(mkBtn("Launch Now", false, "launch"));
                btnRow.Children.Add(mkBtn("Update & Launch", true, "update"));
            }
            stack.Children.Add(btnRow);
            win.Content = stack;
            win.ShowDialog();
            return result;
        }
    }
}

namespace Shrine {
    // v2.0.6 (report #274): an old Nioh3EngineFix/Training/BossRematch/CamKiProbe .asi in update\ (which overrides the
    // game folder), scripts\ or plugins\ keeps the old version running whatever installed the new one (an old
    // Nioh3Updater, an old Mod Forge). Run at every Mod Forge start, including the automatic one at game boot: move
    // each such copy to Nioh3-old-asi-backup\<time>\ when a replacement at least as new is installed (the root .asi
    // or the layout-2 module), so nobody is left without the mod. Renaming a loaded .asi is allowed by Windows.
    // The Shader Optimizer swaps whole shader files of the game and puts them back itself when it is off (its manifest: LoadWhenOff=1).
    // With its DLL deleted nobody would, so Mod Forge does it, after a delete here and at every start. Same rules as Restore Vanilla
    // Game: only a file that is exactly the mod's, only from an original that is exactly the game's (shaders.txt has both hashes).
    // linux/shrine_lib.py put_back_shader_files is the same.
    public static class ShaderFiles {
        public static int PutBackIfModGone(string root) { return LiveBridge.IsGameRunning() ? 0 : PutBack(root); }  // running: the next start does it

        // evenIfInstalled: Vanilla mode, where the installed DLL is not loaded and so cannot do it (it swaps the files again on the next
        // modded start). The caller has checked that the game is closed.
        internal static int PutBack(string root, bool evenIfInstalled = false) {
            int put = 0;
            try {
                if (!evenIfInstalled && File.Exists(EngineLayout.At(root, "Performance", "FpsShaders", "Nioh3FpsShaders.dll"))) return 0;
                foreach (string keep in new[] { Path.Combine(root, "Nioh3Mod_shader_dx12"), EngineLayout.At(root, "Nioh3Mod_shader_dx12") }.Distinct(StringComparer.OrdinalIgnoreCase)) {
                    string table = Path.Combine(keep, "shaders.txt");
                    if (!File.Exists(table) || AtomicIo.IsLink(keep) || AtomicIo.IsLink(table)) continue;
                    bool done = true;
                    foreach (string line in File.ReadAllLines(table)) {
                        string[] w = line.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                        if (w.Length == 0 || w[0].StartsWith("#", StringComparison.Ordinal)) continue;
                        if (w.Length < 3 || !Regex.IsMatch(w[0], @"\A0x[0-9a-fA-F]+\.file\z")) { done = false; continue; }
                        string game = Path.Combine(root, "shader_dx12", w[0]), orig = Path.Combine(keep, "original", w[0]), tmp = game + ".nioh3-restore";
                        string now = Hash(game);
                        if (now == w[1].ToLowerInvariant()) { if (File.Exists(orig)) File.Delete(orig); continue; }  // the game's own already
                        if (now != w[2].ToLowerInvariant() || Hash(orig) != w[1].ToLowerInvariant()) { done = false; continue; }
                        File.Copy(orig, tmp, true);
                        if (Hash(tmp) != w[1].ToLowerInvariant()) { File.Delete(tmp); done = false; continue; }
                        File.Replace(tmp, game, null);
                        File.Delete(orig);
                        put++;
                        ActivityLog.Record(root, "SHADER_FILE_RESTORED", "shader_dx12\\" + w[0] + ": the game's own file is back (" + (evenIfInstalled ? "Vanilla mode" : "the Shader Optimizer is not installed") + ")");
                    }
                    if (!done) continue;
                    File.Delete(table);
                    foreach (string d in new[] { Path.Combine(keep, "original"), keep })
                        if (Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d);
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return put;
        }

        static string Hash(string path) {  // lower-case hex, "" when it is not there
            if (!File.Exists(path) || AtomicIo.IsLink(path)) return "";
            using (var sha = System.Security.Cryptography.SHA256.Create())
            using (var f = File.OpenRead(path)) return BitConverter.ToString(sha.ComputeHash(f)).Replace("-", "").ToLowerInvariant();
        }
    }

    public static class LegacyAsiRepair {
        static readonly string[][] Map = {
            new[] { "Nioh3EngineFix.asi", @"Performance\EngineFix\Nioh3EngineFix.dll" },
            new[] { "Nioh3Training.asi", @"Mods\Training\Nioh3Training.dll" },
            new[] { "Nioh3BossRematch.asi", @"Mods\BossRematch\Nioh3BossRematch.dll" },
            new[] { "Nioh3CamKiProbe.asi", @"Mods\CamKi\Nioh3CamKiProbe.dll" },
        };
        static readonly string[] Subs = { "update", "scripts", "plugins" };

        public static int Run(string root) {
            int moved = 0;
            try {
                if (string.IsNullOrWhiteSpace(root) || !Directory.Exists(root) || !File.Exists(EngineLayout.At(root, "Nioh3.exe"))) return 0;
                string stamp = DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture);
                bool layout2 = File.Exists(EngineLayout.At(root, "Nioh3Engine.asi"));
                foreach (var m in Map) {
                    DateTime best = DateTime.MinValue;
                    string rootAsi = EngineLayout.At(root, m[0]), module = EngineLayout.At(root, m[1]);
                    if (File.Exists(rootAsi) && !AtomicIo.IsLink(rootAsi)) best = File.GetLastWriteTimeUtc(rootAsi);
                    if (layout2 && File.Exists(module) && !AtomicIo.IsLink(module)) {
                        DateTime t = File.GetLastWriteTimeUtc(module);
                        if (t > best) best = t;
                    }
                    if (best == DateTime.MinValue) continue;
                    foreach (string sub in Subs) {
                        string src = EngineLayout.At(root, sub, m[0]);
                        if (!File.Exists(src) || AtomicIo.IsLink(src)) continue;
                        if (File.GetLastWriteTimeUtc(src) > best) continue;  // the installed replacement is older: leave it
                        string dstDir = EngineLayout.At(root, "Nioh3-old-asi-backup", stamp, sub);
                        try {
                            Directory.CreateDirectory(dstDir);
                            File.Move(src, Path.Combine(dstDir, m[0]));
                            moved++;
                            ActivityLog.Record(root, "OLD_ASI_MOVED", sub + "\\" + m[0] + " -> Nioh3-old-asi-backup\\" + stamp + "\\" + sub);
                        } catch { }
                    }
                }
                moved += RetireDuplicateLoaders(root, stamp);
                moved += RetireModules(root, stamp);
                ShaderFiles.PutBackIfModGone(root);
            } catch { }
            return moved;
        }

        // Retired modules (release/install_mod.py RETIRED, the same list): no new location, so every old copy is moved to
        // Nioh3-old-asi-backup\<time>\<its folder>\ whenever present. 2.0.28: Nioh3DarkRealm.dll (the Trips tool has its cross-world
        // path since C2). An emptied Mods\DarkRealm folder goes too.
        internal static readonly string[] Retired = {
            @"Mods\DarkRealm\Nioh3DarkRealm.dll", @"Mods\DarkRealm\manifest.ini", @"Mods\DarkRealm\Nioh3DarkRealm.ini",
            "Nioh3DarkRealm.asi", @"scripts\Nioh3DarkRealm.asi", @"plugins\Nioh3DarkRealm.asi", @"update\Nioh3DarkRealm.asi",
        };
        static int RetireModules(string root, string stamp) {
            int moved = 0;
            foreach (string rel in Retired) {
                string src = EngineLayout.At(root, rel);
                if (!File.Exists(src) || AtomicIo.IsLink(src)) continue;
                string sub = Path.GetDirectoryName(rel);
                string dstDir = string.IsNullOrEmpty(sub) ? EngineLayout.At(root, "Nioh3-old-asi-backup", stamp)
                                                          : EngineLayout.At(root, "Nioh3-old-asi-backup", stamp, sub);
                try {
                    Directory.CreateDirectory(dstDir);
                    File.Move(src, Path.Combine(dstDir, Path.GetFileName(rel)));
                    moved++;
                    ActivityLog.Record(root, "RETIRED_MODULE_MOVED", rel + " -> Nioh3-old-asi-backup\\" + stamp
                        + (string.IsNullOrEmpty(sub) ? "" : "\\" + sub) + " (a module this release no longer has)");
                } catch { }
            }
            string drDir = EngineLayout.At(root, "Mods", "DarkRealm");
            try {
                if (Directory.Exists(drDir) && !AtomicIo.IsLink(drDir) && !Directory.EnumerateFileSystemEntries(drDir).Any())
                    Directory.Delete(drDir);
            } catch { }
            return moved;
        }

        // Report #303: Nioh3Engine.asi in update\ / scripts\ / plugins\ next to the game-folder one is a second loader the ASI loader
        // maps too. The loader keeps such a copy inert (single_instance_calc.h) and moves it aside itself; do it here as well, before
        // the game starts, so the launch never has more than one. Only while the game-folder copy exists (nobody is left without it).
        static int RetireDuplicateLoaders(string root, string stamp) {
            const string engine = "Nioh3Engine.asi";
            string rootCopy = EngineLayout.At(root, engine);
            if (!File.Exists(rootCopy) || AtomicIo.IsLink(rootCopy)) return 0;
            int moved = 0;
            foreach (string sub in Subs) {
                string src = EngineLayout.At(root, sub, engine);
                if (!File.Exists(src) || AtomicIo.IsLink(src)) continue;
                string dstDir = EngineLayout.At(root, "Nioh3-old-asi-backup", stamp, sub);
                try {
                    Directory.CreateDirectory(dstDir);
                    File.Move(src, Path.Combine(dstDir, engine));
                    moved++;
                    ActivityLog.Record(root, "DUPLICATE_LOADER_MOVED", sub + "\\" + engine + " -> Nioh3-old-asi-backup\\" + stamp + "\\" + sub
                        + " (a second Nioh3Engine.asi; the game-folder one is kept)");
                } catch { }
            }
            return moved;
        }
    }
}

namespace Shrine {
    // #287: Mod Forge started Nioh3Updater.exe and forgot it. The updater replaces Nioh3ModForge.exe in the game folder,
    // which Windows refuses while that Mod Forge runs, so every run failed (rolled back) and left its journal "prepared";
    // every later run then refused at once ("Interrupted update: roll back ... first"), the mod files never changed, and
    // Mod Forge kept offering the update with no result in its activity log. Shipped updaters cannot replace themselves,
    // so the fix is here: Mod Forge closes itself when it runs from the game folder, rolls back a stuck journal with the
    // updater's own --rollback (any updater version has it), runs the updater, reopens, and logs the outcome.
    public sealed class UpdaterOutcome {
        public bool Known;            // a result file or an exit code was found
        public bool Ok;
        public string Version;        // version the updater installed or found
        public int Changed = -1;
        public string Error;
        public int ExitCode = int.MinValue;
        public string InstalledVersion;
        public List<string> StuckBackups = new List<string>();
    }

    public static class UpdaterRun {
        public const string ResultFile = "nioh3-update-result.json";
        public const string ExitFile = ".nioh3-updater-exit.txt";
        public const string ScriptName = ".forge-run-updater.cmd";

        public static string UpdaterPath(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string p = EngineLayout.At(root, "Nioh3Updater.exe");
            return File.Exists(p) && !AtomicIo.IsLink(p) ? p : null;
        }

        // Backups whose journal still says "prepared": a shipped updater refuses to run until each is rolled back.
        public static List<string> PreparedBackups(string root) {
            var res = new List<string>();
            try {
                string dir = EngineLayout.At(root ?? "", "nioh3-update-backups");
                if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return res;
                foreach (string sub in Directory.GetDirectories(dir)) {
                    string id = Path.GetFileName(sub);
                    if (!Regex.IsMatch(id, "^[a-f0-9]{32}$")) continue;
                    string j = Path.Combine(sub, "journal.json");
                    if (!File.Exists(j) || AtomicIo.IsLink(j)) continue;
                    var d = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(j, Encoding.UTF8)) as Dictionary<string, object>;
                    object st;
                    if (d != null && d.TryGetValue("state", out st) && string.Equals(st as string, "prepared", StringComparison.Ordinal))
                        res.Add(id);
                }
            } catch { }
            res.Sort(StringComparer.Ordinal);
            return res;
        }

        public static bool RunsFromGameFolder(string forgeExe, string root) {
            try {
                if (string.IsNullOrEmpty(forgeExe) || string.IsNullOrEmpty(root)) return false;
                string a = Path.GetFullPath(Path.GetDirectoryName(forgeExe)).TrimEnd('\\');
                string b = Path.GetFullPath(root).TrimEnd('\\');
                return string.Equals(a, b, StringComparison.OrdinalIgnoreCase)
                    || string.Equals(a, Path.GetFullPath(EngineLayout.Of(b).Engine), StringComparison.OrdinalIgnoreCase);
            } catch { return false; }
        }

        static string Q(string s) { return "\"" + (s ?? "").Replace("\"", "") + "\""; }

        // Hidden cmd script: wait for this Mod Forge to exit, roll back stuck journals, run the updater in its own window,
        // keep its exit code for the result, then start Mod Forge again with --after-update.
        public static string BuildScript(string root, string updater, string forgeExe, int forgePid, IList<string> stuck, long sinceTicks) {
            var sb = new StringBuilder();
            sb.Append("@echo off\r\n");
            if ((root + updater + forgeExe).Any(c => c > 0x7E)) sb.Append("chcp 65001 >nul\r\n");  // folder names outside plain English
            sb.Append("cd /d ").Append(Q(root)).Append("\r\n");
            sb.Append("set n=0\r\n");
            sb.Append(":wait\r\n");
            sb.Append("set /a n+=1\r\n");
            sb.Append("if %n% GTR 60 goto run\r\n");
            sb.Append("tasklist /FI \"PID eq ").Append(forgePid).Append("\" /NH 2>nul | find \" ").Append(forgePid).Append(" \" >nul && (ping 127.0.0.1 -n 2 >nul & goto wait)\r\n");
            sb.Append(":run\r\n");
            sb.Append("del /f /q ").Append(Q(EngineLayout.At(root, ExitFile))).Append(" >nul 2>&1\r\n");
            foreach (string id in stuck ?? new string[0]) {
                if (!Regex.IsMatch(id ?? "", "^[a-f0-9]{32}$")) continue;
                sb.Append(Q(updater)).Append(" --no-pause --rollback ").Append(id).Append(" >nul 2>&1\r\n");
            }
            sb.Append("start \"Nioh 3 Mod Updater\" /wait ").Append(Q(updater)).Append("\r\n");
            sb.Append(">").Append(Q(EngineLayout.At(root, ExitFile))).Append(" echo %ERRORLEVEL%\r\n");  // redirect first: "echo 1>f" means handle 1
            sb.Append("start \"\" ").Append(Q(forgeExe)).Append(" --root ").Append(Q(root))
              .Append(" --after-update ").Append(sinceTicks.ToString(CultureInfo.InvariantCulture)).Append("\r\n");
            sb.Append("del \"%~f0\" >nul 2>&1\r\n");
            return sb.ToString();
        }

        // Returns true when Mod Forge must close now (the script takes over and reopens it).
        public static bool StartForRelaunch(string root, string forgeExe) {
            string updater = UpdaterPath(root);
            if (updater == null) throw new IOException("Nioh3Updater.exe was not found in the game folder.");
            string script = EngineLayout.At(root, ScriptName);
            File.WriteAllText(script, BuildScript(root, updater, forgeExe, Process.GetCurrentProcess().Id, PreparedBackups(root),
                DateTime.UtcNow.Ticks), new UTF8Encoding(false));
            Process.Start(new ProcessStartInfo("cmd.exe", "/c \"" + script + "\"") {
                CreateNoWindow = true, WindowStyle = ProcessWindowStyle.Hidden, UseShellExecute = false, WorkingDirectory = root
            });
            return true;
        }

        // Mod Forge outside the game folder: nothing it holds is replaced, so run the updater and wait on a worker thread.
        public static void RunAndWait(string root, Action<UpdaterOutcome> done) {
            string updater = UpdaterPath(root);
            if (updater == null) throw new IOException("Nioh3Updater.exe was not found in the game folder.");
            long since = DateTime.UtcNow.Ticks;
            System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                int code = int.MinValue;
                try {
                    foreach (string id in PreparedBackups(root)) {
                        using (var rb = Process.Start(new ProcessStartInfo(updater, "--no-pause --rollback " + id) {
                            WorkingDirectory = root, UseShellExecute = false, CreateNoWindow = true }))
                            if (rb != null) rb.WaitForExit();
                    }
                    using (var up = Process.Start(new ProcessStartInfo(updater) { WorkingDirectory = root, UseShellExecute = true })) {
                        if (up != null) { up.WaitForExit(); code = up.ExitCode; }
                    }
                } catch { }
                if (done != null) done(Read(root, since, code));
            });
        }

        public static UpdaterOutcome Read(string root, long sinceTicks, int exitCode) {
            var o = new UpdaterOutcome { ExitCode = exitCode };
            DateTime since = new DateTime(Math.Max(0, sinceTicks - TimeSpan.TicksPerSecond * 2), DateTimeKind.Utc);
            try {
                string ef = EngineLayout.At(root, ExitFile);
                if (o.ExitCode == int.MinValue && File.Exists(ef) && !AtomicIo.IsLink(ef) && File.GetLastWriteTimeUtc(ef) >= since) {
                    int c;
                    if (int.TryParse(File.ReadAllText(ef).Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out c)) o.ExitCode = c;
                }
                if (File.Exists(ef) && !AtomicIo.IsLink(ef)) File.Delete(ef);
            } catch { }
            try {
                string rf = EngineLayout.At(root, ResultFile);
                if (File.Exists(rf) && !AtomicIo.IsLink(rf) && File.GetLastWriteTimeUtc(rf) >= since) {
                    var d = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(rf, Encoding.UTF8)) as Dictionary<string, object>;
                    if (d != null) {
                        object v;
                        o.Known = true;
                        o.Ok = d.TryGetValue("ok", out v) && v is bool && (bool)v;
                        if (d.TryGetValue("version", out v) && v != null) o.Version = Convert.ToString(v, CultureInfo.InvariantCulture);
                        if (d.TryGetValue("changed", out v) && v is int) o.Changed = (int)v;
                        if (d.TryGetValue("error", out v) && v != null) o.Error = Convert.ToString(v, CultureInfo.InvariantCulture);
                    }
                }
            } catch { }
            if (!o.Known && o.ExitCode != int.MinValue) {
                o.Known = true;
                o.Ok = o.ExitCode == 0;
            }
            o.InstalledVersion = UpdateChecker.DetectInstalledVersion(root);
            o.StuckBackups = PreparedBackups(root);
            return o;
        }

        public static string Describe(UpdaterOutcome o, string latestVersion) {
            if (o == null) return "Nioh3Updater.exe: no result.";
            string inst = string.IsNullOrEmpty(o.InstalledVersion) ? "unknown" : o.InstalledVersion;
            string msg;
            if (!o.Known) {
                msg = "Nioh3Updater.exe gave no result; installed Mod Suite v" + inst + ".";
            } else if (!o.Ok) {
                msg = "Nioh3Updater.exe stopped" + (!string.IsNullOrEmpty(o.Error) ? (": " + o.Error) : (o.ExitCode != int.MinValue ? (" (exit " + o.ExitCode + ")") : ""))
                    + "; installed Mod Suite v" + inst + ".";
            } else if (o.Changed > 0) {
                msg = "Nioh3Updater.exe updated " + o.Changed + " file" + (o.Changed == 1 ? "" : "s") + " to v" + (o.Version ?? inst) + "; installed Mod Suite v" + inst + ".";
            } else if (o.Changed == 0) {
                msg = "Nioh3Updater.exe changed no files (update server: v" + (o.Version ?? "?") + "); installed Mod Suite v" + inst + ".";
            } else {
                msg = "Nioh3Updater.exe finished; installed Mod Suite v" + inst + ".";
            }
            if (!string.IsNullOrEmpty(latestVersion) && UpdateChecker.CompareSemver(latestVersion, inst) > 0
                && !string.IsNullOrEmpty(o.Version) && UpdateChecker.CompareSemver(latestVersion, o.Version) > 0)
                msg += " The update server does not list v" + latestVersion + " yet; try again in a few minutes.";
            if (o.StuckBackups.Count > 0)
                msg += " An interrupted update is still waiting to be undone (backup " + o.StuckBackups[0] + ").";
            return msg;
        }
    }
}
