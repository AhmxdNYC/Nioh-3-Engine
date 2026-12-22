// Patch-site primitives shared by the boot patcher (rewrite M3 step 2, docs/dev/rewrite-m3.md D-F3 / I-F1):
// PE section walk, AOB pattern scan, near-page allocation, rel32 encoding and the deps hash.
// No game state and no logging here: callers pass the image base and log the outcome themselves.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "patches_gen.h"

namespace patcher {

IMAGE_NT_HEADERS64* Nt(uint8_t* base);

struct Range {
    uint8_t* p;
    size_t n;
};

// committed, readable sub-ranges of every executable section of the image at base
// (same scope as tests/test_patterns.py)
std::vector<Range> ExecRanges(uint8_t* base);

struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> wild;
    size_t anchorOff = 0, anchorLen = 0;  // longest run of fixed bytes (the search anchor)
};

// "48 8B ?? 05" -> bytes + wildcard mask; false on a bad hex pair or an all-wildcard pattern
bool ParsePattern(const char* s, Pattern& p);

// number of matches (stops at 2); *first = first match start. A pattern without an anchor (ParsePattern failed) matches
// nothing.
int FindPattern(const Pattern& p, const std::vector<Range>& ranges, uint8_t** first);

// RWX page of `size` bytes reachable by rel32 from every byte of [lo, hi). Searches DOWNWARD from lo first, then
// upward from hi. (readprobe / loadstats keep their own upward-first allocators; the order decides where the page
// lands and so the rel32 bytes written, which are proof surface.)
uint8_t* AllocNearDownFirst(uintptr_t lo, uintptr_t hi, size_t size);

// rel32 from `next` (the address after the instruction) to target; false when out of range
bool Rel32(const uint8_t* next, const void* target, int32_t* out);

uint32_t Fnv1a(const uint8_t* p, size_t n);

using LogFn = void (*)(const char* fmt, ...);

// one patches.json site, resolved in the running image
struct Item {
    const gen::Site* s = nullptr;
    uint8_t* addr = nullptr;
    bool found = false;
    std::vector<uint8_t> seen;  // the site's bytes when it was found; checked again right before the write
    std::vector<uint8_t> repl;
    // #292: the original callee (E8/E9 sites with "callee") / pointer target (VPtr) on THIS build; 0 = not known here.
    // Known build: base + expectRva. Other build: the group's dep at expectRva or the site's calleePattern (E8/E9), the
    // function found by pattern (VPtr). Callers compare the live callee with this, never with base + expectRva.
    uintptr_t expect = 0;
};

// Finds site s in the image at base (unique pattern; on the known build also the expected RVA and exact original bytes;
// VPtr slots: known build only, verified by value). Logs why a site is skipped.
bool Resolve(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, bool known, Item& it, LogFn log);

// #292: KERNEL32.dll!Sleep-style import slot of the image at base, found by name in its import directory (nullptr = not
// imported). Identifies a call [rip+x] by WHICH import it reads, not by the pointer it currently holds (an ASI loader or
// another mod may have re-pointed the slot).
void* const* ImportSlot(uint8_t* base, const char* dll, const char* fn);

// #292: precheck: DepsOk for every group the caller wants, run once before the mod writes its first byte, so a dep pattern
// that spans another group's site (WL 385800 vs R1 385802) is matched on the original code. Results are cached; DepsOk
// then answers from the cache for those groups.
void PrecheckDeps(uint8_t* base, bool known, bool (*wanted)(const char* group, void* ctx), void* ctx, LogFn log);

// original code a group's caves reproduce or rely on (patches.json "deps"): known build = fixed RVA + exact bytes / hash
// (unchanged); other builds (#330) = the dep's unique pattern (or its anchor + exact bytes for a data dep)
bool DepsOk(uint8_t* base, const char* group, bool known, LogFn log);

// The decrypt-wait sentinels: sites W1, P1, L1, P3g spread over .text (in site-table order; a missing id leaves its slot
// null). pat = the first one's pattern for the unknown-build scan; patOk false when there is no first sentinel or its
// pattern does not parse (logged once; the unknown-build wait can then only time out).
struct Sentinels {
    const gen::Site* site[4] = {};
    Pattern pat;
    bool patOk = false;
};
Sentinels DecryptSentinels(const gen::Site* sites, int n, LogFn log);

}  // namespace patcher
