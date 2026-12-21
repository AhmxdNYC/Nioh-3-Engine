// outfits_core.h - pure logic of the mod menu's "Outfits" tab (human 2026-12-18 "Outfits tab in mod menu is goal").
// No game access here (menu/outfits.h does the reads/writes); tests/outfits_test.cpp covers all of it offline.
//
// How a look changes (static RE of 3.00.02 / 3.00.01, D:\uo-scratch\live-outfit-feasibility.md):
//   The game's own appearance-change (transmog) UI, e.g. 25CBA60 / 25CB5AC on 3.00.02 (25CA4C8 / 25CA014 on 3.00.01):
//     idx = 3034FC(_, slotKey)                       ; armor slot key -> appearance-state index 0x20 + row (head .. legs)
//     state = **[G] + 0x23F9F0                        ; G = rip global (4EB4DA0 / 4EB3DA0): mov rcx,[rip+G] / mov rcx,[rcx]
//                                                     ; ([G] points at another global in the image; that one holds the heap block)
//     1149B44(state, set, idx, itemId)  -> 2410660:  ((uint16_t*)(state + set * 0x50))[idx] = itemId   (idx <= 0x27)
//     25DA270()                                       ; rebuild the local player's look (GetPlayer(0) -> [+0x3A0] -> 258568)
//   itemId = the item table's u16 id (word 84 hi16; 0 = "no change, show what is equipped"). Mod Forge writes the ids and
//   slot keys per outfit to <game>\shrine-outfits.tsv (launcher/shrine/OutfitWardrobe.cs).
//   The state lives in the game's save data, so a worn look is saved by the game like its own appearance change.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace outfits {

// Both unique in 3.00.02 and 3.00.01 (tests/test_outfit_patterns.py). Wildcards: rel32 / rip disp32 / struct offsets only.
// kStateSig = the transmog UI's state write + refresh: mov rcx,[rip+G] / xor r9d,r9d / mov edx,[rdi+set] / mov r8d,eax /
//             mov rcx,[rcx] / add rcx,OFF / call SetWord / call Refresh
inline constexpr const char* kStateSig =
    "48 8B 0D ?? ?? ?? ?? 45 33 C9 8B 97 ?? ?? ?? ?? 44 8B C0 48 8B 09 48 81 C1 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ??";
// kSlotSig = 3034FC: int SlotIndex(void* unused, uint32_t key) { if (!key) return -1; return Row([[G]+0x348], key) + 0x20; }
inline constexpr const char* kSlotSig =
    "48 83 EC 28 85 D2 75 05 83 C8 FF EB 16 48 8B 0D ?? ?? ?? ?? 48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C0 20 48 83 C4 28 C3";

// kBusySig = inside the look rebuild 258568 (both builds): test byte [rdi],0Fh / jne / lea rcx,[rdi+A00h] / xor edx,edx /
//             call / cmp dword [rdi+STATE],0 / jne / mov byte [rdi+PENDING],1   (rdi = the player character)
// STATE (+AB94) != 0 while the character's model is (re)loading, PENDING (+A968) = 1 from a rebuild request until the game
// picks it up. Both 0 = the previous look change has finished: only then may the next one start (crash 15:14:58).
inline constexpr const char* kBusySig =
    "F6 07 0F 75 ?? 48 8D 8F ?? ?? ?? ?? 33 D2 E8 ?? ?? ?? ?? 83 BF ?? ?? ?? ?? 00 75 07 C6 87 ?? ?? ?? ?? 01";

// kTablesSig = a reader of the item table (5375AE on both builds): mov rcx,[rip+A] / movzx edx,word [rax+?] /
//              mov rcx,[rcx+ITEMS] / call ItemById (303384). A = the game-data table directory; [A+ITEMS] = the item
//              table object, [A+58h] the equip-model table object (all 15 equip lookups 303B4C read +58h on both builds);
//              [object] = the table data (TableCount header). TablesCrossCheck proves the pair at run time.
inline int32_t Rd32(const uint8_t* p);
inline constexpr const char* kTablesSig = "48 8B 0D ?? ?? ?? ?? 0F B7 90 ?? ?? ?? ?? 48 8B 49 ?? E8 ?? ?? ?? ??";
constexpr uint32_t kEquipTableOff = 0x58;
struct TablesSite {
    uintptr_t dir = 0;      // address of the rip global holding A
    uint32_t itemOff = 0;   // ITEMS (68h)
};
inline bool DecodeTablesSite(const uint8_t* h, uintptr_t at, TablesSite& s) {
    if (h[0] != 0x48 || h[1] != 0x8B || h[2] != 0x0D || h[7] != 0x0F || h[8] != 0xB7 || h[9] != 0x90 || h[14] != 0x48 ||
        h[15] != 0x8B || h[16] != 0x49 || h[18] != 0xE8)
        return false;
    s.dir = at + 7 + (intptr_t)Rd32(h + 3);
    s.itemOff = h[17];
    return s.itemOff >= 8 && s.itemOff < 0x80 && (s.itemOff & 7) == 0 && s.itemOff != kEquipTableOff;
}

