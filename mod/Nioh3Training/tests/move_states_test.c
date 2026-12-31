// move_states_test.c - in which state a boss uses a move (training/moves/move_states.h, move_states_game.h) and the key that opens his moves
// (training/boss_ai/boss_moves_key.h), in a stand-in world. No game. Argument: the shipped Nioh3Training_boss_moves.tsv.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/menustate_abi.h"
#define __try if (1)
#define __except(x) else
#define N3T_API static
#define N3T_SLOTS 4
#define KB_MAX 4
#define BV_HP_PCT 2
static DWORD g_now = 100000;
#define GetTickCount() g_now
static char g_dir[MAX_PATH] = "build", g_said[160], g_saved[64], g_page[32];
#define WritePrivateProfileStringA(s, k, v, f) (void)snprintf(g_saved, sizeof g_saved, "%s.%s=%s", s, k, v)
static void Log(const char* f, ...) { (void)f; }
static void TrIniPath(char* p) { *p = 0; }
typedef struct { uint8_t pad[0x110]; float at[4]; uint64_t hp, top; int dark, realm, act, enters; } Actor;
static Actor A[3], P;
static Actor* Act(uint64_t a) { return (Actor*)a; }
static uint64_t g_slot_act[N3T_SLOTS]; static uint32_t g_slot_chr[N3T_SLOTS];
static int SlotAlive(int s) { return g_slot_act[s] && Act(g_slot_act[s])->hp > 0; }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { *c = Act(a)->hp; *m = Act(a)->top; return 1; }
static uint64_t ActorCtrl(uint64_t a) { return a; }
static int PlayerPos(float o[4]) { memcpy(o, P.at, 16); return 1; }
static int GameRead(uint64_t a, void* o, size_t n) { memcpy(o, (void*)a, n); return 1; }
typedef struct { uint32_t chr, id; char kind; } N3Move;
static const N3Move kN3Moves[] = {{7, 0x4E20, 'A'}, {7, 0x4E21, 'A'}, {7, 0x4E22, 'A'}, {7, 0x3FA, 'M'}, {7, 2, 'I'}, {8, 0x4E20, 'A'}};
static int N3MoveFind(uint32_t chr, uint32_t id) { for (int i = 0; i < 6; ++i) if (kN3Moves[i].chr == chr && kN3Moves[i].id == id) return i; return -1; }
static int N3MoveProtected(uint32_t id) { return id == 0 || id == 2; }
#include "../../training/moves/move_states_game.h"
static uint32_t g_rep;
static uint32_t Nioh3Training_GetMoveRepeat(uint32_t chr) { return chr == 7 ? g_rep : 0; }
static int DrIsOn(uint64_t a) { return Act(a)->dark; }
static void DrSet(uint64_t a, int on) { Act(a)->dark = on; ++Act(a)->enters; }
static int AbActorRealm(uint64_t a) { return Act(a)->realm; }
static void DrForceNative(uint64_t a, uint32_t id) { Act(a)->act = (int)id; }
static int Nioh3Training_BossVitalsSet(int s, int what, int v) { (void)what; Act(g_slot_act[s])->hp = Act(g_slot_act[s])->top * (uint64_t)v / 100; return v; }
// ---- the key
static struct { int session; } g_rf; static struct { int active, practice; } g_tr;
static int g_menu, g_online, g_held, g_run, g_closed, g_opens = 1;
static int GateMenuOpen(void) { return g_menu; }
static int CdOnlineRead(void) { return g_online; }
static void BhkSay(const char* f, ...) { va_list v; va_start(v, f); vsnprintf(g_said, sizeof g_said, f, v); va_end(v); }
static int MenuClose(const char* w) { (void)w; ++g_closed; g_menu = 0; return 1; }
static struct { int (*menu_close)(const char*); } g_ef = {MenuClose};
#define N3Ef() (&g_ef)
static int OpenPage(const char* p) { snprintf(g_page, sizeof g_page, "%s", p); if (g_opens) g_menu = 1; return g_opens; }
static N3MenuStateApi g_ms;
#define N3ToolGet(n, v, d) (&g_ms)
#include "../../training/boss_ai/boss_moves_key.h"
static int BrsRun(void) { return g_run; }
static int TrMatchHeld(void) { return g_held; }

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint32_t Seen(uint32_t id, int st) { const int i = MstFind(&g_mst, 7, id); return i < 0 ? 0 : g_mst.r[i].seen[st]; }
static void Load(const char* t, int seen) { char b[1024]; snprintf(b, sizeof b, "%s", t); MstLoadText(&g_mst, b, seen); }
static void Tick(DWORD ms) { g_now += ms; MstTick(); }

