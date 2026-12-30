// dojo.h - no adds, bosses, late waves, ambushes or Biwa of ours in the dojo (user 2026-12-30 21:59: "Make sure dojo is excluded from adds"; 22:00: "any dojo mission or training dojo free training excluded"). Until then nothing
// kept them out: the master world even had two groups for the training room (world_hand.h, tables 35, 37 and 45: never used now). The enemies there still fight as everywhere else.
// Where: the nine dojo missions of the game, by their number (mission_class dojo-way in Nioh3BossRematch_bosses.tsv); wherever the enemies of the training room or of a lesson are the ones that live; and in its three rooms. Two
// of them are a part of Edo Castle, and the castle's own missions keep their adds: once an enemy of theirs was seen since the last load those rooms alone say nothing any more. ElNoOurs() == 4. Tests: tests/ai/dojo_test.c
#pragma once
#include <stdint.h>
static const uint32_t kDojoMission[9] = {0xF5E5, 0x6E65, 0x1A5E, 0xD759, 0xE18C, 0x9BE4, 0x26F3, 0xA0A1, 0x2826};   // the way of the warrior, of the ninja, of onmyo: novice, adept, veteran each
static const uint32_t kDojoTable[3] = {0x7F35446A, 0x817A3636, 0x98E88584}, kDojoCastle[3] = {0x2C93E9E4, 0x99F732BA, 0xC9DA7818};   // training room, two sets of lessons; Edo Castle: the later mission, the first one, the last climb
static int DojoTab(uint32_t t) { for (int i = 0; i < 3; ++i) if (kDojoTable[i] == t) return 1; return 0; }
static int DojoCastle(uint32_t t) { for (int i = 0; i < 3; ++i) if (kDojoCastle[i] == t) return 1; return 0; }
typedef struct { float x0, x1, y0, y1, z0, z1; int castle; } DojoRoom;   // castle: the room is a part of Edo Castle, and its missions pass through it
static const DojoRoom kDojoRoom[3] = {{72000, 78000, 3200, 4400, 54500, 57800, 1}, {74400, 77400, 1000, 1900, 37000, 40000, 1}, {8500, 10900, 900, 2000, 8500, 10300, 0}};   // training room and most lessons; the hall of Saito Fuku; the tutorial's room, a place of its own
static int DojoIn(const float p[3], float m) { for (int i = 0; i < 3; ++i) { const DojoRoom* r = &kDojoRoom[i]; if (p[0] > r->x0 - m && p[0] < r->x1 + m && p[1] > r->y0 - m && p[1] < r->y1 + m && p[2] > r->z0 - m && p[2] < r->z1 + m) return r->castle ? 1 : 2; } return 0; }
// table: of most of the enemies that live here (0 = none of a known one); castle: one of the castle was seen at this place. 0 = no dojo, 1 = a dojo mission, 2 = its enemies, 3 = one of its rooms
static int DojoAt(uint32_t mission, uint32_t table, int castle, const float* p) {
    for (int i = 0; i < 9; ++i) if (mission == kDojoMission[i]) return 1;
    if (DojoTab(table) && (!p || DojoIn(p, 6000.0f))) return 2;
    const int in = p ? DojoIn(p, 0) : 0; return in == 2 || (in && !castle && !DojoCastle(table)) ? 3 : 0; }
#ifndef RX_PURE_ONLY
static void DojoTick(void) {   // before anything is rolled: at once in a new place, else four times a second. It asks for the place itself: while there are no adds ElTick does not get that far
    static ULONGLONG t; static uint64_t pl; static int castle; const ULONGLONG now = GetTickCount64(); if (AiLoading()) { castle = 0; t = 0; return; } PsPlaceTick(); if (pl != g_ps_place) { pl = g_ps_place; castle = 0; t = 0; } if (now - t < 250) return; t = now;
    float p[4]; const uint64_t me = PlayerChar(); const int have = me && PlayerPos(p), mis = DojoAt((uint32_t)g_ps_place, 0, 1, 0); if (mis || !have || !DojoIn(p, 6000.0f)) { if (mis || have) g_do_here = mis; return; }   // far from it the list of enemies need not be read
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); int own = 0, cas = 0; for (int i = 0; i < n; ++i) { uint32_t id = 0; if (!RxAliveEnemy(l[i], me) || !RxRd32(l[i] + 4, &id)) continue; const int k = SdPidAt(id); if (k < 0 || kSdPid[k].tab >= SD_NTABLE) continue; own += DojoTab(kSdTable[kSdPid[k].tab]); cas += DojoCastle(kSdTable[kSdPid[k].tab]); }   // who lives now, not who did (SdLook keeps the last answer)
    castle |= cas > own; g_do_here = DojoAt((uint32_t)g_ps_place, own && own >= cas ? kDojoTable[0] : 0, castle, p); }
#endif
