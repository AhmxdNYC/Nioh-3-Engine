// gs_calc_test.c - Exhaustive offline tests for Guardian Spirit 3-phase speed & last-hitbox detection (gs_calc.h).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../gs_calc.h"

static void MakeHb(uint8_t* dst, uint16_t s, uint16_t e, uint16_t ln, uint16_t pw, uint16_t el) {
    memset(dst, 0, 192);
    memcpy(dst + 8, &s, 2);
    memcpy(dst + 10, &e, 2);
    memcpy(dst + 12, &ln, 2);
    memcpy(dst + 16, &pw, 2);
    memcpy(dst + 18, &el, 2);
}

int main(void) {
    // 1. All 56 Guardian Spirit skill words sorted & recognized; non-spirit words rejected.
    for (int i = 0; i < 56; ++i) {
        if (i > 0) assert(k_gs_words[i - 1] < k_gs_words[i]);
        assert(GsIsSpiritWord(k_gs_words[i]) == 1);
    }
    assert(GsIsSpiritWord(0) == 0);
    assert(GsIsSpiritWord(0xFFFFu) == 0);
    assert(GsIsSpiritWord(0xFFFFFFFFu) == 0);
    assert(GsIsSpiritWord(0x1234u) == 0);

    // 2. One action, two timed hitboxes (0x1CFA act 17283).
    GsFile f;
    memset(&f, 0, sizeof f);
    uint8_t hb[4 * 192];
    uint16_t evId[16] = {0}, evFr[16] = {0}; uint8_t evHit[16];
    memset(evHit, 1, sizeof evHit);
#define ACT(id, nx, sk, mot, nhb, nev) GsSummarizeAct(&f.acts[f.n++], id, nx, sk, mot, hb, nhb, evId, evFr, evHit, nev)
#define LASTACT (&f.acts[f.n - 1])
    MakeHb(hb, 22, 33, 11, 27, 30);
    MakeHb(hb + 192, 72, 88, 16, 70, 70);
    ACT(17283, 17000, 0x1CFA, 16250, 2, 0);
    GsCfg cfg = GsSanitize((GsCfg){120, 150, GS_AFTER_SPEED, 300, 1});
    GsEval ev = GsEvalAction(&f, 17283, 10.f, 0, 1, 0);
    assert(ev.state == GS_ST_WINDUP && ev.firstFrame == 22 && ev.lastFrame == 88 && ev.exitAct == 17000);
    assert(GsSpeedPct(&cfg, &ev) == 180);
    ev = GsEvalAction(&f, 17283, 50.f, 0, 1, 0);
    assert(ev.state == GS_ST_ACTIVE && GsSpeedPct(&cfg, &ev) == 120);
    ev = GsEvalAction(&f, 17283, 89.f, 1, 1, 0);  // a live hitbox is still open
    assert(ev.state == GS_ST_COLLIDER && !ev.canEnd && GsSpeedPct(&cfg, &ev) == 120);
    ev = GsEvalAction(&f, 17283, 88.f, 0, 1, 0);
    assert(ev.state == GS_ST_PAST_HIT && ev.canEnd && GsSpeedPct(&cfg, &ev) == 300);
    ev = GsEvalAction(&f, 17283, 0.f / 0.f, 0, 1, 1);  // unreadable frame: nothing is done
    assert(ev.state == GS_ST_UNKNOWN && !ev.canEnd);
    ev = GsEvalAction(&f, 4242, 88.f, 0, 1, 1);
    assert(ev.state == GS_ST_UNKNOWN && !ev.canEnd);

    // 3. Three actions in a row by "next" (0x1D35).
    MakeHb(hb, 15, 0xFFFF, 4, 10, 10);
    MakeHb(hb + 192, 53, 0xFFFF, 50, 25, 6);
    ACT(17137, 17138, 0x1D35, 1, 2, 0);
    MakeHb(hb, 0, 0xFFFF, 36, 25, 6);
    ACT(17138, 17139, 0x1D35, 2, 1, 0);
    MakeHb(hb, 36, 0xFFFF, 10, 100, 60);
    ACT(17139, 17000, 0x1D35, 3, 1, 0);
    assert(GsEvalAction(&f, 17137, 5.f, 0, 1, 0).state == GS_ST_WINDUP);
    assert(GsEvalAction(&f, 17137, 110.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17138, 40.f, 0, 1, 1).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17139, 20.f, 0, 1, 1).state == GS_ST_ACTIVE);
    ev = GsEvalAction(&f, 17139, 46.f, 0, 1, 1);
    assert(ev.state == GS_ST_PAST_HIT && ev.canEnd && ev.exitAct == 17000);
    assert(GsLeadsTo(&f, 17137, 17138) && !GsLeadsTo(&f, 17139, 17137));

    // 4. Recovery action without a hit (0x3A12 17119 -> 17263).
    MakeHb(hb, 8, 19, 11, 10, 6);
    ACT(17119, 17263, 0x3A12, 1, 1, 0);
    ACT(17263, 17000, 0x3A12, 2, 0, 0);
    ev = GsEvalAction(&f, 17119, 20.f, 0, 1, 0);
    assert(ev.state == GS_ST_PAST_HIT && ev.canEnd && ev.exitAct == 17000);
    ev = GsEvalAction(&f, 17263, 1.f, 0, 1, 1);
    assert(ev.state == GS_ST_PAST_HIT && ev.canEnd);

    // 5. Send-out at f40 (0x2DE3): not ended on the very frame, a few frames later.
    evId[0] = 20011; evFr[0] = 40;
    ACT(17190, 17000, 0x2DE3, 1, 0, 1);
    assert(GsEvalAction(&f, 17190, 20.f, 0, 1, 0).state == GS_ST_WINDUP);
    assert(GsEvalAction(&f, 17190, 40.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17190, 43.9f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17190, 44.f, 0, 1, 0).canEnd);

    // 6. Hitbox without a frame, started by event 10195 at f40 and f85, 30 frames long (0xA9E9).
    MakeHb(hb, 0xFFFF, 0xFFFF, 30, 37, 26);
    evId[0] = 10195; evFr[0] = 40;
    evId[1] = 10195; evFr[1] = 85;
    ACT(17188, 17000, 0xA9E9, 1, 1, 2);
    assert(GsEvalAction(&f, 17188, 30.f, 0, 1, 0).state == GS_ST_WINDUP);
    assert(GsEvalAction(&f, 17188, 118.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17188, 119.f, 0, 1, 0).canEnd);
    // the longest length must not wrap round to a small frame
    MakeHb(hb, 0xFFFF, 0xFFFF, 0xFFFF, 37, 26);
    ACT(17900, 17000, 0xA9E9, 1, 1, 2);
    assert(GsEvalAction(&f, 17900, 400.f, 0, 1, 1).state == GS_ST_ACTIVE);
    // a damaging hitbox with no frame at all: last hit not known, never ended
    ACT(17901, 17000, 0xA9E9, 1, 1, 0);
    assert(GsEvalAction(&f, 17901, 400.f, 0, 1, 1).state == GS_ST_UNKNOWN);

    // 7. Summon pose (0x0CB8 17009, event 10001 at f10).
    evId[0] = 10001; evFr[0] = 10;
    ACT(17009, 17000, 0x0CB8, 1, 0, 1);
    assert(GsEvalAction(&f, 17009, 5.f, 0, 1, 0).state == GS_ST_WINDUP);
    assert(GsEvalAction(&f, 17009, 12.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17009, 14.f, 0, 1, 0).canEnd);
    assert(GsEvalAction(&f, 17009, 5.f, 0, 0, 0).state == GS_ST_WINDUP);   // summons left out: wind-up ends with the call
    ev = GsEvalAction(&f, 17009, 60.f, 0, 0, 0);
    assert(ev.state == GS_ST_ACTIVE && !ev.canEnd);

    // 8. Loop that hits itself (0xFC53 17239).
    MakeHb(hb, 10, 48, 38, 40, 20);
    ACT(17239, 17239, 0xFC53, 1, 1, 0);
    ev = GsEvalAction(&f, 17239, 60.f, 0, 1, 0);
    assert(ev.state == GS_ST_ACTIVE && !ev.canEnd);

    // 8b. The hit comes in an action that only the follow-up list knows (0x86BA: 17208 loops, 17209 hits).
    ACT(17207, 17208, 0x86BA, 1, 0, 0);
    ACT(17208, 17208, 0x86BA, 2, 0, 0);
    assert(GsEvalAction(&f, 17208, 30.f, 0, 1, 0).state == GS_ST_UNKNOWN);
    GsAddFollow(LASTACT, 17209, -1);
    MakeHb(hb, 8, 0xFFFF, 6, 40, 20);
    ACT(17209, 17000, 0x86BA, 3, 1, 0);
    assert(GsEvalAction(&f, 17207, 90.f, 0, 1, 0).state == GS_ST_WINDUP);
    assert(GsEvalAction(&f, 17208, 300.f, 0, 1, 1).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17209, 14.f, 0, 1, 1).canEnd);
    // 8c. A follow-up press with a window (0x4346): the press stays possible, then the rest is over.
    ACT(17287, 17000, 0x4346, 1, 1, 0);
    GsAddFollow(LASTACT, 17299, 60);
    ACT(17299, 17000, 0x4346, 2, 1, 0);
    assert(GsEvalAction(&f, 17287, 60.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17287, 61.f, 0, 1, 0).canEnd);
    // 8d. A variant of the same motion goes on at the same frame: its hits are over too (0xB05D 17007/17008).
    ACT(17007, 17000, 0xB05D, 7, 1, 0);
    GsAddFollow(LASTACT, 17008, -1);
    MakeHb(hb, 20, 0xFFFF, 6, 40, 20);
    ACT(17008, 17000, 0xB05D, 7, 1, 0);
    assert(GsEvalAction(&f, 17007, 15.f, 0, 1, 0).state == GS_ST_ACTIVE);
    assert(GsEvalAction(&f, 17007, 26.f, 0, 1, 0).canEnd);
    // 8e. A full follow-up list is never taken for the whole one.
    for (int i = 0; i <= GS_MAX_FOLLOW; ++i) GsAddFollow(LASTACT, 17008, 1);
    assert(LASTACT->nf == GS_MAX_FOLLOW && GsEvalAction(&f, 17008, 90.f, 0, 1, 1).state == GS_ST_UNKNOWN);
    // 8f. Follow-up record: window named by a word of the row, switched-off kinds.
    uint8_t rec[0x80] = {0}, row[0x150] = {0}; uint16_t tg[6]; int we = 0;
    int16_t v = -101; memcpy(rec + 0x0E, &v, 2);
    v = 77; memcpy(row + 0x24, &v, 2);
    uint16_t t0 = 17299; memcpy(rec, &t0, 2);
    assert(GsReadFollow(rec, row, tg, &we) && we == 77 && tg[0] == 17299);
    v = -1; memcpy(row + 0x24, &v, 2);
    assert(GsReadFollow(rec, row, tg, &we) && we == GS_ALWAYS);
    rec[0x19] = 0xFF;
    assert(!GsReadFollow(rec, row, tg, &we));

    // 9. Config clamp & Off mode check.
    GsCfg off = GsSanitize((GsCfg){100, 100, GS_AFTER_OFF, 999, 0});
    assert(!GsAnyActive(&off) && off.afterSpeed == 500);
    GsCfg slow = GsSanitize((GsCfg){10, 10, GS_AFTER_END, 50, 1});
    assert(slow.overallSpeed == 50 && slow.windupSpeed == 50 && slow.afterSpeed == 100 && GsAnyActive(&slow));
    // all at the default: exactly 100 % in every state
    for (int st = GS_ST_NONE; st <= GS_ST_UNKNOWN; ++st) {
        GsEval e2 = {st, 0, 0, 17000, 1};
        assert(GsSpeedPct(&off, &e2) == 100);
    }

    printf("gs_calc_test: ALL PASS\n");
    return 0;
}
