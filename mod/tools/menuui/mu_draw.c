// mu_draw.c - see mu_draw.h.
#include <emmintrin.h>
#include <math.h>
#include <stdlib.h>
#include "mu_draw.h"

#define CMDS 8192
#define RUN 49152      // characters in one frame
#define CELL_W 64
#define CELL_H 32
#define MAX_DIM 8192
#define CELLS ((MAX_DIM / CELL_W) * (MAX_DIM / CELL_H))
#define RECTS 256

enum { K_ROUND = 1, K_IMAGE, K_TEXT, K_GLOW, K_WAVE, K_RING };
typedef struct { uint16_t gid; uint8_t font, sub; int32_t x; } RunG;
typedef struct {
    int32_t kind;
    MuR b;              // what it may touch (already clipped)
    int32_t x, y, w, h;
    float rad, p0;      // text: size; glow: spread; wave: start_frac; ring: thick
    MuCol c0, c1;
    int32_t g0, gn;     // text: glyphs in g_run
    uint64_t id;        // image; round: 1 = vertical gradient
    const uint32_t* px;
} Cmd;
static Cmd g_cmd[CMDS];
static RunG g_run[RUN];
static int g_cmdN, g_runN;
static uint64_t g_hash[2][CELLS];
static uint8_t g_dirty[CELLS];
static int g_cur, g_all = 1;
static uint32_t* g_px;
static int g_w, g_h, g_stride;  // stride in pixels
static MuR g_clip;

