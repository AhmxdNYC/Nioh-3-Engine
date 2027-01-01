// enemy_game.h - 'Regular enemies' and 'Every boss by name', game side: reads the list when the page is opened (menu thread) and brings one enemy into the world (game
// thread). Rules: enemy_list.h. Included once from training.c after dojo_game.h; EnemyTick runs in h_pump right before RqTick.
// Nothing asked for = EnemyTick returns on two flags, and the table is read only by TrPagesEnemyOpen: never per frame.
// The summon itself is Nioh3Training_SummonSlotChr (DLC block, letters, the limit of tracked actors: all unchanged). In front of it, here:
// the table row must allow the load, the load gets EN_LOAD_MS, and a load that fails gives its resource reference back.
// Regular enemies too, unless [Dojo] AddRegularEnemies = 0. (The older key SummonRegular was written as 0 into every ini by the default list, not by the
// player, so it is not read any more.) enemy_notice.h decides when it counts as 'worked before'.
#include "enemy_list.h"
#include "../../common/chr_names_game.h"
#include "../../common/dlc_text.h"  // N3_BLOCK_*
enum { EN_IDLE, EN_ASKED, EN_LOADING, EN_SPAWNING, EN_WATCH };
enum { EN_LOAD_MS = 15000, EN_SPAWN_MS = 15000, EN_WATCH_MS = 5000 };
static struct { volatile LONG phase; int slot, boss, mine, load; uint32_t chr; DWORD t0; uint64_t act; float p[3]; char name[EN_NAME]; } g_enemy;
static SRWLOCK g_en_lock = SRWLOCK_INIT;  // the list, the marks and the note
static EnRow g_en_row[EN_MAX]; static int g_en_n; static EnStats g_en_st; static volatile LONG g_en_ver;
static uint32_t g_en_ok[EN_MAX], g_en_bad[EN_MAX]; static int g_en_nok = -1, g_en_nbad;  // worked (file) / failed (this game start); nok -1 = file not read
static char g_en_note[160]; static int g_cfg_en_regular = 1;
static void EnLoadIni(const char* ini) { g_cfg_en_regular = GetPrivateProfileIntA("Dojo", "AddRegularEnemies", 1, ini) != 0; if (!g_cfg_en_regular) Log("ENEMY adding regular enemies is off ([Dojo] AddRegularEnemies = 0)"); }
static void EnPath(char* o) { snprintf(o, MAX_PATH, "%s\\Nioh3Training_enemies_moved.txt", g_dir); }  // the older Nioh3Training_enemies.txt marked every enemy that was only alive: not read any more
static void EnMarksLoad(void) {  // once, with the lock held
    if (g_en_nok >= 0) return;
    char p[MAX_PATH]; static char text[32768]; EnPath(p); g_en_nok = 0;
    FILE* f = fopen(p, "rb"); if (!f) return;
    text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f);
    g_en_nok = EnMarkParse(text, g_en_ok, EN_MAX);
}
static void EnMark(uint32_t chr, int ok) {
    AcquireSRWLockExclusive(&g_en_lock);
    EnMarksLoad();
    uint32_t* const ids = ok ? g_en_ok : g_en_bad; int* const n = ok ? &g_en_nok : &g_en_nbad; const int add = !EnMarkHas(ids, *n, chr) && *n < EN_MAX;
    if (add) ids[(*n)++] = chr;
    ReleaseSRWLockExclusive(&g_en_lock);
    InterlockedIncrement(&g_en_ver);
    if (!add || !ok) return;
    char p[MAX_PATH]; EnPath(p); FILE* f = fopen(p, "ab"); int saved = 0;
    if (f) { saved = fseek(f, 0, SEEK_END) == 0 && fprintf(f, "%s%u\r\n", ftell(f) ? "\r\n" : "", chr) > 0; saved = !fclose(f) && saved; }
    if (!saved) Log("ENEMY %u: the mark could not be saved, it counts until the game closes", chr);
}
static void EnNote(const char* fmt, ...) {
    AcquireSRWLockExclusive(&g_en_lock);
    va_list ap; va_start(ap, fmt); vsnprintf(g_en_note, sizeof g_en_note, fmt, ap); va_end(ap);
    ReleaseSRWLockExclusive(&g_en_lock);
}
static int EnIsBoss(uint32_t chr, const N3BossesApi* b) {  // Training's arena table and roster, then the Bosses tool's catalogue
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].chr == chr) return 1;
    for (int i = 0; i < g_nsum; ++i) if (g_sum[i].chr == chr) return 1;
    char nm[64]; return N3_SVC_HAS(b, N3BossesApi, name) && b->name && b->name(chr, 0, nm, sizeof nm) == 1;
}
static uint64_t EnGameData(void) { uint64_t gd = 0; const uintptr_t r = Grva(0x45B9E30); return r && GrRd64(r, &gd) && gd > 0x10000ull ? gd : 0; }
static int EnGameText(void* c, uint32_t nid, uint16_t* w, int cap) { (void)c; return ScnGameText(nid, w, cap); }
static int EnPoolRoom(uint32_t chr) { for (int i = 0; i < POOLMAX; ++i) if (!g_pool[i].chr || g_pool[i].chr == chr) return 1; return 0; }

