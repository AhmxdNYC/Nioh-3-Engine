// human 2026-12-10: "Repeat last 2 / 3 moves still pauses between moves" - [Debug] RepeatProbe 1 (default 0). Log only, reads the boss's action id.
// Every pump frame, for each Training boss slot whose character has a live repeat: one REPPROBE line per action change
//   REPPROBE chr C [stance] 0xA -> 0xB after N ms | member M li x/n lastn L gap G flow F drill phase P
// and, when the boss leaves idle 0x2 (or another rest action), the time it stood there:
//   REPPROBE chr C PAUSE N ms in 0x2 between 0xA and 0xB
// Stance: 'standstill' (Stand still drill forces the moves, Flow uses the learned chain point) or 'cpu' (the AI picks, the repeat answers).
static struct { uint64_t a; uint32_t chr, act, prevAtk; DWORD t, restT; } g_rp[N3T_SLOTS];
static void RpTick(void) {
    if (!g_cfg_rp) return;
    const DWORD now = GetTickCount();
    for (int s = 0; s < N3T_SLOTS; ++s) {
        const uint64_t a = BvActor(s); const uint32_t chr = g_slot_chr[s]; const int i = MvRepFind(chr);
        if (!a || i < 0 || !MvRepLive(i) || !g_rep_id[i]) { g_rp[s].a = 0; continue; }
        uint64_t ai = 0, ctrl = 0; uint32_t id = 0xFFFFFFFFu;
        if (!Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) continue;
        __try { id = ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (g_rp[s].a != a || g_rp[s].chr != chr) {
            memset(&g_rp[s], 0, sizeof g_rp[s]); g_rp[s].a = a; g_rp[s].chr = chr; g_rp[s].act = id; g_rp[s].t = now;
            if (RpOk()) Log("REPPROBE chr %u slot %c start: action 0x%X, member 0x%X, list %d (li %d) lastn %ld, gap %d ms (eff %d), Between moves %s, stance %s",
                chr, 'A' + s, id, (uint32_t)g_rep_id[i], g_rep_nlist[i], g_rep_li[i], g_rep_lastn[i], MvGapFor(chr), MvGapEff(i, chr), g_cfg_rep_flow ? "Flow" : "Pause",
                MvRepStanding(chr) ? "standstill" : "cpu");
            continue;
        }
        if (id == g_rp[s].act) continue;
        const uint32_t was = g_rp[s].act; const DWORD ran = now - g_rp[s].t;
        const int restWas = was == 2 || MvRest(chr, was), restNow = id == 2 || MvRest(chr, id);
        if (RpOk()) Log("REPPROBE chr %u [%s] 0x%X -> 0x%X after %lu ms | member 0x%X li %d/%d lastn %ld gap %d flow %d drill ph %d n %ld%s",
            chr, MvRepStanding(chr) ? "standstill" : "cpu", was, id, ran, (uint32_t)g_rep_id[i], g_rep_li[i], g_rep_nlist[i], g_rep_lastn[i], MvGapEff(i, chr), g_cfg_rep_flow,
            g_dr.phase, g_dr.n, restNow ? "  (rest)" : MvRepAtk(i, chr, id) ? "  (attack)" : "");
        if (restWas && !restNow && g_rp[s].prevAtk && RpOk())
            Log("REPPROBE chr %u PAUSE %lu ms in 0x%X between 0x%X and 0x%X", chr, ran, was, g_rp[s].prevAtk, id);
        if (!restWas) g_rp[s].prevAtk = was;
        g_rp[s].act = id; g_rp[s].t = now;
    }
}
