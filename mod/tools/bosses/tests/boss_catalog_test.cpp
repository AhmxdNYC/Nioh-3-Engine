// boss_catalog_test.cpp - common/boss_catalog.h (the shared boss catalogue, moved from bossrush/one/rematch_core.h) on the real
// Nioh3BossRematch_bosses.tsv. Usage: boss_catalog_test.exe [Nioh3BossRematch_bosses.tsv] (no argument: the inline excerpt below,
// so an edit of Boss Rematch's data never rebuilds this tool; rule 12).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../../common/boss_catalog.h"
#include "../../../n3engine/src/core_api.h"
#include "../../../common/boss_catalog_svc.h"
#include "../../../common/boss_favs.h"
#include "../../../common/arena_points.h"
#include <set>
using namespace n3cat;
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static const char kExcerpt[] =  // header + 4 rows of Nioh3BossRematch_bosses.tsv
    "# Nioh3BossRematch catalogue (tools/rematch_catalog.py; notes/rematch-all-bosses.md). Routes R/H/D/E0/X; 'seen' = confirmed by an in-game log; Nioh3BossRematch_verified.tsv (verify_all.ps1) overrides 'verified' at run time.\n"
    "id\tname\tmission_name\tregion\troute\treplay_mission_id\thidden\tstory_mission\tdefeat_kind\tdefeat_id\temaki_byte\temaki_key_u32\tplacement_id\tstage_mission\twarp_x\twarp_y\twarp_z\twarp_yaw\tbox_id\thell_id\tregion_byte\tverified\tseen\temaki_index\tboss\treason\tfight_kind\tfight_dist_m\tfight_conf\tarena_x\tarena_y\tarena_z\tarena_yaw\tarena_box\tarena_src\tarena_conf\tarena_boxgeo\tgate_id\tgate_kind\tboss_pos\tlesson\twake_step\twarning\tmission_class\tconfirmed\tsummon_chr\tfight_signal\twave_groups\tclear_x\tclear_y\tclear_z\n"
    "R1CBC\tYamagata Masakage\tEscape from Hitokoto Slope\tSengoku\tR\t0x1CBC\t0\t0x1CBC\tclear\t0x1CBC\t-\t-\t65092\t67064\t339660\t10192\t206266\t-145.5\t66599\t-\t0x4b\t1\t-\t-\tYamagata Masakage\t-\tshrine\t35\tmedium\t337047\t10228\t206774\t-92.5\t66599\tscript_trigger_66599_CH02_MAIN01_HITOKOTO_BOSSAREABOX\thigh\t337366_10274_206788_-4.0_1064_569_1535\t66599\tbox\t336153_10107_206736\t0\t-\t-\tmain\t2026-11-22\t-\t-\t-\t-\t-\t-\n"
    "R1CBC\tYamagata Masakage\tEscape from Hitokoto Slope\tSengoku\tR\t0x1CBC\t0\t0x1CBC\tclear\t0x1CBC\t-\t-\t65092\t67064\t339660\t10192\t206266\t-145.5\t66599\t-\t0x4b\t1\t-\t-\tYamagata Masakage\t-\tshrine\t35\tmedium\t337047\t10228\t206774\t-92.5\t66599\tscript_trigger_66599_CH02_MAIN01_HITOKOTO_BOSSAREABOX\thigh\t337366_10274_206788_-4.0_1064_569_1535\t66599\tbox\t336153_10107_206736\t0\t-\t-\tmain\t2026-11-22\t-\t-\t-\t-\t-\t-\n"
    "R0034\tEnenra & Jakotsu-baba\tCrucible Manifested\tSengoku\tR\t0x0034\t0\t0x0034\tclear\t0x0034\t-\t-\t76781\t77032\t204629\t12346\t238947\t-180.0\t70646\t-\t0x96\t1\t2026-10-08-pc-replay\t-\tEnenra;Jakotsu-baba\t-\tboss retry point\t23\thigh\t204603\t12471\t237697\t178.5\t70646\tboss_area_box_70646_CH02_MAIN03_HAMAMATSU_BOSS_AREA\tlow\t204573_11942_236306_90.6_4639_3451_5168\t1653104599\tdoor\t204630_12393_236640\t0\t-\t-\tmain\t2026-11-06\t-\t-\t-\t-\t-\t-\n"
    "R1C7C\tAnayama Nobutada & Baba Nobuharu\tMirage Fortress\tSengoku\tR\t0x1C7C\t0\t0x1C7C\tclear\t0x1C7C\t-\t-\t84220\t89576\t286869\t23348\t102172\t0.0\t-\t-\t0x96\t1\t-\t-\tAnayama Nobutada;Baba Nobuharu\t-\tspawn point\t25\tmedium\t-\t-\t-\t-\t-\t-\t-\t-\t4143562104\tdoor\t286866_23357_104632\t0\t-\t-\tmain\t2026-11-06\t-\t-\t-\t-\t-\t-\n"
    "R0F7F\tKosaka Masanobu & Naito Masatoyo & Takeda Shingen & Yamag...\tA Fiery Invasion\tSengoku\tR\t0x0F7F\t0\t0x0F7F\tclear\t0x0F7F\t-\t-\t94568\t98581\t166313\t15819\t164340\t-100.4\t-\t-\t0x96\t1\t-\t-\tKosaka Masanobu;Naito Masatoyo;Takeda Shingen;Yamagata Masakage\t-\tboss retry point\t35\thigh\t-\t-\t-\t-\t-\t-\t-\t-\t2320302828\tdoor\t163307_15890_162511\t0\t-\t-\tmain\t2026-11-06\t-\t-\t-\t-\t-\t-\n";
