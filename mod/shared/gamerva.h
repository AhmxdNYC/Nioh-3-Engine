// gamerva.h - every fixed game address the modules use goes through Grva(rva) (tools/check_fixed_rvas.py enforces it).
// rva is the v2.02 RVA. Known build (TimeDateStamp + SizeOfImage match): returns rva unchanged - zero cost, no behaviour
// change. Another build: the v2.02 RVA's byte pattern (rvas.json -> src/rvas_gen.h, made by tools/gen_rvas.py) is looked
// up instead and the RVA on THIS build is returned, 0 if the pattern is missing / not unique (callers then read nothing).
// Header-only state so the tests (which never call gamerva::Init) see the identity mapping.
#pragma once
#include <cstdint>
#include <cstdio>

namespace gamerva {
inline bool g_known = true;                             // set by gamerva::Init (dllmain) from the PE header
inline bool g_isDlc2 = false;                           // set by gamerva::Init from PE TimeDateStamp >= 0x6B1FC343
inline uint32_t (*g_resolve)(uint32_t rva) = nullptr;   // unknown-build lookup (gamerva_impl.h)
inline uint32_t g_playerSlot0Off = 0xCDu * 0x18u;       // 0x1338 on v2.02, 0x1360 on DLC2 (set in Init from PE TimeDateStamp)
inline bool IsDlc2() { return g_isDlc2; }
inline uint32_t Grva(uint32_t rva) { return g_known || !g_resolve ? rva : g_resolve(rva); }
// #194914: Grva() 0 = not found on this build (base + 0 is the PE header, never a game address). GrvaRel: a and b both found
// and the v2.02 distance apart - an address that depends on a byte-checked one is never trusted from a second, independent
// lookup that was not compared with it. Always true on v2.02.
inline bool GrvaRel(uint32_t a, uint32_t b) { return Grva(a) && Grva(b) && Grva(a) - Grva(b) == a - b; }
// #anybuild: number of the fixed addresses that source file `file` uses (rvas.json used_in, by file name) that are NOT found on
// this build; *first = the first missing v2.02 RVA. Set by Init (gamerva_impl.h); null in the tests and in mods without the
// per-file table (then 0: nothing known to be missing).
inline int (*g_sitesMissing)(const char* file, uint32_t* first) = nullptr;
// #anybuild: the gate of a feature written against the DLC2 game layout (field offsets of 3.00.01 / 3.00.02). Replaces the
// old "known build only" refusal: true on the known build and on ANY other exe with the DLC2 layout (TimeDateStamp at or
// after 3.00.01) when every fixed address the feature's source files use was found by byte pattern. The feature's own
// byte checks still run before it patches anything. files: null-terminated list of source file names.
inline bool SitesOk(bool knownBuild, const char* const* files, uint32_t* missing = nullptr, int* nMissing = nullptr) {
    uint32_t first = 0;
    int n = 0;
    for (const char* const* f = files; f && *f; ++f) {
        uint32_t r = 0;
        const int m = g_sitesMissing ? g_sitesMissing(*f, &r) : 0;
        if (m && !first) first = r;
        n += m;
    }
    if (missing) *missing = first;
    if (nMissing) *nMissing = n;
    return (knownBuild || IsDlc2()) && n == 0;
}
inline bool SitesOk(bool knownBuild, const char* file, uint32_t* missing = nullptr, int* nMissing = nullptr) {
    const char* const files[] = {file, nullptr};
    return SitesOk(knownBuild, files, missing, nMissing);
}
// Why an address may be missing although this build has it: set by a mod whose wait for the game's code ended early
// (code_ready.h Result::Why). null = the code was unpacked. MissWhy: the reason a feature gives, `usual` when there is no better one;
// MissTail: the same as an addition to a line (per-thread buffer, "" when there is nothing to add).
inline const char* g_missWhy = nullptr;
inline const char* MissWhy(const char* usual) { return g_missWhy ? g_missWhy : usual; }
inline const char* MissTail() {
    static thread_local char buf[96];
    if (!g_missWhy) return "";
    snprintf(buf, sizeof buf, " - %s", g_missWhy);
    return buf;
}
// One reason line for a SitesOk refusal (per-thread buffer): what the log and the report say.
inline const char* SitesWhy(bool knownBuild, uint32_t missing, int nMissing) {
    static thread_local char buf[240];
    if (!knownBuild && !IsDlc2()) return "game exe older than 3.00.01 (DLC2): this feature reads the DLC2 game layout";
    if (!nMissing) return "ok";
    snprintf(buf, sizeof buf, "%d game address(es) not found by byte pattern on this build (first: v2.02 RVA %X)%s", nMissing, (unsigned)missing, MissTail());
    return buf;
}
#ifdef _WIN32
// dllmain: Init right after reading the PE header; Verify once .text is decrypted (logs "game RVAs: ..." and, on an
// unknown build, resolves every entry so later lookups are a table read).
void Init(uintptr_t base, bool known, void (*log)(const char*, ...));
int Verify();  // number of entries NOT found at their expected place (known) / not resolved (unknown)
// #292: unknown build only - an entry whose bytes now carry one of this mod's OWN boot-time hooks (PTS writes inside the
// 1A82298 pattern before Verify runs) is resolved once from the hooked form `pattern` (the rvas.json pattern with the
// hook's bytes in place, wildcards only on its rel32). Unique match required; true when the entry is resolved afterwards.
bool ResolveAs(uint32_t rva, const char* pattern);
// #299: before Verify - `file` (rvas.json used_in name) belongs to a feature that is off this session. Entries only quiet
// files use are still resolved (Grva works if the feature is turned on later), but a miss is no Report / skipped.txt line
// and no "missing" count: an off feature never warns. QuietOnly: the test hook (true = every user of rva is quiet).
void QuietFile(const char* file);
bool QuietOnly(uint32_t rva);
#endif
}  // namespace gamerva
using gamerva::Grva;
using gamerva::GrvaRel;