constexpr int kSets = 2;          // appearance sets: 0 = Samurai style, 1 = Ninja style (look reader 302968 picks by style;
                                  // the transmog UI +0x14B4 = style). Every write dresses both, so a look shows in either style
constexpr int kSetStride = 0x50;  // bytes per set: 40 u16 words
constexpr int kWords = 40;
constexpr int kArmorLo = 0x20, kArmorHi = 0x27;  // armor rows of the state (SlotIndex adds 0x20)
constexpr int kMaxOutfits = 24, kMaxPicks = 8, kMaxLooks = 16;
inline const uint16_t kArmorKeys[5] = {0x0DF9, 0x2B2F, 0x07B7, 0x403B, 0x09A9};  // head, body, arms, waist, legs

struct Pick {
    uint16_t id = 0, slot = 0;
};
struct Look {
    uint16_t slot = 0;  // armor slot key
    uint32_t key = 0;   // body-mask key (equip-model row word 15) of a look the outfit replaces
};
struct Outfit {
    char slug[64] = "";
    char name[80] = "";
    char replaces[200] = "";
    bool female = false, male = false;
    int n = 0;
    Pick p[kMaxPicks];  // Mod Forge's item hints (validated again before use)
    int nl = 0;
    Look look[kMaxLooks];  // the looks the outfit shows WHOLE (Mod Forge LookPlan): the only ones ever worn (ResolveOutfit)
    bool checked = false;  // column 8 == kCheckedMark: Mod Forge checked every look (one mod per look, no missing files)
    char note[160] = "";   // column 9: why some pieces are not offered (e.g. "... shown by Alice SB X Nikke")
};
// 2.0.11-test7 crash: YoRHa Uniform's body look was baked from two mods (Alice's model, YoRHa's textures). Mod Forge now
// bakes every look from one mod only and lists just the looks an outfit provides whole, marking the line with this.
constexpr const char* kCheckedMark = "looks-checked";
// "unsafe\t<look>,<look>,..." lines: looks Mod Forge could not bake from one mod (shared files, missing files). An item
// whose male OR female look is one of these is never worn, by any outfit.
constexpr int kMaxUnsafe = 512;
struct Unsafe {
    int n = 0;
    bool all = false;  // the file listed more than kMaxUnsafe: every look counts as unsafe rather than missing one
    uint32_t key[kMaxUnsafe] = {};
    bool Has(uint32_t k) const {
        if (all) return true;
        for (int i = 0; i < n; ++i)
            if (key[i] == k) return true;
        return false;
    }
};

inline bool IsArmorKey(uint16_t k) {
    for (uint16_t a : kArmorKeys)
        if (a == k) return true;
    return false;
}
// kArmorKeys index of a slot key (0 head .. 4 legs), -1 = not an armor slot
inline int SlotGroup(uint16_t k) {
    for (int i = 0; i < 5; ++i)
        if (kArmorKeys[i] == k) return i;
    return -1;
}

