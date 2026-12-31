// wd_calc.h - the third diamond in the game's own weapon display: which diamond stands in which row. Pure C. Test: tests/wd_test.c.
//
// The game's display has two diamonds, one above the other; the one of the slot in hand is lit. With a third weapon there are three rows, and
// the lit one is the row of the weapon in hand (its place 1 to 3 in the list, not the game slot it is in at the moment). The third diamond is
// always a dark one: the game itself keeps one of its two lit and the other dark, so moving the lit one to the right row is all there is to do.
#ifndef N3_WD_CALC_H
#define N3_WD_CALC_H

// Heights, up = plus. 1 = where the game has its upper diamond, -1 = its lower one: three rows with the same distance are 2, 0 and -2.
typedef struct { int upper, lower, third, show; } WdRows;
static inline int WdRowY(int row) { return 2 * (1 - row); }

// third = there is a third weapon; slot = the game slot in hand (0 lights the upper diamond, 1 the lower one); place = its weapon's place in the
// list, 0..2, anything else = not known: the slot's own row.
static inline WdRows WdPlace(int third, int slot, int place) {
    WdRows r = {1, -1, -1, 0};
    if (!third) return r;
    slot = slot != 0;
    if (place < 0 || place > 2) place = slot;
    const int a = place == 0 ? 1 : 0, b = place == 2 ? 1 : 2;  // the two other rows, from the top
    r.show = 1;
    r.upper = WdRowY(slot ? a : place);
    r.lower = WdRowY(slot ? place : a);
    r.third = WdRowY(b);
    return r;
}
#endif
