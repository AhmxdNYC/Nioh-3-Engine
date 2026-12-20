// own_ini_calc.h: a mod's one-time move of its keys from Nioh3Training.ini into its own ini. Run by artsproficiency/build.bat.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../own_ini_calc.h"
int main(void) {
    assert(OwnIniKeyPlan(0, 1, 0, 0) == OWNINI_MOVE);   // first start: the value moves
    assert(OwnIniKeyPlan(0, 1, 0, 1) == OWNINI_COPY);   // shared key: copied, Training keeps its copy
    assert(OwnIniKeyPlan(0, 1, 1, 0) == OWNINI_MOVE);   // own ini already has it (Forge wrote it): own value kept, old one removed
    assert(OwnIniKeyPlan(0, 1, 1, 1) == OWNINI_KEEP);
    assert(OwnIniKeyPlan(0, 0, 0, 0) == OWNINI_KEEP);   // nothing to move: defaults apply
    assert(OwnIniKeyPlan(1, 1, 0, 0) == OWNINI_KEEP);   // ran before: never again (a later Training edit is not pulled in)
    assert(OwnIniNeedRun(0) && !OwnIniNeedRun(1));
    puts("own_ini_test: PASS");
    return 0;
}
