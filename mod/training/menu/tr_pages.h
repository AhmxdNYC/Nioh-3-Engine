// tr_pages.h - the pages of Training's two tabs: which rows each page lists, the row texts, footers, titles, section headers, Accept,
// Left / Right, the list filter, favorites, 'Reset this page', and the page_kit callbacks (menu/training_pages.cpp). Same pages,
// row ids, order and texts as Boss Rematch's hosted Training / Player tabs before batch F (rematch.cpp ItemsBase / UiAct / UiChange /
// UiFill / PageTitle / ItemGroup, menu/page_defaults_menu.h). Pure list rules: tr_pages_calc.h.
#pragma once
#include "tr_rows_moved.h"
#include "../../common/native_entry_gates_gen.h"

// ---- Training's list filter and favorites ----
int g_trainStop = 0;  // the Training lists' filter stop (All / Multi / era / Dojos / Scrolls / Favorites); stays until the game restarts
n3cat::ListCycle g_listCycle;
// Favourites: one list with Boss Match and Boss Rush, in the Bosses tool (common/boss_favs.h)
bool FavHas(const char* id) { return n3cat::BossFavHas(FavTool(), id); }
void EnsureListCycle() {
    CatalogEnsure();
    n3cat::BuildListCycle(g_rows, g_listCycle, false, false);
    if (g_trainStop < 0 || g_trainStop >= g_listCycle.Stops()) g_trainStop = 0;
}
const char* ListFilterLabel() { EnsureListCycle(); return g_listCycle.Label(g_trainStop); }
bool RowFav(size_t i) { return i < g_rows.size() && FavHas(g_rows[i].id); }
int FavRowOfItem(int item) {
    const int p = g_uiPages.page;
    const int row = p == uTrainHere && item >= kItTrainHere && item < kItTrainHere + kMaxRows ? item - kItTrainHere
                  : p == uTraining && item >= kItTeleport && item < kItTeleport + kMaxRows ? item - kItTeleport : -1;
    return row >= 0 && (size_t)row < g_rows.size() ? row : -1;
}
const char* FavMark(int row) { return RowFav((size_t)row) ? "* " : ""; }
bool FavChange(int item, int dir) {  // true = this was a list row. Right marks, Left unmarks.
    if (IsEnemyRow(item)) return EnemyFav(item, dir);
    const int row = FavRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = g_rows[(size_t)row];
    g_confirm = -9;
    snprintf(g_msg, sizeof g_msg, "%s", n3cat::BossFavSet(FavTool(), r.id, r.name, dir).c_str());
    return true;
}
const char* DlcLockForItem(int item) {
    if (item >= kItSummonRoster && item < kItSummonRosterEnd) return DlcLockRoster(item - kItSummonRoster);
    int row = -1;
    if (item >= kItTrainHere && item < kItTrainHere + kMaxRows) row = item - kItTrainHere;
    else if (item >= kItSummonA && item < kItSummonB) row = item - kItSummonA;
    else if (item >= kItSummonB && item < kItSummonEnd) row = item - kItSummonB;
    else if (item >= kItTeleport && item < kItTeleport + kMaxRows) row = item - kItTeleport;
    return row < 0 ? nullptr : DlcLockForRow(row);
}
// human #94922: a catalogue warning (known live problem) goes in front of that row's footer
void WarnFooter(char* footer, size_t nf, int row) {
    if (!footer || !nf || row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].warning[0]) return;
    char tmp[512];
    snprintf(tmp, sizeof tmp, "WARNING: %s %s", g_rows[(size_t)row].warning, footer);
    snprintf(footer, nf, "%s", tmp);
}
bool TrainHereOk(int row) { return row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].missionId && TrainingExport("Nioh3Training_TrainHere") && TrPagesSummonState() >= 0; }
#include "tr_practice_rows.h"  // 'Train in a boss arena' and 'Train here': always listed, dimmed only while a Boss Rush / boss match fight is going
bool g_showBosses = false;  // a practice pick went through: the next time the menu opens with its boss there, it opens on Active bosses
// 'Training - Choose an arena' row availability: the Trips tool takes the trip (needs nothing else).
const char* ArenaWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "boss row unavailable";
    const N3TripsApi* t = Trips();
    if (!t) return ArenasWhy();
    if (trp::ScrollArenaRow(g_rows[(size_t)row])) return N3_SVC_HAS(t, N3TripsApi, scroll_arena_state) ? nullptr : "needs a newer Trips tool";
    if (const char* why = ArenasWhy()) return why;
    // fight_now refuses a gear-stripping arena itself when its guards fail (an in-place swap still works); a tool too old to ask is refused here
    if (!N3_SVC_HAS(t, N3TripsApi, gear_refusal)) return N3GearGate(t, g_rows[(size_t)row].missionId, g_rows[(size_t)row].world);
    return nullptr;
}

bool g_arenaEmpty = false;  // the arena list's first switch: the boss waits there / nobody does
bool ArenaListed(const Row& r) {
    return g_arenaEmpty ? trp::EmptyArenaRow(r, [](const Row& a) { return NativeEntryGateFind(a.missionId, a.placement) != 0; }) : trp::TrainingArenaRow(r);
}
bool ArenaIsEmpty(int row) { return g_arenaEmpty || trp::ScrollArenaRow(g_rows[(size_t)row]); }  // nobody waits there
void ArenaBossToggle() { g_arenaEmpty = !g_arenaEmpty; g_confirm = -9; g_msg[0] = 0; }
bool InScrollArena() { const N3TripsApi* t = Trips(); return N3_SVC_HAS(t, N3TripsApi, scroll_arena_state) && t->scroll_arena_state() == N3SCROLL_ARENA_IN; }

