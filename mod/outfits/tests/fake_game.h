// fake_game.h - a small stand-in for the running game for of_dll_test.cpp: a PE image in memory with the code sites the mod looks for
// (the two functions it calls are real code and really run), and the game data they lead to - save words, item / look tables, body
// mask table, player, online flags. Patterns come from the mod's own headers, so the test follows them.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "../outfitbody_site_calc.h"
#include "../outfitany_calc.h"
#include "../outfits_core.h"
#include "../outfits_site_calc.h"
#include "../rvas_gen.h"

namespace game {

constexpr uint32_t TEXT = 0x1000, TEXT_N = 0x2000, DATA = 0x3000, IMG_N = 0x4000;
constexpr uint32_t FILL = 0x1A00, FILLFN = 0x1B00, COPY = 0x1B20, WORDS = 0x1B80, SEX = 0x1C00, VIEWER = 0x1D00;  // the player's look fill (outfitany_calc.h)
constexpr uint32_t STATE = 0x1100, SLOT = 0x1200, ROW = 0x1280, REFRESH = 0x1300, PLAYER = 0x1380, BUSY = 0x1400, TABLES = 0x1500, MASK = 0x1600,
                   LOOKUP = 0x1680, RVAS = 0x1800;
constexpr uint32_t G_SAVE = DATA + 0x100, G_SLOT = DATA + 0x108, G_DIR = DATA + 0x110, G_RVA = DATA + 0x200;
constexpr uint32_t kSaveOff = 0x2000, kComp = 0x3A0, kLoading = 0xB94, kPendingOff = 0x968;
constexpr uint32_t kSexOff = 0xE00, kBlockOff = 0x590, kWordsOff = 0x1F00, kStyleOff = 0x2C;
constexpr int kItems = 100, kMaskRows = 16;

inline uint8_t* img = nullptr;
inline uint8_t save[0x2100];                 // the heap block with the appearance words at +kSaveOff
inline void* saveInner = save;               // [G] -> this -> save
inline uint8_t slotObj[0x400], chr[0x1000], playerTab[0x1400], net[0x200], mode[0x40];
inline uint8_t* const look = chr;            // [component] = the character again, with the "still loading" fields
alignas(8) inline uint8_t comp[0x2600];      // its look component: the character, the style, the look block with the words
alignas(8) inline uint8_t viewChr[0x1000], viewComp[0x2600], window[0x1000];  // the character viewer: its own figure of the player, and the window that has it
constexpr uint32_t kFigure = 0xCD0;
inline volatile LONG fills = 0;              // the game dressed the player
inline uint8_t items[8 + kItems * outfits::kItemStride], equip[8 + kItems * outfits::kEquipStride], masks[8 + kMaskRows * outfitbody::kRowBytes];
inline void *itemObj = items, *equipObj = equip, *maskObj = masks;
inline void* dir[16];
inline volatile LONG rebuilds = 0;           // calls of the game's look rebuild
inline ULONGLONG rebuiltAt[16], tickAt = 0, tickOf[16];  // when each rebuild ran, and when its game tick began
inline DWORD rebuildThread = 0;

inline void Put32(uint32_t rva, uint32_t v) { memcpy(img + rva, &v, 4); }
inline void Rel(uint32_t at, uint32_t end, uint32_t target) { Put32(at, target - end); }  // rel32 / rip disp32
inline void PutPtr(uint32_t rva, const void* p) { memcpy(img + rva, &p, 8); }
inline int Bytes(uint32_t rva, const char* sig) {
    int n = 0;
    for (const char* c = sig; *c;) {
        if (*c == ' ') { ++c; continue; }
        const char h[3] = {c[0], c[1], 0};
        img[rva + n++] = *c == '?' ? 0 : (uint8_t)strtoul(h, nullptr, 16);
        c += 2;
    }
    return n;
}
inline void Jump(uint32_t rva, void* fn) {  // mov rax, fn / jmp rax
    img[rva] = 0x48; img[rva + 1] = 0xB8; PutPtr(rva + 2, fn); img[rva + 10] = 0xFF; img[rva + 11] = 0xE0;
}
inline int RowOf(void*, uint32_t key) {  // slot key -> armor row, as the game's table lookup
    for (int i = 0; i < 5; ++i) if (outfits::kArmorKeys[i] == key) return i;
    return -1;
}
inline bool noPlayer = false;
inline void* PlayerOf(int i) { return i || noPlayer ? nullptr : chr; }
inline void Fill(uint8_t* block, int) {      // the game's own: the save's words, both styles
    InterlockedIncrement(&fills);
    memcpy(block + kWordsOff, save + kSaveOff, 2 * outfits::kSetStride);
}
inline uint16_t OpenViewer(int row) {         // the viewer dresses its figure; the word it is made from, style 0
    void *c = viewComp, *self = viewChr;
    memcpy(viewChr + kComp, &c, 8);
    memcpy(viewComp, &self, 8);
    memcpy(viewChr + kSexOff, chr + kSexOff, 4);
    memcpy(window + kFigure, &self, 8);
    reinterpret_cast<void (*)(void*, int)>(img + VIEWER)(window, 0);
    uint16_t v;
    memcpy(&v, viewComp + kBlockOff + kWordsOff + (outfits::kArmorLo + row) * 2, 2);
    return v;
}
inline void Dress() { reinterpret_cast<void (*)(void*)>(img + FILL)(comp); }  // what every load, gear or style change comes to
inline uint16_t Shown(int set, int row) {    // the player's own word, what the look is made from
    uint16_t v;
    memcpy(&v, comp + kBlockOff + kWordsOff + set * outfits::kSetStride + (outfits::kArmorLo + row) * 2, 2);
    return v;
}
inline void OnRebuild() {
    Dress();
    rebuildThread = GetCurrentThreadId();
    tickOf[rebuilds & 15] = tickAt;
    rebuiltAt[rebuilds & 15] = GetTickCount64();
    InterlockedIncrement(&rebuilds);
}
inline uint16_t Word(int set, int row) {
    uint16_t v;
    memcpy(&v, save + kSaveOff + set * outfits::kSetStride + (outfits::kArmorLo + row) * 2, 2);
    return v;
}
inline uint32_t Mask(int row) { return outfitbody::RowMask(masks, (uint32_t)row); }
inline void SetMask(int row, uint32_t key, uint32_t mask) {
    memcpy(masks + 8 + row * outfitbody::kRowBytes, &key, 4);
    memcpy(masks + 8 + row * outfitbody::kRowBytes + outfitbody::kMaskOff, &mask, 4);
}

inline void Refresh() {  // sub rsp / GetPlayer(0) / load the component / tell the test / return
    static const uint8_t a[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0, 0, 0, 0x33, 0xC9, 0xE8, 0, 0, 0, 0, 0x48, 0x85, 0xC0, 0x74, 0x13, 0x48, 0x8B, 0x98};
    memcpy(img + REFRESH, a, sizeof a);
    Rel(REFRESH + 12, REFRESH + 16, PLAYER);
    Put32(REFRESH + 24, kComp);
    uint32_t w = REFRESH + 28;
    img[w] = 0x48; img[w + 1] = 0xB8; PutPtr(w + 2, (void*)&OnRebuild); img[w + 10] = 0xFF; img[w + 11] = 0xD0;
    static const uint8_t z[] = {0x48, 0x81, 0xC4, 0xB0, 0, 0, 0, 0x5B, 0xC3};
    memcpy(img + w + 12, z, sizeof z);
}
inline void Code() {
    Bytes(STATE, outfits::kStateSig);
    Rel(STATE + 3, STATE + 7, G_SAVE); Put32(STATE + 25, kSaveOff); Rel(STATE + 30, STATE + 34, 0x1700); Rel(STATE + 35, STATE + 39, REFRESH);
    Bytes(SLOT, outfits::kSlotSig);
    Rel(SLOT + 16, SLOT + 20, G_SLOT); Put32(SLOT + 23, 0x348); Rel(SLOT + 28, SLOT + 32, ROW);
    Jump(ROW, (void*)&RowOf);
    Jump(PLAYER, (void*)&PlayerOf);
    Refresh();
    Bytes(BUSY, outfits::kBusySig);
    Put32(BUSY + 21, kLoading); Put32(BUSY + 30, kPendingOff);
    Bytes(TABLES, outfits::kTablesSig);
    Rel(TABLES + 3, TABLES + 7, G_DIR); img[TABLES + 17] = 0x68;
    Bytes(MASK, outfitbody::kMaskSig);
    Rel(MASK + 9, MASK + 13, G_DIR); img[MASK + 16] = 0x60; Rel(MASK + 18, MASK + 22, LOOKUP); img[MASK + 33] = 8;
    memcpy(img + LOOKUP, outfitbody::kLookupHead, 12); img[LOOKUP + 12] = 0x20; img[LOOKUP + 13] = 0xE8;
    memcpy(img + LOOKUP + 18, outfitbody::kLookupRow, 7); memcpy(img + LOOKUP + 26, outfitbody::kLookupMath, 14);
    memcpy(img + FILL, "\x48\x83\xEC\x28", 4);
    Bytes(FILL + 4, outfitany::kFillSig);
    img[FILL + 4 + 20] = 0x20; img[FILL + 4 + 29] = 7; img[FILL + 4 + 36] = 0x10;  // the three skips, not taken here
    img[FILL + 4 + 40] = kStyleOff; Put32(FILL + 4 + 44, kBlockOff); Rel(FILL + 4 + 49, FILL + 4 + 53, FILLFN);
    Jump(FILLFN, (void*)&Fill);
    Bytes(COPY, outfitany::kCopySig);
    Put32(COPY + 6, kWordsOff); Rel(COPY + 30, COPY + 34, G_SAVE); Put32(COPY + 40, kSaveOff);
    Bytes(WORDS, outfitany::kWordsSig);
    Put32(WORDS + 3, 0x1EE0); Put32(WORDS + 18, kWordsOff);
    Bytes(SEX, outfitany::kSexSig);
    Put32(SEX + 3, kComp); Put32(SEX + 19, kSexOff); Put32(SEX + 52, kBlockOff);
    memcpy(img + VIEWER, "\x57\x53\x48\x83\xEC\x28\x48\x8B\xF9\x8B\xDA", 11);  // push rdi, rbx / sub rsp,28h / mov rdi,rcx / mov ebx,edx
    const uint32_t v = VIEWER + 11, end = v + Bytes(v, outfitany::kViewerSig);
    Put32(v + 3, kFigure); Put32(v + 12, kComp); Put32(v + 19, kBlockOff); Rel(v + 24, v + 28, FILLFN); Put32(v + 31, kFigure);
    memcpy(img + end, "\x48\x83\xC4\x28\x5B\x5F\xC3", 7);
    for (int i = 0; i < gamerva::rvas::kCount; ++i) {  // the three "where is ..." instructions of rvas.json
        const auto& d = gamerva::rvas::kDefs[i];
        const uint32_t at = RVAS + 0x80 * i;
        Bytes(at, d.pattern);
        Rel(at + d.offset + d.dispOff, at + d.offset + d.insnLen, G_RVA + 8 * i);
        PutPtr(G_RVA + 8 * i, d.rva == 0x45C84F8 ? (void*)net : d.rva == 0x4709B50 ? (void*)mode : (void*)playerTab);
    }
}
inline void Data() {
    PutPtr(G_SAVE, &saveInner);
    PutPtr(G_SLOT, slotObj);
    PutPtr(G_DIR, dir);
    dir[0x58 / 8] = &equipObj; dir[0x60 / 8] = &maskObj; dir[0x68 / 8] = &itemObj;
    void *c = comp, *self = chr;
    memcpy(chr + kComp, &c, 8);
    memcpy(comp, &self, 8);
    for (int off : {0x1338, 0x1360}) { void* p = chr; memcpy(playerTab + off, &p, 8); }
    auto head = [](uint8_t* t, uint32_t n) { const uint32_t h[2] = {outfits::kTableMagic, n}; memcpy(t, h, 8); };
    head(items, kItems); head(equip, kItems); head(masks, kMaskRows);
    for (uint32_t i = 0; i < kItems; ++i) {  // item i: id 100h + i, armor slot i % 5, look 500h + i for both sexes; items 20 .. 24: that look on a woman only
        auto put = [&](uint8_t* t, uint32_t stride, int word, uint32_t v) { memcpy(t + 8 + i * stride + word * 4, &v, 4); };
        const uint16_t slot = outfits::kArmorKeys[i % 5];
        put(items, outfits::kItemStride, outfits::kItemSlot, slot);
        put(items, outfits::kItemStride, outfits::kItemMale, 1000 + i + (i / 5 == 4 ? 5 : 0));
        put(items, outfits::kItemStride, outfits::kItemFemale, 1000 + i);
        put(items, outfits::kItemStride, outfits::kItemId, (0x100 + i) << 16);
        put(equip, outfits::kEquipStride, outfits::kEquipKey, 1000 + i);
        put(equip, outfits::kEquipStride, outfits::kEquipSlot, outfits::SlotCode(slot));
        put(equip, outfits::kEquipStride, outfits::kEquipLook, 0x500 + i);
    }
    for (int i = 0; i < kMaskRows; ++i) SetMask(i, 0xAAAA0001u + i, 0x10u);
}
inline void Create() {
    img = static_cast<uint8_t*>(VirtualAlloc(nullptr, IMG_N, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    memset(img + TEXT, 0xCC, TEXT_N);
    auto* d = reinterpret_cast<IMAGE_DOS_HEADER*>(img);
    d->e_magic = IMAGE_DOS_SIGNATURE;
    d->e_lfanew = 0x80;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(img + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 2;
    nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = IMG_N;
    auto sec = [&](int i, const char* n, uint32_t va, uint32_t len, uint32_t ch) {
        IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt) + i;
        memcpy(s->Name, n, strlen(n));
        s->VirtualAddress = va;
        s->Misc.VirtualSize = len;
        s->Characteristics = ch;
    };
    sec(0, ".text", TEXT, TEXT_N, IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ);
    sec(1, ".data", DATA, IMG_N - DATA, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE);
    Code();
    Data();
}

}  // namespace game
