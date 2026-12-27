// user 2026-12-25 ("Rodrigo seems to have a state where he no longer summons his sword and then he has some new moves like a fireball
// explosion ... add the option to instantly put him in that state"). Built-in later-phase facts for bosses whose phase is not tied to HP,
// applied over Nioh3Training_boss_moves.tsv when Training loads it (the file is rewritten by the game session, so the facts live here).
// Pure, no game reads (tests/boss_phase_rules_test.c runs the same code).
//
// Rodrigo & Cerberus (DLC2 final boss, mission R4A21, chr 478923), from the boss AI script (static, game v3.0.2) + the 2026-12-24/25 logs:
//  - his fresh-move behaviour tree (AI container /6D/56AA4B8F..) splits on condition 27355: value 8813 = sword moves only, 21461 = the same
//    sword moves + the fire set (0x55F0 group, 0x5604 / 0x5607 chains, 0x59D8 / 0x59D9, 0x61A8 (+0x1911), 0x5618, 0x560E, 0x55FA, 0x56E0,
//    0x4E59, 0x4E5C chain, 0x5726);
//  - in 5 logged boss lives the fire set never came before his action 0x4E35 (plan 12, motion 6920; once 0x4E40, motion 30100) and came
//    39 times after it; his sword summon 0x4E5A fell from 4.6 % of his moves to 2 %, the Dark Realm call 0x5DC3 -> 0x4E3F from 2.4 % to 1 %;
//  - 0x4E35 came at 80, 74, 58, 42, 36 % HP: not an HP threshold (his follow-up tree 2 starts it when its own conditions hold).
// So 'Start the fire phase now' plays his own 0x4E35 (SetActionID's forced transition, the Repeat move path) and changes no HP / Ki / AI.
#pragma once
#include <stdint.h>
#include "move_states.h"

enum { BPR_ACTS = 4, BPR_LATER = 32 };
typedef struct {
    uint32_t chr;
    const char* name;   // menu text: 'Start his <name> now'
    const char* tab;    // Move list page tab for MS_LOW
    uint8_t noHp;       // 1 = the phase is not HP based: never set the boss HP for it
    uint16_t acts[BPR_ACTS];    // his own phase-change actions, the first one is the one played on request; 0 ends the list
    uint16_t later[BPR_LATER];  // moves his AI starts only after it; 0 ends the list
} BprRule;

static const BprRule kBprRules[] = {
    {478923, "fire phase (sword away)", "Fire phase", 1, {0x4E35, 0x4E40, 0, 0},
     {0x55F0, 0x55F1, 0x55F2, 0x55FA, 0x5604, 0x5605, 0x5606, 0x5607, 0x5608, 0x5609, 0x560E, 0x5618, 0x59D8, 0x59D9, 0x61A8, 0x1911,
      0x56E0, 0x4E59, 0x4E5C, 0x4E5D, 0x4E5E, 0x5726, 0}},
};

