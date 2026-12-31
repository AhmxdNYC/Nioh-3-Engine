// Boss Rush menu: its own top tab in the mod menu (pages uRush / uRushEdit / uRushAdd / uRushMods ...), drawn by Nioh3BossRush.dll
// through its Page Provider "page.BossRush" (bossrush_provider.h). Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush, after
// bossrush_page.h (ItemAdd, the page trail, favorites, list filter) and before bossrush_page_ui.h.
// Pages: uRush (start / preset / arena / HUD on + position / Rush modifiers: difficulty + a link to Boss Matches' death and loot rules / the run's bosses / running
// splits / last result), uRushEdit (the custom list: Left / Right moves a boss, A removes it, add / copy a preset / clear), uRushAdd (every
// Fight now boss of the catalogue, A adds or removes), uRushMods (the difficulty values; changing one makes it Custom), uRushPresets (every
// preset, grouped: A picks it), uRushArenas (every arena of Training's arena list, laid out as 'Training - Choose an arena': its list filter,
// one A-Z run, favorites first, Right / Left marks a favorite (common/list_pick_calc.h); A picks the run's arena), uRushRecords
// (every saved record, bossrush/bossrush_records.h: normal ones, then the assisted ones apart), uRushHud (the HUD: on / off, place, size).
// ORDER (user 12-24 "just order literally"): a page goes as it is used. The main action first (Start, or the run and End run), then what is chosen
// for it (bosses, difficulty, modifiers, cards, arena), then results, and the look (the HUD page) last.
#if BR_CARDS
#define BR_SPEED_ADDS "momentum and run cards add"
#define BR_CANCEL_WHEN ""
#else
#define BR_SPEED_ADDS "momentum adds"
#define BR_CANCEL_WHEN ""
#endif
#if BR_CARDS  // pages only Boss Rush has: the saved runs and their codes (bossrush/saved_menu.h)
bool OwnPage(int) { return false; }
void OwnRootItems(ItemAdd& add) { ShareRootItems(add); }
void OwnItems(ItemAdd&) {}
const char* OwnTitle(int) { return nullptr; }
const char* OwnGroup(int) { return nullptr; }
bool OwnRowText(int, bool, const char*, char*, size_t, uint32_t*) { return false; }
const char* OwnFooter(int) { return nullptr; }
bool OwnAct(int) { return false; }
bool OwnChange(int, int) { return false; }
#else
bool OwnPage(int p);
void OwnRootItems(ItemAdd& add);
void OwnItems(ItemAdd& add);
const char* OwnTitle(int p);
const char* OwnGroup(int item);
bool OwnRowText(int item, bool sel, const char* mk, char* out, size_t n, uint32_t* color);
const char* OwnFooter(int item);
bool OwnAct(int item);
bool OwnChange(int item, int dir);
#endif
constexpr int uRush = 980, uRushEdit = 981, uRushAdd = 982, uRushMods = 983, uRushPresets = 984, uRushArenas = 985, uRushRecords = 986, uRushHud = 988, uRushReturn = 989, uRushFight = 990, uRushLineup = 995;  // 987: run picks
constexpr int kItRushStart = 0xF5000, kItRushPreset = 0xF5001, kItRushHudPos = 0xF5002, kItRushHud = 0xF5003, kItRushEnd = 0xF5004,
              kItRushEdit = 0xF5005, kItRushNow = 0xF5006, kItRushSummary = 0xF5007, kItRushClear = 0xF5008, kItRushAddOpen = 0xF5009,
              kItRushCopy = 0xF500A, kItRushClearList = 0xF500B, kItRushRoot = 0xF500C,
              kItRushDiff = 0xF500D, kItRushModsOpen = 0xF500E, kItRushArenaBoss = 0xF5010, kItRushRecord = 0xF5011, kItRushMode = 0xF5012,
              kItRushHudX = 0xF5013, kItRushHudY = 0xF5014, kItRushHudScale = 0xF5015, kItRushKiColors = 0xF5016,  // test11: the HUD place / size (Style Meter's rows)  // 0xF500F: the removed Arena mode row  // kItRushRoot: the standalone (F7) menu's first page
              kItRushReturn = 0xF5018, kItRushNoList = 0xF5019, kItRushNoListFix = 0xF501A, kItRushHudOpen = 0xF501B, kItRushAgain = 0xF501C, kItRushFight = 0xF501D, kItRushRhythm = 0xF501E, kItRushLineupOpen = 0xF501F;  // NoList: two rows in place of the bosses while the Bosses tool is missing
constexpr int kItRushEntry = 0xF5100;   // + list index (the run's bosses before a start)
constexpr int kItRushEdEntry = 0xF5200; // + custom list index (editor)
constexpr int kItRushSplit = 0xF5300;   // + run entry index (running / last result)
constexpr int kItRushPick = 0xF5400;    // + catalogue row (add page)
constexpr int kItRushMod = 0xF5800;     // + brush::ModField (difficulty sliders page)
constexpr int kItRushPresetPick = 0xF5900;  // + brush::Preset (preset picker page)
constexpr int kItRushArenaFirst = 0xF5A00;  // the arena picker's "First boss's arena" row
constexpr int kItRushRecRow = 0xF5B00;      // + record index (records page)
constexpr int kItRushArenaPick = 0xF6000;   // + catalogue row (arena picker page)
constexpr int kItRushLast = kItRushArenaPick + kMaxRows;
static_assert(kItRushPick + kMaxRows <= 0xF5800, "Boss Rush add rows stay inside their range");
static_assert(kItRushMod + brush::kModCount <= kItRushPresetPick && kItRushPresetPick + brush::kPresetCount <= kItRushArenaFirst, "Boss Rush rows overlap");
static_assert(kItRushArenaPick + kMaxRows <= 0x100000, "Boss Rush arena rows stay below the next item block");
static_assert(brush::kMaxEntries <= 0x100, "Boss Rush list rows stay inside their range");
static_assert(kItRushRecRow + brush::kRecMax <= kItRushArenaPick, "Boss Rush record rows stay inside their range");
bool IsRushPage(int p) { return p == uRush || p == uRushEdit || p == uRushAdd || p == uRushMods || p == uRushPresets || p == uRushArenas || p == uRushRecords || p == uRushPicks || p == uRushHud || p == uRushReturn || p == uRushFight || p == uRushLineup || OwnPage(p); }
// the page every mode has (common/fight_options.h). Its rules count from the next moment on, also in a run
bool RushGearSet(int on) { return N3_SVC_HAS(g_trips, N3TripsApi, set_setting) && g_trips->set_setting(N3TRIPS_SET_KEEP_GEAR, on) != 0; }
fightopt::Set RushFightSet() {
    return {g_bosses, N3_SVC_HAS(g_trips, N3TripsApi, set_setting) ? g_trips->setting(N3TRIPS_SET_KEEP_GEAR) : -1, &RushGearSet, true, false};
}
bool IsRushItem(int item) { return (item >= kItRushStart && item < kItRushLast) || fightopt::Is(item); }
bool RushChange(int item, int dir);
// The arena picker is laid out as Training's arena list: the list filter stop and the favourites.
bool RushArenaListPage() { return g_uiPages.page == uRushArenas; }
int RushArenaRowOfItem(int item) {
    if (g_uiPages.page != uRushArenas || item < kItRushArenaPick || item >= kItRushArenaPick + kMaxRows) return -1;
    const int row = item - kItRushArenaPick;
    return (size_t)row < g_rows.size() ? row : -1;
}
// the picker's arena items (kItRushArenaPick + row), Training's list order (common/list_pick_calc.h): A-Z, favorites first. filtered: the
// list filter's current stop (the picker page); else every arena (the Run arena row's Left / Right).
std::vector<int> RushArenaPickItems(bool filtered) {
    if (filtered) EnsureListCycle();
    return rcore::ArenaPickItems(g_rows, g_listCycle, filtered ? ListStopRef() : 0, kItRushArenaPick, brush::ArenaListRow,
                                 [](size_t i) { return FavHas(g_rows[i].id); }, rcore::RosterMembers);
}
// Rule 13 (coordinator 12-20): Boss Rush links to no other mod. Boss Matches' death and loot rules and level sync are Boss Matches' own
// (its tab); Player can't die is Training's. The rush page has none of them, not even a link row.


// B8 (audit M11): nullptr = the rush move cancelling (decide frame + cancel lock) works this session, else why not. The Combat tool's
// move_cancel_state (1 its decide-frame hook is in or can go in, 0 its sites differ on this game version; older Combat: -1).
bool IsRushCancelField(int f) { return f == brush::kMRecovery || f == brush::kMCancelChance || f == brush::kMCancelCd || f == brush::kMTwice || f == brush::kMInside; }
// nullptr = the Combat tool plays the values of ModFeel, else why not
const char* RushFeelWhy() { return !g_combat ? NeedCombat() : g_combat->caps_now && (g_combat->caps_now() & N3CB_CAP_FEEL) ? nullptr : "needs a newer Combat tool"; }
const char* RushCancelWhy() {
    if (!g_combat) return NeedCombat();
    if (!g_combat->move_cancel_state) return nullptr;
    const int v = g_combat->move_cancel_state();
    return v > 0 ? nullptr : v < 0 ? "needs a newer Combat tool (Mods\\Tools\\Combat)" : "move cancelling is not available on this game version";
}
// B8 (audit M24): the difficulty runs stock without the Combat tool: say why
const char* RushStockWhy() {
    static char w[112];
    snprintf(w, sizeof w, "   (%s: runs stock)", NeedCombat());
    return w;
}

