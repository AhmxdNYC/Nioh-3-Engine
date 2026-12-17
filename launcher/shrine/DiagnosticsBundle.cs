using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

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

    public static class DiagnosticsBundle {
        public const uint Dlc2Timestamp = 0x6B1FC343;
        public const uint V202Timestamp = 0x6AA7C106;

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
                if (ts == Dlc2Timestamp) {
                    report.DetectedPatch = "DLC2 (v3.00.01)";
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Ok, Title = "Game patch: DLC2 (v3.00.01)",
                        Detail = string.Format(CultureInfo.InvariantCulture, "Nioh3.exe TimeDateStamp 0x{0:X8}, SizeOfImage 0x{1:X}", ts, imgSize)
                    });
                } else if (ts == V202Timestamp) {
                    report.DetectedPatch = "v2.02";
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Ok, Title = "Game patch: v2.02",
                        Detail = string.Format(CultureInfo.InvariantCulture, "Nioh3.exe TimeDateStamp 0x{0:X8}, SizeOfImage 0x{1:X}", ts, imgSize)
                    });
                } else {
                    report.DetectedPatch = string.Format(CultureInfo.InvariantCulture, "Custom / Newer (0x{0:X8})", ts);
                    report.Items.Add(new HealthCheckItem {
                        Severity = HealthSeverity.Warn, Title = "Unrecognized Nioh3.exe build",
                        Detail = string.Format(CultureInfo.InvariantCulture, "TimeDateStamp 0x{0:X8} (expected v2.02 0x6AA7C106 or DLC2 0x6B1FC343).", ts)
                    });
                }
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
    }
}
