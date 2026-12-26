// rules_calc.h - the Fight options the Bosses tool keeps for every mode (bosses_abi.h v6, N3_BR_*): their limits, what counts now, who carries
// them out. Pure, no Windows call. Test: tests/rules_calc_test.c.
#ifndef N3_BOSSES_RULES_CALC_H
#define N3_BOSSES_RULES_CALC_H
#include <stdint.h>
#include "../../shared/abi/bosses_abi.h"

enum { BR_FRESH_MS = 3000 };  // the mod that carries them out, and a mode that fixes them, are gone this long after their last word
typedef struct { const char* key; int def, lo, hi, step; } BrSpec;  // step 0 = on / off
static const BrSpec kBrSpec[N3_BR_OWN] = {  // by N3_BR_*; the keys as they were in Training's ini
    {"DeathBlowRequired", 1, 0, 1, 0},
    {"KiBreakNoFinisher", 0, 0, 1, 0},
    {"BossLoot", 0, 0, 1, 0},
    {"CutsceneOnKill", 0, 0, 1, 0},
    {"FinisherKillTimeoutMs", 6000, 500, 30000, 500},
    {"KiBreakHp0WindowMs", 1000, 200, 5000, 100},
};
typedef struct {
    int v[N3_BR_OWN];
    int saved;        // the player's file is there (or a value was set): nothing is carried over any more
    uint64_t hostAt, bits, fixAt;
} BrRules;

static inline int BrFit(int r, int v) { return v < kBrSpec[r].lo ? kBrSpec[r].lo : v > kBrSpec[r].hi ? kBrSpec[r].hi : v; }
static inline void BrInit(BrRules* b) { for (int r = 0; r < N3_BR_OWN; ++r) b->v[r] = kBrSpec[r].def; b->saved = 0; b->hostAt = b->bits = b->fixAt = 0; }
static inline int BrFresh(uint64_t at, uint64_t now) { return at && now - at <= BR_FRESH_MS; }
static inline int BrFixed(const BrRules* b, uint64_t now) { return BrFresh(b->fixAt, now); }
static inline uint64_t BrReady(const BrRules* b, uint64_t now) { return BrFresh(b->hostAt, now) ? b->bits : 0; }
static inline int BrValue(const BrRules* b, int r, uint64_t now) { return r < 0 || r >= N3_BR_OWN ? -1 : BrFixed(b, now) ? kBrSpec[r].def : b->v[r]; }
// dir 0: value as given; else one step. An on / off rule: right = on, left = off. Returns the new value, -1 = refused
static inline int BrSet(BrRules* b, int r, int value, int dir, uint64_t now) {
    if (r < 0 || r >= N3_BR_OWN || BrFixed(b, now)) return -1;
    b->saved = 1;
    return b->v[r] = BrFit(r, !dir ? value : kBrSpec[r].step ? b->v[r] + (dir > 0 ? kBrSpec[r].step : -kBrSpec[r].step) : dir > 0);
}
// rules_before_set takes this: nothing, or plain signs that rules_before() has room for
static inline int BrPlain(const char* s) {
    int n = 0;
    for (; s && s[n]; ++n) if (n >= N3_BR_BEFORE - 1 || s[n] < 0x20 || s[n] > 0x7E) return 0;
    return 1;
}
static inline int BrCarry(BrRules* b, const int* v, int n) {
    if (b->saved || !v) return 0;
    for (int r = 0; r < N3_BR_OWN && r < n; ++r) if (v[r] >= 0) b->v[r] = BrFit(r, v[r]);
    b->saved = 1;
    return 1;
}
#endif
