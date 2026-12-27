// user 2026-12-25: Rodrigo fire phase rules (mod/shared/boss_phase_rules.h), offline.
#include <stdint.h>
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include "../../shared/boss_phase_rules.h"
static MsTable T;
int main(void) {
    const uint32_t ROD = 478923, DOP = 810814;
    // a file as the game wrote it on 12-25: the fire moves seen in 'regular' (no phase row yet), a name on 0x4E35 missing
    MsRecord(&T, ROD, 0x55F0, MS_REG, 3562, 56); MsGet(&T, ROD, 0x55F0)->script = MS_SCRIPT_REG;
    MsRecord(&T, ROD, 0x4E35, MS_DARK, 4390, 58);
    MsRecord(&T, ROD, 0x5208, MS_REG, 968, 90); MsGet(&T, ROD, 0x5208)->script = MS_SCRIPT_REG;
    MsGet(&T, ROD, 0x4E4A)->script = MS_SCRIPT_UNUSED;
    MsRecord(&T, ROD, 0x59D9, MS_REG, 6109, 87);  // 12-25 11:37: the big fire explosion, as the session recorded it (no name, script 0)
    MsRow* dop = MsGet(&T, DOP, 0x4E42); dop->phase = 1; dop->n[0] = 23;
    assert(!MsHasPhase(&T, ROD));
    const int ch = BprApply(&T);
    assert(ch > 0);
    assert(MsHasPhase(&T, ROD));
    assert(MsIsPhase(&T, ROD, 0x4E35) && MsIsPhase(&T, ROD, 0x4E40));
    assert(!strncmp(MsGet(&T, ROD, 0x4E35)->name, "Phase change: fire phase", 24));
    assert(MsGet(&T, ROD, 0x55F0)->script == MS_SCRIPT_LOW);     // seen as regular before, now his later phase
    assert(MsGet(&T, ROD, 0x61A8)->script == MS_SCRIPT_LOW);     // the fireball explosion (row added)
    assert(MsGet(&T, ROD, 0x5606)->script == MS_SCRIPT_LOW);
    assert(MsGet(&T, ROD, 0x5208)->script == MS_SCRIPT_REG);     // sword combo stays regular
    assert(MsGet(&T, ROD, 0x4E4A)->script == MS_SCRIPT_UNUSED);  // never started: untouched
    assert(MsGet(&T, ROD, 0x59D9)->script == MS_SCRIPT_LOW);     // the big fire explosion: later phase ...
    assert(!strcmp(MsGet(&T, ROD, 0x59D9)->name, "Big fire explosion (fire phase)"));  // ... and named
    assert(!strcmp(BprAttackNameOf(ROD, 0x59D9), "Big fire explosion (fire phase)") && !BprAttackNameOf(ROD, 0x5208) && !BprAttackNameOf(DOP, 0x59D9));
    assert(!strcmp(BprAttackNameOf(ROD, 0x61A8), "Fireball, 2 hits (fire phase)") && !strcmp(BprAttackNameOf(ROD, 0x1911), "Fireball follow-up, 7 hits (fire phase)"));  // 12-25 14:3x names
    assert(!strcmp(BprAttackNameOf(ROD, 0x55F1), "6-hit fire combo, part 2 (fire phase)"));
    assert(!strcmp(BprAttackNameOf(ROD, 0x59D8), "Fireball blast (fire phase)"));     // 12-25 12:05 new fireball move
    assert(!strcmp(BprAttackNameOf(ROD, 0x5604), "Fire combo, 3 parts (fire phase)"));  // 12-25 11:55 repeated chain head
    assert(!BprAttackNameOf(ROD, 0x5605) && !BprAttackNameOf(DOP, 0x59D8));
    assert(MsGet(&T, ROD, 0x55F0)->n[MS_REG] == 1);              // counts kept
    assert(BprApply(&T) == 0);                                   // idempotent
    // the action played on request: the rule's first (0x4E35), even when 0x4E40 gets more counts later
    MsGet(&T, ROD, 0x4E40)->n[0] = 99;
    assert(BprPhaseAction(&T, ROD) == 0x4E35);
    assert(BprPhaseAction(&T, DOP) == 0x4E42);                    // no rule: the file's phase row (HP based)
    assert(BprPhaseAction(&T, 311642) == 0);
    assert(BprFind(ROD)->noHp == 1 && !BprFind(DOP));
    assert(BprIsLater(BprFind(ROD), 0x59D8) && !BprIsLater(BprFind(ROD), 0x4E5A));  // sword summon is not a fire-phase move
    // the TSV round trip keeps phase + script
    FILE* f = tmpfile(); MsWrite(&T, f); rewind(f);
    static char buf[1 << 20]; const size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f);
    static MsTable U; assert(MsLoadText(&U, buf) > 0);
    assert(MsIsPhase(&U, ROD, 0x4E35) && MsGet(&U, ROD, 0x61A8)->script == MS_SCRIPT_LOW);
    puts("boss_phase_rules_test: ok");
    return 0;
}
