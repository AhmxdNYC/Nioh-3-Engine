using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Where outfit mods go since 2.0.28: Mods\Outfits\overlay\. The game's own package\ and archive\ are only read. At game start
    // Nioh3Engine.asi reads overlay.txt there and lets the ASI loader hand the game these files instead of (or besides) its own
    // (list format and rules: mod/shared/overlay_list_calc.h, mod/n3engine/src/overlay.h; twin: linux/outfit_overlay.py).
    // Deleting dinput8.dll, Nioh3Engine.asi and Nioh3Engine\ therefore leaves the original game.
    public static class OutfitOverlay {
        public static readonly string ModName = ForgeNames.Outfits.Name;
        public const string ListName = "overlay.txt", StatusName = "overlay-status.txt", StateName = "outfits.json";
        public const string PackageGroup = "package", MaskGroup = "masks";
        public const int LoaderMajor = 10;      // the first Ultimate ASI Loader that also lists files which exist only in the overlay
        const long CrcMax = 64L << 20;          // bigger game files are compared by size and time only

        public static string Dir(string root) { return EngineLayout.At(root, ForgeNames.Outfits.Dir, "overlay"); }
        public static string FileOf(string root, string rel) { return ForgePath.Join(Dir(root), rel); }
        // The names Mod Forge and the loader write in this folder. Whatever else lies there is somebody else's: never deleted.
        static readonly Regex OwnName = new Regex(@"^(?:overlay\.txt|overlay-status\.txt|outfits\.json|(?:package/|new/)(?:root\.rdb|root\.rdx|0x[0-9a-f]{8}\.fdata)|archive/(?:archive|load_inf|lfm_order)_31\.bin|(?:package/|archive/|new/)?\.shrine-[^/]*\.tmp)$",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        internal static bool IsOurs(string rel) { return OwnName.IsMatch(rel.Replace('\\', '/')); }

        // ---- the list ----
        public sealed class Base { public string Rel; public long Size, Time; public string Crc = "-"; }
        public sealed class Group {
            public string Name;
            public List<Base> Bases = new List<Base>();
            public List<KeyValuePair<string, int>> Counts = new List<KeyValuePair<string, int>>();
            public List<KeyValuePair<string, long>> Files = new List<KeyValuePair<string, long>>();
        }
        static string Num(long v) { return v.ToString(CultureInfo.InvariantCulture); }

        public static string Text(IEnumerable<Group> groups) {
            var sb = new StringBuilder("N3OVERLAY\t1\n");
            foreach (var g in groups) {
                sb.Append("group\t").Append(g.Name).Append('\n');
                foreach (var b in g.Bases) sb.Append("base\t").Append(b.Rel).Append('\t').Append(Num(b.Size)).Append('\t').Append(Num(b.Time)).Append('\t').Append(b.Crc).Append('\n');
                foreach (var c in g.Counts) sb.Append("count\t").Append(c.Key).Append('\t').Append(Num(c.Value)).Append('\n');
                foreach (var f in g.Files) sb.Append("file\t").Append(f.Key).Append('\t').Append(Num(f.Value)).Append('\n');
            }
            return sb.Append("end\n").ToString();
        }
        // Null when there is no list or it is not one of ours, whole: the caller builds a new one.
        public static List<Group> Read(string root) {
            try {
                string p = FileOf(root, ListName);
                if (!File.Exists(p) || AtomicIo.IsLink(p)) return null;
                var lines = File.ReadAllText(p, Encoding.UTF8).Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries).Select(l => l.TrimEnd('\r')).ToArray();
                if (lines.Length < 2 || lines[0] != "N3OVERLAY\t1" || lines[lines.Length - 1] != "end") return null;
                var groups = new List<Group>();
                for (int i = 1; i < lines.Length - 1; i++) {
                    string[] f = lines[i].Split('\t');
                    if (f[0] == "group" && f.Length == 2) { groups.Add(new Group { Name = f[1] }); continue; }
                    if (groups.Count == 0) return null;
                    var g = groups[groups.Count - 1];
                    if (f[0] == "base" && f.Length == 5) g.Bases.Add(new Base { Rel = f[1], Size = long.Parse(f[2], CultureInfo.InvariantCulture), Time = long.Parse(f[3], CultureInfo.InvariantCulture), Crc = f[4] });
                    else if (f[0] == "count" && f.Length == 3) g.Counts.Add(new KeyValuePair<string, int>(f[1], int.Parse(f[2], CultureInfo.InvariantCulture)));
                    else if (f[0] == "file" && f.Length == 3) g.Files.Add(new KeyValuePair<string, long>(f[1], long.Parse(f[2], CultureInfo.InvariantCulture)));
                    else return null;
                }
                return groups;
            } catch { return null; }
        }

        static readonly uint[] CrcTable = MakeCrc();
        static uint[] MakeCrc() {
            var t = new uint[256];
            for (uint i = 0; i < 256; i++) {
                uint c = i;
                for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
                t[i] = c;
            }
            return t;
        }
        public static string Crc32(string path) {
            uint c = 0xFFFFFFFFu;
            var buf = new byte[1 << 20];
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                for (int n; (n = fs.Read(buf, 0, buf.Length)) > 0; )
                    for (int i = 0; i < n; i++) c = (c >> 8) ^ CrcTable[(c ^ buf[i]) & 0xFF];
            return (~c).ToString("x8", CultureInfo.InvariantCulture);
        }
        public static Base BaseOf(string root, string rel, long crcMax = CrcMax) {
            var fi = new FileInfo(EngineLayout.At(root, rel));
            return new Base { Rel = rel, Size = fi.Length, Time = fi.LastWriteTimeUtc.ToFileTimeUtc(), Crc = fi.Length <= crcMax ? Crc32(fi.FullName) : "-" };
        }
        public static int CountOf(string root, string pattern) {
            string dir = EngineLayout.At(root, ForgePath.Parent(pattern));
            return Directory.Exists(dir) ? ForgePath.Files(dir, ForgePath.Name(pattern)).Length : 0;
        }
        // Why the game would refuse a group (same rules as the loader), "" = it is good.
        public static string Stale(string root, Group g) {
            foreach (var b in g.Bases) {
                var fi = new FileInfo(EngineLayout.At(root, b.Rel));
                if (!fi.Exists) return b.Rel + " is missing";
                if (fi.Length != b.Size || (fi.LastWriteTimeUtc.ToFileTimeUtc() != b.Time && (b.Crc == "-" || Crc32(fi.FullName) != b.Crc))) return b.Rel + " changed";
            }
            foreach (var c in g.Counts) if (CountOf(root, c.Key) != c.Value) return "the number of files " + c.Key + " changed";
            foreach (var f in g.Files) {
                var fi = new FileInfo(FileOf(root, f.Key));
                if (!fi.Exists || fi.Length != f.Value) return "the overlay's " + f.Key + " is missing or damaged";
            }
            return "";
        }

        // ---- writing. Order: list away, files, list back. The list is what the game start goes by, so an interrupted write means
        // "no outfits", never half of them ----
        public static List<Group> Begin(string root) {
            var old = Read(root) ?? new List<Group>();
            string p = FileOf(root, ListName);
            if (File.Exists(p)) File.Delete(p);
            return old;
        }
        // Replaces the group of that name (null files = the group goes), drops every file of ours no group names, writes the list.
        public static void Commit(string root, List<Group> groups) {
            groups = groups.Where(g => g.Files.Count > 0).ToList();
            var keep = new HashSet<string>(groups.SelectMany(g => g.Files).Select(f => f.Key), StringComparer.OrdinalIgnoreCase);
            foreach (string sub in new[] { "package", "archive" }) {
                string d = FileOf(root, sub);
                if (!Directory.Exists(d) || AtomicIo.IsLink(d)) continue;
                foreach (string f in Directory.GetFiles(d)) {
                    string rel = sub + "\\" + Path.GetFileName(f);
                    if (!keep.Contains(rel) && IsOurs(rel)) File.Delete(f);
                }
                if (!Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d);
            }
            if (groups.Count > 0) { Write(root, ListName, new UTF8Encoding(false).GetBytes(Text(groups))); return; }
            foreach (string n in new[] { ListName, StatusName, StateName }) if (File.Exists(FileOf(root, n))) File.Delete(FileOf(root, n));
            string dir = Dir(root);
            if (Directory.Exists(dir) && !AtomicIo.IsLink(dir) && !Directory.EnumerateFileSystemEntries(dir).Any()) Directory.Delete(dir);
        }
        public static void Replace(List<Group> groups, string name, Group with) {
            groups.RemoveAll(g => g.Name == name);
            if (with != null) groups.Add(with);
        }
        public static void Write(string root, string rel, byte[] data) {
            AtomicIo.WriteBytesAtomic(root, FileOf(root, rel), data, rel + " in the outfit overlay is a link.");
        }
        public static void AddFile(string root, Group g, string rel) { g.Files.Add(new KeyValuePair<string, long>(rel, new FileInfo(FileOf(root, rel)).Length)); }

        // ---- what the last bake was ----
        public static int LookPlanOf(string root) {
            try {
                var o = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(FileOf(root, StateName), Encoding.UTF8)) as Dictionary<string, object>;
                return o != null && o.ContainsKey("lookPlan") ? Convert.ToInt32(o["lookPlan"], CultureInfo.InvariantCulture) : 0;
            } catch { return 0; }
        }
        public static void SaveState(string root, int lookPlan) {
            Write(root, StateName, new UTF8Encoding(false).GetBytes(new JavaScriptSerializer().Serialize(new Dictionary<string, object> { { "schema", 1 }, { "lookPlan", lookPlan } })));
        }

        // ---- can the game use it? ----
        static readonly string[] LoaderNames = { "dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "dsound.dll", "winhttp.dll", "wininet.dll", "d3d11.dll", "d3d12.dll", "xinput1_3.dll", "xinput1_4.dll" };
        // 0 = not an Ultimate ASI Loader, else its major version. Read from the file itself: .NET on Linux cannot read a Windows version block.
        public static int LoaderVersion(string path) {
            try {
                var fi = new FileInfo(path);
                if (!fi.Exists || fi.Length > 64L << 20) return 0;
                string key = path + "|" + fi.Length + "|" + fi.LastWriteTimeUtc.Ticks;
                lock (LoaderSeen) {
                    int known;
                    if (LoaderSeen.TryGetValue(key, out known)) return known;
                    byte[] d = File.ReadAllBytes(path);
                    int at = Find(d, new byte[] { 0xBD, 0x04, 0xEF, 0xFE });  // VS_FIXEDFILEINFO
                    known = Find(d, Encoding.ASCII.GetBytes("IsUltimateASILoader")) < 0 ? 0 : at < 0 || at + 12 > d.Length ? 1 : Math.Max(1, (int)(BitConverter.ToUInt32(d, at + 8) >> 16));
                    LoaderSeen[key] = known;
                    return known;
                }
            } catch (IOException) { return 0; } catch (UnauthorizedAccessException) { return 0; }
        }
        static readonly Dictionary<string, int> LoaderSeen = new Dictionary<string, int>();
        static int Find(byte[] d, byte[] what) {
            for (int i = Array.IndexOf(d, what[0]); i >= 0 && i + what.Length <= d.Length; i = Array.IndexOf(d, what[0], i + 1)) {
                int k = 1;
                while (k < what.Length && d[i + k] == what[k]) k++;
                if (k == what.Length) return i;
            }
            return -1;
        }

        // What the windows ask: why the outfits are not shown in the game, a failed build first; null when all is well.
        public static string NotShownReason(string root) {
            string why = RdbSkins.LastRefreshError.Length > 0 ? RdbSkins.LastRefreshError : Problem(root);
            return why.Length > 0 ? why : null;
        }

        // One plain sentence when outfits that are on will not show in the game, else "". The windows show it as it is.
        public static string Problem(string root) {
            const string no = "Outfits do not show in the game: ", again = " Close Nioh 3, then close and open Mod Forge.";
            try {
                if (string.IsNullOrEmpty(root) || VanillaLaunch.IsVanillaMode(root)) return "";
                var groups = Read(root) ?? new List<Group>();
                bool on = RdbSkins.ReadAll(root).Any(s => s.Enabled);
                if (!on && groups.Count == 0) return "";
                if (!File.Exists(EngineLayout.At(root, ForgeNames.Outfits.Dir, ForgeNames.Outfits.Stem + ".dll"))) return no + "the " + ForgeNames.Outfits.Shown + " mod is not installed. Run Setup again.";
                if (!new Library(root).ModuleOn(ModName)) return no + "the " + ForgeNames.Outfits.Shown + " mod is switched off. Turn it on on the Mods page.";
                int best = LoaderNames.Select(n => ForgePath.Join(root, n)).Where(File.Exists).Select(LoaderVersion).DefaultIfEmpty(0).Max();
                if (best == 0)
                    return no + (File.Exists(ForgePath.Join(root, "dinput8.dll")) ? "dinput8.dll in the game folder belongs to another mod. Run Setup again to put ours back." : "dinput8.dll is missing from the game folder. Run Setup again.");
                if (best < LoaderMajor) return no + "dinput8.dll is an older version (" + best + ") that cannot do it. Run Setup again to update it.";
                var pkg = groups.FirstOrDefault(g => g.Name == PackageGroup);
                if (on && pkg == null) return no + "they were not built since the last install." + again;
                string stale = pkg == null ? "" : Stale(root, pkg);
                if (stale.Length > 0) return no + OffReason(stale) + "." + again;
                string status = FileOf(root, StatusName);
                if (File.Exists(status) && File.GetLastWriteTimeUtc(status) >= File.GetLastWriteTimeUtc(FileOf(root, ListName)))
                    foreach (string l in File.ReadAllLines(status, Encoding.UTF8)) {
                        string[] f = l.Split('\t');
                        if (f.Length >= 4 && f[0] == "off") return "The last game start left " + (f[1] == MaskGroup ? "body masks" : "outfits") + " off: " + f[3] + ".";
                    }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return "";
        }
        // Stale()'s answer in the player's words.
        internal static string OffReason(string stale) {
            return stale.EndsWith(" changed", StringComparison.Ordinal) ? "the game was updated (" + stale + ")" : stale;
        }
    }
}