// ---- page rows ----
struct ItemAdd {
    int* out;
    int cap;
    int n;
    void operator()(int item) { if (n < cap) out[n++] = item; }
};
#include "tr_fight_options.h"  // the shared page "Fight options"
#include "tr_page_defaults.h"  // ResetDiffer, ResetSet (tests/tr_page_defaults_test.cpp runs it offline)
int ItemsBase(int* out, int cap) {
    ItemAdd add{out, cap, 0};
    const int p = g_uiPages.page;
    if (p == uPracticeHub) {  // pick the arena or the boss, then what is running, the way out of it, then the options
        PracticeRowsAdd(add);
        if (TrainingExport("Nioh3Training_SummonSlot")) add(kItBossSumm);
        if (TrainingExport("Nioh3Training_SummonSlotChr")) add(kItEnemyOpen);
        if (PracticeToolsAvailable()) add(kItRootTools);  // Active bosses
        PstAddHubRows(add);  // Freeze / Step / Reset fight
        if (InScrollArena() || n3cat::CanReturn(ReturnInfo())) add(kItReturnHome);
        if (LeaveArenaOffered()) add(kItLeaveArena);
        RhythmAddRows(add);  // Boss rhythm (Beta) and its difficulty
        SubAddOpenRow(add, kSubBossKi);  // Boss Ki controls for all Training bosses
        add(kItDojoOpen);  // Dojo practice
        add(fightopt::kItOpen);  // Fight options
        add(kItBack);
        return add.n;
    }
    if (p == uPlayer) {  // Player settings (flattened: core stats directly on uPlayer)
        if (TrainingExport("Nioh3Training_SetPlayerCantDie")) add(kItCantDie);
        if (PstAvailable()) {
            add(kItPstBase + PS_PLAYER_INF_KI);
            add(kItPstBase + PS_PLAYER_INF_NIN);
            add(kItPstBase + PS_PLAYER_INF_SOUL);
            if (PstGet(PS_AP_FULL) >= 0) { add(kItPstBase + PS_AP_FULL); add(kItPstBase + PS_AP_HOLD); }
            add(kItPstBase + PS_DMG_DEALT);
            add(kItPstBase + PS_KI_DEALT);
            add(kItPstBase + PS_PLAYER_SPEED);
        }
        if (TrainingExport("Nioh3Training_BifSet")) add(kItBif);  // human 2026-12-15
        if (TrainingExport("Nioh3Training_KptSet")) add(kItKp);  // human 2026-12-15 Ki Pulse timing
        if (TrainingExport("Nioh3Training_SopStep")) add(kItSop);  // human 2026-12-17 Stone of Penance +value
        if (TrainingExport("Nioh3Training_UnlockAllSkills")) add(kItUnlockSkills);  // Unlock all Martial Arts & Ninjutsu
        add(kItBack);
        return add.n;
    }
    if (SubAddPage(add)) { add(kItBack); return add.n; }  // TASK #137249
    if (p == uDojo) { DojoAddPage(add); add(kItBack); return add.n; }
    if (p == uEnemies) { EnemyAddPage(add); add(kItBack); return add.n; }
    if (p == uFight) { fightopt::Rows(FoSet(), add); add(kItBack); return add.n; }
    if (p == uBossVitals) { BvAddPage(add); SubAddOpenRow(add, kSubBossKi); add(kItBack); return add.n; }  // user #14320
    if (p == uTrainHere) {  // user #13223: every boss with a mission id; human #95418: one A-Z run, favorites first
        EnsureListCycle();
        add(kItListFilter);  // #79069
        if (g_rows.empty()) { add(kItNoBossList); add(kItNoBossListFix); }
        for (int item : trp::ListItems(g_rows, g_listCycle, g_trainStop, kItTrainHere, trp::TrainHereRow, RowFav)) add(item);
        add(kItBack);
        return add.n;
    }
    if (p == uTraining) {  // user #13197: arena rows only (details in the footer)
        EnsureListCycle();
        if (!g_rows.empty()) {
            add(kItArenaBoss);
            add(kItListFilter);  // #79069
            for (int item : trp::ListItems(g_rows, g_listCycle, g_trainStop, kItTeleport, ArenaListed, RowFav)) add(item);
        } else { add(kItNoBossList); add(kItNoBossListFix); }
        add(kItBack);
        return add.n;
    }
    if (p == uReturn) {  // the Return object of a Training arena / session
        using Fn = int (*)();
        const auto live = (Fn)TrainingExport("Nioh3Training_SessionActive");
        if (live && (live() & 1)) add(kItAgain);
        add(kItReturnHome);
        if (LeaveArenaOffered()) add(kItLeaveArena);
        PracticeRowsAdd(add);
        if (PracticeToolsAvailable()) add(kItRootTools);
        if (TrainingExport("Nioh3Training_SummonSlot")) add(kItBossSumm);
        add(kItBack);
        return add.n;
    }
    if (p == uTools) {  // Active bosses (#14301): one row per spawned boss (#14309), add, timed CPU / idle switch (#14313)
        for (int s = 0; s < SlotCountUi(); ++s) if (SlotChr(s)) add(kItBossOpenBase + s);
        if (TrainingExport("Nioh3Training_SummonSlot") && FreeSlot() >= 0) add(kItSumAnother);
        if (TrainingExport("Nioh3Training_StanceTimer") && SpawnedCount()) add(kItStanceTimer);
        if (TrainingExport("Nioh3Training_ReturnHome")) add(kItReturnHome);
        if (TrainingExport("Nioh3Training_DespawnAll") && SpawnedCount()) add(kItDespawnAll);  // #14336 item 6; last, as "Remove this boss" on a boss's page
        add(kItMoveKey);
        add(kItBack);
        return add.n;
    }
    if (p == uBoss) {  // user #14336 item 2: every per-boss setting lives here, once
        const uint32_t chr = SlotChr(g_bossSlot);
        if (g_uiMoveChr != chr) g_uiMoveChr = chr;
        add(kItBossStance);
        if (TrainingExport("Nioh3Training_SetSlotAggro")) add(kItBossAggro);
        if (TrainingExport("Nioh3Training_SetRepeatLast")) add(kItBossLast);  // human #68578
        if (TrainingExport("Nioh3Training_SetRepeatFlow")) add(kItRepFlow);  // human #122193
        if (TrainingExport("Nioh3Training_SetRepeatGapChr")) add(kItBossGap);
        if (TrainingExport("Nioh3Training_ResetSlotPos")) add(kItBossReset);
        if (BvAvailable()) add(kItBvOpenBase + g_bossSlot);
        if (TrainingExport("Nioh3Training_SetMoveAllowed")) {
            if (PhaseRowShown(chr)) add(kItMstPhase);
            if (MstChoice(chr)) add(kItMoveState);
            for (int c : kMcOrder) if (MoveCatCount(chr, c)) add(kItMoveCatBase - c);  // user #22349
            if (SeqCount(chr) + ComboCount(chr)) add(kItMoveCatBase - kMcSeq);  // user #14317
        }
        if (TrainingExport("Nioh3Training_DespawnSlot")) add(kItBossRemove);
        add(kItBack);
        return add.n;
    }
    if (p == uSummon) {  // user #14336 item 7: 'Add a boss' = boss list, the boss takes the next free letter
        if (TrainingExport("Nioh3Training_SummonSlot")) {
            CatalogEnsure();
            using CanFn = int (*)(uint32_t);
            const auto can = (CanFn)TrainingExport("Nioh3Training_CanSummon");
            std::vector<std::pair<std::string, int>> sm;  // human #95418: catalogue rows and roster-only bosses in one A-Z list
            for (size_t i = 0; i < g_rows.size(); ++i)
                if (g_rows[i].missionId && g_rows[i].route != n3cat::kE && (!can || can(g_rows[i].missionId))) sm.emplace_back(g_rows[i].name, kItSummonA + (int)i);
            const int nr = RosterCount();
            for (int i = 0; i < nr && i < kItSummonRosterEnd - kItSummonRoster; ++i) { char nm[64] = ""; RosterEntry(i, nm, sizeof nm); sm.emplace_back(nm, kItSummonRoster + i); }
            trp::SummonOrder(sm);
            for (size_t k = 0; k < sm.size() && add.n < add.cap; ++k) add(sm[k].second);
        }
        add(kItBack);
        return add.n;
    }
    if (p == uMoveCat) {  // user #14291: one move group of the current boss, every move of it (no filter)
        const uint32_t chr = MoveBoss();
        if (g_uiMoveChr != chr) { g_uiMoveChr = chr; g_sel = 0; g_msg[0] = 0; }
        if (g_moveCat == kMcSeq) {  // user #14317
            for (int i = 0; i < BOSS_COMBO_N; ++i) if (ComboShown(kBossCombos[i], chr)) add(kItComboBase + i);
            for (int i = 0; i < N3_MOVE_COUNT; ++i) if (kN3Moves[i].chr == chr && SeqHead(chr, kN3Moves[i].id) && MstPass(kN3Moves[i])) add(kItSeqBase + i);
            add(kItBack);
            return add.n;
        }
        for (int pass = 0; pass < 2; ++pass)  // live-logged Ki-break ids first on the Ki break page, then catalogue order
            for (int i = 0; i < N3_MOVE_COUNT; ++i) {
                const N3Move& m = kN3Moves[i];
                if (m.chr != chr || N3MoveCat(&m) != g_moveCat || N3MoveProtected(m.id) || !MstPass(m)) continue;
                if ((N3KiNote(m.chr, m.id) ? 0 : 1) != pass) continue;
                add(kItMoveBase + i);
            }
        add(kItBack);
        return add.n;
    }
    add(kItBack);
    return add.n;
}
int PgItems(int* out, int cap) {
    int n = ItemsBase(out, cap);
    if (n > 0 && n < cap && out[n - 1] == kItBack) {  // above Back: "Reset this page", on the first page "Reset this mod"
        --n;
        pk::ResetRows([&](int item) { out[n++] = item; }, g_uiPages.page == uPracticeHub ? 0 : g_uiPages.page);
        out[n++] = kItBack;
    }
    return n;
}


