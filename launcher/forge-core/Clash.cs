using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class Clash {
        public string Left;
        public string Right;
        public string Why;
    }

    public sealed class FixReport {
        public bool Held;
        public string Text;
    }

    // Native C# coexistence detector & safe reversible fixer (zero Python dependency on Windows).
    // Mirrors modcoexist.py rules + Scenario B standalone proxy dinput8.dll (e.g. Cancel Mod) detection.
    public static class ClashReport {
        const string HeldMessage = "Left the files alone. The loader settings could not be rewritten safely.";
        const string DontKey = "DontLoadFromDllMain";

        static readonly string[] ProxyNames = new[] {
            "dinput8.dll", "dxgi.dll", "d3d12.dll", "d3d11.dll", "d3d9.dll", "version.dll", "winmm.dll",
            "winhttp.dll", "wininet.dll", "dbghelp.dll", "dsound.dll", "xinput1_3.dll", "xinput1_4.dll",
            "xinput9_1_0.dll", "dinput.dll", "msacm32.dll", "msvfw32.dll"
        };
        // Every name that runs as soon as it lies beside Nioh3.exe: those, and what the ASI loader takes for the real one (dinput8Hooked.dll).
        internal static readonly HashSet<string> LoaderNames = new HashSet<string>(
            ProxyNames.Concat(ProxyNames.Select(n => Path.GetFileNameWithoutExtension(n) + "Hooked.dll")), StringComparer.OrdinalIgnoreCase);
        // Someone else's mod that changes the same thing in the game as one of ours: its file, our mod. Ours does nothing while both are on.
        static readonly string[][] SameJob = new[] { new[] { "cancel.asi", "CombatFlow" } };
        static readonly string[] AsiDirs = new[] { "", "scripts", "plugins", "update" };
        static readonly Regex RenoDxDlssNr = new Regex(@"^renodx[-_]dlss[-_]nr\.addon(?:64)?$", RegexOptions.IgnoreCase);

        sealed class ProxyInfo {
            public string FileName;
            public string Kind; // ual, optiscaler, specialk, reshade, dxvk, microsoft, unknown
        }

        static string KindDisplayName(string kind) {
            switch (kind) {
                case "ual": return "Ultimate ASI Loader";
                case "optiscaler": return "OptiScaler";
                case "specialk": return "Special K";
                case "reshade": return "ReShade";
                case "dxvk": return "DXVK/VKD3D";
                case "microsoft": return "Microsoft system DLL";
                default: return "standalone proxy DLL";
            }
        }

        static string ClassifyProxy(byte[] data) {
            if (data == null || data.Length == 0) return "unknown";
            if (Library.IsUltimateLoader(data)) return "ual";
            if (ContainsAscii(data, "OptiScaler")) return "optiscaler";
            if (ContainsAscii(data, "SpecialK") || ContainsAscii(data, "Special K")) return "specialk";
            if (ContainsAscii(data, "reshade.me") || ContainsAscii(data, "crosire") || ContainsAscii(data, "ReShade64") || ContainsUtf16Le(data, "ReShade"))
                return "reshade";
            if (ContainsAscii(data, "dxvk") || ContainsAscii(data, "vkd3d")) return "dxvk";
            if (Library.IsMicrosoftSystemDll(data)) return "microsoft";
            return "unknown";
        }

        static Dictionary<string, ProxyInfo> ScanProxies(string root) {
            var proxies = new Dictionary<string, ProxyInfo>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return proxies;
            var present = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try {
                foreach (string f in Directory.EnumerateFiles(root)) {
                    if (AtomicIo.IsLink(f)) continue;
                    string name = Path.GetFileName(f);
                    if (!present.ContainsKey(name)) present[name] = f;
                }
            } catch {
                return proxies;
            }
            foreach (string name in ProxyNames) {
                string full;
                if (!present.TryGetValue(name, out full)) continue;
                try {
                    var fi = new FileInfo(full);
                    if (fi.Length == 0 || fi.Length > Library.MaxBytes) continue;
                    proxies[name] = new ProxyInfo {
                        FileName = Path.GetFileName(full),
                        Kind = ClassifyProxy(File.ReadAllBytes(full))
                    };
                } catch { }
            }
            return proxies;
        }

        static List<string> ScanActiveAsis(string root) {
            var asis = new List<string>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return asis;
            foreach (string d in AsiDirs) {
                string dir = string.IsNullOrEmpty(d) ? root : EngineLayout.At(root, d);
                if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) continue;
                try {
                    foreach (string f in ForgePath.Files(dir, "*.asi").OrderBy(p => p, StringComparer.OrdinalIgnoreCase)) {
                        if (AtomicIo.IsLink(f)) continue;
                        string name = Path.GetFileName(f);
                        asis.Add(string.IsNullOrEmpty(d) ? name : (d + "/" + name));
                    }
                } catch { }
            }
            return asis;
        }

        public static List<Clash> Read(string root) {
            var found = new List<Clash>();
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return found;
            var proxies = ScanProxies(root);

            ProxyInfo dxgi, d3d12;
            if (proxies.TryGetValue("dxgi.dll", out dxgi) && proxies.TryGetValue("d3d12.dll", out d3d12)) {
                string why = "dxgi.dll is " + KindDisplayName(dxgi.Kind) + " and d3d12.dll is " + KindDisplayName(d3d12.Kind);
                found.Add(new Clash { Left = "dxgi.dll", Right = "d3d12.dll", Why = why });
            }

            var uals = proxies.Where(kv => kv.Value.Kind == "ual")
                .Select(kv => kv.Key.ToLowerInvariant())
                .OrderBy(k => k, StringComparer.Ordinal)
                .ToList();
            if (uals.Count >= 2) {
                string why = "Two ASI loaders: " + string.Join(", ", uals.ToArray()) + ". Every .asi can load twice.";
                found.Add(new Clash { Left = uals[0], Right = uals[1], Why = why });
            }

            // Scenario B: Standalone proxy dinput8.dll (e.g. Cancel Mod or nioh3fps) installed next to active .asi mods
            // without any Ultimate ASI Loader (dinput8.dll/winmm.dll/version.dll) to load the .asi files!
            ProxyInfo dinput;
            if (uals.Count == 0 && proxies.TryGetValue("dinput8.dll", out dinput)
                && dinput.Kind == "unknown") {
                var asis = ScanActiveAsis(root);
                if (asis.Count > 0) {
                    string hint = File.Exists(EngineLayout.At(root, "cancel.ini")) ? "Cancel Mod"
                        : File.Exists(EngineLayout.At(root, "nioh3fps.ini")) ? "nioh3fps"
                        : "a standalone proxy mod";
                    found.Add(new Clash {
                        Left = "dinput8.dll",
                        Right = asis[0],
                        Why = "dinput8.dll is " + hint + " (not Ultimate ASI Loader), so " + asis.Count
                            + " .asi mod" + (asis.Count == 1 ? "" : "s") + " cannot load. Re-run Nioh3-Setup.exe or install an ASI loader — it will auto-preserve " + hint + " as an .asi."
                    });
                }
            }

            foreach (string[] pair in SameJob) {
                string theirs = ScanActiveAsis(root).FirstOrDefault(a => Path.GetFileName(a).Equals(pair[0], StringComparison.OrdinalIgnoreCase));
                ModInfo ours = ModCatalog.ShippedFind(pair[1]);
                if (theirs == null || ours == null || !File.Exists(EngineLayout.At(root, ours.Dir, ours.Dll)) || !Library.ModuleOnIn(root, ours.Name)) continue;
                found.Add(new Clash {
                    Left = ours.DisplayName, Right = theirs,
                    Why = "Both do the same. While both are on, only " + theirs + " works and our " + ours.DisplayName + " does nothing. Turn one of them off."
                });
            }
            return found;
        }

        public static FixReport Apply(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return null;
            var proxies = ScanProxies(root);
            var uals = proxies.Where(kv => kv.Value.Kind == "ual")
                .Select(kv => kv.Key.ToLowerInvariant())
                .OrderBy(k => k, StringComparer.Ordinal)
                .ToList();

            ProxyInfo dxgiInfo, d3d12Info;
            bool reshadeDxgi = proxies.TryGetValue("dxgi.dll", out dxgiInfo) && dxgiInfo.Kind == "reshade";
            bool reshadeD3d12 = proxies.TryGetValue("d3d12.dll", out d3d12Info) && d3d12Info.Kind == "reshade";
            bool canMove = reshadeDxgi && !proxies.ContainsKey("d3d12.dll");

            var asis = ScanActiveAsis(root);
            bool hasSkill = asis.Any(a => Path.GetFileName(a).Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase));
            bool hasDlssNr = false;
            try {
                hasDlssNr = Directory.EnumerateFiles(root).Any(f => !AtomicIo.IsLink(f) && RenoDxDlssNr.IsMatch(Path.GetFileName(f)));
            } catch { }

            bool knownSetup = uals.Count == 1 && uals[0] == "dinput8.dll" && hasSkill && hasDlssNr
                && (canMove || (reshadeD3d12 && !proxies.ContainsKey("dxgi.dll")));
            if (!knownSetup) return null;

            // Inspect loader INIs (dinput8.ini and global.ini in loader dirs) with strict round-trip / duplicate checks
            var iniTargets = new List<string>();
            var iniParsed = new Dictionary<string, Dictionary<string, string>>(StringComparer.OrdinalIgnoreCase);
            bool iniError = false;

            string dinputIni = EngineLayout.At(root, "dinput8.ini");
            if (File.Exists(dinputIni)) {
                Dictionary<string, string> gs;
                if (!TryReadStrictGlobalSets(dinputIni, out gs)) iniError = true;
                else iniParsed["dinput8.ini"] = gs;
            }
            foreach (string d in AsiDirs) {
                string gPath = string.IsNullOrEmpty(d) ? EngineLayout.At(root, "global.ini") : EngineLayout.At(root, d, "global.ini");
                if (!File.Exists(gPath)) continue;
                string rel = string.IsNullOrEmpty(d) ? "global.ini" : (d + "/global.ini");
                Dictionary<string, string> gs;
                if (!TryReadStrictGlobalSets(gPath, out gs)) iniError = true;
                else iniParsed[rel] = gs;
            }
            if (iniError) return new FixReport { Held = true, Text = HeldMessage };

            // Determine which loader INIs need DontLoadFromDllMain=0
            Dictionary<string, string> dinputGs;
            string curVal = null;
            if (!iniParsed.TryGetValue("dinput8.ini", out dinputGs) || !dinputGs.TryGetValue(DontKey, out curVal) || curVal != "0")
                iniTargets.Add("dinput8.ini");
            foreach (var kv in iniParsed) {
                if (kv.Key.Equals("dinput8.ini", StringComparison.OrdinalIgnoreCase)) continue;
                string v;
                if (kv.Value.TryGetValue(DontKey, out v) && v != "0")
                    iniTargets.Add(kv.Key);
            }

            if (!canMove && iniTargets.Count == 0) return null;

            // Validate every INI rewrite in memory BEFORE touching any file on disk
            var preparedInis = new List<Tuple<string, byte[], byte[]>>();
            foreach (string rel in iniTargets) {
                string full = EngineLayout.At(root, rel.Replace('/', Path.DirectorySeparatorChar));
                if (File.Exists(full) && AtomicIo.IsLink(full))
                    return new FixReport { Held = true, Text = HeldMessage };
                byte[] oldBytes = File.Exists(full) ? File.ReadAllBytes(full) : null;
                byte[] newBytes;
                if (!TryBuildStrictIniUpdate(oldBytes, "GlobalSets", DontKey, "0", out newBytes))
                    return new FixReport { Held = true, Text = HeldMessage };
                preparedInis.Add(Tuple.Create(rel, oldBytes, newBytes));
            }

            string backupDir = EngineLayout.At(root, "shrine-coexist-backup");
            Directory.CreateDirectory(backupDir);
            string journalPath = Path.Combine(backupDir, "coexist.json");
            var journalDone = new List<Dictionary<string, object>>();
            var journal = new Dictionary<string, object> {
                { "version", 1 },
                { "game", Path.GetFullPath(root) },
                { "utc", DateTime.UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ", CultureInfo.InvariantCulture) },
                { "done", journalDone }
            };
            Action saveJournal = () => {
                string json = new JavaScriptSerializer().Serialize(journal);
                AtomicIo.WriteBytesAtomic(backupDir, journalPath, new UTF8Encoding(false).GetBytes(json), "coexist.json is a link.");
            };
            saveJournal();
            var done = new List<string>();

            if (canMove) {
                string src = EngineLayout.At(root, dxgiInfo.FileName);
                string dst = EngineLayout.At(root, "d3d12.dll");
                if (!File.Exists(src) || File.Exists(dst))
                    return new FixReport { Held = true, Text = HeldMessage };
                string srcHash = Sha256Hex(File.ReadAllBytes(src));
                File.Move(src, dst);
                journalDone.Add(new Dictionary<string, object> {
                    { "op", "rename" }, { "src", dxgiInfo.FileName }, { "dst", "d3d12.dll" },
                    { "sha256", srcHash }, { "why", "reported Skill Mod and RenoDX DLSS-NR setup" }
                });
                saveJournal();
                done.Add("Moved " + dxgiInfo.FileName + " to d3d12.dll.");
            }

            foreach (var item in preparedInis) {
                string rel = item.Item1;
                byte[] oldBytes = item.Item2;
                byte[] newBytes = item.Item3;
                string full = EngineLayout.At(root, rel.Replace('/', Path.DirectorySeparatorChar));
                if (oldBytes != null) {
                    string bPath = Path.Combine(backupDir, "coexist-before", rel.Replace('/', Path.DirectorySeparatorChar));
                    string bParent = Path.GetDirectoryName(bPath);
                    if (!string.IsNullOrEmpty(bParent)) Directory.CreateDirectory(bParent);
                    File.WriteAllBytes(bPath, oldBytes);
                }
                AtomicIo.WriteBytesAtomic(root, full, newBytes, rel + " is a link.");
                journalDone.Add(new Dictionary<string, object> {
                    { "op", "ini" }, { "file", rel },
                    { "before", oldBytes != null ? Sha256Hex(oldBytes) : null },
                    { "created", oldBytes == null },
                    { "after", Sha256Hex(newBytes) },
                    { "why", "reported Skill Mod and RenoDX DLSS-NR setup" }
                });
                saveJournal();
                done.Add("Set DontLoadFromDllMain=0 in " + rel + ".");
            }

            if (done.Count == 0) return null;
            return new FixReport { Held = false, Text = string.Join(" ", done.ToArray()) };
        }

        static string Sha256Hex(byte[] data) {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(data ?? new byte[0])).Replace("-", "").ToLowerInvariant();
        }

        static bool TryDecodeStrict(byte[] data, out byte[] bom, out Encoding encoding, out string text) {
            bom = new byte[0];
            encoding = new UTF8Encoding(false, true);
            text = "";
            if (data == null || data.Length == 0) return true;
            // Reject UTF-32 BOMs
            if (data.Length >= 4 && ((data[0] == 0xFF && data[1] == 0xFE && data[2] == 0x00 && data[3] == 0x00)
                || (data[0] == 0x00 && data[1] == 0x00 && data[2] == 0xFE && data[3] == 0xFF)))
                return false;

            int offset = 0;
            if (data.Length >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
                bom = new byte[] { 0xEF, 0xBB, 0xBF };
                encoding = new UTF8Encoding(false, true);
                offset = 3;
            } else if (data.Length >= 2 && data[0] == 0xFF && data[1] == 0xFE) {
                bom = new byte[] { 0xFF, 0xFE };
                encoding = new UnicodeEncoding(false, false, true);
                offset = 2;
            } else if (data.Length >= 2 && data[0] == 0xFE && data[1] == 0xFF) {
                bom = new byte[] { 0xFE, 0xFF };
                encoding = new UnicodeEncoding(true, false, true);
                offset = 2;
            }
            try {
                text = encoding.GetString(data, offset, data.Length - offset);
                if (text.IndexOf('\0') >= 0) return false;
                byte[] re = encoding.GetBytes(text);
                if (bom.Length + re.Length != data.Length) return false;
                for (int i = 0; i < re.Length; i++)
                    if (re[i] != data[offset + i]) return false;
                return true;
            } catch {
                return false;
            }
        }

        static bool TryReadStrictGlobalSets(string path, out Dictionary<string, string> globalSets) {
            globalSets = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try {
                if (AtomicIo.IsLink(path)) return false;
                byte[] raw = File.ReadAllBytes(path);
                byte[] bom;
                Encoding enc;
                string text;
                if (!TryDecodeStrict(raw, out bom, out enc, out text)) return false;
                string sec = "";
                bool sawGlobalSets = false;
                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    string line = rawLine.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[' && line.IndexOf(']') > 0) {
                        sec = line.Substring(1, line.IndexOf(']') - 1).Trim();
                        if (sec.Equals("GlobalSets", StringComparison.OrdinalIgnoreCase)) {
                            if (sawGlobalSets) return false; // duplicate [GlobalSets]
                            sawGlobalSets = true;
                        }
                        continue;
                    }
                    int eq = line.IndexOf('=');
                    if (eq <= 0 || !sec.Equals("GlobalSets", StringComparison.OrdinalIgnoreCase)) continue;
                    string k = line.Substring(0, eq).Trim();
                    string v = line.Substring(eq + 1);
                    int sc = v.IndexOf(';');
                    if (sc >= 0) v = v.Substring(0, sc);
                    v = v.Trim();
                    if (k.Equals(DontKey, StringComparison.OrdinalIgnoreCase) && globalSets.ContainsKey(DontKey))
                        return false; // duplicate DontLoadFromDllMain
                    globalSets[k] = v;
                }
                return true;
            } catch {
                return false;
            }
        }

        static bool TryBuildStrictIniUpdate(byte[] oldBytes, string section, string key, string value, out byte[] newBytes) {
            newBytes = null;
            byte[] bom;
            Encoding enc;
            string text;
            if (!TryDecodeStrict(oldBytes, out bom, out enc, out text)) return false;

            string nl = text.IndexOf("\r\n", StringComparison.Ordinal) >= 0 ? "\r\n" : "\n";
            var lines = SplitKeepEnds(text);
            string sec = null;
            int secAt = -1, keyAt = -1;

            for (int i = 0; i < lines.Count; i++) {
                string line = lines[i].Trim();
                if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                if (line[0] == '[' && line.IndexOf(']') > 0) {
                    sec = line.Substring(1, line.IndexOf(']') - 1).Trim();
                    if (sec.Equals(section, StringComparison.OrdinalIgnoreCase)) {
                        if (secAt >= 0) return false;
                        secAt = i;
                    }
                    continue;
                }
                if (sec != null && sec.Equals(section, StringComparison.OrdinalIgnoreCase)) {
                    int eq = line.IndexOf('=');
                    if (eq > 0 && line.Substring(0, eq).Trim().Equals(key, StringComparison.OrdinalIgnoreCase)) {
                        if (keyAt >= 0) return false;
                        keyAt = i;
                    }
                }
            }

            string newAssign = key + "=" + value;
            if (keyAt >= 0) {
                int eq = lines[keyAt].IndexOf('=');
                string prefix = lines[keyAt].Substring(0, eq + 1);
                string tail = lines[keyAt].Substring(eq + 1);
                var m = Regex.Match(tail, @"^([ \t]*)([^;\r\n]*?)([ \t]*(?:;[^\r\n]*)?[\r\n]*)$");
                if (!m.Success) return false;
                lines[keyAt] = prefix + m.Groups[1].Value + value + m.Groups[3].Value;
            } else if (secAt >= 0) {
                if (!lines[secAt].EndsWith("\n", StringComparison.Ordinal) && !lines[secAt].EndsWith("\r", StringComparison.Ordinal))
                    lines[secAt] += nl;
                lines.Insert(secAt + 1, newAssign + nl);
            } else {
                if (lines.Count > 0 && !lines[lines.Count - 1].EndsWith("\n", StringComparison.Ordinal) && !lines[lines.Count - 1].EndsWith("\r", StringComparison.Ordinal))
                    lines[lines.Count - 1] += nl;
                if (lines.Count > 0) lines.Add(nl);
                lines.Add("[" + section + "]" + nl);
                lines.Add(newAssign + nl);
            }

            string updated = string.Concat(lines.ToArray());
            byte[] encoded = enc.GetBytes(updated);
            newBytes = new byte[bom.Length + encoded.Length];
            Buffer.BlockCopy(bom, 0, newBytes, 0, bom.Length);
            Buffer.BlockCopy(encoded, 0, newBytes, bom.Length, encoded.Length);
            return true;
        }

        static List<string> SplitKeepEnds(string text) {
            var list = new List<string>();
            if (string.IsNullOrEmpty(text)) return list;
            int start = 0;
            for (int i = 0; i < text.Length; i++) {
                if (text[i] == '\r') {
                    if (i + 1 < text.Length && text[i + 1] == '\n') i++;
                    list.Add(text.Substring(start, i - start + 1));
                    start = i + 1;
                } else if (text[i] == '\n') {
                    list.Add(text.Substring(start, i - start + 1));
                    start = i + 1;
                }
            }
            if (start < text.Length) list.Add(text.Substring(start));
            return list;
        }

        static bool ContainsAscii(byte[] data, string needle) {
            if (data == null || data.Length < needle.Length) return false;
            for (int i = 0; i <= data.Length - needle.Length; i++) {
                int j = 0;
                for (; j < needle.Length; j++)
                    if (data[i + j] != (byte)needle[j]) break;
                if (j == needle.Length) return true;
            }
            return false;
        }

        static bool ContainsUtf16Le(byte[] data, string needle) {
            int len = needle.Length * 2;
            if (data == null || data.Length < len) return false;
            for (int i = 0; i <= data.Length - len; i++) {
                int j = 0;
                for (; j < needle.Length; j++)
                    if (data[i + j * 2] != (byte)needle[j] || data[i + j * 2 + 1] != 0) break;
                if (j == needle.Length) return true;
            }
            return false;
        }
    }
}
