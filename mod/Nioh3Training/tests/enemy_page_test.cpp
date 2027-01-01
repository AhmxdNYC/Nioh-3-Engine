// enemy_page_test.cpp - the pages 'Regular enemies' and 'Every boss by name' (training/menu/enemy_page_menu.h, the REAL header) on a made-up list: filters, letters,
// pages, favorites in the shared list, marks, row texts, and that the game's table is read only when the page is opened.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "../../common/boss_favs.h"
#include "../../training/menu/tr_pages_calc.h"
#include "../../training/menu/enemy_page_calc.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- Training's side ----
struct Fake { unsigned chr; int flags; std::string name; unsigned hp = 1000; };
std::vector<Fake> g_fake;
int g_opens, g_ver, g_regular, g_rc = 1, g_asked = -1, g_askedSlot = -1, g_found = -2, g_calls;
int TrPagesEnemyOpen() { ++g_opens; ++g_ver; return g_found != -2 ? g_found : (int)g_fake.size(); }
int TrPagesEnemyVersion() { return g_ver; }
int TrPagesEnemyRegular() { return g_regular; }
unsigned TrPagesEnemyRow(int i, char* n, int cap, int* f, unsigned* hp) { ++g_calls; if (i < 0 || i >= (int)g_fake.size()) return 0; snprintf(n, (size_t)cap, "%s", g_fake[(size_t)i].name.c_str()); *f = g_fake[(size_t)i].flags; *hp = g_fake[(size_t)i].hp; return g_fake[(size_t)i].chr; }
int g_spawned = -1, g_spawnN, g_added, g_cleared;
int TrPagesEnemySpawn(int i, int n) { g_spawned = i; g_spawnN = n; return g_rc; }
int TrPagesEnemyAdded() { return g_added; }
int TrPagesEnemyClear() { ++g_cleared; return g_added > 0; }
int TrPagesEnemySummon(int i, int s) { g_asked = i; g_askedSlot = s; return g_rc; }
std::string g_note;
int TrPagesEnemyNote(char* o, int cap) { if (g_note.empty()) return 0; snprintf(o, (size_t)cap, "%s", g_note.c_str()); g_note.clear(); return 1; }

