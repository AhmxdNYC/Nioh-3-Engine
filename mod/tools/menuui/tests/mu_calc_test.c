// mu_calc_test.c - tools/menuui/mu_calc.h. Offline.
#include <stdio.h>
#include "../mu_calc.h"
static int g_bad;
#define OK(c) ((c) ? (void)0 : (void)(++g_bad, printf("FAIL line %d: %s\n", __LINE__, #c)))
static float One(void* ctx, uint32_t cp) { (void)ctx; return MuInvisible(cp) ? 0.0f : 1.0f; }
static int H10(void* ctx, int i) { (void)i; return *(int*)ctx; }
static int HVar(void* ctx, int i) { return ((int*)ctx)[i]; }
static int Count(const char* s, int n, uint32_t* last) {
    int i = 0, c = 0, was;
    while (i < n) { was = i; *last = MuNext(s, n, &i); ++c; if (i <= was || i > n) return -1; }
    return c;
}
int main(void) {
    uint32_t cp = 0;
    MuLine l[8];
    int more, cut, h = 10, i;
    // UTF-8, good and bad
    OK(Count("a", 1, &cp) == 1 && cp == 'a');
    OK(Count("\xE9\x8E\xA7", 3, &cp) == 1 && cp == 0x93A7);
    OK(Count("\xF0\x9F\x98\x80", 4, &cp) == 1 && cp == 0x1F600);
    OK(Count("\xC0\x80", 2, &cp) == 2 && cp == 0xFFFD);          // overlong
    OK(Count("\xED\xA0\x80", 3, &cp) == 1 && cp == 0xFFFD);      // surrogate
    OK(Count("\xF4\x90\x80\x80", 4, &cp) == 1 && cp == 0xFFFD);  // above the last character
    OK(Count("\xE9\x8E", 2, &cp) == 1 && cp == 0xFFFD);          // cut off
    OK(Count("\xE9" "ab", 3, &cp) == 3 && cp == 'b');
    for (i = 0; i < 256; ++i) { char b[2]; b[0] = (char)i; b[1] = (char)(255 - i); OK(Count(b, 2, &cp) > 0); }
    OK(MuLen(NULL) == 0 && MuLen("abc") == 3);
    // fit
    OK(MuFit("abcdef", 6, 6, 1, One, 0, &cut) == 6 && !cut);
    OK(MuFit("abcdef", 6, 5, 1, One, 0, &cut) == 4 && cut);
    OK(MuFit("abc def", 7, 5, 1, One, 0, &cut) == 3 && cut);     // no blank before the dots
    OK(MuFit("abc", 3, 0.5f, 1, One, 0, &cut) == 0 && cut);
    // wrap
    OK(MuWrap("one two three", 13, 7, One, 0, l, 8, &more) == 2 && l[0].b == 7 && l[1].a == 8 && l[1].b == 13 && !more);
    OK(MuWrap("abcdefgh", 8, 3, One, 0, l, 8, &more) == 3 && l[2].a == 6);
    OK(MuWrap("a\nb\n", 4, 9, One, 0, l, 8, &more) == 2 && l[1].a == 2 && l[1].b == 3);
    OK(MuWrap("a\r\n\r\nb", 6, 9, One, 0, l, 8, &more) == 3 && l[0].b == 1 && l[1].a == l[1].b);
    OK(MuWrap("a b c d", 7, 1, One, 0, l, 2, &more) == 2 && more);
    OK(MuWrap("", 0, 5, One, 0, l, 8, &more) == 1 && l[0].b == 0);
    OK(MuWrap("abc", 3, 0, One, 0, l, 8, &more) == 3);           // always moves on
    OK(MuWrap("\xE9\x8E\xA7\xE6\xAD\xA6\xE3\x80\x82", 9, 2, One, 0, l, 8, &more) == 2 && l[1].a == 3);  // the full stop stays with its word
    // scroll
    OK(MuScrollMax(5, 100, H10, &h) == 0 && MuScrollMax(20, 100, H10, &h) == 10 && MuScrollMax(20, 95, H10, &h) == 10.5f && MuScrollMax(0, 10, H10, &h) == 0);
    OK(MuScrollTo(0, 3, 100, H10, &h) == 0 && MuScrollTo(0, 10, 100, H10, &h) == 1 && MuScrollTo(8, 3, 100, H10, &h) == 3 && MuScrollTo(5, 7, 100, H10, &h) == 5);
    { int v[4] = {10, 300, 10, 10}; OK(MuScrollTo(0, 1, 100, HVar, v) == 1); OK(MuScrollMax(4, 100, HVar, v) > 1 && MuScrollMax(4, 100, HVar, v) < 2); }
    OK(MuClampF((float)(1e38 * 1e38 * 0), 1, 2) == 1);           // not a number
    // dirty cells
    {
        uint8_t d[12] = {1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1};
        MuR r[4];
        OK(MuDirtyRects(d, 4, 3, r, 4) == 2 && r[0].x1 == 2 && r[0].y1 == 2 && r[1].x0 == 3 && r[1].y0 == 1 && r[1].y1 == 3);
        for (i = 0; i < 12; ++i) OK(!d[i]);
        for (i = 0; i < 12; ++i) d[i] = (uint8_t)(i & 1);
        OK(MuDirtyRects(d, 4, 3, r, 1) == 1 && r[0].x1 == 4 && r[0].y1 == 3);
    }
    // key caps
    OK(MuSplitKeys("LB + A", 6, l, 8) == 2 && l[0].b == 2 && l[1].a == 5);
    OK(MuSplitKeys("F7", 2, l, 8) == 1 && MuSplitKeys("+", 1, l, 8) == 1 && MuSplitKeys("", 0, l, 8) == 0);
    OK(MuSplitKeys("Ctrl+Shift+F7", 13, l, 8) == 3 && MuSplitKeys("Ctrl + +", 8, l, 8) == 2);
    printf(g_bad ? "mu_calc_test: %d FAILED\n" : "mu_calc_test: ok\n", g_bad);
    return g_bad != 0;
}
