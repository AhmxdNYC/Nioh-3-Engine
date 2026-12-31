// outfits_tables_test.cpp - the Outfits tab's piece validator / resolver (outfits_core.h) on the REAL game tables
// (extracted from the install by tests/test_outfit_tables.py; same bytes the game has in memory):
//   * all 7 installed outfits (tests/fixtures/outfits7.tsv, written by Mod Forge's OutfitWardrobe) resolve from their
//     looks to items that pass every check for BOTH sexes; YoRHa -> Thief's Gauntlets / Greaves, never Kusarigama Master
//   * the test6 picks (Kusarigama Master, content pack 11) are refused; an outfit made only of them shows those pieces as
//     "can't show"
//   * fuzz: random / garbage item ids, slots, looks, tsv text and table bytes never pass unless an independent oracle agrees,
//     and never read out of bounds
//   usage: outfits_tables_test <items.bin> <equip.bin> <outfits.tsv>
#include "../outfitany_calc.h"
#include "../outfits_core.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace outfits;

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

static std::vector<uint8_t> ReadAll(const char* p) {
    std::vector<uint8_t> b;
    if (FILE* f = std::fopen(p, "rb")) {
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
        std::fclose(f);
    }
    return b;
}

// Oracle: the same rules written independently (row structs + std::set), used to cross-check CheckItem.
struct Oracle {
    std::vector<std::vector<uint32_t>> items, equip;
    bool Ok(uint16_t id, uint16_t slot) const {
        static const uint32_t code[] = {0x0DF9, 0x1F, 0x2B2F, 0x20, 0x07B7, 0x21, 0x403B, 0x22, 0x09A9, 0x23};
        uint32_t want = 0;
        for (int i = 0; i < 10; i += 2)
            if (code[i] == slot) want = code[i + 1];
        if (!want || !id) return false;
        std::vector<size_t> hit;
        for (size_t i = 0; i < items.size(); ++i)
            if ((items[i][84] >> 16) == id) hit.push_back(i);
        if (hit.size() != 1) return false;
        const auto& r = items[hit[0]];
        if (r[24] != slot) return false;
        for (int col : {47, 48}) {
            std::vector<size_t> e;
            for (size_t i = 0; i < equip.size(); ++i)
                if (equip[i][0] == r[col] && r[col]) e.push_back(i);
            if (e.size() != 1) return false;
            const auto& q = equip[e[0]];
            if (q[16] != 0 || q[15] == 0 || q[1] != want) return false;
        }
        return true;
    }
};

