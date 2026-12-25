// endbox_test.cpp - the end gate of a Boss Match (bossrush/one/rm_endbox.cpp) with a stubbed Trips tool: when its end-mission box is ours, and that the
// game's own box stays in every other case. The box itself: mod/tools/trips/tests/trips_gate_test.c. Built and run by build.bat.
#include <cstdio>
#include <cstring>
#include "../../common/tool_bind.h"
static const void* g_svc;
static const void* FakeToolGet(const char*, uint32_t, const char*) { return g_svc; }
#define N3ToolGet FakeToolGet
#include "../one/rm_endbox.cpp"
#undef N3ToolGet

static uint32_t g_mission;
static bool g_waves, g_menu = true; static int g_reach = -1;
static int g_opens, g_holds, g_drops, g_used, g_have = 1;
static N3GateReq g_req;
static int Hold(const N3GateReq* r) { g_req = *r; ++g_holds; return g_have; }
static void Drop(const char* o) { g_drops += !strcmp(o, "BossMatches"); }
static int Used(const char* o) { const int u = g_used && !strcmp(o, "BossMatches"); g_used = 0; return u; }
namespace addon {
void Log(const char*, ...) {}
namespace ui {
bool GatePageReady() { return g_menu; }
bool OpenGatePage() { ++g_opens; return g_menu; }
}
namespace rematch {
uint32_t NativeGateMission() { return g_mission; }
bool WavesGateNow() { return g_waves; }
int ReachOverRow() { return g_reach; }
int ActiveRow() { return 0; }
const std::vector<Row>& Rows() { static std::vector<Row> v(1); v[0].route = rcore::kE; v[0].storyMission = 0xCC96; return v; }
}
}
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Tick() { const int h = g_holds; addon::rematch::EndBoxTick(); return g_holds - h; }
int main() {
    g_mission = 0x1CBC;
    CHECK(!Tick() && !g_opens);  // no tool: the game's box, no crash
    static N3TripsApi t; memset(&t, 0, sizeof t);
    t.gate_hold = Hold; t.gate_drop = Drop; t.gate_used = Used;
    t.hdr.version = 12; t.hdr.size = (uint32_t)offsetof(N3TripsApi, gate_hold); g_svc = &t;
    CHECK(!Tick() && !g_drops);  // an older tool: never called
    t.hdr.version = N3_TRIPS_VERSION; t.hdr.size = sizeof t;
    // no fight of ours: the game's box
    g_mission = 0; CHECK(!Tick() && !g_drops && !g_opens);
    // our won fight: held every tick, for that mission only; our own menu opens
    g_mission = 0x1CBC; CHECK(Tick() == 1 && Tick() == 1 && g_req.size == sizeof g_req && g_req.mission == 0x1CBC && g_req.flags == (N3GATE_F_MISSION | N3GATE_F_OWN_MENU) && !g_opens);
    g_used = 1; Tick(); CHECK(g_opens == 1); Tick(); CHECK(g_opens == 1);
    // left it: let go at once, once
    g_mission = 0; CHECK(!Tick() && g_drops == 1 && !Tick() && g_drops == 1);
    // a Picture Scroll owns its end object too
    g_waves = true; CHECK(Tick() == 1 && g_req.mission == 0xCC96); g_waves = false; Tick(); CHECK(g_drops == 2);
    // no menu can draw our page: the player keeps the game's box
    g_mission = 0x1CBC; g_menu = false; CHECK(!Tick()); g_menu = true; CHECK(Tick() == 1); g_menu = false; CHECK(!Tick() && g_drops == 3);
    // a fight in place (rm_reach.cpp): the Return object, not the mission's box; without a menu to draw our page the tool opens the tab
    g_mission = 0; g_reach = 5; CHECK(Tick() == 1 && g_req.mission == 0 && !strcmp(g_req.page, "page.BossRush.Match") && g_req.flags == (N3GATE_F_OBJECT | N3GATE_F_PLACE | N3GATE_F_LAST_ARENA | N3GATE_F_CLOSE));
    g_menu = true; CHECK(Tick() == 1 && (g_req.flags & N3GATE_F_OWN_MENU)); { const int o = g_opens; g_used = 1; Tick(); CHECK(g_opens == o + 1); }
    g_mission = 0x1CBC; CHECK(Tick() == 1 && g_req.mission == 0x1CBC); g_mission = 0; g_reach = -1; CHECK(!Tick() && g_drops == 4);
    printf("endbox_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
