// padmaplock_harness.cpp - offline test of padmaplock.cpp (PadMapLock, GitHub #51 / #87 / #88). Not a game test.
// Fake image: PadMgrUpdate's two walk calls at their v2.02 RVAs (E8 rel32 to fake walk functions whose heads match the game's)
// and the two rebuild entries (game's first instruction, then a tail jump to a C++ model). The model: a rebuild empties both
// maps and refills key by key, first map then second map (a spin between = the game's insert time); a walk reads the first
// map's size, then the second's: second < first = the key a walk would at() is missing = the game's throw.
// 1. stock (not installed): the race must show missed keys (the model reproduces the bug)
// 2. Start() refuses on ini 0 / changed bytes, then installs
// 3. installed: same race, 0 missed keys; every walk / rebuild ran through the lock; rax passes through
// 4. a rebuild from inside a walk on the same thread (recursive lock) does not deadlock
// 5. a C++ exception thrown inside a rebuild unwinds through the wrapper and releases the lock
// 6. PADMAPLOCK log lines
//   py -I tests/run_padmaplock_harness.py
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "../../input/padmaplock.h"
#include "../../input/padmaplock_core.h"

namespace core = padmaplock_core;

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
            ++g_fail;                                  \
        }                                              \
    } while (0)

static std::vector<std::string> g_lines;
static CRITICAL_SECTION g_logLock;
static void Log(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    EnterCriticalSection(&g_logLock);
    g_lines.push_back(b);
    LeaveCriticalSection(&g_logLock);
    printf("  log: %s\n", b);
}
static bool Logged(const char* s) {
    EnterCriticalSection(&g_logLock);
    bool f = false;
    for (auto& l : g_lines)
        if (l.find(s) != std::string::npos) f = true;
    LeaveCriticalSection(&g_logLock);
    return f;
}

// ---- model ----
struct PadMaps {
    volatile long sizeFirst, sizeSecond;
};
static uint8_t g_root[0x600];
static PadMaps* Maps(uint32_t off) { return (PadMaps*)(g_root + off); }
static std::atomic<long> g_missed{0}, g_walks{0}, g_rebuildCalls{0};
static std::atomic<int> g_spin{300};
static std::atomic<bool> g_rebuildInWalk{false}, g_throwInRebuild{false};
static uint8_t* g_img = nullptr;

static uintptr_t __cdecl ModelRebuild(PadMaps* m) {
    ++g_rebuildCalls;
    if (g_throwInRebuild) throw std::out_of_range("model rebuild throw");
    InterlockedExchange(&m->sizeFirst, 0);
    InterlockedExchange(&m->sizeSecond, 0);
    for (long i = 0; i < 128; ++i) {
        InterlockedExchange(&m->sizeFirst, i + 1);  // inserted into the first map
        for (int s = g_spin; s > 0; --s) YieldProcessor();
        InterlockedExchange(&m->sizeSecond, i + 1);  // ... and only now into the second
    }
    return 0xABC0;
}
static uintptr_t __cdecl ModelWalk(PadMaps* m) {
    ++g_walks;
    const long first = InterlockedCompareExchange(&m->sizeFirst, 0, 0);    // walk the first map's nodes
    const long second = InterlockedCompareExchange(&m->sizeSecond, 0, 0);  // at() each key in the second
    if (second < first) ++g_missed;
    if (g_rebuildInWalk) {
        g_rebuildInWalk = false;
        ((uintptr_t(*)(void*))(g_img + core::kRebuild440))(g_root + 0x440);  // same thread, lock already held
    }
    return 0x77;
}

