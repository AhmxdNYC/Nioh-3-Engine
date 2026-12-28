// Every setting of the catalog has a row on a page the menu can reach, or says there that it has none (menu_rows_cases.h is written from
// mod/settings/catalog.json by run_menu_rows_test.py; the rule: there).
#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
#include <set>
#include "menu_rows_cases.h"  // Case kCases[]
// Engine Fix's section with a row for every place of the menu's lists (secs::kPlaces): a place without its row is not on the page
namespace places_up {
using namespace menu;
constexpr uint32_t kN = (uint32_t)(sizeof menu::secs::kPlaces / sizeof menu::secs::kPlaces[0]);
int Count(uint32_t* n) { *n = kN; return N3SEC_OK; }
int Row(uint32_t i, N3SectionRow* o, uint32_t) {
    if (i >= kN) return N3SEC_NO_ROW;
    o->key = i + 1;
    snprintf(o->label, sizeof o->label, "%s", menu::secs::kPlaces[i].name);
    snprintf(o->anchor, sizeof o->anchor, "item.%s", menu::secs::kPlaces[i].name);
    return N3SEC_OK;
}
int Change(uint32_t, int32_t, char*, uint32_t) { return N3SEC_OK; }
const N3SectionProvider kTable = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "EngineFix", "EngineFix.Game", N3SEC_CAP_STAYS | N3SEC_CAP_LARGE, 0, Count, Row, Change, nullptr};
}
int main() {
    using namespace menu;
    g_disabled = 0; g_rematchSession = 0; g_cfg.layout = 0;
    for (int i = 0; i < kConfigN; ++i)  // QoL & Visuals and Overlays: their tabs are there
        if (!strcmp(kConfigSettings[i].key, "GameMenuRepeat") || !strcmp(kConfigSettings[i].key, "InputDisplay")) g_configValues.values[(size_t)i].text = "1";
    CHECK(host_fixture::Core() && CoreApi()->svc_publish("section.EngineFix.Game.EngineFix", N3_SECTIONS_VERSION, &places_up::kTable, (uint32_t)sizeof places_up::kTable, "EngineFix") == 1);
    Open("rows");
    secs::g_bypass = true;  // every place on a page, whoever fills it
    // from the tabs on, every page a row of a page opens
    std::set<int> pages, ids;
    std::vector<int> todo;
    auto visit = [&](int page) { if (pages.insert(page).second) todo.push_back(page); };
    PackTab packs[kMaxPacks];
    const int np = BuildPackTabs(packs, kMaxPacks);
    for (int i = 0; i < np; ++i)
        for (int j = 0; j < packs[i].subCount; ++j) {
            CHECK(OpenTabDest(packs[i].subs[j], "rows"));
            visit(g_pages.page);
        }
    while (!todo.empty()) {
        g_pages.page = todo.back();
        todo.pop_back();
        int rows[kMenuRowCap];
        const int n = PageRows(rows, false);
        for (int i = 0; i < n; ++i) { ids.insert(rows[i]); if (rows[i] > kPageRow && rows[i] < kPageRow + pCount) visit(rows[i] - kPageRow); }
        for (int i = 0; i < n; ++i)  // a colour row opens its three sliders in place (colorrow.h)
            if (colorrow::IsColor(rows[i])) {
                int open[kMenuRowCap];
                colorrow::g_open = rows[i];
                for (int k = PageRows(open, false); k-- > 0;) ids.insert(open[k]);
                colorrow::g_open = -1;
            }
    }
    CHECK(pages.size() > 10 && !pages.count(pConfig) && !pages.count(pAll));
    int bad = 0;
    for (const Case& c : kCases) {
        bool has = c.legacy >= 0 && ids.count(c.legacy);
        for (int i = 0; !has && i < kConfigN; ++i)
            has = !strcmp(kConfigSettings[i].section, c.section) && !strcmp(kConfigSettings[i].key, c.key) && ids.count(kSettingRow + i);
        if (!has) {
            const int slot = optpage::PlaceSlot(c.section, c.key);
            has = slot >= 0 && ids.count(kOptPlaceFirst + slot);
        }
        if (!has && !strcmp(c.section, "Debug") && !strcmp(c.key, "AssetLog")) has = ids.count(kAssetLogRow) != 0;
        for (const secs::OwnedId* o = secs::kOwnedIds; !has && o->section; ++o)
            has = !strcmp(o->section, c.section) && !strcmp(o->key, c.key) && ids.count(o->id);
        for (const secs::PlaceName& p : secs::kPlaces) has = has || (!strcmp(p.name, c.key) && ids.count(p.id));
        if (has != c.none) continue;
        ++bad;
        printf(has ? "has a row, so \"noMenuRow\" must go: [%s] %s (%s) \"%s\"\n" : "no row in the menu: [%s] %s (%s) \"%s\"\n", c.section, c.key, c.owner[0] ? c.owner : "EngineFix", c.label);
    }
    printf("%zu pages, %zu settings, %d wrong\n", pages.size(), sizeof kCases / sizeof kCases[0], bad);
    CHECK(!bad);
    printf("PASS\n");
    return 0;
}
