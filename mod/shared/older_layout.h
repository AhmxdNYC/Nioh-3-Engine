// older_layout.h - the gate of a feature that also runs on a game version from before 3.00.01. SitesOk (gamerva.h) refuses those, because
// its features read objects at the places 3.00.x has. Here the game's own code says where the fields are: every field whose place differs
// between versions has a row in rvas.json, an instruction that uses it, and the number in that instruction must be the one the feature uses.
// So no version number decides, and one address or one field that is not as expected keeps the feature off.
// 3.00.x: the same answer as SitesOk, the fields are not looked at.
#pragma once
#include <cstddef>
#include <cstring>

#include "gamerva.h"

namespace gamerva {
struct FieldAt {
    uint32_t rva;      // an instruction that uses the field
    uint8_t at, size;  // where in it the number is, and its bytes (1 or 4)
    uint32_t want;     // the number the feature uses before 3.00.01
};
inline bool FieldSame(uintptr_t base, const FieldAt& f) {
    const uint32_t r = Grva(f.rva);
    uint32_t v = 0;
    if (!base || !r || (f.size != 1 && f.size != 4)) return false;
    memcpy(&v, (const void*)(base + r + f.at), f.size);
    return v == f.want;
}
// files: null-terminated list of the feature's source files. *why: the reason for the log (per-thread buffer).
inline bool LayoutOk(uintptr_t base, bool knownBuild, const char* const* files, const FieldAt* fields, size_t n, const char** why = nullptr) {
    static thread_local char buf[240];
    uint32_t miss = 0;
    int nMiss = 0;
    const bool newer = SitesOk(knownBuild, files, &miss, &nMiss);
    if (knownBuild || IsDlc2()) {
        if (why) *why = SitesWhy(knownBuild, miss, nMiss);
        return newer;
    }
    if (why) *why = buf;
    if (nMiss || !g_sitesMissing) {
        snprintf(buf, sizeof buf, "%d game address(es) not found by byte pattern on this build (first: v2.02 RVA %X)%s", nMiss, (unsigned)miss, MissTail());
        return false;
    }
    for (size_t i = 0; i < n; ++i)
        if (!FieldSame(base, fields[i])) {
            snprintf(buf, sizeof buf, "this game version keeps a field elsewhere (v2.02 RVA %X, expected +%X)", (unsigned)fields[i].rva, (unsigned)fields[i].want);
            return false;
        }
    snprintf(buf, sizeof buf, "ok");
    return true;
}
}  // namespace gamerva
