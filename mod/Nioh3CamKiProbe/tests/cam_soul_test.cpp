// cam_soul_test.cpp - the camera's soul-core follow (camki/cam_soul.h) with Soul Cores missing, loading later, and present.
#include <cstdio>
#include <cstring>

#include "../../camki/cam_soul.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static const N3SoulCoresSvc* g_sc;
static volatile long g_sw = 1;  // Core's switch for this combo
static const volatile long* Flag(const char* a, const char* b) { return !strcmp(a, "CamKi") && !strcmp(b, "SoulCores") ? &g_sw : nullptr; }
static const N3CombosApi g_combos = {N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION), nullptr, nullptr, Flag, nullptr, nullptr, nullptr};
static const void* Get(const char* name, uint32_t min, uint32_t* size) {
    if (!strcmp(name, "combos")) { if (size) *size = g_combos.hdr.size; return &g_combos; }
    if (!g_sc || strcmp(name, "soulcores") || g_sc->hdr.version < min) return nullptr;
    if (size) *size = g_sc->hdr.size;
    return g_sc;
}
static uint64_t Session() { return 5; }
static float Target() { return 200.f; }
static float Scale() { return 1.5f; }

int main() {
    static const N3SoulCoresSvc sc = {N3_SVC_HDR(N3SoulCoresSvc, N3_SOULCORES_SVC_VERSION), nullptr, Session, Target, Scale};
    Nioh3CoreApi core{};
    core.version = 4; core.size = sizeof core; core.svc_get = Get;
    SoulFollow f;
    auto off = [&] { return f.Session() == 0 && f.Target() == 0.f && f.Scale() == 1.f; };  // the game's own camera
    CHECK(off());
    f.Bind(nullptr, 1000); CHECK(off());   // no Core
    f.Bind(&core, 2000); CHECK(off());     // Soul Cores off or not installed
    g_sc = &sc;
    f.Bind(&core, 2500); CHECK(off());     // asked at most once a second
    f.Bind(&core, 3000); CHECK(f.Session() == 5 && f.Target() == 200.f && f.Scale() == 1.5f);
    g_sc = nullptr;
    f.Bind(&core, 9000); CHECK(f.Session() == 5);  // a table stays valid for the session
    g_sw = 0; f.Bind(&core, 9001); CHECK(off());  // the player switches the combo off in the middle of a form
    g_sw = 1; f.Bind(&core, 9002); CHECK(f.Session() == 5);
    printf(g_fail ? "cam_soul_test: %d FAILED\n" : "cam_soul_test: ok\n", g_fail);
    return g_fail != 0;
}
