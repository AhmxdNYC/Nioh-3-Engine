// aistepreal_sites_test.cpp - every AiStepReal / AiClock120 code write lands on the DLC2 builds (no game).
//
// GH #333 report 2.0.15 (3.00.01): "AISTEPREAL: site +273317 write failed" and "approach-rate site +273EBE not patched".
// On 3.00.01 and 3.00.02 the IntB cvttss2si (v2.02 +273317) sits at +5F362F, offset 15 of its 16-byte line: neither the
// 5-byte call nor the 2-byte `jmp $` park fits one compare-exchange, so Patch (PatchAtomic || PatchSpin) refused it, the
// IntB truncation stayed stock and RateGate (all 3 sites) kept the GH #219 approach-rate divide stock too. PatchOrFreeze
// adds the suspended-threads write. Each site's bytes are written here at its real offset in a 16-byte line.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "../../shared/codepatch.h"

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

struct Site {
    const char* name;
    uint32_t v202, dlc2;  // v2.02 RVA (log name) and the DLC2 3.00.01 / 3.00.02 RVA of the written bytes
    std::vector<uint8_t> pat;  // the checked bytes; the write starts at pat + skip
    unsigned skip, len;
};

static const Site kSites[] = {
    {"IntA", 0x27CCB7, 0x20764E, {0xF3, 0x45, 0x0F, 0x2C, 0xE4, 0xC7, 0x87, 0x84, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00}, 0, 5},
    {"IntB", 0x273317, 0x5F362F, {0xF3, 0x44, 0x0F, 0x2C, 0xFE, 0x44, 0x0F, 0x29, 0xA8}, 0, 5},
    {"IntC", 0x2757C2, 0x5F5AD2, {0xF3, 0x0F, 0x2C, 0xF1, 0x85, 0xC0, 0x7F, 0x18}, 0, 6},
    {"Rate", 0x273EBE, 0x5F41E5,
     {0x45, 0x85, 0xFF, 0x7E, 0x08, 0x8B, 0xC1, 0x99, 0x41, 0xF7, 0xFF, 0x8B, 0xC8, 0x3B, 0x8F, 0x94, 0x01, 0x00, 0x00}, 5, 8},
};

// The dumps (file offset = RVA), when present: each pattern once, at the RVA above (`moved` = where 3.01.01 has them).
static void CheckDump(const char* path, const uint32_t* moved = nullptr) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") != 0 || !f) {
        printf("aistepreal_sites_test: %s not found - dump check skipped\n", path);
        return;
    }
    std::vector<uint8_t> img;
    uint8_t buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) img.insert(img.end(), buf, buf + n);
    fclose(f);
    for (const Site& s : kSites) {
        int hits = 0;
        size_t at = 0;
        for (size_t i = 0; i + s.pat.size() <= img.size(); ++i)
            if (img[i] == s.pat[0] && memcmp(&img[i], s.pat.data(), s.pat.size()) == 0) {
                ++hits;
                at = i;
            }
        const uint32_t want = moved ? moved[&s - kSites] : s.dlc2;
        CHECK(hits == 1 && at == want, "%s in %s: %d hits, at %zX (want %X)", s.name, path, hits, at, want);
    }
}

int main() {
    CheckDump("D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe");
    CheckDump("D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe");
    static const uint32_t k30101[] = {0x20763E, 0x5F447F, 0x5F6922, 0x5F5035};
    CheckDump("D:/nioh3-re/exe-dlc3-30101/Nioh3.dump.exe", k30101);

    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    CHECK(page != nullptr, "VirtualAlloc");
    if (!page) return 1;
    for (int k = 0; k < (int)(sizeof kSites / sizeof kSites[0]); ++k) {
        const Site& s = kSites[k];
        const uint32_t w = s.dlc2 + s.skip;            // first written byte
        uint8_t* base = page + 0x100 * (k + 1);        // 16-aligned
        uint8_t* p = base + (w & 15);                  // the same offset in its 16-byte line as in the game
        memcpy(base + (s.dlc2 & 15), s.pat.data(), s.pat.size());
        uint8_t nb[8] = {0xE8, 0x11, 0x22, 0x33, 0x44, 0x90, 0x0F, 0x1F};
        // Patch alone: refused exactly where the 2-byte park straddles every window (IntB), else written
        const bool parkStraddles = (w & 7) == 7 && (w & 15) == 15;
        uint8_t save[8];
        memcpy(save, p, s.len);
        const bool plain = codepatch::Patch(p, nb, s.len);
        CHECK(plain == !parkStraddles, "%s (+%X, DLC2 +%X, line offset %u): Patch %d", s.name, s.v202, w, w & 15, plain);
        if (plain) memcpy(p, save, s.len);
        CHECK(memcmp(p, save, s.len) == 0, "%s: bytes changed by a refused Patch", s.name);
        // PatchOrFreeze: written everywhere, the bytes after it untouched
        const uint8_t after = p[s.len];
        CHECK(codepatch::PatchOrFreeze(p, nb, s.len), "%s: PatchOrFreeze refused", s.name);
        CHECK(memcmp(p, nb, s.len) == 0, "%s: PatchOrFreeze bytes", s.name);
        CHECK(p[s.len] == after, "%s: byte after the write changed", s.name);
        printf("aistepreal_sites_test: %s DLC2 +%X line offset %2u len %u: Patch %s, PatchOrFreeze ok\n", s.name, w, w & 15,
               s.len, plain ? "ok" : "refused (straddles)");
    }
    // IntB is the one: offset 15, so only the frozen write gets it in
    CHECK((0x5F362Fu & 15) == 15, "IntB line offset");
    VirtualFree(page, 0, MEM_RELEASE);
    printf(g_fail ? "aistepreal_sites_test: %d FAILED\n" : "aistepreal_sites_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
