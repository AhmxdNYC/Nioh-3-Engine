// tr_pages_moved.h - the Training and Player tab rows, their helpers, row texts and footers, moved verbatim from Boss Rematch
// (boss_rematch/rematch.cpp) when Training started drawing its own tabs (batch F). Included by menu/training_pages.cpp inside its page
// namespace, after the environment those rows expect (TrainingExport = this module's exports, g_msg / g_sel / g_confirm / g_uiPages =
// the page_kit state, ToastF, Log, the colours, the catalogue rows). Same row ids, texts and footers as before the move.
// ---- A player tools rows (moved from boss_rematch/rematch.cpp) ----
// human 2026-12-15: Player Training Tools row 'Beyond Infinity timing' (Nioh3Training_BifGet/Set, [BeyondInfinity] On, default OFF): a panel
// with one timing bar per press of the fists martial art Beyond Infinity (4 timed presses = the perfect finisher).
constexpr int kItBif = 0xF4205;
// AI overhaul (2026-12-21): the one Enemy AI overhaul switch ([AiMaster] Enable, Nioh3Training_AiMasterGet / _AiMasterSet). It was the
// EngineFix 'AI Behaviour' tab before the 2.0.28 merge; that menu has no tab of its own for one Training row, so it lives on Training's Player tab.
constexpr int kItAiMaster = 0xF4210;
int AiMasterGet() { using G = int (*)(); const auto g = (G)TrainingExport("Nioh3Training_AiMasterGet"); return g ? g() : -1; }
void AiMasterToggle(int dir) {  // A flips, Right = ON, Left = OFF
    using S = int (*)(int, int);
    const auto set = (S)TrainingExport("Nioh3Training_AiMasterSet");
    if (!set) { snprintf(g_msg, sizeof g_msg, "Needs a Nioh3Training with the AI overhaul."); return; }
    const int v = set(dir > 0 ? 1 : dir < 0 ? 0 : -1, 1);
    Log("Training menu: Enemy AI overhaul -> %d", v);
    snprintf(g_msg, sizeof g_msg, "%s", v < 0 ? "Could not change the AI switch." : v ? "Enemy AI overhaul ON. Saved." : "Enemy AI overhaul OFF: stock enemies, no extra spawns. Saved.");
}
int BifGet() { using G = int (*)(); const auto g = (G)TrainingExport("Nioh3Training_BifGet"); return g ? g() : -1; }
void BifToggle(int dir) {
    using S = int (*)(int);
    const auto set = (S)TrainingExport("Nioh3Training_BifSet");
    const int v = BifGet();
    if (!set || v < 0) { snprintf(g_msg, sizeof g_msg, "Needs a Nioh3Training.asi with the Beyond Infinity timing overlay."); return; }
    const int on = set(dir > 0 ? 1 : dir < 0 ? 0 : !v);
    Log("Training menu: Beyond Infinity timing -> %d", on);
    snprintf(g_msg, sizeof g_msg, "%s", on ? "Beyond Infinity timing ON: do Beyond Infinity (fists or Talon). Each bar is one of the 4 timed presses: press as the moving line crosses the green perfect window. Your press stays on the bar (green good, red bad). Saved."
                                         : "Beyond Infinity timing OFF: no panel. Saved.");
}
// human 2026-12-15: Player Training Tools row 'Ki Pulse timing' (Nioh3Training_KptGet/Set, [KiPulseTrainer] On, default OFF): a panel with
// the Ki Pulse window as a bar after each attack, the perfect part in green, and where each pulse landed.
constexpr int kItKp = 0xF4206;
int KptGet() { using G = int (*)(); const auto g = (G)TrainingExport("Nioh3Training_KptGet"); return g ? g() : -1; }
void KptToggle(int dir) {
    using S = int (*)(int);
    const auto set = (S)TrainingExport("Nioh3Training_KptSet");
    const int v = KptGet();
    if (!set || v < 0) { snprintf(g_msg, sizeof g_msg, "Needs a Nioh3Training.asi with the Ki Pulse timing trainer."); return; }
    const int on = set(dir > 0 ? 1 : dir < 0 ? 0 : !v);
    Log("Training menu: Ki Pulse timing -> %d", on);
    snprintf(g_msg, sizeof g_msg, "%s", on ? "Ki Pulse timing ON: after an attack the bar shows the Ki Pulse window; pulse as the line reaches the green part for a perfect pulse. Saved."
                                         : "Ki Pulse timing OFF: no panel. Saved.");
}
// human 2026-12-17: Player Training Tools row 'Stone of Penance' (Nioh3Training_SopInfo/SopStep, [StoneOfPenance] Shogun / Enlightened /
// Nioh, default -1 = OFF): keeps the +value of the Stone you have in use at your pick, one saved pick per Stone (= per Journey). Only
// 0 .. the Stone's own max (5 / 7 / 9), also above your record; nothing happens without a Stone in use.
constexpr int kItSop = 0xF4207;
int SopInfo(int* o) { using G = int (*)(int*); const auto g = (G)TrainingExport("Nioh3Training_SopInfo"); return g ? g(o) : -1; }
const char* SopStoneName(int kind) { return kind == 2 ? "Shogun's" : kind == 3 ? "Enlightened" : kind == 4 ? "Nioh's" : "?"; }
// human 2026-12-17: what the picked +value does, from the game's own Stone table (Training export, display only). "" when unknown.
void SopEffectLine(char* buf, int n) {
    using E = int (*)(int, char*, int);
    buf[0] = 0;
    const auto eff = (E)TrainingExport("Nioh3Training_SopEffect");
    int o[6] = {0, -1, 0, 0, -1, -1};
    if (eff && SopInfo(o) > 0 && o[0]) eff(o[4] < 0 ? -1 : o[4] > o[5] && o[5] >= 0 ? o[5] : o[4], buf, n);
}
void SopChange(int dir) {
    using S = int (*)(int);
    const auto step = (S)TrainingExport("Nioh3Training_SopStep");
    if (!step) { snprintf(g_msg, sizeof g_msg, "Needs a Nioh3Training.asi with the Stone of Penance row."); return; }
    const int v = step(dir);
    int o[6] = {0, -1, 0, 0, -1, -1};
    SopInfo(o);
    Log("Training menu: Stone of Penance -> %d", v);
    if (v == -2) snprintf(g_msg, sizeof g_msg, "No Stone of Penance in use. Trade for a Stone at a shrine first; then this row keeps its +value at your pick.");
    else if (v < 0) snprintf(g_msg, sizeof g_msg, "Stone of Penance OFF for the %s Stone: the mod leaves the +value alone (pick it at a shrine as usual). Saved.", SopStoneName(o[1]));
    else snprintf(g_msg, sizeof g_msg, "%s Stone kept at +%d (now +%d). Penitence restarts at 0, as when you apply the Stone at a shrine. Enemies already on the map keep their HP until they respawn (rest at a shrine). Saved.", SopStoneName(o[1]), v, o[2]);
}
// human 2026-12-18 Player Training Tools rows 'Carnage floor' (1-100), 'Depths layout' (floors 21+: random or the
// Commanders / Floor Boss of floor 1-20) and 'Carnage start' (start of the floor, Commander 1-5, Floor Boss; A starts it the game's
// own way, ExecCarnage). Offline / solo only (Gates). Nothing runs until A on 'Carnage start'.
constexpr int kItCwFloor = 0xF420C, kItCwLayout = 0xF420D, kItCwGo = 0xF420E;
int g_cwFloor = 1, g_cwLayout = 0, g_cwTarget = 6;
void CwFloorStep(int dir) {  // Left / Right 1, A +10
    const int d = dir == 0 ? 10 : dir < 0 ? -1 : 1;
    g_cwFloor = ((g_cwFloor - 1 + d) % 100 + 100) % 100 + 1;
    g_msg[0] = 0;
}
void CwLayoutStep(int dir) { g_cwLayout = ((g_cwLayout + (dir < 0 ? -1 : 1)) % 21 + 21) % 21; g_msg[0] = 0; }
void CwTargetStep(int dir) { g_cwTarget = ((g_cwTarget + (dir < 0 ? -1 : 1)) % 7 + 7) % 7; g_msg[0] = 0; }
void CwGo() {
    const int layout = g_cwFloor > 20 ? g_cwLayout : 0;
    Log("Training menu: Carnage start: floor %d, layout %d, %s", g_cwFloor, layout, CwTargetName(g_cwTarget));
    if (const char* no = n3cat::CarnageDlcRefusal(g_cwFloor, OwnsDlcBit(8), OwnsDlcBit(9))) {  // 2026-12-19: fail-closed, checked again in ExecCarnage
        snprintf(g_msg, sizeof g_msg, "Not started: %s.", no);
        return;
    }
    if (!CwResolve()) {  // the one-time code scan runs here (menu), not on the game thread
        snprintf(g_msg, sizeof g_msg, "Not available: the game's Carnage functions were not found in this game version. Nothing started.");
        return;
    }
    g_cwPendAt.store(GetTickCount64());
    g_cwPend.store(g_cwFloor << 8 | layout << 3 | g_cwTarget);
    snprintf(g_msg, sizeof g_msg, "Starting Carnage floor %d (%s)... If nothing happens, the toast says why (offline, outside a fight, not paused).", g_cwFloor, CwTargetName(g_cwTarget));
}
// ---- B move groups / page ids (moved from boss_rematch/rematch.cpp) ----
// user #14291: Boss moves = drill rows + one row per move group (move_cats.h); A opens that group's page uMoveCat (its move rows, same
// per-row controls: A on / off, Right REPEAT, Left stop). B / Back returns to the group list.
constexpr int uMoveCat = 915, kItMoveCatBase = -70;  // kItMoveCatBase - group (-70 .. -90, #22349 hit groups; -94.. = boss vitals)
int g_moveCat = 0;
bool IsMoveCatItem(int item) { return item <= kItMoveCatBase && item > kItMoveCatBase - kMcAll; }  // + the Sequences row (#14317) and hit groups (#22349)
static_assert(kItMoveCatBase - kMcAll + 1 > -94, "move group rows must not reach the boss vitals rows");
// bridge 12666: SF6-style Training rows. kItSummonA/B + boss row = summon that boss as A / B next to you (no load, replaces that slot's boss);
// kItDespawnAll removes every summoned boss; kItMovesA/B open the move switches for the boss in slot A / B.
constexpr int kItDespawnAll = -31, kItMovesA = -32, kItMovesB = -33;
constexpr int kItSummonA = 0x50000, kItSummonB = 0x60000, kItSummonEnd = 0x70000;
// user #22984: kItSummonRoster + i = Nioh3Training roster boss i (summon-only rows: bosses with no single-boss catalogue row, e.g. Kajiwara Kagetoki)
constexpr int kItSummonRoster = 0x70000, kItSummonRosterEnd = 0x78000;
// user #13164: the root page holds exactly three submenus (+ Close): Boss Rematch (the rematch rows as before Training was merged in),
// Training (Training controls, then the arena list: A = teleport to that arena) and Summon Boss (boss list + passive-time slider + slot).
constexpr int uRematch = 902, uTraining = 903, uSummon = 904;
constexpr int kItRootRematch = -40, kItRootTraining = -41, kItRootSummon = -42;
constexpr int kItSumPassive = -43, kItSumSlot = -44;
int g_sumSlot = 0;  // Summon Boss page: slot (0 = A, 1 = B) the next boss row summons into
// user #13197: root = Settings / Boss Rematch / Practice (Training arenas, arena rows only) / Summon Boss. The in-fight controls (stance, moves,
// Boss A/B moves, repeat delay, despawn, leave session) live on their own 'Practice tools' page: a root row while a Training session or a
// summoned boss is live, and always a row on the Settings page.
constexpr int uTools = 905, kItRootTools = -45;
// user #13223: the host's first page is Settings / Boss Rematch / Practice. Practice page = Training here (boss summoned where you stand, no teleport,
// retry in place) / Arenas (arena rows only) / Boss summoning (summon list + passive time) / Practice tools.
constexpr int uPracticeHub = 906, uTrainHere = 907;
constexpr int kItTrainHereOpen = -46, kItArenas = -47, kItBossSumm = -48;
constexpr int kItTrainHere = 0x80000, kItTrainHereEnd = 0x90000;
// user 20261018: a save made inside a Fight-now arena loads IN the arena with no mission and a native BossBattleMode with no boss (no exit, no travel).
// 'Leave arena' = Nioh3Training_LeaveArena (ends the session + native boss mode, returns to the stored spot if any) + our fight flag cleared.
// ---- C Training helpers (moved from boss_rematch/rematch.cpp) ----
void SetPracticeNext(int on) {
    using Fn = void (*)(int);
    if (const auto f = (Fn)TrainingExport("Nioh3Training_SetPracticeNext")) f(on);
}
bool PracticeToolsAvailable() {
    return TrainingExport("Nioh3Training_SetIdleHold") || TrainingExport("Nioh3Training_SetMoveAllowed") || TrainingExport("Nioh3Training_SummonSlot") ||
           TrainingExport("Nioh3Training_SetRepeatGap");
}
int SumPassiveGet() {
    using G = int (*)();
    const auto g = (G)TrainingExport("Nioh3Training_GetSummonPassive");
    return g ? g() : -1;
}
void SumPassiveStep(int dir) {  // dir > 0 longer, < 0 shorter, 0 (A) = longer, wrapping to 0 after the maximum
    using S = int (*)(int, int);
    const auto set = (S)TrainingExport("Nioh3Training_SetSummonPassive");
    int v = SumPassiveGet();
    if (!set || v < 0) { snprintf(g_msg, sizeof(g_msg), "Needs a Nioh3Training.asi with the wait-before-attacking slider."); return; }
    const int step = 1000, hi = 30000;
    v = (v / step) * step;
    v = dir < 0 ? v - step : v + step;
    if (dir == 0 && v > hi) v = 0;
    v = v < 0 ? 0 : v > hi ? hi : v;
    v = set(v, 1);
    Log("Training menu: slider SummonPassiveMs -> %d ms", v);
    g_msg[0] = 0;
}
uint32_t SlotChr(int slot) {
    using Fn = uint32_t (*)(int);
    const auto f = (Fn)TrainingExport("Nioh3Training_SlotChr");
    return f ? f(slot) : 0;
}
const char* SlotBossName(uint32_t chr) {
    static char bufs[2][40];  // two names in one printf (Remove all summoned bosses (A: x, B: y))
    static int nb;
    char* buf = bufs[nb++ & 1];
    if (!chr) return "empty";
    for (int i = 0; i < N3_MOVE_COUNT; ++i) if (kN3Moves[i].chr == chr) return kN3Moves[i].boss;
    using NameFn = int (*)(uint32_t, char*, int);  // ally #89: bosses with no recorded move list still show their name
    if (const auto f = (NameFn)TrainingExport("Nioh3Training_BossName")) if (f(chr, buf, (int)sizeof bufs[0]) && buf[0]) return buf;
    snprintf(buf, sizeof bufs[0], "boss %u", chr);
    return buf;
}
void SetMoveSlot(int slot) {
    using Fn = void (*)(int);
    if (const auto f = (Fn)TrainingExport("Nioh3Training_SetMoveSlot")) f(slot);
}
int IdleHoldStatus() {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_GetIdleHold");
    return f ? f() : -1;
}
int DrillState() {  // user #13529: 0 none, 1 drill (boss stands still), 2 drill with the AI on (fallback)
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_GetDrill");
    return f ? f() : 0;
}
const N3Move* RepeatingMove();
void RepeatStop(const char* src);
uint32_t g_uiMoveChr = 0;
int g_bossSlot = -1;  // user #14309: the Boss X page being shown (A = 0); its moves, repeat and settings are that boss's
// pc2 #23907: the boss's move list from the game's own action data (Nioh3Training reads it when the boss spawns): merged into the live catalogue
// (move_catalog.h) the first time its page is built after Training has it. Hand rows stay only for bosses Training has not read.
static const int g_n3catBoot = (N3CatInit(1), 1);
void AutoMovesSync(uint32_t chr) {
    if (!chr || N3CatIsAuto(chr)) return;
    static DWORD last; const DWORD now = GetTickCount();
    if (now - last < 500) return;
    last = now;
    using Fn = int (*)(uint32_t, void*, int, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_AutoMoves");
    if (!f) return;
    static AmMove buf[AM_MAXMOVES];
    int n = f(chr, buf, AM_MAXMOVES, (int)sizeof(AmMove));
    if (n < 0) {  // human #126342: an older Training serves the 124-byte record (no proj): read that, unpack in place from the end, proj 0
        n = f(chr, buf, AM_MAXMOVES, AM_ABI_124);  // fits: AM_MAXMOVES x 124 < sizeof buf
        for (int i = n - 1; i >= 0; --i) { AmMove m; memcpy(&m, (const uint8_t*)buf + (size_t)i * AM_ABI_124, AM_ABI_124); m.proj = 0; buf[i] = m; }
    }
    if (n > 0) { const int add = N3CatMerge(chr, buf, n, SlotBossName(chr)); Log("Training menu: AUTOMOVES chr %u: Boss moves page from game data (%d moves, %d new rows)", chr, n, add); }
    else if (n < 0) Log("Training menu: AUTOMOVES chr %u: Nioh3Training.asi move data layout differs (update both mods)", chr);
}
uint32_t MoveBoss() {
    uint32_t chr = 0;
    if (g_bossSlot >= 0) chr = SlotChr(g_bossSlot);
    else { using Fn = uint32_t (*)(); const auto f = (Fn)TrainingExport("Nioh3Training_GetMoveBoss"); chr = f ? f() : 0; }
    AutoMovesSync(chr);
    return chr;
}
int MoveAllowed(const N3Move& move) {
    using Fn = int (*)(uint32_t, uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_GetMoveAllowed");
    return f ? f(move.chr, move.id) : -1;
}
bool MoveRepeating(const N3Move& move) {
    using Fn = uint32_t (*)(uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_GetMoveRepeat");
    if (!f) return false;
    const uint32_t rep = f(move.chr);
    return rep && rep == move.id;  // 0 = no repeat (move 0x0000 must not show RPT)
}
// user #14423: 1 = this boss repeats the whole sequence (not just the move); older Training builds have no flag (= single move)
bool RepeatIsSeq(uint32_t chr) { using Fn = int (*)(uint32_t); const auto f = (Fn)TrainingExport("Nioh3Training_GetMoveRepeatSeq"); return f && f(chr) == 1; }
bool IsMoveItem(int item) { return item >= kItMoveBase && item < kItMoveBase + N3_MOVE_COUNT; }
// user #13618: fighting-game repeat controls. On a move row A = ON / OFF, Right = ALWAYS 'repeat this move' (an OFF move is switched ON
// first), Left = stop the repeat. 'Repeat selected move' (top row) repeats the last move the user pressed a button on, else the first ON
// move. Every arm / stop / failure shows a 2 s toast with the reason and writes a 'Rematch: REPEAT ...' log line (before #13618 the only
// feedback was the footer, and Right on an OFF move merely switched it ON, so the user never armed a repeat: log had MOVEMENU lines only).
int g_repPick = -1;  // kN3Moves index of the last move row the user pressed A / Left / Right on
int RepGapGet();
// 'Boss does 0x4E30 every 1.25 s, stands still between' (Stand still) / 'Boss uses 0x4E30 each time it attacks (gap 1.25 s)' (Fight normally)
int BossGapGet(); int SlotStance(int s);
void RepeatWhat(const N3Move& m, char* b, size_t n) {
    const int v = g_bossSlot >= 0 ? BossGapGet() : RepGapGet(), st = g_bossSlot >= 0 ? SlotStance(g_bossSlot) : -9;
    const int hold = st == -9 ? IdleHoldStatus() : st >= 2 ? 2 : st == 1 ? 1 : 0;
    char gap[32];
    if (v < 0) snprintf(gap, sizeof gap, "?");
    else if (v == 0) snprintf(gap, sizeof gap, "0 s (back to back)");  // 22349: "every 0.00 s" read as a bug
    else snprintf(gap, sizeof gap, "%d.%02d s", v / 1000, (v % 1000) / 10);
    if (hold == 2) snprintf(b, n, "Boss does 0x%04X every %s, stands still between", m.id, gap);
    else if (hold == 1) snprintf(b, n, "Boss does 0x%04X every %s once it stands still", m.id, gap);
    else snprintf(b, n, "Boss uses 0x%04X each time it attacks (gap %s)", m.id, gap);
}
// human #44361: the right-column type of a move row: Attack / Grab / Unblockable / Wind-up / Link / Twitch / Movement / Idle
void MoveTypeTag(const N3Move& m, char* b, size_t n) {
    const int c = N3MoveCat(&m);
    if (c == kMcGrab) { snprintf(b, n, "Grab"); return; }
    // human #126342: 'Projectile' (shockwave, thrown object, spawned blast) instead of Attack / Unblockable / Wind-up / Link; the row stays one
    // line (58 columns), so an unblockable one keeps 'Unblockable<n>' in its left id and says 'unblockable' in the footer.
    if (N3MoveProj(&m) && c != kMcTwitch && c != kMcMovement && c != kMcKiBreak && c != kMcUnsorted) { snprintf(b, n, "Projectile"); return; }
    if (c == kMcGreat) { snprintf(b, n, "Unblockable"); return; }  // its hit count is in the footer (the row stays one line)
    if (m.kind == 'S') { snprintf(b, n, "Wind-up"); return; }
    if (m.kind == 'L') { snprintf(b, n, "Link"); return; }
    if (N3MoveHitCat(c) || c == kMcHit0 || c == kMcHitUnknown || c == kMcAttack || c == kMcUnnamedAtk) { snprintf(b, n, "Attack"); return; }
    snprintf(b, n, "%s", m.kind == 'T' ? "Twitch" : m.kind == 'M' ? "Movement" : m.kind == 'I' ? "Idle" : c == kMcKiBreak ? "Ki break" : "Other");
}
const char* MoveName(const N3Move& m) {
    if (N3MoveProtected(m.id)) return "Idle / initialization";
    if (const char* ki = N3KiNote(m.chr, m.id)) return ki;  // user #14291: live-logged Ki-break ids get a plain name
    if (*m.label) return m.label;
    return m.kind == 'A' ? "Unlabelled attack" : m.kind == 'S' ? "Unlabelled wind-up" : m.kind == 'L' ? "Combo link (fragment)" : m.kind == 'T' ? "Twitch (state change)" :
           m.kind == 'M' ? "Step / turn" : "Unlabelled action";
}
bool g_showTwitch = false;  // user #13786: session only, default hidden
// Display only. Idle / initialization (ids 0 and 2) stays allowed; it is not a row, even with show-twitch on.
// user #14291: moves of boss chr in group c; off = how many are OFF, rpt = the repeating move if it is in this group
int MoveCatCount(uint32_t chr, int c, int* off = nullptr, const N3Move** rpt = nullptr) {
    int n = 0;
    if (off) *off = 0;
    if (rpt) *rpt = nullptr;
    for (int i = 0; i < N3_MOVE_COUNT; ++i) {
        const N3Move& m = kN3Moves[i];
        if (m.chr != chr || N3MoveCat(&m) != c || N3MoveProtected(m.id)) continue;  // hidden idle row is not a listed move
        ++n;
        if (off && MoveAllowed(m) == 0) ++*off;
        if (rpt && MoveRepeating(m)) *rpt = &m;
    }
    return n;
}
const N3Move* RepeatCandidate() {
    const uint32_t chr = MoveBoss();
    if (!chr) return nullptr;
    if (g_repPick >= 0 && g_repPick < N3_MOVE_COUNT && kN3Moves[g_repPick].chr == chr && !N3MoveProtected(kN3Moves[g_repPick].id)) return &kN3Moves[g_repPick];
    for (int i = 0; i < N3_MOVE_COUNT; ++i)
        if (kN3Moves[i].chr == chr && !N3MoveProtected(kN3Moves[i].id) && (g_showTwitch || !N3MoveTwitch(&kN3Moves[i])) && MoveAllowed(kN3Moves[i]) > 0) return &kN3Moves[i];
    return nullptr;
}
void RepeatFail(const char* src, const N3Move* m, const char* why) {
    Log("Training menu: REPEAT arm FAILED (%s) chr %u 0x%X: %s", src, m ? m->chr : 0u, m ? m->id : 0u, why);
    snprintf(g_msg, sizeof g_msg, "Repeat failed: %s", why);
    ToastF(cRed, 2000, "Repeat failed: %s", why);
}
// user #14423: seq = repeat the whole sequence that starts with m (Training follows the chain: the game's links play, then the gap)
bool RepeatArm(const N3Move* m, const char* src, bool seq = false) {
    using RepFn = int (*)(uint32_t, uint32_t, int);
    using SetFn = int (*)(uint32_t, uint32_t, int, int);
    const auto rep = (RepFn)TrainingExport(seq ? "Nioh3Training_SetMoveRepeatSeq" : "Nioh3Training_SetMoveRepeat");
    if (!m) { RepeatFail(src, m, "no move to repeat. Open a move group and press A on a move."); return false; }
    if (m->chr != MoveBoss()) { RepeatFail(src, m, "the boss changed; reopen its page."); return false; }
    if (N3MoveProtected(m->id)) { RepeatFail(src, m, "idle / initialization cannot be repeated. Pick an attack."); return false; }
    if (!rep || !TrainingExport("Nioh3Training_GetMoveRepeat")) { RepeatFail(src, m, seq ? "this Nioh3Training.asi has no sequence repeat (update it)." : "this Nioh3Training.asi has no repeat (update it)."); return false; }
    const int old = MoveAllowed(*m);
    bool switchedOn = false;
    if (old == 0) {  // repeat on an OFF move: switch it ON first, then repeat it
        const auto set = (SetFn)TrainingExport("Nioh3Training_SetMoveAllowed");
        const int rc = set ? set(m->chr, m->id, 1, 1) : 0;
        if (rc == 0) { RepeatFail(src, m, "could not switch the move ON."); return false; }
        switchedOn = true;
    }
    const int rr = rep(m->chr, m->id, 1);
    if (!rr || !MoveRepeating(*m)) {
        RepeatFail(src, m, !rr ? "the Training mod refused this move (see Nioh3Training.log)." : "the Training mod did not keep the repeat.");
        return false;
    }
    char what[96];
    RepeatWhat(*m, what, sizeof what);
    using StatusFn = int (*)();
    const auto hs = (StatusFn)TrainingExport("Nioh3Training_GetMoveHookStatus");
    const int hook = hs ? hs() : 0, hold = IdleHoldStatus();
    const bool noHook = hook < 0 && hold != 2;  // Fight normally needs the select hook; Stand still forces the move itself (drill)
    Log("Training menu: REPEAT arm (%s) chr %u 0x%X%s %s%s -> ON, stance %d, gap %d ms, hooks %d: %s", src, m->chr, m->id, seq ? " sequence" : "", MoveName(*m),
        switchedOn ? " (was OFF, switched ON)" : "", hold, RepGapGet(), hook, what);
    snprintf(g_msg, sizeof g_msg, "Repeat ON 0x%04X: %s.%s A again stops.", m->id, what, switchedOn ? " (Move switched ON.)" : "");
    if (noHook) ToastF(cOrange, 2000, "Repeat 0x%04X set, but move hooks failed: only works in Stand still. %s", m->id, what);
    else ToastF(cGreen, 2000, "Repeating 0x%04X: %s%s", m->id, what, switchedOn ? " (switched ON)" : "");
    return true;
}
void MoveToggle(int item, int dir) {
    if (!IsMoveItem(item)) return;
    const auto& move = kN3Moves[item - kItMoveBase];
    if (!N3MoveProtected(move.id)) g_repPick = item - kItMoveBase;
    if (move.chr != MoveBoss()) { snprintf(g_msg, sizeof g_msg, "The boss changed; reopen its page."); return; }
    // user #13623 / #14336 item 4: A = 'Repeat this move' ON / OFF (one repeat per boss: ON here moves it off any other move).
    // Left / Right = may the boss use this move on its own (OFF = never). No hidden key tricks.
    if (dir == 0) { if (MoveRepeating(move) && !RepeatIsSeq(move.chr)) RepeatStop("A on move"); else RepeatArm(&move, "A on move"); return; }  // #14423: A on the head of a repeating sequence = repeat just this move
    if (N3MoveProtected(move.id)) { snprintf(g_msg, sizeof g_msg, "Idle and initialization stay ON so the boss can resume after a skipped move."); return; }
    using Fn = int (*)(uint32_t, uint32_t, int, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_SetMoveAllowed");
    const int old = MoveAllowed(move);
    if (!f || old < 0) { snprintf(g_msg, sizeof g_msg, "Move controls unavailable in this Training build."); return; }
    const int on = dir > 0;
    if (on == old) { snprintf(g_msg, sizeof g_msg, "%s", on ? "Already allowed. Left blocks this move." : "Already blocked. Right allows this move."); return; }
    const bool repeating = MoveRepeating(move);
    const int rc = f(move.chr, move.id, on, 1);
    if (!on && repeating) {  // an OFF move must not keep repeating
        using RepFn = int (*)(uint32_t, uint32_t, int);
        if (const auto rep = (RepFn)TrainingExport("Nioh3Training_SetMoveRepeat")) rep(move.chr, move.id, 0);
        Log("Training menu: REPEAT stop (A turned 0x%X OFF) chr %u", move.id, move.chr);
        ToastF(cYellow, 2000, "0x%04X OFF: repeat stopped, the boss picks its own moves again.", move.id);
    }
    snprintf(g_msg, sizeof g_msg, "%s", rc == 1 ? (on ? "Allow ON (saved): the boss may choose this move. A toggles repeat." : "Allow OFF (saved): block the boss from choosing this move.") :
        rc == -1 ? "Changed this session, but saving failed. Retry to save." : "This action is required by the idle fallback and stays ON.");
}
// ---- D export helpers (moved from boss_rematch/rematch.cpp) ----
int TrainingGetInt(const char* name) {
    using G = int (*)();
    const auto g = (G)TrainingExport(name);
    return g ? g() : -1;
}
// Training on/off setting with a menu message (int set(on, save=1) returns the value now on): dir 0 flips `cur`, > 0 on, < 0 off.
// cur < 0 or no setter: g_msg = needs. (Boss aggro on me, Player can't die)
// ---- E aggro / player / repeat (moved from boss_rematch/rematch.cpp) ----
int AggroGet() { return TrainingGetInt("Nioh3Training_GetBossAggro"); }
int CantDieGet() { return TrainingGetInt("Nioh3Training_GetPlayerCantDie"); }
// human 2026-12-05: three modes OFF (0) / ON (1, no HP lost) / Can't die (2, hits take HP, never the last 1). A / Right = next, Left = previous.
static const char* CantDieName(int v) { return v < 0 ? "?" : v == 2 ? "CAN'T DIE" : v ? "ON" : "OFF"; }
void CantDieToggle(int dir) {  // user #14150: dir 0 / > 0 next mode, < 0 previous
    using S = int (*)(int, int);
    const auto set = (S)TrainingExport("Nioh3Training_SetPlayerCantDie");
    const int v = CantDieGet();
    if (!set || v < 0) { snprintf(g_msg, sizeof g_msg, "Needs a Nioh3Training.asi with 'Player can't die'."); return; }
    const int want = dir < 0 ? (v + 2) % 3 : (v + 1) % 3;
    int on = set(want, 1);
    if (want == 2 && on != 2) on = set(dir < 0 ? 1 : 0, 1);  // an older Nioh3Training.asi has no Can't die: skip it
    Log("Training menu: Player can't die -> %d", on);
    snprintf(g_msg, sizeof g_msg, "%s", on == 2 ? "Can't die: hits take HP as normal, but you never die (a lethal hit leaves 1 HP, then refills). Shift + 9 toggles it. Saved."
                                      : on ? "Infinite health ON: refill your HP during Training and Boss Matches. Saved."
                                           : "Infinite health OFF: normal damage. Training and arena Boss Matches retry in place after defeat. Saved.");
}
int RepGapGet() {
    using G = int (*)();
    const auto g = (G)TrainingExport("Nioh3Training_GetRepeatGap");
    return g ? g() : -1;
}
const N3Move* RepeatingMove() {
    const uint32_t chr = MoveBoss();
    for (int i = 0; chr && i < N3_MOVE_COUNT; ++i) if (kN3Moves[i].chr == chr && MoveRepeating(kN3Moves[i])) return &kN3Moves[i];
    return nullptr;
}
void RepeatStop(const char* src) {
    using RepFn = int (*)(uint32_t, uint32_t, int);
    const auto rep = (RepFn)TrainingExport("Nioh3Training_SetMoveRepeat");
    const N3Move* m = RepeatingMove();
    if (!rep || !m) {
        Log("Training menu: REPEAT stop (%s): nothing was repeating (boss chr %u)", src, MoveBoss());
        snprintf(g_msg, sizeof g_msg, "No move is repeating. A on a move starts one.");
        ToastF(cGray, 2000, "No move is repeating. A on a move starts one.");
        return;
    }
    rep(m->chr, m->id, 0);
    Log("Training menu: REPEAT stop (%s) chr %u 0x%X -> %s", src, m->chr, m->id, RepeatingMove() ? "STILL repeating" : "stopped");
    snprintf(g_msg, sizeof g_msg, "Repeat of 0x%04X stopped; the boss picks its own moves again.", m->id);
    ToastF(cYellow, 2000, "Repeat stopped (0x%04X): the boss picks its own moves again.", m->id);
}
