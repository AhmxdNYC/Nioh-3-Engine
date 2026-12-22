// mu_calc.h - pure rules of the MenuUi tool: UTF-8, line wrapping, scrolling, dirty cells (tests: tests/mu_calc_test.c).
#ifndef MU_CALC_H
#define MU_CALC_H
#include <stdint.h>
#include <string.h>

#define MU_STR_MAX 8192  // longest string looked at, bytes

typedef struct MuR { int x0, y0, x1, y1; } MuR;
static inline MuR MuIsect(MuR a, MuR b) {
    if (b.x0 > a.x0) a.x0 = b.x0;
    if (b.y0 > a.y0) a.y0 = b.y0;
    if (b.x1 < a.x1) a.x1 = b.x1;
    if (b.y1 < a.y1) a.y1 = b.y1;
    return a;
}
static inline int MuEmpty(MuR r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static inline float MuClampF(float v, float lo, float hi) { return v >= lo ? (v <= hi ? v : hi) : lo; }  // NaN -> lo
static inline int MuClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---- hash: 8 bytes at a time, good enough to notice a change
static inline uint64_t MuMix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 32);
}
static inline uint64_t MuHash(uint64_t h, const void* p, int n) {
    const uint8_t* b = (const uint8_t*)p;
    uint64_t v;
    h = MuMix(h, (uint64_t)n + 1);
    for (; n >= 8; n -= 8, b += 8) { memcpy(&v, b, 8); h = MuMix(h, v); }
    if (n > 0) { v = 0; memcpy(&v, b, (size_t)n); h = MuMix(h, v); }
    return h;
}

// ---- UTF-8: every call moves on by at least one byte; bad bytes give U+FFFD
static inline int MuLen(const char* s) {
    int n = 0;
    if (s) while (n < MU_STR_MAX && s[n]) ++n;
    return n;
}
static inline uint32_t MuNext(const char* s, int n, int* i) {
    static const uint32_t kMin[4] = {0, 0x80, 0x800, 0x10000};
    const uint8_t c = (uint8_t)s[*i];
    uint32_t cp;
    int k, more;
    ++*i;
    if (c < 0x80) return c;
    if (c < 0xC2 || c > 0xF4) return 0xFFFD;
    more = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    cp = c & (0x3Fu >> more);
    for (k = 0; k < more; ++k) {
        if (*i >= n || ((uint8_t)s[*i] & 0xC0) != 0x80) return 0xFFFD;
        cp = cp << 6 | ((uint8_t)s[(*i)++] & 0x3F);
    }
    return (cp < kMin[more] || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) ? 0xFFFD : cp;
}
// control, zero-width, direction and variation-selector characters: take no room and draw nothing
static inline int MuInvisible(uint32_t c) {
    return c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xAD || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) ||
           (c >= 0x2060 && c <= 0x206F) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF || (c >= 0xE0000 && c < 0xE1000);
}
static inline int MuIsCjk(uint32_t c) {
    return (c >= 0x2E80 && c < 0xA000) || (c >= 0xAC00 && c < 0xD7B0) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0) ||
           (c >= 0x20000 && c < 0x40000);
}
static inline int MuNoLineStart(uint32_t c) {  // closing marks stay with the character before them
    return c == 0x3001 || c == 0x3002 || c == 0x300D || c == 0x300F || c == 0xFF09 || c == 0xFF01 || c == 0xFF1F || c == 0xFF0C || c == 0x30FC;
}