// ---- fake image ----
constexpr uint32_t kSize = 0x1400000;
static void Commit(uint8_t* base, uint32_t rva, size_t n) {
    const uint32_t lo = rva & ~0xFFFu;
    VirtualAlloc(base + lo, (rva + n + 0xFFF - lo) & ~(size_t)0xFFF, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
}
static size_t Put(uint8_t* p, std::initializer_list<uint8_t> b) {
    size_t n = 0;
    for (uint8_t x : b) p[n++] = x;
    return n;
}
static size_t MovRax(uint8_t* p, uintptr_t v) {
    p[0] = 0x48, p[1] = 0xB8;
    memcpy(p + 2, &v, 8);
    return 10;
}
static constexpr uint32_t kFakeUpdate = 0x436780;
static void CallRel(uint8_t* b, uint32_t site, uint32_t target) {
    b[site] = 0xE8;
    const int32_t r = (int32_t)target - (int32_t)(site + 5);
    memcpy(b + site + 1, &r, 4);
}
static uint8_t* MakeImage() {
    uint8_t* b = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE, PAGE_NOACCESS);
    if (!b) return nullptr;
    Commit(b, 0, 0x1000);
    auto* dos = (IMAGE_DOS_HEADER*)b;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(b + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->OptionalHeader.SizeOfImage = kSize;
    // walk 435454: sub rsp,28h ; mov rax,ModelWalk ; call rax ; add rsp,28h ; ret
    Commit(b, core::kWalk440, 32);
    uint8_t* p = b + core::kWalk440;
    p += Put(p, {0x48, 0x83, 0xEC, 0x28});
    p += MovRax(p, (uintptr_t)&ModelWalk);
    p += Put(p, {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0xC3});
    // walk 4385B8: push rbx ; sub rsp,20h ; mov rax,ModelWalk ; call rax ; add rsp,20h ; pop rbx ; ret
    Commit(b, core::kWalk4E0, 32);
    p = b + core::kWalk4E0;
    p += Put(p, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20});
    p += MovRax(p, (uintptr_t)&ModelWalk);
    p += Put(p, {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});
    // PadMgrUpdate piece 436780: push rbx ; sub rsp,20h ; mov rbx,rcx ; nop x3 ; lea rcx,[rbx+440h] ; call 435454 (436792) ;
    // lea rcx,[rbx+4E0h] ; call 4385B8 (43679E) ; add rsp,20h ; pop rbx ; ret
    Commit(b, kFakeUpdate, 64);
    p = b + kFakeUpdate;
    p += Put(p, {0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB, 0x90, 0x90, 0x90});
    p += Put(p, {0x48, 0x8D, 0x8B, 0x40, 0x04, 0x00, 0x00});
    if (p - b != core::kCallWalk440) return nullptr;
    CallRel(b, core::kCallWalk440, core::kWalk440), p += 5;
    p += Put(p, {0x48, 0x8D, 0x8B, 0xE0, 0x04, 0x00, 0x00});
    if (p - b != core::kCallWalk4E0) return nullptr;
    CallRel(b, core::kCallWalk4E0, core::kWalk4E0), p += 5;
    p += Put(p, {0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});
    // rebuild entries: mov [rsp+10h],rbx ; mov rax,ModelRebuild ; jmp rax (tail call, rcx = the binding object)
    for (uint32_t r : {core::kRebuild4E0, core::kRebuild440}) {
        Commit(b, r, 32);
        p = b + r;
        p += Put(p, {0x48, 0x89, 0x5C, 0x24, 0x10});
        p += MovRax(p, (uintptr_t)&ModelRebuild);
        p += Put(p, {0xFF, 0xE0});
    }
    // the model functions have no unwind data in the fake image: give the image's hand-written code none (leaf / tail jumps
    // only matter for the exception test, which never throws through these bytes except the rebuild tail jump = no frame)
    return b;
}

using Fn = uintptr_t (*)(void*);
static Fn Update() { return (Fn)(g_img + kFakeUpdate); }
static Fn Rebuild(uint32_t rva) { return (Fn)(g_img + rva); }

static std::atomic<bool> g_stop{false};
static DWORD WINAPI ReaderThread(void*) {
    while (!g_stop) Update()(g_root);
    return 0;
}
static DWORD WINAPI WriterThread(void*) {
    while (!g_stop) {
        Rebuild(core::kRebuild4E0)(g_root + 0x4E0);
        Rebuild(core::kRebuild440)(g_root + 0x440);
    }
    return 0;
}
static void Race(DWORD ms) {
    g_stop = false;
    HANDLE h[3] = {CreateThread(nullptr, 0, ReaderThread, nullptr, 0, nullptr), CreateThread(nullptr, 0, ReaderThread, nullptr, 0, nullptr),
                   CreateThread(nullptr, 0, WriterThread, nullptr, 0, nullptr)};
    Sleep(ms);
    g_stop = true;
    WaitForMultipleObjects(3, h, TRUE, 10000);
    for (HANDLE x : h) CloseHandle(x);
}
static std::wstring WriteIni(const wchar_t* name, int v) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring path = std::wstring(tmp) + name;
    wchar_t val[8];
    swprintf(val, 8, L"%d", v);
    WritePrivateProfileStringW(L"General", L"PadMapLock", val, path.c_str());
    return path;
}
static DWORD WINAPI OneRebuild(void*) {
    Rebuild(core::kRebuild440)(g_root + 0x440);
    return 0;
}

