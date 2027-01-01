// startwatch_test.cpp - perf/startwatch_calc.h: the search in a made-up piece of code, then the real stubs run in it. With paths to memory
// images of the game as arguments it also looks for the places in those (not in the build: they are not in the repository).
#include <windows.h>
#include <cstdio>
#include <vector>
#include "../../perf/startwatch_calc.h"
using namespace startwatch;

static int g_fails = 0;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); g_fails += !ok; }

static int g_failStep, g_ran, g_code;
static uint8_t* g_arg;
static bool StepFn(uint8_t* self) { g_arg = self; return ++g_ran != g_failStep; }
static void Nop() {}
static int CheckHr() { return g_code; }
static bool CheckAl() { return g_code == 0; }
static int g_reported;
static void Report(void*, int code) { g_reported = code; }

struct Asm : Writer {
    uint8_t* base;
    uint8_t* thunks;
    void Hex(const char* s) { for (unsigned v; sscanf_s(s, "%2x", &v) == 1;) { B((uint8_t)v); s += 2; while (*s == ' ') ++s; } }
    void Call(const void* fn) {  // through a jump close by, as rel32
        uint8_t* t = thunks;
        t[0] = 0x49; t[1] = 0xBB; memcpy(t + 2, &fn, 8); t[10] = 0x41; t[11] = 0xFF; t[12] = 0xE3;  // r11: al is the answer
        thunks += 16;
        B(0xE8); Rel(t);
    }
};
using StartFn = bool (*)(uint8_t*);
using GfxFn = bool (*)();

int main(int argc, char** argv) {
    uint8_t* const m = (uint8_t*)VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m) return 2;
    memset(m, 0xCC, 0x10000);
    Asm a{};
    a.base = m;
    a.thunks = m + 0x6000;
    // the start: eight steps and a ninth that is followed by a call
    a.p = m + 0x1000;
    auto const start = (StartFn)a.p;
    a.Hex("53 57 48 83 EC 28 48 8B D9 40 B7 01 48 8B CB");
    uint8_t* hole[9];
    for (int i = 0; i < 9; ++i) {
        a.Call((const void*)&StepFn);
        a.Hex("84 C0 74");
        hole[i] = a.p;
        a.B(0);
        if (i < 8) a.Hex("48 8B CB");
    }
    a.Call((const void*)&Nop);
    a.Hex("EB 03");
    for (uint8_t* h : hole) *h = (uint8_t)(a.p - h - 1);
    a.Hex("40 32 FF 40 8A C7 48 83 C4 28 5F 5B C3");
    // the graphics start: a check by result code and one by truth, one exit
    a.p = m + 0x3000;
    auto const gfx = (GfxFn)a.p;
    a.Hex("55 48 83 EC 60 48 8B EC");
    a.Call((const void*)&CheckHr);
    a.Hex("85 C0 0F 88");
    uint8_t* const hr = a.p; a.D(0);
    a.Call((const void*)&CheckAl);
    a.Hex("84 C0 0F 84");
    uint8_t* const al = a.p; a.D(0);
    a.Hex("B0 01 EB 0C");
    uint8_t* const exit = a.p;
    a.Hex("49 8B CF 8B D0");
    a.Call((const void*)&Report);
    a.Hex("32 C0 48 8B 8D 20 00 00 00 48 33 CC");
    a.Call((const void*)&Nop);
    a.Hex("48 83 C4 60 5D C3");
    exit[-1] = (uint8_t)(a.p - 6 - exit);  // the good way goes round the exit
    const uint32_t dHr = (uint32_t)(exit - (hr + 4)), dAl = (uint32_t)(exit + 10 - (al + 4));
    memcpy(hr, &dHr, 4);
    memcpy(al, &dAl, 4);

    Sites s;
    Check(Find(m, 0, 0x6000, s) && s.exitHits == 1 && s.chainHits == 1, "both places found once");
    Check(s.exits == 2 && s.exit[0].target + 10 == s.exit[1].target, "two exits");
    Check(s.steps == 8 && s.stepsAll == 9, "eight steps to watch, nine in all");
    auto* const n = (Notes*)(m + 0x8000);
    memset(n, 0, sizeof *n);
    uint8_t* p = m + 0x7000;
    for (int i = 0; i < s.exits; ++i) {
        const uint32_t rel = (uint32_t)(p - (m + s.exit[i].at + 6));
        memcpy(m + s.exit[i].at + 2, &rel, 4);
        uint8_t* const q = ExitStub(p, n, m, s.exit[i]);
        Check((size_t)(q - p) == kExitStub, "an exit's stub has its size");
        p = q;
    }
    for (int i = 0; i < s.steps; ++i) {
        uint8_t* const at = m + s.step[i].at;
        uint8_t* const q = StepStub(p, n, m, s.step[i], (uint32_t)i + 1);
        memset(at, 0x90, 4u + s.step[i].follow);
        Writer w{at};
        w.Jmp(p);
        Check((size_t)(q - p) <= kStepStubMax, "a step's stub fits");
        p = q;
    }
    FlushInstructionCache(GetCurrentProcess(), m, 0x10000);

    g_failStep = 0; g_ran = 0;
    Check(start(m + 5) && g_ran == 9 && g_arg == m + 5 && n->stepsPassed == 8 && !n->stepFailed, "a good start: all steps run with their argument, nothing noted");
    for (int f = 1; f <= 9; ++f) {
        g_failStep = f; g_ran = 0; n->stepFailed = n->stepsPassed = 0;
        const bool r = start(m + 5);
        Check(!r && g_ran == f && n->stepFailed == (f < 9 ? (uint32_t)f : 0u) && n->stepsPassed == (uint32_t)f - 1, "a failed step is noted, the later ones do not run");
    }
    g_code = 0;
    Check(gfx() && !n->exitAt, "graphics fine: nothing noted");
    g_code = (int)0x8007000E; g_reported = 0;
    Check(!gfx() && n->exitAt == s.exit[0].at && n->exitCode == 0x8007000Eu && g_reported == g_code, "a bad result code is noted, and the game reports it as before");
    g_code = 5; g_reported = 0; n->exitAt = 0;
    Check(!gfx() && n->exitAt == s.exit[1].at && (n->exitCode & 0xFF) == 0 && !g_reported, "a false is noted");

    for (int i = 1; i < argc; ++i) {
        HANDLE f = CreateFileA(argv[i], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        HANDLE k = f == INVALID_HANDLE_VALUE ? nullptr : CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
        const auto* b = k ? (const uint8_t*)MapViewOfFile(k, FILE_MAP_READ, 0, 0, 0) : nullptr;
        if (!b) { Check(false, argv[i]); continue; }
        const auto* sec = IMAGE_FIRST_SECTION((const IMAGE_NT_HEADERS64*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew));
        const ULONGLONG t0 = GetTickCount64();
        const bool ok = Find(b, sec->VirtualAddress, sec->VirtualAddress + sec->Misc.VirtualSize, s);
        printf("%s: %d exits, %d of %d steps, %llu ms\n", argv[i], s.exits, s.steps, s.stepsAll, GetTickCount64() - t0);
        Check(ok && s.exits == 16 && s.steps == 8 && s.stepsAll == 9, "a game build");
    }
    printf(g_fails ? "%d FAILED\n" : "ALL OK\n", g_fails);
    return g_fails ? 1 : 0;
}
