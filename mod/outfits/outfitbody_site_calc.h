// outfitbody_site_calc.h - Outfits > Body: the byte pattern of the game's body-mask reader and the layout of its table rows.
// Pure (no game access): bytes in, offsets out. The rest of the page's logic is outfitbody_calc.h, which includes this file and
// describes how the game uses the table. Tested by tests/outfitbody_test.cpp and tests/test_outfit_patterns.py.
#pragma once
#include <cstdint>
#include <cstring>

namespace outfitbody {

// kMaskSig = 2FF5E8 on both builds (unique in 3.00.02, 3.00.01 and 2.02, tests/test_outfit_patterns.py):
//   mov edx,[rcx+KEY] / mov rcx,[rip+G] / mov rcx,[rcx+TABLE] / call Lookup / test rax,rax / jz far / mov esi,[rax+MASK]
inline constexpr const char* kMaskSig =
    "8B 91 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8B 49 ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 8B 70 ??";
// The lookup's own code (300CF8): the returned row is data + 8 + idx * 20 (lea rax,[rax+rax*4] / lea rax,[rax+2] /
// lea rax,[rdx+rax*4]) - checked byte for byte at the call target, so the row layout is proven on every build.
inline constexpr uint8_t kLookupHead[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49};
inline constexpr uint8_t kLookupRow[] = {0x48, 0x8B, 0x13, 0x3B, 0x42, 0x04, 0x73};  // + rel8, then the row math
inline constexpr uint8_t kLookupMath[] = {0x8B, 0xC0, 0x48, 0x8D, 0x04, 0x80, 0x48, 0x8D, 0x40, 0x02, 0x48, 0x8D, 0x04, 0x82};

constexpr uint32_t kTableMagic = 0x20042200u;
constexpr uint32_t kRowBytes = 20, kMaskOff = 8;  // row = data + 8 + idx * 20; hideMask = row + 8

struct MaskSite {
    uintptr_t dir = 0;      // address of the rip global (the game-data table directory)
    uint32_t tableOff = 0;  // 60h
    uint32_t keyOff = 0;    // 1F8h (model's body-mask key, for the log)
    uintptr_t lookup = 0;   // 300CF8
    uint32_t maskOff = 0;   // 8
};
inline int32_t Rd32s(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}
inline uint32_t Rd32u(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
// h = the kMaskSig hit (at = its address). Fixed bytes are checked again; the row offset must be the hideMask word.
inline bool DecodeMaskSite(const uint8_t* h, uintptr_t at, MaskSite& s) {
    if (h[0] != 0x8B || h[1] != 0x91 || h[6] != 0x48 || h[7] != 0x8B || h[8] != 0x0D || h[13] != 0x48 || h[14] != 0x8B || h[15] != 0x49 ||
        h[17] != 0xE8 || h[22] != 0x48 || h[23] != 0x85 || h[24] != 0xC0 || h[25] != 0x0F || h[26] != 0x84 || h[31] != 0x8B || h[32] != 0x70)
        return false;
    s.keyOff = Rd32u(h + 2);
    s.dir = at + 13 + (intptr_t)Rd32s(h + 9);
    s.tableOff = h[16];
    s.lookup = at + 22 + (intptr_t)Rd32s(h + 18);
    s.maskOff = h[33];
    return s.maskOff == kMaskOff && s.tableOff >= 8 && s.tableOff < 0x80 && (s.tableOff & 7) == 0;
}
// f = the first 40 bytes at MaskSite::lookup.
inline bool LookupOk(const uint8_t* f) {
    return !memcmp(f, kLookupHead, sizeof kLookupHead) && f[12] == 0x20 && f[13] == 0xE8 && !memcmp(f + 18, kLookupRow, sizeof kLookupRow) &&
           !memcmp(f + 26, kLookupMath, sizeof kLookupMath);
}
inline uint32_t TableCount(const uint8_t* data) {
    const uint32_t m = Rd32u(data), n = Rd32u(data + 4);
    return m == kTableMagic && n >= 16 && n <= 200000 ? n : 0;
}
inline uint32_t RowKey(const uint8_t* data, uint32_t row) { return Rd32u(data + 8 + row * kRowBytes); }
inline uint32_t RowMask(const uint8_t* data, uint32_t row) { return Rd32u(data + 8 + row * kRowBytes + kMaskOff); }

}  // namespace outfitbody
