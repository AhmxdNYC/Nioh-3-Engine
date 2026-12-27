// iframe_test.c - when "you cannot be hit right now" holds the attacks back (ai/iframe.h).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../ai/iframe.h"
int main(void) {
    IfState s; memset(&s, 0, sizeof s); uint64_t t = 1000; int ms = 0;
    // a test that is on from the first look says nothing until it has been off once
    for (int i = 0; i < 100; ++i) assert(IfStep(&s, 7, IF_FN, t += 16) == 0);
    assert(IfStep(&s, 7, 0, t += 16) == 0);
    // a dodge: 200 ms safe, never held back at 250
    for (int i = 0; i < 12; ++i) { ms = IfStep(&s, 7, IF_FN, t += 16); assert(!IfHolds(ms, 250)); }
    for (int i = 0; i < 6; ++i) ms = IfStep(&s, 7, 0, t += 16);
    assert(ms == 0);
    // a grapple: held from 250 ms on, one missing frame does not end it, the end is seen within 100 ms
    int first = 0; for (int i = 0; i < 120; ++i) { ms = IfStep(&s, 7, i == 60 ? 0 : i & 1 ? IF_CTRL : IF_ACTOR, t += 16); if (!first && IfHolds(ms, 250)) first = ms; if (i > 20) assert(IfHolds(ms, 250)); }
    assert(first >= 250 && first < 270); assert(s.bits == (IF_CTRL | IF_ACTOR));
    int left = 0; while (IfStep(&s, 7, 0, t += 16)) ++left; assert(left <= 4);
    // too long to be true: let go after 8 s
    for (int i = 0; i < 700; ++i) ms = IfStep(&s, 7, IF_HURT, t += 16);
    assert(ms > IF_CAP_MS && !IfHolds(ms, 250));
    // another character starts from nothing; 0 = never hold
    assert(IfStep(&s, 8, IF_HURT, t += 16) == 0); assert(!IfHolds(5000, 0));
    // a finishing move or a throw holds from its first moment, a dodge and a heal do not; switched off stays off
    assert(IfLong(0x16D8) && IfLong(0x1638) && IfLong(0x1910) && IfLong(0x167E) && !IfLong(0x625C) && !IfLong(0x447) && !IfLong(0x1A00) && !IfLong(0x15FF));
    memset(&s, 0, sizeof s); IfStep(&s, 7, 0, t += 16); IfStep(&s, 7, IF_FN, t += 16); ms = IfStep(&s, 7, IF_FN, t += 16); assert(ms == 16 && IfHolds(ms, IfMin(0x16D8, 250)) && !IfHolds(ms, IfMin(0x625C, 250)) && !IfHolds(ms, IfMin(0x16D8, 0)));
    puts("iframe_test: ok"); return 0;
}
