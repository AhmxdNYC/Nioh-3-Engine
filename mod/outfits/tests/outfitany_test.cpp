// outfitany_test.cpp - "Show on any armor" (outfitany_calc.h): the real 3.00.02 bytes decode, a piece needs a look for the sex it is shown on,
// who wins a slot, and which words change.
#define _CRT_SECURE_NO_WARNINGS
#include "../outfitany_calc.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace outfitany;
using namespace outfits;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static void Put(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
static int Sig(uint8_t* p, const char* s) {
    int n = 0;
    for (; *s; s += 3) {
        const char h[3] = {s[0], s[1], 0};
        p[n++] = s[0] == '?' ? 0 : (uint8_t)strtoul(h, nullptr, 16);
        if (!s[2]) break;
    }
    return n;
}

static void TestDecode() {
    static uint8_t m[0x1000];
    uint8_t *fill = m + 0x100, *fn = m + 0x200, *copy = m + 0x31D, *words = m + 0x500, *sex = m + 0x600;
    CHECK(Sig(fill, kFillSig) == 58 && Sig(copy, kCopySig) == 48 && Sig(words, kWordsSig) == 46 && Sig(sex, kSexSig) == 56);
    StateSite st;
    st.global = (uintptr_t)m + 0x800;
    st.off = 0x23F9F0;
    auto good = [&] {
        Put(fill + 44, 0x590); Put(fill + 49, (uint32_t)(fn - (fill + 53)));
        Put(copy + 6, 0x1F00); Put(copy + 30, (uint32_t)(m + 0x800 - (copy + 34))); Put(copy + 40, 0x23F9F0);
        Put(words + 18, 0x1F00);
        Put(sex + 3, 0x3A0); Put(sex + 19, 0xACA8); Put(sex + 52, 0x590);
    };
    auto ok = [&] { Site s; return Decode(fill, copy, words, sex, 0x3A0, st, s) && s.call == (uintptr_t)fill + 48 && s.fill == (uintptr_t)fn && s.block == 0x590 && s.words == 0x1F00 && s.sex == 0xACA8; };
    good();
    CHECK(ok());
    // each number that does not fit the others refuses the whole
    const struct { uint8_t* at; uint32_t v; } kBad[] = {{fill + 44, 0x580}, {fill + 49, 0x700}, {copy + 6, 0x1F50}, {copy + 30, 0}, {copy + 40, 0x23F9F8},
                                                        {words + 18, 0x1E00}, {sex + 3, 0x3A8}, {sex + 19, 0x10}, {sex + 52, 0x598}};
    for (const auto& b : kBad) {
        good();
        Put(b.at, b.v);
        CHECK(!ok());
    }
}

static void TestViewer() {
    static uint8_t m[0x400];
    uint8_t *v = m + 0x100, *fn = m + 0x300;
    CHECK(Sig(v, kViewerSig) == 35 && v[23] == 0xE8);
    Site s;
    s.fill = (uintptr_t)fn;
    s.block = 0x590;
    auto good = [&] { Put(v + 3, 0xCD0); Put(v + 12, 0x3A0); Put(v + 19, 0x590); Put(v + 24, (uint32_t)(fn - (v + 28))); Put(v + 31, 0xCD0); };
    good();
    CHECK(DecodeViewer(v, 0x3A0, s) == (uintptr_t)v + 23);
    for (int at : {3, 12, 19, 24, 31}) {  // another figure, component, block or function: not touched
        good();
        Put(v + at, 0x100);
        CHECK(!DecodeViewer(v, 0x3A0, s));
    }
}

// item i (id 100h + i, slot i % 5): the look on a man / on a woman; 0 = no row for that sex
struct Fake {
    std::vector<uint8_t> items, equip;
    Tables t;
    std::vector<ItemLook> list;
    int n = 0, e = 0;
    Fake() : items(100 * kItemStride), equip(300 * kEquipStride) {}
    uint32_t Row(uint32_t look, uint16_t slot, uint32_t pack) {
        uint8_t* p = equip.data() + (size_t)e * kEquipStride;
        Put(p + kEquipKey * 4, 5000 - e); Put(p + kEquipSlot * 4, SlotCode(slot)); Put(p + kEquipLook * 4, look); Put(p + kEquipPack * 4, pack);
        return 5000 - e++;
    }
    void Add(uint32_t male, uint32_t female, uint32_t pack = 0) {
        const uint16_t slot = kArmorKeys[n % 5];
        uint8_t* p = items.data() + (size_t)n * kItemStride;
        Put(p + kItemSlot * 4, slot); Put(p + kItemId * 4, (0x100u + n) << 16);
        Put(p + kItemMale * 4, male ? Row(male, slot, pack) : 0); Put(p + kItemFemale * 4, female ? Row(female, slot, pack) : 0);
        ++n;
    }
    void Done() {
        t.items = items.data(); t.equip = equip.data(); t.nItems = 100; t.nEquip = 300;
        ListItems(t, list);
    }
};
static Outfit Of(const char* slug, std::initializer_list<Look> looks) {
    Outfit o;
    snprintf(o.slug, sizeof o.slug, "%s", slug);
    o.checked = true;
    for (const Look& l : looks) o.look[o.nl++] = l;
    return o;
}

static void TestItems() {
    Fake f;
    f.Add(10, 11); f.Add(12, 13); f.Add(14, 15); f.Add(16, 17); f.Add(18, 19);  // 100h .. 104h
    f.Add(30, 11, 11); f.Add(12, 31);                                           // 105h: look 11 from a content pack; 106h: body look 12 for a man
    f.Add(0, 40); f.Add(41, 41);                                                // 107h: nothing for a man; 108h: one look for both
    f.Done();
    CHECK(f.list.size() == 9);
    const Outfit eve = Of("eve", {{kArmorKeys[0], 11}, {kArmorKeys[1], 13}, {kArmorKeys[2], 40}, {kArmorKeys[3], 41}});
    CHECK(ItemFor(f.t, f.list, eve, 0, kFemale, nullptr) == 0x100 && !ItemFor(f.t, f.list, eve, 0, kMale, nullptr));  // a woman's look: never on a man
    CHECK(ItemFor(f.t, f.list, eve, 1, kFemale, nullptr) == 0x101 && !ItemFor(f.t, f.list, eve, 1, kMale, nullptr));
    CHECK(!ItemFor(f.t, f.list, eve, 2, kFemale, nullptr));  // an item without a look for one sex is no safe item
    CHECK(ItemFor(f.t, f.list, eve, 3, kFemale, nullptr) == 0x108 && ItemFor(f.t, f.list, eve, 3, kMale, nullptr) == 0x108);
    CHECK(!ItemFor(f.t, f.list, eve, 4, kFemale, nullptr));  // not one of its slots
    const Outfit adam = Of("adam", {{kArmorKeys[1], 12}, {kArmorKeys[0], 13}});  // 13 is a body look: not in the head slot
    CHECK(ItemFor(f.t, f.list, adam, 1, kMale, nullptr) == 0x101 && !ItemFor(f.t, f.list, adam, 1, kFemale, nullptr) && !ItemFor(f.t, f.list, adam, 0, kFemale, nullptr));
    Unsafe bad;
    bad.key[bad.n++] = 13;  // 101h's other look is mixed: the next item with look 12 is taken
    CHECK(ItemFor(f.t, f.list, adam, 1, kMale, &bad) == 0x106 && !ItemFor(f.t, f.list, eve, 1, kFemale, &bad));
    Outfit old = eve;
    old.checked = false;
    CHECK(!ItemFor(f.t, f.list, old, 0, kFemale, nullptr));
}

static void TestPick() {
    const Outfit l[3] = {Of("a", {}), Of("b", {}), Of("c", {})};
    Fit f[3];
    f[0].id[kFemale][1] = 1; f[1].id[kFemale][1] = 2; f[1].id[kMale][1] = 2; f[2].id[kFemale][0] = 3;
    Saved sv;
    auto pick = [&](int g, int s) { return PickFor(sv, l, f, 3, g, s); };
    CHECK(pick(1, kFemale) == 0 && pick(1, kMale) == 1 && pick(0, kFemale) == 2 && pick(0, kMale) == -1 && pick(4, kFemale) == -1);  // the first that fits
    snprintf(sv.piece[1], 64, "b");
    CHECK(pick(1, kFemale) == 1);  // worn before the switch
    snprintf(sv.any[1], 64, "a");
    CHECK(pick(1, kFemale) == 0 && pick(1, kMale) == 1);  // chosen, but only where it fits
    snprintf(sv.any[1], 64, "%s", kAnyNone);
    CHECK(pick(1, kFemale) == -1 && pick(0, kFemale) == 2);  // off is per slot
    snprintf(sv.any[1], 64, "gone");
    CHECK(pick(1, kFemale) == 0);  // its outfit was turned off in Mod Forge
    sv = Saved{};
    snprintf(sv.worn, 64, "b");  // a record from before the pieces
    CHECK(pick(1, kFemale) == 1);
    // the record: round trip, and without choices the text is what it was
    char b[4096], c[4096];
    sv = Saved{};
    FormatSaved(sv, b, sizeof b);
    CHECK(!strstr(b, "any="));
    snprintf(sv.any[0], 64, "%s", kAnyNone);
    snprintf(sv.any[4], 64, "2b-kaine");
    sv.touched[1][kArmorLo] = true; sv.orig[1][kArmorLo] = 7; sv.wrote[1][kArmorLo] = 9;
    FormatSaved(sv, b, sizeof b);
    Saved r;
    ParseSaved(b, r);
    FormatSaved(r, c, sizeof c);
    CHECK(!strcmp(b, c) && !strcmp(r.any[0], kAnyNone) && !strcmp(r.any[4], "2b-kaine") && !r.any[1][0] && r.touched[1][kArmorLo]);
    // turning every outfit off the old way leaves the choices
    uint16_t w[kSets][kWords] = {};
    Restore(w, r);
    CHECK(!strcmp(r.any[4], "2b-kaine"));
}

static void TestWords() {
    uint8_t mem[2 * kSetStride], was[2 * kSetStride];
    for (size_t i = 0; i < sizeof mem; ++i) mem[i] = (uint8_t)(i + 1);
    memcpy(was, mem, sizeof mem);
    auto at = [&](int s, int i) { uint16_t v; memcpy(&v, mem + s * kSetStride + i * 2, 2); return v; };
    Table t;
    for (int g = 0; g < 5; ++g) t.idx[g] = kArmorLo + g;
    t.id[kFemale][1] = 0xABCD;
    CHECK(!Apply(t, kFemale, mem) && !memcmp(mem, was, sizeof mem));  // off
    t.on = true;
    CHECK(!Apply(t, kMale, mem) && !Apply(t, -1, mem) && !memcmp(mem, was, sizeof mem));
    CHECK(Apply(t, kFemale, mem, true) == 2 && !memcmp(mem, was, sizeof mem));  // dry
    CHECK(Apply(t, kFemale, mem) == 2 && at(0, kArmorLo + 1) == 0xABCD && at(1, kArmorLo + 1) == 0xABCD && !Apply(t, kFemale, mem));
    int diff = 0;
    for (size_t i = 0; i < sizeof mem; ++i) diff += mem[i] != was[i];
    CHECK(diff <= 4);
    // a word that an earlier pick left in the save, for a slot that shows nothing now: what the player had before; his own word stays
    t.ours[0][0] = t.ours[1][0] = true;
    t.wrote[0][0] = at(0, kArmorLo); t.orig[0][0] = 0x55;
    t.wrote[1][0] = 0x1; t.orig[1][0] = 0x66;
    const uint16_t his = at(1, kArmorLo);
    CHECK(Apply(t, kFemale, mem) == 1 && at(0, kArmorLo) == 0x55 && at(1, kArmorLo) == his);
    t.id[kFemale][2] = 5; t.idx[2] = -1; t.id[kFemale][3] = 5; t.idx[3] = kArmorHi + 1;  // the game had no word for it
    CHECK(!Apply(t, kFemale, mem));
    CHECK(t == t && !(t == Table{}));
}

int main() {
    TestDecode();
    TestViewer();
    TestItems();
    TestPick();
    TestWords();
    printf("outfitany_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
