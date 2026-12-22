// grade_run_seam.c - the Style Meter's side of shared/tests/contract_seams.h: its real grading rules, for Boss Rush's end card test.
// = style_fight_log.h SmGradeRun with the default settings
#include <stdio.h>
#include <string.h>
#include "../../style_meter/style_meter.h"
#include "../../style_meter/style_result.h"
#include "../../shared/tests/contract_seams.h"
int StyleMeterGradeRun(const N3SmRunGradeIn* in, N3SmRunGradeOut* out) {
    const SrGraded g = SrGradeTime(in->atRankMs, in->ms, in->area, SR_HOLD_PCT, SR_HOLD_MID_PCT, SR_HOLD_SSS_PCT, in->penalty, in->capHits);
    out->grade = g.grade; out->score = g.score; return 1;
}
