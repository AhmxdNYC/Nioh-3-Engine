// mu_text.c - see mu_text.h. Everything runs on the painter's one thread.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "mu_text.h"
#pragma warning(push, 0)
#pragma warning(disable : 4100 4244 4456 4457 4505 4701)
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#pragma warning(pop)

#define FONTS 40
#define CPS 4096                   // remembered characters
#define GLYPHS 8192                // remembered pictures
#define ARENA (4 * 1024 * 1024)    // their pixels; full = start again
#define SCANS 6                    // whole-folder searches per session for a character no known font has

typedef struct { stbtt_fontinfo f; float em; } Face;
static Face g_face[FONTS];
static int g_faces;                // 0..2 built in, then fallbacks
static HMODULE g_mod;
int g_muNoSysFonts;

typedef struct { uint32_t key; MuGlyphRef g; } CpSlot;  // key = cp + 1 | weight << 24, 0 = free
static CpSlot g_cp[CPS];
static int g_cpN;
typedef struct { uint64_t key; uint32_t off; int16_t w, h, x, y; } GSlot;
static GSlot g_gl[GLYPHS];
static int g_glN;
static uint8_t* g_arena;
static uint32_t g_arenaN;

const void* MuResource(int id, int* size) {
    HRSRC r = FindResourceW(g_mod, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    HGLOBAL m = r ? LoadResource(g_mod, r) : NULL;
    *size = r ? (int)SizeofResource(g_mod, r) : 0;
    return m ? LockResource(m) : NULL;
}
static int AddFace(const uint8_t* data, int index) {
    Face* f = &g_face[g_faces];
    const int off = stbtt_GetFontOffsetForIndex(data, index);
    int ok = 0;
    if (g_faces >= FONTS || off < 0) return -1;
    __try { ok = stbtt_InitFont(&f->f, data, off); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) return -1;
    f->em = stbtt_ScaleForMappingEmToPixels(&f->f, 1.0f);
    if (!(f->em > 0 && f->em < 1)) return -1;
    return g_faces++;
}
int MuTextInit(const void* res_module) {
    int i, n;
    if (g_faces >= 3) return 1;
    g_mod = (HMODULE)res_module;
    g_faces = 0;
    for (i = 0; i < 3; ++i) {
        const uint8_t* p = (const uint8_t*)MuResource(101 + i, &n);
        if (!p || AddFace(p, 0) != i) return 0;
    }
    if (!g_arena) g_arena = (uint8_t*)malloc(ARENA);
    return g_arena != NULL;
}
void MuTextForget(void) {
    memset(g_gl, 0, sizeof g_gl);
    g_glN = 0;
    g_arenaN = 0;
}

// ---- system fonts, opened only when a character needs them (mapped, so they cost address space and the pages used)
static const uint8_t* MapFont(const wchar_t* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL), m;
    LARGE_INTEGER sz;
    const uint8_t* p = NULL;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 1024 && sz.QuadPart < 200ll * 1024 * 1024) {
        m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
        if (m) { p = (const uint8_t*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0); CloseHandle(m); }
    }
    CloseHandle(f);
    return p;
}
// {normal, bold}. Japanese first: Japanese names are the common case, and Chinese fonts draw some of its characters differently.
static const wchar_t* const kSys[][2] = {
    {L"segoeui.ttf", L"seguisb.ttf"},  {L"YuGothM.ttc", L"YuGothB.ttc"}, {L"meiryo.ttc", L"meiryob.ttc"}, {L"msgothic.ttc", 0},
    {L"msyh.ttc", L"msyhbd.ttc"},      {L"msyh.ttf", 0},                 {L"simsun.ttc", 0},              {L"msjh.ttc", L"msjhbd.ttc"},
    {L"malgun.ttf", L"malgunbd.ttf"},  {L"seguisym.ttf", 0},             {L"seguiemj.ttf", 0},            {L"arial.ttf", L"arialbd.ttf"},
    {L"tahoma.ttf", L"tahomabd.ttf"},  {L"leelawui.ttf", 0},             {L"Nirmala.ttc", 0},             {L"Nirmala.ttf", 0},
    {L"gadugi.ttf", 0},                {L"ebrima.ttf", 0},               {L"micross.ttf", 0},
};
enum { SYS = sizeof kSys / sizeof kSys[0] };
static int8_t g_sys[SYS][2];  // 0 = not tried, -1 = not there, else face index
// Proton and Wine: the Linux system's own fonts (Steam Deck, common distributions)
static const wchar_t* const kUnix[] = {
    L"Z:\\usr\\share\\fonts\\noto-cjk\\NotoSansCJK-Regular.ttc", L"Z:\\usr\\share\\fonts\\opentype\\noto\\NotoSansCJK-Regular.ttc",
    L"Z:\\usr\\share\\fonts\\google-noto-cjk\\NotoSansCJK-Regular.ttc", L"Z:\\usr\\share\\fonts\\noto\\NotoSans-Regular.ttf",
    L"Z:\\usr\\share\\fonts\\TTF\\DejaVuSans.ttf", L"Z:\\usr\\share\\fonts\\truetype\\dejavu\\DejaVuSans.ttf"};
