// vrr.cpp - see ../shared/ef/vrr.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/ef/framewaits.h"
#include "../shared/ef/row_host.h"
#include "../shared/ef/vrr.h"
#include "../shared/gamerva.h"
#include "fewcores.h"
#include "realtick_calc.h"  // [VRR] RealTick
#include "vrr_start_calc.h"  // when VRR runs: Frame Pacing ready AND the saved setting, plus the online guard

extern "C" {
extern uint64_t gov_getFps, gov_obj;  // GovFpsFix / GovTrace (GitHub #98)
extern uint32_t gov_fix, gov_fps;
extern uint64_t vrr_minNs[3];
extern uint64_t vrr_maxNs[3];
extern uint64_t vrr_pNear;
extern uint64_t vrr_getDelta60;
extern uint32_t vrr_enable;
extern uint32_t vrr_capCur;
extern uint64_t vrr_floorNs, vrr_floorHoldNs, vrr_floorProbeNs;  // Tier120Floor (GitHub #98)
extern uint32_t vrr_floorOn, vrr_floorEnters;
extern uint32_t vrr_arm[3];
extern uint32_t vrr_cap[3];
extern uint32_t vrr_teArm;  // GH #155: stay armed through the 120 tier's time effect (G[620] == 60)
extern uint32_t vrr_dtShift;  // DtSmooth (GitHub #98): EMA shift for the VRR frame interval, 0 = off
extern void (*tick_fn)();     // RealTick: once per frame from caveFps, before the game flips its half-rate parity
extern uint64_t tick_getter;  // the game's parity getter
extern uint64_t vrr_rawNs;    // this armed frame's interval, 0 = stock frame
extern uint32_t tick_on, tick_passes, tick_off;
}

