// enemy_list_test.c - training/enemies: the pure list on made-up tables (both row sizes, damaged, missing, unreadable names), then the REAL
// enemy_game.h (page read, marks file, summon steps) on a made-up GameData, resource manager and boss letters.
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"
#include "../../common/chr_names.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- the game: GameData with the character table in slot 0x38, two other tables in front of and behind it ----
#define ROWS 60
static uint8_t g_tab[8 + ROWS * 0x39C], g_other[8 + 4 * 0x39C]; static uint64_t g_wrap, g_owrap, g_gd[0x200], g_gdp;
static uint32_t g_stride; static int g_reads, g_texts;
static void P32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
static uint8_t* RowAt(int i) { return g_tab + 8 + (size_t)i * g_stride; }
static void Put(int i, uint32_t id, uint32_t nid) { P32(RowAt(i) + 0x64, id); P32(RowAt(i) + 0xA0, nid); P32(RowAt(i) + 0x18, 1000); P32(RowAt(i) + 0x248, 0xA237C8AA); RowAt(i)[0x78] = 0; }
#define NID(k) (0x400000u + (k))
static const wchar_t* const kText[] = {L"", L"Yamagata Masakage", L"Hino-enma", L"Gaki", L"gaki", L"Ōdachi ^00~x~Samurai", L"\x9B3C", L"Takeda Shingen", L"Zombie", L"??? ??", L"Enemy A"};
static const wchar_t* GameText(uint32_t nid) { ++g_texts; if (nid == 0x1C00005u) return L"An item text"; const uint32_t k = nid - 0x400000u; return k == 99 ? (const wchar_t*)(uintptr_t)8 : k < 11 ? kText[k] : 0; }
static void World(uint32_t stride, uint32_t known) {
    memset(g_tab, 0, sizeof g_tab); memset(g_gd, 0, sizeof g_gd); g_stride = stride;
    P32(g_tab, SCN_MAGIC); P32(g_tab + 4, 11);
    Put(0, 500, NID(2)); Put(1, 501, NID(3)); Put(2, 502, NID(4)); Put(3, known, NID(known == 42450u ? 7 : 1)); Put(4, 503, NID(5)); Put(5, 504, NID(6));
    Put(6, 505, 0x1C00005u); Put(7, 0, NID(2)); Put(8, 501, NID(8)); Put(9, 506, NID(99)); Put(10, 507, NID(8)); RowAt(10)[0x78] = 0x13;
    P32(g_other, SCN_MAGIC); P32(g_other + 4, 4); P32(g_other + 8 + 0x64, known); P32(g_other + 8 + 0xA0, 0x1C00005u);  // right id, no name
    g_wrap = (uint64_t)(uintptr_t)g_tab; g_owrap = (uint64_t)(uintptr_t)g_other;
    g_gd[0x20 / 8] = (uint64_t)(uintptr_t)&g_owrap; g_gd[0x38 / 8] = (uint64_t)(uintptr_t)&g_wrap; g_gd[0x40 / 8] = (uint64_t)(uintptr_t)&g_owrap; g_gd[0x28 / 8] = 0x1234;
    g_gdp = (uint64_t)(uintptr_t)g_gd;
}
// ---- what training.c gives the header ----
#define N3T_SLOTS 3
#define MAXSP 32
#define POOLMAX 8
static char g_log[16][512]; static int g_nlog;
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_log[g_nlog++ & 15], sizeof g_log[0], f, a); va_end(a); }
static int Logged(const char* s) { for (int i = 0; i < 16; ++i) if (strstr(g_log[i], s)) return 1; return 0; }
static DWORD g_clock = 1000;
#define GetTickCount() (g_clock)
static uintptr_t B; static int g_noGd;
static uintptr_t Grva(uint32_t r) { return r == 0x45B9E30 ? (g_noGd ? 0 : 1) : r == 0x5A4B04 ? (uintptr_t)GameText - B : 0; }
static int GrRd64(uintptr_t r, uint64_t* o) { ++g_reads; if (r != 1) return 0; *o = g_gdp; return 1; }
static int GameRead(uint64_t a, void* o, size_t n) { ++g_reads; __try { memcpy(o, (const void*)(uintptr_t)a, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static char g_dir[MAX_PATH];
static struct { uint32_t chr; } g_rows[1], g_sum[1]; static int g_nrows, g_nsum;
static int BName(uint32_t chr, uint32_t f, char* o, int cap) { (void)f; snprintf(o, (size_t)cap, "x"); return chr == 500; }
static N3BossesApi g_bs; static int g_noTool;
static const void* FakeTool(void) { g_bs.hdr.size = sizeof g_bs; g_bs.hdr.version = N3_BOSSES_VERSION; g_bs.name = BName; return g_noTool ? 0 : &g_bs; }
// the summon service's enemy queue, as far as 'Spawn an enemy here' uses it
static N3SummonApi g_sm; static int g_noSm, g_qRc = 1, g_qn, g_qcalls, g_alive, g_wait, g_removed, g_state = N3_BS_LOADING, g_why; static N3EnemyReq g_q[8];
static int SmQ(const N3EnemyReq* r, int n, int* ids) { ++g_qcalls; if (!g_qRc) return 0; for (int i = 0; i < n; ++i) { g_q[i] = r[i]; ids[i] = 10 + i; } g_qn = n; g_wait += n; return n; }
static int SmG(const char* o, uint32_t g, N3EnemyGroup* e) { if (strcmp(o, "Training") || g != 1) return 0; e->alive = g_alive; e->waiting = g_wait; return 1; }
static int SmR(const char* o, uint32_t g) { if (strcmp(o, "Training") || g != 1) return 0; const int n = g_alive + g_wait; g_alive = g_wait = 0; ++g_removed; return n; }
static int SmI(int id, N3EnemyInfo* e) { e->id = id; e->state = g_state; e->why = g_why; e->chr = 503; return 1; }
static int SmW(char* o, int cap) { return snprintf(o, (size_t)cap, "full"); }
static const void* FakeSummon(void) { g_sm.hdr.size = sizeof g_sm; g_sm.hdr.version = N3_SUMMON_VERSION; g_sm.caps = N3_SUMMON_CAP_ENEMY; g_sm.enemy_queue = SmQ; g_sm.enemy_group = SmG; g_sm.enemy_group_remove = SmR; g_sm.enemy_info = SmI; g_sm.last_why = SmW; return g_noSm ? 0 : &g_sm; }
#define N3ToolGet(name, ver, dll) (strcmp(name, N3_SUMMON_SVC) ? FakeTool() : FakeSummon())
// flat ground at height 0, or none
typedef struct { int x; } GrPat; static int g_noRay, g_flat = 1;
static int GrParse(const char* s, GrPat* p) { (void)s; (void)p; return 1; }
static uint8_t g_code[64]; static uint64_t g_world = 1;
static int GrScan(const GrPat* p, const uint8_t** at) { (void)p; *at = g_code; return g_noRay ? 0 : 1; }
static uint64_t FlatRay(uint64_t c, const float* a, const float* b, float* h, float* n, uint64_t m, uint8_t o, uint64_t z) { (void)c; (void)m; (void)o; (void)z; if (!g_flat || !(a[1] > 0 && b[1] < 0)) return 0; h[0] = a[0]; h[1] = 0; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }
static float CamYawDeg(void) { return 0; } static void FwdVec(float y, float* dx, float* dz) { (void)y; *dx = 0; *dz = 1; }
static int PlayerPos(float* p) { p[0] = 1000; p[1] = 0; p[2] = 2000; p[3] = 1; return 1; }
static struct { uint32_t chr; int refs; } g_pool[POOLMAX];
static void PoolAdd(uint32_t chr) { for (int i = 0; i < POOLMAX; ++i) if (!g_pool[i].chr || g_pool[i].chr == chr) { g_pool[i].chr = chr; ++g_pool[i].refs; return; } }
static int g_req, g_rel, g_loaded, g_boom; static uint32_t g_reqChr;
static void ResRequest(uint32_t c) { if (g_boom) *(volatile int*)8 = 1; ++g_req; g_reqChr = c; }
static void ResRelease(uint32_t c) { (void)c; ++g_rel; }
static int ResReady(uint32_t c) { (void)c; return g_loaded; }
static uint64_t ResEntry(uint32_t c) { (void)c; return 0; }
static uint8_t g_gs[4]; static const uint8_t* GameState(void) { return g_gs; }
static volatile LONG g_rq_op; static struct { int active; } g_sp; static int g_nsp, g_dlc, g_sumRc = 1, g_sums, g_sumSlot; static uint32_t g_sumChr;
static uint64_t g_slot_act[N3T_SLOTS]; static uint32_t g_slot_chr[N3T_SLOTS]; static struct { int phase; } g_sph[N3T_SLOTS];  // phase: its AI is held
static int SlotAlive(int s) { return s >= 0 && s < N3T_SLOTS && g_slot_act[s] != 0; }
static int SlotFree(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (!SlotAlive(s)) return s; return -1; }
static int SpLive(void) { return g_nsp; }
static int TrDlcBlockChr(uint32_t c) { (void)c; return g_dlc; }
static int N3ChrDlcBlock(uint32_t c) { (void)c; return g_dlc; }
static int Nioh3Training_SummonSlotChr(int s, uint32_t c) { ++g_sums; g_sumSlot = s; g_sumChr = c; if (g_sumRc) g_rq_op = 1; return g_sumRc; }
static float g_act[0x140]; static int g_dead, g_hurt; static uint64_t g_hm = 900;
static int ActorDeadNow(uint64_t a, int* d, uint64_t* c, uint64_t* m) { (void)a; *d = g_dead; *c = g_dead ? 0 : g_hm - (g_hm ? (uint64_t)g_hurt : 0); *m = g_hm; return *d || (*m && !*c); }
static int ActorTeam(uint64_t a) { return a != 1; }
static float g_pl[0x140]; static uint64_t PlayerChar(void) { return (uint64_t)(uintptr_t)g_pl; }
static int g_modOn = 1, g_online; static int TrModOn(void) { return g_modOn; } static int N3OnlineRead(void) { return g_online; }
static int BhAiOn(uint64_t a) { (void)a; return 1; }
#include "../../training/enemies/enemy_game.h"

static int Find(uint32_t chr) { for (int i = 0; i < g_en_n; ++i) if (g_en_row[i].chr == chr) return i; return -1; }
static unsigned g_hp;
static int Flags(uint32_t chr) { char nm[EN_NAME]; int f = -1; TrPagesEnemyRow(Find(chr), nm, sizeof nm, &f, &g_hp); return f; }
static void Tick(DWORD ms) { g_clock += ms; __try { EnemyTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { EnemyFault(); } }
static void Fresh(void) {
    g_enp.act = 0; g_hurt = 0; memset(g_act, 0, sizeof g_act); memset(g_pl, 0, sizeof g_pl); g_pl[0x110 / 4] = 600.0f;
    g_enemy.phase = 0; g_enemy.mine = 0; g_req = g_rel = g_loaded = g_boom = g_sums = g_nsp = g_dlc = g_dead = 0; g_sumRc = 1; g_rq_op = 0; g_sp.active = 0; g_hm = 900; g_en_note[0] = 0;
    memset(g_slot_act, 0, sizeof g_slot_act); memset(g_pool, 0, sizeof g_pool); memset(g_gs, 0, sizeof g_gs); memset(g_log, 0, sizeof g_log); g_cfg_en_regular = 1;
}
static void Appear(void) { g_rq_op = 0; g_slot_act[g_sumSlot] = (uint64_t)(uintptr_t)g_act; g_slot_chr[g_sumSlot] = g_sumChr; }
static int Note(const char* s) { char t[160] = ""; return TrPagesEnemyNote(t, sizeof t) && strstr(t, s) != 0; }

int main(void) {
    char tmp[MAX_PATH], file[MAX_PATH]; GetTempPathA(sizeof tmp, tmp); snprintf(g_dir, sizeof g_dir, "%sn3enemy%lu", tmp, GetCurrentProcessId()); CreateDirectoryA(g_dir, 0);
    snprintf(file, sizeof file, "%s\\Nioh3Training_enemies_moved.txt", g_dir); DeleteFileA(file);
    // the list, both row sizes
    const uint32_t strides[2] = {0x39C, 0x398};
    for (int k = 0; k < 2; ++k) {
        World(strides[k], 307259u);
        const int n = TrPagesEnemyOpen();
        CHECK(n == 6);  // 500 501 502 307259 503 507
        CHECK(g_en_st.slot == 0x38 && g_en_st.stride == strides[k] && g_en_st.rows == 11 && g_en_st.listed == 6);
        CHECK(g_en_st.noName == 4 && g_en_st.twice == 1 && !g_en_st.broken);  // Japanese, other text group, id 0, text fault; 501 twice
        CHECK(Find(504) < 0 && Find(505) < 0 && Find(506) < 0 && Find(501) == 1 && !strcmp(g_en_row[1].name, "Gaki"));
        CHECK(Find(503) >= 0 && !strcmp(g_en_row[Find(503)].name, "Odachi Samurai"));
        CHECK(Flags(507) == EN_F_NOLOAD && Flags(500) == (EN_F_BOSS | EN_F_KNOWN) && Flags(501) == 0);
        CHECK(Logged("6 listed (1 bosses, 0 enemies that worked), left out: 4 without a readable name, 1 repeated ids, 0 not read"));
    }
    g_rows[0].chr = 501; g_nrows = 1; g_sum[0].chr = 502; g_nsum = 1; TrPagesEnemyOpen(); CHECK(Flags(501) == EN_F_KNOWN /* a Gaki stays a regular enemy */ && Flags(502) == (EN_F_BOSS | EN_F_KNOWN)); g_nrows = g_nsum = 0;
    g_noTool = 1; TrPagesEnemyOpen(); CHECK(Flags(500) == 0); g_noTool = 0;
    // the first known id is gone: the next one finds the table
    World(0x39C, 42450u); CHECK(TrPagesEnemyOpen() == 6 && Find(42450) == 3);
    // no known id, no table, no GameData, a wrong magic, a silly row count
    World(0x39C, 777u); CHECK(TrPagesEnemyOpen() == -1 && g_en_n == 0 && Logged("no character table"));
    World(0x39C, 307259u); g_gd[0x38 / 8] = 0; CHECK(TrPagesEnemyOpen() == -1);
    World(0x39C, 307259u); g_wrap = 0x10; CHECK(TrPagesEnemyOpen() == -1);
    World(0x39C, 307259u); P32(g_tab, 0x11111111u); CHECK(TrPagesEnemyOpen() == -1);
    World(0x39C, 307259u); P32(g_tab + 4, 150000u); CHECK(TrPagesEnemyOpen() == -1);
    World(0x39C, 307259u); g_noGd = 1; CHECK(TrPagesEnemyOpen() == -1); g_noGd = 0;
    {   // a damaged table: its count says more rows than there is memory: what is there is listed, the rest is counted
        uint8_t* pg = (uint8_t*)VirtualAlloc(0, 0x4000, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(pg, 0x3000, MEM_COMMIT, PAGE_READWRITE);
        World(0x39C, 307259u); memset(pg, 0, 0x3000); memcpy(pg, g_tab, 8 + 11 * 0x39C); P32(pg + 4, 100); g_wrap = (uint64_t)(uintptr_t)pg;
        CHECK(TrPagesEnemyOpen() == 6 && g_en_st.broken > 80 && g_en_st.broken < 100); VirtualFree(pg, 0, MEM_RELEASE);
        World(0x39C, 307259u);
    }
    {   // who is on which page: our lists' names are bosses for all who carry them, ordinary yokai are not, one of some ends a mission
        EnRow r[9] = {{1, EN_F_KNOWN, 9, "Himiko"}, {2, 0, 9, "Himiko"}, {3, EN_F_KNOWN, 9, "Waira"}, {4, 0, 9, "Waira"}, {5, EN_F_KNOWN, 9, "Red Kappa"}, {6, 0, 9, "Red Kappa"}, {7, 0, 9, "Shuten Doji"}, {8, 0, 9, "Takeda Soldier"}, {9, EN_F_BOSS, 9, "Ninken"}};
        CHECK(EnSides(r, 9) == 4); for (int i = 0; i < 9; ++i) CHECK(!(r[i].flags & EN_F_BOSS) == !strchr("0146", '0' + i));
    }
    { EnRow small[2]; EnStats st; CHECK(EnRead(ScnGameRead, EnGameText, 0, g_gdp, small, 2, &st) == 2 && st.broken == 9); }
    // a row that is known not to work is left out
    Put(2, 2427, NID(4));
    CHECK(TrPagesEnemyOpen() == 5 && Find(2427) < 0 && g_en_st.dead == 1 && Logged("1 known not to work"));
    Put(2, 502, NID(4));
    // what the row says: health, a soul core's yokai, the weapon; no model and no moves = left out, but not when it is a known boss
    P32(RowAt(2) + 0x18, 1900); P32(RowAt(2) + 0x80, 6); P32(RowAt(2) + 0x258, 0x3889A69D); CHECK(EnHash("CP_HUMAN_YARI") == 0x3889A69Du && EnHash("CP_HUMAN_KATANA") == 0x89035586u);  // the game's own keys
    TrPagesEnemyOpen(); CHECK(Flags(502) == (EN_F_CORE | 3 << EN_F_WEAPON) && g_hp == 1900 && !strcmp(kEnWeapon[3].name, "spear") && Flags(503) == 0 && g_hp == 1000);
    P32(RowAt(2) + 0x80, 0); P32(RowAt(2) + 0x258, 0x12345678); TrPagesEnemyOpen(); CHECK(Flags(502) == 0); P32(RowAt(2) + 0x258, 0);
    P32(RowAt(2) + 0x248, 0); P32(RowAt(0) + 0x248, 0); CHECK(TrPagesEnemyOpen() == 5 && Find(502) < 0 && Flags(500) == (EN_F_BOSS | EN_F_KNOWN | EN_F_NOBODY) && g_en_st.noBody == 1 && Logged("1 without a body"));
    for (int o = 0x218; o <= 0x258; o += o == 0x218 ? 4 : o == 0x21C ? 0x2C : 0x10) { P32(RowAt(2) + o, 7); CHECK(TrPagesEnemyOpen() == 6 && Find(502) >= 0); P32(RowAt(2) + o, 0); }  // any one of the four is enough
    P32(RowAt(2) + 0x248, 1); P32(RowAt(0) + 0x248, 1); P32(RowAt(2) + 0x18, 1000);
    Put(2, 502, NID(9)); CHECK(TrPagesEnemyOpen() == 5 && Find(502) < 0); Put(2, 502, NID(10)); CHECK(TrPagesEnemyOpen() == 5 && Find(502) < 0 && EnNoName("?") && !EnNoName("Enemy Ace") && !EnNoName("Who?"));  // "???", "Enemy A"
    Put(2, 502, NID(4));
    // on unless the ini says 0; the older key does not count
    { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\t.ini", g_dir); WritePrivateProfileStringA("Dojo", "SummonRegular", "0", ini); CHECK(g_cfg_en_regular == 1); g_cfg_en_regular = 0; EnLoadIni(ini); CHECK(g_cfg_en_regular == 1);
      WritePrivateProfileStringA("Dojo", "AddRegularEnemies", "0", ini); EnLoadIni(ini); CHECK(g_cfg_en_regular == 0); WritePrivateProfileStringA("Dojo", "AddRegularEnemies", "1", ini); EnLoadIni(ini); CHECK(g_cfg_en_regular == 1); DeleteFileA(ini); }
    // the marks file
    { uint32_t ids[4]; CHECK(EnMarkParse("5\r\n\r\nx7\n12abc\n0\n5\n4294967296\n-3\n 8\n77", ids, 4) == 2 && ids[0] == 5 && ids[1] == 77); CHECK(EnMarkParse("1\n2\n3\n4\n5\n", ids, 4) == 4 && EnMarkParse("", ids, 4) == 0); }

    // ---- adding ----
    TrPagesEnemyOpen(); const int e503 = Find(503), e500 = Find(500), e507 = Find(507);
    Fresh(); g_cfg_en_regular = 0;
    CHECK(TrPagesEnemySummon(e503, 0) == -1 && !g_enemy.phase);                 // the switch is off
    CHECK(TrPagesEnemySummon(e500, 0) == 1); Tick(16); CHECK(g_req == 1 && g_reqChr == 500);  // a boss does not need it
    Fresh(); CHECK(TrPagesEnemySummon(e507, 0) == -2 && TrPagesEnemySummon(-1, 0) == 0 && TrPagesEnemySummon(e503, N3T_SLOTS) == 0 && TrPagesEnemySummon(e503, -1) == 0);
    g_dlc = 1; CHECK(TrPagesEnemySummon(e503, 0) == -3 && Flags(503) & EN_F_NODLC); g_dlc = 0; CHECK(!(Flags(503) & EN_F_NODLC));
    g_sp.active = 1; CHECK(TrPagesEnemySummon(e503, 0) == 0); g_sp.active = 0; g_rq_op = 1; CHECK(TrPagesEnemySummon(e503, 0) == 0); g_rq_op = 0;
    g_nsp = MAXSP; CHECK(TrPagesEnemySummon(e503, 0) == 0); g_nsp = 0; g_slot_act[0] = 5; CHECK(TrPagesEnemySummon(e503, 0) == 0); g_slot_act[0] = 0;
    // off = nothing read
    { const int r = g_reads, t = g_texts; for (int i = 0; i < 500; ++i) Tick(16); CHECK(g_reads == r && g_texts == t && !g_req); }
    // the whole way: request, wait, summon, alive for 5 s (no mark for that), it walks: mark in the file
    CHECK(TrPagesEnemySummon(e503, 1) == 1 && TrPagesEnemySummon(e503, 1) == 0);
    Tick(16); CHECK(g_req == 1 && g_reqChr == 503 && !g_sums); Tick(3000); CHECK(!g_sums);
    g_loaded = 1; Tick(16); CHECK(g_sums == 1 && g_sumSlot == 1 && g_sumChr == 503 && g_pool[0].chr == 503 && g_pool[0].refs == 1 && !g_rel);
    Tick(2000); CHECK(g_enemy.phase == EN_SPAWNING); Appear(); Tick(16); Tick(4900); CHECK(g_enemy.phase == EN_WATCH && !(Flags(503) & EN_F_WORKS));
    Tick(200); CHECK(!g_enemy.phase && Flags(503) == 0 && !g_rel && Logged("alive after") && !Note(""));
    g_act[0x110 / 4] = 99.0f; Tick(16); CHECK(Flags(503) == 0); g_act[0x118 / 4] = 40.0f; Tick(16); CHECK(Flags(503) == EN_F_WORKS && !g_enp.act && Logged("walked by itself"));
    { FILE* f = fopen(file, "rb"); char b[64] = ""; if (f) { fread(b, 1, 63, f); fclose(f); } CHECK(!strcmp(b, "503\r\n")); }
    EnMark(503, 1); EnMark(501, 1); { uint32_t ids[8]; char b[64] = ""; FILE* f = fopen(file, "rb"); if (f) { fread(b, 1, 63, f); fclose(f); } CHECK(EnMarkParse(b, ids, 8) == 2 && ids[1] == 501); }
    g_en_nok = -1; TrPagesEnemyOpen(); CHECK(Flags(503) == EN_F_WORKS && Flags(501) == EN_F_WORKS && Flags(502) == 0);  // the next game start
    // does not load in time: released once, never summoned, marked for this game start
    Fresh(); TrPagesEnemySummon(Find(502), 0); Tick(16); Tick(14900); CHECK(g_enemy.phase && !g_rel); Tick(200); CHECK(!g_enemy.phase && g_req == 1 && g_rel == 1 && !g_sums && Note("did not load") && Flags(502) == EN_F_FAILED && !g_pool[0].chr);
    // a loading screen while it loads / refused after the load: released
    Fresh(); TrPagesEnemySummon(e503, 0); Tick(16); g_gs[2] = 1; Tick(16); CHECK(!g_enemy.phase && g_rel == 1 && !g_sums && Note("game is loading"));
    Fresh(); g_gs[2] = 1; TrPagesEnemySummon(e503, 0); Tick(16); CHECK(!g_req && !g_rel);
    Fresh(); g_sumRc = 0; TrPagesEnemySummon(e503, 0); Tick(16); g_loaded = 1; Tick(16); CHECK(g_sums == 1 && g_rel == 1 && !g_pool[0].chr && Note("not added"));
    // Training switched off on the Mods page while it loads: released, nothing appears later
    Fresh(); TrPagesEnemySummon(e503, 0); Tick(16); g_modOn = 0; g_loaded = 1; Tick(16); CHECK(!g_enemy.phase && g_req == 1 && g_rel == 1 && !g_sums && Note("Training is off")); g_modOn = 1;
    // online, co-op or not known: refused at once, bosses too; co-op that begins while it loads ends it
    Fresh(); g_online = 1; CHECK(TrPagesEnemySummon(e503, 0) == -4 && TrPagesEnemySummon(e500, 0) == -4); g_online = -1; CHECK(TrPagesEnemySummon(e500, 0) == -5 && !g_enemy.phase); g_online = 0;
    Fresh(); TrPagesEnemySummon(e500, 0); Tick(16); g_online = 1; g_loaded = 1; Tick(16); CHECK(!g_enemy.phase && g_rel == 1 && !g_sums && Note("not in online play")); g_online = 0;
    // already loaded by someone else: no request, no release, not our reference
    Fresh(); g_loaded = 1; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); CHECK(!g_req && g_sums == 1 && !g_pool[0].chr); Tick(1100); CHECK(g_enemy.phase); g_rq_op = 0; Tick(16); CHECK(!g_enemy.phase && !g_rel && Note("did not appear"));
    // requested, handed to the pool, then it never appears: the pool gives the reference back, not this code too
    Fresh(); TrPagesEnemySummon(e503, 0); Tick(16); g_loaded = 1; Tick(16); g_rq_op = 0; Tick(1100); CHECK(!g_enemy.phase && g_req == 1 && g_pool[0].refs == 1 && !g_rel && Note("did not appear"));
    // a loading screen right after the summon was asked for: not added, but no 'did not work' mark; without one there is a mark
    g_en_nok = g_en_nbad = 0; Fresh(); g_loaded = 1; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); g_rq_op = 0; g_gs[2] = 1; Tick(16); g_gs[2] = 0; Tick(1100); CHECK(!g_enemy.phase && Note("did not appear") && Flags(503) == 0);
    Fresh(); g_loaded = 1; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); g_rq_op = 0; Tick(1100); CHECK(!g_enemy.phase && Flags(503) == EN_F_FAILED); g_en_nok = -1; g_en_nbad = 0;
    // the letter was taken while it loaded: the next free one; none free = released
    Fresh(); TrPagesEnemySummon(e503, 0); Tick(16); g_slot_act[0] = 7; g_loaded = 1; Tick(16); CHECK(g_sums == 1 && g_sumSlot == 1);
    Fresh(); TrPagesEnemySummon(e503, 0); Tick(16); g_slot_act[0] = g_slot_act[1] = g_slot_act[2] = 7; g_loaded = 1; Tick(16); CHECK(!g_sums && g_rel == 1);
    // the pool of loaded characters is full: nothing requested
    Fresh(); for (int i = 0; i < POOLMAX; ++i) g_pool[i].chr = 9000u + (uint32_t)i; TrPagesEnemySummon(e503, 0); Tick(16); CHECK(!g_req && !g_enemy.phase && Note("too many"));
    // the row changed since the page was read: nothing requested
    Fresh(); TrPagesEnemySummon(e503, 0); RowAt(4)[0x78] = 0x10; Tick(16); CHECK(!g_req && Note("cannot load")); RowAt(4)[0x78] = 0;
    Fresh(); TrPagesEnemySummon(e503, 0); g_gd[0x38 / 8] = 0; Tick(16); CHECK(!g_req && !g_enemy.phase && Note("cannot load")); World(0x39C, 307259u);
    // killed or gone within the 5 s: no mark either way; no health = did not work
    g_en_nok = g_en_nbad = 0;
    Fresh(); g_loaded = 1; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); Appear(); Tick(16); g_dead = 1; Tick(1000); CHECK(!g_enemy.phase && Flags(503) == 0);
    Fresh(); g_loaded = 1; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); Appear(); Tick(16); g_slot_act[0] = 0; Tick(1000); CHECK(!g_enemy.phase && Flags(503) == 0);
    Fresh(); g_loaded = 1; g_hm = 0; TrPagesEnemySummon(e503, 0); Tick(16); Tick(16); Appear(); Tick(16); Tick(5100); CHECK(!g_enemy.phase && Flags(503) == EN_F_FAILED);
    // the game's request function faults: caught, no reference given back that was never taken
    g_en_nbad = 0; Fresh(); g_boom = 1; TrPagesEnemySummon(e503, 0); Tick(16); CHECK(!g_enemy.phase && !g_rel && Note("error") && Flags(503) == EN_F_FAILED);
    // ---- the mark ----
    #define ADD(e) do { g_loaded = 1; TrPagesEnemySummon(e, 0); Tick(16); Tick(16); Appear(); Tick(16); } while (0)
    g_en_nok = g_en_nbad = 0;
    Fresh(); ADD(e500); Tick(1100); CHECK(!g_enp.act);                                                                          // a boss: as before
    Fresh(); ADD(e503); Tick(1100); g_pl[0x110 / 4] = 100.0f; for (int i = 1; i < 20; ++i) { g_act[0x110 / 4] = g_pl[0x110 / 4] = 60.0f * (float)i; Tick(50); } CHECK(Flags(503) == 0);  // pushed by the player
    g_pl[0x110 / 4] = 3000.0f; g_hurt = 178; g_act[0x110 / 4] = 1500.0f; Tick(16); Tick(1000); CHECK(Flags(503) == 0); Tick(600); CHECK(Flags(503) == 0);     // thrown back by a hit
    g_act[0x110 / 4] = 1620.0f; Tick(16); CHECK(Flags(503) == EN_F_WORKS);                                                                // then it walks
    g_en_nok = 0; Fresh(); ADD(e503); Tick(1100); for (int i = 0; i < 70; ++i) Tick(1000); CHECK(!g_enp.act && Flags(503) == 0 && Logged("no mark"));         // like 2427: alive, never moves
    Fresh(); ADD(e503); Tick(1100); g_slot_act[0] = 0; Tick(16); CHECK(!g_enp.act && Flags(503) == 0);
    // held idle from the start (2026-12-23): the minute runs only from Fight normally on, then walking counts as before
    Fresh(); ADD(e503); g_sph[0].phase = 1; for (int i = 0; i < 90; ++i) Tick(1000); CHECK(g_enp.act && Flags(503) == 0);
    g_sph[0].phase = 0; Tick(1100); Tick(16); g_act[0x110 / 4] += 150.0f; Tick(16); CHECK(Flags(503) == EN_F_WORKS && !g_enp.act);
    Fresh(); ADD(e503); Tick(5200); CHECK(!g_enemy.phase && g_enp.act && TrPagesEnemySummon(e500, 1) == 1);                              // the watch does not block the next one
    // ---- regular enemies as what they are (enemy_group.h) ----
    #define SPAWN_FRESH() do { Fresh(); g_qn = g_qcalls = g_alive = g_wait = g_removed = g_why = 0; g_qRc = 1; g_state = N3_BS_LOADING; memset(&g_eg, 0, sizeof g_eg); } while (0)
    SPAWN_FRESH(); CHECK(EsReady() == 1); g_es_fn = FlatRay; g_es_ctx = (uint64_t)(uintptr_t)&g_world;
    CHECK(TrPagesEnemySpawn(e500, 1) == 0 && TrPagesEnemySpawn(-1, 1) == 0 && TrPagesEnemySpawn(e507, 1) == -2 && !g_eg.ask);   // a boss keeps its letter
    g_cfg_en_regular = 0; CHECK(TrPagesEnemySpawn(e503, 1) == -1); g_cfg_en_regular = 1; g_dlc = 1; CHECK(TrPagesEnemySpawn(e503, 1) == -3); g_dlc = 0;
    g_online = 1; CHECK(TrPagesEnemySpawn(e503, 1) == -4); g_online = -1; CHECK(TrPagesEnemySpawn(e503, 1) == -5); g_online = 0;
    CHECK(TrPagesEnemySpawn(e503, 3) == 1 && TrPagesEnemySpawn(e503, 1) == 0 && !g_qcalls); Tick(16);
    CHECK(g_qcalls == 1 && g_qn == 3 && !g_sums && !g_rq_op && !g_req && !g_enemy.phase && TrPagesEnemyAdded() == 3);                    // no letter, no boss summon, no load of our own
    for (int i = 0; i < 3; ++i) { const float dx = g_q[i].pos[0] - 1000, dz = g_q[i].pos[2] - 2000, d = sqrtf(dx * dx + dz * dz), a = g_q[i].yaw / 57.2957795f; CHECK(g_q[i].chr == 503 && g_q[i].group == 1 && !strcmp(g_q[i].owner, "Training") && g_q[i].flags == (N3_EF_FLOOR | N3_EF_CLEAN | N3_EF_KNOWS) && d > 480 && d < 1120 && dz > 0 && sinf(a) * dx + cosf(a) * dz < -0.99f * d); }  // in front, looking at you
    g_wait = 0; g_alive = 2; g_state = N3_BS_ALIVE; Tick(600); CHECK(TrPagesEnemyAdded() == 2 && !Note(""));
    CHECK(TrPagesEnemyClear() == 1); Tick(16); CHECK(g_removed == 1 && !TrPagesEnemyAdded() && !TrPagesEnemyClear());
    { const int c = g_qcalls, r = g_reads; for (int i = 0; i < 500; ++i) Tick(16); CHECK(g_qcalls == c && g_reads == r); }               // nobody there: nothing is read
    SPAWN_FRESH(); g_alive = 14; TrPagesEnemySpawn(e503, 5); Tick(16); CHECK(g_qn == 2 && Note("16 at most")); g_wait = 0; g_alive = 16; TrPagesEnemySpawn(e503, 1); Tick(16); CHECK(g_qcalls == 1 && Note("16 are there"));
    SPAWN_FRESH(); TrPagesEnemySpawn(e503, 99); Tick(16); CHECK(g_qn == 5);
    SPAWN_FRESH(); g_flat = 0; TrPagesEnemySpawn(e503, 1); Tick(16); CHECK(!g_qcalls && Note("no room")); g_flat = 1;
    SPAWN_FRESH(); g_gs[2] = 1; TrPagesEnemySpawn(e503, 1); Tick(16); CHECK(!g_qcalls && Note("game is loading"));
    SPAWN_FRESH(); g_noSm = 1; TrPagesEnemySpawn(e503, 1); Tick(16); CHECK(!g_qcalls && Note("Bosses tool")); g_noSm = 0;
    SPAWN_FRESH(); g_qRc = 0; TrPagesEnemySpawn(e503, 1); Tick(16); CHECK(Note("try again") && !TrPagesEnemyAdded());
    SPAWN_FRESH(); TrPagesEnemySpawn(e503, 1); g_online = 1; Tick(16); CHECK(!g_qcalls && Note("co-op")); g_online = 0;
    SPAWN_FRESH(); TrPagesEnemySpawn(e503, 2); Tick(16); g_online = 1; Tick(600); CHECK(g_removed == 1 && !TrPagesEnemyAdded()); g_online = 0;       // co-op begins
    SPAWN_FRESH(); TrPagesEnemySpawn(e503, 2); Tick(16); g_modOn = 0; Tick(600); CHECK(g_removed == 1 && !TrPagesEnemyAdded()); g_modOn = 1;      // Training is switched off
    g_en_nok = g_en_nbad = 0; SPAWN_FRESH(); TrPagesEnemySpawn(e503, 1); Tick(16); g_wait = 0; g_state = N3_BS_FAILED; g_why = N3_EW_RESOURCES; Tick(600); CHECK(Note("did not load") && Flags(503) & EN_F_FAILED && !TrPagesEnemyAdded());
    DeleteFileA(file); RemoveDirectoryA(g_dir);
    printf("enemy_list_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
