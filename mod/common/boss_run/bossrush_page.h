// bossrush_page.h - Boss Rush tab: the page engine (page trail, cursor, confirm, message, the list filter and arena favorites) and the
// rows it draws. Boss Rush's pages (menu/boss_rush_menu.h) are unchanged from when Boss Rematch drew them: the same rows, texts, groups,
// footers and keys. Only the owner changed: this DLL draws them through its own Page Provider (bossrush_provider.h, "page.BossRush").
// Worker only (the provider runs every action on the Boss Rush worker).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after the driver headers, before menu/boss_rush_menu.h).
menu_nav::Trail<> g_uiPages;
int g_sel = 0, g_confirm = -9;
char g_msg[240] = "";
brush::StartWait g_startWait;  // Start was pressed while the arenas were loading (RushStartWaitTick)
bool g_startClose = false;     // it started by itself: the open page closes, as after A
constexpr int kItBack = -5, kItListFilter = -68;  // the ids the rows always had (the rows read the same)

struct ItemAdd {
    int* out;
    int cap;
    int n;
    void operator()(int item) {
        if (n < cap) out[n++] = item;
    }
};

// ---- favourites: one list with Boss Match and Boss Practice, in the Bosses tool (common/boss_favs.h) ----
const N3BossesApi* FavTool() { return static_cast<const N3BossesApi*>(N3SvcGet(g_core, N3_BOSSES_SVC, 1)); }
bool FavHas(const char* id) { return n3cat::BossFavHas(FavTool(), id); }
const char* FavMark(int row) { return row >= 0 && (size_t)row < g_rows.size() && FavHas(g_rows[(size_t)row].id) ? "* " : ""; }

// ---- the arena picker's list filter (All / Multi / each era / Dojos / Scrolls / Favorites; kept until the game restarts) ----
rcore::ListCycle g_listCycle;
int g_trainStop = 0;
int& ListStopRef() { return g_trainStop; }
void EnsureListCycle() {
    rcore::BuildListCycle(g_rows, g_listCycle, false, false);
    const int n = g_listCycle.Stops();
    if (g_trainStop < 0 || g_trainStop >= n) g_trainStop = 0;
}
const char* ListFilterLabel() { EnsureListCycle(); return g_listCycle.Label(g_trainStop); }

// ---- menu/boss_rush_menu.h needs these texts from Boss Matches' engine ----
const char* EnemyAiNeedWhy() { return nullptr; }  // the Combat tool reports Enemy AI itself (move_cancel_state)
