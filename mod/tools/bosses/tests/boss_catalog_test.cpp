// boss_catalog_test.cpp - common/boss_catalog.h (the shared boss catalogue, moved from boss_rematch/rematch_core.h) on the real
// Nioh3BossRematch_bosses.tsv. Usage: boss_catalog_test.exe [Nioh3BossRematch_bosses.tsv] (no argument: the inline excerpt below,
// so an edit of Boss Rematch's data never rebuilds this tool; rule 12).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../../../common/boss_catalog.h"
#include "../../../n3engine/src/core_api.h"
#include "../../../common/boss_catalog_svc.h"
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
int main(int argc, char** argv) {
    TestService();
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
    ListCycle c; BuildListCycle(rows, c);
    CHECK(c.nEra > 0);
    std::printf("boss_catalog_test: %d rows, %d checks, %d failed\n", got, g_n, g_fail);
    return g_fail ? 1 : 0;
}
