// asyncslots::Start behaviour driver (M6 P5c, cx-pc #160354). Build once per asyncslots.cpp and diff the outputs:
// cl /O2 /MT /EHsc /std:c++17 /DUNICODE /D_UNICODE "/DAS_SRC=\"<tree>/mod/Nioh3EngineFix/src/asyncslots.cpp\"" asyncslots_start_diff.cpp /link user32.lib
// includes one asyncslots.cpp (AS_SRC), fake v2.02 image, random boot cfg / corrupted bytes.
#include AS_SRC
#include <cstdarg>
#include <random>
extern "C" {
volatile uint32_t as_enable, as_and_on, as_and_off;
uint64_t as_resume;
volatile uint32_t as_calls[8];
volatile int g_caveHit;
void caveAs0() { g_caveHit = 0; }
void caveAs1() { g_caveHit = 1; }
void caveAs2() { g_caveHit = 2; }
void caveAs3() { g_caveHit = 3; }
void caveAs4() { g_caveHit = 4; }
void caveAs5() { g_caveHit = 5; }
}
static void Log(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    printf("  log| %s\n", b);
}
int main() {
    using namespace asyncslots;
    const size_t kImg = 0x45D0000;
    std::mt19937 rng(160354);
    void (*const caves[6])() = {&caveAs0, &caveAs1, &caveAs2, &caveAs3, &caveAs4, &caveAs5};
    for (int it = 0; it < 3000; ++it) {
        uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, kImg, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        memset(img, 0xCC, 0x10000);
        auto* dos = (IMAGE_DOS_HEADER*)img;
        dos->e_lfanew = 0x80;
        auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80);
        nt->OptionalHeader.SizeOfImage = (DWORD)kImg;
        memcpy(img + kGetCtx, kGetCtxBytes, sizeof kGetCtxBytes);
        if (rng() % 20 == 0) img[kGetCtx + rng() % sizeof kGetCtxBytes] ^= 0x40;
        const bool gateBad = rng() % 6 == 0;
        for (const Gate& g : kSlot0Gates) memcpy(img + g.rva, g.b, g.len);
        if (gateBad) { const Gate& g = kSlot0Gates[rng() % 5]; img[g.rva + rng() % g.len] ^= 1; }
        for (const Site& s : kSites) {
            uint8_t* p = img + s.rva;
            p[0] = 0xE8;
            int32_t r = (int32_t)((intptr_t)(img + kGetCtx) - (intptr_t)(p + 5));
            if (rng() % 15 == 0) r += 1 + (int)(rng() % 3);
            if (rng() % 30 == 0) p[0] = 0xE9;
            memcpy(p + 1, &r, 4);
        }
        BootCfg bc;
        bc.mode = (int)(rng() % 3);
        bc.added = rng() & 0x1FFF;
        if (rng() % 3 == 0) bc.added &= kSwitchable;
        bc.sync = rng() % 2 ? (rng() & kSyncAllowed) : 0;
        bc.vendor = rng() % 2 ? 0x10DE : 0x1002;
        StartInfo si;
        const unsigned v = rng() % 50;
        si.log = v == 0 ? nullptr : &Log;
        si.base = v == 1 ? 0 : (uintptr_t)img;
        si.boot = v == 2 ? nullptr : &bc;
        si.knownBuild = true;
        // reset the module state between cases (same TU: the anonymous namespace is visible here)
        g_log = nullptr; g_page = nullptr; g_installed = false; g_siteMask = 0; g_boot = BootCfg{};
        as_enable = 0x55; as_and_on = 0x66; as_and_off = 0x77; as_resume = 0;
        printf("case %d mode %d added %X sync %X v %u\n", it, bc.mode, bc.added, bc.sync, v);
        Start(si);
        printf(" installed %d mask %X switch %d enable %X on %X off %X resume %llX page %d\n", (int)g_installed, g_siteMask,
               Switch() != nullptr, as_enable, as_and_on, as_and_off,
               as_resume ? (unsigned long long)(as_resume - (uintptr_t)img) : 0ull, g_page != nullptr);
        for (int k = 0; k < kNumSites; ++k) {
            const uint8_t* p = img + kSites[k].rva;
            int32_t r;
            memcpy(&r, p + 1, 4);
            const uint8_t* to = p + 5 + r;
            if (g_page && to >= g_page && to < g_page + 4096) printf("  site %d: %02X page+%llX\n", k, p[0], (unsigned long long)(to - g_page));
            else printf("  site %d: %02X %s%llX\n", k, p[0], to >= img ? "img+" : "?", (unsigned long long)(to - img));
        }
        if (g_page)
            for (int k = 0; k < kNumSites; ++k) {
                uint64_t t;
                memcpy(&t, g_page + 0x10 * k + 6, 8);
                int ci = -1;
                for (int c = 0; c < 6; ++c) if ((uint64_t)(uintptr_t)caves[c] == t) ci = c;
                printf("  tramp %d: %02X %02X %02X %02X %02X %02X cave %d\n", k, g_page[0x10 * k], g_page[0x10 * k + 1],
                       g_page[0x10 * k + 2], g_page[0x10 * k + 3], g_page[0x10 * k + 4], g_page[0x10 * k + 5], ci);
            }
        char st[512];
        StatusLine(st, sizeof st, si.base);
        printf("  status| %s\n", st);
        VirtualFree(img, 0, MEM_RELEASE);
    }
    return 0;
}
