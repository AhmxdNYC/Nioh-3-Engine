// deflect.h - enemy deflect PROBE (2026-12-05). Never run in game yet. Jubei is NOT a model (he uses the DLC hoko + shield guard points, not a deflect).
// What the player's deflect looks like in the log (Nioh3Training.log 19:30-19:56): guard raise 2080-2083 (acts 0x639A-0x639D, ~200 ms) -> held guard 2061
// (acts 0x623F / 0x61C3 / 0x6201 / 0x6240) -> within ~15 ms a 116x act (motions 1160-1163, acts 0x6244-0x6247 / 0x61C8-0x61CB, 78-390 ms), Ki recovering while it
// runs when a hit lands. Every CP_HUMAN_* move file already contains motions 1160-1163 and guard 2061/2063/2064 (Moves sheet).
// This probe forces ONE nearby enemy through the same chain with ids you give it, then logs what it really did (act / motion every change for 2.5 s):
//   df run <guardAct> <deflectAct> <delayMs>   turn the nearest enemy (<= 1500 cm) to face you, force guardAct, delayMs later force deflectAct (0 = guard only)
//   df auto <set 0..2> <dir 0..3> <delayMs>   same, but the ids come from the enemy's OWN move file (deflect_data_gen.h: entry act of set 0/1/2; deflect = entry+5+dir = motion 1160+dir)
//   df autohold <set>                          guard only, ids from its own file
//   df hold <guardAct>                         guard only; hit it yourself and read the PRESSURE hitlog (NULLIFIED? damage 0? Ki?)
//   df off                                     cancel a pending second force
// Ids are hex (0x623F) and must exist in that enemy's own move file (the log line names the file key); wrong ids simply do nothing or are refused by the game.
#ifndef DEFLECT_H
#define DEFLECT_H
#include "deflect_data_gen.h"
#ifndef RX_PURE_ONLY
static struct { uint64_t chr; uint32_t guard, defl; ULONGLONG t0, due; int stage; uint32_t lastAct; int nlog; } g_df;
static __attribute__((noinline)) void DfOne(uint64_t c, uint32_t id, const char* what) {
    int ok = FkForce(c, id);
    Log("DEFLECT probe: %s act 0x%X forced on enemy %p%s", what, id, (void*)c, ok ? "" : " FAULTED");
}
static __attribute__((noinline)) void DfTick(void) {
    if (!g_df.chr || !g_df.stage) return;
    const ULONGLONG now = GetTickCount64();
    if (g_df.stage == 1 && g_df.defl && now >= g_df.due) { DfOne(g_df.chr, g_df.defl, "deflect"); g_df.stage = 2; }
    const uint64_t ctrl = RxCtrl(g_df.chr), row = ctrl ? RxRow(ctrl) : 0; uint16_t id = 0, mo = 0;
    if (ctrl && row && RxRd16(row + 0x0C, &id)) {
        RxRd16(row + 0x20, &mo);
        if ((uint32_t)id != g_df.lastAct && g_df.nlog < 60) { ++g_df.nlog; Log("DEFLECT probe: +%llu ms enemy act 0x%X -> 0x%X motion %u (%s) | enemy Ki %.0f", (unsigned long long)(now - g_df.t0), g_df.lastAct, id, mo, PrKind(mo), PrKi(g_df.chr)); g_df.lastAct = id; }
    }
    if (now - g_df.t0 > 2500) { Log("DEFLECT probe: done (2.5 s)"); g_df.stage = 0; }
}
static void DfCmd(const char* key, uint32_t a, uint32_t b, int ms) {
    if (!strcmp(key, "off")) { g_df.stage = 0; Log("CMD df off"); return; }
    const int au = !strcmp(key, "auto"), auh = !strcmp(key, "autohold"), hold = !strcmp(key, "hold") || auh;
    if (!hold && !au && strcmp(key, "run")) { Log("CMD df: unknown key '%s' (run auto hold autohold off)", key); return; }
    const uint64_t me = PlayerChar(); float pp[4]; if (!me || !PlayerPos(pp) || (!a && !au && !auh)) { Log("CMD df %s: no player / guard act id", key); return; }
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); uint64_t best = 0; int bd = 1 << 30;
    for (int i = 0; i < cnt; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d >= 0 && d <= 1500 && d < bd) { bd = d; best = c; } }
    if (!best) { Log("CMD df %s: no enemy within 15 m", key); return; }
    const uint64_t ctrl = RxCtrl(best), row = ctrl ? RxRow(ctrl) : 0; const int f = row ? RxFileOf(best, row, GetTickCount()) : -1; uint16_t id = 0, mo = 0;
    if (row) { RxRd16(row + 0x0C, &id); RxRd16(row + 0x20, &mo); }
    if (au || auh) {
        const uint32_t fk = f >= 0 ? kRxFileKey[f] : 0; int found = -1; for (int i = 0; i < DF_NSETS; ++i) if (kDfSets[i].file == fk) { found = i; break; }
        const int set = (int)a; if (found < 0 || set < 0 || set >= kDfSets[found].n) { Log("CMD df %s: enemy %p file %08X has no deflect set %d in the table (%s)", key, (void*)best, fk, set, found < 0 ? "file not in table" : "set number too high"); return; }
        const int dir = au ? (int)(b & 3u) : 0; a = kDfSets[found].entry[set]; b = a + 5u + (uint32_t)dir;
    }
    FkTurnTo(best, pp[0], pp[2]);
    memset(&g_df, 0, sizeof g_df); g_df.chr = best; g_df.guard = a; g_df.defl = hold ? 0 : b; g_df.t0 = GetTickCount64(); g_df.due = g_df.t0 + (ULONGLONG)(ms < 0 ? 0 : ms); g_df.stage = 1; g_df.lastAct = id;
    Log("CMD df %s: enemy %p file %08X at %d cm (now act 0x%X motion %u) turned to face you; guard 0x%X, deflect 0x%X after %d ms", key, (void*)best, f >= 0 ? kRxFileKey[f] : 0, bd, id, mo, a, g_df.defl, ms);
    DfOne(best, a, "guard");
}
#endif
#endif