namespace {
constexpr uint32_t cWhite = 1, cGray = 2, cDim = 3, cGreen = 4, cYellow = 5, cOrange = 6;
char g_msg[256]; std::string g_toast; int g_page, g_free = 1;
void ToastF(uint32_t, unsigned long long, const char* f, ...) { char b[200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_toast = b; }
void Log(const char*, ...) {}
void EnterPage(int p) { g_page = p; g_msg[0] = 0; }
const char* g_noSummon;
const char* SummonWhy() { return g_noSummon; }
bool PickWaits(bool (*)(int), int, const char*) { return false; }
int SummonSlotOrMsg() { if (g_free < 0) snprintf(g_msg, sizeof g_msg, "taken"); return g_free; }
#include "../../training/menu/enemy_page_menu.h"
// favorites: the one list in the Bosses tool (common/boss_favs.h); an enemy is "E-<character id>" there
std::set<std::string> g_favs; bool g_saveFails;
int FavHasFn(const char* id) { return (int)g_favs.count(id); }
int FavSetFn(const char* id, int on) { if (on) g_favs.insert(id); else g_favs.erase(id); return !g_saveFails; }
N3BossesApi g_tool;
const N3BossesApi* FavTool() { return &g_tool; }
using S = std::set<std::string>;
std::vector<int> Items(bool boss = false) { std::vector<int> v; EnemyAddPage([&](int i) { v.push_back(i); }, boss); return v; }
std::vector<unsigned> Chrs(bool boss = false) { std::vector<unsigned> v; for (int i : Items(boss)) if (IsEnemyRow(i)) v.push_back(g_fake[(size_t)(i - kItEnemy)].chr); return v; }
std::string Text(int item, uint32_t* c = nullptr) { char b[112]; uint32_t k = 0; if (!EnemyRowText(item, false, " ", b, sizeof b, &k)) return "?"; if (c) *c = k; return b; }
using V = std::vector<unsigned>;
}  // namespace

int main() {
    g_fake = {{10, 0, "Gaki"}, {11, EN_F_BOSS, "Yamagata Masakage"}, {12, 0, "enki"}, {13, 0, "gaki"}, {14, EN_F_NOLOAD, "Zombie"}, {15, EN_F_WORKS, "Bandit"}, {16, EN_F_FAILED, "7 Blades"}, {17, EN_F_BOSS, "Enra"}};
    g_tool.hdr.size = sizeof g_tool; g_tool.hdr.version = N3_BOSSES_VERSION; g_tool.fav_has = FavHasFn; g_tool.fav_set = FavSetFn;
    g_favs = {"12", "D7F16", "E-12"};  // a row's id that looks like an enemy's number is not that enemy
    // nothing is read before a page is opened, one read per opening, none while it is shown
    CHECK(Text(kItEnemyOpen) == "  Every boss by name   >" && g_opens == 0 && g_calls == 0);
    { uint32_t c = 0; g_noSummon = "not on this game version"; CHECK(Text(kItEnemyOpen, &c) == "  Every boss by name   (not on this game version)   >" && c == cDim); g_noSummon = nullptr; }
    EnemyChange(kItEnemyOpen, 1); CHECK(g_opens == 0 && g_page == 0);
    CHECK(!EnemyChange(kItEnemyOpen, 0) && g_page == uBossNames && g_opens == 1);
    // two pages: every character is on exactly one of them. Favorites first, then A-Z, equal names by id
    CHECK((Chrs(true) == V{17, 11}) && (Chrs() == V{12, 16, 15, 10, 13, 14}));
    { const int c = g_calls; for (int i = 0; i < 100; ++i) Items(i & 1); CHECK(g_opens == 1 && g_calls == c); }
    EnemyOpened(false); CHECK(g_opens == 2);
    CHECK(Items().size() == 8 && Items()[0] == kItEnemyShow && Items()[1] == kItEnemyLetter && Items(true).size() == 4);  // no page row for one page
    // texts: same names get a number and what tells them apart, marks, the switch
    uint32_t c = 0;
    CHECK(Text(kItEnemy + 0, &c) == "  Gaki 1 (health 1000)   adding is OFF" && c == cDim); CHECK(Text(kItEnemy + 3) == "  gaki 2 (health 1000)   adding is OFF");
    CHECK(Text(kItEnemy + 1, &c) == "  Yamagata Masakage" && c == cGreen); CHECK(Text(kItEnemy + 2) == "  * enki   adding is OFF");
    CHECK(Text(kItEnemy + 5) == "  Bandit   worked before, adding is OFF");
    g_regular = 1;
    CHECK(Text(kItEnemy + 0, &c) == "  Gaki 1 (health 1000)" && c == cGray); CHECK(Text(kItEnemy + 5, &c) == "  Bandit   worked before" && c == cGreen);
    CHECK(Text(kItEnemy + 6, &c) == "  7 Blades   did not work" && c == cOrange); CHECK(Text(kItEnemy + 4, &c) == "  Zombie   cannot be added" && c == cDim);
    CHECK(Text(kItEnemy + 900) == "  -" && Text(5) == "?");
    // a regular enemy that our boss lists have (a Gaki that holds a field) can be added with the switch off too
    { trp::Enemy e; e.flags = EN_F_KNOWN; CHECK(!*trp::EnemyMark(e, false)); e.flags = 0; CHECK(*trp::EnemyMark(e, false)); }
    // filters: each page has its own, the bosses' page only All and Favorites
    Items(true); CHECK(Text(kItEnemyShow) == "  List: < All (2) >"); EnemyChange(kItEnemyShow, 1); CHECK(Chrs(true).empty() && Text(kItEnemyShow) == "  List: < Favorites (0) >");
    CHECK(Chrs().size() == 6 && Text(kItEnemyShow) == "  List: < All (6) >");
    Items(true); EnemyChange(kItEnemyShow, 1); CHECK(Chrs(true).size() == 2); EnemyChange(kItEnemyShow, -1); EnemyChange(kItEnemyShow, -1); CHECK(!g_enUi.view[1].show);
    CHECK(trp::EnemyLetters(g_enUi.all, trp::EN_SHOW_ALL, false) == "#BEGZ" && trp::EnemyLetters(g_enUi.all, trp::EN_SHOW_ALL, true) == "EY");
    EnemyChange(kItEnemyLetter, 1); CHECK((Chrs(true) == V{17}) && Text(kItEnemyLetter) == "  First letter: < E >");
    EnemyChange(kItEnemyLetter, 1); CHECK((Chrs(true) == V{11})); CHECK(Chrs().size() == 6); Items(true); EnemyChange(kItEnemyLetter, 1); CHECK(!g_enUi.view[1].letter && Chrs(true).size() == 2);
    Items(); EnemyChange(kItEnemyLetter, -1); CHECK(g_enUi.view[0].letter == 'Z'); EnemyChange(kItEnemyShow, 1); CHECK(!g_enUi.view[0].letter && (Chrs() == V{12}) && Text(kItEnemyShow) == "  List: < Favorites (1) >");  // no Z here: all letters
    EnemyChange(kItEnemyShow, 0); CHECK(Text(kItEnemyShow) == "  List: < Humans and skeletons (0) >");
    EnemyChange(kItEnemyShow, 1); CHECK(Chrs().size() == 6); EnemyChange(kItEnemyShow, 1); CHECK(Chrs().empty() && Text(kItEnemyShow) == "  List: < Soul core yokai (0) >"); EnemyChange(kItEnemyShow, 1); CHECK(!g_enUi.view[0].show);
    { trp::Enemy e; for (const char* n : {"Takeda Soldier", "Skeleton Warrior", "Ninja", "Onmyo Mage"}) { e.name = n; CHECK(trp::EnemyPerson(e)); } for (const char* n : {"Ninja Yoki", "Gaki", "Wild Dog"}) { e.name = n; CHECK(!trp::EnemyPerson(e)); } e.flags = 3 << EN_F_WEAPON; CHECK(trp::EnemyPerson(e));
      for (int fl : {0, (int)EN_F_CORE, 3 << EN_F_WEAPON, EN_F_CORE | 3 << EN_F_WEAPON}) { e.flags = fl; CHECK(trp::EnemyShown(e, trp::EN_SHOW_PEOPLE, false) + trp::EnemyShown(e, trp::EN_SHOW_YOKAI, false) + trp::EnemyShown(e, trp::EN_SHOW_CORE, false) == 1); } }
    // favorites: the rest of the list stays, both ways round
    CHECK(EnemyFav(kItEnemy + 4, 1) && !strcmp(g_msg, "Zombie is a favorite.") && (g_favs == S{"12", "D7F16", "E-12", "E-14"}));
    CHECK((Chrs() == V{12, 14, 16, 15, 10, 13}) && (Chrs(true) == V{17, 11}) && EnemyFav(kItEnemy + 1, 1) && (Chrs(true) == V{11, 17}) && EnemyFav(kItEnemy + 1, -1));
    CHECK(EnemyFav(kItEnemy + 2, -1) && (g_favs == S{"12", "D7F16", "E-14"}) && !EnemyFav(kItEnemy + 2, 0) && !EnemyFav(kItEnemyShow, 1));
    g_saveFails = true; EnemyFav(kItEnemy + 2, 1); CHECK(strstr(g_msg, "could not be saved")); g_saveFails = false; EnemyFav(kItEnemy + 2, -1);
    // adding
    CHECK(EnemyChange(kItEnemy + 1, 0) && g_asked == 1 && g_askedSlot == 1 && g_toast == "Loading Yamagata Masakage..."); g_asked = -1;
    CHECK(!EnemyChange(kItEnemy + 1, 1) && g_asked == -1);  // Left / Right never add
    g_rc = -1; CHECK(!EnemyChange(kItEnemy + 0, 0) && strstr(g_msg, "AddRegularEnemies = 1") && g_toast.rfind("Gaki 1 (health 1000) not added. Adding regular", 0) == 0); g_rc = -2; CHECK(!EnemyChange(kItEnemy + 4, 0) && strstr(g_msg, "cannot load"));
    g_rc = 0; CHECK(!EnemyChange(kItEnemy + 0, 0) && strstr(g_msg, "Busy")); g_rc = -4; CHECK(!EnemyChange(kItEnemy + 1, 0) && strstr(g_msg, "co-op")); g_rc = -5; CHECK(!EnemyChange(kItEnemy + 1, 0) && strstr(g_msg, "Cannot tell")); g_rc = 0; g_free = -1; g_asked = -1; CHECK(!EnemyChange(kItEnemy + 0, 0) && g_asked == -1); g_free = 1;
    g_toast = ""; EnemyNotes(); CHECK(g_toast.empty()); g_note = "Gaki: did not load"; EnemyNotes(); CHECK(g_toast == "Gaki: did not load");
    // a new mark shows without a new read
    { const int o = g_opens; g_fake[0].flags = EN_F_WORKS; ++g_ver; Items(); CHECK(Text(kItEnemy + 0) == "  Gaki 1 (health 1000)   worked before" && g_opens == o); }
    // the real shape: one name many times. Soul core forms last, then weapon, health, id; every label is its own and fits a row with its mark
    { const int save = g_regular; g_regular = 1; const int spear = 3 << EN_F_WEAPON, axe = 4 << EN_F_WEAPON;
      g_fake = {{9, EN_F_CORE, "Takeda Soldier", 500}, {8, axe, "Takeda Soldier", 1900}, {7, spear, "Takeda Soldier", 1900}, {6, spear, "Takeda Soldier", 1000}, {5, 0, "Takeda Soldier", 480}, {4, 0, "Takeda Soldier", 480}, {3, 0, "Ninken", 700}};
      EnemyOpened(false); while (g_enUi.view[0].show) EnemyChange(kItEnemyShow, 1); CHECK((Chrs() == V{3, 4, 5, 6, 7, 8, 9}));
      CHECK(Text(kItEnemy + 6) == "  Ninken" && Text(kItEnemy + 5) == "  Takeda Soldier 1 (health 480)" && Text(kItEnemy + 4) == "  Takeda Soldier 2 (health 480)" && Text(kItEnemy + 2) == "  Takeda Soldier 4 (spear, health 1900)");
      CHECK(Text(kItEnemy + 1) == "  Takeda Soldier 5 (axe, health 1900)" && Text(kItEnemy) == "  Takeda Soldier 6 (soul core, health 500)");
      trp::Enemy e; e.name = std::string(EN_NAME - 1, 'W'); e.nr = 999; e.hp = 4294967295u; e.flags = EN_F_CORE | 9 << EN_F_WEAPON; char b[128]; trp::EnemyLabel(e, b, sizeof b); CHECK(strlen(b) < sizeof b && b[strlen(b) - 1] == ')');
      g_regular = save; }
    // a long list: 20 a page, never more than the page kit's 28 rows with Back, and every enemy is on exactly one page
    g_fake.clear(); for (unsigned i = 0; i < 1022; ++i) { char b[32]; snprintf(b, sizeof b, "Oni %04u", i); g_fake.push_back({1000 + i, 0, b}); }
    EnemyOpened(false); std::set<unsigned> seen; size_t most = 0;
    Items(); CHECK(Text(kItEnemyPage) == "  Page: < 1 of 52 >");
    for (int p = 0; p < 52; ++p) { most = most < Items().size() ? Items().size() : most; for (unsigned x : Chrs()) CHECK(seen.insert(x).second); EnemyChange(kItEnemyPage, 1); }
    CHECK(seen.size() == 1022 && most == (g_regular ? 25u : 23u) && g_enUi.view[0].page == 0); EnemyChange(kItEnemyPage, -1); CHECK(g_enUi.view[0].page == 51 && Chrs().size() == 2);
    EnemyFav(kItEnemy + 1021, 1); CHECK(g_enUi.view[0].page == 0 && Chrs()[0] == 2021);  // the page follows the enemy to the top
    // a regular enemy comes as what it is, a boss by its letter, a training partner too
    { const int save = g_regular; g_regular = 1; g_fake = {{10, 0, "Gaki"}, {11, EN_F_BOSS, "Enra"}}; EnemyOpened(false); while (g_enUi.view[0].show) EnemyChange(kItEnemyShow, 1); g_rc = 1; g_free = 1; g_asked = g_spawned = -1;
      CHECK(Items(true).size() == 3 && Items().size() == 5 && Text(kItEnemyAs) == "  They come as: < normal enemies >" && Text(kItEnemyCount) == "  How many at once: < 1 >");
      EnemyChange(kItEnemyCount, -1); CHECK(g_enUi.count == 5); EnemyChange(kItEnemyCount, 1); EnemyChange(kItEnemyCount, 0); EnemyChange(kItEnemyCount, 1); CHECK(g_enUi.count == 3);
      g_free = -1; CHECK(EnemyChange(kItEnemy, 0) && g_spawned == 0 && g_spawnN == 3 && g_asked == -1); g_free = 1;   // every letter taken does not matter
      CHECK(EnemyChange(kItEnemy + 1, 0) && g_asked == 1); g_asked = g_spawned = -1;
      EnemyChange(kItEnemyAs, 1); CHECK(Items().size() == 4 && EnemyChange(kItEnemy, 0) && g_asked == 0 && g_spawned == -1); EnemyChange(kItEnemyAs, 1);
      g_added = 2; CHECK(Items(true).size() == 3 && Items().size() == 6 && Text(kItEnemyClear) == "  Remove spawned enemies (2)"); EnemyChange(kItEnemyClear, 1); CHECK(!g_cleared); EnemyChange(kItEnemyClear, 0); CHECK(g_cleared == 1); g_added = 0;
      for (int item : {kItEnemyAs, kItEnemyCount, kItEnemyClear}) CHECK(strlen(EnemyFooter(item)) < 160 && !strcmp(EnemyGroup(item), "Spawning"));
      g_enUi.count = 1; g_regular = save; }
    // no table / no readable name / the menu came back on this page after a restart
    g_fake.clear(); g_found = -1; EnemyOpened(false); CHECK(Items().size() == 2 && strstr(EnemyFooter(kItEnemyShow), "not found"));
    g_found = 0; EnemyOpened(false); CHECK(strstr(EnemyFooter(kItEnemyShow), "Latin")); g_found = -2;
    g_enUi = EnemyUi(); { const int o = g_opens; Items(); Items(); CHECK(g_opens == o + 1); }
    for (int item : {kItEnemyOpen, kItEnemyShow, kItEnemyLetter, kItEnemyPage, kItEnemy}) for (int r = 0; r < 2; ++r) { g_regular = r; const char* f = EnemyFooter(item); CHECK(f && strlen(f) < 160); }
    CHECK(!EnemyFooter(7) && !EnemyGroup(7) && !strcmp(EnemyGroup(kItEnemy), "Regular enemies") && !strcmp(EnemyGroup(kItEnemyPage), "Filter"));
    printf("enemy_page_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