namespace vrr {

Settings set;
volatile long g_tgState = 0;      // 0 off, 1 governing (cap > 0), 2 refused: L1 not active, 3 VRR not armed, 4 nothing to govern
volatile double g_tgRendered = 0, g_tgTicks = 0;
volatile long g_tgSeen = 0;       // a stats window reached TgOnRates (efctx publishes ef.tg.* from then on)

namespace {
using gamerva::Grva;
using patcher::Item;
void (*Log)(const char* fmt, ...) = nullptr;
uint8_t* s_base = nullptr;
int64_t (*s_lastPresent)() = nullptr;
bool s_vrrDone = false, s_hsDone = false;  // s_hsDone: P11 hit-stop cave installed (GH #159)
bool s_pacingReady = false;                // Nioh3FramePacing runs
// ---- TG (1.6.0, opt-in experiment): logic tick governor. The limiter cap (caveLim) follows the rendered rate with a
// floor, so the game logic does not run ticks whose result is never shown. Needs VRR armed (variable dt keeps the game
// speed) and L1 active (otherwise the limiter slack would be spun, not slept).
volatile uint32_t g_tgEnable = 0;
int g_tgFloor = 30, g_tgRatioPct = 125;
bool g_tgL1 = false;              // L1 installed this session
bool g_govTrace = false;          // [VRR] GovTrace (GitHub #98): log the P8d frame governor once per second when it changes
ULONGLONG g_tgLowerSince = 0;

void LoadVrr(const ef::LoadCtx& c) {
    set.vrr = c.num(L"Patches", L"VRR", set.vrr);
    set.vrrOnline = c.num(L"Patches", L"VRROnline", set.vrrOnline);
    // GH #311: prior versions wrote VRR=0 to INI if the mod menu saved while VRROnline had temporarily suspended VRR.
    // Restore VRR=1 once for existing INIs with VRR=0 and VRROnline=-1 so affected players get real game speed back.
    if (c.num(L"Patches", L"VrrOnlineSaveFixV", 0) == 0) {
        if (set.vrr == 0 && set.vrrOnline == -1) {
            set.vrr = 1;
            WritePrivateProfileStringW(L"Patches", L"VRR", L"1", c.iniPath);
            c.log("ini migrate: VRR 0->1 (GH #311 online-save bug fix; VrrOnlineSaveFixV=1)");
        }
        WritePrivateProfileStringW(L"Patches", L"VrrOnlineSaveFixV", L"1", c.iniPath);
    }
    const wchar_t* armK[3] = {L"Tier30", L"Tier60", L"Tier120"};
    const wchar_t* minK[3] = {L"Min30", L"Min60", L"Min120"};
    const wchar_t* maxK[3] = {L"Max30", L"Max60", L"Max120"};
    for (int i = 0; i < 3; ++i) {
        set.arm[i] = c.num(L"VRR", armK[i], set.arm[i]);
        set.minF[i] = c.num(L"VRR", minK[i], set.minF[i]);
        set.maxF[i] = c.num(L"VRR", maxK[i], set.maxF[i]);
    }
    set.maxFps = c.num(L"VRR", L"MaxFps", set.maxFps);
    set.menuQuantize = c.num(L"VRR", L"MenuQuantize", set.menuQuantize);
    set.t120Floor = c.num(L"VRR", L"Tier120Floor", set.t120Floor);
    set.t120Floor = set.t120Floor <= 0 ? 0 : std::clamp(set.t120Floor, 61, 119);
    set.govFpsFix = c.num(L"VRR", L"GovFpsFix", set.govFpsFix) ? 1 : 0;
    set.holdWindowFix = c.num(L"VRR", L"HoldWindowFix", set.holdWindowFix) ? 1 : 0;
    set.hitStopFix = c.num(L"VRR", L"HitStopFix", set.hitStopFix) ? 1 : 0;
    set.realTick = c.num(L"VRR", L"RealTick", set.realTick) ? 1 : 0;
    set.dtSmooth = std::clamp(c.num(L"VRR", L"DtSmooth", set.dtSmooth), 0, 6);
    set.timeEffectArm = c.num(L"VRR", L"TimeEffectArm", set.timeEffectArm) ? 1 : 0;
    set.govTrace = c.num(L"VRR", L"GovTrace", set.govTrace) ? 1 : 0;
    {
        wchar_t w[128] = {};
        GetPrivateProfileStringW(L"VRR", L"StockSites", L"", w, 128, c.iniPath);
        for (int i = 0; i < 127 && w[i]; ++i) set.stockSites[i] = (w[i] < 128) ? (char)w[i] : '?';
    }
    set.t120FloorHoldMs = std::clamp(c.num(L"VRR", L"Tier120FloorHoldMs", set.t120FloorHoldMs), 250, 30000);
    set.t120FloorProbeS = std::clamp(c.num(L"VRR", L"Tier120FloorProbeS", set.t120FloorProbeS), 5, 600);
}
void LoadTg(const ef::LoadCtx& c) {
    set.tg = c.num(L"Patches", L"TG", set.tg);
    set.tgFloor = std::clamp(c.num(L"Tuning", L"TG_Floor", set.tgFloor), 24, 60);
    set.tgRatioPct = std::clamp(c.num(L"Tuning", L"TG_RatioPct", set.tgRatioPct), 100, 200);
}

bool GovRead(uint64_t obj, int32_t v[3]) {  // level +5C, accumulator +60, cooldown +64; obj is the game's
    __try { memcpy(v, (const void*)(uintptr_t)(obj + 0x5C), 12); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}


// ---- VRR online guard (1.7.27): variable-dt timing is offline-only, so it is suspended while an online / co-op session
// is detected and restored afterwards. Signals: notes\online-session-detect.md #1 (net manager connected byte) and #2
// (play-mode object mode word). No hook, no call: only two data loads under SEH and a write of the caves' own
// vrr_enable switch (the same one the mod menu flips), so no register-safety exposure (notes\hook-register-audit.md).
volatile long g_vrrOnlineState = 0;  // 0 offline/not watching, 1 suspended (online), 2 forced on, 3 forced off
volatile uint32_t g_vrrUserEnable = 1;  // user's saved VRR preference; never zeroed by VrrOnlineWatch (GH #311)
bool OnlineNow(bool* fault) {
    *fault = false;
    __try {
        const uint8_t* net = *reinterpret_cast<uint8_t* const*>(s_base + Grva(0x45C84F8));
        if (net && net[0x1DC]) return true;
        const uint8_t* pm = *reinterpret_cast<uint8_t* const*>(s_base + Grva(0x4709B50));
        if (pm && *reinterpret_cast<const int32_t*>(pm + 0x34) != 0) return true;
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *fault = true;
        return true;  // can't read -> treat as online
    }
}
DWORD WINAPI VrrOnlineWatch(LPVOID) {
    vrrstart::Guard guard;
    for (;;) {
        Sleep(100);
        bool fault;
        const vrrstart::Act act = guard.Poll(OnlineNow(&fault));
        if (act == vrrstart::Act::Suspend) {
            vrr_enable = 0;
            g_vrrOnlineState = 1;
            Log("VRR: online session detected%s - variable-dt timing suspended (stock timing), will restore when offline", fault ? " (unreadable state)" : "");
        } else if (act == vrrstart::Act::Restore) {
            const uint32_t want = g_vrrUserEnable ? 1u : 0u;
            vrr_enable = want;
            g_vrrOnlineState = 0;
            Log("VRR: back offline - variable-dt timing restored (%s)", want ? "on" : "off as before");
        }
    }
}

// TG watchdog: drops the cap at once when TG is switched off, L1 goes off, VRR is switched off, or the game's presents
// stall for more than 250 ms (loading / no 3D frames: the governor gets no new rate then).
DWORD WINAPI TgWatchdog(LPVOID) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    for (;;) {
        Sleep(100);
        if (!tg_cap) continue;
        bool off = !g_tgEnable || !g_tgL1 || !framewaits::g_l1Enable || !vrr_enable;
        LARGE_INTEGER n;
        QueryPerformanceCounter(&n);
        const int64_t last = s_lastPresent();
        if (!off && (!last || n.QuadPart - last > f.QuadPart / 4)) off = true;
        if (off) {
            tg_cap = 0;
            g_tgLowerSince = 0;
        }
    }
}

// ---- VRR configuration (mirrors ft_vrr_patch.fsx v2 + maxFps / P9) ---------------------------------------------
void ConfigureVrr(uint8_t* nearPage) {
    static const int tiers[3] = {30, 60, 120};
    const int maxFpsCfg = set.maxFps <= 0 ? 1000 : std::max(120, set.maxFps);
    for (int i = 0; i < 3; ++i) {
        int maxF = tiers[i] == 120 ? (maxFpsCfg > 120 ? maxFpsCfg : std::min(120, std::max(1, set.maxF[i])))
                                   : std::min(tiers[i], std::max(1, set.maxF[i]));
        int minF = std::clamp(set.minF[i], 1, maxF);
        vrr_arm[i] = set.arm[i] ? 1u : 0u;
        vrr_cap[i] = (uint32_t)maxF;
        vrr_minNs[i] = 1000000000ull / (uint64_t)maxF;  // shortest interval
        vrr_maxNs[i] = 1000000000ull / (uint64_t)minF;  // longest interval
        Log("VRR tier %3d: armed=%u clamp %d..%d fps, limiter cap %d", tiers[i], vrr_arm[i], minF, maxF, maxF);
    }
    vrr_dtShift = (uint32_t)set.dtSmooth;
    vrr_teArm = (uint32_t)set.timeEffectArm;
    Log("VRR TimeEffectArm=%d: %s (GH #155)", set.timeEffectArm,
        set.timeEffectArm ? "the 120 tier stays real-time while the game's time effect runs" : "the 120 tier runs stock (fixed 1/120 s steps) while the game's time effect runs");
    if (set.dtSmooth) Log("VRR DtSmooth=%d: game dt = EMA of the frame interval (weight 1/%d, GitHub #98)", set.dtSmooth, 1 << set.dtSmooth);
    vrr_floorNs = set.t120Floor ? 1000000000ull / (uint64_t)set.t120Floor : 0;
    vrr_floorHoldNs = (uint64_t)set.t120FloorHoldMs * 1000000ull;
    vrr_floorProbeNs = (uint64_t)set.t120FloorProbeS * 1000000000ull;
    if (set.t120Floor)
        Log("VRR Tier120Floor: below %d fps for %d ms the 120 tier runs as the 60 tier for %d s, then re-measures (GitHub #98)",
            set.t120Floor, set.t120FloorHoldMs, set.t120FloorProbeS);
    // stock-equivalent values until the first P1 frame (tier assumed 60 there; overwritten every frame by caveFps)
    auto nd = reinterpret_cast<ef::NearData*>(nearPage);
    nd->ticks120 = 2;
    nd->ticks60 = 1;
    vrr_tier = 60;
    vrr_capCur = 60;
    vrr_pNear = (uint64_t)(uintptr_t)nearPage;
    vrr_enable = 1;
}

// ---- RealTick (realtick_calc.h) ----
uint8_t* const* s_modeObj = nullptr;  // -> the frame-mode object: +1Ch parity, +1Dh 1 = half-rate mode (the 120 cap)
struct TickStats {                    // written by the game thread only; the log reads differences
    volatile long frames = 0, given = 0, stock = 0;
    volatile double real = 0;
} s_tick;
void TickFrame() {
    static realtick::Track track;
    const uint8_t* m = *s_modeObj;
    if (!vrr_fpsOut || !vrr_rawNs || vrr_tier == 30 || !m) {
        tick_on = 0;  // stock frame: the game's own parity
        track = {};
        return;
    }
    const double sec = (double)std::min(vrr_rawNs, vrr_maxNs[vrr_tier == 120 ? 2 : 1]) / 1e9;
    int stock = 1;
    const realtick::Out o = realtick::Frame(track, m[0x1D] != 0, m[0x1C] != 0, sec, &stock);
    tick_passes = (uint32_t)o.passes;
    tick_off = o.gate ? 0u : 1u;
    tick_on = 1;
    s_tick.frames = s_tick.frames + 1;
    s_tick.given = s_tick.given + o.passes;
    s_tick.stock = s_tick.stock + stock;
    s_tick.real = s_tick.real + sec * 60.0;
}
// All five sites or none. They call one getter (mov rcx,[mode object]; test rcx,rcx; jne ..), which also names the object.
void InstallRealTick(const ef::InstallCtx& c) {
    auto t = c.sites("VRRTICK");
    bool ok = c.allFound(t) && !t.empty();
    uint8_t* getter = nullptr;
    for (size_t i = 0; ok && i < t.size(); ++i) {
        uint8_t* call = t[i]->addr[0] == 0xE8 ? t[i]->addr : t[i]->addr - 7;  // T1 / T2 sit after the call and its test al,al
        uint8_t* to = call[0] == 0xE8 ? call + 5 + *(int32_t*)(call + 1) : nullptr;
        ok = to && c.inModule((uintptr_t)to) && (!getter || getter == to);
        getter = to;
    }
    if (ok) {
        static const uint8_t kTest[] = {0x48, 0x85, 0xC9, 0x0F, 0x85};
        ok = getter[0] == 0x48 && getter[1] == 0x8B && getter[2] == 0x0D && !memcmp(getter + 7, kTest, sizeof kTest);
    }
    if (ok) {
        uint8_t* obj = getter + 7 + *(int32_t*)(getter + 3);
        ok = c.inModule((uintptr_t)obj);
        s_modeObj = reinterpret_cast<uint8_t* const*>(obj);
        tick_getter = (uint64_t)(uintptr_t)getter;
    }
    ok = c.run("VRR real ticks", t, ok);
    if (ok) tick_fn = &TickFrame;
    Log("VRR RealTick=1: shots, shot bursts and object scripts keep real time below the fps cap - %s", ok ? "installed" : "NOT installed (stock)");
}

// VRR: all-or-nothing. Always installed; VRR = 0 leaves the stock timing path (the cave checks vrr_enable).
void InstallVrr(const ef::InstallCtx& c) {
    Log = c.log;
    s_base = c.base;
    s_lastPresent = c.lastPresent;
    s_pacingReady = c.framePacingReady;
    auto v = c.sites("VRR");
    bool ok = c.allFound(v) && c.nearPage;
    if (ok) {  // P8d -> caveGov: remember the stock GetFps call target (site still unpatched here; the AOB pins E8)
        for (Item* it : v)
            if (!strcmp(it->s->id, "P8d") && it->addr[0] == 0xE8) {
                int32_t rel;
                memcpy(&rel, it->addr + 1, 4);
                gov_getFps = (uint64_t)(uintptr_t)(it->addr + 5 + rel);
            }
        gov_fix = (set.govFpsFix && gov_getFps) ? 1u : 0u;
        g_govTrace = set.govTrace != 0;
        if (set.govFpsFix || set.govTrace)
            Log("VRR GovFpsFix=%d GovTrace=%d: frame governor threshold (P8d) uses %s (GetFps RVA %X; GitHub #98)", (int)gov_fix,
                set.govTrace, gov_fix ? "the stock GetFps" : "the tier", gov_getFps ? (unsigned)(gov_getFps - (uint64_t)(uintptr_t)c.base) : 0u);
    }
    if (!c.allFound(v)) Log("VRR: not every site was found - the whole group is skipped (a partial VRR install would run the game at the wrong speed)");
    if (ok && set.stockSites[0]) {  // GitHub #98 bisection: drop listed tick/tier sites so they keep the stock code
        static const char* kStockable[] = {"P3a", "P3b", "P3c", "P3d", "P3e", "P3f", "P3g", "P6", "P8a", "P8b", "P8c", "P8d", "P9"};
        auto listed = [&](const char* id) {
            for (const char* p = set.stockSites; *p;) {
                while (*p == ',' || *p == ' ') ++p;
                const char* e = p;
                while (*e && *e != ',' && *e != ' ') ++e;
                if (e > p && strlen(id) == (size_t)(e - p) && !_strnicmp(id, p, e - p)) return true;
                p = e;
            }
            return false;
        };
        std::vector<Item*> keep;
        std::string left;
        for (Item* it : v) {
            bool stockable = false;
            for (const char* k : kStockable) stockable |= !strcmp(k, it->s->id);
            if (stockable && listed(it->s->id)) { left += it->s->id; left += ' '; continue; }
            keep.push_back(it);
        }
        v.swap(keep);
        Log("VRR StockSites=%s: left stock (GitHub #98 bisection, test only): %s", set.stockSites, left.empty() ? "none" : left.c_str());
    }
    if (ok) {
        ConfigureVrr(c.nearPage);
        // ConfigureVrr sets vrr_enable to 1. A missing FramePacing DLL leaves the caves installed and the switch off.
        g_vrrUserEnable = vrrstart::UserEnable(s_pacingReady, set.vrr != 0) ? 1u : 0u;
        vrr_enable = g_vrrUserEnable;
    }
    // keep the scripts' safe order: data-only users first, P1 (activation) last; written together anyway
    s_vrrDone = c.run("VRR", v, ok);
    if (s_vrrDone && set.vrr && set.menuQuantize) {
        auto m = c.sites("VRRMENU");
        bool mok = c.allFound(m);
        if (mok) {
            uint8_t* a = m[0]->addr;
            uintptr_t callee = (uintptr_t)(a + 5 + *(int32_t*)(a + 1));
            mok = c.inModule(callee);
            if (mok) vrr_getDelta60 = callee;
        }
        c.run("VRR menu quantize (P7)", m, mok);
    }
    if (s_vrrDone && set.vrr && set.holdWindowFix) {
        auto h = c.sites("VRRHOLD");
        bool hok = c.run("VRR hold window (P10)", h, c.allFound(h));
        Log("VRR HoldWindowFix=1: player notice window in real 60 Hz ticks %s (GitHub #98)", hok ? "installed" : "NOT installed");
    }
    if (s_vrrDone && set.realTick) InstallRealTick(c);  // stock ticks while VRR is off, so its live switch works
    if (s_vrrDone) {  // GH #159: P11 is a no-op while vrr_hsOn = 0, so it installs with VRR and the menu switches it live
        auto h = c.sites("VRRHS");
        bool hok = c.allFound(h);
        if (hok) {
            uint8_t* a = h[0]->addr;
            uintptr_t callee = (uintptr_t)(a + 5 + *(int32_t*)(a + 1));
            hok = c.inModule(callee);
            if (hok) hs_callee = callee;
        }
        hok = c.run("VRR hit-stop (P11)", h, hok);
        s_hsDone = hok;
        vrr_hsOn = (hok && set.hitStopFix) ? 1u : 0u;
        Log("VRR HitStopFix=%d: hit-stop timers drain by real time while armed - P11 %s, %s (GH #159, live menu switch)",
            set.hitStopFix, hok ? "installed" : "NOT installed", vrr_hsOn ? "ON" : "OFF");
    }
}
// TG: no site of its own (caveLim reads tg_cap). Available whenever VRR is installed; the ini only sets the start
// state. It never engages without L1 (refused + logged by the governor).
void InstallTg(const ef::InstallCtx& c) {
    g_tgL1 = framewaits::L1State() == efrows::FixState::On;
    g_tgFloor = set.tgFloor;
    g_tgRatioPct = fewcores::EffectiveTgRatioPct(set.tgRatioPct, c.physCores, c.fewCoresMax);
    g_tgEnable = (s_vrrDone && set.tg == 1) ? 1u : 0u;
    if (set.tg && !s_vrrDone) Log("TG: needs VRR installed - not available");
    else if (s_vrrDone) {
        if (g_tgRatioPct != set.tgRatioPct)
            Log("TG: tick governor available (switch %s, floor %d ticks/s, ratio %d %% [clamped from %d %% on %d physical cores])%s",
                g_tgEnable ? "ON" : "off", set.tgFloor, g_tgRatioPct, set.tgRatioPct, c.physCores,
                g_tgL1 ? "" : " - L1 is not installed, so TG will refuse to engage (Proton: L1OnWine = 1)");
        else
            Log("TG: tick governor available (switch %s, floor %d ticks/s, ratio %d %%)%s", g_tgEnable ? "ON" : "off", set.tgFloor,
                g_tgRatioPct, g_tgL1 ? "" : " - L1 is not installed, so TG will refuse to engage (Proton: L1OnWine = 1)");
    }
}
void InstallStart(const ef::InstallCtx&) {
    if (s_vrrDone) {
        if (HANDLE h = CreateThread(nullptr, 0, TgWatchdog, nullptr, 0, nullptr)) CloseHandle(h);
        const vrrstart::Mode vm = vrrstart::StartMode(s_pacingReady, set.vrrOnline);
        vrr_enable = vrrstart::StartEnable(s_pacingReady, set.vrr != 0, set.vrrOnline) ? 1u : 0u;
        if (vm == vrrstart::Mode::NotReady) {
            Log("VRR: Nioh3FramePacing is off or missing - stock timing");
        } else if (vm == vrrstart::Mode::ForcedOff) {
            g_vrrOnlineState = 3;
            Log("VRR: VRROnline = 0 - variable-dt timing forced off (stock timing)");
        } else if (vm == vrrstart::Mode::ForcedOn) {
            g_vrrOnlineState = 2;
            Log("VRR: VRROnline = 1 - forced on, online detection ignored (use at your own risk online)");
        } else {
            Log("VRR: VRROnline = -1 (auto) - suspended while an online session is detected");
            if (HANDLE h = CreateThread(nullptr, 0, VrrOnlineWatch, nullptr, 0, nullptr)) CloseHandle(h);
        }
    }
}

void TickVrr(unsigned sec) {
    if (!tick_fn || sec % 30) return;
    static long f0 = 0, g0 = 0, s0 = 0;
    static double r0 = 0;
    const long f = s_tick.frames, g = s_tick.given, s = s_tick.stock;
    const double r = s_tick.real;
    if (f != f0)
        Log("stats/30s VRR RealTick: %ld frames, game time %.0f ticks, given %ld, the game alone %ld (%.2fx)", f - f0, r - r0, g - g0, s - s0,
            r > r0 ? (s - s0) / (r - r0) : 1.0);
    f0 = f, g0 = g, s0 = s, r0 = r;
}
void TickTg(unsigned sec) {
    if (s_vrrDone && sec % 30 == 0) {
        static long pL1 = 0;
        const long l1 = framewaits::g_l1Count;
        static const char* const kTgSt[] = {"off", "governing", "REFUSED: L1 not active", "VRR not armed",
                                            "nothing to govern (rendered near the cap)"};
        const long st = g_tgState;
        Log("stats/s TG: switch %s, state %s, logic tick cap %u (0 = stock), game ticks %.1f/s vs rendered %.1f/s, "
            "L1 timer sleeps %ld/s", g_tgEnable ? "ON" : "off", kTgSt[st >= 0 && st <= 4 ? st : 0], tg_cap,
            (double)g_tgTicks, (double)g_tgRendered, (l1 - pL1) / 30);
        pL1 = l1;
    }
}

const ef::SwitchRow kTgRow = {"TG", &set.tg, &s_vrrDone, &g_tgEnable};
}  // namespace

bool Installed() { return s_vrrDone; }
void FillRows(efrows::RowHost& h) {
    if (s_vrrDone && s_pacingReady) {  // without FramePacing the row is unavailable and the saved [Patches] VRR is left alone
        h.vrrEnable = reinterpret_cast<volatile uint32_t*>(&vrr_enable);
        h.vrrUserEnable = &g_vrrUserEnable;
        h.vrrOnlineState = &g_vrrOnlineState;
    }
    if (s_hsDone) h.hitStopOn = reinterpret_cast<volatile uint32_t*>(&vrr_hsOn);  // GH #159 HitStopFix live switch
    h.tgCap = reinterpret_cast<volatile uint32_t*>(&tg_cap);
    h.tgState = &g_tgState;
}

const ef::Feature kVRR = {"VRR", &LoadVrr, &InstallVrr, &TickVrr};
const ef::Feature kTG = {"TG", &LoadTg, &InstallTg, &TickTg, nullptr, nullptr, &kTgRow, 1};
const ef::Feature kVRRStart = {"VRRStart", nullptr, &InstallStart};

// Called from the OSD stats tick. Threshold = fps*1000/30 with the value P8d handed over (the game's imul + /30).
extern "C" void GovTraceTick() {
    if (!g_govTrace) return;
    static ULONGLONG last = 0;
    static int32_t prev[3] = {-1, -1, -1};
    static uint32_t prevFps = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - last < 1000) return;
    last = now;
    const uint64_t obj = *(volatile uint64_t*)&gov_obj;
    const uint32_t fps = *(volatile uint32_t*)&gov_fps;
    int32_t v[3];
    if (!obj || !GovRead(obj, v)) return;
    if (!memcmp(v, prev, sizeof(v)) && fps == prevFps) return;
    memcpy(prev, v, sizeof(v));
    prevFps = fps;
    Log("GOV: level %d acc %d thr %d (fps in %u, %s) cooldown %d", v[0], v[1], (int)((int64_t)fps * 1000 / 30), fps,
        gov_fix ? "stock GetFps" : "tier", v[2]);
}

