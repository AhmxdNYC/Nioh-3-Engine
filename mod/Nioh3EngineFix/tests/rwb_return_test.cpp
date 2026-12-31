// rwb_return_test.cpp - RWb is written while a game thread is inside the function the patched code calls. The thread must come
// back to the right place. The real installer (loading/loadonly.cpp) on a made-up image with the real bytes at their v2.02 places;
// "old" writes the 22-byte rewrite used until 2.0.28 instead and has to crash, so the test is known to see the fault. No game.
#include "../../loading/loadonly.cpp"

#include <process.h>

#include <cstdarg>
#include <cstdio>

namespace {

constexpr size_t kImage = 0x1B00000;
uint8_t* g_img;
volatile LONG g_inCall, g_go, g_wakes, g_sleeps, g_bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

void Log(const char* f, ...) {
    va_list a;
    va_start(a, f);
    vprintf(f, a);
    va_end(a);
    printf("\n");
}
void Wake() {  // the game's JobWakeOneInPool: the thread is in here while the patch is written
    InterlockedIncrement(&g_wakes);
    InterlockedExchange(&g_inCall, 1);
    while (!g_go) Sleep(0);
}
void GameSleep(DWORD) { InterlockedIncrement(&g_sleeps); }
void (*g_sleepSlot)(DWORD) = &GameSleep;

// int Run(site, rbp, ebx): one pass over the site, returns ebx
using RunFn = int (*)(void* site, void* rbp, int ebx);
RunFn g_run;

void Build() {
    g_img = (uint8_t*)VirtualAlloc(nullptr, kImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    auto* dos = (IMAGE_DOS_HEADER*)g_img;
    dos->e_lfanew = 0x80;
    ((IMAGE_NT_HEADERS64*)(g_img + 0x80))->OptionalHeader.SizeOfImage = (DWORD)kImage;
    uint8_t* s = g_img + loadonly::kRwbSite;
    memcpy(s, loadonly::kRwbOrig, 22);
    s[22] = 0xFF, s[23] = 0x15;  // call [Sleep]
    uint8_t* slot = g_img + 0x2000;
    memcpy(slot, &g_sleepSlot, 8);
    int32_t r = (int32_t)(slot - (s + 28));
    memcpy(s + 24, &r, 4);
    s[28] = 0xC3;  // where the code goes on: ret
    uint8_t* w = g_img + loadonly::kWakeFn;
    const uint8_t jmp[] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(w, jmp, 6);
    void (*fn)() = &Wake;
    memcpy(w + 6, &fn, 8);
    // push rbx; push rbp; sub rsp,20h; mov rbp,rdx; mov ebx,r8d; call rcx; mov eax,ebx; add rsp,20h; pop rbp; pop rbx; ret
    const uint8_t run[] = {0x53, 0x55, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xEA, 0x41, 0x8B, 0xD8, 0xFF, 0xD1,
                           0x8B, 0xC3, 0x48, 0x83, 0xC4, 0x20, 0x5D, 0x5B, 0xC3};
    memcpy(g_img + 0x3000, run, sizeof run);
    g_run = (RunFn)(void*)(g_img + 0x3000);
}
int Pass(int ebx) {
    static uint8_t frame[0x800];
    return g_run(g_img + loadonly::kRwbSite, frame, ebx);
}
unsigned __stdcall Spinner(void*) { return (unsigned)Pass(0); }

bool WriteOld() {  // patches.json "new" of RWb until 2.0.28, written the same way (threads stopped, none inside the 22 bytes)
    uint8_t* s = g_img + loadonly::kRwbSite;
    uint8_t nb[22] = {0xFF, 0xC3, 0x84, 0xDB, 0x75, 0x16, 0x8B, 0x95, 0xA8, 0x03, 0x00, 0x00, 0x48, 0x8B, 0xCD, 0xE8, 0, 0, 0, 0, 0x33, 0xC9};
    const int32_t r = (int32_t)(g_img + loadonly::kWakeFn - (s + 20));
    memcpy(nb + 16, &r, 4);
    return codepatch::FrozenWriteBytes(s, nb, 22);
}

}  // namespace

int main(int argc, char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const bool old = argc > 1 && !strcmp(argv[1], "old");
    Build();
    HANDLE t = (HANDLE)_beginthreadex(nullptr, 0, &Spinner, nullptr, 0, nullptr);
    while (!g_inCall) Sleep(0);
    CHECK(old ? WriteOld() : loadonly::InstallRwb((uintptr_t)g_img, true, &Log));
    g_go = 1;
    WaitForSingleObject(t, INFINITE);  // "old" does not get past this line
    DWORD ebx = 0;
    GetExitCodeThread(t, &ebx);
    CHECK(ebx == 1 && g_wakes == 1 && g_sleeps == 0);  // the pass it was in ends as the game wrote it
    if (old) return printf("the old rewrite did NOT crash\n"), 0;

    // the bytes behind the first instruction are untouched
    CHECK(!memcmp(g_img + loadonly::kRwbSite + 6, loadonly::kRwbOrig + 6, 16));
    // on: a wake and Sleep(0) only when the low byte of the counter wraps, the same counter as the game's own code
    for (int i = 0; i < 512; ++i) {
        const LONG w = g_wakes, s = g_sleeps;
        const bool wraps = ((i + 1) & 0xFF) == 0;
        CHECK(Pass(i) == i + 1 && g_wakes - w == (wraps ? 1 : 0) && g_sleeps - s == (wraps ? 1 : 0));
    }
    *loadonly::g_words[2] = 0;  // off (LoadOnlyCpuFixes, outside a loading screen): the game's order, one wake per pass
    for (int i = 0; i < 512; ++i) {
        const LONG w = g_wakes, s = g_sleeps;
        CHECK(Pass(i) == i + 1 && g_wakes - w == 1 && g_sleeps - s == (((i + 1) & 0xFF) == 0 ? 1 : 0));
    }
    const intptr_t rc = _spawnl(_P_WAIT, argv[0], argv[0], "old", nullptr);
    printf("the old 22-byte rewrite: exit code %08X\n", (unsigned)rc);
    CHECK((unsigned)rc >= 0xC0000000u);  // an exception code: it crashed
    printf(g_bad ? "FAILED\n" : "rwb_return_test: ALL PASSED\n");
    return g_bad != 0;
}
