// home_page.h - the Boss Rush tab's first page ("page.BossRush.Home"): One boss or A run, then what both share. The two are pages of this mod too: "page.BossRush.Match"
// (folder one) and "page.BossRush" (common/boss_run); B there comes back here (tools/menu/menu/present.h). Own worker (common/page_kit.h): it only reads the run's state.
// Included by bossrush.cpp inside namespace bossrush.
#define BR_PAGE_ONE "page.BossRush.Match"
namespace home {
enum Row { kOne = 1, kRun, kRecords, kHud, kBack };
int Items(int* out, int cap) {
    static const int k[] = {kOne, kRun, kRecords, kHud, kBack};
    int n = 0;
    for (int id : k) {
        if (id == kBack) pk::ResetRows([&](int row) { if (n < cap) out[n++] = row; }, 0);  // "Reset this mod"
        if (n < cap) out[n++] = id;
    }
    return n;
}
const char* RunWhy() { return g_rush.Active() ? nullptr : !g_rowsLoaded ? "still loading" : RushNoRunWhy(); }
const char* OneWhy() { const char* w = addon::StartWhy(); return w ? w : pk::ServicePresent(BR_PAGE_ONE) ? nullptr : "still loading"; }
void RowText(pk::Add& add, const int* it, int i, bool sel, const char* mk) {
    const char* why = nullptr;
    const auto put = [&](const char* text, const char* value) { add(sel ? pk::cWhite : why ? cDim : pk::cGray, sel, "%s %-21s %s", mk, text, value); };
    char v[120];
    switch (it[i]) {
        case kOne:
            why = OneWhy();
            snprintf(v, sizeof v, why ? "(%s)" : "%s   >", why ? why : brush::DiffName(OneTier()));
            put("Single Boss Rematch", v);
            break;
        case kRun:
            why = RunWhy();
            if (g_rush.Active()) snprintf(v, sizeof v, "running: boss %d of %d   >", g_rush.cur + 1, g_rush.Total());
            else snprintf(v, sizeof v, why ? "%s   (%s)   >" : "%s   >", brush::DiffName(g_rushCfg.difficulty), why ? why : "");
            put("Boss Run (Gauntlet)", v);
            break;
        case kRecords: put("Records", ">"); break;
        case kHud: put("HUD", g_rushCfg.hud ? "ON   >" : "OFF   >"); break;
        default: add(sel ? pk::cWhite : pk::cGray, sel, "%s Back", mk); break;
    }
}
void Title(char* b, size_t n) { snprintf(b, n, "Boss Rush"); }
const char* Group(int item) { return item == kOne || item == kRun ? "Fight" : item == kRecords || item == kHud ? "For both" : nullptr; }
void Footer(char* b, size_t n, const int* it, int count) {
    const int id = pk::Sel() >= 0 && pk::Sel() < count ? it[pk::Sel()] : kBack;
    snprintf(b, n, "%s", id == kOne ? "Pick any boss to rematch in its arena or from its shrine, with its own difficulty setting."
                       : id == kRun ? "Fight bosses back-to-back in a chosen arena using story presets, short runs, or a custom lineup."
                       : id == kRecords ? "View your best clear times for single boss rematches and boss runs."
                       : id == kHud ? "Configure the Boss Rush timer and split HUD visibility, position, and scale." : "Return to the previous menu.");
}
void Change(int, int) {}
bool Act(int item) {
    if (item == kBack) return true;
    if (item == kOne && OneWhy()) return false;
    g_rushOpenAt.store(item == kRecords ? uRushRecords : item == kHud ? uRushHud : 0);
    pk::GotoTab(item == kOne ? BR_PAGE_ONE : BR_PAGE);
    return true;
}
const pk::Pages kPages = {"BossRush", 1, {{"Home", "Boss Rush", 0}}, kBack, &Items, &RowText, &Title, &Footer, &Group, &Change, &Act, nullptr, nullptr, nullptr, nullptr, nullptr};
}  // namespace home
