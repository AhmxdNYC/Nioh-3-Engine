// AI select / commit hooks, install, move-page exports and MvRepArm (part of move_toggle.h, rewrite M8).
#pragma once
// the repeated move, (sequence repeat, user #14423) any part of the repeated chain, or a follow-up piece MvFollow passed this round: never
// vetoed at commit even when switched OFF
static int MvCmbIdx(const MvCombo* c, uint32_t a);  // move_combo.h
static int MvRepAllows(uint32_t chr, uint32_t id) {
    int i = MvRepFind(chr); if (i < 0 || !g_rep_id[i]) return 0;
    return (uint32_t)g_rep_id[i] == id || (g_rep_seq[i] && MvSeqIndex(i, id) >= 0) || MvPassed(i, id)  // + the game's own next pieces (#14710)
        || (g_cmb[i].on && MvCmbIdx(&g_cmb[i], id) >= 0);  // user 2026-12-25 v2: combo pieces (his own picks) are never vetoed
}
#include "move_combo.h"  // user 2026-12-25 v2: combo mode (the AI's own picks only)
static uint32_t h_mvsel(uint64_t st, uint64_t tr) {
    uint32_t raw = o_mvsel(st, tr);
    { uint32_t c = 0; int h = 0; __try { h = MvComboPick(st, tr, raw, &c); } __except (EXCEPTION_EXECUTE_HANDLER) { h = 0; } if (h) return c; }
    uint32_t rep = MvRepeatPick(st, raw);
    if (g_cfg_rp && raw != 0xFFFF && raw != 0xFFFFFFFFu) {  // human 2026-12-10 RepeatProbe: every AI pick of a repeated boss
        const uint32_t pc = MvBossChr(st); const int pi = MvRepFind(pc);
        if (pi >= 0 && g_rep_id[pi] && RpOk()) Log("REPPROBE chr %u AI pick 0x%X during 0x%X -> %s 0x%X | member 0x%X li %d/%d gap %d seen %lu ms end %lu ms",
            pc, raw, ActIdOf(st), rep ? "repeat gives" : "native", rep ? rep : raw, (uint32_t)g_rep_id[pi], g_rep_li[pi], g_rep_nlist[pi], MvGapEff(pi, pc),
            g_rep_seen[pi] ? GetTickCount() - g_rep_seen[pi] : 0UL, g_rep_end[pi] ? GetTickCount() - g_rep_end[pi] : 0UL);
    }
    if (rep) { const int k = MvRepFind(MvBossChr(st)); if (k >= 0) g_rep_fst[k] = st; return rep; }  // human 2026-12-10: MvFlowTick follows this state
    uint32_t id = IhSelect(st, raw);
    uint32_t chr = MvBossChr(st);
    if (!chr || !MvBlocked(chr, id)) return id;
    for (int i = 0; i < 8; ++i) {
        uint32_t r = o_mvsel(st, tr);
        if (!MvBlocked(chr, r)) {
            InterlockedIncrement(&g_mv_rerolls);
            if (g_mv_rerolls < 200) Log("MOVETOG reroll chr %u 0x%X -> 0x%X (state %p)", chr, id, r, (void*)st);
            return r;
        }
    }
    InterlockedIncrement(&g_mv_vetoes);
    if (g_mv_vetoes < 200) Log("MOVETOG select veto chr %u 0x%X -> 0x%X (state %p)", chr, id, g_mv_fallback, (void*)st);
    // 0xFFFF made Shingen retry forever; idle lets his AI pick again (#10001).
    return g_mv_fallback;
}
static uint64_t h_mvcom(uint64_t st, uint32_t id, uint64_t tbl, int layer, uint64_t slot) {
    uint32_t vchr = MvBossChr(st);
    if (vchr && MvBlocked(vchr, id) && !MvRepAllows(vchr, id)) {
        InterlockedIncrement(&g_mv_vetoes);
        if (g_mv_vetoes < 200) Log("MOVETOG commit veto chr %u 0x%X (state %p)", vchr, id, (void*)st);
        id = 0xFFFF; // native refuses before any write
    }
    return o_mvcom(st, id, tbl, layer, slot);
}
static void MvInstall(void) {
    if (g_mv_hooked) return;
    static const uint8_t selp[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x30};
    static const uint8_t comp[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    if (memcmp((void*)(B + Grva(0x35EF04)), selp, 15) || memcmp((void*)(B + Grva(0x35BC68)), comp, 15)) {
        Log("MoveToggle: prologue mismatch (35EF04/35BC68), not installed"); PSkip_Off("Training", "MoveToggle", NULL);  /* #163749 */ InterlockedExchange(&g_mv_hooked, -1); return;
    }
    HOOK_SET(o_mvsel, Grva(0x35EF04), 15, (void*)h_mvsel);
    HOOK_SET(o_mvcom, Grva(0x35BC68), 15, (void*)h_mvcom);
    InterlockedExchange(&g_mv_hooked, o_mvsel && o_mvcom ? 1 : -1);
    Log("MoveToggle hooks %s (35EF04 select, 35BC68 commit)", g_mv_hooked == 1 ? "installed" : "FAILED");
}
static void MvSet(const uint32_t* ids, int n) {
    AcquireSRWLockExclusive(&g_mv_legacy_lock);
    g_mv_nblock = 0;
    for (int i = 0; i < n && i < 64; ++i) g_mv_block[i] = ids[i];
    g_mv_nblock = n > 64 ? 64 : n;
    ReleaseSRWLockExclusive(&g_mv_legacy_lock);
    if (n > 0) MvInstall();
    Log("MoveToggle: %d legacy blocked id(s)%s", g_mv_nblock, g_mv_hooked == 1 ? "" : " (hooks NOT installed)");
    for (int i = 0; i < g_mv_nblock; ++i) Log("  block 0x%X", g_mv_block[i]);
}
static void MvIniKey(uint32_t chr, uint32_t id, char* section, size_t cap, char* key, size_t kcap) {
    snprintf(section, cap, "Moves.%u", chr); snprintf(key, kcap, "0x%X", id);
}
static volatile LONG g_mv_view_slot = -1;  // bridge 12666: the move page shows this slot's boss (-1 = current boss)
N3T_API void Nioh3Training_SetMoveSlot(int slot) { InterlockedExchange(&g_mv_view_slot, slot); }
static uint32_t MlpMenuChr(void);  // move_list_panel_game.h: the Shift + M Move list page's boss while that page is open (user 2026-12-23)
N3T_API uint32_t Nioh3Training_GetMoveBoss(void) {
    LONG vs = g_mv_view_slot; if (vs >= 0) { uint32_t c = Nioh3Training_SlotChr((int)vs); if (c) return c; }
    { const uint32_t mc = MlpMenuChr(); if (mc) return mc; }
    return (uint32_t)InterlockedCompareExchange(&g_mv_current_chr, 0, 0);
}
N3T_API int Nioh3Training_GetMoveHookStatus(void) {
    return (int)InterlockedCompareExchange(&g_mv_hooked, 0, 0);
}
N3T_API int Nioh3Training_GetMoveAllowed(uint32_t chr, uint32_t id) {
    if (N3MoveFind(chr, id) < 0) return -1;
    return !MvBlocked(chr, id);
}
N3T_API int Nioh3Training_SetMoveAllowed(uint32_t chr, uint32_t id, int allowed, int persist) {
    int index = N3MoveFind(chr, id);
    if (index < 0 || N3MoveProtected(id) || id == g_mv_fallback) return 0;
    InterlockedExchange(&g_mv_pref[index], allowed ? 1 : 2);
    if (MvBossMatch()) { InterlockedExchange(&g_mv_bmpref[index], allowed ? 1 : 2); InterlockedExchange(&g_mv_bmgen[index], g_bm_gen); }  // #59523
    if (!allowed) InterlockedExchange(&g_mv_install_pending, 1);
    if (persist) {
        char ini[MAX_PATH], section[40], key[24];
        TrIniPath(ini);
        MvIniKey(chr, id, section, sizeof section, key, sizeof key);
        if (!WritePrivateProfileStringA(section, key, allowed ? "1" : "0", ini)) {
            Log("MOVEMENU save FAILED chr %u action 0x%X error %lu", chr, id, GetLastError());
            return -1; // applied in memory, persistence failed
        }
    }
    Log("MOVEMENU chr %u action 0x%X %s%s", chr, id, allowed ? "ON" : "OFF", persist ? " saved" : "");
    return 1;
}
static inline int MvRepStanding(uint32_t chr);  // drill.h / training.c: 1 = Stand still holds this boss (the drill plays the repeat)
// bridge 12953: on = 1 repeats (chr, id), on = 0 stops that boss's repeat. 1 = done, 0 = unknown move / table full.
static int MvRepArm(uint32_t chr, uint32_t id, int on, int seq);
N3T_API int Nioh3Training_SetMoveRepeat(uint32_t chr, uint32_t id, int on) { return MvRepArm(chr, id, on, 0); }
// user #14423: repeat the whole sequence that starts with id (Boss moves > Sequences). on = 0 stops that boss's repeat (move or sequence).
N3T_API int Nioh3Training_SetMoveRepeatSeq(uint32_t chr, uint32_t id, int on) { return MvRepArm(chr, id, on, 1); }
// user 2026-12-25 v2: the Move list page's combo rows (shared/boss_phase_rules.h kBprCombos, k = the boss's k-th combo). Called
// right after Nioh3Training_SetMoveRepeat armed the combo's head. Returns the pieces armed, 0 = no such combo / head not armed,
// -2 = Stand still (the AI is held: there are no AI picks to follow).
N3T_API int Nioh3Training_MoveBossState(uint32_t chr);          // move_states_game.h: bit 1 Dark Realm, bit 2 later phase, -1 no live boss
N3T_API int Nioh3Training_MoveStateMatch(uint32_t chr, int state); // move_states_game.h
N3T_API int Nioh3Training_SetRepeatCombo(uint32_t chr, int k) {
    const BprCombo* c = BprComboAt(chr, k); const int i = MvRepFind(chr);
    if (!c || i < 0 || (uint32_t)g_rep_id[i] != c->ids[0]) { Log("COMBO chr %u #%d refused: %s", chr, k, !c ? "no such combo" : "its head is not the repeated move"); return 0; }
    if (MvRepStanding(chr)) { Log("COMBO chr %u %s refused: Stand still holds his AI (combo mode follows his own picks: use Fight normally)", chr, c->name); return -2; }
    uint32_t ids[MV_CMB_MAX]; DWORD own[MV_CMB_MAX];
    for (int q = 0; q < c->n && q < MV_CMB_MAX; ++q) { ids[q] = c->ids[q]; own[q] = c->ms[q]; }
    const int r = MvComboArm(i, ids, own, c->hits, c->n, BprComboForce(c), c->name);
    // user 2026-12-25 16:2x: a later-phase combo (Rodrigo's fire page) needs his phase first: his own phase-change action (0x4E35) plays
    // now (the 'Start his fire phase now' path); his AI only plans the fire combos after it
    if (r > 0 && c->page == MS_LOW && BprFind(chr)) {
        const int st = Nioh3Training_MoveBossState(chr);
        if (st >= 0 && !(st & 2)) {
            const int d = Nioh3Training_MoveStateMatch(chr, MS_LOW);
            Log("COMBO chr %u %s: he is not in his %s yet: his own phase change started first (%d)", chr, c->name, BprFind(chr)->name, d);
            if (g_mv_say) g_mv_say("Combo: starting his %s first", BprFind(chr)->name);
        }
    }
    return r;
}
// the combo boss chr repeats now: its pieces (0 = none), name into out
N3T_API int Nioh3Training_GetRepeatCombo(uint32_t chr, char* out, int cap) {
    const int i = MvRepFind(chr);
    if (i < 0 || !g_rep_id[i] || !g_cmb[i].on) { if (out && cap > 0) out[0] = 0; return 0; }
    if (out && cap > 0) snprintf(out, (size_t)cap, "%s", g_cmb[i].name);
    return g_cmb[i].n;
}
// 1 = this boss repeats a whole sequence, 0 = a single move / nothing
N3T_API int Nioh3Training_MoveRepeatOn(uint32_t chr) { int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) && g_rep_id[i]; }  // user 2026-12-23 (Dark Realm hold)
N3T_API int Nioh3Training_GetMoveRepeatSeq(uint32_t chr) { int i = MvRepFind(chr); return i >= 0 && MvRepLive(i) && g_rep_id[i] && g_rep_seq[i]; }
static int MvRepArm(uint32_t chr, uint32_t id, int on, int seq) {
    int i = MvRepFind(chr);
    if (!on) {
        if (i >= 0) { Log("REPEAT chr %u 0x%X%s stopped after %ld repeat(s)", chr, (uint32_t)g_rep_id[i], g_rep_seq[i] ? " sequence" : "", g_rep_count[i]); InterlockedExchange(&g_rep_id[i], 0); InterlockedExchange(&g_rep_seq[i], 0); InterlockedExchange(&g_rep_chr[i], 0); g_rep_st[i] = 0; g_rep_phase[i] = 0; g_rep_nlist[i] = 0; g_rep_li[i] = 0; g_rep_npc[i] = 0; InterlockedExchange(&g_rep_lastn[i], 0); MvComboClear(i); }
        else Log("REPEAT chr %u stop: nothing was repeating", chr);
        return 1;
    }
    // user #13618: every refusal is logged with its reason (the live log had no trace of a failed or missing arm)
    if (N3MoveFind(chr, id) < 0) { Log("REPEAT chr %u 0x%X refused: not in this boss's recorded move list", chr, id); return 0; }
    if (N3MoveProtected(id)) { Log("REPEAT chr %u 0x%X refused: idle / initialization cannot be repeated", chr, id); return 0; }
    if (N3MoveUnsafe(chr, id)) { Log("REPEAT chr %u 0x%X refused: this move kills the boss (#14655)", chr, id); return 0; }
    if (seq) { uint32_t ch[MV_SEQ_MAX]; const int n = MvSeqBuild(chr, id, ch, MV_SEQ_MAX); for (int k = 0; k < n; ++k) if (N3MoveUnsafe(chr, ch[k])) { Log("REPEAT chr %u 0x%X refused: sequence part 0x%X kills the boss (#14655)", chr, id, ch[k]); return 0; } }
    if (i < 0) for (int k = 0; k < MV_REP_MAX; ++k) if (!g_rep_chr[k]) { i = k; break; }
    if (i < 0) { Log("REPEAT chr %u 0x%X refused: %d bosses already repeat a move (stop one first)", chr, id, MV_REP_MAX); return 0; }
    g_rep_nchain[i] = seq ? MvSeqBuild(chr, id, g_rep_chain[i], MV_SEQ_MAX) : 0;
    g_rep_phase[i] = 0; g_rep_st[i] = 0; g_rep_kmax[i] = -1; MvRoundReset(i);
    g_rep_nlist[i] = 0; g_rep_li[i] = 0; g_rep_npc[i] = 0; InterlockedExchange(&g_rep_lastn[i], 0); MvComboClear(i);  // a move / sequence row replaces a 'Repeat last move' (and a combo)
    InterlockedExchange(&g_rep_seq[i], seq ? 1 : 0);
    InterlockedExchange(&g_rep_bmgen[i], MvBossMatch() ? g_bm_gen : 0); InterlockedExchange(&g_rep_id[i], (LONG)id); InterlockedExchange(&g_rep_count[i], 0); g_rep_last[i] = 0; g_rep_end[i] = 0; { const DWORD t = GetTickCount(); g_rep_restt[i] = t ? t : 1; } InterlockedExchange(&g_rep_chr[i], (LONG)chr);
    InterlockedExchange(&g_mv_install_pending, 1);
    for (int k = 0; k < g_nsp; ++k) { uint64_t a = g_sp_actor[k], ai = 0, ctrl = 0; if (a && g_sp_chr[k] == chr && Rd64(a + 0x3B0, &ai) && ai) Rd64(ai + 8, &ctrl); if (a && g_sp_chr[k] == chr) Log("REPEAT chr %u actor %p ai %p ctrl %p", chr, (void*)a, (void*)ai, (void*)ctrl); }
    if (seq) {
        char t[96]; size_t o = 0; t[0] = 0;
        for (int k = 0; k < g_rep_nchain[i] && o < sizeof t; ++k) o += (size_t)snprintf(t + o, sizeof t - o, "%s0x%X", k ? " > " : "", g_rep_chain[i][k]);
        Log("REPEAT chr %u sequence %s ON (%d parts; the game's links play the rest, the gap starts when the last part ends)", chr, t, g_rep_nchain[i]);
    }
    Log("REPEAT chr %u 0x%X ON (gap %d ms, %s, move %s, hooks %ld)", chr, id, MvGapFor(chr),
        MvRepStanding(chr) ? (seq ? "Stand still: the head is forced after every gap" : "Stand still: drill forces it every gap") : "Fight normally: used at each AI pick",
        MvBlocked(chr, id) ? "OFF (repeat still allowed)" : "ON", (long)g_mv_hooked);
    return 1;
}
N3T_API uint32_t Nioh3Training_GetMoveRepeat(uint32_t chr) { return MvRepeatId(chr); }