int MuBegin(int w, int h) {
    if (w < 1 || h < 1 || w > MAX_DIM || h > MAX_DIM) return 0;
    if (w != g_w || h != g_h || !g_px) {
        _aligned_free(g_px);
        g_stride = (w + 63) & ~63;
        g_px = (uint32_t*)_aligned_malloc((size_t)g_stride * (size_t)h * 4, 64);
        g_w = g_px ? w : 0;
        g_h = g_px ? h : 0;
        g_all = 1;
        if (!g_px) return 0;
        memset(g_px, 0, (size_t)g_stride * (size_t)h * 4);
    }
    g_cmdN = g_runN = 0;
    MuClip(NULL);
    return 1;
}
void MuDrawForget(void) { g_all = 1; }
const uint32_t* MuPixels(int* w, int* h, int* stride) {
    *w = g_w; *h = g_h; *stride = g_stride * 4;
    return g_px;
}
void MuClip(const MuR* r) {
    const MuR all = {0, 0, g_w, g_h};
    g_clip = r ? MuIsect(all, *r) : all;
}
static Cmd* Add(int kind, MuR b) {
    Cmd* c;
    b = MuIsect(b, g_clip);
    if (MuEmpty(b) || g_cmdN >= CMDS) return NULL;
    c = &g_cmd[g_cmdN++];
    memset(c, 0, sizeof *c);
    c->kind = kind;
    c->b = b;
    return c;
}
void MuGrad(int x, int y, int w, int h, float rad, MuCol left, MuCol right) {
    const MuR b = {x, y, x + w, y + h};
    Cmd* c = Add(K_ROUND, b);
    if (!c) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->rad = MuClampF(rad, 0, (float)(w < h ? w : h) * 0.5f);
    c->c0 = left; c->c1 = right;
}
void MuVGrad(int x, int y, int w, int h, float rad, MuCol top, MuCol bot) {
    const MuR b = {x, y, x + w, y + h};
    Cmd* c = Add(K_ROUND, b);
    if (!c) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->rad = MuClampF(rad, 0, (float)(w < h ? w : h) * 0.5f);
    c->c0 = top; c->c1 = bot; c->id = 1;
}
void MuFill(int x, int y, int w, int h, MuCol c) { MuGrad(x, y, w, h, 0, c, c); }
void MuRound(int x, int y, int w, int h, float rad, MuCol c) { MuGrad(x, y, w, h, rad, c, c); }
void MuFrame(int x, int y, int w, int h, float rad, int border, MuCol bc, MuCol fill) {
    MuRound(x, y, w, h, rad, bc);
    MuRound(x + border, y + border, w - 2 * border, h - 2 * border, rad - (float)border, fill);
}
void MuGlowFrame(int x, int y, int w, int h, float rad, float spread, MuCol glow) {
    const int sp = (int)ceilf(MuClampF(spread, 0.5f, 64.0f)) + 1;
    const MuR b = {x - sp, y - sp, x + w + sp, y + h + sp};
    Cmd* c;
    if (w < 1 || h < 1 || !(glow >> 24)) return;
    c = Add(K_GLOW, b);
    if (!c) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->rad = MuClampF(rad, 0, (float)(w < h ? w : h) * 0.5f);
    c->p0 = MuClampF(spread, 0.5f, 64.0f);
    c->c0 = glow;
}
void MuWaveMotif(int x, int y, int w, int h, float rad, float start_frac, MuCol col) {
    const float sf = MuClampF(start_frac, 0.0f, 0.98f);
    const int sx = x + (int)floorf((float)w * sf);
    const MuR b = {sx, y, x + w, y + h};
    Cmd* c;
    if (w < 8 || h < 8 || !(col >> 24)) return;
    c = Add(K_WAVE, b);
    if (!c) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->rad = MuClampF(rad, 0, (float)(w < h ? w : h) * 0.5f);
    c->p0 = sf;
    c->c0 = col;
}
void MuRing(int cx, int cy, float r, float thick, MuCol ring_col, MuCol fill_col) {
    const float rr = MuClampF(r, 0.5f, 512.0f);
    const MuR b = {(int)floorf((float)cx - rr - 1.5f), (int)floorf((float)cy - rr - 1.5f),
                   (int)ceilf((float)cx + rr + 1.5f), (int)ceilf((float)cy + rr + 1.5f)};
    Cmd* c;
    if (!(ring_col >> 24) && !(fill_col >> 24)) return;
    c = Add(K_RING, b);
    if (!c) return;
    c->x = cx; c->y = cy; c->rad = rr;
    c->p0 = MuClampF(thick, 0.0f, rr);
    c->c0 = ring_col; c->c1 = fill_col;
}
void MuImage(int x, int y, int w, int h, const uint32_t* px, uint64_t id) {
    const MuR b = {x, y, x + w, y + h};
    Cmd* c = px ? Add(K_IMAGE, b) : NULL;
    if (!c) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->px = px;
    c->id = id;
}
static void PushG(float* pen, MuGlyphRef g, float size) {
    RunG* r;
    const int q = (int)floorf(*pen * 4 + 0.5f);
    *pen += g.adv * size;
    if (g_runN >= RUN) return;
    r = &g_run[g_runN++];
    r->gid = g.gid; r->font = g.font; r->sub = (uint8_t)(q & 3); r->x = q >> 2;
}
static void EndText(int g0, float x, float pen, int base, float size, MuCol col) {
    const MuR b = {(int)x - (int)(size * 0.3f) - 2, base - (int)(size * 1.25f) - 1, (int)pen + (int)(size * 0.3f) + 2, base + (int)(size * 0.5f) + 2};
    Cmd* c = g_runN > g0 ? Add(K_TEXT, b) : NULL;
    if (!c) { g_runN = g0; return; }
    c->y = base; c->rad = size; c->c0 = col; c->g0 = g0; c->gn = g_runN - g0;
}
float MuText(float x, int base, const char* s, int n, int weight, float size, MuCol c) {
    const int g0 = g_runN;
    float pen = x;
    int i = 0;
    while (i < n && pen < (float)g_w + 64) {
        const uint32_t cp = MuNext(s, n, &i);
        if (!MuInvisible(cp) || cp == '\t') PushG(&pen, MuGlyph(weight, cp), size);
    }
    EndText(g0, x, pen, base, size, c);
    return pen - x;
}
float MuIcon(float x, int base, int icon, float size, MuCol c) {
    static const uint16_t kCp[10] = {0, 0x26A0, 0x25C2, 0x25B8, 0x25B4, 0x25BE, 0, 0, 0, 0x2713};
    const int g0 = g_runN;
    MuGlyphRef g = {(uint16_t)icon, MU_FONT_ICONS, 0, MuIconAdv(icon)};
    float pen = x;
    if (icon >= 0 && icon < 10 && kCp[icon]) g = MuGlyph(MU_REG, kCp[icon]);
    PushG(&pen, g, size);
    EndText(g0, x, pen + size * 0.35f, base, size, c);
    return pen - x;
}

