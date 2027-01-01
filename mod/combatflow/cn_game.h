// cn_game.h - Live Attack Cancel hooks & state (Dodge, Mist, Block + Hotkey + cancel.asi conflict guard).
// Extracted cleanly from mod/cancel/cancel.c to run inside Combat Flow (Nioh3CombatFlow.dll).
#ifndef N3_CN_GAME_H
#define N3_CN_GAME_H
#include "cn_calc.h"
#include "cn_sites.h"

#define CN_SEC "Cancel"
typedef uint8_t (*CnCondFn)(uint64_t ctrl, const uint16_t* key);
typedef uint8_t (*CnButtonFn)(uint64_t ctrl, const uint16_t* key);
typedef int (*CnKeepFn)(uint64_t ctrl, const uint16_t* key, uint8_t slot);

static const uint8_t* g_cn_scan;
static uint64_t* g_cn_table;
static volatile LONG g_cn_places;       // 0 searching, 1 found, -1 not found
static volatile LONG g_cn_mist;         // 1 = what Mist needs on top was found too
static const uint8_t* g_cn_next;        // where the game follows an action that is no move itself
static volatile LONG g_cn_module;       // 1 = cancel.asi is loaded

static CnCondFn g_cn_cond;
static CnKeepFn g_cn_keep;
static int g_cn_hook;                   // tick only: 0 not yet, 1 in, -1 refused

static volatile LONG g_cn_act;          // CnMask allowed right now, 0 = none
static volatile uint64_t g_cn_player;
static volatile LONG g_cn_count[CN_KINDS];
static volatile LONG g_cn_mask;
static int g_cn_paused;
static volatile LONG g_cn_state = CNS_WAIT;

// game thread only: the key let through last, and the Mist or guard let through last with the move it broke off
static const uint16_t* g_cn_let;
static uint32_t g_cn_branch, g_cn_from;

