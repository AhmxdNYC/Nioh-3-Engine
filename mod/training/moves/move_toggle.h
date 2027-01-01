// Included by training.c after the training-session and boss ownership helpers.
#include "../../common/boss_moves.h"
#include "../../shared/pattern_skip.h"  /* #163749: PSkip_Off on a pattern miss (also when a test includes this header alone) */
#include "../../common/game_read.h"
#include "../../common/ini_read.h"

// Parts, in this order (each uses the ones above it): veto -> repeat -> hooks -> last-move recorder; below: repeat lifecycle, ticks, prefs.
#include "move_veto.h"
#include "move_repeat.h"
#include "move_hooks.h"
#include "move_last.h"
// user #14462 (live 22:23:12): a boss summoned / respawned while its character still has a repeat armed inherited the old boss's state (same
// AI state address, sequence phase, last start), so it was handled as 'busy' and its own AI fought. Game thread (spawn watch): the repeat
// state starts over for the new boss and the first repeat waits one full gap (the boss stands still first). 1 = this character repeats.
static int MvRepFresh(uint32_t chr) {
    const int i = MvRepFind(chr); if (i < 0 || !g_rep_id[i]) return 0;
    const DWORD now = GetTickCount();
    g_rep_st[i] = 0; g_rep_phase[i] = 0; g_rep_kmax[i] = -1; MvRoundReset(i);
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = now ? now : 1; g_rep_li[i] = 0;  // human #68578: a 'Last 2 / 3' cycle starts over
    Log("REPEAT chr %u 0x%X%s: new boss, repeat state reset, first repeat after the %d ms gap", chr, (uint32_t)g_rep_id[i], g_rep_seq[i] ? " sequence" : "", MvGapFor(chr));
    return 1;
}
static DWORD WINAPI MvRepGapSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH], v[16]; TrIniPath(ini);
    snprintf(v, sizeof v, "%d", g_cfg_rep_gap); WritePrivateProfileStringA("Training", "RepeatGapMs", v, ini);
    WritePrivateProfileStringA(0, 0, 0, ini); return 0;
}
// bridge 12958: Training menu 'Repeat delay' slider. Clamped 0..10000 ms, applies to the next pick, persist = save [Training] RepeatGapMs.
N3T_API int Nioh3Training_GetRepeatGap(void) { return g_cfg_rep_gap; }
static DWORD WINAPI MvRepFlowSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH]; TrIniPath(ini);
    WritePrivateProfileStringA("Training", "RepeatFlow", g_cfg_rep_flow ? "1" : "0", ini); WritePrivateProfileStringA(0, 0, 0, ini); return 0;
}
// human #122193: 1 = Flow, 0 = Pause between the moves of a Repeat last 2 / 3 cycle
N3T_API int Nioh3Training_GetRepeatFlow(void) { return g_cfg_rep_flow; }
N3T_API int Nioh3Training_SetRepeatFlow(int on, int persist) {
    g_cfg_rep_flow = on ? 1 : 0;
    Log("REPEAT between moves: %s%s", on ? "Flow" : "Pause", persist ? " (saved to ini)" : "");
    if (persist) { HANDLE t = CreateThread(0, 0, MvRepFlowSaveThread, 0, 0, 0); if (t) CloseHandle(t); }
    return g_cfg_rep_flow;
}
// human #122193: Stand still Flow: ms into the running member at which the drill starts the next one (0 = wait for idle as before). Only
// inside a Last 2 / 3 cycle (no gap before the next member), only while an attack (not a reaction / rest) runs, only once learned.
static DWORD MvHandFlowWhy(uint32_t chr, uint32_t id, uint32_t cur, const char** why) {
    const int i = MvRepFind(chr);
    if (!g_cfg_rep_flow) { *why = "Between moves = Pause"; return 0; }
    if (i < 0 || !MvRepLive(i)) { *why = "no live repeat"; return 0; }
    if (g_rep_nlist[i] < 2 || g_rep_lastn[i] < 2) { *why = "not a Repeat last 2 / 3 cycle"; return 0; }
    if (MvGapEff(i, chr) != 0) { *why = "last member of the cycle (the gap comes next)"; return 0; }
    if (!MvRepAtk(i, chr, cur)) { *why = "current action is not an attack"; return 0; }
    if (N3MoveUnsafe(chr, cur) || N3MoveProtected(cur)) { *why = "current action unsafe / protected"; return 0; }
    const DWORD ms = MvHandGet(chr, id);
    *why = ms ? "learned" : "no chain point learned for this move yet";
    return ms;
}
static DWORD MvHandFlow(uint32_t chr, uint32_t id, uint32_t cur) {
    const char* why = ""; const DWORD ms = MvHandFlowWhy(chr, id, cur, &why);
    if (g_cfg_rp) {  // log once per (move, current action, reason)
        static uint32_t lid, lcur; static const char* lwhy;
        if ((id != lid || cur != lcur || why != lwhy) && RpOk()) Log("REPPROBE chr %u flow check: member 0x%X during 0x%X -> %lu ms (%s)", chr, id, cur, ms, why);
        lid = id; lcur = cur; lwhy = why;
    }
    return ms;
}
N3T_API int Nioh3Training_SetRepeatGap(int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > MV_REP_GAP_MAX) ms = MV_REP_GAP_MAX;
    g_cfg_rep_gap = ms;
    Log("REPEAT gap %d ms%s", ms, persist ? " (saved to ini)" : "");
    if (persist) { HANDLE t = CreateThread(0, 0, MvRepGapSaveThread, 0, 0, 0); if (t) CloseHandle(t); }
    return ms;
}
struct MvGapSave { uint32_t chr; int ms; };
static DWORD WINAPI MvGapChrSaveThread(LPVOID p) {
    struct MvGapSave* g = (struct MvGapSave*)p; char ini[MAX_PATH], sec[40], v[16]; TrIniPath(ini);
    snprintf(sec, sizeof sec, "Moves.%u", g->chr); snprintf(v, sizeof v, "%d", g->ms); WritePrivateProfileStringA(sec, "RepeatGapMs", v, ini);
    WritePrivateProfileStringA(0, 0, 0, ini); HeapFree(GetProcessHeap(), 0, g); return 0;
}
// user #14309: per-boss gap (Boss X page). Clamped 0..10000 ms; persist = save [Moves.<chr>] RepeatGapMs. Returns the new value, -1 = table full / no boss.
N3T_API int Nioh3Training_GetRepeatGapChr(uint32_t chr) { return MvGapFor(chr); }
N3T_API int Nioh3Training_SetRepeatGapChr(uint32_t chr, int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > MV_REP_GAP_MAX) ms = MV_REP_GAP_MAX;
    if (!MvGapPut(chr, ms)) return -1;
    Log("REPEAT chr %u gap %d ms%s", chr, ms, persist ? " (saved to ini)" : "");
    if (persist) {
        struct MvGapSave* g = (struct MvGapSave*)HeapAlloc(GetProcessHeap(), 0, sizeof *g);
        if (g) { g->chr = chr; g->ms = ms; HANDLE t = CreateThread(0, 0, MvGapChrSaveThread, g, 0, 0); if (t) CloseHandle(t); else HeapFree(GetProcessHeap(), 0, g); }
    }
    return ms;
}
// bridge 12958: game thread (pump). The native idle the boss gets during the gap runs ~6 s before the AI picks again (live 19:35: 1000 ms set,
// 6.0 s measured), so when the gap has passed and the boss is still in idle 0x2 the repeated move is started with SetActionID's forced
// transition 66C4A8(ctrl, id, 0, 0.0) (the KiBreakActFix path).
// human 2026-12-10 (RepeatProbe: Takeda Last 2 in Fight normally, 0x4E41 ran 4703 ms to its end before 0x4E44, the boss's own chain is at 2765 ms):
// in Fight normally the hand-over (#122170) needs an AI pick inside the move's recovery, and Takeda's AI makes none until the move has
// ended, so the whole recovery plays as a pause. With Between moves = Flow, inside a Last 2 / 3 cycle (no gap before the next member) the
// next member now starts at the learned chain point (MvHandGet, the same HANDOVER times the Stand still drill uses), counted from the
// first frame the member is read playing. The gap after the last member is unchanged. Not in Stand still (the drill does it there).
static void MvFlowTick(int i, DWORD now) {
    const uint32_t chr = (uint32_t)g_rep_chr[i], rep = (uint32_t)g_rep_id[i]; const uint64_t st = g_rep_fst[i];
    if (!chr || !rep || !st || g_rep_seq[i] || !g_cfg_rep_flow || g_rep_lastn[i] < 2 || g_rep_nlist[i] < 2 || MvRepStanding(chr)) { g_rep_ft0[i] = 0; return; }
    if (MvBossChr(st) != chr) { g_rep_fst[i] = 0; g_rep_ft0[i] = 0; return; }
    const uint32_t cur = ActIdOf(st);
    if (g_rep_fid[i] != rep) { g_rep_fid[i] = rep; g_rep_ft0[i] = 0; }
    if (cur == rep && !g_rep_ft0[i]) g_rep_ft0[i] = now ? now : 1;
    if (!g_rep_ft0[i]) return;  // not playing yet
    if (MvGapEff(i, chr) != 0) {  // the last member: when it is back at rest the round ends NOW, so the gap is the pause (was: ~6 s until the AI's next pick)
        if ((cur == 2 || MvRest(chr, cur) || MvStepAfter(chr, rep, cur)) && !g_rep_end[i]) {
            g_rep_aft[i] = 1; g_rep_end[i] = now ? now : 1; g_rep_st[i] = st; MvRoundReset(i); g_rep_ft0[i] = 0;
            if (RpOk()) Log("REPPROBE chr %u cycle end: 0x%X back at rest (0x%X), gap %d ms starts now", chr, rep, cur, MvGapEff(i, chr));
        }
        return;
    }
    const DWORD hm = MvHandGet(chr, rep), ran = now - g_rep_ft0[i];
    if (!hm || ran < hm) return;
    g_rep_ft0[i] = 0;  // one decision per member
    const uint32_t nx = g_rep_list[i][g_rep_li[i] % g_rep_nlist[i]];
    const char* why = cur == 0xFFFFFFFFu || cur == 2 || MvRest(chr, cur) ? "already back at rest" : !MvRepAtk(i, chr, cur) ? "not in an attack (reaction / step)"
                    : N3MoveUnsafe(chr, cur) || N3MoveProtected(cur) ? "current action unsafe / protected" : MvLastUnsafe(chr, nx) ? "next member unsafe" : MvChasing(st) ? "chasing" : 0;
    if (why) { if (RpOk()) Log("REPPROBE chr %u flow (Fight normally): no hand-over from 0x%X at %lu ms (learned %lu): %s, action 0x%X", chr, rep, ran, hm, why, cur); return; }
    MV_PREFORCE(st);
    const uint32_t id = MvRepNext(i);
    int ok = 1;
    __try { MV_FORCE(st, id); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; MvRoundReset(i);
    LONG n = InterlockedIncrement(&g_rep_count[i]);
    if (n <= 500) Log("REPEAT chr %u flow: 0x%X -> 0x%X %lu ms in (the boss's own chain point, Fight normally)%s, action now 0x%X", chr, rep, id, ran, ok ? "" : " FAULTED", ActIdOf(st));
}
// user 2026-12-25 (Rodrigo 0x59D8 repeat, live 12:11:03.8 move back in idle 0x2 -> 12:11:11.06 forced 'after 1000 ms idle', boss idle 7.3 s):
// a single-move repeat only started its gap at the AI's NEXT pick after the move, and the native idle runs ~6 s before that pick, so the
// pause was ~6 s + the gap. The pump now ends the round on the first frame the boss is back at rest after the repeated move was read
// playing (same rule MvFlowTick uses for the last member of a Last 2 / 3 cycle), so the gap is measured from the move's real end.
// Not for sequences (MvSeqTrack ends those), Stand still (the drill plays the repeat) or a gap of 0 / inside a cycle (chain rules).
static void MvEndTick(int i, DWORD now) {
    const uint32_t chr = (uint32_t)g_rep_chr[i], rep = (uint32_t)g_rep_id[i]; const uint64_t st = g_rep_fst[i];
    if (!chr || !rep || !st || g_rep_seq[i] || !g_rep_last[i] || MvRepStanding(chr)) return;
    if (MvBossChr(st) != chr) return;
    const uint32_t cur = ActIdOf(st);
    if (g_rep_end[i]) { MvAftNote(i, chr, cur); return; }
    if (cur == rep) { g_rep_pseen[i] = g_rep_last[i]; return; }
    if (MvGapEff(i, chr) <= 0 || g_rep_pseen[i] != g_rep_last[i] || !(cur == 2 || MvRest(chr, cur) || MvStepAfter(chr, rep, cur))) return;
    g_rep_aft[i] = 1; g_rep_end[i] = now ? now : 1; g_rep_st[i] = st; g_rep_pseen[i] = 0; MvRoundReset(i);
    if (RpOk()) Log("REPPROBE chr %u move end: 0x%X back at rest (0x%X), gap %d ms starts now", chr, rep, cur, MvGapEff(i, chr));
}
static __attribute__((noinline)) void MvRepTick(void) {
    __try { MvLastTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // human #68578 recorder (read only)
    DWORD now = GetTickCount();
    for (int i = 0; i < MV_REP_MAX; ++i) {
        if (!MvRepLive(i)) continue;  // Boss Match: only a repeat armed during the match (#59523)
        // A combo while the Training session's own boss stands still: the slot hold takes him over (he keeps standing still), its round mode plays the combo
        if (g_cmb[i].on && MvRepStanding((uint32_t)g_rep_chr[i])) MvCmbTakeHold((uint32_t)g_rep_chr[i]);
        // user 2026-12-25 v2: combo mode follows the AI's own picks only (move_combo.h): no pump force / flow / gap end here
        if (g_cmb[i].on && !MvRepStanding((uint32_t)g_rep_chr[i])) {
            // user 2026-12-25 17:0x (option 2): a combo armed under Stand still runs in Stand still round mode (MvCmbSsTick): his AI is on
            // only while a round plays (the head starts, every piece and its loops are his own), Stand still holds him in the gap, and
            // the repeat stopping gives Stand still back. Was (16:01): one lift for the whole repeat with every other attack held in rest,
            // so he waited forever for a fresh head pick (16:23-16:31), or the head-only hand-over cut the middle piece (16:39:38).
            if (!g_cmb[i].ss && !g_cmb[i].lift && MvCmbAiHeld((uint32_t)g_rep_chr[i])) {
                g_cmb[i].ss = 1; g_cmb[i].phase = 0; g_cmb[i].tWant = now ? now : 1; g_cmb[i].np = 0;
                Log("COMBO chr %u %s: Stand still round mode: his AI is on only while each round plays (head %s, every piece his own), Stand still holds him in the gap; Stand still stays when the repeat stops",
                    (uint32_t)g_rep_chr[i], g_cmb[i].name, g_cmb[i].force ? "forced from rest with his AI on" : "his own plan");
                if (g_mv_say) g_mv_say("Combo: Fight normally while repeating, Stand still comes back when you stop");
            }
            if (g_cmb[i].ss || !MvCmbAiHeld((uint32_t)g_rep_chr[i])) {
                __try { if (g_cmb[i].ss) MvCmbSsTick(i, now); MvComboTick(i, now); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cmb[i].st = 0; }
                continue;
            }
        }
        __try { MvFlowTick(i, now); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rep_fst[i] = 0; }  // human 2026-12-10 Fight normally Flow
        __try { MvEndTick(i, now); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rep_fst[i] = 0; }  // user 2026-12-25: gap from the move's real end
        uint32_t chr = (uint32_t)g_rep_chr[i], rep = (uint32_t)g_rep_id[i]; uint64_t st = g_rep_st[i];
        if (chr && rep && st && g_rep_seq[i]) {  // user #14423: sequence mode follows the real action every frame
            if (MvBossChr(st) != chr) { g_rep_st[i] = 0; g_rep_phase[i] = 0; continue; }
            const uint32_t cur = ActIdOf(st);
            if (MvSeqTrack(i, chr, cur, now) || !MvRest(chr, cur)) continue;  // the chain advances, or not back in idle yet: never forced
            // user #14462: forced only from the gap (phase 0), never again while a request is pending (phase 1 waits SEQ_START_MS, then the gap)
            const DWORD since = g_rep_end[i] ? now - g_rep_end[i] : 0;
            if (g_rep_phase[i] != 0 || !g_rep_end[i] || since < (DWORD)MvGapFor(chr)) continue;
            if (MvChasing(st)) continue;
            MV_PREFORCE(st);
            int ok = 1;
            __try { MV_FORCE(st, rep); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
            LONG n = InterlockedIncrement(&g_rep_count[i]);
            if (n <= 500) Log("REPEAT chr %u sequence forced head 0x%X after %lu ms idle (#%ld, gap %d ms)%s, now 0x%X", chr, rep, since, n, MvGapFor(chr), ok ? "" : " FAULTED", ActIdOf(st));
            MvSeqRequest(i, now, cur);  // forced from idle
            continue;
        }
        if (!chr || !rep || !st || !g_rep_end[i] || now - g_rep_end[i] < (DWORD)MvGapEff(i, chr)) continue;
        if (MvBossChr(st) != chr) { g_rep_st[i] = 0; continue; }
        if (MvChasing(st)) continue;  // user #13787: no repeat forced from range while aggro ON brings the boss closer
        uint32_t cur = ActIdOf(st);
        if (!MvRest(chr, cur)) { if (cur != 0xFFFFFFFFu && !(g_rep_aft[i] && MvStepAfter(chr, rep, cur))) g_rep_st[i] = 0; continue; }
        rep = MvRepNext(i);  // human #68578
        int ok = 1;
        __try { MV_FORCE(st, rep); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        LONG n = InterlockedIncrement(&g_rep_count[i]);
        if (n <= 500) Log("REPEAT chr %u forced 0x%X after %lu ms idle (#%ld, gap %d ms)%s, now 0x%X", chr, rep, now - g_rep_end[i], n, MvGapFor(chr), ok ? "" : " FAULTED", ActIdOf(st));
        g_rep_last[i] = now ? now : 1; g_rep_end[i] = 0; g_rep_st[i] = 0; MvRoundReset(i);
    }
}
static void MvLoadPrefs(const char* ini) {
    g_cfg_rep_flow = IniBool("Training", "RepeatFlow", 1, ini);  // human #122193
    g_cfg_rep_gap = IniClampI(IniInt("Training", "RepeatGapMs", 2000, ini), 0, MV_REP_GAP_MAX);
    for (int i = 0; i < N3_MOVE_COUNT; ++i) {
        char section[40], key[24];
        if (i == 0 || kN3Moves[i].chr != kN3Moves[i - 1].chr) {  // user #14309: per-boss gap, once per character
            snprintf(section, sizeof section, "Moves.%u", kN3Moves[i].chr);
            const int gap = (int)GetPrivateProfileIntA(section, "RepeatGapMs", -1, ini);
            if (gap >= 0) MvGapPut(kN3Moves[i].chr, gap > MV_REP_GAP_MAX ? MV_REP_GAP_MAX : gap);
        }
        MvIniKey(kN3Moves[i].chr, kN3Moves[i].id, section, sizeof section, key, sizeof key);
        int value = (int)GetPrivateProfileIntA(section, key, -1, ini);
        if (value == 0 || value == 1) {
            InterlockedExchange(&g_mv_pref[i], value ? 1 : 2);
            if (!value && !N3MoveProtected(kN3Moves[i].id)) InterlockedExchange(&g_mv_install_pending, 1);
        }
    }
}
static void MvTick(void) {
    LONG cur = g_tr.active ? (LONG)g_tr.chr : 0;
    if (!cur) for (int i = g_nsp - 1; i >= 0; --i) if (g_sp_actor[i] && g_sp_chr[i]) { cur = (LONG)g_sp_chr[i]; break; }  // bridge 12666: summoned (no session) boss
    InterlockedExchange(&g_mv_current_chr, cur);
    if (InterlockedExchange(&g_mv_install_pending, 0)) MvInstall();
}
