// adds.h - composition-driven adds (TODO 1.17, DESIGN 8.8): extra region-native yokai next to small yokai-only pockets.
// SKELETON, CODE ONLY (2026-12-03 20:45, not built, not run). OFF unless [Spawns] CompositionAdds = 1; with it on, [Spawns] AddsDryRun = 1
// (the default) only LOGS what it would add ("ADDS ... would add"), so the first test checks pocket detection without spawning anything.
// Data: adds_data_gen.h (tools_ce/gen_adds_header.py from the reviewed offline proposal placements/encounter_adds.tsv): per pocket the anchor
// placement ids (base + variant records of its spots) and the char ids to add.
// Trigger: an anchor placement id is live in the script placement registry (same table as camp_probe.h / PickOwnerEx) and the player is
// AddsMinM..AddsMaxM away (no pop-in next to the player: first seen closer than AddsMinM = this visit is skipped).
// Spawn: Training's plain spawn path with an absolute position (g_sp_at / g_sp_abs in training.c), on the far side of the anchor from the
// player, AddsSpreadM from it, facing the player; owner = a placement WITHOUT a live dynamic actor (PickOwnerEx(1): CreateDynamic keeps one
// actor per owner, #153920). No boss bar. Drops: the game's normal drops (reduced-drop option = later).
// A pocket is done once per visit: it resets when none of its anchors was live for AddsResetS AND none of its adds is alive.
#ifndef ADDS_H
#define ADDS_H
#include "spawndeny.h"
#include <stdint.h>
#include <math.h>
#include "adds_data_gen.h"
#include "encounter_cfg.h"
enum { AD_ST_IDLE = 0, AD_ST_DONE = 1, AD_ST_CLOSE = 2, AD_MAXADD = 4 };
static const char* const kAdStName[3] = {"idle", "done", "skipped (player too close)"};
static const char* const kAdReason[6] = {"support-solo", "solo", "pair", "group", "forced Mikoshi (lesser yokai)", "forced Gaki Chief (gaki only)"};
#define AD_FORCED(r) ((r) >= 4)
// ---- pure logic (tests/adds_test.c) ----
static int AdFind(uint32_t pid) {   // anchor placement id -> pocket index, -1 = not an add pocket
    int lo = 0, hi = AD_NANCHORS - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; const uint32_t v = kAdAnchor[m].pid; if (v == pid) return kAdAnchor[m].pk; if (v < pid) lo = m + 1; else hi = m - 1; }
    return -1;
}
// one pocket, one step. live = an anchor is live now; d = player distance to it (cm). Returns the new state; *spawn = 1 when the adds go now.
static int AdDecide(int st, int live, int d, int minCm, int maxCm, int addsAlive, uint64_t now, uint64_t lastLive, int resetMs, int* spawn) {
    *spawn = 0;
    if (!live) return (st != AD_ST_IDLE && !addsAlive && lastLive && now - lastLive >= (uint64_t)resetMs) ? AD_ST_IDLE : st;
    if (st != AD_ST_IDLE) return st;
    if (d < minCm) return AD_ST_CLOSE;
    if (d <= maxCm) { *spawn = 1; return AD_ST_DONE; }
    return AD_ST_IDLE;
}
// live tweak of the proposal (user 2026-12-04): AddsChancePct = chance that a proposed pocket really gets its adds this visit, AddsCountPct = scale of the add count
// (100 = as proposed; >100 more, <100 fewer, never below 1 while the percent is > 0, never above AD_MAXADD)
static int AdScaleCount(int n, int pct) { if (n <= 0 || pct <= 0) return 0; int r = (n * pct + 50) / 100; if (r < 1) r = 1; return r > AD_MAXADD ? AD_MAXADD : r; }
// position of add k of n: on the far side of the anchor (a) from the player (p), spread over +-60 deg, r cm from the anchor
static void AdSpot(float ax, float az, float px, float pz, int k, int n, float r, float* ox, float* oz) {
    const float away = atan2f(ax - px, az - pz), sp = 1.0471976f;   // 60 deg
    const float ang = away + (n <= 1 ? 0.0f : -sp + 2.0f * sp * (float)k / (float)(n - 1));
    *ox = ax + sinf(ang) * r; *oz = az + cosf(ang) * r;
}
#ifndef RX_PURE_ONLY
// ---- game side ----
static int g_ad_chance = 100, g_ad_count = 100;
static int g_ad_dry = 0, g_ad_min = 2500, g_ad_max = 7000, g_ad_reset = 60000, g_ad_spread = 400;
static struct { uint8_t st; uint64_t lastLive; uint32_t h[AD_MAXADD]; } g_ad[AD_NPOCKETS];
static struct { uint32_t chr; float p[3], yaw; int pk, k; } g_adq[16]; static int g_adq_n, g_ad_cur_pk = -1, g_ad_cur_k, g_ad_nlog;
static volatile LONG g_ad_n_would, g_ad_n_spawned, g_ad_n_refused, g_ad_n_close, g_ad_n_reset;
static ULONGLONG g_ad_t;
static void AdLog(const char* fmt, ...) { if (g_ad_nlog >= 1500) return; ++g_ad_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("ADDS %s", m); }
// every actor handle WE spawned (pocket adds, base reinforcements, elite bosses): ring of the last 64; elite.h leaves these out of its live / human counts
static uint32_t g_ours_h[64]; static int g_ours_n, g_ours_w;
static void AdNoteOurs(uint32_t h) { if (!h) return; g_ours_h[g_ours_w] = h; g_ours_w = (g_ours_w + 1) & 63; if (g_ours_n < 64) ++g_ours_n; }
static void AdDone(uint32_t h, uint32_t owner) {   // training.c SpawnTick: result of our absolute spawn
    AdNoteOurs(h);
    if (g_ad_cur_pk < 0) return;
    const AdPocket* P = &kAdPocket[g_ad_cur_pk];
    if (g_ad_cur_k < AD_MAXADD) g_ad[g_ad_cur_pk].h[g_ad_cur_k] = h;
    InterlockedIncrement(h ? &g_ad_n_spawned : &g_ad_n_refused);
    AdLog("pocket %u add %d char %u -> 0x%X owner %u%s", P->pocket, g_ad_cur_k, kAdChar[P->add0 + g_ad_cur_k], h, owner, h ? "" : " (refused / gave up)");
    g_ad_cur_pk = -1;
}
static int AdAlive(int pk) {
    int n = 0;
    for (int k = 0; k < AD_MAXADD; ++k) { const uint32_t h = g_ad[pk].h[k]; if (!h) continue;
        const uint64_t a = ActorByHandle(h); int dead = 0; uint64_t c = 0, m = 0;
        if (a && !(ActorDeadNow(a, &dead, &c, &m) && dead)) ++n; else g_ad[pk].h[k] = 0; }
    return n;
}
static void AdLoadIni(const char* ini) {
    g_ad_dry = GetPrivateProfileIntA("Spawns", "AddsDryRun", 0, ini) != 0;
    g_ad_chance = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsChancePct", 100, ini), 0, 100); g_ad_count = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsCountPct", 100, ini), 0, 400);
    g_ad_min = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsMinM", 25, ini), 5, 200) * 100;
    g_ad_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsMaxM", 70, ini), 10, 300) * 100; if (g_ad_max < g_ad_min) g_ad_max = g_ad_min;
    g_ad_reset = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsResetS", 60, ini), 5, 3600) * 1000;
    g_ad_spread = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddsSpreadM", 4, ini), 1, 15) * 100;
    g_sp_done = AdDone;
    Log("ADDS ini: CompositionAdds %d, DryRun %d, window %d-%d m, reset %d s, spread %d m | data: %d pockets, %d adds, %d anchor ids%s", g_ec_adds, g_ad_dry,
        g_ad_min / 100, g_ad_max / 100, g_ad_reset / 1000, g_ad_spread / 100, AD_NPOCKETS, AD_NCHARS, AD_NANCHORS, g_ec_adds ? (g_ad_dry ? " - DRY RUN: logs only" : " - SPAWNING") : " - off");
}
// collect live add-pocket anchors from the script placement registry: pocket -> nearest live anchor (pos, distance)
static __attribute__((noinline)) int AdCollect(int* pk, uint32_t* pid, float* pos, int* dist, int cap) {
    int n = 0; uint64_t cm = 0, c0 = 0, me = PlayerChar(); float pp[4] = {0, 0, 0, 0};
    __try {
        if (!me) return 0; memcpy(pp, (void*)(me + 0x110), 16);
        Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0;
        const uint64_t arr = reg[0], cnt = reg[1];
        for (uint64_t i = 0; i < cnt; ++i) {
            const uint32_t id = *(uint32_t*)(arr + i * 16); const uint64_t w = *(uint64_t*)(arr + i * 16 + 8); uint64_t live = 0;
            if (id <= 1 || id >= 0x10000000 || !w) continue;
            const int p = AdFind(id); if (p < 0) continue;
            if (!Rd64(w, &live) || !live || live == me) continue;
            { const int tm = ActorTeam(live); if (tm == ActorTeam(me) || tm == 2) continue; }   // friendly NPCs (the player's team) and neutrals (team 2) never anchor a pocket (user 2026-12-08)
            float xyz[4]; memcpy(xyz, (void*)(live + 0x110), 16);
            const float dx = xyz[0] - pp[0], dz = xyz[2] - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
            int j = 0; while (j < n && pk[j] != p) ++j;
            if (j < n) { if (d < dist[j]) { pid[j] = id; dist[j] = d; memcpy(&pos[j * 3], xyz, 12); } continue; }
            if (n >= cap) break;
            pk[n] = p; pid[n] = id; dist[n] = d; memcpy(&pos[n * 3], xyz, 12); ++n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return n; }
    return n;
}
// live switch for tests (command `ad <on> <dry>`, not saved): clears the per-pocket visit state so a pocket seen in a dry run can be added live
static void AdSetLive(int on, int dry, int chance, int count) {
    if (chance >= 0) g_ad_chance = EcClamp(chance, 0, 100); if (count >= 0) g_ad_count = EcClamp(count, 0, 400);
    g_ec_adds = on != 0; g_ad_dry = dry != 0; memset(g_ad, 0, sizeof g_ad); g_adq_n = 0; g_ad_cur_pk = -1; g_sp_abs = 0;
    Log("CMD ad: CompositionAdds %d, DryRun %d, chance %d%%, count %d%% (pocket state cleared)", g_ec_adds, g_ad_dry, g_ad_chance, g_ad_count);
}
static uint32_t g_ad_rng = 0x1234567u; static uint32_t ElRndAd(void) { g_ad_rng ^= g_ad_rng << 13; g_ad_rng ^= g_ad_rng >> 17; g_ad_rng ^= g_ad_rng << 5; return g_ad_rng; }
// 2026-12-13 MISSION RELOAD HOLD (user: an elite spawned and then went away; the Gaki add was "despawned/replaced" 7 s after it spawned): tutorial / battle-scroll missions redeal their natives
// (a game-state flag 0 pulse, then the live count jumps) and that sweeps dynamic spawns made just before it. No elite / add decision or spawn is made for MissionReloadHoldMs after such a pulse.
static ULONGLONG g_mr_until; static int g_mr_on = 1, g_mr_ms = 6000; static volatile LONG g_mr_n;
static void MrNote(ULONGLONG now, const char* why) { if (!g_mr_on) return; const int fresh = now >= g_mr_until; g_mr_until = now + (ULONGLONG)g_mr_ms; if (fresh && InterlockedIncrement(&g_mr_n) <= 40) Log("MISSIONRELOAD: %s -> no elite / add decisions or spawns for %d ms", why, g_mr_ms); }
static int MrHold(ULONGLONG now) { return g_mr_on && now < g_mr_until; }
static void MrPoll(ULONGLONG now) { static int prev; const uint8_t* gs = GameState(); const int f = gs && gs[0] ? 1 : 0; if (f && !prev) MrNote(now, "game-state flag 0 pulse (mission redeals its natives)"); prev = f; }
static void AdTick(void) {
    if (!g_ec_adds) return;
    // spawn pump: one add at a time, after Training's own test queue (spawnq) and spawn / watch are idle
    if (g_adq_n && g_ad_cur_pk < 0 && !g_sp.active && !g_watch && !g_spq_n && !MrHold(GetTickCount64())) {
        g_ad_cur_pk = g_adq[0].pk; g_ad_cur_k = g_adq[0].k;
        memcpy(g_sp_at, g_adq[0].p, 12); g_sp_at[3] = 1.0f; g_sp_abs_yaw = g_adq[0].yaw; g_sp_abs = 1;
        const uint32_t chr = g_adq[0].chr;
        memmove(&g_adq[0], &g_adq[1], sizeof g_adq[0] * (size_t)(g_adq_n - 1)); --g_adq_n;
        SpStartPlain(chr, 0.0f, 0.0f, 0, -1);   // free owner, no boss bar; SpawnTick reads g_sp_abs and calls AdDone
    }
    const ULONGLONG now = GetTickCount64(); if (now - g_ad_t < 500) return; g_ad_t = now;
    MrPoll(now);
    // shrine rest / death / warp / mission reload = the load cover (GameState[2]) rises: the engine redeals the native enemies, so every pocket rolls again
    // (user 2026-12-07 21:00). Queued adds are dropped; handles are forgotten (the engine's reset deletes its characters; a survivor is just a normal enemy).
    {   static int gsPrev = 0; const uint8_t* gs = GameState(); const int cover = gs && gs[2] ? 1 : 0;
        if (cover && !gsPrev) { int live = 0; for (int p = 0; p < AD_NPOCKETS; ++p) if (g_ad[p].st != AD_ST_IDLE) ++live;
            memset(g_ad, 0, sizeof g_ad); g_adq_n = 0; g_ad_cur_pk = -1; g_sp_abs = 0; ++g_ad_n_reset;
            AdLog("LOAD COVER up (rest / death / warp / reload): %d pocket state(s) cleared, queue dropped - pockets roll again after the load (reset #%ld)", live, (long)g_ad_n_reset); }
        gsPrev = cover; if (cover) return; }
    if (MrHold(now)) return;
    if (g_tr.active) return;   // never inside a Training / Boss Match session
    static int pk[256], dist[256]; static uint32_t pid[256]; static float pos[768]; static uint8_t seen[AD_NPOCKETS];
    const int n = AdCollect(pk, pid, pos, dist, 256);
    memset(seen, 0, sizeof seen);
    float pp[4] = {0, 0, 0, 0}; const uint64_t me = PlayerChar(); if (!me || !PlayerPos(pp)) return;
    if (pp[0] > 15300.0f && pp[0] < 39300.0f && pp[2] > 24300.0f && pp[2] < 49100.0f) return;   // Eternal Rift (Hazama hub, mission 0x1AB3): no adds (user 2026-12-08)
    for (int i = 0; i < n; ++i) {
        const int p = pk[i]; const AdPocket* P = &kAdPocket[p]; int go = 0; seen[p] = 1;
        g_ad[p].lastLive = now;
        const int st = AdDecide(g_ad[p].st, 1, dist[i], g_ad_min, g_ad_max, 0, now, now, g_ad_reset, &go);
        if (st == AD_ST_CLOSE && g_ad[p].st != AD_ST_CLOSE) { InterlockedIncrement(&g_ad_n_close); AdLog("pocket %u (%s): anchor %u first seen %.1f m away, closer than %d m: skipped this visit (no pop-in)", P->pocket, kAdReason[P->reason < 6 ? P->reason : 3], pid[i], dist[i] / 100.0f, g_ad_min / 100); }
        g_ad[p].st = (uint8_t)st;
        if (!go) continue;
        if (!AD_FORCED(P->reason) && (int)(ElRndAd() % 100u) >= g_ad_chance) { AdLog("pocket %u: tweak chance %d%% -> no adds this visit", P->pocket, g_ad_chance); continue; }
        const int nadd = AD_FORCED(P->reason) ? P->nadd : AdScaleCount(P->nadd, g_ad_count);
        if (!nadd) continue;
        char b[160]; int o = 0; for (int k = 0; k < P->nadd && o < 140; ++k) o += snprintf(b + o, sizeof b - o, "%s%u", k ? "," : "", kAdChar[P->add0 + k]);
        InterlockedIncrement(&g_ad_n_would);
        AdLog("pocket %u (%s): anchor %u live %.1f m away at %.0f %.0f %.0f -> %s %d add(s) (proposal %d, count %d%%): char %s", P->pocket, kAdReason[P->reason < 6 ? P->reason : 3], pid[i], dist[i] / 100.0f,
              pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2], g_ad_dry ? "DRY RUN, would add" : "adding", nadd, P->nadd, g_ad_count, b);
        if (g_ad_dry) continue;
        for (int k = 0; k < nadd && k < AD_MAXADD && g_adq_n < 16; ++k) {
            float ox, oz; AdSpot(pos[i * 3], pos[i * 3 + 2], pp[0], pp[2], k, nadd, (float)g_ad_spread, &ox, &oz);
            if (SpawnDenied(kAdChar[P->add0 + (k % P->nadd)])) continue;   // 2026-12-17: training dummies / Fuma duplicate never spawn as adds
            g_adq[g_adq_n].chr = kAdChar[P->add0 + (k % P->nadd)]; g_adq[g_adq_n].p[0] = ox; g_adq[g_adq_n].p[1] = pos[i * 3 + 1]; g_adq[g_adq_n].p[2] = oz;
            g_adq[g_adq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; g_adq[g_adq_n].pk = p; g_adq[g_adq_n].k = k; ++g_adq_n;
        }
    }
    for (int p = 0; p < AD_NPOCKETS; ++p) {   // pockets not live now: reset once gone long enough and their adds are dead / despawned
        if (seen[p] || g_ad[p].st == AD_ST_IDLE) continue;
        int go = 0; const int alive = AdAlive(p);
        const int st = AdDecide(g_ad[p].st, 0, 0, g_ad_min, g_ad_max, alive, now, g_ad[p].lastLive, g_ad_reset, &go);
        if (st == AD_ST_IDLE) AdLog("pocket %u reset (anchors gone %d s, no add alive)", kAdPocket[p].pocket, (int)((now - g_ad[p].lastLive) / 1000));
        g_ad[p].st = (uint8_t)st;
    }
}
#endif  // RX_PURE_ONLY
#endif  // ADDS_H