// copy a tab-separated field, ASCII only (the menu font), at most cap-1 chars
inline const char* Field(const char* s, char* out, size_t cap) {
    size_t n = 0;
    while (*s && *s != '\t' && *s != '\n' && *s != '\r') {
        const unsigned char c = (unsigned char)*s++;
        if (n + 1 < cap) out[n++] = c >= 0x20 && c < 0x7F ? (char)c : (c >= 0xC0 ? '?' : 0);
        if (n && out[n - 1] == 0) --n;  // UTF-8 continuation bytes: dropped (the lead byte became '?')
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return *s == '\t' ? s + 1 : s;
}

// shrine-outfits.tsv -> outfits (lines "outfit\tslug\tname\tsex\treplaces\tid:slot,..."). Bad picks are dropped; an outfit
// without a valid armor pick is dropped. Returns the count.
inline int ParseList(const char* text, Outfit* out, int max, Unsafe* bad = nullptr) {
    int n = 0;
    if (bad) bad->n = 0, bad->all = false;
    const char* s = text ? text : "";
    while (*s && n < max) {
        const char* line = s;
        while (*s && *s != '\n') ++s;
        const char* next = *s ? s + 1 : s;
        if (bad && strncmp(line, "unsafe\t", 7) == 0) {
            const char* q = line + 7;
            while (q < s) {
                char* e = nullptr;
                const unsigned long k = strtoul(q, &e, 16);
                if (!e || e == q) break;
                if (k && k <= 0xFFFFFFFFul && !bad->Has((uint32_t)k)) {
                    if (bad->n < kMaxUnsafe) bad->key[bad->n++] = (uint32_t)k;
                    else bad->all = true;
                }
                q = e;
                if (*q != ',') break;
                ++q;
            }
        }
        if (strncmp(line, "outfit\t", 7) == 0) {
            Outfit o;
            char sex[8], items[512];
            const char* p = Field(line + 7, o.slug, sizeof o.slug);
            p = Field(p, o.name, sizeof o.name);
            p = Field(p, sex, sizeof sex);
            p = Field(p, o.replaces, sizeof o.replaces);
            p = Field(p, items, sizeof items);
            char looks[512], mark[24];
            p = Field(p, looks, sizeof looks);
            p = Field(p, mark, sizeof mark);
            Field(p, o.note, sizeof o.note);
            o.checked = strcmp(mark, kCheckedMark) == 0;
            for (char* it = looks; *it && o.nl < kMaxLooks;) {
                char* end = it;
                while (*end && *end != ',') ++end;
                const char save = *end;
                *end = 0;
                char* e1 = nullptr;
                char* e2 = nullptr;
                const unsigned long slot = strtoul(it, &e1, 16);
                const unsigned long key = e1 && *e1 == ':' ? strtoul(e1 + 1, &e2, 16) : 0;
                if (e2 && *e2 == 0 && key && key <= 0xFFFFFFFFul && IsArmorKey((uint16_t)slot) && slot <= 0xFFFF)
                    o.look[o.nl++] = Look{(uint16_t)slot, (uint32_t)key};
                *end = save;
                it = *end ? end + 1 : end;
            }
            o.female = strchr(sex, 'F') != nullptr;
            o.male = strchr(sex, 'M') != nullptr;
            for (char* it = items; *it && o.n < kMaxPicks;) {
                char* end = it;
                while (*end && *end != ',') ++end;
                const char save = *end;
                *end = 0;
                char* colon = strchr(it, ':');
                if (colon) {
                    char* e1 = nullptr;
                    char* e2 = nullptr;
                    const unsigned long id = strtoul(it, &e1, 16), slot = strtoul(colon + 1, &e2, 16);
                    if (e1 == colon && e2 && *e2 == 0 && id && id <= 0xFFFF && IsArmorKey((uint16_t)slot)) {
                        bool dup = false;
                        for (int k = 0; k < o.n; ++k) dup |= o.p[k].slot == (uint16_t)slot;
                        if (!dup) o.p[o.n++] = Pick{(uint16_t)id, (uint16_t)slot};
                    }
                }
                *end = save;
                it = *end ? end + 1 : end;
            }
            if ((o.n > 0 || o.nl > 0 || o.note[0]) && o.slug[0]) out[n++] = o;
        }
        s = next;
    }
    return n;
}

// ---- item validation against the game's own tables ---------------------------------------------------------------------
// Both tables have the game-file layout in memory too: u32 magic 20042200h, u32 row count, rows (data + 8).
//   item table  (/2E/D4E1DB3B..., lookup 303384: imul 1A0h): stride 1A0h; word 24 = slot key, 47 / 48 = male / female
//               equip-model key, 84 hi16 = item id
//   equip table (/E0/72A5FB67..., lookup 303B4C: imul E4h): stride E4h; word 0 = key, 1 = slot code (head 1F, body 20,
//               arms 21, waist 22, legs 23), 15 = body-mask key (the look), 16 = content pack (0 = base game)
// 2.0.11-test6 crash: Mod Forge chose Kusarigama Master Gauntlets / Greaves for YoRHa (pack 11 rows) over Thief's Gauntlets
// / Greaves (same look, pack 0); every crash followed that pick. A piece is worn only when ALL checks below pass.
constexpr uint32_t kTableMagic = 0x20042200u, kItemStride = 0x1A0, kEquipStride = 0xE4;
constexpr int kItemWords = (int)(kItemStride / 4), kEquipWords = (int)(kEquipStride / 4);
constexpr int kItemSlot = 24, kItemMale = 47, kItemFemale = 48, kItemId = 84;
constexpr int kEquipKey = 0, kEquipSlot = 1, kEquipLook = 15, kEquipPack = 16;
struct Tables {
    const uint8_t* items = nullptr;  // first row
    uint32_t nItems = 0;
    const uint8_t* equip = nullptr;
    uint32_t nEquip = 0;
};
inline uint32_t TW(const uint8_t* rows, uint32_t stride, uint32_t row, int word) {
    uint32_t v;
    memcpy(&v, rows + (size_t)row * stride + (size_t)word * 4, 4);
    return v;
}
inline uint32_t SlotCode(uint16_t slot) {
    switch (slot) {
        case 0x0DF9: return 0x1F;
        case 0x2B2F: return 0x20;
        case 0x07B7: return 0x21;
        case 0x403B: return 0x22;
        case 0x09A9: return 0x23;
    }
    return 0;
}
inline bool TablesSane(const Tables& t) {
    return t.items && t.equip && t.nItems >= 16 && t.nItems <= 200000 && t.nEquip >= 16 && t.nEquip <= 200000;
}
// header bytes -> count (0 = not a game table)
inline uint32_t TableCount(const uint8_t* data) {
    uint32_t m, n;
    memcpy(&m, data, 4);
    memcpy(&n, data + 4, 4);
    return m == kTableMagic && n >= 16 && n <= 200000 ? n : 0;
}
inline int FindEquip(const Tables& t, uint32_t key) {
    if (!key) return -1;
    int hit = -1;
    for (uint32_t i = 0; i < t.nEquip; ++i)
        if (TW(t.equip, kEquipStride, i, kEquipKey) == key) {
            if (hit >= 0) return -2;  // ambiguous
            hit = (int)i;
        }
    return hit;
}
inline int FindItem(const Tables& t, uint16_t id) {
    if (!id) return -1;
    int hit = -1;
    for (uint32_t i = 0; i < t.nItems; ++i)
        if ((TW(t.items, kItemStride, i, kItemId) >> 16) == id) {
            if (hit >= 0) return -2;
            hit = (int)i;
        }
    return hit;
}
// "" = item id may be worn in this armor slot: one item has the id, it is armor of exactly this slot, and its male AND
// female look rows (the player's sex is not read; both must be safe) exist once, are base-game content (pack 0), carry a
// look and belong to the same slot. Otherwise the reason.
inline const char* CheckItem(const Tables& t, uint16_t id, uint16_t slot, int* rowOut = nullptr) {
    if (!TablesSane(t)) return "game tables not found";
    if (!IsArmorKey(slot)) return "not an armor slot";
    const int r = FindItem(t, id);
    if (r < 0) return r == -2 ? "item id not unique" : "no such item";
    if (TW(t.items, kItemStride, (uint32_t)r, kItemSlot) != slot) return "item is not armor for this slot";
    for (int col : {kItemMale, kItemFemale}) {
        const int e = FindEquip(t, TW(t.items, kItemStride, (uint32_t)r, col));
        if (e < 0) return "item has no look for one sex";
        if (TW(t.equip, kEquipStride, (uint32_t)e, kEquipPack) != 0) return "item's look is not base-game content";
        if (!TW(t.equip, kEquipStride, (uint32_t)e, kEquipLook)) return "item's look is empty";
        if (TW(t.equip, kEquipStride, (uint32_t)e, kEquipSlot) != SlotCode(slot)) return "item's look is for another slot";
    }
    if (rowOut) *rowOut = r;
    return "";
}
// Self-check of a table pair: armor rows must find their look rows (catches a wrong table / offset / stride).
inline bool TablesCrossCheck(const Tables& t) {
    if (!TablesSane(t)) return false;
    uint32_t armor = 0, ok = 0;
    for (uint32_t i = 0; i < t.nItems && armor < 400; ++i) {
        const uint16_t slot = (uint16_t)TW(t.items, kItemStride, i, kItemSlot);
        if (!IsArmorKey(slot) || !(TW(t.items, kItemStride, i, kItemId) >> 16)) continue;
        ++armor;
        const int e = FindEquip(t, TW(t.items, kItemStride, i, kItemFemale));
        ok += e >= 0 && TW(t.equip, kEquipStride, (uint32_t)e, kEquipSlot) == SlotCode(slot);
    }
    return armor >= 50 && ok * 10 >= armor * 9;
}

// Per armor slot of an outfit: the item to wear (0 = can't show this piece).
struct Resolved {
    int n = 0;
    Pick p[kMaxPicks];         // validated picks
    int nMiss = 0;
    uint16_t miss[kMaxPicks];  // slots that can't be shown
};
// The outfit's looks -> items from the game's own tables: the lowest row that passes CheckItem, wears one of the outfit's
// (checked) looks in its male or female row, and has no unsafe look in either row. Hint ids are never used alone. Pure reads.
inline Resolved ResolveOutfit(const Tables& t, const Outfit& o, const Unsafe* bad = nullptr) {
    Resolved res;
    if (!o.checked) {  // a file from an older Mod Forge: its looks may mix two mods (test7 crash) -> wear nothing
        for (int i = 0; i < o.n && res.nMiss < kMaxPicks; ++i) res.miss[res.nMiss++] = o.p[i].slot;
        return res;
    }
    uint16_t slots[kMaxPicks];
    int ns = 0;
    auto addSlot = [&](uint16_t s) {
        for (int i = 0; i < ns; ++i)
            if (slots[i] == s) return;
        if (ns < kMaxPicks) slots[ns++] = s;
    };
    for (int i = 0; i < o.nl; ++i) addSlot(o.look[i].slot);  // only checked looks: a hint id without its look is never worn
    for (int si = 0; si < ns; ++si) {
        const uint16_t slot = slots[si];
        uint16_t pick = 0;
        if (TablesSane(t))
            for (uint32_t r = 0; r < t.nItems && !pick; ++r) {
                if (TW(t.items, kItemStride, r, kItemSlot) != slot) continue;
                const uint16_t id = (uint16_t)(TW(t.items, kItemStride, r, kItemId) >> 16);
                if (!id) continue;
                bool wears = false, mixed = false;
                for (int col : {kItemMale, kItemFemale}) {
                    const int e = FindEquip(t, TW(t.items, kItemStride, r, col));
                    if (e < 0) continue;
                    const uint32_t look = TW(t.equip, kEquipStride, (uint32_t)e, kEquipLook);
                    for (int i = 0; i < o.nl && !wears; ++i) wears = o.look[i].slot == slot && o.look[i].key == look;
                    mixed |= bad && bad->Has(look);
                }
                if (mixed) continue;
                int row = -1;
                if (wears && !CheckItem(t, id, slot, &row)[0] && row == (int)r) pick = id;
            }
        if (pick) res.p[res.n++] = Pick{pick, slot};
        else res.miss[res.nMiss++] = slot;
    }
    return res;
}
inline const char* SlotName(uint16_t slot) {
    switch (slot) {
        case 0x0DF9: return "head";
        case 0x2B2F: return "body";
        case 0x07B7: return "arms";
        case 0x403B: return "waist";
        case 0x09A9: return "legs";
    }
    return "?";
}

// The transmog UI's state site -> addresses. hit = the matched bytes, at = their address.
struct StateSite {
    uintptr_t global = 0;  // address of the rip global G (holds a pointer to the save/game data)
    uint32_t off = 0;      // state table offset inside *G (0x23F9F0 on both DLC2 builds)
    uintptr_t setWord = 0, refresh = 0;
};
inline int32_t Rd32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}
inline bool DecodeStateSite(const uint8_t* hit, uintptr_t at, StateSite& s) {
    if (hit[0] != 0x48 || hit[1] != 0x8B || hit[2] != 0x0D || hit[22] != 0x48 || hit[23] != 0x81 || hit[24] != 0xC1 ||
        hit[29] != 0xE8 || hit[34] != 0xE8)
        return false;
    s.global = at + 7 + (intptr_t)Rd32(hit + 3);
    s.off = (uint32_t)Rd32(hit + 25);
    s.setWord = at + 34 + (intptr_t)Rd32(hit + 30);
    s.refresh = at + 39 + (intptr_t)Rd32(hit + 35);
    return s.off >= 0x1000 && s.off < 0x1000000;  // a field offset inside the data block, not an address
}

