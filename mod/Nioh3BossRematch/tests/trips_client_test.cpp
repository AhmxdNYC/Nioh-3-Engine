// trips_client_test.cpp - Boss Matches' side of the Trips tool (boss_rematch/trips_client.h) with the tool missing, older and present:
// the arena list and the fast load settings (version 5), the trip start (version 3), and what goes into the catalogue. Built and run by build.bat.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../common/tool_bind.h"
#include "../../common/boss_catalog.h"
static const void* g_svc;
static const void* FakeToolGet(const char*, uint32_t, const char* dll) { return dll ? nullptr : g_svc; }  // the service only, never the tool's DLL
#define N3ToolGet FakeToolGet
#include "../../boss_rematch/trips_client.h"
#undef N3ToolGet
static int g_n, g_bad, g_began; static uint32_t g_beganFlags;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int g_have = 2;
static int Points(N3TripArenaPoint* out, int cap) {
    static const N3TripArenaPoint p[] = {{0x2EE9, {1.f, 2.f, 3.f, 4.f}, "start"}, {0x34, {9.f, 9.f, 9.f, 9.f}, "arena"}};
    for (int i = 0; i < 2 && i < cap; ++i) out[i] = p[i];
    return g_have;
}
static int g_keep = 1, g_keepSets;
static int SetSetting(int id, int v) { if (id != N3TRIPS_SET_KEEP_GEAR) return 0; ++g_keepSets; g_keep = v; return 1; }
static int Setting(int id) { return id == N3TRIPS_SET_LOADSCREEN_END_MS ? 111 : id == N3TRIPS_SET_COVER_RELEASE_MS ? 222 : id == N3TRIPS_SET_KEEP_GEAR ? g_keep : -1; }
static void Began(const N3TripReq* r) { g_began += r->boss_mission == 0x34; g_beganFlags = r->flags; }
static const char* g_gear; static int g_gearAsked;
static const char* Gear(uint32_t m, int w) { ++g_gearAsked; return m == 0x34 && w == 0xDF ? g_gear : nullptr; }
static std::string g_cover;
static int Cover(const char* n, int on) { g_cover = std::string(n ? n : "-") + (on ? "+" : "off"); return 1; }
int main() {
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover.empty());  // no tool: the game's own loading screen
    // no tool: the game's own values, no extra arenas, no crash
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == -1 && BrTripsArenaPoints().empty());
    CHECK(BrTripsKeepGear() == -1 && !BrTripsKeepGearSet(0));  // no row on the settings page
    // ... and no gear-stripping arena; every other one starts
    CHECK(GearGate(0x34, 0xDF) && strstr(GearGate(0x34, 0xDF), "missing or too old") && GearGate(0x34, -1) && !GearGate(0x34, 0xB1) && !BrTripsKeepsGear());
    BrTripsTripBegan(0x34, false); CHECK(BrTripsCaps() == 0 && BrTripsReturnInfo() == -1);
    // an older tool: its table ends before the new fields, which are never called
    static N3TripsApi t; memset(&t, 0, sizeof t);
    t.hdr.version = 4; t.hdr.size = (uint32_t)offsetof(N3TripsApi, arena_points);
    t.scroll_cover = Cover; t.trip_began = Began; t.arena_points = Points; t.setting = Setting; t.gear_refusal = Gear; t.set_setting = SetSetting;
    g_svc = &t;
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == -1 && BrTripsArenaPoints().empty());
    BrTripsTripBegan(0x34, false); CHECK(g_began == 1 && g_beganFlags == 0);
    BrTripsTripBegan(0x34, true); CHECK(g_began == 2 && g_beganFlags == N3TRIP_F_SHRINE);
    t.hdr.version = 7; t.hdr.size = (uint32_t)offsetof(N3TripsApi, gear_refusal);  // the last one that left the protection to Boss Rematch
    CHECK(GearGate(0x34, 0xDF) && strstr(GearGate(0x34, 0xDF), "too old") && !GearGate(0x34, 0xB1) && !BrTripsKeepsGear() && g_gearAsked == 0);
    t.hdr.version = 2; t.hdr.size = (uint32_t)offsetof(N3TripsApi, trip_began);  // older still: it cannot run the trip state
    BrTripsTripBegan(0x34, false); CHECK(g_began == 2);
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover.empty());
    t.hdr.version = 8; t.hdr.size = (uint32_t)offsetof(N3TripsApi, set_setting); CHECK(BrTripsKeepGear() == -1 && !BrTripsKeepGearSet(0) && !g_keepSets);
    // this version
    t.hdr.version = N3_TRIPS_VERSION; t.hdr.size = sizeof t;
    CHECK(BrTripsKeepsGear() && !GearGate(0x34, 0xDF)); g_gear = "guards failed"; CHECK(GearGate(0x34, 0xDF) == g_gear && !GearGate(0x34, 0xB1)); g_gear = nullptr;  // the tool's own answer
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == 111 && BrTripsSetting(N3TRIPS_SET_COVER_RELEASE_MS) == 222);
    CHECK(BrTripsKeepGear() == 1 && BrTripsKeepGearSet(0) && BrTripsKeepGear() == 0 && g_keepSets == 1);
    std::vector<N3TripArenaPoint> v = BrTripsArenaPoints();
    CHECK(v.size() == 2 && v[0].mission == 0x2EE9 && v[0].pos[3] == 4.f);
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover == "Scroll+"); BrTripsScrollCover(nullptr, 0); CHECK(g_cover == "-off");
    g_have = 0; CHECK(BrTripsArenaPoints().empty()); g_have = 2;  // the tool's file is missing
    // the catalogue: only a row with a start point and no arena point takes one; the first point of a mission wins
    std::vector<n3cat::Row> rows(3);
    rows[0].missionId = 0x2EE9; rows[0].fightStart = 1;
    rows[1].missionId = 0x34; rows[1].fightStart = 1; rows[1].arenaOk = true; rows[1].arena[0] = 5.f;
    rows[2].missionId = 0x2EE9;
    int n = 0;
    for (const auto& p : v) n += n3cat::ApplyTrainingArena(p.mission, p.pos, p.kind, rows);
    CHECK(n == 1 && rows[0].arenaOk && rows[0].arena[2] == 3.f && !strcmp(rows[0].arenaConf, "training") && rows[1].arena[0] == 5.f && !rows[2].arenaOk);
    const float other[4] = {7.f, 7.f, 7.f, 7.f};
    CHECK(n3cat::ApplyTrainingArena(0x2EE9, other, "arena", rows) == 0 && rows[0].arena[0] == 1.f && n3cat::ApplyTrainingArena(0, other, "arena", rows) == 0);
    printf("trips_client_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
