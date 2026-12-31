// move_states_menu.h - which moves the lists of a boss show: never the ones his AI does not start, and, with 'Moves of' on a state, only the attacks of
// that state. First made by Zack7214 in public v2.0.29. Rules: ../moves/move_states.h. Included by training_pages.cpp before tr_pages_moved.h.
constexpr int kItMoveState = -37, kItMoveKey = -38;  // Boss X page: 'Moves of: All'; Active bosses page: the key's switch
int g_mstState = MST_ALL;  // this session only
uint32_t g_mstChr;         // the boss it is for
struct MstView { uint32_t chr; long gen; ULONGLONG at; MstRow r[AM_MAXMOVES]; int16_t of[N3CAT_CAP]; int states, phase; };  // phase: the row of his phase change, -1 = none known
bool MstAttack(const N3Move& m) {
    const int c = N3MoveCat(&m);
    return N3MoveHitCat(c) || c == kMcGrab || c == kMcGreat || c == kMcHit0 || c == kMcHitUnknown || c == kMcAttack || c == kMcUnnamedAtk;
}
const MstView& MstOf(uint32_t chr) {  // the table's rows of this boss, read again every second
    static MstView v{};
    const ULONGLONG t = GetTickCount64();
    if (v.at && v.chr == chr && v.gen == (long)N3CAT_GEN && t - v.at < 1000) return v;
    if (v.chr != chr) g_mstState = MST_ALL;
    g_mstChr = chr;
    v.chr = chr; v.gen = (long)N3CAT_GEN; v.at = t; v.states = 0;
    const int n = chr ? TrPagesMoveRows(chr, v.r, AM_MAXMOVES) : 0;
    v.phase = -1;
    for (int k = 0; k < n; ++k) if (MstChange(&v.r[k]) && (v.phase < 0 || MstTotal(&v.r[k]) > MstTotal(&v.r[v.phase]))) v.phase = k;
    for (int i = 0; i < N3_MOVE_COUNT; ++i) {
        v.of[i] = -1;
        if (kN3Moves[i].chr != chr) continue;
        for (int k = 0; k < n; ++k) if (v.r[k].id == kN3Moves[i].id) { v.of[i] = (int16_t)k; break; }
        if (v.of[i] < 0 || MstHidden(&v.r[v.of[i]]) || N3MoveProtected(kN3Moves[i].id) || !MstAttack(kN3Moves[i])) continue;
        for (int s = 0; s < MST_N; ++s) if (MstUsedIn(&v.r[v.of[i]], s)) v.states |= 1 << s;
    }
    if (g_mstState != MST_ALL && !(v.states & (1 << g_mstState))) g_mstState = MST_ALL;
    return v;
}
const MstRow* MstRowOf(const N3Move& m) {
    const ptrdiff_t i = &m - &kN3Moves[0];
    if (i < 0 || i >= N3_MOVE_COUNT) return nullptr;
    const MstView& v = MstOf(m.chr);
    return v.of[i] < 0 ? nullptr : &v.r[v.of[i]];
}
bool MstPass(const N3Move& m) {
    const MstRow* r = MstRowOf(m);
    return !MstHidden(r) && (g_mstState == MST_ALL || (MstAttack(m) && MstUsedIn(r, g_mstState)));
}
// The row is there only when there is something to choose: attacks known in two states
const MstRow* MstPhaseRow(uint32_t chr) { const MstView& v = MstOf(chr); return v.phase < 0 ? nullptr : &v.r[v.phase]; }
bool MstChoice(uint32_t chr) { const int s = chr ? MstOf(chr).states : 0; return (s & (s - 1)) != 0; }
// a phase that is not about his health has its own name (Rodrigo: Fire phase)
const char* MstFreeName() { const MstRow* r = MstPhaseRow(g_mstChr); return r && r->phase == MST_PHASE_FREE && r->name[0] ? r->name : nullptr; }
const char* MstStateName(int s) { if (const char* f = s == MST_LOW ? MstFreeName() : nullptr) return f; return s == MST_NORMAL ? "Normal" : s == MST_DARK ? "Dark Realm" : s == MST_LOW ? "Low health" : "All"; }
void MstStep(uint32_t chr, int dir) {
    const int states = MstOf(chr).states;
    int s = g_mstState;
    do { s += dir < 0 ? -1 : 1; if (s >= MST_N) s = MST_ALL; if (s < MST_ALL) s = MST_N - 1; } while (s != MST_ALL && !(states & (1 << s)));
    g_mstState = s; g_msg[0] = 0; g_confirm = -9;
    Log("Training menu: moves of boss %u: %s", chr, MstStateName(s));
}
const char* MstHelp() {
    return g_mstState == MST_ALL ? "Show only the attacks he uses in one state: Normal, Dark Realm or Low health. The list learns more as you fight him."
         : g_mstState == MST_NORMAL ? "The attacks he uses outside his Dark Realm and before his health is low."
         : g_mstState == MST_DARK ? "The attacks he uses in his Dark Realm. Repeat one and he enters it first, and stays in it while he repeats."
         : MstFreeName() ? "The attacks he uses after his phase change. Repeat one and he changes phase first, his health stays as it is."
         : "The attacks he uses at low health or after his phase change. Repeat one and his health goes to a third first.";
}
// ' Seen: 12 normal, 3 Dark Realm.' / what his AI script says when nobody saw it yet
void MstSeenText(const N3Move& m, char* b, size_t n) {
    const MstRow* r = MstRowOf(m);
    b[0] = 0;
    if (!r) return;
    if (!MstTotal(r)) { snprintf(b, n, "%s", r->script == MST_SCRIPT_LATER ? " Only after his phase change." : ""); return; }
    static const char* const kWhere[MST_N] = {"normal", "Dark Realm", "low health"};
    size_t o = (size_t)snprintf(b, n, " Seen:");
    for (int s = 0, k = 0; s < MST_N && o < n; ++s) if (const uint32_t c = MstCount(r, s)) o += (size_t)snprintf(b + o, n - o, "%s %u %s", k++ ? "," : "", c, kWhere[s]);
    if (o < n) snprintf(b + o, n - o, ".");
}
const char* MstName(const N3Move& m) { const MstRow* r = MstRowOf(m); return r && r->name[0] ? r->name : nullptr; }
// A picked move repeats now: his state for it. The words for the message, "" = nothing to do
const char* MstMatch(uint32_t chr, int want) {
    const int act = TrPagesMoveMatch(chr, want);
    if (act & MST_DO_NO_REALM) return " He has no Dark Realm to enter here.";
    if ((act & MST_DO_PHASE) && !(act & MST_DO_LOW)) return " He changes phase first.";
    if (act & MST_DO_PHASE) return " His health goes to a third and he changes phase first.";
    if (act & MST_DO_LOW) return " His health goes to a third first.";
    if (act & MST_DO_ENTER) return " He enters his Dark Realm for it and stays in it.";
    return act & MST_DO_HOLD ? " He stays in his Dark Realm while it repeats." : "";
}
void MoveKeyToggle(int dir) {
    const int on = TrPagesMovesKey(dir ? dir > 0 : !TrPagesMovesKey(-1));
    snprintf(g_msg, sizeof g_msg, "%s", on ? "ON: Shift + M opens the moves of the boss in front of you. Saved." : "OFF. Saved.");
}
