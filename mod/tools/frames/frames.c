// Nioh3Frames.dll - the Frames tool (service "frames", shared/abi/frames_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Frames, Tool=1): no settings, no tab, no [Mods] switch. One owner of the frame probe hook 2B4A3C and of the
// Ki pulse flag test 2362ED7 for the whole process; replaces the copies that lived in the Frame Meter DLL and were reached through
// Training or the meter host election (meterhost, deleted). Users bind the table in their Nioh3Mod_Init and say what they need.
//  - Hooks go in lazily, on the game thread, on the first need (tick from Core v4 tick_add). Each site is found by byte pattern
//    (Grva) and claimed in Core's hook ledger first; a miss or a refused claim leaves its caps bit clear.
//  - Boss slots come from the "bosses" service (slots(): spawned, registered and native HUD bosses, alive only) and keep fixed letters
//    (frames_calc.h). Without the bosses service only the player is tracked.
//  - At need 0 everything stays installed and idles (never unhook; hookchain.h).
#define N3_FRAMES_TOOL
#define N3T_SLOTS 26
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "../../common/gamerva.h"
#include "../../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Frames"
#include "../../common/mod_base.h"
#include "../../common/addr_ahead.h"
#include "../../common/game_readers.h"
#include "../../shared/pattern_skip.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/frames_abi.h"
#include "../../shared/abi/bosses_abi.h"
#include "frames_calc.h"

static const Nioh3CoreApi* g_core;
static volatile uint32_t g_fr_want;  // OR of every user's need (N3FR_NEED_*)
static uint64_t g_fr_slot_act[N3T_SLOTS]; static uint32_t g_fr_slot_chr[N3T_SLOTS];

// Core's hook ledger: claim before writing a game byte (README-tools.md). No v4 Core: nobody else can claim, patch as before.
static int FrClaim(uintptr_t site, uint32_t len, const char* what) {
    if (!NIOH3_CORE_HAS_V4(g_core) || !g_core->hook_claim) return 1;
    if (g_core->hook_claim(site, len, "Frames")) return 1;
    const char* o = g_core->hook_owner ? g_core->hook_owner(site) : 0;
    Log("FRAMES: %s is held by %s; not patched (the probe stays off)", what, o ? o : "another owner");
    return 0;
}

#include "frames_probe.h"  // g_fp, g_fpw, g_fp_gms, g_fp_frame, FpLock / FpUnlock, FpInstall, FpTick (moved from frame_meter/frame_probe_game.h)
#include "../../shared/n3abort.h"