// user 2026-12-25 ("the Rodrigo big explosion I set him to keep doing ... make sure this is in the full move list"): later-phase
// moves the game's action data files as movement (kind 'M': no attack block, the blast is a spawned object), so the Move list put them in
// 'Non-attack animations' (hidden on every state page and behind 'show twitches'). Logged live 2026-12-25: Rodrigo 0x59D9 (after his 0x3FB
// step, ~6.1 s; repeated 39 times with Shift + 2 from 11:37), 0x59D8 and 0x5604 (12:05 / 11:55). Listed as attacks with this name (menu + Shift + M panel).
typedef struct { uint32_t chr; uint16_t id; const char* name; } BprAttackName;
static const BprAttackName kBprAttackNames[] = {
    {478923, 0x59D9, "Big fire explosion (fire phase)"},
    // user 2026-12-25 12:05 ("log this new fireball move he just started doing"): 0x59D8, his own AI after a 0x3FD step at 12:05:23, then
    // Shift + 2 from 12:05:27 (~6.1 s, kind 'M' like 0x59D9). 0x5604 (chain 0x5604 > 0x5605 > 0x5606, first piece kind 'M') was the
    // move repeated 11:55-12:04 (own AI 11:55:31 after 0x3FD), so it is listed too.
    {478923, 0x59D8, "Fireball blast (fire phase)"},
    {478923, 0x5604, "Fire combo, 3 parts (fire phase)"},
    // user 2026-12-25 14:3x ("log all the new moves you've found"): the rest of his fire set seen today, named after what they are
    {478923, 0x61A8, "Fireball, 2 hits (fire phase)"},
    {478923, 0x1911, "Fireball follow-up, 7 hits (fire phase)"},
    {478923, 0x55F0, "6-hit fire combo, part 1 (fire phase)"},
    {478923, 0x55F1, "6-hit fire combo, part 2 (fire phase)"},
    {478923, 0x55F2, "6-hit fire combo, part 3 (fire phase)"},
};
// user 2026-12-25 14:3x ("he just did a 6 hit combo, when I repeat that move, it's just a 4 hit combo ... log it as a 6 hit combo so we
// know what it is and can get him to repeat it easily"). Multi-piece combos his own AI chains (the next piece starts straight from the
// previous one, no idle / step between), mined from the 2026-12-25 Training logs (07:29-14:29, own AI only: repeat-armed stretches left
// out; a combo counts only when every piece but the last ran >= 500 ms, i.e. was not cut by a hit). Hits per piece = his AI plan table
// (the generated move lists, Rodrigo & Cerberus.txt), 0xFF = no hit data (the piece's hit is a spawned object). ms = median of how
// long each piece ran in his own combos (the whole-combo repeat waits at least that long before the next piece). page = Move list page.
// The Move list page lists each as ONE row; A repeats the whole combo (Repeat move on the head + Nioh3Training_SetRepeatCombo).
enum { BPR_COMBO_MAX = 6 };
typedef struct {
    uint32_t chr; const char* name; uint8_t page; uint8_t n;
    uint16_t ids[BPR_COMBO_MAX]; uint16_t ms[BPR_COMBO_MAX]; uint8_t hits[BPR_COMBO_MAX]; uint16_t seen;
    uint8_t force;   // 1 = his AI never picks the head fresh (follow-up tree only): Repeat forces it from rest (the pieces are automatic)
    uint8_t autoChain;  // 1 = the move file chains the pieces itself (input 0xFFFF), 0 = AI follow-up plans (tree 2)
    const char* why;  // what the script says (menu footer)
} BprCombo;
static const BprCombo kBprCombos[] = {
    // regular (sword) page
    {478923, "9-hit combo (4 + 1 + 4)", MS_REG, 3, {0x5212, 0x520A, 0x4E5B}, {2992, 1360, 2625}, {4, 1, 4}, 28, 0, 0, "plan 16 (fresh) > input 0x0 > 0x520A (follow-up plan 15) > input 0x4D > 0x4E5B (plan 80)"},
    {478923, "6-hit sword combo (2 + 4)", MS_REG, 2, {0x521C, 0x533E}, {2828, 2515}, {2, 4}, 45, 0, 0, "plan 17 (fresh) > input 0x4D > 0x533E (follow-up plan 64)"},
    {478923, "7-hit combo (1 + 1 + 1 + 4)", MS_REG, 4, {0x5208, 0x5209, 0x520A, 0x4E5B}, {1047, 672, 1203, 2609}, {1, 1, 1, 4}, 21, 0, 0, "plan 13 > 0x5209 (plan 14) > 0x520A (plan 15) > 0x4E5B (plan 80): input 0x0 / 0x4D follow-ups"},
    {478923, "3-hit quick combo (1 + 1 + 1)", MS_REG, 3, {0x5208, 0x5209, 0x4E56}, {1054, 703, 2687}, {1, 1, 1}, 34, 0, 0, "plan 13 > 0x5209 (plan 14) > 0x4E56 (plan 74): input 0x0 follow-ups"},
    // fire phase page (after his 0x4E35)
    {478923, "6-hit fire combo (2 + 2 + 2)", MS_LOW, 3, {0x55F0, 0x55F1, 0x55F2}, {1828, 1641, 2578}, {2, 2, 2}, 7, 0, 0, "plans 20 > 21 > 22 (group 6), input 0x43 at each piece"},
    {478923, "Fireball + 7-hit follow-up (2 + 7)", MS_LOW, 2, {0x61A8, 0x1911}, {1828, 7500}, {2, 7}, 19, 0, 1, "move file: 0x61A8 > 0x1911 automatic only while condition 19 holds (17 of 39 of his own 0x61A8)"},
    {478923, "Fire combo A, 5+ hits (? + 2 + 3)", MS_LOW, 3, {0x5604, 0x5605, 0x5606}, {1594, 1531, 3578}, {0xFF, 2, 3}, 29, 0, 1, "move file: automatic 0x5604 > 0x5605 (> 0x5605 again while condition 108) > 0x5606"},
    {478923, "Fire combo B, 5+ hits (? + 2 + 3)", MS_LOW, 3, {0x5607, 0x5608, 0x5609}, {719, 1546, 3563}, {0xFF, 2, 3}, 3, 1, 1, "move file: automatic 0x5607 > 0x5608 > 0x5609; head only in his follow-up tree (forced from rest)"},
};
enum { BPR_COMBO_N = (int)(sizeof kBprCombos / sizeof kBprCombos[0]) };
// user 2026-12-25 17:0x (logs 11:55-16:46, both Rodrigo move-file combos): the middle piece's second pass (0x5605 / 0x5608 > itself while
// condition 0x6C) only happens while his AI runs: forced heads with the AI on gave the full piece every time (0x5608 27 of 27, 1438-1766
// ms; Fire combo B 16:44-16:46 = 3/3 x12), forced heads under Stand still never did (0x5608 74 of 74 cut to 703-906 ms). So a combo the
// move file chains by itself (autoChain) starts with its head forced from rest (his AI on), like Fire combo B already did; waiting for his
// own fresh pick of 0x5604 never came in game (16:23-16:31). AI-plan combos (autoChain 0) still need his own plan (forced 0x55F0 never
// went on to 0x55F1, 13:59:38-13:59:52).
static inline int BprComboForce(const BprCombo* c) { return c ? (c->force || c->autoChain) : 0; }
// the k-th combo of boss chr (k from 0), 0 = none
static inline const BprCombo* BprComboAt(uint32_t chr, int k) {
    for (int i = 0; i < BPR_COMBO_N; ++i) if (kBprCombos[i].chr == chr && k-- == 0) return &kBprCombos[i];
    return 0;
}
// the table combo whose pieces are exactly ids[0..n) (a Shift + 2 capture), 0 = none
static inline const BprCombo* BprComboMatch(uint32_t chr, const uint32_t* ids, int n) {
    for (int i = 0; i < BPR_COMBO_N; ++i) {
        const BprCombo* c = &kBprCombos[i];
        if (c->chr != chr || c->n != n) continue;
        int k = 0; while (k < n && c->ids[k] == ids[k]) ++k;
        if (k == n) return c;
    }
    return 0;
}
// planned hits of the pieces ids[0..n) of boss chr (from the combo table), *unknown = 1 when a piece has no hit data
static inline int BprComboHits(const BprCombo* c, int played, int* unknown) {
    int h = 0; if (unknown) *unknown = 0;
    for (int k = 0; c && k < played && k < c->n; ++k) { if (c->hits[k] == 0xFF) { if (unknown) *unknown = 1; } else h += c->hits[k]; }
    return h;
}
// the one-line check after a combo repeat: "3/3" or "2/3: 0x55F1 skipped" (played = the pieces in the order they played)
static inline void BprComboVerdict(const uint32_t* want, int nw, const uint32_t* played, int np, char* out, size_t cap) {
    int got = 0, k = 0; char miss[48] = ""; size_t o = 0;
    for (int w = 0; w < nw; ++w) {
        int f = 0; for (int j = k; j < np; ++j) if (played[j] == want[w]) { f = 1; k = j + 1; break; }
        if (f) ++got; else if (o < sizeof miss) o += (size_t)snprintf(miss + o, sizeof miss - o, "%s0x%X", o ? ", " : "", want[w]);
    }
    if (got == nw) snprintf(out, cap, "%d/%d", got, nw); else snprintf(out, cap, "%d/%d: %s skipped", got, nw, miss);
}
static inline const char* BprAttackNameOf(uint32_t chr, uint32_t id) {
    for (unsigned i = 0; i < sizeof kBprAttackNames / sizeof kBprAttackNames[0]; ++i)
        if (kBprAttackNames[i].chr == chr && kBprAttackNames[i].id == id) return kBprAttackNames[i].name;
    return 0;
}
static inline const BprRule* BprFind(uint32_t chr) {
    for (unsigned i = 0; i < sizeof kBprRules / sizeof kBprRules[0]; ++i) if (kBprRules[i].chr == chr) return &kBprRules[i];
    return 0;
}
static inline int BprIsLater(const BprRule* r, uint32_t id) {
    if (!r) return 0;
    for (int k = 0; k < BPR_LATER && r->later[k]; ++k) if (r->later[k] == id) return 1;
    return 0;
}
// the phase-change action to play for boss chr: the rule's first one, else the file's most used phase row (Demon of Pride 0x4E42), 0 = none
static inline uint32_t BprPhaseAction(const MsTable* t, uint32_t chr) {
    const BprRule* r = BprFind(chr);
    if (r && r->acts[0]) return r->acts[0];
    return t ? MsPhaseAction(t, chr) : 0;
}
// write the rules into the loaded table: phase = 1 on the phase-change actions, script = later phase on the later moves (rows are added
// when missing, a name a person wrote is kept, an 'extra layer' row (phase 2) or a never-started row (script 9) is left alone).
// Returns the rows changed.
static inline int BprApply(MsTable* t) {
    int changed = 0;
    if (!t) return 0;
    for (unsigned i = 0; i < sizeof kBprRules / sizeof kBprRules[0]; ++i) {
        const BprRule* r = &kBprRules[i];
        for (int k = 0; k < BPR_ACTS && r->acts[k]; ++k) {
            MsRow* m = MsGet(t, r->chr, r->acts[k]);
            if (!m || m->phase == 2) continue;
            if (m->phase != 1) { m->phase = 1; ++changed; }
            if (!m->name[0]) { snprintf(m->name, MS_NAME, "Phase change: %s", r->name); ++changed; }
        }
        for (int k = 0; k < BPR_LATER && r->later[k]; ++k) {
            MsRow* m = MsGet(t, r->chr, r->later[k]);
            if (!m || m->script == MS_SCRIPT_UNUSED || m->phase == 2) continue;
            if (m->script != MS_SCRIPT_LOW) { m->script = MS_SCRIPT_LOW; ++changed; }
            const char* an = BprAttackNameOf(r->chr, r->later[k]);
            if (an && !m->name[0]) { snprintf(m->name, MS_NAME, "%s", an); ++changed; }
        }
    }
    return changed;
}
