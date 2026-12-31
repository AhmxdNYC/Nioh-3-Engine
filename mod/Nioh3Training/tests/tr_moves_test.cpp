// tr_moves_test.cpp - the moves on a boss's page: only what his AI starts, 'Moves of' by his state, what a pick asks for, and the key that opens the page.
// The real pages (training/menu/training_pages.cpp) drawn and driven as the menu does it; training.c is stubs.
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 tests/tr_moves_test.cpp -o build/tr_moves_test.exe
#include "../../training/menu/training_pages.cpp"
static int g_fail;
#define EXPECT(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static const uint32_t kChr = 4242;
static uint32_t g_chr = kChr, g_rep;
static MstRow g_known[8];
static uint32_t g_knownChr = kChr; static int g_combo; static const char* const kHeadName = "6-hit fire combo (2 + 2 + 2)";
static int g_knownN, g_act, g_want = -9, g_take, g_key;
extern "C" {
void TrPagesLog(const char*, ...) {}
int TrPagesMissionEra(uint32_t) { return -1; }
int TrPagesBlockChr(uint32_t) { return 0; }
int TrPagesOwnsDlc(int) { return 1; }
int TrPagesSummonState(void) { return 1; }
const char* TrPagesSummonGate(void) { return nullptr; }
int TrPagesStuckArena(void) { return 0; }
int TrPagesGateTake(void) { return 0; }
int TrPagesGateAgain(void) { return 0; }
int TrPagesWon(void) { return 0; }
int TrPagesPracticeBlock(void) { return 0; }
void TrPagesEndStuck(void) {}
int TrPagesDojoGet(int) { return 0; }
int TrPagesDojoSet(int, int) { return 0; }
int TrPagesRhythmState(void) { return 1; }
int TrPagesRhythmSend(const N3RushCfg*) { return 0; }
int TrPagesRhythmCfg(int what, int) { return what; }
int TrPagesEnemyOpen(void) { return 0; }
int TrPagesEnemyVersion(void) { return 0; }
int TrPagesEnemyRegular(void) { return 0; }
unsigned TrPagesEnemyRow(int, char*, int, int*, unsigned*) { return 0; }
int TrPagesEnemySummon(int, int) { return 0; }
int TrPagesEnemyNote(char*, int) { return 0; }
int TrPagesMoveRows(uint32_t chr, MstRow* out, int cap) { int n = 0; for (; chr == g_knownChr && n < g_knownN && n < cap; ++n) out[n] = g_known[n]; return n; }
int TrPagesMoveMatch(uint32_t, int want) { g_want = want; return g_act; }
int TrPagesMovesTake(void) { const int t = g_take; g_take = 0; return t; }
int TrPagesMovesKey(int on) { if (on >= 0) g_key = on; return g_key; }
#define EXPORT __declspec(dllexport)
EXPORT uint32_t Nioh3Training_SlotChr(int s) { return s == 1 ? g_chr : 0; }
EXPORT int Nioh3Training_GetMoveAllowed(uint32_t, uint32_t) { return 1; }
EXPORT int Nioh3Training_SetMoveAllowed(uint32_t, uint32_t, int, int) { return 1; }
EXPORT uint32_t Nioh3Training_GetMoveRepeat(uint32_t) { return g_rep; }
EXPORT int Nioh3Training_SetMoveRepeat(uint32_t, uint32_t id, int on) { g_rep = on ? id : 0; g_combo = 0; return 1; }
static int g_refuse;
EXPORT int Nioh3Training_SetRepeatCombo(uint32_t chr, int k) { const BossCombo* c = BossComboAt(chr, k); if (g_refuse || !c || c->ids[0] != g_rep) return g_refuse; g_combo = k + 1; return c->n; }
EXPORT int Nioh3Training_GetRepeatCombo(uint32_t chr, char* o, int cap) { const BossCombo* c = g_combo ? BossComboAt(chr, g_combo - 1) : nullptr; snprintf(o, cap, "%s", c ? c->name : ""); return c ? c->n : 0; }
}
static N3PageRow g_line[pk::kMaxRows];
static char g_foot[240];
static int Draw() { memset(g_line, 0, sizeof g_line); return pk::Fill(g_line, pk::kMaxRows, g_foot, sizeof g_foot); }
static int Lines(const char* text) { int hits = 0; for (int i = 0, n = Draw(); i < n; ++i) hits += strstr(g_line[i].text, text) != nullptr; return hits; }
static bool Go(int item) { int* it; const int n = pk::detail::Items(it); for (int i = 0; i < n; ++i) if (it[i] == item) { pk::Sel() = i; Draw(); return true; } return false; }
static int Row0(uint32_t id) { return kItMoveBase + N3MoveFind(kChr, id); }
static void Know(uint32_t id, int script, int phase, uint32_t n, uint32_t d, uint32_t l, const char* name) {
    MstRow& r = g_known[g_knownN++]; r = {}; r.chr = kChr; r.id = id; r.script = (uint8_t)script; r.phase = (uint8_t)phase; r.shipped[0] = n; r.seen[1] = d; r.shipped[2] = l; snprintf(r.name, sizeof r.name, "%s", name);
}
static void Fresh() { MstView& v = const_cast<MstView&>(MstOf(kChr)); v.at = 0; }  // the table is read again every second