// The live state block from the two loads the game does: inner = [G] (a global inside the image), data = [inner] (heap).
// 0 = no save data yet, or a value that can't be the heap block (inside the image [lo, hi)).
// 2.0.11-test3 stopped after the first load and wrote into the image at inner + off: see OldBlock / ParseSaved.
inline uintptr_t StateBlockAddr(uintptr_t inner, uintptr_t data, uint32_t off, uintptr_t lo, uintptr_t hi) {
    if (!inner || !data || (data >= lo && data < hi)) return 0;
    return data + off;
}
// test3's wrong block (inner + off) - only cleaned up when it is inside the image, where test3 put it.
inline uintptr_t OldBlockAddr(uintptr_t inner, uint32_t off, uintptr_t lo, uintptr_t hi) {
    const uintptr_t a = inner + off;
    return inner && a >= lo && a + kSets * kSetStride <= hi ? a : 0;
}

// kBusySig hit -> the two field offsets in the character. false = bytes not as expected.
struct BusySite {
    uint32_t state = 0, pending = 0;
};
inline bool DecodeBusySite(const uint8_t* hit, BusySite& b) {
    if (hit[19] != 0x83 || hit[20] != 0xBF || hit[28] != 0xC6 || hit[29] != 0x87 || hit[34] != 0x01) return false;
    b.state = (uint32_t)Rd32(hit + 21);
    b.pending = (uint32_t)Rd32(hit + 30);
    return b.state >= 0x100 && b.state < 0x100000 && b.pending >= 0x100 && b.pending < 0x100000;
}
// The refresh function's head -> GetPlayer and the look component's offset in the character:
//   40 53 / 48 81 EC B0 00 00 00 / 33 C9 / E8 GetPlayer / 48 85 C0 / 74 xx / 48 8B 98 COMP
struct RefreshSite {
    uintptr_t getPlayer = 0;
    uint32_t comp = 0;
};
inline bool DecodeRefresh(const uint8_t* p, uintptr_t at, RefreshSite& r) {
    static const uint8_t head[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00, 0x33, 0xC9, 0xE8};
    if (memcmp(p, head, sizeof head) != 0 || p[16] != 0x48 || p[17] != 0x85 || p[18] != 0xC0 || p[19] != 0x74 || p[21] != 0x48 ||
        p[22] != 0x8B || p[23] != 0x98)
        return false;
    r.getPlayer = at + 16 + (intptr_t)Rd32(p + 12);
    r.comp = (uint32_t)Rd32(p + 24);
    return r.comp >= 0x10 && r.comp < 0x10000;
}

