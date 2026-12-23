// rm_menu_rows.cpp - the menu's rows: which rows a page has, their texts and footers, the favourites.
#include "rm_menu_rows.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_level.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_again.h"
#include "rm_arena.h"
#include "rm_menu.h"

namespace addon {
namespace rematch {
#include "menu/sub_pages_menu.h"  // TASK #137249 (human #137196): Soul cores / Style meter / Player stats / Boss damage and Ki pages
namespace {
SRWLOCK g_favLock = SRWLOCK_INIT;
std::set<std::string> g_favs;
bool g_favLoaded = false;
std::wstring FavPath() { return DataPath(L"Nioh3BossRematch_favorites.txt"); }
void FavEnsureLoaded() {
    AcquireSRWLockExclusive(&g_favLock);
    if (!g_favLoaded) {
        g_favLoaded = true;
        std::string text;
        if (ReadText(FavPath(), text)) rcore::FavParse(text, g_favs);
        Log("Rematch: favorites loaded (%d)", (int)g_favs.size());
    }
    ReleaseSRWLockExclusive(&g_favLock);
}
}  // namespace
bool FavHas(char list, const char* id) {
    FavEnsureLoaded();
    AcquireSRWLockShared(&g_favLock);
    const bool has = g_favs.count(rcore::FavKey(list, id)) != 0;
    ReleaseSRWLockShared(&g_favLock);
    return has;
}
namespace {
bool FavWriteFile(const std::string& text) {  // the complete file or the old one: a temp file, then an atomic replace
    const std::wstring path = FavPath(), tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = text.empty() || (WriteFile(h, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size());
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
}  // namespace
bool FavSet(char list, const char* id, bool on) {
    FavEnsureLoaded();
    AcquireSRWLockExclusive(&g_favLock);
    if (on) g_favs.insert(rcore::FavKey(list, id)); else g_favs.erase(rcore::FavKey(list, id));
    const std::string text = rcore::FavText(g_favs);
    ReleaseSRWLockExclusive(&g_favLock);
    const bool saved = FavWriteFile(text);
    Log("Rematch: favorite %c %s %s (%s)", list, id, on ? "on" : "off", saved ? "saved" : "SAVE FAILED");
    return saved;
}
// The catalogue row of a list item on the current page, -1 for anything else.
int FavRowOfItem(int item) {
    const int p = Pages().page;
    const int row = (p == uRematch || p == uBosses) && item >= 0 && item < kItFight ? item
                  : -1;
    return row >= 0 && (size_t)row < Rows().size() ? row : -1;
}
namespace {
const char* FavMark(int row) { return row >= 0 && (size_t)row < Rows().size() && FavHas(ListFavKind(), Rows()[(size_t)row].id) ? "* " : ""; }
}  // namespace
bool TrainingTabPresent() {
    const HMODULE core = GetModuleHandleW(L"Core.dll");
    const auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
    const Nioh3CoreApi* api = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    uint32_t sz = 0;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_get || !api->svc_get("page.Training", 1, &sz)) return false;
    const volatile long* on = api->mod_flag ? api->mod_flag("Training") : nullptr;  // G-br: turned off live on the Mods page = no combo
    return !on || *on != 0;
}
namespace {
int GateSpawnedCount() {  // the gate's 'Active bosses (N bosses)' row: Training's boss slots from its report.tr.* ctx keys (G-br)
    return TrCtxNow().bosses;
}
}  // namespace
bool IsGateJumpItem(int item) { return item == kItRootTools || item == kItBossSumm; }
namespace {
// The Training rows of an end gate (jumps to Training's tab). Training gate and scroll gate share this.
template <class Add> void AddGateTrainingRows(Add&& add) {
    if (!TrainingTabPresent()) return;  // the combo: both rows only while Training publishes its tab (G-br: no export probes)
    add(kItRootTools);
    add(kItBossSumm);
}

// M12 #159740: ItemsBase row collector (was the add / addFavoritesFirst / addBossList lambdas) and its page bodies, split out of ItemsBase
struct ItemAdd {
    int* out;
    int cap;
    int n;
    void operator()(int item) { if (n < cap) out[n++] = item; }
    // Collect all eligible rows before capacity truncation, then keep original order within each favorite group.
    void FavoritesFirst(std::vector<int>& items) {
        ItemAdd& add = *this;
        rcore::FavoritesFirst(items, [&](int item) {
            const int row = FavRowOfItem(item);
            return row >= 0 && FavHas(ListFavKind(), Rows()[(size_t)row].id);
        });
        for (int item : items) add(item);
    }
    // Same order the Boss Match list already used. The filter hides rows; it does not renumber them.
    void BossList() {
        ItemAdd& add = *this;
        EnsureListCycle();
        add(kItListFilter);
        std::vector<int> rows;
        // human #95418: ONE alphabetical run. It used to be three runs (beaten / unbeaten / refused), each sorted by itself, so a
        // row whose status put it in a later run (Saito Fuku (Veteran)) landed after the Z names of the earlier run.
        for (size_t i = 0; i < Rows().size(); ++i) {
            const Row& r = Rows()[i];
            const uint8_t st = RowStatus()[i].load();
            const int grp = r.route == rcore::kX ? 2 : (r.route == rcore::kE || st == 2) ? 0 : 1;
            if (grp == 1 && !Config().showAll) continue;
            if (grp == 2 && !Config().showAll) continue;
            if (r.route == rcore::kH && !Config().hiddenDuels && !Config().directStart && !Config().showAll) continue;
            if (!RowInCurrentList(r)) continue;
            rows.push_back((int)i);
        }
        rcore::SortItemsByName(rows, 0, 0, Rows());
        add.FavoritesFirst(rows);
    }
};
// F-tr: Training's pages (Choose a boss / Active bosses / Boss X / Choose an arena / Add a boss) are Training's own tab now
// (training/menu/tr_pages.h, page.Training).
// the Boss Rematch menu as it was before Training was merged in
static void ItemsPageRematch(ItemAdd& add) {
    AddBossFightItems(add);
    if (Live()) add(kItJourney);  // here only: inside a fight the Journey cannot change
    // user #13197: no 'Return to where I was' here (Practice tools / the arena Return gate have it)
    // pc #99495: but while a Boss Match (or our Picture Scroll) runs, its 'Leave' row is here too: after a win the game hides
    // 'Return from Mission', and Training > Active bosses was the only way out. Same item, same exit path. Not the first row.
    if (NativeGateMission() || WavesGateNow()) add(kItReturnHome);
    // user #6718: the boss list stays on the root page (beaten / startable first, then the rest)
    if (Live()) add.BossList();
    // #14336 item 10: legacy / developer rows only with [Rematch] ShowUnverified = 1
    if (Config().showUnverified) {
        if (Live()) add(kItPractice);
        if (RaOk()) add(kItOpen);
        if (EmakiOk()) add(kItScroll);
    }
    if (StateNow() != kIdle && !ReplayIn() && EmakiTrack().st != rcore::kEIn) add(kItAbort);
    add(kItBack);
}
// ItemsBase page uGate
static void ItemsPageGate(ItemAdd& add) {
    if (WavesGateNow()) {  // a scroll has no boss rules: same fight, or leave. #79069: and the Training rows, the arena is empty now
        if (!ScrollNoWaves()) add(kItFightAgain);
        AddGateTrainingRows(add);
        add(kItReturnHome); add(kItBack); add(kItClose);
        return;
    }
    if (rcore::ArenaOnlyGatePage(FightOn(), FightArenaOnly(), NativeGateMission())) {  // #107683: pause > Return on a 'Train in this arena' trip
        AddGateTrainingRows(add);
        add(kItReturnHome); add(kItBack); add(kItClose);
        return;
    }
    if (NativeGateMission()) add(kItFightAgainNow);
    if (BrGateFightAgainThere()) add(kItFightAgain);  // #9994: Fight again first, Return second
    const int mode = GateMode();  // user #13262: the gate page follows the session mode (0 = old 2-option page)
    if (mode == 2) {  // Training (#14336 item 11): short list, everything else is one level down in Training Bosses
        AddGateTrainingRows(add);
    } else if (mode == 1) {
        AddBossFightItems(add);  // Boss Rematch fight: the rematch boss-fight options
    }
    if (LeaveArenaOffered()) add(kItLeaveArena);
    add(kItReturnHome);
    add(kItBack);  // user #13529: every page has a Back row (here: back to the mod menu's first page)
    add(kItClose);
}
int ItemsBase(int* out, int cap) {
    ItemAdd add{out, cap, 0};
    int& n = add.n;
    if (Pages().page == uRoot) {  // user #13197: Settings / Boss Rematch / Practice / Summon Boss (+ Practice tools while a session is live)
        add(kItSettings);  // user #13223: Settings / Boss Rematch / Practice (Summon Boss and the tools live inside Practice)
        add(kItRootRematch);
        add(kItClose);
        return n;
    }
    if (SubAddPage(add)) { add(kItBack); return n; }  // TASK #137249
    if (Pages().page == uRematch) { ItemsPageRematch(add); return n; }
    if (Pages().page == uGate) { ItemsPageGate(add); return n; }
    if (Pages().page == uPractice) {
        add(kItPracticeStart);
        add(kItPracticeReturn);
        add(kItBack);
        return n;
    }
    if (Pages().page == uSettings) {
        for (int group = 0; group < kConfigGroupN; ++group) add(kItGroupBase - group);
        add(kItBack);  // user #13197: no Save row, every edit is written at once (#14336: the Practice hub is the only Training door)
        return n;
    }
    if (Pages().page >= uSettingFirst && Pages().page < uSettingFirst + kConfigGroupN) {
        for (int i = 0; i < kConfigN; ++i)
            if (kConfigSettings[i].group == Pages().page - uSettingFirst && !brmenu::RemovedSwitch(kConfigSettings[i].section, kConfigSettings[i].key) &&
                (!OwnedRow(i) || OwnedListed(i)))
                add(kItSettingBase - i);  // B8: the removed on/off switches are never listed (the Mods page is the only one)
        add(kItBack);
        return n;
    }
    if (Pages().page == uActions) {
        if (UiBoss() >= 0 && (size_t)UiBoss() < Rows().size()) {
            if (RowStaged(UiBoss(), nullptr, nullptr, nullptr)) add(kItStagedStart);
            add(kItFight + UiBoss());
            // Combo Boss Rematch + Training (rule 13): the Training trips of a boss row only while Training is on; Training off = no rows
            if (TrainingTabPresent()) add(kItArenaTrain + UiBoss());  // human #107514
            if (TrainingTabPresent() && BrTrainHereThere()) add(kItBossTrainHere + UiBoss());
            add(kItShrine + UiBoss());  // user #13164: teleport moved to Training (arenas), summon to Summon Boss
        }
        add(kItBack);
        return n;
    }
    // beaten / startable first, then the rest, then X (Boss Matches browse page)
    add.BossList();
    add(kItBack);
    return n;
}
}  // namespace
int Items(int* out, int cap) {
    int n = ItemsBase(out, cap);
    if (PageHasDefaults(Pages().page) && cap >= 2 && n > 0 && out[n-1] == kItBack) {
        if (n < cap) { out[n-1] = kItPageDefaults; out[n++] = kItBack; }
        else { out[n-2] = kItPageDefaults; }
    }
    return n;
}

// user #13279/#13293/#13296: plain page titles ('Rematch' is 'Boss Matches' everywhere the player reads it)
const char* PageTitle(const char* movesTitle) {
    const int p = Pages().page;
    if (p == uGate) return GateMode() == 2 ? "Return - Training" : GateMode() == 1 ? "Return - Boss Match" : "Return gate";
    if (p >= uSettingFirst && p < uSettingFirst + kConfigGroupN) return kConfigGroupLabels[p - uSettingFirst];
    if (const char* st = SubPageTitle(p)) return st;  // TASK #137249
    (void)movesTitle;  // F-tr: the Training pages (and their boss / move titles) are Training's own tab
    return p == uRoot ? "Mod menu" : p == uRematch ? "Boss Matches"
         : p == uBosses ? "Bosses" : p == uActions ? "Boss actions" : p == uSettings ? "Settings" : p == uPractice ? "Yamagata mission replay"
         : "Mod menu";
}
namespace {
bool IsFightRule(int item) { return item == kItLevelSync || item == kItJourney; }
}  // namespace
// section header shown above an item (nullptr = no headers on this page / Back / Close)
const char* ItemGroup(int item) {
    if (item == kItPageDefaults) return "Page defaults";
    const int p = Pages().page;
    if (item == kItBack || item == kItClose) return nullptr;
    if (p == uRematch) return IsFightRule(item) ? "Boss Match rules" : item == kItReturnHome ? "Leave" : item >= 0 && item < kItFight ? "Bosses you can fight again" : "More";
    if (p == uGate) return item == kItFightAgain || item == kItFightAgainNow ? "This fight" : IsFightRule(item) ? "Boss Match rules" : item == kItReturnHome || item == kItLeaveArena ? "Leave" : "Active bosses";
    if (IsSubPage(p)) return SubPageGroup(p, item);  // TASK #137249
    if (p == uActions && item == kItStagedStart) return "This boss";
    return nullptr;
}
namespace {
// UiFillRow: settings, Boss Match rules and Training player / summon rows; false = not one of these rows
static bool UiFillRowRules(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] <= kItSettingBase) {
        const int index = kItSettingBase - it[i];
        const auto& d = kConfigSettings[index];
        const auto& v = ConfigValues().values[(size_t)index];
        // #13296: "Label: ON" (pill), the edit keys as a hint, a short note only when it matters
        const bool manual = d.kind == setting_ui::Kind::Manual;
        add(sel ? cWhite : manual ? cDim : cGray, sel, "%s %.48s: %.44s%s%s", mk, d.label, setting_ui::Shown(d, v.text),
            manual ? "   edit in the ini file" : "   A / Left / Right",
            !manual && (v.changed || v.text != ConfigBoot()[index]) && brmenu::LiveOf(d.section, d.key) == brmenu::kLiveNone ? "   changed, restart to apply" : "");
    } else if (it[i] <= kItGroupBase) add(sel ? cWhite : cGray, sel, "%s %s   A: open", mk, kConfigGroupLabels[kItGroupBase - it[i]]);
    else if (it[i] == kItReturnHome && WavesGateNow()) {
        add(sel ? cWhite : cGreen, sel, "%s Leave Picture Scroll", mk);
    }
    else if (it[i] == kItReturnHome && NativeGateMission()) {
        add(sel ? cWhite : cGreen, sel, "%s Leave Boss Match", mk);
    }
    else if (it[i] == kItReturnHome) {
        const int f = ReturnInfo();
        const bool can = f > 0 && (f & (1 | 8)) != 0;
        const char* tail = f < 0 ? "" : (f & 16) ? "   returning..." : !(f & 1) && !(f & 8) ? "   (nothing to return from)" : (f & 2) ? "   <- boss defeated: A takes you back"
                         : (f & 8) ? "   (cancels the arena switch)" : (f & 4) ? "   <- no boss here: A takes you back" : "";
        add(sel ? cWhite : (f > 0 && (f & (2 | 4)) && (f & 1)) ? cGreen : can ? cGray : cDim, sel, "%s Return to where I was%s", mk, tail);
    }
    else if (it[i] == kItLevelSync) {
        const bool on = LvSyncWant() != 0;
        const bool pending = NativeGateMission() && LvSyncNeedsLoad();  // this fight was loaded with the other choice
        add(sel ? cWhite : cGray, sel, "%s %-24s %s%s   A / Left / Right", mk, "Level Sync:", on ? "On" : "Off", pending ? " (not in this fight)" : "");
    }
    else if (it[i] == kItJourney) {
        const int v = JourneyPicked(), cur = JourneyCur();
        add(sel ? cWhite : cGray, sel, "%s %-24s %s%s%s%s   A / Left / Right", mk, "Boss Match difficulty:", v ? journey::Name(v) : "Current", !v && cur ? " (" : "",
            !v && cur ? journey::Name(cur) : "", !v && cur ? ")" : "");
    }
    else if (it[i] == kItFightAgainNow) add(sel ? cWhite : cGreen, sel, "%s Fight again directly (faster)", mk);
    else if (it[i] == kItFightAgain) add(sel ? cWhite : cGreen, sel, "%s %s", mk,
        NativeGateMission() ? "Fight again after visiting the shrine (saves first)" : WavesGateNow() ? "Fight again (reloads the mission, same fight)" :
        GateMode() == 2 ? "Fight again / Reset round (same boss)" : "Fight again (same boss, this arena)");
    else return false;
    return true;
}
// UiFillRowNavTools tail (M12m #161328: split out verbatim, same order): settings / list / replay / plain action rows; false = none
static bool UiFillRowNavAct(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItSettings) add(sel ? cWhite : cGray, sel, "%s Startup settings   A: open", mk);
    else if (it[i] == kItListFilter) add(sel ? cWhite : cGray, sel, "%s List: %s   A / Left / Right", mk, ListFilterLabel());
    else if (it[i] == kItBrowse) add(sel ? cWhite : cGray, sel, "%s Boss Matches: browse bosses   A / Enter opens", mk);
    else if (it[i] == kItPractice) add(sel ? cWhite : cGray, sel, "%s Yamagata mission replay   A: open", mk);
    else if (it[i] == kItPracticeStart) add(sel ? cWhite : cGray, sel, "%s Replay from the boss shrine", mk);
    else if (it[i] == kItPracticeReturn) add(sel ? cWhite : PracticeOwned() ? cGray : cDim, sel, "%s End mission replay", mk);
    else if (it[i] == kItBack) add(sel ? cWhite : cGray, sel, "%s Back   B / Esc / Backspace", mk);
    else if (it[i] == kItClose) add(sel ? cWhite : cGray, sel, "%s Close menu", mk);
    else if (it[i] == kItOpen) add(sel ? cWhite : cGray, sel, "%s Open Battle Scroll replays", mk);
    else if (it[i] == kItScroll) add(sel ? cWhite : cGray, sel, "%s Play first owned Picture Scroll", mk);
    else if (it[i] == kItAbort) add(cYellow, sel, "%s Cancel pending replay", mk);
    else return false;
    return true;
}
// UiFillRowNav tail (M12m #161328: split out verbatim, same order): summon / stance / repeat tool rows; false = none
static bool UiFillRowNavTools(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    return UiFillRowNavAct(add, it, i, sel, mk);  // S25: the Crouch cancel row is on Soul Cores' own tab
}
// UiFillRow: page-open, repeat and plain action rows; false = not one of these rows
static bool UiFillRowNav(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItRootRematch) add(sel ? cWhite : cGray, sel, "%s Boss Matches   A: open", mk);
    else if (it[i] == kItLeaveArena) add(sel ? cWhite : cGreen, sel, "%s End stuck arena session", mk);
    else if (it[i] == kItBossSumm) add(sel ? cWhite : cGray, sel, "%s Summon a boss here   A: open", mk);
    else if (it[i] == kItRootTools) { const int nb = GateSpawnedCount(); add(sel ? cWhite : nb ? cGreen : cGray, sel, "%s Active bosses (%d boss%s)   A: open", mk, nb, nb == 1 ? "" : "es"); }
    else return UiFillRowNavTools(add, it, i, sel, mk);
    return true;
}
// UiFillRow: per-boss action rows and the boss list rows (last in the chain)
static void UiFillRowList(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] >= kItArenaTrain && it[i] < kItArenaTrain + kMaxRows) {
        const char* why = ArenaTrainWhy(it[i] - kItArenaTrain);
        add(sel ? cWhite : why ? cDim : cGreen, sel, "%s    Train in this arena (no boss, no waves)", mk);
    } else if (it[i] >= kItTeleport) {
        const int row = it[i] - kItTeleport;
        if (DlcLockForRow(row)) {
            add(sel ? cWhite : cDim, sel, "%s X %s", mk, rcore::DlcLockRowName());
        } else if ((size_t)row < Rows().size() && rcore::WavesRow(Rows()[(size_t)row])) {
            add(sel ? cWhite : cGreen, sel, "%s %s%s", mk, FavMark(row), Rows()[(size_t)row].name);
        } else {
        const char* why = CanMatchArena(row);
        if (why && TrainHereOk(row)) add(sel ? cWhite : cGreen, sel, "%s %sTrain here (arena unavailable)", mk, FavMark(row));
        else if (why) add(sel ? cWhite : cDim, sel, "%s %sArena unavailable: %s", mk, FavMark(row), why);
        else add(sel ? cWhite : cGreen, sel, "%s %sTrain in arena: %s", mk, FavMark(row), Rows()[(size_t)row].name);
        }
    } else if (it[i] >= kItBossTrainHere && it[i] < kItBossTrainHere + kMaxRows) {
        const int row = it[i] - kItBossTrainHere;
        if ((size_t)row < Rows().size() && rcore::WavesRow(Rows()[(size_t)row]))
            add(sel ? cWhite : cGreen, sel, "%s    Train here (no waves)", mk);
        else if ((size_t)row < Rows().size() && Rows()[(size_t)row].route == rcore::kE)
            add(sel ? cWhite : cDim, sel, "%s    Train here does not pick this scroll", mk);
        else add(sel ? cWhite : TrainHereOk(row) ? cGreen : cDim, sel, "%s    Train here", mk);
    } else if (it[i] >= kItShrine) {
        const int srow = it[i] - kItShrine;
        const Row& r = Rows()[(size_t)srow];
        if (r.route == rcore::kE) {
            const char* why = CanShrine(srow);
            add(sel ? cWhite : cDim, sel, "%s    Shrine before the boss   - %s", mk, why ? why : "a Picture Scroll has no shrine");
        } else {
        const uint8_t stt = RowStatus()[(size_t)srow].load();
        const char* why = CanShrine(srow);
        const uint32_t c = stt == 2 && !why ? (!strcmp(r.fightConf, "high") ? cGreen : !strcmp(r.fightConf, "medium") ? cYellow : cOrange) : cDim;
        if (stt != 2) add(sel ? cWhite : cDim, sel, "%s    Shrine before the boss   - not beaten on this journey", mk);
        else if (why) add(sel ? cWhite : c, sel, "%s    Shrine before the boss   - %s", mk, why);
        else add(sel ? cWhite : c, sel, "%s    Shrine before the boss   %s, %d m   [%s]", mk, r.fightKind, r.fightDist, r.fightConf);
        }
    } else if (it[i] >= kItFight) {
        const int row = it[i] - kItFight;
        if ((size_t)row < Rows().size() && Rows()[(size_t)row].route == rcore::kE) {
            const char* why = CanFight(row);
            if (why) add(sel ? cWhite : cDim, sel, "%s    Fight now - %s", mk, why);
            else add(sel ? cWhite : cGreen, sel, "%s    Fight now (this scroll's waves)", mk);
        } else {
        const char* why = CanMatchArena(row);
        if (why && TrainHereOk(row)) add(sel ? cWhite : cGreen, sel, "%s    Train here (arena unavailable)", mk);
        else if (why) add(sel ? cWhite : cDim, sel, "%s    Fight now - %s", mk, why);
        else add(sel ? cWhite : cGreen, sel, "%s    %s", mk,
                 (size_t)row < Rows().size() && Rows()[(size_t)row].lesson ? "Fight now (lesson)" : "Fight now (boss arena)");
        }
    } else {
        const Row& r = Rows()[(size_t)it[i]];
        if (DlcLockForRow(it[i])) {
            add(sel ? cWhite : cDim, sel, "%s X %s", mk, rcore::DlcLockRowName());
            return;
        }
        if (r.OpenWorld()) {
            add(sel ? cWhite : cGreen, sel, "%s %s%-40.40s %-10.10s %-11.11s %-14.14s", mk, FavMark(it[i]), r.name, r.region, "Summon", "Open world");
            return;
        }
        const char* routeWhy = CanMatchArena(it[i]);
        const char* status = r.warning[0] ? "Known bug" : r.lesson ? "Lesson" : r.route == rcore::kE ? "" : !routeWhy ? "Fight now" : TrainHereOk(it[i]) ? "Train here" : "Unavailable";
        const uint32_t c = r.warning[0] ? cOrange : !routeWhy || TrainHereOk(it[i]) ? cGreen : cDim;
        // human #78402: a scroll row is its own full label; the boss columns cut the enemy name and add 'Waves unverified'.
        if (Pages().page != uActions && rcore::WavesRow(r)) { add(sel ? cWhite : cGreen, sel, "%s %s%s", mk, FavMark(it[i]), r.name); return; }
        if (Pages().page == uActions) add(sel ? cWhite : c, sel, "%s Replay mission: %s   %s %s", mk, r.name, rcore::RouteName(r.route), r.Verified() ? "" : "unverified");
        else
            add(sel ? cWhite : c, sel, "%s %s%-40.40s %-10.10s %-11.11s %-14.14s %s", mk, FavMark(it[i]), r.name, r.region, status, rcore::RouteName(r.route),
                r.route == rcore::kX ? "" : r.Verified() ? "" : "unverified");
    }
}
}  // namespace
void UiFillRow(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    char bvText[sizeof(UiRow::text)]; uint32_t bvColor = cGray;  // user #14320
    if (SubOpenRowText(it[i], sel, mk, bvText, sizeof bvText, &bvColor)) { add(bvColor, sel, "%s", bvText); return; }  // human #58117
    if (UiFillRowRules(add, it, i, sel, mk)) return;
    if (UiFillRowNav(add, it, i, sel, mk)) return;
    UiFillRowList(add, it, i, sel, mk);
}
namespace {
// ---- UiFillFooter chain parts (M12 #159740: split out of UiFillFooter, same order, same text) ----
// UiFillFooter: no rows of other mods here any more (Training's rows: its tab, F-tr; Crouch cancel: Soul Cores' tab, S25)
static bool UiFillFooterTraining(char* footer, size_t nf, int item) { (void)footer; (void)nf; (void)item; return false; }
// UiFillFooterPages helpers (split #162669)
static __forceinline bool UiFooterPagesSetting(char* footer, size_t nf, int item) {
    if (item <= kItSettingBase) {
        const auto& d = kConfigSettings[kItSettingBase - item];
        const bool live = brmenu::LiveOf(d.section, d.key) != brmenu::kLiveNone;  // B8: live rows never say "restart"
        snprintf(footer, nf, "[%s] %s: %s %s", d.section, d.key, live ? brmenu::LiveHelp() : d.help,
            d.kind == setting_ui::Kind::Manual ? "INI only; no controller edit." : ConfigSaveState() == 3 ? "Auto-save FAILED; the next edit retries." :
            live ? "A / Left / Right edits, saved and applied at once." : "A / Left / Right edits, saved at once; applies after a restart.");
    }
    else return false;
    return true;
}
// UiFillFooter: page-open rows, the selected move, settings; false = not one of these items
static bool UiFillFooterPages(char* footer, size_t nf, int item) {
    if (item == kItRootRematch) {
        snprintf(footer, nf, "Boss Matches: replay a cleared boss in its arena or from its shrine.");
    } else if (item == kItLeaveArena) {
        snprintf(footer, nf, "Recovery for an empty, stuck arena: end boss mode so map and shrine travel work again.");
    } else if (item == kItBossSumm) {
        snprintf(footer, nf, "Add bosses beside you without loading an arena. They wait during Training; otherwise they fight normally. Change Behavior under Active bosses.");
    } else if (item == kItRootTools) {
        snprintf(footer, nf, "Active bosses in Training and spawned Boss Matches. Open a boss to change its behavior, health, Ki, or moves. Add or remove bosses here.");
    } else if (item == kItSettings) {
        snprintf(footer, nf, "Advanced startup settings. Changes are saved immediately and take effect after restarting the game.");
    } else return UiFooterPagesSetting(footer, nf, item);
    return true;
}
// UiFillFooter: the menu message, then rule / gate rows; false = not one of these items
static bool UiFillFooterRules(char* footer, size_t nf, int item) {
    if (MenuMsg()[0]) snprintf(footer, nf, "%s", MenuMsg());
    else if (item == kItPractice || Pages().page == uPractice) snprintf(footer, nf, "Normal rewards, drops and progression apply. Walk to the arena; death uses the native retry. No automatic restart. A selects / B back.");
    else if (item <= kItGroupBase) snprintf(footer, nf, "Startup preferences. Every change is saved at once and applies after a game restart.");
    else if (item == kItListFilter && ListCycleNow().Kind(ListStopRef()) == 6) snprintf(footer, nf, "Not recently confirmed: no recorded working live entry for this boss on its current path. Not your beaten / unbeaten progress.");
    else if (item == kItListFilter) snprintf(footer, nf, "List: %s. A / Left / Right cycles All, Multi, each era, Dojos,%s Scrolls, and Favorites. Right on a row marks a favorite, Left unmarks it.", ListFilterLabel(), IsTrainListPage() ? "" : " Not recently confirmed,");
    else if (item == kItBrowse) snprintf(footer, nf, "Choose a boss: Fight now in its arena, or Train here. Beaten and unbeaten bosses use the same guarded route.");
    else if (item == kItBack) snprintf(footer, nf, "Return one level. B cancels a confirmation first; B at the root closes.");
    else if (item == kItReturnHome && WavesGateNow()) snprintf(footer, nf, "Leaves the Picture Scroll for the shrine.");
    else if (item == kItReturnHome && NativeGateMission()) snprintf(footer, nf, "Return to where you entered this Boss Match.");
    else if (item == kItReturnHome) snprintf(footer, nf, "Ends the arena session (boss removed) and puts you back where you stood before it started, in that world. Works after a kill, with no boss, or mid-switch.");
    else if (item == kItLevelSync) snprintf(footer, nf, "Boss Matches: Level Sync Off or On is written before the mission load. It does not change a fight that is already loaded. Saved.");
    else if (item == kItJourney) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "The Journey (difficulty) your Boss Matches run on. Only Journeys this save has unlocked, started outside a mission. A mission you have not cleared on that Journey never counts as cleared. Not saved.");
    else if (item == kItFightAgainNow) snprintf(footer, nf, "Reloads this fight straight away. The game saves your loot only when you leave: use the shrine row or Return now and then. B / Close keeps you at the gate.");
    else if (item == kItFightAgain && NativeGateMission()) snprintf(footer, nf, "Goes back to the shrine, where the game saves, then starts the same fight. Slower. B / Close keeps you at the gate.");
    else if (item == kItFightAgain && WavesGateNow()) snprintf(footer, nf, "Leaves and reloads the mission, then starts the same fight. B / Close keeps you at the gate.");
    else if (item == kItFightAgain) snprintf(footer, nf, "Respawns the same boss here and resets the round (no load). B / Close keeps you at the gate.");
    else if (item == kItClose) snprintf(footer, nf, "Close the mod menu and return to the game.");
    else return false;
    return true;
}
// UiFillFooter: per-boss action rows and the boss list (last in the chain)
// UiFillFooterList helpers (split #164464)
static __forceinline void UfArenaTrain(char* footer, size_t nf, int item) {
        const int row = item - kItArenaTrain;
        const char* why = ArenaTrainWhy(row);
        if (MenuMsg()[0]) snprintf(footer, nf, "%s", MenuMsg());
        else if (why) snprintf(footer, nf, "Train in this arena unavailable: %s. B: back.", why);
        else snprintf(footer, nf, "Loads this row's arena with no waves and no boss; summon from the Training menu. A: start / B: back.");
        if (!MenuMsg()[0]) WarnFooter(footer, nf, row);
}
static __forceinline void UfRowList(char* footer, size_t nf, int item, int n) {
        const Row& r = Rows()[(size_t)item];
        if (r.OpenWorld()) snprintf(footer, nf, "Teleport to this boss's field spawn and summon it beside you. No save writes.");
        else if ((Pages().page == uBosses || Pages().page == uRematch) && r.lesson) snprintf(footer, nf, "%s", kLessonLine);
        else if ((Pages().page == uBosses || Pages().page == uRematch) && r.route == rcore::kE)
            snprintf(footer, nf, "%s: A opens the wave fight. Not a boss. PgUp/PgDn skips ten rows. LB/RB switches tab. Right: favorite / Left: unfavorite.", r.name);
        else if (Pages().page == uBosses || Pages().page == uRematch) snprintf(footer, nf, "%s: A opens boss actions. Boss %d of %d. PgUp/PgDn skips ten rows. LB/RB switches tab. Right: favorite / Left: unfavorite.", r.name, MenuSel() + 1, n - 1);
        if (Pages().page == uBosses || Pages().page == uRematch) WarnFooter(footer, nf, item);
        else if (r.route == rcore::kX) snprintf(footer, nf, "No route: %s", r.reason);
        else snprintf(footer, nf, "%s - %s%s. A start, B back.", r.mission[0] ? r.mission : r.name, rcore::RouteName(r.route),
                      r.placement ? "" : "");
}
static void UiFillFooterList(char* footer, size_t nf, int item, int n) {
    if (item >= kItArenaTrain && item < kItArenaTrain + kMaxRows) {
        UfArenaTrain(footer, nf, item);
    } else if (item >= kItTeleport) {
        const int row = item - kItTeleport;
        if ((size_t)row < Rows().size() && rcore::WavesRow(Rows()[(size_t)row])) {
            snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "Picture Scroll arena, no waves: summon bosses or practice here. A: start / Right: favorite / Left: unfavorite / B: back.");
        } else {
        const char* why = CanMatchArena(row);
        if (why) snprintf(footer, nf, TrainHereOk(row) ? "Arena route unavailable (%s). A: train here / B: back." : "%s. B: back.", why);
        else snprintf(footer, nf, "Train in this boss arena, including unbeaten bosses. Solo and progress guards apply. A: start / Right: favorite / Left: unfavorite / B: back.");
        }
    } else if (item >= kItBossTrainHere && item < kItBossTrainHere + kMaxRows) {
        const int row = item - kItBossTrainHere;
        if ((size_t)row < Rows().size() && rcore::WavesRow(Rows()[(size_t)row]))
            snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "Picture Scroll arena, no waves: summon bosses or practice here. A: start / B: back.");
        else if ((size_t)row < Rows().size() && Rows()[(size_t)row].route == rcore::kE)
            snprintf(footer, nf, "This Picture Scroll starts with Fight now. It has no shrine and no Train here.");
        else snprintf(footer, nf, TrainHereOk(row) ? "Start Practice against this boss where you are, without loading its mission. A: start / B: back." : "Training is unavailable for this boss. B: back.");
        if (!MenuMsg()[0]) WarnFooter(footer, nf, row);  // regression #94992: Train here shows the row warning too
    } else if (item >= kItShrine) {
        const Row& r = Rows()[(size_t)(item - kItShrine)];
        const char* why = CanShrine(item - kItShrine);
        if (why) snprintf(footer, nf, "%s. B back.", why);
        else snprintf(footer, nf, "%s: starts the mission at start point %u (%s, %d m from the boss, %s confidence). A start, B back.",
                 r.mission[0] ? r.mission : r.name, r.fightStart, r.fightKind, r.fightDist, r.fightConf);
    } else if (item >= kItFight) {
        const int row = item - kItFight;
        if ((size_t)row < Rows().size() && Rows()[(size_t)row].route == rcore::kE) {
            const char* why = CanFight(row);
            if (why) snprintf(footer, nf, "%s. B: back.", why);
            else snprintf(footer, nf, "This scroll's own waves. No Picture Scroll item is used. A: start / B: back.");
        } else {
        const char* why = CanMatchArena(row);
        if ((size_t)row < Rows().size() && Rows()[(size_t)row].lesson)
            snprintf(footer, nf, "%s. A: start / B: back.", kLessonLine);
        else if (why) snprintf(footer, nf, TrainHereOk(row) ? "Arena route unavailable (%s). A: train here, or choose Train here below. B: back." : "%s. B: back.", why);
        else snprintf(footer, nf, "Fight this boss in its arena, beaten or unbeaten. Solo and progress guards apply. Train here is a separate Practice option. A: start / B: back.");
        if (!MenuMsg()[0]) WarnFooter(footer, nf, row);
        }
    } else if (item >= 0) {
        UfRowList(footer, nf, item, n);
    } else if (item == kItOpen) snprintf(footer, nf, "Opens the game's own replay list (whole mission). Best at a shrine, menus closed.");
    else if (item == kItScroll) snprintf(footer, nf, "Starts the first Picture Scroll in your inventory exactly as the item menu does (unverified).");
    else snprintf(footer, nf, "Restores everything now (only before the mission has loaded).");
}
}  // namespace
// the footer text for the selected item (n = the page item count)
void UiFillFooter(char* footer, size_t nf, const int (&it)[kMaxRows + 4], int n) {
    footer[0] = 0;
    const int item = MenuSel() < 0 ? kItClose : n ? it[MenuSel()] : kItOpen;
    const char* dlcFoot = DlcLockForItem(item);
    if (dlcFoot) snprintf(footer, nf, "%s", dlcFoot);
    else if (item == kItPageDefaults) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "Restore this page to shipped defaults. Other pages stay unchanged; startup settings apply after restart.");
    else if (item == kItStagedStart) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "Full climb plays every staged wave in order. Final wave requests only the last one and sets that boss's health to the script's pre-final fraction for this session. Nothing is written to the save.");
    else if (const char* sbf = SubOpenFooter(item)) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : sbf);  // TASK #137249
    else if (!UiFillFooterTraining(footer, nf, item) && !UiFillFooterPages(footer, nf, item) && !UiFillFooterRules(footer, nf, item))
        UiFillFooterList(footer, nf, item, n);
    if (MenuSel() == -2) snprintf(footer, nf, "Jump to the mod menu's top-level page. B goes back one page; Close (next row) closes the menu.");
}
}  // namespace rematch
}  // namespace addon
