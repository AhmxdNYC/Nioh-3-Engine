// scene_read.h - shared read-only game-mode checks, each byte-checked once before it is ever trusted.
// Moved out of Training (training_arena.h CdOnlineRead) and Weather (weather.c event-scene check); used by Nioh3Jumpscare too.
// Needs B, Grva / GrFn (common/gamerva.h + mod_base.h) and Rd64. No writes to game memory.
#pragma once
#include <stdint.h>
#include <string.h>

// ---- online / co-op: the game's own check 85930 = "mov rax,[pm]; test rax,rax; je; cmp dword [rax+34h],1; sete al; ret".
// [pm]+0x34: 1 = online, 2 = Tokoyo co-op (mod/tools/testkit/tour.cpp kPlayModePtr, extraweapons/extra_weapons_game.h). pm is decoded from that code.
static uint64_t g_n3_pm; static int g_n3_pm_state;  // 0 not resolved, 1 ok, -1 bytes differ
// 1 = the check was found (resolves once), -1 = bytes differ on this build (callers treat the mode as unknown).
static int N3OnlineCheck(void) {
    if (!g_n3_pm_state) {
        static const uint8_t k1[3] = {0x48, 0x8B, 0x05}, k2[13] = {0x48, 0x85, 0xC0, 0x74, 0x08, 0x83, 0x78, 0x34, 0x01, 0x0F, 0x94, 0xC0, 0xC3};
        const uintptr_t r = Grva(0x85930); int ok = 0;
        __try { const uint8_t* q = r ? (const uint8_t*)(B + r) : 0; ok = q && !memcmp(q, k1, 3) && !memcmp(q + 7, k2, sizeof k2);
            if (ok) g_n3_pm = (uint64_t)(uintptr_t)(q + 7 + *(const int32_t*)(q + 3)); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        g_n3_pm_state = ok ? 1 : -1;
    }
    return g_n3_pm_state;
}
// 1 = online or co-op, 0 = offline (or no play-mode object yet), -1 = unknown (the check's bytes differ).
static __attribute__((unused)) int N3OnlineRead(void) {
    if (N3OnlineCheck() != 1) return -1;
    uint64_t pm = 0; int32_t m = 0;
    if (!Rd64(g_n3_pm, &pm) || !pm) return 0;
    __try { m = *(volatile int32_t*)(pm + 0x34); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return m == 1 || m == 2;
}

// ---- event scene (cutscene): DA7C0() != 0 while an event scene runs (Weather keeps the cutscene's own sky on it).
// Its head is "mov rcx,[rip+x]; test rcx,rcx; jne": checked once; a build where it differs never claims "no cutscene".
static int g_n3_ev_state;  // 0 not checked, 1 ok, -1 bytes differ
static int N3EventSceneCheck(void) {
    if (!g_n3_ev_state) {
        const uint32_t er = Grva(0xDA7C0);
        const uint8_t* ep = er ? (const uint8_t*)(B + er) : 0;
        int ok = 0;
        __try { ok = ep && !memcmp(ep, "\x48\x8B\x0D", 3) && !memcmp(ep + 7, "\x48\x85\xC9\x0F\x85", 5); }
        __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        g_n3_ev_state = ok ? 1 : -1;
    }
    return g_n3_ev_state;
}
// 1 = an event scene runs (or the check is not available / faulted: fail closed), 0 = none.
static __attribute__((noinline, unused)) int N3EventScene(void) {
    if (N3EventSceneCheck() != 1) return 1;
    __try { return ((uint8_t (*)(void))GrFn(0xDA7C0))() != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
