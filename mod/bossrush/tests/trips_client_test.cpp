// trips_client_test.cpp - Boss Matches' side of the Trips tool (bossrush/one/trips_client.h) with the tool missing, older and present:
// the arena list and the fast load settings (version 5), the trip start (version 3), and what goes into the catalogue. Built and run by build.bat.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../common/tool_bind.h"
#include "../../common/arena_points.h"
static const void* g_svc;
static const void* FakeToolGet(const char*, uint32_t, const char* dll) { return dll ? nullptr : g_svc; }  // the service only, never the tool's DLL
#define N3ToolGet FakeToolGet
#include "../one/trips_client.h"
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
static int g_sMap, g_sArena; static std::string g_sLast;
static int SPrep(N3ScrollKey* k, char* why, int n) { if (k->size != sizeof *k || k->record == 99) { snprintf(why, (size_t)n, "no seed"); return 0; } k->start = 7; return 1; }
static int SReq(const N3ScrollKey* k) { return k->start == 7 ? 0 : 1; }
static int SRestore(const char* why) { g_sLast = why; const int ok = g_sMap != N3SCROLL_MAP_CONFLICT; if (ok) g_sMap = 0; return ok; }
static int SMap(void) { return g_sMap; }
static int SRecord(int b, N3ScrollRecord* r) { if (r->size != sizeof *r || b != 0xD4) return 0; r->record = 3; return 1; }
static int SArena(void) { return g_sArena; }
static int Filled() {  // the arena list as the catalogue takes it: rows filled of one that needs a point
    std::vector<n3cat::Row> r(1);
    r[0].missionId = 0x2EE9; r[0].fightStart = 1;
    return n3cat::FillArenaPoints(BrTrips(), r);
}
int main() {
    N3ScrollKey sk = {}; N3ScrollRecord sr = {}; char sw[80] = ""; sk.size = sizeof sk;
#define NO_SCROLLS() CHECK(!BrTripsScrolls() && !BrTripsScrollPrepare(sk, sw, sizeof sw) && strstr(sw, "need the Trips tool") && BrTripsScrollRequest(sk) == 1 && \
    BrTripsScrollRestore("x") && !BrTripsScrollRedirected() && !BrTripsScrollRecord(0xD4, sr) && !BrTripsScrollArena() && g_sLast.empty())
    NO_SCROLLS();  // no tool: no scroll starts, and there is no changed map to wait for
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover.empty());  // no tool: the game's own loading screen
    // no tool: the game's own values, no extra arenas, no crash
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == -1 && Filled() == 0);
    CHECK(BrTripsKeepGear() == -1 && !BrTripsKeepGearSet(0));  // no row on the settings page
    // ... and no gear-stripping arena; every other one starts
    CHECK(GearGate(0x34, 0xDF) && strstr(GearGate(0x34, 0xDF), "missing or too old") && GearGate(0x34, -1) && !GearGate(0x34, 0xB1) && !BrTripsKeepsGear());
    BrTripsTripBegan(0x34, false); CHECK(BrTripsCaps() == 0 && BrTripsReturnInfo() == -1);
    // an older tool: its table ends before the new fields, which are never called
    static N3TripsApi t; memset(&t, 0, sizeof t);
    t.hdr.version = 4; t.hdr.size = (uint32_t)offsetof(N3TripsApi, arena_points);
    t.scroll_cover = Cover; t.trip_began = Began; t.arena_points = Points; t.setting = Setting; t.gear_refusal = Gear; t.set_setting = SetSetting;
    t.scroll_prepare = SPrep; t.scroll_request = SReq; t.scroll_restore = SRestore; t.scroll_map = SMap; t.scroll_record = SRecord; t.scroll_arena_state = SArena;
    g_svc = &t;
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == -1 && Filled() == 0);
    BrTripsTripBegan(0x34, false); CHECK(g_began == 1 && g_beganFlags == 0);
    BrTripsTripBegan(0x34, true); CHECK(g_began == 2 && g_beganFlags == N3TRIP_F_SHRINE);
    t.hdr.version = 7; t.hdr.size = (uint32_t)offsetof(N3TripsApi, gear_refusal);  // the last one that left the protection to Boss Rematch
    CHECK(GearGate(0x34, 0xDF) && strstr(GearGate(0x34, 0xDF), "too old") && !GearGate(0x34, 0xB1) && !BrTripsKeepsGear() && g_gearAsked == 0);
    t.hdr.version = 2; t.hdr.size = (uint32_t)offsetof(N3TripsApi, trip_began);  // older still: it cannot run the trip state
    BrTripsTripBegan(0x34, false); CHECK(g_began == 2);
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover.empty());
    t.hdr.version = 8; t.hdr.size = (uint32_t)offsetof(N3TripsApi, set_setting); CHECK(BrTripsKeepGear() == -1 && !BrTripsKeepGearSet(0) && !g_keepSets);
    t.hdr.version = 11; t.hdr.size = (uint32_t)offsetof(N3TripsApi, scroll_prepare); g_sArena = 2; NO_SCROLLS(); g_sArena = 0;  // the last one that left the scroll start to Boss Rematch
    // this version
    t.hdr.version = N3_TRIPS_VERSION; t.hdr.size = sizeof t;
    CHECK(BrTripsKeepsGear() && !GearGate(0x34, 0xDF)); g_gear = "guards failed"; CHECK(GearGate(0x34, 0xDF) == g_gear && !GearGate(0x34, 0xB1)); g_gear = nullptr;  // the tool's own answer
    CHECK(BrTripsSetting(N3TRIPS_SET_LOADSCREEN_END_MS) == 111 && BrTripsSetting(N3TRIPS_SET_COVER_RELEASE_MS) == 222);
    CHECK(BrTripsKeepGear() == 1 && BrTripsKeepGearSet(0) && BrTripsKeepGear() == 0 && g_keepSets == 1);
    CHECK(BrTripsScrolls() && BrTripsScrollPrepare(sk, sw, sizeof sw) && sk.start == 7 && BrTripsScrollRequest(sk) == 0);
    sk.record = 99; CHECK(!BrTripsScrollPrepare(sk, sw, sizeof sw) && !strcmp(sw, "no seed"));
    g_sMap = N3SCROLL_MAP_REDIRECTED; CHECK(BrTripsScrollRedirected() && BrTripsScrollRestore("exit") && g_sLast == "exit" && !BrTripsScrollRedirected());
    g_sMap = N3SCROLL_MAP_CONFLICT; CHECK(BrTripsScrollRedirected() && !BrTripsScrollRestore("exit")); g_sMap = 0;
    CHECK(BrTripsScrollRecord(0xD4, sr) && sr.record == 3 && !BrTripsScrollRecord(0, sr));
    g_sArena = N3SCROLL_ARENA_COMING; CHECK(BrTripsScrollArena()); g_sArena = N3SCROLL_ARENA_IN; CHECK(BrTripsScrollArena()); g_sArena = 0; CHECK(!BrTripsScrollArena());
    CHECK(Filled() == 1);
    BrTripsScrollCover("Scroll", 1); CHECK(g_cover == "Scroll+"); BrTripsScrollCover(nullptr, 0); CHECK(g_cover == "-off");
    g_have = 0; CHECK(Filled() == 0); g_have = 2;  // the tool's file is missing
    // the catalogue: only a row with a start point and no arena point takes one; the first point of a mission wins
    std::vector<n3cat::Row> rows(3);
    rows[0].missionId = 0x2EE9; rows[0].fightStart = 1;
    rows[1].missionId = 0x34; rows[1].fightStart = 1; rows[1].arenaOk = true; rows[1].arena[0] = 5.f;
    rows[2].missionId = 0x2EE9;
    const int n = n3cat::FillArenaPoints(BrTrips(), rows);
    CHECK(n == 1 && rows[0].arenaOk && rows[0].arena[2] == 3.f && !strcmp(rows[0].arenaConf, "training") && rows[1].arena[0] == 5.f && !rows[2].arenaOk);
    const float other[4] = {7.f, 7.f, 7.f, 7.f};
    // version 20: a boss by his character, the Battlefield of Carnage
    static uint32_t chr, arena; static int floor; static std::string said;
    t.boss_trip = [](const N3TripReq* r, uint32_t c) { chr = c; arena = r->arena_mission; return r->mode == N3TRIP_BOSS_MATCH && !r->boss_mission && !strcmp(r->owner, "BossMatches") && c != 9 ? 1 : 0; };
    t.carnage_start = [](N3CarnageReq* r) -> int { floor = r->floor; return r->size == sizeof *r && r->target == 6; }; t.flow_end = [](const char* w) { said = w; };
    N3CarnageReq cr = {}; cr.size = sizeof cr; cr.floor = 6; cr.target = 6;
    CHECK(BrTripsBossTrips() && BrTripsBossTrip(560912, 0) && chr == 560912 && !arena && BrTripsBossTrip(7, 0x15FF) && arena == 0x15FF && !BrTripsBossTrip(9, 0) && BrTripsCarnage(cr) && floor == 6);
    BrTripsFlowEnd("Cleared"); CHECK(said == "Cleared"); chr = 0;
    t.hdr.version = 19; t.hdr.size = (uint32_t)offsetof(N3TripsApi, boss_trip); CHECK(!BrTripsBossTrips() && !BrTripsBossTrip(5, 0) && !BrTripsCarnage(cr) && !chr); t.hdr.size = sizeof t;
    CHECK(n3cat::ApplyTrainingArena(0x2EE9, other, "arena", rows) == 0 && rows[0].arena[0] == 1.f && n3cat::ApplyTrainingArena(0, other, "arena", rows) == 0);
    printf("trips_client_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