static void Table(void) {
    Load("# x\nchr\taction\tscript\tphase\tnormal\tdark_realm\tlow_health\tname\r\n7\t0x4E20\t1\t0\t0\t0\t0\tclose sweep\r\n7\t0x4E21\t2\t0\t0\t0\t0\t\r\n7\t0x4E22\t9\t0\t0\t0\t0\t\r\n"
         "7\t0x4E23\t0\t2\t5\t0\t0\t\r\n7\t0x4E24\t0\t1\t2\t0\t0\troar\r\n7\t0x4E25\tx\t0\t0\t0\t0\t\r\n7\t0x99999\t1\t0\t0\t0\t0\t\r\n7\t0x4E26\t1\t0\n", 0);
    CHECK(g_mst.n == 5);  // the comment, the header and the three broken lines are not in it
    const MstRow* r = g_mst.r;
    CHECK(!strcmp(r[0].name, "close sweep") && !r[1].name[0]);
    CHECK(MstUsedIn(&r[0], MST_NORMAL) && !MstUsedIn(&r[0], MST_DARK) && !MstUsedIn(&r[0], MST_LOW));
    CHECK(MstUsedIn(&r[1], MST_LOW) && !MstUsedIn(&r[1], MST_NORMAL));
    CHECK(!MstHidden(&r[0]) && MstHidden(&r[2]) && MstHidden(&r[3]) && !MstHidden(0));
    Load("7\t0x4E22\t0\t0\t0\t3\t0\t\r\n", 1);  // this player saw him do it: shown, and the shipped facts stay
    CHECK(!MstHidden(&r[2]) && r[2].script == MST_SCRIPT_NEVER && MstUsedIn(&r[2], MST_DARK) && MstCount(&r[2], MST_DARK) == 3);
    CHECK(MstPhaseAction(&g_mst, 7) == 0x4E24 && MstPhaseAction(&g_mst, 8) == 0);
}
static void Plans(void) {
    const int L = MST_NOW_LIVE, D = MST_NOW_DARK | MST_NOW_REALM;
    CHECK(MstPlan(0, MST_DARK) == 0 && MstPlan(L, MST_ALL) == 0 && MstPlan(L, MST_NORMAL) == 0);
    CHECK(MstPlan(L | D, MST_ALL) == MST_DO_HOLD && MstPlan(L | D, MST_DARK) == MST_DO_HOLD);
    CHECK(MstPlan(L | MST_NOW_REALM, MST_DARK) == (MST_DO_ENTER | MST_DO_HOLD) && MstPlan(L, MST_DARK) == MST_DO_NO_REALM);
    CHECK(MstPlan(L, MST_LOW) == MST_DO_LOW && MstPlan(L | MST_NOW_PHASE, MST_LOW) == (MST_DO_LOW | MST_DO_PHASE) && MstPlan(L | MST_NOW_LOW, MST_LOW) == 0);
    CHECK(MstPlan(L | D | MST_NOW_PHASE, MST_LOW) == (MST_DO_HOLD | MST_DO_LOW | MST_DO_PHASE));  // his change of phase must not cost him the realm
}
static void Fire(void) {  // a phase that comes at any health (Rodrigo): only his own move, his health stays
    const int L = MST_NOW_LIVE, F = MST_NOW_PHASE | MST_NOW_FREE;
    CHECK(MstPlan(L | F, MST_LOW) == MST_DO_PHASE && MstPlan(L | F | MST_NOW_LOW, MST_LOW) == 0 && MstPlan(L | F, MST_ALL) == 0);
    memset(&g_mst, 0, sizeof g_mst);
    Load("7\t0x4E20\t2\t4\t0\t0\t0\tblast\r\n7\t0x4E22\t0\t3\t5\t0\t0\tFire phase\r\n7\t0x4E25\t0\t5\t5\t0\t0\t\r\n", 0);
    CHECK(MstIsAttack(7, 0x4E20) && !MstIsAttack(7, 0x4E22) && !MstIsAttack(8, 0x4E20) && !g_mst.r[2].phase && !MstHidden(&g_mst.r[0]));
    Actor* b = &A[2]; b->hp = b->top = 1000; g_slot_act[2] = (uint64_t)b; g_slot_chr[2] = 7;
    CHECK(MstPhaseAction(&g_mst, 7) == 0x4E22 && MstNow((uint64_t)b, 7) == (L | F));
    b->hp = 100; CHECK(MstNow((uint64_t)b, 7) == (L | F));  // low health is not that phase
    b->hp = 800; g_mst_ask = (LONG64)7 << 8 | MstPlan(MstNow((uint64_t)b, 7), MST_LOW); Tick(10); CHECK(b->act == 0x4E22 && b->hp == 800);
    MstSee(2, (uint64_t)b, 7, 0x4E22); CHECK(MstNow((uint64_t)b, 7) == (L | F | MST_NOW_LOW));
    g_slot_act[2] = 0; memset(&g_mst, 0, sizeof g_mst); memset(g_mst_life, 0, sizeof g_mst_life); memset(b, 0, sizeof *b);
}
static void Counts(void) {
    for (int i = 0; i < 3; ++i) { A[i].hp = A[i].top = 1000; }
    A[0].realm = 1;
    g_slot_act[0] = (uint64_t)&A[0]; g_slot_chr[0] = 7; g_slot_act[1] = (uint64_t)&A[1]; g_slot_chr[1] = 8;
    const uint64_t a = (uint64_t)&A[0], b = (uint64_t)&A[1];
    MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_NORMAL) == 1);
    MstSee(0, a, 7, 0x3FA); MstSee(0, a, 7, 2); MstSee(0, a, 7, 0x5000); CHECK(!Seen(0x3FA, 0) && !Seen(2, 0) && !Seen(0x5000, 0));  // steps, idle, not in his list
    A[0].dark = 1; MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_DARK) == 1);
    g_rep = 0x4E20; MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_DARK) == 1); g_rep = 0;  // ours, not his AI's
    A[0].hp = 100; MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_DARK) == 2);  // he has a phase change: health alone says nothing
    CHECK(g_mst.r[MstFind(&g_mst, 7, 0x4E24)].phase == MST_PHASE_CHANGE);
    g_mst_life[0].phase = 1; MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_LOW) == 1);
    MstFresh(a); MstSee(0, a, 7, 0x4E20); CHECK(Seen(0x4E20, MST_DARK) == 3);  // Boss instant reset: his first phase again
    A[1].hp = 340; MstSee(1, b, 8, 0x4E20); CHECK(g_mst.r[MstFind(&g_mst, 8, 0x4E20)].seen[MST_LOW] == 1);  // no phase change known: a third of his health
    A[1].hp = 341; MstSee(1, b, 8, 0x4E20); CHECK(g_mst.r[MstFind(&g_mst, 8, 0x4E20)].seen[MST_NORMAL] == 1);
    A[0].hp = A[1].hp = 1000; A[0].dark = 0;
}
static void Match(void) {
    Actor* b = &A[0];
    Tick(200); CHECK(g_mst_now[0] == (MST_NOW_LIVE | MST_NOW_REALM | MST_NOW_PHASE) && g_mst_now[1] == MST_NOW_LIVE && !g_mst_now[2]);
    g_rep = 0x4E20; b->enters = 0;
    g_mst_ask = (LONG64)7 << 8 | MST_DO_ENTER | MST_DO_HOLD; Tick(10);
    CHECK(b->dark && b->enters == 1 && !A[1].dark && b->hp == 1000);
    Tick(2000); CHECK(b->enters == 1);  // still in it: nothing to do
    b->dark = 0; Tick(100); CHECK(!b->dark); Tick(1600); CHECK(b->dark && b->enters == 2);  // it ended during the repeat: entered again
    g_rep = 0; b->dark = 0; Tick(1600); Tick(1600); CHECK(!b->dark && !g_mst_hold.chr);  // the repeat is off: his own again
    g_rep = 0x4E20; g_mst_ask = (LONG64)7 << 8 | MST_DO_LOW | MST_DO_PHASE; Tick(10);
    CHECK(b->hp == 330 && b->act == 0x4E24 && !b->dark);
    b->hp = 100; g_mst_ask = (LONG64)7 << 8 | MST_DO_LOW; Tick(10); CHECK(b->hp == 100);  // never healed for it
    g_mst_ask = (LONG64)7 << 8 | MST_DO_HOLD; Tick(10); CHECK(g_mst_hold.chr == 7);
    b->hp = 0; Tick(1600); Tick(1600); CHECK(!g_mst_hold.chr && !b->dark);  // dead
    b->hp = 1000; g_rep = 0;
}
static void SaveIt(void) {
    CreateDirectoryA("build", 0);
    DeleteFileA("build/Nioh3Training_seen_moves.tsv");
    for (int i = 0; i < 200 && g_mst_saving; ++i) Sleep(10);  // the save of an earlier check
    const uint32_t dark = Seen(0x4E20, MST_DARK);
    MstSee(0, (uint64_t)&A[0], 7, 0x4E20); Tick(MST_SAVE_MS);
    for (int i = 0; i < 200 && g_mst_saving; ++i) Sleep(10);
    CHECK(!g_mst_saving && !g_mst_dirty);
    memset(&g_mst, 0, sizeof g_mst);
    CHECK(MstLoadFile("Nioh3Training_seen_moves.tsv", 1) == 3 && Seen(0x4E20, MST_DARK) == dark && Seen(0x4E22, MST_DARK) == 3);
    CHECK(!g_mst.r[0].script && !g_mst.r[0].shipped[0]);  // only what was seen is in it
    DeleteFileA("build/Nioh3Training_seen_moves.tsv");
}
static void Key(void) {
    g_ms.hdr.size = sizeof g_ms; g_ms.hdr.version = 7; g_ms.open_page = OpenPage;
    A[0].at[0] = 900; A[1].at[0] = 300; g_menu = 0;
    MlkPress(); CHECK(g_menu && !strcmp(g_page, "page.Training") && MlkTake() == 2 && MlkTake() == 0);  // the nearer one, once
    CHECK(MlkOurs()); MlkPress(); CHECK(g_closed == 1 && !g_menu && !MlkOurs());  // again: closed
    g_menu = 1; MlkPress(); CHECK(g_closed == 1 && g_menu); g_menu = 0;  // a menu opened by hand stays
    MlkPress(); g_menu = 0; g_now += 3000; CHECK(!MlkOurs() && !MlkTake());
    A[1].hp = 0; MlkPress(); CHECK(MlkTake() == 1); g_menu = 0; g_mlk_open = 0;
#define NO(set, text) set; g_said[0] = 0; MlkPress(); CHECK(!g_menu && strstr(g_said, text) && !MlkTake())
    NO(g_online = 1, "online"); g_tr.active = g_tr.practice = 1; MlkPress(); CHECK(g_menu); g_menu = g_mlk_open = 0; g_online = 0; MlkTake();
    NO(g_tr.practice = 0, "not in a Boss Rush"); g_tr.active = 0;
    NO(g_rf.session = 1, "Boss Rush"); g_rf.session = 0; NO(g_held = 1, "Boss Rush"); g_held = 0; NO(g_run = 1, "not in a Boss Rush run"); g_run = 0;
    NO(g_opens = 0, "cannot open"); g_opens = 1;
    A[0].hp = 0; NO((void)0, "no boss here");
    CHECK(MlkSet(1) == 1 && !strcmp(g_saved, "Practice.MoveListKey=1") && MlkSet(0) == 0 && !strcmp(g_saved, "Practice.MoveListKey=0"));
}
static void Shipped(const char* path) {
    FILE* f = fopen(path, "rb"); CHECK(f != 0); if (!f) return;
    static char t[512 * 1024]; t[fread(t, 1, sizeof t - 1, f)] = 0; fclose(f);
    int lines = 0; for (const char* p = t; *p; ++p) lines += *p == '\n';
    memset(&g_mst, 0, sizeof g_mst);
    const int n = MstLoadText(&g_mst, t, 0);
    CHECK(n == lines - 2 && n == g_mst.n && n < 3000);  // all but the comment and the header, no move twice, room for what the player sees
    CHECK(MstPhaseAction(&g_mst, 810814) != 0);  // Demon of Pride
    // Rodrigo: his fire phase, its moves, and the attacks the game files as movement
    const uint32_t R = 478923; const int c = MstFind(&g_mst, R, MstPhaseAction(&g_mst, R));
    CHECK(c >= 0 && g_mst.r[c].id == 0x4E35 && g_mst.r[c].phase == MST_PHASE_FREE && !strcmp(g_mst.r[c].name, "Fire phase"));
    static const uint16_t fire[] = {0x55F0, 0x5604, 0x5607, 0x59D8, 0x59D9, 0x61A8, 0x1911, 0x5726}, sword[] = {0x5208, 0x5212, 0x521C};
    for (int i = 0; i < 8; ++i) { const int k = MstFind(&g_mst, R, fire[i]); CHECK(k >= 0 && MstUsedIn(&g_mst.r[k], MST_LOW) && !MstUsedIn(&g_mst.r[k], MST_NORMAL)); }
    for (int i = 0; i < 3; ++i) { const int k = MstFind(&g_mst, R, sword[i]); CHECK(k >= 0 && MstUsedIn(&g_mst.r[k], MST_NORMAL) && !MstUsedIn(&g_mst.r[k], MST_LOW)); }
    CHECK(MstIsAttack(R, 0x59D9) && MstIsAttack(R, 0x59D8) && MstIsAttack(R, 0x5604) && !MstIsAttack(R, 0x5208));
}
int main(int argc, char** argv) {
    Fire(); Table(); Plans(); Counts(); Match(); SaveIt(); Key();
    if (argc > 1) Shipped(argv[1]);
    printf("move_states_test: %s\n", fails ? "FAILED" : "PASS");
    return fails != 0;
}
