// mu_layout.c - see mu_layout.h. Sizes are those of the approved mock (2000x1125) times g.k. build\menuui_render.exe paints samples.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "mu_layout.h"
#pragma warning(push, 0)
#pragma warning(disable : 4100 4244 4456 4457 4505 4701)
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#pragma warning(pop)

#define MAX_TABS 64
#define MAX_ROWS 20000
#define MAX_HINTS 12
#define MAX_BUTTONS 32
#define MAX_KEYS 80
#define MAX_HITS 1024
#define C_BG 0xFF121315u
#define C_BAR 0xFF101113u
#define C_LINE 0xFF3A3B40u
#define C_ROWLINE 0xFF4A4B50u
#define C_EDGE 0xFF5C5D60u
#define C_TEXT 0xFFF4F5F8u
#define C_SOFT 0xFFC6C7CBu
#define C_GREY 0xFFB4B5B9u
#define C_DIM 0xFF9FA0A5u
#define C_OFF 0xFF6E6F75u
#define C_GOLD 0xFFF2B94Bu
#define C_SWITCH 0xFFEBB12Cu
#define C_BOX 0xFF17181Bu
#define C_HOVER 0x12FFFFFFu

static struct {
    float k;                 // pixels per mock pixel
    int w, h, ox, oy;        // canvas; its place on screen
    float mx, my;            // mouse on the canvas, -1 = none
    int modal;               // a dialog is open: nothing below it reacts
    N3MenuHit hit[MAX_HITS];
    int hits;
    int hover;               // index of the box under the mouse, -1
    uint64_t seen;           // hash of the last painted view (without the mouse)
    int valid;
    uint64_t gen;
    float scroll_max;
    float scroll, scroll_in; // used last time; asked for last time
    uint64_t sel_key;        // page + selected row of the last paint
    int rows_visible;
} g;
int g_muPainted, g_muToastCut;

static int P(float v) { return (int)floorf(v * g.k + 0.5f); }
static int Line1(void) { const int v = (int)(g.k + 0.35f); return v < 1 ? 1 : v; }
typedef struct { int weight; float size; } Font;
static float Adv(void* ctx, uint32_t cp) {
    const Font* f = (const Font*)ctx;
    return MuGlyph(f->weight, cp).adv * f->size;
}
static float Width(const char* s, int weight, float size) {
    Font f;
    f.weight = weight; f.size = size * g.k;
    return MuWidth(s, MuLen(s), Adv, &f);
}
static int Base(int y, int h, float size) { return y + (int)floorf((float)h * 0.5f + size * g.k * 0.414f + 0.5f); }  // centered line
// one line, "..." when it does not fit. Returns the width used.
static float Put(float x, int base, float maxw, const char* s, int weight, float size, MuCol c) {
    Font f;
    int cut, n;
    float w;
    if (!s || maxw <= 0) return 0;
    f.weight = weight; f.size = size * g.k;
    n = MuFit(s, MuLen(s), maxw, Adv(&f, 0x2026), Adv, &f, &cut);
    w = MuText(x, base, s, n, weight, f.size, c);
    if (cut && w + Adv(&f, 0x2026) <= maxw + 0.5f) w += MuText(x + w, base, "\xE2\x80\xA6", 3, weight, f.size, c);
    return w;
}
static float PutRight(float right, int base, float maxw, const char* s, int weight, float size, MuCol c) {
    float w = Width(s, weight, size);
    if (w > maxw) w = maxw;
    Put(right - w, base, maxw + 0.5f, s, weight, size, c);
    return w;
}
static int Wrap(const char* s, float w, int weight, float size, MuLine* ln, int max, int* more) {
    Font f;
    f.weight = weight; f.size = size * g.k;
    return MuWrap(s, MuLen(s), w, Adv, &f, ln, max, more);
}
static void PutLines(float x, int y, float w, int lh, const char* s, const MuLine* ln, int n, int more, int weight, float size, MuCol c) {
    int i;
    for (i = 0; i < n; ++i) {
        const int base = Base(y + i * lh, lh, size);
        if (i == n - 1 && more) {
            Font f;
            int cut, m;
            float u;
            f.weight = weight; f.size = size * g.k;
            m = MuFit(s + ln[i].a, ln[i].b - ln[i].a, w - Adv(&f, 0x2026), 0, Adv, &f, &cut);
            u = MuText(x, base, s + ln[i].a, m, weight, f.size, c);
            MuText(x + u, base, "\xE2\x80\xA6", 3, weight, f.size, c);
        } else MuText(x, base, s + ln[i].a, ln[i].b - ln[i].a, weight, size * g.k, c);
    }
}

static int Inside(MuR r) { return g.mx >= (float)r.x0 && g.mx < (float)r.x1 && g.my >= (float)r.y0 && g.my < (float)r.y1; }
static int Hover(MuR r, int in_dialog) { return (in_dialog || !g.modal) && !MuEmpty(r) && Inside(r); }
static void Hit(int what, int id, MuR r, MuR clip, int in_dialog) {
    N3MenuHit* h;
    if (g.modal && !in_dialog) return;
    r = MuIsect(r, clip);
    if (MuEmpty(r) || g.hits >= MAX_HITS) return;
    h = &g.hit[g.hits++];
    h->what = what; h->id = id;
    h->x = (float)(r.x0 + g.ox); h->y = (float)(r.y0 + g.oy); h->w = (float)(r.x1 - r.x0); h->h = (float)(r.y1 - r.y0);
}
static int TopHit(void) {
    int i;
    for (i = g.hits - 1; i >= 0; --i) {
        const N3MenuHit* h = &g.hit[i];
        const float x = g.mx + (float)g.ox, y = g.my + (float)g.oy;
        if (g.mx >= 0 && x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) return i;
    }
    return -1;
}
static MuR Box(int x, int y, int w, int h) { MuR r; r.x0 = x; r.y0 = y; r.x1 = x + w; r.y1 = y + h; return r; }