// ---- fitting text. adv = width of one character
typedef float (*MuAdvFn)(void* ctx, uint32_t cp);
static inline float MuWidth(const char* s, int n, MuAdvFn adv, void* ctx) {
    float w = 0;
    int i = 0;
    while (i < n) w += adv(ctx, MuNext(s, n, &i));
    return w;
}
// bytes of s that fit in w. When not all fit, room for the ellipsis is left and *cut = 1.
static inline int MuFit(const char* s, int n, float w, float ell, MuAdvFn adv, void* ctx, int* cut) {
    float x = 0;
    int i = 0, keep = 0;
    *cut = 0;
    while (i < n) {
        x += adv(ctx, MuNext(s, n, &i));
        if (x + ell <= w) keep = i;
        if (x > w + 0.01f) {
            while (keep > 0 && s[keep - 1] == ' ') --keep;
            *cut = 1;
            return keep;
        }
    }
    return n;
}
typedef struct MuLine { int a, b; } MuLine;  // byte range
// Greedy wrap. Returns the number of lines (at least 1, at most max); *more = 1 when text was left over.
static inline int MuWrap(const char* s, int n, float w, MuAdvFn adv, void* ctx, MuLine* out, int max, int* more) {
    int i = 0, lines = 0;
    *more = 0;
    if (max < 1) return 0;
    for (;;) {
        int a = i, brk = -1, brk_next = -1, end = n, next = n, hard = 0;
        float x = 0;
        uint32_t prev = 0;
        while (i < n) {
            const int at = i;
            const uint32_t c = MuNext(s, n, &i);
            if (c == '\n') { end = at; next = i; hard = 1; break; }
            if (c == ' ') { brk = at; brk_next = i; }
            else if (at > a && !MuNoLineStart(c) && (MuIsCjk(c) || MuIsCjk(prev) || prev == '-' || prev == '/' || prev == '\\')) brk = brk_next = at;
            x += adv(ctx, c);
            if (x > w && c != ' ') {
                if (brk > a) { end = brk; next = brk_next; }
                else if (at > a) end = next = at;
                else end = next = i;  // one character wider than the line
                break;
            }
            prev = c;
            end = i; next = i;
        }
        if (end > a && s[end - 1] == '\r') --end;
        out[lines].a = a;
        out[lines++].b = end;
        i = next;
        if (i >= n && !hard) return lines;
        if (i >= n) return lines;  // a final newline does not add an empty line
        if (lines == max) { *more = 1; return lines; }
    }
}

// ---- scrolling in rows with different heights
typedef int (*MuRowH)(void* ctx, int row);
// the scroll that shows the end of the list exactly at the bottom of the view
static inline float MuScrollMax(int n, int view, MuRowH h, void* ctx) {
    int sum = 0, i;
    for (i = n - 1; i >= 0; --i) {
        const int rh = h(ctx, i);
        if (sum + rh > view) return (float)i + (float)(sum + rh - view) / (float)(rh > 0 ? rh : 1);
        sum += rh;
    }
    return 0;
}
// the smallest move from `s` that shows all of row `sel`
static inline float MuScrollTo(float s, int sel, int view, MuRowH h, void* ctx) {
    int sum = 0, i;
    if ((float)sel <= s) return (float)sel;
    for (i = sel; i >= 0; --i) {
        const int rh = h(ctx, i);
        if (sum + rh > view) {
            const float need = i == sel ? (float)sel : (float)i + (float)(sum + rh - view) / (float)rh;
            return need > s ? need : s;
        }
        sum += rh;
        if ((float)i <= s) break;
    }
    return s;
}

// ---- dirty cells -> rectangles. `d` holds cw*ch flags (cleared here). Runs with the same columns in the next lines are joined.
static inline int MuDirtyRects(uint8_t* d, int cw, int ch, MuR* out, int max) {
    int n = 0, x, y, k, xx, y1;
    for (y = 0; y < ch; ++y)
        for (x = 0; x < cw; ++x) {
            int x1 = x;
            if (!d[y * cw + x]) continue;
            while (x1 < cw && d[y * cw + x1]) ++x1;
            for (y1 = y + 1; y1 < ch; ++y1) {
                for (xx = x; xx < x1 && d[y1 * cw + xx]; ++xx) {}
                if (xx < x1) break;
            }
            for (k = y; k < y1; ++k) memset(d + k * cw + x, 0, (size_t)(x1 - x));
            if (n == max) { out[0].x0 = out[0].y0 = 0; out[0].x1 = cw; out[0].y1 = ch; memset(d, 0, (size_t)(cw * ch)); return 1; }
            out[n].x0 = x; out[n].y0 = y; out[n].x1 = x1; out[n++].y1 = y1;
            x = x1;
        }
    return n;
}

// ---- "LB + A" -> caps "LB", "A". Returns the count. A lone "+" is a key.
static inline int MuSplitKeys(const char* s, int n, MuLine* out, int max) {
    int a = 0, i, c = 0;
    for (i = 0; i <= n && c < max; ++i) {
        if (i < n && !(s[i] == '+' && i > a && i + 1 < n)) continue;
        {
            int b = i, q = a;
            while (q < b && s[q] == ' ') ++q;
            while (b > q && s[b - 1] == ' ') --b;
            if (b > q) { out[c].a = q; out[c++].b = b; }
            else if (i < n) continue;
        }
        a = i + 1;
    }
    return c;
}
#endif