// ---- the list filter row (A / Left / Right) ----
void CycleListFilter(int dir) {
    int* rows;
    const int n0 = pk::detail::Items(rows);
    int anchor = kItListFilter;
    if (g_sel >= 0 && g_sel < n0) anchor = rows[g_sel];
    EnsureListCycle();
    const int nstop = g_listCycle.Stops();
    if (nstop < 1) return;
    g_trainStop += dir < 0 ? -1 : 1;
    if (g_trainStop >= nstop) g_trainStop = 0;
    if (g_trainStop < 0) g_trainStop = nstop - 1;
    const int n1 = pk::detail::Items(rows);
    g_sel = n3cat::KeepVisibleSel(rows, n1, g_sel, anchor);
    g_confirm = -9;
    g_msg[0] = 0;
    Log("Training menu: boss list filter -> %s", ListFilterLabel());
}

// ---- Accept ----
bool UiBack() {
    if (g_confirm != -9) { g_confirm = -9; g_msg[0] = 0; return false; }
    g_msg[0] = 0;
    return !g_uiPages.Back(g_sel);
}
bool UiActBossOpen(int item) {  // user #14309: Boss X page
    g_bossSlot = item - kItBossOpenBase;
    SetMoveSlot(g_bossSlot);
    g_uiPages.Enter(uBoss, g_sel);
    g_uiMoveChr = SlotChr(g_bossSlot); g_sel = 0; g_msg[0] = 0; g_confirm = -9;
    Log("Training menu: Boss %c page opened (%s)", 'A' + g_bossSlot, SlotBossName(g_uiMoveChr));
    return false;
}
bool UiActRootOpen(int item) {  // user #13164 / #13197 / #13223
    if (IsPracticeRow(item) && PracticeRefused()) return false;
    if ((item == kItTrainHereOpen || item == kItBossSumm) && SummonRefused()) return false;
    g_uiPages.Enter(item == kItBossSumm ? uSummon : item == kItArenas ? uTraining : item == kItTrainHereOpen ? uTrainHere : uTools, g_sel);
    g_sel = 0; g_confirm = -9; g_msg[0] = 0;
    if (item == kItArenas || item == kItTrainHereOpen) {
        CatalogEnsure();
        if (g_rows.empty()) snprintf(g_msg, sizeof g_msg, "%s", n3cat::kNoListHelp);
    }
    // ally #89: Boss A is the Training session boss (arena boss): a new summon goes to the free slot B instead of replacing it
    if (item == kItBossSumm && SlotChr(0) && !SlotChr(1)) g_sumSlot = 1;
    return false;
}
// 'Training - Choose a boss': start a Training session with that boss right here (no Picture Scroll rows: trp::TrainHereRow).
bool UiActTrainHere(int item) {
    const int row = item - kItTrainHere;
    if (row < 0 || (size_t)row >= g_rows.size() || PracticeRefused() || SummonRefused()) return false;
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); return false; }
    if (!g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == n3cat::kE) { snprintf(g_msg, sizeof g_msg, "A Picture Scroll has no Training arena."); return false; }
    if (PickWaits(UiActTrainHere, item, g_rows[(size_t)row].name)) return true;
    using Fn = int (*)(uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_TrainHere");
    const int rc = f ? f(g_rows[(size_t)row].missionId) : 0;
    Log("Training menu: 'Training here' %s -> %d", g_rows[(size_t)row].id, rc);
    if (!rc) { snprintf(g_msg, sizeof g_msg, "Busy (a summon or load is running): try again in a moment."); return false; }
    g_showBosses = true;
    ToastF(cGreen, 5000, "Training: %s, right here (boss stands still, retry in place)...", g_rows[(size_t)row].name);
    return true;
}
// An empty Picture Scroll arena: the Trips tool runs the whole trip (no waves; the game saves before it and after it, not in it). true = on the way.
bool ScrollArenaGo(const N3TripsApi* t, const Row& r, const std::string& name) {
    const n3cat::WaveNudge n = n3cat::WaveNudgeAt(n3cat::WaveWakeStep(r));  // the record's place -> the middle of the arena
    N3ScrollArenaReq req{};
    req.size = sizeof req; req.mission = r.storyMission; req.record = r.emakiIndex; req.name = name.c_str();
    req.offset[0] = n.dx; req.offset[1] = n.dy; req.offset[2] = n.dz;
    snprintf(req.owner, sizeof req.owner, "Training");
    return t->scroll_arena(&req) != 0;
}
// 'Training - Choose an arena': the boss's arena by the Trips tool, as a Training session (SetPracticeNext(1)). No arena route: Train here.
bool ActArena(int item) {
    static bool confirmedTrain = false;
    const int row = item - kItTeleport;
    if (row < 0 || (size_t)row >= g_rows.size()) return false;
    const Row& r = g_rows[(size_t)row];
    if (PracticeRefused()) { g_confirm = -9; return false; }
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); g_confirm = -9; return false; }
    const char* unavailable = ArenaWhy(row);
    const bool scroll = trp::ScrollArenaRow(r), empty = ArenaIsEmpty(row);
    const std::string name = trp::ArenaName(r);
    if (unavailable && !empty && TrainHereOk(row)) {  // arena route unavailable: Train here instead (confirm first)
        if (g_confirm != item || !confirmedTrain) {
            g_confirm = item; confirmedTrain = true;
            snprintf(g_msg, sizeof g_msg, "Arena route: %s. Train against %s here? A confirm / B back.", unavailable, r.name);
            return false;
        }
        g_confirm = -9;
        return UiActTrainHere(kItTrainHere + row);
    }
    if (unavailable) { snprintf(g_msg, sizeof g_msg, "%s", unavailable); return false; }
    const N3TripsApi* t = Trips();
    char why[160] = "";
    if (!t->can_start(0, why, (int)sizeof why)) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why[0] ? why : "a trip cannot start now"); return false; }
    if (g_confirm != item || confirmedTrain) {
        g_confirm = item; confirmedTrain = false;
        if (scroll) snprintf(g_msg, sizeof g_msg, "Go to %s? No one is there. Items, XP and Amrita gained or lost there stay. A confirm / B back. Solo only.", name.c_str());
        else snprintf(g_msg, sizeof g_msg, empty ? "Go to %s's arena without the boss? A confirm / B back. Solo only." : "Go to %s's arena? The boss stands still there. A confirm / B back. Solo only.", r.name);
        if (r.warning[0]) { const size_t used = strlen(g_msg); snprintf(g_msg + used, sizeof g_msg - used, " WARNING: %s", r.warning); }  // human #94922
        return false;
    }
    g_confirm = -9;
    if (!empty) SetPracticeNext(1);
    N3TripLabel label{};
    label.size = sizeof label; label.version = N3TRIPLABEL_VERSION; label.mode = N3TRIP_TRAINING;
    label.bossMission = empty ? 0 : r.missionId; label.arenaMission = r.missionId;
    if (!empty) snprintf(label.boss, sizeof label.boss, "%s", r.name);
    snprintf(label.arena, sizeof label.arena, "%s", r.name);
    if (t->label && !scroll) t->label(&label);
    N3TripReq req{};
    req.size = sizeof req; req.mode = N3TRIP_TRAINING; req.start_point = r.fightStart;
    (empty ? req.arena_mission : req.boss_mission) = r.missionId;
    if (empty) req.flags = N3TRIP_F_ARENA_ONLY;  // the mission's own load and the arena's spot; its boss waits for a gate nobody asks for
    snprintf(req.owner, sizeof req.owner, "Training");
    const int rc = scroll ? ScrollArenaGo(t, r, name) : t->fight_now(&req);
    Log("Training menu: train in arena %s%s (mission 0x%X, start %u) -> %d", r.id, empty ? ", no boss" : "", scroll ? r.storyMission : r.missionId, r.fightStart, rc);
    if (!rc) {
        SetPracticeNext(0);
        char last[160] = "";
        if (t->last_refusal) t->last_refusal(last, (int)sizeof last);
        snprintf(g_msg, sizeof g_msg, "Not now: %s.", last[0] ? last : "the trip was refused");
        return false;
    }
    TrPagesEndStuck();
    g_showBosses = !empty;
    if (empty) ToastF(cWhite, 6000, "Training: to the empty arena (%s)...", name.c_str());
    else ToastF(cWhite, 6000, "Training: into the arena with %s...", r.name);
    return true;
}
bool UiActDespawnAll() {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_DespawnAll");
    const int rc = f ? f() : 0;
    Log("Training menu: 'Despawn all bosses' -> %d", rc);
    snprintf(g_msg, sizeof g_msg, "%s", rc ? "Removing every summoned boss." : "Busy: try again in a moment.");
    return false;
}
bool UiActSummonSlot(int item) {  // the old A / B summon rows (kept for their ids)
    const int slot = item >= kItSummonB ? 1 : 0;
    const int row = item - (slot ? kItSummonB : kItSummonA);
    if (SummonRefused()) return false;
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId) { snprintf(g_msg, sizeof g_msg, "No boss mission id for this row: cannot summon it."); return false; }
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); return false; }
    if (PickWaits(UiActSummonSlot, item, g_rows[(size_t)row].name)) return true;
    using Fn = int (*)(int, uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_SummonSlot");
    const int rc = f ? f(slot, g_rows[(size_t)row].missionId) : 0;
    Log("Training menu: summon %s as Boss %c -> %d", g_rows[(size_t)row].id, 'A' + slot, rc);
    if (!rc) { snprintf(g_msg, sizeof g_msg, "Busy (a summon or load is running): try again in a moment."); return false; }
    ToastF(cGreen, 4000, "Summoning %s as Boss %c...", g_rows[(size_t)row].name, 'A' + slot);
    return true;
}
bool UiActMoveCatOpen(int item) {  // user #14291: open that move group's page
    g_moveCat = kItMoveCatBase - item;
    g_uiPages.Enter(uMoveCat, g_sel);
    g_uiMoveChr = MoveBoss(); g_msg[0] = 0; g_confirm = -9;
    g_sel = 0;  // #14336 item 4: the page holds move rows only
    Log("Training menu: move group '%s' opened (#14291)", CatName(g_moveCat));
    return false;
}
bool UiActLeaveArena() {
    const int rc = LeaveArena("menu");
    if (rc == 0) { snprintf(g_msg, sizeof g_msg, "Leave arena is not available."); return false; }
    ToastF(cWhite, 6000, "Training: boss mode ended. Open the map and travel to a shrine.");
    return true;
}
bool UiActReturnHome() {  // the way out of a running swap / arena session
    using Fn = int (*)();
    const auto ret = (Fn)TrainingExport("Nioh3Training_ReturnHome");
    const int rc = ret ? ret() : 0;
    Log("Training menu: 'Return to where I was' -> %d (info %d)", rc, ReturnInfo());
    if (rc == -1) { snprintf(g_msg, sizeof g_msg, "Already returning..."); return false; }
    if (rc == 0) { snprintf(g_msg, sizeof g_msg, "%s", n3cat::kReturnNothing); return false; }
    ToastF(cWhite, 5000, rc == 1 ? "Training: back to where you were..." : "Training: arena session ended (no stored spot to return to).");
    return true;
}
bool UiActAgain() {
    const int rc = TrPagesGateAgain();
    Log("Training menu: 'Fight again' -> %d", rc);
    if (!rc) { snprintf(g_msg, sizeof g_msg, "No Training round to restart."); return false; }
    ToastF(cGreen, 4000, "Training: fight again...");
    return true;
}
bool PgAct(int item) {
    if (IsMoveItem(item)) { MoveToggle(item, 0); return false; }
    if (IsSeqItem(item)) { SeqToggle(item, 0); return false; }  // user #14317
    if (ComboOf(item)) { ComboToggle(item, 0); return false; }
    if (item == kItMstPhase) return PhaseStart(MoveBoss());
    if (IsBossOpenItem(item)) return UiActBossOpen(item);
    if (item == kItMoveState) { MstStep(MoveBoss(), 1); return false; }
    if (item == kItMoveKey) { MoveKeyToggle(0); return false; }
    if (item == kItBossStance) { BossStanceSet(0); return false; }
    if (item == kItBossAggro) { BossAggroSet(0); return false; }
    if (item == kItBossGap) { BossGapStep(0); return false; }
    if (item == kItBossLast) { RepeatLastStep(MoveBoss(), 1); return false; }  // human #68578
    if (item == kItRepFlow) { RepFlowToggle(); return false; }  // human #122193
    if (item == kItBossReset) { BossResetPos(); return false; }
    if (item == kItBossRemove) { if (BossRemove()) { g_msg[0] = 0; g_uiPages.Back(g_sel); } return false; }
    if (item == kItStanceTimer) return StanceTimerAct();  // user #14313: arming closes the menu (get ready)
    if (item == kItSumAnother) { g_uiPages.Enter(uSummon, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return false; }
    if (item == kItCantDie) { CantDieToggle(0); return false; }  // user #14150
    if (item == kItBif) { BifToggle(0); return false; }  // human 2026-12-15
    if (item == kItKp) { KptToggle(0); return false; }  // human 2026-12-15
    if (item == kItSop) { SopChange(0); return false; }  // human 2026-12-17
    if (item == kItUnlockSkills) { UnlockSkillsAct(); return false; }
    if (BvAct(item)) return false;  // user #14320
    if (SubOpenChange(item, 0)) return false;  // TASK #137249: opens the page
    if (PstChange(item, 0)) return false;  // user #22389
    if (FoChange(item, 0)) return false;
    if (DojoChange(item, 0)) return false;
    if (RhythmChange(item, 0)) return false;
    if (IsEnemyItem(item)) return EnemyChange(item, 0);
    if (item == kItRootTools || item == kItTrainHereOpen || item == kItArenas || item == kItBossSumm) return UiActRootOpen(item);
    if (item >= kItTrainHere && item < kItTrainHereEnd) return UiActTrainHere(item);  // user #13223
    if (item == kItDespawnAll) return UiActDespawnAll();
    if (item >= kItSummonA && item < kItSummonB) return SummonAnother(item - kItSummonA);  // user #14336 item 7: next free letter
    if (item >= kItSummonRoster && item < kItSummonRosterEnd) return SummonRoster(item - kItSummonRoster);  // user #22984
    if (item >= kItSummonA && item < kItSummonEnd) return UiActSummonSlot(item);
    if (IsMoveCatItem(item)) return UiActMoveCatOpen(item);  // user #14291
    if (item == kItLeaveArena) return UiActLeaveArena();
    if (item == kItReturnHome) return UiActReturnHome();
    if (item == kItAgain) return UiActAgain();
    if (item == kItBack) return UiBack();
    if (item == kItArenaBoss) { ArenaBossToggle(); return false; }
    if (item == kItListFilter) { CycleListFilter(0); return false; }
    if (item >= kItTeleport && item < kItTeleport + kMaxRows) return ActArena(item);
    return false;
}

// ---- Left / Right ----
void PgChange(int item, int dir) {
    static n3cat::FavHoldGuard favHold;  // #89941: a held Left must not walk down the Favorites list removing each row
    const uint64_t now = GetTickCount64();
    if (dir && favHold.Swallow(now, item)) return;
    if (item == kItArenaBoss) { if (dir) ArenaBossToggle(); return; }
    if (item == kItListFilter) { CycleListFilter(dir); return; }
    if (FavChange(item, dir)) {
        int* items;
        const int count = pk::detail::Items(items);
        g_sel = n3cat::KeepVisibleSel(items, count, g_sel, item);  // follow the same row after promotion / demotion
        if (g_sel >= count || items[g_sel] != item)  // the row left this list: guard the row the cursor landed on
            favHold.Lock(now, count > 0 ? items[g_sel >= count ? count - 1 : g_sel] : 0);
        return;
    }
    if (IsMoveItem(item)) { MoveToggle(item, dir); return; }
    if (IsSeqItem(item)) { SeqToggle(item, dir); return; }  // user #14317
    if (ComboOf(item)) { ComboToggle(item, dir); return; }
    if (item == kItMoveState) { if (dir) MstStep(MoveBoss(), dir); return; }
    if (item == kItMoveKey) { if (dir) MoveKeyToggle(dir); return; }
    if (item == kItBossStance) { BossStanceSet(dir); return; }  // user #14309: per boss
    if (item == kItBossAggro) { BossAggroSet(dir); return; }
    if (item == kItBossGap) { BossGapStep(dir); return; }
    if (item == kItBossLast) { RepeatLastStep(MoveBoss(), dir); return; }  // human #68578
    if (item == kItRepFlow) { RepFlowToggle(); return; }  // human #122193
    if (item == kItStanceTimer) {  // user #14313: 1..10 s
        if (dir) { g_stSec = g_stSec + (dir > 0 ? 1 : -1); g_stSec = g_stSec < 1 ? 1 : g_stSec > 10 ? 10 : g_stSec; g_msg[0] = 0; }
        return;
    }
    if (item == kItCantDie) { CantDieToggle(dir); return; }  // user #14150
    if (item == kItBif) { BifToggle(dir); return; }  // human 2026-12-15
    if (item == kItKp) { KptToggle(dir); return; }  // human 2026-12-15
    if (item == kItSop) { SopChange(dir); return; }  // human 2026-12-17
    if (BvChange(item, dir)) return;  // user #14320
    if (SubOpenChange(item, dir)) return;  // TASK #137249
    if (PstChange(item, dir)) return;  // user #22389
    if (FoChange(item, dir)) return;
    if (DojoChange(item, dir)) return;
    if (IsEnemyItem(item)) { EnemyChange(item, dir); return; }
    if (item == kItSumPassive) { SumPassiveStep(dir); return; }
}

// ---- titles, section headers ----
// About 21 letters fit on the title line of the menu: the page only, the menu already shows "Boss Practice" beside it. Boss names go to the line below.
const char* PageTitle(const char* movesTitle) {  // user #13279/#13293/#13296: plain page titles
    const int p = g_uiPages.page;
    if (const char* st = SubPageTitle(p)) return st;  // TASK #137249
    if (p == uDojo) return "Dojo practice";
    if (p == uEnemies) return "Add an enemy";
    if (p == uFight) return fightopt::kTitle;
    return p == uTraining ? "Choose an arena" : p == uPracticeHub ? "Training" : p == uTrainHere ? "Choose a boss"
         : p == uSummon ? "Add a boss" : p == uReturn ? "Return" : p == uTools ? "Active bosses" : p == uBoss ? movesTitle
         : p == uPlayer ? "Player settings" : p == uBossVitals ? BvTitle() : p == uMoveCat ? movesTitle : "Training";
}
const char* PracticeStatus(int p) {  // the first line of the pages that bring a boss: "ready" only when they can
    static char b[112];
    const bool here = p == uPracticeHub || p == uTrainHere || p == uSummon || p == uEnemies;
    if (!here && p != uTraining) return "ready";
    if (g_pick.until) { const uint64_t t = GetTickCount64(); snprintf(b, sizeof b, "%.40s starts as soon as it's loaded (%d s)", g_pick.name, g_pick.until > t ? (int)((g_pick.until - t + 999) / 1000) : 0); return b; }
    const char *summon = here ? SummonWhy() : nullptr, *arena = p == uTraining || p == uPracticeHub ? ArenasWhy() : nullptr;
    if (p != uPracticeHub || !summon || !arena || !strcmp(summon, arena)) {
        if (p == uPracticeHub && !summon != !arena) { snprintf(b, sizeof b, summon ? "summoning: %s" : "arenas: %s", summon ? summon : arena); return b; }
        if (summon || arena) return summon ? summon : arena;
        return g_rows.empty() && p != uEnemies ? "needs the Bosses tool" : "ready";
    }
    snprintf(b, sizeof b, "summoning: %s, arenas: %s", summon, arena);
    return b;
}
void PgTitle(char* buf, size_t n) {
    static char movesTitle[64], status[112];
    snprintf(movesTitle, sizeof movesTitle, "Boss moves");
    snprintf(status, sizeof status, "%s", g_uiPages.page == uMoveCat || g_uiPages.page == uBoss ? "start a fight first" : PracticeStatus(g_uiPages.page));
    if (g_uiPages.page == uBossVitals) BvStatus(status, sizeof status);
    if (g_uiPages.page == uMoveCat || g_uiPages.page == uBoss) {
        const uint32_t chr = MoveBoss();
        char who[16] = "Boss moves";
        if (g_bossSlot >= 0) snprintf(who, sizeof who, "Boss %c", 'A' + g_bossSlot);
        if (chr && g_uiPages.page == uBoss) { snprintf(movesTitle, sizeof movesTitle, "%.40s", SlotBossName(chr)); snprintf(status, sizeof status, "%s", who); }
        else if (chr) snprintf(status, sizeof status, "%s - %.40s - no moves recorded yet", who, SlotBossName(chr));
        else if (g_bossSlot >= 0) { snprintf(movesTitle, sizeof movesTitle, "%s", who); snprintf(status, sizeof status, "gone"); }
        for (int i = 0; g_uiPages.page != uBoss && i < N3_MOVE_COUNT; ++i)
            if (kN3Moves[i].chr == chr) {  // user #14291: 'Attacks: 24', below it 'Boss A - Minamoto no Yoritomo'
                snprintf(movesTitle, sizeof movesTitle, "%s: %d", CatName(g_moveCat), g_moveCat == kMcSeq ? SeqCount(chr) + ComboCount(chr) : MoveCatCount(chr, g_moveCat));
                snprintf(status, sizeof status, "%s - %.40s%s%s", who, kN3Moves[i].boss, g_mstState == MST_ALL ? "" : " - ", g_mstState == MST_ALL ? "" : MstStateName(g_mstState));
                break;
            }
    }
    trp::TitleLine(buf, n, PageTitle(movesTitle), TR_PAGES_VERSION, status);
}
const char* PgGroup(int item) {  // section header above an item (nullptr = none)
    const int p = g_uiPages.page;
    if (item == kItBack) return nullptr;
    if (p == uBossVitals) return IsSubOpenItem(item) ? "All bosses" : BvGroup(item);  // user #14320 / #22389
    if (p == uPlayer) {
        if (item == kItCantDie || item == kItPstBase + PS_PLAYER_INF_KI || item == kItPstBase + PS_PLAYER_INF_NIN ||
            item == kItPstBase + PS_PLAYER_INF_SOUL || item == kItPstBase + PS_AP_FULL || item == kItPstBase + PS_AP_HOLD)
            return "Survival & Resources";
        if (item == kItPstBase + PS_DMG_DEALT || item == kItPstBase + PS_KI_DEALT || item == kItPstBase + PS_PLAYER_SPEED)
            return "Damage & Speed";
        if (item == kItBif || item == kItKp || item == kItSop || item == kItUnlockSkills)
            return "Training Tools";
        return nullptr;
    }
    if (IsSubPage(p)) return SubPageGroup(p, item);
    if (p == uFight) return fightopt::Group(FoSet(), item);
    if (p == uDojo) return DojoGroup(item);
    if (p == uPracticeHub) return IsPracticeRow(item) || item == kItBossSumm || item == kItEnemyOpen ? "Pick a boss" : item == kItReturnHome || item == kItLeaveArena ? n3cat::kLeaveGroup
                                : IsRhythmRow(item) || IsSubOpenItem(item) || item == kItDojoOpen || item == fightopt::kItOpen ? "Options" : "This fight";
    if (p == uEnemies) return EnemyGroup(item);
    if (p == uTools) return IsBossOpenItem(item) ? "Active bosses" : item == kItSumAnother ? "Add a boss" : item == kItStanceTimer ? "All bosses" : item == kItDespawnAll ? "Remove" : item == kItMoveKey ? "Options" : item == kItReturnHome ? n3cat::kLeaveGroup : nullptr;
    if (p == uBoss) return item == kItBossStance || item == kItBossAggro || item == kItBossLast || item == kItRepFlow || item == kItBossGap || item == kItBossReset ? "This boss" : IsBvOpenItem(item) ? "Health and Ki"
                         : item == kItMstPhase || item == kItMoveState || IsMoveCatItem(item) ? "His moves, by type and hit count" : item == kItBossRemove ? "Remove" : nullptr;
    if (p == uSummon) return item >= kItSummonA && item < kItSummonRosterEnd ? "Add a boss" : nullptr;
    if (p == uMoveCat) return IsSeqItem(item) || ComboOf(item) ? "Move chains (A: repeat on/off)" : IsMoveItem(item) ? "A: repeat | Left: block move | Right: allow move" : nullptr;
    return nullptr;
}

// ---- row texts ----
void PgRow(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    const int item = it[i];
    char t[sizeof(N3PageRow::text)]; uint32_t c = cGray;
    if (BvRowText(item, sel, mk, t, sizeof t, &c) || SubOpenRowText(item, sel, mk, t, sizeof t, &c) || PstRowText(item, sel, mk, t, sizeof t, &c)) { add(c, sel, "%s", t); return; }
    if (DojoRowText(item, sel, mk, t, sizeof t, &c) || EnemyRowText(item, sel, mk, t, sizeof t, &c)) { add(c, sel, "%s", t); return; }
    if (RhythmRowText(item, sel, mk, t, sizeof t, &c) || FoRowText(item, sel, mk, t, sizeof t, &c)) { add(c, sel, "%s", t); return; }
    if (const BossCombo* cb = ComboOf(item)) { ComboRow(add, *cb, sel, mk); return; }
    if (item == kItMstPhase) { char ph[96]; PhaseRowText(MoveBoss(), ph, sizeof ph); add(sel ? cWhite : cGray, sel, "%s %s", mk, ph); return; }
    if (item == kItMoveState) { add(sel ? cWhite : g_mstState == MST_ALL ? cGray : cYellow, sel, "%s Moves of: %s", mk, MstStateName(g_mstState)); return; }
    if (item == kItMoveKey) { const int on = TrPagesMovesKey(-1); add(sel ? cWhite : on ? cGreen : cGray, sel, "%s Quick Move-List Hotkey (Shift+M): %s", mk, on ? "ON" : "OFF"); return; }
    if (UiFillRowBoss(add, it, i, sel, mk)) return;
    if (UiFillRowNavTools(add, it, i, sel, mk)) return;
    if (item == kItReturnHome) {
        if (InScrollArena()) { add(sel ? cWhite : cGreen, sel, "%s %s   <- leaves the Picture Scroll arena", mk, n3cat::kReturnRow); return; }
        const int f = ReturnInfo();
        add(sel ? cWhite : n3cat::ReturnReady(f) ? cGreen : n3cat::CanReturn(f) ? cGray : cDim, sel, "%s %s%s", mk, n3cat::kReturnRow, n3cat::ReturnTail(f));
    } else if (item == kItAgain) add(sel ? cWhite : cGreen, sel, "%s Fight again", mk);
    else if (item == kItDespawnAll) {  // #14336 item 6: the bosses actually spawned
        char list[80] = ""; size_t o = 0;
        for (int sl = 0; sl < SlotCountUi() && o < sizeof list; ++sl) if (SlotChr(sl)) o += (size_t)snprintf(list + o, sizeof list - o, "%s%c: %.24s", o ? ", " : "", 'A' + sl, SlotBossName(SlotChr(sl)));
        add(sel ? cWhite : cGray, sel, "%s Remove all summoned bosses (%s)", mk, list);
    } else if (item >= kItSummonRoster && item < kItSummonRosterEnd) {
        char nm[64]; RosterEntry(item - kItSummonRoster, nm, sizeof nm);
        if (const char* dl = DlcLockRoster(item - kItSummonRoster)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName(dl, nm));
        else add(sel ? cWhite : cGreen, sel, "%s %s", mk, nm);
    } else if (item >= kItSummonA && item < kItSummonEnd) {
        const int slot = item >= kItSummonB ? 1 : 0;
        const int row = item - (slot ? kItSummonB : kItSummonA);
        if (g_uiPages.page == uSummon && row >= 0 && (size_t)row < g_rows.size()) {
            if (const char* dl = DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName(dl, g_rows[(size_t)row].name));
            else add(sel ? cWhite : cGreen, sel, "%s %s", mk, g_rows[(size_t)row].name);
        } else add(sel ? cWhite : cGreen, sel, "%s   Summon as Boss %c (now: %s)", mk, 'A' + slot, SlotBossName(SlotChr(slot)));
    } else if (item == kItLeaveArena) add(sel ? cWhite : cGreen, sel, "%s %s", mk, n3cat::kLeaveArenaRow);
    else if (PracticeRowText(item, sel, mk, t, sizeof t, &c)) add(c, sel, "%s", t);
    else if (item == kItBossSumm) { const char* why = SummonWhy(); if (why) add(sel ? cWhite : cDim, sel, "%s Add Extra Boss   (%s)", mk, why); else add(sel ? cWhite : cGray, sel, "%s Add Extra Boss   >", mk); }
    else if (item == kItRootTools) { const int nb = SpawnedCount(); add(sel ? cWhite : nb ? cGreen : cGray, sel, "%s Active bosses (%d boss%s)   >", mk, nb, nb == 1 ? "" : "es"); }
    else if (item >= kItTrainHere && item < kItTrainHereEnd) {
        const int row = item - kItTrainHere;
        const Row& r = g_rows[(size_t)row];
        if (const char* dl = DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName(dl, g_rows[(size_t)row].name));
        else add(sel ? cWhite : r.warning[0] ? cOrange : TrainHereOk(row) ? cGreen : cGray, sel, "%s %s%s%s", mk, FavMark(row), r.name, r.warning[0] ? "  (known bug)" : "");  // human #94915: fightable = lit
    } else if (item >= kItTeleport && item < kItTeleport + kMaxRows) {
        const int row = item - kItTeleport;
        const Row& r = g_rows[(size_t)row];
        const char* why = ArenaWhy(row);
        if (const char* dl = DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName(dl, g_rows[(size_t)row].name));
        else if (why && !ArenaIsEmpty(row) && TrainHereOk(row)) add(sel ? cWhite : cGreen, sel, "%s %sTrain here (arena unavailable)", mk, FavMark(row));
        else if (why) add(sel ? cWhite : cDim, sel, "%s %sArena unavailable: %s", mk, FavMark(row), why);
        else add(sel ? cWhite : cGreen, sel, ArenaIsEmpty(row) ? "%s %sEmpty arena: %s" : "%s %sTrain in arena: %s", mk, FavMark(row), trp::ArenaName(r).c_str());
    } else if (item == kItArenaBoss) add(sel ? cWhite : cGray, sel, "%s Arena Mode: < %s >", mk, g_arenaEmpty ? "Empty Arena" : "With Boss");
    else if (item == kItNoBossList || item == kItNoBossListFix) add(sel ? cWhite : item == kItNoBossList ? cOrange : cGray, sel, "%s %s", mk, n3cat::kNoListRow[item - kItNoBossList]);
    else if (item == kItListFilter) add(sel ? cWhite : cGray, sel, "%s Filter: < %s >", mk, ListFilterLabel());
    else if (item == kItBack) add(sel ? cWhite : cGray, sel, "%s Back", mk);
}

// ---- footers ----
bool FooterPages(char* footer, size_t nf, int item) {
    if (item == kItLeaveArena) snprintf(footer, nf, "%s", n3cat::kLeaveArenaHelp);
    else if (const char* pf = PracticeFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : pf);
    else if (item == kItBossSumm) snprintf(footer, nf, "Add bosses beside you without loading an arena. They wait during Training; otherwise they fight normally. Change Behavior under Active bosses.");
    else if (item >= kItTrainHere && item < kItTrainHereEnd) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Training only: start with this boss here. Active bosses controls behavior and repeats. Right: favorite / Left: unfavorite.");
    } else if (item == kItRootTools) snprintf(footer, nf, "Every boss Training put here. Open a boss to change its behavior, health, Ki, or moves. Add or remove bosses here.");
    else if (IsMoveItem(item) && !g_msg[0]) {  // human #44361: the selected move's name + id here
        const auto& m = kN3Moves[item - kItMoveBase];
        char tag[32];
        N3MoveHitTag(&m, tag, sizeof tag);
        char seen[80];
        MstSeenText(m, seen, sizeof seen);
        snprintf(footer, nf, "0x%04X  %.60s%s%s.%s%s A: repeat | Left: block | Right: allow.", m.id, MoveName(m), tag[0] ? ", " : "", tag, seen, !N3MoveProj(&m) ? "" : seen[0] ? " Projectile." : " Projectile. " N3_PROJ_HELP);
    } else if (g_uiPages.page == uMoveCat) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Moves grouped by hit count and type. A toggles repeat; Left blocks a move; Right allows it. Hit labels describe available data, not guaranteed damage taken.");
    } else return false;
    return true;
}
void PgFooter(char* footer, size_t nf, const int* it, int n) {
    footer[0] = 0;
    const int item = n ? it[g_sel] : kItOpen;
    if (const char* dlc = DlcLockForItem(item)) snprintf(footer, nf, "%s", dlc);
    else if (const char* bvf = BvFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : bvf);  // user #14320
    else if (const char* sbf = SubOpenFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : sbf);  // TASK #137249
    else if (const char* psf = PstFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : psf);  // user #22389
    else if (const char* frf = fightopt::Help(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : frf);
    else if (const char* djf = DojoFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : djf);
    else if (const char* rhf = RhythmHelp(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : rhf);
    else if (const char* enf = EnemyFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : enf);
    else if (IsBossOpenItem(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Behavior, repeat delay, moves, and health for this boss. Shared stat controls are labeled separately.");
    else if (item == kItSumAnother) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Add a boss beside you. During Training it waits; otherwise it fights normally. Change Behavior under Active bosses.");
    else if (item == kItStanceTimer) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Switch all active bosses after 1-10 seconds. If any boss is waiting, all will fight; otherwise all will wait. A starts or cancels.");
    else if (item == kItMoveState) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : MstHelp());
    else if (item == kItMoveKey) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Press Shift+M offline to open the nearby boss's move list directly. Rebind on the Hotkeys page.");
    else if (item == kItBossStance) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Stand still waits between repeats; Fight normally lets the boss attack freely.");
    else if (item == kItBossAggro) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Boss locks onto you and walks within 5 m before repeating a move. Also saved as default for new bosses.");
    else if (item == kItBossLast) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Repeats the last 1, 2, or 3 attacks this boss just performed, with Delay Between Repeats after each cycle.");
    else if (item == kItRepFlow) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "For 2-3 repeated moves: Flow chains them like natural combos, while Pause returns to idle between each attack.");
    else if (item == kItBossGap) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Pause after this boss finishes a repeated move or chain (0.25 s steps). Saved per boss type.");
    else if (item == kItBossReset) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Teleports this boss back to its spawn point, facing you.");
    else if (item == kItBossRemove) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Removes this boss and its health bar while leaving other bosses in place.");
    else if (ComboOf(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "He plays the whole combo by himself, piece by piece, then waits for Repeat delay.");
    else if (item == kItMstPhase) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : PhaseRowHelp(MoveBoss()));
    else if (IsSeqItem(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Toggles repeating this linked move chain, waiting Delay Between Repeats after each cycle.");
    else if (UiFillFooterTraining(footer, nf, item) || FooterPages(footer, nf, item)) {}
    else if (g_msg[0]) snprintf(footer, nf, "%s", g_msg);
    else if (item == kItArenaBoss) snprintf(footer, nf, g_arenaEmpty ? "Empty Arena: enter without the boss so you can summon any boss or enemy freely."
                                                                     : "With Boss: the arena's boss waits inside and stands still. Picture Scroll arenas are always empty.");
    else if (item == kItNoBossList || item == kItNoBossListFix) snprintf(footer, nf, "%s", n3cat::kNoListHelp);
    else if (item == kItListFilter) snprintf(footer, nf, "Filter: %s. Cycle eras, Dojos, Scrolls, Multi, and Favorites. Right favorites a row, Left unfavorites it.", ListFilterLabel());
    else if (item == kItBack) snprintf(footer, nf, "Return to the previous menu.");
    else if (item == kItReturnHome) snprintf(footer, nf, "%s", n3cat::kReturnHelp);
    else if (item == kItAgain) snprintf(footer, nf, "Restart this round in place with no loading screen.");
    else if (item >= kItTeleport && item < kItTeleport + kMaxRows) {
        const int row = item - kItTeleport;
        if (const char* why = ArenaWhy(row)) snprintf(footer, nf, !ArenaIsEmpty(row) && TrainHereOk(row) ? "Arena route unavailable (%s). Select to practice here instead." : "%s.", why);
        else if (ArenaIsEmpty(row)) snprintf(footer, nf, "%s Use Return to where I was to leave. Right: favorite / Left: unfavorite.", trp::ScrollArenaRow(g_rows[(size_t)row])
                 ? "Empty Picture Scroll arena (no waves). Items, XP, and Amrita changes are kept." : "Enter this arena with no boss inside.");
        else snprintf(footer, nf, "Practice in this boss arena (works for unbeaten bosses too). Right: favorite / Left: unfavorite.");
        WarnFooter(footer, nf, row);
    }
}

// ---- page_kit callbacks ----
// The Return object asked for its page: it is the whole menu then, B closes it.
bool ShowReturn() {
    if (!TrPagesGateTake()) return false;
    g_uiPages.Reset(); g_uiPages.page = uReturn; g_sel = 0; g_confirm = -9; g_msg[0] = 0;
    Log("Training menu: opened from the Return object");
    return true;
}
// The key of the move list asked for a boss (boss_ai/boss_moves_key.h): his page is the whole menu then, the cursor on his moves.
bool ShowMoves() {
    const int slot = TrPagesMovesTake() - 1;
    if (slot < 0) return false;
    g_uiPages.Reset(); g_uiPages.page = uBoss; g_bossSlot = slot; g_confirm = -9; g_msg[0] = 0; g_sel = 0;
    SetMoveSlot(slot);
    g_uiMoveChr = MoveBoss();
    int* it;
    const int n = pk::detail::Items(it);
    for (int i = 0; i < n; ++i) if (it[i] == kItMoveState || IsMoveCatItem(it[i])) { g_sel = i; break; }
    Log("Training menu: opened on the moves of Boss %c (%s)", 'A' + slot, SlotBossName(g_uiMoveChr));
    return true;
}
// #122092: the menu opened on Training (not a resume) with a live Training boss lands inside Active bosses (Back = the Training page).
void PgOpened(int tab, bool resume) {
    CatalogEnsure();
    if (!resume) { g_bossSlot = -1; g_uiMoveChr = 0; }
    if (tab == 0 && (ShowReturn() || ShowMoves())) return;
    if (const int root = g_uiPages.depth ? g_uiPages.pages[0] : g_uiPages.page; root == uReturn || root == uBoss) {  // the menu opened by hand later: the tab's first page
        g_uiPages.Reset(); g_uiPages.page = uPracticeHub; g_sel = 0;
    }
    if (tab == 0 && g_showBosses && SpawnedCount() > 0) {  // the boss of the last practice pick is there: its moves are one step away, resume or not
        g_showBosses = false; resume = false;
        g_uiPages.Reset(); g_uiPages.page = uPracticeHub; g_sel = 0;
    }
    if (tab == 0 && !resume && g_uiPages.page == uPracticeHub && PracticeToolsAvailable() && SpawnedCount() > 0) {
        g_uiPages.Enter(uTools, 0); g_sel = 0;
        Log("Training menu: opened on Active bosses (%d boss%s live, #122092)", SpawnedCount(), SpawnedCount() == 1 ? "" : "es");
    }
}
void PgTick() {
    static ULONGLONG next = 0;
    PickWaitTick(GetTickCount64());
    RhythmTick(GetTickCount64());
    if (pk::MenuOpen() && pk::CurrentTab() == 0 && !ShowReturn()) ShowMoves();  // the tab was open already when the Return object asked
    const ULONGLONG t = GetTickCount64();
    if (t < next) return;
    next = t + 1000;
    EnemyNotes();
    static int won = 0;  // user #6779: once the boss is dead, point at the way back
    const int w = TrPagesWon();
    if (w && !won) ToastF(cGreen, 8000, "Boss defeated. The Return gate (or Active bosses > Return to where I was) takes you back.");
    won = w;
    // pc2 #23907: once a boss's runtime list is merged, log what its Boss moves page shows (the same counts as the page rows / title)
    static uint32_t logged[64]; static int nlog;
    if (!pk::MenuOpen()) return;
    const uint32_t chr = MoveBoss();  // syncs (AutoMovesSync)
    if (!chr || !N3CatIsAuto(chr)) return;
    for (int i = 0; i < nlog; ++i) if (logged[i] == chr) return;
    if (nlog < 64) logged[nlog++] = chr;
    char b[700]; size_t o = 0; int tot = 0;
    for (int c : kMcOrder) { const int k = MoveCatCount(chr, c); tot += k; if (k && o + 48 < sizeof b) o += (size_t)snprintf(b + o, sizeof b - o, "%s%s %d", o ? ", " : "", N3MoveCatName(c), k); }
    Log("Training menu: AUTOMOVES chr %u Boss moves page (game data): %d moves in groups: %s; Sequences %d", chr, tot, o ? b : "none", SeqCount(chr));
}
// #79226: RESUME brings back the page, the row, the boss and the list filter
void PgSaveMemo(int, int* m, int n) { if (n >= 4) { m[0] = g_bossSlot; m[1] = g_trainStop; m[2] = g_moveCat; m[3] = g_bvSlot; } }
void PgLoadMemo(int, const int* m, int n) {
    if (n < 4) return;
    g_bossSlot = m[0]; g_trainStop = m[1]; g_moveCat = m[2]; g_bvSlot = m[3];
    if (g_bossSlot >= 0) SetMoveSlot(g_bossSlot);
}
