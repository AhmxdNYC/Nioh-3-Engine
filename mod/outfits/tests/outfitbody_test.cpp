// outfitbody_test.cpp - Outfits > Body page logic (outfitbody_calc.h), no game.
//   cl /nologo /EHsc /std:c++17 /W4 tests\outfitbody_test.cpp && outfitbody_test.exe
#include "../outfitbody_calc.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace outfitbody;

static int g_fail = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            printf("FAIL line %d: %s\n", __LINE__, #c);                  \
            ++g_fail;                                                    \
        }                                                                \
    } while (0)

// A plan as BodyPlan.Format writes it (the Selftest "Body plan" case): outfit m has a mask rule on row 0 (hide 7FFFFFFA)
// with overrides hide hands + show feet; outfit n has no mask and replaces rows 0 + 1 with knees hidden; plain = no rows.
static const char* kPlan =
    "# Nioh 3 Mod Forge: outfit body parts\n"
    "v\t1\n"
    "region\tneck\tNeck\tTorso\t00000010\n"
    "region\tchest\tChest & upper back\tTorso\t00000020\n"
    "region\thands\tHands\tArms\t00000005\n"
    "region\twrists\tWrists\tArms\t0000000a\n"
    "region\tknees\tKnees\tLegs\t04400000\n"
    "region\tfeet\tFeet\tLegs\t00024000\n"
    "region\tbit7\tOther (bit 7)\tAdvanced\t00000080\n"
    "skin\tm\tAlice SB X Nikke\t00000005\t00024000\t7ffffffa\t00000000\n"
    "op\tm\t0\taaaa0001\t7ffffffa\t00000000\n"
    "skin\tn\tYoRHa Uniform\t04400000\t00000000\t00000000\t00000000\n"
    "op\tn\t0\taaaa0001\t00000000\t00000000\n"
    "op\tn\t1\taaaa0002\t00000000\t00000000\n"
    "skin\tplain\tPlain\t00000000\t00000000\t00000000\t00000000\n"
    "row\t0\taaaa0001\t00003ff0\t7ffdbfff\n"
    "row\t1\taaaa0002\t00000000\t04400000\n";

static std::vector<uint8_t> Table(const std::vector<std::pair<uint32_t, uint32_t>>& rows) {
    std::vector<uint8_t> t(8 + rows.size() * 20, 0);
    const uint32_t magic = kTableMagic, n = (uint32_t)rows.size();
    memcpy(&t[0], &magic, 4);
    memcpy(&t[4], &n, 4);
    for (size_t i = 0; i < rows.size(); ++i) {
        memcpy(&t[8 + i * 20], &rows[i].first, 4);
        memcpy(&t[8 + i * 20 + 8], &rows[i].second, 4);
    }
    return t;
}

