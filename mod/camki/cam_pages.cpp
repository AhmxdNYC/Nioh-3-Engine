// cam_pages.cpp - the Camera Customization page as CamKi's own Page Provider ("page.CamKi", shared/abi/pages_abi.h + page_kit.h).
// The mod menu only hosts it, in the tab slot its own Camera page had (QoL & Visuals > Camera; page_route_calc.h kSlotCamKi). The 10
// rows of 2.0.27 in their order, and lock-on strength (LockOnPull) before lock-on: right, up, distance, lens, lock-on, rotate, tilt, floor gap, camera effects off; then the menu's "Reset this mod". The
// settings are CamKi's ini (Nioh3CamKiProbe.ini beside this DLL), read here and written here; the worker applies them within 2 s.
// Values / steps / texts: cam_menu_calc.h (pure, tested). Camera effects off: cam_post.cpp.
#include "rt.h"

#include <stdio.h>
#include <wchar.h>

#include "../n3engine/src/core_api.h"
#include "../shared/camki_ini.h"
#include "../shared/page_kit.h"
#include "cam_menu_calc.h"
#include "cam_pages.h"
#include "cam_post.h"
#include "cam_post_calc.h"

enum { CAMP_PAGE = 1, CAMP_ID_POSTFX = cammenu::kRowN };  // row ids: cammenu::Row, then Camera effects off
#define CAMP_WHITE 0x00DEE9EFu  // mod menu colors without alpha (menu/items.h)
#define CAMP_GRAY 0x0098A3AAu
#define CAMP_DIM 0x007A848Au
#define CAMP_YELLOW 0x0067B5E5u
#define CAMP_CYAN 0x00B8C4CEu

static N3Pk g_campKit;
static int (*g_campActive)(void);

static float IniF(const wchar_t* p, const char* key, const wchar_t* def) {
    wchar_t k[48], v[64];
    swprintf_s(k, L"%hs", key);
    GetPrivateProfileStringW(L"" CAMKI_INI_SECTION, k, def, v, 64, p);
    return (float)_wtof(v);
}
static int CampPath(wchar_t (&p)[MAX_PATH]) { return BesideAsi(L"" CAMKI_INI_FILE, p); }

static cammenu::Set CampRead(void) {
    cammenu::Set s;
    wchar_t p[MAX_PATH];
    if (!CampPath(p)) return s;
    s.right = IniF(p, CAMKI_KEY_RIGHT, L"0");
    s.up = IniF(p, CAMKI_KEY_UP, L"0");
    s.lock = (int)GetPrivateProfileIntW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_LOCK, 100, p);
    s.pull = (int)GetPrivateProfileIntW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_PULL, 0, p);
    s.yaw = IniF(p, CAMKI_KEY_YAW, L"0");
    s.pitch = IniF(p, CAMKI_KEY_PITCH, L"0");
    s.margin = IniF(p, CAMKI_KEY_MARGIN, L"15");
    s.dist = IniF(p, CAMKI_KEY_DIST, L"0");
    s.fov = IniF(p, CAMKI_KEY_FOV, L"0");
    return cammenu::Sanitize(s);
}
// A key at its default is removed (the game camera); both lock-on values are always written.
static void CampWrite(const cammenu::Set& s) {
    wchar_t p[MAX_PATH], v[32], k[48];
    if (!CampPath(p)) return;
    auto put = [&](const char* key, bool on, float val, const wchar_t* fmt) {
        swprintf_s(k, L"%hs", key);
        swprintf_s(v, fmt, val);
        WritePrivateProfileStringW(L"" CAMKI_INI_SECTION, k, on ? v : nullptr, p);
    };
    put(CAMKI_KEY_DIST, s.dist > 0.f, s.dist, L"%.0f");
    put(CAMKI_KEY_FOV, s.fov > 0.f, s.fov, L"%.1f");
    put(CAMKI_KEY_RIGHT, s.right != 0.f, s.right, L"%.0f");
    put(CAMKI_KEY_UP, s.up != 0.f, s.up, L"%.0f");
    put(CAMKI_KEY_YAW, s.yaw != 0.f, s.yaw, L"%.0f");
    put(CAMKI_KEY_PITCH, s.pitch != 0.f, s.pitch, L"%.0f");
    put(CAMKI_KEY_MARGIN, s.margin != camki_ini::kMarginDefault, s.margin, L"%.0f");
    swprintf_s(v, L"%d", s.lock);
    WritePrivateProfileStringW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_LOCK, v, p);
    swprintf_s(v, L"%d", s.pull);
    WritePrivateProfileStringW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_PULL, v, p);
}

static bool CampZoomOff(void) {
    wchar_t p[MAX_PATH];
    return CampPath(p) && IniF(p, CAMKI_KEY_ZOOM_OFF, L"0") != 0.f;
}
static bool CampZoomSet(bool off) {
    wchar_t p[MAX_PATH];
    return CampPath(p) && WritePrivateProfileStringW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_ZOOM_OFF, off ? L"1" : nullptr, p) != 0;
}
bool CamZoomToggle(bool woke) {
    cammenu::Set s = CampRead();
    const bool had = s.dist >= camki_ini::kDistMin;
    bool off = CampZoomOff();
    cammenu::Zoom(s, off, woke);
    if (!had) CampWrite(s);
    return CampZoomSet(off);
}

