// BuildThunk base vs split (M6 P5c, cx-pc #160354): same thunk bytes for random entry bytes / n / counter / firstN / mask / hook.
// cl /O2 /EHsc /std:c++17 "/DBASE_HDR=\"<base>/src/fnprobe_core.h\"" "/DNEW_HDR=\"<new>/src/fnprobe_core.h\"" fnprobe_thunk_diff.cpp
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <random>
namespace basev {
#include BASE_HDR
}
namespace newv {
#include NEW_HDR
}
int main() {
    std::mt19937_64 rng(160354);
    int bad = 0, cases = 0;
    size_t maxSz = 0;
    uint64_t h = 1469598103934665603ull;
    static uint8_t page[1 << 16];
    for (int it = 0; it < 20000; ++it) {
        uint8_t* entry = page + 64 + (rng() % 60000);
        for (int i = 0; i < 16; ++i) entry[i] = (uint8_t)rng();
        const int n = 5 + (int)(rng() % 12);
        auto* counter = (volatile uint64_t*)(uintptr_t)(rng() & (it % 3 ? 0x7FFFFFFFFFF8ull : 0xFFFFFFFFull));
        const uint32_t firstN = it % 4 == 0 ? 0u : it % 4 == 1 ? 0x7FFFFFFFu : (uint32_t)rng();
        const uint32_t mask = it % 5 == 0 ? 0u : (uint32_t)rng();
        const void* hook = (const void*)(uintptr_t)rng();
        uint8_t a[512], b[512];
        memset(a, 0xCC, sizeof a);
        memset(b, 0xCC, sizeof b);
        const size_t sa = basev::fnprobe::BuildThunk(a, entry, n, counter, firstN, mask, hook);
        const size_t sb = newv::fnprobe::BuildThunk(b, entry, n, counter, firstN, mask, hook);
        ++cases;
        if (sa != sb || memcmp(a, b, sizeof a)) {
            if (bad < 3) { size_t i = 0; while (a[i] == b[i]) ++i; printf("it %d n %d sa %zu sb %zu first diff at %zu: %02x vs %02x\n", it, n, sa, sb, i, a[i], b[i]); }
            ++bad;
        }
        for (size_t i = 0; i < sa; ++i) h = (h ^ a[i]) * 1099511628211ull;
        if (sa > maxSz) maxSz = sa;
    }
    printf("cases %d mismatches %d thunk-hash %016llx\n", cases, bad, (unsigned long long)h);
    return bad != 0;
}
