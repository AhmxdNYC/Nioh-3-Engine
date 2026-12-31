// move_states_game.h - the game side of move_states.h: counts what the bosses do, knows what state they are in, and puts one into the state of a picked move.
// First made by Zack7214 in public v2.0.29. Included by training_ki_break.h before ActLogTick, which tells it every action a boss starts.
// Counting: every boss with a health bar, also the game's own. Not while a move of his repeats: that is ours, not his AI's. The file is written on a thread
// of its own. The menu only leaves a request (TrPagesMoveMatch); all game calls run here, on the game thread.
// No game address of its own: his Dark Realm (darkrealm_game.h), the health write of the Set boss HP row, the forced action of the repeat.
#pragma once
#include "move_states.h"
static int DrIsOn(uint64_t chr); static void DrSet(uint64_t chr, int on);  // darkrealm/darkrealm_game.h
static int AbActorRealm(uint64_t actor);                                   // autobind/autobind_game.h
static void DrForceNative(uint64_t ctrl, uint32_t id);                     // training_ki_break.h
N3T_API int Nioh3Training_BossVitalsSet(int slot, int what, int value);
N3T_API uint32_t Nioh3Training_GetMoveRepeat(uint32_t chr);
static MstTable g_mst; static SRWLOCK g_mst_lock = SRWLOCK_INIT;  // the game thread writes, the menu reads
static volatile LONG g_mst_dirty, g_mst_saving; static DWORD g_mst_saved;
static struct { uint64_t a; int phase; } g_mst_life[KB_MAX];  // per action-log slot: his phase change came in this life
static volatile LONG g_mst_now[N3T_SLOTS];                    // MST_NOW_* of each boss slot, for the menu
static volatile LONG64 g_mst_ask;                             // the menu's request: chr << 8 | MST_DO_*
static struct { uint32_t chr; DWORD t; int n; } g_mst_hold;   // his Dark Realm stays up while his picked move repeats
enum { MST_HOLD_MS = 1500, MST_SAVE_MS = 30000 };