static bool CampLive(void) { return !g_campActive || g_campActive() != 0; }

static void CampRows(N3Pk* k, int page, N3PkSink* out) {
    (void)page;
    const cammenu::Set s = CampRead();
    const bool live = CampLive();
    char val[48];
    n3pk_title(out, "Camera Customization");
    const auto row = [&](int r) {
        cammenu::ValueText(s, r, live, val, sizeof val);
        if (r == cammenu::kDistance && live && cammenu::On(s, r) && CampZoomOff()) strcat_s(val, " (off by shortcut)");
        const bool dim = !live && r != cammenu::kMargin;
        n3pk_row_vc(out, r, dim ? CAMP_DIM : CAMP_GRAY, cammenu::Label(r), val,
                    dim ? CAMP_DIM : cammenu::On(s, r) ? CAMP_YELLOW : CAMP_GRAY);
    };
    for (int r = 0; r < cammenu::kRowN; ++r) row(r);
    const int pl = CamPostLevel(), st = CamPostState();
    if (st < 0) snprintf(val, sizeof val, "not on this game version");
    else snprintf(val, sizeof val, "%s", campost::LevelName(pl));  // as EngineFix's level rows showed it
    n3pk_row_vc(out, CAMP_ID_POSTFX, st < 0 ? CAMP_DIM : CAMP_GRAY, "Camera effects off", val,
                st < 0 ? CAMP_DIM : pl ? CAMP_CYAN : CAMP_GRAY);
    n3pk_reset_row(out, k, 0);
}

static void CampAct(N3Pk* k, int page, int id, uint32_t a) {
    (void)page;
    const int dir = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    if (id == CAMP_ID_POSTFX) {
        if (CamPostState() < 0) {
            n3pk_toast(k, CAMP_YELLOW, "Camera effects off is not available on this game version (see Nioh3CamKiProbe.log).");
            return;
        }
        const int l = CamPostLevel();
        // as EngineFix's level rows: Left / Right step (clamped), A cycles and wraps to the game's value
        const int want = dir == 0 ? (l + 1) % campost::kLevels : (l + dir < 0 ? 0 : l + dir >= campost::kLevels ? campost::kLevels - 1 : l + dir);
        CamPostSetLevel(want);
        n3pk_toast(k, CAMP_WHITE, "Camera effects: %s. Saved. Applies within 2 s.", want == 0 ? "the game's own" : campost::LevelName(want));
        return;
    }
    if (id < 0 || id >= cammenu::kRowN) return;
    if (!CampLive() && id != cammenu::kMargin) {
        n3pk_toast(k, CAMP_YELLOW, "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
        return;
    }
    cammenu::Set s = CampRead();
    char note[160] = "";
    if (!cammenu::Change(s, id, dir, note, sizeof note)) return;
    CampWrite(s);
    if (id == cammenu::kDistance && CampZoomOff()) CampZoomSet(false);  // a distance chosen here is meant to be seen
    Log("CAM page: row %d dir %d -> %s", id, dir, note);
    if (note[0]) n3pk_toast(k, CAMP_WHITE, "%s", note);
}

static const char* CampHelp(N3Pk* k, int page, int id) {
    (void)k; (void)page;
    if (id == CAMP_ID_POSTFX)
        return "1 = motion blur + depth of field off, 2 = also bloom off (the game's own OFF values).";
    return cammenu::Help(id);
}

// Reset to defaults (shared/abi/reset_abi.h): the game's own camera and effects.
static int32_t CampDiffer(int32_t page) { return page ? -1 : cammenu::Moved(CampRead()) + (CamPostLevel() != 0); }
static int32_t CampReset(int32_t) {
    CampWrite(cammenu::Set{});
    CampZoomSet(false);
    if (CamPostLevel()) CamPostSetLevel(0);
    return cammenu::Moved(CampRead()) != 0;
}
static const N3ResetOwner kCampReset = {sizeof kCampReset, N3RESET_F_HARMLESS, "CamKi", "Camera Customization", nullptr, CampDiffer, CampReset, nullptr};

static const N3PkDef kCampDef = {CampRows, CampAct, CampHelp, CAMP_PAGE};
N3PK_PROVIDER(CamPages, g_campKit, "CamKi", "Camera Customization")

int CamPagesPublish(const Nioh3CoreApi* api, int (*active)(void)) {
    g_campActive = active;
    n3pk_init(&g_campKit, &kCampDef);
    if (!N3ResetStart(&g_campKit.reset, api, &kCampReset)) Log("CAM page: " N3_RESET_NONE);
    if (!api || !NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    return api->svc_publish("page.CamKi", N3PAGES_VERSION, &CamPages_provider, (uint32_t)sizeof CamPages_provider, "CamKi");
}
