// menuui_render.c - paints sample views with the built Nioh3MenuUi.dll into PNG files, no game needed, and times them.
//   build\menuui_render.exe <Nioh3MenuUi.dll> [folder for the pictures]      no folder = only the timings
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdlib.h>
#include "../../../n3engine/src/core_api.h"
#include "samples.h"
#pragma warning(push, 0)
#pragma warning(disable : 4996 4244 4457 4456)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#pragma warning(pop)

static const N3MenuUiApi* g_ui;
static int Publish(const char* name, uint32_t ver, const void* t, uint32_t size, const char* owner) {
    (void)owner;
    if (strcmp(name, N3_MENUUI_SVC) || ver != N3_MENUUI_VERSION || size != sizeof(N3MenuUiApi)) return 0;
    g_ui = (const N3MenuUiApi*)t;
    return 1;
}
static double Now(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000 / (double)f.QuadPart;
}
static int Save(const char* dir, const char* name, const N3MenuPicture* p) {
    char path[600];
    unsigned char* rgb = (unsigned char*)malloc((size_t)p->w * p->h * 3);
    int x, y, ok;
    for (y = 0; y < p->h; ++y)
        for (x = 0; x < p->w; ++x) {
            const unsigned char* s = (const unsigned char*)p->bgra + (size_t)y * p->stride + 4 * x;
            unsigned char* d = rgb + 3 * ((size_t)y * p->w + x);
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0];
        }
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    ok = stbi_write_png(path, p->w, p->h, 3, rgb, p->w * 3);
    free(rgb);
    printf("%s %s\n", ok ? "wrote" : "FAILED", path);
    return ok;
}
static int Shot(const char* dir, const char* name, const N3MenuView* v) {
    N3MenuPicture p = {sizeof p};
    const double t = Now();
    if (!g_ui->paint(v, &p)) { printf("FAILED to paint %s\n", name); return 0; }
    printf("%-14s %4dx%-4d %6.2f ms, %d hit boxes, %d whole rows, scroll %.2f\n", name, p.w, p.h, Now() - t, p.hit_count, p.rows_visible, p.scroll);
    return dir ? Save(dir, name, &p) : 1;
}
static int Cmp(const void* a, const void* b) { return *(const double*)a < *(const double*)b ? -1 : *(const double*)a > *(const double*)b; }
static void Bench(const char* what, int w, int h, int kind) {
    static double t[400];
    N3MenuRow rows[COUNT(kCam)];
    N3MenuView a = CamView(w, h, 1), b = ModsView(w, h, 1);
    N3MenuPicture p = {sizeof p};
    char val[16];
    int i;
    memcpy(rows, kCam, sizeof kCam);
    a.rows = rows;
    g_ui->paint(&b, &p);
    g_ui->paint(&a, &p);
    for (i = 0; i < 400; ++i) {
        N3MenuView v = a;
        double t0;
        if (kind == 1) { rows[i % 6].flags &= ~1u; rows[(i + 1) % 6].flags |= 1u; v.help_title = rows[(i + 1) % 6].label; }
        if (kind == 2) { snprintf(val, sizeof val, "+%d", i % 200); rows[0].value = val; rows[0].frac = 0.5f + (float)(i % 200) / 400; }
        if (kind == 3) {  // every pixel: a one pixel wider panel each time
            v.w -= i & 1;
        }
        if (kind == 4 && (i & 1)) v = b;
        t0 = Now();
        g_ui->paint(&v, &p);
        t[i] = Now() - t0;
    }
    qsort(t, 400, sizeof t[0], Cmp);
    printf("%-34s %dp  median %.3f ms  worst of 95%% %.3f ms\n", what, h, t[200], t[380]);
}

int main(int argc, char** argv) {
    static Nioh3CoreApi core;
    const char* dir = argc > 2 ? argv[2] : NULL;
    HMODULE m = argc > 1 ? LoadLibraryA(argv[1]) : NULL;
    int (*init)(const Nioh3CoreApi*) = m ? (int (*)(const Nioh3CoreApi*))(void*)GetProcAddress(m, "Nioh3Mod_Init") : NULL;
    N3MenuView v;
    int ok = 1;
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.svc_publish = Publish;
    if (!init || !init(&core) || !g_ui) { printf("usage: menuui_render <Nioh3MenuUi.dll> [folder]  (DLL not loaded)\n"); return 1; }
    {   // pointers that lead nowhere: no picture, no crash, and the next good view is painted
        N3MenuPicture p = {sizeof p};
        int bad;
        v = ModsView(1920, 1080, 1);
        v.rows = (const N3MenuRow*)(size_t)16; bad = g_ui->paint(&v, &p);
        v = ModsView(1920, 1080, 1); v.row_count = 0x7FFFFFFF; bad |= g_ui->paint(&v, &p) > 1;
        v = ModsView(1920, 1080, 1);
        if (bad || !g_ui->paint(&v, &p)) { printf("FAILED: bad pointers\n"); ok = 0; }
    }
    v = ModsView(2000, 1125, 1); ok &= Shot(dir, "mods-mock", &v);     // the size of the approved mock
    v = TopbarMockView(1920, 1080, 1); ok &= Shot(dir, "topbar-mock", &v);
    v = TopbarMockView(1280, 720, 1); ok &= Shot(dir, "topbar-720", &v);
    v = CamView(2000, 1125, 1); ok &= Shot(dir, "camera-mock", &v);
    v = ModsView(1920, 1080, 1); ok &= Shot(dir, "mods-1080", &v);
    v = CamView(1920, 1080, 1); ok &= Shot(dir, "camera-1080", &v);
    v = LongView(1920, 1080, 1); ok &= Shot(dir, "long-1080", &v);
    v.scroll = 99; ok &= Shot(dir, "long-end-1080", &v);
    v = LongView(1920, 1080, 1.5f); ok &= Shot(dir, "long-text150", &v);
    v = CamView(1920, 1080, 1); v.dialog = &kDialog; ok &= Shot(dir, "dialog-1080", &v);
    v.dialog = &kDialogKeys; ok &= Shot(dir, "dialog-keys-1080", &v);
    v = CamView(1280, 720, 1); ok &= Shot(dir, "camera-720", &v);
    v = LongView(1280, 720, 1.4f); v.scroll = 8; ok &= Shot(dir, "long-720-text140", &v);
    v = ModsView(1280, 800, 1.2f); ok &= Shot(dir, "mods-deck", &v);
    v = ModsView(3840, 2160, 1); v.mouse_x = 3000; v.mouse_y = 900; ok &= Shot(dir, "mods-4k", &v);
    v = CamView(3440, 1440, 1); v.row_count = 0; v.help_title = v.help_text = NULL; ok &= Shot(dir, "empty-ultrawide", &v);
    Bench("nothing changed", 1920, 1080, 0);
    Bench("selection moves", 1920, 1080, 1);
    Bench("slider dragged", 1920, 1080, 2);
    Bench("other page", 1920, 1080, 4);
    Bench("everything, new size", 1920, 1080, 3);
    Bench("selection moves", 3840, 2160, 1);
    Bench("everything, new size", 3840, 2160, 3);
    return !ok;
}