int main() {
    static Nioh3CoreApi core{};
    core.version = 4; core.size = sizeof core;
    core.svc_get = [](const char*, uint32_t, uint32_t*) -> const void* { return nullptr; };
    core.ctx_get = [](const char*, int64_t def) { return def; };
    pk::detail::S().core = &core; pk::detail::S().pages = &kPages;
    static AmMove m[6]{};
    for (int i = 0; i < 6; ++i) { m[i].id = (uint16_t)(0x4E20 + i); m[i].kind = 'A'; m[i].attack = 1; m[i].block = 1; m[i].fact = 1; m[i].hits = 1; m[i].motion = 100 + i; }
    N3CatMerge(kChr, m, 6, "Test Boss");
    const int group = kItMoveCatBase - N3MoveCat(&kN3Moves[N3MoveFind(kChr, 0x4E20)]);
    // the key: his page is the whole menu, the cursor on his moves, once
    g_take = 2; pk::detail::OpenTab(0, false);
    EXPECT(pk::Page() == uBoss && g_bossSlot == 1 && Go(group));
    EXPECT(!Go(kItMoveState) && Lines("Moves of:") == 0);  // nothing known of his states: no such row
    EXPECT(MoveCatCount(kChr, kItMoveCatBase - group) == 6);
    // 4E22 is never started by his AI, 4E23 is a layer: not in the list
    Know(0x4E20, 1, 0, 0, 0, 0, ""); Know(0x4E21, 1, 0, 9, 4, 0, "close sweep"); Know(0x4E22, 9, 0, 0, 0, 0, ""); Know(0x4E23, 0, 2, 5, 0, 0, ""); Know(0x4E24, 2, 0, 0, 0, 0, "");
    Fresh();
    EXPECT(MoveCatCount(kChr, kItMoveCatBase - group) == 4);  // 4E25 is in no table: shown
    EXPECT(Go(kItMoveState) && Lines("Moves of: All") == 1);
    EXPECT(!PgAct(kItMoveState) && Lines("Moves of: Normal") == 1 && MoveCatCount(kChr, kItMoveCatBase - group) == 2);
    PgChange(kItMoveState, 1); EXPECT(Lines("Moves of: Dark Realm") == 1 && MoveCatCount(kChr, kItMoveCatBase - group) == 1);
    EXPECT(Go(kItMoveState) && strstr(g_foot, "enters it first"));
    // a pick asks for the state that is chosen, and says what happens
    EXPECT(!PgAct(group) && pk::Page() == uMoveCat && Lines("Dark Realm") >= 1 && Go(Row0(0x4E21)) && !Go(Row0(0x4E20)));
    Go(Row0(0x4E21)); pk::Msg()[0] = 0; Draw();
    EXPECT(strstr(g_foot, "close sweep") && strstr(g_foot, "Seen: 9 normal, 4 Dark Realm.") && strstr(g_foot, "A: repeat"));
    g_act = MST_DO_ENTER | MST_DO_HOLD; EXPECT(!PgAct(Row0(0x4E21)) && g_rep == 0x4E21 && g_want == MST_DARK && strstr(pk::Msg(), "stays in it"));
    g_want = -9; EXPECT(!PgAct(Row0(0x4E21)) && !g_rep && g_want == -9);  // off again asks for nothing
    UiBack();
    PgChange(kItMoveState, 1); EXPECT(Lines("Moves of: Low health") == 1 && MoveCatCount(kChr, kItMoveCatBase - group) == 1);
    PgChange(kItMoveState, 1); EXPECT(g_mstState == MST_ALL);
    PgChange(kItMoveState, -1); EXPECT(g_mstState == MST_LOW);
    g_act = 0; g_mstState = MST_ALL; PgAct(group); EXPECT(!PgAct(Row0(0x4E24)) && g_want == MST_ALL); g_rep = 0; UiBack();
    // one state only: no row, and the choice goes
    g_mstState = MST_NORMAL; g_knownN = 1; Fresh(); EXPECT(!Go(kItMoveState) && !MstChoice(kChr));
    g_mstState = MST_DARK; Fresh(); MstOf(kChr); EXPECT(g_mstState == MST_ALL);
    // B on the page the key opened closes the menu; opened by hand later it starts on its first page
    EXPECT(pk::Page() == uBoss && UiBack());
    pk::detail::OpenTab(0, true); EXPECT(pk::Page() != uBoss);
    // already open when the key asks
    g_uiPages.Reset(); g_uiPages.page = uPracticeHub; g_take = 2; PgTick(); EXPECT(pk::Page() == uBoss);
    // the boss is gone: the page still draws and lets go
    g_chr = 0; EXPECT(Draw() > 0 && Go(kItBack)); g_chr = kChr;
    // the switch of the key: Active bosses, its last option
    g_uiPages.Reset(); g_uiPages.page = uTools; EXPECT(Go(kItMoveKey) && Lines("Quick Move-List Hotkey (Shift+M): OFF") == 1 && strstr(g_foot, "Hotkeys page"));
    EXPECT(!PgAct(kItMoveKey) && g_key == 1 && Lines("Quick Move-List Hotkey (Shift+M): ON") == 1); PgChange(kItMoveKey, -1); EXPECT(!g_key);
    // a boss with a phase of its own name and combos (Rodrigo): "Start: Fire phase now", the state's name, the combos on top of Move chains
    const uint32_t rod = 478923; g_rep = 0; g_act = 0;
    static AmMove rm[3]{};
    const uint16_t rid[3] = {0x55F0, 0x5212, 0x59D9};
    for (int i = 0; i < 3; ++i) { rm[i].id = rid[i]; rm[i].kind = 'A'; rm[i].attack = 1; rm[i].fact = 1; rm[i].hits = 2; rm[i].motion = 200 + i; }
    N3CatMerge(rod, rm, 3, "Rodrigo");
    g_knownN = 0; g_knownChr = g_chr = rod;
    Know(0x55F0, 2, 0, 0, 0, 0, ""); Know(0x5212, 1, 0, 0, 0, 0, ""); Know(0x4E35, 0, 3, 5, 0, 0, "Fire phase");
    for (int i = 0; i < 3; ++i) g_known[i].chr = rod;
    g_uiPages.Reset(); g_uiPages.page = uBoss; g_bossSlot = 1; MstOf(kChr); g_msg[0] = 0;
    EXPECT(Go(kItMstPhase) && Lines("Start: Fire phase now") == 1 && strstr(g_foot, "health stays as it is"));
    g_want = -9; g_act = MST_DO_PHASE; EXPECT(PgAct(kItMstPhase) && g_want == MST_LOW);
    g_act = 0; EXPECT(!PgAct(kItMstPhase) && strstr(pk::Msg(), "already in that phase"));
    g_mstState = MST_LOW; EXPECT(Go(kItMoveState) && Lines("Moves of: Fire phase") == 1);
    EXPECT(ComboCount(rod) == 1); g_mstState = MST_NORMAL; EXPECT(ComboCount(rod) == 1); g_mstState = MST_ALL; EXPECT(ComboCount(rod) == 2);
    const int fire = kItComboBase + 4;
    EXPECT(!strcmp(ComboOf(fire)->name, kHeadName) && Go(kItMoveCatBase - kMcSeq) && !PgAct(kItMoveCatBase - kMcSeq) && Go(fire) && Lines("Repeat OFF") == 2);
    g_act = MST_DO_PHASE; g_want = -9; EXPECT(!PgAct(fire) && g_rep == 0x55F0 && g_combo == 5 && g_want == MST_LOW && strstr(pk::Msg(), "changes phase first") && Lines("Repeat ON") == 1);
    EXPECT(!RepeatIsOne(rod) && ComboHeadMove(rod) && ComboHeadMove(rod)->id == 0x55F0);  // the move alone is not shown as repeating
    EXPECT(!PgAct(fire) && !g_rep && !g_combo && Lines("Repeat ON") == 0);
    PgChange(fire, 1); EXPECT(g_combo == 5); PgChange(fire, -1); EXPECT(!g_combo && !g_rep);
    g_refuse = -2; EXPECT(!PgAct(fire) && !g_rep && strstr(pk::Msg(), "Fight normally")); g_refuse = 0;  // refused: nothing half on
    printf("tr_moves_test: %s\n", g_fail ? "FAILED" : "PASS");
    return g_fail != 0;
}
