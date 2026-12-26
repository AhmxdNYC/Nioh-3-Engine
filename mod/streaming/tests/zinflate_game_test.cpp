// zinflate_game_test.cpp - [Patches] Inflate against the game's own unpacker (zlib 1.1.4), run from a local dump. Not a game test.
//   zinflate_game_test.exe FIXTURE DUMP imageBase wrapA wrapC sumC      (hex; built and run by run_zinflate_test.py)
// Every chunk of the fixture goes through the game's ZlibInflateChunk16K and ZlibInflateChunk16K_C and through the replacement's decoder.
// Checks: valid chunks: same result, length and bytes, nothing written behind them. Damaged chunks: whenever the replacement answers
// itself, the game gives the same bytes, or refuses a chunk whose content the replacement got right (the known leniency). Then the
// time per chunk of both.
#define _CRT_SECURE_NO_WARNINGS
#include "../zinflate.cpp"

#include <cstdlib>
#include <vector>

namespace {
struct Rec { uint32_t kind; std::vector<uint8_t> raw, comp; };
int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { if (g_fail++ < 10) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)

std::vector<uint8_t> ReadAll(const char* p) {
    std::vector<uint8_t> v;
    FILE* f = fopen(p, "rb");
    if (!f) return v;
    fseek(f, 0, SEEK_END);
    v.resize((size_t)ftell(f));
    rewind(f);
    if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    fclose(f);
    return v;
}
double UsPerChunk(const std::vector<Rec>& recs, zinfl::InflFn fn) {
    static uint8_t out[0x4100];
    double best = 1e18;
    size_t n = 0;
    for (int k = 0; k < 7; ++k) {
        n = 0;
        const uint64_t a = zinfl::Qpc();
        for (const Rec& r : recs)
            if (r.kind == 0 && r.raw.size() == 0x4000) {
                uint64_t len = 0;
                fn(out, 0x4000, &len, r.comp.data(), (uint32_t)r.comp.size());
                ++n;
            }
        const double t = (double)(zinfl::Qpc() - a);
        if (t < best) best = t;
    }
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return best * 1e6 / (double)f.QuadPart / (double)n;
}
uint64_t Ours(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize) {
    return (uint64_t)zinfl::Decode(dst, cap, outLen, src, csize);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 7) return 2;
    const std::vector<uint8_t> fx = ReadAll(argv[1]), dump = ReadAll(argv[2]);
    if (fx.empty() || dump.empty()) return 2;
    std::vector<Rec> recs;
    for (size_t at = 0; at + 12 <= fx.size();) {
        uint32_t h[3];
        memcpy(h, &fx[at], 12);
        at += 12;
        Rec r{h[0], {fx.begin() + at, fx.begin() + at + h[1]}, {fx.begin() + at + h[1], fx.begin() + at + h[1] + h[2]}};
        at += (size_t)h[1] + h[2];
        recs.push_back(std::move(r));
    }
    // at the address it was dumped from, so the pointers inside it are right
    uint8_t* img = (uint8_t*)VirtualAlloc((void*)(uintptr_t)strtoull(argv[3], nullptr, 16), dump.size(), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!img) { printf("GAME TEST SKIPPED: the dump's address is taken\n"); return 3; }
    memcpy(img, dump.data(), dump.size());
    const auto gameA = (zinfl::InflFn)(img + strtoul(argv[4], nullptr, 16)), gameC = (zinfl::InflFn)(img + strtoul(argv[5], nullptr, 16));
    const auto sum = (uint64_t(*)(const void*, uint32_t))(img + strtoul(argv[6], nullptr, 16));

    size_t same = 0, bothRefuse = 0, oursRefuse = 0, lenient = 0, gameOk = 0;
    std::vector<uint8_t> a(0x4100), b(0x4100), c(0x4100), withSum;
    for (const Rec& r : recs)
        for (uint32_t cap : {0x4000u, (uint32_t)r.raw.size(), r.raw.empty() ? 0u : (uint32_t)r.raw.size() - 1}) {
            a.assign(a.size(), 0xA5);
            b = c = a;
            uint64_t la = 77, lb = 77, lc = 77;
            const bool ra = gameA(a.data(), cap, &la, r.comp.data(), (uint32_t)r.comp.size()) & 0xFF, rb = Ours(b.data(), cap, &lb, r.comp.data(), (uint32_t)r.comp.size()) != 0;
            withSum.assign(8, 0);
            withSum.insert(withSum.end(), r.comp.begin(), r.comp.end());
            const uint64_t s = sum(withSum.data() + 8, (uint32_t)r.comp.size());
            memcpy(withSum.data(), &s, 8);
            const bool rc = gameC(c.data(), cap, &lc, withSum.data(), (uint32_t)withSum.size()) & 0xFF;
            CHECK(ra == rc && la == lc && a == c, "the game's two wrappers differ");
            gameOk += ra;
            if (r.kind == 0) {
                CHECK(ra == (cap >= r.raw.size()), "valid chunk: the game says %d at cap %u of %zu", ra, cap, r.raw.size());
                CHECK(ra == rb, "valid chunk: game %d, replacement %d (cap %u of %zu)", ra, rb, cap, r.raw.size());
            }
            if (rb && ra) {
                CHECK(la == lb && a == b, "different bytes");
                ++same;
            } else if (rb) {
                CHECK(lb == r.raw.size() && !memcmp(b.data(), r.raw.data(), r.raw.size()), "the game refuses, the replacement gives wrong bytes");
                ++lenient;
            } else {
                CHECK(lb == 77 && b == std::vector<uint8_t>(b.size(), 0xA5), "refused but written");  // then the game's own runs
                ++(ra ? oursRefuse : bothRefuse);
            }
        }
    printf("%zu chunks: %zu same bytes, %zu refused by both, %zu left to the game, %zu only accepted by the replacement (right bytes)\n", recs.size(), same, bothRefuse,
           oursRefuse, lenient);
    CHECK(gameOk > 1000 && same > 1000, "the game's unpacker did not run");
    const double g = UsPerChunk(recs, gameA), o = UsPerChunk(recs, Ours);
    printf("time per 16 KiB chunk (all test data): game %.1f us, replacement %.1f us, x%.2f\n", g, o, g / o);
    printf(g_fail ? "GAME TEST FAILED: %d\n" : "GAME TEST: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