// When the game thread may apply the next pick: the look must have been idle (busy = false) for kQuietMs, and kGapMs must
// have passed since the last apply. Rapid picks only keep the newest request (menu/outfits.h g_pending).
constexpr uint64_t kQuietMs = 600, kGapMs = 1500;
struct Pace {
    uint64_t quietSince = 0;  // 0 = busy (or not sampled yet)
    uint64_t lastApply = 0;
};
inline bool PaceOk(Pace& p, uint64_t now, bool busy) {
    if (busy) {
        p.quietSince = 0;
        return false;
    }
    if (!p.quietSince) p.quietSince = now ? now : 1;
    return now - p.quietSince >= kQuietMs && (!p.lastApply || now - p.lastApply >= kGapMs);
}

// What we changed, so "Original look" can put it back (persisted between sessions by menu/outfits.h).
constexpr int kSavedVersion = 2;  // 1 (no "v=" line) = 2.0.11-test3, whose words are in the wrong block
struct Saved {
    int version = kSavedVersion;     // of the text it was read from
    char worn[64] = "";              // slug of the outfit being worn ("" = none, or pieces of several outfits)
    char piece[5][64] = {};          // per armor slot (kArmorKeys order): slug of the outfit whose piece we put there
    bool touched[kSets][kWords] = {};
    uint16_t orig[kSets][kWords] = {};   // the word before our first write
    uint16_t wrote[kSets][kWords] = {};  // what we wrote (restore only while the word still holds it)
};

