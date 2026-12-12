// aggmeter.h - [AggMeter] an objective AGGRESSION MEASURE (2026-12-05). Log only, default OFF, console `am`.
// Why: many different aggression settings "feel the same". This turns feel into numbers, per window (default 15 s) and in total, for every
// enemy within RangeCm of you (never-touch yokai skipped):
//   coverage     % of the time at least one enemy is in an attack move (BUSY) while any enemy is in range  = "constant pressure"
//   gap          mean / max length of the periods with enemies in range but NOBODY attacking (ended by the next attack)
//   starts       attack starts per minute, per enemy in range (an enemy that stands in range for 60 s and attacks 6 times = 6)
//   enemy time   attacking / recovery tail / free-still / free-moving (moving = faster than 60 cm/s)  - how long they idle, walk or fight
//   vetoes       GroupAI checks / cap vetoes / stagger vetoes / held in the window (only meaningful with [GroupAI] Enable 1)
// Needs [Reactions] Guard 2 (rx 8 2) for the BUSY / tail states (RxStateOf); logs a warning once if it is 0.
#ifndef AQGGMETER_H
#define AQGGMETER_H
#include <stdint.h>
#include <math.h>
#include <string.h>
typedef struct { double inMs, anyMs, eMs, busyMs, tailMs, stillMs, moveMs, gapSum, gapMax; int gapN, starts, checks, cap, stag, held; double nSum; int nSamp; } AqAcc;
static void AqAdd(AqAcc* a, const AqAcc* b) { a->inMs += b->inMs; a->anyMs += b->anyMs; a->eMs += b->eMs; a->busyMs += b->busyMs; a->tailMs += b->tailMs; a->stillMs += b->stillMs; a->moveMs += b->moveMs;
    a->gapSum += b->gapSum; if (b->gapMax > a->gapMax) a->gapMax = b->gapMax; a->gapN += b->gapN; a->starts += b->starts; a->checks += b->checks; a->cap += b->cap; a->stag += b->stag; a->held += b->held; a->nSum += b->nSum; a->nSamp += b->nSamp; }
