// Boss-match state published by Nioh3BossRematch (TASK #196044).
// Style Meter reads this one entry. It does not call FormUseTick, InMatch, or g_bossSlot.
// version 1. phase: 0 idle, 1 running, 2 the match ended since the previous query.
#ifndef N3_BM_API_H
#define N3_BM_API_H
#include <stdint.h>
#define N3_BOSSMATCH_VERSION 1
typedef struct N3BossMatch {
    uint32_t version;
    int inMatch;
    int bossSlot;
    int phase;
    unsigned formUseTick;  // 0 since S25: the soul-form tick is Nioh3SoulCores_FormUseTick (Nioh3SoulCores.dll)
} N3BossMatch;
#endif
