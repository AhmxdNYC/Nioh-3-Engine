// knownsite.h - #203880: known-build fast path of Resolve() (dllmain.cpp). On the known build a site is taken
// straight from its RVA only when BOTH hold at that address:
//   1) every non-wild pattern byte matches, and
//   2) the bytes we are about to patch equal the exact original bytes (patches.json "orig").
// (2) matters because 154 of 354 sites have wildcards inside their patched span (rel32 calls/jmps): another mod's
// hook there passes (1) alone. Any miss returns false and the caller falls through to the full search, which logs
// "original bytes differ ... (skipped)" and turns the site off. Header-only so tests/knownsite_test.cpp can run it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace knownsite {

// start = image address where the pattern begins (site RVA - offset); bytes/wild = parsed pattern (plen bytes);
// offset/len = where the patched span sits inside the pattern; orig = its exact original bytes (len).
inline bool Matches(const uint8_t* start, const uint8_t* bytes, const uint8_t* wild, size_t plen, size_t offset,
                    size_t len, const uint8_t* orig) {
    if (!start || !bytes || !wild || !orig || offset > plen || len > plen - offset) return false;
    for (size_t k = 0; k < plen; ++k)
        if (!wild[k] && start[k] != bytes[k]) return false;
    return std::memcmp(start + offset, orig, len) == 0;
}

}  // namespace knownsite
