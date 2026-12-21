// tr_pages.h - the pages of Training's two tabs: which rows each page lists, the row texts, footers, titles, section headers, Accept,
// Left / Right, the list filter, favorites, 'Reset to defaults', and the page_kit callbacks (menu/training_pages.cpp). Same pages,
// row ids, order and texts as Boss Rematch's hosted Training / Player tabs before batch F (rematch.cpp ItemsBase / UiAct / UiChange /
// UiFill / PageTitle / ItemGroup, menu/page_defaults_menu.h). Pure list rules: tr_pages_calc.h.
#pragma once
#include "tr_rows_moved.h"

// ---- Training's list filter and favorites (#79069) ----
int g_trainStop = 0;  // the Training lists' filter stop (All / Multi / era / Dojos / Scrolls / Favorites); stays until the game restarts
n3cat::ListCycle g_listCycle;
SRWLOCK g_favLock = SRWLOCK_INIT;
std::set<std::string> g_favs;
bool g_favLoaded = false;
std::wstring FavPath() { return OwnDir() + L"Nioh3Training_favorites.txt"; }
bool FavWriteFile(const std::wstring& path, const std::string& text) {  // the complete file or the old one: temp file, atomic replace
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = text.empty() || (WriteFile(h, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size());
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
// Boss Rematch's favorites file held the Training list ('T' lines) while it drew this tab: copied once into Training's own file when
// Training has none yet. Read only (Boss Rematch's file is never written); a plain file at the two install layouts' paths (the sibling
// Mods\BossRematch folder, or the layout-1 game root), never a module lookup (rules 3 / 13): no file = no copy.
std::string FavRematchText() {
    std::vector<std::wstring> dirs;
    const std::wstring own = OwnDir();
    dirs.push_back(own + L"..\\BossRematch\\");
    dirs.push_back(own);
    std::string text;
    for (const auto& dir : dirs) if (ReadFileText(dir + L"Nioh3BossRematch_favorites.txt", text)) return text;
    return std::string();
}
void FavEnsureLoaded() {
    AcquireSRWLockExclusive(&g_favLock);
    if (!g_favLoaded) {
        g_favLoaded = true;
        std::string text;
        const std::wstring path = FavPath();
        const bool have = ReadFileText(path, text);
        if (have) trp::FavParse(text, g_favs);
        else {
            const std::string copy = trp::FavMigrate(false, FavRematchText());
            if (!copy.empty()) {
                trp::FavParse(copy, g_favs);
                Log("pages: %d Training favorites copied from Boss Rematch's favorites file (%s)", (int)g_favs.size(), FavWriteFile(path, copy) ? "saved" : "SAVE FAILED");
            }
        }
        Log("pages: favorites loaded (%d)", (int)g_favs.size());
    }
    ReleaseSRWLockExclusive(&g_favLock);
}
bool FavHas(const char* id) {
    FavEnsureLoaded();
    AcquireSRWLockShared(&g_favLock);
    const bool has = g_favs.count(trp::FavKey(trp::kFavTrain, id)) != 0;
    ReleaseSRWLockShared(&g_favLock);
    return has;
}
bool FavSet(const char* id, bool on) {
    FavEnsureLoaded();
    AcquireSRWLockExclusive(&g_favLock);
    if (on) g_favs.insert(trp::FavKey(trp::kFavTrain, id)); else g_favs.erase(trp::FavKey(trp::kFavTrain, id));
    const std::string text = trp::FavText(g_favs);
    ReleaseSRWLockExclusive(&g_favLock);
    const bool saved = FavWriteFile(FavPath(), text);
    Log("Training menu: favorite %s %s (%s)", id, on ? "on" : "off", saved ? "saved" : "SAVE FAILED");
    return saved;
}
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
    const int row = FavRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = g_rows[(size_t)row];
    if (!trp::FavIdOk(r.id)) { snprintf(g_msg, sizeof g_msg, "This row has no id, so it cannot be a favorite."); return true; }
    const bool on = dir > 0;
    g_confirm = -9;
    if (FavHas(r.id) == on) { g_msg[0] = 0; return true; }
    if (!FavSet(r.id, on)) snprintf(g_msg, sizeof g_msg, "Favorite changed for now, but the file could not be saved.");
    else snprintf(g_msg, sizeof g_msg, on ? "%s is a favorite." : "%s removed from favorites.", r.name);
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
bool TrainHereOk(int row) { return row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].missionId && TrainingExport("Nioh3Training_TrainHere"); }
// user #14333: already in an arena / a Training session (or a stuck no-boss arena): 'Train here' and 'Train in a boss arena' are hidden
bool InTrainingArena() {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_SessionActive");
    return LeaveArenaOffered() || (f && (f() & 1)) || CtxOn("match.in");
}
// 'Training - Choose an arena' row availability: the Trips tool takes the trip (needs nothing else).
const char* ArenaWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "boss row unavailable";
    const N3TripsApi* t = Trips();
    if (!t) return "needs the Trips tool";
    if (!(t->caps & N3TRIPS_CAP_NATIVE)) return "not on this game version";
    return nullptr;
}

