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

constexpr int kSets = 2;          // two appearance sets (the transmog UI picks one by its +0x14B4 flag); both are dressed
constexpr int kSetStride = 0x50;  // bytes per set: 40 u16 words
constexpr int kWords = 40;
constexpr int kArmorLo = 0x20, kArmorHi = 0x27;  // armor rows of the state (SlotIndex adds 0x20)
constexpr int kMaxOutfits = 24, kMaxPicks = 8;
inline const uint16_t kArmorKeys[5] = {0x0DF9, 0x2B2F, 0x07B7, 0x403B, 0x09A9};  // head, body, arms, waist, legs

struct Pick {
    uint16_t id = 0, slot = 0;
};
struct Outfit {
    char slug[64] = "";
    char name[80] = "";
    char replaces[200] = "";
    bool female = false, male = false;
    int n = 0;
    Pick p[kMaxPicks];
};

inline bool IsArmorKey(uint16_t k) {
    for (uint16_t a : kArmorKeys)
        if (a == k) return true;
    return false;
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
inline int ParseList(const char* text, Outfit* out, int max) {
    int n = 0;
    const char* s = text ? text : "";
    while (*s && n < max) {
        const char* line = s;
        while (*s && *s != '\n') ++s;
        const char* next = *s ? s + 1 : s;
        if (strncmp(line, "outfit\t", 7) == 0) {
            Outfit o;
            char sex[8], items[512];
            const char* p = Field(line + 7, o.slug, sizeof o.slug);
            p = Field(p, o.name, sizeof o.name);
            p = Field(p, sex, sizeof sex);
            p = Field(p, o.replaces, sizeof o.replaces);
            Field(p, items, sizeof items);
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
            if (o.n > 0 && o.slug[0]) out[n++] = o;
        }
        s = next;
    }
    return n;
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
    char worn[64] = "";              // slug of the outfit being worn ("" = none)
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
    return n;
}

// Saved <-> one ini-style line per touched word: "s:i=orig:wrote" (hex). Text is plain ASCII.
inline int FormatSaved(const Saved& sv, char* out, size_t cap) {
    int n = snprintf(out, cap, "v=%d\nworn=%s\n", kSavedVersion, sv.worn);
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
