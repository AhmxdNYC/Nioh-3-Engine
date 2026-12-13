// pfcave_test (#188697): caveSPF / caveCP look-ahead must never fault on a freed (unmapped) look-ahead object.
// SPF: the 12-12 6:50 pm crash = `mov rsi,[rsi+0B0h]` on the object 2 entries ahead. CP: guarded by PfCaveVeh.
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
#ifndef SPF_ONLY
void cp_guard_beg();
void cp_guard_end();
#endif
}
#ifndef SPF_ONLY
// same logic as dllmain.cpp PfCaveVeh
static volatile LONG g_hits = 0;
static LONG CALLBACK Veh(EXCEPTION_POINTERS* ep) {
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 0)
        return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    if (c->Rip < (DWORD64)(uintptr_t)&cp_guard_beg || c->Rip >= (DWORD64)(uintptr_t)&cp_guard_end) return EXCEPTION_CONTINUE_SEARCH;
    c->Rip = (DWORD64)(uintptr_t)&cp_guard_end;
    InterlockedIncrement(&g_hits);
    return EXCEPTION_CONTINUE_EXECUTION;
}
#endif
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); ++fails; } else printf("ok   %s\n", m); } while (0)
static uint8_t* Freed() {  // a page that was mapped and is now released (a freed object)
    uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    VirtualFree(p, 0, MEM_RELEASE);
    return p;
}
int main() {
    uint8_t* dead = Freed();
    static uint64_t world = 0x1234567;
    spf_gworld = (uint64_t)&world;
    // SPF: 6 map entries (16 B: key, obj), the object 2 ahead (+20h) and 4 ahead (+40h) are freed
    alignas(16) static uint64_t map[12] = {};
    alignas(64) static uint8_t live[0x200] = {};
    for (int k = 0; k < 6; ++k) map[k * 2 + 1] = (uint64_t)live;
    map[2 * 2 + 1] = (uint64_t)(dead - 0x30);  // obj+0xB0 = dead+0x80: in the freed page (the 6:50 pm crash)
    map[4 * 2 + 1] = (uint64_t)dead;
    spf_enable = 1;
    uint64_t r = RunSPF(&map[0], &map[12]);
    CHECK(r == world, "SPF on: freed objects 2 and 4 entries ahead -> no fault, rax = g_CollisionWorld");
    spf_enable = 0;
    r = RunSPF(&map[0], &map[12]);
    CHECK(r == world, "SPF off: stock path");
#ifndef SPF_ONLY
    // CP: mgr+150h/158h = entry list [begin, end) of pointers; look-ahead i+5 / i+10 / i+15
    AddVectoredExceptionHandler(1, &Veh);
    alignas(16) static uint8_t mgr[0x200] = {};
    alignas(16) static uint64_t list[40] = {};
    alignas(64) static uint8_t obj[0x100] = {};
    *(uint64_t*)(mgr + 0x150) = (uint64_t)list;
    *(uint64_t*)(mgr + 0x158) = (uint64_t)(list + 40);
    for (int k = 0; k < 40; ++k) list[k] = (uint64_t)obj;
    obj[0xA5] = 1;
    *(uint64_t*)(obj + 0x88) = (uint64_t)dead;  // dependent loads hit the freed page
    *(uint64_t*)(obj + 0xC8) = (uint64_t)dead;
    *(uint64_t*)(obj + 0x90) = (uint64_t)dead;
    cp_enable = 1;
    r = RunCP(mgr, 0);
    CHECK(r == (uint64_t)list, "CP on: freed look-ahead data -> resumed at cpDone, rcx = [r10+150h]");
    CHECK(g_hits >= 1, "CP guard caught the read");
    list[5] = (uint64_t)dead;  // the look-ahead object itself freed
    LONG h0 = g_hits;
    r = RunCP(mgr, 0);
    CHECK(r == (uint64_t)list && g_hits > h0, "CP on: freed look-ahead object -> no crash");
    cp_enable = 0;
    r = RunCP(mgr, 0);
    CHECK(r == (uint64_t)list, "CP off: stock path");
#endif
    printf(fails ? "pfcave_test: %d FAILED\n" : "pfcave_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
