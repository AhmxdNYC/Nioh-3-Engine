// pfcave_test (#188697): caveSPF / caveCP are prefetch-only on look-ahead objects. A look-ahead object that is freed
// (unmapped) or sits on a PAGE_GUARD page must cause no fault, and the guard page must stay armed (no exception handler
// is installed here: any load through a look-ahead object crashes this test). 12-12 6:50 pm crash = the shipped SPF.
#include <windows.h>
#include <cstdint>
#include <cstdio>
extern "C" {
extern uint32_t cp_enable, spf_enable;
extern uint64_t cp_resume, spf_resume, spf_gworld;
void L1Wait() {} void W6Wait() {} void MWWait() {} void MWComplete() {} void WgWake() {} void WgSleep() {}
void GfWait() {} void DsQpc() {} void RDWait() {} void RDComplete() {} void FwpRound() {} void HvPace() {}
void AWWait() {} void AWComplete() {} void SRJWait() {} void PdsBackoff() {}
uint64_t RunCP(void* mgr, uint64_t i);
uint64_t RunSPF(void* entry, void* end);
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
    printf(fails ? "pfcave_test: %d FAILED\n" : "pfcave_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