// Put back every word we changed that still holds our value (a word the player changed since stays theirs).
// Returns words restored.
inline int Restore(uint16_t words[kSets][kWords], Saved& sv) {
    int n = 0;
    for (int s = 0; s < kSets; ++s)
        for (int i = 0; i < kWords; ++i) {
            if (!sv.touched[s][i]) continue;
            if (words[s][i] == sv.wrote[s][i]) {
                words[s][i] = sv.orig[s][i];
                ++n;
            }
            sv.touched[s][i] = false;
        }
    sv.worn[0] = 0;
    for (auto& p : sv.piece) p[0] = 0;
    return n;
}

// Wear an outfit: slotIdx[k] = SlotIndex(o.p[k].slot) from the game (picks outside the armor rows are skipped).
// Slots the previous outfit used and this one does not go back to the player's own look first.
// Returns words written (0 = nothing wearable).
inline int Wear(uint16_t words[kSets][kWords], Saved& sv, const Outfit& o, const int* slotIdx) {
    bool use[kWords] = {};
    uint16_t val[kWords] = {};
    int usable = 0;
    for (int k = 0; k < o.n; ++k) {
        const int i = slotIdx[k];
        if (i < kArmorLo || i > kArmorHi || use[i]) continue;
        use[i] = true;
        val[i] = o.p[k].id;
        ++usable;
    }
    if (!usable) return 0;
    for (int s = 0; s < kSets; ++s)
        for (int i = 0; i < kWords; ++i)
            if (sv.touched[s][i] && !use[i]) {
                if (words[s][i] == sv.wrote[s][i]) words[s][i] = sv.orig[s][i];
                sv.touched[s][i] = false;
            }
    int n = 0;
    for (int s = 0; s < kSets; ++s)
        for (int i = 0; i < kWords; ++i) {
            if (!use[i]) continue;
            if (!sv.touched[s][i] || words[s][i] != sv.wrote[s][i]) {  // first write, or the player changed it since: new original
                sv.orig[s][i] = words[s][i];
                sv.touched[s][i] = true;
            }
            words[s][i] = val[i];
            sv.wrote[s][i] = val[i];
            ++n;
        }
    snprintf(sv.worn, sizeof sv.worn, "%s", o.slug);
    for (auto& p : sv.piece) p[0] = 0;
    for (int k = 0; k < o.n; ++k)
        if (SlotGroup(o.p[k].slot) >= 0) snprintf(sv.piece[SlotGroup(o.p[k].slot)], sizeof sv.piece[0], "%s", o.slug);
    return n;
}

