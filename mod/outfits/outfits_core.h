// outfits_core.h - pure logic of the mod menu's "Outfits" tab (human 2026-12-18 "Outfits tab in mod menu is goal").
// Rules only: the byte patterns and layouts are outfits_site_calc.h, no game access here
// (outfits.h does the reads/writes). tests/outfits_test.cpp covers all of it offline.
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
#include "outfits_site_calc.h"

namespace outfits {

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

// ---- what the game shows ------------------------------------------------------------------------------------------------
// The outfits' files reach the game through the loader's overlay. At every game start it writes what came of that to
// <Mods>\Outfits\overlay\overlay-status.txt (n3engine/src/overlay.h): "active<TAB>group<TAB>files<TAB>loader",
// "off<TAB>group<TAB>stale|loader<TAB>why", "off<TAB>*<TAB>list<TAB>why", or "empty". No file = nothing was built for the game.
// An outfit that is on in Mod Forge but not in the game must not be offered: its armor would show its own look.
struct Shown {
    bool outfits = false, bodies = false;  // the looks (group "package") / the body masks (group "masks", off only when it says so)
    const char* why = "";                  // the reason in the player's words, "" = all is well
    bool stale = false;                    // that reason is a game update: Mod Forge's next start puts it right
};
inline Shown ParseShown(const char* text) {
    Shown r;
    const char* const kNone = "they were not built since the last install";
    const char* const kStale = "the game's files changed (a game update)";
    const char* pack = kNone;
    const char* mask = "";
    if (text && *text) pack = "the last game start says nothing about them";
    for (const char* s = text ? text : ""; *s;) {
        char state[8], group[16], kind[16];
        const char* p = Field(s, state, sizeof state);
        p = Field(p, group, sizeof group);
        Field(p, kind, sizeof kind);
        while (*s && *s != '\n') ++s;
        if (*s) ++s;
        const bool on = !strcmp(state, "active"), off = !strcmp(state, "off"), all = !strcmp(group, "*");
        if (!strcmp(state, "empty")) pack = kNone;
        if (!on && !off) continue;
        const char* why = on ? "" : !strcmp(kind, "stale") ? kStale
                        : !strcmp(kind, "loader") ? "the mod loader could not hand them to the game" : "their file list could not be used";
        if (all && on) continue;
        if (all || !strcmp(group, "package")) pack = why;
        if (all || !strcmp(group, "masks")) mask = why;
    }
    r.outfits = !*pack;
    r.bodies = r.outfits && !*mask;
    r.why = *pack ? pack : mask;
    r.stale = r.why == kStale;
    return r;
}

// ---- item validation against the game's own tables ---------------------------------------------------------------------
// 2.0.11-test6 crash: Mod Forge chose Kusarigama Master Gauntlets / Greaves for YoRHa (pack 11 rows) over Thief's Gauntlets
// / Greaves (same look, pack 0); every crash followed that pick. A piece is worn only when ALL checks below pass.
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

// When the game thread may apply the next pick: the look must have been idle (busy = false) for kQuietMs, and kGapMs must
// have passed since the last apply. Rapid picks only keep the newest request (outfits.h g_pending).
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

// What we changed, so "Original look" can put it back (persisted between sessions by outfits.h).
constexpr const char* kAnyNone = "-";  // Saved::any: the player turned the slot's outfit off
constexpr int kSavedVersion = 2;  // 1 (no "v=" line) = 2.0.11-test3, whose words are in the wrong block
struct Saved {
    int version = kSavedVersion;     // of the text it was read from
    char worn[64] = "";              // slug of the outfit being worn ("" = none, or pieces of several outfits)
    char piece[5][64] = {};          // per armor slot (kArmorKeys order): slug of the outfit whose piece we put there
    char any[5][64] = {};            // "Show on any armor" (outfitany.h), per slot: the outfit turned on, kAnyNone, or "" = no choice yet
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
// kStepBody (Outfits > Body page, outfitbody.h): write the body mask rows the page asks for, then rebuild the look.
// kStepShow (outfitany.h): only rebuild the look, the words are put in while the game makes it.
enum StepKind { kStepWear = 1, kStepRestoreSlot = 2, kStepRestoreAll = 3, kStepBody = 4, kStepShow = 5 };
constexpr uint16_t kBodySlot = 0xFFFF;  // a body step's slot: never an armor key, so a newer body step replaces the queued one
constexpr uint16_t kShowSlot = 0xFFFE;  // the same for kStepShow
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
        if (st.kind == kStepRestoreAll) {  // keeps a queued body step (it is not a look pick)
            int k = 0;
            for (int i = 0; i < n; ++i)
                if (s[i].kind == kStepBody || s[i].kind == kStepShow) s[k++] = s[i];
            n = k;
        } else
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
// A record from 2.0.11-test8 names one outfit and no pieces: write the pieces down, so each can be turned off alone.
inline void ExpandOld(Saved& sv, const Outfit* l, int n) {
    if (!sv.worn[0]) return;
    for (const auto& p : sv.piece)
        if (p[0]) return;
    for (int i = 0; i < n; ++i)
        if (!strcmp(l[i].slug, sv.worn))
            for (int g = 0; g < 5; ++g)
                if (PieceMask(l[i]) >> g & 1) snprintf(sv.piece[g], sizeof sv.piece[g], "%s", l[i].slug);
}
// The record is one for all characters and is written at once; a look is only kept when the game saves. So of the record, keep the pieces
// that are in the loaded save (words) in both styles. idx[g] = the word of armor slot g, -1 = not known: nothing is said about that slot.
inline void KeepShown(Saved& sv, const uint16_t words[kSets][kWords], const int idx[5]) {
    for (int g = 0; g < 5; ++g) {
        const int i = idx[g];
        if (i < kArmorLo || i > kArmorHi) continue;
        for (int s = 0; s < kSets; ++s)
            if (!sv.touched[s][i] || words[s][i] != sv.wrote[s][i]) sv.piece[g][0] = 0;
    }
    SyncWorn(sv);
}
// What each armor slot shows once every queued step is done ("" = the game's own look). A slot holds one outfit, so turning one on
// turns the slot's other one off. The page draws its On / Off from this: a press shows at once, also while the change still waits.
struct Plan {
    char piece[5][64] = {};
    unsigned Mask(const char* slug) const {  // the slots this outfit is on in
        unsigned m = 0;
        for (int g = 0; g < 5; ++g)
            if (slug[0] && !strcmp(piece[g], slug)) m |= 1u << g;
        return m;
    }
};
inline Plan Planned(const Saved& saved, const Queue& q, const Outfit* l, int n) {
    Saved sv = saved;
    ExpandOld(sv, l, n);
    for (int i = 0; i < q.n; ++i) {
        const Step& st = q.s[i];
        const int g = SlotGroup(st.slot);
        if (st.kind == kStepRestoreAll) for (auto& p : sv.piece) p[0] = 0;
        else if (st.kind == kStepRestoreSlot && g >= 0) sv.piece[g][0] = 0;
        else if (st.kind == kStepWear && g >= 0) snprintf(sv.piece[g], sizeof sv.piece[g], "%s", st.slug);
    }
    Plan p;
    memcpy(p.piece, sv.piece, sizeof p.piece);
    return p;
}
inline bool PieceWearable(const Outfit& o, int g) { return o.checked && g >= 0 && g < 5 && (PieceMask(o) >> g & 1); }
enum EntryKind { kEntHeader = 1, kEntSet, kEntPiece, kEntOther };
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
    if (open(kSecSets))
        for (int i = 0; i < n; ++i)
            if (PieceMask(l[i])) add(kEntSet, kSecSets, i);
    for (int g = 0; g < 5; ++g) {
        add(kEntHeader, 1 + g, -1);
        if (!open(1 + g)) continue;
        for (int i = 0; i < n; ++i)
            if (PieceMask(l[i]) >> g & 1) add(kEntPiece, 1 + g, i);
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
    for (int g = 0; g < 5; ++g)
        if (sv.any[g][0] && n > 0 && (size_t)n < cap) n += snprintf(out + n, cap - (size_t)n, "any=%04x:%s\n", kArmorKeys[g], sv.any[g]);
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
        } else if (strncmp(line, "any=", 4) == 0) {
            char* e = nullptr;
            const unsigned long slot = strtoul(line + 4, &e, 16);
            const int g = e && *e == ':' && slot <= 0xFFFF ? SlotGroup((uint16_t)slot) : -1;
            if (g >= 0) Field(e + 1, sv.any[g], sizeof sv.any[g]);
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
