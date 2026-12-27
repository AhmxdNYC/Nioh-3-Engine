// user 2026-12-23 boss move states for 'Pick a move to repeat' (mod/shared/move_states.h). [Summon] MoveStates (default 0 = off,
// nothing recorded, no file written). ON: every boss action the action log (ActLogTick, read only) sees start is counted in the boss's
// state at that moment - regular / Dark Realm (DrIsOn, the boss's own sphere) / low-HP phase - with its run time and the boss HP %.
// Low-HP phase: a boss with a phase-change row in the file (phase = 1; Demon of Pride 0x4E42 from neutral, 0x4E44 after a Ki-break get-up,
// Nioh3-local\movelists\boss-move-names-README.md: in all 23 logged fights his '+1000' blue-fire twins start only after one of them, no
// phase field found) is in it from that action on, for the rest of that life. A boss without one: HP <= [Summon] MoveStateLowHpPct (34).
// Kept in Mods\Training\Nioh3Training_boss_moves.tsv (loaded at start, written every 10 s while it changed; a name in the file is never
// overwritten). Nioh3BossRematch reads it through Nioh3Training_MoveStateInfo (Boss moves page: state filter + names) and asks
// Nioh3Training_MoveStateMatch to put the boss in a move's state before it repeats it (Dark Realm: the boss's own enter,
// Nioh3Training_DarkRealmEnterNow; low HP: Set boss HP 33 %, = the 1/3 HP hotkey (BossKeyThirdHp; user ini: Shift + H), the game's own phase change follows).
// Reads only (DrIsOn, ActorHp); the two writes are the existing Dark Realm enter and boss HP set, only on that menu request.
#pragma once
#include "../shared/move_states.h"
#include "../shared/boss_phase_rules.h"  // user 2026-12-25: Rodrigo fire phase (built-in, not HP based)
static int DrIsOn(uint64_t chr); static void DrSet(uint64_t chr, int on);  // darkrealm/darkrealm_game.h (included later)
N3T_API int Nioh3Training_DarkRealmEnterNow(void);
N3T_API int Nioh3Training_BossVitalsSet(int slot, int what, int value);
static int g_cfg_ms, g_cfg_ms_low = 34;
static MsTable g_mst;
static volatile LONG g_ms_dirty; static DWORD g_ms_lastSave;
static struct { uint64_t a; int state, hp, phase; } g_ms_st[KB_MAX];  // per action-log slot: the boss, state + HP % at the current action's start
static void MsPath(char* p, size_t n) { snprintf(p, n, "%s/Nioh3Training_boss_moves.tsv", g_dir); }
static void MsTrLoadIni(const char* ini) {
    g_cfg_ms = GetPrivateProfileIntA("Summon", "MoveStates", 0, ini) != 0;
    g_cfg_ms_low = GetPrivateProfileIntA("Summon", "MoveStateLowHpPct", 34, ini);
    if (g_cfg_ms_low < 1 || g_cfg_ms_low > 90) g_cfg_ms_low = 34;
    int rows = 0;
    if (g_cfg_ms || GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini)) {  // user 2026-12-23: the Shift + M move list panel reads the file too (nothing recorded unless MoveStates)
        char p[MAX_PATH]; MsPath(p, sizeof p);
        FILE* f = fopen(p, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
            if (L > 0 && L < 8 * 1024 * 1024) { char* t = (char*)malloc((size_t)L + 1); if (t) { const size_t got = fread(t, 1, (size_t)L, f); t[got] = 0; rows = MsLoadText(&g_mst, t); free(t); } }
            fclose(f);
        }
        const int bpr = BprApply(&g_mst);  // user 2026-12-25: built-in phase facts (Rodrigo 0x4E35 fire phase) over the file
        if (bpr) { InterlockedExchange(&g_ms_dirty, 1); Log("MOVE STATES: built-in phase rules applied (%d row(s): Rodrigo chr 478923 fire phase = his own 0x4E35 / 0x4E40, %d later-phase moves)", bpr, BPR_LATER); }
    }
    Log("MOVE STATES: [Summon] MoveStates %d, MoveStateLowHpPct %d (bosses with no phase-change row), %d rows loaded from Nioh3Training_boss_moves.tsv (Pick a move to repeat: regular / Dark Realm / low-HP phase)", g_cfg_ms, g_cfg_ms_low, rows);
}
static void MsSave(void) {
    char p[MAX_PATH], tmp[MAX_PATH]; MsPath(p, sizeof p); snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE* f = fopen(tmp, "wb"); if (!f) return;
    MsWrite(&g_mst, f); fclose(f);
    MoveFileExA(tmp, p, MOVEFILE_REPLACE_EXISTING);
}
static int MsBossHpPct(uint64_t a) {
    uint64_t c = 0, m = 0;
    if (!ActorHp(a, &c, &m) || !m) return 0;
    const uint64_t pct = (c * 100 + m - 1) / m;
    return pct > 100 ? 100 : (int)pct;
}
static int MsLowNow(uint32_t chr, int phase, int hp) { return MsHasPhase(&g_mst, chr) ? phase : (hp > 0 && hp <= g_cfg_ms_low); }
static int MsBossState(uint64_t a, uint32_t chr, int phase, int* hpOut) {
    int dark = 0; __try { dark = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { dark = 0; }
    const int hp = MsBossHpPct(a);
    if (hpOut) *hpOut = hp;
    return MsState(dark, MsLowNow(chr, phase, hp));
}
// ActLogTick: boss in action-log slot s changed action prev -> id (prev ran 'ran' ms; prevValid 0 = first action seen for this boss)
static void MsTrChange(int s, uint64_t a, uint32_t chr, int prevValid, uint32_t prev, uint32_t id, DWORD ran) {
    if (!g_cfg_ms || s < 0 || s >= KB_MAX || !chr) return;
    if (g_ms_st[s].a != a) { g_ms_st[s].a = a; g_ms_st[s].phase = 0; prevValid = 0; }  // a new boss life: phase from scratch
    if (prevValid && prev != 0xFFFFFFFFu) { MsRecord(&g_mst, chr, prev, g_ms_st[s].state, ran, g_ms_st[s].hp); InterlockedExchange(&g_ms_dirty, 1); }
    int hp = 0;
    g_ms_st[s].state = MsBossState(a, chr, g_ms_st[s].phase, &hp);  // the phase-change action itself counts in the state before it
    g_ms_st[s].hp = hp;
    if (id != 0xFFFFFFFFu && MsIsPhase(&g_mst, chr, id)) {
        if (!g_ms_st[s].phase) Log("MOVE STATES: chr %u did its phase change 0x%X at HP %d %%: low-HP phase from its next move (this life)", chr, id, hp);
        g_ms_st[s].phase = 1;
    }
}
// user 2026-12-23 ("when I choose the blue 3rd phase transform, it works but then he leaves the dark realm"): the phase-change action
// (Demon of Pride 0x4E42 / 0x4E44, also the one MoveStateMatch forces for a low-HP pick) ends his Dark Realm the game's own way. A repeat
// picked while the boss is in his Dark Realm (or a Dark Realm move) now holds him in it while that repeat runs: when his sphere is gone,
// his own enter call (DrSet = 9BB02C, the 'Enter Dark Realm now' path) runs again, at most every MS_HOLD_MS. Ends when the repeat is
// stopped, the boss is gone / dead, or a field boss reset (MsDarkHoldClear). Only the boss whose move was picked.
N3T_API int Nioh3Training_MoveRepeatOn(uint32_t chr);  // moves/move_hooks.h
enum { MS_HOLD_MS = 1500 };
static struct { uint32_t chr; uint64_t a; DWORD last; int n; } g_ms_hold;
static void MsDarkHoldClear(const char* why) {
    if (g_ms_hold.chr) Log("MOVE STATES: Dark Realm hold for chr %u ended (%s), re-entered %d time(s)", g_ms_hold.chr, why, g_ms_hold.n);
    g_ms_hold.chr = 0; g_ms_hold.a = 0; g_ms_hold.n = 0;
}
static void MsDarkHoldTick(DWORD now) {
    if (!g_ms_hold.chr) return;
    if (!Nioh3Training_MoveRepeatOn(g_ms_hold.chr)) { MsDarkHoldClear("repeat stopped"); return; }
    uint64_t a = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s] && g_slot_chr[s] == g_ms_hold.chr) { a = g_slot_act[s]; break; }
    uint64_t hc = 0, hm = 0;
    if (!a || a != g_ms_hold.a || !ActorHp(a, &hc, &hm) || !hc) { MsDarkHoldClear("boss gone"); return; }
    if (now - g_ms_hold.last < MS_HOLD_MS) return;
    int on = 1; __try { on = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { on = 1; }
    if (on) return;
    g_ms_hold.last = now;
    __try { DrSet(a, 1); on = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { on = -1; }
    if (++g_ms_hold.n <= 20) Log("MOVE STATES: Dark Realm hold chr %u: his Dark Realm ended during the repeat -> his own enter call again, sphere now %d (#%d)", g_ms_hold.chr, on, g_ms_hold.n);
}
static void MsTrTick(DWORD now) {
    __try { MsDarkHoldTick(now); } __except (EXCEPTION_EXECUTE_HANDLER) { g_ms_hold.chr = 0; }
    if (!g_cfg_ms || !InterlockedCompareExchange(&g_ms_dirty, 0, 0) || now - g_ms_lastSave < 10000) return;
    g_ms_lastSave = now; InterlockedExchange(&g_ms_dirty, 0); MsSave();
}
N3T_API int Nioh3Training_MoveStatesOn(void) { return g_cfg_ms; }
// state counts + name of a boss move: 1 = known, 0 = not seen / not in the file, -1 = MoveStates off, -2 = caller record too small
N3T_API int Nioh3Training_MoveStateInfo(uint32_t chr, uint32_t id, void* out, int size) {
    if (!g_cfg_ms) return -1;
    if (!out || size < (int)sizeof(MsInfo)) return -2;
    const int i = MsFind(&g_mst, chr, id);
    MsInfoOf(i >= 0 ? &g_mst.r[i] : 0, (MsInfo*)out);
    return i >= 0;
}
// the live state of boss chr now (bit 1 = Dark Realm, bit 2 = low-HP phase), -1 = no live boss with that chr
N3T_API int Nioh3Training_MoveBossState(uint32_t chr) {
    if (!chr) return -1;
    for (int s = 0; s < KB_MAX; ++s) {
        const uint64_t a = g_ms_st[s].a; if (!a) continue;
        if (g_alw[s].a != a || g_alw[s].chr != chr || !g_alw[s].valid) continue;
        int dark = 0; __try { dark = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { dark = 0; }
        return (dark ? 1 : 0) | (MsLowNow(chr, g_ms_st[s].phase, MsBossHpPct(a)) ? 2 : 0);
    }
    return -1;
}
// put boss chr in the state a picked move belongs to, before it repeats it: MS_DARK = enter its Dark Realm (its own enter event), MS_LOW =
// HP to 33 % (Set boss HP %, the 1/3 HP hotkey path) and, for a boss with a known phase-change action, that action started now. Returns bits
// done (1 Dark Realm requested, 2 HP set, 4 phase change started), 0 = already in that state / nothing to do, -1 = no live boss, -2 = that
// boss has no Dark Realm.
// user 2026-12-23: also called for a regular move (state MS_REG); bit 8 = Dark Realm held while the repeat runs (see MsDarkHoldTick).
N3T_API int Nioh3Training_MoveStateMatch(uint32_t chr, int state) {
    const int now = Nioh3Training_MoveBossState(chr);
    if (now < 0) { if (state == MS_DARK || state == MS_LOW) Log("MOVE STATES: match %s for chr %u: no live boss", MsStateName(state), chr); return state == MS_DARK || state == MS_LOW ? -1 : 0; }
    int done = 0;
    if ((now & 1) || state == MS_DARK) {  // in his Dark Realm now (or a Dark Realm move): keep him in it while this repeat runs
        uint64_t a = 0;
        for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s] && g_slot_chr[s] == chr) { a = g_slot_act[s]; break; }
        if (a) { g_ms_hold.chr = chr; g_ms_hold.a = a; g_ms_hold.last = GetTickCount(); g_ms_hold.n = 0; done |= 8;
                 Log("MOVE STATES: Dark Realm hold ON for chr %u (%s move picked while %s)", chr, MsStateName(state), (now & 1) ? "in his Dark Realm" : "entering it"); }
    }
    if (state != MS_DARK && state != MS_LOW) return done;
    if (state == MS_DARK && !(now & 1)) {
        const int r = Nioh3Training_DarkRealmEnterNow();
        if (r != 1) { Log("MOVE STATES: match Dark Realm for chr %u: no Dark Realm (%d)", chr, r); return -2; }
        done |= 1;
    }
    if (state == MS_LOW && !(now & 2)) {
        const BprRule* br = BprFind(chr);  // user 2026-12-25: a phase that is not HP based (Rodrigo) never touches the boss HP
        for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s] && g_slot_chr[s] == chr) {
            if (!(br && br->noHp) && Nioh3Training_BossVitalsSet(s, BV_HP_PCT, 33)) done |= 2;
            // user 2026-12-23: a boss whose later phase starts with its own phase-change action (a phase = 1 row; Demon of Pride 0x4E42)
            // plays that action now (SetActionID's forced transition 66C4A8, the Repeat move path), so its phase flag is set by the game
            // itself before the picked move repeats. The most used phase-change row wins.
            const uint32_t pc = BprPhaseAction(&g_mst, chr);
            if (pc) {
                const uint64_t ctrl = ActorCtrl(g_slot_act[s]); int ok = 0;
                if (ctrl) __try { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)pc, 0, 0.0f); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = -1; }
                Log("MOVE STATES: match low-HP phase for chr %u: phase-change action 0x%X forced -> %d", chr, pc, ok);
                if (ok == 1) done |= 4;
            }
            break;
        }
    }
    Log("MOVE STATES: match %s for chr %u: state now %d -> did %d (1 = Dark Realm enter requested, 2 = HP set to 33 %%, 4 = phase change started, 8 = Dark Realm held)", MsStateName(state), chr, now, done);
    return done;
}
// user 2026-12-25 ("add the option to instantly put him in that state"): the boss's later phase for the Move list page's 'Start his ...
// now' row. Nioh3Training_MovePhaseInfo: his phase-change action (0 = this boss has no known later phase), noHp (1 = the phase is not HP
// based: no HP change), name / tab text (UTF-8, may be empty for a boss with only a file phase row). Nioh3Training_MovePhaseStart = the
// MS_LOW state match (his own phase-change action played the Repeat move way; HP 1/3 first only for an HP-based phase, Demon of Pride).
N3T_API int Nioh3Training_MovePhaseInfo(uint32_t chr, int* noHp, char* name, int nameN, char* tab, int tabN) {
    const BprRule* br = BprFind(chr);
    const uint32_t pc = BprPhaseAction(&g_mst, chr);
    if (noHp) *noHp = br && br->noHp;
    if (name && nameN > 0) snprintf(name, (size_t)nameN, "%s", br ? br->name : "later phase");
    if (tab && tabN > 0) snprintf(tab, (size_t)tabN, "%s", br ? br->tab : "");
    return (int)pc;
}
N3T_API int Nioh3Training_MovePhaseStart(uint32_t chr) {
    const int r = Nioh3Training_MoveStateMatch(chr, MS_LOW);
    Log("MOVE STATES: 'Start his later phase now' for chr %u -> %d", chr, r);
    return r;
}