// ---- game thread ----
#include "enemy_notice.h"
static void EnRelease(void) { if (g_enemy.mine) { g_enemy.mine = 0; ResRelease(g_enemy.chr); Log("ENEMY %u: resources released", g_enemy.chr); } }
static void EnFail(const char* log, const char* say, int mark) {
    Log("ENEMY %u %s: %s", g_enemy.chr, g_enemy.name, log);
    EnRelease();
    if (mark && !g_enemy.boss) EnMark(g_enemy.chr, 0);
    EnNote("%s: %s", g_enemy.name, say);
    InterlockedExchange(&g_enemy.phase, EN_IDLE);
}
static void EnNext(int phase) { g_enemy.t0 = GetTickCount(); InterlockedExchange(&g_enemy.phase, phase); }
static __attribute__((noinline)) int EnPos(uint64_t a, float* p) { return GameRead(a + 0x110, p, 12); }
#include "enemy_group.h"
static void EnemyTick(void) {
    EnGroupTick();
    if (g_enp.act) EnWalkTick();
    if (!g_enemy.phase) return;
    const DWORD dt = GetTickCount() - g_enemy.t0;
    if (g_enemy.phase < EN_SPAWNING && GameState() && GameState()[2]) { EnFail("a loading screen is running, stopped", "not added, the game is loading.", 0); return; }
    if (g_enemy.phase < EN_SPAWNING) {  // Training switched off on the Mods page, or co-op begun, while it loads: nothing may appear later
        if (!TrModOn()) { EnFail("Training is switched off, stopped", "not added, Training is off.", 0); return; }
        if (N3OnlineRead()) { EnFail("online play or co-op, stopped", "not added, not in online play or co-op.", 0); return; }
    }
    if (g_enemy.phase == EN_ASKED) {
        const uint64_t gd = EnGameData(); const int can = gd ? EnCanLoad(ScnGameRead, 0, gd, (uint32_t)g_en_st.slot, g_en_st.stride, g_enemy.chr) : 0;
        if (can != 1) { EnFail(can ? "its table row forbids loading, nothing requested" : "its table row is gone, nothing requested", "the game cannot load this one here.", can < 0); return; }
        const int ready = ResReady(g_enemy.chr);
        if (!ready) {
            if (!EnPoolRoom(g_enemy.chr)) { EnFail("too many characters loaded, nothing requested", "too many different enemies loaded. Remove some first.", 0); return; }
            ResRequest(g_enemy.chr); g_enemy.mine = 1;
        }
        Log("ENEMY %u %s: %s", g_enemy.chr, g_enemy.name, ready ? "resources already loaded" : "Load::Character requested");
        EnNext(EN_LOADING); return;
    }
    if (g_enemy.phase == EN_LOADING) {
        if (!ResReady(g_enemy.chr)) {
            if (dt < EN_LOAD_MS) return;
            Log("ENEMY %u: resource entry %s after %lu ms", g_enemy.chr, ResEntry(g_enemy.chr) ? "exists but is not loaded" : "does not exist", dt);
            EnFail("resources not ready in time", "did not load, so it was not added.", 1); return;
        }
        if (SlotAlive(g_enemy.slot)) g_enemy.slot = SlotFree();  // another boss took the letter while this one loaded
        if (g_enemy.slot < 0 || !Nioh3Training_SummonSlotChr(g_enemy.slot, g_enemy.chr)) { EnFail("loaded, but the summon was refused", "not added. Another summon is running, or no letter is free.", 0); return; }
        if (g_enemy.mine) { PoolAdd(g_enemy.chr); g_enemy.mine = 0; }  // from here the pool owns the reference, as for every summoned boss
        Log("ENEMY %u: resources ready after %lu ms, summon as Boss %c queued", g_enemy.chr, dt, 'A' + g_enemy.slot);
        EnNext(EN_SPAWNING); return;
    }
    const int here = SlotAlive(g_enemy.slot) && g_slot_chr[g_enemy.slot] == g_enemy.chr; const uint64_t act = here ? g_slot_act[g_enemy.slot] : 0;
    if (g_enemy.phase == EN_SPAWNING) {
        if (GameState() && GameState()[2]) g_enemy.load = 1;  // RqTick refuses a summon during a loading screen: that says nothing about this enemy
        if (!here) { if (dt >= EN_SPAWN_MS || (dt >= 1000 && !g_rq_op && !g_sp.active)) EnFail("it did not appear", "loaded, but it did not appear.", !g_enemy.load); return; }
        g_enemy.act = act; if (!EnPos(act, g_enemy.p)) memset(g_enemy.p, 0, sizeof g_enemy.p);
        if (!g_enemy.boss) EnWalkStart(act, g_enemy.chr, g_enemy.slot, g_enemy.name);
        EnNext(EN_WATCH); return;
    }
    int dead = 0; uint64_t hc = 0, hm = 0; float p[3] = {0};
    if (!here || act != g_enemy.act) { Log("ENEMY %u: gone after %lu ms, not counted", g_enemy.chr, dt); InterlockedExchange(&g_enemy.phase, EN_IDLE); return; }
    if (ActorDeadNow(act, &dead, &hc, &hm)) { Log("ENEMY %u: dead after %lu ms, not counted", g_enemy.chr, dt); InterlockedExchange(&g_enemy.phase, EN_IDLE); return; }
    if (dt < EN_WATCH_MS) return;
    if (!hm) { EnFail("in the world, but without health", "appeared without health, it may not work.", 1); return; }
    EnPos(act, p); const float dx = p[0] - g_enemy.p[0], dz = p[2] - g_enemy.p[2];
    Log("ENEMY %u %s: alive after %lu ms, HP %llu / %llu, team %d (player %d), AI %d, moved %.0f", g_enemy.chr, g_enemy.name, dt, hc, hm, ActorTeam(act), ActorTeam(PlayerChar()), BhAiOn(act), sqrtf(dx * dx + dz * dz));
    InterlockedExchange(&g_enemy.phase, EN_IDLE);
}
static void EnemyFault(void) {
    InterlockedExchange(&g_eg.ask, 0); InterlockedExchange(&g_eg.out, 0); if (!g_enemy.phase) return;  // enemy_group.h
    __try { EnRelease(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    if (!g_enemy.boss) EnMark(g_enemy.chr, 0);
    EnNote("%s: stopped by an error, not added.", g_enemy.name);
    InterlockedExchange(&g_enemy.phase, EN_IDLE);
}

// ---- menu thread (menu/enemy_page_menu.h) ----
// The page was opened: read the table again. Returns the rows listed, -1 = no table, 0 = no readable name.
int TrPagesEnemyOpen(void) {
    EsReady();  // looks through the game's code once: here, not in a frame
    const uint64_t gd = EnGameData(); static EnRow row[EN_MAX]; EnStats st; int n = 0;
    memset(&st, 0, sizeof st); st.slot = -1;
    if (gd) n = EnRead(ScnGameRead, EnGameText, 0, gd, row, EN_MAX, &st);
    const N3BossesApi* const b = n ? (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL) : 0; int bosses = 0;
    for (int i = 0; i < n; ++i) if (EnIsBoss(row[i].chr, b)) row[i].flags |= EN_F_KNOWN;
    int k = 0;  // no model and no moves: invisible, without a mind of its own. A known boss stays, its row is not all the game has for it
    for (int i = 0; i < n; ++i) if ((row[i].flags & (EN_F_NOBODY | EN_F_KNOWN)) == EN_F_NOBODY) ++st.noBody; else row[k++] = row[i];
    st.listed = n = k; bosses = EnSides(row, n);
    AcquireSRWLockExclusive(&g_en_lock);
    EnMarksLoad();
    memcpy(g_en_row, row, sizeof row[0] * (size_t)n); g_en_n = n;
    if (g_enemy.phase != EN_ASKED) g_en_st = st;
    const int ok = g_en_nok;
    ReleaseSRWLockExclusive(&g_en_lock);
    InterlockedIncrement(&g_en_ver);
    if (st.slot < 0) Log("ENEMY list: %s", gd ? "no character table found in the game data" : "the game data is not there yet");
    else Log("ENEMY list: table at GameData+0x%X, %u rows of 0x%X bytes: %d listed (%d bosses, %d enemies that worked), left out: %d without a readable name, %d repeated ids, %d not read, %d known not to work, %d without a body", st.slot, st.rows, st.stride, n, bosses, ok, st.noName, st.twice, st.broken, st.dead, st.noBody);
    return st.slot < 0 ? -1 : n;
}
int TrPagesEnemyVersion(void) { return (int)g_en_ver; }
int TrPagesEnemyRegular(void) { return g_cfg_en_regular; }
unsigned TrPagesEnemyRow(int i, char* name, int cap, int* flags, unsigned* hp) {  // the character id, 0 = no such row
    unsigned chr = 0;
    AcquireSRWLockShared(&g_en_lock);
    if (i >= 0 && i < g_en_n) {
        chr = g_en_row[i].chr; *hp = g_en_row[i].hp; snprintf(name, (size_t)cap, "%s", g_en_row[i].name);
        *flags = g_en_row[i].flags | (EnMarkHas(g_en_ok, g_en_nok, chr) ? EN_F_WORKS : EnMarkHas(g_en_bad, g_en_nbad, chr) ? EN_F_FAILED : 0) | (N3ChrDlcBlock(chr) ? EN_F_NODLC : 0);
    }
    ReleaseSRWLockShared(&g_en_lock);
    return chr;
}
// 1 = asked (the result comes as a note), 0 = busy, -1 = regular enemies are off, -2 = the game cannot load it, -3 = DLC not owned, -4 = online or co-op,
// -5 = the game does not say if it is online
int TrPagesEnemySummon(int i, int slot) {
    char nm[EN_NAME]; int fl = 0; unsigned hp = 0; const uint32_t chr = TrPagesEnemyRow(i, nm, sizeof nm, &fl, &hp);
    if (!chr || slot < 0 || slot >= N3T_SLOTS) return 0;
    const int online = N3OnlineRead();
    if (online) return online > 0 ? -4 : -5;
    if (!(fl & (EN_F_BOSS | EN_F_KNOWN)) && !g_cfg_en_regular) return -1;
    if (fl & EN_F_NOLOAD) return -2;
    if (TrDlcBlockChr(chr) == N3_BLOCK_NOT_OWNED) { Log("ENEMY %u refused (Buy DLC support Team Ninja!)", chr); return -3; }
    if (g_enemy.phase || g_rq_op || g_sp.active || SpLive() >= MAXSP || SlotAlive(slot)) return 0;
    g_enemy.chr = chr; g_enemy.slot = slot; g_enemy.boss = fl & EN_F_KNOWN; g_enemy.mine = g_enemy.load = 0; g_enemy.act = 0; snprintf(g_enemy.name, sizeof g_enemy.name, "%s", nm);
    Log("ENEMY %u %s: asked for as Boss %c (%s)", chr, nm, 'A' + slot, g_enemy.boss ? "a boss" : "regular enemy");
    EnNext(EN_ASKED);
    return 1;
}
// n (1..5) of them as regular enemies (enemy_group.h). The answers are those of TrPagesEnemySummon; a boss does not go this way (0)
int TrPagesEnemySpawn(int i, int n) {
    char nm[EN_NAME]; int fl = 0; unsigned hp = 0; const uint32_t chr = TrPagesEnemyRow(i, nm, sizeof nm, &fl, &hp); const int online = N3OnlineRead();
    if (!chr || (fl & EN_F_BOSS)) return 0;
    if (online) return online > 0 ? -4 : -5;
    if (!g_cfg_en_regular) return -1;
    if (fl & EN_F_NOLOAD) return -2;
    if (TrDlcBlockChr(chr) == N3_BLOCK_NOT_OWNED) return -3;
    if (g_eg.ask) return 0;
    g_eg.chr = chr; g_eg.n = n < 1 ? 1 : n > EG_ONCE ? EG_ONCE : n; snprintf(g_eg.name, sizeof g_eg.name, "%s", nm);
    InterlockedExchange(&g_eg.ask, 1);
    return 1;
}
int TrPagesEnemyNote(char* out, int cap) {  // 1 = a new message (once)
    if (!g_en_note[0]) return 0;
    AcquireSRWLockExclusive(&g_en_lock);
    snprintf(out, (size_t)cap, "%s", g_en_note); g_en_note[0] = 0;
    ReleaseSRWLockExclusive(&g_en_lock);
    return out[0] != 0;
}