int main() {
    static Plan p;
    CHECK(ParsePlan(kPlan, p));
    CHECK(p.nRegions == 7 && p.nSkins == 3 && p.nOps == 3 && p.nRows == 2);
    CHECK(!strcmp(p.region[1].name, "Chest & upper back") && p.region[6].Advanced() && !p.region[0].Advanced());
    CHECK(p.skin[0].hide == 5 && p.skin[0].show == 0x24000 && p.skin[1].nOps == 2 && p.skin[2].nOps == 0 && !HasRows(p.skin[2]));
    // the baked column replays exactly (BodyPartMasks.Apply order: m's rule, m's overrides, then n's overrides)
    CHECK(SelfConsistent(p) && Changes(p));
    uint32_t v[kMaxRows];
    Compute(p, false, v);
    CHECK(v[0] == 0x7FFDBFFFu && v[1] == 0x04400000u);
    CHECK(v[0] == Merge(Merge((0x3FF0u | 0x7FFFFFFAu), 5, 0x24000), 0x04400000u, 0));

    // modes: Hide / Show flip exactly the region's bits; Auto keeps the mod's mask
    const Region& hands = p.region[2];
    const Region& feet = p.region[5];
    uint32_t h = 0, s = 0;
    SetMode(hands, kHide, h, s);
    SetMode(feet, kShow, h, s);
    CHECK(h == 5 && s == 0x24000 && ModeOf(hands, h, s) == kHide && ModeOf(feet, h, s) == kShow && ModeOf(p.region[0], h, s) == kAuto);
    SetMode(hands, kShow, h, s);
    CHECK(h == 0 && s == 0x24005 && ModeOf(hands, h, s) == kShow);
    SetMode(hands, kAuto, h, s);
    CHECK(h == 0 && s == 0x24000);
    for (uint32_t m : {0u, 0x7FFFFFFAu, 0xFFFFFFFFu, 0x12345678u}) {
        CHECK(Merge(m, 0, 0) == m);
        for (int i = 0; i < p.nRegions; ++i) {
            uint32_t hh = 0, ss = 0;
            SetMode(p.region[i], kHide, hh, ss);
            CHECK((Merge(m, hh, ss) ^ m) == (p.region[i].bits & ~m));
            hh = ss = 0;
            SetMode(p.region[i], kShow, hh, ss);
            CHECK((Merge(m, hh, ss) ^ m) == (p.region[i].bits & m));
        }
    }
    CHECK(Merge(5, 5, 5) == 0);  // Show beats Hide on a clash (BodyRegions.Normalize)
    {   // On / Off: what the row shows now, and a change taken back leaves no override
        Region r; r.bits = 5;
        Skin k;
        Auto shown, hidden, part;
        hidden.all = hidden.any = 0xFF; part.all = 1; part.any = 5;
        CHECK(RegionOn(r, k, shown) && !RegionOn(r, k, hidden) && RegionOn(r, k, part) && RegionPart(r, k, part) && !RegionPart(r, k, shown));
        CHECK(ModeFor(r, false, shown) == kHide && ModeFor(r, true, shown) == kAuto && ModeFor(r, true, hidden) == kShow && ModeFor(r, false, hidden) == kAuto);
        CHECK(ModeFor(r, true, part) == kShow && ModeFor(r, false, part) == kHide);
        k.hide = 5; CHECK(!RegionOn(r, k, shown) && !RegionOn(r, k, part));
        k.hide = 0; k.show = 5; CHECK(RegionOn(r, k, hidden) && !RegionPart(r, k, part));
    }

    // a changed override recomputes only the rows the outfit owns; back to the baked overrides = baked rows
    p.skin[1].hide = 0;
    Compute(p, false, v);
    CHECK(v[0] == 0x7FFDBFFFu && v[1] == 0 && Differs(p.skin[1]));
    p.skin[1].hide = 0x04400000u;
    Compute(p, false, v);
    CHECK(v[0] == p.rows[0].baked && v[1] == p.rows[1].baked && !Differs(p.skin[1]));

    // bad plans are refused
    static Plan q;
    CHECK(!ParsePlan("v\t2\nregion\tneck\tNeck\tTorso\t10\n", q));
    CHECK(!ParsePlan(std::string(kPlan).replace(std::string(kPlan).find("row\t1\taaaa0002"), 15, "row\t1\tbbbb0002").c_str(), q));  // op key != row key
    CHECK(!ParsePlan("v\t1\nregion\tneck\tNeck\tTorso\t10\nskin\ta\tA\t0\t0\t0\t0\nskin\tb\tB\t0\t0\t0\t0\nop\ta\t0\t1\t0\t0\nop\tb\t1\t2\t0\t0\n"
                     "op\ta\t2\t3\t0\t0\nrow\t0\t1\t0\t0\nrow\t1\t2\t0\t0\nrow\t2\t3\t0\t0\n", q));  // ops of a split up
    CHECK(ParsePlan("v\t1\r\nregion\tneck\tNe\xC3\xA9k\tTorso\t10\r\n", q) && !strcmp(q.region[0].name, "Ne?k"));  // CRLF + UTF-8
    static Plan c;
    CHECK(ParsePlan(std::string(kPlan).replace(std::string(kPlan).find("7ffdbfff"), 8, "7ffdbffe").c_str(), c) && !SelfConsistent(c));

    // skin.json: read / replace / add (JavaScriptSerializer output)
    const std::string j1 = "{\"slug\":\"alice\",\"name\":\"Alice\",\"enabled\":true,\"bytes\":123,\"bodyHide\":5,\"bodyShow\":147456}";
    uint32_t rh = 0, rs = 0;
    CHECK(ReadOverrides(j1, rh, rs) && rh == 5 && rs == 147456);
    const std::string j2 = WriteOverrides(j1, 0x04400005u, 0);
    CHECK(j2 == "{\"slug\":\"alice\",\"name\":\"Alice\",\"enabled\":true,\"bytes\":123,\"bodyHide\":71303173,\"bodyShow\":0}");
    const std::string j0 = "{\"slug\":\"old\",\"bytes\":1}\n";
    uint32_t oh = 9, os = 9;
    CHECK(ReadOverrides(j0, oh, os) && oh == 0 && os == 0);
    const std::string j3 = WriteOverrides(j0, 0xFFFFFFFFu, 0);
    CHECK(j3 == "{\"slug\":\"old\",\"bytes\":1,\"bodyHide\":4294967295,\"bodyShow\":0}\n");
    CHECK(ReadOverrides(j3, oh, os) && oh == 0xFFFFFFFFu && os == 0);
    CHECK(WriteOverrides("{\"name\":\"x\"}", 1, 0).empty() && WriteOverrides("{\"slug\":\"x\",\"bodyHide\":\"5\"}", 1, 0).empty());
    CHECK(WriteOverrides(j1, 5, 5) == "{\"slug\":\"alice\",\"name\":\"Alice\",\"enabled\":true,\"bytes\":123,\"bodyHide\":0,\"bodyShow\":5}");

    // the table in memory: every plan row by key, holding baked (or what we wrote)
    auto t = Table({{0xAAAA0001u, 0x7FFDBFFFu}, {0xAAAA0002u, 0x04400000u}, {0xCCCC0003u, 7}});
    CHECK(TableCount(t.data()) == 0);  // fewer than 16 rows is not the table
    std::vector<std::pair<uint32_t, uint32_t>> big = {{0xAAAA0001u, 0x7FFDBFFFu}, {0xAAAA0002u, 0x04400000u}};
    for (int i = 0; i < 20; ++i) big.push_back({0xD0000000u + i, 0});
    t = Table(big);
    CHECK(TableCount(t.data()) == 22 && RowKey(t.data(), 1) == 0xAAAA0002u && RowMask(t.data(), 0) == 0x7FFDBFFFu);
    CHECK(CheckTable(p, t.data(), 22, nullptr, nullptr) == -1);
    uint32_t wrote[kMaxRows] = {};
    bool have[kMaxRows] = {};
    const uint32_t zero = 0;
    memcpy(&t[8 + 20 + 8], &zero, 4);  // row 1 now 0: not baked, not ours
    CHECK(CheckTable(p, t.data(), 22, wrote, have) == 1);
    have[1] = true;
    wrote[1] = 0;
    CHECK(CheckTable(p, t.data(), 22, wrote, have) == -1);  // it is what we wrote
    CHECK(CheckTable(p, t.data(), 1, wrote, have) == 1);    // row past the table
    const uint32_t other = 0x12345678u;
    memcpy(&t[8], &other, 4);
    CHECK(CheckTable(p, t.data(), 22, wrote, have) == 0);  // key changed (another game version / layer)

    // the code site + lookup bytes as in both dumps (2FF5E8 -> 300CF8)
    const uint8_t site[] = {0x8B, 0x91, 0xF8, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x0D, 0x4B, 0xD0, 0x5E, 0x04, 0x48, 0x8B, 0x49, 0x60,
                            0xE8, 0xFA, 0x16, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0x48, 0x01, 0x00, 0x00, 0x8B, 0x70, 0x08};
    MaskSite ms;
    CHECK(DecodeMaskSite(site, 0x2FF5E8, ms) && ms.dir == 0x48EC640 && ms.tableOff == 0x60 && ms.keyOff == 0x1F8 && ms.lookup == 0x300CF8 &&
          ms.maskOff == 8);
    uint8_t bad[sizeof site];
    memcpy(bad, site, sizeof site);
    bad[33] = 0x0C;
    CHECK(!DecodeMaskSite(bad, 0x2FF5E8, ms));
    const uint8_t look[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49, 0x20, 0xE8, 0x66, 0xD8, 0x1C, 0x00,
                            0x48, 0x8B, 0x13, 0x3B, 0x42, 0x04, 0x73, 0x14, 0x8B, 0xC0, 0x48, 0x8D, 0x04, 0x80, 0x48, 0x8D, 0x40, 0x02,
                            0x48, 0x8D, 0x04, 0x82};
    CHECK(LookupOk(look));
    uint8_t look2[sizeof look];
    memcpy(look2, look, sizeof look);
    look2[31] = 0x40;  // rax*2: another row size
    CHECK(!LookupOk(look2));

    printf("outfitbody_test: %s\n", g_fail ? "FAIL" : "all ok");
    return g_fail ? 1 : 0;
}
