// mu_paint_test.c - the painter itself, offline: bad input, partial repaint = full repaint, hit boxes, scrolling, memory.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <math.h>
#include <stdlib.h>
#include "../mu_layout.h"
#include "samples.h"
#pragma comment(lib, "psapi.lib")
static int g_bad;
#define OK(c) ((c) ? (void)0 : (void)(++g_bad, printf("FAIL line %d: %s\n", __LINE__, #c)))
static N3MenuPicture g_p = {sizeof(N3MenuPicture)};
static int Paint(const N3MenuView* v) { return MuPaint(v, &g_p); }
static uint64_t Pixels(void) {
    uint64_t h = 1;
    int y;
    for (y = 0; y < g_p.h; ++y) h = MuHash(h, (const char*)g_p.bgra + (size_t)y * g_p.stride, g_p.w * 4);
    return h;
}
static int SameAsFull(const N3MenuView* v) {  // the picture after partial repaints must equal one painted from nothing
    static uint32_t keep[8192];
    uint64_t a;
    N3MenuView u = *v;
    int y, x;
    if (!Paint(v)) return 0;
    a = Pixels();
    for (y = 0; y < g_p.h; ++y) keep[y] = (uint32_t)MuHash(1, (const char*)g_p.bgra + (size_t)y * g_p.stride, g_p.w * 4);
    MuPaintForget();
    u.scroll = g_p.scroll;
    if (!Paint(&u)) return 0;
    if (Pixels() == a) return 1;
    for (y = x = 0; y < g_p.h; ++y)
        if (keep[y] != (uint32_t)MuHash(1, (const char*)g_p.bgra + (size_t)y * g_p.stride, g_p.w * 4) && x++ < 5) printf("  line %d differs\n", y);
    return 0;
}
static const N3MenuHit* Find(int what, int id) {
    int i;
    for (i = 0; i < g_p.hit_count; ++i) if (g_p.hits[i].what == what && g_p.hits[i].id == id) return &g_p.hits[i];
    return NULL;
}
static size_t Private(void) {
    PROCESS_MEMORY_COUNTERS_EX m;
    m.cb = sizeof m;
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m);
    return m.PrivateUsage;
}
static unsigned g_seed = 12345;
static unsigned Rnd(unsigned n) { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) % n; }
static const char* RndStr(void) {
    static char pool[64][80];
    static int k;
    char* s = pool[k = (k + 1) & 63];
    int n = (int)Rnd(79), i;
    if (!Rnd(6)) return NULL;
    for (i = 0; i < n; ++i) s[i] = (char)(Rnd(3) ? 'a' + Rnd(26) : 1 + Rnd(255));
    s[n] = 0;
    return s;
}

