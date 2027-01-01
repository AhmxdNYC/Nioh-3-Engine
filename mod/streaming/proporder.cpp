// proporder.cpp - see proporder.h. Two places in the object update store the request's number in the loader's list; both go through
// OnRequest below, which stores the game's own number or the one with the distance in it.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstring>

#include "st_ini.h"
#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "latelog.h"
#include "loadwin.h"
#include "openfiles.h"
#include "pageload.h"
#include "proporder.h"
#include "proporder_calc.h"
#include "propplaces.h"
#include "propsteps.h"
#include "propsteps_sites.h"

namespace proporder {
namespace {
// v2.02 RVAs (keys of rvas.json), 3.00.02 in brackets
constexpr uint32_t kSharedAt = 0xD9714;  // [4FBD8] request for a resource several objects share
constexpr uint32_t kOwnAt = 0xD9E6C;     // [50496] request for an object's own resource
constexpr uint32_t kSortAt = 0x1FF503;   // [9DB73] the loader sorts its list: call at +16
constexpr uint32_t kDistAt = 0x47593;    // [9FF03] the game's own distance from the update's input to an object: proves the fields read here
// in the object update, before both places: `mov [rsp+58h],rdx` (its input) and `mov [rsp+48h],r15` (the object)
constexpr int kInputSave = 0x4FBD8 - 0x4F57A, kObjectSave = 0x4FBD8 - 0x4F61D;
constexpr uint8_t kInputBytes[5] = {0x48, 0x89, 0x54, 0x24, 0x58}, kObjectBytes[5] = {0x4C, 0x89, 0x7C, 0x24, 0x48};
constexpr int kOwnFromShared = 0x50496 - 0x4FBD8;
constexpr int kSortCall = 16, kCompareAt = 0x5F;  // in the sort: smaller number first, equal ones keep their order
constexpr uint8_t kCompare[12] = {0x48, 0x8B, 0x45, 0x10, 0x8B, 0x48, 0x50, 0x41, 0x39, 0x4F, 0x50, 0x7D};

constexpr uintptr_t kReqNumber = 0x50, kInputEye = 0x10, kObjScale = 0x70, kObjPos = 0x80, kObjExtent = 0x90;
constexpr uintptr_t kLoaderNew = 0x1E0, kLoaderWaiting = 0x1F0;  // the two lists' lengths
constexpr DWORD kSampleMs = 50, kLineMs = 30000;

using loadwin::Rd;
void (*g_log)(const char*, ...) = nullptr;
bool g_always = false;  // the line for every 30 s with requests, not only when a prop came late in play
bool g_near = false, g_track = false;
uintptr_t g_base = 0;
bool g_stepsKnown = false;  // propsteps_sites.h
Shared* g_s = nullptr;

propsteps::Tracker g_steps;
volatile float g_eye[3] = {};  // the view at the last request
std::atomic<uint32_t> g_asked{0}, g_askedNear{0}, g_untracked{0};

void Track(uintptr_t owner, uintptr_t object, const float* eye, float dist) {
    g_asked.fetch_add(1, std::memory_order_relaxed);
    if (dist < kNear) g_askedNear.fetch_add(1, std::memory_order_relaxed);
    const float* p = (const float*)(object + kObjPos);
    for (int i = 0; i < 3; ++i) g_eye[i] = eye[i];
    const float e[3] = {eye[0], eye[1], eye[2]};
    const float centre = propsteps::Gap(e, {p[0], p[1], p[2], 0});
    if (!g_steps.Ask(owner, *(const uint32_t*)(owner + propsteps::kObjId), {p[0], p[1], p[2], centre - dist}, dist < kNear, GetTickCount()))
        g_untracked.fetch_add(1, std::memory_order_relaxed);
}

// Job threads of the object update. `object` is the one in the world (its place counts), `owner` the one whose state byte follows the load.
void OnRequest(uintptr_t request, uintptr_t object, uintptr_t input, int stock, uintptr_t owner) {
    int number = stock;
    __try {
        const float d = Distance((const float*)(input + kInputEye), (const float*)(object + kObjPos), (const float*)(object + kObjScale),
                                 (const float*)(object + kObjExtent));
        if (g_near) number = Priority(stock, d);
        if (g_track) Track(owner, object, (const float*)(input + kInputEye), d);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        number = stock;
    }
    *(volatile int*)(request + kReqNumber) = number;
}

bool LoadingScreen() {
    uintptr_t gm = 0;
    uint8_t flag = 0;
    if (Grva(loadwin::kGameMainPtr) && Rd(g_base + Grva(loadwin::kGameMainPtr), gm)) Rd(gm + loadwin::kGm58A, flag);
    return propsteps::Dark(g_base, flag != 0);
}

DWORD WINAPI Sampler(void*) {
    Waits nearW, farW;
    uint32_t gone = 0, peak = 0, crowdedMs = 0;
    uint32_t asked0 = 0, askedNear0 = 0, untracked0 = 0;
    DWORD last = GetTickCount();
    for (;;) {
        Sleep(kSampleMs);
        const DWORD now = GetTickCount(), dt = now - last;
        last = now;
        uint64_t added = 0, waiting = 0;
        propsteps::Seen seen;
        seen.loader = (uintptr_t)g_s->loader;
        if (Rd(seen.loader + kLoaderNew, added) && Rd(seen.loader + kLoaderWaiting, waiting) && added + waiting < 1000000) {
            waiting += added;
            if (waiting > peak) peak = (uint32_t)waiting;
            if (waiting) crowdedMs += dt;
        }
        for (int i = 0; i < 3; ++i) seen.eye[i] = g_eye[i];
        seen.loading = LoadingScreen();
        seen.filesFull = openfiles::AtLimit();
        seen.pagesToRead = pageload::ToRead();
        seen.places = propplaces::Now();
        g_steps.Look(seen, now, dt, [](uintptr_t a, auto& v) { return Rd(a, v); }, [&](bool isNear, uint32_t ms) { (isNear ? nearW : farW).Add(ms); },
                     [&] { ++gone; });
        if (g_steps.ms() < kLineMs) continue;
        const propsteps::Window& w = g_steps.Close();
        const uint32_t a = g_asked, an = g_askedNear, u = g_untracked;
        if (g_always ? a != asked0 || nearW.n || farW.n || peak : w.Late()) {
            g_log("PropOrder: %s; %u props asked for (%u within 30 m), peak %u waiting, some waiting for %.1f of %.0f s; asked -> loaded within 30 m: "
                  "%u, average %.2f s, slowest %.2f s; farther: %u, average %.2f s, slowest %.2f s; %u given up, %u not timed; loading screen %.1f s",
                  g_near ? "nearest first" : "the game's order", a - asked0, an - askedNear0, peak, crowdedMs / 1000.0, w.ms / 1000.0, nearW.n, nearW.AvgS(),
                  nearW.maxMs / 1000.0, farW.n, farW.AvgS(), farW.maxMs / 1000.0, gone, u - untracked0, w.loadingMs / 1000.0);
            if (g_stepsKnown) {
                char line[propsteps::kLineMax + 1];
                propsteps::PlacesLine(line, sizeof line, w);
                g_log("%s", line);
                if (g_always && w.loadCame) {
                    propsteps::LoadingLine(line, sizeof line, w);
                    g_log("%s", line);
                }
                if (propsteps::OthersLine(line, sizeof line, w, g_base)) g_log("%s", line);
                propsteps::StepsLine(line, sizeof line, w);  // last: the newest lines are the ones a report keeps
                g_log("%s", line);
            }
        }
        g_steps.Next();
        asked0 = a;
        askedNear0 = an;
        untracked0 = u;
        nearW = farW = Waits();
        gone = peak = crowdedMs = 0;
    }
}

bool NearWanted(const ioctx::Ctx& io) { return (int)stini::PatchIniInt(L"NearFirst", 0, io.iniPath) == 1; }
bool LogWanted(const ioctx::Ctx& io) { return GetPrivateProfileIntW(L"Profiler", L"PropLog", 0, io.iniPath) == 1; }

void Refuse(const char* why) {
    g_log("PropOrder: not installed (%s)", why);
    PSkip_Off("Streaming", "PropOrder", "NearFirst");
}

struct Write {
    uint8_t* at;
    uint8_t bytes[11];
    unsigned len;
};
bool Hook(Write& w, uint8_t* at, unsigned len, bool shared, uint8_t* code) {
    const int64_t rel = (int64_t)(uintptr_t)code - (int64_t)(uintptr_t)(at + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) return false;
    if (!EmitHook(code, 256, shared, (uint64_t)(uintptr_t)code, (uint64_t)(uintptr_t)g_s, (uint64_t)(uintptr_t)(at + len))) return false;
    const int32_t r32 = (int32_t)rel;
    w.at = at;
    w.len = len;
    memset(w.bytes, 0x90, sizeof w.bytes);
    w.bytes[0] = 0xE9;
    memcpy(w.bytes + 1, &r32, 4);
    return true;
}

}  // namespace

bool Asked(const ioctx::Ctx& io) { return io.iniPath && (NearWanted(io) || LogWanted(io)); }
bool Wants(const ioctx::Ctx& io) { return Asked(io) || latelog::On(io); }

void Start(const ioctx::Ctx& io) {
    if (!Wants(io)) return;
    g_log = io.log;
    g_base = io.base;
    g_near = NearWanted(io);
    g_always = LogWanted(io) || latelog::Full();
    g_track = g_always || latelog::On(io);
    g_stepsKnown = propsteps::Known(io.knownBuild);
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(io.knownBuild, "proporder.cpp", &miss, &nMiss)) {
        if (!latelog::OldGame(io)) g_log("PropOrder: not installed - %s", gamerva::SitesWhy(io.knownBuild, miss, nMiss));
        if (Asked(io)) PSkip_UnknownBuild("Streaming", "PropOrder", "NearFirst");
        return;
    }
    uint8_t* shared = (uint8_t*)(io.base + Grva(kSharedAt));
    uint8_t* own = (uint8_t*)(io.base + Grva(kOwnAt));
    const uint8_t* sort = (const uint8_t*)(io.base + Grva(kSortAt)) + kSortCall;
    int32_t sortRel = 0;
    memcpy(&sortRel, sort + 1, 4);
    if (!Grva(kDistAt) || own - shared != kOwnFromShared || memcmp(shared, kSharedSite, sizeof kSharedSite) != 0 || memcmp(own, kOwnSite, sizeof kOwnSite) != 0 ||
        memcmp(shared - kInputSave, kInputBytes, 5) != 0 || memcmp(shared - kObjectSave, kObjectBytes, 5) != 0 || sort[0] != 0xE8 ||
        memcmp(sort + 5 + sortRel + kCompareAt, kCompare, sizeof kCompare) != 0)
        return Refuse("game bytes differ");
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(io.base + ((const IMAGE_DOS_HEADER*)io.base)->e_lfanew);
    uint8_t* page = codepatch::AllocNear(io.base, io.base + nt->OptionalHeader.SizeOfImage, 8192);  // code, then data
    if (!page) return Refuse("no memory near the game's code");
    g_s = (Shared*)(page + 4096);
    g_s->fn = (uint64_t)(uintptr_t)&OnRequest;
    Write w[2];
    DWORD old = 0;
    if (!Hook(w[0], shared, sizeof kSharedSite, true, page) || !Hook(w[1], own, sizeof kOwnSite, false, page + 256) ||
        !VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old))
        return Refuse("the replacement could not be placed");
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    if (!codepatch::FrozenWrite<2>(w, 2)) return Refuse("the game's code could not be written");
    if (g_track)
        if (HANDLE h = CreateThread(nullptr, 0, &Sampler, nullptr, 0, nullptr)) CloseHandle(h);
    g_log("PropOrder: ON - props are loaded %s%s", g_near ? "nearest first" : "in the game's order", !g_track ? "" : g_always ? ", timed" : ", timed; lines only when one came late in play");
}

}  // namespace proporder
