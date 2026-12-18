// OutfitWardrobe.cs - "Outfits" tab in the in-game mod menu (human 2026-12-18 "Outfits tab in mod menu is goal").
//
// Mod Forge bakes outfit mods into the game's own armor (RdbSkins). To wear one without hunting for that armor, the in-game
// menu (EngineFix menu/outfits.h) switches the armor slot's look with the game's own appearance-change state (transmog).
// For that it needs, per enabled outfit, the 16-bit item ids of armor whose look the outfit replaced and their slot keys.
// This file writes them to <game>\shrine-outfits.tsv on every skin sync (and at Mod Forge start when missing/stale):
//
//   # comment lines
//   outfit<TAB>slug<TAB>display name<TAB>sex (F / M / FM)<TAB>replaces text<TAB>id:slot,id:slot,...   (hex, u16 id : u16 key)
//
// Data path (all from the game's LFM tables, read only):
//   item table /2E/D4E1DB3B... row = item; word 84 high 16 bits = item id (the value the appearance state stores, e.g. the
//   game's own save fix 23EAF54 swaps 0xFE59 -> 0xCCBB), word 24 = slot key (head 0DF9, body 2B2F, arms 07B7, waist 403B,
//   legs 09A9: the keys the game's slot mapper 3034FC turns into appearance-state index 0x20 + n), words 47 / 48 = male /
//   female equip-model row (/E0/72A5...), whose word 15 = the body-mask-table key that ArmorIndex.Replaced() reports.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    public static class OutfitWardrobe {
        public const string FileName = "shrine-outfits.tsv";
        public const string ItemsPath = "/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79";
        public const string EquipPath = "/E0/72A5FB67CB4D60CAFD266FC5224E99529627E6231480350D507A65C21A6062";
        public const int ColSlot = 24, ColMale = 47, ColFemale = 48, ColId = 84, EquipColKey = 15;
        static readonly uint[] ArmorSlots = { 0x0DF9, 0x2B2F, 0x07B7, 0x403B, 0x09A9 };  // head, body, arms, waist, legs

        public sealed class Pick { public ushort Id; public ushort Slot; public bool Female; public bool Male; }

        public sealed class Outfit {
            public string Slug, Name, Replaces;
            public bool Female, Male;
            public List<Pick> Picks = new List<Pick>();
        }

        // One game table: u32 ? , u32 rows, then rows of fixed stride (u32 words).
        public static uint[][] Table(byte[] b) {
            if (b == null || b.Length < 8) return null;
            int n = BitConverter.ToInt32(b, 4);
            if (n <= 0 || (b.Length - 8) % n != 0) return null;
            int st = (b.Length - 8) / n, w = st / 4;
            if (w <= 0) return null;
            var rows = new uint[n][];
            for (int i = 0; i < n; i++) {
                rows[i] = new uint[w];
                Buffer.BlockCopy(b, 8 + st * i, rows[i], 0, w * 4);
            }
            return rows;
        }

        // key (body-mask-table key) -> armor items whose male / female look uses it.
        public sealed class ItemIndex {
            public readonly Dictionary<uint, List<KeyValuePair<int, bool>>> ByKey = new Dictionary<uint, List<KeyValuePair<int, bool>>>();
            public uint[][] Items;
            public uint[][] Equip;
        }

        public static ItemIndex BuildIndex(uint[][] items, uint[][] equip) {
            if (items == null || equip == null) return null;
            if (items.Length == 0 || items[0].Length <= ColId || equip.Length == 0 || equip[0].Length <= EquipColKey) return null;
            var ek = new Dictionary<uint, uint>();
            foreach (var r in equip) if (!ek.ContainsKey(r[0])) ek[r[0]] = r[EquipColKey];
            var ix = new ItemIndex { Items = items, Equip = equip };
            for (int k = 0; k < items.Length; k++) {
                var r = items[k];
                if (Array.IndexOf(ArmorSlots, r[ColSlot]) < 0) continue;
                if ((r[ColId] >> 16) == 0) continue;
                foreach (var col in new[] { ColMale, ColFemale }) {
                    uint key;
                    if (!ek.TryGetValue(r[col], out key) || key == 0) continue;
                    List<KeyValuePair<int, bool>> l;
                    if (!ix.ByKey.TryGetValue(key, out l)) ix.ByKey[key] = l = new List<KeyValuePair<int, bool>>();
                    l.Add(new KeyValuePair<int, bool>(k, col == ColFemale));
                }
            }
            return ix;
        }

        public static ItemIndex LoadIndex(string root) {
            string adir = Path.Combine(root, "archive");
            if (!Directory.Exists(adir)) return null;
            // skip our own layer 31 (body masks only) - the item tables come from the game's layers
            return BuildIndex(Table(Lfm.Read(adir, ItemsPath, BodyPartMasks.Layer)), Table(Lfm.Read(adir, EquipPath, BodyPartMasks.Layer)));
        }

        // The items to wear for an outfit that replaced these keys: per armor slot one item, preferring the item whose
        // replaced looks cover the most (male and female), then the lowest table row (stable across runs).
        public static Outfit Plan(ItemIndex ix, string slug, string name, IEnumerable<uint> replacedKeys, string replaces) {
            var o = new Outfit { Slug = slug, Name = name, Replaces = replaces ?? "" };
            if (ix == null) return o;
            var keys = new HashSet<uint>(replacedKeys ?? new uint[0]);
            // item row -> (female look replaced, male look replaced)
            var cover = new Dictionary<int, bool[]>();
            foreach (uint key in keys) {
                List<KeyValuePair<int, bool>> l;
                if (!ix.ByKey.TryGetValue(key, out l)) continue;
                foreach (var kv in l) {
                    bool[] c;
                    if (!cover.TryGetValue(kv.Key, out c)) cover[kv.Key] = c = new bool[2];
                    c[kv.Value ? 0 : 1] = true;
                }
            }
            foreach (var g in cover.GroupBy(kv => ix.Items[kv.Key][ColSlot]).OrderBy(g => Array.IndexOf(ArmorSlots, g.Key))) {
                var best = g.OrderByDescending(kv => (kv.Value[0] ? 1 : 0) + (kv.Value[1] ? 1 : 0)).ThenBy(kv => kv.Key).First();
                var r = ix.Items[best.Key];
                o.Picks.Add(new Pick { Id = (ushort)(r[ColId] >> 16), Slot = (ushort)r[ColSlot], Female = best.Value[0], Male = best.Value[1] });
                o.Female |= best.Value[0];
                o.Male |= best.Value[1];
            }
            return o;
        }

        static string Clean(string s) {
            if (string.IsNullOrEmpty(s)) return "";
            var sb = new StringBuilder(s.Length);
            foreach (char c in s) sb.Append(c == '\t' || c == '\r' || c == '\n' ? ' ' : c);
            return sb.ToString().Trim();
        }

        public static string Format(IEnumerable<Outfit> outfits) {
            var sb = new StringBuilder();
            sb.Append("# Mod Forge outfits for the in-game Outfits tab (generated; EngineFix menu/outfits.h reads it)\n");
            sb.Append("# outfit\tslug\tname\tsex\treplaces\titem-id:slot-key (hex)\n");
            foreach (var o in outfits) {
                if (o.Picks.Count == 0) continue;
                string sex = (o.Female ? "F" : "") + (o.Male ? "M" : "");
                sb.Append("outfit\t").Append(Clean(o.Slug)).Append('\t').Append(Clean(o.Name)).Append('\t').Append(sex).Append('\t')
                  .Append(Clean(o.Replaces)).Append('\t')
                  .Append(string.Join(",", o.Picks.Select(p => p.Id.ToString("x4", CultureInfo.InvariantCulture) + ":" + p.Slot.ToString("x4", CultureInfo.InvariantCulture)).ToArray()))
                  .Append('\n');
            }
            return sb.ToString();
        }

        // Writes (or removes, when nothing is wearable) <game>\shrine-outfits.tsv. Never throws.
        public static int Write(string root, IEnumerable<SkinRecord> skins, bool forceVanilla) {
            try {
                string path = Path.Combine(root, FileName);
                var list = new List<Outfit>();
                if (!forceVanilla) {
                    var on = (skins ?? new SkinRecord[0]).Where(s => s.Enabled).ToList();
                    if (on.Count > 0) {
                        var ix = LoadIndex(root);
                        foreach (var sk in RdbSkins.BakeOrder(on)) {
                            var keys = ArmorIndex.Replaced(sk.AssetHashes).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                            var o = Plan(ix, sk.Slug, sk.DisplayName, keys, ArmorIndex.Summary(sk.AssetHashes));
                            if (o.Picks.Count > 0) list.Add(o);
                        }
                    }
                }
                if (list.Count == 0) {
                    if (File.Exists(path) && !AtomicIo.IsLink(path)) File.Delete(path);
                    return 0;
                }
                if (AtomicIo.IsLink(path)) return 0;
                AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(Format(list)), null);
                return list.Count;
            } catch {
                return -1;
            }
        }

        public static List<Outfit> Parse(string text) {
            var res = new List<Outfit>();
            foreach (var raw in (text ?? "").Split('\n')) {
                var line = raw.TrimEnd('\r');
                if (line.Length == 0 || line[0] == '#') continue;
                var q = line.Split('\t');
                if (q.Length < 6 || q[0] != "outfit") continue;
                var o = new Outfit { Slug = q[1], Name = q[2], Female = q[3].Contains("F"), Male = q[3].Contains("M"), Replaces = q[4] };
                foreach (var it in q[5].Split(',')) {
                    var p = it.Split(':');
                    ushort id, slot;
                    if (p.Length == 2 && ushort.TryParse(p[0], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out id)
                        && ushort.TryParse(p[1], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out slot))
                        o.Picks.Add(new Pick { Id = id, Slot = slot });
                }
                res.Add(o);
            }
            return res;
        }
    }
}