// ---- pixels. The canvas is opaque everywhere, so premultiplied = plain.
static __forceinline uint32_t Mix(uint32_t d, uint32_t s, uint32_t a) {  // a 0..256
    const uint32_t rb = d & 0xFF00FF, g = d & 0x00FF00, srb = s & 0xFF00FF, sg = s & 0x00FF00;
    return 0xFF000000u | ((((srb - rb) * a >> 8) + rb) & 0xFF00FF) | ((((sg - g) * a >> 8) + g) & 0x00FF00);
}
static void Span(uint32_t* d, int n, MuCol c) {
    const uint32_t a = c >> 24;
    int i = 0;
    if (a == 255) {
        const __m128i v = _mm_set1_epi32((int)c);
        for (; i + 4 <= n; i += 4) _mm_storeu_si128((__m128i*)(d + i), v);
        for (; i < n; ++i) d[i] = c;
    } else if (a) {
        const uint32_t k = a + (a >> 7);
        const __m128i z = _mm_setzero_si128(), inv = _mm_set1_epi16((short)(256 - k)), top = _mm_set1_epi32((int)0xFF000000);
        const __m128i add = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(_mm_set1_epi32((int)c), z), _mm_set1_epi16((short)k)), _mm_set1_epi16(128));
        for (; i + 4 <= n; i += 4) {
            const __m128i p = _mm_loadu_si128((const __m128i*)(d + i));
            const __m128i lo = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(p, z), inv), add), 8);
            const __m128i hi = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(p, z), inv), add), 8);
            _mm_storeu_si128((__m128i*)(d + i), _mm_or_si128(_mm_packus_epi16(lo, hi), top));
        }
        for (; i < n; ++i) {  // the same rounding as above: a pixel must not depend on where the repainted part starts
            const uint32_t e = d[i], rb = (e & 0xFF00FF) * (256 - k) + (c & 0xFF00FF) * k + 0x800080, gr = (e >> 8 & 255) * (256 - k) + (c >> 8 & 255) * k + 128;
            d[i] = 0xFF000000u | (rb >> 8 & 0xFF00FF) | (gr & 0xFF00);
        }
    }
}
static MuCol Lerp(MuCol a, MuCol b, float t) {
    MuCol r = 0;
    int s;
    for (s = 0; s < 32; s += 8) {
        const float x = (float)(a >> s & 255), y = (float)(b >> s & 255);
        r |= (MuCol)(int)(x + (y - x) * t + 0.5f) << s;
    }
    return r;
}
static uint32_t g_ramp[MAX_DIM];
static void DrawRound(const Cmd* c, MuR r) {
    const int vgrad = c->id == 1 && c->c0 != c->c1;
    const int hgrad = c->id != 1 && c->c0 != c->c1;
    const float rad = c->rad;
    const int ir = (int)ceilf(rad);
    int x, y;
    if (hgrad)
        for (x = r.x0; x < r.x1; ++x) g_ramp[x] = Lerp(c->c0, c->c1, ((float)(x - c->x) + 0.5f) / (float)c->w);
    for (y = r.y0; y < r.y1; ++y) {
        uint32_t* d = g_px + (size_t)y * (size_t)g_stride;
        const int ly = y - c->y;
        const MuCol rowc = vgrad ? Lerp(c->c0, c->c1, ((float)ly + 0.5f) / (float)c->h) : c->c0;
        int a = r.x0, b = r.x1;
        if (rad > 0 && (ly < ir || ly >= c->h - ir)) {
            const float dy = ly < ir ? rad - ((float)ly + 0.5f) : (float)ly + 0.5f - ((float)c->h - rad);
            const int il = c->x + ir, irr = c->x + c->w - ir;
            for (x = r.x0; x < r.x1; ++x) {
                float dx, cov;
                uint32_t col, k;
                if (x >= il && x < irr) { x = irr - 1; continue; }
                dx = x < il ? rad - ((float)(x - c->x) + 0.5f) : (float)(x - c->x) + 0.5f - ((float)c->w - rad);
                cov = rad + 0.5f - sqrtf((dx > 0 ? dx * dx : 0) + (dy > 0 ? dy * dy : 0));
                if (cov <= 0) continue;
                if (cov > 1) cov = 1;
                col = hgrad ? g_ramp[x] : rowc;
                k = (uint32_t)((float)(col >> 24) * cov * (256.0f / 255.0f) + 0.5f);
                d[x] = Mix(d[x], col, k);
            }
            if (a < il) a = il;
            if (b > irr) b = irr;
        }
        if (b <= a) continue;
        if (!hgrad) Span(d + a, b - a, rowc);
        else for (x = a; x < b; ++x) { const uint32_t k = g_ramp[x] >> 24; d[x] = Mix(d[x], g_ramp[x], k + (k >> 7)); }
    }
}
static float RoundBoxSdf(float px, float py, float cx, float cy, float hx, float hy, float rad) {
    const float qx = fabsf(px - cx) - hx, qy = fabsf(py - cy) - hy;
    const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    const float m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - rad;
}
static void DrawGlow(const Cmd* c, MuR r) {
    const float cx = (float)c->x + (float)c->w * 0.5f, cy = (float)c->y + (float)c->h * 0.5f;
    const float hx = (float)c->w * 0.5f - c->rad, hy = (float)c->h * 0.5f - c->rad;
    const float sp = c->p0, inv = 1.0f / sp, ca = (float)(c->c0 >> 24) * (256.0f / 255.0f);
    const int ir = (int)ceilf(c->rad) + 1;
    const int ix0 = c->x + ir, ix1 = c->x + c->w - ir;
    int x, y;
    for (y = r.y0; y < r.y1; ++y) {
        uint32_t* d = g_px + (size_t)y * (size_t)g_stride;
        const int in_y = y >= c->y + 1 && y < c->y + c->h - 1;
        const float py = (float)y + 0.5f;
        for (x = r.x0; x < r.x1; ++x) {
            float dist, t, fall;
            uint32_t k;
            if (in_y && x >= ix0 && x < ix1) { x = ix1 - 1; continue; }
            dist = RoundBoxSdf((float)x + 0.5f, py, cx, cy, hx, hy, c->rad);
            if (dist < -0.5f || dist >= sp) continue;
            t = dist < 0.0f ? 1.0f : 1.0f - dist * inv;
            fall = t * t * (0.65f + 0.35f * t);
            k = (uint32_t)(ca * fall + 0.5f);
            if (k) d[x] = Mix(d[x], c->c0, k);
        }
    }
}
static void DrawWave(const Cmd* c, MuR r) {
    const float cx = (float)c->x + (float)c->w * 0.5f, cy = (float)c->y + (float)c->h * 0.5f;
    const float hx = (float)c->w * 0.5f - c->rad, hy = (float)c->h * 0.5f - c->rad;
    const float R = fmaxf(16.0f, (float)c->h * 0.78f);
    const float sx = R * 1.94f, sy = R * 0.54f, hw = fmaxf(0.85f, (float)c->h * 0.014f);
    const float fx0 = (float)c->x + (float)c->w * c->p0;
    const float fade_w = fmaxf(12.0f, (float)c->w * 0.16f);
    const float ca = (float)(c->c0 >> 24) * (256.0f / 255.0f);
    static const float kRing[4] = {1.0f, 0.77f, 0.54f, 0.31f};
    int x, y;
    for (y = r.y0; y < r.y1; ++y) {
        uint32_t* d = g_px + (size_t)y * (size_t)g_stride;
        const float py = (float)y + 0.5f, ly = py - (float)c->y;
        const int rhi = (int)floorf((ly + R) / sy) + 1;
        const int rlo = (int)floorf((ly - R) / sy) - 1;
        for (x = r.x0; x < r.x1; ++x) {
            const float px = (float)x + 0.5f, lx = px - (float)c->x;
            const float bdist = RoundBoxSdf(px, py, cx, cy, hx, hy, c->rad);
            const float bcov = MuClampF(0.5f - bdist, 0.0f, 1.0f);
            float t, hf, lcov = 0.0f;
            int ry;
            if (bcov <= 0.0f) continue;
            t = MuClampF((px - fx0) / fade_w, 0.0f, 1.0f);
            hf = t * t * (3.0f - 2.0f * t);
            if (hf <= 0.0f) continue;
            for (ry = rhi; ry >= rlo; --ry) {
                const float wcy = (float)ry * sy + R * 0.22f;
                const float dy = ly - wcy;
                const float off = (ry & 1) ? sx * 0.5f : 0.0f;
                const int ci = (int)floorf((lx - off) / sx + 0.5f);
                const float dx = lx - ((float)ci * sx + off);
                const float dist = sqrtf(dx * dx + dy * dy);
                if (dist <= R + hw) {
                    float md = 1e9f;
                    int j;
                    for (j = 0; j < 4; ++j) {
                        const float dd = fabsf(dist - R * kRing[j]);
                        if (dd < md) md = dd;
                    }
                    lcov = MuClampF(1.0f - md / hw, 0.0f, 1.0f);
                    break;
                }
            }
            if (lcov > 0.0f) {
                const uint32_t k = (uint32_t)(ca * bcov * hf * lcov + 0.5f);
                if (k) d[x] = Mix(d[x], c->c0, k);
            }
        }
    }
}
static void DrawRing(const Cmd* c, MuR r) {
    const float cx = (float)c->x + 0.5f, cy = (float)c->y + 0.5f;
    const float rad = c->rad, ri = rad - c->p0;
    const float ra = (float)(c->c0 >> 24) * (256.0f / 255.0f);
    const float fa = (float)(c->c1 >> 24) * (256.0f / 255.0f);
    int x, y;
    for (y = r.y0; y < r.y1; ++y) {
        uint32_t* d = g_px + (size_t)y * (size_t)g_stride;
        const float dy = (float)y + 0.5f - cy;
        for (x = r.x0; x < r.x1; ++x) {
            const float dx = (float)x + 0.5f - cx;
            const float dist = sqrtf(dx * dx + dy * dy);
            const float co = MuClampF(rad + 0.5f - dist, 0.0f, 1.0f);
            if (co <= 0.0f) continue;
            if (fa > 0.0f) {
                const uint32_t kf = (uint32_t)(fa * co + 0.5f);
                if (kf) d[x] = Mix(d[x], c->c1, kf);
            }
            if (ra > 0.0f && c->p0 > 0.0f) {
                const float cr = c->p0 >= rad ? co : co * MuClampF(dist - ri + 0.5f, 0.0f, 1.0f);
                const uint32_t kr = (uint32_t)(ra * cr + 0.5f);
                if (kr) d[x] = Mix(d[x], c->c0, kr);
            }
        }
    }
}
static void DrawTextRun(const Cmd* c, MuR r) {
    const uint32_t ca = c->c0 >> 24;
    uint32_t lut[256];
    int i, x, y;
    // a little more weight for thin strokes: light text on dark paper looks thinner than the same text in a browser
    for (i = 0; i < 256; ++i) {
        const float v = (float)i / 255.0f;
        lut[i] = (uint32_t)((v + 0.22f * v * (1 - v)) * (float)ca * (256.0f / 255.0f) + 0.5f);
    }
    for (i = c->g0; i < c->g0 + c->gn; ++i) {
        const RunG* g = &g_run[i];
        MuBitmap m;
        MuR b;
        if (g->x > r.x1 + (int)c->rad || g->x < r.x0 - 4 * (int)c->rad - 8) continue;
        m = MuGlyphBitmap(g->font, g->gid, c->rad, g->sub);
        b.x0 = g->x + m.x; b.y0 = c->y + m.y; b.x1 = b.x0 + m.w; b.y1 = b.y0 + m.h;
        {
            const MuR q = MuIsect(b, r);
            for (y = q.y0; y < q.y1; ++y) {
                const uint8_t* s = m.px + (size_t)(y - b.y0) * (size_t)m.w - b.x0;
                uint32_t* d = g_px + (size_t)y * (size_t)g_stride;
                for (x = q.x0; x < q.x1; ++x)
                    if (s[x]) d[x] = Mix(d[x], c->c0, lut[s[x]]);
            }
        }
    }
}
static void DrawImage(const Cmd* c, MuR r) {
    int y;
    for (y = r.y0; y < r.y1; ++y)
        memcpy(g_px + (size_t)y * (size_t)g_stride + r.x0, c->px + (size_t)(y - c->y) * (size_t)c->w + (r.x0 - c->x), (size_t)(r.x1 - r.x0) * 4);
}

