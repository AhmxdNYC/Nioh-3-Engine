// style_fight_log.h - Style Meter glue for the "stylemeter" service (shared/abi/stylemeter_abi.h): every finished boss fight's grade and
// score, kept in a ring (shared/sm_fight_log_calc.h) for Boss Rush's end card (bossrush/bossrush_style.h). Read only: it
// never changes scoring or the result card. Included by style_meter_game.h after g_sr / g_cfg_sr* / SmCardOn.
#include "../shared/sm_fight_log_calc.h"
static SmFightRing g_sm_fights; static SRWLOCK g_sm_fights_lock = SRWLOCK_INIT;
// a finished fight (game thread, after ScRecordResult named it)
static void SmFightLogPush(const SrResult* r) {
    AcquireSRWLockExclusive(&g_sm_fights_lock);
    const uint32_t seq = SmFightPush(&g_sm_fights, r->grade, r->score, r->ms, r->n.damaged, r->name);
    SmFightPushPts(&g_sm_fights, SrFinalPts(r), r->penalty, r->rawAvg, r->pctAt, r->ms);
    ReleaseSRWLockExclusive(&g_sm_fights_lock);
    Log("STYLE FIGHT LOG: #%u %s %s %.2f, %.0f pts, %.1f s (%u hits taken)", seq, r->name[0] ? r->name : "?", sm_rank_name[r->grade < 0 ? 0 : r->grade > 6 ? 6 : r->grade], r->score,
        SrFinalPts(r), r->ms / 1000.0, r->n.damaged);
}
// a whole Boss Rush run, graded by the card's own rules and this session's [StyleMeter] Result* settings (SrGradeTime)
static int SmGradeRun(const N3SmRunGradeIn* in, N3SmRunGradeOut* out) {
    if (!in || !out) return 0;
    const SrGraded g = SrGradeTime(in->atRankMs, in->ms, in->area, g_cfg_sr_hold, g_cfg_sr_hold_mid, g_cfg_sr_hold_sss, in->penalty > 0.f ? in->penalty : 0.f, in->capHits);
    out->grade = g.grade; out->score = g.score;
    return 1;
}
// any thread (the service's fight_log)
static int SmFightLogGet(uint32_t afterSeq, N3SmFightLog* out) {
    if (!out || out->size < sizeof *out) return -1;
    out->version = N3SMFIGHTLOG_VERSION;
    out->on = g_cfg_sm ? 1 : 0;
    out->rating = g_cfg_sm && SmCardOn() ? 1 : 0;
    out->fightOn = g_sr.on ? 1 : 0;
    out->endDelayMs = g_cfg_sr_delay;
    AcquireSRWLockShared(&g_sm_fights_lock);
    const int n = SmFightCopy(&g_sm_fights, afterSeq, out);
    ReleaseSRWLockShared(&g_sm_fights_lock);
    return n;
}
