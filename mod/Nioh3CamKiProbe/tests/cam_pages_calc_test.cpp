// cam_pages_calc_test.cpp - offline checks of CamKi's Camera Customization page values (camki/cam_menu_calc.h) and the Camera
// effects off pieces (camki/cam_post_calc.h): steps, notes, texts, the site pattern and the field overrides. Built and run by build.bat.
#include <stdio.h>
#include <string.h>

#include "../../camki/cam_menu_calc.h"
#include "../../camki/cam_post_calc.h"

static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Menu() {
    using namespace cammenu;
    char note[160], v[48];
    Set s;
    CHECK(!Moved(s));
    {   // the shortcut: nothing saved = a wide view; then off / on with the same distance
        Set z; bool off = true;
        Zoom(z, off); CHECK(z.dist == camki_ini::kZoomFirst && !off);
        z.dist = 1005.f; Zoom(z, off); CHECK(z.dist == 1005.f && off);
        Zoom(z, off); CHECK(z.dist == 1005.f && !off);
        Zoom(z, off, true); CHECK(z.dist == 1005.f && !off);               // the press that turned the mod on: always on
        off = true; Zoom(z, off, true); CHECK(z.dist == 1005.f && !off);   // also with CamZoomOff=1 saved
        Set n; off = true; Zoom(n, off, true); CHECK(n.dist == 885.f && !off);
        CHECK(camki_ini::kZoomFirst == 585.f + 300.f);                     // the game's distance + 300
    }
    // offsets: 20 a step, clamp +-400, A = 0, a step across 0 lands on 0
    CHECK(Change(s, kRight, -1, note, sizeof note) && s.right == -20.f && strstr(note, "Zero releases"));
    s.right = 7.f; Change(s, kRight, -1, note, sizeof note); CHECK(s.right == 0.f);
    for (int i = 0; i < 30; ++i) Change(s, kRight, 1, note, sizeof note);
    CHECK(s.right == 400.f);
    Change(s, kRight, 0, note, sizeof note); CHECK(s.right == 0.f);
    // distance / lens relative to 585 / 47.5
    Change(s, kDistance, 1, note, sizeof note); CHECK(s.dist == 645.f && Value(s, kDistance) == 60.f);
    Change(s, kDistance, -1, note, sizeof note); CHECK(s.dist == 0.f);
    Change(s, kLens, -1, note, sizeof note); CHECK(s.fov == 42.5f);
    ValueText(s, kLens, true, v, sizeof v); CHECK(!strcmp(v, "< -5.0 >"));
    ValueText(s, kDistance, true, v, sizeof v); CHECK(!strcmp(v, "< 0 (default) >"));
    for (int i = 0; i < 20; ++i) Change(s, kLens, -1, note, sizeof note);
    CHECK(s.fov == camki_ini::kFovMin);
    // lock-on 10 a step, notes
    Change(s, kLockOn, -1, note, sizeof note); CHECK(s.lock == 90 && strstr(note, "90% of the way"));
    for (int i = 0; i < 12; ++i) Change(s, kLockOn, -1, note, sizeof note);
    CHECK(s.lock == 0 && strstr(note, "no longer move "));
    Change(s, kLockOn, 0, note, sizeof note); CHECK(s.lock == 100 && strstr(note, "game's own snap"));
    // lock-on strength: 10 a step both ways, 0 = the game, A returns to it
    ValueText(s, kPull, true, v, sizeof v); CHECK(!strcmp(v, "< 0 (default) >") && !On(s, kPull));
    Change(s, kPull, -1, note, sizeof note); CHECK(s.pull == -10 && s.lock == 100 && On(s, kPull) && Moved(s) && strstr(note, "90% of the game's speed"));
    ValueText(s, kPull, true, v, sizeof v); CHECK(!strcmp(v, "< -10 >"));
    for (int i = 0; i < 12; ++i) Change(s, kPull, -1, note, sizeof note);
    CHECK(s.pull == -100 && strstr(note, "no longer turns"));
    Change(s, kPull, 0, note, sizeof note); CHECK(s.pull == 0 && strstr(note, "game's own"));
    for (int i = 0; i < 12; ++i) Change(s, kPull, 1, note, sizeof note);
    CHECK(s.pull == 100 && strstr(note, "300%"));
    ValueText(s, kPull, true, v, sizeof v); CHECK(!strcmp(v, "< +100 >"));
    ValueText(s, kPull, false, v, sizeof v); CHECK(!strcmp(v, "starts in the world (Linux)"));
    s.pull = -4; Change(s, kPull, 1, note, sizeof note); CHECK(s.pull == 0);
    s.pull = 50;  // the reset below takes it back too
    // yaw / pitch 5 degrees, limits 180 / 80
    Change(s, kYaw, 1, note, sizeof note); CHECK(s.yaw == 5.f && strstr(note, "Rotate +5 degrees"));
    for (int i = 0; i < 40; ++i) Change(s, kPitch, -1, note, sizeof note);
    CHECK(s.pitch == -80.f);
    ValueText(s, kPitch, true, v, sizeof v); CHECK(!strcmp(v, "< -80 deg >"));
    // margin 5 a step, A = 15
    Change(s, kMargin, -1, note, sizeof note); CHECK(s.margin == 10.f && strstr(note, "keeps 10 units"));
    ValueText(s, kMargin, true, v, sizeof v); CHECK(!strcmp(v, "< 10 >"));
    Change(s, kMargin, 0, note, sizeof note); CHECK(s.margin == 15.f && strstr(note, "(default)"));
    // reset to defaults counts these (cam_pages.cpp CampDiffer)
    CHECK(Moved(s) == 4);
    s = Set{}; CHECK(!Moved(s) && s.pull == 0);
    // Linux wait: every row but margin says so
    ValueText(s, kRight, false, v, sizeof v); CHECK(!strcmp(v, "starts in the world (Linux)"));
    ValueText(s, kMargin, false, v, sizeof v); CHECK(!strcmp(v, "< 15 (default) >"));
    ValueText(s, kLockOn, true, v, sizeof v); CHECK(!strcmp(v, "< 100% >"));
    // labels in 2.0.27's order
    CHECK(!strcmp(Label(kRight), "Camera left / right") && !strcmp(Label(kPull), "Lock-on strength") && !strcmp(Label(kLockOn), "Camera in grabs / finishers") &&
          !strcmp(Label(kMargin), "Camera floor gap"));
    CHECK(!Change(s, kRowN, 1, note, sizeof note));
    // ini sanitize
    Set bad; bad.right = 9999.f; bad.lock = 250; bad.pull = -250; bad.margin = -3.f; bad.fov = 1.0e9f;
    bad = Sanitize(bad);
    CHECK(bad.right == 400.f && bad.lock == 100 && bad.pull == -100 && bad.margin == 0.f && bad.fov == camki_ini::kFovMax);
}

