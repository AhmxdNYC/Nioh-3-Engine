using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // <engine folder>\shrine-outfit-body.tsv (EngineLayout: <game>\Nioh3Engine or <game>): what the in-game mod menu's Outfits > Body page (mod/outfits/outfitbody.h,
    // logic in src/outfitbody_calc.h) needs to change body parts live, written on every mask sync. One source of truth:
    //   region  id name group bits      the BodyRegions table (the menu has no names of its own)
    //   skin    slug name hide show modHide modShow   every outfit that is On, in bake order, with the overrides this bake used
    //   op      slug row key H S        the rows the outfit's overrides go on and what its own rules do there (mask|H)&~S
    //   row     row key base baked      each of those rows before Mod Forge and as baked into layer 31
    // The menu replays base -> (op, then the outfit's Hide/Show) per outfit in order, exactly like BodyPartMasks.Apply, after
    // checking the table in memory still holds "baked" on every row. Overrides themselves stay in each skin.json.
    public static class BodyPlan {
        public const string FileName = "shrine-outfit-body.tsv";
        public const int Version = 1;
        public static string PathOf(string root) { return EngineLayout.At(root, FileName); }

        static string H(uint v) { return v.ToString("x8", CultureInfo.InvariantCulture); }
        static string Clean(string s) { return (s ?? "").Replace('\t', ' ').Replace('\r', ' ').Replace('\n', ' '); }

        // baseTable = the shipped table (below our layer); skins = every outfit that is On, in bake order.
        public static string Format(byte[] baseTable, IList<BodyPartMasks.SkinMasks> skins) {
            var t = (byte[])baseTable.Clone();
            var trace = new Dictionary<BodyPartMasks.SkinMasks, List<BodyPartMasks.RowOp>>();
            BodyPartMasks.Apply(t, skins, null, trace);
            var sb = new StringBuilder();
            sb.Append("# Nioh 3 Mod Forge: outfit body parts for the in-game mod menu (Outfits > Body). Overrides live in shrine-skins\\<slug>\\skin.json.\n");
            sb.Append("v\t").Append(Version.ToString(CultureInfo.InvariantCulture)).Append('\n');
            foreach (var r in BodyRegions.All)
                sb.Append("region\t").Append(r.Id).Append('\t').Append(Clean(r.Name)).Append('\t').Append(r.Group).Append('\t').Append(H(r.Bits)).Append('\n');
            var rows = new SortedSet<int>();
            foreach (var sk in skins) {
                uint mh = 0, ms = 0;
                foreach (var ru in sk.Rules) { mh |= ru.Hide; ms |= ru.Show; }
                ms &= ~mh;
                uint hide = sk.OverrideHide, show = sk.OverrideShow;
                BodyRegions.Normalize(ref hide, ref show);
                sb.Append("skin\t").Append(Clean(sk.Slug)).Append('\t').Append(Clean(sk.Name)).Append('\t').Append(H(hide)).Append('\t').Append(H(show))
                  .Append('\t').Append(H(mh)).Append('\t').Append(H(ms)).Append('\n');
                List<BodyPartMasks.RowOp> ops;
                if (!trace.TryGetValue(sk, out ops)) continue;
                foreach (var o in ops) {
                    sb.Append("op\t").Append(Clean(sk.Slug)).Append('\t').Append(o.Row.ToString(CultureInfo.InvariantCulture)).Append('\t')
                      .Append(H(BodyPartMasks.RowKey(baseTable, o.Row))).Append('\t').Append(H(o.Hide)).Append('\t').Append(H(o.Show)).Append('\n');
                    rows.Add(o.Row);
                }
            }
            foreach (int row in rows)
                sb.Append("row\t").Append(row.ToString(CultureInfo.InvariantCulture)).Append('\t').Append(H(BodyPartMasks.RowKey(baseTable, row))).Append('\t')
                  .Append(H(BodyPartMasks.RowMask(baseTable, row))).Append('\t').Append(H(BodyPartMasks.RowMask(t, row))).Append('\n');
            return sb.ToString();
        }

        // Writes the plan (or removes it when no outfit is On / the table can't be read). Never throws.
        public static string LastError;   // why the last Write wrote nothing (selftest / activity log)

        public static void Write(string root, byte[] baseTable, IList<BodyPartMasks.SkinMasks> skins) {
            LastError = null;
            try {
                string path = PathOf(root);
                if (File.Exists(path) && AtomicIo.IsLink(path)) return;
                if (baseTable == null || !BodyPartMasks.IsMaskTable(baseTable) || skins == null || skins.Count == 0) {
                    LastError = baseTable == null ? "no base table" : "no outfit on";
                    if (File.Exists(path)) File.Delete(path);
                    return;
                }
                byte[] data = new UTF8Encoding(false).GetBytes(Format(baseTable, skins));
                if (File.Exists(path) && File.ReadAllBytes(path).SequenceEqual(data)) return;
                AtomicIo.WriteBytesAtomic(root, path, data, null);
            } catch (Exception ex) { LastError = ex.GetType().Name + " " + ex.Message; }
        }

        // slug -> (hide, show) the plan was written with (null = no plan file).
        public static Dictionary<string, uint[]> ReadBaked(string root) {
            try {
                string path = PathOf(root);
                if (!File.Exists(path)) return null;
                var d = new Dictionary<string, uint[]>(StringComparer.OrdinalIgnoreCase);
                foreach (var raw in File.ReadAllText(path, Encoding.UTF8).Split('\n')) {
                    var f = raw.TrimEnd('\r').Split('\t');
                    if (f.Length < 5 || f[0] != "skin") continue;
                    uint h, s;
                    if (uint.TryParse(f[3], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out h) &&
                        uint.TryParse(f[4], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out s))
                        d[f[1]] = new[] { h, s };
                }
                return d;
            } catch { return null; }
        }

        // Mod Forge start: the in-game menu changed an outfit's body parts (skin.json) since the last bake, or the plan is
        // missing / lists other outfits -> rebuild the layer so the next launch starts with them baked in.
        public static bool Stale(string root, IEnumerable<SkinRecord> skins) {
            var on = skins.Where(s => s.Enabled).ToList();
            var baked = ReadBaked(root);
            if (baked == null) return on.Count > 0;
            if (baked.Count != on.Count) return true;
            foreach (var sk in on) {
                uint[] v;
                if (!baked.TryGetValue(sk.Slug, out v) || v[0] != sk.BodyHide || v[1] != sk.BodyShow) return true;
            }
            return false;
        }
    }
}