// ---- menu: items ----
bool IsNoListRow(int item) { return item == kItRushNoList || item == kItRushNoListFix; }
void NoListItems(ItemAdd& add) { if (g_rows.empty()) { add(kItRushNoList); add(kItRushNoListFix); } }
bool RushItems(ItemAdd& add) {
    const int p = g_uiPages.page;
    if (!IsRushPage(p)) return false;
    RushLoad();
    if (p == uRushPicks) PicksItems(add);
    else if (OwnPage(p)) OwnItems(add);
    else if (p == uRushFight) fightopt::Rows(RushFightSet(), add);
    else if (p == uRushReturn) {  // the Return object after a run (bossrush_gate.h)
        if (g_rushScene.open) add(kItRushAgain);
        add(kItRushReturn);
    }
    else if (p == uRush) {
        PicksOpenItems(add);  // a pick waits: take a card here too
        if (!g_rush.Active()) PlayRootItems(add);  // Roguelike: how to play
        if (g_rush.Active()) {
            add(kItRushNow);  // what is on, then End run (asks first)
            add(kItRushEnd);
        } else {
            add(kItRushStart);
            if (n3cat::CanReturn(ReturnInfo())) add(kItRushReturn);  // still in the last run's arena; a running run has End run
            add(kItRushPreset);
            if (!g_rows.empty()) add(kItRushLineupOpen);
            add(kItRushEdit);
            OwnRootItems(add);
        }
        add(kItRushDiff);
        add(kItRushRhythm);  // Roguelike: on / off; Boss Rush: only a line that says it is a beta
        if (RushRhythm()) add(kItRushMode);  // test11 Modifiers (user 02:22)
        add(kItRushModsOpen);
        add(kItRushFight);  // how he dies, his loot, your help: the page every mode has
        PicksRootItems(add);
        add(kItRushArenaBoss);
        add(kItRushRecord);
        if (g_rush.Active() || g_rush.phase == brush::kDone) {
            if (!g_rush.Active()) add(kItRushSummary);
            for (int i = 0; i < g_rush.Total(); ++i) add(kItRushSplit + i);
            if (!g_rush.Active()) add(kItRushClear);
        }
        if (!g_rush.Active()) NoListItems(add);
        add(kItRushHudOpen);
    } else if (p == uRushLineup) {
        NoListItems(add);
        const auto ids = RushListIds(g_rushCfg.preset);
        for (int i = 0; i < (int)ids.size() && i < brush::kMaxEntries; ++i) add(kItRushEntry + i);
    } else if (p == uRushHud) {
        add(kItRushHud);
        add(kItRushHudX); add(kItRushHudY); add(kItRushHudScale);  // test11 (user 02:28): movable / sizable like the Style Meter display
    } else if (p == uRushRecords) {
        const int n = RushRecCount();
        for (int pass = 0; pass < 4; ++pass)  // the normal records, then the assisted ones; in each One boss (Boss Rush only), then the runs
            for (int i = 0; i < n && i < brush::kRecMax; ++i) { brush::RushRec r; if (RushRecAt(i, &r) && r.assisted == (pass >= 2) && brush::RecIsOne(r.key) == !(pass & 1)) add(kItRushRecRow + i); }
    } else if (p == uRushPresets) {
        for (int q = 0; q < brush::kPresetCount; ++q) add(kItRushPresetPick + q);  // enum order = group order
    } else if (p == uRushArenas) {  // as 'Training - Choose an arena' (rematch.cpp ItemsPageTraining)
        add(kItListFilter);
        add(kItRushArenaFirst);
        NoListItems(add);
        for (int it : RushArenaPickItems(true)) add(it);
    } else if (p == uRushMods) {
        add(kItRushDiff);
        if (RushRhythm()) add(kItRushMode);
        const bool cancelOk = !RushCancelWhy();  // B8 (audit M11): rows that would do nothing are not listed (the Difficulty row says why)
        for (int i = 0; i < brush::kModRows; ++i)
            if (RushFieldUsed(brush::ModPageOrder(i)) && (cancelOk || !IsRushCancelField(brush::ModPageOrder(i)))) add(kItRushMod + brush::ModPageOrder(i));  // test12: the cancel lock first
        if (RushRhythm()) add(kItRushKiColors);  // test12: the boss Ki bar colours on / off (B8: Boss Rush's own setting; Training draws them). Only a look: last
    } else if (p == uRushEdit) {
        add(kItRushAddOpen);  // not a boss under the cursor when the page opens: A on a boss removes it
        add(kItRushCopy);
        for (int i = 0; i < (int)g_rushCfg.custom.size(); ++i) add(kItRushEdEntry + i);
        if (!g_rushCfg.custom.empty()) add(kItRushClearList);
    } else {
        NoListItems(add);
        for (size_t i = 0; i < g_rows.size() && (int)i < kMaxRows; ++i) {
            const Row& r = g_rows[i];
            if ((r.route == rcore::kR || r.route == rcore::kH || r.route == rcore::kD) && r.missionId && r.fightStart) add(kItRushPick + (int)i);
        }
    }
    add(kItBack);
    return true;
}
void RushSelect(int item) {  // the cursor on that row of the page; not there: Start, else the first row
    static int it[kMaxRows + 64];
    ItemAdd add{it, kMaxRows + 64, 0};
    RushItems(add);
    g_sel = 0;
    for (int i = 0; i < add.n; ++i) if (it[i] == kItRushStart) g_sel = i;
    for (int i = 0; i < add.n; ++i) if (it[i] == item) g_sel = i;
}
const char* RushTitle(int p) {  // the page's own name only: with "Boss Rush - " before it the menu cut it off
    if (const char* t = OwnTitle(p)) return t;
    return p == uRush ? BR_TITLE : p == uRushEdit ? "Custom run" : p == uRushAdd ? "Add a boss" : p == uRushMods ? "Difficulty Tuning"
         : p == uRushPresets ? "Boss Lineup" : p == uRushArenas ? "Choose Arena" : p == uRushRecords ? "Records" : p == uRushPicks ? "Cards and run code" : p == uRushHud ? "HUD" : p == uRushFight ? "Fight options" : p == uRushReturn ? "Return" : p == uRushLineup ? "Bosses in this run" : nullptr;
}
const char* RushGroup(int item) {
    const int p = g_uiPages.page;
    if (item >= N3_RESET_ROW) return "Defaults";
    if (const char* g = PicksGroup(item)) return g;
    if (const char* g = OwnGroup(item)) return g;
    if (p == uRush && (item == kItRushDiff || item == kItRushRhythm || item == kItRushMode || item == kItRushModsOpen || item == kItRushFight)) return "Difficulty & Rules";
    if (p == uRushFight) return fightopt::Group(RushFightSet(), item);
    if (p == uRushMods) {
        const int f = item - kItRushMod;
        return item == kItRushDiff || item == kItRushMode ? "Difficulty Preset"
             : item == kItRushKiColors ? "Visuals" : brush::ModGroup(f);
    }
    if (p == uRushRecords) {
        brush::RushRec r;
        const bool ok = RushRecAt(item - kItRushRecRow, &r), one = ok && brush::RecIsOne(r.key);
        if (one) return r.assisted ? "Single Boss (Assisted)" : "Single Boss";
        return ok && r.assisted ? "Assisted Runs" : "Records";
    }
    if (p == uRush) {
        if (item == kItRushNow || item == kItRushEnd) return "Run in progress";
        if (item == kItRushRecord) return "Records";
        if (item == kItRushStart || item == kItRushReturn || item == kItRushPreset || item == kItRushLineupOpen || item == kItRushEdit) return "The run";  // one header: Start and the run picked for it are seen together
        if (item == kItRushArenaBoss) return "Arena";
        if (item == kItRushHudOpen) return "Display";
        if (IsNoListRow(item)) return "Bosses in this run";
        if (item == kItRushSummary || item == kItRushClear || (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries))
            return g_rush.Active() ? "Bosses" : "Last run";
    }
    if (p == uRushLineup) return "Bosses in this run";
    if (p == uRushPresets && item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) return brush::PresetGroup(item - kItRushPresetPick);
    if (p == uRushArenas) {
        if (item == kItRushArenaFirst) return "No fixed arena";
        if (IsNoListRow(item) || (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows)) return "Arenas";
        return nullptr;  // the list filter row
    }
    if (p == uRushEdit) return item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries ? "Custom Run Order" : item == kItRushClearList ? "Clear" : "Edit";
    if (p == uRushAdd) return "Available Bosses";
    return nullptr;
}
bool RushRowText(int item, bool sel, const char* mk, char* out, size_t n, uint32_t* color) {
    if (!IsRushItem(item)) return false;
    RushLoad();
    if (bool dim; fightopt::Text(RushFightSet(), item, mk, out, n, &dim)) { *color = sel ? cWhite : dim ? cDim : cGray; return true; }
    if (PicksRowText(item, sel, mk, out, n, color) || OwnRowText(item, sel, mk, out, n, color)) return true;
    const uint64_t now = Ms();
    char a[24], b[24];
    uint32_t c = sel ? cWhite : cGray;
    const brush::Run& r = g_rush;
    if (IsNoListRow(item)) {
        snprintf(out, n, "%s %s", mk, n3cat::kNoListRow[item - kItRushNoList]);
        c = sel ? cWhite : item == kItRushNoList ? cOrange : cGray;
    } else if (item == kItRushStart && g_rows.empty()) {
        snprintf(out, n, "%s Start: %s   (needs the Bosses tool)", mk, brush::PresetName(g_rushCfg.preset));
        c = sel ? cWhite : cDim;
    } else if (item == kItRushStart && g_startWait.On()) {
        snprintf(out, n, "%s Start: waiting for arenas to load (%d s)", mk, g_startWait.Left(Ms()));
        c = sel ? cWhite : cYellow;
    } else if (item == kItRushStart) {
        const auto ids = RushListIds(g_rushCfg.preset);
        snprintf(out, n, "%s Start: %s (%d boss%s)", mk, brush::PresetName(g_rushCfg.preset), (int)ids.size(), ids.size() == 1 ? "" : "es");
        c = sel ? cWhite : cGreen;
    } else if (item == kItRushPreset) snprintf(out, n, "%s Boss Lineup: < %s >   >", mk, brush::PresetName(g_rushCfg.preset));
    else if (item == kItRushLineupOpen) {
        const auto ids = RushListIds(g_rushCfg.preset);
        snprintf(out, n, "%s View bosses in this run (%d)   >", mk, (int)ids.size());
    }
    else if (item == kItRushArenaBoss) {
        const std::string& pk = g_rushCfg.arenaBoss;
        const int ar = pk == brush::kArenaFirstBoss && !RushActsOn() ? -1 : pk.empty() || RushActsOn() ? RushDefaultArenaRowCached() : RushRowById(pk);
        const char* w = ar >= 0 ? RushArenaPickWhy(ar) : nullptr;
        const char* why = RushNoRunWhy();  // B8 (audit M24): the real reason
        if (!why) why = pk != brush::kArenaFirstBoss && ar < 0 ? (pk.empty() ? "no arena can be reached" : "not in the catalogue") : w ? "no trip there now" : nullptr;
        const char* name = RushArenaPickName(pk);
        char need[96] = "";
        if (why && strcmp(why, name)) snprintf(need, sizeof need, "   (%s)", why);  // the name itself says "still loading" then
        snprintf(out, n, "%s Arena: < %.48s%s >%s   >", mk, name, pk.empty() && ar >= 0 ? " (default)" : "", need);
    }
    else if (item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) {
        const int q = item - kItRushPresetPick;
        const int cnt = (int)RushListIds(q).size();
        snprintf(out, n, "%s %s %-26s %3d boss%s%s", mk, q == g_rushCfg.preset ? "(*)" : "   ", brush::PresetName(q), cnt, cnt == 1 ? "" : "es",
                 brush::PresetRandom(q) ? "  (random)" : "");
        c = sel ? cWhite : q == g_rushCfg.preset ? cGreen : cnt ? cGray : cDim;
    } else if (item == kItRushArenaFirst) {
        const bool on = RushActsOn() || g_rushCfg.arenaBoss == brush::kArenaFirstBoss;
        snprintf(out, n, "%s %s %s", mk, on ? "(*)" : "   ", BR_CARDS ? "A new arena for each boss" : "First boss's arena (its own Fight now, then the others there)");
        c = sel ? cWhite : on ? cGreen : cGray;
    } else if (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows) {
        const int row = item - kItRushArenaPick;
        if (row < 0 || (size_t)row >= g_rows.size()) snprintf(out, n, "%s ?", mk);
        else if (const char* dl = DlcLockForRow(row)) { snprintf(out, n, "%s X %s", mk, rcore::DlcLockRowName(dl, g_rows[(size_t)row].name)); c = sel ? cWhite : cDim; }  // as Training's list
        else {  // Training's / Boss Matches' list row: favorite mark, name, region, status (rematch.cpp UiFillRowList)
            const Row& ar = g_rows[(size_t)row];
            const bool on = g_rushCfg.arenaBoss == ar.id || (g_rushCfg.arenaBoss.empty() && !RushActsOn() && row == RushDefaultArenaRowCached());
            const brush::TripKind k = RushTripKind(row);
            const char* how = k == brush::kTripNoBoss ? "Arena ready (no boss there)" : k == brush::kTripTravel ? "Arena ready (arena trip)" : nullptr;
            const char* why = how ? nullptr : RushTrainTripWhy(row);
            snprintf(out, n, "%s %s %s%-40.40s %-10.10s %.46s", mk, on ? "(*)" : "   ", FavMark(row), ar.name, ar.region, how ? how : why ? why : "");
            c = sel ? cWhite : on ? cYellow : how ? cGreen : cDim;
        }
    }
    else if (item == kItRushDiff) {
        const brush::Mods& dm = g_rushCfg.mods;  // test12: the tier's cancel lock at a glance (Difficulty values page: editable, makes it Custom)
        char lock[80] = "";
        const char* cancelWhy = dm.v[brush::kMRecovery] != 100 ? RushCancelWhy() : nullptr;  // B8 (audit M11)
        if (!RushRhythm()) {}
        else if (cancelWhy) snprintf(lock, sizeof lock, "   no move cancelling: %.30s", cancelWhy);
        else if (dm.v[brush::kMRecovery] != 100) snprintf(lock, sizeof lock, "   cancel lock %d %% / %d.%d s", dm.v[brush::kMCancelChance], dm.v[brush::kMCancelCd] / 1000, dm.v[brush::kMCancelCd] % 1000 / 100);
        snprintf(out, n, "%s Difficulty: < %s >%s%s", mk, brush::DiffName(g_rushCfg.difficulty), lock, RushModsSupported() || g_rushCfg.difficulty == brush::kDiffDefault ? "" : RushStockWhy());
        c = sel ? cWhite : g_rushCfg.difficulty == brush::kDiffDefault ? cGray : cOrange;
    } else if (item == kItRushRhythm) {
        if (BR_CARDS) { const bool on = RushRhythmWant(); snprintf(out, n, "%s %s: %s", mk, rhythm::kName, on ? "ON" : "OFF"); c = sel ? cWhite : on ? cOrange : cGray; }
        else { snprintf(out, n, "%s %s", mk, rhythm::kNote); c = sel ? cWhite : cDim; }
    } else if (item == kItRushKiColors) {
        const int on = RushKiColorsWant(), tr = RushKiColorsGet();
        char need[96] = "";
        if (tr < 0) snprintf(need, sizeof need, "   (%s)", NeedCombat());  // the Combat tool draws them
        snprintf(out, n, "%s Color-Coded Boss Ki Bar: %s%s", mk, on ? "ON" : "OFF", need);
        c = sel ? cWhite : tr < 0 ? cDim : on > 0 ? cGreen : cGray;
    } else if (item == kItRushMode) {
        snprintf(out, n, "%s Modifiers: < %s >", mk, brush::ModeName(g_rushCfg.mode));
        c = sel ? cWhite : g_rushCfg.mode == brush::kModeMixed ? cGray : cOrange;
    } else if (item == kItRushModsOpen) snprintf(out, n, "%s Difficulty Tuning (%s)   >", mk, brush::DiffName(g_rushCfg.difficulty));
    else if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        const int f = item - kItRushMod;
        const brush::ModSpec& m = brush::ModInfo(f);
        if (f == brush::kMBaseSpd && !RushRhythm()) snprintf(out, n, "%s %s: < %d %% >", mk, m.label, RushSteadySpeed());
        else snprintf(out, n, m.lo == m.hi ? "%s %s: %s (fixed)" : "%s %s: < %s >", mk, m.label, brush::ModText(g_rushCfg.mods, f).c_str());
        if (IsRushCancelField(f) || brush::ModFeel(f))
            if (const char* why = IsRushCancelField(f) && RushCancelWhy() ? RushCancelWhy() : brush::ModFeel(f) ? RushFeelWhy() : nullptr) {  // B8 (audit M11): move cancelling runs in Enemy AI: without it these rows do nothing
                const size_t l = strlen(out);
                snprintf(out + l, l < n ? n - l : 0, "   (%s: no effect)", why);
                if (color) *color = sel ? cWhite : cDim;
                return true;
            }
        if (const char* why = brush::ModIdle(g_rushCfg.mods, f)) {
            const size_t l = strlen(out);
            snprintf(out + l, l < n ? n - l : 0, "   (%s: no effect)", why);
            if (color) *color = sel ? cWhite : cDim;
            return true;
        }
    }
    else if (item == kItRushRecord) {
        brush::RushRec rec;
        if (RushRecFind(RushRecSelKey(), false, &rec)) { snprintf(out, n, "%s Record: %s   >", mk, brush::RecSummary(rec).c_str()); c = sel ? cWhite : rec.clears ? cYellow : cGray; }
        else snprintf(out, n, "%s Record: none yet   >", mk);
    } else if (item >= kItRushRecRow && item < kItRushRecRow + brush::kRecMax) {
        brush::RushRec rec;
        if (!RushRecAt(item - kItRushRecRow, &rec)) snprintf(out, n, "%s ?", mk);
        else {
            snprintf(out, n, "%s %-56.56s %s%s", mk, (brush::RecShown(rec.name) + (BR_CARDS && brush::RecRhythm(rec.key) ? std::string(", ") + rhythm::kShort : std::string())).c_str(), brush::RecSummary(rec).c_str(), brush::RecOld(rec.key) ? "   (older difficulty)" : "");
            c = sel ? cWhite : rec.assisted ? cDim : rec.clears ? cYellow : cGray;
        }
    }
    else if (item == kItRushRoot) snprintf(out, n, "%s " BR_NAME "%s   >", mk, g_rush.Active() ? " (running)" : "");
    else if (item == kItRushFight) snprintf(out, n, "%s %s   >", mk, fightopt::kTitle);
    else if (item == kItRushHudOpen) snprintf(out, n, "%s " BR_NAME " HUD: < %s >   >", mk, g_rushCfg.hud ? "ON" : "OFF");
    else if (item == kItRushHud) snprintf(out, n, "%s " BR_NAME " HUD: %s", mk, g_rushCfg.hud ? "ON" : "OFF");
    else if (item == kItRushHudPos) snprintf(out, n, "%s HUD position: < %s >", mk, brush::HudPosName(g_rushCfg.hudPos));
    else if (item == kItRushHudX || item == kItRushHudY) {
        char v[40]; brush::HudPlaceText(item == kItRushHudX ? RushPlace().x : RushPlace().y, item == kItRushHudX ? brush::kHudDefX : brush::kHudDefY, v, sizeof v);
        snprintf(out, n, "%s HUD %s: < %s >", mk, item == kItRushHudX ? "left/right" : "up/down", v);
    } else if (item == kItRushHudScale) snprintf(out, n, "%s HUD size: < %d %% >", mk, RushPlace().scale);
    else if (item == kItRushEdit) snprintf(out, n, "%s Edit custom run (%d boss%s)   >", mk, (int)g_rushCfg.custom.size(), g_rushCfg.custom.size() == 1 ? "" : "es");
    else if (item == kItRushNow) {
        const brush::Entry* e = r.Current();
        snprintf(out, n, "%s %s (%s) %d/%d  %s  %.40s", mk, r.label.c_str(), r.diff.c_str(), r.cur + 1, r.Total(), brush::TimeText(r.Elapsed(now), a, sizeof a), e ? e->name.c_str() : "");
        c = sel ? cWhite : cCyan;
    } else if (item == kItRushEnd) { snprintf(out, n, "%s End run", mk); c = sel ? cWhite : cOrange; }
    else if (item == kItRushSummary) {
        if (r.outcome == brush::kDiedEnd)
            snprintf(out, n, "%s %s (%s): %.100s  %s", mk, r.label.c_str(), r.diff.c_str(), r.why, brush::TimeText(r.Elapsed(now), a, sizeof a));
        else
            snprintf(out, n, "%s %s (%s): %s  %d/%d bosses  %s", mk, r.label.c_str(), r.diff.c_str(), brush::OutcomeText(r.outcome), r.Cleared(), r.Total(),
                     brush::TimeText(r.Elapsed(now), a, sizeof a));
        if (const char* nb = RushRecNote(); nb[0]) { const size_t k = strlen(out); snprintf(out + k, k < n ? n - k : 0, "  %s", nb); }
        c = sel ? cWhite : r.outcome == brush::kCleared ? cGreen : cOrange;
    } else if (item == kItRushClear) snprintf(out, n, "%s Clear last result", mk);
    else if (item == kItRushAgain) { snprintf(out, n, "%s Fight again", mk); c = sel ? cWhite : cGreen; }
    else if (item == kItRushReturn) {
        const int f = ReturnInfo();
        snprintf(out, n, "%s %s%s", mk, n3cat::kReturnRow, n3cat::ReturnTail(f));
        c = sel ? cWhite : n3cat::ReturnReady(f) ? cGreen : n3cat::CanReturn(f) ? cGray : cDim;
    }
    else if (item >= kItRushEntry && item < kItRushEntry + brush::kMaxEntries) {
        const auto ids = RushListIds(g_rushCfg.preset);
        const int i = item - kItRushEntry;
        const std::string id = i < (int)ids.size() ? ids[(size_t)i] : std::string();
        const char* why = RushIdWhy(id);
        snprintf(out, n, "%s %2d. %-40.40s %.48s", mk, i + 1, RushNameOf(id), why ? why : "ready");
        c = sel ? cWhite : why ? cDim : cGray;
    } else if (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries) {
        const int i = item - kItRushSplit;
        if (i >= r.Total()) { snprintf(out, n, "%s ?", mk); }
        else {
            const brush::Entry& e = r.e[(size_t)i];
            const char* d = e.deaths ? "  died" : "";
            if (e.cleared) { snprintf(out, n, "%s %2d. %-40.40s %s%s", mk, i + 1, e.name.c_str(), brush::TimeText(e.splitMs, a, sizeof a), d); c = sel ? cWhite : cGreen; }
            else if (r.Active() && i == r.cur) {
                char cd[24] = "next";
                if (const int secs = brush::NextInSecs(r, now)) snprintf(cd, sizeof cd, "next in %d", secs);
                const char* what = r.phase == brush::kQueued ? (g_rushWait[0] ? g_rushWait : cd) : r.phase == brush::kStarting ? "starting" : brush::TimeText(r.Segment(now), b, sizeof b);
                snprintf(out, n, "%s %2d. %-40.40s %.30s%s", mk, i + 1, e.name.c_str(), what, d);
                c = sel ? cWhite : cYellow;
            } else snprintf(out, n, "%s %2d. %-40.40s %s%s", mk, i + 1, e.name.c_str(), r.Active() ? "-" : "not reached", d);
        }
    } else if (item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries) {
        const int i = item - kItRushEdEntry;
        const std::string id = i < (int)g_rushCfg.custom.size() ? g_rushCfg.custom[(size_t)i] : std::string();
        const char* why = RushIdWhy(id);
        snprintf(out, n, "%s %2d. %-38.38s %s%s%s", mk, i + 1, RushNameOf(id), i > 0 ? "< " : "  ", why ? "(not ready)" : "move", i + 1 < (int)g_rushCfg.custom.size() ? " >" : "");
        c = sel ? cWhite : why ? cDim : cGray;
    } else if (item == kItRushAddOpen) snprintf(out, n, "%s Add a boss (%d/%d)   >", mk, (int)g_rushCfg.custom.size(), brush::kMaxEntries);
    else if (item == kItRushCopy) snprintf(out, n, "%s Copy from preset: < %s >", mk, brush::PresetName(g_rushCopySrc));
    else if (item == kItRushClearList) snprintf(out, n, "%s Clear custom run", mk);
    else if (item >= kItRushPick && item < kItRushPick + kMaxRows) {
        const int row = item - kItRushPick;
        if (row < 0 || (size_t)row >= g_rows.size()) snprintf(out, n, "%s ?", mk);
        else {
            const int at = brush::IndexOf(g_rushCfg.custom, g_rows[(size_t)row].id);
            if (const char* dl = DlcLockForRow(row)) {  // test11 (user 2:18): blocked exactly as the Boss Matches / Training lists show it (rematch.cpp UiFillRowList)
                snprintf(out, n, "%s X %s", mk, rcore::DlcLockRowName(dl, g_rows[(size_t)row].name));
                if (color) *color = sel ? cWhite : cDim;
                return true;
            }
            const char* why = RushRowWhy(row);
            char tag[24] = "";
            if (at >= 0) snprintf(tag, sizeof tag, "in list #%d", at + 1);
            snprintf(out, n, "%s %s %-44.44s %-12s %.36s", mk, at >= 0 ? "[x]" : "[ ]", g_rows[(size_t)row].name, tag, why ? why : "");
            c = sel ? cWhite : at >= 0 ? cGreen : why ? cDim : cGray;
        }
    } else return false;
    if (color) *color = c;
    return true;
}
const char* RushFooterDiff() {  // the difficulties in a few sentences (One boss of Boss Rush shows it too)
    if (!RushRhythm()) {
        static char p[300]; snprintf(p, sizeof p, "Boss damage %s, boss speed %d / %d / %d / %d %% (Default / Veteran / Demon / Nightmare), health %s of the base game's. His own moves, always at this speed. Custom: your own values.",
            brush::TierText(brush::kMDmgPct).c_str(), rhythm::SpeedOf(0), rhythm::SpeedOf(1), rhythm::SpeedOf(2), rhythm::SpeedOf(3), brush::TierText(brush::kMHpPct).c_str());
        return p;
    }
    static const std::string s = "Damage " + brush::TierText(brush::kMDmgPct) + ", Ki " + brush::TierText(brush::kMKiPct) + ", health " + brush::TierText(brush::kMHpPct) + " (Default / Veteran / Demon / Nightmare). Demon, Nightmare: his speed climbs, then drops. Green Ki bar = slow motion. Saved.";
    return s.c_str();
}
const char* RushFooter(int item) {
    static char f[320];
    if (item == kItListFilter && g_uiPages.page == uRushArenas) {  // the arena picker's list filter (Training's own filter row)
        if (g_msg[0]) return g_msg;
        snprintf(f, sizeof f, "Filter: %s. Cycle eras, Dojos, Multi, and Favorites. Right favorites an arena, Left unfavorites it.", ListFilterLabel());
        return f;
    }
    if (!IsRushItem(item)) return nullptr;
    if (g_msg[0]) return g_msg;
    if (const char* t = fightopt::Help(item)) return t;
    if (const char* t = PicksFooter(item)) return t;
    if (const char* t = OwnFooter(item)) return t;
    if (IsNoListRow(item)) return n3cat::kNoListHelp;
    if (item == kItRushReturn) return n3cat::kReturnHelp;
    if (item == kItRushAgain) return "Restart the same fight in place with no loading screen.";
    if (item == kItRushStart && RushActsOn()) return "Fights every boss in order across changing arenas, picking a card after each kill. Death ends the run; unowned DLC bosses are skipped.";
    if (item == kItRushStart) return "Fights every boss in order inside the chosen arena, advancing 4 s after each kill. Death ends the run; unowned DLC bosses are skipped.";
    if (item == kItRushPreset) return "Cycle presets with Left/Right, or open the grouped lineup picker. Saved automatically.";
    if (item == kItRushLineupOpen) return "Preview every boss in this lineup and check which ones are ready to fight.";
    if (item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) {
        snprintf(f, sizeof f, "%s", brush::PresetHelp(item - kItRushPresetPick));
        return f;
    }
    if (BR_CARDS && item == kItRushArenaFirst) return "Moves to a new arena for each boss across maps. Sharing the run code uses the same arena sequence.";
    if (item == kItRushArenaFirst) return "Starts in the first boss's arena and summons every later boss there.";
    if (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows) {
        const int row = item - kItRushArenaPick;
        if (const char* dlc = DlcLockForRow(row)) return dlc;
        const brush::TripKind k = RushTripKind(row);
        if (k == brush::kTripNoBoss) return "Travels to this empty arena and summons each boss of the run here. Right: favorite / Left: unfavorite.";
        if (k == brush::kTripTravel) return "Travels to this arena and replaces its boss with each boss of the run. Right: favorite / Left: unfavorite.";
        snprintf(f, sizeof f, "Arena unavailable: %.150s. Right: favorite / Left: unfavorite.", RushTrainTripWhy(row));
        return f;
    }
    if (item == kItRushFight) return fightopt::kOpenHelp;
    if (item == kItRushHudOpen) return "Shows run timer, boss split times, live speed phases, and the end-of-run summary. Select to adjust position and size.";
    if (item == kItRushHud) return "Toggles the in-game run timer, split tracker, and end-of-run summary card. Saved automatically.";
    if (item == kItRushHudX) return "Horizontal screen position of the HUD (0% left edge to 100% right edge). Select to reset to default (99%).";
    if (item == kItRushHudY) return "Vertical screen position of the HUD (0% top to 100% bottom). Select to reset to default (20%).";
    if (item == kItRushHudScale) return "HUD size from 50% to 200%. Select to reset to 100%.";
    if (item == kItRushHudPos) return "Preset HUD anchor: Left, Right, or Top centre. Saved automatically.";
    if (item == kItRushEdit) return "Build and reorder your own boss lineup (up to 96 bosses). Saved automatically.";
    if (item == kItRushNow) return "Total elapsed run time and current boss split time (including transitions).";
    if (item == kItRushEnd) return "Stops the current run and shows the summary screen (asks for confirmation).";
    if (item == kItRushArenaBoss) return "Every boss in the run is fought in this arena. Cycle with Left/Right, or open the full arena browser.";
    if (item == kItRushKiColors) return "Color-codes the boss Ki bar: ice blue = slower, orange = faster, red = a lot faster, green = slow-mo opening, purple = early cancel.";
    if (item == kItRushMode) return "Filter which difficulty modifiers are active (Mixed, Fast/Slow/Overdrive only, Cancels only, or None). Boss HP and damage stay active.";
    if (item == kItRushDiff) return RushFooterDiff();
    if (item == kItRushRhythm) return RushRhythmHelp();
    if (item == kItRushModsOpen) return "Fine-tune individual boss stats, speed rhythm, and move cancelling. Editing any slider switches difficulty to Custom.";
    if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        static const char* const h[brush::kModCount] = {
            "Controls how aggressively boss speed shifts between phases (60 = Veteran, 70 = Demon, 85 = Nightmare). Set to 0 to disable speed shifts and slow-mo openings.",
            "Extra speed-shift intensity when the boss drops below 40% HP (active at intensity 60 or lower).",
            "Allows the boss to enter Faster Attack speed phases.",
            "Animation speed during Faster Attack phases (includes base Boss Speed).",
            "Allows the boss to enter Slower Attack speed phases (inactive between intensity 60 and 85).",
            "Animation speed during Slower Attack phases (includes base Boss Speed).",
            "Allows the boss to enter high-speed Overdrive phases.",
            "Animation speed during Overdrive phases (includes base Boss Speed).",
            "",
            "",
            "Boss max HP as a percentage of base-game HP. Arena level inflation is normalized first.",
            "Percentage of HP damage bosses deal to you.",
            "Extra boss damage added for each subsequent boss in the run.",
            "Extra boss speed added for each subsequent boss in the run (capped at +10% total).",
            "How much attack recovery the boss plays before starting the next move. Lower values let the boss attack again sooner" BR_CANCEL_WHEN ".",
            "Base boss animation speed (" BR_SPEED_ADDS " on top; capped at 178% max).",
            "Chance the boss cancels out of an attack early once Cancel Cooldown expires.",
            "Cooldown after an early cancel before the boss can cancel another attack.",
            "Scales boss max Ki and Ki regeneration rate (100% = base game).",
            "How frequently slow-motion openings occur (your hits deal 150% HP and Ki damage during them). 100% = preset default, 0% = never.",
            "How long each slow-motion opening lasts. 100% = preset default.",
            "How long each speed phase lasts before shifting. 100% = preset default; lower values shift more often.",
            "How quickly the boss starts its next attack. 100% = preset default, 200% = half the wait, 50% = twice the wait.",
            "Chance for a second immediate cancel before cooldown starts. Never chains a third.",
            "Chance for the boss to cancel mid-combo during its own attack strings.",
        };
        return h[item - kItRushMod];  // "" = no row (brush::ModPageOrder)
    }
    if (item == kItRushRoot) return BR_NAME ": fight bosses back-to-back using presets or your own custom lineup.";
    if (item == kItRushRecord) return "Your best clear time or furthest boss for this lineup, difficulty, and arena. Select to view all records.";
    if (item >= kItRushRecRow && item < kItRushRecRow + brush::kRecMax) {
        brush::RushRec rec;
        if (!RushRecAt(item - kItRushRecRow, &rec)) return "";
        char a[24];
        if (rec.clears) snprintf(f, sizeof f, "Best clear %s on %s%s. %d clear%s of %d run%s, last run %s.%s", brush::TimeText(rec.bestMs, a, sizeof a), rec.bestDate.c_str(),
                                 rec.bestDeaths ? (", " + std::to_string(rec.bestDeaths) + " deaths").c_str() : "", rec.clears, rec.clears == 1 ? "" : "s", rec.attempts,
                                 rec.attempts == 1 ? "" : "s", rec.lastDate.c_str(), brush::RecOld(rec.key) ? " Older difficulty tuning (kept separately)." : rec.assisted ? " Assisted run (kept separately)." : "");
        else snprintf(f, sizeof f, "Not cleared yet: furthest %d of %d bosses. %d run%s, last run %s.%s", rec.reach, rec.total, rec.attempts, rec.attempts == 1 ? "" : "s",
                      rec.lastDate.c_str(), brush::RecOld(rec.key) ? " Older difficulty tuning (kept separately)." : rec.assisted ? " Assisted run (kept separately)." : "");
        return f;
    }
    if (item == kItRushSummary || (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries)) {
        if (g_rush.Active()) return "Split time per boss from the previous kill (including transitions). Death ends the run.";
        snprintf(f, sizeof f, "Last run: %s.", g_rush.why[0] ? g_rush.why : brush::OutcomeText(g_rush.outcome));
        return f;
    }
    if (item == kItRushClear) return "Clears the last run summary from this screen.";
    if (item >= kItRushEntry && item < kItRushEntry + brush::kMaxEntries) return "Bosses marked unavailable are automatically skipped when the run starts.";
    if (item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries) return "Move this boss earlier or later with Left/Right, or select to remove it.";
    if (item == kItRushAddOpen) return "Browse all available bosses to add or remove them from your custom run.";
    if (item == kItRushCopy) return "Pick a preset with Left/Right and select to copy its bosses into your custom run.";
    if (item == kItRushClearList) return "Removes all bosses from your custom run (asks for confirmation).";
    if (item >= kItRushPick && item < kItRushPick + kMaxRows) return "Select to add or remove this boss from your custom run. Unavailable bosses are skipped at start.";
    return "";
}

