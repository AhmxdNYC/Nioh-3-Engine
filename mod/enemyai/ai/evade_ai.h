// evade_ai.h - PURE part of the boss PERFECT EVADE (2026-12-08, user design). Ninja-style weapons (ninja sword, dual ninja swords, hatchets, talons,
// kusarigama, splitstaves, tonfas) have no guard / deflect; their perfect evade is a dodge made at the last possible moment that costs no Ki - the first
// ~15 frames of the evade carry the property, the same way the first ~20 frames of a guard carry the deflect. Samurai weapons (cestus, axe, switchglaive,
// odachi, spear, dual katana, katana) deflect (deflect_ai.h). The hook is the same pattern read (deflect_read.h) as the deflect: a human boss whose move
// file has no raise acts but is a ninja file (evade_acts_gen.h) is forced into one of its dodge acts so the player's attack lands inside the first frames.
// Used by deflect_ai.h (DaTick); unit test tests/evade_ai_test.c.
#ifndef EVADE_AI_H
#define EVADE_AI_H
#include <stdint.h>
#include "evade_acts_gen.h"
static int EvFindRow(uint32_t file) { for (int i = 0; i < EV_NFILES; ++i) if (kEvRows[i].file == file) return i; return -1; }
// 2026-12-08 user: Blood-Spurting Ogin (claws) is the test boss but her move file is not in the move sheet. "da evlearn 1": a boss whose file has no raise act and no
// table row is treated as a ninja-weapon boss and its OWN dodge acts are learned from the dodges it makes by itself (back / sides); the log names the file so it can be added to gen_evade_acts.py.
static int g_ev_learn;
typedef struct { uint32_t file; uint16_t act[4]; } EvLrn;
static EvLrn g_ev_l[8]; static int g_ev_nl;
static int EvSlotOfMotion(unsigned mo) { return (mo == 1091 || mo == 1096) ? 0 : (mo == 1092 || mo == 1097) ? 1 : (mo == 1093 || mo == 1098) ? 2 : (mo == 1090 || mo == 1095) ? 3 : -1; }
static EvLrn* EvLrnOf(uint32_t file, int make) { for (int i = 0; i < g_ev_nl; ++i) if (g_ev_l[i].file == file) return &g_ev_l[i]; if (!make || g_ev_nl >= 8) return 0; g_ev_l[g_ev_nl].file = file; return &g_ev_l[g_ev_nl++]; }
// returns 1 when a new act was learned (for the log)
static int EvLearn(uint32_t file, unsigned mo, uint32_t act) { const int sl = EvSlotOfMotion(mo); if (!g_ev_learn || !file || sl < 0 || act == 0 || act > 0xFFFF) return 0; EvLrn* l = EvLrnOf(file, 1); if (!l || l->act[sl] == act) return 0; l->act[sl] = (uint16_t)act; return 1; }
static const uint16_t* EvActs(uint32_t file) { const int r = EvFindRow(file); if (r >= 0) return kEvRows[r].act; const EvLrn* l = EvLrnOf(file, 0); return l ? l->act : 0; }
// is this move file a ninja-style weapon file that has at least one dodge act? (ninja rows; the katana TEST rows only while g_ev_test)
static int g_ev_test;   // console "da evtest 1": the TEST rows (ordinary katana files) count as ninja files, so the evade can be tried on one spawnable katana soldier
// elites spawned by the mod (elite.h ElSpawned) whose move file is known but whose live file guess (reactions.h RxFileOf, a vote over the row block) can flip to the common file
static uint32_t EvEliteFile(const char* name) { static const struct { const char* n; uint32_t f; } k[] = { { "Blood-Spurting Ogin", 0xB6BEDC40u } }; for (unsigned i = 0; i < sizeof k / sizeof k[0]; ++i) if (name) { const char* a = name; const char* b = k[i].n; while (*a && *a == *b) { ++a; ++b; } if (!*a && !*b) return k[i].f; } return 0; }
static int EvHasDodge(uint32_t file) { const int r = EvFindRow(file); const uint16_t* a = EvActs(file); if (!a || (r >= 0 && !kEvRows[r].ninja && !g_ev_test)) return 0; for (int i = 0; i < 4; ++i) if (a[i]) return 1; return 0; }
// dodge motions on the defender side (1080-1083 steps, 1090-1098 dodges)
static int EvIsDodgeMotion(unsigned mo) { return (mo >= 1080 && mo <= 1083) || (mo >= 1090 && mo <= 1098); }
// pick a dodge act: backPct % the BACK dodge (away from the attacker), otherwise one of the two side dodges; falls back to whatever the file has. r = random 0..99 + side bit
static uint32_t EvPickAct(uint32_t file, int backPct, uint32_t r) {
    const uint16_t* a = EvActs(file); if (!a) return 0;
    if ((int)(r % 100u) < backPct && a[0]) return a[0];
    const uint32_t s1 = a[1], s2 = a[2]; const uint32_t side = (r >> 8) & 1u ? s2 : s1; if (side) return side;
    if (s1) return s1;
    if (s2) return s2;
    if (a[0]) return a[0];
    return a[3];
}
// ms after the player's attack act started at which the dodge must be forced so the hit lands leadFrames (60 fps) into the dodge; never negative
static int EvDueMs(int firstHitFrame, int leadFrames) { const int f = firstHitFrame - leadFrames; return f <= 0 ? 0 : (f * 1000 + 59) / 60; }
// can this enemy start a dodge now? not in a hit reaction / knockdown (motion >= 30000), not already dodging, not in a guard-hit
static int EvCanDodge(unsigned mo) { return mo < 30000 && !EvIsDodgeMotion(mo) && !(mo >= 2063 && mo <= 2069); }
#endif