// ---- boss_catalog_svc.h: what Boss Rush and Training's menu get from the Bosses tool ----
static const N3BossesApi* g_tool;  // what the fake Core has published
static uint32_t g_toolSize;
static const void* Get(const char* name, uint32_t min, uint32_t* size) {
    if (std::strcmp(name, "bosses") || !g_tool || g_tool->hdr.version < min) return nullptr;
    *size = g_toolSize;
    return g_tool;
}
static std::string g_table;
static int g_grow;  // the file grows by this much between the two calls
static int Catalogue(char* out, int cap) {
    if (out && cap > 0) std::snprintf(out, (size_t)cap, "%s", g_table.c_str());
    const int n = (int)g_table.size();
    g_table.append((size_t)g_grow, 'x');
    return n;
}
static void TestService() {
    Nioh3CoreApi core;
    std::memset(&core, 0, sizeof core); core.version = 4; core.size = sizeof core; core.svc_get = Get;
    N3BossesApi t;
    std::memset(&t, 0, sizeof t); t.hdr.size = sizeof t; t.hdr.version = N3_BOSSES_VERSION; t.catalogue = Catalogue;
    std::string s = "old";
    CHECK(!CatalogueText(nullptr, s) && s.empty());  // no Core
    s = "old"; CHECK(!CatalogueText(&core, s) && s.empty());  // no Bosses tool
    g_tool = &t; g_toolSize = sizeof t; g_table = kExcerpt;
    core.version = 3; CHECK(!CatalogueText(&core, s)); core.version = 4;  // a Core without services
    CHECK(CatalogueText(&core, s) && s == kExcerpt);
    std::vector<Row> rows; CHECK(ParseCatalogue(s, rows) >= 2);
    g_grow = 3; CHECK(!CatalogueText(&core, s) && s.empty()); g_grow = 0;  // changed while it was read: not a cut table
    g_table.clear(); CHECK(!CatalogueText(&core, s));  // the tool has no table
    g_table = kExcerpt; t.catalogue = nullptr; CHECK(!CatalogueText(&core, s)); t.catalogue = Catalogue;
    t.hdr.version = 3; t.hdr.size = g_toolSize = (uint32_t)offsetof(N3BossesApi, catalogue);  // a tool from before v4
    CHECK(!CatalogueText(&core, s) && s.empty());
}
// ---- boss_favs.h: one list for all three mods ----
static std::set<std::string> g_marked;
static int g_saves = 1;
static int FavHasFn(const char* id) { return (int)g_marked.count(id); }
static int FavSetFn(const char* id, int on) { if (on) g_marked.insert(id); else g_marked.erase(id); return g_saves; }
static void TestFavs() {
    N3BossesApi t;
    std::memset(&t, 0, sizeof t); t.hdr.size = sizeof t; t.hdr.version = N3_BOSSES_VERSION; t.fav_has = FavHasFn; t.fav_set = FavSetFn;
    CHECK(!BossFavHas(nullptr, "R1") && BossFavSet(nullptr, "R1", "Boss", 1).find("Bosses tool") != std::string::npos);
    CHECK(BossFavSet(&t, "R1", "Boss", 1) == "Boss is a favorite." && BossFavHas(&t, "R1") && BossFavSet(&t, "R1", "Boss", 1).empty());
    CHECK(BossFavSet(&t, "R1", "Boss", -1) == "Boss removed from favorites." && !BossFavHas(&t, "R1") && BossFavSet(&t, "R1", "Boss", -1).empty());
    CHECK(BossFavSet(&t, "", "Boss", 1).find("no id") != std::string::npos && g_marked.empty());
    g_saves = 0; CHECK(BossFavSet(&t, "R1", "Boss", 1).find("could not be saved") != std::string::npos && BossFavHas(&t, "R1"));
    g_saves = -1; CHECK(BossFavSet(&t, "R2", "Boss", 1).find("list is full") != std::string::npos); g_saves = 1;
    CHECK(BossFavEnemyId(12) == "E-12");
    t.hdr.version = 4; t.hdr.size = (uint32_t)offsetof(N3BossesApi, fav_has);  // a tool from before v5
    CHECK(!BossFavHas(&t, "R1") && BossFavSet(&t, "R1", "Boss", 1).find("too old") != std::string::npos);
}
// ---- arena_points.h ----
static std::vector<N3TripArenaPoint> g_points;
static int ArenaPoints(N3TripArenaPoint* out, int cap) {
    for (int i = 0; out && i < cap && i < (int)g_points.size(); ++i) out[i] = g_points[(size_t)i];
    return (int)g_points.size();
}
static void TestPoints() {
    std::vector<Row> rows(3);
    rows[0].missionId = 5; rows[0].fightStart = 1; rows[1] = rows[0]; rows[1].arenaOk = true; rows[2].missionId = 6; rows[2].fightStart = 1;
    N3TripArenaPoint a{}; a.mission = 5; a.pos[0] = 1; g_points = {a, a}; g_points[1].pos[0] = 2;
    N3TripsApi t; std::memset(&t, 0, sizeof t); t.hdr.size = sizeof t; t.arena_points = ArenaPoints;
    CHECK(FillArenaPoints(nullptr, rows) == 0 && FillArenaPoints(&t, rows) == 1 && rows[0].arenaOk && rows[0].arena[0] == 1 && !rows[2].arenaOk);  // the first of a mission; a row with its own keeps it
    g_points.assign(1500, a); g_points.back().mission = 6; CHECK(FillArenaPoints(&t, rows) == 1 && rows[2].arenaOk);  // a longer list than any so far
    Row no; no.missionId = 5; no.fightStart = 1; no.gateId = 9; no.noArena = true; std::strcpy(no.arenaSrc, "no arena start: far away");
    std::vector<Row> one{no}; CHECK(FillArenaPoints(&t, one) == 0 && !one[0].FightNowReady() && !std::strcmp(one[0].NoArenaWhy(), "far away"));  // stays without
    t.hdr.size = (uint32_t)offsetof(N3TripsApi, arena_points); rows[0].arenaOk = false; CHECK(FillArenaPoints(&t, rows) == 0);
}
int main(int argc, char** argv) {
    TestPoints();
    TestService();
    TestFavs();
    std::string text;
    if (argc < 2) text = kExcerpt;
    else {
        FILE* f = std::fopen(argv[1], "rb");
        if (!f) { std::printf("FAIL cannot open %s\n", argv[1]); return 1; }
        char buf[65536]; size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
        std::fclose(f);
    }
    std::vector<Row> rows;
    const int got = ParseCatalogue(text, rows);
    CHECK(got >= (argc < 2 ? 2 : 100) && (int)rows.size() == got);
    const Row* yama = nullptr;
    for (const Row& r : rows) if (!std::strcmp(r.id, "R1CBC")) yama = &r;
    CHECK(yama != nullptr);
    if (yama) { CHECK(!std::strcmp(yama->name, "Yamagata Masakage") && yama->missionId == 0x1CBC && yama->route == kR); }
    CHECK(CaseLess("abc", "ABD") && !CaseLess("b", "A"));
    if (argc > 2) {  // the shipped tables: the catalogue, and the arena list of the Trips tool. Together every fight with a start point has its arena
        std::string at;
        if (FILE* f = std::fopen(argv[2], "rb")) { char buf[65536]; size_t n; while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) at.append(buf, n); std::fclose(f); }
        g_points.clear();
        for (const auto& line : Lines(at)) {
            const auto c = SplitTab(line);
            if (line.empty() || line[0] == '#' || c.size() < 15) continue;
            N3TripArenaPoint p{}; p.mission = (uint32_t)std::strtoul(c[0].c_str(), nullptr, 0);
            for (int k = 0; k < 4; ++k) p.pos[k] = (float)std::atof(c[(size_t)(5 + k)].c_str());
            g_points.push_back(p);
        }
        N3TripsApi t; std::memset(&t, 0, sizeof t); t.hdr.size = sizeof t; t.arena_points = ArenaPoints;
        const int filled = FillArenaPoints(&t, rows);
        CHECK(filled == 22);  // without them these fights have no arena
        int off = 0;
        for (const Row& r : rows)
            if (r.fightStart && r.route != kE && r.route != kX && !r.FightNowReady() && !r.noArena) { ++g_fail; std::printf("FAIL %s has a start point and no arena\n", r.id); }
        // ROW_NO_ARENA: only the start point is offered, with a reason that is not cut off
        for (const Row& r : rows)
            if (r.noArena) { ++off; CHECK(!r.arenaOk && !r.FightNowReady() && r.fightStart && std::strlen(r.NoArenaWhy()) > 20 && std::strlen(r.arenaSrc) + 1 < sizeof r.arenaSrc); }
        CHECK(off == 4);
        int ways[4] = {};  // the bosses no mission belongs to
        for (const Row& r : rows) {
            ++ways[r.reach];
            if (r.reach) CHECK(r.route == kX && r.summonChr && !r.missionId && (r.reach == kReachField) == !r.reachAt);
            if (!std::strcmp(r.id, "XDemonSlayer")) CHECK(r.reach == kReachArena && r.reachAt == 0x15FF && r.summonChr == 566824);
            if (!std::strcmp(r.id, "X_FeatheredDemon")) CHECK(r.reach == kReachCarnage && r.reachAt == 6);
            if (!std::strcmp(r.id, "RBAB8")) CHECK(r.reach == kReachField && r.summonChr == 38227);
            if (r.route == kX) CHECK(r.reach != kNoReach);  // a boss nobody can start gets no row
        }
        CHECK(ways[kReachField] >= 60 && ways[kReachArena] == 9 && ways[kReachCarnage] == 4);
        for (const Row& r : rows)
            if (!std::strcmp(r.id, "REAED")) CHECK(r.placement == 9075113 && r.gateId == 2551360129u && r.GateDoor() && r.arenaOk && std::strstr(r.name, "Tsuchigumo") && !std::strstr(r.name, "Arie"));
    }
    ListCycle c; BuildListCycle(rows, c);
    CHECK(c.nEra > 0);
    std::printf("boss_catalog_test: %d rows, %d checks, %d failed\n", got, g_n, g_fail);
    return g_fail ? 1 : 0;
}
