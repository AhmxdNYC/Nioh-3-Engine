// of_addr.h - where the game's code and data are: the one lookup of Nioh3Outfits. Resolve() finds every byte pattern once and fills
// one struct, g; the logic (outfits.h, outfitbody.h, of_game.h) only reads it. Patterns and layouts: outfits_site_calc.h,
// outfitbody_site_calc.h and rvas.json. Each part fails closed on its own: wear (needs all four of its sites), body (its one site),
// session (nothing found = online, player unknown).
#pragma once
#include <windows.h>
#include <cstdint>

#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "of_scan.h"
#include "outfitbody_site_calc.h"
#include "outfits_site_calc.h"

namespace ofaddr {

struct Wear {                       // Outfits: wear a look, original look
    bool ok = false;
    outfits::StateSite state;       // the appearance words
    outfits::BusySite busy;         // "a look is still loading" fields
    outfits::TablesSite tables;     // item / look tables
    outfits::RefreshSite look;      // GetPlayer, look component
    int (*slotIndex)(void*, uint32_t) = nullptr;
    void (*refresh)() = nullptr;
};
struct Body {                       // Outfits > Body
    bool ok = false;
    outfitbody::MaskSite mask;
};
struct Session {                    // pointers in the image; 0 = not found
    uintptr_t net = 0, mode = 0, players = 0;
    uint32_t playerSlot0 = 0;       // the local player's entry in the player table
};
struct Addresses {
    uintptr_t base = 0;             // Nioh3.exe, set at the start
    uintptr_t imgLo = 0, imgHi = 0; // its image (the appearance words are never inside it)
    Wear wear;
    Body body;
    Session session;
};
inline Addresses g;
inline bool g_done = false;

inline uintptr_t ImageSize(uintptr_t base) {
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        return nt->Signature == IMAGE_NT_SIGNATURE ? nt->OptionalHeader.SizeOfImage : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
inline bool DecodeWear(const uint8_t* hs, const uint8_t* hb, const uint8_t* ht, Wear& w) {
    __try {
        return outfits::DecodeStateSite(hs, (uintptr_t)hs, w.state) && outfits::DecodeBusySite(hb, w.busy) &&
               outfits::DecodeTablesSite(ht, (uintptr_t)ht, w.tables) &&
               outfits::DecodeRefresh(reinterpret_cast<const uint8_t*>(w.state.refresh), w.state.refresh, w.look);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool DecodeBody(const uint8_t* h, Body& b) {
    __try {
        return outfitbody::DecodeMaskSite(h, (uintptr_t)h, b.mask) && outfitbody::LookupOk(reinterpret_cast<const uint8_t*>(b.mask.lookup));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline void ResolveWear(void (*log)(const char*, ...)) {
    Wear& w = g.wear;
    uint8_t *hs = nullptr, *hk = nullptr, *hb = nullptr, *ht = nullptr;
    const int ns = ofscan::Count(g.base, outfits::kStateSig, &hs);
    const int nk = ofscan::Count(g.base, outfits::kSlotSig, &hk);
    const int nb = ofscan::Count(g.base, outfits::kBusySig, &hb);
    const int nt = ofscan::Count(g.base, outfits::kTablesSig, &ht);
    const bool ok = ns == 1 && nk == 1 && nb == 1 && nt == 1 && hs && hk && hb && ht && g.imgHi > g.imgLo && DecodeWear(hs, hb, ht, w);
    if (ok) {
        w.slotIndex = reinterpret_cast<int (*)(void*, uint32_t)>(hk);
        w.refresh = reinterpret_cast<void (*)()>(w.state.refresh);
    }
    w.ok = ok;
    log("OUTFITS: %s (state site %d, slot index %d, look-busy check %d, item tables %d hit(s) - need 1 each)",
        ok ? "ready" : "not available on this game version", ns, nk, nb, nt);
    if (!ok) return;
    log("OUTFITS: state = [+%llX]+%X, refresh +%llX, slot index +%llX", (unsigned long long)(w.state.global - g.base), w.state.off,
        (unsigned long long)(w.state.refresh - g.base), (unsigned long long)((uintptr_t)hk - g.base));
    log("OUTFITS: look busy = character +%X != 0 or +%X != 0 (character = [GetPlayer +%llX (0) + %X])", w.busy.state, w.busy.pending,
        (unsigned long long)(w.look.getPlayer - g.base), w.look.comp);
}
// The table directory must be the one the item table reader uses, when that was found.
inline void ResolveBody(void (*log)(const char*, ...)) {
    Body& b = g.body;
    uint8_t* hm = nullptr;
    const int nm = ofscan::Count(g.base, outfitbody::kMaskSig, &hm);
    bool ok = nm == 1 && hm && DecodeBody(hm, b);
    if (ok && g.wear.ok && g.wear.tables.dir && g.wear.tables.dir != b.mask.dir) ok = false;
    b.ok = ok;
    log("OUTFITS: body parts %s (body mask site %d hit(s) - need 1; table = [[+%llX]+%X], lookup +%llX, mask +%X)",
        ok ? "ready" : "not available on this game version", nm, ok ? (unsigned long long)(b.mask.dir - g.base) : 0ull, b.mask.tableOff,
        ok ? (unsigned long long)(b.mask.lookup - g.base) : 0ull, b.mask.maskOff);
}
inline uintptr_t At(uint32_t rva) { return rva ? g.base + rva : 0; }
// Worker, once, when the game's code is readable (of_run.h LookUp).
inline void Resolve(void (*log)(const char*, ...)) {
    if (g_done || !g.base) return;
    g_done = true;
    g.imgLo = g.base;
    g.imgHi = g.imgLo + ImageSize(g.base);
    gamerva::Init(g.base, n3kb_classify(g.base) != N3KB_UNKNOWN, log);
    gamerva::Verify();
    g.session.net = At(Grva(0x45C84F8));
    g.session.mode = At(Grva(0x4709B50));
    g.session.playerSlot0 = gamerva::g_playerSlot0Off;
    g.session.players = At(Grva(0x4745348));
    ResolveWear(log);
    ResolveBody(log);
}

}  // namespace ofaddr