int main() {
    InitializeCriticalSection(&g_logLock);
    g_img = MakeImage();
    if (!g_img) {
        printf("FAIL fake image\n");
        return 1;
    }
    // 1. stock: the model must reproduce the missed key
    Race(800);
    const long stockMissed = g_missed, stockWalks = g_walks;
    printf("stock: walks %ld, rebuilds %ld, walks that saw a missing key %ld\n", stockWalks, (long)g_rebuildCalls, stockMissed);
    CHECK(stockWalks > 1000 && stockMissed > 0, "stock race did not reproduce a missing key (walks %ld missed %ld)", stockWalks, stockMissed);

    // 2. refusals
    padmaplock::StartInfo si;
    si.log = &Log;
    si.base = (uintptr_t)g_img;
    si.knownBuild = true;
    std::wstring ini0 = WriteIni(L"pml_test0.ini", 0), ini1 = WriteIni(L"pml_test1.ini", 1);
    si.iniPath = ini0.c_str();
    padmaplock::Start(si);
    CHECK(!padmaplock::Installed() && Logged("PADMAPLOCK: off"), "ini 0 must stay off");
    si.iniPath = ini1.c_str();
    g_img[core::kRebuild440 + 4] = 0x18;  // changed entry byte
    padmaplock::Start(si);
    CHECK(!padmaplock::Installed() && Logged("rebuild entries differ"), "changed entry bytes must refuse");
    g_img[core::kRebuild440 + 4] = 0x10;
    g_img[core::kCallWalk4E0 + 1] ^= 1;  // call no longer targets the walk
    padmaplock::Start(si);
    CHECK(!padmaplock::Installed() && Logged("walk calls differ"), "changed call site must refuse");
    g_img[core::kCallWalk4E0 + 1] ^= 1;
    padmaplock::Start(si);
    CHECK(padmaplock::Installed() && Logged("PADMAPLOCK: installed"), "must install on matching bytes");
    CHECK(g_img[core::kCallWalk440] == 0xE8 && g_img[core::kCallWalk4E0] == 0xE8 && g_img[core::kRebuild4E0] == 0xE9 &&
              g_img[core::kRebuild440] == 0xE9,
          "site opcodes after install");

    // 3. installed race: no missed key
    g_missed = 0, g_walks = 0, g_rebuildCalls = 0;
    Race(1500);
    printf("locked: walks %ld, rebuilds %ld (counted %ld), walks that saw a missing key %ld, walks that waited %ld\n", (long)g_walks,
           (long)g_rebuildCalls, padmaplock::Rebuilds(), (long)g_missed, padmaplock::WalksWaited());
    CHECK(g_walks > 1000 && g_rebuildCalls > 20, "locked race ran too little (walks %ld rebuilds %ld)", (long)g_walks, (long)g_rebuildCalls);
    CHECK(g_missed == 0, "locked race: %ld walks saw a missing key", (long)g_missed);
    CHECK(padmaplock::Rebuilds() == g_rebuildCalls, "every rebuild must run through the wrapper (%ld vs %ld)", padmaplock::Rebuilds(),
          (long)g_rebuildCalls);
    CHECK(padmaplock::WalksWaited() > 0, "no walk ever waited: the race did not overlap");
    CHECK(Rebuild(core::kRebuild4E0)(g_root + 0x4E0) == 0xABC0, "rebuild rax pass-through");
    CHECK(((Fn)(g_img + core::kWalk440))(g_root + 0x440) == 0x77, "walk itself still callable");
    CHECK(Maps(0x440)->sizeFirst == 128 && Maps(0x440)->sizeSecond == 128 && Maps(0x4E0)->sizeSecond == 128, "maps complete");

    // 4. recursive: rebuild from inside a walk on the same thread
    {
        const long before = g_rebuildCalls;
        g_rebuildInWalk = true;
        Update()(g_root);
        CHECK(g_rebuildCalls == before + 1 && !g_rebuildInWalk, "rebuild inside a walk (same thread) must run, not deadlock");
    }

    // 5. exception inside a rebuild releases the lock
    {
        g_throwInRebuild = true;
        bool caught = false;
        try {
            Rebuild(core::kRebuild440)(g_root + 0x440);
        } catch (const std::out_of_range&) {
            caught = true;
        }
        g_throwInRebuild = false;
        CHECK(caught, "exception from inside the rebuild must reach the caller");
        HANDLE h = CreateThread(nullptr, 0, OneRebuild, nullptr, 0, nullptr);
        CHECK(WaitForSingleObject(h, 3000) == WAIT_OBJECT_0, "lock still held after the exception");
        CloseHandle(h);
    }

    // 6. log
    Sleep(600);
    CHECK(Logged("PADMAPLOCK: key map rebuild"), "rebuild log line");
    DeleteFileW(ini0.c_str());
    DeleteFileW(ini1.c_str());
    if (g_fail) {
        printf("%d FAILED\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
