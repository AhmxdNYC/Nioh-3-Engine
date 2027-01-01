// openfiles.cpp - see openfiles.h. The cap check is replaced by a copy of it that also counts, with the limit in our own memory. A
// thread of ours reads the open count and the two slot tables (reads only, each one guarded).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

#include "st_ini.h"
#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "latelog.h"
#include "loadwin.h"
#include "openfiles.h"
#include "openfiles_calc.h"

namespace openfiles {
namespace {
// v2.02 RVAs (keys of rvas.json)
constexpr uint32_t kCheckAt = 0x2E0858;    // the cap check (3.00.02 5CAAF8)
constexpr uint32_t kEngineAt = 0x45BA780;  // the engine object's pointer (3.00.02 4F3F570)

// engine object +108h = the file layer (3.00.01 / 3.00.02): +0 1 when it is up, +8 file table / +10h its size (a slot is taken while
// [slot+8D0h] > 0), +18h handle table / +20h its size (taken while [slot+8] is set)
constexpr uintptr_t kLayer = 0x108, kFiles = 0x8, kFileN = 0x10, kHandles = 0x18, kHandleN = 0x20;
constexpr uintptr_t kFileStride = 0x8D8, kFileState = 0x8D0, kHandleStride = 0xB8, kHandleUsed = 0x8;
constexpr DWORD kSampleMs = 50, kTableMs = 250, kLineMs = 30000;

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
Shared* volatile g_s = nullptr;
uint32_t g_want = 0;
bool g_always = false;  // the line every 30 s, not only when requests were refused

using loadwin::Rd;

Tables ReadTables() {
    Tables t;
    uintptr_t eng = 0, fs = 0, files = 0, handles = 0;
    int32_t up = 0;
    if (!Rd(g_base + Grva(kEngineAt), eng) || !Rd(eng + kLayer, fs) || !Rd(fs, up) || up != 1 || !Rd(fs + kFiles, files) ||
        !Rd(fs + kFileN, t.files) || !Rd(fs + kHandles, handles) || !Rd(fs + kHandleN, t.handles) || !SizesSane(t.files, t.handles))
        return t;
    for (int i = 0; i < t.files; ++i) {
        int32_t state = 0;
        if (!Rd(files + i * kFileStride + kFileState, state)) return t;
        t.filesUsed += state > 0;
    }
    for (int i = 0; i < t.handles; ++i) {
        uint64_t used = 0;
        if (!Rd(handles + i * kHandleStride + kHandleUsed, used)) return t;
        t.handlesUsed += used != 0;
    }
    t.ok = true;
    return t;
}

DWORD WINAPI Sampler(void*) {
    Gate gate;
    gate.want = g_want;
    Window win;
    Tables t;
    int64_t opens0 = 0, refused0 = 0;
    DWORD last = GetTickCount(), lastTable = last;
    for (;;) {
        Sleep(kSampleMs);
        const DWORD now = GetTickCount(), dt = now - last;
        last = now;
        const uintptr_t owner = (uintptr_t)g_s->owner;
        int32_t open = 0;
        uint32_t cap = 0;
        const bool seen = Rd(owner + 0x84, cap) && Rd(owner + 0x88, open);
        if (seen) win.Sample(open, cap == kStockCap ? g_s->limit : cap, dt);
        if (seen && now - lastTable >= kTableMs) {
            lastTable = now;
            t = ReadTables();
            if (t.ok && Used(t) > win.peakUsed) win.peakUsed = Used(t);
            switch (gate.Tick(t, open)) {
                case Verdict::kOn:
                case Verdict::kLower:
                    g_s->limit = gate.limit;
                    g_log("OpenFiles: limit now %u (%u asked for; the file tables hold %d, others used up to %d)", gate.limit, gate.want, Size(t),
                          gate.othersPeak);
                    break;
                case Verdict::kBack:
                    g_s->limit = kStockCap;
                    g_want = 0;
                    if (t.ok)
                        g_log("OpenFiles: limit back to 64 for this session (the file tables are filling up: %d of %d used)", Used(t), Size(t));
                    else
                        g_log("OpenFiles: the game has closed its file tables (normal when it quits), limit back to 64");
                    break;
                case Verdict::kStay:
                    if (g_want) {
                        if (t.ok)
                            g_log("OpenFiles: limit stays at 64 (%u asked for: %d for others and %d spare do not fit the file tables, which hold %d)",
                                  gate.want, gate.othersPeak, kMargin, Size(t));
                        else
                            g_log("OpenFiles: limit stays at 64 (the file tables could not be read)");
                        g_want = 0;  // say it once
                    }
                    break;
                default: break;
            }
        }
        if (win.ms < kLineMs) continue;
        const int64_t o = g_s->opens, r = g_s->refused;
        if (g_always || r != refused0 || win.atCapMs)
            g_log("OpenFiles: %d open now, peak %d, limit %u; %.1f of %.0f s at the limit; %.0f opens/s, %.0f refused/s; tables %s: %d files (%d used), "
              "%d handles (%d used), peak used %d",
              open, win.peakOpen, g_s->limit, win.atCapMs / 1000.0, win.ms / 1000.0, PerSecond(o - opens0, win.ms), PerSecond(r - refused0, win.ms),
              t.ok ? "ok" : "not readable", t.files, t.filesUsed, t.handles, t.handlesUsed, win.peakUsed);
        opens0 = o;
        refused0 = r;
        win = Window();
    }
}

bool LogWanted(const ioctx::Ctx& io) { return GetPrivateProfileIntW(L"Profiler", L"OpenFileLog", 0, io.iniPath) == 1; }
bool LightWanted(const ioctx::Ctx& io) { return latelog::On(io); }
uint32_t LimitWanted(const ioctx::Ctx& io) { return WantedLimit((int)stini::PatchIniInt(L"OpenFileLimit", 0, io.iniPath)); }

void Refuse(const char* why) {
    g_log("OpenFiles: not installed (%s)", why);
    PSkip_Off("Streaming", "OpenFiles", "OpenFileLimit");
}

}  // namespace

bool AtLimit() {
    uint32_t cap = 0;
    int32_t open = 0;
    const uintptr_t owner = g_s ? (uintptr_t)g_s->owner : 0;
    return Rd(owner + 0x84, cap) && Rd(owner + 0x88, open) && cap && open >= (int)(cap == kStockCap ? g_s->limit : cap);
}
bool Asked(const ioctx::Ctx& io) { return io.iniPath && (LogWanted(io) || LimitWanted(io)); }
bool Wants(const ioctx::Ctx& io) { return Asked(io) || LightWanted(io); }

void Start(const ioctx::Ctx& io) {
    if (!Wants(io)) return;
    g_log = io.log;
    g_base = io.base;
    g_want = LimitWanted(io);
    g_always = Asked(io) || latelog::Full();
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(io.knownBuild, "openfiles.cpp", &miss, &nMiss)) {
        if (!latelog::OldGame(io)) g_log("OpenFiles: not installed - %s", gamerva::SitesWhy(io.knownBuild, miss, nMiss));
        if (Asked(io)) PSkip_UnknownBuild("Streaming", "OpenFiles", "OpenFileLimit");
        return;
    }
    uint8_t* at = (uint8_t*)(io.base + Grva(kCheckAt));
    if (memcmp(at, kCapCheck, sizeof kCapCheck) != 0) return Refuse("game bytes differ");
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(io.base + ((const IMAGE_DOS_HEADER*)io.base)->e_lfanew);
    uint8_t* page = codepatch::AllocNear(io.base, io.base + nt->OptionalHeader.SizeOfImage, 8192);  // code, then data
    if (!page) return Refuse("no memory near the game's code");
    g_s = (Shared*)(page + 4096);
    g_s->limit = kStockCap;
    DWORD old = 0;
    const int64_t rel = (int64_t)(uintptr_t)page - (int64_t)(uintptr_t)(at + 5);
    if (!EmitCapCheck(page, 4096, (uint64_t)(uintptr_t)page, (uint64_t)(uintptr_t)g_s) || rel < INT32_MIN || rel > INT32_MAX ||
        !VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old))
        return Refuse("the replacement could not be placed");
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    uint8_t jmp[5] = {0xE9};
    const int32_t r32 = (int32_t)rel;
    memcpy(jmp + 1, &r32, 4);
    if (!codepatch::FrozenWriteBytes(at, jmp, sizeof jmp)) return Refuse("the game's code could not be written");
    if (HANDLE h = CreateThread(nullptr, 0, &Sampler, nullptr, 0, nullptr)) CloseHandle(h);
    if (g_want) g_log("OpenFiles: measuring, the limit goes to %u if the game's file tables have the room", g_want);
    else g_log("OpenFiles: measuring only, the limit stays at the game's 64%s", g_always ? "" : "; a line only when requests were refused");
}

}  // namespace openfiles
