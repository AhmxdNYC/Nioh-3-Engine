// OutfitWardrobe.cs - "Outfits" tab in the in-game mod menu (human 2026-12-18 "Outfits tab in mod menu is goal").
//
// Mod Forge bakes outfit mods into the game's own armor (RdbSkins). To wear one without hunting for that armor, the in-game
// menu (Outfits mod, mod/outfits/outfits.h) switches the armor slot's look with the game's own appearance-change state (transmog).
// For that it needs, per enabled outfit, the 16-bit item ids of armor whose look the outfit replaced and their slot keys.
// This file writes them to <game>\shrine-outfits.tsv on every skin sync (and at Mod Forge start when missing/stale):
//
//   # comment lines
//   outfit<TAB>slug<TAB>display name<TAB>sex (F / M / FM)<TAB>replaces text<TAB>id:slot,...<TAB>slot:look,...
//   (hex; id:slot = item hints, slot:look = the replaced looks (equip-model word 15). EngineFix resolves the items from the
//   looks itself against the game's tables in memory and validates every piece; the ids are only a fallback hint.)
// An item is only offered when it is safe to wear (ItemOk): armor of that slot whose male AND female look rows exist once,
// are base-game content (equip word 16 = 0) and are rows of the same slot. test6 crashed after Kusarigama Master
// Gauntlets / Greaves (content pack 11) were chosen over Thief's Gauntlets / Greaves (same look, pack 0).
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
        // Column 8 of an outfit line: its looks were checked whole (LookPlan). EngineFix wears nothing from a line without it.
        public const string CheckedMark = "looks-checked";
        public const string ItemsPath = "/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79";
        public const string EquipPath = "/E0/72A5FB67CB4D60CAFD266FC5224E99529627E6231480350D507A65C21A6062";
        public const int ColSlot = 24, ColMale = 47, ColFemale = 48, ColId = 84, EquipColKey = 15, EquipColSlot = 1, EquipColPack = 16;
        static readonly uint[] ArmorSlots = { 0x0DF9, 0x2B2F, 0x07B7, 0x403B, 0x09A9 };  // head, body, arms, waist, legs

        public sealed class Pick { public ushort Id; public ushort Slot; public bool Female; public bool Male; }

        public sealed class Outfit {
            public string Slug, Name, Replaces;
            public bool Female, Male;
            public List<Pick> Picks = new List<Pick>();
            public List<KeyValuePair<ushort, uint>> Looks = new List<KeyValuePair<ushort, uint>>();  // slot key, look key
            public bool Checked;   // Looks / Picks hold only looks this outfit provides whole (LookPlan); EngineFix offers nothing else
            public string Note = "";  // why some of its pieces are not offered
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
            public Dictionary<uint, int> EquipRow = new Dictionary<uint, int>();  // equip key -> row (-1 = not unique)
        }

        public static uint SlotCode(uint slot) {
            switch (slot) {
                case 0x0DF9: return 0x1F;
                case 0x2B2F: return 0x20;
                case 0x07B7: return 0x21;
                case 0x403B: return 0x22;
                case 0x09A9: return 0x23;
            }
            return 0;
        }

        // Same rules as EngineFix outfits_core.h CheckItem.
        public static bool ItemOk(ItemIndex ix, int row) {
            var r = ix.Items[row];
            uint slot = r[ColSlot];
            if (Array.IndexOf(ArmorSlots, slot) < 0 || (r[ColId] >> 16) == 0) return false;
            foreach (var col in new[] { ColMale, ColFemale }) {
                int e;
                if (!ix.EquipRow.TryGetValue(r[col], out e) || e < 0) return false;
                var er = ix.Equip[e];
                if (er.Length <= EquipColPack || er[EquipColPack] != 0 || er[EquipColKey] == 0 || er[EquipColSlot] != SlotCode(slot)) return false;
            }
            return true;
        }

        public static ItemIndex BuildIndex(uint[][] items, uint[][] equip) {
            if (items == null || equip == null) return null;
            if (items.Length == 0 || items[0].Length <= ColId || equip.Length == 0 || equip[0].Length <= EquipColKey) return null;
            var ek = new Dictionary<uint, uint>();
            foreach (var r in equip) if (!ek.ContainsKey(r[0])) ek[r[0]] = r[EquipColKey];
            var ix = new ItemIndex { Items = items, Equip = equip };
            for (int e = 0; e < equip.Length; e++) ix.EquipRow[equip[e][0]] = ix.EquipRow.ContainsKey(equip[e][0]) ? -1 : e;
            var ids = new Dictionary<uint, int>();
            foreach (var r in items) { uint id = r[ColId] >> 16; int c; ids.TryGetValue(id, out c); ids[id] = c + 1; }
            for (int k = 0; k < items.Length; k++) {
                var r = items[k];
                if (Array.IndexOf(ArmorSlots, r[ColSlot]) < 0) continue;
                if ((r[ColId] >> 16) == 0 || ids[r[ColId] >> 16] != 1) continue;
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
            string adir = EngineLayout.At(root, "archive");
            if (!Directory.Exists(adir)) return null;
            // skip our own layer 31 (body masks only) - the item tables come from the game's layers
            return BuildIndex(Table(Lfm.Read(adir, ItemsPath, BodyPartMasks.Layer)), Table(Lfm.Read(adir, EquipPath, BodyPartMasks.Layer)));
        }

        // The items to wear for an outfit that replaced these keys: per armor slot one item, preferring the item whose
        // replaced looks cover the most (male and female), then the lowest table row (stable across runs).
        // An item row's male and female look keys (0 when unknown).
        public static uint[] ItemLooks(ItemIndex ix, int row) {
            var res = new uint[2];
            int i = 0;
            foreach (var col in new[] { ColMale, ColFemale }) {
                int e;
                if (ix.EquipRow.TryGetValue(ix.Items[row][col], out e) && e >= 0 && ix.Equip[e].Length > EquipColKey) res[i] = ix.Equip[e][EquipColKey];
                i++;
            }
            return res;
        }

        public static Outfit Plan(ItemIndex ix, string slug, string name, IEnumerable<uint> replacedKeys, string replaces, ICollection<uint> unsafeLooks = null) {
            var o = new Outfit { Slug = slug, Name = name, Replaces = replaces ?? "" };
            if (ix == null) return o;
            var keys = new HashSet<uint>(replacedKeys ?? new uint[0]);
            // item row -> (female look replaced, male look replaced)
            var cover = new Dictionary<int, bool[]>();
            foreach (uint key in keys.OrderBy(k => k)) {
                List<KeyValuePair<int, bool>> l;
                if (!ix.ByKey.TryGetValue(key, out l)) continue;
                ushort lslot = (ushort)ix.Items[l[0].Key][ColSlot];
                if (!o.Looks.Any(x => x.Key == lslot && x.Value == key)) o.Looks.Add(new KeyValuePair<ushort, uint>(lslot, key));
                foreach (var kv in l) {
                    if (!ItemOk(ix, kv.Key)) continue;
                    if (unsafeLooks != null && ItemLooks(ix, kv.Key).Any(unsafeLooks.Contains)) continue;  // other sex's look is mixed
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

        public static string Format(IEnumerable<Outfit> outfits, IEnumerable<uint> unsafeLooks = null) {
            var sb = new StringBuilder();
            sb.Append("# Mod Forge outfits for the in-game Outfits tab (generated; the Outfits mod reads it)\n");
            sb.Append("# outfit\tslug\tname\tsex\treplaces\titem-id:slot-key (hex)\tslot-key:look-key (hex)\t" + CheckedMark + "\tnote\n");
            foreach (var o in outfits) {
                if (o.Picks.Count == 0 && o.Looks.Count == 0 && string.IsNullOrEmpty(o.Note)) continue;
                string sex = (o.Female ? "F" : "") + (o.Male ? "M" : "");
                sb.Append("outfit\t").Append(Clean(o.Slug)).Append('\t').Append(Clean(o.Name)).Append('\t').Append(sex).Append('\t')
                  .Append(Clean(o.Replaces)).Append('\t')
                  .Append(string.Join(",", o.Picks.Select(p => p.Id.ToString("x4", CultureInfo.InvariantCulture) + ":" + p.Slot.ToString("x4", CultureInfo.InvariantCulture)).ToArray()))
                  .Append('\t')
                  .Append(string.Join(",", o.Looks.Select(l => l.Key.ToString("x4", CultureInfo.InvariantCulture) + ":" + l.Value.ToString("x8", CultureInfo.InvariantCulture)).ToArray()))
                  .Append('\t').Append(o.Checked ? CheckedMark : "unchecked")
                  .Append('\t').Append(Clean(o.Note))
                  .Append('\n');
            }
            // Looks that are not one mod's whole set (mixed or missing files): EngineFix never wears an item with one of these
            var bad = (unsafeLooks ?? new uint[0]).Distinct().OrderBy(k => k).ToList();
            for (int i = 0; i < bad.Count; i += 32)
                sb.Append("unsafe\t").Append(string.Join(",", bad.Skip(i).Take(32).Select(k => k.ToString("x8", CultureInfo.InvariantCulture)).ToArray())).Append('\n');
            return sb.ToString();
        }

        // Writes (or removes, when nothing is wearable) <game>\shrine-outfits.tsv. Never throws.
        public static int Write(string root, IEnumerable<SkinRecord> skins, bool forceVanilla) {
            try {
                List<uint> unsafeLooks = null;
                var list = forceVanilla ? new List<Outfit>() : BuildList(root, skins, out unsafeLooks);
                if (list == null) return -1;  // tables unreadable: keep the file there is rather than delete it
                if (forceVanilla) unsafeLooks = null;
                return Save(root, list, unsafeLooks);
            } catch {
                return -1;
            }
        }

        // The file is not there yet for the first outfit that is switched on (IsLink throws for a missing file).
        public static int Save(string root, List<Outfit> list, IEnumerable<uint> unsafeLooks) {
            string path = EngineLayout.At(root, FileName);
            bool link = File.Exists(path) && AtomicIo.IsLink(path);
            if (list.Count == 0) {
                if (File.Exists(path) && !link) File.Delete(path);
                return 0;
            }
            if (link) return 0;
            AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(Format(list, unsafeLooks)), null);
            return list.Count;
        }

        // The Outfits tab lines for the outfits that are on (null = the item tables can't be read).
        public static List<Outfit> BuildList(string root, IEnumerable<SkinRecord> skins, out List<uint> unsafeLooks) {
            unsafeLooks = new List<uint>();
            var list = new List<Outfit>();
            var on = (skins ?? new SkinRecord[0]).Where(s => s.Enabled).ToList();
            if (on.Count == 0) return list;
            var ix = LoadIndex(root);
            if (ix == null) return null;
            // null: root.rdb unreadable, or still an older bake (mixed looks possible) -> every line unchecked (nothing offered)
            var lp = RdbSkins.BakedWithLookPlan(root) ? RdbSkins.PlanLooks(root, on) : null;
            if (lp != null) unsafeLooks.AddRange(lp.Bad.Keys);
            foreach (var sk in RdbSkins.BakeOrder(on)) {
                var all = ArmorIndex.Replaced(sk.AssetHashes).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                HashSet<uint> whole;
                var keys = lp != null && lp.Complete.TryGetValue(sk.Slug, out whole) ? all.Where(whole.Contains).ToList() : new List<uint>();
                var o = Plan(ix, sk.Slug, sk.DisplayName, keys, ArmorIndex.Summary(sk.AssetHashes), lp != null ? new HashSet<uint>(lp.Bad.Keys) : null);
                o.Checked = lp != null;
                List<string> notes;
                if (lp != null && lp.Notes.TryGetValue(sk.Slug, out notes)) o.Note = string.Join("; ", notes.ToArray());
                if (all.Count > 0) list.Add(o);  // listed even with nothing wearable: the tab says why
            }
            return list;
        }

        // Missing, or written before the per-look check (2.0.11-test7 and older).
        public static bool Stale(string root) {
            try {
                string path = EngineLayout.At(root, FileName);
                if (!File.Exists(path)) return true;
                return !File.ReadAllText(path).Contains("\t" + CheckedMark + "\t");  // test7 and older: no per-look check
            } catch {
                return false;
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
                if (q.Length >= 7)
                    foreach (var it in q[6].Split(',')) {
                        var p = it.Split(':');
                        ushort slot; uint key;
                        if (p.Length == 2 && ushort.TryParse(p[0], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out slot)
                            && uint.TryParse(p[1], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out key))
                            o.Looks.Add(new KeyValuePair<ushort, uint>(slot, key));
                    }
                o.Checked = q.Length >= 8 && q[7] == CheckedMark;
                o.Note = q.Length >= 9 ? q[8] : "";
                res.Add(o);
            }
            return res;
        }
    }

    // A look (one ArmorIndex row: the armor's models + textures) is shown from ONE outfit mod or none. 2.0.11-test7 crashed
    // wearing YoRHa Uniform: Alice SB X Nikke (turned on later) won its body model 0x5548953F while YoRHa's textures for the
    // same look stayed baked, so the game loaded one mod's model with another mod's textures.
    //   winner(look) = the outfit turned on last that ships any file of the look;
    //   a file is baked from the winner of every look it belongs to (a file in looks with different winners is baked from
    //     the latest winner that ships it, and the other looks become mixed: not offered);
    //   files of a look the winner doesn't ship stay the game's own (the mod was made against those);
    //   files the game lacks can't be baked: the looks of the models next to them (same folder) are incomplete.
    // Complete[slug] = the looks that outfit shows whole: the only ones the in-game Outfits tab may wear.
    public static class LookPlan {
        public sealed class Skin {
            public string Slug, Name;
            public Dictionary<uint, string> Files = new Dictionary<uint, string>();  // asset hash -> source path ("" = unknown)
        }
        public sealed class Result {
            public Dictionary<uint, string> Owner = new Dictionary<uint, string>();  // file -> slug baked; absent = game's own
            public Dictionary<uint, string> Winner = new Dictionary<uint, string>();  // look -> slug
            public Dictionary<string, HashSet<uint>> Complete = new Dictionary<string, HashSet<uint>>();
            public Dictionary<string, List<string>> Notes = new Dictionary<string, List<string>>();
            // Looks baked from two mods, or missing files: nobody may wear them (EngineFix refuses any item with such a look)
            public Dictionary<uint, string> Bad = new Dictionary<uint, string>();
            public bool Bakes(string slug, uint file) { string o; return !Owner.TryGetValue(file, out o) || o == slug; }
        }

        // bakeOrder: enabled outfits, oldest turn-On first. looksOf(file) = looks containing the file (vanilla index);
        // modelLooks(file) = looks whose MODEL the file is; inGame(file) = the game has an entry the file can replace.
        public static Result Plan(IList<Skin> bakeOrder, Func<uint, IEnumerable<uint>> looksOf, Func<uint, IEnumerable<uint>> modelLooks,
                                  Func<uint, bool> inGame, Func<uint, string> lookName) {
            var res = new Result();
            var touched = new Dictionary<string, HashSet<uint>>();
            foreach (var s in bakeOrder) {
                var t = new HashSet<uint>();
                foreach (var f in s.Files.Keys) if (inGame(f)) foreach (var l in looksOf(f)) t.Add(l);
                touched[s.Slug] = t;
                foreach (var l in t) res.Winner[l] = s.Slug;  // later outfits overwrite: the last turned on wins
            }
            var bad = res.Bad;  // look -> reason
            var files = new SortedSet<uint>();
            foreach (var s in bakeOrder) foreach (var f in s.Files.Keys) if (inGame(f)) files.Add(f);
            foreach (var f in files) {
                var providers = bakeOrder.Where(s => s.Files.ContainsKey(f)).Select(s => s.Slug).ToList();
                var ls = looksOf(f).Distinct().ToList();
                if (ls.Count == 0) { res.Owner[f] = providers[providers.Count - 1]; continue; }  // not armor: last turned on wins
                var winners = new HashSet<string>(ls.Select(l => res.Winner[l]));
                string owner = null;
                foreach (var p in providers) if (winners.Contains(p)) owner = p;  // latest winner that ships it
                if (owner != null) res.Owner[f] = owner;
                else res.Owner[f] = "";  // nobody whose look this is ships it: the game's own file
                foreach (var l in ls)
                    if (owner != null && res.Winner[l] != owner && !bad.ContainsKey(l))
                        bad[l] = "shares files with " + Display(bakeOrder, owner);
            }
            foreach (var s in bakeOrder) {
                var missing = s.Files.Where(kv => !inGame(kv.Key)).ToList();
                if (missing.Count == 0) continue;
                foreach (var g in missing.GroupBy(kv => Dir(kv.Value))) {
                    var near = s.Files.Where(kv => inGame(kv.Key) && Dir(kv.Value) == g.Key).SelectMany(kv => modelLooks(kv.Key)).Distinct().ToList();
                    if (near.Count == 0) near = touched[s.Slug].ToList();
                    foreach (var l in near)
                        if (res.Winner.ContainsKey(l) && res.Winner[l] == s.Slug && !bad.ContainsKey(l))
                            bad[l] = g.Count() + " file(s) the game doesn't have";
                }
            }
            foreach (var s in bakeOrder) {
                var whole = new HashSet<uint>();
                var notes = new List<string>();
                foreach (var l in touched[s.Slug].OrderBy(x => x)) {
                    string why;
                    if (res.Winner[l] != s.Slug) notes.Add(lookName(l) + ": shown by " + Display(bakeOrder, res.Winner[l]) + " (turned on later)");
                    else if (bad.TryGetValue(l, out why)) notes.Add(lookName(l) + ": " + why);
                    else whole.Add(l);
                }
                res.Complete[s.Slug] = whole;
                if (notes.Count > 0) res.Notes[s.Slug] = notes.Distinct().ToList();
            }
            return res;
        }

        static string Dir(string path) { return string.IsNullOrEmpty(path) ? "" : (Path.GetDirectoryName(path) ?? ""); }
        static string Display(IList<Skin> all, string slug) {
            var s = all.FirstOrDefault(x => x.Slug == slug);
            return s != null && !string.IsNullOrEmpty(s.Name) ? s.Name : slug;
        }
    }
}