static inline int CnMine(uint64_t ctrl, const void* from, unsigned ret) {
    return g_cn_act && from == (const void*)(g_cn_scan + ret) &&
           g_cn_player && *(volatile uint64_t*)(ctrl + CN_CHR) == g_cn_player && MtModOn();
}
static __attribute__((noinline)) int CnNinja(void) {  // the style the player is in now
    int32_t style = 0;
    __try {
        const uint64_t pc = *(const volatile uint64_t*)(g_cn_player + 0x3A0);
        if (pc) style = *(const volatile int32_t*)(pc + 0x2470);
    } __except (EXCEPTION_EXECUTE_HANDLER) { style = 0; }
    return style == 1;
}
// An attack plays and there is Ki left (cn_calc.h)
static __attribute__((noinline)) int CnAttacking(uint64_t ctrl) {
    __try {
        const uint64_t move = *(const volatile uint64_t*)(ctrl + CN_MOVE), st = *(const volatile uint64_t*)(g_cn_player + CN_STATUS);
        const uint64_t row = move ? *(const volatile uint64_t*)(move + CN_ROW) : 0;
        return row && st && CnAttack(*(const volatile uint8_t*)(row + CN_ROW_BACK), *(const volatile float*)(st + CN_KI));
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// The Mist this mod let through is being started, and the game asks which of its keys it is to be
static inline int CnMistNext(uint64_t ctrl, const void* from) {
    return g_cn_let && *g_cn_let == CN_ACT_PULSE && from == (const void*)(g_cn_next + CN_NEXT_RET) &&
           *(const uint16_t* const*)(ctrl + CN_STARTED) == g_cn_let && g_cn_player && *(volatile uint64_t*)(ctrl + CN_CHR) == g_cn_player;
}
#ifdef CN_MIST_LOG
// Test build only: what each Mist press met. Reads only. At most 5 lines per press, 600 in all.
static __attribute__((noinline)) void CnMistSay(uint64_t ctrl, const uint16_t* key, const void* from, const char* what) {
    static DWORD last; static int inPress, all; static const char* was;
    const DWORD now = GetTickCount();
    if (now - last > 400) { inPress = 0; was = 0; }
    last = now;
    if (all >= 600 || inPress >= 5 || (was == what && inPress >= 2)) return;
    was = what; ++inPress; ++all;
    __try {
        const uint64_t move = *(const volatile uint64_t*)(ctrl + CN_MOVE), st = *(const volatile uint64_t*)(g_cn_player + CN_STATUS), row = move ? *(const volatile uint64_t*)(move + CN_ROW) : 0;
        const uint8_t* const k = (const uint8_t*)key; const volatile float* const f = (const volatile float*)(st + 0x98);
        typedef uint8_t (*Cond)(uint64_t, uint32_t, const uint16_t*, uint8_t);
        const Cond c = (Cond)(uintptr_t)g_cn_table[0x138 / 8];
        char conds[160]; int n = 0;
        for (int i = 0; i < 5; ++i) if (key[0x10 + i] <= 0x65C) n += snprintf(conds + n, sizeof conds - n, " %X%s=%d", key[0x10 + i], k[0x2A] >> i & 1 ? "(not)" : "", c(ctrl, key[0x10 + i], key, (uint8_t)i));
        Log("MISTLOG %s | key %u kind %d in move %u t %.1f from +%llX | asked:%s | ground %d, gives back %d, opens at %d | Ki %.1f/%.1f to win back %.1f window %.1f/%.1f after %.1f/%.1f stored %.1f debt %.1f flags %d %d %d | let %d style %d act %ld found %ld",
            what, *key, (int8_t)k[0x19], move ? *(const volatile uint32_t*)move : 0, *(const volatile float*)(ctrl + 0x60), (unsigned long long)((uintptr_t)from - B), n ? conds : " nothing",
            c(ctrl, CN_COND_GROUND, key, 0), row ? *(const volatile uint8_t*)(row + CN_ROW_BACK) : -1, row ? *(const volatile int16_t*)(row + 0x120) : -1,
            f[5], f[6], f[0x5C / 4], f[0x70 / 4], f[0x74 / 4], f[0x78 / 4], f[0x7C / 4], f[0x58 / 4], f[0x60 / 4], *(const volatile uint8_t*)(st + 0x11A), *(const volatile uint8_t*)(st + 0x11B), *(const volatile uint8_t*)(st + 0x11C),
            g_cn_let != 0, CnNinja(), g_cn_act, g_cn_mist);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("MISTLOG %s: could not be read", what); }
}
#define CN_SAY(what) CnMistSay(ctrl, key, from, what)
#else
#define CN_SAY(what) ((void)0)
#endif
// The game said no to this key. 1 = only because it is too early. The guard has to be pressed now: one held since before the attack is none.
static int CnOnlyTime(uint64_t ctrl, const uint16_t* key) {
    uint8_t k[CN_KEY_SIZE];
    memcpy(k, key, sizeof k);
    if (!CnLiftTime(k) || (*key == CN_ACT_PULSE && !g_cn_mist)) return 0;
    if (!g_cn_cond(ctrl, (const uint16_t*)k) &&
        (*key != CN_ACT_PULSE || !CnLiftWindow(k) || !CnAttacking(ctrl) || !g_cn_cond(ctrl, (const uint16_t*)k))) return 0;
    if (*key == CN_ACT_DODGE || *key == CN_ACT_PULSE || k[0x16]) return 1;
    k[0x16] = 1;
    return ((CnButtonFn)(uintptr_t)g_cn_table[CN_SLOT_BUTTON / 8])(ctrl, (const uint16_t*)k) != 0;
}
static __attribute__((noinline)) uint8_t CnCondHook(uint64_t ctrl, const uint16_t* key) {
    const void* const from = __builtin_return_address(0);
    const uint8_t r = g_cn_cond(ctrl, key);
    if (CnMistNext(ctrl, from)) {  // the plain Mist, no skill and no attack
        const int own = r && CnOwnKey((const uint8_t*)key);
        if (own) CN_SAY("goes on to this move");
        return (uint8_t)own;
    }
    if (!CnMine(ctrl, from, CN_RET1)) {
#ifdef CN_MIST_LOG
        if (*key == CN_ACT_PULSE && (g_cn_mask & 1 << CN_MIST) && g_cn_player && *(volatile uint64_t*)(ctrl + CN_CHR) == g_cn_player) CN_SAY(r ? "game says yes, other place" : "asked at another place, or Cancel is not on");
#endif
        return r;
    }
    const uint32_t* const at = *(const uint32_t* const*)(ctrl + CN_MOVE);
    const uint32_t move = at ? *at : 0xFFFF;
    g_cn_let = 0;
    if (g_cn_branch) {
        if (move == g_cn_branch) return r && CnOwnKey((const uint8_t*)key);
        if (move != g_cn_from || (r && *key == g_cn_branch)) g_cn_branch = 0;  // it is over, or the game itself says yes by now
    }
    if (r) { if (*key == CN_ACT_PULSE) CN_SAY("the game itself says yes"); return r; }
    const int ninja = CnNinja();
    if (!CnWants(*key, ninja, (unsigned)g_cn_act) || !CnOnlyTime(ctrl, key)) {
        if (*key == CN_ACT_PULSE && (g_cn_act & 1 << CN_MIST)) CN_SAY("REFUSED");
        return 0;
    }
    if (*key == CN_ACT_PULSE) CN_SAY("LET THROUGH");
    g_cn_branch = *key == CN_ACT_DODGE ? 0 : *key;
    g_cn_from = move;
    g_cn_let = key;
    InterlockedIncrement(&g_cn_count[CnKind(*key, ninja)]);
    return 1;
}
static __attribute__((noinline)) int CnKeepHook(uint64_t ctrl, const uint16_t* key, uint8_t slot) {
    if (key == g_cn_let && CnMine(ctrl, __builtin_return_address(0), CN_RET2)) return 1;
    return g_cn_keep(ctrl, key, slot);
}

static __attribute__((noinline)) uint64_t* CnTable(uint64_t cond, uint64_t keep, int* n) {
    const IMAGE_NT_HEADERS64* nt = GrNt();
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    uint64_t* hit = 0;
    *n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const DWORD c = s[i].Characteristics;
        if (c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE) || !(c & IMAGE_SCN_MEM_READ)) continue;
        const uint8_t* const at = (const uint8_t*)(B + s[i].VirtualAddress);
        const size_t size = s[i].Misc.VirtualSize;
        __try {
            for (size_t o = CN_SLOT_COND; o + 8 <= size; o += 8)
                if (*(const uint64_t*)(at + o) == cond && *(const uint64_t*)(at + o - CN_SLOT_COND + CN_SLOT_KEEP) == keep) {
                    hit = (uint64_t*)(at + o - CN_SLOT_COND);
                    ++*n;
                }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return hit;
}
static const uint8_t* CnOne(const char* pat) {
    GrPat p; const uint8_t* at = 0;
    return GrParse(pat, &p) && GrScan(&p, &at) == 1 ? at : 0;
}
static int CnFind(const char** bad) {
    const uint8_t *const scan = CnOne(CN_SCAN), *const cond = CnOne(CN_COND), *const keep = CnOne(CN_KEEP);
    if (!scan || memcmp(scan - CN_SCAN_AT + CN_BUTTON, "\xFF\x90\x20\x01\0\0", 6)) { *bad = "key scan"; return 0; }
    if (!CnOne(CN_MOVES)) { *bad = "move of the key scan"; return 0; }
    if (!cond) { *bad = "key conditions"; return 0; }
    if (!keep) { *bad = "key kept for later"; return 0; }
    int n;
    uint64_t* const t = CnTable((uint64_t)(uintptr_t)cond, (uint64_t)(uintptr_t)keep, &n);
    if (n != 1) { *bad = "controller table"; return 0; }
    g_cn_scan = scan - CN_SCAN_AT;
    g_cn_table = t;
    return 1;
}

static int CnFindMist(const char** bad) {  // after CnFind
    const uint8_t* const next = CnOne(CN_NEXT);
    if (!next || !CnOne(CN_FIRST)) { *bad = "start of a key"; return 0; }
    if (!CnOne(CN_OPENS) || !CnOne(CN_POOL) || !CnOne(CN_WIN)) { *bad = "Ki window"; return 0; }
    g_cn_next = next;
    MemoryBarrier();
    InterlockedExchange(&g_cn_mist, 1);
    return 1;
}

static int CnSwapSlot(unsigned slot, void* hook) {
    uint64_t* const at = g_cn_table + slot / 8;
    const uint64_t old = *at, to = (uint64_t)(uintptr_t)hook;
    return HcSwap((uint8_t*)at, (const uint8_t*)&old, (const uint8_t*)&to, 8) == HC_OK;
}
static int CnHook(const char* owner) {
    uint64_t* const c = g_cn_table + CN_SLOT_COND / 8;
    uint64_t* const k = g_cn_table + CN_SLOT_KEEP / 8;
    if (g_mt_core->hook_claim && (!g_mt_core->hook_claim((uintptr_t)c, 8, owner) || !g_mt_core->hook_claim((uintptr_t)k, 8, owner))) {
        Log("CANCEL: another mod owns the controller table: nothing changed");
        return -1;
    }
    g_cn_cond = (CnCondFn)(uintptr_t)*c;
    g_cn_keep = (CnKeepFn)(uintptr_t)*k;
    MemoryBarrier();
    if (!CnSwapSlot(CN_SLOT_KEEP, (void*)CnKeepHook)) { Log("CANCEL: controller table could not be changed"); return -1; }
    if (!CnSwapSlot(CN_SLOT_COND, (void*)CnCondHook)) {
        CnSwapSlot(CN_SLOT_KEEP, (void*)(uintptr_t)g_cn_keep);
        Log("CANCEL: controller table could not be changed");
        return -1;
    }
    Log("CANCEL: hooked");
    return 1;
}

static void CnSay(const char* text) {
    const N3OverlayApi* ov = (const N3OverlayApi*)MtSvc(N3_OVERLAY_SVC, 1);
    if (ov && N3_SVC_HAS(ov, N3OverlayApi, toast) && ov->toast) ov->toast(text, RGB(0xFF, 0xD2, 0x7A), 2000);
    Log("%s", text);
}

static void CnCounts(DWORD now) {
    static LONG said; static DWORD at; static int lines;
    const LONG all = g_cn_count[CN_DODGE] + g_cn_count[CN_MIST] + g_cn_count[CN_BLOCK];
    if (all == said || now - at < 5000 || lines >= 200) return;
    said = all; at = now; ++lines;
    Log("CANCEL: let through so far: dodge %ld, mist %ld, block %ld", g_cn_count[CN_DODGE], g_cn_count[CN_MIST], g_cn_count[CN_BLOCK]);
}

static void CnTick(uint64_t me, DWORD now, const char* owner) {
    static DWORD tLook; static int state = -1, other = -1; static N3Key key;
    const int pressed = N3KeyPressed(&key, owner, CN_SEC, "Hotkey") != 0;
    { const char* why = N3InputWhy(); if (why) Log("%s", why); }
    if (!MtModOn()) { InterlockedExchange(&g_cn_act, 0); g_cn_paused = 0; return; }  // turned on again (also by this key): not paused
    CnIn in = {(unsigned)g_cn_mask, 0, (int)g_cn_places, 0, g_cn_hook, 0};
    if (in.places == 1 && (other < 0 || now - tLook >= 500)) { tLook = now; other = !CnStock(g_cn_scan); }
    in.other = g_cn_module || other == 1;
    if (in.places == 1 && !in.other && in.mask && !g_cn_hook) in.hook = g_cn_hook = CnHook(owner);
    if (pressed && !MtMenuOpen() && in.mask && g_cn_hook == 1 && !in.other) {
        g_cn_paused = !g_cn_paused;
        CnSay(g_cn_paused ? "Cancel: paused" : "Cancel: on");
    }
    in.paused = g_cn_paused;
    if (me != g_cn_player) { InterlockedExchange(&g_cn_act, 0); g_cn_player = me; }
    in.player = me != 0;
    const int s = CnState(&in);
    InterlockedExchange(&g_cn_act, s == CNS_ON ? (LONG)in.mask : 0);
    if (s != state) {
        static int lines;
        state = s;
        InterlockedExchange(&g_cn_state, s);
        if (lines++ < 200) Log("CANCEL: %s. %s", CnTitle(s), CnWhy(s, 0));
    }
    CnCounts(now);
}

#endif  // N3_CN_GAME_H
