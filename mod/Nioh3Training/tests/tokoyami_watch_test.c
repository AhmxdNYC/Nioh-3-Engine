// Offline test for src/training/tokoyami_watch.h (TASK #154562). Build: py -m ziglang cc -O0 -UNDEBUG tests/tokoyami_watch_test.c -o tk.exe
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../../training/tokoyami_watch.h"

int main(void) {
    TkWatch w = {0};
    assert(TkStep(&w, 0, 0, 0, 0, 10) == TK_NONE);           // no manager yet: silent
    assert(TkStep(&w, 1, 0x1000, 0, 0, 20) == TK_FIRST);     // first read
    assert(TkStep(&w, 1, 0x1000, 0, 0, 30) == TK_NONE);      // steady
    assert(TkStep(&w, 1, 0x1000, 1, 0, 40) == TK_ENTER);     // Ki-break phase: enter
    assert(w.nEnter == 1 && w.tEnter == 40);
    assert(TkStep(&w, 1, 0x1000, 1, 0, 50) == TK_NONE);
    assert(TkStep(&w, 1, 0x1000, 1, 2, 55) == TK_FLAG);      // +0x0D change alone
    assert(TkStep(&w, 1, 0x1000, 0, 2, 60) == TK_EXIT);
    assert(TkStep(&w, 1, 0x1000, 7, 2, 70) == TK_ENTER);     // any non-zero byte = in
    assert(w.nEnter == 2);
    assert(TkStep(&w, 1, 0x1000, 1, 2, 75) == TK_NONE);      // 7 -> 1 is still 'in', no duplicate enter
    assert(TkStep(&w, 1, 0x2000, 0, 0, 80) == TK_FIRST);     // new manager (map load): baseline again, no fake exit
    assert(w.nEnter == 0);
    assert(TkStep(&w, 0, 0, 0, 0, 90) == TK_LOST);           // manager gone: one LOST line
    assert(TkStep(&w, 0, 0, 0, 0, 95) == TK_NONE);           // then silent
    assert(TkStep(&w, 1, 0x3000, 1, 0, 99) == TK_FIRST && w.nEnter == 1 && w.tEnter == 99);  // loaded straight into the realm
    puts("tokoyami_watch_test: PASS (15 checks)");
    return 0;
}