// "worn" = the one outfit every worn piece is from ("" when none, or pieces from several outfits are mixed).
inline void SyncWorn(Saved& sv) {
    const char* one = nullptr;
    for (const auto& p : sv.piece) {
        if (!p[0]) continue;
        if (one && strcmp(one, p)) { sv.worn[0] = 0; return; }
        one = p;
    }
    snprintf(sv.worn, sizeof sv.worn, "%s", one ? one : "");
}

// Wear ONE piece: idx = SlotIndex(slot) from the game. Every other slot stays as it is (pieces of different outfits mix).
// Returns words written (0 = idx is not an armor row, nothing changed).
inline int WearPiece(uint16_t words[kSets][kWords], Saved& sv, int idx, uint16_t slot, uint16_t id, const char* slug) {
    const int g = SlotGroup(slot);
    if (idx < kArmorLo || idx > kArmorHi || g < 0 || !id) return 0;
    int n = 0;
    for (int s = 0; s < kSets; ++s) {  // both sets, like Wear
        if (!sv.touched[s][idx] || words[s][idx] != sv.wrote[s][idx]) {  // first write, or the player changed it since
            sv.orig[s][idx] = words[s][idx];
            sv.touched[s][idx] = true;
        }
        words[s][idx] = id;
        sv.wrote[s][idx] = id;
        ++n;
    }
    snprintf(sv.piece[g], sizeof sv.piece[g], "%s", slug ? slug : "");
    SyncWorn(sv);
    return n;
}

// Put back ONE slot (idx = SlotIndex(slot)) where it still holds our value. Returns words restored.
inline int RestorePiece(uint16_t words[kSets][kWords], Saved& sv, int idx, uint16_t slot) {
    const int g = SlotGroup(slot);
    if (idx < kArmorLo || idx > kArmorHi) return 0;
    int n = 0;
    for (int s = 0; s < kSets; ++s) {
        if (!sv.touched[s][idx]) continue;
        if (words[s][idx] == sv.wrote[s][idx]) {
            words[s][idx] = sv.orig[s][idx];
            ++n;
        }
        sv.touched[s][idx] = false;
    }
    if (g >= 0) sv.piece[g][0] = 0;
    SyncWorn(sv);
    return n;
}

// ---- the apply queue: every change is one step, applied one per paced game-thread tick ---------------------------------
// A full set queues one wear step per validated piece; each step is checked again on the game thread before its write.
enum StepKind { kStepWear = 1, kStepRestoreSlot = 2, kStepRestoreAll = 3 };
struct Step {
    int kind = 0;
    uint16_t slot = 0, id = 0;  // id: wear only
    char slug[64] = "";
    char name[80] = "";
};
constexpr int kMaxSteps = 8;
struct Queue {
    Step s[kMaxSteps];
    int n = 0;
    // Original look drops whatever is queued; a step for a slot replaces the queued step for that slot (newest pick wins).
    void Push(const Step& st) {
        if (st.kind == kStepRestoreAll) n = 0;
        else
            for (int i = 0; i < n; ++i)
                if (s[i].kind != kStepRestoreAll && s[i].slot == st.slot) {
                    for (int k = i; k + 1 < n; ++k) s[k] = s[k + 1];
                    --n;
                    break;
                }
        if (n == kMaxSteps) {  // can't happen (5 slots + 1 restore), but never overflow: drop the oldest
            for (int k = 0; k + 1 < n; ++k) s[k] = s[k + 1];
            --n;
        }
        s[n++] = st;
    }
    bool Pop(Step& out) {
        if (!n) return false;
        out = s[0];
        for (int k = 0; k + 1 < n; ++k) s[k] = s[k + 1];
        --n;
        return true;
    }
};

