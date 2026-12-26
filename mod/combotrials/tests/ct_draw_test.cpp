// ct_draw_test.cpp - the strip's pixels: every kind of button in all three looks, at every size, inside its picture. With a folder as argument the pictures are
// written there (.bmp) for a person to look at. Built and run by ../build.bat.
#include <windows.h>
#include <string>
#include <vector>
#include "../ct_draw.h"
#include "../ct_one_calc.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static uint16_t Code(const std::string& n) { char t[24]; for (int c = 0; c < 0x200; ++c) if (CtCodeOk(c) && CtButtonName((uint16_t)c, t, sizeof t) && n == t) return (uint16_t)c; CHECK(!"no such button"); return 0; }
// "LB+X", "none" = no button, "?heavy" = the player's button is not known: a press with inputs of its own, and the map that makes these buttons of them
static CtMap g_map;
static CtPress Keys(const char* b, int dir = 0) {
    CtPress p = {}; std::string s = b; p.dir = dir;
    if (s == "none") return p;
    p.nin = 1;
    if (s[0] == '?') { p.in[0] = 250; for (int i = 1; i < CTW_N; ++i) if (s == std::string("?") + k_ct_word[i]) p.word = i; return p; }
    static int used = 30;
    auto in = [&](const std::string& n) { const uint16_t c = Code(n); for (int i = 0; i < 250; ++i) if (g_map.votes[i] && g_map.code[i] == c) return (uint8_t)i; ++used; g_map.code[used] = c; g_map.votes[used] = 9; return (uint8_t)used; };
    for (size_t at; (at = s.find('+')) != s.npos; s.erase(0, at + 1)) p.held[p.nheld++] = in(s.substr(0, at));
    p.in[0] = in(s);
    return p;
}
static void Step(CtTrial* t, const char* b, const char* name, int wait, int dir = 0) {
    CtStep& s = t->s[t->n++]; s = CtStep(); s.press = Keys(b, dir); s.wait = wait; s.weapon = 1; s.stance = CT_ST_MID; snprintf(s.name, sizeof s.name, "%s", name);
}
static void Save(const char* dir, const char* name, const std::vector<uint32_t>& px, int w, int h) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s.bmp", dir, name);
    FILE* f = fopen(p, "wb"); if (!f) return;
    BITMAPFILEHEADER fh = {0x4D42, (DWORD)(54 + w * h * 4), 0, 0, 54}; BITMAPINFOHEADER ih = {40, w, -h, 1, 32, BI_RGB};
    fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f);
    for (uint32_t c : px) {  // over a dim green field, as the game would be behind it
        const unsigned a = 255 - (c >> 24), r = (c >> 16 & 255) + 60 * a / 255, g = (c >> 8 & 255) + 78 * a / 255, b = (c & 255) + 62 * a / 255;
        const uint32_t o = 0xFF000000u | r << 16 | g << 8 | b; fwrite(&o, 4, 1, f);
    }
    fclose(f);
}
struct Pic { std::string file; CtTrial t; CtView v; };
static Pic& Playing(Pic& p, const char* file, int steps, int phase, double pos = 0) {  // steps done, each a little off the trial's time
    static CtPlay y; p.file = file;
    CtPlayStart(&y, &p.t, CT_NORMAL, 0);
    for (int i = 0; i < p.t.n; ++i) { y.you[i] = p.t.s[i].press; y.youMs[i] = p.t.s[i].wait + (i * 37 % 50) - 20; y.youIs[i] = p.t.s[i].press.nin != 0; }
    y.step = steps; y.phase = phase;
    if (phase == CTP_FAIL) { y.verdict = CTV_EARLY; y.ms = 150; y.youMs[steps] = p.t.s[steps].wait - 150; }
    if (phase == CTP_DONE) y.row = 3;
    if (!strcmp(file, "extra")) { y.hasCur = 1; y.cur = Keys("RB", CT_DIR_LEFT); }
    CtViewPlay(&p.v, &y, &g_map, 1, phase == CTP_DONE ? "Take a bow" : !strcmp(file, "extra") ? nullptr : "Great timing", pos);
    return p;
}
int main(int argc, char** argv) {
    static Pic pics[12]; int n = 0;
    static CtTrial six, lng; six.weapon = lng.weapon = 1; snprintf(six.title, CT_TITLE, "Sword trial 1"); snprintf(lng.title, CT_TITLE, "The very long one for a rainy day, by a friend");
    Step(&six, "X", "Mid Quick 1", 0); Step(&six, "X", "Sword of Kings", 350); Step(&six, "RB+A", "Ki Pulse (Mid)", 640); Step(&six, "Y", "Tiger Sprint", 300, CT_DIR_FWD); Step(&six, "Y", "Mid Strong 1", 430); Step(&six, "RB+X", "Frost Moon", 1520, CT_DIR_RIGHT);
    for (int i = 0; i < 30; ++i) { static const char* const b[] = {"X", "Y", "RB+A", "LB+B", "L3"}; static const char* const m[] = {"Mid Quick 1", "Swallow's Wing: Water", "Ki Pulse (Mid)", "Dodge", "Mid Strong 2"}; Step(&lng, b[i % 5], m[i % 5], i ? 200 + i * 40 : 0, i % 5); }
    { Pic& p = pics[n++]; p.file = "rec"; p.t.weapon = 1; Step(&p.t, "X", "Mid Quick 1", 0); Step(&p.t, "LT+RT", "Style shift", 420); Step(&p.t, "L3", "Mid Strong 1", 900, CT_DIR_BACK); Step(&p.t, "?heavy", "Mid Strong 2", 333, CT_DIR_RIGHT);
      CtViewFrom(&p.v, &p.t, &g_map, 0); p.v.rec = 1; snprintf(p.v.head, CT_LINE, "Recording - Sword"); snprintf(p.v.sub, CT_LINE, "Shift + K, or 4 seconds of rest, saves it"); }
    { Pic& p = pics[n++]; p.file = "saved"; p.t.weapon = 1; Step(&p.t, "Mouse1", "High Quick 1", 0); Step(&p.t, "Key-LShift+Mouse2", "Ki Pulse (High)", 300); Step(&p.t, "Key-R", "Moonlit Snow", 0); Step(&p.t, "Up", "Step", 5000); Step(&p.t, "none", "A very long name of a move that does not end", 12000); Step(&p.t, "Key-LCtrl+Key-LAlt+Key-LShift+Key-Space", "Dodge", 90);
      CtViewFrom(&p.v, &p.t, &g_map, 0); snprintf(p.v.head, CT_LINE, "Saved: Odachi trial 3, 6 steps"); snprintf(p.v.sub, CT_LINE, "trials\\Odachi 3.txt"); }
    for (int i = 0; i < 4; ++i) pics[n + i].t = six;
    Playing(pics[n++], "good", 3, CTP_RUN); Playing(pics[n++], "early", 3, CTP_FAIL); Playing(pics[n++], "finish", 6, CTP_DONE); Playing(pics[n++], "extra", 3, CTP_RUN);
    pics[n].t = lng; Playing(pics[n++], "long", 14, CTP_RUN, 9.4); pics[n].t = lng; Playing(pics[n++], "longearly", 14, CTP_FAIL, 10);
    pics[n].t = pics[1].t; snprintf(pics[n].t.title, CT_TITLE, "K"); Playing(pics[n++], "keys", 5, CTP_RUN);
    { Pic& p = pics[n]; p.t = six; Playing(pics[n++], "show", 3, CTP_RUN); p.v.big[0] = p.v.ms[0] = 0; snprintf(p.v.head, sizeof p.v.head, "Show me: %s", six.title); snprintf(p.v.sub, sizeof p.v.sub, "Watch the ghost. Any button stops it"); }  // as CtShowView
    for (int full = 0; full < 2; ++full) {  // both ways to play: One by one stands still at step 4, Full says the mistake
        static CtPlay y; static CtOne o; Pic& p = pics[n]; p.t = six; Playing(pics[n++], full ? "full" : "one", 3, full ? CTP_FAIL : CTP_RUN); snprintf(p.v.mode, sizeof p.v.mode, "%s", full ? "Full" : "One by one");
        if (full) continue;
        CtPlayStart(&y, &p.t, CT_NORMAL, 0); y.phase = CTP_RUN; y.step = 3; o.step = 3; o.state = CTO1_HELD; o.verdict = CTV_WRONG; o.heldAt = 1000; o.hasBad = 1; o.bad = Keys("B"); o.bad.t = 212;
        CtOneView(&p.v, &o, &y, &g_map, 3400);
        CHECK(p.v.r[3].mark == CTM_HOLD && !strcmp(p.v.sub, "Now: Tiger Sprint") && !strcmp(p.v.ms, "8 s"));
    }
    // every word fits next to a name, at every size, and so do the verdicts; the smallest it may get is still far larger than the rows' text
    for (int font : {16, 22, 29, 44}) for (int size : {16, 22, 36}) {
        CtTrial t = {}; t.weapon = 1; Step(&t, "X", "Dodge", 0); CtText x; CtView v = {}; v.play = 1;
        for (const char* title : {"Sword trial 1", "K", "The very long one for a rainy day, by a friend"}) {
            CtLook k = CtLookFor(font, size, 1); snprintf(v.head, CT_LINE, "%s", title); CtMeasure(&k, &t, &g_map, &v);
            CHECK(CtTextOpen(&x, &k)); const HFONT big = CtBigFont(&k, CT_BIG_STEPS - 1), one = CtBigFont(&k, 1), note = CtNoteFont(&k);
            int name = CtTextW(x.dc, x.head, title); if (name > CtHeadMax(&k)) name = CtHeadMax(&k);
            const int room = k.w - 2 * k.pad - 2 * CtGap(&k) - name;
            for (int a = 0; a < CTC_N; ++a) for (int i = 0; i < k_ct_cheer[a].n; ++i) { const std::string w = std::string(k_ct_cheer[a].w[i]) + "!"; ++g_checks; if (CtTextW(x.dc, big, w.c_str()) > room) { printf("too long: %s\n", w.c_str()); ++g_fail; } }
            CHECK(CtTextW(x.dc, one, "Too early") + k.pad + CtTextW(x.dc, note, "1234 ms") <= room); CHECK(CtTextW(x.dc, one, "Wrong move") <= room);
            SelectObject(x.dc, x.name); DeleteObject(big); DeleteObject(one); DeleteObject(note); CtTextClose(&x);
        }
    }
    LARGE_INTEGER q0, q1, qf; QueryPerformanceFrequency(&qf); double worst = 0;
    for (int font : {16, 22, 29, 44}) for (int size : {16, 22, 36}) for (int style = 0; style < 3; ++style) for (int at = 0; at < n; ++at) {
        Pic& w = pics[at];
        CtLook l = CtLookFor(font, size, w.v.n);
        CtMeasure(&l, &w.t, &g_map, &w.v);
        CHECK(l.w <= l.text * 30 && l.left <= l.w && (w.v.play ? l.left > l.w / 3 : l.left == l.w));
        if (at == 2) { CtLook m = CtLookFor(font, size, w.v.n); CtMeasure(&m, &pics[3].t, &g_map, &pics[3].v); CHECK(m.w == l.w && m.left == l.left); }  // the same box, right or wrong
        std::vector<uint32_t> px((size_t)l.w * l.h + 64, 0xABCDEF01u);
        CHECK(CtRender(px.data(), &l, &w.v, style));
        if (font == 22 && size == 22) {  // the time of one picture: the best of a few, other programs run, too
            double best = 1e9;
            for (int i = 0; i < 6; ++i) { QueryPerformanceCounter(&q0); CtRender(px.data(), &l, &w.v, style); QueryPerformanceCounter(&q1); const double ms = (double)(q1.QuadPart - q0.QuadPart) * 1e3 / (double)qf.QuadPart; if (ms < best) best = ms; }
            if (getenv("CT_TIMES")) printf("%s %d: %.1f ms\n", w.file.c_str(), style, best);
            if (best > worst) worst = best;
        }
        for (int i = 0; i < 64; ++i) CHECK(px[(size_t)l.w * l.h + i] == 0xABCDEF01u);  // nothing behind the picture
        px.resize((size_t)l.w * l.h);
        bool pre = true; int rows = 0, own = 0, want = 0;
        for (uint32_t c : px) { const unsigned a = c >> 24; pre &= (c >> 16 & 255) <= a + 1 && (c >> 8 & 255) <= a + 1 && (c & 255) <= a + 1; }
        CHECK(pre);
        auto light = [&](int x0, int x1, int y0, int y1) { int k = 0; for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { const uint32_t c = px[(size_t)y * l.w + x]; k += (c >> 16 & 255) > 185 && (c >> 8 & 255) > 175 && (c & 255) > 160; } return k; };  // the text's white, on any row
        const int list = l.top + l.cap;
        for (int i = 0; i < w.v.n; ++i) {  // every whole row has a name, and the player's side of it just what he pressed
            const int y0 = list + (int)((i - w.v.off) * l.row + .5);
            if (y0 < list) continue;
            ++want; rows += light(CtKeysAt(&l) + l.icon, l.left - 2, y0, y0 + l.row) > 15;
            if (w.v.play) own += (light(l.left + 2, l.w, y0, y0 + l.row) > 0) == (w.v.r[i].has == 1);
        }
        CHECK(rows == want && (!w.v.play || own == want || w.file == "keys"));
        if (w.v.play) for (int y : {list + 1, l.h - 2}) CHECK((px[(size_t)y * l.w + 1] ^ px[(size_t)y * l.w + l.w - 2]) == 0);  // a row's colour runs from edge to edge
        if (argc > 1 && font == 22 && size == 22) Save(argv[1], (w.file + std::to_string(style)).c_str(), px, l.w, l.h);
    }
    printf("one picture at 1080p: %.1f ms at most\n", worst);
    printf("ct_draw_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