enum { UNIX = sizeof kUnix / sizeof kUnix[0] };
static int8_t g_unix[UNIX];
static int g_scans;

static int OpenFace(const wchar_t* path) {
    const uint8_t* p = g_faces < FONTS ? MapFont(path) : NULL;
    int f;
    if (!p) return -1;
    f = AddFace(p, 0);
    if (f < 0) UnmapViewOfFile(p);
    return f;
}
static int FontDir(wchar_t* out, int cap) {
    const UINT n = GetWindowsDirectoryW(out, (UINT)cap);
    if (!n || (int)n > cap - 80) return 0;
    lstrcatW(out, L"\\Fonts\\");
    return lstrlenW(out);
}
static int Has(int f, uint32_t cp) {
    int g = 0;
    if (f < 0) return 0;
    __try { g = stbtt_FindGlyphIndex(&g_face[f].f, (int)cp); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g = 0; }
    return g > 0 && g < 65536 ? g : 0;
}
// Last resort: any font in the Windows font folder. That can be hundreds of files, so a paint looks for a short time only and the next
// one goes on where it stopped. SCAN_LATER = not known yet.
#define SCAN_LATER (-2)
int g_muScanMs = 60, g_muUnfinished;
static struct { HANDLE h; uint32_t cp; int tries, asked; } g_scan = {INVALID_HANDLE_VALUE, 0, 0, 0};
static ULONGLONG g_scanEnd;
void MuTextFrame(void) {
    g_scanEnd = 0;
    g_scan.asked = 0;
    g_muUnfinished = 0;
}
static int ScanFonts(uint32_t cp, int* gid) {
    wchar_t path[MAX_PATH + 80];
    WIN32_FIND_DATAW fd;
    const int base = FontDir(path, MAX_PATH);
    int found = -1, more = 1, looked = 0;
    if (!base || g_faces >= FONTS) return -1;
    if (g_scan.h != INVALID_HANDLE_VALUE && g_scan.cp != cp) {  // one character at a time
        if (g_scan.asked) return SCAN_LATER;
        FindClose(g_scan.h);  // the one before is not on the page any more
        g_scan.h = INVALID_HANDLE_VALUE;
    }
    if (g_scan.h == INVALID_HANDLE_VALUE && g_scans >= SCANS) return -1;
    if (g_scan.h != INVALID_HANDLE_VALUE) g_scan.asked = 1;
    if (!g_scanEnd) g_scanEnd = GetTickCount64() + (ULONGLONG)g_muScanMs;
    else if (GetTickCount64() >= g_scanEnd) return SCAN_LATER;
    if (g_scan.h == INVALID_HANDLE_VALUE) {
        lstrcpyW(path + base, L"*.*");
        g_scan.h = FindFirstFileW(path, &fd);
        if (g_scan.h == INVALID_HANDLE_VALUE) return -1;
        ++g_scans;
        g_scan.cp = cp;
        g_scan.tries = 0;  // the first entry is the folder itself
    }
    g_scan.asked = 1;
    while (found < 0 && g_scan.tries < 800 && (more = FindNextFileW(g_scan.h, &fd)) != 0) {
        const int n = lstrlenW(fd.cFileName);
        const wchar_t* e = n > 4 ? fd.cFileName + n - 4 : L"";
        const uint8_t* p;
        if (n > 78 || (lstrcmpiW(e, L".ttf") && lstrcmpiW(e, L".ttc") && lstrcmpiW(e, L".otf"))) continue;
        ++g_scan.tries;
        lstrcpyW(path + base, fd.cFileName);
        p = MapFont(path);
        if (p) {
            found = AddFace(p, 0);
            *gid = Has(found, cp);
            if (!*gid) {
                if (found >= 0) --g_faces;
                found = -1;
                UnmapViewOfFile(p);
            }
        }
        if (found < 0 && ++looked && GetTickCount64() >= g_scanEnd) return SCAN_LATER;
    }
    FindClose(g_scan.h);
    g_scan.h = INVALID_HANDLE_VALUE;
    return found;
}
static int SysFace(int i, int bold) {
    wchar_t path[MAX_PATH + 80];
    if (!g_sys[i][bold]) {
        const int base = FontDir(path, MAX_PATH);
        g_sys[i][bold] = -1;
        if (base && kSys[i][bold]) {
            lstrcpyW(path + base, kSys[i][bold]);
            g_sys[i][bold] = (int8_t)OpenFace(path);
        }
    }
    return g_sys[i][bold];
}
static int Fallback(int weight, uint32_t cp, int* gid) {
    int i;
    if (g_muNoSysFonts) return -1;
    for (i = 0; i < SYS; ++i) {
        if (weight != MU_REG && kSys[i][1] && (*gid = Has(SysFace(i, 1), cp)) != 0) return SysFace(i, 1);
        if ((*gid = Has(SysFace(i, 0), cp)) != 0) return SysFace(i, 0);
    }
    for (i = 0; i < UNIX; ++i) {
        if (!g_unix[i]) g_unix[i] = (int8_t)OpenFace(kUnix[i]);
        if ((*gid = Has(g_unix[i], cp)) != 0) return g_unix[i];
    }
    return ScanFonts(cp, gid);
}