// ---- Ki pulse flag test 2362ED7 (moved from frame_meter_game.h FmFlagInstall): counts the tests, keeps the last 8 objects ----
static N3FrKiFlag g_kp_flag;
static int g_kp_flag_hooked;  // 0 not tried, 1 on, 2 off
static inline __attribute__((always_inline)) void FmFlagStub(uint8_t* stub, uint8_t* site, const uint8_t* pro) {
    int at; int je_at, rel;
    at = 0;
    stub[at++] = 0x49; stub[at++] = 0xBA; *(uint64_t*)(stub + at) = (uint64_t)&g_kp_flag; at += 8;
    stub[at++] = 0xB8; *(uint32_t*)(stub + at) = 1; at += 4;
    stub[at++] = 0xF0; stub[at++] = 0x41; stub[at++] = 0x0F; stub[at++] = 0xC1; stub[at++] = 0x02;
    stub[at++] = 0x83; stub[at++] = 0xE0; stub[at++] = 0x07;
    stub[at++] = 0xC1; stub[at++] = 0xE0; stub[at++] = 0x04;
    stub[at++] = 0x83; stub[at++] = 0xC0; stub[at++] = 0x08;
    stub[at++] = 0x4D; stub[at++] = 0x89; stub[at++] = 0x34; stub[at++] = 0x02;
    stub[at++] = 0x45; stub[at++] = 0x8B; stub[at++] = 0x9E; *(uint32_t*)(stub + at) = 0x13C; at += 4;
    stub[at++] = 0x45; stub[at++] = 0x89; stub[at++] = 0x5C; stub[at++] = 0x02; stub[at++] = 0x08;
    memcpy(stub + at, pro, 11); at += 11;
    je_at = at;
    stub[at++] = 0x0F; stub[at++] = 0x84; *(uint32_t*)(stub + at) = 0; at += 4;
    stub[at++] = 0xFF; stub[at++] = 0x25; *(uint32_t*)(stub + at) = 0; at += 4;
    *(uint64_t*)(stub + at) = (uint64_t)(site + 17); at += 8;
    rel = at - (je_at + 6);
    *(uint32_t*)(stub + je_at + 2) = (uint32_t)rel;
    stub[at++] = 0xFF; stub[at++] = 0x25; *(uint32_t*)(stub + at) = 0; at += 4;
    *(uint64_t*)(stub + at) = (uint64_t)(site + 17 + *(int32_t*)(site + 13)); at += 8;  // je target from the verified je rel32 (#194914)
}
static inline __attribute__((always_inline)) int FmFlagPatch(uint8_t* site, uint8_t* stub) {
    N3Page pg;
    if (!N3PageOpen(&pg, site, 17, PAGE_EXECUTE_READWRITE)) return 0;
    site[0] = 0xFF; site[1] = 0x25; *(uint32_t*)(site + 2) = 0;
    *(uint64_t*)(site + 6) = (uint64_t)stub;
    site[14] = 0x90; site[15] = 0x90; site[16] = 0x90;
    N3PageClose(&pg);
    FlushInstructionCache(GetCurrentProcess(), site, 17);
    return 1;
}
static void FrKiFlagInstall(void) {
    static const uint8_t pro[13] = {
        0x41,0xF7,0x86,0x3C,0x01,0x00,0x00,0x00,0x20,0x00,0x00,
        0x0F,0x84};  // +13..+16 = je rel32 (0x24E v2.02, 0x27D DLC2; decoded dynamically in FmFlagStub)
    if (g_kp_flag_hooked) return;
    const uint32_t rva = Grva(0x2362ED7);
    uint8_t* site = (uint8_t*)(B + rva);
    if (!rva || memcmp(site, pro, sizeof pro)) {
        g_kp_flag_hooked = 2;
        Log("KIFLAG hook 2362ED7: bytes differ, off (not on this game version)"); PSkip_Off("Frames", "KIFLAG hook 2362ED7", NULL);
        return;
    }
    if (!FrClaim((uintptr_t)site, 17, "2362ED7")) { g_kp_flag_hooked = 2; return; }
    uint8_t* stub = (uint8_t*)VirtualAlloc(0, 160, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) { g_kp_flag_hooked = 2; Log("KIFLAG hook: no stub page"); return; }
    FmFlagStub(stub, site, pro);
    if (!FmFlagPatch(site, stub)) { g_kp_flag_hooked = 2; Log("KIFLAG hook: page not writable, off"); return; }
    g_kp_flag_hooked = 1;
    Log("KIFLAG hook 2362ED7 on (counts the pulse-object +0x13C bit 0x2000 test; read only)");
}

// ---- needs ----
static FrNeeds g_fr_needs; static SRWLOCK g_fr_needs_lock = SRWLOCK_INIT;
static int g_fr_tick;  // Core tick handle
static void FrTickFn(void* ctx);
static uint32_t FrCapsNow(void) {
    uint32_t c = 0;
    if (g_fp_hooked == 1) c |= N3FR_CAP_PROBE;
    if (g_kp_flag_hooked == 1) c |= N3FR_CAP_KIFLAG;
    if (N3SvcGet(g_core, N3_BOSSES_SVC, 1)) c |= N3FR_CAP_BOSSES;
    return c;
}
static uint32_t FrNeedApi(const char* owner, uint32_t flags) {
    AcquireSRWLockExclusive(&g_fr_needs_lock);
    const int ok = FrNeedSet(&g_fr_needs, owner, flags);
    const uint32_t was = g_fr_want, now = FrNeedAll(&g_fr_needs);
    InterlockedExchange((volatile LONG*)&g_fr_want, (LONG)now);
    ReleaseSRWLockExclusive(&g_fr_needs_lock);
    if (!ok) Log("FRAMES: need from %s refused (table full)", owner ? owner : "?");
    else Log("FRAMES: %s needs 0x%X (all users 0x%X -> 0x%X)", owner, flags, was, now);
    if ((now & N3FR_NEED_BOSSES) != (was & N3FR_NEED_BOSSES) && NIOH3_CORE_HAS_V4(g_core)) {
        if (now & N3FR_NEED_BOSSES) g_core->svc_acquire(N3_BOSSES_SVC, "Frames"); else g_core->svc_release(N3_BOSSES_SVC, "Frames");
    }
    static volatile LONG said;
    if (now && !N3SvcGet(g_core, N3_BOSSES_SVC, 1) && InterlockedExchange(&said, 1) == 0) Log("FRAMES: no 'bosses' service (Bosses tool missing): no boss rows");
    if (now && !g_fr_tick && NIOH3_CORE_HAS_V4(g_core) && g_core->tick_add) {
        static volatile LONG once;
        if (InterlockedExchange(&once, 1) == 0) {
            g_fr_tick = GrTickAdd(g_core->tick_add, -100, FrTickFn, 0, 0, "Frames");  // before the users' own ticks: their feeds see this frame
            Log("FRAMES: Core tick %s (handle %d)", g_fr_tick ? "on" : "refused", g_fr_tick);
        }
    }
    return FrCapsNow();
}