int main(int argc, char** argv) {
    if (argc < 4) {
        std::printf("usage: outfits_tables_test items.bin equip.bin outfits.tsv\n");
        return 2;
    }
    const std::vector<uint8_t> ib = ReadAll(argv[1]), eb = ReadAll(argv[2]), tb = ReadAll(argv[3]);
    CHECK(ib.size() > 8 && eb.size() > 8 && !tb.empty());
    if (g_fail) return 1;
    Tables t;
    t.nItems = TableCount(ib.data());
    t.nEquip = TableCount(eb.data());
    CHECK(t.nItems && t.nEquip && ib.size() == 8 + (size_t)t.nItems * kItemStride && eb.size() == 8 + (size_t)t.nEquip * kEquipStride);
    t.items = ib.data() + 8;
    t.equip = eb.data() + 8;
    CHECK(TablesCrossCheck(t));
    std::printf("tables: %u items, %u equip rows\n", t.nItems, t.nEquip);

    Oracle orc;
    for (uint32_t i = 0; i < t.nItems; ++i) {
        orc.items.emplace_back(kItemWords);
        memcpy(orc.items.back().data(), t.items + (size_t)i * kItemStride, kItemStride);
    }
    for (uint32_t i = 0; i < t.nEquip; ++i) {
        orc.equip.emplace_back(kEquipWords);
        memcpy(orc.equip.back().data(), t.equip + (size_t)i * kEquipStride, kEquipStride);
    }

    // the test6 crash items and their safe twins
    CHECK(!strcmp(CheckItem(t, 0xBDC7, 0x07B7), "item's look is not base-game content"));
    CHECK(!strcmp(CheckItem(t, 0xBC5E, 0x09A9), "item's look is not base-game content"));
    CHECK(!CheckItem(t, 0xF36F, 0x07B7)[0] && !CheckItem(t, 0xD355, 0x09A9)[0]);
    CHECK(CheckItem(t, 0xF36F, 0x09A9)[0] != 0);  // right item, wrong slot
    CHECK(CheckItem(t, 0, 0x07B7)[0] != 0 && CheckItem(t, 0xF36F, 0x1234)[0] != 0);

    // test7's file (no per-look check): nothing is worn from it, whatever it lists (the test7 YoRHa crash file)
    std::string text(tb.begin(), tb.end());
    Outfit list[kMaxOutfits];
    const int n = ParseList(text.c_str(), list, kMaxOutfits);
    CHECK(n == 8);
    for (int i = 0; i < n; ++i) {
        CHECK(!list[i].checked);
        const Resolved r = ResolveOutfit(t, list[i]);
        CHECK(r.n == 0);
    }
    // Mod Forge LookPlan output for YoRHa Uniform (Thief 2 Nier, turned on first) + Alice SB X Nikke and the other five
    // (tests/fixtures/outfits8_thief2nier_alice.tsv, written by OutfitWardrobe.BuildList on the real install)
    const std::vector<uint8_t> t8 = ReadAll(argc > 4 ? argv[4] : "");
    CHECK(!t8.empty());
    std::string text8(t8.begin(), t8.end());
    Unsafe bad;
    const int n8 = ParseList(text8.c_str(), list, kMaxOutfits, &bad);
    CHECK(n8 == 7 && bad.n == 2 && bad.Has(0xDED945F9) && bad.Has(0x695AD2CF) && !bad.all);
    auto lookOf = [&](uint16_t id, int col) -> uint32_t {
        for (uint32_t r = 0; r < t.nItems; ++r)
            if ((uint16_t)(TW(t.items, kItemStride, r, kItemId) >> 16) == id) {
                const int e = FindEquip(t, TW(t.items, kItemStride, r, col));
                return e < 0 ? 0 : TW(t.equip, kEquipStride, (uint32_t)e, kEquipLook);
            }
        return 0;
    };
    int pieces = 0;
    for (int i = 0; i < n8; ++i) {
        CHECK(list[i].checked);
        const Resolved r = ResolveOutfit(t, list[i], &bad);
        std::printf("%-36s", list[i].slug);
        for (int k = 0; k < r.n; ++k) {
            std::printf(" %s=%04x", SlotName(r.p[k].slot), r.p[k].id);
            CHECK(!CheckItem(t, r.p[k].id, r.p[k].slot)[0] && orc.Ok(r.p[k].id, r.p[k].slot));  // both sexes' rows checked
            CHECK(!bad.Has(lookOf(r.p[k].id, kItemMale)) && !bad.Has(lookOf(r.p[k].id, kItemFemale)));  // never a mixed look
            bool listed = false;  // and only a look Mod Forge says this outfit shows whole
            for (int j = 0; j < list[i].nl; ++j)
                listed |= list[i].look[j].slot == r.p[k].slot &&
                          (list[i].look[j].key == lookOf(r.p[k].id, kItemMale) || list[i].look[j].key == lookOf(r.p[k].id, kItemFemale));
            CHECK(listed);
            ++pieces;
        }
        for (int k = 0; k < r.nMiss; ++k) std::printf(" %s=can't show", SlotName(r.miss[k]));
        std::printf("%s%s\n", list[i].note[0] ? "  | " : "", list[i].note);
        CHECK(r.nMiss == 0);
        if (!strcmp(list[i].slug, "yorha-uniform")) {
            // body: Alice's (turned on later); arms / legs: files the game lacks -> unsafe; only the waist is YoRHa's whole
            CHECK(r.n == 1 && r.p[0].slot == 0x403B && r.p[0].id == 0x1CF2 && strstr(list[i].note, "Alice SB X Nikke"));
        }
        if (!strcmp(list[i].slug, "alice-sb-x-nikke")) CHECK(r.n == 4);
        if (!strcmp(list[i].slug, "2b-kaine")) CHECK(r.n == 1 && strstr(list[i].note, "Moutan Peony"));
    }
    CHECK(pieces >= 15);
    // show on any armor (outfitany_calc.h), native outfits (this file) and outfits converted from Nioh 2 (the looks of the armor that the
    // converter puts Okatsu, the twin-tails and Feixue on; launcher/shrine/armor_models.tsv.gz): each piece resolves for a woman to an item
    // that shows exactly the outfit's look on her, and for a man to none, these are all women's outfits
    {
        std::vector<outfitany::ItemLook> items;
        outfitany::ListItems(t, items);
        CHECK(items.size() > 500);
        static const char* const kNioh2 =
            "outfit\tokatsu\tOkatsu (from Nioh 2)\tF\tr\t\t0df9:4f8b8045,2b2f:cfe9a49b,07b7:29cfb6d1,403b:83484049,09a9:c007d288\tlooks-checked\t\n"
            "outfit\ttwintails\tTwin-Tails (from Nioh 2)\tF\tr\t\t0df9:4f8b8045\tlooks-checked\t\n"
            "outfit\tfeixue\tFeixue (from Nioh 2)\tF\tr\t\t0df9:4f8b8045,2b2f:cfe9a49b,07b7:c150dd0b,403b:609a8a30,09a9:c007d288\tlooks-checked\t\n";
        Outfit two[3];
        CHECK(ParseList(kNioh2, two, 3) == 3);
        int shown = 0, alt = 0;
        for (int i = 0; i < n8 + 3; ++i) {
            const Outfit& o = i < n8 ? list[i] : two[i - n8];
            const Unsafe* u = i < n8 ? &bad : nullptr;
            std::printf("any armor: %-34s", o.slug);
            for (int g = 0; g < 5; ++g) {
                const uint16_t id = outfitany::ItemFor(t, items, o, g, outfitany::kFemale, u);
                CHECK(!outfitany::ItemFor(t, items, o, g, outfitany::kMale, u));
                CHECK((id != 0) == PieceWearable(o, g));
                if (!id) continue;
                bool its = false;
                for (int j = 0; j < o.nl; ++j) its |= o.look[j].slot == kArmorKeys[g] && o.look[j].key == lookOf(id, kItemFemale);
                CHECK(its && orc.Ok(id, kArmorKeys[g]));
                const uint32_t other = TW(t.items, kItemStride, (uint32_t)FindItem(t, id), kItemFemale + 2);
                alt += other && other != 0xFFFFFFFFu;
                std::printf(" %s=%04x", SlotName(kArmorKeys[g]), id);
                ++shown;
            }
            std::printf("\n");
        }
        std::printf("any armor: %d pieces shown, %d of them have a second form\n", shown, alt);
        CHECK(shown == pieces + 11);
    }
    // the test7 crash pieces themselves: Thief's Gauntlets / Greaves are refused once their F look is unsafe
    {
        Outfit y{};
        snprintf(y.slug, sizeof y.slug, "y");
        y.checked = true;
        y.look[y.nl++] = Look{0x07B7, 0xDED945F9};
        y.look[y.nl++] = Look{0x09A9, 0x695AD2CF};
        const Resolved free = ResolveOutfit(t, y);
        CHECK(free.n == 2);
        const Resolved held = ResolveOutfit(t, y, &bad);
        CHECK(held.n == 0 && held.nMiss == 2);
        Unsafe all;
        all.all = true;
        y.look[0] = Look{0x07B7, 0xD330CE99};
        CHECK(ResolveOutfit(t, y, &all).n == 0);
        y.checked = false;
        CHECK(ResolveOutfit(t, y).n == 0);
    }

    // fuzz 1: random ids / slots: CheckItem passes exactly when the oracle does (checked on every pass, sampled on fails)
    std::mt19937 rng(12345);
    const uint16_t slots[] = {0x0DF9, 0x2B2F, 0x07B7, 0x403B, 0x09A9, 0x0000, 0x72B1, 0xFFFF};
    int passes = 0, sampled = 0;
    for (int i = 0; i < 200000; ++i) {
        const uint16_t id = (uint16_t)rng(), slot = slots[rng() % 8];
        const bool ok = !CheckItem(t, id, slot)[0];
        if (ok) {
            ++passes;
            CHECK(orc.Ok(id, slot));
        } else if (rng() % 200 == 0) {
            ++sampled;
            CHECK(!orc.Ok(id, slot));
        }
    }
    // every real armor id in its own slot: validator == oracle
    int agree = 0, okAll = 0;
    for (uint32_t r = 0; r < t.nItems; ++r) {
        const uint16_t id = (uint16_t)(TW(t.items, kItemStride, r, kItemId) >> 16);
        const uint16_t slot = (uint16_t)TW(t.items, kItemStride, r, kItemSlot);
        if (!IsArmorKey(slot) || !id) continue;
        const bool a = !CheckItem(t, id, slot)[0], b = orc.Ok(id, slot);
        agree += a == b;
        okAll += a;
        CHECK(a == b);
    }
    std::printf("fuzz: %d random passes (all confirmed), %d random fails sampled; real armor %d agree, %d wearable\n", passes, sampled,
                agree, okAll);

    // fuzz 2: random looks + hints -> whatever resolves is safe
    for (int i = 0; i < 300; ++i) {
        Outfit o;
        snprintf(o.slug, sizeof o.slug, "fuzz%d", i);
        o.nl = 1 + (int)(rng() % 6);
        for (int k = 0; k < o.nl; ++k) {
            const uint32_t row = rng() % t.nEquip;
            o.look[k].slot = slots[rng() % 5];
            o.look[k].key = rng() % 3 ? TW(t.equip, kEquipStride, row, kEquipLook) : (uint32_t)rng();
        }
        o.n = (int)(rng() % 4);
        for (int k = 0; k < o.n; ++k) o.p[k] = Pick{(uint16_t)rng(), slots[rng() % 8]};
        const Resolved r = ResolveOutfit(t, o);
        for (int k = 0; k < r.n; ++k) CHECK(orc.Ok(r.p[k].id, r.p[k].slot));
    }

    // fuzz 3: garbage tables (right sizes, random bytes, with or without a valid header) never cross-check / never pass
    for (int i = 0; i < 40; ++i) {
        std::vector<uint8_t> gi(8 + 300 * kItemStride), ge(8 + 200 * kEquipStride);
        for (auto& c : gi) c = (uint8_t)rng();
        for (auto& c : ge) c = (uint8_t)rng();
        if (i & 1) {
            const uint32_t m = kTableMagic, ni = 300, ne = 200;
            memcpy(gi.data(), &m, 4); memcpy(gi.data() + 4, &ni, 4);
            memcpy(ge.data(), &m, 4); memcpy(ge.data() + 4, &ne, 4);
        }
        Tables g;
        g.nItems = TableCount(gi.data());
        g.nEquip = TableCount(ge.data());
        g.items = gi.data() + 8;
        g.equip = ge.data() + 8;
        CHECK(!TablesCrossCheck(g));
        for (int k = 0; k < 500; ++k) CHECK(CheckItem(g, (uint16_t)rng(), slots[rng() % 5])[0] != 0);
    }
    // fuzz 4: garbage tsv text never yields an unsafe pick
    for (int i = 0; i < 2000; ++i) {
        std::string s = "outfit\t";
        const int len = (int)(rng() % 200);
        for (int k = 0; k < len; ++k) s += "0123456789abcdef:,\t\nxF"[rng() % 22];
        Outfit o[4];
        const int m = ParseList(s.c_str(), o, 4);
        for (int k = 0; k < m; ++k) {
            const Resolved r = ResolveOutfit(t, o[k]);
            for (int j = 0; j < r.n; ++j) CHECK(orc.Ok(r.p[j].id, r.p[j].slot));
        }
    }
    // fuzz 5: checked lines with random real look keys + random unsafe lists: every pick is safe, listed, never unsafe
    {
        std::vector<uint32_t> keys;
        for (uint32_t e = 0; e < t.nEquip; ++e) keys.push_back(TW(t.equip, kEquipStride, e, kEquipLook));
        const char* slotHex[] = {"0df9", "2b2f", "07b7", "403b", "09a9"};
        int worn = 0;
        for (int i = 0; i < 3000; ++i) {
            std::string s = "outfit\tz\tZ\tF\tr\t\t";
            const int nl = 1 + (int)(rng() % 6);
            for (int k = 0; k < nl; ++k) {
                char b[24];
                snprintf(b, sizeof b, "%s%s:%08x", k ? "," : "", slotHex[rng() % 5], keys[rng() % keys.size()]);
                s += b;
            }
            s += "\tlooks-checked\tn\nunsafe\t";
            const int nu = (int)(rng() % 40);
            for (int k = 0; k < nu; ++k) {
                char b[16];
                snprintf(b, sizeof b, "%s%08x", k ? "," : "", keys[rng() % keys.size()]);
                s += b;
            }
            s += "\n";
            Outfit o[2];
            Unsafe u;
            CHECK(ParseList(s.c_str(), o, 2, &u) == 1 && o[0].checked);
            const Resolved r = ResolveOutfit(t, o[0], &u);
            for (int j = 0; j < r.n; ++j) {
                CHECK(orc.Ok(r.p[j].id, r.p[j].slot));
                CHECK(!u.Has(lookOf(r.p[j].id, kItemMale)) && !u.Has(lookOf(r.p[j].id, kItemFemale)));
                ++worn;
            }
        }
        std::printf("fuzz 5: %d pieces worn from random checked lines, none with an unsafe look\n", worn);
        CHECK(worn > 100);
    }
    std::printf("outfits_tables_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