// ---- shapes: filled polygons in units of the font size, y up from the baseline
typedef struct { int n; const float* p; } Poly;
static const float kPt[] = {
    /* box */ 0.10f, 0.0f, 0.10f, 0.70f, 0.55f, 0.70f, 0.55f, 0.0f, /* its hole */ 0.16f, 0.06f, 0.49f, 0.06f, 0.49f, 0.64f, 0.16f, 0.64f,
    /* warn (16) */ 0.02f, -0.08f, 0.50f, 0.80f, 0.98f, -0.08f, /* hole */ 0.14f, 0.0f, 0.86f, 0.0f, 0.50f, 0.65f,
    /* stem (28) */ 0.455f, 0.21f, 0.455f, 0.46f, 0.545f, 0.46f, 0.545f, 0.21f, /* dot */ 0.455f, 0.07f, 0.455f, 0.155f, 0.545f, 0.155f, 0.545f, 0.07f,
    /* left (44) */ 0.14f, 0.35f, 0.50f, 0.57f, 0.50f, 0.13f, /* right (50) */ 0.50f, 0.35f, 0.14f, 0.13f, 0.14f, 0.57f,
    /* up (56) */ 0.05f, 0.18f, 0.27f, 0.54f, 0.49f, 0.18f, /* down (62) */ 0.05f, 0.52f, 0.49f, 0.52f, 0.27f, 0.16f,
    /* < (68) */ 0.33f, 0.62f, 0.395f, 0.555f, 0.19f, 0.35f, 0.395f, 0.145f, 0.33f, 0.08f, 0.06f, 0.35f,
    /* > (80) */ 0.12f, 0.62f, 0.39f, 0.35f, 0.12f, 0.08f, 0.055f, 0.145f, 0.26f, 0.35f, 0.055f, 0.555f,
    /* v (92) */ 0.0f, 0.45f, 0.065f, 0.515f, 0.27f, 0.31f, 0.475f, 0.515f, 0.54f, 0.45f, 0.27f, 0.18f,
    /* check (104) */ 0.05f, 0.33f, 0.12f, 0.40f, 0.29f, 0.23f, 0.63f, 0.60f, 0.70f, 0.53f, 0.29f, 0.09f};
static const struct { int8_t polys; float adv; Poly p[4]; } kIcon[MU_IC_COUNT] = {
    {2, 0.65f, {{4, kPt}, {4, kPt + 8}}},
    {4, 1.0f, {{3, kPt + 16}, {3, kPt + 22}, {4, kPt + 28}, {4, kPt + 36}}},
    {1, 0.64f, {{3, kPt + 44}}}, {1, 0.64f, {{3, kPt + 50}}}, {1, 0.54f, {{3, kPt + 56}}}, {1, 0.54f, {{3, kPt + 62}}},
    {1, 0.45f, {{6, kPt + 68}}}, {1, 0.45f, {{6, kPt + 80}}}, {1, 0.54f, {{6, kPt + 92}}}, {1, 0.75f, {{6, kPt + 104}}}};