// ---- who holds the fight (N3FR_CLOCK_*) ----
static FrNeeds g_fr_clock; static SRWLOCK g_fr_clock_lock = SRWLOCK_INIT; static volatile LONG g_fr_clock_now;
static int FrClockHold(const char* owner, int state) {
    AcquireSRWLockExclusive(&g_fr_clock_lock);
    const int ok = FrNeedSet(&g_fr_clock, owner, (uint32_t)state & (N3FR_CLOCK_FROZEN | N3FR_CLOCK_STEP));
    InterlockedExchange(&g_fr_clock_now, (LONG)FrNeedAll(&g_fr_clock));
    ReleaseSRWLockExclusive(&g_fr_clock_lock);
    if (!ok) Log("FRAMES: clock hold from %s refused", owner ? owner : "?");
    return ok;
}
static int FrClockState(void) { return (int)g_fr_clock_now; }

// ---- feeds ----
static FrFeeds g_fr_feeds; static CRITICAL_SECTION g_fr_feeds_cs;
typedef struct { N3FrFeedFn fn; void* ctx; volatile long* gate; char owner[16]; int off; } FrFeedUser;  // off = the handle that faulted
static FrFeedUser g_fr_feed[FR_FEEDS];  // [FrFeedPlace(handle)]
static int FrFeedAddApi(int order, N3FrFeedFn fn, void* ctx, volatile long* gate, const char* owner) {
    if (!fn) return 0;
    EnterCriticalSection(&g_fr_feeds_cs);
    const int h = FrFeedAdd(&g_fr_feeds, order);
    if (h) { FrFeedUser* u = &g_fr_feed[FrFeedPlace(h)]; u->fn = fn; u->ctx = ctx; u->gate = gate; u->off = 0; snprintf(u->owner, sizeof u->owner, "%s", owner ? owner : "?"); }
    LeaveCriticalSection(&g_fr_feeds_cs);
    Log("FRAMES: feed %s order %d -> handle %d", owner ? owner : "?", order, h);
    return h;
}
static void FrFeedRemoveApi(int handle) { EnterCriticalSection(&g_fr_feeds_cs); FrFeedRemove(&g_fr_feeds, handle); LeaveCriticalSection(&g_fr_feeds_cs); }
static void FrRunFeeds(double gdt) {
    int order[FR_FEEDS], n; FrFeedUser now[FR_FEEDS];  // copies: another thread may give a place to a new feed meanwhile
    EnterCriticalSection(&g_fr_feeds_cs);
    n = FrFeedOrder(&g_fr_feeds, order);
    for (int i = 0; i < n; ++i) now[i] = g_fr_feed[FrFeedPlace(order[i])];
    LeaveCriticalSection(&g_fr_feeds_cs);
    for (int i = 0; i < n; ++i) {
        const FrFeedUser* u = &now[i];
        if (u->off == order[i] || (u->gate && !*u->gate)) continue;
        __try { u->fn(u->ctx, gdt); }
        __except (EXCEPTION_EXECUTE_HANDLER) { g_fr_feed[FrFeedPlace(order[i])].off = order[i]; Log("FRAMES: feed of %s faulted (%08lX): that feed is off for this session", u->owner, GetExceptionCode()); }
    }
}

