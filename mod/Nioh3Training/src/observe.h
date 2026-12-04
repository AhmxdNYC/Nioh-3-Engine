// observe.h - [Observe]: logging only (TODO 1.12). Written 2026-12-03, CODE ONLY - not built, not tested (TEST.md T318).
// Per enemy move file + action id it measures what enemies REALLY do: how often a move starts, how far the enemy travels during it
// (-> GAP_CLOSER bucket, TODO 1.7), how long it lasts, from what distance to you it starts, and how often it starts while your Ki is
// broken (-> KI_FINISHER grabs). Also logs the group make-up whenever it changes (-> DESIGN 8.4 check).
// Output: <mod dir>\Nioh3Training_observe.tsv (rewritten every 30 s when something changed) and "OBS group" lines in the mod log.
// Never changes any game state. INI: [Observe] Enable=0 (default off), MaxMoveMs=6000 (longer = ignore the sample).
#pragma once
#include "enemy_state.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "squad_rules.h"

enum { OBS_N = 1024 };
typedef struct { int file; uint32_t id; int n, nKi; double sumTravel, sumMs, sumD; int maxTravel, minD, maxD, maxMs; } ObsRow;
static ObsRow g_obs[OBS_N]; static int g_obs_n, g_obs_dirty;

static ObsRow* ObsFind(int file, uint32_t id) {
    for (int i = 0; i < g_obs_n; ++i) if (g_obs[i].file == file && g_obs[i].id == id) return &g_obs[i];
    if (g_obs_n >= OBS_N) return 0;
    ObsRow* r = &g_obs[g_obs_n++]; memset(r, 0, sizeof *r); r->file = file; r->id = id; r->minD = 999999; return r;
}
// one finished move: travel (cm moved from start to end), duration, distance to the player when it started, player Ki broken then
static void ObsAdd(int file, uint32_t id, int travel, int ms, int startD, int kiBroken) {
    ObsRow* r = ObsFind(file, id); if (!r) return;
    ++r->n; r->nKi += kiBroken ? 1 : 0; r->sumTravel += travel; r->sumMs += ms; r->sumD += startD;
    if (travel > r->maxTravel) r->maxTravel = travel; if (ms > r->maxMs) r->maxMs = ms;
    if (startD < r->minD) r->minD = startD; if (startD > r->maxD) r->maxD = startD; g_obs_dirty = 1;
}

#ifndef RX_PURE_ONLY
enum { OBS_SLOTS = 48 };
typedef struct { uint64_t chr; uint32_t id; int file, startD, kiAtStart; float x0, z0, x1, z1; uint64_t t0, seenT; int active, logged; uint32_t cid; } ObsEnemy;
static int g_obs_nchg;   // "OBS char change" lines written (cap 200)
static ObsEnemy g_obs_e[OBS_SLOTS];
static uint32_t g_obs_pid; static uint64_t g_obs_pt0; static int g_obs_pm, g_obs_pn;   // player reaction states (knockdown / flinch ids, TODO 2.7 / rules 26, 40)
static int g_obs_enable, g_obs_maxms = 6000; static uint64_t g_obs_next_dump, g_obs_last_tick; static uint32_t g_obs_sig;