static int IconOf(uint32_t cp) {
    switch (cp) {
    case 0x26A0: return MU_IC_WARN;
    case 0x25C2: case 0x25C4: case 0x25C0: case 0x2190: return MU_IC_LEFT;
    case 0x25B8: case 0x25BA: case 0x25B6: case 0x2192: return MU_IC_RIGHT;
    case 0x25B4: case 0x25B2: case 0x2191: return MU_IC_UP;
    case 0x25BE: case 0x25BC: case 0x2193: return MU_IC_DOWN;
    case 0x2713: case 0x2714: return MU_IC_CHECK;
    default: return -1;
    }
}

MuGlyphRef MuGlyph(int weight, uint32_t cp) {
    const uint32_t key = (cp + 1) | (uint32_t)weight << 24;
    uint32_t i = (key * 2654435761u) >> 20;
    MuGlyphRef g = {0, (uint8_t)weight, 0, 0};
    int f = weight, gid = 0, adv = 0, lsb, ic;
    for (; g_cp[i % CPS].key; ++i)
        if (g_cp[i % CPS].key == key) return g_cp[i % CPS].g;
    if (g_cpN > CPS * 3 / 4) {
        memset(g_cp, 0, sizeof g_cp);
        g_cpN = 0;
        i = (key * 2654435761u) >> 20;
    }
    if (cp == 0xA0 || cp == '\t') cp = ' ';
    if (cp == 0x3000 || (cp >= 0x2000 && cp <= 0x200A)) {  // wide / thin spaces
        g = MuGlyph(weight, ' ');
        if (cp == 0x3000) g.adv = 1.0f;
    } else if (!MuInvisible(cp)) {
        ic = IconOf(cp);
        if (ic < 0 && cp != 0xFFFD) {
            gid = Has(weight, cp);
            if (!gid) f = Fallback(weight, cp, &gid);
            if (f == SCAN_LATER) {  // a box for now, and not remembered
                g_muUnfinished = 1;
                g.gid = MU_IC_BOX;
                g.font = MU_FONT_ICONS;
                g.adv = kIcon[MU_IC_BOX].adv;
                return g;
            }
        }
        if (gid && f >= 0) {
            __try { stbtt_GetGlyphHMetrics(&g_face[f].f, gid, &adv, &lsb); }
            __except (EXCEPTION_EXECUTE_HANDLER) { adv = 0; }
            g.gid = (uint16_t)gid;
            g.font = (uint8_t)f;
            g.adv = MuClampF((float)adv * g_face[f].em, 0.0f, 3.0f);
        } else {
            if (ic < 0) ic = MU_IC_BOX;
            g.gid = (uint16_t)ic;
            g.font = MU_FONT_ICONS;
            g.adv = kIcon[ic].adv;
        }
    }
    while (g_cp[i % CPS].key) ++i;
    g_cp[i % CPS].key = key;
    g_cp[i % CPS].g = g;
    ++g_cpN;
    return g;
}

static void RasterIcon(int ic, float size, float shift, stbtt__bitmap* bm, int x0, int y0) {
    stbtt_vertex v[32];
    int n = 0, i, k;
    for (i = 0; i < kIcon[ic].polys; ++i) {
        const Poly* p = &kIcon[ic].p[i];
        for (k = 0; k <= p->n; ++k) {
            const float* q = p->p + 2 * (k % p->n);
            memset(&v[n], 0, sizeof v[n]);
            v[n].type = (unsigned char)(k ? STBTT_vline : STBTT_vmove);
            v[n].x = (stbtt_vertex_type)lroundf(q[0] * 8192);
            v[n++].y = (stbtt_vertex_type)lroundf(q[1] * 8192);
        }
    }
    stbtt_Rasterize(bm, 0.35f, v, n, size / 8192, size / 8192, shift, 0, x0, y0, 1, NULL);
}

