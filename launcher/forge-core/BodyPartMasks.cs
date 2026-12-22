using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Shrine {
    // Native support for outfit mods' "*-BodyPartMask.ini" (hide/show body mesh rows under an outfit), no plugins needed.
    //
    // Where the game keeps it: the LFM table /6A/01BF238E... (archive_03): "00 22 04 20", u32 count, then count rows of
    // 5 x u32 {key, flags, hideMask, ?, ?}. hideMask bit N hides body mesh row N (0/2 hands, 1/3 forearms, 4 neck, 5 chest,
    // 6 back waist, 10-13 arms, 14-19 feet/ankles/calves, 20-27 hips/thighs/knees). The row index is the "Indices" value
    // of the ini (hex), or since BodyPartMask v1.1 the row's key ("Keys", hex u32, survives renumbering). Equipment pieces reach their row through the equip-model table (archive_03 /E0/72A5..., col 15).
    //
    // How it is applied: the game's LFM manager mounts archive\lfm_order_NN.bin + archive_NN.bin + load_inf_NN.bin for
    // NN = 0..31 and searches the highest layer first, so a one-entry layer 31 holding the patched table overrides the
    // shipped one without touching any game file. Turning every mask off deletes the three layer files (vanilla again).
    //
    // Row numbering changed with DLC 2 (2026-12-16: 1634 -> 1769 rows). Masks written before that use the old numbering;
    // rows are translated through their key (the k-th row with a given key in the old table -> the k-th in the live one).
    public static class BodyPartMasks {
        public const string TablePath = "/6A/01BF238E807A0C896CAC414549C6300DE85F5C01AFB9D4EF2D7F07EEC975FC";
        public const int Layer = 31;
        public const string StateFileName = "shrine-bodymask.json";
        public const string EraLegacy = "legacy";
        public const string EraCurrent = "current";
        public static readonly DateTime LegacyCutoverUtc = new DateTime(2026, 12, 16, 0, 0, 0, DateTimeKind.Utc);
        const int RowBytes = 20;
        const int MaskWord = 2;

        public sealed class MaskRule {
            public List<int> Indices = new List<int>();
            public List<uint> Keys = new List<uint>();   // BodyPartMask v1.1 "Keys": the row key itself, same in every game version
            public uint Hide;
            public uint Show;
        }

        public sealed class SkinMasks {
            public string Name;
            public string Slug;         // skin folder (BodyPlan: the in-game Body page finds skin.json by it)
            public string Era;          // EraLegacy / EraCurrent (fallback only)
            public List<MaskRule> Rules = new List<MaskRule>();
            public HashSet<uint> ReplacedKeys = new HashSet<uint>();   // row keys whose model the outfit replaces (ArmorIndex)
            public uint OverrideHide;   // player's Body sub-tab (BodyRegions): forced on / off on every row this outfit masks
            public uint OverrideShow;
            public bool HasOverrides { get { return (OverrideHide | OverrideShow) != 0; } }
            public bool HasInput { get { return Rules.Count > 0 || HasOverrides; } }
        }

        public sealed class SyncResult {
            public int RowsChanged;
            public bool LayerActive;
            public List<string> Notes = new List<string>();
        }

        static readonly Regex SectionRx = new Regex(@"^\s*\[(.*)\]\s*$");

        public static List<MaskRule> ParseIni(string text) {
            var rules = new List<MaskRule>();
            MaskRule cur = null;
            bool any = false;
            Action flush = () => { if (cur != null && any && (cur.Indices.Count > 0 || cur.Keys.Count > 0) && (cur.Hide | cur.Show) != 0) rules.Add(cur); };
            foreach (string raw in (text ?? "").Replace("\r", "").Split('\n')) {
                string line = raw.Trim();
                if (line.Length == 0 || line[0] == ';' || line[0] == '#' || line[0] == ':') continue;
                if (SectionRx.IsMatch(line)) { flush(); cur = new MaskRule(); any = false; continue; }
                int eq = line.IndexOf('=');
                if (eq <= 0) continue;
                string key = line.Substring(0, eq).Trim();
                string val = line.Substring(eq + 1);
                int cmt = val.IndexOfAny(new[] { ';', '#' });
                if (cmt >= 0) val = val.Substring(0, cmt);
                if (cur == null) { cur = new MaskRule(); any = false; }
                if (key.Equals("Indices", StringComparison.OrdinalIgnoreCase) || key.Equals("Index", StringComparison.OrdinalIgnoreCase)) {
                    foreach (string t in Tokens(val)) {
                        string h = t.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? t.Substring(2) : t;
                        int v;
                        if (int.TryParse(h, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out v) && v >= 0 && v < 0x100000
                            && !cur.Indices.Contains(v)) cur.Indices.Add(v);
                    }
                    any = true;
                } else if (key.Equals("Keys", StringComparison.OrdinalIgnoreCase) || key.Equals("Key", StringComparison.OrdinalIgnoreCase)) {
                    foreach (string t in Tokens(val)) {
                        string h = t.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? t.Substring(2) : t;
                        uint v;
                        if (h.Length <= 8 && uint.TryParse(h, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out v) && v != 0
                            && !cur.Keys.Contains(v)) cur.Keys.Add(v);
                    }
                    any = true;
                } else if (key.Equals("HideRows", StringComparison.OrdinalIgnoreCase)) {
                    cur.Hide |= RowBits(val); any = true;
                } else if (key.Equals("ShowRows", StringComparison.OrdinalIgnoreCase)) {
                    cur.Show |= RowBits(val); any = true;
                }
            }
            flush();
            return rules;
        }

        // The BodyPartMask runtime plugin's own files (v1.1: BodyPartMask.dll, its BodyPartMask.ini settings and the
        // Your-Mod-BodyPartMask.ini example, whose Keys=A1855FA1 would hide the whole body under one cuirass). Mod Forge
        // applies outfit masks itself and the plugin never sees shrine-skins, so these are not imported or installed.
        public static bool IsPluginFile(string path) {
            string fn = Path.GetFileName(path ?? "");
            return fn.Equals("BodyPartMask.dll", StringComparison.OrdinalIgnoreCase) || fn.Equals("BodyPartMask.ini", StringComparison.OrdinalIgnoreCase)
                || fn.Equals("Your-Mod-BodyPartMask.ini", StringComparison.OrdinalIgnoreCase);
        }

        static readonly HashSet<string> PluginDropExtras = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { ".png", ".jpg", ".jpeg", ".webp", ".txt", ".md", ".pdf", ".url" };

        // A drop that is just the plugin (its files plus pictures/readmes), not an outfit that happens to bundle it.
        public static bool LooksLikePluginDrop(string path) {
            string owned = null;
            try {
                if (string.IsNullOrWhiteSpace(path)) return false;
                path = Path.GetFullPath(path);
                if (AtomicIo.IsLink(path)) return false;
                var names = new List<string>();
                if (File.Exists(path)) {
                    if (path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) {
                        using (var zip = ZipFile.OpenRead(path)) names.AddRange(zip.Entries.Where(e => e.Name.Length > 0).Select(e => e.Name));
                    } else if (RdbSkins.IsSupportedArchive(path)) {
                        owned = Path.Combine(Path.GetTempPath(), "shrine-bpm-" + Guid.NewGuid().ToString("N"));
                        RdbSkins.ExtractArchiveSafe(path, owned);
                        names.AddRange(Directory.EnumerateFiles(owned, "*", SearchOption.AllDirectories).Select(Path.GetFileName));
                    } else names.Add(Path.GetFileName(path));
                } else if (Directory.Exists(path)) {
                    names.AddRange(Directory.EnumerateFiles(path, "*", SearchOption.AllDirectories).Select(Path.GetFileName));
                } else return false;
                return names.Any(n => n.Equals("BodyPartMask.dll", StringComparison.OrdinalIgnoreCase))
                    && names.All(n => IsPluginFile(n) || PluginDropExtras.Contains(Path.GetExtension(n)));
            } catch {
                return false;
            } finally {
                if (owned != null) try { Directory.Delete(owned, true); } catch { }
            }
        }

        public const string PluginNotNeeded = "BodyPartMask plugin: not needed. Mod Forge applies every outfit's *-BodyPartMask.ini itself "
            + "(Indices, Keys, HideRows, ShowRows) when you turn the outfit On. Nothing was installed.";

        static IEnumerable<string> Tokens(string val) {
            return val.Split(new[] { ',', ' ', '\t', '|' }, StringSplitOptions.RemoveEmptyEntries).Select(t => t.Trim()).Where(t => t.Length > 0);
        }

        static uint RowBits(string val) {
            uint bits = 0;
            foreach (string t in Tokens(val)) {
                int r;
                if (int.TryParse(t, NumberStyles.Integer, CultureInfo.InvariantCulture, out r) && r >= 0 && r < 32) bits |= 1u << r;
            }
            return bits;
        }

        // Which row numbering a mask file uses, from the time it was written (zip/rar entry time, kept on import).
        public static string EraFromTime(DateTime utc) {
            if (utc.Year < 2000) return EraLegacy;
            return utc.ToUniversalTime() < LegacyCutoverUtc ? EraLegacy : EraCurrent;
        }

        // ---- table helpers -------------------------------------------------------------------------------------------
        public static bool IsMaskTable(byte[] t) {
            if (t == null || t.Length < 8 || t[0] != 0x00 || t[1] != 0x22 || t[2] != 0x04 || t[3] != 0x20) return false;
            long n = BitConverter.ToUInt32(t, 4);
            return n > 0 && 8 + n * RowBytes == t.Length;
        }

        public static int RowCount(byte[] t) { return (int)BitConverter.ToUInt32(t, 4); }
        public static uint RowKey(byte[] t, int row) { return BitConverter.ToUInt32(t, 8 + row * RowBytes); }
        public static uint RowMask(byte[] t, int row) { return BitConverter.ToUInt32(t, 8 + row * RowBytes + 4 * MaskWord); }
        static void SetRowMask(byte[] t, int row, uint mask) {
            byte[] b = BitConverter.GetBytes(mask);
            Buffer.BlockCopy(b, 0, t, 8 + row * RowBytes + 4 * MaskWord, 4);
        }

        static uint[] legacyKeys;
        public static uint[] LegacyKeys() {
            if (legacyKeys == null) {
                byte[] b = Convert.FromBase64String(LegacyKeysB64);
                var k = new uint[b.Length / 4];
                for (int i = 0; i < k.Length; i++) k[i] = BitConverter.ToUInt32(b, i * 4);
                legacyKeys = k;
            }
            return legacyKeys;
        }

        // Row in the live table for an ini index; -1 if it does not exist.
        public static int ResolveRow(byte[] live, int index, string era) {
            int n = RowCount(live);
            if (era != EraLegacy) return index < n ? index : -1;
            uint[] old = LegacyKeys();
            if (index >= old.Length) return index < n ? index : -1;   // past the old table: can only be live numbering
            uint key = old[index];
            int occ = 0;
            for (int i = 0; i < index; i++) if (old[i] == key) occ++;
            for (int i = 0; i < n; i++) {
                if (RowKey(live, i) != key) continue;
                if (occ == 0) return i;
                occ--;
            }
            return -1;
        }

        // Row for one ini index. When we know which armor models the outfit replaces (ArmorIndex), the index must land on
        // one of those rows: live numbering first, then the pre-DLC2 numbering, else the single replaced row if there is
        // exactly one. Only when none of that decides does the mask-file date pick the numbering.
        public static int PickRow(byte[] table, int idx, SkinMasks sk, List<string> notes) {
            int n = RowCount(table);
            int cur = idx < n ? idx : -1;
            int old = ResolveRow(table, idx, EraLegacy);
            string hex = "0x" + idx.ToString("X", CultureInfo.InvariantCulture);
            if (sk.ReplacedKeys != null && sk.ReplacedKeys.Count > 0) {
                var replacedRows = new List<int>();
                for (int i = 0; i < n; i++) if (sk.ReplacedKeys.Contains(RowKey(table, i))) replacedRows.Add(i);
                Func<int, string> label = r => "row 0x" + r.ToString("X", CultureInfo.InvariantCulture) + " (" + ArmorIndex.Label(RowKey(table, r)) + ")";
                if (cur >= 0 && replacedRows.Contains(cur)) {
                    if (notes != null) notes.Add(sk.Name + ": mask " + hex + " -> " + label(cur));
                    return cur;
                }
                if (old >= 0 && replacedRows.Contains(old)) {
                    if (notes != null) notes.Add(sk.Name + ": mask " + hex + " (pre-DLC2 numbering) -> " + label(old));
                    return old;
                }
                if (replacedRows.Count == 1) {
                    if (notes != null) notes.Add(sk.Name + ": mask " + hex + " is not an armor this outfit replaces; retargeted -> " + label(replacedRows[0]));
                    return replacedRows[0];
                }
                if (notes != null) notes.Add(sk.Name + ": mask " + hex + " matches none of the " + replacedRows.Count + " replaced armor rows; using the file date");
            }
            return sk.Era == EraLegacy ? old : cur;
        }

        // Applies every rule in order (later skins win on the same row). Returns the number of rows that differ from base.
        // A skin's Body overrides go on right after its own rules, on the rows those rules hit (or, for an outfit without a
        // mask file, the armor rows it replaces), so with every region on Auto the result is exactly the mod's own mask.
        public static int Apply(byte[] table, IEnumerable<SkinMasks> skins, List<string> notes) { return Apply(table, skins, notes, null); }

        // One outfit's own rules on one row, composed into a single op: final = (mask | Hide) & ~Show (Hide, Show disjoint).
        public sealed class RowOp { public int Row; public uint Hide, Show; }

        // trace (optional): per outfit (SkinMasks.Name -> ops in row order) the rows its overrides go on and what its own
        // rules do there; the in-game Body page replays this on the table in memory (BodyPlan, menu/outfitbody.h).
        public static int Apply(byte[] table, IEnumerable<SkinMasks> skins, List<string> notes, Dictionary<SkinMasks, List<RowOp>> trace) {
            var baseMask = new Dictionary<int, uint>();
            int n = RowCount(table);
            foreach (var sk in skins) {
                var touched = new List<int>();
                var ops = new Dictionary<int, RowOp>();
                Action<int> touch = row => { if (!touched.Contains(row)) touched.Add(row); };
                Action<int, uint, uint> op = (row, h, s) => {
                    RowOp o;
                    if (!ops.TryGetValue(row, out o)) ops[row] = o = new RowOp { Row = row };
                    o.Hide = (o.Hide | h) & ~s;
                    o.Show = (o.Show & ~h) | s;
                };
                foreach (var r in sk.Rules) {
                    foreach (int idx in r.Indices) {
                        int row = PickRow(table, idx, sk, notes);
                        if (row < 0) {
                            if (notes != null) notes.Add(sk.Name + ": body mask index 0x" + idx.ToString("X", CultureInfo.InvariantCulture) + " is not in this game version");
                            continue;
                        }
                        uint m = RowMask(table, row);
                        if (!baseMask.ContainsKey(row)) baseMask[row] = m;
                        SetRowMask(table, row, (m | r.Hide) & ~r.Show);
                        touch(row);
                        op(row, r.Hide, r.Show);
                    }
                    // "Keys" name the row directly (no numbering guesswork); a key on several rows sets all of them
                    foreach (uint key in r.Keys) {
                        bool hit = false;
                        for (int row = 0; row < n; row++) {
                            if (RowKey(table, row) != key) continue;
                            hit = true;
                            uint m = RowMask(table, row);
                            if (!baseMask.ContainsKey(row)) baseMask[row] = m;
                            SetRowMask(table, row, (m | r.Hide) & ~r.Show);
                            touch(row);
                            op(row, r.Hide, r.Show);
                        }
                        if (!hit && notes != null) notes.Add(sk.Name + ": body mask key 0x" + key.ToString("X8", CultureInfo.InvariantCulture) + " is not in this game version");
                    }
                }
                if (touched.Count == 0 && sk.ReplacedKeys != null && (sk.HasOverrides || trace != null))
                    for (int row = 0; row < n; row++) if (sk.ReplacedKeys.Contains(RowKey(table, row))) touched.Add(row);
                if (trace != null) trace[sk] = touched.Select(row => { RowOp o; return ops.TryGetValue(row, out o) ? o : new RowOp { Row = row }; }).ToList();
                if (!sk.HasOverrides) continue;
                if (touched.Count == 0) {
                    if (notes != null) notes.Add(sk.Name + ": body part overrides skipped (no mask rows and no known armor it replaces)");
                    continue;
                }
                foreach (int row in touched) {
                    uint m = RowMask(table, row);
                    if (!baseMask.ContainsKey(row)) baseMask[row] = m;
                    SetRowMask(table, row, BodyRegions.Merge(m, sk.OverrideHide, sk.OverrideShow));
                }
                if (notes != null) notes.Add(sk.Name + ": body parts " + BodyRegions.Describe(sk.OverrideHide, sk.OverrideShow) + " on " + touched.Count + " row(s)");
            }
            return baseMask.Count(kv => RowMask(table, kv.Key) != kv.Value);
        }

        // ---- sync with the game folder -------------------------------------------------------------------------------
        static string ArchiveDir(string root) { return EngineLayout.At(root, "archive"); }
        static string LayerFile(string root, string stem) {
            return Path.Combine(ArchiveDir(root), stem + "_" + Layer.ToString("00", CultureInfo.InvariantCulture) + ".bin");
        }

        public static SkinMasks LoadSkinMasks(string skinDir, SkinRecord rec) {
            var sm = new SkinMasks { Name = rec.DisplayName, Slug = rec.Slug, Era = string.IsNullOrEmpty(rec.MaskEra) ? EraLegacy : rec.MaskEra,
                OverrideHide = rec.BodyHide, OverrideShow = rec.BodyShow };
            foreach (var hit in ArmorIndex.Replaced(rec.AssetHashes)) if (hit.ModelHit) sm.ReplacedKeys.Add(hit.Key);
            foreach (string mn in rec.BodyPartMasks) {
                string p = Path.Combine(skinDir, "masks", mn);
                if (!File.Exists(p) || AtomicIo.IsLink(p)) continue;
                try { sm.Rules.AddRange(ParseIni(File.ReadAllText(p, Encoding.UTF8))); } catch { }
            }
            foreach (string p in RdbSkins.ActiveOptionMasks(skinDir, rec)) {
                try { sm.Rules.AddRange(ParseIni(File.ReadAllText(p, Encoding.UTF8))); } catch { }
            }
            return sm;
        }

        // What the outfit mod's own mask does (union of its rules' HideRows / ShowRows) for the Body sub-tab, and whether
        // there are rows for Body overrides to go on (mask rows, or else the armor rows it replaces).
        public static void ModBits(string root, SkinRecord rec, out uint hide, out uint show, out bool hasRows) {
            hide = show = 0;
            hasRows = false;
            if (rec == null || string.IsNullOrEmpty(root)) return;
            var sm = LoadSkinMasks(EngineLayout.At(root, RdbSkins.SkinsFolder, rec.Slug), rec);
            foreach (var r in sm.Rules) { hide |= r.Hide; show |= r.Show; }
            show &= ~hide;
            hasRows = sm.Rules.Count > 0 || sm.ReplacedKeys.Count > 0;
        }

        public static SyncResult Sync(string root, IList<SkinMasks> enabled) {
            var res = new SyncResult();
            string adir = ArchiveDir(root);
            if (!Directory.Exists(adir) || AtomicIo.IsLink(adir)) {
                if (enabled.Any(s => s.HasInput)) res.Notes.Add("archive folder not found: body masks skipped");
                return res;
            }
            var st = LoadState(root);
            bool ours = LayerIsOurs(root, st);
            var wanted = enabled.Where(s => s.HasInput).ToList();
            if (wanted.Count == 0) {
                if (ours) RemoveLayer(root);
                return res;
            }
            if (!ours) {
                res.Notes.Add("archive\\lfm_order_" + Layer + ".bin belongs to something else: body masks skipped");
                return res;
            }
            byte[] table = Lfm.Read(adir, TablePath, Layer);
            if (!IsMaskTable(table)) {
                res.Notes.Add("body mask table not found in this game version: body masks skipped");
                RemoveLayer(root);
                return res;
            }
            string baseSha = Sha(table);
            res.RowsChanged = Apply(table, wanted, res.Notes);
            if (res.RowsChanged == 0) {
                RemoveLayer(root);
                return res;
            }
            byte[] arc, order, inf;
            Lfm.BuildLayer(TablePath, table, out arc, out order, out inf);
            // archive + load_inf first, then the file list the n3engine loader checks at game start, lfm_order last: the game
            // only mounts a layer whose lfm_order exists. Unchanged files are not rewritten so their times stay put.
            WriteIfChanged(root, LayerFile(root, "archive"), arc);
            WriteIfChanged(root, LayerFile(root, "load_inf"), inf);
            foreach (string stem in Stems) DeleteIfOurs(LayerFile(root, stem) + ".stale");
            AtomicIo.WriteBytesAtomic(root, Path.Combine(adir, FingerprintFileName), Encoding.ASCII.GetBytes(Fingerprint(adir)), FingerprintFileName + " is a link.");
            WriteIfChanged(root, LayerFile(root, "lfm_order"), order);
            SaveState(root, new Dictionary<string, object> {
                { "schema", 1 }, { "layer", Layer }, { "baseSha256", baseSha }, { "rows", res.RowsChanged },
                { "archiveSha256", Sha(arc) }, { "orderSha256", Sha(order) }, { "infSha256", Sha(inf) }
            });
            res.LayerActive = true;
            return res;
        }

        public const string FingerprintFileName = "shrine-bodymask.fp";
        static readonly string[] Stems = { "lfm_order", "load_inf", "archive" };
        static readonly Regex LayerFileRx = new Regex(@"^(archive|lfm_order|load_inf)_(\d\d)\.bin$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

        // "name size filetime" for every game layer file below ours plus our archive/load_inf (read by n3engine loader.cpp
        // check_body_mask_layer: any change = a game patch since the bake, so it pauses the layer before the game mounts it).
        public static string Fingerprint(string adir) {
            var sb = new StringBuilder();
            foreach (string f in ForgePath.Files(adir, "*.bin").OrderBy(x => x, StringComparer.OrdinalIgnoreCase)) {
                string n = Path.GetFileName(f).ToLowerInvariant();
                Match m = LayerFileRx.Match(n);
                if (!m.Success) continue;
                int nn = int.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture);
                if (nn > Layer || (nn == Layer && m.Groups[1].Value == "lfm_order")) continue;
                var fi = new FileInfo(f);
                sb.Append(n).Append(' ').Append(fi.Length.ToString(CultureInfo.InvariantCulture)).Append(' ')
                  .Append(fi.LastWriteTimeUtc.ToFileTimeUtc().ToString(CultureInfo.InvariantCulture)).Append('\n');
            }
            return sb.ToString();
        }

        static void WriteIfChanged(string root, string path, byte[] data) {
            if (File.Exists(path) && !AtomicIo.IsLink(path) && new FileInfo(path).Length == data.Length && File.ReadAllBytes(path).SequenceEqual(data)) return;
            AtomicIo.WriteBytesAtomic(root, path, data, Path.GetFileName(path) + " is a link.");
        }

        static void DeleteIfOurs(string path) {
            if (File.Exists(path) && !AtomicIo.IsLink(path)) File.Delete(path);
        }

        // Re-bakes when the layer was paused by the loader or a game patch changed the shipped table (Mod Forge start).
        public static bool NeedsRefresh(string root) {
            try {
                string adir = ArchiveDir(root);
                if (!Directory.Exists(adir)) return false;
                bool anyOurs = Stems.Any(stem => File.Exists(LayerFile(root, stem)) || File.Exists(LayerFile(root, stem) + ".stale"));
                if (!anyOurs) return false;
                var st = LoadState(root);
                if (!LayerIsOurs(root, st)) return false;
                if (!File.Exists(LayerFile(root, "lfm_order")) || st == null) return true;   // paused, interrupted or state lost
                object b;
                if (!st.TryGetValue("baseSha256", out b)) return true;
                byte[] table = Lfm.Read(adir, TablePath, Layer);
                if (!IsMaskTable(table)) return true;   // table moved/vanished: drop the layer
                if (!string.Equals(Convert.ToString(b, CultureInfo.InvariantCulture), Sha(table), StringComparison.OrdinalIgnoreCase)) return true;
                string fp = Path.Combine(adir, FingerprintFileName);
                return !File.Exists(fp) || File.ReadAllText(fp, Encoding.ASCII) != Fingerprint(adir);
            } catch { return false; }
        }

        // The shipped table under our layer (null when the archives can't be read): BodyPlan replays the bake on it.
        public static byte[] BaseTable(string root) {
            try {
                string adir = ArchiveDir(root);
                if (!Directory.Exists(adir) || AtomicIo.IsLink(adir)) return null;
                byte[] t = Lfm.Read(adir, TablePath, Layer);
                return IsMaskTable(t) ? t : null;
            } catch { return null; }
        }

        public static bool LayerPresent(string root) { return File.Exists(LayerFile(root, "lfm_order")); }

        // Ours = matches what we last wrote (state hashes) or has exactly the shape BuildLayer makes (so an interrupted write,
        // a lost state file or a loader-paused *.stale copy never strands the slot). Anything else in slot 31 is left alone.
        static bool LayerIsOurs(string root, Dictionary<string, object> st) {
            byte[] canonOrder, a0, i0;
            Lfm.BuildLayer(TablePath, new byte[0], out a0, out canonOrder, out i0);
            foreach (string stem in Stems) {
                foreach (string p in new[] { LayerFile(root, stem), LayerFile(root, stem) + ".stale" }) {
                    if (!File.Exists(p)) continue;
                    if (AtomicIo.IsLink(p)) return false;
                    long len = new FileInfo(p).Length;
                    if (len > 64L << 20) return false;
                    byte[] b = File.ReadAllBytes(p);
                    object v;
                    string key = stem == "lfm_order" ? "orderSha256" : stem == "archive" ? "archiveSha256" : "infSha256";
                    if (st != null && st.TryGetValue(key, out v) && string.Equals(Convert.ToString(v, CultureInfo.InvariantCulture), Sha(b), StringComparison.OrdinalIgnoreCase))
                        continue;
                    bool shape = stem == "lfm_order" ? b.SequenceEqual(canonOrder) : stem == "archive" ? LooksLikeOurArchive(b) : LooksLikeOurLoadInf(b);
                    if (!shape) return false;
                }
            }
            return true;
        }

        static bool LooksLikeOurArchive(byte[] a) {
            if (a.Length < 0x1000 + 8 || Encoding.ASCII.GetString(a, 0, 4) != "LFMB" || BitConverter.ToUInt32(a, 8) != 1) return false;
            ulong n = BitConverter.ToUInt64(a, 0x30);
            return BitConverter.ToUInt64(a, 0x10) == (ulong)a.Length && BitConverter.ToUInt64(a, 0x20) == 0x1000 && n <= (ulong)(a.Length - 0x1000)
                && a[0x1000] == 0x00 && a[0x1001] == 0x22 && a[0x1002] == 0x04 && a[0x1003] == 0x20;
        }

        static bool LooksLikeOurLoadInf(byte[] b) {
            return b.Length == 16 && BitConverter.ToUInt32(b, 0) == 1 && BitConverter.ToUInt32(b, 4) == 0 && BitConverter.ToUInt32(b, 12) == 0;
        }

        // Every file of our layer, for the uninstaller; a layer 31 that is not ours is left out.
        internal static List<string> OwnFiles(string root) {
            var files = new List<string>();
            string dir = ArchiveDir(root);
            if (!Directory.Exists(dir) || AtomicIo.IsLink(dir)) return files;
            if (LayerIsOurs(root, LoadState(root)))
                foreach (string stem in Stems) { files.Add(LayerFile(root, stem)); files.Add(LayerFile(root, stem) + ".stale"); }
            files.Add(Path.Combine(dir, FingerprintFileName));
            files.Add(Path.Combine(dir, StateFileName));
            return files.Where(File.Exists).ToList();
        }

        static void RemoveLayer(string root) {
            foreach (string stem in Stems) {   // lfm_order first: the game ignores a layer without it
                DeleteIfOurs(LayerFile(root, stem));
                DeleteIfOurs(LayerFile(root, stem) + ".stale");
            }
            DeleteIfOurs(Path.Combine(ArchiveDir(root), FingerprintFileName));
            DeleteIfOurs(Path.Combine(ArchiveDir(root), StateFileName));
        }

        static Dictionary<string, object> LoadState(string root) {
            string sp = Path.Combine(ArchiveDir(root), StateFileName);
            try {
                if (!File.Exists(sp) || AtomicIo.IsLink(sp)) return null;
                return new JavaScriptSerializer().DeserializeObject(File.ReadAllText(sp, Encoding.UTF8)) as Dictionary<string, object>;
            } catch { return null; }
        }

        static void SaveState(string root, Dictionary<string, object> st) {
            string json = new JavaScriptSerializer().Serialize(st);
            AtomicIo.WriteBytesAtomic(root, Path.Combine(ArchiveDir(root), StateFileName), new UTF8Encoding(false).GetBytes(json), StateFileName + " is a link.");
        }

        static string Sha(byte[] b) {
            using (var s = SHA256.Create()) return BitConverter.ToString(s.ComputeHash(b)).Replace("-", "");
        }

        // Pre-DLC2 (game 2.0.x) row keys of the mask table, in row order (1634 x u32 LE).
        const string LegacyKeysB64 =
            "9bvYZxyk1rnuEBh1Jptv4TaF3SXhduYxN94OOw5y+eGl9e0kUOf2MDRx3M4fpG/8OpjuZSXLgZOzvZsXsmaZHnr2vPn1I8Fj4FZUkftK0/rmfWYo" +
            "9zfCuqIpy8Y4cpU+Mp46PxkdaDkx5JO3+JDzz5gO1dhDAN7ktJW1Hnmdi+Qkj5Twd4mKjWK8Hbt9sJwkaOMvUv0YMMIDQEJZ8akylaKHXVXYZABS" +
            "h29UF/hRaDeUS0P/oXRlaH4OMSGeyaz9Z5xXSgLvuxsEqLbGOoVZw+mPrYhacsGo9muccGFgFuNVL2c6KLzAh1DzAdJ32/8jJPZXZNx/tKxRwGUu" +
            "2gPwJpNJJEpU/AjfFa/tc+3Rx72uhKxSbzeR5zDqdXySNWJTMPdBNBI9jDXpTCejW27jDX9aymwlUrG7+Cw1595ucKmQqEfP9vz0NKq5Gf+REjjc" +
            "OYwe1xPhXPijizKbOUeXYg9Jm4rIybeG6rY8d4aqK6iljL1skZjd15LLRM0JZ7EsdwMK3Ct22ZOK6lyBp+eOJ76r2r35shDSt5I71+N4MQYOncMb" +
            "1yU/L0Lr2CgHT5tjRZg7rI8Dbok69XaV483H546/0PMhc9zUJ5ruazxmSy1CjV3Eb7oKjhHLG6fPJN52UYqnoAsFx3URLNkMzLerCtLevaGQ18IL" +
            "6QY1ajfeDjv4kPPPuUPYZHr2vPk7qaGO/FuGIz90NOIXAj3EG83PF9x/tKwfmGJrdcChIxQkPmyWiQeWcetVqjKeOj+0AwRp9xuyJ1TjyWUVlq76" +
            "DnL54c8k3naQ18ILUYqnoBI9jDX+2srapfXtJFDn9jAnW7dO0kzAWugNnOOT/6TvKyZKotYXU67s2C43l8o3Q62LE8xYfRzYRswAQ/G9CU+J5K4B" +
            "NNa3DWFo/r0MWgfKIhvjUs0M7F7jzcfnjr/Q86SArHxPcrWIxsU7o4d4IDgyailE3aBf8D08vWC/oYaKY4aU2hkdaDkU3ZM98wl1pTRx3M4fpG/8" +
            "OpjuZSXLgZP1I8Fj4FZUkftK0/rmfWYod4mKjWK8Hbt9sJwkaOMvUjg8byIjbwJQPmOBuSmWFOe6oThMpdTLecDISuOr+90Qe1Qd4WaHsA6Bey94" +
            "bK7CpRSVClj/x52FGrwc7wXvrxyW+tOBgS1nr5wh5hiHVHlGV624FkLgS0Rd1MqtSAde29kSgkDERRVu3zmU18psJwWaxWbVhfj5AqDseGyLHwya" +
            "UAQnazs3uphWKzkCQV7ML25+Iz5ZsbZrdKU11V/YyAJRdpf5PKkqJ1edqZBC0Dy+Eil8jhhQjiXT22Aj2QJzugsFx3URLNkMjWqQn3idI82TkaI2" +
            "fsQ1ZMcAriXagiTClOJG6fsV16OCO5e2fXugzQShYOD/4Gn3hgYqCoFGMyEIbPMzA6z8SorRvF0ahyCYoazgqh5Ss+uld3P+oLd8FSfdPChhamGq" +
            "6I8hvePPKtRq9ermOfhpjMAdKp/6qk4hgdAONLzIuzhD7ntLPi6FYsVTRXXAk06MR7kOn0L5F7bJHtjIxF7h30uEofLbOQUtYl/FP5zs6cEjEqrU" +
            "XZ/OVuTEjmnfBJiAZipYk9pCuAthaHgem/WcoCIbXbNcqIE1481BSB1bZsqkgCbd3g1LX2UzC3KfwC/0JubvBmBzFInnmNSbPGZLLUKNXcT9GDDC" +
            "A0BCWb7LFFfE8ibuAeTCFQcL1azClqeqyL25QUT8cNRKI4NrHIp5tiKxi03dPF5L42Nw4l+iJ3VlyTkM4QfxnucuAzad+PW+ox8IVrO9mxeyZpke" +
            "9X5H3XfkEAe6/L7FkorHpxTwkNHVonVmGLsjJc7547rsc+CN8D5z4fQJBjW1vOrJifqDxbSVtR5vugqOstK4THOFneH16mYLtp1LoHdQMDVP3jgX" +
            "EJEdrJL25tUUXLD/bk+CC9BMtR+R/5m0T1lchJJxCkNTJO/XNoXdJeF25jH3N8K6oinLxrjqpk9j3K9b+wJVDqb0XRq8tTmjZ6dCr31oHjgoWidE" +
            "11vwQ4JN+U8adJ4CxWWnDtZkoyKBVqwulTDWgEAi34wxRQkq3DYSNo8Dbok69XaVFD195b8uhvHV72F6gOFqhpaiRg9XVSukGAgQOcP5GEWTSSRK" +
            "VPwI3xWv7XPWYdIIru/a6lnh4/YVsr6NwKPHmZcXiLdCCZHDPhsDzVX2JhpZwbltXYxMwR4/MVYZfVHh2i82dlyV/5+UvmXyE8sMV3CSJJXy9+2+" +
            "Odsu0dIbHEiTzgDd1uaum9EkzyaS17O7U4qYUA0ZyMztPPZVLIoRwa7v2upZ4eP26QwM2QDoLyYEs8J5CH5VzckwOmLEblrthSE/ggeHCKw/sG7+" +
            "vrwVYxuELaGd6fbK5Mw33X0NJVQ+wAnpgdi3p3wW2DI9ybzH/nuhXFHAZS6U2BPt1/DBq1lWi9Ux5JO38pZ4THT8QXa3FPA0eMfUydDMDJNxHkMe" +
            "i82sna0SPMTpBjVqqrkZ/+3Rx72uhKxS8akylbJcFyo0wuBTtieqfXfajhIQG3yJ0c1gHpKARbOWS9gGL4zFffA+qhIT78G7IXPc1Cea7mtki4qT" +
            "arKcKiU+bygrZYG/p6M4Uq3KSukpCQJ8LzAUE8JJ7/LIcAGK4iXBaehM0wDm8FO97BdmVOq75hDw4vinQOQlyUYLOGABlwpeB74c9YP804dfS7aX" +
            "4bB/wefXkVh9xbJqg+zEAYkj5h5lcsgufFNC3IJ6VHM9BidxQy05CFuAI0RhpzXbHDMI2SJaGnAg/posJiWtw+uIrjxn1x8qOpBcWB94UxqQWmc6" +
            "LFRCAhNUBR+41uE+6eCGqYXjieZZAaZMj95IST7pnA6vy7AuS8WL9jLFThPoLK9y10crMwhS0J2kVNPaXVrmAs48+iJqNtXq9rh0JyfDGZLDxRzP" +
            "l+M4Nc3A2zF8yy/37a1DF4mnHt9wp+H7Jg9CWxUqvhtGNGOG4jZmw7ZUginsMSUmmzx56wwfjQuoGGjTjxgr8EWAi080mwcQZaWsegGor7fVxcsd" +
            "C6NuGrqtwt8rkNb/x4mxx66JdORk8dRDUwxRBIQW9m4gGfmr9DYVEioUuA7ZHgzUSgEg9Ob6+rvN+r3Yg2IeOHJ9mvijhz9jP4pCoBOoXgZJhQED" +
            "+I9VyGlyaegFbESw7GsHzaLTZyyR7uPswviIV177i5QyGaj6aPZK9xcBn7yI47LcJN2NpAvdUMHBRLEgsF8t4eFp0kt9bNWIUYrx7jZy6LCnVPzQ" +
            "Q07XmCpOmrXP0HbVANsbQJzdHn07/6DsIOeXrpHJq84tw4aWFMNJs7lFJtPqT8s9hlLOelpw6uA/WOGisDr1wkw00IozNJOn2LZvxwnBFDKlwxdv" +
            "eeEz1a++1tFeySqXz6s+t2ulGX9SpdybCA09+/cnubsoMl4mxDRhY5hSfcnOLyDGfTp0i+4ciKuKFmNzcRYmkCd+hu8WmQKwR6OnGuOlqle3w8a9" +
            "7aBpupyrvX8NjtGfqYesZ5CHb4RG78/jNQpMpGYU8Q4CF/RLDBKzrrscB3Qs/xqUyPj1W2VgGdhUe5WYhYU6AyGIPUCRvNFxsC0bZuoKOJsJfIGP" +
            "z55kWijtyoO6EJR6n/iKPBDbnlys1Hkkk9Q8QThXGWFpYb7LBWTBCNmB3W4PX4BrvmnUMC9M6FDLRcMYskWGNWit5pRXyGJViNIHwCTVCv348iZj" +
            "LtDJX93aHSVOvTFF6rYMDdG2zymHHjCJdjmsSadDUbRDRlTxF2RwV01BE1T8S2cZbS57OQkoVgHwJxkepo95fZWq9T3GtJqoYred5TbVuUtsslxI" +
            "G72wDYyfxC0omZ/1D5liEsUAw3G0Gz8y5SXknIEo59lVRgNAiyOmPDou+gGrEA4iRwrp6S4KrAbkcQxm04yIJgSXLZGgmTDOP7uyPXWYVToko6n/" +
            "lYW9HzF/mOcYf1sEzua7Y70BOCTuC92Oig7gy6t9HIJEC47dyu5ldoLtIMY7lUEMcXLkCCB9OM6RX0zuLVknthRZ6tLKwEoyudvG8urla12G6G6a" +
            "t1ln3e02CtqcQV6fDSRyv6kdTYeQHRCkRoVwAzWg7MNmqpEuAq2Ua1t1z5SRUnKRQF3GVrE/2nZNObU+NDl4W+qg2LrZu1R7Csb55abI/CKEhVj1" +
            "umL78WltT7faT2PXdkk+n11JAbwTsWEbAszd2zPWgkbP2IWDooddVdhkAFKHb1QX+FFoN5RLQ/97SwYcMbNmeyDO4jtR2Iem7dqK4x5MgyZUKSYj" +
            "AzR66HQWjggQEGnQ9w8s7a13jEyckggNzZytd2mfsLSj9qHp2dNE5ojemKv5wKzLlbqHk3y6SrAyIqsPIT0n0FJHzDruSc93H7vHulWYarcEo758" +
            "dYXSnBF/rWT4fnCBrubQ4J0BTaHOC/ILag71SD4sEa90CbSrIxQIcZT2G5Ew8PZYF/C5dc1XGtW8cpaV7Xw7AIl/Pj037okgkDzwSSCCMBhWX9MU" +
            "BWon2nZMO/oSRhbC+UXZ3q+tOT6eyLX+z9JaaWvVXaZ91Qz1s7Kv8WK9A7fTnxfXb5nynlaZtbsMARYb+xuS2ywmN0bIKDqDu7ef3fGUQtqgn5af" +
            "EYKqv617hYeUe0ikSuOoAzn+JMRqCMouBgvNaxgLfLpO6B63/fJyfG7VhpwKz2Fk8c4kgac2heCWUQGhx1umC2NeqUgh8XSsV84XqQbZa253u3+O" +
            "E7VaVvq0HXOwHH7Snzf6ktBBn/1sRKI6QGK+oHY/YZ0lSrVilizJgjImpEoZJmdnz43Hxr6oQ4fvsujxi7XrLkHZQ+1OtTLV2jfSEadEermHdExh" +
            "vVHvXWxcQyPdPldDeTgyC2A49ScWoFWHBbvRRzbFdrLSx3nvpuWVVdzCOFKLzYwX/K+gN5ipe/9/qT4cNRGfeyQsGzxVNsCm8TjD4+THKD4apcs6" +
            "ya8fADqSMyDWiw7ovYvRBHPzMWRiDq4kkxhTjy8bVswDOXIyORYVL+ggafRZA30U9fxX3Nz8GvmSZHtYgX/3GLKJnINOjJ/AiOOQ9b7AM/Jty4e3" +
            "3q2b13qndp9hpzm8Fw+aGwYqFtw3NLtG0za+g+U2bdIbFBDPyh5klDsBeLTX+lJ8vvoVmXRidvhjffK4lIeXIzCKmmAEqLbGOoVZw+mPrYhacsGo" +
            "9muccN1rX42T07/sgu47rbP44BdP++NUIxkAu1n2orcIAfd8eeMKnRXd5WT83KiBskQJ4aFfhaHSaSoMbmwtSYBs3Je2SX+UZVTTWdY253lyMMJB" +
            "WTCFXg+Y5b3+smF+L70G6cu/CSbHNGhy/RELb6wcXzQd/3JUufhNHKD4EDlWYHGYRXvtWHaFksMSiJUAoZk+GIaBNdr3Y0n6k10kwnpd594f4MP+" +
            "UOpoaezsa6bACogM9ucqCaXyfs4W1ZLuss5ttpnOMNNPNpEyPlEN829bsl0LXrWa33vRABVZdP3EY8jCNUbc4tE/t6q4P3rHbqfaJl3CVueOzPtR" +
            "Ks/+jv7sGvU0yr3x49QRt1S3JdfwsACf17DDu40YJBt8M6DbrT1FRklASIMdXmTpUzsH5gJGW6tzKG/LDyJKk/YhDbCsiW0Pm6Tpz8yujjposZF3" +
            "BTMHFTsQqhHqGv7WW/0R9/f27L7e9q/blF4QO4N5jPu0gzFmUIY0o1yvO2aSjN5iQZcyKLJ5RkhOcyEQNXPkLOvaRIza9cBMCwBmt6cCafRDFZr9" +
            "efI8+ij9kL+Z36TfNdl/pxzZQsTSQKMjwVsf5PJlxE6OaMeLJ/2jVV3aRlIM5ZoXfceuNxnBif8AwUwctiite6VDKTzWTc6mclDR40Zu7Ul8S5BG" +
            "K1bkC5w4+Cs4MtPzHzKWENWZ9m/EtHIw9b4Xm5HBGthmTnvSnCsez0s2cpS8GIa0WBJhfD8SJJn1eYT45JQAuRWfpSOxoahghb/ExrucZ8Nqp7uI" +
            "24nPqHeDqnBeg22NFOvN7AMGSq00EO8X0BLyVMOhV6/5fvqrqIlOcRlsYpG1ZT1ZnGUAdlLNYNVB6NyVcvKBAA71hD0BhOqXN2GNlOZr4VlXTvV5" +
            "80fQQdpHk16Qr/O9f8pvfrDUFOlM1xcm9HXdJQ+xZS5wV5keY+btJPXODju2gfPPf/mPNECsdMnASQS+xnAWVfOdwx51jesl32Pc1OWK7mvyYdzO" +
            "+IjuZXMZfrN7r6Na0dfiElcIP5DZbQi6miDtTpGTeoZP7TxWUF+t5G7Zqbex8Vd2cqQ8CwvlKYJO5+v1D5rQitMlL1gaCXBqvi8W/GkhHwhwMa8i" +
            "Na8mCzl6uV6wa16JzuVaXI+YP/FQSySGk2PSRFQWt9mqPvaRa/HaJm7FIFkveAXuZqjSuRGa28WpwIB4VLKJhGpzZQ0VZW4Zbj74YBkwAW2FGRyu" +
            "MAslusgxymxzI9N4SpeTlvWInKKgtRkpS6ciNeeYWjuSimNHqEs/0FM9SNx/4vqQKtQDnURgcnnvUXuFBRNXDrAEYBo9PL1g6C3GbP7uofW21qX4" +
            "oQk5Jrz9t4+nMEu9PAcCdic6laNCLhQNLWGnOv255gro7Hk4A+H4oe4TjM9T4iXDPhW58FkJOFpEPMuH1Ufv7MB6ghrbbgGExqGUsVt4S2pGq96X" +
            "YZ9dAUzS8C4Tnr02/tBQZBnFz80E+GL7ckm2kV18Sb94cMgoY6NbVjP8miYeLy5UOSOtvSRWQOv0rn+7+tWRUo3vbDJ4IgBgkxZ/yX5JEvcPVTZc" +
            "+ofJiRV8SPMAr9sgTasEplPSFj0OXuk6+ZB8aBSF+9H/t47/dj4ep/NxiAxQxWTpeBynz5eN8MO2/jm41W+DrPTgzKATUhaV9U8RNTMypB1So+0R" +
            "cRQ3Brd5BNxQB3Y31upN0G94vyv1W5fEjukIIBTN4LitWlIUMz4qrczLmwhSr3Oh6zzl/FacDHXSYDJG+rd0LDiaBxVXC1EJGxPN2DqEFs14Zqm1" +
            "l9fyqbZIPJ7VuYWS9CrPhhOcGHv9EMh4edXtSZhGNz493WkZXE6zDQ/MjwKM//ln6VLWRBGqGCswG2IfT4yrE2799AeNbj78rN+H8I7dgpDMvxV5" +
            "6zBfbQqiqGHvKX7Qa+6joZNF5ofRJ3lw8JjCZLSgPjTTEYgoEfQaETBlZAVP1q35bkf37Y24QOKsKYrWlp451BJjX6Ux1KiZ1mrbdPXbJGkAJxl3" +
            "Vk9YL9i0IVmZZwbuWhrrgp0ymUFe5X3W1dYiAXmBe1Haz0zOm4IxYzWwstX2Ypdq1Y940lf1QfwYqCaR2VoLJn9++euDSYw/Ba9VaSBVDAqiutUz" +
            "JCCfXXpI3hU7+8Kq3EURKoWlC4OJcJ7WC9ZnACZ8HqGo4efKKkex9IBv8KxBItVB4mwjwTUjZUH21UnWt4guaw6eAR/PUOaz7crihnVImrM2+35I" +
            "961j3Q92GybQKAC77qL8jTBt7yLxH9S3OAMVyo4rVILRQwJBU6nLatUOlZQvAmegsWcwymr6jQVzD/y+9XTF6Pk/WDy68jzRUzMqSNWY83FX/ryb" +
            "2WOGxVI83Sa4zpa8qiBEClMqr6g5nDK0P8NES88Qzs/VN+BmG5MslSG6Pixeq9pTZNLs6q2cnXac2WcsR8twODuwMwtPvwX9+rAOCRBy6pG7Y/Od" +
            "Vuu7EyutcprsX1cvGLGhMJGJ+JFP47phBvnBsYxDwINsK4ebLrn3ZlITvD0ysfZa3gTbFMtjU3R1pbklyxBuOVZtJ8/i4OHis7fIqqI2UpAG6A6N" +
            "wkiQTnp2r4FkIJlqfkmgv1JoB6tTcvoChAzuwvtdIv6QbYC2N+pviR5zVzgCZKmpFBejmkr0RZf5/plcauGtfAbbiETt2ktho0KswJJdKIHDZ83r" +
            "X2rQKNDWE/2OMNbMMleQEFAYNxKTHNUpmUPnwMGIOMFsekHN0n0APJMw5dBAld8lAUjEusL6qE9t7LFbg62N5C6flvCQw7Jke/ZFkpbqxPuBHVgp" +
            "Oq0ErEDUFkPcRREq4mwjwS5KhDORpg7z7DqEM0+XDvPv/GjIUlnzh5rucdSwr01dEwzYHFuhVmlxYjLy1L68sRxUO/4yFReHlXGhRt0GIJPzx/sb" +
            "ViSG2565BCi0euCwF9dqcF9s6bx1LcVF2IlPBSAfzlE24KnamTw0muHRsub3ko5vWu8YL6KEl3tNu80nsBdY5/is1jMObrK8cco8fLlfu8jPIJdR" +
            "Mn0hEXoSoF2Q03vm8y8GpjvFhPJRhmB7tOLqOvx3aYcSOUUQdZXPz70qThzT6ymlNki0ZH7dMrGUng469/qY+T+QF0ZVUfPOuK19jgBD/NoWBNhj" +
            "eWBiI8H14G9sLBccz4ih2xceICgt3/uwkDuGcNjQBL3ukeBFUe5qBZmD6VGvRMXaEqFPmlo2zuZw96lv01M0Lxvpsnsxqo4ElAYZxNyblxDyXHOZ" +
            "Vbn9WJ1OfKWzD1guFmzi7V4BYToHT5tjR4SsCqrgNsrydbUWyel1NCxGAPR0235AS08/Xq6ryR32QEhqsajliWCzOU9tjyg30ZVNbwr3S7P5Echz" +
            "xh5wGyocbd7QGS9+fySDQ4wAcivwBpdjKWiVpxiDEWjlj7kPSY220g78wWZnSiiQa0+eQ8SdBG2KwOc34w5OYakxMSwCgJdVkNXG8T/gGrda+CP1" +
            "TLwJn7DCLtfpIy0b2D6p2zO8zLulS1GDCUlORisLNrfaFYp89S2TuufxeGRL+J2chFmc4HN0GKHO8TuBQIHASKR+vQs=";
    }

    // Which armor appearance rows an outfit replaces, from its asset hashes. Data: armor_models.tsv.gz (embedded, built by
    // tools/armor/gen_armor_models.py from the game: mask-table key -> CharacterKey -> setting DB -> Displayset ->
    // .g1m model + .g1t/.g1ts textures, and the item names that use the row).
    public static class ArmorIndex {
        public sealed class Row {
            public uint Key;
            public string Name;     // e.g. IE_D_1001_F_P_EQ_CHEST
            public string Sex;      // "M" / "F" / ""
            public uint[] Models;
            public uint[] Textures;
            public string Items;    // "Heir's Shinobi Garment / Shadowstep Vest / Thief's Cuirass"
        }

        public sealed class Hit {
            public uint Key;
            public Row Row;
            public bool ModelHit;
            public int TextureHits;
        }

        static Dictionary<uint, Row> rows;
        static Dictionary<uint, List<uint>> byModel, byTexture;
        public static string LoadError;

        public static void LoadFrom(Stream gz) {
            var r = new Dictionary<uint, Row>();
            var bm = new Dictionary<uint, List<uint>>();
            var bt = new Dictionary<uint, List<uint>>();
            using (var z = new GZipStream(gz, CompressionMode.Decompress))
            using (var sr = new StreamReader(z, Encoding.UTF8)) {
                string line;
                while ((line = sr.ReadLine()) != null) {
                    if (line.Length == 0 || line[0] == '#') continue;
                    var q = line.Split('\t');
                    if (q.Length < 6) continue;
                    uint key;
                    if (!uint.TryParse(q[0], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out key)) continue;
                    var row = new Row { Key = key, Name = q[1], Sex = q[2], Models = Hexes(q[3]), Textures = Hexes(q[4]), Items = q[5] };
                    r[key] = row;
                    foreach (uint m in row.Models) Add(bm, m, key);
                    foreach (uint t in row.Textures) Add(bt, t, key);
                }
            }
            rows = r; byModel = bm; byTexture = bt;
        }

        static void EnsureLoaded() {
            if (rows != null) return;
            try {
                using (var s = typeof(ArmorIndex).Assembly.GetManifestResourceStream("Shrine.armor_models.tsv.gz")) {
                    if (s == null) { LoadError = "armor data missing"; rows = new Dictionary<uint, Row>(); byModel = new Dictionary<uint, List<uint>>(); byTexture = new Dictionary<uint, List<uint>>(); return; }
                    LoadFrom(s);
                }
            } catch (Exception ex) {
                LoadError = ex.Message;
                rows = new Dictionary<uint, Row>(); byModel = new Dictionary<uint, List<uint>>(); byTexture = new Dictionary<uint, List<uint>>();
            }
        }

        public static int Count { get { EnsureLoaded(); return rows.Count; } }

        static uint[] Hexes(string s) {
            if (string.IsNullOrEmpty(s)) return new uint[0];
            return s.Split(',').Select(x => { uint v; return uint.TryParse(x, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out v) ? v : 0u; }).Where(v => v != 0).ToArray();
        }

        static void Add(Dictionary<uint, List<uint>> d, uint asset, uint key) {
            List<uint> l;
            if (!d.TryGetValue(asset, out l)) d[asset] = l = new List<uint>();
            if (!l.Contains(key)) l.Add(key);
        }

        public static Row Get(uint key) { EnsureLoaded(); Row r; return rows.TryGetValue(key, out r) ? r : null; }

        // Looks (row keys) a file belongs to: as a model, or as a texture too (LookPlan).
        public static IEnumerable<uint> ModelLooks(uint asset) { EnsureLoaded(); List<uint> l; return byModel.TryGetValue(asset, out l) ? l.ToArray() : new uint[0]; }
        public static IEnumerable<uint> LooksOf(uint asset) {
            EnsureLoaded();
            List<uint> a, b;
            var res = new List<uint>();
            if (byModel.TryGetValue(asset, out a)) res.AddRange(a);
            if (byTexture.TryGetValue(asset, out b)) res.AddRange(b.Where(k => !res.Contains(k)));
            return res;
        }

        public static string Label(uint key) {
            var r = Get(key);
            if (r == null) return "key 0x" + key.ToString("X8", CultureInfo.InvariantCulture);
            string n = string.IsNullOrEmpty(r.Items) ? r.Name : r.Items;
            return n + (string.IsNullOrEmpty(r.Sex) ? "" : " " + r.Sex);
        }

        // Rows the outfit touches: by model (the armor itself) and by texture only (repaint).
        public static List<Hit> Replaced(IEnumerable<uint> assets) {
            EnsureLoaded();
            var hits = new Dictionary<uint, Hit>();
            foreach (uint a in assets ?? new uint[0]) {
                List<uint> ks;
                if (byModel.TryGetValue(a, out ks))
                    foreach (uint k in ks) Get(hits, k).ModelHit = true;
                if (byTexture.TryGetValue(a, out ks))
                    foreach (uint k in ks) Get(hits, k).TextureHits++;
            }
            return hits.Values.OrderBy(h => h.Row != null ? h.Row.Name : "").ToList();
        }

        static Hit Get(Dictionary<uint, Hit> hits, uint k) {
            Hit h;
            if (!hits.TryGetValue(k, out h)) hits[k] = h = new Hit { Key = k, Row = Get(k) };
            return h;
        }

        // "Heir's Shinobi Garment / Shadowstep Vest / Thief's Cuirass (F), Rogue's Gauntlets (M, F)"; models first,
        // texture-only rows only when no model is replaced. "" when nothing matches.
        public static string Summary(IEnumerable<uint> assets, int maxItems = 6) {
            var hits = Replaced(assets);
            var use = hits.Where(h => h.ModelHit).ToList();
            bool texOnly = false;
            if (use.Count == 0) { use = hits.Where(h => h.TextureHits > 0).ToList(); texOnly = use.Count > 0; }
            if (use.Count == 0) return "";
            var groups = new List<KeyValuePair<string, SortedSet<string>>>();
            foreach (var h in use) {
                string n = h.Row == null ? ("0x" + h.Key.ToString("X8", CultureInfo.InvariantCulture)) : (string.IsNullOrEmpty(h.Row.Items) ? h.Row.Name : h.Row.Items);
                var g = groups.FirstOrDefault(x => x.Key == n);
                if (g.Key == null) { g = new KeyValuePair<string, SortedSet<string>>(n, new SortedSet<string>(StringComparer.Ordinal)); groups.Add(g); }
                if (h.Row != null && !string.IsNullOrEmpty(h.Row.Sex)) g.Value.Add(h.Row.Sex);
            }
            var parts = groups.Select(g => g.Key + (g.Value.Count > 0 ? " (" + string.Join(", ", g.Value.ToArray()) + ")" : "")).ToList();
            string s = string.Join(", ", parts.Take(maxItems).ToArray()) + (parts.Count > maxItems ? " (+" + (parts.Count - maxItems) + " more)" : "");
            return (texOnly ? "Retextures: " : "Replaces: ") + s;
        }
    }

    // Minimal reader/writer for the game's LFM ("layered file manager") archives under <game>\archive.
    public static class Lfm {
        // Reads one entry by path ("/XX/<62 hex>") from the highest layer that has it, ignoring layers >= skipFromLayer.
        public static byte[] Read(string archiveDir, string path, int skipFromLayer) {
            for (int nn = Math.Min(skipFromLayer, 32) - 1; nn >= 0; nn--) {
                string op = Path.Combine(archiveDir, "lfm_order_" + nn.ToString("00", CultureInfo.InvariantCulture) + ".bin");
                string ap = Path.Combine(archiveDir, "archive_" + nn.ToString("00", CultureInfo.InvariantCulture) + ".bin");
                if (!File.Exists(op) || !File.Exists(ap)) continue;
                int idx = FindInOrder(File.ReadAllBytes(op), path);
                if (idx < 0) continue;
                return ReadEntry(ap, idx);
            }
            return null;
        }

        static int FindInOrder(byte[] o, string path) {
            if (o.Length < 0x20 || Encoding.ASCII.GetString(o, 0, 4) != "LFMO") return -1;
            int cnt = BitConverter.ToInt32(o, 8), toff = BitConverter.ToInt32(o, 0x10);
            for (int k = 0; k < cnt; k++) {
                int e = toff + 12 * k;
                if (e + 12 > o.Length) break;
                int idx = BitConverter.ToInt32(o, e + 4), so = BitConverter.ToInt32(o, e + 8);
                if (so < 0 || so >= o.Length) continue;
                int end = Array.IndexOf(o, (byte)0, so);
                if (end < 0) end = o.Length;
                if (string.Equals(Encoding.ASCII.GetString(o, so, end - so), path, StringComparison.OrdinalIgnoreCase)) return idx;
            }
            return -1;
        }

        static byte[] ReadEntry(string archivePath, int idx) {
            using (var fs = new FileStream(archivePath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                var br = new BinaryReader(fs);
                if (Encoding.ASCII.GetString(br.ReadBytes(4)) != "LFMB") return null;
                br.ReadUInt32();
                uint cnt = br.ReadUInt32();
                if (idx < 0 || idx >= cnt) return null;
                fs.Position = 0x20 + 0x20L * idx;
                long off = (long)br.ReadUInt64(), usize = (long)br.ReadUInt64(), csize = (long)br.ReadUInt64();
                uint comp = br.ReadUInt32();
                if (usize < 0 || usize > 64L * 1024 * 1024 || csize < 0 || csize > 64L * 1024 * 1024 || off + csize > fs.Length) return null;
                fs.Position = off;
                byte[] raw = br.ReadBytes((int)csize);
                return comp != 0 ? Inflate(raw, (int)usize) : (raw.Length >= usize ? raw.Take((int)usize).ToArray() : null);
            }
        }

        // Chunks: u32 (0x8000 | csize) + zlib stream (<= 16 KB out), each chunk 16-byte aligned.
        public static byte[] Inflate(byte[] a, int usize) {
            var outp = new MemoryStream(usize);
            int p = 0;
            while (outp.Length < usize && p + 4 <= a.Length) {
                uint hdr = BitConverter.ToUInt32(a, p);
                int cs = (int)(hdr & 0x7FFF);
                if (p + 4 < a.Length && a[p + 4] == 0x78 && cs > 6 && p + 4 + cs <= a.Length) {
                    using (var ds = new DeflateStream(new MemoryStream(a, p + 6, cs - 2), CompressionMode.Decompress)) ds.CopyTo(outp);
                    p += 4 + cs;
                } else {
                    int n = cs != 0 ? cs : Math.Min(0x4000, usize - (int)outp.Length);
                    if (p + 4 + n > a.Length) break;
                    outp.Write(a, p + 4, n);
                    p += 4 + n;
                }
                p = (p + 15) & ~15;
            }
            if (outp.Length != usize) throw new InvalidDataException("LFM entry inflated " + outp.Length + " of " + usize + " bytes");
            return outp.ToArray();
        }

        // One raw (uncompressed) entry, same layout as the game's own small layers (e.g. archive_20 / lfm_order_08).
        public static void BuildLayer(string path, byte[] data, out byte[] archive, out byte[] order, out byte[] loadInf) {
            int n = data.Length;
            long total = 0x1000 + ((n + 0xFFFL) & ~0xFFFL);
            archive = new byte[total];
            using (var w = new BinaryWriter(new MemoryStream(archive))) {
                w.Write(Encoding.ASCII.GetBytes("LFMB")); w.Write(0u); w.Write(1u); w.Write(0u);
                w.Write((ulong)total); w.Write(0x1000UL);
                w.Write(0x1000UL); w.Write((ulong)n); w.Write((ulong)n); w.Write(0u); w.Write(0u);
            }
            Buffer.BlockCopy(data, 0, archive, 0x1000, n);
            byte[] dirs = Encoding.ASCII.GetBytes("archive\0");
            byte[] p = Encoding.ASCII.GetBytes(path + "\0");
            int dirOff = 0x28 + 12, pathOff = dirOff + dirs.Length;
            var ms = new MemoryStream();
            using (var w = new BinaryWriter(ms)) {
                w.Write(Encoding.ASCII.GetBytes("LFMO")); w.Write(1u); w.Write(1u); w.Write(0x20u);
                w.Write(0x28u); w.Write((uint)dirOff); w.Write((uint)pathOff); w.Write(0u);
                w.Write(0u); w.Write((uint)dirOff);                 // 0x20: directory record -> "archive"
                w.Write(0u); w.Write(0u); w.Write((uint)pathOff);   // 0x28: entry 0
                w.Write(dirs); w.Write(p);
            }
            order = ms.ToArray();
            loadInf = new byte[16];
            Buffer.BlockCopy(BitConverter.GetBytes(1u), 0, loadInf, 0, 4);
            Buffer.BlockCopy(BitConverter.GetBytes((uint)n), 0, loadInf, 8, 4);
        }
    }
}
