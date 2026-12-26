// outfitany_calc.h - "Show on any armor": the byte patterns of the game's own look fill, what they decode to, which outfit shows in which
// slot, and the words that go over the game's. Pure, no game access (outfitany.h has it). docs/engineer/outfit-any-armor.md says how the
// game dresses the player and why this place. Tested by tests/outfitany_test.cpp, test_outfit_patterns.py and outfits_tables_test.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include "outfits_core.h"

namespace outfitany {

using outfits::kSets;

// ---- the game's code ----------------------------------------------------------------------------------------------------------
// kFillSig  = 346910, the local player's look fill: skips for a character that is not his own, then
//             mov edx,[comp+style] / lea rcx,[comp+BLOCK] / call Fill(block, style). The call is what we change.
inline constexpr const char* kFillSig =
    "4C 8B C1 48 8B 49 10 48 85 C9 74 09 E8 ?? ?? ?? ?? 84 C0 74 ?? 49 8B 40 18 48 85 C0 74 ?? 8A 40 68 24 01 74 ?? 41 8B 50 ?? "
    "49 8D 88 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 83 C4 28 C3";
// kCopySig  = inside Fill: the save's appearance words of one style go into block + WORDS + style * 50h
inline constexpr const char* kCopySig =
    "49 63 02 48 8D 8B ?? ?? ?? ?? 48 8D 3C 80 48 C1 E7 04 48 03 CF 45 38 63 ?? 74 ?? 48 8B 05 ?? ?? ?? ?? 48 8B 10 48 81 C2 ?? ?? ?? ?? "
    "48 03 D7 E8";
// kWordsSig = inside the model selector 302EB8: a word that is not 0 at block + WORDS + style * 50h wins over the equipped item
inline constexpr const char* kWordsSig =
    "48 63 83 ?? ?? ?? ?? 48 8D 0C 80 48 C1 E1 04 48 81 C1 ?? ?? ?? ?? 48 03 CB E8 ?? ?? ?? ?? 84 C0 75 ?? E8 ?? ?? ?? ?? 0F B7 D0 EB ?? 8B D7";
// kSexSig   = its caller: comp = [chr+COMP], male = [chr+SEX] == 0, block = comp + BLOCK
inline constexpr const char* kSexSig =
    "4C 8B 81 ?? ?? ?? ?? 4D 85 C0 0F 84 ?? ?? ?? ?? 44 39 91 ?? ?? ?? ?? 48 8B 89 ?? ?? ?? ?? 41 0F 94 C7 E8 ?? ?? ?? ?? 44 8A E0 "
    "48 8D 3D ?? ?? ?? ?? 4D 8D A8 ?? ?? ?? ??";
// kViewerSig = 21BD573, the character viewer's own figure of the player: chr = [window + FIGURE], Fill([chr + COMP] + BLOCK, style). That figure
//             is no local player for the game, so it never comes through 346910. Not needed for the rest: missing = only it stays plain.
inline constexpr const char* kViewerSig =
    "48 8B 87 ?? ?? ?? ?? 8B D3 48 8B 88 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B 8F ?? ?? ?? ??";
struct Site {
    uintptr_t call = 0, fill = 0;             // the E8 and the function it goes to
    uint32_t block = 0, words = 0, sex = 0;   // comp + block + words = the appearance words; [chr + sex] = 0 male
};
// The four hits (memory of the running game: address = pointer). They must agree with each other and with what the mod already found:
// comp = the look component's offset, state = the save's appearance words. false = not the code we know.
inline bool Decode(const uint8_t* fill, const uint8_t* copy, const uint8_t* words, const uint8_t* sex, uint32_t comp,
                   const outfits::StateSite& state, Site& s) {
    using outfits::Rd32;
    s.block = (uint32_t)Rd32(fill + 44);
    s.call = (uintptr_t)fill + 48;
    s.fill = s.call + 5 + (intptr_t)Rd32(fill + 49);
    s.words = (uint32_t)Rd32(copy + 6);
    s.sex = (uint32_t)Rd32(sex + 19);
    const uintptr_t at = (uintptr_t)copy;
    return at > s.fill && at - s.fill < 0x400 && at + 34 + (intptr_t)Rd32(copy + 30) == state.global && (uint32_t)Rd32(copy + 40) == state.off &&
           (uint32_t)Rd32(words + 18) == s.words && (uint32_t)Rd32(sex + 3) == comp && (uint32_t)Rd32(sex + 52) == s.block &&
           s.block >= 0x10 && s.block < 0x10000 && s.words >= 0x100 && s.words < 0x10000 && s.sex >= 0x100 && s.sex < 0x100000;
}

// The viewer's call, 0 = not the same fill with the same offsets as in s.
inline uintptr_t DecodeViewer(const uint8_t* v, uint32_t comp, const Site& s) {
    using outfits::Rd32;
    const uintptr_t call = (uintptr_t)v + 23;
    return (uint32_t)Rd32(v + 12) == comp && (uint32_t)Rd32(v + 19) == s.block && Rd32(v + 3) == Rd32(v + 31) &&
           call + 5 + (intptr_t)Rd32(v + 24) == s.fill ? call : 0;
}

// ---- which item shows an outfit's piece, per sex ----------------------------------------------------------------------------------
enum Sex { kMale = 0, kFemale = 1 };
struct ItemLook {
    uint16_t id = 0, slot = 0;
    uint32_t look[2] = {};  // male, female; 0 = none
};
// Every armor item with its two looks, in the item table's order. One pass, so all outfits can be matched at once.
inline void ListItems(const outfits::Tables& t, std::vector<ItemLook>& out) {
    using namespace outfits;
    out.clear();
    if (!TablesSane(t)) return;
    std::vector<std::pair<uint32_t, uint32_t>> keys;  // equip key -> look
    for (uint32_t i = 0; i < t.nEquip; ++i) keys.emplace_back(TW(t.equip, kEquipStride, i, kEquipKey), TW(t.equip, kEquipStride, i, kEquipLook));
    std::sort(keys.begin(), keys.end());
    for (uint32_t i = 0; i < t.nItems; ++i) {
        ItemLook x;
        x.slot = (uint16_t)TW(t.items, kItemStride, i, kItemSlot);
        x.id = (uint16_t)(TW(t.items, kItemStride, i, kItemId) >> 16);
        if (!x.id || !IsArmorKey(x.slot)) continue;
        for (int s : {kMale, kFemale}) {
            const uint32_t k = TW(t.items, kItemStride, i, s == kMale ? kItemMale : kItemFemale);
            const auto it = std::lower_bound(keys.begin(), keys.end(), std::make_pair(k, 0u));
            if (k && it != keys.end() && it->first == k) x.look[s] = it->second;
        }
        out.push_back(x);
    }
}
// The item that shows outfit o in slot g on this sex, 0 = none: an item whose look FOR THIS SEX is one the outfit provides whole. The other
// checks are the ones of a normal pick (outfits_core.h): both looks exist, are base game content and none is unsafe.
inline uint16_t ItemFor(const outfits::Tables& t, const std::vector<ItemLook>& items, const outfits::Outfit& o, int g, int sex, const outfits::Unsafe* bad) {
    using namespace outfits;
    if (!PieceWearable(o, g)) return 0;
    for (const ItemLook& x : items) {
        if (x.slot != kArmorKeys[g] || !x.look[sex]) continue;
        bool ours = false;
        for (int i = 0; i < o.nl && !ours; ++i) ours = o.look[i].slot == x.slot && o.look[i].key == x.look[sex];
        if (!ours || (bad && (bad->Has(x.look[kMale]) || bad->Has(x.look[kFemale])))) continue;
        if (!CheckItem(t, x.id, x.slot)[0]) return x.id;
    }
    return 0;
}

// ---- which outfit shows in which slot ------------------------------------------------------------------------------------------------
struct Fit {
    uint16_t id[2][5] = {};  // [sex][slot]
    unsigned Mask(int sex) const {
        unsigned m = 0;
        for (int g = 0; g < 5; ++g) m |= (id[sex][g] ? 1u : 0u) << g;
        return m;
    }
};
// The outfit (index in the list) for a slot, -1 = none, the equipped armor shows. The player's choice first; without one the piece worn
// before the switch was turned on, else the list's first outfit that has something for this slot and sex.
inline int PickFor(const outfits::Saved& sv, const outfits::Outfit* l, const Fit* fit, int n, int g, int sex) {
    if (!strcmp(sv.any[g], outfits::kAnyNone)) return -1;
    auto named = [&](const char* slug) {
        for (int i = 0; i < n; ++i)
            if (slug[0] && !strcmp(l[i].slug, slug) && fit[i].id[sex][g]) return i;
        return -1;
    };
    int i = named(sv.any[g]);
    if (i < 0 && !sv.any[g][0]) i = named(sv.piece[g][0] ? sv.piece[g] : sv.worn);
    for (int k = 0; i < 0 && k < n; ++k)
        if (fit[k].id[sex][g]) i = k;
    return i;
}

// ---- the words over the game's -------------------------------------------------------------------------------------------------------
struct Table {
    bool on = false;
    int idx[5] = {-1, -1, -1, -1, -1};          // the slot's word (outfits::kArmorLo .. kArmorHi)
    uint16_t id[2][5] = {};                      // [sex][slot]; 0 = the equipped armor shows
    bool ours[kSets][5] = {};                    // an earlier pick wrote this word into the save (switch off): wrote, over orig
    uint16_t wrote[kSets][5] = {}, orig[kSets][5] = {};
    bool operator==(const Table& o) const {
        return on == o.on && !memcmp(idx, o.idx, sizeof idx) && !memcmp(id, o.id, sizeof id) && !memcmp(ours, o.ours, sizeof ours) &&
               !memcmp(wrote, o.wrote, sizeof wrote) && !memcmp(orig, o.orig, sizeof orig);
    }
};
// What a word must hold after the game's fill put `game` there.
inline uint16_t Want(const Table& t, int sex, int set, int g, uint16_t game) {
    if (t.id[sex][g]) return t.id[sex][g];
    return t.ours[set][g] && game == t.wrote[set][g] ? t.orig[set][g] : game;
}
// words = both styles' words of the player's block (never the save's). Returns words changed; dry = only count.
inline int Apply(const Table& t, int sex, uint8_t* words, bool dry = false) {
    if (!t.on || sex < 0 || sex > 1) return 0;
    int n = 0;
    for (int set = 0; set < kSets; ++set)
        for (int g = 0; g < 5; ++g) {
            if (t.idx[g] < outfits::kArmorLo || t.idx[g] > outfits::kArmorHi) continue;
            uint16_t* w = reinterpret_cast<uint16_t*>(words + set * outfits::kSetStride) + t.idx[g];
            const uint16_t v = Want(t, sex, set, g, *w);
            if (*w == v) continue;
            if (!dry) *w = v;
            ++n;
        }
    return n;
}

}  // namespace outfitany