// The size of the picture comes from the outline itself: the box stored in the font is wrong for some glyphs (Selawik's
// ellipsis says one dot wide).
static void GlyphBox(const stbtt_vertex* v, int n, float em, float shift, int* x0, int* y0, int* x1, int* y1) {
    int i, a = 32767, b = 32767, c = -32768, d = -32768;
#define MU_ADD(x, y) { if ((x) < a) a = (x); if ((x) > c) c = (x); if ((y) < b) b = (y); if ((y) > d) d = (y); }
    for (i = 0; i < n; ++i) {
        MU_ADD(v[i].x, v[i].y);
        if (v[i].type == STBTT_vcurve || v[i].type == STBTT_vcubic) MU_ADD(v[i].cx, v[i].cy);
        if (v[i].type == STBTT_vcubic) MU_ADD(v[i].cx1, v[i].cy1);
    }
#undef MU_ADD
    if (n <= 0) return;
    *x0 = (int)floorf((float)a * em + shift);
    *x1 = (int)ceilf((float)c * em + shift);
    *y0 = (int)floorf((float)-d * em);
    *y1 = (int)ceilf((float)-b * em);
}

MuBitmap MuGlyphBitmap(int font, int gid, float size, int sub) {
    const int q = MuClampI((int)(size * 8 + 0.5f), 8, 8 * 600);
    const uint64_t key = (1ull << 63) | (uint64_t)q << 32 | (uint64_t)(sub & 3) << 24 | (uint64_t)(font & 255) << 16 | (uint64_t)(gid & 65535);
    uint32_t i = (uint32_t)(MuMix(7, key) >> 7);
    const float sz = (float)q / 8, shift = (float)(sub & 3) * 0.25f;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_vertex* verts = NULL;
    int nv = 0;
    float em = 0;
    MuBitmap r = {0};
    GSlot* s;
    for (;; ++i) {
        s = &g_gl[i % GLYPHS];
        if (!s->key) break;
        if (s->key == key) {
            r.px = g_arena + s->off; r.w = s->w; r.h = s->h; r.x = s->x; r.y = s->y;
            return r;
        }
    }
    if (font == MU_FONT_ICONS) {
        if (gid < 0 || gid >= MU_IC_COUNT) return r;
        x1 = (int)(sz * 1.05f) + 2;
        y0 = -(int)(sz * 0.85f) - 1;
        y1 = (int)(sz * 0.1f) + 2;
    } else {
        if (font < 0 || font >= g_faces) return r;
        em = g_face[font].em * sz;
        __try {
            nv = stbtt_GetGlyphShape(&g_face[font].f, gid, &verts);
            GlyphBox(verts, nv, em, shift, &x0, &y0, &x1, &y1);
        } __except (EXCEPTION_EXECUTE_HANDLER) { x0 = y0 = x1 = y1 = 0; }
    }
    r.w = x1 - x0; r.h = y1 - y0; r.x = x0; r.y = y0;
    if (r.w <= 0 || r.h <= 0 || r.w > 1500 || r.h > 1500 || abs(x0) > 3000 || abs(y0) > 3000) r.w = r.h = 0;
    if (g_glN > GLYPHS * 3 / 4 || g_arenaN + (uint32_t)(r.w * r.h) > ARENA) {
        MuTextForget();
        i = (uint32_t)(MuMix(7, key) >> 7);
        s = &g_gl[i % GLYPHS];
    }
    r.px = g_arena + g_arenaN;
    if (r.w) {
        uint8_t* d = g_arena + g_arenaN;
        memset(d, 0, (size_t)(r.w * r.h));
        __try {
            stbtt__bitmap bm;
            bm.w = bm.stride = r.w;
            bm.h = r.h;
            bm.pixels = d;
            if (font == MU_FONT_ICONS) RasterIcon(gid, sz, shift, &bm, x0, y0);
            else stbtt_Rasterize(&bm, 0.35f, verts, nv, em, em, shift, 0, x0, y0, 1, NULL);
        } __except (EXCEPTION_EXECUTE_HANDLER) { memset(d, 0, (size_t)(r.w * r.h)); }
    }
    free(verts);
    s->key = key;
    s->off = g_arenaN;
    s->w = (int16_t)r.w; s->h = (int16_t)r.h; s->x = (int16_t)r.x; s->y = (int16_t)r.y;
    g_arenaN += (uint32_t)(r.w * r.h);
    ++g_glN;
    return r;
}
