using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Shrine {
    public enum ModCompatKind {
        Ok,
        BuiltBeforeGamePatch,
        OutdatedKnownBroken
    }

    public sealed class ModCompatIssue {
        public string ModName;
        public ModCompatKind Kind;
        public string Badge;
        public string ShortReason;
        public string Detail;
        public uint ModTimestamp;
    }

    public sealed class CompatReport {
        public uint GameTimestamp;
        public bool IsDlc2OrNewer;
        public Dictionary<string, ModCompatIssue> PerMod = new Dictionary<string, ModCompatIssue>(StringComparer.OrdinalIgnoreCase);
        public List<ModCompatIssue> EnabledOutdated = new List<ModCompatIssue>();
        public List<ModCompatIssue> EnabledPrePatch = new List<ModCompatIssue>();
        public string PrimaryLoader;
        public List<string> AllUalLoaders = new List<string>();
        public List<string> DuplicateLoaders = new List<string>();

        public ModCompatIssue ForMod(string modName) {
            if (string.IsNullOrEmpty(modName)) return null;
            ModCompatIssue issue;
            return PerMod.TryGetValue(modName, out issue) ? issue : null;
        }
    }

    // Automatic DLC2+ mod compatibility & duplicate Ultimate ASI Loader detector (Windows).
    // Zero external dependencies; fail-soft and read-only during inspection.
    public static class ModCompat {
        public const uint Dlc2Timestamp = GameBuilds.Dlc2Timestamp; // first DLC2-era layout; 3.00.02 and newer stamps are above it
        const uint MinValidPeTimestamp = 0x58000000u; // ~2016-10; filters 0 / dummy / reproducible stub timestamps
        const long MaxScriptBytes = 1024L * 1024L;

        static readonly string[] LoaderCandidates = new[] { "dinput8.dll", "winmm.dll", "version.dll" };

        // First-party Engine Fix suite standalone stems (already updated for DLC2 / version-aware).
        static readonly HashSet<string> FirstPartyStems = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Nioh3Engine",
            "Nioh3EngineFix",
            "Nioh3BossRematch",
            "Nioh3Training",
            "Nioh3CamKiProbe",
            "Nioh3StyleMeter",
            "Nioh3FrameMeter",
            "Nioh3DpsMeter",
            "Nioh3ColorFilters",
            "Nioh3SoulCores",
            "Nioh3Weather",
            "Nioh3ExtraWeapons",
            "Nioh3ArtsProficiency",
            "Nioh3PlayerLog",
            "Nioh3Jumpscare",
            "Nioh3BossRush"
        };

        // Verified patch-proof AOB mods audited clean on DLC2 (zero hardcoded RVA/struct offsets).
        static readonly HashSet<string> VerifiedPatchProofStems = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "cancel",
            "cancelmod",
            "cancel_mod",
            "nioh3-cancel-mod"
        };

        // Graphics overlays / upscalers do not patch Nioh3.exe game structs.
        static readonly HashSet<string> OverlayStems = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "dxgi",
            "d3d12",
            "d3d11",
            "d3d9",
            "reshade",
            "reshade64",
            "optiscaler",
            "specialk",
            "specialk64"
        };

        // Pre-DLC2 Nioh3SkillMod Lua signatures (Character grew +0x10 in DLC2: 0xB588 -> 0xB598; 0xB440 -> 0xB450).
        static readonly Regex SkillMod318OldOffset = new Regex(@"\b0xB440\b", RegexOptions.IgnoreCase);
        static readonly Regex SkillMod318NewOffset = new Regex(@"\b0xB450\b", RegexOptions.IgnoreCase);
        static readonly Regex SkillMod1OldOffsets = new Regex(@"\b(?:0xA0B28|0x11720|0x10F08|0x45BA228)\b", RegexOptions.IgnoreCase);

        public static bool TryReadPeTimestamp(string path, out uint timeDateStamp) {
            timeDateStamp = 0;
            try {
                if (string.IsNullOrEmpty(path) || !File.Exists(path) || AtomicIo.IsLink(path)) return false;
                using (var fs = File.OpenRead(path))
                using (var br = new BinaryReader(fs)) {
                    if (fs.Length < 0x44) return false;
                    if (br.ReadUInt16() != 0x5A4D) return false; // MZ
                    fs.Seek(0x3C, SeekOrigin.Begin);
                    int peOffset = br.ReadInt32();
                    if (peOffset < 0 || peOffset + 12 > fs.Length) return false;
                    fs.Seek(peOffset, SeekOrigin.Begin);
                    if (br.ReadUInt32() != 0x00004550) return false; // PE\0\0
                    fs.Seek(peOffset + 8, SeekOrigin.Begin);
                    timeDateStamp = br.ReadUInt32();
                    return true;
                }
            } catch {
                return false;
            }
        }

        public static string FormatUtcDate(uint unixTimestamp) {
            try {
                var epoch = new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc);
                return epoch.AddSeconds(unixTimestamp).ToString("yyyy-MM-dd", CultureInfo.InvariantCulture);
            } catch {
                return string.Format(CultureInfo.InvariantCulture, "0x{0:X8}", unixTimestamp);
            }
        }

        static string ResolveModBinaryPath(string root, Mod mod) {
            if (string.IsNullOrEmpty(root) || mod == null || string.IsNullOrEmpty(mod.Name)) return null;
            string rel = mod.Name.Replace('/', Path.DirectorySeparatorChar);
            string active = Path.Combine(root, rel);
            if (File.Exists(active) && !AtomicIo.IsLink(active)) return active;
            string parked = active + Library.Parked;
            if (File.Exists(parked) && !AtomicIo.IsLink(parked)) return parked;
            return null;
        }

        static string ReadSmallText(string path) {
            try {
                if (string.IsNullOrEmpty(path) || !File.Exists(path) || AtomicIo.IsLink(path)) return null;
                var fi = new FileInfo(path);
                if (fi.Length <= 0 || fi.Length > MaxScriptBytes) return null;
                return File.ReadAllText(path, Encoding.UTF8);
            } catch {
                return null;
            }
        }

        static ModCompatIssue InspectSkillMod(string root, Mod mod, uint gameStamp) {
            var reasons = new List<string>();

            // Check default-ON 318.enable.lua (writes 16 bytes to Character+0xB440 every 20ms on v1.9 P2.02)
            string lua318 = Path.Combine(root, "Nioh3SkillMod", "scripts", "items", "318.enable.lua");
            string text318 = ReadSmallText(lua318);
            if (!string.IsNullOrEmpty(text318) && SkillMod318OldOffset.IsMatch(text318) && !SkillMod318NewOffset.IsMatch(text318))
                reasons.Add("scripts/items/318.enable.lua writes pre-DLC2 offset +0xB440 (corrupts live Character memory on DLC2)");

            // Check 1.enable.lua for stale pre-DLC2 Character/slab offsets
            string lua1 = Path.Combine(root, "Nioh3SkillMod", "scripts", "items", "1.enable.lua");
            string text1 = ReadSmallText(lua1);
            if (!string.IsNullOrEmpty(text1) && SkillMod1OldOffsets.IsMatch(text1))
                reasons.Add("scripts/items/1.enable.lua uses pre-DLC2 memory offsets");

            // Check binary PE timestamp (v1.9 P2.02 binary also has hardcoded 0x45BA228 in n3animcave)
            string binPath = ResolveModBinaryPath(root, mod);
            uint modStamp = 0;
            bool hasStamp = TryReadPeTimestamp(binPath, out modStamp);
            if (hasStamp && modStamp >= MinValidPeTimestamp && modStamp < Dlc2Timestamp)
                reasons.Add("binary built " + FormatUtcDate(modStamp) + " (before DLC2)");

            if (reasons.Count == 0) return null;

            return new ModCompatIssue {
                ModName = mod.Name,
                Kind = ModCompatKind.OutdatedKnownBroken,
                Badge = "Outdated for DLC2",
                ShortReason = "Pre-DLC2 Skill Mod — crashes / corrupts memory on DLC2",
                Detail = "Nioh3SkillMod is built for an older Nioh 3 patch (" + string.Join("; ", reasons.ToArray())
                    + "). On DLC2 (v3.00.01), pre-DLC2 offsets write into live game memory and cause crashes or infinite loads. Disable it until a DLC2 update is released.",
                ModTimestamp = modStamp
            };
        }

        public static List<string> ScanUalLoaders(string root) {
            var uals = new List<string>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return uals;
            var present = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try {
                foreach (string f in Directory.EnumerateFiles(root)) {
                    if (AtomicIo.IsLink(f)) continue;
                    string name = Path.GetFileName(f);
                    if (!present.ContainsKey(name)) present[name] = f;
                }
            } catch {
                return uals;
            }
            foreach (string cand in LoaderCandidates) {
                string full;
                if (!present.TryGetValue(cand, out full)) continue;
                try {
                    var fi = new FileInfo(full);
                    if (fi.Length <= 0 || fi.Length > Library.MaxBytes) continue;
                    if (Library.IsUltimateLoader(File.ReadAllBytes(full)))
                        uals.Add(Path.GetFileName(full));
                } catch { }
            }
            return uals;
        }

        public static CompatReport InspectAll(string root, IList<Mod> mods) {
            var report = new CompatReport();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return report;

            // 1. Game patch timestamp
            uint gameStamp;
            if (TryReadPeTimestamp(Path.Combine(root, "Nioh3.exe"), out gameStamp)) {
                report.GameTimestamp = gameStamp;
                report.IsDlc2OrNewer = GameBuilds.IsDlc2Era(gameStamp);
            }

            // 2. Duplicate Ultimate ASI Loaders (Tier 3 — applies on any patch!)
            var uals = ScanUalLoaders(root);
            report.AllUalLoaders.AddRange(uals);
            if (uals.Count >= 2) {
                string primary = uals.FirstOrDefault(u => u.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)) ?? uals[0];
                report.PrimaryLoader = primary;
                foreach (string u in uals) {
                    if (!u.Equals(primary, StringComparison.OrdinalIgnoreCase))
                        report.DuplicateLoaders.Add(u);
                }
            }

            // 3. Per-mod DLC2+ compatibility checks (Tier 1 & Tier 2)
            if (!report.IsDlc2OrNewer || mods == null) return report;

            foreach (var mod in mods) {
                if (mod == null || string.IsNullOrEmpty(mod.Name)) continue;
                if (mod.IsOverlay || mod.IsModule || mod.IsSkin) continue;

                string fileName = Path.GetFileName(mod.Name.Replace('/', Path.DirectorySeparatorChar));
                string stem = Path.GetFileNameWithoutExtension(fileName);
                if (string.IsNullOrEmpty(stem)) continue;

                // Tier 1: Known DLC2-broken mod check (zero false positives)
                if (stem.Equals("Nioh3SkillMod", StringComparison.OrdinalIgnoreCase)) {
                    var skillIssue = InspectSkillMod(root, mod, report.GameTimestamp);
                    if (skillIssue != null) {
                        report.PerMod[mod.Name] = skillIssue;
                        if (mod.Enabled && !mod.Conflict) report.EnabledOutdated.Add(skillIssue);
                    }
                    continue;
                }

                // Skip verified first-party suite, verified patch-proof AOB mods, and graphics overlays
                if (FirstPartyStems.Contains(stem) || VerifiedPatchProofStems.Contains(stem) || OverlayStems.Contains(stem))
                    continue;

                // Tier 2: Generic pre-DLC2 binary build timestamp warning
                string binPath = ResolveModBinaryPath(root, mod);
                uint modStamp;
                if (TryReadPeTimestamp(binPath, out modStamp)
                    && modStamp >= MinValidPeTimestamp
                    && modStamp < report.GameTimestamp) {
                    string builtDate = FormatUtcDate(modStamp);
                    var warn = new ModCompatIssue {
                        ModName = mod.Name,
                        Kind = ModCompatKind.BuiltBeforeGamePatch,
                        Badge = "Pre-DLC2 build",
                        ShortReason = "Built " + builtDate + " (before Nioh 3's current DLC2 patch)",
                        Detail = mod.Name + " was compiled on " + builtDate + ", before Nioh 3's current DLC2 patch ("
                            + FormatUtcDate(report.GameTimestamp) + "). If you hit freezes, crashes, or infinite loads, toggle it Off to test.",
                        ModTimestamp = modStamp
                    };
                    report.PerMod[mod.Name] = warn;
                    if (mod.Enabled && !mod.Conflict) report.EnabledPrePatch.Add(warn);
                }
            }

            return report;
        }

        // Tier 3 1-click fix: safely park redundant secondary Ultimate ASI Loader DLLs as *.shrine-off
        // while keeping the primary loader (dinput8.dll if present) active. Never deletes or overwrites files.
        public static List<string> FixDuplicateLoaders(string root, out string primaryKept) {
            primaryKept = null;
            var parked = new List<string>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return parked;

            var uals = ScanUalLoaders(root);
            if (uals.Count < 2) return parked;

            primaryKept = uals.FirstOrDefault(u => u.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)) ?? uals[0];
            foreach (string extra in uals) {
                if (extra.Equals(primaryKept, StringComparison.OrdinalIgnoreCase)) continue;
                string src = Path.Combine(root, extra);
                if (!File.Exists(src) || AtomicIo.IsLink(src)) continue;
                string dst = src + Library.Parked;
                if (File.Exists(dst)) {
                    int n = 2;
                    while (File.Exists(dst + "." + n)) n++;
                    dst = dst + "." + n;
                }
                File.Move(src, dst);
                parked.Add(extra);
                ActivityLog.Record(root, "CLEAN_DUP_LOADER", extra + " -> " + Path.GetFileName(dst) + " (kept " + primaryKept + ")");
            }
            return parked;
        }
    }
}
