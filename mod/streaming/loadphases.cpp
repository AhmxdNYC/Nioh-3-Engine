// loadphases.cpp - see loadphases.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "loadend.h"
#include "loadphases.h"
#include "loadphases_calc.h"
#include "loadwin.h"

namespace loadphases {
namespace {
constexpr uint32_t kModes = 0x4709B50;       // the game's stack of screens (Game::Mode): +0 first, +8 end of the pointer list
constexpr uint32_t kMissionSeq = 0x45BA21C;  // u32: step of the mission / world load sequence
constexpr uint32_t kTravelSeq = 0x4757470;   // -> fast travel sequence, +0 step
constexpr DWORD kPollMs = 5;

using loadwin::Rd;
void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;

// false = unreadable (the list changes while we look, or it does not exist yet)
bool ReadMode(Sample& s) {
    static uintptr_t lastId = 0;
    static char lastName[32] = "";
    uintptr_t m = 0, b = 0, e = 0, top = 0, id = 0;
    if (!Rd(g_base + Grva(kModes), m) || !Rd(m, b) || !Rd(m + 8, e) || e <= b || e - b > 512 || ((e - b) & 7) || !Rd(e - 8, top) || !Rd(top + 8, id)) return false;
    if (id != lastId) {
        uintptr_t text = 0;
        char t[128] = "", name[32] = "";
        if (!Rd(id, text) || !loadwin::SafeCopy(t, (const void*)text, sizeof t - 1) || !ModeName(t, name, sizeof name)) return false;
        lastId = id;
        memcpy(lastName, name, sizeof name);
    }
    memcpy(s.mode, lastName, sizeof lastName);
    return Rd(top + (Is(s, "TitleMode") ? 0x14 : 0x10), s.step);  // the title screen keeps a flag at +10h and its step behind it
}

void Read(Sample& s, uint32_t& frames) {
    uintptr_t gm = 0, travel = 0;
    uint8_t flag = 0;
    if (Rd(g_base + Grva(loadwin::kGameMainPtr), gm) && gm) {
        Rd(gm + loadwin::kGm58A, flag);
        Rd(gm + loadwin::kGmFrames, frames);
    }
    s.flag = flag != 0;
    Rd(g_base + Grva(kMissionSeq), s.mission);
    if (Rd(g_base + Grva(kTravelSeq), travel) && travel) Rd(travel, s.travel);
    static Sample last;
    if (ReadMode(s)) last = s;
    else memcpy(s.mode, last.mode, sizeof s.mode), s.step = last.step;
}

uint64_t ProcessAgeMs() {
    FILETIME c, x, k, u, now;
    if (!GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u)) return 0;
    GetSystemTimeAsFileTime(&now);
    const auto v = [](const FILETIME& f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; };
    return v(now) > v(c) ? (v(now) - v(c)) / 10000 : 0;
}

DWORD WINAPI Poll(void*) {
    static Run run;
    const uint64_t t0 = GetTickCount64(), age = ProcessAgeMs();
    run.OpenAtProcessStart(age < t0 ? t0 - age : t0);
    bool opening = true;
    unsigned n = 0;
    uint32_t frames = 0, frames0 = 0;
    LARGE_INTEGER f, q0;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&q0);
    uint64_t start = run.start();
    for (;; Sleep(kPollMs)) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        const uint64_t t = t0 + (uint64_t)((q.QuadPart - q0.QuadPart) * 1000 / f.QuadPart);
        Sample s;
        Read(s, frames);
        const bool ended = run.Add(t, s);
        if (run.start() != start) start = run.start(), frames0 = frames;
        if (!ended) continue;
        char text[900];
        run.Text(text, sizeof text);
        g_log("LoadPhases #%u %s: %s (%u frames)", ++n, opening ? "game start to title menu" : "load", text, frames - frames0);
        opening = false;
    }
}

}  // namespace

bool Wants(const ioctx::Ctx& io) {
    return io.iniPath && (GetPrivateProfileIntW(L"Profiler", L"LoadPhases", 0, io.iniPath) == 1 || loadend::Wants(io));
}

void Start(const ioctx::Ctx& io) {
    if (!Wants(io)) return;
    g_log = io.log;
    g_base = io.base;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(io.knownBuild, "loadphases.cpp", &miss, &nMiss) || !Grva(loadwin::kGameMainPtr)) {
        g_log("LoadPhases: off - %s", gamerva::SitesWhy(io.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("Streaming", "LoadPhases", "LoadPhases");
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, &Poll, nullptr, 0, nullptr)) CloseHandle(h);
    g_log("LoadPhases: ON - one line per game start and per load");
}

}  // namespace loadphases