// ---- pictures: decoded once, resized to the size in use
typedef struct { uint8_t* src; int w, h, tried; uint32_t* px; int pw, ph, cap; uint64_t id; } Pic;
static Pic g_art, g_icon;
static void Decode(Pic* p, int res) {
    int n, c;
    const void* d;
    if (p->tried) return;
    p->tried = 1;
    d = MuResource(res, &n);
    if (d) p->src = stbi_load_from_memory((const stbi_uc*)d, n, &p->w, &p->h, &c, 4);
}
// source rectangle (sx, sy, sw, sh) -> pw x ph on `paper`; fade > 0: from paper at the top to the picture at fade * ph
static const uint32_t* Resize(Pic* p, int pw, int ph, float sx, float sy, float sw, float sh, MuCol paper, float fade) {
    int x, y, c;
    if (!p->src || pw < 1 || ph < 1 || pw > 4096 || ph > 4096) return NULL;
    if (p->px && p->pw == pw && p->ph == ph) return p->px;
    if (pw * ph > p->cap) {
        free(p->px);
        p->px = (uint32_t*)malloc((size_t)(pw * ph) * 4);
        p->cap = p->px ? pw * ph : 0;
        if (!p->px) return NULL;
    }
    for (y = 0; y < ph; ++y) {
        const float t = fade > 0 ? MuClampF(((float)y + 0.5f) / ((float)ph * fade), 0, 1) : 1;
        const float stepx = sw / (float)pw, stepy = sh / (float)ph;
        const int ny = stepy > 1 ? (int)ceilf(stepy) : 1, nx = stepx > 1 ? (int)ceilf(stepx) : 1;
        for (x = 0; x < pw; ++x) {
            float acc[4] = {0, 0, 0, 0};
            MuCol out = 0xFF000000u;
            int i, j;
            for (j = 0; j < ny; ++j)
                for (i = 0; i < nx; ++i) {  // bilinear samples spread over the source area of this pixel
                    const float fx = MuClampF(sx + ((float)x + ((float)i + 0.5f) / (float)nx) * stepx - 0.5f, 0, (float)(p->w - 1));
                    const float fy = MuClampF(sy + ((float)y + ((float)j + 0.5f) / (float)ny) * stepy - 0.5f, 0, (float)(p->h - 1));
                    const int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < p->w ? x0 + 1 : x0, y1 = y0 + 1 < p->h ? y0 + 1 : y0;
                    const float ax = fx - (float)x0, ay = fy - (float)y0;
                    const uint8_t* q[4];
                    const float wt[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
                    int m;
                    q[0] = p->src + 4 * (y0 * p->w + x0); q[1] = p->src + 4 * (y0 * p->w + x1);
                    q[2] = p->src + 4 * (y1 * p->w + x0); q[3] = p->src + 4 * (y1 * p->w + x1);
                    for (m = 0; m < 4; ++m) {
                        const float a = wt[m] * (float)q[m][3] / 255.0f;
                        for (c = 0; c < 3; ++c) acc[c] += a * (float)q[m][c];
                        acc[3] += a;
                    }
                }
            for (c = 0; c < 3; ++c) {
                const float n = (float)(nx * ny), bg = (float)(paper >> (16 - 8 * c) & 255);
                const float v = acc[c] / n * t + bg * (1 - acc[3] / n * t);
                out |= (MuCol)MuClampI((int)(v + 0.5f), 0, 255) << (16 - 8 * c);
            }
            p->px[y * pw + x] = out;
        }
    }
    p->pw = pw; p->ph = ph;
    p->id = MuMix(MuMix(p == &g_art ? 1 : 2, (uint64_t)pw << 32 | (uint32_t)ph), 5);
    return p->px;
}

// ---- small parts
static float CapWidth(const char* s, int n, float size) {
    Font f;
    float w;
    f.weight = MU_SEMI; f.size = size * g.k;
    w = MuWidth(s, n, Adv, &f) + (float)(2 * P(8));
    return w < (float)P(29) ? (float)P(29) : floorf(w + 0.5f);
}
static float KeyCap(int x, int cy, const char* s, int n, float size, MuCol edge, MuCol text, MuCol paper) {
    const int h = P(29), y = cy - h / 2, w = (int)CapWidth(s, n, size);
    Font f;
    float tw;
    f.weight = MU_SEMI; f.size = size * g.k;
    tw = MuWidth(s, n, Adv, &f);
    MuFrame(x, y, w, h, (float)h * 0.5f, Line1(), edge, paper);
    MuText((float)x + ((float)w - tw) * 0.5f, Base(y - Line1(), h, size), s, n, MU_SEMI, f.size, text);
    return (float)w;
}
static int PillW(const char* s) { return (int)(Width(s, MU_REG, 16) + 0.5f) + P(12 + 12 + 19); }
static void WarnPill(int x, int cy, int w, const char* s, int dim) {
    const int h = P(29), y = cy - h / 2, base = Base(y, h, 16);
    const MuCol c = dim ? 0xFFA88440u : C_GOLD;
    MuFrame(x, y, w, h, 7 * g.k, Line1(), 0xFF7A5A1Cu, 0xFF2B2110u);
    MuIcon((float)(x + P(12)), base, MU_IC_WARN, 15 * g.k, c);
    Put((float)(x + P(31)), base, (float)(w - P(31 + 11)), s, MU_REG, 16, c);
}
static void Switch(int x, int cy, int on, int dis) {
    const int w = P(54), h = P(28), y = cy - h / 2;
    if (on) {
        const int d = P(20), m = (h - d) / 2;
        MuRound(x, y, w, h, (float)h * 0.5f, dis ? 0xFF7A6026u : C_SWITCH);
        MuRound(x + w - m - d, y + m, d, d, (float)d * 0.5f, dis ? 0xFFB4B5B9u : 0xFFFFFFFFu);
    } else {
        const int d = P(20), m = (h - d) / 2;
        MuFrame(x, y, w, h, (float)h * 0.5f, Line1(), dis ? C_LINE : C_EDGE, dis ? 0xFF1E1F22u : 0xFF2E2F34u);
        MuRound(x + m, y + m, d, d, (float)d * 0.5f, dis ? C_OFF : C_GREY);
    }
}
// the colour a row picks: a small box in it
static void Swatch(int x, int cy, int32_t rgb, int dis) {
    MuFrame(x, cy - P(22) / 2, P(34), P(22), 5 * g.k, Line1(), dis ? C_LINE : C_EDGE, 0xFF000000u | (uint32_t)rgb);
}
// the selected row: the fill alone marks it, no line at its side
static void Highlight(int x, int y, int w, int h) {
    MuGrad(x, y, w, h, 0, 0x997A5A2Au, 0x553D2F1Au);
}

// ---- rows
typedef struct { const N3MenuRow* rows; int n, x, w; } List;
static float LabelW(const List* l, const N3MenuRow* r) {  // room for wrapped text of a row
    float w = (float)(l->w - P(28));
    if (r->flags & N3MU_F_CHILD) w -= (float)P(44);
    if (r->kind != N3MU_ROW_INFO) return w * (r->kind == N3MU_ROW_HEADER ? 1.0f : 0.72f);
    if (r->value && *r->value) { float v = Width(r->value, MU_REG, 18) + (float)P(20); w -= v < w * 0.5f ? v : w * 0.5f; }
    return w;
}
static int NoteLines(const List* l, const N3MenuRow* r, MuLine* ln, int max, int* more) {
    *more = 0;
    return r->note && *r->note ? Wrap(r->note, LabelW(l, r), MU_REG, 16, ln, max, more) : 0;
}
enum { NOTE_MAX = 6, INFO_MAX = 40 };
static int RowHeight(void* ctx, int i) {
    const List* l = (const List*)ctx;
    const N3MenuRow* r = &l->rows[i];
    MuLine ln[INFO_MAX];
    int more, notes = NoteLines(l, r, ln, NOTE_MAX, &more), h;
    switch (r->kind) {
    case N3MU_ROW_HEADER: h = P(i ? 56.0f : 44.0f); break;
    case N3MU_ROW_GROUP: h = P((r->flags & N3MU_F_GROUP_SW) ? 58.0f : 70.0f); break;
    case N3MU_ROW_INFO:
        h = P(27) * Wrap(r->label ? r->label : "", LabelW(l, r), MU_REG, 18, ln, INFO_MAX, &more) + P(r->value && *r->value ? 26.0f : 16.0f);
        break;
    default: h = P(r->flags & N3MU_F_CHILD ? 54.0f : 62.0f); break;
    }
    return notes ? h + notes * P(22) + P(2) : h;
}
static int Lined(const N3MenuRow* r) { return r->kind != N3MU_ROW_INFO || (r->value && *r->value); }

static void PaintRow(const List* l, int i, int y, int h, MuR view) {
    const N3MenuRow* r = &l->rows[i];
    const int dis = (r->flags & N3MU_F_DISABLED) != 0, child = (r->flags & N3MU_F_CHILD) != 0, sel = (r->flags & N3MU_F_SELECTED) != 0;
    const int group = r->kind == N3MU_ROW_GROUP, info = r->kind == N3MU_ROW_INFO;
    const int x = l->x + (child ? P(44) : 0), w = l->w - (child ? P(44) : 0), right = x + w - P(14);
    const MuR box = Box(x, y, w, h), seen = MuIsect(box, view);
    const char* val = r->value && *r->value ? r->value : NULL;
    const MuCol ink = dis ? C_OFF : (r->flags & N3MU_F_DIM) ? C_DIM : C_TEXT;
    const float size = group ? 22.0f : info ? 18.0f : child ? 19.0f : 20.0f;
    MuLine ln[INFO_MAX];
    int more, notes = NoteLines(l, r, ln, NOTE_MAX, &more);
    const int noteh = notes ? notes * P(22) + P(2) : 0;
    const int top = (notes ? y + P(4) : y) + Line1(), lh = h - noteh - Line1(), cy = top + (lh + 1) / 2;
    float tx = (float)(x + P(14)), end = (float)right;  // free room for the label
    if (r->kind == N3MU_ROW_HEADER) {
        const int base = y + lh - P(14);
        Put(tx, base, end - tx, r->label, MU_SEMI, 17, C_GOLD);
        if (val) PutRight(end, base, (end - tx) * 0.4f, val, MU_REG, 16, C_DIM);
        if (notes) PutLines(tx, y + lh - P(6), LabelW(l, r), P(22), r->note, ln, notes, more, MU_REG, 16, C_DIM);
        return;
    }
    if (sel) Highlight(x, y, w, h);
    else if (Hover(seen, 0) && !info) MuFill(x, y, w, h, C_HOVER);
    if (Lined(r)) MuFill(x, y, w, Line1(), C_ROWLINE);
    Hit(N3MU_HIT_ROW, r->id, box, view, 0);
    if (info) {
        const float lw = LabelW(l, r);
        const int py = y + P(val ? 13.0f : 8.0f);
        int m2, n;
        MuLine il[INFO_MAX];
        n = Wrap(r->label ? r->label : "", lw, MU_REG, 18, il, INFO_MAX, &m2);
        PutLines(tx, py, lw, P(27), r->label ? r->label : "", il, n, m2, MU_REG, 18, dis ? C_OFF : (r->flags & N3MU_F_DIM) ? C_DIM : C_SOFT);
        if (val) PutRight(end, Base(py, P(27), 18), (float)(w - P(28)) * 0.5f, val, MU_REG, 18, dis ? C_OFF : C_TEXT);
        if (notes) PutLines(tx, py + n * P(27), lw, P(22), r->note, ln, notes, more, MU_REG, 16, C_DIM);
        return;
    }
    {
        const float room = end - tx;
        const MuCol vc = dis ? C_OFF : (r->flags & N3MU_F_CHANGED) ? C_TEXT : C_DIM;
        if (group && (r->flags & N3MU_F_GROUP_SW)) {
            end -= (float)P(54);
            Switch((int)end, cy, (r->flags & N3MU_F_GROUP_ON) != 0, dis);
            if (!dis) Hit(N3MU_HIT_GROUP_SW, r->id, Box((int)end - P(10), y, P(74), h), view, 0);
            end -= (float)P(16);
        }
        if (group && r->warn && *r->warn) {
            int pw = PillW(r->warn);
            if ((float)pw > room * 0.45f) pw = (int)(room * 0.45f);
            end -= (float)pw;
            WarnPill((int)end, cy, pw, r->warn, dis);
            end -= (float)P(16);
        }
        switch (r->kind) {
        case N3MU_ROW_SWITCH:
            end -= (float)P(54);
            Switch((int)end, cy, r->on, dis);
            if (val) { end -= (float)P(14); end -= PutRight(end, Base(top, lh, 17), room * 0.35f, val, MU_REG, 17, C_DIM); }
            break;
        case N3MU_ROW_SLIDER: {
            float vw = val ? Width(val, MU_REG, 20) : 0;
            const float cap = room * 0.3f, lo = (float)P(52);
            int sw = P(170), sx, bh = P(6) > 3 ? P(6) : 3, by = cy - bh / 2, kd = P(18), a, b, kx;
            const float fr = MuClampF(r->frac, 0, 1), og = MuClampF(r->origin, 0, 1);
            if (vw > cap) vw = cap;
            if (val) PutRight(end, Base(top, lh, 20), cap, val, MU_REG, 20, vc);
            if (vw < lo) vw = lo;
            if ((float)sw > room * 0.36f) sw = (int)(room * 0.36f);
            end -= ceilf(vw) + (float)P(16) + (float)sw;
            sx = (int)end;
            MuRound(sx, by, sw, bh, (float)bh * 0.5f, C_LINE);
            a = sx + (int)((float)sw * (fr < og ? fr : og) + 0.5f);
            b = sx + (int)((float)sw * (fr < og ? og : fr) + 0.5f);
            if (b > a) MuRound(a, by, b - a, bh, (float)bh * 0.5f, dis ? 0xFF7A6026u : C_GOLD);
            kx = sx + (int)((float)sw * fr + 0.5f) - kd / 2;
            MuRound(kx, cy - kd / 2, kd, kd, (float)kd * 0.5f, dis ? C_OFF : 0xFFFFFFFFu);
            Hit(N3MU_HIT_SLIDER, r->id, Box(sx, y, sw, h), view, 0);
            end -= (float)(kd / 2);
            break;
        }
        case N3MU_ROW_CHOICE: {
            const int bw = P(34);
            const float cap = room * 0.45f;
            float vw = val ? Width(val, MU_REG, 19) : 0;
            const MuCol ac = dis ? C_OFF : sel ? C_GOLD : C_GREY;
            const int base = Base(top, lh, 19);
            MuR lr, rr;
            if (vw > cap) vw = cap;
            if (vw < (float)P(60)) vw = (float)P(60);
            rr = Box((int)end - bw + P(8), y, bw, h);
            lr = Box(rr.x0 - (int)ceilf(vw) - bw - P(4), y, bw, h);
            if (!dis && Hover(MuIsect(rr, view), 0)) MuRound(rr.x0, cy - P(15), bw, P(30), 6 * g.k, 0x20FFFFFFu);
            if (!dis && Hover(MuIsect(lr, view), 0)) MuRound(lr.x0, cy - P(15), bw, P(30), 6 * g.k, 0x20FFFFFFu);
            MuIcon((float)rr.x0 + ((float)bw - 0.45f * 19 * g.k) * 0.5f, base, MU_IC_CH_RIGHT, 19 * g.k, ac);
            MuIcon((float)lr.x0 + ((float)bw - 0.45f * 19 * g.k) * 0.5f, base, MU_IC_CH_LEFT, 19 * g.k, ac);
            if (val) {
                float tw = Width(val, MU_REG, 19);
                if (tw > cap) tw = cap;
                Put((float)lr.x1 + ((float)(rr.x0 - lr.x1) - tw) * 0.5f, base, cap + 0.5f, val, MU_REG, 19,
                    dis ? C_OFF : (r->flags & N3MU_F_CHANGED) ? C_TEXT : C_SOFT);
            }
            if (!dis) { Hit(N3MU_HIT_LESS, r->id, lr, view, 0); Hit(N3MU_HIT_MORE, r->id, rr, view, 0); }
            end = (float)lr.x0;
            if (r->flags & N3MU_F_SWATCH) { end -= (float)P(38); Swatch((int)end, cy, r->on, dis); end -= (float)P(4); }
            break;
        }
        case N3MU_ROW_KEY: {
            MuLine cap[6];
            const int n = val ? MuSplitKeys(val, MuLen(val), cap, 6) : 0;
            int c;
            float need = 0;
            for (c = 0; c < n; ++c) need += CapWidth(val + cap[c].a, cap[c].b - cap[c].a, 15) + (c ? (float)P(24) : 0);
            if (need > room * 0.6f) { end -= PutRight(end, Base(top, lh, 18), room * 0.6f, val, MU_REG, 18, dis ? C_OFF : C_SOFT); break; }
            for (c = n - 1; c >= 0; --c) {
                const char* s = val + cap[c].a;
                const int m = cap[c].b - cap[c].a;
                end -= CapWidth(s, m, 15);
                KeyCap((int)end, cy, s, m, 15, dis ? C_LINE : C_GREY, dis ? C_OFF : C_TEXT, sel ? 0xFF2A2116u : C_BG);
                if (c) {
                    Put(end - (float)P(17), Base(top, lh, 16), (float)P(14), "+", MU_REG, 16, C_DIM);
                    end -= (float)P(24);
                }
            }
            break;
        }
        default:
            if (val) end -= PutRight(end, Base(top, lh, group ? 18.0f : 20.0f), room * 0.5f, val, MU_REG, group ? 18.0f : 20.0f,
                                     dis ? C_OFF : group ? C_TEXT : vc);
            break;
        }
        if (!group && r->warn && *r->warn) {
            int pw = PillW(r->warn);
            if ((float)pw > room * 0.35f) pw = (int)(room * 0.35f);
            if (end - tx - (float)pw > (float)P(120)) {
                end -= (float)(P(16) + pw);
                WarnPill((int)end, cy, pw, r->warn, dis);
            }
        }
        end -= (float)P(14);
        if (group && !(r->flags & N3MU_F_GROUP_SW)) {
            MuIcon(tx + 2 * g.k, Base(top, lh, 20), r->on ? MU_IC_CH_DOWN : MU_IC_CH_RIGHT, 20 * g.k, dis ? C_OFF : C_TEXT);
            tx += (float)P(38);
        }
        {
            const MuCol gink = (group && (r->flags & N3MU_F_GROUP_SW)) ? (dis ? C_OFF : (r->flags & N3MU_F_DIM) ? C_DIM : C_GOLD) : ink;
            Put(tx, Base(top, lh, size), end - tx, r->label, group ? MU_SEMI : MU_REG, size, gink);
        }
        if (notes) PutLines(tx, top + lh / 2 + P(group ? 16.0f : 14.0f), LabelW(l, r), P(22), r->note, ln, notes, more, MU_REG, 16, dis ? C_OFF : C_DIM);
    }
}

// ---- sidebar
static void PaintSide(const N3MenuView* v, int y0, int y1, int w) {
    const int line = Line1(), px = line + P(14), top = y0 + P(16);
    const int n = v->tabs ? MuClampI(v->tab_count, 0, MAX_TABS) : 0;
    float f = 1;
    int i, pass, total = 0, y, off = 0, cur = -1, cur_y = 0, cur_h = 0;
    const int room = y1 - P(10) - top;
    MuR view = Box(0, y0, w - line, y1 - y0);
    for (pass = 0; pass < 2; ++pass) {  // too many for the height: first closer together, then the open one is kept in view
        total = 0;
        for (i = 0; i < n; ++i) {
            const int child = (v->tabs[i].flags & N3MU_F_CHILD) != 0;
            if (v->tabs[i].gap) total += 2 * P(10 * f) + line;
            if (v->tabs[i].flags & N3MU_F_SELECTED) { cur = i; cur_y = total; cur_h = P((child ? 37 : 46) * f); }
            total += P((child ? 37 : 46) * f);
        }
        if (total <= room || pass) break;
        f = MuClampF((float)room / (float)total * 0.995f, 0.76f, 1);
    }
    if (total > room && cur >= 0) off = MuClampI(cur_y + cur_h / 2 - room / 2, 0, total - room);
    {   // the painting fills what the tabs leave free, never behind them; gone when that is only a strip
        const int free_h = y1 - (top + total + P(8));
        const int ah = free_h < P(330) ? free_h : P(330);
        Decode(&g_art, 104);
        if (ah >= P(90) && g_art.src) {
            const float s = fmaxf((float)(w - line) / (float)g_art.w, (float)P(330) / (float)g_art.h);  // css "cover", bottom
            const float sw = (float)(w - line) / s, sh = (float)ah / s;
            const uint32_t* px2 = Resize(&g_art, w - line, ah, ((float)g_art.w - sw) * 0.5f, (float)g_art.h - sh, sw, sh, C_BG, 0.45f);
            MuImage(0, y1 - ah, w - line, ah, px2, g_art.id);
        }
    }
    MuFill(w - line, y0, line, y1 - y0, C_LINE);
    view.y0 = total > room ? top : y0;
    if (total > room) view.y1 = y1 - P(10);
    MuClip(&view);
    y = top - off;
    for (i = 0; i < n; ++i) {
        const N3MenuTab* t = &v->tabs[i];
        const int child = (t->flags & N3MU_F_CHILD) != 0, sel = (t->flags & N3MU_F_SELECTED) != 0, dis = (t->flags & N3MU_F_DISABLED) != 0;
        const int h = P((child ? 37 : 46) * f), tw = w - 2 * px;
        const float size = child ? 17.0f : 19.0f, tx = (float)(px + P(child ? 38.0f : 14.0f)) + (sel && !child ? (float)line : 0);
        const float right = (float)(px + tw - P(14));
        const int weight = sel ? MU_SEMI : MU_REG;
        MuCol c = child ? (sel ? C_GOLD : C_GREY) : C_TEXT;
        MuR box;
        float bw = 0;
        if (t->gap) {
            MuFill(px + P(6), y + P(10 * f), tw - 2 * P(6), line, C_ROWLINE);
            y += 2 * P(10 * f) + line;
        }
        box = Box(px, y, tw, h);
        if (y < view.y1 && y + h > view.y0) {
            if (sel && !child) {
                MuRound(px, y, tw, h, 7 * g.k, 0xFFA88440u);
                MuGrad(px + line, y + line, tw - 2 * line, h - 2 * line, 6 * g.k, 0xFF7A5A2Au, 0xFF3D2F1Au);
            } else if (Hover(MuIsect(box, view), 0)) MuRound(px, y, tw, h, 7 * g.k, C_HOVER);
            if (dis || (t->flags & N3MU_F_DIM)) c = dis ? C_OFF : C_DIM;
            if (t->badge && *t->badge) bw = PutRight(right, Base(y, h, 16), (float)tw * 0.35f, t->badge, MU_REG, 16, C_GREY) + (float)P(10);
            Put(tx, Base(y, h, size), right - bw - tx, t->label, weight, size, c);
            Hit(N3MU_HIT_TAB, t->id, box, view, 0);
        }
        y += h;
    }
    MuClip(NULL);
    if (off > 0) MuIcon((float)w * 0.5f - 6 * g.k, top - P(1), MU_IC_UP, 13 * g.k, C_GREY);
    if (total > room && off < total - room) MuIcon((float)w * 0.5f - 6 * g.k, y1 - P(2), MU_IC_DOWN, 13 * g.k, C_GREY);
}

// ---- header and footer
static void PaintTop(const N3MenuView* v, int h) {
    const int line = Line1(), is = P(36), x = line + P(28);
    const uint32_t* px;
    float tx = (float)x, sw, right = (float)(g.w - P(28)), tw;
    MuFill(0, 0, g.w, h, C_BAR);
    MuFill(0, h - line, g.w, line, C_LINE);
    Decode(&g_icon, 105);
    px = g_icon.src ? Resize(&g_icon, is, is, 0, 0, (float)g_icon.w, (float)g_icon.h, C_BAR, 0) : NULL;
    if (px) { MuImage(x, (h - line - is) / 2, is, is, px, g_icon.id); tx += (float)(is + P(14)); }
    tw = Width(v->title, MU_SEMI, 23);
    sw = v->status ? Width(v->status, MU_REG, 17) : 0;
    if (sw > 0) {
        const float room = right - tx - tw - (float)P(24), least = (right - tx) * 0.3f;
        PutRight(right, Base(0, h - line, 17), room > least ? room : least, v->status, MU_REG, 17, C_GREY);
        right -= (sw < (room > least ? room : least) ? sw : (room > least ? room : least)) + (float)P(20);
    }
    Put(tx, Base(0, h - line, 23), right - tx, v->title, MU_SEMI, 23, C_TEXT);
}
static void PaintFoot(const N3MenuView* v, int y, int h) {
    const int line = Line1(), n = v->hints ? MuClampI(v->hint_count, 0, MAX_HINTS) : 0;
    const float room = (float)(g.w - 2 * P(28));
    float w[MAX_HINTS], sum = 0, gap = (float)P(28), x = (float)(line + P(28));
    int i, use = n;
    MuFill(0, y, g.w, h, C_BAR);
    MuFill(0, y, g.w, line, C_LINE);
    for (i = 0; i < n; ++i) {
        const int kn = MuLen(v->hints[i].keys);
        w[i] = (kn ? CapWidth(v->hints[i].keys, kn, 15) + (float)P(9) : 0) + Width(v->hints[i].text, MU_REG, 18);
        sum += w[i];
    }
    if (n > 1 && sum + gap * (float)(n - 1) > room) gap = MuClampF((room - sum) / (float)(n - 1), (float)P(14), gap);
    while (use > 1 && sum + gap * (float)(use - 1) > room) sum -= w[--use];  // the last ones do not fit
    for (i = 0; i < use; ++i) {
        const int kn = MuLen(v->hints[i].keys), cy = y + line + (h - line) / 2;
        float tx = x;
        if (kn) tx += KeyCap((int)x, cy, v->hints[i].keys, kn, 15, C_GREY, C_TEXT, C_BAR) + (float)P(9);
        Put(tx, Base(y, h - line, 18), room, v->hints[i].text, MU_REG, 18, C_TEXT);
        x += w[i] + gap;
    }
}

// ---- dialog
static void PaintDialog(const N3MenuDialog* d) {
    enum { TEXT_MAX = 24, INPUT_MAX = 96 };
    const MuR all = Box(0, 0, g.w, g.h);
    const int pad = P(28), line = Line1(), n = d->buttons ? MuClampI(d->button_count, 0, MAX_BUTTONS) : 0, bh = P(46), bg = P(12);
    int w = P(660), h, x, y, i, tn, more, in = 0, im = 0, il = 0, first = 0, shown = n, stack = 0, blockh, spare;
    MuLine tl[TEXT_MAX], nl[INPUT_MAX];
    float bw[MAX_BUTTONS], sum = 0;
    const int kn = d->keys ? MuClampI(d->key_count, 0, MAX_KEYS) : 0, kc = MuClampI(d->key_cols, 1, 40), kg = P(6);
    int kl = 0, kh = P(44), keysh = 0, col = 0;
    const char* text = d->text ? d->text : "";
    if (w > g.w - 2 * P(24)) w = g.w - 2 * P(24);
    MuFill(0, 0, g.w, g.h - P(66), 0x99000000u);  // the button hints below stay readable: they are the dialog's
    for (i = 0; i < n; ++i) {
        bw[i] = Width(d->buttons[i].label, MU_SEMI, 19) + (d->buttons[i].value ? Width(d->buttons[i].value, MU_REG, 17) + (float)P(12) : 0) + (float)P(44);
        if (bw[i] < (float)P(130)) bw[i] = (float)P(130);
        sum += bw[i] + (float)(i ? bg : 0);
    }
    if (sum > (float)(w - 2 * pad)) stack = 1;
    if (stack) {
        const int fit = MuClampI((g.h * 6 / 10) / (bh + P(8)), 1, MAX_BUTTONS);
        if (shown > fit) {
            shown = fit;
            for (i = 0; i < n; ++i) if (d->buttons[i].flags & N3MU_F_SELECTED) first = MuClampI(i - fit / 2, 0, n - fit);
        }
    }
    blockh = !n ? 0 : stack ? shown * (bh + P(8)) - P(8) : bh;
    for (i = 0; i < kn; ++i) {  // lines of keys
        const int s = MuClampI(d->keys[i].span, 1, kc);
        if (!i || col + s > kc) { ++kl; col = 0; }
        col += s;
    }
    if (kl) {
        const int most = g.h * 4 / 10 / kl - kg;
        if (kh > most) kh = most > 8 ? most : 8;
        keysh = kl * (kh + kg) - kg + P(16);
    }
    spare = g.h - 2 * P(24) - 2 * pad - P(44) - (n ? blockh + P(24) : 0) - keysh;  // what text and input may use
    more = 0;
    tn = *text ? Wrap(text, (float)(w - 2 * pad), MU_REG, 19, tl, MuClampI((d->input ? spare / 2 : spare) / P(28), 1, TEXT_MAX), &more) : 0;
    if (d->input) {
        in = Wrap(d->input, (float)(w - 2 * pad - P(28)), MU_REG, 19, nl, INPUT_MAX, &im);
        if (MuLen(d->input) && d->input[MuLen(d->input) - 1] == '\n' && in < INPUT_MAX) { nl[in].a = nl[in].b = MuLen(d->input); ++in; }
        il = MuClampI((spare - tn * P(28) - P(46)) / P(28), 1, 8);
        if (il > in) il = in;
    }
    h = 2 * pad + P(44) + tn * P(28) + (d->input ? il * P(28) + P(20) + (tn ? P(16) : 0) : 0) + keysh + (n ? P(24) + blockh : 0);
    if (!(d->title && *d->title)) h -= P(44);
    x = (g.w - w) / 2;
    y = (g.h - h) / 2;
    MuFrame(x, y, w, h, 12 * g.k, line, C_EDGE, C_BOX);
    y += pad;
    if (d->title && *d->title) { Put((float)(x + pad), Base(y - P(4), P(36), 26), (float)(w - 2 * pad), d->title, MU_BOLD, 26, C_TEXT); y += P(44); }
    if (tn) PutLines((float)(x + pad), y, (float)(w - 2 * pad), P(28), text, tl, tn, more, MU_REG, 19, C_SOFT);
    y += tn * P(28);
    if (d->input) {
        const int len = MuLen(d->input), caret = d->caret < 0 ? -1 : d->caret > len ? len : d->caret;
        const int ix = x + pad, iw = w - 2 * pad, ih = il * P(28) + P(20);
        int cl = in - 1, from;
        MuR clip;
        if (tn) y += P(16);
        MuFrame(ix, y, iw, ih, 7 * g.k, line, caret >= 0 ? C_GOLD : C_EDGE, 0xFF0C0D0Eu);
        if (caret >= 0) for (cl = in - 1; cl > 0 && nl[cl].a > caret; --cl) {}
        from = MuClampI(cl - il + 1, 0, in - il);
        clip = Box(ix + line, y, iw - 2 * line, ih);
        MuClip(&clip);
        for (i = from; i < from + il; ++i) {
            const int ly = y + P(10) + (i - from) * P(28);
            MuText((float)(ix + P(14)), Base(ly, P(28), 19), d->input + nl[i].a, nl[i].b - nl[i].a, MU_REG, 19 * g.k, C_TEXT);
            if (caret >= 0 && i == cl) {
                Font f;
                float cx;
                f.weight = MU_REG; f.size = 19 * g.k;
                cx = MuWidth(d->input + nl[i].a, caret > nl[i].a ? caret - nl[i].a : 0, Adv, &f);
                if (cx > (float)(iw - P(20))) cx = (float)(iw - P(20));
                MuFill(ix + P(14) + (int)cx, ly + P(3), P(2) > 1 ? P(2) : 1, P(22), C_GOLD);
            }
        }
        MuClip(NULL);
        y += ih;
    }
    if (kl) {
        const float step = (float)(w - 2 * pad + kg) / (float)kc;
        int ky = y + P(16) - (kh + kg);
        for (i = col = 0; i < kn; ++i) {
            const N3MenuKey* k = &d->keys[i];
            const int s = MuClampI(k->span, 1, kc), sel = (k->flags & N3MU_F_SELECTED) != 0, dis = (k->flags & N3MU_F_DISABLED) != 0;
            const int held = (k->flags & N3MU_F_CHANGED) != 0;
            const float size = MuClampF((float)kh / g.k * 0.46f, 8, 20);
            int kx, kw;
            MuR r;
            float tw;
            if (!i || col + s > kc) { ky += kh + kg; col = 0; }
            kx = x + pad + (int)((float)col * step + 0.5f);
            kw = x + pad + (int)((float)(col + s) * step + 0.5f) - kg - kx;
            col += s;
            r = Box(kx, ky, kw, kh);
            if (sel) {
                MuRound(kx, ky, kw, kh, 7 * g.k, C_GOLD);
                MuGrad(kx + line, ky + line, kw - 2 * line, kh - 2 * line, 6 * g.k, 0xFF7A5A2Au, 0xFF3D2F1Au);
            } else MuFrame(kx, ky, kw, kh, 7 * g.k, line, held ? C_GOLD : C_LINE, Hover(r, 1) && !dis ? 0xFF303136u : 0xFF232428u);
            tw = Width(k->label, MU_SEMI, size);
            if (tw > (float)(kw - P(8))) tw = (float)(kw - P(8));
            Put((float)kx + ((float)kw - tw) * 0.5f, Base(ky, kh, size), (float)(kw - P(8)) + 0.5f, k->label, MU_SEMI, size,
                dis ? C_OFF : held && !sel ? C_GOLD : C_TEXT);
            if (!dis) Hit(N3MU_HIT_KEY, k->id, r, all, 1);
        }
        y += keysh;
    }
    if (n) {
        float bx = (float)(x + w - pad) - sum;
        y += P(24);
        for (i = first; i < first + shown; ++i) {
            const N3MenuRow* b = &d->buttons[i];
            const int sel = (b->flags & N3MU_F_SELECTED) != 0, dis = (b->flags & N3MU_F_DISABLED) != 0;
            const int ww = stack ? w - 2 * pad : (int)bw[i], xx = stack ? x + pad : (int)bx;
            const MuR r = Box(xx, y, ww, bh);
            float lw = Width(b->label, MU_SEMI, 19), vw = b->value ? Width(b->value, MU_REG, 17) + (float)P(12) : 0;
            const float room = (float)(ww - P(24));
            float tx;
            if (lw + vw > room) lw = room - vw > room * 0.5f ? room - vw : room * 0.5f;
            tx = (float)xx + ((float)ww - lw - (vw < room - lw ? vw : room - lw)) * 0.5f;
            if (sel) {
                MuRound(xx, y, ww, bh, 7 * g.k, 0xFFA88440u);
                MuGrad(xx + line, y + line, ww - 2 * line, bh - 2 * line, 6 * g.k, 0xFF7A5A2Au, 0xFF3D2F1Au);
            } else MuFrame(xx, y, ww, bh, 7 * g.k, line, C_EDGE, Hover(r, 1) && !dis ? 0xFF303136u : 0xFF232428u);
            Put(tx, Base(y, bh, 19), lw + 0.5f, b->label, MU_SEMI, 19, dis ? C_OFF : C_TEXT);
            if (vw > 0) Put(tx + lw + (float)P(12), Base(y, bh, 17), room - lw - (float)P(12), b->value, MU_REG, 17, C_GREY);
            Hit(N3MU_HIT_BUTTON, b->id, r, all, 1);
            if (stack) y += bh + P(8);
            else bx += bw[i] + (float)bg;
        }
    }
}

// ---- the page
static void PaintPage(const N3MenuView* v, int x0, int y0, int y1, uint64_t page) {
    const int x = x0 + P(28), w = g.w - P(28) - x, line = Line1();
    int y = y0 + P(22), i, bottom = y1 - P(22), sel = -1, view_h, py, list_w = w;
    MuLine ln[8];
    int more = 0, n;
    List l;
    MuR view;
    float s, smax;
    const float in = MuClampF(v->scroll, 0, 1e7f);
    uint64_t sel_key;
    Put((float)x, Base(y, P(52), 44) - P(1), (float)w, v->page_title, MU_BOLD, 44, C_TEXT);
    y += P(52);
    if (v->page_note && *v->page_note) {
        n = Wrap(v->page_note, (float)w, MU_REG, 19, ln, 2, &more);
        PutLines((float)x, y, (float)w, P(25), v->page_note, ln, n, more, MU_REG, 19, C_GREY);
        y += n * P(25);
    }
    y += P(15);
    if ((v->help_title && *v->help_title) || (v->help_text && *v->help_text)) {
        const char* t = v->help_text ? v->help_text : "";
        const int title = v->help_title && *v->help_title ? 1 : 0;
        int bh, keep;
        n = *t ? Wrap(t, (float)(w - 2 * P(19)), MU_REG, 18, ln, MuClampI((bottom - y) / 2 / P(27) - 1, 1, 6), &more) : 0;
        bh = 2 * P(16) + 2 * line + (title + n) * P(27);
        keep = 2 * P(16) + 2 * line + 3 * P(27);  // room for two lines even when one is used: the list keeps its height from row to row
        MuFrame(x, bottom - bh, w, bh, 9 * g.k, line, C_LINE, C_BOX);
        if (title) Put((float)(x + P(19)), Base(bottom - bh + P(17), P(27), 18), (float)(w - 2 * P(19)), v->help_title, MU_BOLD, 18, C_TEXT);
        if (n) PutLines((float)(x + P(19)), bottom - bh + P(17) + title * P(27), (float)(w - 2 * P(19)), P(27), t, ln, n, more, MU_REG, 18, C_SOFT);
        bottom -= (bh > keep ? bh : keep) + P(12);
    }
    l.rows = v->rows; l.n = v->rows ? MuClampI(v->row_count, 0, MAX_ROWS) : 0;
    l.x = x; l.w = list_w;
    view_h = bottom - y;
    g.rows_visible = 0;
    g.scroll_max = 0;
    if (!l.n) {
        if (view_h > P(80) && !g.modal) Put((float)x, y + P(36), (float)w, "Nothing to show here.", MU_REG, 18, C_DIM);
        g.scroll = 0; g.scroll_in = in; g.sel_key = 0;
        return;
    }
    if (view_h < P(30)) return;
    for (i = 0; i < l.n && sel < 0; ++i) if (l.rows[i].flags & N3MU_F_SELECTED) sel = i;
    sel_key = MuMix(MuMix(page, sel < 0 ? 0 : (uint64_t)sel + 1), (uint64_t)view_h << 32 | (uint32_t)w);
    // the owner may keep sending the scroll it asked for last time: then ours stands
    s = in == g.scroll_in && g.sel_key ? g.scroll : in;
    if (sel >= 0 && sel_key != g.sel_key) {
        s = MuScrollTo(s, sel, view_h - line, RowHeight, &l);
        if (sel > 0 && (float)sel <= s && l.rows[sel - 1].kind == N3MU_ROW_HEADER) s = (float)(sel - 1);
    }
    smax = MuScrollMax(l.n, view_h - line, RowHeight, &l);
    s = MuClampF(s, 0, smax);
    g.scroll_max = smax;
    g.scroll = s; g.scroll_in = in; g.sel_key = sel_key;
    view = Box(x, y, w, view_h);
    MuClip(&view);
    i = (int)s;
    py = y - (int)((s - (float)i) * (float)RowHeight(&l, i) + 0.5f);
    for (; i < l.n && py < bottom; ++i) {
        const int h = RowHeight(&l, i);
        PaintRow(&l, i, py, h, view);
        if (py >= y && py + h <= bottom) ++g.rows_visible;
        py += h;
    }
    if (i == l.n && Lined(&l.rows[l.n - 1])) MuFill(x, py, w, line, C_ROWLINE);
    {   // rows cut by the edge fade out
        const int fade = P(26);
        for (n = 0; n < fade; ++n) {
            const MuCol c = (MuCol)(230 * (fade - n) / fade) << 24 | (C_BG & 0xFFFFFFu);
            if (s < smax - 0.01f) MuFill(x, bottom - 1 - n, w, 1, c);
            if (s > (float)(int)s) MuFill(x, y + n, w, 1, c);
        }
    }
    MuClip(NULL);
    if (smax > 0) {
        const int tw = P(6) > 3 ? P(6) : 3, tx = x + w + (P(28) - tw) / 2;
        int th = (int)((float)view_h * ((float)l.n - smax) / (float)l.n), ty;  // the same size at every scroll
        const MuR zone = Box(x + w + P(4), y, P(22), view_h);
        const int hot = Hover(zone, 0);
        th = MuClampI(th, P(36), view_h);
        ty = y + (int)((float)(view_h - th) * s / smax + 0.5f);
        MuRound(tx, y, tw, view_h, (float)tw * 0.5f, 0xFF232428u);
        MuRound(tx, ty, tw, th, (float)tw * 0.5f, hot ? C_GOLD : 0xFF7A5A2Au);
        Hit(N3MU_HIT_SCROLL, 0, zone, Box(0, 0, g.w, g.h), 0);
        Hit(N3MU_HIT_THUMB, 0, Box(zone.x0, ty, zone.x1 - zone.x0, th), Box(0, 0, g.w, g.h), 0);
    }
}
static void PaintToast(const char* s, int x0, int y0) {
    MuLine ln[6];  // a page's longest message (159 characters) fits whole
    int more, i, n, w = 0, x, y = y0 + P(18);
    const int maxw = MuClampI((g.w - x0) * 6 / 10, P(120), P(460));
    Font f;
    f.weight = MU_REG; f.size = 18 * g.k;
    n = Wrap(s, (float)maxw, MU_REG, 18, ln, 6, &more);
    g_muToastCut = more;
    for (i = 0; i < n; ++i) { const int q = (int)ceilf(MuWidth(s + ln[i].a, ln[i].b - ln[i].a, Adv, &f)); if (q > w) w = q; }
    if (w > maxw) w = maxw;
    x = g.w - P(28) - w - P(40);
    MuFrame(x, y, w + P(40), n * P(25) + P(20), 9 * g.k, Line1(), 0xFFA88440u, 0xFF2B2110u);
    PutLines((float)(x + P(20)), y + P(10), (float)w, P(25), s, ln, n, more, MU_REG, 18, C_TEXT);
}

// ---- one hash over everything the picture depends on, except the mouse
static uint64_t HStr(uint64_t h, const char* s) { return s ? MuHash(h, s, MuLen(s)) : MuMix(h, 0x51); }
static uint64_t HRows(uint64_t h, const N3MenuRow* r, int n) {
    int i;
    for (i = 0; i < n; ++i, ++r) {
        h = MuHash(h, &r->id, (int)((const char*)(&r->origin + 1) - (const char*)&r->id));
        h = HStr(HStr(HStr(HStr(h, r->label), r->value), r->warn), r->note);
    }
    return h;
}
static uint64_t HashView(const N3MenuView* v) {
    uint64_t h = MuHash(3, &v->x, 16);
    int i, n;
    h = MuHash(h, &v->scale, 8);  // scale, scroll
    h = HStr(HStr(HStr(HStr(h, v->title), v->status), v->page_title), v->page_note);
    h = HStr(HStr(HStr(h, v->help_title), v->help_text), v->toast);
    n = v->tabs ? MuClampI(v->tab_count, 0, MAX_TABS) : 0;
    for (i = 0; i < n; ++i) h = HStr(HStr(MuHash(h, &v->tabs[i].id, 12), v->tabs[i].label), v->tabs[i].badge);
    n = v->rows ? MuClampI(v->row_count, 0, MAX_ROWS) : 0;
    h = HRows(MuMix(h, (uint64_t)n), v->rows, n);
    n = v->hints ? MuClampI(v->hint_count, 0, MAX_HINTS) : 0;
    for (i = 0; i < n; ++i) h = HStr(HStr(h, v->hints[i].keys), v->hints[i].text);
    if (v->dialog) {
        const N3MenuDialog* d = v->dialog;
        n = d->buttons ? MuClampI(d->button_count, 0, MAX_BUTTONS) : 0;
        h = HRows(MuMix(HStr(HStr(HStr(MuMix(h, 77), d->title), d->text), d->input), (uint64_t)(uint32_t)d->caret), d->buttons, n);
        n = d->keys ? MuClampI(d->key_count, 0, MAX_KEYS) : 0;
        h = MuMix(h, (uint64_t)n << 32 | (uint32_t)d->key_cols);
        for (i = 0; i < n; ++i) h = HStr(MuHash(h, &d->keys[i].id, 12), d->keys[i].label);
    }
    return h;
}

void MuPaintForget(void) {
    g.valid = 0;
    MuDrawForget();
    MuTextForget();
}
int32_t MuPaint(const N3MenuView* view, N3MenuPicture* out) {
    N3MenuView v;
    uint64_t h, page;
    int w, hh, st;
    if (!view || !out || out->size < sizeof *out || view->size < sizeof v) return 0;
    v = *view;
    if (v.w < 16 || v.h < 16 || v.w > 8192 || v.h > 8192) return 0;
    v.x = MuClampI(v.x, -100000, 100000); v.y = MuClampI(v.y, -100000, 100000);
    g.mx = v.mouse_x - (float)v.x; g.my = v.mouse_y - (float)v.y;
    if (!(v.mouse_x >= 0 && v.mouse_y >= 0 && g.mx >= 0 && g.my >= 0 && g.mx < (float)v.w && g.my < (float)v.h)) g.mx = g.my = -1;
    h = HashView(&v);
    g_muPainted = 0;
    out->unfinished = 0;
    out->dirty_y0 = out->dirty_y1 = 0;
    if (!g.valid || h != g.seen || TopHit() != g.hover) {
        float k = MuClampF(v.scale, 0.3f, 8) * 0.96f;       // the mock is 1125 high, scale 1 is 1080
        if (k < 0.72f) k = 0.72f;                            // smallest text that still reads well ...
        k = fminf(k, fminf((float)v.w / 760, (float)v.h / 600));  // ... as long as the page has room
        g.valid = 0;
        MuTextFrame();
        g.k = k < 0.1f ? 0.1f : k;
        g.w = v.w; g.h = v.h; g.ox = v.x; g.oy = v.y;
        g.hits = 0;
        g.scroll_max = 0;
        g.modal = v.dialog != NULL;
        if (!MuBegin(v.w, v.h)) return 0;
        page = HStr(9, v.page_title);
        MuFill(0, 0, g.w, g.h, C_BG);
        if (g.w >= 160 && g.h >= 120) {
            const int top = P(74), foot = g.h - P(66);
            const int side = MuClampI((int)((float)g.w * 0.2685f + 0.5f), P(242), P(290)) + Line1();
            PaintSide(&v, top, foot, side);
            PaintPage(&v, side, top, foot, page);
            PaintTop(&v, top);
            PaintFoot(&v, foot, g.h - foot);
            if (v.toast && *v.toast) PaintToast(v.toast, side, top);
        }
        MuFill(0, 0, Line1(), g.h, C_EDGE);
        if (v.dialog && g.w >= 160 && g.h >= 120) PaintDialog(v.dialog);
        g_muPainted = MuEnd();
        if (g_muPainted) ++g.gen;
        out->dirty_y0 = g_muDirtyY0; out->dirty_y1 = g_muDirtyY1;
        g.hover = TopHit();
        g.seen = h;
        g.valid = !g_muUnfinished;  // the same view is painted again until every font is known
        out->unfinished = g_muUnfinished;
    }
    out->bgra = MuPixels(&w, &hh, &st);
    out->w = w; out->h = hh; out->stride = st;
    out->generation = g.gen;
    out->hits = g.hit; out->hit_count = g.hits;
    out->scroll = g.scroll;
    out->scroll_max = g.scroll_max;
    out->rows_visible = g.rows_visible;
    return 1;
}
