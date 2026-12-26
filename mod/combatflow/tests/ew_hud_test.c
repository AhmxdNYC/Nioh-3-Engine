// ew_hud_test.c - Offline tests for the 3-Weapon Gameplay HUD formatting & placement (ew_hud_calc.h).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../ew_hud_calc.h"

int main(void) {
    EwHudInput in;
    EwHudModel m;

    // 1. Invalid input -> 0 lines.
    memset(&in, 0, sizeof in);
    EwHudBuild(&in, &m);
    assert(m.nLines == 0 && m.activeRow == -1);

    // 2. Native Diamonds style (default): Samurai Cycle, Slot 1 active -> diamond[0]=ACTIVE, diamond[1]=NEXT, diamond[2]=NORMAL.
    in.valid = 1; in.style = 0; in.activePos = 0; in.directMode = 0; in.hasThird = 1; in.hudStyle = EWH_STYLE_DIAMONDS;
    snprintf(in.names[0], sizeof in.names[0], "Bizen Uchigatana");
    snprintf(in.names[1], sizeof in.names[1], "Monohoshizao");
    snprintf(in.names[2], sizeof in.names[2], "Tonbokiri");
    EwHudBuild(&in, &m);
    assert(m.hudStyle == EWH_STYLE_DIAMONDS && m.nLines == 2 && m.activeRow == 0);
    assert(m.diamond[0] == EWH_DM_ACTIVE && m.diamond[1] == EWH_DM_NEXT && m.diamond[2] == EWH_DM_NORMAL);
    assert(strstr(m.lines[0], "1  Bizen Uchigatana") != NULL);
    assert(strstr(m.lines[1], "Next: Monohoshizao") != NULL);

    // 3. Native Diamonds Direct mode: Slot 2 active -> diamond[1]=ACTIVE, diamond[2]=NEXT (RB+UP).
    in.directMode = 1; in.activePos = 1;
    EwHudBuild(&in, &m);
    assert(m.diamond[0] == EWH_DM_NORMAL && m.diamond[1] == EWH_DM_ACTIVE && m.diamond[2] == EWH_DM_NEXT);
    assert(strstr(m.lines[0], "2  Monohoshizao") != NULL);
    assert(strstr(m.lines[1], "Tonbokiri") == m.lines[1] && m.key[1] && !m.key[0]);

    // 4. Weapon List style: Samurai Cycle, Slot 1 active -> Slot 2 is (next).
    in.directMode = 0; in.activePos = 0; in.hudStyle = EWH_STYLE_LIST;
    EwHudBuild(&in, &m);
    assert(m.hudStyle == EWH_STYLE_LIST && m.nLines == 4 && m.activeRow == 1);
    assert(strstr(m.lines[0], "Samurai weapons") != NULL);
    assert(strstr(m.lines[1], "1  Bizen Uchigatana  (in hand)") != NULL && m.color[1] == EWH_COL_ACTIVE);
    assert(strstr(m.lines[2], "2  Monohoshizao  (next)") != NULL && m.color[2] == EWH_COL_NEXT);
    assert(strstr(m.lines[3], "3  Tonbokiri") != NULL && strstr(m.lines[3], "(next)") == NULL && m.color[3] == EWH_COL_NORMAL);

    // 5. Cycle wraps 3 -> 1.
    in.activePos = 2;
    EwHudBuild(&in, &m);
    assert(m.activeRow == 3);
    assert(strstr(m.lines[3], "(in hand)") != NULL);
    assert(strstr(m.lines[1], "(next)") != NULL && m.color[1] == EWH_COL_NEXT);

    // 6. Ninja Direct mode List: Slot 3 gets [RB+UP] when inactive.
    in.style = 1; in.directMode = 1; in.activePos = 1;
    EwHudBuild(&in, &m);
    assert(strstr(m.lines[0], "Ninja weapons") != NULL);
    assert(m.activeRow == 2 && m.color[2] == EWH_COL_ACTIVE);
    assert(m.key[3] && !m.key[2] && m.color[3] == EWH_COL_NEXT);

    // 7. Empty Slot 3 -> dim "(empty)", diamond[2]=EMPTY, cycle wraps 2 -> 1.
    in.directMode = 0; in.hasThird = 0; in.activePos = 1; in.names[2][0] = 0;
    EwHudBuild(&in, &m);
    assert(m.diamond[2] == EWH_DM_EMPTY);
    assert(strstr(m.lines[3], "(empty)") != NULL && m.color[3] == EWH_COL_DIM);
    assert(strstr(m.lines[1], "(next)") != NULL);

    // 8. Placement math for all 4 corners inside 1920x1080.
    int x = 0, y = 0;
    EwHudPlace(EWH_POS_BR, 1920, 1080, 260, 110, &x, &y);
    assert(x > 1500 && x + 260 < 1920 && y > 600 && y + 110 < 1080);
    EwHudPlace(EWH_POS_BL, 1920, 1080, 260, 110, &x, &y);
    assert(x >= 24 && x < 100 && y > 600);
    EwHudPlace(EWH_POS_TR, 1920, 1080, 260, 110, &x, &y);
    assert(x > 1500 && y >= 32 && y < 100);
    EwHudPlace(EWH_POS_TL, 1920, 1080, 260, 110, &x, &y);
    assert(x >= 24 && x < 100 && y >= 32 && y < 100);

    printf("ew_hud_test: ALL PASS\n");
    return 0;
}
