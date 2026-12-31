// page_kit_calc.h tests (C). Build: py -m ziglang cc -target x86_64-windows-gnu mod/common/tests/page_kit_test.c -o page_kit_test.exe
#include <stdio.h>
#include "../page_kit_calc.h"

static int g_fail = 0;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main(void) {
    // cursor: Up from the first row goes to the last one, Down from the last to the first
    EXPECT(pk_move(0, -1, 5) == 4);
    EXPECT(pk_move(4, 1, 5) == 0);
    EXPECT(pk_move(1, 1, 5) == 2 && pk_move(1, -1, 5) == 0);
    EXPECT(pk_move(0, -1, 0) == 0 && pk_move(0, 1, 0) == 0 && pk_move(0, 10, 0) == 0);   // empty page
    // PageDown / PageUp stop at the ends
    EXPECT(pk_move(0, 10, 5) == 4);
    EXPECT(pk_move(3, -10, 5) == 0);
    EXPECT(pk_move(0, 10, 30) == 10);
    // clamp
    EXPECT(pk_clamp_sel(9, 3) == 2);
    EXPECT(pk_clamp_sel(9, 0) == 0);
    EXPECT(pk_clamp_sel(-7, 3) == 0 && pk_clamp_sel(-1, 0) == 0 && pk_clamp_sel(2, 3) == 2);
    // window: a short page shows everything, Back not pinned
    {
        PkWindow w = pk_window(5, 0, 24, 0, 1, 0);
        EXPECT(w.first == 0 && w.n_list == 5 && w.pin_back == 0 && w.vis == 22);
    }
    // a long list (rematch.cpp UiFill #13529): Back pinned below the window, the cursor centred, the end clamps
    {
        PkWindow w = pk_window(40, 0, 24, 0, 1, 0);
        EXPECT(w.pin_back == 1 && w.n_list == 39 && w.vis == 21 && w.first == 0);
        w = pk_window(40, 20, 24, 0, 1, 0);
        EXPECT(w.first == 20 - 10);
        w = pk_window(40, 39, 24, 0, 1, 0);  // the cursor on the pinned Back: the list shows its end
        EXPECT(w.first == 39 - 21);
    }
    // a grouped page keeps room for 5 headers: pins earlier
    {
        PkWindow w = pk_window(20, 0, 24, 1, 1, 0);
        EXPECT(w.pin_back == 1 && w.vis == 24 - 2 - 5 - 1);
        w = pk_window(20, 0, 24, 0, 1, 0);
        EXPECT(w.pin_back == 0);
    }
    // Back is pinned as soon as the page needs more than 23 of the 24 lines: title + headers + rows
    EXPECT(pk_window(22, 0, 24, 0, 1, 0).pin_back == 0 && pk_window(23, 0, 24, 0, 1, 0).pin_back == 1);
    EXPECT(pk_window(17, 0, 24, 1, 1, 5).pin_back == 0 && pk_window(18, 0, 24, 1, 1, 5).pin_back == 1);
    EXPECT(pk_window(19, 0, 24, 1, 1, 3).pin_back == 0 && pk_window(19, 0, 24, 1, 1, 4).pin_back == 1);
    // a long page whose last row is not Back: nothing pinned
    {
        PkWindow w = pk_window(40, 0, 24, 0, 0, 0);
        EXPECT(w.pin_back == 0 && w.n_list == 40);
    }
    EXPECT(pk_next_gen(7, 0) == 7 && pk_next_gen(7, 1) == 8);
    EXPECT(pk_attach_kind(0, 5) == PK_ATTACH_NEW);
    EXPECT(pk_attach_kind(5, 5) == PK_ATTACH_SAME);
    EXPECT(pk_attach_kind(5, 6) == PK_ATTACH_BUSY);
    if (g_fail) { printf("page_kit_test: %d failure(s)\n", g_fail); return 1; }
    printf("page_kit_test: ok\n");
    return 0;
}
