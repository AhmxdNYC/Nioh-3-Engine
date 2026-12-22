// menu_action_slot_test.cpp - mod/tools/menu/menu/menu_action_slot.h: put / take once / 3 s age / text cleaning.
#include <cstdio>
#include <cstring>
#include "../menu/menu_action_slot.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    menu_action::Slot s;
    char p[96], r[112];
    CHECK(s.Take(p, sizeof p, r, sizeof r, 1000) == 0 && !p[0] && !r[0]);
    s.Put("Boss Matches", "Demon of Pride   A: fight", 1000);
    CHECK(s.Take(p, sizeof p, r, sizeof r, 2500) == 1 && !strcmp(p, "Boss Matches") && !strcmp(r, "Demon of Pride   A: fight"));
    CHECK(s.Take(p, sizeof p, r, sizeof r, 2600) == 0);  // taken once
    s.Put(nullptr, "", 5000);
    CHECK(s.Take(p, sizeof p, r, sizeof r, 5000) == 1 && !strcmp(p, "(none)") && !strcmp(r, "(no row)"));
    s.Put("a\"b%c\td", "x", 9000);
    CHECK(s.Take(p, sizeof p, r, sizeof r, 12001) == 0);  // older than 3 s: dropped
    CHECK(s.Take(p, sizeof p, r, sizeof r, 12002) == 0);
    s.Put("a\"b%c\td", "x", 20000);
    char tiny[4];
    CHECK(s.Take(tiny, sizeof tiny, r, sizeof r, 20001) == 1 && !strcmp(tiny, "a b"));
    if (fails) { fprintf(stderr, "%d FAILED\n", fails); return 1; }
    puts("menu_action_slot_test: ALL PASSED");
    return 0;
}