int g_muDirtyY0, g_muDirtyY1;
int MuEnd(void) {
    static MuR rects[RECTS];
    const int cw = (g_w + CELL_W - 1) / CELL_W, ch = (g_h + CELL_H - 1) / CELL_H;
    uint64_t* now = g_hash[g_cur ^ 1];
    const uint64_t* old = g_hash[g_cur];
    int i, x, y, n, painted = 0;
    g_muDirtyY0 = g_muDirtyY1 = 0;
    if (!g_px) return 0;
    memset(now, 0, sizeof(uint64_t) * (size_t)(cw * ch));
    for (i = 0; i < g_cmdN; ++i) {
        const Cmd* c = &g_cmd[i];
        uint64_t h = MuHash(11, &c->b, (int)sizeof c->b);
        h = MuMix(h, (uint64_t)(uint32_t)c->x << 32 | (uint32_t)c->y);
        h = MuMix(h, (uint64_t)(uint32_t)c->w << 32 | (uint32_t)c->h);
        h = MuMix(h, (uint64_t)c->c0 << 32 | c->c1);
        h = MuMix(h, c->id ^ (uint64_t)c->kind << 56);
        h = MuHash(h, &c->rad, 4);
        h = MuHash(h, &c->p0, 4);
        if (c->gn) h = MuHash(h, g_run + c->g0, c->gn * (int)sizeof(RunG));
        for (y = c->b.y0 / CELL_H; y <= (c->b.y1 - 1) / CELL_H; ++y)
            for (x = c->b.x0 / CELL_W; x <= (c->b.x1 - 1) / CELL_W; ++x) now[y * cw + x] = MuMix(now[y * cw + x], h);
    }
    for (i = 0; i < cw * ch; ++i) g_dirty[i] = (uint8_t)(g_all || now[i] != old[i]);
    g_cur ^= 1;
    g_all = 1;  // stays set if a fault interrupts the painting
    n = MuDirtyRects(g_dirty, cw, ch, rects, RECTS);
    for (i = 0; i < n; ++i) {
        const int y0 = rects[i].y0 * CELL_H, y1 = rects[i].y1 * CELL_H < g_h ? rects[i].y1 * CELL_H : g_h;
        if (!i || y0 < g_muDirtyY0) g_muDirtyY0 = y0;
        if (!i || y1 > g_muDirtyY1) g_muDirtyY1 = y1;
    }
    for (i = 0; i < n; ++i) {
        const MuR q = {rects[i].x0 * CELL_W, rects[i].y0 * CELL_H, rects[i].x1 * CELL_W, rects[i].y1 * CELL_H}, all = {0, 0, g_w, g_h};
        const MuR r = MuIsect(q, all);
        int k;
        for (k = 0; k < g_cmdN; ++k) {
            const MuR t = MuIsect(g_cmd[k].b, r);
            if (MuEmpty(t)) continue;
            if (g_cmd[k].kind == K_ROUND) DrawRound(&g_cmd[k], t);
            else if (g_cmd[k].kind == K_IMAGE) DrawImage(&g_cmd[k], t);
            else if (g_cmd[k].kind == K_GLOW) DrawGlow(&g_cmd[k], t);
            else if (g_cmd[k].kind == K_WAVE) DrawWave(&g_cmd[k], t);
            else if (g_cmd[k].kind == K_RING) DrawRing(&g_cmd[k], t);
            else DrawTextRun(&g_cmd[k], t);
        }
        painted += (r.x1 - r.x0) * (r.y1 - r.y0);
    }
    g_all = 0;
    return painted;
}
