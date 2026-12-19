// gamerva_sites.h - #anybuild: gamerva::SitesOk inside the DLLs EngineFix hosts (Nioh3Streaming, Nioh3FramePacing,
// Nioh3Diagnostics, Nioh3FpsShader). Their gamerva state is a copy bound by the host (BindHost: g_known, g_resolve), so
// g_sitesMissing would stay null there and SitesOk would check nothing. This header brings EngineFix's per-file address
// table (rvas_gen.h kUses, the same build as the ASI) and counts the file's addresses the host's lookup does not find.
// Include it in exactly one .cpp of the DLL and call gamerva::BindHosted in BindHost.
// No host ABI change: the table is compiled in, lookups go through the bound g_resolve.
#pragma once
#include <cstdint>
#include <cstring>

#include "gamerva.h"
#include "../Nioh3EngineFix/src/rvas_gen.h"

namespace gamerva {
inline int SitesMissingHosted(const char* file, uint32_t* first) {
    int n = 0;
    for (int i = 0; i < rvas::kUseCount; ++i) {
        if (strcmp(rvas::kUses[i].file, file) != 0) continue;
        const uint32_t r = rvas::kUses[i].rva;
        bool none = true;
        for (int d = 0; d < rvas::kCount; ++d)
            if (rvas::kDefs[d].rva == r) {
                none = rvas::kDefs[d].kind == rvas::kNone;
                break;
            }
        const bool found = g_known ? !none : (g_resolve && g_resolve(r) != 0);
        if (!found) {
            if (!n && first) *first = r;
            ++n;
        }
    }
    return n;
}
// #anybuild: the gamerva state of a hosted DLL, the same as gamerva::Init sets in EngineFix (one copy instead of one per DLL).
// known / resolve: the host's g_known (the v2.02 exe) and lookup. DLC2 layout (IsDlc2, player slot offset) from the game exe's
// PE TimeDateStamp (>= 3.00.01), read here because the host ABI does not carry it. exeBase = GetModuleHandleW(nullptr).
inline void BindHosted(bool known, uint32_t (*resolve)(uint32_t), uintptr_t exeBase) {
    g_known = known;
    g_resolve = resolve;
    g_sitesMissing = &SitesMissingHosted;  // SitesOk checks the feature's own addresses here too
    g_isDlc2 = false;
    g_playerSlot0Off = 0xCDu * 0x18u;
    if (known || !exeBase) return;
    const auto* b = reinterpret_cast<const uint8_t*>(exeBase);
    if (b[0] != 'M' || b[1] != 'Z') return;
    int32_t lfanew = 0;
    memcpy(&lfanew, b + 0x3C, 4);
    if (lfanew <= 0 || lfanew >= 0x100000) return;
    uint32_t sig = 0, stamp = 0;
    memcpy(&sig, b + lfanew, 4);
    memcpy(&stamp, b + lfanew + 8, 4);  // IMAGE_NT_HEADERS.FileHeader.TimeDateStamp
    if (sig == 0x00004550u && stamp >= 0x6B1FC343u) {
        g_isDlc2 = true;
        g_playerSlot0Off = 0x1360u;
    }
}
}  // namespace gamerva
