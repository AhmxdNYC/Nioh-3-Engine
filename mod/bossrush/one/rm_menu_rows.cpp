// rm_menu_rows.cpp - the menu's rows: which rows a page has, their texts and footers.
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
#include "rm_reach.h"
#include "host.h"
#include "../../common/boss_favs.h"
#include "../../common/boss_catalog_svc.h"
#include "../../common/leave_row.h"
#include "../../common/fight_options.h"
#include "trips_client.h"

namespace addon {
namespace rematch {
namespace {
const N3BossesApi* Bosses() { return (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL); }
#include "menu/sub_pages_menu.h"
}  // namespace
bool FightChange(int item, int dir, char* msg, size_t n) { return fightopt::Change(FightSet(), item, dir, msg, n); }
bool NoBossesTool() {
    if (!Rows().empty() || Bosses()) return false;
    static bool said = false;
    if (!said) Log("Rematch: the Bosses tool is missing or did not start: no boss list, no fight can start");
    said = true;
    return true;
}
bool FavHas(const char* id) { return n3cat::BossFavHas(Bosses(), id); }
std::string FavSet(const char* id, const char* name, int dir) { return n3cat::BossFavSet(Bosses(), id, name, dir); }
// The catalogue row of a list item on the current page, -1 for anything else.
int FavRowOfItem(int item) {
    const int p = Pages().page;
    const int row = (p == uRematch || p == uBosses) && item >= 0 && item < kItFight ? item
                  : -1;
    return row >= 0 && (size_t)row < Rows().size() ? row : -1;
}
namespace {
const char* FavMark(int row) { return row >= 0 && (size_t)row < Rows().size() && FavHas(Rows()[(size_t)row].id) ? "* " : ""; }
}  // namespace
namespace {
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
            return row >= 0 && FavHas(Rows()[(size_t)row].id);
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
            const int grp = r.route == rcore::kX ? (ReachRow((int)i) ? 1 : 2) : (r.route == rcore::kE || st == 2) ? 0 : 1;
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
static void ItemsPageRematch(ItemAdd& add) {  // pick a boss (its rules are on its own page), then the rest
    // user #13197 / pc #99495: the way out only while there is one: a Boss Match (or our Picture Scroll) runs, or a spot is stored. The boss
    // list is long, so it is above the list then, but not the first row.
    const bool out = NativeGateMission() || WavesGateNow() || n3cat::CanReturn(ReturnInfo()), stuck = LeaveArenaOffered();
    if (Live()) { add(kItTier); add(kItRhythm); add(kItJourney); }
    AddBossFightItems(add);
    add(fightopt::kItOpen);  // Fight options
    if (out) add(kItReturnHome);
    if (stuck) add(kItLeaveArena);
    if (StateNow() != kIdle && !ReplayIn() && EmakiTrack().st != rcore::kEIn) add(kItAbort);  // what waits now can be stopped without going through the list
    // user #6718: the boss list stays on the root page (beaten / startable first, then the rest)
    if (Live()) add.BossList();
    else if (NoBossesTool()) { add(kItNoBossList); add(kItNoBossListFix); }
    // #14336 item 10: legacy / developer rows only with [Rematch] ShowUnverified = 1
    if (Config().showUnverified) {
        if (Live()) add(kItPractice);
        if (RaOk()) add(kItOpen);
        if (EmakiOk()) add(kItScroll);
    }
    add(kItSettings);  // Advanced: the startup settings, in the hosted tab too (they were in the F7 window only)
    add(kItBack);
}
// ItemsBase page uGate
static void ItemsPageGate(ItemAdd& add) {
    if (WavesGateNow()) {  // a scroll has no boss rules: same fight, or leave
        add(kItFightAgain);
    } else if (NativeGateMission()) {
        add(kItFightAgainNow);
        add(kItFightAgain);  // #9994: Fight again first, Return second
    } else if (ReachOverRow() >= 0) {
        add(kItFightAgainNow);  // a fight in place: no mission, so no shrine before it
    }
    add(kItReturnHome);
    if (LeaveArenaOffered()) add(kItLeaveArena);
    if (!WavesGateNow() && NativeGateMission()) { add(kItTier); add(kItRhythm); AddBossFightItems(add); }
    add(kItBack);  // user #13529: every page has a Back row (here it closes the menu: the end gate opened this page)
}
int ItemsBase(int* out, int cap) {
    ItemAdd add{out, cap, 0};
    int& n = add.n;
    if (Pages().page == uRoot) {  // user #13197: Settings / Boss Rematch / Practice / Summon Boss (+ Practice tools while a session is live)
        add(kItSettings);  // user #13223: Settings / Boss Rematch / Practice (Summon Boss and the tools live inside Practice)
        add(kItRootRematch);
        add(kItBack);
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
        add(kItBack);  // user #13197: no Save row, every edit is written at once 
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
            if (ReachRow(UiBoss())) {  // no mission: no shrine, no Journey, no Level Sync
                if (Live() && Rows()[(size_t)UiBoss()].reach != rcore::kReachCarnage) { add(kItTier); add(kItRhythm); }  // the floor is the game's: nothing of ours changes it
                add(kItBack);
                return n;
            }
            add(kItShrine + UiBoss());
            if (Live() && rcore::GatePointOf(Rows()[(size_t)UiBoss()]).ok) add(kItGateStart);
            if (Rows()[(size_t)UiBoss()].route != rcore::kE) {  // a Picture Scroll has no boss rules
                if (Live()) { add(kItTier); add(kItRhythm); add(kItJourney); }  // the Journey before the start only: inside a fight it cannot change
                AddBossFightItems(add);
            }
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
    if (n > 0 && n < cap && out[n-1] == kItBack && Pages().page && N3ResetHas(HostReset(), Pages().page)) { out[n-1] = N3_RESET_ROW + Pages().page; out[n++] = kItBack; }
    return n;
}

// user #13279/#13293/#13296: plain page titles ('Rematch' is 'Boss Match' everywhere the player reads it)
const char* PageTitle(const char* movesTitle) {
    const int p = Pages().page;
    if (p == uGate) return GateMode() == 1 ? "Return" : "Return gate";
    if (p >= uSettingFirst && p < uSettingFirst + kConfigGroupN) return kConfigGroupLabels[p - uSettingFirst];
    if (const char* st = SubPageTitle(p)) return st;  // TASK #137249
    (void)movesTitle;
    return p == uRoot ? "Mod menu" : p == uRematch ? "Single Boss Rematch"
         : p == uBosses ? "Bosses" : p == uActions ? "Boss actions" : p == uSettings ? "Advanced" : p == uPractice ? "Yamagata mission replay"
         : "Mod menu";
}
namespace {
bool IsFightRule(int item) { return item == kItLevelSync || item == kItJourney || item == kItTier || item == kItRhythm; }
}  // namespace
// section header shown above an item (nullptr = no headers on this page / Back / Close)
const char* ItemGroup(int item) {
    if (item >= N3_RESET_ROW) return "Defaults";
    const int p = Pages().page;
    if (item == kItBack) return nullptr;
    if (p == uRematch) return IsFightRule(item) || IsSubOpenItem(item) ? "How you fight" : item == kItReturnHome || item == kItLeaveArena || item == kItAbort ? n3cat::kLeaveGroup : item == kItSettings ? "Advanced"
                            : item == kItNoBossList || item == kItNoBossListFix || item == kItListFilter || (item >= 0 && item < kItFight) ? "Pick a boss" : "More";
    if (p == uGate) return item == kItFightAgain || item == kItFightAgainNow ? "This fight" : IsFightRule(item) ? "How you fight" : n3cat::kLeaveGroup;
    if (IsSubPage(p)) return SubPageGroup(p, item);  // TASK #137249
    if (p == uActions) return IsFightRule(item) ? "How you fight" : "This boss";
    return nullptr;
}
namespace {
// UiFillRow: settings and Boss Match rules; false = not one of these rows
static bool UiFillRowRules(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] <= kItSettingBase) {
        const int index = kItSettingBase - it[i];
        const auto& d = kConfigSettings[index];
        const auto& v = ConfigValues().values[(size_t)index];
        // #13296: "Label: ON" (pill), the edit keys as a hint, a short note only when it matters
        const bool manual = d.kind == setting_ui::Kind::Manual;
        add(sel ? cWhite : manual ? cDim : cGray, sel, "%s %.48s: %.44s%s%s", mk, d.label, setting_ui::Shown(d, v.text),
            manual ? "   (settings file only)" : "",
            !manual && (v.changed || v.text != ConfigBoot()[index]) && brmenu::LiveOf(d.section, d.key) == brmenu::kLiveNone ? "   (restart to apply)" : "");
    } else if (it[i] <= kItGroupBase) add(sel ? cWhite : cGray, sel, "%s %s   >", mk, kConfigGroupLabels[kItGroupBase - it[i]]);
    else if (it[i] == kItReturnHome && WavesGateNow()) {
        add(sel ? cWhite : cGreen, sel, "%s Leave Picture Scroll", mk);
    }
    else if (it[i] == kItReturnHome && NativeGateMission()) {
        add(sel ? cWhite : cGreen, sel, "%s Leave the fight", mk);
    }
    else if (it[i] == kItReturnHome) {
        const int f = ReturnInfo();
        add(sel ? cWhite : n3cat::ReturnReady(f) ? cGreen : n3cat::CanReturn(f) ? cGray : cDim, sel, "%s %s%s", mk, n3cat::kReturnRow, n3cat::ReturnTail(f));
    }
    else if (it[i] == kItLevelSync) {
        const bool on = LvSyncWant() != 0;
        const bool pending = NativeGateMission() && LvSyncNeedsLoad();  // this fight was loaded with the other choice
        add(sel ? cWhite : cGray, sel, "%s %-24s < %s >%s", mk, "Level Sync:", on ? "On" : "Off", pending ? " (not in this fight)" : "");
    }
    else if (it[i] == kItGateStart) add(sel ? cWhite : GateStartOn() ? cGreen : cGray, sel, "%s    Start before the boss gate: %s", mk, GateStartOn() ? "ON" : "OFF");
    else if (it[i] == kItTier) {
        const char* why = HostTierWhy();
        add(sel ? cWhite : HostTierNow() && !why ? cOrange : cGray, sel, "%s %-24s < %s >%s%s%s", mk, "Difficulty:", HostTierName(), why ? " (not used: " : "", why ? why : "", why ? ")" : "");
    }
    else if (it[i] == kItRhythm) add(sel ? cWhite : cDim, sel, "%s %s", mk, HostRhythmNote());
    else if (it[i] == kItJourney) {
        const int v = JourneyPicked(), cur = JourneyCur();
        add(sel ? cWhite : cGray, sel, "%s %-24s < %s%s%s%s >", mk, "Journey:", v ? journey::Name(v) : "Current", !v && cur ? " (" : "",
            !v && cur ? journey::Name(cur) : "", !v && cur ? ")" : "");
    }
    else if (it[i] == kItFightAgainNow) add(sel ? cWhite : cGreen, sel, "%s %s", mk, NativeGateMission() ? "Fight again directly (faster)" : "Fight again");
    else if (it[i] == kItFightAgain) add(sel ? cWhite : cGreen, sel, "%s %s", mk,
        NativeGateMission() ? "Fight again after visiting the shrine (saves first)" : "Fight again (reloads the mission, same fight)");
    else return false;
    return true;
}
// UiFillRowNavTools tail (M12m #161328: split out verbatim, same order): settings / list / replay / plain action rows; false = none
static bool UiFillRowNavAct(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItSettings) add(sel ? cWhite : cGray, sel, "%s Advanced   >", mk);
    else if (it[i] == kItNoBossList || it[i] == kItNoBossListFix) add(sel ? cWhite : it[i] == kItNoBossList ? cOrange : cGray, sel, "%s %s", mk, n3cat::kNoListRow[it[i] - kItNoBossList]);
    else if (it[i] == kItListFilter) add(sel ? cWhite : cGray, sel, "%s Filter: < %s >", mk, ListFilterLabel());
    else if (it[i] == kItBrowse) add(sel ? cWhite : cGray, sel, "%s Browse bosses   >", mk);
    else if (it[i] == kItPractice) add(sel ? cWhite : cGray, sel, "%s Yamagata mission replay   >", mk);
    else if (it[i] == kItPracticeStart) add(sel ? cWhite : cGray, sel, "%s Replay from the boss shrine", mk);
    else if (it[i] == kItPracticeReturn) add(sel ? cWhite : PracticeOwned() ? cGray : cDim, sel, "%s End mission replay", mk);
    else if (it[i] == kItBack) add(sel ? cWhite : cGray, sel, "%s Back", mk);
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
    if (it[i] == kItRootRematch) add(sel ? cWhite : cGray, sel, "%s Single Boss Rematch   >", mk);
    else if (it[i] == kItLeaveArena) add(sel ? cWhite : cGreen, sel, "%s %s", mk, n3cat::kLeaveArenaRow);
    else return UiFillRowNavTools(add, it, i, sel, mk);
    return true;
}
const char* ReachPlace(int row) { const rcore::Reach w = Rows()[(size_t)row].reach; return w == rcore::kReachCarnage ? "Fight now (a real Carnage floor)" : w == rcore::kReachField ? "Fight now (his own place)" : "Fight now (another boss's arena)"; }
// UiFillRow: per-boss action rows and the boss list rows (last in the chain)
static void UiFillRowList(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] >= kItShrine) {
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
        else if (GateStartNow(srow)) add(sel ? cWhite : c, sel, "%s    Before the boss gate   (walk in to start the fight)", mk);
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
        if (why) add(sel ? cWhite : cDim, sel, "%s    Fight now - %s", mk, why);
        else add(sel ? cWhite : cGreen, sel, "%s    %s", mk,
                 (size_t)row < Rows().size() && Rows()[(size_t)row].lesson ? "Fight now (lesson)" : ReachRow(row) ? ReachPlace(row) : "Fight now (boss arena)");
        }
    } else {
        const Row& r = Rows()[(size_t)it[i]];
        if (const char* dl = DlcLockForRow(it[i])) {
            add(sel ? cWhite : cDim, sel, "%s X %s", mk, rcore::DlcLockRowName(dl, r.name));
            return;
        }
        const char* routeWhy = CanMatchArena(it[i]);
        const char* status = r.warning[0] ? "Known bug" : r.lesson ? "Lesson" : r.route == rcore::kE ? "" : !routeWhy ? "Fight now" : "Unavailable";
        const uint32_t c = r.warning[0] ? cOrange : !routeWhy ? cGreen : cDim;
        // human #78402: a scroll row is its own full label; the boss columns cut the enemy name and add 'Waves unverified'.
        if (Pages().page != uActions && rcore::WavesRow(r)) { add(sel ? cWhite : cGreen, sel, "%s %s%s", mk, FavMark(it[i]), r.name); return; }
        if (Pages().page == uActions) add(sel ? cWhite : c, sel, "%s Replay mission: %s   %s %s", mk, r.name, rcore::RouteName(r.route), r.Verified() ? "" : "unverified");
        else
            add(sel ? cWhite : c, sel, "%s %s%-40.40s %-10.10s %-11.11s %-14.14s %s", mk, FavMark(it[i]), r.name, r.region, status, ReachRow(it[i]) ? r.reach == rcore::kReachCarnage ? "Carnage" : "no mission" : rcore::RouteName(r.route),
                r.route == rcore::kX ? "" : r.Verified() ? "" : "unverified");
    }
}
}  // namespace
void UiFillRow(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    char bvText[sizeof(UiRow::text)]; uint32_t bvColor = cGray;  // user #14320
    if (SubRowText(it[i], sel, mk, bvText, sizeof bvText, &bvColor)) { add(bvColor, sel, "%s", bvText); return; }  // human #58117
    if (UiFillRowRules(add, it, i, sel, mk)) return;
    if (UiFillRowNav(add, it, i, sel, mk)) return;
    UiFillRowList(add, it, i, sel, mk);
}
namespace {
// ---- UiFillFooter chain parts (M12 #159740: split out of UiFillFooter, same order, same text) ----
// UiFillFooterPages helpers (split #162669)
static __forceinline bool UiFooterPagesSetting(char* footer, size_t nf, int item) {
    if (item <= kItSettingBase) {
        const auto& d = kConfigSettings[kItSettingBase - item];
        const bool live = brmenu::LiveOf(d.section, d.key) != brmenu::kLiveNone;  // B8: live rows never say "restart"
        snprintf(footer, nf, "%s %s", live ? brmenu::LiveHelp() : d.help,
            d.kind == setting_ui::Kind::Manual ? "Edit in the settings file." : ConfigSaveState() == 3 ? "Auto-save failed; the next change retries." :
            live ? "Applies immediately and saves automatically." : "Saves automatically; takes effect after restarting the game.");
    }
    else return false;
    return true;
}
// UiFillFooter: page-open rows, the selected move, settings; false = not one of these items
static bool UiFillFooterPages(char* footer, size_t nf, int item) {
    if (item == kItRootRematch) {
        snprintf(footer, nf, "Fight one boss in its arena, or start at its shrine.");
    } else if (item == kItLeaveArena) {
        snprintf(footer, nf, "%s", n3cat::kLeaveArenaHelp);
    } else if (item == kItNoBossList || item == kItNoBossListFix) {
        snprintf(footer, nf, "%s", n3cat::kNoListHelp);
    } else if (item == kItSettings) {
        snprintf(footer, nf, "Rarely needed settings. Every change is saved at once; a row that needs a restart says so.");
    } else return UiFooterPagesSetting(footer, nf, item);
    return true;
}
// UiFillFooter: the menu message, then rule / gate rows; false = not one of these items
static bool UiFillFooterRules(char* footer, size_t nf, int item) {
    if (MenuMsg()[0]) snprintf(footer, nf, "%s", MenuMsg());
    else if (item == kItPractice || Pages().page == uPractice) snprintf(footer, nf, "Normal rewards, drops and progression apply. Walk to the arena; death uses the native retry. No automatic restart. A selects / B back.");
    else if (item <= kItGroupBase) snprintf(footer, nf, "Every change is saved at once; a row that needs a restart says so.");
    else if (item == kItListFilter && ListCycleNow().Kind(ListStopRef()) == 6) snprintf(footer, nf, "Not recently confirmed: no recorded working live entry for this boss on its current path. Not your beaten / unbeaten progress.");
    else if (item == kItListFilter) snprintf(footer, nf, "List: %s. A / Left / Right cycles All, Multi, each era, Dojos, Not recently confirmed, Scrolls, and Favorites. Right on a row marks a favorite, Left unmarks it.", ListFilterLabel());
    else if (item == kItBrowse) snprintf(footer, nf, "Choose a boss: Fight now in its arena, or start at its shrine. Beaten and unbeaten bosses use the same guarded route.");
    else if (item == kItBack) snprintf(footer, nf, "Return one level. B cancels a confirmation first; B at the root closes.");
    else if (item == kItReturnHome && WavesGateNow()) snprintf(footer, nf, "Leaves the Picture Scroll for the shrine.");
    else if (item == kItReturnHome && NativeGateMission()) snprintf(footer, nf, "Return to where you were before this fight.");
    else if (item == kItReturnHome) snprintf(footer, nf, "%s", n3cat::kReturnHelp);
    else if (item == kItLevelSync) snprintf(footer, nf, "Level Sync Off or On is written before the mission load. It does not change a fight that is already loaded. Saved.");
    else if (item == kItGateStart) snprintf(footer, nf, "ON: the row above puts you 3 m before the gate instead of at the shrine. Walk in and the fight starts as in the game. Beaten bosses only. Saved.");
    else if (item == kItTier) snprintf(footer, nf, "%s", HostTierHelp());
    else if (item == kItRhythm) snprintf(footer, nf, "%s", HostRhythmHelp());
    else if (item == kItJourney) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "The Journey the fight runs on. Only Journeys this save has unlocked, started outside a mission. A mission you have not cleared on that Journey never counts as cleared. Not saved.");
    else if (item == kItFightAgainNow && !NativeGateMission()) snprintf(footer, nf, "The same boss again, right here. B / Close: stay.");
    else if (item == kItFightAgainNow) snprintf(footer, nf, "Reloads this fight straight away. The game saves your loot only when you leave: use the shrine row or Return now and then. B / Close keeps you at the gate.");
    else if (item == kItFightAgain && NativeGateMission()) snprintf(footer, nf, "Goes back to the shrine, where the game saves, then starts the same fight. Slower. B / Close keeps you at the gate.");
    else if (item == kItFightAgain) snprintf(footer, nf, "Leaves and reloads the mission, then starts the same fight. B / Close keeps you at the gate.");
    else return false;
    return true;
}
// UiFillFooter: per-boss action rows and the boss list (last in the chain)
// UiFillFooterList helpers (split #164464)
static __forceinline void UfRowList(char* footer, size_t nf, int item, int n) {
        const Row& r = Rows()[(size_t)item];
        if ((Pages().page == uBosses || Pages().page == uRematch) && r.lesson) snprintf(footer, nf, "%s", kLessonLine);
        else if ((Pages().page == uBosses || Pages().page == uRematch) && r.route == rcore::kE)
            snprintf(footer, nf, "%s: A opens the wave fight. Not a boss. PgUp/PgDn skips ten rows. LB/RB switches tab. Right: favorite / Left: unfavorite.", r.name);
        else if ((Pages().page == uBosses || Pages().page == uRematch) && r.route == rcore::kX) snprintf(footer, nf, "%s: %s A opens boss actions. Right: favorite / Left: unfavorite.", r.name, r.reason);
        else if (Pages().page == uBosses || Pages().page == uRematch) snprintf(footer, nf, "%s: A opens boss actions. Boss %d of %d. PgUp/PgDn skips ten rows. LB/RB switches tab. Right: favorite / Left: unfavorite.", r.name, MenuSel() + 1, n - 1);
        if (Pages().page == uBosses || Pages().page == uRematch) WarnFooter(footer, nf, item);
        else if (r.route == rcore::kX) snprintf(footer, nf, "No route: %s", r.reason);
        else snprintf(footer, nf, "%s - %s%s. A start, B back.", r.mission[0] ? r.mission : r.name, rcore::RouteName(r.route),
                      r.placement ? "" : "");
}
static void UiFillFooterList(char* footer, size_t nf, int item, int n) {
    if (item >= kItShrine) {
        const Row& r = Rows()[(size_t)(item - kItShrine)];
        const char* why = CanShrine(item - kItShrine);
        if (why) snprintf(footer, nf, "%s. B back.", why);
        else if (GateStartNow(item - kItShrine)) snprintf(footer, nf, "%s: starts the mission and puts you 3 m before the gate. Walk in to start the fight. A start, B back.", r.mission[0] ? r.mission : r.name);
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
        else if (why) snprintf(footer, nf, "%s. B: back.", why);
        else if (Rows()[(size_t)row].reach == rcore::kReachCarnage) snprintf(footer, nf, "%s The way home is the game's own. A: start / B: back.", Rows()[(size_t)row].reason);
        else if (ReachRow(row)) snprintf(footer, nf, "%s No mission belongs to this boss. The game saves first. A: start / B: back.", Rows()[(size_t)row].reason);
        else snprintf(footer, nf, "Fight this boss in its arena, beaten or unbeaten. Solo and progress guards apply. A: start / B: back.");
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
    const int item = n ? it[MenuSel()] : kItOpen;
    const char* dlcFoot = DlcLockForItem(item);
    if (dlcFoot) snprintf(footer, nf, "%s", dlcFoot);
    else if (item >= N3_RESET_ROW) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : N3ResetHelp(HostReset(), item - N3_RESET_ROW));
    else if (item == kItStagedStart) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : "Full climb plays every staged wave in order. Final wave requests only the last one and sets that boss's health to the script's pre-final fraction for this session. Nothing is written to the save.");
    else if (const char* sbf = SubFooter(item)) snprintf(footer, nf, "%s", MenuMsg()[0] ? MenuMsg() : sbf);  // TASK #137249
    else if (!UiFillFooterPages(footer, nf, item) && !UiFillFooterRules(footer, nf, item))
        UiFillFooterList(footer, nf, item, n);
}
}  // namespace rematch
}  // namespace addon