static int MstLoadFile(const char* name, int seen) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s/%s", g_dir, name);
    FILE* f = fopen(p, "rb"); if (!f) return -1;
    int n = 0; fseek(f, 0, SEEK_END); const long len = ftell(f); fseek(f, 0, SEEK_SET);
    char* t = len > 0 && len < 4 * 1024 * 1024 ? (char*)malloc((size_t)len + 1) : 0;
    if (t) { t[fread(t, 1, (size_t)len, f)] = 0; n = MstLoadText(&g_mst, t, seen); free(t); }
    fclose(f);
    return n;
}
static void MstLoad(void) {
    AcquireSRWLockExclusive(&g_mst_lock);
    const int a = MstLoadFile("Nioh3Training_boss_moves.tsv", 0), b = MstLoadFile("Nioh3Training_seen_moves.tsv", 1);
    ReleaseSRWLockExclusive(&g_mst_lock);
    Log("MOVE STATES: %d moves in the shipped table, %d seen by this player (-1 = no file)", a, b);
}
static DWORD WINAPI MstSaveThread(LPVOID p) {
    MstTable* t = (MstTable*)p; char to[MAX_PATH], tmp[MAX_PATH];
    snprintf(to, sizeof to, "%s/Nioh3Training_seen_moves.tsv", g_dir); snprintf(tmp, sizeof tmp, "%s/Nioh3Training_seen_moves.tmp", g_dir);
    FILE* f = fopen(tmp, "wb");
    if (f) {
        MstWriteSeen(t, f);
        const int bad = ferror(f);
        if (fclose(f) || bad || !MoveFileExA(tmp, to, MOVEFILE_REPLACE_EXISTING)) DeleteFileA(tmp);
    }
    free(t); InterlockedExchange(&g_mst_saving, 0);
    return 0;
}
static void MstSave(DWORD now) {
    if (!g_mst_dirty || now - g_mst_saved < MST_SAVE_MS || InterlockedCompareExchange(&g_mst_saving, 1, 0)) return;
    g_mst_saved = now;
    MstTable* t = (MstTable*)malloc(sizeof *t);
    if (t) { InterlockedExchange(&g_mst_dirty, 0); *t = g_mst; }  // written only on this thread
    HANDLE h = t ? CreateThread(0, 0, MstSaveThread, t, 0, 0) : 0;
    if (h) CloseHandle(h); else { free(t); InterlockedExchange(&g_mst_saving, 0); }
}
// auto_moves_game.h, when it reads his moves: the game files this attack of his as movement
static int MstIsAttack(uint32_t chr, uint32_t id) {
    AcquireSRWLockShared(&g_mst_lock);
    const int i = MstFind(&g_mst, chr, id), yes = i >= 0 && g_mst.r[i].phase == MST_PHASE_ATTACK;
    ReleaseSRWLockShared(&g_mst_lock);
    return yes;
}
static int MstPhase(uint64_t a) { for (int i = 0; i < KB_MAX; ++i) if (g_mst_life[i].a == a) return g_mst_life[i].phase; return 0; }
static int MstNow(uint64_t a, uint32_t chr) {  // MST_NOW_*
    uint64_t hc = 0, hm = 0; int now = MST_NOW_LIVE;
    if (!a || !ActorHp(a, &hc, &hm) || !hc || !hm) return 0;
    __try { if (DrIsOn(a)) now |= MST_NOW_DARK | MST_NOW_REALM; } __except (EXCEPTION_EXECUTE_HANDLER) { }
    if (AbActorRealm(a) == 1) now |= MST_NOW_REALM;
    const uint32_t change = MstPhaseAction(&g_mst, chr);
    if (change) {
        const int i = MstFind(&g_mst, chr, change);
        now |= MST_NOW_PHASE | (MstPhase(a) ? MST_NOW_LOW : 0) | (i >= 0 && g_mst.r[i].phase == MST_PHASE_FREE ? MST_NOW_FREE : 0);
    }
    else if (hc * 100 <= hm * MST_LOW_PCT) now |= MST_NOW_LOW;
    return now;
}
// ActLogTick: the boss in action-log slot s starts action id. The phase change itself belongs to the state before it.
static void MstSee(int s, uint64_t a, uint32_t chr, uint32_t id) {
    if (s < 0 || s >= KB_MAX || !chr) return;
    if (g_mst_life[s].a != a) { g_mst_life[s].a = a; g_mst_life[s].phase = 0; }
    const int m = N3MoveFind(chr, id);
    if (m < 0 || N3MoveProtected(id)) return;
    const char kind = kN3Moves[m].kind;
    if (kind != 'I' && kind != 'M' && kind != 'T' && !Nioh3Training_GetMoveRepeat(chr)) {
        const int now = MstNow(a, chr);
        AcquireSRWLockExclusive(&g_mst_lock);
        MstRow* r = now ? MstGet(&g_mst, chr, id) : 0;
        if (r) ++r->seen[MstStateOf(now & MST_NOW_DARK, now & MST_NOW_LOW)];
        ReleaseSRWLockExclusive(&g_mst_lock);
        if (r) InterlockedExchange(&g_mst_dirty, 1);
    }
    const int i = MstFind(&g_mst, chr, id);
    if (i >= 0 && MstChange(&g_mst.r[i])) g_mst_life[s].phase = 1;
}
static void MstHoldEnd(const char* why) {
    if (g_mst_hold.chr) Log("MOVE STATES: the Dark Realm of boss %u is his own again (%s), entered again %d time(s)", g_mst_hold.chr, why, g_mst_hold.n);
    memset(&g_mst_hold, 0, sizeof g_mst_hold);
}
static void MstFresh(uint64_t a) {  // his fight starts over with the same actor (boss_reset.h)
    for (int i = 0; i < KB_MAX; ++i) if (g_mst_life[i].a == a) g_mst_life[i].phase = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] == a && g_slot_chr[s] == g_mst_hold.chr) MstHoldEnd("the fight starts over");
}
static int MstEnter(uint64_t a) {  // his own enter call; the sphere now
    int on = 0;
    __try { if (!DrIsOn(a)) DrSet(a, 1); on = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { on = -1; }
    return on;
}
static void MstDo(uint32_t chr, int act, DWORD now) {
    if (g_mst_hold.chr) MstHoldEnd("another pick");
    if (act & MST_DO_HOLD) { g_mst_hold.chr = chr; g_mst_hold.t = now; }
    for (int s = 0; s < N3T_SLOTS; ++s) {
        const uint64_t a = g_slot_act[s]; uint64_t hc = 0, hm = 0, ctrl = 0; int dark = -2, low = 0, phase = 0;
        if (!SlotAlive(s) || !a || g_slot_chr[s] != chr) continue;
        if (act & MST_DO_ENTER) dark = MstEnter(a);
        if ((act & MST_DO_LOW) && ActorHp(a, &hc, &hm) && hc * 100 > hm * 33) low = Nioh3Training_BossVitalsSet(s, BV_HP_PCT, 33);
        const uint32_t id = act & MST_DO_PHASE ? MstPhaseAction(&g_mst, chr) : 0;
        if (id && (ctrl = ActorCtrl(a)) != 0) { __try { DrForceNative(ctrl, id); phase = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { phase = -1; } }
        Log("MOVE STATES: boss %c (%u) into the state of the picked move: Dark Realm %d, health to a third %d, phase change 0x%X %d", 'A' + s, chr, dark, low, id, phase);
    }
}
static void MstHoldTick(DWORD now) {
    if (!g_mst_hold.chr || now - g_mst_hold.t < MST_HOLD_MS) return;
    if (!Nioh3Training_GetMoveRepeat(g_mst_hold.chr)) { MstHoldEnd("the repeat is off"); return; }
    int live = 0; g_mst_hold.t = now;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!SlotAlive(s) || !g_slot_act[s] || g_slot_chr[s] != g_mst_hold.chr) continue;
        ++live;
        if (!(g_mst_now[s] & MST_NOW_LIVE) || (g_mst_now[s] & MST_NOW_DARK)) continue;
        const int on = MstEnter(g_slot_act[s]);
        if (++g_mst_hold.n <= 20) Log("MOVE STATES: the Dark Realm of boss %c ended during his repeat, entered again: %d", 'A' + s, on);
    }
    if (!live) MstHoldEnd("he is gone");
}
static void MstTick(void) {  // pump
    static DWORD last; const DWORD now = GetTickCount();
    const LONG64 ask = InterlockedExchange64(&g_mst_ask, 0);
    if (ask) MstDo((uint32_t)(ask >> 8), (int)(ask & 0xFF), now);
    if (now - last < 100) return;
    last = now;
    for (int s = 0; s < N3T_SLOTS; ++s) InterlockedExchange(&g_mst_now[s], SlotAlive(s) && g_slot_act[s] ? MstNow(g_slot_act[s], g_slot_chr[s]) : 0);
    MstHoldTick(now);
    MstSave(now);
}