// ---- the tab's layout: "Full sets", then one section per armor slot, then "Other" -----------------------------------
// Section 0 = Full sets, 1..5 = kArmorKeys (head .. legs), 6 = Other (outfits whose line names no slot: an older
// shrine-outfits.tsv without the look column, or nothing wearable).
constexpr int kSecSets = 0, kSecOther = 6, kSections = 7;
inline const char* SectionName(int sec) {
    static const char* const k[kSections] = {"Full sets", "Head", "Body", "Arms", "Waist", "Legs", "Other"};
    return sec >= 0 && sec < kSections ? k[sec] : "?";
}
// Bit g = the outfit has a checked look for kArmorKeys[g] (from its look column only; picks alone never make a piece).
inline unsigned PieceMask(const Outfit& o) {
    unsigned m = 0;
    for (int i = 0; i < o.nl; ++i)
        if (SlotGroup(o.look[i].slot) >= 0) m |= 1u << SlotGroup(o.look[i].slot);
    return m;
}
inline bool PieceWearable(const Outfit& o, int g) { return o.checked && g >= 0 && g < 5 && (PieceMask(o) >> g & 1); }
enum EntryKind { kEntHeader = 1, kEntSet, kEntAllOriginal, kEntPiece, kEntSlotOriginal, kEntOther };
struct Entry {
    int kind = 0, sec = 0, outfit = -1;  // outfit: kEntSet / kEntPiece / kEntOther
};
// The rows of the tab, in order. collapsed[sec] = show only that section's header. Returns the count (<= cap).
inline int BuildLayout(const Outfit* l, int n, const bool* collapsed, Entry* out, int cap) {
    int k = 0;
    auto add = [&](int kind, int sec, int outfit) {
        if (k < cap) out[k++] = Entry{kind, sec, outfit};
    };
    auto open = [&](int sec) { return !collapsed || !collapsed[sec]; };
    add(kEntHeader, kSecSets, -1);
    if (open(kSecSets)) {
        for (int i = 0; i < n; ++i)
            if (PieceMask(l[i])) add(kEntSet, kSecSets, i);
        add(kEntAllOriginal, kSecSets, -1);
    }
    for (int g = 0; g < 5; ++g) {
        add(kEntHeader, 1 + g, -1);
        if (!open(1 + g)) continue;
        for (int i = 0; i < n; ++i)
            if (PieceMask(l[i]) >> g & 1) add(kEntPiece, 1 + g, i);
        add(kEntSlotOriginal, 1 + g, -1);
    }
    bool other = false;
    for (int i = 0; i < n; ++i) other |= !PieceMask(l[i]);
    if (other) {
        add(kEntHeader, kSecOther, -1);
        if (open(kSecOther))
            for (int i = 0; i < n; ++i)
                if (!PieceMask(l[i])) add(kEntOther, kSecOther, i);
    }
    return k;
}

// Saved <-> one ini-style line per touched word: "s:i=orig:wrote" (hex). Text is plain ASCII.
inline int FormatSaved(const Saved& sv, char* out, size_t cap) {
    int n = snprintf(out, cap, "v=%d\nworn=%s\n", kSavedVersion, sv.worn);
    for (int g = 0; g < 5; ++g)  // older builds skip these lines (no "s:i=" form)
        if (sv.piece[g][0] && n > 0 && (size_t)n < cap) n += snprintf(out + n, cap - (size_t)n, "piece=%04x:%s\n", kArmorKeys[g], sv.piece[g]);
    for (int s = 0; s < kSets; ++s)
        for (int i = 0; i < kWords; ++i)
            if (sv.touched[s][i] && n > 0 && (size_t)n < cap)
                n += snprintf(out + n, cap - (size_t)n, "%d:%x=%x:%x\n", s, i, sv.orig[s][i], sv.wrote[s][i]);
    return n;
}
inline void ParseSaved(const char* text, Saved& sv) {
    sv = Saved{};
    sv.version = 1;
    const char* s = text ? text : "";
    while (*s) {
        const char* line = s;
        while (*s && *s != '\n') ++s;
        const char* next = *s ? s + 1 : s;
        if (strncmp(line, "v=", 2) == 0) {
            sv.version = atoi(line + 2);
        } else if (strncmp(line, "worn=", 5) == 0) {
            Field(line + 5, sv.worn, sizeof sv.worn);
            for (char* c = sv.worn; *c; ++c)
                if (*c == '\n' || *c == '\r') *c = 0;
        } else if (strncmp(line, "piece=", 6) == 0) {
            char* e = nullptr;
            const unsigned long slot = strtoul(line + 6, &e, 16);
            const int g = e && *e == ':' && slot <= 0xFFFF ? SlotGroup((uint16_t)slot) : -1;
            if (g >= 0) Field(e + 1, sv.piece[g], sizeof sv.piece[g]);
        } else {
            unsigned set = 0, idx = 0, o = 0, w = 0;
            if (sscanf(line, "%u:%x=%x:%x", &set, &idx, &o, &w) == 4 && set < (unsigned)kSets && idx >= (unsigned)kArmorLo &&
                idx <= (unsigned)kArmorHi && o <= 0xFFFF && w <= 0xFFFF && w != 0) {
                sv.touched[set][idx] = true;
                sv.orig[set][idx] = (uint16_t)o;
                sv.wrote[set][idx] = (uint16_t)w;
            }
        }
        s = next;
    }
}

// Why a change can't be applied right now ("" = go). Inputs are the menu's live signals.
struct Gate {
    bool sitesOk = false, haveState = false, player = false, gameMenu = false, controlOff = false, online = false,
         soulCoreForm = false;
};
inline const char* Blocked(const Gate& g) {
    if (!g.sitesOk) return "not available on this game version";
    if (g.online) return "not while playing online";
    if (!g.haveState || !g.player) return "load your save first";
    if (g.soulCoreForm) return "not during a Soul Core transformation";
    if (g.gameMenu) return "close the game's menu first";
    if (g.controlOff) return "wait until you have control";
    return "";
}

}  // namespace outfits