// ---- TG governor (1.6.0). Runs on the Present-hook thread after each osd stats window (~0.5 s) with the rendered
// (real, FG excluded) fps and the engine's ticks/s. Publishes tg_cap, which caveLim applies as the limiter target while
// VRR is armed. Raises at once, lowers only after the target stayed >2 below the cap for 2 s. Never engages without
// L1 (the limiter slack would otherwise be spun, not slept) or without VRR armed (stock dt would slow the game).
void TgOnRates(double rendered, double ticks) {
    g_tgRendered = rendered;
    g_tgTicks = ticks;
    InterlockedExchange(&g_tgSeen, 1);
    const ULONGLONG now = GetTickCount64();
    static const char* const kNames[] = {"off", "governing", "refused - L1 is not active (it must be installed and switched "
                                         "on; under Proton L1OnWine = 1)", "waiting - VRR not armed", "idle - nothing to govern"};
    auto put = [&](long st, uint32_t cap) {
        tg_cap = cap;
        const long old = InterlockedExchange(&g_tgState, st);
        if (old != st) Log("TG: %s%s", kNames[st], st == 1 ? "" : " (logic ticks: stock limiter)");
    };
    if (!g_tgEnable) { g_tgLowerSince = 0; put(0, 0); return; }
    if (!g_tgL1 || !framewaits::g_l1Enable) { g_tgLowerSince = 0; put(2, 0); return; }
    if (!vrr_enable || !vrr_fpsOut) { g_tgLowerSince = 0; put(3, 0); return; }
    const int cap = (int)vrr_capCur;
    const int idx = vrr_tier == 30 ? 0 : vrr_tier == 120 ? 2 : 1;
    const int minF = vrr_maxNs[idx] ? (int)((1000000000ull + vrr_maxNs[idx] - 1) / vrr_maxNs[idx]) : 24;
    const int floorT = std::max(g_tgFloor, minF + 1);  // stay inside the VRR clamp (tier 60: 24 -> floor 30)
    int target = fewcores::TgTarget(rendered, g_tgRatioPct, g_tgRatioPct <= 105 ? 1 : 2, floorT);
    if (rendered < 1.0 || target >= cap) { g_tgLowerSince = 0; put(4, 0); return; }
    const int cur = tg_cap ? (int)tg_cap : cap;
    int next = cur;
    if (target > cur) {
        next = target;
        g_tgLowerSince = 0;
    } else if (target + 2 < cur) {
        if (!g_tgLowerSince) g_tgLowerSince = now;
        else if (now - g_tgLowerSince >= 2000) { next = target; g_tgLowerSince = 0; }
    } else {
        g_tgLowerSince = 0;
    }
    if (next >= cap) put(4, 0);
    else put(1, (uint32_t)next);
}
void TgRatesLost() {
    g_tgEnable = 0;
    tg_cap = 0;
}

}  // namespace vrr
