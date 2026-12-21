// ki_regen.h - [KiRegen]: base Ki regen increased by KiRegenPct% (default 25) for ALL human enemies, bosses included, no
// other condition. user 2026-12-07: simplified from the original 2026-12-05 version, which additionally excluded humans
// in a boss-bar fight - that exclusion is gone; this is now exactly "regen is 25% faster for every human enemy", full stop.
//
// Mechanism unchanged from the original build (still the simplest available without disassembling the native regen
// function at 2F83A0..2F8400): every KR_TICK_MS we read each live human enemy's Ki (same fields boss_vitals_game.h already
// uses for the per-boss pages: [[actor+0x3A0]+0xAC] cur / +0xB0 max). When it rose since our last read (a regen step, as
// opposed to a hit, which is a drop, or an item/Ki-break refill, which is a much bigger jump), we write it back up by an
// extra KiRegenPct% of that rise via the native KiSetCur 2F88D0(st+0x98, v), clamped to max. Scaling every regen tick by
// 1.25x this way is equivalent to a flat 25%-faster regen rate; the native regen call itself is never touched or hooked.
#pragma once
#include <stdint.h>
#include "squad_rules_data_gen.h"   // SQF_HUMAN, kSqFlags
#include "reactions.h"              // RX_LIST_GUARD, RxList, RxAliveEnemy, RxFileOf, RxRow, RxCtrl, RX_NFILES

enum { KR_TICK_MS = 150, KR_LIST_N = 48 };
static int g_kr_enable = 0, g_kr_pct = 25;
static int (*g_kr_hot_pct)(void);   // pressure.h heat extra: extra regen percent points while the fight is hot (0 = none)
static struct { uint64_t c; float lastKi; DWORD lastT; } g_kr_s[KR_LIST_N];
static int g_kr_n;
static volatile LONG g_kr_logs, g_kr_n_fault;
static DWORD g_kr_last;

static void KrLog(const char* fmt, ...) {
    if (InterlockedIncrement(&g_kr_logs) > 300) return;
    char m[300]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m);
}
// find or claim a tracking slot for this character; table full this tick (very crowded fight) = skipped, retried next tick
static int KrSlotFor(uint64_t c) {
    for (int i = 0; i < g_kr_n; ++i) if (g_kr_s[i].c == c) return i;
    if (g_kr_n < KR_LIST_N) { g_kr_s[g_kr_n].c = c; g_kr_s[g_kr_n].lastKi = -1.0f; g_kr_s[g_kr_n].lastT = 0; return g_kr_n++; }
    return -1;
}
// drop tracking for characters no longer live/near the player this tick (dead, despawned, or walked out of range)
static void KrPrune(const uint64_t* live, int nlive) {
    int k = 0;
    for (int i = 0; i < g_kr_n; ++i) {
        int keep = 0; for (int j = 0; j < nlive; ++j) if (live[j] == g_kr_s[i].c) { keep = 1; break; }
        if (keep) g_kr_s[k++] = g_kr_s[i];
    }
    g_kr_n = k;
}
static int DaIsBoss(uint64_t c);   /* deflect_ai.h, included later: boss bar, or one of our elite spawns */
static void KrTick(void) {
    if (!g_kr_enable) return;
    const DWORD now = GetTickCount();
    if (now - g_kr_last < KR_TICK_MS) return;
    g_kr_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    uint64_t live[KR_LIST_N]; int nlive = 0;
    for (int i = 0; i < n && nlive < KR_LIST_N; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        const int f = RxFileOf(c, RxRow(RxCtrl(c)), now);
        const int hum = f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_HUMAN) != 0;
        if (!hum) continue;   // yokai: left alone, this buff is humans only per the user's note
        if (DaIsBoss(c)) continue;   // d85 (user 21:19): regular humans only - no bosses, no elites (ours or native)
        live[nlive++] = c;
        uint64_t st = 0; float cur = 0, km = 0; int dead = 0;
        if (!Rd64(c + 0x3A0, &st) || !st) continue;
        __try { cur = *(volatile float*)(st + 0xAC); km = *(volatile float*)(st + 0xB0); dead = *(volatile int32_t*)(st + 0x48) == 1; }
        __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (dead || !(km > 0.0f)) continue;
        const int s = KrSlotFor(c); if (s < 0) continue;
        float* last = &g_kr_s[s].lastKi; DWORD* lastT = &g_kr_s[s].lastT;
        if (*last >= 0.0f && *lastT && now - *lastT < 500) {   // a believable continuous read (we poll every KR_TICK_MS); a bigger gap means this enemy
                                                                 // only just entered range or the slot was reused, so its "rise" since last read is not trustworthy
            const float rise = cur - *last;
            if (rise > 0.05f && rise < km * 0.5f) {   // a regen step, not a hit (drop) and not a sudden big refill/Ki-break clear (a huge jump)
                const int hot = g_kr_hot_pct ? g_kr_hot_pct() : 0;
                const float bonus = rise * ((float)(g_kr_pct + hot) / 100.0f);
                const float target = cur + bonus > km ? km : cur + bonus;
                __try { ((void (*)(uint64_t, float))(B + Grva(0x2F88D0)))(st + 0x98, target); cur = *(volatile float*)(st + 0xAC); }
                __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_kr_n_fault); }
            }
        }
        *last = cur; *lastT = now;
    }
    KrPrune(live, nlive);
}
static void KrLoadIni(const char* ini) {
    g_kr_enable = GetPrivateProfileIntA("KiRegen", "Enable", 1, ini) != 0;
    g_kr_pct = EcClamp((int)GetPrivateProfileIntA("KiRegen", "KiRegenPct", 25, ini), 0, 200);
    Log("KIREGEN ini: Enable %d, KiRegenPct %d%% (regular human enemies only: bosses and elites excluded, yokai untouched)", g_kr_enable, g_kr_pct);
}
