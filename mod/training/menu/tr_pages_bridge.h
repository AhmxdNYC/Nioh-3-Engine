// tr_pages_bridge.h - the C side of Training's menu tabs (menu/training_pages.cpp). Included once, at the end of src/training.c:
// small extern "C" functions the C++ pages call for Training state that has no export (log, DLC reads, the stuck-arena read).
// Not exported from the DLL (no dllexport).
void TrPagesLog(const char* fmt, ...) {
    char b[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    Log("%s", b);
}
int TrPagesMissionEra(uint32_t id) { return TrMissionEra(id); }  // -1 unknown; 8 Keian (DLC1), 9 Shimabara (DLC2)
int TrPagesBlockChr(uint32_t chr) { return TrDlcBlockChr(chr); }  // N3_BLOCK_* (common/dlc_text.h)
int TrPagesSummonState(void) { return (int)g_tr_summon; }  // 1 = bosses can be summoned, 0 = not known yet, -1 = not on this game version
// why the game thread would not take a summon right now, NULL = it would (a pick that waited for the load asks: tr_pick_wait.h)
const char* TrPagesSummonGate(void) {
    const uint8_t* gs = GameState();
    if (gs && gs[2]) return "a loading screen is running";
    if (!gs || !PlayerChar()) return "you are not in the world yet";
    return g_rq_op || g_sp.active || g_enemy.phase ? "another summon is running" : NULL;
}
int TrPagesOwnsDlc(int bit) { return TrOwnsDlcBit(bit); }        // 1 owned, 0 not, -1 unreadable
// 'End stuck arena session' is offered while the native boss mode is on with no mission running and no Training session: a save made
// inside a Fight-now arena reloaded there (user 20261018), or a Boss Match arena whose boss is gone. Same reads as LeaveTick.
int TrPagesStuckArena(void) {
    const uint32_t bbmOff = TrIsDlc2() ? 0x26C2u : 0x26AAu;
    uint64_t cm = CharMgr(), c0 = 0;
    uint8_t bbm = 0;
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    if (!cm || !Rd64(cm, &c0) || !c0) return 0;
    __try { bbm = *(volatile uint8_t*)(c0 + bbmOff); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    MsRead(&mis, &jr, &mode);
    return bbm && !mis && !g_tr.active;
}
#include "../practice_state.h"  // TrPagesPracticeBlock
#include "../practice_rhythm.h"  // TrPagesRhythm*
// an arena pick went through from a stuck arena: its boss mode goes first (game thread: RqTick)
void TrPagesEndStuck(void) { if (TrPagesStuckArena()) InterlockedCompareExchange(&g_rq_op, 5, 0); }
// 2.0.28: Carnage start (its game reads, pattern scan and SEH game calls) is its own mod now: Carnage Select (mod/carnage).
// The Return page (tr_pages.h uReturn). Take: 1 = the Return object asked for it a moment ago (the Trips tool's gate_used), once. Again: 1 = the round restarts.
int TrPagesGateTake(void) { return TripsGateUsed("Training"); }
int TrPagesGateAgain(void) {
    if (!g_tr.active || g_rh.active) return 0;
    if (TripsFightAgain(0, "Return page")) return 1;  // the mod whose fight ended there, else this session
    InterlockedExchange(&g_gate_again, 1);
    return 1;
}
// The moves of a boss (menu/move_states_menu.h, moves/move_states_game.h). Rows: what the table knows of his moves, copied under its lock.
int TrPagesMoveRows(uint32_t chr, MstRow* out, int cap) {
    int n = 0;
    AcquireSRWLockShared(&g_mst_lock);
    for (int i = 0; i < g_mst.n && n < cap; ++i) if (g_mst.r[i].chr == chr) out[n++] = g_mst.r[i];
    ReleaseSRWLockShared(&g_mst_lock);
    return n;
}
// His picked move repeats now: MST_DO_* that the next game tick does for it.
int TrPagesMoveMatch(uint32_t chr, int want) {
    int now = 0;
    for (int s = 0; s < N3T_SLOTS && !now; ++s) if (chr && Nioh3Training_SlotChr(s) == chr) now = (int)g_mst_now[s];
    const int act = MstPlan(now, want);
    if (act & ~MST_DO_NO_REALM) InterlockedExchange64(&g_mst_ask, (LONG64)chr << 8 | act);
    return act;
}
int TrPagesMovesTake(void) { return MlkTake(); }        // slot + 1 of the boss whose moves the key asked for, once; 0 = nobody asked
int TrPagesMovesKey(int on) { return on < 0 ? g_cfg_mlk : MlkSet(on); }  // the key's switch: -1 reads it
int TrPagesWon(void) { return g_tr.active && !g_rf.session && (Nioh3Training_ReturnInfo() & 3) == 3; }  // boss defeated and a spot to go back to