// ---- boss letters from the bosses service ----
static FrLetters g_fr_letters;
static void FrSlotsTick(void) {
    const N3BossesApi* bs = (g_fr_want & N3FR_NEED_BOSSES) ? (const N3BossesApi*)N3SvcGet(g_core, N3_BOSSES_SVC, 1) : 0;
    N3BossInfo rows[64]; int32_t ids[64]; uint64_t act[64]; uint32_t chr[64]; int out[64], n = 0;
    if (bs && bs->slots) {
        for (int i = 0; i < 64; ++i) rows[i].size = sizeof rows[i];
        int k = 0; __try { k = bs->slots(rows, 64); } __except (EXCEPTION_EXECUTE_HANDLER) { k = 0; }
        for (int i = 0; i < k && i < 64; ++i) if (rows[i].state == N3_BS_ALIVE && rows[i].actor) { ids[n] = rows[i].slot; act[n] = rows[i].actor; chr[n] = rows[i].chr; ++n; }
    }
    FrLettersStep(&g_fr_letters, ids, n, out);
    uint64_t na[N3T_SLOTS]; uint32_t nc[N3T_SLOTS]; memset(na, 0, sizeof na); memset(nc, 0, sizeof nc);
    for (int i = 0; i < n; ++i) if (out[i] >= 0 && !na[out[i]]) { na[out[i]] = act[i]; nc[out[i]] = chr[i]; }
    // the bosses list is one tick old: an actor that left since then must not reach the probe or a meter (they call game functions on it)
    uint64_t live[1024]; const int nl = n ? Actors(live, 1024) : 0;
    FrDropGone(na, nc, N3T_SLOTS, live, nl);
    memcpy(g_fr_slot_act, na, sizeof na); memcpy(g_fr_slot_chr, nc, sizeof nc);
}

static void FrTickFn(void* ctx) {
    (void)ctx;
    const uint32_t want = g_fr_want;
    if (!want) return;
    { static volatile LONG first; if (InterlockedIncrement(&first) == 1) Log("FRAMES: first game-thread tick (thread %lu)", GetCurrentThreadId()); }
    if ((want & N3FR_NEED_KIFLAG) && !g_kp_flag_hooked) FrKiFlagInstall();
    FrSlotsTick();
    __try { FpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { FpUnlock(); }
}
static int FrLockApi(void) { return FpLock(); }
static void FrUnlockApi(void) { FpUnlock(); }
static void FrLogSet(int on) { g_cfg_fp = on ? 1 : 0; }

static N3FramesApi g_fr_api;
static void FrFill(void) {
    N3FramesApi* a = &g_fr_api;
    a->hdr.size = sizeof *a; a->hdr.version = N3_FRAMES_VERSION;
    a->fp_stride = sizeof(FmSlot); a->fpw_stride = sizeof(FmWin);
    a->caps_now = FrCapsNow; a->need = FrNeedApi;
    a->feed_add = FrFeedAddApi; a->feed_remove = FrFeedRemoveApi;
    a->fp = g_fp; a->fpw = g_fpw; a->gms = &g_fp_gms; a->frame = &g_fp_frame;
    a->slot_actor = g_fr_slot_act; a->slot_chr = g_fr_slot_chr;
    a->lock = FrLockApi; a->unlock = FrUnlockApi;
    a->ki_flag = &g_kp_flag;
    a->log_set = FrLogSet;
    a->clock_hold = FrClockHold; a->clock_state = FrClockState;
}

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Frames", Log);
    GrAheadStart("Frames");  // no game code search on a game thread later
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api)) { Log("FRAMES: Core v4 is not loaded (old Nioh3Core.dll): the frames service is not published; meters get no frame data"); return 1; }
    const int ok = api->svc_publish(N3_FRAMES_SVC, N3_FRAMES_VERSION, &g_fr_api, sizeof g_fr_api, "Frames");
    Log("FRAMES: service \"%s\" v%d %s", N3_FRAMES_SVC, N3_FRAMES_VERSION, ok ? "published" : "refused (another owner holds the name)");
    return ok ? 7 : 1;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        InitializeCriticalSection(&g_fr_feeds_cs);
        B = (uintptr_t)GetModuleHandleA(0);
        N3P_EngineExeA(g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        FrFill();
        Log("Nioh3Frames loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
