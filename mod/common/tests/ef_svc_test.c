// ef_svc_test.c - common/ef_svc.h: every entry comes from the overlay / menustate services, and an absent service leaves NULL.
// Offline: no Core is loaded, so no service is there. There is no other route (rule 13): the old EngineFix exports are not looked up.
#include <stdio.h>
#include <string.h>
#include "../ef_svc.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static int Gate(void) { return 1; }
static int Hide(void) { return 2; }
static int Open(void) { return 3; }
static int Close(const char* w) { (void)w; return 4; }
static int Mask(int m, int ms) { return m + ms; }
static int LSet(int id, int x, int y, int w, int h, int rw, int rh, const void* px, int st, float a) { (void)x; (void)y; (void)w; (void)h; (void)rw; (void)rh; (void)px; (void)st; (void)a; return id; }
static void LHide(int id) { (void)id; }
static int Live(void) { return 1; }
static int Fade(int on, int ms) { return on + ms; }
static int Alpha(void) { return 128; }
static int Note(const char* t) { return t ? 1 : 0; }
static int Panel(int i, int r[6]) { (void)r; return i; }
static int Tip(int on) { return on; }
static int Load(int on, const char* t, const char* s) { (void)t; (void)s; return on; }

int main(void) {
    const N3MenuStateApi ms = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION), 0, 0, Gate, Hide, Open, Close, Mask};
    const N3OverlayApi ov = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION), 0, 0, LSet, LHide, Live, Fade, Alpha, Note, Tip, Load, NULL, NULL};
    N3EfFns f;
    memset(&f, 0, sizeof f);
    N3EfFill(&f, &ov, &ms);  // both services: every entry from them
    CHECK(f.from_services);
    CHECK(f.game_menu_gate() == 1 && f.overlay_hide() == 2 && f.menu_open() == 3 && f.menu_close("x") == 4 && f.mask_buttons(16, 5) == 21);
    CHECK(f.layer_set(3, 0, 0, 1, 1, 1, 1, NULL, 4, 1.f) == 3 && f.layer_live() == 1 && f.fade(1, 200) == 201 && f.fade_alpha() == 128);
    CHECK(f.note("a") == 1 && f.entry_tip(1) == 1 && f.load_screen(1, NULL, NULL) == 1 && f.layer_hide == LHide);
    {   // panel_at came with version 7: an older table ends before it
        N3OverlayApi v7 = ov; v7.panel_at = Panel;
        N3EfFill(&f, &v7, &ms); CHECK(f.panel_at && f.panel_at(N3OV_PANEL_MENU, NULL) == N3OV_PANEL_MENU);
        v7.hdr.size = offsetof(N3OverlayApi, panel_at); N3EfFill(&f, &v7, &ms); CHECK(!f.panel_at && f.layer_live); }
    memset(&f, 0, sizeof f);
    N3EfFill(&f, NULL, &ms);  // menustate only: its entries; the overlay entries stay NULL
    CHECK(!f.from_services && f.menu_open == Open && f.mask_buttons == Mask && !f.layer_set && !f.fade && !f.note);
    memset(&f, 0, sizeof f);
    N3EfFill(&f, NULL, NULL);  // neither (no EngineFix): all NULL, the caller keeps its own fallback
    CHECK(!f.from_services && !f.game_menu_gate && !f.overlay_hide && !f.layer_live && !f.load_screen);
    CHECK(N3Ef() && !N3Ef()->from_services && !N3Ef()->menu_open);  // no Core, no EngineFix in this process
    printf(g_fail ? "ef_svc_test: %d FAILED\n" : "ef_svc_test: ok\n", g_fail);
    return g_fail != 0;
}
