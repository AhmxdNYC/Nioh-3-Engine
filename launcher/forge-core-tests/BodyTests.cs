using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Outfits: body part masks, the Body tab, and what an outfit adds to the game.
    static partial class Verify {
        // BodyPartMask.ini -> LFM layer 31 over the body mesh mask table (BodyPartMasks.cs)
        // Body sub-tab: region names -> mask bits and the merge (BodyRegions), plus BodyPartMasks.Apply with overrides
        static void BodyRegionChecks() {
            uint union = 0; bool disjoint = true;
            foreach (var r in BodyRegions.All) { if ((union & r.Bits) != 0) disjoint = false; union |= r.Bits; }
            uint adv = BodyRegions.All.Where(r => r.Advanced).Aggregate(0u, (x, r) => x | r.Bits);
            Check(() => disjoint && union == 0xFFFFFFFFu && adv == 0xF0000380u
                && BodyRegions.All.Where(r => r.Advanced).All(r => r.Name.StartsWith("Other (bit "))
                && BodyRegions.Find("hands").Bits == 0x5u && BodyRegions.Find("wrists").Bits == 0xAu && BodyRegions.Find("feet").Bits == 0x24000u
                && BodyRegions.Find("knees").Bits == 0x04400000u && BodyRegions.Find("chest").Bits == 0x20u,
                "Body regions cover all 32 mask bits exactly once; unnamed bits 7-9 and 28-31 are 'Other (bit N)' under Advanced");
            bool autoSame = true, hideExact = true, showExact = true;
            foreach (uint m in new[] { 0u, 0x7FFFFFFAu, 0x0FF00000u, 0x00003FF0u, 0xFFFFFFFFu, 0x12345678u }) {
                if (BodyRegions.Merge(m, 0, 0) != m) autoSame = false;
                foreach (var r in BodyRegions.All) {
                    uint h = 0, sh = 0;
                    BodyRegions.SetMode(r, BodyMode.Hide, ref h, ref sh);
                    if ((BodyRegions.Merge(m, h, sh) ^ m) != (r.Bits & ~m) || (BodyRegions.Merge(m, h, sh) & r.Bits) != r.Bits) hideExact = false;
                    h = 0; sh = 0;
                    BodyRegions.SetMode(r, BodyMode.Show, ref h, ref sh);
                    if ((BodyRegions.Merge(m, h, sh) ^ m) != (r.Bits & m) || (BodyRegions.Merge(m, h, sh) & r.Bits) != 0) showExact = false;
                }
            }
            Check(autoSame && hideExact && showExact, "Body merge: Auto keeps the mod mask, Hide / Show flip exactly the region's bits and nothing else");
            uint hh = 0, ss = 0;
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Hide, ref hh, ref ss);
            BodyRegions.SetMode(BodyRegions.Find("feet"), BodyMode.Show, ref hh, ref ss);
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Show, ref hh, ref ss);
            var modeHands = BodyRegions.ModeOf(BodyRegions.Find("hands"), hh, ss);
            BodyRegions.SetMode(BodyRegions.Find("hands"), BodyMode.Auto, ref hh, ref ss);
            Check(() => modeHands == BodyMode.Show && hh == 0 && ss == 0x24000u && BodyRegions.ModeOf(BodyRegions.Find("feet"), hh, ss) == BodyMode.Show
                && BodyRegions.ModeOf(BodyRegions.Find("hands"), hh, ss) == BodyMode.Auto && BodyRegions.Describe(hh, ss) == "Show: Feet"
                && BodyRegions.Describe(0, 0) == "" && BodyRegions.Merge(0x5u, 0x5u, 0x5u) == 0u,
                "Body modes: switching a region replaces its old mode, Reset (Auto) clears only that region, Show beats Hide on a clash");
            Check(() => BodyRegions.ModAction(BodyRegions.Find("hands"), 0x7FFFFFFAu, 0) == "Game default" && BodyRegions.ModAction(BodyRegions.Find("wrists"), 0x7FFFFFFAu, 0) == "Mod hides"
                && BodyRegions.ModAction(BodyRegions.Find("chest"), 0, 0x30u) == "Mod shows" && BodyRegions.ModAction(BodyRegions.Find("hands"), 0x1u, 0) == "Mod hides part",
                "Body tab says what the mod's own mask does per region (Alice: hands game default, wrists hidden)");

            // Apply: overrides land on the outfit's mask rows right after its rules; a mask-less outfit uses the armor rows it replaces
            var t = new byte[8 + 20 * 3];
            t[1] = 0x22; t[2] = 0x04; t[3] = 0x20;
            Buffer.BlockCopy(BitConverter.GetBytes(3u), 0, t, 4, 4);
            uint[] keys = { 0xAAAA0001u, 0xAAAA0002u, 0xAAAA0003u }, masks = { 0x3FF0u, 0u, 0x0FF00000u };
            for (int i = 0; i < 3; i++) {
                Buffer.BlockCopy(BitConverter.GetBytes(keys[i]), 0, t, 8 + 20 * i, 4);
                Buffer.BlockCopy(BitConverter.GetBytes(masks[i]), 0, t, 8 + 20 * i + 8, 4);
            }
            Func<BodyPartMasks.SkinMasks> masked = () => {
                var sm = new BodyPartMasks.SkinMasks { Name = "M", Era = BodyPartMasks.EraCurrent };
                var rule = new BodyPartMasks.MaskRule { Hide = 0x7FFFFFFAu };
                rule.Keys.Add(keys[0]);
                sm.Rules.Add(rule);
                return sm;
            };
            var tAuto = (byte[])t.Clone();
            BodyPartMasks.Apply(tAuto, new[] { masked() }, null);
            var tOv = (byte[])t.Clone();
            var mOv = masked(); mOv.OverrideHide = 0x5u; mOv.OverrideShow = 0x24000u;
            var noMask = new BodyPartMasks.SkinMasks { Name = "N", OverrideHide = 0x04400000u };
            noMask.ReplacedKeys.Add(keys[1]);
            var orphan = new BodyPartMasks.SkinMasks { Name = "O", OverrideHide = 0x1u };
            var apNotes = new List<string>();
            int changed = BodyPartMasks.Apply(tOv, new[] { mOv, noMask, orphan }, apNotes);
            Check(() => BodyPartMasks.RowMask(tAuto, 0) == 0x7FFFFFFAu
                && BodyPartMasks.RowMask(tOv, 0) == ((0x7FFFFFFAu | 0x5u) & ~0x24000u) && (BodyPartMasks.RowMask(tOv, 0) ^ BodyPartMasks.RowMask(tAuto, 0)) == 0x24005u
                && BodyPartMasks.RowMask(tOv, 1) == 0x04400000u && BodyPartMasks.RowMask(tOv, 2) == 0x0FF00000u && changed == 2
                && apNotes.Any(x => x.StartsWith("O: body part overrides skipped")) && apNotes.Any(x => x == "N: body parts Hide: Knees on 1 row(s)"),
                "Apply: overrides go on the outfit's own mask row (hands hidden, feet shown), a mask-less outfit's replaced armor row, nothing else");

            // BodyPlan (in-game Body page): replaying base -> op -> overrides per outfit gives exactly the baked table, for any overrides
            var pm = masked(); pm.Slug = "m"; pm.OverrideHide = 0x5u; pm.OverrideShow = 0x24000u;
            var pn = new BodyPartMasks.SkinMasks { Name = "N", Slug = "n", OverrideHide = 0x04400000u };
            pn.ReplacedKeys.Add(keys[1]); pn.ReplacedKeys.Add(keys[0]);
            var pAuto = new BodyPartMasks.SkinMasks { Name = "Plain", Slug = "plain" };
            string plan = BodyPlan.Format(t, new[] { pm, pn, pAuto });
            var tBake = (byte[])t.Clone();
            BodyPartMasks.Apply(tBake, new[] { pm, pn, pAuto }, null);
            var lines = plan.Split('\n').Select(x => x.Split('\t')).ToList();
            Func<string, uint> hx = x => uint.Parse(x, NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            var replay = new Dictionary<int, uint>();
            foreach (var f in lines.Where(x => x[0] == "row")) replay[int.Parse(f[1], CultureInfo.InvariantCulture)] = hx(f[3]);
            bool bakedCol = lines.Where(f => f[0] == "row").All(f => hx(f[4]) == BodyPartMasks.RowMask(tBake, int.Parse(f[1], CultureInfo.InvariantCulture)));
            foreach (var sk in lines.Where(f => f[0] == "skin")) {
                uint oh = hx(sk[3]), os = hx(sk[4]);
                foreach (var f in lines.Where(x => x[0] == "op" && x[1] == sk[1])) {
                    int row = int.Parse(f[2], CultureInfo.InvariantCulture);
                    replay[row] = BodyRegions.Merge((replay[row] | hx(f[4])) & ~hx(f[5]), oh, os);
                }
            }
            bool replayed = replay.All(kv => kv.Value == BodyPartMasks.RowMask(tBake, kv.Key));
            Check(() => bakedCol && replayed && replay.Count == 2 && lines.Count(f => f[0] == "region") == BodyRegions.All.Length
                && lines.Any(f => f[0] == "skin" && f[1] == "plain") && lines.Count(f => f[0] == "op" && f[1] == "n") == 2
                && plan.Contains("region\tbit7\tOther (bit 7)\tAdvanced\t00000080\n") && plan.Contains("\nv\t1\n"),
                "Body plan for the in-game menu: regions from BodyRegions, every outfit that is On, and replaying it gives the baked rows");
        }

        static void BodyMaskChecks(string temp) {
            BodyRegionChecks();
            const string aliceIni = "[BodyPartMask]\r\n; \u8896\u795e 3DC,3DD,3DB,3DF,3DE\r\n;your mod - equipment index\r\n;Indices = 3C9,3C8\r\nIndices = 219\r\n\r\n"
                + "; hide all body mesh, remove ;\r\nHideRows = 1,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n"
                + "; show all body mesh\r\n;ShowRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n"
                + ": You can refer to body.png for specific details\r\n; ShowRows = 5\r\n";
            var ar = BodyPartMasks.ParseIni(aliceIni);
            Check(() => ar.Count == 1 && ar[0].Indices.Count == 1 && ar[0].Indices[0] == 0x219 && ar[0].Hide == 0x7FFFFFFAu && ar[0].Show == 0,
                "BodyPartMasks.ParseIni reads the real Alice SB X Nikke mask (index 0x219, rows 1,3-30 hidden, comments ignored)");
            var mr = BodyPartMasks.ParseIni("[A]\nIndices=3C9, 0x3C8\nShowRows=5\n[B]\nIndices=10\nHideRows=4 ; neck\n");
            Check(() => mr.Count == 2 && mr[0].Indices.SequenceEqual(new[] { 0x3C9, 0x3C8 }) && mr[0].Show == 0x20u && mr[1].Hide == 0x10u,
                "BodyPartMasks.ParseIni handles several sections, hex indices with 0x, ShowRows and trailing comments");
            Check(() => BodyPartMasks.EraFromTime(new DateTime(2026, 12, 6, 0, 0, 0, DateTimeKind.Utc)) == BodyPartMasks.EraLegacy
                && BodyPartMasks.EraFromTime(new DateTime(2026, 12, 20, 0, 0, 0, DateTimeKind.Utc)) == BodyPartMasks.EraCurrent,
                "Masks written before DLC 2 use the old row numbering, newer ones the live numbering");

            // Fake game: live table = 26 new rows in front of the 1634 pre-DLC2 rows (like DLC 2 shifting the rows).
            uint[] old = BodyPartMasks.LegacyKeys();
            Check(() => old.Length == 1634 && old[0x219] == 0x332B47D7u, "Embedded pre-DLC2 key list (1634 rows, 0x219 = Heir's Shinobi Garment F)");
            const int shift = 26;
            int rows = old.Length + shift;
            var table = new byte[8 + 20 * rows];
            table[1] = 0x22; table[2] = 0x04; table[3] = 0x20;
            Buffer.BlockCopy(BitConverter.GetBytes((uint)rows), 0, table, 4, 4);
            for (int i = 0; i < rows; i++) {
                uint key = i < shift ? 0xA0000000u + (uint)i : old[i - shift];
                Buffer.BlockCopy(BitConverter.GetBytes(key), 0, table, 8 + 20 * i, 4);
                Buffer.BlockCopy(BitConverter.GetBytes(i % 7 == 0 ? 0x3FF0u : 0u), 0, table, 8 + 20 * i + 8, 4);
            }
            Check(() => BodyPartMasks.IsMaskTable(table) && BodyPartMasks.ResolveRow(table, 0x219, BodyPartMasks.EraLegacy) == 0x219 + shift
                && BodyPartMasks.ResolveRow(table, 0x219, BodyPartMasks.EraCurrent) == 0x219
                && BodyPartMasks.ResolveRow(table, rows + 5, BodyPartMasks.EraCurrent) == -1,
                "Old row numbers follow their key into the live table; live numbers are used as-is; unknown rows are skipped");

            Check(() => ArmorIndex.Count > 1500 && ArmorIndex.LoadError == null
                && ArmorIndex.Summary(new[] { 0x64777ECBu, 0x0E05A298u, 0x2273EB58u }) == "Replaces: Ferryman's Robes / Naval Vest (F), Ferryman's Hakama / Naval Hakama (F)"
                && ArmorIndex.Summary(new[] { 0x2273EB58u }).StartsWith("Retextures: Ferryman's Robes / Naval Vest (F)")
                && ArmorIndex.Summary(new[] { 0x0BADF00Du }) == "",
                "Armor index maps model hashes to armor names (YoRHa -> Ferryman's Robes + Hakama F), textures alone count as a retexture, unknown -> nothing");
            {   // in-game Outfits tab: replaced armor rows -> item ids + slot keys (OutfitWardrobe, menu/outfits.h)
                Func<int, uint, uint, uint, uint, uint[]> item = (row, slot, m, f, id) => {
                    var r = new uint[104]; r[OutfitWardrobe.ColSlot] = slot; r[OutfitWardrobe.ColMale] = m; r[OutfitWardrobe.ColFemale] = f;
                    r[OutfitWardrobe.ColId] = id << 16; return r;
                };
                Func<uint, uint, uint, uint, uint[]> eq = (k, key, code, pack) => { var r = new uint[57]; r[0] = k; r[OutfitWardrobe.EquipColKey] = key; r[OutfitWardrobe.EquipColSlot] = code; r[OutfitWardrobe.EquipColPack] = pack; return r; };
                var items = new[] {
                    item(0, 0x2B2F, 0xE1, 0xE2, 0xDDC6),   // body, M look -> key A1, F look -> key A2
                    item(1, 0x2B2F, 0xE3, 0xE2, 0x1111),   // body, F look shared with item 0, M look other
                    item(2, 0x07B7, 0xE8, 0xE7, 0xBDC7),   // arms, F look A5 but its rows are content pack 11: never picked (test6 crash)
                    item(3, 0x72B1, 0xE1, 0xE2, 0x2222),   // a weapon slot key: never picked
                    item(4, 0x403B, 0xE6, 0xE6, 0x0000),   // id 0: never picked
                    item(5, 0x07B7, 0xE4, 0xE5, 0xF687) }; // arms, F look key A5, base game
                var equip = new[] { eq(0xE1, 0xA1, 0x20, 0), eq(0xE2, 0xA2, 0x20, 0), eq(0xE3, 0xA3, 0x20, 0), eq(0xE4, 0xA4, 0x21, 0), eq(0xE5, 0xA5, 0x21, 0),
                                    eq(0xE6, 0xA6, 0x22, 0), eq(0xE7, 0xA5, 0x21, 11), eq(0xE8, 0xA4, 0x21, 11) };
                var ix = OutfitWardrobe.BuildIndex(items, equip);
                var oF = OutfitWardrobe.Plan(ix, "alice", "Alice", new uint[] { 0xA2, 0xA5 }, "Replaces: x");
                var oMF = OutfitWardrobe.Plan(ix, "both", "Both", new uint[] { 0xA1, 0xA2 }, "");
                var oNone = OutfitWardrobe.Plan(ix, "none", "None", new uint[] { 0xA6, 0xBEEF }, "");
                string txt = OutfitWardrobe.Format(new[] { oF, oMF, oNone });
                var back = OutfitWardrobe.Parse(txt);
                Check(() => ix != null && oF.Picks.Count == 2 && oF.Picks[0].Slot == 0x2B2F && oF.Picks[0].Id == 0xDDC6 && oF.Picks[1].Slot == 0x07B7
                      && oF.Picks[1].Id == 0xF687 && oF.Female && !oF.Male
                      && oMF.Picks.Count == 1 && oMF.Picks[0].Id == 0xDDC6 && oMF.Female && oMF.Male
                      && oNone.Picks.Count == 0
                      && back.Count == 2 && back[0].Slug == "alice" && back[0].Picks.Count == 2 && back[0].Picks[1].Id == 0xF687
                      && back[0].Female && !back[0].Male && back[1].Male && txt.Contains("outfit\talice\tAlice\tF\tReplaces: x\tddc6:2b2f,f687:07b7\t2b2f:000000a2,07b7:000000a5")
                      && back[0].Looks.Count == 2 && back[0].Looks[1].Key == 0x07B7 && back[0].Looks[1].Value == 0xA5
                      && !OutfitWardrobe.ItemOk(ix, 2) && OutfitWardrobe.ItemOk(ix, 5),
                      "Outfits tab data: one armor item per slot (most replaced looks first), weapons / id 0 / unknown rows never picked, file round-trips");
                {   // test8 LookPlan: one mod per look (test7 crash: Alice's body model with YoRHa's textures)
                    var looks = new Dictionary<uint, uint[]> { { 0x11, new uint[] { 0xA1, 0xB1, 0xB2 } }, { 0x22, new uint[] { 0xA2, 0xB2 } }, { 0x33, new uint[] { 0xA3, 0xB3 } } };
                    var models = new Dictionary<uint, uint> { { 0xA1, 0x11 }, { 0xA2, 0x22 }, { 0xA3, 0x33 } };
                    Func<uint, IEnumerable<uint>> of = f => looks.Where(kv => kv.Value.Contains(f)).Select(kv => kv.Key).ToList();
                    Func<uint, IEnumerable<uint>> mo = f => models.ContainsKey(f) ? new[] { models[f] } : new uint[0];
                    Func<uint, bool> inGame = f => f != 0xEE;
                    Func<uint, string> nm = k => "L" + k.ToString("x");
                    var yo = new LookPlan.Skin { Slug = "yorha", Name = "YoRHa" };
                    foreach (var f in new uint[] { 0xA1, 0xB1, 0xB2, 0xA3, 0xB3 }) yo.Files[f] = @"x\files\f";
                    yo.Files[0xEE] = @"x\files\f";  // a file the game lacks, next to model A3 (and A1)
                    var al = new LookPlan.Skin { Slug = "alice", Name = "Alice" };
                    foreach (var f in new uint[] { 0xA1, 0xB2 }) al.Files[f] = @"y\files\f";
                    var lp = LookPlan.Plan(new[] { yo, al }, of, mo, inGame, nm);  // Alice turned on later
                    Check(() => lp.Winner[0x11] == "alice" && lp.Winner[0x22] == "alice" && lp.Winner[0x33] == "yorha"
                          && lp.Bakes("alice", 0xA1) && !lp.Bakes("yorha", 0xA1) && !lp.Bakes("yorha", 0xB1) && !lp.Bakes("alice", 0xB1)
                          && lp.Bakes("alice", 0xB2) && !lp.Bakes("yorha", 0xB2) && lp.Bakes("yorha", 0xA3)
                          && lp.Complete["alice"].SetEquals(new uint[] { 0x11, 0x22 }) && lp.Complete["yorha"].Count == 0
                          && lp.Bad.ContainsKey(0x33) && lp.Notes["yorha"].Any(x => x.Contains("shown by Alice")) && lp.Notes["yorha"].Any(x => x.Contains("doesn't have")),
                          "Outfit looks are baked from ONE mod: the later outfit takes the whole look (the older one's textures for it are dropped), a look missing files is not offered");
                    // a file shared by two looks with different winners: the look that would get a foreign file is unsafe
                    var b1 = new LookPlan.Skin { Slug = "b", Name = "B" };
                    b1.Files[0xA1] = @"b\f"; b1.Files[0xB2] = @"b\f";
                    var a1 = new LookPlan.Skin { Slug = "a", Name = "A" };
                    a1.Files[0xA2] = @"a\f";
                    var lp2 = LookPlan.Plan(new[] { b1, a1 }, of, mo, inGame, nm);
                    Check(() => lp2.Winner[0x22] == "a" && lp2.Winner[0x11] == "b" && lp2.Bakes("b", 0xB2) && lp2.Bad.ContainsKey(0x22)
                          && lp2.Complete["a"].Count == 0 && lp2.Complete["b"].SetEquals(new uint[] { 0x11 })
                          && OutfitWardrobe.Format(new OutfitWardrobe.Outfit[0], lp2.Bad.Keys).Contains("unsafe\t00000022"),
                          "A file two looks share, won by different outfits, makes the other look unsafe (listed for the Outfits tab)");
                    var plain = OutfitWardrobe.Parse(OutfitWardrobe.Format(new[] { new OutfitWardrobe.Outfit { Slug = "s", Name = "S", Checked = true, Note = "n", Looks = { new KeyValuePair<ushort, uint>(0x403B, 0xA65DD56B) } } }));
                    Check(() => plain.Count == 1 && plain[0].Checked && plain[0].Note == "n" && !OutfitWardrobe.Parse("outfit\ts\tS\tF\tr\t\t403b:1").Single().Checked,
                          "Outfits tab file: the looks-checked mark and note round-trip; a line from an older Mod Forge is unchecked");
                }
                var tg = Path.Combine(Path.GetTempPath(), "shrine-wardrobe-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(tg);
                File.WriteAllText(Path.Combine(tg, OutfitWardrobe.FileName), "old");
                int wrote = OutfitWardrobe.Write(tg, new SkinRecord[0], false);
                Check(() => wrote == 0 && !File.Exists(Path.Combine(tg, OutfitWardrobe.FileName)), "Outfits tab file is removed when no outfit is on");
                var first = new List<OutfitWardrobe.Outfit> { new OutfitWardrobe.Outfit { Slug = "s", Name = "S", Checked = true, Picks = { new OutfitWardrobe.Pick { Id = 0xFD23, Slot = 0x0DF9 } } } };
                int made = OutfitWardrobe.Save(tg, first, null), again = OutfitWardrobe.Save(tg, first, null);
                Check(() => made == 1 && again == 1 && OutfitWardrobe.Parse(File.ReadAllText(Path.Combine(tg, OutfitWardrobe.FileName))).Single().Slug == "s",
                      "Outfits tab file is made for the first outfit that is switched on, and written again after that");
                try { Directory.Delete(tg, true); } catch { }
                // Needs the game's own data, which no made-up file has. No test opens the real game folder unless it is asked to.
                string real = Environment.GetEnvironmentVariable("N3_TEST_GAME_DATA");
                var rix = !string.IsNullOrEmpty(real) && Directory.Exists(Path.Combine(real, "archive")) ? OutfitWardrobe.LoadIndex(real) : null;
                if (rix == null) Note("SKIP Outfits tab data on the real game (2 checks): set N3_TEST_GAME_DATA to a folder with the game's archive files");
                else {
                    // Alice SB X Nikke models -> Heir's Shinobi Garment / Greaves / Waistguard + Rogue's Gauntlets (F)
                    var keys = ArmorIndex.Replaced(new[] { 0x5072E8D0u, 0x5548953Fu, 0x88296E01u, 0xFED6B90Cu }).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                    var ro = OutfitWardrobe.Plan(rix, "alice", "Alice", keys, "");
                    Check(() => ro.Picks.Count == 4 && ro.Picks.All(p => p.Id != 0) && ro.Picks.Select(p => p.Slot).Distinct().Count() == 4 && ro.Female,
                          "Outfits tab data on the real game: Alice -> 4 armor slots with item ids (" + string.Join(",", ro.Picks.Select(p => p.Id.ToString("x4") + ":" + p.Slot.ToString("x4")).ToArray()) + ")");
                    // YoRHa Uniform (test6 crash): arms / legs must be Thief's Gauntlets f36f / Greaves d355, never Kusarigama Master (pack 11)
                    var yk = ArmorIndex.Replaced(new[] { 0x5548953Fu, 0xD5148561u, 0x6AAFB297u, 0x191382D3u }).Where(h => h.ModelHit).Select(h => h.Key).ToList();
                    var yo = OutfitWardrobe.Plan(rix, "yorha-uniform", "YoRHa", yk, "");
                    Check(() => yo.Picks.Any(p => p.Slot == 0x07B7 && p.Id == 0xF36F) && yo.Picks.Any(p => p.Slot == 0x09A9 && p.Id == 0xD355)
                          && !yo.Picks.Any(p => p.Id == 0xBDC7 || p.Id == 0xBC5E) && yo.Looks.Count == 4,
                          "Outfits tab data on the real game: YoRHa -> base-game items only (" + string.Join(",", yo.Picks.Select(p => p.Id.ToString("x4") + ":" + p.Slot.ToString("x4")).ToArray()) + ")");
                }
            }
            var pickNotes = new List<string>();
            var smA = new BodyPartMasks.SkinMasks { Name = "A", Era = BodyPartMasks.EraCurrent };
            smA.ReplacedKeys.Add(0x332B47D7u);
            int rowA = BodyPartMasks.PickRow(table, 0x219, smA, pickNotes);
            var smB = new BodyPartMasks.SkinMasks { Name = "B", Era = BodyPartMasks.EraLegacy };
            smB.ReplacedKeys.Add(0x332B47D7u);
            int rowB = BodyPartMasks.PickRow(table, 3, smB, pickNotes);
            var smC = new BodyPartMasks.SkinMasks { Name = "C", Era = BodyPartMasks.EraCurrent };
            int rowC = BodyPartMasks.PickRow(table, 0x219, smC, pickNotes);
            Check(() => rowA == 0x219 + shift && rowB == 0x219 + shift && rowC == 0x219 && pickNotes.Any(x => x.StartsWith("B: mask 0x3 is not an armor this outfit replaces; retargeted")),
                "Mask rows follow the replaced armor (beats a wrong file date, retargets a stray index to the single replaced row); date rule only without armor data");

            string g = Path.Combine(temp, "MaskGame");
            string pkg = Path.Combine(g, "package");
            string adir = Path.Combine(g, "archive");
            Directory.CreateDirectory(pkg);
            Directory.CreateDirectory(adir);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdb"), BuildFakeRdb(new[] {
                Tuple.Create(0x5548953Fu, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x0BADF00Du, 0x563BDEF1u, 20u, (ushort)0) }));
            WriteFakeLfm(adir, 3, new[] { "/11/" + new string('1', 62), BodyPartMasks.TablePath }, new[] { Encoding.ASCII.GetBytes("other"), table });
            string archSha = Hash(Path.Combine(adir, "archive_03.bin"));
            var baseRead = Lfm.Read(adir, BodyPartMasks.TablePath, 32);
            Check(() => baseRead != null && baseRead.SequenceEqual(table), "Lfm.Read finds and inflates a chunked zlib entry by path");

            string aliceZip = Path.Combine(temp, "mask-alice.zip");
            WriteZipDated(aliceZip, new[] { "nioh3modmanifest.json", "common/0x5548953F.g1m", "common/Alice SB X Nikke-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Alice SB X Nikke\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("ALICE"), Encoding.UTF8.GetBytes(aliceIni) },
                new DateTime(2026, 12, 6, 1, 37, 0));
            string newZip = Path.Combine(temp, "mask-new.zip");
            WriteZipDated(newZip, new[] { "nioh3modmanifest.json", "common/0x0BADF00D.g1m", "common/New-BodyPartMask.ini" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"New Outfit\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("NEW"),
                    Encoding.UTF8.GetBytes("[BodyPartMask]\nIndices=7\nShowRows=4,5\n") },
                new DateTime(2026, 12, 20, 12, 0, 0));
            var lib = new Library(g);
            var a = lib.ImportSkinPack(aliceZip);
            Check(() => a.Message.Contains("Replaces: Heir's Shinobi Garment / Shadowstep Vest / Thief's Cuirass (F)"),
                "Import says which armor an outfit replaces, worked out from its model hash (Alice -> Heir's Shinobi Garment F)");
            var n = lib.ImportSkinPack(newZip);
            var recs = RdbSkins.ReadAll(g);
            Check(() => recs.First(r => r.Slug == a.Slug).MaskEra == BodyPartMasks.EraLegacy && recs.First(r => r.Slug == n.Slug).MaskEra == BodyPartMasks.EraCurrent,
                "Import keeps the mask file date and records the row numbering (Dec 6 = old, Dec 20 = live)");

            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            string oa = OutfitOverlay.FileOf(g, "archive"), order31 = Path.Combine(oa, "lfm_order_31.bin");
            var over = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
            int aliceRow = 0x219 + shift;
            bool onlyAlice = over != null && over.Length == table.Length;
            if (onlyAlice)
                for (int i = 0; i < rows; i++)
                    if (BodyPartMasks.RowMask(over, i) != (i == aliceRow ? 0x7FFFFFFAu : BodyPartMasks.RowMask(table, i))) { onlyAlice = false; break; }
            Check(() => RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("mask 0x219 (pre-DLC2 numbering) -> row 0x" + aliceRow.ToString("X") + " (Heir's Shinobi Garment")),
                "Alice's mask row is chosen because it is the armor the outfit replaces (logged), not by file date");
            Check(() => File.Exists(order31) && File.Exists(Path.Combine(oa, "archive_31.bin")) && File.Exists(Path.Combine(oa, "load_inf_31.bin")) && onlyAlice
                && Hash(Path.Combine(adir, "archive_03.bin")) == archSha && Lfm.Read(adir, BodyPartMasks.TablePath, 31).SequenceEqual(table),
                "Enabling Alice puts LFM layer 31 in the overlay where only Heir's Shinobi Garment's row hides the body; the shipped archive is untouched");

            lib.Toggle(lib.Read().First(m => m.Name == n.ModName));
            over = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
            Check(() => BodyPartMasks.RowMask(over, aliceRow) == 0x7FFFFFFAu && BodyPartMasks.RowMask(over, 7) == (BodyPartMasks.RowMask(table, 7) & ~0x30u)
                && RdbSkins.LastMaskSync.LayerActive && RdbSkins.LastMaskSync.RowsChanged == 2,
                "Two outfits' masks combine in one layer (old-numbered Alice + live-numbered ShowRows)");

            {   // Body sub-tab overrides on a real bake: Auto = mod mask, Hide/Show flip exactly their bits, Reset restores the layer
                string arc31b = Path.Combine(oa, "archive_31.bin");
                byte[] autoLayer = File.ReadAllBytes(arc31b);
                uint row7 = BodyPartMasks.RowMask(over, 7);
                Check(() => !RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0) && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer),
                    "Body tab all Auto: nothing to save and the layer stays byte-identical to the mod's own masks");
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0);
                var o1 = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                var o2 = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
                var aRec2 = RdbSkins.LoadSkin(g, a.Slug);
                bool restSame2 = true;
                for (int i = 0; i < rows; i++)
                    if (i != aliceRow && BodyPartMasks.RowMask(o2, i) != BodyPartMasks.RowMask(over, i)) { restSame2 = false; break; }
                Check(() => BodyPartMasks.RowMask(o1, aliceRow) == 0x7FFFFFFFu && BodyPartMasks.RowMask(o2, aliceRow) == (0x7FFFFFFFu & ~0x24000u)
                    && (BodyPartMasks.RowMask(o2, aliceRow) ^ 0x7FFFFFFAu) == 0x24005u && BodyPartMasks.RowMask(o2, 7) == row7 && restSame2
                    && aRec2.BodyHide == 0x5u && aRec2.BodyShow == 0x24000u
                    && File.ReadAllText(Path.Combine(g, RdbSkins.SkinsFolder, a.Slug, RdbSkins.SkinManifestName)).Contains("\"bodyShow\":147456"),
                    "Body tab Hide hands + Show feet on Alice: only Alice's row changes, by exactly those bits; saved in the outfit's skin.json");
                var prevRunB = LiveBridge.GameRunningOverride;
                var prevEvB = LiveBridge.EventNameOverride;
                LiveBridge.GameRunningOverride = () => true;
                LiveBridge.EventNameOverride = "Local\\Nioh3ShrineSelftest-" + Guid.NewGuid().ToString("N");
                string outfitsDll = Path.Combine(g, "Mods", "Outfits", "Nioh3Outfits.dll"), engineIni = EngineLayout.At(g, "Nioh3Engine.ini");
                Directory.CreateDirectory(Path.GetDirectoryName(outfitsDll));
                File.WriteAllText(outfitsDll, "OUTFITS");
                Func<bool> refused = () => {
                    string busy = null;
                    try { RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0); } catch (IOException ex) { busy = ex.Message; }
                    return busy != null && busy.Contains("Close Nioh 3") && RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x5u;
                };
                byte[] iniBefore = File.Exists(engineIni) ? File.ReadAllBytes(engineIni) : null;
                // Windows tells a loaded DLL by its lock, Linux by the folder the running game was started from (made-up processes)
                var realGame = ForgePlatform.Game;
                string proc = Path.Combine(temp, "body-proc");
                Action<string> runsFrom = folder => {
                    if (ForgePath.Windows) return;
                    Directory.CreateDirectory(Path.Combine(proc, "4242"));
                    File.WriteAllText(Path.Combine(proc, "4242", "cmdline"), ForgePath.ToGame(folder) + "\\Nioh3.exe\0");
                    ForgePlatform.Game = new LinuxGameProcess(proc);
                };
                runsFrom(Path.Combine(temp, "another-game"));
                using (ForgePath.Windows ? new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, LiveBridge.EventNameOverride) : null) {  // Engine Fix is on; Linux has no such event
                    Check(() => refused(), "Engine Fix on, Outfits not loaded: body parts of an outfit that is On are refused while the game runs (nothing saved)");
                    runsFrom(g);
                    File.WriteAllText(engineIni, "[Mods]\r\nOutfits=0\r\n");
                    using (new FileStream(outfitsDll, FileMode.Open, FileAccess.Read, FileShare.Read))
                        Check(() => refused(), "Engine Fix on, Outfits loaded but switched off: refused as well");
                }
                File.WriteAllText(engineIni, "[Mods]\r\nEngineFix=0\r\nOutfits=1\r\n");
                // with the Outfits mod running (it watches the files) the change is saved to skin.json, the layer is not
                // touched while the game holds it, and the next Mod Forge start with the game closed bakes it (BodyPlan.Stale)
                string planPath = Path.Combine(g, BodyPlan.FileName);
                var planBaked = BodyPlan.ReadBaked(g);
                bool planOk = File.Exists(planPath) && planBaked != null && planBaked.ContainsKey(a.Slug) && planBaked[a.Slug][0] == 0x5u && planBaked[a.Slug][1] == 0x24000u
                    && !BodyPlan.Stale(g, RdbSkins.ReadAll(g));
                byte[] layerBefore = File.ReadAllBytes(arc31b);
                bool liveSaved = false;
                using (new FileStream(outfitsDll, FileMode.Open, FileAccess.Read, FileShare.Read)) {  // held like a loaded DLL
                    string why = "plan " + File.Exists(planPath) + " " + BodyPlan.LastError + " " + string.Join("|", RdbSkins.LastMaskSync.Notes) + " active " + RdbSkins.LastMaskSync.LayerActive + ", listening " + LiveBridge.IsLiveEventListening();
                    try { liveSaved = RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u | 0x04400000u, 0x24000u); }
                    catch (IOException ex) { Fail("Outfits running: the Body change was refused: " + ex.Message + " (" + why + ")"); }
                }
                if (iniBefore != null) File.WriteAllBytes(engineIni, iniBefore); else File.Delete(engineIni);
                ForgePlatform.Game = realGame;
                File.Delete(outfitsDll);  // the overlay is in the same folder
                bool staleWhileLive = BodyPlan.Stale(g, RdbSkins.ReadAll(g)) && File.ReadAllBytes(arc31b).SequenceEqual(layerBefore);
                LiveBridge.GameRunningOverride = () => false;
                RdbSkins.RefreshBodyMasksIfStale(g);
                var o2b = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
                bool rebaked = !BodyPlan.Stale(g, RdbSkins.ReadAll(g)) && BodyPartMasks.RowMask(o2b, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x04400005u, 0x24000u);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                LiveBridge.GameRunningOverride = prevRunB;
                LiveBridge.EventNameOverride = prevEvB;
                Check(() => planOk && liveSaved && staleWhileLive && rebaked && RdbSkins.LoadSkin(g, a.Slug).BodyHide == 0x5u,
                    "Engine Fix off, Outfits running: Body changes save to skin.json, which the Outfits mod applies live; the layer is rebaked at the next start with the game closed");

                AtWindow("body", temp, g);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);  // that window ends with Reset all
                BodyTabChecks(temp, g, a.Slug, aliceRow, autoLayer);

                // the same bake on a tidy install: our files in Nioh3Engine, the game's archive folder stays where it is
                string home = Path.Combine(g, EngineLayout.FolderName);
                Directory.CreateDirectory(Path.Combine(home, "Common"));
                File.WriteAllText(Path.Combine(home, "Common", "Core.dll"), "x");
                Action<string, string> moveOurs = (from, to) => {
                    foreach (string d in Directory.GetDirectories(from, "shrine-*")) Directory.Move(d, Path.Combine(to, Path.GetFileName(d)));
                    foreach (string f in Directory.GetFiles(from, "shrine-*")) File.Move(f, Path.Combine(to, Path.GetFileName(f)));
                };
                moveOurs(g, home);
                bool tidySaved = RdbSkins.SetBodyOverrides(g, a.Slug, 0x5u, 0x24000u);
                var o4 = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
                var tidyPlan = BodyPlan.ReadBaked(g);
                bool tidyOk = tidySaved && EngineLayout.Of(g).Tidy && File.Exists(Path.Combine(home, BodyPlan.FileName))
                    && Directory.GetFileSystemEntries(g, "shrine-*").Length == 0 && tidyPlan != null && tidyPlan[a.Slug][0] == 0x5u
                    && BodyPartMasks.RowMask(o4, aliceRow) == BodyRegions.Merge(0x7FFFFFFAu, 0x5u, 0x24000u);
                RdbSkins.SetBodyOverrides(g, a.Slug, 0, 0);
                moveOurs(home, g);
                Directory.Delete(home, true);
                Check(() => tidyOk && File.ReadAllBytes(arc31b).SequenceEqual(autoLayer) && !BodyPlan.Stale(g, RdbSkins.ReadAll(g)),
                    "Body tab on a tidy install: outfit, overrides and plan in Nioh3Engine, the layer in the game's archive folder");
            }

            var vEnter = VanillaLaunch.EnterVanillaMode(g);
            Check(() => vEnter.IsVanilla && !File.Exists(order31) && !File.Exists(Path.Combine(oa, "archive_31.bin")),
                "Vanilla mode removes the body mask layer");
            VanillaLaunch.RestoreMods(g);
            Check(() => File.Exists(order31), "Restoring mods brings the body mask layer back");

            // Confidence pass: what the layer was built from, game patch, damaged overlay, an install from before the overlay
            string arc31 = Path.Combine(oa, "archive_31.bin"), inf31 = Path.Combine(oa, "load_inf_31.bin"), listP = OutfitOverlay.FileOf(g, OutfitOverlay.ListName);
            var mg = OutfitOverlay.Read(g).First(x => x.Name == OutfitOverlay.MaskGroup);
            Check(() => mg.Bases.Select(b => b.Rel).SequenceEqual(new[] { "archive\\archive_03.bin", "archive\\lfm_order_03.bin" }) && mg.Files.Count == 3 && mg.Counts.Count == 1
                && !BodyPartMasks.NeedsRefresh(g) && !Directory.GetFiles(adir, "*_31.*").Any() && !Directory.GetFiles(adir, "shrine-*").Any(),
                "The mask layer's list names every archive file it was built from; nothing of ours lies in archive\\");
            byte[] layerBytes = File.ReadAllBytes(arc31);
            File.AppendAllText(Path.Combine(adir, "lfm_order_03.bin"), " ");
            bool patchSeen = BodyPartMasks.NeedsRefresh(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => patchSeen && !BodyPartMasks.NeedsRefresh(g) && File.Exists(order31), "A game archive change (patch) triggers a rebuild on Mod Forge start");
            File.Delete(order31);
            bool brokenSeen = BodyPartMasks.NeedsRefresh(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => brokenSeen && File.Exists(order31) && File.ReadAllBytes(arc31).SequenceEqual(layerBytes), "A missing overlay file is noticed and written again on the next start");
            Directory.CreateDirectory(Path.Combine(g, "mods", "shrine-" + a.Slug));
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => !Directory.Exists(Path.Combine(g, "mods", "shrine-" + a.Slug)) && File.Exists(order31), "The old mods\\shrine-* mask mirror is removed");
            // an older Mod Forge left the layer in the game's own archive\ (also paused by its loader): it is taken out, the overlay has it
            foreach (string stem in new[] { "lfm_order", "archive", "load_inf" }) File.Copy(Path.Combine(oa, stem + "_31.bin"), Path.Combine(adir, stem + "_31.bin" + (stem == "archive" ? ".stale" : "")));
            File.WriteAllText(Path.Combine(adir, BodyPartMasks.FingerprintFileName), "x");
            File.Delete(listP);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => !Directory.GetFiles(adir, "*_31.*").Any() && !Directory.GetFiles(adir, "shrine-*").Any() && File.Exists(order31) && File.Exists(listP),
                "A mask layer an older Mod Forge wrote into archive\\ is recognized by shape, removed, and served from the overlay");
            {   // Mod Forge started while the game runs: the overlay waits, an old Outfits tab file is still refreshed
                var prevRun = LiveBridge.GameRunningOverride;
                string tsvP = Path.Combine(g, OutfitWardrobe.FileName);
                File.WriteAllText(tsvP, "# outfit\tslug\tname\tsex\treplaces\titem-id:slot-key (hex)\n");
                File.Delete(order31);
                LiveBridge.GameRunningOverride = () => true;
                RdbSkins.RefreshBodyMasksIfStale(g);
                bool layerWaited = !File.Exists(order31), tsvKept = File.Exists(tsvP);
                LiveBridge.GameRunningOverride = prevRun;
                RdbSkins.RefreshBodyMasksIfStale(g);
                Check(() => layerWaited && tsvKept && File.Exists(order31),
                      "Mod Forge start while the game runs: the overlay is left for later, the Outfits tab file is refreshed in place (never deleted)");
                // an overlay without the one-mod-per-look mark (Linux Mod Forge): nothing offered while the game runs, re-baked at the next start
                string stP = OutfitOverlay.FileOf(g, OutfitOverlay.StateName);
                File.WriteAllText(stP, "{\"schema\":1,\"lookPlan\":0}");
                bool oldBake = !RdbSkins.BakedWithLookPlan(g);
                LiveBridge.GameRunningOverride = () => true;
                File.Delete(tsvP);
                RdbSkins.RefreshBodyMasksIfStale(g);
                bool noneOffered = !File.Exists(tsvP) || OutfitWardrobe.Parse(File.ReadAllText(tsvP)).All(o => !o.Checked);
                LiveBridge.GameRunningOverride = prevRun;
                RdbSkins.RefreshBodyMasksIfStale(g);
                Check(() => oldBake && noneOffered && RdbSkins.BakedWithLookPlan(g),
                      "An older bake (looks may mix two mods): the Outfits tab offers nothing from it, the next start with the game closed re-bakes");
            }
            VanillaLaunch.EnterVanillaMode(g);
            RdbSkins.RefreshBodyMasksIfStale(g);
            Check(() => !File.Exists(order31) && !File.Exists(arc31), "Mod Forge start never brings the mask layer back in vanilla mode");
            VanillaLaunch.RestoreMods(g);
            Check(() => File.Exists(order31), "Restoring mods after that brings it back");

            foreach (var m in lib.Read()) if (m.Enabled) lib.Toggle(m);
            Check(() => !File.Exists(order31) && !File.Exists(Path.Combine(oa, "archive_31.bin")) && !File.Exists(Path.Combine(oa, "load_inf_31.bin"))
                && Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32).SequenceEqual(table),
                "Turning the outfits off deletes layer 31: the game reads the shipped table again");

            {   // BodyPartMask v1.1 (Nexus 178): "Keys" = the row key; the plugin's own files ship next to it (layout only, fake bytes)
                const string templIni = "[BodyPartMask]\r\n\r\n\r\n; your mod - equipment key (preferred; F9 prints `key 0x...`)\r\n; Keys = AD3BEE82,54E3FB4F\r\nKeys = A1855FA1\r\n\r\n"
                    + "; your mod - equipment index (legacy; changes when container order changes)\r\n; Indices = 3C9,3C8\r\n; Indices = 3C9\r\n\r\n"
                    + "; hide all body meshes, remove ;\r\nHideRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n"
                    + "; show all body meshes, remove ;\r\n; ShowRows = 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\r\n\r\n; chest = 5\r\n; ShowRows = 5\r\n; HideRows = 5\r\n";
                const string plugIni = "[BodyPartMask]\r\n; Master switch.\r\nEnabled = 1\r\nLogIndices = 0\r\nToggleKey = F8\r\nCaptureKey = F9\r\n";
                var tr = BodyPartMasks.ParseIni(templIni);
                var kr = BodyPartMasks.ParseIni("[BodyPartMask]\nKeys = 0xAD3BEE82, 54e3fb4f ; two pieces\nKey=zz\nShowRows=5\n");
                Check(() => tr.Count == 1 && tr[0].Keys.SequenceEqual(new[] { 0xA1855FA1u }) && tr[0].Indices.Count == 0 && tr[0].Hide == 0x7FFFFFFFu
                      && kr.Count == 1 && kr[0].Keys.SequenceEqual(new[] { 0xAD3BEE82u, 0x54E3FB4Fu }) && kr[0].Show == 0x20u
                      && BodyPartMasks.ParseIni(plugIni).Count == 0,
                      "BodyPartMask v1.1: ParseIni reads Keys (hex, 0x, lower case, comments) without Indices; the plugin's settings ini has no rules");

                string[] plugNames = { "body.png", "BodyPartMask.dll", "BodyPartMask.ini", "Your-Mod-BodyPartMask.ini" };
                byte[][] plugData = { Encoding.ASCII.GetBytes("PNG"), Encoding.ASCII.GetBytes("MZ fake nioh3_plugin_initialize"), Encoding.UTF8.GetBytes(plugIni), Encoding.UTF8.GetBytes(templIni) };
                string plugZip = Path.Combine(temp, "BodyPartMask-v1.1 178 1.1 2026-12-16T14-26Z NFiWlYZOo.zip");
                WriteZipDated(plugZip, plugNames, plugData, new DateTime(2026, 12, 16, 14, 26, 0));
                string plugDir = Path.Combine(temp, "bpm-plugin-folder");
                Directory.CreateDirectory(plugDir);
                for (int i = 0; i < plugNames.Length; i++) File.WriteAllBytes(Path.Combine(plugDir, plugNames[i]), plugData[i]);
                bool plugIsPlug = BodyPartMasks.LooksLikePluginDrop(plugZip) && BodyPartMasks.LooksLikePluginDrop(plugDir)
                    && BodyPartMasks.LooksLikePluginDrop(Path.Combine(plugDir, "BodyPartMask.dll"));
                bool plugNotSkin = !lib.LooksLikeSkinPack(plugZip) && !lib.LooksLikeSkinPack(plugDir);
                string plugRefused = null;
                try { lib.ImportPluginPack(plugZip); } catch (IOException ex) { plugRefused = ex.Message; }
                Check(() => lib.LooksLikePluginPack(plugZip) && plugRefused == BodyPartMasks.PluginNotNeeded
                      && !File.Exists(Path.Combine(g, "plugins", "BodyPartMask.dll" + Library.Parked)) && !File.Exists(Path.Combine(g, "plugins", "BodyPartMask.dll"))
                      && !File.Exists(Path.Combine(g, "plugins", "Your-Mod-BodyPartMask.ini")),
                      "Dropping the BodyPartMask v1.1 plugin installs nothing and says Mod Forge applies masks itself");

                // An outfit using v1.1 Keys, shipping the plugin's files next to its own mask (the layout players copy)
                string kZip = Path.Combine(temp, "mask-keys.zip");
                WriteZipDated(kZip, new[] { "nioh3modmanifest.json", "common/0x0BADF00D.g1m", "common/Keyed-BodyPartMask.ini",
                                            "BodyPartMask.dll", "BodyPartMask.ini", "Your-Mod-BodyPartMask.ini", "body.png" },
                    new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Keyed Outfit\"}"), Encoding.ASCII.GetBytes("KEYED"),
                            Encoding.UTF8.GetBytes("[BodyPartMask]\r\nKeys = AD3BEE82,DEADBEEF\r\n; Indices = 3C9\r\nHideRows = 5,6\r\n"),
                            plugData[1], plugData[2], plugData[3], plugData[0] },
                    new DateTime(2026, 12, 17, 9, 0, 0));
                bool kSkin = lib.LooksLikeSkinPack(kZip) && !BodyPartMasks.LooksLikePluginDrop(kZip);
                var kr2 = lib.ImportSkinPack(kZip);
                var krec = RdbSkins.ReadAll(g).First(r => r.Slug == kr2.Slug);
                Check(() => plugIsPlug && plugNotSkin && kSkin && krec.BodyPartMasks.SequenceEqual(new[] { "Keyed-BodyPartMask.ini" })
                      && kr2.Message.Contains("BodyPartMask.dll (BodyPartMask plugin file") && !kr2.Message.Contains("unknown file type"),
                      "BodyPartMask v1.1 drop: the plugin alone is recognized (zip, folder, dll) and not a skin; an outfit bundling it imports with only its own mask");

                lib.Toggle(lib.Read().First(m => m.Name == kr2.ModName));
                over = Lfm.Read(SeenArchive(g), BodyPartMasks.TablePath, 32);
                int keyRow = 0x3C9 + shift, templRow = 0x3D3 + shift;
                bool restSame = over != null && over.Length == table.Length;
                if (restSame)
                    for (int i = 0; i < rows; i++)
                        if (i != keyRow && BodyPartMasks.RowMask(over, i) != BodyPartMasks.RowMask(table, i)) { restSame = false; break; }
                Check(() => restSame && BodyPartMasks.RowKey(over, keyRow) == 0xAD3BEE82u && BodyPartMasks.RowMask(over, keyRow) == (BodyPartMasks.RowMask(table, keyRow) | 0x60u)
                      && BodyPartMasks.RowMask(over, templRow) == BodyPartMasks.RowMask(table, templRow) && RdbSkins.LastMaskSync.RowsChanged == 1
                      && RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("key 0xDEADBEEF is not in this game version")),
                      "BodyPartMask v1.1 Keys bake into layer 31 on the keyed row whatever the numbering; the template's Keys=A1855FA1 never applies");
                lib.Toggle(lib.Read().First(m => m.Name == kr2.ModName));
                RdbSkins.DeleteSkin(g, kr2.Slug);
                Check(() => !File.Exists(order31), "Turning the keyed outfit off removes layer 31 again");
            }

            string foreign = Path.Combine(adir, "lfm_order_31.bin");
            File.WriteAllBytes(foreign, Encoding.ASCII.GetBytes("someone else's layer"));
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            Check(() => File.ReadAllText(foreign) == "someone else's layer" && !File.Exists(order31) && RdbSkins.LastMaskSync.Notes.Any(x => x.Contains("belongs to something else")),
                "A layer 31 that Mod Forge did not write is never overwritten");
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));
            File.Delete(foreign);

            // Two outfits for the same armor (Thief 2 Nier + Alice both ship 0x5548953F.g1m): the one turned On last wins,
            // not folder order; files the game does not have are named at import instead of silently skipped.
            string thiefZip = Path.Combine(temp, "mask-thief.zip");
            WriteZipDated(thiefZip, new[] { "nioh3modmanifest.json", "common/0x5548953F.g1m", "common/0x0DEAD000.g1ts" },
                new[] { Encoding.UTF8.GetBytes("{\"mod_name\":\"Thief Uniform\",\"common_files_dir\":\"common\"}"), Encoding.ASCII.GetBytes("THIEF"), Encoding.ASCII.GetBytes("GONE") },
                new DateTime(2026, 4, 4, 0, 0, 0));
            var th = lib.ImportSkinPack(thiefZip);
            Check(() => th.Message.Contains("Not in this game version (skipped): 0x0DEAD000.g1ts") && !a.Message.Contains("Not in this game version"),
                "Import names outfit files whose hash the game does not have (they cannot be placed)");
            lib.Toggle(lib.Read().First(m => m.Name == th.ModName));
            lib.Toggle(lib.Read().First(m => m.Name == a.ModName));   // Alice turned On last; its slug sorts first
            var bothRecs = RdbSkins.ReadAll(g);
            var thRec = bothRecs.First(r => r.Slug == th.Slug);
            var aRec = bothRecs.First(r => r.Slug == a.Slug);
            Func<string> managed = () => File.ReadAllText(OutfitOverlay.FileOf(g, OutfitOverlay.ListName));
            string stateAliceLast = managed();
            bool aliceOnly = aRec.Enabled && !thRec.Enabled;
            lib.Toggle(lib.Read().First(m => m.Name == th.ModName));   // now Thief is the later one
            var said = lib.LastDepChanges;
            var after = RdbSkins.ReadAll(g);
            string stateThiefLast = managed();
            string fa = "0x" + aRec.FdataHash.ToString("x8"), ft = "0x" + thRec.FdataHash.ToString("x8");
            Check(() => aliceOnly && after.First(r => r.Slug == th.Slug).Enabled && !after.First(r => r.Slug == a.Slug).Enabled
                && said.Count == 1 && said[0] == aRec.DisplayName + " turned off (same armor)"
                && stateAliceLast.IndexOf(ft) < 0 && stateAliceLast.IndexOf(fa) >= 0
                && stateThiefLast.IndexOf(fa) < 0 && stateThiefLast.IndexOf(ft) >= 0,
                "Two outfits replacing the same model: the one turned On last is shown, the other is turned off and named");
            foreach (var m in lib.Read()) if (m.IsSkin && m.Enabled) lib.Toggle(m);
        }

        // nioh3modmanifest.json features (one option folder per feature) + .g1ts streaming textures + skip notices
        static void SkinFeatureChecks(string temp) {
            string g = Path.Combine(temp, "FeatureGame");
            string pkg = Path.Combine(g, "package");
            Directory.CreateDirectory(pkg);
            File.WriteAllBytes(Path.Combine(g, "Nioh3.exe"), Encoding.ASCII.GetBytes("EXE"));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdb"), BuildFakeRdb(new[] {
                Tuple.Create(0x64777ECBu, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x2273EB58u, 0xAD57EBBAu, 20u, (ushort)0),
                Tuple.Create(0x0E05A298u, 0x563BDEF1u, 20u, (ushort)0), Tuple.Create(0x455E11A6u, 0xAD57EBBAu, 20u, (ushort)0),
                Tuple.Create(0x11111111u, 0x563BDEF1u, 20u, (ushort)0) }));
            string manifest = "{\"mod_manager_version\":\"1.0\",\"mod_name\":\"YoRHa Unofficial Ceremonial Attire\",\"common_files_dir\":\"common\","
                + "\"features\":[{\"name\":\"With Shoes?\",\"directory\":\"shoes\",\"optional\":false},{\"name\":\"Cape\",\"directory\":\"more\\\\cape\",\"optional\":true}]}";
            string zip = Path.Combine(temp, "yorha-test.zip");
            WriteZip(zip, new[] {
                    "YoRHa/nioh3modmanifest.json", "YoRHa/create.bat", "YoRHa/common/0x64777ECB.g1m", "YoRHa/common/0x2273EB58.g1ts", "YoRHa/common/0x22222222.xyz",
                    "YoRHa/shoes/no_shoes/0x0E05A298.g1m", "YoRHa/shoes/READ_MOD_DESCRIPTION/0x0E05A298.g1m", "YoRHa/shoes/READ_MOD_DESCRIPTION/0x455E11A6.g1ts",
                    "YoRHa/more/cape/long/0x11111111.g1m", "YoRHa/stray/0x33333333.g1m" },
                new[] { Encoding.UTF8.GetBytes(manifest), Encoding.ASCII.GetBytes("@echo off"), Encoding.ASCII.GetBytes("PAYLOAD_BODY"), Encoding.ASCII.GetBytes("PAYLOAD_TEX_STREAM"),
                    Encoding.ASCII.GetBytes("?"), Encoding.ASCII.GetBytes("PAYLOAD_BAREFOOT"), Encoding.ASCII.GetBytes("PAYLOAD_SHOES"), Encoding.ASCII.GetBytes("PAYLOAD_SHOE_TEX"),
                    Encoding.ASCII.GetBytes("PAYLOAD_CAPE"), Encoding.ASCII.GetBytes("PAYLOAD_STRAY") });
            var lib = new Library(g);
            Check(() => lib.LooksLikeSkinPack(zip), "A features-only outfit (nested folder, .g1ts textures) is recognized as a skin pack");
            var res = lib.ImportSkinPack(zip);
            var rec = RdbSkins.LoadSkin(g, res.Slug);
            Check(() => rec != null && rec.Features.Count == 2 && rec.Features[0].Options.SequenceEqual(new[] { "no_shoes", "READ_MOD_DESCRIPTION" })
                && rec.Features[0].Choice == "no_shoes" && rec.Features[1].Optional && rec.Features[1].Choice == "long",
                "Manifest features become per-skin choices (sorted option folders, first one picked by default)");
            Check(() => rec.AssetHashes.OrderBy(h => h).SequenceEqual(new[] { 0x0E05A298u, 0x11111111u, 0x2273EB58u, 0x64777ECBu }),
                "Only common_files_dir + one option per feature are used (.g1ts included, the other option and stray folders left out)");
            Check(() => res.Message.Contains("stray/0x33333333.g1m") && res.Message.Contains("0x22222222.xyz") && !res.Message.Contains("create.bat"),
                "Import notice lists files left out (outside the manifest folders, unknown asset types) instead of dropping them silently");

            lib.Toggle(lib.Read().First(m => m.Name == res.ModName));
            Func<string> fdataText = () => string.Join("|", Directory.GetFiles(OutfitOverlay.FileOf(g, "package"), "0x*.fdata").Select(f => Encoding.ASCII.GetString(File.ReadAllBytes(f))).ToArray());
            string baked = fdataText();
            Check(() => baked.Contains("PAYLOAD_BAREFOOT") && !baked.Contains("PAYLOAD_SHOES") && baked.Contains("PAYLOAD_TEX_STREAM") && baked.Contains("PAYLOAD_CAPE") && !baked.Contains("PAYLOAD_STRAY"),
                "Enabled outfit bakes common files (incl. .g1ts) + the chosen options only");

            RdbSkins.SetFeatureChoice(g, res.Slug, 0, "READ_MOD_DESCRIPTION");
            RdbSkins.SetFeatureChoice(g, res.Slug, 1, "");
            baked = fdataText();
            rec = RdbSkins.LoadSkin(g, res.Slug);
            Check(() => baked.Contains("PAYLOAD_SHOES") && baked.Contains("PAYLOAD_SHOE_TEX") && !baked.Contains("PAYLOAD_BAREFOOT") && !baked.Contains("PAYLOAD_CAPE")
                && rec.Features[0].Choice == "READ_MOD_DESCRIPTION" && rec.Features[1].Choice == "" && rec.AssetCount == 4,
                "Changing an option re-bakes the enabled outfit (other shoe model + its textures in, optional cape set to None)");
            bool refused = false;
            try { RdbSkins.SetFeatureChoice(g, res.Slug, 0, ""); } catch (IOException) { refused = true; }
            bool refused2 = false;
            try { RdbSkins.SetFeatureChoice(g, res.Slug, 0, "..\\..\\x"); } catch (IOException) { refused2 = true; }
            Check(() => refused && refused2 && RdbSkins.LoadSkin(g, res.Slug).Features[0].Choice == "READ_MOD_DESCRIPTION",
                "A required feature cannot be set to None, and only listed option folders are accepted");
            lib.Toggle(lib.Read().First(m => m.Name == res.ModName));
            Check(() => !Directory.Exists(OutfitOverlay.Dir(g)) && Directory.GetFiles(pkg, "0x*.fdata").Length == 0, "Turning the featured outfit Off removes its baked files");
        }
    }
}
