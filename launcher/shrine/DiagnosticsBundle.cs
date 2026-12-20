using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public enum HealthSeverity { Ok, Warn, Error }

    public sealed class HealthCheckItem {
        public HealthSeverity Severity;
        public string Title;
        public string Detail;
    }

    public sealed class HealthReport {
        public string DetectedPatch;
        public uint ExeTimestamp;
        public uint ExeImageSize;
        public int EnabledMods;
        public int TotalMods;
        public int SkippedHookFiles;
        public int CrashReportsFound;
        public List<HealthCheckItem> Items = new List<HealthCheckItem>();

        public int WarningCount { get { return Items.Count(i => i.Severity == HealthSeverity.Warn); } }
        public int ErrorCount { get { return Items.Count(i => i.Severity == HealthSeverity.Error); } }
    }

    public sealed class BundleResult {
        public string ZipPath;
        public int FilesIncluded;
        public long ZipBytes;
        public string Message;
    }

    // The one table of Nioh3.exe builds Mod Forge can name (PE TimeDateStamp -> label). Labels only, never a gate:
    // every mod finds its game code by byte pattern, so an unknown (newer) build is shown as-is with an OK severity.
    // The DRM-stripped 3.00.01 variant (no .bind section) keeps the 3.00.01 stamp, so it gets the same label.
    public static class GameBuilds {
        public const uint V202Timestamp = 0x6AA7C106;   // v2.02 (pre-DLC2 layout)
        public const uint Dlc2Timestamp = 0x6B1FC343;   // DLC2 day one v3.00.01: first DLC2-era layout
        public const uint V30002Timestamp = 0x6B223E95; // DLC2 v3.00.02

        sealed class Entry { public uint Stamp; public string Era; public string Version; }
        static readonly Entry[] Known = {
            new Entry { Stamp = V202Timestamp, Era = null, Version = "2.02" },
            new Entry { Stamp = Dlc2Timestamp, Era = "DLC2", Version = "3.00.01" },
            new Entry { Stamp = V30002Timestamp, Era = "DLC2", Version = "3.00.02" },
        };
        public const string UnknownNote = "Mod Forge's mods find their game code by byte pattern, so they should work on this build. If anything breaks, sending a report helps.";

        static Entry Find(uint ts) { foreach (var e in Known) if (e.Stamp == ts) return e; return null; }
        static uint Newest { get { uint m = 0; foreach (var e in Known) if (e.Stamp > m) m = e.Stamp; return m; } }

        public static bool IsKnown(uint ts) { return Find(ts) != null; }
        // A DLC2-era (or later) executable layout. 3.00.02 and anything newer count.
        public static bool IsDlc2Era(uint ts) { return ts >= Dlc2Timestamp; }

        // "DLC2 (v3.00.02)", "v2.02", "newer build 0x6B300000", "build 0x12345678".
        public static string Patch(uint ts) {
            var e = Find(ts);
            if (e != null) return e.Era == null ? "v" + e.Version : e.Era + " (v" + e.Version + ")";
            return Unknown(ts);
        }
        // "DLC2 v3.00.02", "v2.02", "newer build 0x6B300000" (report lines).
        public static string Short(uint ts) {
            var e = Find(ts);
            if (e != null) return e.Era == null ? "v" + e.Version : e.Era + " v" + e.Version;
            return Unknown(ts);
        }
        // Header badge: "Nioh 3 DLC2 (v3.00.02)", "Nioh 3 (newer build 0x6B300000)".
        public static string Badge(uint ts) {
            return IsKnown(ts) ? "Nioh 3 " + Patch(ts) : "Nioh 3 (" + Unknown(ts) + ")";
        }
        static string Unknown(uint ts) {
            return (ts > Newest ? "newer build 0x" : "build 0x") + ts.ToString("X8", CultureInfo.InvariantCulture);
        }
    }

    public static class DiagnosticsBundle {
        public const uint Dlc2Timestamp = GameBuilds.Dlc2Timestamp;
        public const uint V202Timestamp = GameBuilds.V202Timestamp;

        public static bool TryReadPeHeader(string exePath, out uint timeDateStamp, out uint sizeOfImage) {
            timeDateStamp = 0;
            sizeOfImage = 0;
            try {
                if (string.IsNullOrEmpty(exePath) || !File.Exists(exePath) || AtomicIo.IsLink(exePath)) return false;
                using (var fs = File.OpenRead(exePath))
                using (var br = new BinaryReader(fs)) {
                    if (fs.Length < 0x100) return false;
                    if (br.ReadUInt16() != 0x5A4D) return false; // MZ
                    fs.Seek(0x3C, SeekOrigin.Begin);
                    int peOffset = br.ReadInt32();
                    if (peOffset < 0 || peOffset + 0x58 > fs.Length) return false;
                    fs.Seek(peOffset, SeekOrigin.Begin);
                    if (br.ReadUInt32() != 0x00004550) return false; // PE\0\0
                    fs.Seek(peOffset + 8, SeekOrigin.Begin);
                    timeDateStamp = br.ReadUInt32();
                    fs.Seek(peOffset + 24 + 56, SeekOrigin.Begin); // OptionalHeader.SizeOfImage
                    sizeOfImage = br.ReadUInt32();
                    return true;
                }
            } catch {
                return false;
            }
        }

        public static HealthReport RunHealthCheck(string root, Library library, KeybindStore keybinds) {
            var report = new HealthReport { DetectedPatch = "Unknown" };
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) {
                report.Items.Add(new HealthCheckItem { Severity = HealthSeverity.Error, Title = "Game folder", Detail = "No game folder selected." });
                return report;
            }

            // 1. Game binary / patch detection
            string exePath = Path.Combine(root, "Nioh3.exe");
            uint ts, imgSize;
            if (TryReadPeHeader(exePath, out ts, out imgSize)) {
                report.ExeTimestamp = ts;
                report.ExeImageSize = imgSize;
                report.DetectedPatch = GameBuilds.Patch(ts);
                string facts = string.Format(CultureInfo.InvariantCulture, "Nioh3.exe TimeDateStamp 0x{0:X8}, SizeOfImage 0x{1:X}", ts, imgSize);
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Ok, Title = "Game patch: " + report.DetectedPatch,
                    Detail = GameBuilds.IsKnown(ts) ? facts : facts + ". " + GameBuilds.UnknownNote
                });
            } else {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = "Nioh3.exe header unreadable",
                    Detail = "File exists but is not a standard PE executable."
                });
            }

            // 2. Vanilla mode check
            if (VanillaLaunch.IsVanillaMode(root)) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = "Vanilla mode active",
                    Detail = "Mod loader is currently sidelined. Click Restore Mods to re-enable mods."
                });
            } else {
                // 3. Loader + Layout-2 integrity (verify at least one root DLL is actually Ultimate ASI Loader)
                string[] loaderNames = new[] { "dinput8.dll", "winmm.dll", "version.dll" };
                bool hasAnyLoaderFile = false;
                bool hasRealUal = false;
                string nonUalDinput = null;
                foreach (string ln in loaderNames) {
                    string lp = Path.Combine(root, ln);
                    if (!File.Exists(lp) || AtomicIo.IsLink(lp)) continue;
                    hasAnyLoaderFile = true;
                    try {
                        byte[] bytes = File.ReadAllBytes(lp);
                        if (Library.IsUltimateLoader(bytes)) hasRealUal = true;
                        else if (ln.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)) nonUalDinput = ln;
                    } catch { }
                }
                bool hasEngineAsi = File.Exists(Path.Combine(root, Library.EngineAsi));
                bool hasCoreDll = File.Exists(Path.Combine(root, "Common", "Core.dll"));
                bool hasAnyAsi = false;
                try { hasAnyAsi = Directory.EnumerateFiles(root, "*.asi").Any(); } catch { }

                if (!hasAnyLoaderFile) {
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Error, Title = "ASI loader missing",
                        Detail = "No dinput8.dll / winmm.dll / version.dll found next to Nioh3.exe."
                    });
                } else if (!hasRealUal && nonUalDinput != null && hasAnyAsi) {
                    string hint = File.Exists(Path.Combine(root, "cancel.ini")) ? "Cancel Mod"
                        : File.Exists(Path.Combine(root, "nioh3fps.ini")) ? "nioh3fps"
                        : "a standalone proxy mod";
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Error, Title = "dinput8.dll is not Ultimate ASI Loader",
                        Detail = "dinput8.dll appears to be " + hint + ", so .asi mods cannot load. Re-run Nioh3-Setup.exe or install an update — it will automatically preserve " + hint + " as an .asi."
                    });
                } else if (hasEngineAsi && !hasCoreDll) {
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Error, Title = "Common/Core.dll missing",
                        Detail = "Nioh3Engine.asi is present but Common/Core.dll is missing."
                    });
                } else {
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Ok, Title = hasEngineAsi ? "Layout-2 loader intact" : "Layout-1 ASI loader intact",
                        Detail = hasEngineAsi ? "Ultimate ASI Loader, Nioh3Engine.asi, and Common/Core.dll verified." : "Ultimate ASI Loader present."
                    });
                }
            }

            // 4. Installed mods & clashes
            var mods = library != null ? library.Read() : new List<Mod>();
            report.TotalMods = mods.Count;
            report.EnabledMods = mods.Count(m => m.Enabled);
            int modConflicts = mods.Count(m => m.Conflict);
            var proxyClashes = ClashReport.Read(root);
            if (modConflicts > 0 || proxyClashes.Count > 0) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = "Loader / mod clashes detected",
                    Detail = modConflicts + " duplicate mod file(s), " + proxyClashes.Count + " DLL proxy clash(es)."
                });
            } else {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Ok, Title = "Mods & loaders clean",
                    Detail = report.EnabledMods + " of " + report.TotalMods + " mods enabled, 0 file/proxy clashes."
                });
            }

            // 5. Keybind conflicts
            int kbConflicts = keybinds != null ? keybinds.Conflicts.Count : 0;
            if (kbConflicts > 0) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = kbConflicts + " shortcut conflict" + (kbConflicts == 1 ? "" : "s"),
                    Detail = "Open the Keybinds tab and click Auto-Resolve Conflicts."
                });
            } else {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Ok, Title = "Shortcuts conflict-free",
                    Detail = "0 active keyboard/gamepad clashes across enabled mods."
                });
            }

            // 5b. Enabled mods that start disarmed in-game (e.g. Cancel Mod's enabled_at_start=0)
            if (library != null) {
                foreach (var mod in mods) {
                    if (!mod.Enabled || mod.Conflict) continue;
                    var dis = library.ReadDisarmedAtStart(mod);
                    if (dis != null) {
                        report.Items.Add(new HealthCheckItem {
                            Severity = HealthSeverity.Warn,
                            Title = mod.Name + " starts disarmed in-game",
                            Detail = dis.IniName + " has enabled_at_start=0, so it stays off until you press " + dis.HotkeyLabel + " in-game. Click the warning pill on the Mods tab (or set enabled_at_start=1 in Settings)."
                        });
                    }
                }
            }

            // 5b2. Report #304: an enabled mod whose Requires= target is off or missing loads but does nothing (Style Meter
            // without Training). Mod Forge keeps them together now; this catches older states, hand edits and the in-game menu.
            foreach (var u in ModDeps.UnmetIn(mods)) {
                string who = ModDeps.Shown(u.Mod, u.Mod.ModuleKey), need = ModDeps.Shown(u.Need, u.NeedKey);
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn,
                    Title = who + " needs " + need + ", which is " + (u.Need == null ? "not installed" : "off"),
                    Detail = who + " loads but does nothing without " + need + ". " + (u.Need == null
                        ? "Reinstall the mod pack (Tools > Update mods) to get " + need + ", or turn " + who + " off."
                        : "Turn " + need + " on (or turn " + who + " off) on the Mods tab.")
                });
            }

            // 5c. DLC2+ mod compatibility & duplicate Ultimate ASI Loader checks
            var compat = ModCompat.InspectAll(root, mods);
            foreach (var bad in compat.EnabledOutdated) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Error,
                    Title = bad.ModName + " is outdated for DLC2",
                    Detail = bad.Detail
                });
            }
            if (compat.EnabledPrePatch.Count > 0) {
                var namesList = compat.EnabledPrePatch.Select(w => w.ModName + " (" + ModCompat.FormatUtcDate(w.ModTimestamp) + ")").ToArray();
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn,
                    Title = compat.EnabledPrePatch.Count + " enabled mod" + (compat.EnabledPrePatch.Count == 1 ? "" : "s") + " built before DLC2",
                    Detail = string.Join(", ", namesList) + " — compiled before Nioh 3's current patch. If you hit freezes or crashes, toggle off to test."
                });
            }
            if (compat.DuplicateLoaders.Count > 0) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn,
                    Title = "Duplicate ASI loader detected (" + string.Join(", ", compat.DuplicateLoaders.ToArray()) + ")",
                    Detail = "Multiple Ultimate ASI Loaders are active (" + string.Join(", ", compat.AllUalLoaders.ToArray())
                        + "), which can load .asi mods twice. Use 'Remove Extra Loader' on the Mods tab to safely park "
                        + string.Join(", ", compat.DuplicateLoaders.ToArray()) + " while keeping " + compat.PrimaryLoader + "."
                });
            }

            // 5d. Outfit / skin slot overlaps
            var skinList = RdbSkins.ReadAll(root);
            var skinOverlaps = RdbSkins.DetectOverlaps(skinList);
            if (skinOverlaps.Count > 0) {
                var pairs = new List<string>();
                foreach (var kv in skinOverlaps) {
                    var sk = skinList.FirstOrDefault(s => (RdbSkins.SkinPrefix + s.Slug).Equals(kv.Key, StringComparison.OrdinalIgnoreCase));
                    string leftName = sk != null ? sk.DisplayName : kv.Key;
                    foreach (var ov in kv.Value)
                        pairs.Add(leftName + " ↔ " + ov.OtherName + " (" + ov.SharedAssets + " shared asset" + (ov.SharedAssets == 1 ? "" : "s") + ")");
                }
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn,
                    Title = "Outfit / skin slot overlap detected",
                    Detail = string.Join("; ", pairs.Take(4).ToArray()) + " — both replace the same armor/model asset(s); toggle one off if pieces clip or disappear."
                });
            }

            // 6. Skipped hook files & crash reports
            var skipped = FindMatchingFiles(root, "*skipped*.txt");
            report.SkippedHookFiles = skipped.Count;
            if (skipped.Count > 0) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = skipped.Count + " skipped-hook report(s) found",
                    Detail = string.Join(", ", skipped.Select(p => RelPath(root, p)).Take(4).ToArray())
                });
            }

            var crashes = FindCrashFiles(root);
            report.CrashReportsFound = crashes.Count;
            if (crashes.Count > 0) {
                report.Items.Add(new HealthCheckItem {
                    Severity = HealthSeverity.Warn, Title = crashes.Count + " crash report(s) on disk",
                    Detail = "Latest: " + Path.GetFileName(crashes[0]) + " (included in Support Bundle)."
                });
            }

            return report;
        }

        public static string ScrubSensitiveText(string text) {
            if (string.IsNullOrEmpty(text)) return "";
            string s = text;
            string user = Environment.UserName;
            if (!string.IsNullOrEmpty(user) && user.Length >= 2) {
                s = Regex.Replace(s, @"(?i)([A-Z]:\\Users\\)" + Regex.Escape(user) + @"(?=[\\/""'\s,;:)]|$)", "$1<USER>");
                s = Regex.Replace(s, @"(?i)(/home/)" + Regex.Escape(user) + @"(?=[/""'\s,;:)]|$)", "$1<USER>");
            }
            s = Regex.Replace(s, @"(?i)([A-Z]:\\Users\\)[^\\/\r\n""'\s]+", "$1<USER>");
            return s;
        }

        public static BundleResult CreateSupportZip(string root, Library library, KeybindStore keybinds, string outputZipPath) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the game folder first.");
            if (string.IsNullOrEmpty(outputZipPath)) {
                string outDir = Path.Combine(root, "Nioh3Reports");
                Directory.CreateDirectory(outDir);
                outputZipPath = Path.Combine(outDir, "Nioh3-Support-" + DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + ".zip");
            }
            string parentDir = Path.GetDirectoryName(outputZipPath);
            if (!string.IsNullOrEmpty(parentDir)) Directory.CreateDirectory(parentDir);

            var report = RunHealthCheck(root, library, keybinds);
            var sb = new StringBuilder();
            sb.AppendLine("Nioh 3 Mod Forge — Support & Health Report");
            sb.AppendLine("Generated (UTC): " + DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture));
            sb.AppendLine("Detected Patch:  " + report.DetectedPatch);
            sb.AppendLine("Mods Enabled:    " + report.EnabledMods + " / " + report.TotalMods);
            sb.AppendLine();
            sb.AppendLine("--- Health Checks ---");
            foreach (var it in report.Items)
                sb.AppendLine("[" + it.Severity.ToString().ToUpperInvariant() + "] " + it.Title + " — " + it.Detail);
            if (library != null) {
                sb.AppendLine();
                sb.AppendLine("--- Installed Mods ---");
                foreach (var m in library.Read())
                    sb.AppendLine((m.Enabled ? "[ON]  " : "[OFF] ") + m.Name + " (" + m.Bytes + " bytes)");
            }
            if (keybinds != null && keybinds.Conflicts.Count > 0) {
                sb.AppendLine();
                sb.AppendLine("--- Active Shortcut Conflicts ---");
                foreach (var c in keybinds.Conflicts)
                    sb.AppendLine("[" + c.DisplayKey + "] " + string.Join(" <-> ", c.Entries.Select(e => e.ModDisplayName + ":" + e.Label).ToArray()));
            }

            var filesToPack = new List<string>();
            // Root logs & INIs (including activity log & latest Mod Forge crash report)
            foreach (string pat in new[] { "shrine-activity.log", "shrine-activity.log.old", "shrine-crash-*.log", "Nioh3*.log", "Nioh3*.ini", "Nioh3*.skipped.txt", "OptiScaler.ini", "OptiScaler.log", "ReShade.ini", "nioh3fps.ini", "SHA256SUMS.txt" }) {
                foreach (string f in Directory.EnumerateFiles(root, pat)) AddSafeFile(filesToPack, f);
            }
            // Layout-2 logs & INIs
            foreach (string sub in new[] { "Performance", "Mods", "UI" }) {
                string subDir = Path.Combine(root, sub);
                if (!Directory.Exists(subDir) || AtomicIo.IsLink(subDir)) continue;
                foreach (string f in EnumerateSafeFiles(subDir, 2)) {
                    string name = Path.GetFileName(f);
                    if (name.EndsWith(".log", StringComparison.OrdinalIgnoreCase)
                        || name.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
                        || name.IndexOf("skipped", StringComparison.OrdinalIgnoreCase) >= 0)
                        AddSafeFile(filesToPack, f);
                }
            }
            // Latest 2 crash reports
            foreach (string c in FindCrashFiles(root).Take(2)) AddSafeFile(filesToPack, c);

            int count = 0;
            string tempZip = outputZipPath + ".tmp-" + Guid.NewGuid().ToString("N");
            try {
                using (var fs = File.Create(tempZip))
                using (var zip = new ZipArchive(fs, ZipArchiveMode.Create)) {
                    var hEntry = zip.CreateEntry("health-report.txt", CompressionLevel.Optimal);
                    using (var sw = new StreamWriter(hEntry.Open(), new UTF8Encoding(false)))
                        sw.Write(ScrubSensitiveText(sb.ToString()));
                    count++;

                    var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "health-report.txt" };
                    foreach (string full in filesToPack) {
                        string rel = RelPath(root, full).Replace('\\', '/');
                        if (!seen.Add(rel)) continue;
                        try {
                            long len = new FileInfo(full).Length;
                            if (len > 4 * 1024 * 1024) continue;
                            Encoding enc;
                            string content = AtomicIo.DecodeBytes(File.ReadAllBytes(full), out enc);
                            string scrubbed = ScrubSensitiveText(content);
                            var entry = zip.CreateEntry(rel, CompressionLevel.Optimal);
                            using (var sw = new StreamWriter(entry.Open(), new UTF8Encoding(false)))
                                sw.Write(scrubbed);
                            count++;
                        } catch { }
                    }
                }
                if (File.Exists(outputZipPath)) File.Replace(tempZip, outputZipPath, null);
                else File.Move(tempZip, outputZipPath);
            } finally {
                if (File.Exists(tempZip)) File.Delete(tempZip);
            }

            long size = new FileInfo(outputZipPath).Length;
            return new BundleResult {
                ZipPath = outputZipPath,
                FilesIncluded = count,
                ZipBytes = size,
                Message = "Support bundle saved (" + count + " files, " + (size / 1024) + " KB, usernames scrubbed): " + Path.GetFileName(outputZipPath)
            };
        }

        public static string BuildIssueMarkdown(string root, Library library, KeybindStore keybinds, string zipFileName) {
            var report = RunHealthCheck(root, library, keybinds);
            var sb = new StringBuilder();
            sb.AppendLine("### Environment");
            sb.AppendLine("- **Game Patch:** " + report.DetectedPatch);
            sb.AppendLine("- **Mods Enabled:** " + report.EnabledMods + " / " + report.TotalMods);
            sb.AppendLine("- **Health Summary:** " + report.WarningCount + " warning(s), " + report.ErrorCount + " error(s)");
            if (!string.IsNullOrEmpty(zipFileName))
                sb.AppendLine("- **Support Zip:** `" + zipFileName + "` *(drag-and-drop the zip file here)*");
            if (library != null) {
                var enabled = library.Read().Where(m => m.Enabled).Select(m => m.Name).ToList();
                if (enabled.Count > 0) {
                    sb.AppendLine();
                    sb.AppendLine("### Active Mods (" + enabled.Count + ")");
                    sb.AppendLine(string.Join(", ", enabled.Take(25).ToArray()));
                }
            }
            var issues = report.Items.Where(i => i.Severity != HealthSeverity.Ok).ToList();
            if (issues.Count > 0) {
                sb.AppendLine();
                sb.AppendLine("### Detected Warnings / Issues");
                foreach (var it in issues)
                    sb.AppendLine("- **[" + it.Severity.ToString().ToUpperInvariant() + "] " + it.Title + ":** " + it.Detail);
            }
            var recent = ActivityLog.ReadRecent(root, 12);
            if (recent.Count > 0) {
                sb.AppendLine();
                sb.AppendLine("### Recent Mod Forge Activity");
                sb.AppendLine("```");
                foreach (string line in recent) sb.AppendLine(line);
                sb.AppendLine("```");
            }
            return ScrubSensitiveText(sb.ToString());
        }

        static void AddSafeFile(List<string> list, string path) {
            try {
                if (File.Exists(path) && !AtomicIo.IsLink(path)) list.Add(Path.GetFullPath(path));
            } catch { }
        }

        static List<string> FindMatchingFiles(string root, string pattern) {
            var found = new List<string>();
            try {
                foreach (string f in Directory.EnumerateFiles(root, pattern)) AddSafeFile(found, f);
                foreach (string sub in new[] { "Performance", "Mods", "UI" }) {
                    string dir = Path.Combine(root, sub);
                    if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) continue;
                    foreach (string f in EnumerateSafeFiles(dir, 2)) {
                        if (Path.GetFileName(f).IndexOf("skipped", StringComparison.OrdinalIgnoreCase) >= 0
                            && f.EndsWith(".txt", StringComparison.OrdinalIgnoreCase))
                            AddSafeFile(found, f);
                    }
                }
            } catch { }
            return found;
        }

        static List<string> FindCrashFiles(string root) {
            var list = new List<string>();
            try {
                foreach (string f in Directory.EnumerateFiles(root, "Nioh3EngineFix-crash-*.txt")) AddSafeFile(list, f);
                string efDir = Path.Combine(root, "Performance", "EngineFix");
                if (Directory.Exists(efDir) && !AtomicIo.IsLink(efDir))
                    foreach (string f in Directory.EnumerateFiles(efDir, "Nioh3EngineFix-crash-*.txt")) AddSafeFile(list, f);
                string crashDir = Path.Combine(root, "Nioh3CrashReports");
                if (Directory.Exists(crashDir) && !AtomicIo.IsLink(crashDir))
                    foreach (string f in Directory.EnumerateFiles(crashDir, "*.txt")) AddSafeFile(list, f);
                list.Sort((a, b) => File.GetLastWriteTimeUtc(b).CompareTo(File.GetLastWriteTimeUtc(a)));
            } catch { }
            return list;
        }

        static IEnumerable<string> EnumerateSafeFiles(string dir, int maxDepth) {
            if (maxDepth < 0 || !Directory.Exists(dir) || AtomicIo.IsLink(dir)) yield break;
            foreach (string f in Directory.EnumerateFiles(dir)) yield return f;
            if (maxDepth == 0) yield break;
            foreach (string d in Directory.EnumerateDirectories(dir)) {
                if (AtomicIo.IsLink(d)) continue;
                foreach (string f in EnumerateSafeFiles(d, maxDepth - 1)) yield return f;
            }
        }

        static string RelPath(string root, string full) {
            string prefix = Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string p = Path.GetFullPath(full);
            return p.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) ? p.Substring(prefix.Length) : Path.GetFileName(p);
        }

        public sealed class EmergencyCapturePayload {
            public string LocalReportPath;
            public string JsonBody;
            public string EngineFixVersion;
            public string InstallId;
            public int SnapshotChars;
        }

        delegate bool EnumWinProc(IntPtr hwnd, IntPtr lParam);
        [DllImport("user32.dll")] static extern bool EnumWindows(EnumWinProc lpEnumFunc, IntPtr lParam);
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);
        [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hWnd);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

        public static List<string> FindFatalDialogs(int pid) {
            var res = new List<string>();
            try {
                EnumWindows(delegate(IntPtr h, IntPtr l) {
                    uint wp;
                    GetWindowThreadProcessId(h, out wp);
                    if ((int)wp != pid || !IsWindowVisible(h)) return true;
                    var cls = new StringBuilder(128);
                    var ttl = new StringBuilder(256);
                    GetClassName(h, cls, 128);
                    GetWindowText(h, ttl, 256);
                    string c = cls.ToString();
                    string t = ttl.ToString();
                    if (c == "#32770"
                        || t.IndexOf("fatal", StringComparison.OrdinalIgnoreCase) >= 0
                        || t.IndexOf("error", StringComparison.OrdinalIgnoreCase) >= 0) {
                        res.Add(c + ": " + t);
                    }
                    return true;
                }, IntPtr.Zero);
            } catch { }
            return res;
        }

        static string ReadFileBounded(string path, int maxChars) {
            if (string.IsNullOrEmpty(path) || !File.Exists(path) || AtomicIo.IsLink(path)) return "(not present)";
            try {
                string raw = File.ReadAllText(path, Encoding.UTF8);
                if (string.IsNullOrEmpty(raw)) return "(empty)";
                if (raw.Length <= maxChars) return raw;
                int headLen = Math.Min(6000, maxChars / 3);
                int tailLen = Math.Max(0, maxChars - headLen - 64);
                return raw.Substring(0, headLen)
                    + "\r\n... [trimmed " + (raw.Length - headLen - tailLen) + " chars] ...\r\n"
                    + raw.Substring(raw.Length - tailLen);
            } catch (Exception ex) {
                return "(read failed: " + ex.Message + ")";
            }
        }

        public static EmergencyCapturePayload BuildEmergencyFreezePayload(
            string root,
            Library library,
            string userNote,
            string launchState,
            string procSummary,
            List<string> timeline,
            List<string> loadedMods) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the game folder first.");

            // EngineFix writes beside its module: Performance\EngineFix\ (layout 2) or the game root (layout 1)
            string efDir = Path.Combine(root, "Performance", "EngineFix");
            Func<string, string> efFile = n => {
                string l2 = Path.Combine(efDir, n);
                return File.Exists(l2) && !AtomicIo.IsLink(l2) ? l2 : Path.Combine(root, n);
            };
            string efPath = efFile("Nioh3EngineFix.log");
            string efLog = ReadFileBounded(efPath, 75000);
            string efVer = UpdateChecker.ForgeAppVersion;
            var vm = Regex.Match(efLog, @"Nioh3EngineFix\s+(\d+\.\d+\.\d+)");
            if (vm.Success) efVer = vm.Groups[1].Value;

            string hbLog = ReadFileBounded(efFile("Nioh3EngineFix-heartbeat.txt"), 25000);
            string crashLatest = ReadFileBounded(efFile("Nioh3EngineFix-crash-latest.txt"), 18000);
            // every other mod log (2.0.28: each side mod has its own Nioh3<Mod>.log, in the root or Mods\<mod>\), newest first
            var modLogs = new List<Tuple<string, string>>();
            int modLogChars = 0;
            foreach (string f in LaunchTracker.AllLogFiles(root, false)
                         .Where(f => !f.Equals(efPath, StringComparison.OrdinalIgnoreCase) && !f.EndsWith(".skipped.txt", StringComparison.OrdinalIgnoreCase)
                                     && !Path.GetFileName(f).StartsWith("shrine-", StringComparison.OrdinalIgnoreCase))
                         .OrderByDescending(f => { try { return File.GetLastWriteTimeUtc(f); } catch { return DateTime.MinValue; } })) {
                if (modLogChars > 90000) { modLogs.Add(Tuple.Create(LaunchTracker.RelTo(root, f), "(left out: the report text is full; it is in the logs bundle)")); continue; }
                string t = ReadFileBounded(f, Path.GetFileName(f).Equals("Nioh3Engine.log", StringComparison.OrdinalIgnoreCase) ? 20000 : 12000);
                modLogChars += t.Length;
                modLogs.Add(Tuple.Create(LaunchTracker.RelTo(root, f), t));
            }

            string l2Ini = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.ini");
            string iniPath = (File.Exists(l2Ini) && !AtomicIo.IsLink(l2Ini)) ? l2Ini : Path.Combine(root, "Nioh3EngineFix.ini");
            string installId = null;
            string iniActive = "(not present)";
            if (File.Exists(iniPath) && !AtomicIo.IsLink(iniPath)) {
                try {
                    string rawIni = File.ReadAllText(iniPath, Encoding.UTF8);
                    var im = Regex.Match(rawIni, @"(?im)^\s*InstallId\s*=\s*([0-9a-f]{32})\b");
                    if (im.Success) installId = im.Groups[1].Value.ToLowerInvariant();
                    var activeLines = rawIni.Split(new[] { "\r\n", "\n" }, StringSplitOptions.None)
                        .Where(l => {
                            string t = l.Trim();
                            return t.Length > 0 && !t.StartsWith(";") && !t.StartsWith("#");
                        }).ToArray();
                    iniActive = string.Join("\r\n", activeLines);
                } catch { }
            }
            if (string.IsNullOrEmpty(installId)) installId = Guid.NewGuid().ToString("N").ToLowerInvariant();

            string exeVer = "unknown";
            try {
                string exe = Path.Combine(root, "Nioh3.exe");
                if (File.Exists(exe)) exeVer = FileVersionInfo.GetVersionInfo(exe).FileVersion ?? "unknown";
            } catch { }

            string nowIso = DateTime.Now.ToString("yyyy-MM-ddTHH:mm:ss", CultureInfo.InvariantCulture);
            var sb = new StringBuilder();
            sb.AppendLine("Nioh 3 Emergency Freeze / Slow-Load Report (Mod Forge)");
            sb.AppendLine("======================================================");
            sb.AppendLine("time:      " + nowIso + " (local)");
            sb.AppendLine("launch:    " + (launchState ?? "unknown"));
            sb.AppendLine("process:   " + (procSummary ?? "unknown"));
            sb.AppendLine("Nioh3.exe: " + exeVer);
            sb.AppendLine("OS:        " + Environment.OSVersion + " (" + Environment.ProcessorCount + " logical CPUs)");
            sb.AppendLine();
            sb.AppendLine("-- process timeline --");
            if (timeline != null) foreach (string t in timeline) sb.AppendLine("  " + t);
            sb.AppendLine();
            sb.AppendLine("-- installed mods --");
            if (library != null) {
                foreach (var m in library.Read())
                    sb.AppendLine("  [" + (m.Enabled ? "ON " : "OFF") + "] " + m.Name + " (" + m.Bytes + " B)");
            }
            if (loadedMods != null && loadedMods.Count > 0) {
                sb.AppendLine();
                sb.AppendLine("-- loaded game-dir / proxy modules --");
                foreach (string lm in loadedMods) sb.AppendLine("  " + lm);
            }
            sb.AppendLine();
            sb.AppendLine("-- Nioh3EngineFix-heartbeat.txt --");
            sb.AppendLine(hbLog);
            sb.AppendLine();
            sb.AppendLine("-- " + LaunchTracker.RelTo(root, efPath) + " --");
            sb.AppendLine(efLog);
            sb.AppendLine();
            foreach (var ml in modLogs) {
                sb.AppendLine("-- " + ml.Item1 + " --");
                sb.AppendLine(ml.Item2);
                sb.AppendLine();
            }
            sb.AppendLine("-- Nioh3EngineFix-crash-latest.txt --");
            sb.AppendLine(crashLatest);
            sb.AppendLine();
            sb.AppendLine("-- Nioh3EngineFix.ini (active keys) --");
            sb.AppendLine(iniActive);

            string snapshot = ScrubSensitiveText(sb.ToString());
            if (snapshot.Length > 214000)
                snapshot = snapshot.Substring(0, 213900) + "\r\n...(trimmed to fit 220 KB)";

            string stamp = DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture);
            string localPath = Path.Combine(root, "Nioh3-Emergency-Report-" + stamp + ".txt");
            AtomicIo.WriteBytesAtomic(root, localPath, new UTF8Encoding(false).GetBytes(snapshot), "Emergency report path is a link.");

            string note = ScrubSensitiveText(string.IsNullOrWhiteSpace(userNote) ? "Emergency boot/freeze capture (30s)" : userNote.Trim());
            if (note.Length > 900) note = note.Substring(0, 900);

            var payloadDict = new Dictionary<string, object> {
                { "kind", "player" },
                { "id", installId },
                { "ver", efVer },
                { "via", "keyboard" },
                { "t", nowIso },
                { "player_text", note },
                { "snapshot", snapshot },
                { "event_count", 0 },
                { "events", new object[0] },
                { "input_count", 0 },
                { "input", new object[0] }
            };
            var ser = new JavaScriptSerializer { MaxJsonLength = 512 * 1024 };
            string json = ser.Serialize(payloadDict);
            if (Encoding.UTF8.GetByteCount(json) > 250 * 1024) {
                snapshot = snapshot.Substring(0, Math.Min(snapshot.Length, 160000)) + "\r\n...(trimmed to fit 256 KB)";
                payloadDict["snapshot"] = snapshot;
                json = ser.Serialize(payloadDict);
            }
            return new EmergencyCapturePayload {
                LocalReportPath = localPath,
                JsonBody = json,
                EngineFixVersion = efVer,
                InstallId = installId,
                SnapshotChars = snapshot.Length
            };
        }

        public static bool SubmitEmergencyFreezeReport(string jsonBody, out string serverReply) {
            serverReply = "";
            try {
                ForgeNet.EnsureTls();
                var req = (HttpWebRequest)WebRequest.Create("https://nioh3-mod-feedback.vercel.app/api/report");
                req.Method = "POST";
                req.ContentType = "application/json; charset=utf-8";
                req.Timeout = 25000;
                req.ReadWriteTimeout = 25000;
                byte[] bytes = new UTF8Encoding(false).GetBytes(jsonBody);
                req.ContentLength = bytes.Length;
                using (var s = req.GetRequestStream()) s.Write(bytes, 0, bytes.Length);
                using (var resp = (HttpWebResponse)req.GetResponse())
                using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) {
                    serverReply = sr.ReadToEnd();
                    return (int)resp.StatusCode >= 200 && (int)resp.StatusCode < 300;
                }
            } catch (WebException wex) {
                try {
                    if (wex.Response != null) {
                        using (var sr = new StreamReader(wex.Response.GetResponseStream(), Encoding.UTF8))
                            serverReply = sr.ReadToEnd();
                    }
                } catch { }
                if (string.IsNullOrEmpty(serverReply)) serverReply = wex.Response != null ? wex.Message : "couldn't reach the report site: " + ForgeNet.Describe(wex).Reason;
                return false;
            } catch (Exception ex) {
                serverReply = "couldn't reach the report site: " + ForgeNet.Describe(ex).Reason;
                return false;
            }
        }
    }
}