static int AqFmt(char* o, size_t n, const AqAcc* a) {
    if (a->inMs < 1.0) return snprintf(o, n, "no enemy in range");
    const double e = a->eMs > 1.0 ? a->eMs : 1.0;
    return snprintf(o, n, "in range %.0f s, avg %.1f enemies | coverage %.0f%% | gap mean %.2f s max %.2f s (n %d) | starts %d = %.1f per enemy-minute | enemy time: attacking %.0f%% tail %.0f%% free-still %.0f%% free-moving %.0f%% | GroupAI checks %d cap %d stagger %d held %d",
        a->inMs / 1000.0, a->nSamp ? a->nSum / a->nSamp : 0.0, 100.0 * a->anyMs / a->inMs, a->gapN ? a->gapSum / a->gapN / 1000.0 : 0.0, a->gapMax / 1000.0, a->gapN, a->starts, a->starts * 60000.0 / e,
        100.0 * a->busyMs / e, 100.0 * a->tailMs / e, 100.0 * a->stillMs / e, 100.0 * a->moveMs / e, a->checks, a->cap, a->stag, a->held);
}
#ifndef RX_PURE_ONLY
static int g_aq_on, g_aq_range = 1200, g_aq_win = 15000, g_aq_warned;
static struct { uint64_t chr; float x, z; ULONGLONG t; uint8_t busy; } g_aq_e[32];
static AqAcc g_aq_cur, g_aq_tot; static ULONGLONG g_aq_last, g_aq_w0, g_aq_gap0; static int g_aq_gapOpen;
static long g_aq_c0, g_aq_cap0, g_aq_stag0, g_aq_held0;
static void AqReset(void) { memset(&g_aq_cur, 0, sizeof g_aq_cur); memset(&g_aq_tot, 0, sizeof g_aq_tot); memset(g_aq_e, 0, sizeof g_aq_e); g_aq_last = 0; g_aq_w0 = 0; g_aq_gapOpen = 0; }
static int AqSlot(uint64_t c, ULONGLONG now) { int fr = -1, old = 0; for (int i = 0; i < 32; ++i) { if (g_aq_e[i].chr == c) return i; if (!g_aq_e[i].chr && fr < 0) fr = i; if (g_aq_e[i].t < g_aq_e[old].t) old = i; } const int k = fr >= 0 ? fr : old; memset(&g_aq_e[k], 0, sizeof g_aq_e[k]); g_aq_e[k].chr = c; g_aq_e[k].t = now; return k; }
static void AqFlush(ULONGLONG now, int final_) {
    g_aq_cur.checks = (int)(g_ga_n_check - g_aq_c0); g_aq_cur.cap = (int)(g_ga_n_cap - g_aq_cap0); g_aq_cur.stag = (int)(g_ga_n_stag - g_aq_stag0); g_aq_cur.held = (int)(g_ga_n_held - g_aq_held0);
    g_aq_c0 = g_ga_n_check; g_aq_cap0 = g_ga_n_cap; g_aq_stag0 = g_ga_n_stag; g_aq_held0 = g_ga_n_held;
    char b[600]; AqFmt(b, sizeof b, &g_aq_cur); if (g_aq_cur.inMs > 1.0 || final_) Log("AGG window: %s", b);
    AqAdd(&g_aq_tot, &g_aq_cur); memset(&g_aq_cur, 0, sizeof g_aq_cur); g_aq_w0 = now;
}
static void AqTick(void) {
    if (!g_aq_on) return;
    const ULONGLONG now = GetTickCount64(); if (g_aq_last && now - g_aq_last < 50) return;
    double dt = g_aq_last ? (double)(now - g_aq_last) : 0.0; if (dt > 250.0) dt = 250.0; g_aq_last = now; if (!g_aq_w0) { g_aq_w0 = now; g_aq_c0 = g_ga_n_check; g_aq_cap0 = g_ga_n_cap; g_aq_stag0 = g_ga_n_stag; g_aq_held0 = g_ga_n_held; }
    if (!g_aq_warned && g_rx_guard == 0) { g_aq_warned = 1; Log("AGG warning: [Reactions] Guard is 0, attack states read as FREE; set `rx 8 2`"); }
    const uint64_t me = PlayerChar(); if (!me || dt <= 0.0) return; const DWORD now32 = (DWORD)now;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); int n = 0, anyBusy = 0;
    for (int i = 0; i < cnt; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me) || RxSkip(c, now32)) continue; if (RxDist(c, me) > g_aq_range) continue;
        float xyz[4]; __try { memcpy(xyz, (void*)(c + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const int k = AqSlot(c, now); const int st = RxStateOf(c, now32); const int busy = st == RX_ST_BUSY;
        double sp = 0.0; if (g_aq_e[k].t && now - g_aq_e[k].t <= 400 && now > g_aq_e[k].t) { const float dx = xyz[0] - g_aq_e[k].x, dz = xyz[2] - g_aq_e[k].z; sp = sqrt((double)(dx * dx + dz * dz)) * 1000.0 / (double)(now - g_aq_e[k].t); }
        if (busy && !g_aq_e[k].busy) ++g_aq_cur.starts;
        g_aq_e[k].busy = (uint8_t)busy; g_aq_e[k].x = xyz[0]; g_aq_e[k].z = xyz[2]; g_aq_e[k].t = now;
        ++n; anyBusy |= busy;
        if (busy) g_aq_cur.busyMs += dt; else if (st == RX_ST_TAIL) g_aq_cur.tailMs += dt; else if (st == RX_ST_REACT) { /* hit-stun / reaction: not counted as idle */ } else if (sp > 60.0) g_aq_cur.moveMs += dt; else g_aq_cur.stillMs += dt;
        g_aq_cur.eMs += dt;
    }
    if (n > 0) { g_aq_cur.inMs += dt; g_aq_cur.nSum += n; ++g_aq_cur.nSamp; if (anyBusy) g_aq_cur.anyMs += dt; }
    if (n > 0 && !anyBusy) { if (!g_aq_gapOpen) { g_aq_gapOpen = 1; g_aq_gap0 = now; } }
    else if (g_aq_gapOpen) { if (anyBusy) { const double len = (double)(now - g_aq_gap0); g_aq_cur.gapSum += len; ++g_aq_cur.gapN; if (len > g_aq_cur.gapMax) g_aq_cur.gapMax = len; } g_aq_gapOpen = 0; }
    if (now - g_aq_w0 >= (ULONGLONG)g_aq_win) AqFlush(now, 0);
}
static void AqCmd(const char* key, int v) {
    if (!strcmp(key, "on")) { if (v && !g_aq_on) AqReset(); g_aq_on = v != 0; }
    else if (!strcmp(key, "range")) g_aq_range = v < 300 ? 300 : v > 5000 ? 5000 : v; else if (!strcmp(key, "win")) g_aq_win = v < 3000 ? 3000 : v > 120000 ? 120000 : v;
    else if (!strcmp(key, "reset")) AqReset();
    else if (!strcmp(key, "report")) { AqAcc t = g_aq_tot; AqAdd(&t, &g_aq_cur); char b[600]; AqFmt(b, sizeof b, &t); Log("AGG TOTAL: %s", b); return; }
    else { Log("CMD am: unknown key '%s' (on range win reset report)", key); return; }
    Log("CMD am %s %d -> on %d, range %d cm, window %d ms", key, v, g_aq_on, g_aq_range, g_aq_win);
}
static void AqLoadIni(const char* ini) {   // 2026-12-12: [AggMeter] Enable / RangeCm / WindowMs (was console-only `am`)
    g_aq_range = GetPrivateProfileIntA("AggMeter", "RangeCm", 1200, ini); if (g_aq_range < 300) g_aq_range = 300; if (g_aq_range > 5000) g_aq_range = 5000;
    g_aq_win = GetPrivateProfileIntA("AggMeter", "WindowMs", 15000, ini); if (g_aq_win < 3000) g_aq_win = 3000; if (g_aq_win > 120000) g_aq_win = 120000;
    if (GetPrivateProfileIntA("AggMeter", "Enable", 0, ini)) { AqReset(); g_aq_on = 1; }
    Log("AGGMETER ini: Enable %d, RangeCm %d, WindowMs %d (log only; one 'AGG window:' line per window with enemies in range)", g_aq_on, g_aq_range, g_aq_win);
}
#endif
#endif
