// combat_turns_hook.h - the game asks combat_turns.h whether an enemy of a run has to wait. The question's body (A83D4, by pattern) is Enemy AI's to hook; this tool takes its
// two callers instead: the call and the tail jump that lead to it. They have no pattern of their own but are the only two places in the game's code that point there (all
// dumps: tests/run_turns_test.py), so they are looked up by that. Whatever stands at A83D4, stock or Enemy AI's, is asked first. Not found = enemies take turns as the game has it.
#pragma once
#if __has_include("combat_mind.h")  // Enemy AI may play the enemies of a run itself (MindRuns): then this rule stands aside, or two limits would cancel each other's calls
#include "combat_mind.h"
#define TN_ASIDE() MindRuns()
#else
#define TN_ASIDE() 0
#endif
typedef uint8_t (*TnFn)(uint64_t, uint8_t);
static TnFn g_tn_before; static volatile LONG g_tn_state;  // 0 not tried, 1 in, -1 not on this version
static uint8_t TnAsked(uint64_t brain, uint8_t others) {
    const uint8_t b = g_tn_before(brain, others);
    return others && g_tn_cap > 0 && g_rn_on && !TN_ASIDE() ? (uint8_t)TnAnswer(b, brain, GetTickCount64()) : b;
}
static void TnPublish(void* ctx, uintptr_t prev) { (void)ctx; (void)prev; }
static __attribute__((noinline)) int TnCallers(uint64_t to, uint8_t** call, uint8_t** jump) {  // 1 = exactly one of each
    int nc = 0, nj = 0;
    __try {
        for (int s = 0; s < g_gr_nexec; ++s) for (const uint8_t *p = g_gr_exec[s].p, *e = p + g_gr_exec[s].n; p + 5 <= e; ++p) {
            if (*p != 0xE8 && *p != 0xE9) continue;
            if ((uint64_t)(p + 5) + (uint64_t)(int64_t)*(const int32_t*)(p + 1) != to) continue;
            if (*p == 0xE8) { ++nc; *call = (uint8_t*)p; } else { ++nj; *jump = (uint8_t*)p; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return nc == 1 && nj == 1;
}
static int TnInstall(void) {
    static SRWLOCK lock = SRWLOCK_INIT;
    if (g_tn_state || !g_cb_ready) return g_tn_state == 1;
    AcquireSRWLockExclusive(&lock);
    if (!g_tn_state) {
        const uint32_t rva = Grva(0xA83D4); uint8_t *call = 0, *jump = 0, *stub = 0; int ok = 0; const uint64_t d = (uint64_t)TnAsked;
        if (rva && TnCallers(B + rva, &call, &jump) && CbClaim((uintptr_t)call, 5, "the turns of a run") && CbClaim((uintptr_t)jump, 5, "the turns of a run") && (stub = CbNear(call)) != 0) {
            uint8_t was[5], now[5]; uintptr_t prev = 0;
            stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &d, 8); FlushInstructionCache(GetCurrentProcess(), stub, 16);
            g_tn_before = (TnFn)(B + rva); MemoryBarrier();
            ok = HcChainCall(call, (uintptr_t)stub, TnPublish, 0, &prev) == HC_OK;
            memcpy(was, jump, 5);
            if (ok && !(was[0] == 0xE9 && HcRel32(jump, (uintptr_t)stub, 0xE9, now) && HcSwap(jump, was, now, 5) == HC_OK)) Log("RUN TURNS: the second way to the question stays stock");
        }
        InterlockedExchange(&g_tn_state, ok ? 1 : -1);
        Log(ok ? "RUN TURNS in: the enemies of a run ask here whether they have to wait" : "RUN TURNS: not found on this game version, enemies take turns as the game has it");
    }
    ReleaseSRWLockExclusive(&lock);
    return g_tn_state == 1;
}
static int CbRunAttackers(const char* owner, int n) {  // v8
    AcquireSRWLockShared(&g_rn_lock);
    const int mine = owner && !strncmp(g_rn.owner, owner, sizeof g_rn.owner - 1) && RnLive(g_rn_lease, GetTickCount64());
    ReleaseSRWLockShared(&g_rn_lock);
    if (!mine) return 0;
    const int in = n > 0 ? TnInstall() : g_tn_state == 1, cap = N3RnClamp(n, 0, N3TN_MOST);
    if (in && InterlockedExchange(&g_tn_cap, cap) != cap) Log("RUN TURNS: %d of the run's enemies may attack at the same time", cap);
    return in;
}
