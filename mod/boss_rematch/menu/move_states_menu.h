// user 2026-12-23 'Pick a move to repeat' - move states and names on the Boss moves pages (included by rematch.cpp right after
// IsMoveItem). Active only when Nioh3Training has [Summon] MoveStates = 1 (Nioh3Training_MoveStatesOn): otherwise every function here
// answers 'off' and the pages are exactly as before.
//  - 'Move state' row (Boss X page and Boss moves page): All / Regular / Dark Realm / Low-HP phase. A state shows only the attack groups,
//    and in them only the moves the boss was seen using in that state (Nioh3Training_boss_moves.tsv, recorded live + seeded from old logs).
//  - names: the file's name (tools/re/boss_move_states.py seeds it from Nioh3-local\movelists\boss-move-names.tsv: the game has no move
//    names, these are labels from the action data + logs), else one made from the game data (hits, unblockable, grab, projectile, the
//    blue-element '+1000 motion' twin).
//  - Repeat on a move that belongs to Dark Realm / the low-HP phase first asks Training to put the boss in that state
//    (Nioh3Training_MoveStateMatch: its own Dark Realm enter / HP 33 % + its own phase-change action).
//  - script column (user 2026-12-23, from the boss AI scripts): moves the AI never starts are hidden; a move not seen in a fight yet
//    still shows on the Regular / Low-HP page its script puts it on.
#pragma once
#include "../../shared/move_states.h"
#include "../../shared/boss_phase_rules.h"  // user 2026-12-25: Rodrigo fire phase (not HP based)
const char* MoveName(const N3Move& m);
constexpr int kItMoveState = -37;
int g_moveState = MS_ANY;
static const int kMsCycle[] = {MS_ANY, MS_REG, MS_DARK, MS_LOW};
struct MsCacheT { uint32_t chr = 0; ULONGLONG at = 0; long gen = -1; int n = 0; uint16_t id[AM_MAXMOVES]; MsInfo info[AM_MAXMOVES]; };
static MsCacheT g_msc;
static bool MsOn() {
    static ULONGLONG at; static int on;
    const ULONGLONG now = GetTickCount64();
    if (!at || now - at > 1000) { at = now; using Fn = int (*)(); const auto f = (Fn)TrainingExport("Nioh3Training_MoveStatesOn"); on = f ? f() == 1 : 0; }
    return on != 0;
}
static void MsRefresh(uint32_t chr) {
    const ULONGLONG now = GetTickCount64();
    if (g_msc.chr == chr && g_msc.gen == (long)N3CAT_GEN && now - g_msc.at < 1000) return;
    g_msc.chr = chr; g_msc.at = now; g_msc.gen = (long)N3CAT_GEN; g_msc.n = 0;
    using Fn = int (*)(uint32_t, uint32_t, void*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_MoveStateInfo");
    if (!f || !chr) return;
    for (int i = 0; i < N3_MOVE_COUNT && g_msc.n < AM_MAXMOVES; ++i) {
        if (kN3Moves[i].chr != chr) continue;
        MsInfo o;
        if (f(chr, kN3Moves[i].id, &o, (int)sizeof o) != 1) continue;
        g_msc.id[g_msc.n] = (uint16_t)kN3Moves[i].id; g_msc.info[g_msc.n] = o; ++g_msc.n;
    }
}
// the recorded state info of a move, nullptr = feature off / never seen
static const MsInfo* MsInfoFor(const N3Move& m) {
    if (!MsOn()) return nullptr;
    MsRefresh(m.chr);
    for (int i = 0; i < g_msc.n; ++i) if (g_msc.id[i] == m.id) return &g_msc.info[i];
    return nullptr;
}
// the move's state: what your fights recorded, else what the boss AI script says (script column, tools/re/boss_ai_scripts.py)
static int MsMoveOnly(const N3Move& m) {
    const MsInfo* o = MsInfoFor(m);
    if (!o) return MS_UNSEEN;
    if (o->script == MS_SCRIPT_LOW && BprFind(m.chr)) return MS_LOW;  // user 2026-12-25: a built-in later-phase move (Rodrigo fire set) is in that phase
    return o->only != MS_UNSEEN ? o->only : MsScriptState(o->script);
}
static bool MsAttackGroup(int c) { return N3MoveHitCat(c) || c == kMcGrab || c == kMcGreat || c == kMcHit0 || c == kMcHitUnknown || c == kMcAttack || c == kMcUnnamedAtk; }
// the move passes the page's state filter (All: every move; a state: seen in it at least once)
static bool MsPass(const N3Move& m) {
    if (!MsOn()) return true;
    const MsInfo* o = MsInfoFor(m);
    if (o && o->phase == 2) return false;  // not the boss's own action (extra layer), never offered
    if (o && o->script == MS_SCRIPT_UNUSED) return false;  // in the move file, but the boss AI script never starts it
    if (g_moveState == MS_ANY) return true;
    if (!o || g_moveState < 0 || g_moveState >= MS_N) return false;
    return o->n[g_moveState] > 0 || (g_moveState != MS_DARK && MsScriptState(o->script) == g_moveState);  // seen in it, or the script's state
}
static bool MsGroupShown(int c) { return g_moveState == MS_ANY || !MsOn() || MsAttackGroup(c); }
// the id whose motion is this move's motion - 1000 (the blue-element '+1000' twin rows of Demon of Pride), 0 = none
static uint32_t MsVariantOf(const N3Move& m) {
    const int j = N3CatMotionFind(m.chr, m.id);
    if (j < 0) return 0;
    const unsigned mo = g_n3mo[j].motion;
    if (mo < 2000 || mo >= 3000) return 0;
    for (int k = 0; k < N3_MOTION_COUNT; ++k) if (g_n3mo[k].chr == m.chr && g_n3mo[k].motion == mo - 1000 && g_n3mo[k].id != m.id) return g_n3mo[k].id;
    return 0;
}
// name for a move row / footer: the file's name, else one made from the game data; nullptr = feature off (caller keeps the old name)
static const char* MsMoveName(const N3Move& m) {
    if (!MsOn()) return nullptr;
    static char buf[4][MS_NAME + 8]; static int k;
    char* b = buf[k++ & 3];
    const MsInfo* o = MsInfoFor(m);
    if (o && o->name[0]) { snprintf(b, MS_NAME + 8, "%s", o->name); return b; }
    const N3MoveFact* f = N3MoveFactsBoss(m.chr) ? N3MoveFactFind(m.chr, m.id) : nullptr;
    MsAutoName(b, MS_NAME + 8, f ? f->attack : N3MoveAttack(&m), f ? f->hits : 0, f ? f->great : 0, f ? f->grab : 0, f ? f->proj : 0, f ? f->nohit : 0, MsVariantOf(m));
    return b[0] ? b : nullptr;
}
static const char* MsFilterName() { return g_moveState == MS_ANY ? "All moves" : g_moveState == MS_LOW ? "Low-HP phase" : MsStateName(g_moveState); }
static void MsFilterStep(int dir) {
    const int n = (int)(sizeof kMsCycle / sizeof kMsCycle[0]);
    int i = 0; for (; i < n && kMsCycle[i] != g_moveState; ++i) {}
    i = (i + (dir < 0 ? n - 1 : 1)) % n;
    g_moveState = kMsCycle[i];
    g_msg[0] = 0;
    Log("Rematch: MOVE STATES page filter -> %s", MsFilterName());
}
// before a repeat: put the boss in the state its move belongs to (Dark Realm / low HP); text for the toast, "" = nothing done
static void MsMatchForRepeat(const N3Move& m, char* why, size_t n) {
    if (n) why[0] = 0;
    const int st = MsMoveOnly(m);  // user 2026-12-23: every repeat asks (a regular move picked while he is in his Dark Realm keeps him in it)
    using Fn = int (*)(uint32_t, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_MoveStateMatch");
    if (!f) return;
    const int r = f(m.chr, st);
    Log("Rematch: MOVE STATES repeat 0x%X (%s move): match -> %d", m.id, MsStateName(st), r);
    if (r > 0 && (r & 8) && !(r & 7)) { snprintf(why, n, " Dark Realm kept while it repeats."); return; }
    if (r & 1) snprintf(why, n, " Dark Realm entered for it.");
    else if ((r & 4) && !(r & 2)) snprintf(why, n, " His own phase change started first (no HP change).");  // user 2026-12-25: Rodrigo
    else if (r & 4) snprintf(why, n, " Boss HP set to 1/3 and his phase change started first.");
    else if (r & 2) snprintf(why, n, " Boss HP set to 1/3 for its low-HP phase.");
    else if (r == -2) snprintf(why, n, " (A Dark Realm move, but this boss cannot enter it now.)");
}
static void MsFooter(char* footer, size_t nf) {
    snprintf(footer, nf, "%s", "Show the moves the boss used in one state: Regular, Dark Realm, or its low-HP phase (Demon of Pride: blue fire). Counts come from your fights.");
}
static uint32_t MsTotal3(const MsInfo* o) { return o->n[0] + o->n[1] + o->n[2]; }
// footer of a selected move: name, state, how often it was seen in each state
static bool MsMoveFooter(const N3Move& m, char* footer, size_t nf) {
    if (!MsOn()) return false;
    const char* nm = MsMoveName(m);
    const MsInfo* o = MsInfoFor(m);
    char seen[96];
    if (o && MsTotal3(o)) snprintf(seen, sizeof seen, "%s. Seen %u regular / %u Dark Realm / %u low HP.", MsStateName(o->only), o->n[0], o->n[1], o->n[2]);
    else if (o && MsScriptState(o->script) != MS_UNSEEN) snprintf(seen, sizeof seen, "In its AI script (%s). Not seen in a fight yet.", MsScriptState(o->script) == MS_LOW ? "later phase" : "regular");
    else snprintf(seen, sizeof seen, "Not seen in a fight yet.");
    snprintf(footer, nf, "0x%04X  %.56s. %s A: repeat | Left: block | Right: allow.", m.id, nm ? nm : MoveName(m), seen);
    return true;
}