static ObsEnemy* ObsSlot(uint64_t chr, uint64_t now) {
    int fr = -1, old = 0;
    for (int i = 0; i < OBS_SLOTS; ++i) {
        if (g_obs_e[i].chr == chr) return &g_obs_e[i];
        if (!g_obs_e[i].chr && fr < 0) fr = i;
        if (g_obs_e[i].seenT < g_obs_e[old].seenT) old = i;
    }
    ObsEnemy* s = &g_obs_e[fr >= 0 ? fr : old]; memset(s, 0, sizeof *s); s->chr = chr; s->seenT = now; return s;
}
static void ObsFinish(ObsEnemy* e, uint64_t now) {
    if (!e->active) return; e->active = 0;
    const uint64_t ms = now - e->t0; if (ms > (uint64_t)g_obs_maxms || ms < 50) return;
    const float dx = e->x1 - e->x0, dz = e->z1 - e->z0;
    ObsAdd(e->file, e->id, (int)sqrtf(dx * dx + dz * dz), (int)ms, e->startD, e->kiAtStart);
}
static void ObsDump(void) {
    if (!g_obs_dirty) return; g_obs_dirty = 0;
    char path[300]; snprintf(path, sizeof path, "%s\\Nioh3Training_observe.tsv", g_dir);
    FILE* f = fopen(path, "w"); if (!f) return;
    fprintf(f, "file_key\taction_id\tstarts\tstarts_ki_broken\tavg_travel_cm\tmax_travel_cm\tavg_ms\tmax_ms\tavg_start_dist_cm\tmin_start_dist\tmax_start_dist\n");
    for (int i = 0; i < g_obs_n; ++i) { const ObsRow* r = &g_obs[i]; const int n = r->n ? r->n : 1;
        fprintf(f, "%08X\t%u\t%d\t%d\t%.0f\t%d\t%.0f\t%d\t%.0f\t%d\t%d\n", r->file >= 0 && r->file < RX_NFILES ? kRxFileKey[r->file] : 0u, r->id, r->n, r->nKi,
            r->sumTravel / n, r->maxTravel, r->sumMs / n, r->maxMs, r->sumD / n, r->minD, r->maxD); }
    fclose(f);
}
static void ObsTick(void) {
    if (!g_obs_enable || !g_rx_ready) return;
    const uint64_t now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    if (now - g_obs_last_tick < 50) return; g_obs_last_tick = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    const int kiB = SqKiBroken(pl);
    {   // player: log every reaction state (player motion >= 5000, i.e. not a stance attack / dodge / guard) once per entry with its length, so knockdown vs flinch can be read from the log
        const uint64_t prow = RxRow(RxCtrl(pl)); uint16_t pm = 0, pid = 0;
        if (prow) { RxRd16(prow + 0x20, &pm); RxRd16(prow + 0x0C, &pid); }
        if (prow && (pid != g_obs_pid || pm != g_obs_pm)) {
            if (g_obs_pm >= 5000 && g_obs_pn < 600) { ++g_obs_pn; Log("OBS player reaction id 0x%X motion %d lasted %d ms", g_obs_pid, g_obs_pm, (int)(now - g_obs_pt0)); }
            g_obs_pid = pid; g_obs_pm = pm; g_obs_pt0 = now;
        }
    }
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    int cnt[RX_NFILES]; memset(cnt, 0, sizeof cnt); int total = 0;
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        const int d = RxDist(c, pl); if (d < 0 || d > 3000) continue;
        const uint64_t row = RxRow(RxCtrl(c)); if (!row) continue;
        uint16_t m = 0, id = 0; RxRd16(row + 0x20, &m); RxRd16(row + 0x0C, &id);
        const int file = RxFileOf(c, row, now32); if (file >= 0) { ++cnt[file]; ++total; }
        ObsEnemy* e = ObsSlot(c, now); e->seenT = now;
        if (!e->logged && file >= 0) {   // live char id: u32 at chr+0x2B8 (code: the chara-table lookup 0x134358 reads it; FINDINGS 20.1) - compare with the id you spawned
            e->logged = 1; uint64_t v = 0; const int ok = Rd64(c + 0x2B8, &v);
            e->cid = (uint32_t)v;
            Log("OBS char %p id %u (0x%X) read %s, move file %08X, %d cm, state %s", (void*)c, (uint32_t)v, (uint32_t)v, ok ? "ok" : "FAILED", kRxFileKey[file], d, EsName(EsFlags((uint32_t)v, id))); }
        else if (e->logged) {   // the same character later: a live char swap (Gaki growth, Imp -> Oni, Mikoshi shrink) shows up as an id change
            uint64_t v = 0; if (Rd64(c + 0x2B8, &v) && (uint32_t)v != e->cid) {
                if (g_obs_nchg < 200) { ++g_obs_nchg; Log("OBS char change %p id %u -> %u at action 0x%X motion %d (%s -> %s)", (void*)c, e->cid, (uint32_t)v, id, m, EsName(EsBase(e->cid)), EsName(EsBase((uint32_t)v))); }
                e->cid = (uint32_t)v; } }
        float x = 0, z = 0; SqPos(c, &x, &z);
        if (e->active) { e->x1 = x; e->z1 = z; }
        if (id != e->id || file != e->file) {
            ObsFinish(e, now);
            e->id = id; e->file = file;
            if (m < RX_REACT_MOTION && file >= 0) { e->active = 1; e->t0 = now; e->x0 = e->x1 = x; e->z0 = e->z1 = z; e->startD = d; e->kiAtStart = kiB; }
        }
    }
    for (int i = 0; i < OBS_SLOTS; ++i) if (g_obs_e[i].chr && g_obs_e[i].seenT != now) { ObsFinish(&g_obs_e[i], now); g_obs_e[i].chr = 0; }   // left range / died
    // make-up: log when the multiset of enemy files in range changes
    uint32_t sig = 2166136261u; for (int f = 0; f < RX_NFILES; ++f) if (cnt[f]) { sig = (sig ^ (uint32_t)(f * 31 + cnt[f])) * 16777619u; }
    if (sig != g_obs_sig && total) {
        g_obs_sig = sig; char b[400]; int o = 0; o += snprintf(b + o, sizeof b - o, "OBS group %d enemies:", total);
        for (int f = 0; f < RX_NFILES && o < (int)sizeof b - 24; ++f) if (cnt[f]) o += snprintf(b + o, sizeof b - o, " %08X x%d", kRxFileKey[f], cnt[f]);
        Log("%s", b);
    }
    if (now >= g_obs_next_dump) { g_obs_next_dump = now + 30000; ObsDump(); }
}
static int ObsXGet(int what) { (void)what; return g_obs_enable; }
static int ObsXSet(int what, int value, int persist) {   // F10 AI tab: Observe switch, live (ObsTick reads g_obs_enable every tick)
    (void)what; g_obs_enable = value < 0 ? !g_obs_enable : value != 0;
    if (persist) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir); WritePrivateProfileStringA("Observe", "Enable", g_obs_enable ? "1" : "0", ini); }
    Log("OBSERVE menu: Enable = %d%s", g_obs_enable, persist ? " (saved)" : ""); return g_obs_enable;
}
static void ObsLoadIni(const char* ini) {
    g_sq_xget = ObsXGet; g_sq_xset = ObsXSet;
    g_obs_enable = GetPrivateProfileIntA("Observe", "Enable", 0, ini) != 0;
    g_obs_maxms = SqClampI((int)GetPrivateProfileIntA("Observe", "MaxMoveMs", 6000, ini), 500, 30000);
    Log("OBSERVE ini: Enable %d, MaxMoveMs %d", g_obs_enable, g_obs_maxms);
}
#endif