// ---- menu: actions (UI worker) ----
void RushSetMsgSaved(const char* what) {
    const bool ok = RushSave();
    snprintf(g_msg, sizeof g_msg, ok ? "%s Saved." : "%s (could not save the file; kept for this session)", what);
}
// 0 = not a Boss Rush item, 1 = handled (menu stays), 2 = handled, close the menu
// The run begins: these bosses, all in arenaRow's arena.
bool RushBegin(const std::vector<brush::Entry>& entries, const std::string& label, int arenaRow, int skipped, const std::string& firstWhy) {
    if (!brush::Begin(g_rush, entries, label, Ms())) return false;
    RushSceneClose("a new run");
    g_rushEndCard = brush::EndCard{};
    g_rushLeft = brush::LeftWatch{};
    g_rushWin.Disarm();
    g_rushTitle = rcore::TitleWatch{};
    g_rushRhythm = RushRhythmWant();
    g_rush.diff = RushDiffText();
    g_rushRunArena = arenaRow;
    g_rushArenaAnyMission.store(false);
    g_rushTripKind = brush::kTripNone;
    g_rushSeed = (uint32_t)Ms() * 2654435761u + 1;
    RushPickBegin();  // its cards and its code
    RushActsBegin();  // and its arenas
    TripsRefill(true);  // every new run, also Fight again; between its bosses nothing is given back
    g_rushModsBoss = -1;
    g_rushLastHere = false;
    g_rushTrip.on = false;
    g_rushGate.Reset();
    g_rushArenaFailIdx = -1;
    g_rushArenaFails = 0;
    if (!RushActsRun()) Log(BR_LOG ": every boss in %s's arena (%s, %s)", g_rows[(size_t)arenaRow].name, g_rows[(size_t)arenaRow].id,
        arenaRow == entries[0].row ? "the first boss's Fight now" : RushTripKind(arenaRow) == brush::kTripNoBoss ? "no-boss trip" : "the Trips tool's travel");
    g_rushDeathSeen = PlayerDeaths();
    ToolsHold(true);  // the tools tick (the Bosses tool's death / boss-mode samples) while the run is on
    g_rushLossSeen = TripsLosses();
    { const int ri = ReturnInfo(); g_rushRetPrev = ri > 0 ? ri : 0; }  // a defeated bit left from an earlier swap is not this run's win
    g_rushWait[0] = 0;
    Log(BR_LOG ": start %s, difficulty %s, modifiers %s (%s), %d bosses (%d skipped%s%s), a death ends the run; player Infinite health %s, Boss infinite health %s", g_rush.label.c_str(), g_rush.diff.c_str(), brush::ModeName(g_rushCfg.mode), brush::ModsText(g_rushCfg.mods).c_str(), g_rush.Total(), skipped, skipped ? ": " : "", skipped ? firstWhy.c_str() : "", [] { const int v = CantDieGet(); return v < 0 ? "? (Training off)" : v == 2 ? "CAN'T DIE" : v ? "ON" : "OFF"; }(), BossCantDie() ? "ON" : "OFF");
    ToastF(cGreen, 6000, BR_NAME ": %s, %d bosses. First: %s%s", g_rush.label.c_str(), g_rush.Total(), g_rush.e[0].name.c_str(), BossCantDie() ? ". Boss infinite health is on: he cannot die" : "");
    return true;
}
// "Fight again" at the Return object after a run (the page uRushReturn; another mod's page asks through the Trips tool): the same run from its first boss, with
// the same bosses (a random draw too), arena and settings. false = it cannot start (said on screen).
bool RushAgain() {
    const std::vector<brush::Entry> entries = brush::Restart(g_rush);
    const char* why = entries.empty() ? "no run to repeat" : RushHostWhy() ? RushHostWhy() : RushToolsWhy();
    if (!why && (g_rushLastArena < 0 || (size_t)g_rushLastArena >= g_rows.size())) why = "its arena is not known any more";
    for (const brush::Entry& e : entries) if (!why) why = RushRowWhy(RushRowById(e.id));
    const std::string label = g_rush.label;
    RushPickArmAgain();  // the same cards
    if (why || !RushBegin(entries, label, g_rushLastArena, 0, "")) {
        Log(BR_LOG ": Fight again: the run cannot start again (%s)", why ? why : "a run is on");
        ToastF(cOrange, 6000, BR_NAME " cannot start again: %s.", why ? why : "a run is on");
        return false;
    }
    Log(BR_LOG ": Fight again: the run starts over");
    return true;
}
int RushStart(int item) {
    if (g_rush.Active()) { snprintf(g_msg, sizeof g_msg, "A run is already on."); return 1; }
    if (const char* why = RushHostWhy()) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why); g_confirm = -9; return 1; }
    if (const char* why = RushToolsWhy()) { snprintf(g_msg, sizeof g_msg, BR_NAME " %s.", why); g_confirm = -9; return 1; }
    if (!g_bosses) { snprintf(g_msg, sizeof g_msg, BR_NAME " %s (death detection).", NeedSummon()); g_confirm = -9; return 1; }
    if (!(g_bosses->caps & N3_BOSSES_CAP_PLAYERDIED)) { snprintf(g_msg, sizeof g_msg, BR_NAME " needs death detection, which is unavailable on this game build."); g_confirm = -9; return 1; }
    if (g_rows.empty()) { snprintf(g_msg, sizeof g_msg, "%s", n3cat::kNoListHelp); g_confirm = -9; return 1; }
    if (const char* why = Gates(0); brush::StartBlocked(why, g_rushMenuOpen)) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why); g_confirm = -9; return 1; }
    if (RushArenaTable() == brush::kTableLoading) {  // the first seconds in the world: it starts by itself (RushStartWaitTick)
        if (!g_startWait.On()) Log(BR_LOG ": Start pressed while the arenas are loading (Trips caps 0x%X): waits up to %llu s", g_trips->caps, (unsigned long long)(brush::kStartWaitMs / 1000));
        g_startWait.Begin(Ms());
        snprintf(g_msg, sizeof g_msg, "The arenas are still loading. The run starts by itself in a moment (at most %llu s). B: cancel.", (unsigned long long)(brush::kStartWaitMs / 1000));
        g_confirm = -9;
        return 1;
    }
    const auto ids = RushListIds(g_rushCfg.preset);
    if (ids.empty()) {
        snprintf(g_msg, sizeof g_msg, g_rushCfg.preset == brush::kCustom ? "The custom run is empty: Edit custom run > Add a boss." : "This preset has no bosses in the catalogue.");
        g_confirm = -9;
        return 1;
    }
    std::vector<brush::Entry> entries;
    int skipped = 0;
    std::string firstWhy;
    std::vector<std::string> skipLog;  // test11: every skipped boss and why (technical only: DLC not owned, no summon / arena route)
    for (const auto& id : ids) {
        const int row = brush::ValidId(id) ? RushRowById(id) : -1;
        if (const char* why = RushRowWhy(row)) {
            if (!skipped++) firstWhy = std::string(RushNameOf(id)) + ": " + why;
            skipLog.push_back(std::string(RushNameOf(id)) + " (" + id + "): " + why);
            continue;
        }
        brush::Entry e;
        e.id = id; e.name = g_rows[(size_t)row].name; e.row = row;
        entries.push_back(e);
    }
    if (entries.empty()) { snprintf(g_msg, sizeof g_msg, "None of the %d bosses can start now (%.150s).", (int)ids.size(), firstWhy.c_str()); g_confirm = -9; return 1; }
    // the run's arena: every boss is fought there (the first boss's own Fight now reaches its arena; any other needs a trip)
    const int arenaRow = RushArenaRowFor(g_rushCfg.arenaBoss, entries[0].id);
    const char* const summonWhy = RushSummonWhy();
    const char* arenaWhy = summonWhy ? summonWhy
                         : arenaRow < 0 ? (!g_rushCfg.arenaBoss.empty() ? "the run's arena is not in the boss catalogue" : RushTravelWhy() ? RushTravelWhy() : "no arena can be reached now (pick one: Run arena > A)")
                         : arenaRow != entries[0].row || CanMatchArena(arenaRow) ? RushArenaPickWhy(arenaRow) : nullptr;  // test11: the first boss's own Fight now only when Boss Matches can start it
    if (arenaWhy) { snprintf(g_msg, sizeof g_msg, "Run arena %.60s: %.150s.", RushArenaPickName(g_rushCfg.arenaBoss), arenaWhy); g_confirm = -9; return 1; }
    if (g_confirm != item) {
        g_confirm = item;
        char skip[200] = "";
        if (skipped) snprintf(skip, sizeof skip, " %d skipped (%.120s%s).", skipped, firstWhy.c_str(), skipped > 1 ? ", ..." : "");
        char where[64]; if (RushActsOn()) snprintf(where, sizeof where, "a new arena for each"); else snprintf(where, sizeof where, "all in %.40s's arena", g_rows[(size_t)arenaRow].name);
        snprintf(g_msg, sizeof g_msg, "Start %s, %s, %s: %d boss%s.%s%s A death ends the run. A confirm / B back.", brush::PresetName(g_rushCfg.preset),
                 brush::DiffName(g_rushCfg.difficulty), where, (int)entries.size(), entries.size() == 1 ? "" : "es", skip,
                 g_rushCfg.difficulty != brush::kDiffDefault && !RushModsSupported() ? RushStockWhy() : "");
        return 1;
    }
    g_confirm = -9;
    const std::string label = brush::PresetName(g_rushCfg.preset);
    RushPickArm(RushPickCode());
    if (brush::PresetRandom(g_rushCfg.preset)) RushReshuffle();  // this run plays the shown draw; the next start gets a new one
    if (!RushBegin(entries, label, arenaRow, skipped, firstWhy)) { snprintf(g_msg, sizeof g_msg, "The run could not start."); return 1; }
    g_msg[0] = 0;
    for (const auto& w : skipLog) Log(BR_LOG ": skipped %s", w.c_str());
    return 2;  // the menu closes so the game runs and the first request passes its gates
}
// every worker pass while Boss Rush is on: a Start that waits for the arenas goes off, or says why not
void RushStartWaitTick(uint64_t now) {
    if (g_rush.Active()) g_startWait.Cancel();
    if (!g_startWait.On()) return;
    const char* gate = Gates(0);
    if (!brush::StartBlocked(gate, g_rushMenuOpen)) gate = nullptr;
    const brush::StartStep s = g_startWait.Step(RushArenaTable(), gate, now);
    if (s == brush::kStartWaiting) return;
    if (s == brush::kStartGo) {
        g_confirm = kItRushStart;  // the press that waited was the player's yes
        if (RushStart(kItRushStart) == 2) { g_startClose = true; Log(BR_LOG ": the arenas are there: the waiting Start began the run"); return; }
    } else if (RushArenaTable() == brush::kTableLoading)
        snprintf(g_msg, sizeof g_msg, "The arenas did not load within %llu s, the run was not started. Try again, or restart the game if it stays like this.", (unsigned long long)(brush::kStartWaitMs / 1000));
    else snprintf(g_msg, sizeof g_msg, "Not now: %s.", gate ? gate : "not ready");
    g_confirm = -9;
    Log(BR_LOG ": the waiting Start did not begin a run: %s", g_msg);
    if (!g_rushMenuOpen) ToastF(cOrange, 8000, BR_NAME ": %s", g_msg);
}
int RushAct(int item) {
    if (!IsRushItem(item)) return 0;
    RushLoad();
    if (item == kItRushStart) return RushStart(item);
    if (fightopt::Change(RushFightSet(), item, 0, g_msg, sizeof g_msg)) { if (const int s = fightopt::CursorWish(); s >= 0) g_sel = s; return 1; }
    if (const int r = PicksAct(item)) return r;
    if (OwnAct(item)) return 1;
    if (item == kItRushPreset) { g_uiPages.Enter(uRushPresets, g_sel); g_sel = g_rushCfg.preset; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushLineupOpen) { g_uiPages.Enter(uRushLineup, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushArenaBoss) {
        const int cur = RushActsOn() || g_rushCfg.arenaBoss == brush::kArenaFirstBoss ? -1 : g_rushCfg.arenaBoss.empty() ? RushDefaultArenaRow() : RushRowById(g_rushCfg.arenaBoss);
        g_uiPages.Enter(uRushArenas, g_sel); g_confirm = -9; g_msg[0] = 0;
        RushSelect(cur < 0 ? kItRushArenaFirst : kItRushArenaPick + cur);  // the current arena filtered out: the filter row
        return 1;
    }
    if (item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) {
        g_rushCfg.preset = item - kItRushPresetPick;
        g_confirm = -9;
        char w[96];
        snprintf(w, sizeof w, g_rush.Active() ? "Next run: %s (the running run keeps its bosses)." : "Run: %s.", brush::PresetName(g_rushCfg.preset));
        RushSetMsgSaved(w);
        g_uiPages.Back(g_sel);
        return 1;
    }
    if (item == kItRushArenaFirst || (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows)) {
        const int row = item == kItRushArenaFirst ? -1 : item - kItRushArenaPick;
        if (row >= 0 && ((size_t)row >= g_rows.size())) return 1;
        if (row >= 0) {
            if (const char* why = RushArenaPickWhy(row)) { snprintf(g_msg, sizeof g_msg, "No trip to %.60s's arena now: %.150s.", g_rows[(size_t)row].name, why); return 1; }
        }
        g_rushCfg.arenaBoss = row >= 0 ? std::string(g_rows[(size_t)row].id) : std::string(kArenaRowPick);
        if (g_rush.Active()) { if (!RushActsOn()) g_rushRunArena = RushArenaRowFor(g_rushCfg.arenaBoss, g_rush.e[0].id); RushActsBegin(); }
        char w[128];
        snprintf(w, sizeof w, "Run arena: %.80s%s.", RushArenaPickName(g_rushCfg.arenaBoss), g_rush.Active() ? " (from the next boss)" : "");
        RushSetMsgSaved(w);
        g_uiPages.Back(g_sel);
        return 1;
    }
    if (item == kItRushHudX || item == kItRushHudY || item == kItRushHudScale) { g_confirm = -9; RushChange(item, 0); return 1; }  // A: the default
    if (item == kItRushKiColors) { g_confirm = -9; RushChange(item, 0); return 1; }
    if (item == kItRushHud || item == kItRushHudPos || item == kItRushCopy) {
        if (item != kItRushCopy) { g_confirm = -9; RushChange(item, 0); return 1; }
        const auto src = RushListIds(g_rushCopySrc);
        if (g_rushCopySrc == brush::kCustom) { snprintf(g_msg, sizeof g_msg, "Pick a preset to copy (Left / Right)."); return 1; }
        if (!g_rushCfg.custom.empty() && g_confirm != item) {
            g_confirm = item;
            snprintf(g_msg, sizeof g_msg, "Replace your %d bosses with %s (%d)? A confirm / B back.", (int)g_rushCfg.custom.size(), brush::PresetName(g_rushCopySrc), (int)src.size());
            return 1;
        }
        g_confirm = -9;
        g_rushCfg.custom = src;
        char w[96];
        snprintf(w, sizeof w, "Custom run = %s (%d bosses).", brush::PresetName(g_rushCopySrc), (int)src.size());
        RushSetMsgSaved(w);
        return 1;
    }
    if (item == kItRushHudOpen) { g_uiPages.Enter(uRushHud, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushFight) { g_uiPages.Enter(uRushFight, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushModsOpen) { g_uiPages.Enter(uRushMods, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushRhythm) { g_confirm = -9; if (BR_CARDS) RushChange(item, 0); return 1; }
    if (item == kItRushDiff || item == kItRushMode || (item >= kItRushMod && item < kItRushMod + brush::kModCount)) { g_confirm = -9; RushChange(item, item == kItRushDiff || item == kItRushMode ? 1 : 0); return 1; }
    if (item == kItRushRoot) { g_uiPages.Enter(uRush, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushRecord) {
        g_uiPages.Enter(uRushRecords, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0;
        if (!RushRecCount()) snprintf(g_msg, sizeof g_msg, "No records yet: finish a " BR_NAME " (cleared, or as far as you get).");
        return 1;
    }
    if (item == kItRushEdit) { g_uiPages.Enter(uRushEdit, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushAddOpen) {
        if ((int)g_rushCfg.custom.size() >= brush::kMaxEntries) { snprintf(g_msg, sizeof g_msg, "The custom run is full (%d bosses).", brush::kMaxEntries); return 1; }
        g_uiPages.Enter(uRushAdd, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1;
    }
    if (item == kItRushNow) { g_msg[0] = 0; return 1; }
    if (item == kItRushEnd) {
        if (!g_rush.Active()) return 1;
        if (g_confirm != item) { g_confirm = item; snprintf(g_msg, sizeof g_msg, "End the run now? A confirm / B back."); return 1; }
        g_confirm = -9;
        RushEnd(brush::kAborted, "ended from the menu");
        g_sel = 0;  // Start is under the cursor when the menu opens again, not "Return to where I was"
        g_msg[0] = 0;
        return 2;  // the menu closes: the game goes on and the boss is taken away
    }
    if (item == kItRushAgain) {
        if (TripsFightAgain("Return page") || RushAgain()) { g_msg[0] = 0; return 2; }  // the menu closes: the run waits for the pause to end
        snprintf(g_msg, sizeof g_msg, "The run cannot start again now.");
        return 1;
    }
    if (item == kItRushReturn) {
        const int rc = !g_rush.Active() && g_trips && g_trips->return_home ? g_trips->return_home() : 0;
        Log(BR_LOG ": menu '%s' -> %d (info %d)", n3cat::kReturnRow, rc, ReturnInfo());
        if (rc == -1) { snprintf(g_msg, sizeof g_msg, "Already returning..."); return 1; }
        if (rc == 0) { snprintf(g_msg, sizeof g_msg, "%s", n3cat::kReturnNothing); return 1; }
        g_msg[0] = 0;
        return 2;  // the menu closes: the tool takes the player back
    }
    if (item == kItRushClear) { if (!g_rush.Active()) { RushSceneClose("the last run was cleared from the list"); g_rush = brush::Run{}; } RushSelect(kItRushRecord); g_msg[0] = 0; return 1; }
    if (item == kItRushClearList) {
        if (g_confirm != item) { g_confirm = item; snprintf(g_msg, sizeof g_msg, "Remove all %d bosses from the custom run? A confirm / B back.", (int)g_rushCfg.custom.size()); return 1; }
        g_confirm = -9;
        g_rushCfg.custom.clear();
        g_sel = 0;
        RushSetMsgSaved("Custom run cleared.");
        return 1;
    }
    if (item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries) {
        const int i = item - kItRushEdEntry;
        if (i >= (int)g_rushCfg.custom.size()) return 1;
        const std::string name = RushNameOf(g_rushCfg.custom[(size_t)i]);
        brush::RemoveAt(g_rushCfg.custom, i);
        if (i >= (int)g_rushCfg.custom.size()) --g_sel;  // the last one went: the cursor goes to the row before it, not on to "Clear the custom run"
        char w[120];
        snprintf(w, sizeof w, "%.80s removed.", name.c_str());
        RushSetMsgSaved(w);
        return 1;
    }
    if (item >= kItRushPick && item < kItRushPick + kMaxRows) {
        const int row = item - kItRushPick;
        if (row < 0 || (size_t)row >= g_rows.size()) return 1;
        const std::string id = g_rows[(size_t)row].id;
        const int at = brush::IndexOf(g_rushCfg.custom, id);
        char w[120];
        if (at >= 0) { brush::RemoveAt(g_rushCfg.custom, at); snprintf(w, sizeof w, "%.80s removed.", g_rows[(size_t)row].name); RushSetMsgSaved(w); return 1; }
        if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); return 1; }  // test11: as Boss Matches' SummonAnother (rematch.cpp)
        const int rc = brush::AddEntry(g_rushCfg.custom, id);
        if (rc == brush::kAddFull) { snprintf(g_msg, sizeof g_msg, "The custom run is full (%d bosses).", brush::kMaxEntries); return 1; }
        if (rc != brush::kAdded) { snprintf(g_msg, sizeof g_msg, "This boss cannot be added (bad id)."); return 1; }
        snprintf(w, sizeof w, "%.70s added as #%d.", g_rows[(size_t)row].name, (int)g_rushCfg.custom.size());
        RushSetMsgSaved(w);
        return 1;
    }
    return 1;  // entry / split rows: information only
}
// Left / Right (dir -1 / +1) and A on a toggle (dir 0). true = a Boss Rush item.
bool RushChange(int item, int dir) {
    if (!IsRushItem(item)) return false;
    RushLoad();
    if (fightopt::Change(RushFightSet(), item, dir, g_msg, sizeof g_msg)) { if (const int s = fightopt::CursorWish(); s >= 0) g_sel = s; return true; }
    if (PicksChange(item, dir) || OwnChange(item, dir)) return true;
    if (item == kItRushPreset) {
        if (!dir) return true;  // A opens the picker (RushAct)
        g_rushCfg.preset = (g_rushCfg.preset + (dir < 0 ? brush::kPresetCount - 1 : 1)) % brush::kPresetCount;
        g_confirm = -9;
        char w[64];
        snprintf(w, sizeof w, g_rush.Active() ? "Next run: %s (the running run keeps its bosses)." : "Run: %s.", brush::PresetName(g_rushCfg.preset));
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushArenaBoss) {  // Left / Right: the reachable arenas in the picker's order (All, favorites first, A-Z), then "First boss's arena"
        if (!dir) return true;
        std::vector<std::string> ids;
        for (int it : RushArenaPickItems(false)) if (!RushArenaPickWhy(it - kItRushArenaPick)) ids.push_back(g_rows[(size_t)(it - kItRushArenaPick)].id);
        ids.push_back(kArenaRowPick);
        std::string cur = RushActsOn() ? std::string(kArenaRowPick) : g_rushCfg.arenaBoss;
        if (cur.empty() && !RushActsOn()) { const int d = RushDefaultArenaRow(); cur = d >= 0 ? std::string(g_rows[(size_t)d].id) : std::string(); }
        size_t at = ids.size() - 1;
        bool found = false;
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == cur) { at = i; found = true; }
        at = found ? (at + (dir < 0 ? ids.size() - 1 : 1)) % ids.size() : 0;
        g_rushCfg.arenaBoss = ids[at];
        if (g_rush.Active()) { if (!RushActsOn()) g_rushRunArena = RushArenaRowFor(g_rushCfg.arenaBoss, g_rush.e[0].id); RushActsBegin(); }
        char w[128];
        snprintf(w, sizeof w, "Run arena: %.80s%s.", RushArenaPickName(g_rushCfg.arenaBoss), g_rush.Active() ? " (from the next boss)" : "");
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushDiff) {
        g_rushCfg.difficulty = (g_rushCfg.difficulty + (dir < 0 ? brush::kDiffCount - 1 : 1)) % brush::kDiffCount;
        if (g_rushCfg.difficulty != brush::kDiffCustom) g_rushCfg.mods = brush::DiffMods(g_rushCfg.difficulty);  // Custom keeps the last values
        g_confirm = -9;
        char w[96];
        g_rushModsAt = 0;  // the fight gets it at once
        if (g_rush.Active()) g_rush.diff = RushDiffText();
        snprintf(w, sizeof w, "Difficulty: %s%s.", brush::DiffName(g_rushCfg.difficulty), g_rush.Active() ? " (applies now)" : "");
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushRhythm) {
        if (!BR_CARDS) return true;
        RushRhythmSet(dir ? dir > 0 : !RushRhythmWant());
        snprintf(g_msg, sizeof g_msg, "%s: %s%s. Saved.", rhythm::kName, RushRhythmWant() ? "on" : "off", g_rush.Active() ? " from the next run on" : "");
        return true;
    }
    if (item == kItRushMode) {  // test11 Modifiers (user 02:22)
        g_rushCfg.mode = (g_rushCfg.mode + (dir < 0 ? brush::kModeCount - 1 : 1)) % brush::kModeCount;
        g_confirm = -9;
        g_rushModsAt = 0;
        char w[96];
        snprintf(w, sizeof w, "Modifiers: %s%s.", brush::ModeName(g_rushCfg.mode), g_rush.Active() ? " (applies now)" : "");
        if (g_rush.Active()) Log(BR_LOG ": modifiers mode -> %s during the run", brush::ModeName(g_rushCfg.mode));
        RushSetMsgSaved(w);
        return true;
    }
    if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        const int f = item - kItRushMod;
        const brush::ModSpec& m = brush::ModInfo(f);
        if (!dir && !brush::ModIsSwitch(f)) return true;
        if (!RushRhythm()) g_rushCfg.mods.v[brush::kMBaseSpd] = RushSteadySpeed();  // Custom goes on from the speed that was shown
        if (!brush::ModChange(g_rushCfg.mods, f, dir)) return true;
        g_rushCfg.difficulty = brush::kDiffCustom;
        g_rushModsAt = 0;
        if (g_rush.Active()) g_rush.diff = RushDiffText();
        char w[96];
        snprintf(w, sizeof w, "%s: %s (Custom).", m.label, brush::ModText(g_rushCfg.mods, f).c_str());
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushHud || item == kItRushHudOpen) {
        if (item == kItRushHudOpen && !dir) return true;  // A opens its page (RushAct)
        g_rushCfg.hud = dir == 0 ? !g_rushCfg.hud : dir > 0;
        RushSetMsgSaved(g_rushCfg.hud ? BR_NAME " HUD ON." : BR_NAME " HUD OFF.");
        return true;
    }
    if (item == kItRushHudPos) {
        g_rushCfg.hudPos = brush::HudPosStep(g_rushCfg.hudPos, dir == 0 ? 1 : dir);
        char w[64];
        snprintf(w, sizeof w, BR_NAME " HUD: %s.", brush::HudPosName(g_rushCfg.hudPos));
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushKiColors) {  // test12 (user 02:47): on / off at once. B8: Boss Rush's own setting, pushed to Training (it draws them)
        const int cur = RushKiColorsWant();
        g_rushCfg.kiColors = dir > 0 ? 1 : dir < 0 ? 0 : !cur;
        RushKiColorsSync();
        char w[128];
        if (RushKiColorsGet() < 0) snprintf(w, sizeof w, "Boss Ki bar colours %s (shown once the Combat tool runs: %s).", g_rushCfg.kiColors ? "ON" : "OFF", NeedCombat());
        else snprintf(w, sizeof w, "Boss Ki bar colours %s.", g_rushCfg.kiColors ? "ON" : "OFF");
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushHudX || item == kItRushHudY || item == kItRushHudScale) {  // test11 (user 02:28): Style Meter's place / size steps
        RushPlace();
        g_rushPlace = brush::HudPlaceStep(g_rushPlace, item == kItRushHudX ? 0 : item == kItRushHudY ? 1 : 2, dir);
        RushPlaceSave();
        char v[40], w[112];
        if (item == kItRushHudScale) snprintf(w, sizeof w, "HUD size %d %%. Saved.", g_rushPlace.scale);
        else { brush::HudPlaceText(item == kItRushHudX ? g_rushPlace.x : g_rushPlace.y, item == kItRushHudX ? brush::kHudDefX : brush::kHudDefY, v, sizeof v); snprintf(w, sizeof w, "HUD %s %s. Saved.", item == kItRushHudX ? "left/right" : "up/down", v); }
        snprintf(g_msg, sizeof g_msg, "%s", w);
        Log(BR_LOG ": HUD place x %d y %d size %d %% (menu)", g_rushPlace.x, g_rushPlace.y, g_rushPlace.scale);
        return true;
    }
    if (item == kItRushCopy) {
        if (dir) g_rushCopySrc = (g_rushCopySrc + (dir < 0 ? brush::kPresetCount - 2 : 1)) % (brush::kPresetCount - 1);  // presets only, not Custom
        g_confirm = -9; g_msg[0] = 0;
        return true;
    }
    if (item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries) {
        if (!dir) return true;
        const int i = item - kItRushEdEntry;
        const int j = brush::MoveAt(g_rushCfg.custom, i, dir);
        if (j >= 0 && j != i) { g_sel += j - i; RushSetMsgSaved("Moved."); }
        return true;
    }
    return true;  // the other rows have no Left / Right
}
