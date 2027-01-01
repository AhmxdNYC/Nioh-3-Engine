// adds.h - shared spawn helpers for elite.h (DESIGN_VISION section 9). The old composition-adds spawner (CompositionAdds, superseded 2026-12-13 by the
// group-size human / yokai adds in elite.h) was removed 2026-12-21; what stays: the add-pocket data (adds_data_gen.h: the area-native types the add
// pools draw from), the per-visit state machine AdDecide (window 25-70 m, no pop-in, reset after the group is gone), the ring of OUR spawned
// handles (never counted as natives), and the mission-reload hold.
#ifndef ADDS_H
#define ADDS_H
#include "spawndeny.h"
#include <stdint.h>
#include <math.h>
#include "adds_data_gen.h"
#include "encounter_cfg.h"
enum { AD_ST_IDLE = 0, AD_ST_DONE = 1, AD_ST_CLOSE = 2, AD_MAXADD = 4 };
// ---- pure logic (tests/adds_test.c) ----
// one pocket, one step. live = an anchor is live now; d = player distance to it (cm). Returns the new state; *spawn = 1 when the adds go now.
static int AdDecide(int st, int live, int d, int minCm, int maxCm, int addsAlive, uint64_t now, uint64_t lastLive, int resetMs, int* spawn) {
    *spawn = 0;
    if (!live) return (st != AD_ST_IDLE && !addsAlive && lastLive && now - lastLive >= (uint64_t)resetMs) ? AD_ST_IDLE : st;
    if (st != AD_ST_IDLE) return st;
    if (d < minCm) return AD_ST_CLOSE;
    if (d <= maxCm) { *spawn = 1; return AD_ST_DONE; }
    return AD_ST_IDLE;
}
#ifndef RX_PURE_ONLY
// ---- game side ----
// every actor handle WE spawned (field adds, base reinforcements, elite bosses): ring of the last 256; elite.h leaves these out of its live / human counts
static uint32_t g_ours_h[256]; static int g_ours_n, g_ours_w;   // 2026-12-22: 256, not 64 (after 64 spawns the oldest one still alive counted as an original enemy)
static void AdNoteOurs(uint32_t h) { if (!h) return; g_ours_h[g_ours_w] = h; g_ours_w = (g_ours_w + 1) & 255; if (g_ours_n < 256) ++g_ours_n; }
// Somebody another mod called through the summon service's enemy queue (Training > Regular enemies): he fights like every other enemy of the game, by the same switch, but no group, base, ambush or crucible of ours counts him, and
// nothing here takes him away. He is not in the ring above: that one is for limits and clean-up of what WE sent. Looked at anew every 250 ms, so a handle that is used again is no trouble. Not in a run: its enemies are its own business.
static uint32_t g_guest_h[96]; static int g_guest_n;
static int AdGuest(uint32_t h) { for (int i = 0; h && i < g_guest_n; ++i) if (g_guest_h[i] == h) return 1; return 0; }
static void AdGuests(const uint32_t* h, int n, int (*queued)(uint32_t)) {   // h: everybody in the world now
    int k = 0; for (int i = 0; i < n && k < 96; ++i) { int ours = 0; for (int q = 0; q < g_ours_n && !ours; ++q) ours = g_ours_h[q] == h[i]; if (h[i] && !ours && queued(h[i])) g_guest_h[k++] = h[i]; } g_guest_n = k; }
// 2026-12-13 MISSION RELOAD HOLD (user: an elite spawned and then went away; the Gaki add was "despawned/replaced" 7 s after it spawned): tutorial / battle-scroll missions redeal their natives
// (a game-state flag 0 pulse, then the live count jumps) and that sweeps dynamic spawns made just before it. No elite / add decision or spawn is made for MissionReloadHoldMs after such a pulse.
static ULONGLONG g_mr_until; static int g_mr_on = 1, g_mr_ms = 6000; static volatile LONG g_mr_n;
static void MrNote(ULONGLONG now, const char* why) { if (!g_mr_on) return; const int fresh = now >= g_mr_until; g_mr_until = now + (ULONGLONG)g_mr_ms; if (fresh && InterlockedIncrement(&g_mr_n) <= 40) Log("MISSIONRELOAD: %s -> no elite / add decisions or spawns for %d ms", why, g_mr_ms); }
static ULONGLONG g_mr_rest;   // the same after a rest, whatever MissionReloadHold says: the old enemies still stand there for 0.1 s
static int MrHold(ULONGLONG now) { return now < g_mr_rest || (g_mr_on && now < g_mr_until); }
static void MrPoll(ULONGLONG now) { static int prev; const int s = AiStop(), f = s >= 0 && (s & AI_STOP_REDEAL); if (f && !prev) MrNote(now, "game-state flag 0 pulse (mission redeals its natives)"); prev = f; }
#endif  // RX_PURE_ONLY
#endif  // ADDS_H
