// pfcave_test (#188697): caveSPF / caveCP are prefetch-only on look-ahead objects. A look-ahead object that is freed
// (unmapped) or sits on a PAGE_GUARD page must cause no fault, and the guard page must stay armed (no exception handler
// is installed here: any load through a look-ahead object crashes this test). 12-12 6:50 pm crash = the shipped SPF.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
extern "C" {
extern uint32_t cp_enable, spf_enable;
extern uint64_t cp_resume, spf_resume, spf_gworld;
void L1Wait() {} void W6Wait() {} void MWWait() {} void MWComplete() {} void WgWake() {} void WgSleep() {} void VstLevel() {}
void GfWait() {} void DsQpc() {} void RDWait() {} void RDComplete() {} void FwpRound() {} void HvPace() {}
void AWWait() {} void AWComplete() {} void SRJWait() {} void PdsBackoff() {}
uint64_t RunCP(void* mgr, uint64_t i);
uint64_t RunSPF(void* entry, void* end);
extern uint32_t pgr_enable, pgr_skip, pgr_pass, pgr_other;
int RunPGR(void* table, void* handler);
}
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); ++fails; } else printf("ok   %s\n", m); } while (0)
static uint8_t* Freed() {  // a page that was mapped and is now released (a freed object)
    uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    VirtualFree(p, 0, MEM_RELEASE);
    return p;
}
static uint8_t* Guarded() {
    return (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE | PAGE_GUARD);
}
static bool GuardArmed(const void* p) {
    MEMORY_BASIC_INFORMATION mbi{};
    return VirtualQuery(p, &mbi, sizeof mbi) && (mbi.Protect & PAGE_GUARD);
}
int main() {
    uint8_t* dead = Freed();
    uint8_t* guard = Guarded();
    static uint64_t world = 0x1234567;
    spf_gworld = (uint64_t)&world;
    // SPF: map entries (16 B: key, obj); look-ahead 2 (+20h) and 4 (+40h) entries
    alignas(16) static uint64_t map[12] = {};
    alignas(64) static uint8_t live[0x200] = {};
    for (int k = 0; k < 6; ++k) map[k * 2 + 1] = (uint64_t)live;
    map[2 * 2 + 1] = (uint64_t)(dead - 0x30);  // obj+0xB0 = dead+0x80: the 6:50 pm crash read
    map[4 * 2 + 1] = (uint64_t)dead;
    spf_enable = 1;
    CHECK(RunSPF(&map[0], &map[12]) == world, "SPF on: freed objects 2 and 4 ahead -> no fault");
    map[2 * 2 + 1] = (uint64_t)guard;
    map[4 * 2 + 1] = (uint64_t)guard;
    CHECK(RunSPF(&map[0], &map[12]) == world, "SPF on: PAGE_GUARD objects ahead -> no fault");
    CHECK(GuardArmed(guard), "SPF: guard page still armed");
    spf_enable = 0;
    CHECK(RunSPF(&map[0], &map[12]) == world, "SPF off: stock path");
    // CP: mgr+150h/158h = entry array [begin, end); look-ahead i+5 / i+10 / i+15
    alignas(16) static uint8_t mgr[0x200] = {};
    alignas(16) static uint64_t list[40] = {};
    alignas(64) static uint8_t obj[0x100] = {};
    *(uint64_t*)(mgr + 0x150) = (uint64_t)list;
    *(uint64_t*)(mgr + 0x158) = (uint64_t)(list + 40);
    for (int k = 0; k < 40; ++k) list[k] = (uint64_t)obj;
    obj[0xA5] = 1;  // fields the old cave chased (+88h/+90h/+C8h) point into a freed page
    *(uint64_t*)(obj + 0x88) = (uint64_t)dead;
    *(uint64_t*)(obj + 0x90) = (uint64_t)dead;
    *(uint64_t*)(obj + 0xC8) = (uint64_t)dead;
    cp_enable = 1;
    CHECK(RunCP(mgr, 0) == (uint64_t)list, "CP on: look-ahead fields point to a freed page -> no fault");
    list[5] = list[10] = list[15] = (uint64_t)dead;
    CHECK(RunCP(mgr, 0) == (uint64_t)list, "CP on: freed look-ahead objects -> no fault");
    list[5] = list[10] = list[15] = (uint64_t)guard;
    CHECK(RunCP(mgr, 0) == (uint64_t)list, "CP on: PAGE_GUARD look-ahead objects -> no fault");
    CHECK(GuardArmed(guard), "CP: guard page still armed");
    CHECK(RunCP(mgr, 30) == (uint64_t)list, "CP on: look-ahead past the array end -> nothing read");
    cp_enable = 0;
    CHECK(RunCP(mgr, 0) == (uint64_t)list, "CP off: stock path");
    // PGR: a closed menu handler ([+2Ch] == 0, [+1Fh] == 0) with the game's own "open" test leaves at once; every other one, and all of them
    // with the switch off, goes on with the game's compare of [+B2h] and its flags
    {
        static const uint8_t openGame[8] = {0x83, 0x79, 0x2C, 0x00, 0x0F, 0x95, 0xC0, 0xC3}, openOwn[8] = {0x83, 0x79, 0x30, 0x00, 0x0F, 0x95, 0xC0, 0xC3};
        static uint64_t vtGame[16] = {}, vtOwn[16] = {};
        vtGame[9] = (uint64_t)openGame;
        vtOwn[9] = (uint64_t)openOwn;
        alignas(16) static uint8_t h[0x100];
        int bad = 0, table = 0;
        uint32_t skips = 0, others = 0, passes = 0;
        for (int m = 0; m < 32; ++m) {
            memset(h, 0xCD, sizeof h);
            *(uint64_t*)h = (uint64_t)(m & 1 ? vtOwn : vtGame);
            *(uint32_t*)(h + 0x2C) = m & 2 ? 0x100u : 0u;  // the game compares all 32 bits
            h[0x1F] = m & 4 ? 1 : 0;
            h[0xB2] = m & 8 ? 1 : 0;
            pgr_enable = m & 16 ? 1 : 0;
            const bool skip = (m & 16) && !(m & 7);
            if (RunPGR(&table, h) != (skip ? 0 : m & 8 ? 2 : 1)) ++bad;
            skips += skip;
            passes += !skip;
            others += (m & 16) && (m & 7) == 1;
        }
        CHECK(!bad, "PGR: every kind of handler, on and off, takes the way the game's own order gives");
        CHECK(pgr_skip == skips && pgr_pass == passes && pgr_other == others && skips == 2 && others == 2, "PGR: counts");
    }
    printf(fails ? "pfcave_test: %d FAILED\n" : "pfcave_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
