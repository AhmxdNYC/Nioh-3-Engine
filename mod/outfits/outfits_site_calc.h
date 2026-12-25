// outfits_site_calc.h - Outfits: the byte patterns of the game code the page needs, what their hits decode to, and the layout of the
// game data behind them (appearance words, item / look tables, online flags). Pure (no game access): bytes in, addresses and
// offsets out. of_addr.h looks the patterns up; outfits_core.h holds the rules and says how the game changes a look. A game update
// that moves something touches the address files only: this one, outfitbody_site_calc.h (Outfits > Body) and rvas.json.
// Tested by tests/outfits_test.cpp and tests/test_outfit_patterns.py.
#pragma once
#include <cstdint>
#include <cstring>

namespace outfits {

inline int32_t Rd32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

// ---- patterns ---------------------------------------------------------------------------------------------------------------
// All unique in 3.00.02, 3.00.01 and 2.02 (tests/test_outfit_patterns.py). Wildcards: rel32 / rip disp32 / struct offsets only.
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

// ---- the appearance words -----------------------------------------------------------------------------------------------------
constexpr int kSets = 2;          // appearance sets: 0 = Samurai style, 1 = Ninja style (look reader 302968 picks by style;
                                  // the transmog UI +0x14B4 = style). Every write dresses both, so a look shows in either style
constexpr int kSetStride = 0x50;  // bytes per set: 40 u16 words
constexpr int kWords = 40;
constexpr int kArmorLo = 0x20, kArmorHi = 0x27;  // armor rows of the state (SlotIndex adds 0x20)

// The transmog UI's state site -> addresses. hit = the matched bytes, at = their address.
struct StateSite {
    uintptr_t global = 0;  // address of the rip global G (holds a pointer to the save/game data)
    uint32_t off = 0;      // state table offset inside *G (0x23F9F0 on both DLC2 builds)
    uintptr_t setWord = 0, refresh = 0;
};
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

// ---- the item and look tables -------------------------------------------------------------------------------------------------
// Both tables have the game-file layout in memory too: u32 magic 20042200h, u32 row count, rows (data + 8).
//   item table  (/2E/D4E1DB3B..., lookup 303384: imul 1A0h): stride 1A0h; word 24 = slot key, 47 / 48 = male / female
//               equip-model key, 84 hi16 = item id
//   equip table (/E0/72A5FB67..., lookup 303B4C: imul E4h): stride E4h; word 0 = key, 1 = slot code (head 1F, body 20,
//               arms 21, waist 22, legs 23), 15 = body-mask key (the look), 16 = content pack (0 = base game)
constexpr uint32_t kTableMagic = 0x20042200u, kItemStride = 0x1A0, kEquipStride = 0xE4;
constexpr int kItemWords = (int)(kItemStride / 4), kEquipWords = (int)(kEquipStride / 4);
constexpr int kItemSlot = 24, kItemMale = 47, kItemFemale = 48, kItemId = 84;
constexpr int kEquipKey = 0, kEquipSlot = 1, kEquipLook = 15, kEquipPack = 16;

// ---- online / co-op ---------------------------------------------------------------------------------------------------------
constexpr uint32_t kNetConnectedOff = 0x1DC;  // net manager: the "connected" byte
constexpr uint32_t kModeOnlineOff = 0x34;     // play mode: the online word

}  // namespace outfits
