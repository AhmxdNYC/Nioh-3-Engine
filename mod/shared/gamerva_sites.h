// gamerva_sites.h - #anybuild: gamerva::SitesOk inside the DLLs EngineFix hosts (Nioh3Streaming, Nioh3FramePacing,
// Nioh3Diagnostics, Nioh3FpsShader). Their gamerva state is a copy bound by the host (BindHost: g_known, g_resolve), so
// g_sitesMissing would stay null there and SitesOk would check nothing. This header brings EngineFix's per-file address
// table (rvas_gen.h kUses, the same build as the ASI) and counts the file's addresses the host's lookup does not find.
// Include it in exactly one .cpp of the DLL and set gamerva::g_sitesMissing = &gamerva::SitesMissingHosted in BindHost.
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
}  // namespace gamerva