int main(void) {
    N3MenuView v = ModsView(1920, 1080, 1), z;
    uint64_t gen, px;
    int i, k;
    if (!MuTextInit(GetModuleHandleW(NULL))) { printf("FAIL: fonts\n"); return 1; }
    g_muNoSysFonts = 1;  // a system without any font of its own: names we cannot draw become boxes, the rest stays
    OK(MuGlyph(MU_REG, 0x9375).font == MU_FONT_ICONS && MuGlyph(MU_REG, 'e').font == 0);
    OK(Paint(&v));
    g_muNoSysFonts = 0;
    {
        LARGE_INTEGER t0, t1, t2, f;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t0); MuGlyph(MU_REG, 0x93A7);
        QueryPerformanceCounter(&t1); for (i = 0; i < 4000; ++i) { MuTextFrame(); MuGlyph(MU_REG, 0x10FFFC); if (!g_muUnfinished) break; }
        OK(i < 4000);
        QueryPerformanceCounter(&t2);
        printf("first Japanese letter %.2f ms, a letter no font has %.1f ms\n", (double)(t1.QuadPart - t0.QuadPart) * 1000 / (double)f.QuadPart, (double)(t2.QuadPart - t1.QuadPart) * 1000 / (double)f.QuadPart);
    }
    {   // characters no known font has: one paint looks for them only for a moment, the next ones go on, then the picture is final
        static const char rare[] = "Rare \xF4\x8F\xBF\xB9 and \xF4\x8F\xBF\xBA";
        const char* was = v.page_title;
        uint64_t g0;
        int unfinished = 0;
        ULONGLONG t, worst = 0;
        v.page_title = rare;
        g_muScanMs = 0;
        for (i = 0; i < 4000; ++i) {
            t = GetTickCount64();
            OK(Paint(&v));
            t = GetTickCount64() - t;
            if (i && t > worst) worst = t;
            if (!g_p.unfinished) break;
            ++unfinished;
        }
        printf("rare characters: %d paints in between, the longest %llu ms\n", unfinished, worst);
        OK(unfinished > 1 && i < 4000 && worst < 1000);
        g0 = g_p.generation;
        OK(Paint(&v) && !g_p.unfinished && g_p.generation == g0 && g_muPainted == 0);
        v.page_title = "\xF4\x8F\xBF\xBB";      // starts looking, then the page goes away
        OK(Paint(&v) && g_p.unfinished);
        v.page_title = "\xF4\x8F\xBF\xB8";
        for (i = 0; i < 4000 && Paint(&v) && g_p.unfinished; ++i) {}
        OK(i < 4000);
        g_muScanMs = 60;
        v.page_title = was;
    }
    // unchanged and nearly unchanged views
    OK(Paint(&v) && g_p.w == v.w && g_p.h == v.h && g_p.stride >= v.w * 4 && g_p.bgra);
    for (i = 0; i < g_p.h * g_p.stride / 4; ++i) if (i % (g_p.stride / 4) < g_p.w && ((const uint32_t*)g_p.bgra)[i] >> 24 != 255) break;
    OK(i == g_p.h * g_p.stride / 4);  // opaque everywhere
    gen = g_p.generation; px = Pixels();
    OK(Paint(&v) && g_p.generation == gen && g_muPainted == 0);
    v.mouse_x = 5; v.mouse_y = 5;
    OK(Paint(&v) && g_p.generation == gen);  // mouse over nothing
    v.mouse_x = Find(N3MU_HIT_ROW, 106)->x + 9; v.mouse_y = Find(N3MU_HIT_ROW, 106)->y + 9;
    OK(Paint(&v) && g_p.generation == gen + 1 && g_muPainted < v.w * v.h / 6);
    v.mouse_x = v.mouse_y = -1;
    OK(Paint(&v) && Pixels() == px);
    {   // moving the selection repaints a small part and gives the same picture as painting everything
        N3MenuRow r[COUNT(kMods)];
        memcpy(r, kMods, sizeof r);
        v.rows = r;
        for (i = 1; i < COUNT(kMods); ++i) {
            r[i - 1].flags &= ~1u; r[i].flags |= 1u;
            v.help_title = r[i].label;
            OK(Paint(&v) && g_muPainted > 0 && g_muPainted < v.w * v.h / 3);
            OK(SameAsFull(&v));
        }
    }
    // hit boxes
    v = CamView(1920, 1080, 1);
    OK(Paint(&v));
    OK(Find(N3MU_HIT_SLIDER, 200) && Find(N3MU_HIT_TAB, 10) && Find(N3MU_HIT_TAB, 34) && !Find(N3MU_HIT_SCROLL, 0));
    OK(Find(N3MU_HIT_ROW, 200)->x >= (float)v.x && Find(N3MU_HIT_SLIDER, 200)->w > 150);
    v.dialog = &kDialog;
    OK(Paint(&v) && Find(N3MU_HIT_BUTTON, 401) && !Find(N3MU_HIT_ROW, 200) && g_p.hit_count == 2);
    v.dialog = &kDialogKeys;  // an on-screen keyboard: every key can be clicked, lines of 10 columns
    OK(Paint(&v) && g_p.hit_count == 2 + COUNT(kKeys) && Find(N3MU_HIT_KEY, 9)->y == Find(N3MU_HIT_KEY, 0)->y);
    OK(Find(N3MU_HIT_KEY, 40)->y > Find(N3MU_HIT_KEY, 0)->y && Find(N3MU_HIT_KEY, 42)->w > 4 * Find(N3MU_HIT_KEY, 0)->w);
    OK(Find(N3MU_HIT_BUTTON, 401)->y > Find(N3MU_HIT_KEY, 49)->y + Find(N3MU_HIT_KEY, 49)->h && SameAsFull(&v));
    for (i = 0; i < 4; ++i) {  // small screens and large text: inside the panel
        static const int kS[4][2] = {{1280, 720}, {1280, 800}, {960, 540}, {640, 480}};
        z = CamView(kS[i][0], kS[i][1], 1 + 0.3f * (float)i); z.dialog = &kDialogKeys;
        OK(Paint(&z) && Find(N3MU_HIT_BUTTON, 401) && Find(N3MU_HIT_BUTTON, 401)->y + Find(N3MU_HIT_BUTTON, 401)->h <= (float)(z.y + z.h));
    }
    v.dialog = NULL;
    OK(SameAsFull(&v));
    v = LongView(1920, 1080, 1);
    OK(Paint(&v) && Find(N3MU_HIT_SCROLL, 0) && Find(N3MU_HIT_ROW, 309));       // the selected row was scrolled into view
    OK(Find(N3MU_HIT_ROW, 309)->h > 60);
    {   // dragging the thumb: over (bar - thumb) pixels it goes from 0 to scroll_max
        const N3MenuHit bar = *Find(N3MU_HIT_SCROLL, 0), th = *Find(N3MU_HIT_THUMB, 0);
        OK(g_p.scroll_max > 0 && fabsf(th.y - (bar.y + (bar.h - th.h) * g_p.scroll / g_p.scroll_max)) < 2);
        z = v; z.scroll = g_p.scroll_max; OK(Paint(&z) && g_p.scroll == g_p.scroll_max && fabsf(Find(N3MU_HIT_THUMB, 0)->y + th.h - bar.y - bar.h) < 3);
        OK(g_p.dirty_y1 > g_p.dirty_y0 && Paint(&z) && g_p.dirty_y1 == g_p.dirty_y0);
        z.scroll = 0; OK(Paint(&z));
        OK(Paint(&v));
    }
    {
        const float s = g_p.scroll;
        v.status = "x";
        OK(Paint(&v) && g_p.scroll == s);                                       // the same scroll asked again: ours stands
        v.scroll = 1; OK(Paint(&v) && g_p.scroll == 1);                          // the wheel moves it, selection or not
        v.scroll = 1e9f; OK(Paint(&v) && Find(N3MU_HIT_ROW, 317) && g_p.scroll < v.row_count);
        v.scroll = -4; OK(Paint(&v) && g_p.scroll == 0);
        v.scroll = NAN; OK(Paint(&v) && g_p.scroll == 0);
    }
    // text: missing characters draw something, never nothing, never a crash
    OK(MuGlyph(MU_REG, 0x10FFFD).font == MU_FONT_ICONS && MuGlyph(MU_REG, 0xFFFD).adv > 0 && MuGlyph(MU_REG, 0x200B).adv == 0);
    OK(MuGlyph(MU_REG, 'A').font == 0 && MuGlyph(MU_BOLD, 'A').font == 2 && MuGlyph(MU_REG, 0x26A0).font == MU_FONT_ICONS);
    {   // the three dots are three dots (the font's own box for them is one dot wide)
        const MuGlyphRef e = MuGlyph(MU_REG, 0x2026);
        OK(MuGlyphBitmap(e.font, e.gid, 40, 0).w > 18);
    }
    printf("Japanese letter from %s\n", MuGlyph(MU_REG, 0x93A7).font == MU_FONT_ICONS ? "nowhere: boxes" : "a system font");
    // bad input
    memset(&z, 0, sizeof z);
    OK(!MuPaint(NULL, &g_p) && !Paint(&z));
    z.size = sizeof z; OK(!Paint(&z));
    z.w = 900; z.h = 700; OK(Paint(&z));                                        // nothing but a size
    z.scale = NAN; z.tab_count = z.row_count = z.hint_count = 0x7FFFFFFF; OK(Paint(&z));  // counts without arrays
    z = v; z.tab_count = -5; z.row_count = -1; z.hint_count = -9; OK(Paint(&z));
    { N3MenuPicture small = {8}; OK(!MuPaint(&v, &small)); }
    z = v; z.w = z.h = 100000; OK(!Paint(&z));
    { N3MenuDialog d = {0}; z = v; z.dialog = &d; OK(Paint(&z)); d.input = ""; d.caret = 99; d.button_count = 7; OK(Paint(&z)); }
    {   // a very long list with the selection far down
        const int n = 30000;
        N3MenuRow* r = (N3MenuRow*)calloc((size_t)n, sizeof *r);
        for (i = 0; i < n; ++i) { r[i].id = i; r[i].kind = i % 9 - 1; r[i].label = "row"; r[i].note = i % 5 ? NULL : "note"; }
        r[15001].flags = S;
        z = v; z.rows = r; z.row_count = n; z.scroll = 0;
        OK(Paint(&z) && Find(N3MU_HIT_ROW, 15001));
        free(r);
        MuPaintForget();
    }
    for (i = 0; i < 60; ++i) {  // every size from a stamp to 4K, every text size
        z = i & 1 ? LongView(1920, 1080, 1) : CamView(1920, 1080, 1);
        z.w = 1 + (int)Rnd(i < 40 ? 700 : 2200); z.h = 1 + (int)Rnd(i < 40 ? 500 : 2160);
        z.scale = (float)Rnd(400) / 100;
        if (i % 3 == 0) z.dialog = &kDialog;
        OK(Paint(&z) == (z.w >= 16 && z.h >= 16));
    }
    {   // a page's longest message (159 characters) is drawn whole, on every size and text size
        static const int size[][2] = {{1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}};
        char s[160];
        for (k = 0; k < 159; ++k) s[k] = k % 8 == 7 ? ' ' : "Wmaonde"[k % 7];
        s[159] = 0;
        for (i = 0; i < 6; ++i) for (k = 0; k < 3; ++k) {
            z = CamView(size[i][0], size[i][1], 0.8f + 0.2f * (float)k);
            z.toast = s; g_muToastCut = -1;
            OK(Paint(&z) && g_muToastCut == 0);
        }
    }
    for (i = 0; i < 400; ++i) {  // random views on the same canvas: the partial repaint must stay equal to a full one
        N3MenuRow r[24], b[6];
        N3MenuTab t[20];
        N3MenuHint h[6];
        N3MenuDialog d;
        N3MenuKey key[12];
        memset(&d, 0, sizeof d);
        z = v;
        z.scroll = (float)Rnd(30) / 2;
        for (k = 0; k < 24; ++k) {
            r[k].id = k; r[k].kind = (int)Rnd(9); r[k].flags = Rnd(32); r[k].on = (int)Rnd(2);
            r[k].frac = (float)Rnd(150) / 100 - 0.2f; r[k].origin = (float)Rnd(3) / 2;
            r[k].label = RndStr(); r[k].value = Rnd(2) ? RndStr() : 0; r[k].warn = Rnd(3) ? 0 : RndStr(); r[k].note = Rnd(3) ? 0 : RndStr();
        }
        for (k = 0; k < 20; ++k) { t[k].id = k; t[k].flags = Rnd(32); t[k].gap = !Rnd(6); t[k].label = "Tab"; t[k].badge = Rnd(3) ? 0 : "7"; }
        for (k = 0; k < 6; ++k) { h[k].keys = Rnd(5) ? "A" : 0; h[k].text = RndStr(); b[k] = r[k]; }
        d.title = RndStr(); d.text = RndStr(); d.input = RndStr(); d.caret = (int)Rnd(90) - 2; d.buttons = b; d.button_count = (int)Rnd(7);
        for (k = 0; k < 12; ++k) { key[k].id = k; key[k].flags = Rnd(32); key[k].span = (int)Rnd(9) - 2; key[k].label = RndStr(); }
        if (Rnd(2)) { d.keys = key; d.key_count = (int)Rnd(13); d.key_cols = (int)Rnd(12) - 1; }
        z.rows = r; z.row_count = (int)Rnd(25); z.tabs = t; z.tab_count = (int)Rnd(21); z.hints = h; z.hint_count = (int)Rnd(7);
        z.help_text = RndStr(); z.toast = Rnd(3) ? 0 : RndStr(); z.dialog = Rnd(3) ? 0 : &d;
        z.mouse_x = (float)Rnd(1920); z.mouse_y = (float)Rnd(1080);
        if (i % 8) OK(Paint(&z));
        else if (!SameAsFull(&z)) { ++g_bad; printf("FAIL: partial != full, round %d\n", i); break; }
    }
    {   // memory: two sizes and many pages, over and over
        size_t before = 0;
        const N3MenuView a = LongView(1920, 1080, 1), b = ModsView(1280, 720, 1);
        for (i = 0; i < 3000; ++i) {
            char s[32];
            z = i & 1 ? a : b;
            snprintf(s, sizeof s, "%d", i);
            z.status = s;
            z.scale = 0.6f + (float)(i % 90) / 100;
            OK(Paint(&z));
            if (i == 999) before = Private();
            if (i % 500 == 499) printf("%.1f ", (double)Private() / 1048576);
        }
        printf("memory after 1000 paints %.1f MB, after 3000 %.1f MB\n", (double)before / 1048576, (double)Private() / 1048576);
        OK(Private() < before + 2 * 1048576);
    }
    // v4 topbar layout: hitboxes, glow/wave/ring partial==full, search/filter/subtabs, and v3-size compatibility
    {
        N3MenuView tv = TopbarMockView(1920, 1080, 1);
        N3MenuBar bar = kTopBar;
        N3MenuRow tr[COUNT(kTopRows)];
        N3MenuTab stabs[8];
        uint8_t sicons[8] = {N3MU_IC_CUBE, N3MU_IC_SWORDS, N3MU_IC_GRID, N3MU_IC_SLIDERS, N3MU_IC_EYE, N3MU_IC_GEAR, 0, 0};
        OK(Paint(&tv) && SameAsFull(&tv));
        OK(Find(N3MU_HIT_TAB, 1) && Find(N3MU_HIT_TAB, 4));
        OK(Find(N3MU_HIT_TAB_PREV, 0) && Find(N3MU_HIT_TAB_NEXT, 0));
        OK(!Find(N3MU_HIT_SUB_PREV, 0) && !Find(N3MU_HIT_SUB_NEXT, 0));  // no sub-tabs on Mods -> no flanking sub-tab pills
        OK(Find(N3MU_HIT_SEARCH, 0) && Find(N3MU_HIT_FILTER, 0) && Find(N3MU_HIT_FILTER, 1) && Find(N3MU_HIT_FILTER, 2));
        OK(Find(N3MU_HIT_CAT_FILTER, 0) && Find(N3MU_HIT_SORT, 0));
        OK(Find(N3MU_HIT_ROW, 504) && Find(N3MU_HIT_GROUP_SW, 504) && Find(N3MU_HIT_CARD_EXP, 504));
        OK(Find(N3MU_HIT_LESS, 505) && Find(N3MU_HIT_MORE, 505) && Find(N3MU_HIT_SLIDER, 509) && Find(N3MU_HIT_SCROLL, 0));
        // Search focus + filter switch + partial repaint matches full repaint
        bar.search = "Boss"; bar.search_caret = 4; bar.filter = 1; bar.sort_mode = 1; bar.flags |= N3MU_BAR_SEARCH_FOCUS;
        tv.bar = &bar;
        OK(Paint(&tv) && SameAsFull(&tv));
        // Moving focus down into child rows inside unified tray
        memcpy(tr, kTopRows, sizeof tr);
        tv.rows = tr;
        tr[3].flags &= ~S; tr[4].flags |= S;
        OK(Paint(&tv) && SameAsFull(&tv));
        tr[4].flags &= ~S; tr[8].flags |= S;
        OK(Paint(&tv) && SameAsFull(&tv));
        // Secondary subtabs + overflowing primary tabs + flanking LT/RT (and L2/R2, Z/C) sub-tab pills with zero overlap
        for (k = 0; k < 6; ++k) { stabs[k].id = 10 + k; stabs[k].flags = k == 2 ? S : 0; stabs[k].gap = 0; stabs[k].label = "Category Long Name"; stabs[k].badge = "9"; }
        stabs[6].id = 70; stabs[6].flags = C | S; stabs[6].gap = 0; stabs[6].label = "Subpage A"; stabs[6].badge = NULL;
        stabs[7].id = 71; stabs[7].flags = C; stabs[7].gap = 0; stabs[7].label = "Subpage B"; stabs[7].badge = NULL;
        tv.tabs = stabs; tv.tab_count = 8; tv.tab_icons = sicons;
        OK(Paint(&tv) && Find(N3MU_HIT_TAB, 70) && Find(N3MU_HIT_TAB, 71) && SameAsFull(&tv));
        {
            const N3MenuHit* sp = Find(N3MU_HIT_SUB_PREV, 0);
            const N3MenuHit* sn = Find(N3MU_HIT_SUB_NEXT, 0);
            const N3MenuHit* s0 = Find(N3MU_HIT_TAB, 70);
            const N3MenuHit* s1 = Find(N3MU_HIT_TAB, 71);
            OK(sp && sn && s0 && s1);
            if (sp && sn && s0 && s1) {
                OK(sp->x + sp->w < s0->x && s1->x + s1->w < sn->x);
                OK(sp->x >= (float)tv.x && sn->x + sn->w <= (float)(tv.x + tv.w));
            }
        }
        // Custom sub-tab hint labels (PlayStation L2/R2 and keyboard Z/C) repaint cleanly
        {
            const uint64_t g0 = g_p.generation;
            tv.sub_prev_hint = "L2"; tv.sub_next_hint = "R2";
            OK(Paint(&tv) && g_p.generation != g0 && SameAsFull(&tv));
            const uint64_t g1 = g_p.generation;
            tv.tab_prev_hint = "Q"; tv.tab_next_hint = "E";
            tv.sub_prev_hint = "Z"; tv.sub_next_hint = "C";
            OK(Paint(&tv) && g_p.generation != g1 && SameAsFull(&tv));
        }
        // Overflowing sub-tabs: clipped strictly between flanking sub-tab pills with zero overlap
        {
            N3MenuTab otabs[12];
            otabs[0].id = 10; otabs[0].flags = S; otabs[0].gap = 0; otabs[0].label = "Main"; otabs[0].badge = "11";
            for (k = 1; k < 12; ++k) {
                otabs[k].id = 100 + k; otabs[k].flags = C | (k == 6 ? S : 0); otabs[k].gap = 0;
                otabs[k].label = "Very Long Subtab Name"; otabs[k].badge = NULL;
            }
            z = TopbarMockView(1280, 720, 1);
            z.tabs = otabs; z.tab_count = 12; z.tab_icons = NULL;
            z.sub_prev_hint = "LT"; z.sub_next_hint = "RT";
            OK(Paint(&z) && SameAsFull(&z));
            {
                const N3MenuHit* sp = Find(N3MU_HIT_SUB_PREV, 0);
                const N3MenuHit* sn = Find(N3MU_HIT_SUB_NEXT, 0);
                const N3MenuHit* sc = Find(N3MU_HIT_TAB, 106);
                OK(sp && sn && sc && sp->x + sp->w < sc->x && sc->x + sc->w < sn->x);
            }
        }
        // v4 caller compatibility: view->size == offsetof(N3MenuView, sub_prev_hint) paints topbar with default LT/RT
        {
            z = tv;
            z.size = (uint32_t)offsetof(N3MenuView, sub_prev_hint);
            OK(Paint(&z) && Find(N3MU_HIT_SUB_PREV, 0) && Find(N3MU_HIT_SUB_NEXT, 0));
        }
        // Small & 4K screens
        z = TopbarMockView(1280, 720, 1); OK(Paint(&z) && SameAsFull(&z));
        z = TopbarMockView(3840, 2160, 1); OK(Paint(&z));
        // v3 caller compatibility: view->size == offsetof(N3MenuView, layout_flags) must succeed as v3 sidebar
        z = ModsView(1920, 1080, 1);
        z.size = (uint32_t)offsetof(N3MenuView, layout_flags);
        z.layout_flags = N3MU_LAY_TOPBAR;  // must be ignored when caller passes v3 size
        OK(Paint(&z) && !Find(N3MU_HIT_SEARCH, 0) && Find(N3MU_HIT_TAB, 1));
    }
    printf(g_bad ? "mu_paint_test: %d FAILED\n" : "mu_paint_test: ok\n", g_bad);
    return g_bad != 0;
}