static void Post() {
    using namespace campost;
    {   // the site is found as shipped and with EngineFix's RCO1 cave (E8 rel32 + nop, on by default) over its last 6 bytes
        uint8_t b[80] = {};
        const uint8_t site[] = {0x4D,0x8B,0xC4,0x48,0x8B,0xCD,0xE8,1,2,3,4,0x48,0x8B,0x06,0x48,0x8B,0xCE,0x49,0x8B,0x17,0xFF,0x90,0xB8,0x04,0,0};
        memcpy(b + 20, site, sizeof site);
        CHECK(FindUnique(b, sizeof b) == 20);
        const uint8_t cave[] = {0xE8,9,8,7,6,0x90};
        memcpy(b + 40, cave, sizeof cave);
        CHECK(FindUnique(b, sizeof b) == 20);
    }
    // the pattern: unique match found, a second copy = ambiguous, a changed byte = none
    uint8_t buf[200];
    memset(buf, 0xCC, sizeof buf);
    const uint8_t site[] = {0x4D, 0x8B, 0xC4, 0x48, 0x8B, 0xCD, 0xE8, 0x12, 0x34, 0x56, 0x78, 0x48, 0x8B, 0x06, 0x48, 0x8B,
                            0xCE, 0x49, 0x8B, 0x17};
    static_assert(sizeof site == kPatLen, "pattern length");
    memcpy(buf + 40, site, sizeof site);
    CHECK(FindUnique(buf, sizeof buf) == 40);
    CHECK(FindUnique(buf, 40 + kPatLen - 1) == -1);
    memcpy(buf + 120, site, sizeof site);
    CHECK(FindUnique(buf, sizeof buf) == -2);
    buf[120 + 18] = 0x90;
    CHECK(FindUnique(buf, sizeof buf) == 40);
    // fields: level 2 zeroes all three, 1 gives bloom back, 0 gives the rest back; an engine refill becomes the new base
    uint8_t S[0x2000];
    memset(S, 0, sizeof S);
    auto seti = [&](uint32_t off, uint32_t v) { memcpy(S + off, &v, 4); };
    auto geti = [&](uint32_t off) { uint32_t v; memcpy(&v, S + off, 4); return v; };
    const float one = 1.0f;
    seti(0x188C, 1); seti(0x1700, 1); memcpy(S + 0x30, &one, 4);
    State st;
    Apply(S, st, 2);
    CHECK(geti(0x188C) == 0 && geti(0x1700) == 0 && geti(0x30) == 0);
    memcpy(S + 0x30, &one, 4);  // the engine refills bloom next frame
    Apply(S, st, 1);
    float b; memcpy(&b, S + 0x30, 4);
    CHECK(geti(0x188C) == 0 && b == 1.0f && st.bloom.refills == 0);
    Apply(S, st, 0);
    CHECK(geti(0x188C) == 1 && geti(0x1700) == 1);
    seti(0x188C, 1);
    Apply(S, st, 1); seti(0x188C, 1); Apply(S, st, 1);
    CHECK(st.mb.refills == 1 && geti(0x188C) == 0);
    Apply(nullptr, st, 2);  // no S: nothing
    CHECK(!strcmp(LevelName(0), "game") && !strcmp(LevelName(1), "blur + DOF off") && !strcmp(LevelName(2), "+ bloom off"));
}

int main() {
    Menu();
    Post();
    printf("cam_pages_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