// ---- page rows ----
struct ItemAdd {
    int* out;
    int cap;
    int n;
    void operator()(int item) { if (n < cap) out[n++] = item; }
};
#include "tr_fight_rules.h"  // G-br (audit #11): the 'Death and loot' page (Training's [Summon] kill rules, moved from Boss Rematch)
#include "tr_page_defaults.h"  // kItPageDefaults, PageHasDefaults, ResetPageDefaults (tests/tr_page_defaults_test.cpp runs it offline)
int ItemsBase(int* out, int cap) {
    ItemAdd add{out, cap, 0};
    const int p = g_uiPages.page;
    if (p == uPracticeHub) {  // user #13223 / #13293: Train here / arena / Active bosses / hub rows / Summon a boss here / Boss Matches
        if (LeaveArenaOffered()) add(kItLeaveArena);
        const bool inArena = InTrainingArena();  // user #14333 / #14336 item 8: no 'Train here' / 'Train in a boss arena' while already in one
        if (!inArena && TrainingExport("Nioh3Training_TrainHere")) add(kItTrainHereOpen);
        if (!inArena) add(kItArenas);
        if (PracticeToolsAvailable()) add(kItRootTools);  // Active bosses
        PstAddHubRows(add);  // Freeze / Step / Reset fight
        if (FrAvailable()) add(kItFightRules);  // G-br: Death and loot rules
        if (TrainingExport("Nioh3Training_SummonSlot")) add(kItBossSumm);
        add(kItBack);
        return add.n;
    }
    if (p == uPlayer) {  // Player settings
        if (TrainingExport("Nioh3Training_SetPlayerCantDie")) add(kItCantDie);
        if (TrainingExport("Nioh3Training_AiMasterSet")) add(kItAiMaster);  // AI overhaul
        if (TrainingExport("Nioh3Training_BifSet")) add(kItBif);  // human 2026-12-15
        if (TrainingExport("Nioh3Training_KptSet")) add(kItKp);  // human 2026-12-15 Ki Pulse timing
        if (TrainingExport("Nioh3Training_SopStep")) add(kItSop);  // human 2026-12-17 Stone of Penance +value
        if (n3cat::CarnageRowsShown(OwnsDlcBit(9))) {  // 2026-12-19: DLC2 content: rows only with DLC2 confirmed owned
            add(kItCwFloor);  // human 2026-12-18 Carnage floor / Commander start
            if (g_cwFloor > 20) add(kItCwLayout);
            add(kItCwGo);
        }
        if (PstAvailable() && PstGet(PS_BOSS_NUMBERS) >= 0) add(kItPstBossNumbers);  // human 2026-12-18
        SubAddOpenRow(add, kSubPlayerStats);  // user #22389
        add(kItBack);
        return add.n;
    }
    if (SubAddPage(add)) { add(kItBack); return add.n; }  // TASK #137249
    if (p == uFightRules) { FrAddPage(add); add(kItBack); return add.n; }  // G-br
    if (p == uBossVitals) { BvAddPage(add); SubAddOpenRow(add, kSubBossKi); add(kItBack); return add.n; }  // user #14320
    if (p == uTrainHere) {  // user #13223: every boss with a mission id; human #95418: one A-Z run, favorites first
        EnsureListCycle();
        add(kItListFilter);  // #79069
        for (int item : trp::ListItems(g_rows, g_listCycle, g_trainStop, kItTrainHere, trp::TrainHereRow, RowFav)) add(item);
        add(kItBack);
        return add.n;
    }
    if (p == uTraining) {  // user #13197: arena rows only (details in the footer)
        EnsureListCycle();
        if (!g_rows.empty()) {
            add(kItListFilter);  // #79069
            for (int item : trp::ListItems(g_rows, g_listCycle, g_trainStop, kItTeleport, trp::TrainingArenaRow, RowFav)) add(item);
        }
        add(kItBack);
        return add.n;
    }
    if (p == uTools) {  // Active bosses (#14301): one row per spawned boss (#14309), add, timed CPU / idle switch (#14313)
        for (int s = 0; s < SlotCountUi(); ++s) if (SlotChr(s)) add(kItBossOpenBase + s);
        if (TrainingExport("Nioh3Training_SummonSlot") && FreeSlot() >= 0) add(kItSumAnother);
        if (TrainingExport("Nioh3Training_StanceTimer") && SpawnedCount()) add(kItStanceTimer);
        if (TrainingExport("Nioh3Training_DespawnAll") && SpawnedCount()) add(kItDespawnAll);  // #14336 item 6
        if (TrainingExport("Nioh3Training_ReturnHome")) add(kItReturnHome);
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
            for (int c : kMcOrder) if (MoveCatCount(chr, c)) add(kItMoveCatBase - c);  // user #22349
            if (SeqCount(chr)) add(kItMoveCatBase - kMcSeq);  // user #14317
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
            for (int i = 0; i < N3_MOVE_COUNT; ++i) if (kN3Moves[i].chr == chr && SeqHead(chr, kN3Moves[i].id)) add(kItSeqBase + i);
            add(kItBack);
            return add.n;
        }
        for (int pass = 0; pass < 2; ++pass)  // live-logged Ki-break ids first on the Ki break page, then catalogue order
            for (int i = 0; i < N3_MOVE_COUNT; ++i) {
                const N3Move& m = kN3Moves[i];
                if (m.chr != chr || N3MoveCat(&m) != g_moveCat || N3MoveProtected(m.id)) continue;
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
    if (PageHasDefaults(g_uiPages.page) && cap >= 2 && n > 0 && out[n - 1] == kItBack) {
        if (n < cap) { out[n - 1] = kItPageDefaults; out[n++] = kItBack; }
        else out[n - 2] = kItPageDefaults;
    }
    return n;
}


// ---- the list filter row (A / Left / Right) ----
void CycleListFilter(int dir) {
    static int before[pk::kMaxRows + 4];
    const int n0 = PgItems(before, pk::kMaxRows + 4);
    int anchor = kItListFilter;
    if (g_sel >= 0 && g_sel < n0) anchor = before[g_sel];
    EnsureListCycle();
    const int nstop = g_listCycle.Stops();
    if (nstop < 1) return;
    g_trainStop += dir < 0 ? -1 : 1;
    if (g_trainStop >= nstop) g_trainStop = 0;
    if (g_trainStop < 0) g_trainStop = nstop - 1;
    const int n1 = PgItems(before, pk::kMaxRows + 4);
    g_sel = n3cat::KeepVisibleSel(before, n1, g_sel, anchor);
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
    g_uiPages.Enter(item == kItBossSumm ? uSummon : item == kItArenas ? uTraining : item == kItTrainHereOpen ? uTrainHere : uTools, g_sel);
    g_sel = 0; g_confirm = -9; g_msg[0] = 0;
    // ally #89: Boss A is the Training session boss (arena boss): a new summon goes to the free slot B instead of replacing it
    if (item == kItBossSumm && SlotChr(0) && !SlotChr(1)) g_sumSlot = 1;
    return false;
}
// 'Training - Choose a boss': start a Training session with that boss right here (no Picture Scroll rows: trp::TrainHereRow).
bool UiActTrainHere(int item) {
    const int row = item - kItTrainHere;
    if (row < 0 || (size_t)row >= g_rows.size()) return false;
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); return false; }
    if (!g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == n3cat::kE) { snprintf(g_msg, sizeof g_msg, "A Picture Scroll has no Training arena."); return false; }
    using Fn = int (*)(uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_TrainHere");
    const int rc = f ? f(g_rows[(size_t)row].missionId) : 0;
    Log("Training menu: 'Training here' %s -> %d", g_rows[(size_t)row].id, rc);
    if (!rc) { snprintf(g_msg, sizeof g_msg, "Busy (a summon or load is running): try again in a moment."); return false; }
    ToastF(cGreen, 5000, "Training: %s, right here (boss stands still, retry in place)...", g_rows[(size_t)row].name);
    return true;
}
// 'Training - Choose an arena': the boss's arena by the Trips tool, as a Training session (SetPracticeNext(1)). No arena route: Train here.
bool ActArena(int item) {
    static bool confirmedTrain = false;
    const int row = item - kItTeleport;
    if (row < 0 || (size_t)row >= g_rows.size()) return false;
    const Row& r = g_rows[(size_t)row];
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); g_confirm = -9; return false; }
    const char* unavailable = ArenaWhy(row);
    if (unavailable && TrainHereOk(row)) {  // arena route unavailable: Train here instead (confirm first)
        if (g_confirm != item || !confirmedTrain) {
            g_confirm = item; confirmedTrain = true;
            snprintf(g_msg, sizeof g_msg, "Arena route unavailable. Train against %s here? A confirm / B back.", r.name);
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
        snprintf(g_msg, sizeof g_msg, "Train in %s's arena? A confirm / B back. Solo only.", r.name);
        if (r.warning[0]) { const size_t used = strlen(g_msg); snprintf(g_msg + used, sizeof g_msg - used, " WARNING: %s", r.warning); }  // human #94922
        return false;
    }
    g_confirm = -9;
    SetPracticeNext(1);
    N3TripLabel label{};
    label.size = sizeof label; label.version = N3TRIPLABEL_VERSION; label.mode = N3TRIP_TRAINING;
    label.bossMission = r.missionId; label.arenaMission = r.missionId;
    snprintf(label.boss, sizeof label.boss, "%s", r.name);
    snprintf(label.arena, sizeof label.arena, "%s", r.name);
    if (t->label) t->label(&label);
    N3TripReq req{};
    req.size = sizeof req; req.mode = N3TRIP_TRAINING; req.boss_mission = r.missionId; req.start_point = r.fightStart;
    snprintf(req.owner, sizeof req.owner, "Training");
    const int rc = t->fight_now(&req);
    Log("Training menu: train in arena %s (mission 0x%X, start %u) -> %d", r.id, r.missionId, r.fightStart, rc);
    if (!rc) {
        SetPracticeNext(0);
        char last[160] = "";
        if (t->last_refusal) t->last_refusal(last, (int)sizeof last);
        snprintf(g_msg, sizeof g_msg, "Not now: %s.", last[0] ? last : "the trip was refused");
        return false;
    }
    ToastF(cWhite, 6000, "Training: into the arena with %s...", r.name);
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
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId) { snprintf(g_msg, sizeof g_msg, "No boss mission id for this row: cannot summon it."); return false; }
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); return false; }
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
    if (rc == 0) { snprintf(g_msg, sizeof g_msg, "Nothing to return from: no Fight now arena swap since the game started (or you are already back)."); return false; }
    ToastF(cWhite, 5000, rc == 1 ? "Training: back to where you were..." : "Training: arena session ended (no stored spot to return to).");
    return true;
}
bool PgAct(int item) {
    if (item == kItClose) return true;
    if (item == kItPageDefaults) { g_confirm = -9; ResetPageDefaults(); return false; }
    if (IsMoveItem(item)) { MoveToggle(item, 0); return false; }
    if (IsSeqItem(item)) { SeqToggle(item, 0); return false; }  // user #14317
    if (IsBossOpenItem(item)) return UiActBossOpen(item);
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
    if (item == kItAiMaster) { AiMasterToggle(0); return false; }  // AI overhaul
    if (item == kItKp) { KptToggle(0); return false; }  // human 2026-12-15
    if (item == kItSop) { SopChange(0); return false; }  // human 2026-12-17
    if (item == kItCwFloor) { CwFloorStep(0); return false; }  // human 2026-12-18 (A = +10)
    if (item == kItCwLayout) { CwLayoutStep(1); return false; }
    if (item == kItCwGo) { CwGo(); return false; }  // the only row that starts anything
    if (BvAct(item)) return false;  // user #14320
    if (SubOpenChange(item, 0)) return false;  // TASK #137249: opens the page
    if (PstChange(item, 0)) return false;  // user #22389
    if (item == kItFightRules) { g_uiPages.Enter(uFightRules, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return false; }  // G-br
    if (FrChange(item, 0)) return false;  // G-br
    if (item == kItRootTools || item == kItTrainHereOpen || item == kItArenas || item == kItBossSumm) return UiActRootOpen(item);
    if (item >= kItTrainHere && item < kItTrainHereEnd) return UiActTrainHere(item);  // user #13223
    if (item == kItDespawnAll) return UiActDespawnAll();
    if (item >= kItSummonA && item < kItSummonB) return SummonAnother(item - kItSummonA);  // user #14336 item 7: next free letter
    if (item >= kItSummonRoster && item < kItSummonRosterEnd) return SummonRoster(item - kItSummonRoster);  // user #22984
    if (item >= kItSummonA && item < kItSummonEnd) return UiActSummonSlot(item);
    if (IsMoveCatItem(item)) return UiActMoveCatOpen(item);  // user #14291
    if (item == kItLeaveArena) return UiActLeaveArena();
    if (item == kItReturnHome) return UiActReturnHome();
    if (item == kItBack) return UiBack();
    if (item == kItListFilter) { CycleListFilter(0); return false; }
    if (item >= kItTeleport && item < kItTeleport + kMaxRows) return ActArena(item);
    return false;
}

// ---- Left / Right ----
void PgChange(int item, int dir) {
    static n3cat::FavHoldGuard favHold;  // #89941: a held Left must not walk down the Favorites list removing each row
    const uint64_t now = GetTickCount64();
    if (dir && favHold.Swallow(now, item)) return;
    if (item == kItListFilter) { CycleListFilter(dir); return; }
    if (item == kItPageDefaults) return;  // action: A only
    if (FavChange(item, dir)) {
        static int items[pk::kMaxRows + 4];
        const int count = PgItems(items, pk::kMaxRows + 4);
        g_sel = n3cat::KeepVisibleSel(items, count, g_sel, item);  // follow the same row after promotion / demotion
        if (g_sel < 0 || g_sel >= count || items[g_sel] != item)  // the row left this list: guard the row the cursor landed on
            favHold.Lock(now, count > 0 ? items[g_sel < 0 ? 0 : (g_sel >= count ? count - 1 : g_sel)] : 0);
        return;
    }
    if (IsMoveItem(item)) { MoveToggle(item, dir); return; }
    if (IsSeqItem(item)) { SeqToggle(item, dir); return; }  // user #14317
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
    if (item == kItAiMaster) { AiMasterToggle(dir); return; }  // AI overhaul
    if (item == kItKp) { KptToggle(dir); return; }  // human 2026-12-15
    if (item == kItSop) { SopChange(dir); return; }  // human 2026-12-17
    if (item == kItCwFloor) { CwFloorStep(dir); return; }  // human 2026-12-18
    if (item == kItCwLayout) { CwLayoutStep(dir); return; }
    if (item == kItCwGo) { CwTargetStep(dir); return; }
    if (BvChange(item, dir)) return;  // user #14320
    if (SubOpenChange(item, dir)) return;  // TASK #137249
    if (PstChange(item, dir)) return;  // user #22389
    if (FrChange(item, dir)) return;  // G-br
    if (item == kItSumPassive) { SumPassiveStep(dir); return; }
}

// ---- titles, section headers ----
const char* PageTitle(const char* movesTitle) {  // user #13279/#13293/#13296: plain page titles
    const int p = g_uiPages.page;
    if (const char* st = SubPageTitle(p)) return st;  // TASK #137249
    if (p == uFightRules) return "Training - Death and loot";  // G-br
    return p == uTraining ? "Training - Choose an arena" : p == uPracticeHub ? "Training" : p == uTrainHere ? "Training - Choose a boss"
         : p == uSummon ? "Training - Add a boss" : p == uTools ? "Training - Active bosses" : p == uBoss ? movesTitle
         : p == uPlayer ? "Player settings" : p == uBossVitals ? BvTitle() : p == uMoveCat ? movesTitle : "Training";
}
void PgTitle(char* buf, size_t n) {
    static char movesTitle[128];
    snprintf(movesTitle, sizeof movesTitle, "Boss moves (start Training or a Boss Match)");
    if (g_uiPages.page == uMoveCat || g_uiPages.page == uBoss) {
        const uint32_t chr = MoveBoss();
        char who[16] = "Boss moves";
        if (g_bossSlot >= 0) snprintf(who, sizeof who, "Boss %c", 'A' + g_bossSlot);
        if (chr) snprintf(movesTitle, sizeof movesTitle, "%s - %.40s%s", who, SlotBossName(chr), g_uiPages.page == uBoss ? "" : " (no moves recorded yet)");
        else if (g_bossSlot >= 0) snprintf(movesTitle, sizeof movesTitle, "%s - gone", who);
        for (int i = 0; g_uiPages.page != uBoss && i < N3_MOVE_COUNT; ++i)
            if (kN3Moves[i].chr == chr) {  // user #14291: 'Boss A - Minamoto no Yoritomo - Attacks (24)'
                snprintf(movesTitle, sizeof movesTitle, "%s - %.40s - %s (%d)", who, kN3Moves[i].boss, CatName(g_moveCat), g_moveCat == kMcSeq ? SeqCount(chr) : MoveCatCount(chr, g_moveCat));
                break;
            }
    }
    trp::TitleLine(buf, n, PageTitle(movesTitle), TR_PAGES_VERSION, "ready");
}
const char* PgGroup(int item) {  // section header above an item (nullptr = none)
    if (item == kItPageDefaults) return "Page defaults";
    const int p = g_uiPages.page;
    if (item == kItBack || item == kItClose) return nullptr;
    if (p == uBossVitals) return IsSubOpenItem(item) ? "Boss settings (see each setting for mode)" : BvGroup(item);  // user #14320 / #22389
    if (p == uPlayer) return item == kItCantDie ? "Health" : item == kItAiMaster ? "Enemies" : item == kItBif || item == kItKp || item == kItSop || item == kItCwFloor || item == kItCwLayout || item == kItCwGo ? "Player Training Tools" : IsSubOpenItem(item) ? "Settings pages (A: open)" : nullptr;
    if (IsSubPage(p)) return SubPageGroup(p, item);
    if (p == uTools) return IsBossOpenItem(item) ? "Active bosses (Training / Boss Matches)" : item == kItSumAnother ? "Add a boss" : item == kItStanceTimer || item == kItDespawnAll ? "All bosses" : item == kItReturnHome ? "Leave" : nullptr;
    if (p == uBoss) return item == kItBossStance || item == kItBossAggro || item == kItBossLast || item == kItRepFlow || item == kItBossGap || item == kItBossReset ? "This boss" : IsBvOpenItem(item) ? "Health and Ki"
                         : IsMoveCatItem(item) ? "Moves by type and hit count" : item == kItBossRemove ? "Remove" : nullptr;
    if (p == uSummon) return item >= kItSummonA && item < kItSummonRosterEnd ? "Add a boss (Training / Boss Matches)" : nullptr;
    if (p == uMoveCat) return IsSeqItem(item) ? "Move chains (A: repeat on/off)" : IsMoveItem(item) ? "A: repeat | Left: block move | Right: allow move" : nullptr;
    return nullptr;
}

// ---- row texts ----
void PgRow(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    const int item = it[i];
    char t[sizeof(N3PageRow::text)]; uint32_t c = cGray;
    if (BvRowText(item, sel, mk, t, sizeof t, &c) || SubOpenRowText(item, sel, mk, t, sizeof t, &c) || PstRowText(item, sel, mk, t, sizeof t, &c)) { add(c, sel, "%s", t); return; }
    if (FrRowText(item, sel, mk, t, sizeof t, &c)) { add(c, sel, "%s", t); return; }  // G-br
    if (item == kItPageDefaults) { add(sel ? cWhite : cGray, sel, "%s Reset to defaults   A: reset this page", mk); return; }
    if (UiFillRowBoss(add, it, i, sel, mk)) return;
    if (UiFillRowNavTools(add, it, i, sel, mk)) return;
    if (item == kItReturnHome) {
        const int f = ReturnInfo();
        const bool can = f > 0 && (f & (1 | 8)) != 0;
        const char* tail = f < 0 ? "" : (f & 16) ? "   returning..." : !(f & 1) && !(f & 8) ? "   (nothing to return from)" : (f & 2) ? "   <- boss defeated: A takes you back"
                         : (f & 8) ? "   (cancels the arena switch)" : (f & 4) ? "   <- no boss here: A takes you back" : "";
        add(sel ? cWhite : (f > 0 && (f & (2 | 4)) && (f & 1)) ? cGreen : can ? cGray : cDim, sel, "%s Return to where I was%s", mk, tail);
    } else if (item == kItDespawnAll) {  // #14336 item 6: the bosses actually spawned
        char list[80] = ""; size_t o = 0;
        for (int sl = 0; sl < SlotCountUi() && o < sizeof list; ++sl) if (SlotChr(sl)) o += (size_t)snprintf(list + o, sizeof list - o, "%s%c: %.24s", o ? ", " : "", 'A' + sl, SlotBossName(SlotChr(sl)));
        add(sel ? cWhite : cGray, sel, "%s Remove all summoned bosses (%s)", mk, list);
    } else if (item >= kItSummonRoster && item < kItSummonRosterEnd) {
        char nm[64]; RosterEntry(item - kItSummonRoster, nm, sizeof nm);
        if (DlcLockRoster(item - kItSummonRoster)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName());
        else add(sel ? cWhite : cGreen, sel, "%s %s", mk, nm);
    } else if (item >= kItSummonA && item < kItSummonEnd) {
        const int slot = item >= kItSummonB ? 1 : 0;
        const int row = item - (slot ? kItSummonB : kItSummonA);
        if (g_uiPages.page == uSummon && row >= 0 && (size_t)row < g_rows.size()) {
            if (DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName());
            else add(sel ? cWhite : cGreen, sel, "%s %s", mk, g_rows[(size_t)row].name);
        } else add(sel ? cWhite : cGreen, sel, "%s   Summon as Boss %c (now: %s)", mk, 'A' + slot, SlotBossName(SlotChr(slot)));
    } else if (item == kItLeaveArena) add(sel ? cWhite : cGreen, sel, "%s End stuck arena session", mk);
    else if (item == kItTrainHereOpen) add(sel ? cWhite : cGray, sel, "%s Train here   A: open", mk);
    else if (item == kItArenas) add(sel ? cWhite : cGray, sel, "%s Train in a boss arena   A: open", mk);
    else if (item == kItBossSumm) add(sel ? cWhite : cGray, sel, "%s Summon a boss here   A: open", mk);
    else if (item == kItRootTools) { const int nb = SpawnedCount(); add(sel ? cWhite : nb ? cGreen : cGray, sel, "%s Active bosses (%d boss%s)   A: open", mk, nb, nb == 1 ? "" : "es"); }
    else if (item >= kItTrainHere && item < kItTrainHereEnd) {
        const int row = item - kItTrainHere;
        const Row& r = g_rows[(size_t)row];
        if (DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName());
        else add(sel ? cWhite : r.warning[0] ? cOrange : TrainHereOk(row) ? cGreen : cGray, sel, "%s %s%s%s", mk, FavMark(row), r.name, r.warning[0] ? "  (known bug)" : "");  // human #94915: fightable = lit
    } else if (item >= kItTeleport && item < kItTeleport + kMaxRows) {
        const int row = item - kItTeleport;
        const Row& r = g_rows[(size_t)row];
        const char* why = ArenaWhy(row);
        if (DlcLockForRow(row)) add(sel ? cWhite : cDim, sel, "%s X %s", mk, n3cat::DlcLockRowName());
        else if (why && TrainHereOk(row)) add(sel ? cWhite : cGreen, sel, "%s %sTrain here (arena unavailable)", mk, FavMark(row));
        else if (why) add(sel ? cWhite : cDim, sel, "%s %sArena unavailable: %s", mk, FavMark(row), why);
        else add(sel ? cWhite : cGreen, sel, "%s %sTrain in arena: %s", mk, FavMark(row), r.name);
    } else if (item == kItListFilter) add(sel ? cWhite : cGray, sel, "%s List: %s   A / Left / Right", mk, ListFilterLabel());
    else if (item == kItBack) add(sel ? cWhite : cGray, sel, "%s Back   B / Esc / Backspace", mk);
    else if (item == kItClose) add(sel ? cWhite : cGray, sel, "%s Close menu", mk);
}

// ---- footers ----
bool FooterPages(char* footer, size_t nf, int item) {
    if (item == kItLeaveArena) snprintf(footer, nf, "Recovery for an empty, stuck arena: end boss mode so map and shrine travel work again.");
    else if (item == kItTrainHereOpen) snprintf(footer, nf, "Training only: choose a boss to spawn here, standing still. No arena load. If you die, the round restarts here.");
    else if (item == kItArenas) snprintf(footer, nf, "Training only: move to a boss arena with its boss standing still. If you die, retry in the arena.");
    else if (item == kItBossSumm) snprintf(footer, nf, "Add bosses beside you without loading an arena. They wait during Training; otherwise they fight normally. Change Behavior under Active bosses.");
    else if (item >= kItTrainHere && item < kItTrainHereEnd) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Training only: start with this boss here. Active bosses controls behavior and repeats. Right: favorite / Left: unfavorite.");
    } else if (item == kItRootTools) snprintf(footer, nf, "Active bosses in Training and spawned Boss Matches. Open a boss to change its behavior, health, Ki, or moves. Add or remove bosses here.");
    else if (IsMoveItem(item) && !g_msg[0]) {  // human #44361: the selected move's name + id here
        const auto& m = kN3Moves[item - kItMoveBase];
        char tag[32];
        N3MoveHitTag(&m, tag, sizeof tag);
        snprintf(footer, nf, "0x%04X  %.60s%s%s.%s A: repeat | Left: block | Right: allow.", m.id, MoveName(m), tag[0] ? ", " : "", tag, N3MoveProj(&m) ? " Projectile. " N3_PROJ_HELP : "");
    } else if (g_uiPages.page == uMoveCat) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Moves grouped by hit count and type. A toggles repeat; Left blocks a move; Right allows it. Hit labels describe available data, not guaranteed damage taken.");
    } else return false;
    return true;
}
void PgFooter(char* footer, size_t nf, const int* it, int n) {
    footer[0] = 0;
    const int item = g_sel < 0 ? kItClose : n ? it[g_sel] : kItOpen;
    if (const char* dlc = DlcLockForItem(item)) snprintf(footer, nf, "%s", dlc);
    else if (item == kItPageDefaults) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Restore this page to shipped defaults. Other pages stay unchanged; startup settings apply after restart.");
    else if (const char* bvf = BvFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : bvf);  // user #14320
    else if (const char* sbf = SubOpenFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : sbf);  // TASK #137249
    else if (const char* psf = PstFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : psf);  // user #22389
    else if (const char* frf = FrFooter(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : frf);  // G-br
    else if (IsBossOpenItem(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Training and spawned Boss Matches: behavior, repeat delay, moves, and health for this boss. Shared stat controls are labeled separately.");
    else if (item == kItSumAnother) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Add a boss beside you. During Training it waits; otherwise it fights normally. Change Behavior under Active bosses.");
    else if (item == kItStanceTimer) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Training and spawned Boss Matches: switch all active bosses after 1-10 seconds. If any boss is waiting, all will fight; otherwise all will wait. A starts or cancels.");
    else if (item == kItBossStance) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "This boss only: Stand still waits between repeats. Fight normally uses its own attacks. A toggles; Left fights; Right waits.");
    else if (item == kItBossAggro) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON: this boss targets you and approaches within 5 m before repeating a move. Also saves the default for newly added bosses.");
    else if (item == kItBossLast) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Let the boss do the attack you want, pause, then pick Last move (or Last 2 / Last 3): the boss keeps repeating it, with Repeat delay after each round.");
    else if (item == kItRepFlow) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Last 2 / 3 moves: Flow chains them like the boss's own combos (Stand still too, once the boss has chained that move itself); Pause plays each one out to idle.");
    else if (item == kItBossGap) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Delay after this boss repeats a move or chain. Left / Right changes it by 0.25 s. Saved for this boss type.");
    else if (item == kItBossReset) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "A: puts this boss back where it first appeared, facing you.");
    else if (item == kItBossRemove) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "A: removes this boss (and its health bar). The other bosses stay.");
    else if (IsSeqItem(item)) snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "A toggles repetition of this move chain. The game plays its linked moves, then waits for Repeat delay. Left stops; Right repeats.");
    else if (UiFillFooterTraining(footer, nf, item) || FooterPages(footer, nf, item)) {}
    else if (g_msg[0]) snprintf(footer, nf, "%s", g_msg);
    else if (item == kItListFilter) snprintf(footer, nf, "List: %s. A / Left / Right cycles All, Multi, each era, Dojos, Scrolls, and Favorites. Right on a row marks a favorite, Left unmarks it.", ListFilterLabel());
    else if (item == kItBack) snprintf(footer, nf, "Return one level. B cancels a confirmation first; B at the root closes.");
    else if (item == kItReturnHome) snprintf(footer, nf, "Ends the arena session (boss removed) and puts you back where you stood before it started, in that world. Works after a kill, with no boss, or mid-switch.");
    else if (item == kItClose) snprintf(footer, nf, "Close the mod menu and return to the game.");
    else if (item >= kItTeleport && item < kItTeleport + kMaxRows) {
        const int row = item - kItTeleport;
        if (const char* why = ArenaWhy(row)) snprintf(footer, nf, TrainHereOk(row) ? "Arena route unavailable (%s). A: train here / B: back." : "%s. B: back.", why);
        else snprintf(footer, nf, "Train in this boss arena, including unbeaten bosses. Solo and progress guards apply. A: start / Right: favorite / Left: unfavorite / B: back.");
        WarnFooter(footer, nf, row);
    }
    if (g_sel == -2) snprintf(footer, nf, "Jump to the mod menu's top-level page. B goes back one page; Close (next row) closes the menu.");
}

// ---- page_kit callbacks ----
// #122092: the menu opened on Training (not a resume) with a live Training boss lands inside Active bosses (Back = the Training page).
void PgOpened(int tab, bool resume) {
    CatalogEnsure();
    if (!resume) { g_bossSlot = -1; g_uiMoveChr = 0; }
    if (tab == 0 && !resume && g_uiPages.page == uPracticeHub && PracticeToolsAvailable() && SpawnedCount() > 0) {
        g_uiPages.Enter(uTools, 0); g_sel = 0;
        Log("Training menu: opened on Active bosses (%d boss%s live, #122092)", SpawnedCount(), SpawnedCount() == 1 ? "" : "es");
    }
}
void PgTick() {
    static ULONGLONG next = 0;
    const ULONGLONG t = GetTickCount64();
    if (t < next) return;
    next = t + 1000;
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
