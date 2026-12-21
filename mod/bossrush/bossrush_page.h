// bossrush_page.h - Boss Rush tab: the page engine (page trail, cursor, confirm, message, the list filter and arena favorites) and the
// rows it draws. Boss Rush's pages (menu/boss_rush_menu.h) are unchanged from when Boss Rematch drew them: the same rows, texts, groups,
// footers and keys. Only the owner changed: this DLL draws them through its own Page Provider (bossrush_provider.h, "page.BossRush").
// Worker only (the provider runs every action on the Boss Rush worker).
// Included by bossrush.cpp inside namespace bossrush (after the driver headers, before menu/boss_rush_menu.h).
menu_nav::Trail<> g_uiPages;
int g_sel = 0, g_confirm = -9;
char g_msg[240] = "";
bool g_hostMenuReq = false;  // 'Mod menu' pressed: the host goes to its first page
constexpr int kItBack = -5, kItClose = -6, kItListFilter = -68;  // the ids the rows always had (the rows read the same)

struct ItemAdd {
    int* out;
    int cap;
    int n;
    void operator()(int item) {
        if (n < cap) out[n++] = item;
    }
};

// ---- arena favorites ('T' lines, as Training's arena list; Nioh3BossRush_favorites.txt, migrated once from Boss Rematch's file) ----
constexpr char kFavTrain = 'T';
std::set<std::string> g_favs;
bool g_favLoaded = false;
std::wstring FavPath() { return DataPath(L"Nioh3BossRush_favorites.txt"); }
void FavEnsureLoaded() {
    if (g_favLoaded) return;
    g_favLoaded = true;
    std::string text;
    if (ReadText(FavPath(), text)) rcore::FavParse(text, g_favs);
    Log("BossRush: arena favorites loaded (%d)", (int)g_favs.size());
}
bool FavHas(char list, const char* id) { FavEnsureLoaded(); return g_favs.count(rcore::FavKey(list, id)) != 0; }
bool FavSet(char list, const char* id, bool on) {
    FavEnsureLoaded();
    if (on) g_favs.insert(rcore::FavKey(list, id)); else g_favs.erase(rcore::FavKey(list, id));
    const bool saved = WriteTextAtomic(FavPath(), rcore::FavText(g_favs));
    Log("BossRush: favorite %c %s %s (%s)", list, id, on ? "on" : "off", saved ? "saved" : "SAVE FAILED");
    return saved;
}
const char* FavMark(int row) { return row >= 0 && (size_t)row < g_rows.size() && FavHas(kFavTrain, g_rows[(size_t)row].id) ? "* " : ""; }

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
// what the run's summon / travel needs (B8 / audit M24: say what is missing)
const char* SummonNeedWhy() { const char* w = RushToolsWhy(); return w ? w : "needs the Trips and Bosses tools"; }
const char* EnemyAiNeedWhy() { return nullptr; }  // the Combat tool reports Enemy AI itself (move_cancel_state)
