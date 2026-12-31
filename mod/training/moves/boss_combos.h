// boss_combos.h - combos a boss's AI plays by itself, piece by piece, that the game's own link table does not show as one chain (those are the Move
// chains of boss_sequences.h). First made by Zack7214 in public v2.0.30 (boss_phase_rules.h). Pure data and rules, no game access. C and C++.
// The repeat of one: move_combo.h. Menu: menu/combo_rows_menu.h. Test: Nioh3Training/tests/boss_combos_test.c.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "move_states.h"

// user 2026-12-25 14:3x ("he just did a 6 hit combo, when I repeat that move, it's just a 4 hit combo ... log it as a 6 hit combo so we
// know what it is and can get him to repeat it easily"). Multi-piece combos his own AI chains (the next piece starts straight from the
// previous one, no idle / step between), mined from the 2026-12-25 Training logs (07:29-14:29, own AI only: repeat-armed stretches left
// out; a combo counts only when every piece but the last ran >= 500 ms, i.e. was not cut by a hit). Hits per piece = his AI plan table
// (the generated move lists, Rodrigo & Cerberus.txt), 0xFF = no hit data (the piece's hit is a spawned object). ms = median of how
// long each piece ran in his own combos (the whole-combo repeat waits at least that long before the next piece). state = where he uses it
// (move_states.h). The Move chains page lists each as ONE row; A repeats the whole combo (Repeat move on the head + Nioh3Training_SetRepeatCombo).
enum { BOSS_COMBO_MAX = 6 };
typedef struct {
    uint32_t chr; const char* name; uint8_t state; uint8_t n;
    uint16_t ids[BOSS_COMBO_MAX]; uint16_t ms[BOSS_COMBO_MAX]; uint8_t hits[BOSS_COMBO_MAX]; uint16_t seen;
    uint8_t force;   // 1 = his AI never picks the head fresh (follow-up tree only): Repeat forces it from rest (the pieces are automatic)
    uint8_t autoChain;  // 1 = the move file chains the pieces itself (input 0xFFFF), 0 = AI follow-up plans (tree 2)
    const char* why;  // what the script says (menu footer)
} BossCombo;
static const BossCombo kBossCombos[] = {
    // regular (sword) page
    {478923, "9-hit combo (4 + 1 + 4)", MST_NORMAL, 3, {0x5212, 0x520A, 0x4E5B}, {2992, 1360, 2625}, {4, 1, 4}, 28, 0, 0, "plan 16 (fresh) > input 0x0 > 0x520A (follow-up plan 15) > input 0x4D > 0x4E5B (plan 80)"},
    {478923, "6-hit sword combo (2 + 4)", MST_NORMAL, 2, {0x521C, 0x533E}, {2828, 2515}, {2, 4}, 45, 0, 0, "plan 17 (fresh) > input 0x4D > 0x533E (follow-up plan 64)"},
    {478923, "7-hit combo (1 + 1 + 1 + 4)", MST_NORMAL, 4, {0x5208, 0x5209, 0x520A, 0x4E5B}, {1047, 672, 1203, 2609}, {1, 1, 1, 4}, 21, 0, 0, "plan 13 > 0x5209 (plan 14) > 0x520A (plan 15) > 0x4E5B (plan 80): input 0x0 / 0x4D follow-ups"},
    {478923, "3-hit quick combo (1 + 1 + 1)", MST_NORMAL, 3, {0x5208, 0x5209, 0x4E56}, {1054, 703, 2687}, {1, 1, 1}, 34, 0, 0, "plan 13 > 0x5209 (plan 14) > 0x4E56 (plan 74): input 0x0 follow-ups"},
    // fire phase page (after his 0x4E35)
    {478923, "6-hit fire combo (2 + 2 + 2)", MST_LOW, 3, {0x55F0, 0x55F1, 0x55F2}, {1828, 1641, 2578}, {2, 2, 2}, 7, 0, 0, "plans 20 > 21 > 22 (group 6), input 0x43 at each piece"},
    {478923, "Fireball + 7-hit follow-up (2 + 7)", MST_LOW, 2, {0x61A8, 0x1911}, {1828, 7500}, {2, 7}, 19, 0, 1, "move file: 0x61A8 > 0x1911 automatic only while condition 19 holds (17 of 39 of his own 0x61A8)"},
    {478923, "Fire combo A, 5+ hits (? + 2 + 3)", MST_LOW, 3, {0x5604, 0x5605, 0x5606}, {1594, 1531, 3578}, {0xFF, 2, 3}, 29, 0, 1, "move file: automatic 0x5604 > 0x5605 (> 0x5605 again while condition 108) > 0x5606"},
    {478923, "Fire combo B, 5+ hits (? + 2 + 3)", MST_LOW, 3, {0x5607, 0x5608, 0x5609}, {719, 1546, 3563}, {0xFF, 2, 3}, 3, 1, 1, "move file: automatic 0x5607 > 0x5608 > 0x5609; head only in his follow-up tree (forced from rest)"},
};
enum { BOSS_COMBO_N = (int)(sizeof kBossCombos / sizeof kBossCombos[0]) };
// user 2026-12-25 17:0x (logs 11:55-16:46, both Rodrigo move-file combos): the middle piece's second pass (0x5605 / 0x5608 > itself while
// condition 0x6C) only happens while his AI runs: forced heads with the AI on gave the full piece every time (0x5608 27 of 27, 1438-1766
// ms; Fire combo B 16:44-16:46 = 3/3 x12), forced heads under Stand still never did (0x5608 74 of 74 cut to 703-906 ms). So a combo the
// move file chains by itself (autoChain) starts with its head forced from rest (his AI on), like Fire combo B already did; waiting for his
// own fresh pick of 0x5604 never came in game (16:23-16:31). AI-plan combos (autoChain 0) still need his own plan (forced 0x55F0 never
// went on to 0x55F1, 13:59:38-13:59:52).
static inline int BossComboForce(const BossCombo* c) { return c ? (c->force || c->autoChain) : 0; }
// the k-th combo of boss chr (k from 0), 0 = none
static inline const BossCombo* BossComboAt(uint32_t chr, int k) {
    for (int i = 0; i < BOSS_COMBO_N; ++i) if (kBossCombos[i].chr == chr && k-- == 0) return &kBossCombos[i];
    return 0;
}
// the table combo whose pieces are exactly ids[0..n) (a Shift + 2 capture), 0 = none
static inline const BossCombo* BossComboMatch(uint32_t chr, const uint32_t* ids, int n) {
    for (int i = 0; i < BOSS_COMBO_N; ++i) {
        const BossCombo* c = &kBossCombos[i];
        if (c->chr != chr || c->n != n) continue;
        int k = 0; while (k < n && c->ids[k] == ids[k]) ++k;
        if (k == n) return c;
    }
    return 0;
}
// planned hits of the pieces ids[0..n) of boss chr (from the combo table), *unknown = 1 when a piece has no hit data
static inline int BossComboHits(const BossCombo* c, int played, int* unknown) {
    int h = 0; if (unknown) *unknown = 0;
    for (int k = 0; c && k < played && k < c->n; ++k) { if (c->hits[k] == 0xFF) { if (unknown) *unknown = 1; } else h += c->hits[k]; }
    return h;
}
// the one-line check after a combo repeat: "3/3" or "2/3: 0x55F1 skipped" (played = the pieces in the order they played)
static inline void BossComboVerdict(const uint32_t* want, int nw, const uint32_t* played, int np, char* out, size_t cap) {
    int got = 0, k = 0; char miss[48] = ""; size_t o = 0;
    for (int w = 0; w < nw; ++w) {
        int f = 0; for (int j = k; j < np; ++j) if (played[j] == want[w]) { f = 1; k = j + 1; break; }
        if (f) ++got; else if (o < sizeof miss) o += (size_t)snprintf(miss + o, sizeof miss - o, "%s0x%X", o ? ", " : "", want[w]);
    }
    if (got == nw) snprintf(out, cap, "%d/%d", got, nw); else snprintf(out, cap, "%d/%d: %s skipped", got, nw, miss);
}
