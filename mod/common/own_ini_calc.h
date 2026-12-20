// own_ini_calc.h - pure rules for a mod moving its settings out of Nioh3Training.ini into its own <Mod>.ini (batch F; user rules
// 3, 13: a mod's settings live in its own file). Game side: common/own_ini.h. Test: common/tests/own_ini_test.c.
#ifndef N3_OWN_INI_CALC_H
#define N3_OWN_INI_CALC_H
enum { OWNINI_KEEP = 0, OWNINI_COPY = 1, OWNINI_MOVE = 2 };
// One key. stamped = the own ini already says the migration ran; haveOld / haveNew = the key is in Training's / the own ini;
// shared = the key stays in Training's ini too (another feature there still reads it). Returns OWNINI_*:
// COPY = write the old value into the own ini, MOVE = COPY and delete it from Training's ini, KEEP = nothing.
// Never overwrites a value the own ini already has, never runs twice.
static inline int OwnIniKeyPlan(int stamped, int haveOld, int haveNew, int shared) {
    if (stamped || !haveOld) return OWNINI_KEEP;
    if (haveNew) return shared ? OWNINI_KEEP : OWNINI_MOVE;  // own value wins; a stale Training copy goes away
    return shared ? OWNINI_COPY : OWNINI_MOVE;
}
// The migration needs to run (write the stamp) when it did not run yet.
static inline int OwnIniNeedRun(int stamped) { return !stamped; }
#endif
