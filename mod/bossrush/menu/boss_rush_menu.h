// Boss Rush menu: its own top tab in the Engine Fix menu (pages uRush / uRushEdit / uRushAdd / uRushMods ...), drawn by Nioh3BossRush.dll
// through its Page Provider "page.BossRush" (bossrush_provider.h). Included by bossrush.cpp inside namespace bossrush, after
// bossrush_page.h (ItemAdd, the page trail, favorites, list filter) and before bossrush_page_ui.h.
// Pages: uRush (start / preset / arena / HUD on + position / Rush modifiers: difficulty + a link to Boss Matches' death and loot rules / the run's bosses / running
// splits / last result), uRushEdit (the custom list: Left / Right moves a boss, A removes it, add / copy a preset / clear), uRushAdd (every
// Fight now boss of the catalogue, A adds or removes), uRushMods (the difficulty values; changing one makes it Custom), uRushPresets (every
// preset, grouped: A picks it), uRushArenas (every arena of Training's arena list, laid out as 'Training - Choose an arena': its list filter,
// one A-Z run, favorites first, Right / Left marks a favorite (common/list_pick_calc.h); A picks the run's arena), uRushRecords
// (every saved record, bossrush/bossrush_records.h: normal ones, then the assisted ones apart).
constexpr int uRush = 980, uRushEdit = 981, uRushAdd = 982, uRushMods = 983, uRushPresets = 984, uRushArenas = 985, uRushRecords = 986;
constexpr int kItRushStart = 0xF5000, kItRushPreset = 0xF5001, kItRushHudPos = 0xF5002, kItRushHud = 0xF5003, kItRushEnd = 0xF5004,
              kItRushEdit = 0xF5005, kItRushNow = 0xF5006, kItRushSummary = 0xF5007, kItRushClear = 0xF5008, kItRushAddOpen = 0xF5009,
              kItRushCopy = 0xF500A, kItRushClearList = 0xF500B, kItRushRoot = 0xF500C,
              kItRushDiff = 0xF500D, kItRushModsOpen = 0xF500E, kItRushArenaBoss = 0xF5010, kItRushRecord = 0xF5011, kItRushMode = 0xF5012,
              kItRushHudX = 0xF5013, kItRushHudY = 0xF5014, kItRushHudScale = 0xF5015, kItRushKiColors = 0xF5016;  // test11: the HUD place / size (Style Meter's rows)  // 0xF500F: the removed Arena mode row  // kItRushRoot: the standalone (F7) menu's first page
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
bool IsRushPage(int p) { return p == uRush || p == uRushEdit || p == uRushAdd || p == uRushMods || p == uRushPresets || p == uRushArenas || p == uRushRecords; }
bool IsRushItem(int item) { return item >= kItRushStart && item < kItRushLast; }
bool RushChange(int item, int dir);
// The arena picker is laid out as Training's arena list: the list filter stop and the arena favorites ('T' lines, Boss Rush's own file,
// migrated once from Boss Rematch's favorites file).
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
                                 [](size_t i) { return FavHas(kFavTrain, g_rows[i].id); }, rcore::RosterMembers);
}
// Rule 13 (coordinator 12-20): Boss Rush links to no other mod. Boss Matches' death and loot rules and level sync are Boss Matches' own
// (its tab); Player can't die is Training's. The rush page has none of them, not even a link row.


// B8 (audit M11): nullptr = the rush move cancelling (decide frame + cancel lock) works this session, else why not. The Combat tool's
// move_cancel_state (1 its decide-frame hook is in or can go in, 0 its sites differ on this game version; older Combat: -1).
bool IsRushCancelField(int f) { return f == brush::kMRecovery || f == brush::kMCancelChance || f == brush::kMCancelCd; }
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
bool RushItems(ItemAdd& add) {
    const int p = g_uiPages.page;
    if (!IsRushPage(p)) return false;
    RushLoad();
    if (p == uRush) {
        if (g_rush.Active()) {
            add(kItRushNow);
            add(kItRushEnd);
            add(kItRushRecord);
            add(kItRushArenaBoss);
            add(kItRushHud);
            add(kItRushHudX); add(kItRushHudY); add(kItRushHudScale);  // test11 (user 02:28): movable / sizable like the Style Meter display
            add(kItRushDiff);
            add(kItRushMode);  // test11 Modifiers (user 02:22)
            add(kItRushModsOpen);
            for (int i = 0; i < g_rush.Total(); ++i) add(kItRushSplit + i);
        } else {
            add(kItRushStart);
            add(kItRushRecord);
            add(kItRushPreset);
            add(kItRushArenaBoss);
            add(kItRushHud);
            add(kItRushHudX); add(kItRushHudY); add(kItRushHudScale);  // test11 (user 02:28): movable / sizable like the Style Meter display
            add(kItRushEdit);
            add(kItRushDiff);
            add(kItRushMode);  // test11 Modifiers (user 02:22)
            add(kItRushModsOpen);
            const auto ids = RushListIds(g_rushCfg.preset);
            for (int i = 0; i < (int)ids.size() && i < brush::kMaxEntries; ++i) add(kItRushEntry + i);
            if (g_rush.phase == brush::kDone) {
                add(kItRushSummary);
                for (int i = 0; i < g_rush.Total(); ++i) add(kItRushSplit + i);
                add(kItRushClear);
            }
        }
    } else if (p == uRushRecords) {
        const int n = RushRecCount();
        for (int pass = 0; pass < 2; ++pass)  // the normal records, then the assisted ones
            for (int i = 0; i < n && i < brush::kRecMax; ++i) { brush::RushRec r; if (RushRecAt(i, &r) && r.assisted == (pass == 1)) add(kItRushRecRow + i); }
    } else if (p == uRushPresets) {
        for (int q = 0; q < brush::kPresetCount; ++q) add(kItRushPresetPick + q);  // enum order = group order
    } else if (p == uRushArenas) {  // as 'Training - Choose an arena' (rematch.cpp ItemsPageTraining)
        add(kItListFilter);
        for (int it : RushArenaPickItems(true)) add(it);
        add(kItRushArenaFirst);
    } else if (p == uRushMods) {
        add(kItRushDiff);
        add(kItRushMode);
        add(kItRushKiColors);  // test12: the boss Ki bar colours on / off (B8: Boss Rush's own setting; Training draws them)
        const bool cancelOk = !RushCancelWhy();  // B8 (audit M11): rows that would do nothing are not listed (the Difficulty row says why)
        for (int i = 0; i < brush::kModCount; ++i)
            if (cancelOk || !IsRushCancelField(brush::ModPageOrder(i))) add(kItRushMod + brush::ModPageOrder(i));  // test12: the cancel lock first
    } else if (p == uRushEdit) {
        for (int i = 0; i < (int)g_rushCfg.custom.size(); ++i) add(kItRushEdEntry + i);
        add(kItRushAddOpen);
        add(kItRushCopy);
        if (!g_rushCfg.custom.empty()) add(kItRushClearList);
    } else {
        for (size_t i = 0; i < g_rows.size() && (int)i < kMaxRows; ++i) {
            const Row& r = g_rows[i];
            if ((r.route == rcore::kR || r.route == rcore::kH || r.route == rcore::kD) && r.missionId && r.fightStart) add(kItRushPick + (int)i);
        }
    }
    add(kItBack);
    return true;
}
const char* RushTitle(int p) {
    return p == uRush ? "Boss Rush" : p == uRushEdit ? "Boss Rush - Custom run" : p == uRushAdd ? "Boss Rush - Add a boss" : p == uRushMods ? "Boss Rush - Difficulty"
         : p == uRushPresets ? "Boss Rush - Choose a run" : p == uRushArenas ? "Boss Rush - Choose the run's arena" : p == uRushRecords ? "Boss Rush - Records" : nullptr;
}
const char* RushGroup(int item) {
    const int p = g_uiPages.page;
    if (p == uRush && (item == kItRushDiff || item == kItRushMode || item == kItRushModsOpen)) return "Rush modifiers";
    if (p == uRushMods) {
        const int f = item - kItRushMod;
        return item == kItRushDiff || item == kItRushMode ? "Difficulty (a preset fills the values in; changing one makes it Custom)"
             : (f >= brush::kMChance && f <= brush::kMTempoW) || f == brush::kMBaseSpd ? "Boss speed and speed events (a check every 1.5 - 3.5 s, none during an event; held while paused)"
             : f == brush::kMHpPct || f == brush::kMDmgPct ? "Boss health and damage"
             : f == brush::kMMomDmg || f == brush::kMMomSpd ? "Momentum (each later boss of the run)"
             : item == kItRushKiColors ? "Difficulty (a preset fills the values in; changing one makes it Custom)" : "Move cancelling and the cancel lock (editing one makes it Custom from this tier's values)";
    }
    if (p == uRushRecords) {
        brush::RushRec r;
        return RushRecAt(item - kItRushRecRow, &r) && r.assisted ? "Assisted runs (infinite health or other assists: kept apart, never a record)" : "Records";
    }
    if (p == uRush) {
        if (item == kItRushNow || item == kItRushEnd || item == kItRushStart || item == kItRushRecord) return g_rush.Active() ? "Run in progress" : "Run";
        if (item == kItRushPreset || item == kItRushArenaBoss || item == kItRushHud || item == kItRushHudPos || item == kItRushHudX || item == kItRushHudY || item == kItRushHudScale || item == kItRushEdit) return "Settings";
        if (item >= kItRushEntry && item < kItRushEntry + brush::kMaxEntries) return "Bosses in this run";
        if (item == kItRushSummary || item == kItRushClear || (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries))
            return g_rush.Active() ? "Bosses" : "Last run";
    }
    if (p == uRushPresets && item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) return brush::PresetGroup(item - kItRushPresetPick);
    if (p == uRushArenas) {
        if (item == kItRushArenaFirst) return "Other";
        if (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows) return "Arenas (A: fight the whole run here)";
        return nullptr;  // the list filter row
    }
    if (p == uRushEdit) return item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries ? "Custom run (Left / Right: move, A: remove)" : "Edit";
    if (p == uRushAdd) return "Bosses with Fight now (A: add / remove)";
    return nullptr;
}
bool RushRowText(int item, bool sel, const char* mk, char* out, size_t n, uint32_t* color) {
    if (!IsRushItem(item)) return false;
    RushLoad();
    const uint64_t now = Ms();
    char a[24], b[24];
    uint32_t c = sel ? cWhite : cGray;
    const brush::Run& r = g_rush;
    if (item == kItRushStart) {
        const auto ids = RushListIds(g_rushCfg.preset);
        snprintf(out, n, "%s Start: %s (%d boss%s)   A: start", mk, brush::PresetName(g_rushCfg.preset), (int)ids.size(), ids.size() == 1 ? "" : "es");
        c = sel ? cWhite : cGreen;
    } else if (item == kItRushPreset) snprintf(out, n, "%s Run: < %s >   A: all runs", mk, brush::PresetName(g_rushCfg.preset));
    else if (item == kItRushArenaBoss) {
        const std::string& pk = g_rushCfg.arenaBoss;
        const int ar = pk == brush::kArenaFirstBoss ? -1 : pk.empty() ? RushDefaultArenaRowCached() : RushRowById(pk);
        const char* w = ar >= 0 ? RushArenaPickWhy(ar) : nullptr;
        char need[96] = "";
        if (!RushHereSupported()) snprintf(need, sizeof need, "   (%s)", SummonNeedWhy());  // B8 (audit M24)
        snprintf(out, n, "%s Run arena: < %.48s%s >%s   A: all arenas", mk, RushArenaPickName(pk), pk.empty() ? " (default)" : "",
                 *need ? need : pk != brush::kArenaFirstBoss && ar < 0 ? "   (not in the catalogue)" : w ? "   (no trip there now)" : "");
    }
    else if (item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) {
        const int q = item - kItRushPresetPick;
        const int cnt = (int)RushListIds(q).size();
        snprintf(out, n, "%s %s %-26s %3d boss%s%s", mk, q == g_rushCfg.preset ? "(*)" : "   ", brush::PresetName(q), cnt, cnt == 1 ? "" : "es",
                 brush::PresetRandom(q) ? "  (random)" : "");
        c = sel ? cWhite : q == g_rushCfg.preset ? cGreen : cnt ? cGray : cDim;
    } else if (item == kItRushArenaFirst) {
        const bool on = g_rushCfg.arenaBoss == brush::kArenaFirstBoss;
        snprintf(out, n, "%s %s First boss's arena (its own Fight now, then the others there)", mk, on ? "(*)" : "   ");
        c = sel ? cWhite : on ? cGreen : cGray;
    } else if (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows) {
        const int row = item - kItRushArenaPick;
        if (row < 0 || (size_t)row >= g_rows.size()) snprintf(out, n, "%s ?", mk);
        else if (DlcLockForRow(row)) { snprintf(out, n, "%s X %s", mk, rcore::DlcLockRowName()); c = sel ? cWhite : cDim; }  // as Training's list
        else {  // Training's / Boss Matches' list row: favorite mark, name, region, status (rematch.cpp UiFillRowList)
            const Row& ar = g_rows[(size_t)row];
            const bool on = g_rushCfg.arenaBoss == ar.id || (g_rushCfg.arenaBoss.empty() && row == RushDefaultArenaRowCached());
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
        if (cancelWhy) snprintf(lock, sizeof lock, "   no move cancelling: %.30s", cancelWhy);
        else if (dm.v[brush::kMRecovery] != 100) snprintf(lock, sizeof lock, "   cancel lock %d %% / %d.%d s", dm.v[brush::kMCancelChance], dm.v[brush::kMCancelCd] / 1000, dm.v[brush::kMCancelCd] % 1000 / 100);
        snprintf(out, n, "%s Difficulty: < %s >%s%s", mk, brush::DiffName(g_rushCfg.difficulty), lock, RushModsSupported() || g_rushCfg.difficulty == brush::kDiffDefault ? "" : RushStockWhy());
        c = sel ? cWhite : g_rushCfg.difficulty == brush::kDiffDefault ? cGray : cOrange;
    } else if (item == kItRushKiColors) {
        const int on = RushKiColorsWant(), tr = RushKiColorsGet();
        char need[96] = "";
        if (tr < 0) snprintf(need, sizeof need, "   (%s)", NeedCombat());  // the Combat tool draws them
        snprintf(out, n, "%s Boss Ki bar colours: %s   (orange faster, blue slower, crimson overdrive, stock normal)%s", mk, on ? "ON" : "OFF", need);
        c = sel ? cWhite : tr < 0 ? cDim : on > 0 ? cGreen : cGray;
    } else if (item == kItRushMode) {
        snprintf(out, n, "%s Modifiers: < %s >", mk, brush::ModeName(g_rushCfg.mode));
        c = sel ? cWhite : g_rushCfg.mode == brush::kModeMixed ? cGray : cOrange;
    } else if (item == kItRushModsOpen) snprintf(out, n, "%s Difficulty values (%s)   A: open", mk, brush::DiffName(g_rushCfg.difficulty));
    else if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        const int f = item - kItRushMod;
        const brush::ModSpec& m = brush::ModInfo(f);
        snprintf(out, n, "%s %s: < %d%s >", mk, m.label, g_rushCfg.mods.v[f], m.unit);
        if (IsRushCancelField(f))
            if (const char* why = RushCancelWhy()) {  // B8 (audit M11): move cancelling runs in Enemy AI: without it these rows do nothing
                const size_t l = strlen(out);
                snprintf(out + l, l < n ? n - l : 0, "   (%s: no effect)", why);
                if (color) *color = sel ? cWhite : cDim;
                return true;
            }
        if (const int k = brush::ModKiColour(f)) {  // test12: the Ki bar colour this speed row shows, in that colour (rush_kicolor_calc.h)
            const size_t l = strlen(out);
            snprintf(out + l, l < n ? n - l : 0, "   Ki bar: %s", k == 1 ? "orange" : k == 2 ? "blue" : k == 3 ? "crimson" : "stock");
            const int vis = k == 1 ? N3RK_FAST : k == 2 ? N3RK_SLOW : k == 3 ? N3RK_OD : N3RK_STOCK;
            const N3RkRgb rgb = N3RkColor(vis, 0);
            if (!sel && vis != N3RK_STOCK) { if (color) *color = (uint32_t)rgb.b << 16 | (uint32_t)rgb.g << 8 | rgb.r; return true; }  // the menu's colours are 0xBBGGRR
        }
    }
    else if (item == kItRushRecord) {
        brush::RushRec rec;
        if (RushRecFind(RushRecSelKey(), false, &rec)) { snprintf(out, n, "%s Record: %s   A: all records", mk, brush::RecSummary(rec).c_str()); c = sel ? cWhite : rec.clears ? cYellow : cGray; }
        else snprintf(out, n, "%s Record: none yet for this run, difficulty and arena   A: all records", mk);
    } else if (item >= kItRushRecRow && item < kItRushRecRow + brush::kRecMax) {
        brush::RushRec rec;
        if (!RushRecAt(item - kItRushRecRow, &rec)) snprintf(out, n, "%s ?", mk);
        else {
            snprintf(out, n, "%s %-56.56s %s", mk, rec.name.c_str(), brush::RecSummary(rec).c_str());
            c = sel ? cWhite : rec.assisted ? cDim : rec.clears ? cYellow : cGray;
        }
    }
    else if (item == kItRushRoot) snprintf(out, n, "%s Boss Rush%s   A: open", mk, g_rush.Active() ? " (running)" : "");
    else if (item == kItRushHud) snprintf(out, n, "%s Boss Rush HUD: %s", mk, g_rushCfg.hud ? "ON" : "OFF");
    else if (item == kItRushHudPos) snprintf(out, n, "%s HUD position: < %s >", mk, brush::HudPosName(g_rushCfg.hudPos));
    else if (item == kItRushHudX || item == kItRushHudY) {
        char v[40]; brush::HudPlaceText(item == kItRushHudX ? RushPlace().x : RushPlace().y, item == kItRushHudX ? brush::kHudDefX : brush::kHudDefY, v, sizeof v);
        snprintf(out, n, "%s HUD %s: < %s >   A: default", mk, item == kItRushHudX ? "left/right" : "up/down", v);
    } else if (item == kItRushHudScale) snprintf(out, n, "%s HUD size: < %d %% >", mk, RushPlace().scale);
    else if (item == kItRushEdit) snprintf(out, n, "%s Edit custom run (%d boss%s)   A: open", mk, (int)g_rushCfg.custom.size(), g_rushCfg.custom.size() == 1 ? "" : "es");
    else if (item == kItRushNow) {
        const brush::Entry* e = r.Current();
        snprintf(out, n, "%s %s (%s) %d/%d  %s  %.40s", mk, r.label.c_str(), r.diff.c_str(), r.cur + 1, r.Total(), brush::TimeText(r.Elapsed(now), a, sizeof a), e ? e->name.c_str() : "");
        c = sel ? cWhite : cCyan;
    } else if (item == kItRushEnd) { snprintf(out, n, "%s End run   A: end (asks first)", mk); c = sel ? cWhite : cOrange; }
    else if (item == kItRushSummary) {
        if (r.outcome == brush::kDiedEnd)
            snprintf(out, n, "%s %s (%s): %.100s  %s", mk, r.label.c_str(), r.diff.c_str(), r.why, brush::TimeText(r.Elapsed(now), a, sizeof a));
        else
            snprintf(out, n, "%s %s (%s): %s  %d/%d bosses  %s", mk, r.label.c_str(), r.diff.c_str(), brush::OutcomeText(r.outcome), r.Cleared(), r.Total(),
                     brush::TimeText(r.Elapsed(now), a, sizeof a));
        if (const char* nb = RushRecNote(); nb[0]) { const size_t k = strlen(out); snprintf(out + k, k < n ? n - k : 0, "  %s", nb); }
        c = sel ? cWhite : r.outcome == brush::kCleared ? cGreen : cOrange;
    } else if (item == kItRushClear) snprintf(out, n, "%s Clear the result   A: clear", mk);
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
    } else if (item == kItRushAddOpen) snprintf(out, n, "%s Add a boss (%d/%d)   A: open", mk, (int)g_rushCfg.custom.size(), brush::kMaxEntries);
    else if (item == kItRushCopy) snprintf(out, n, "%s Copy from: < %s >   A: copy into the custom run", mk, brush::PresetName(g_rushCopySrc));
    else if (item == kItRushClearList) snprintf(out, n, "%s Clear the custom run   A: clear (asks first)", mk);
    else if (item >= kItRushPick && item < kItRushPick + kMaxRows) {
        const int row = item - kItRushPick;
        if (row < 0 || (size_t)row >= g_rows.size()) snprintf(out, n, "%s ?", mk);
        else {
            const int at = brush::IndexOf(g_rushCfg.custom, g_rows[(size_t)row].id);
            if (DlcLockForRow(row)) {  // test11 (user 2:18): blocked exactly as the Boss Matches / Training lists show it (rematch.cpp UiFillRowList)
                snprintf(out, n, "%s X %s", mk, rcore::DlcLockRowName());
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
const char* RushFooter(int item) {
    static char f[320];
    if (item == kItListFilter && g_uiPages.page == uRushArenas) {  // the arena picker's list filter (Training's own filter row)
        if (g_msg[0]) return g_msg;
        snprintf(f, sizeof f, "List: %s. A / Left / Right cycles All, Multi, each era, Dojos, Scrolls and Favorites "
                 "(Scrolls is empty here: a Picture Scroll has no boss arena). Right on a row marks a favorite, Left unmarks it.", ListFilterLabel());
        return f;
    }
    if (!IsRushItem(item)) return nullptr;
    if (g_msg[0]) return g_msg;
    if (item == kItRushStart) return "Fights every boss of the run in order, all in the Run arena (you are sent there; each boss is summoned there). A kill moves on to the next boss after 4 s; a death ends the run. Solo; bosses of a DLC you do not own are left out.";
    if (item == kItRushPreset) return "Left / Right: the next / previous run. A: every run, grouped (story, short runs, random, game part, era, kind, your own). Saved.";
    if (item >= kItRushPresetPick && item < kItRushPresetPick + brush::kPresetCount) {
        snprintf(f, sizeof f, "%s A: pick it.", brush::PresetHelp(item - kItRushPresetPick));
        return f;
    }
    if (item == kItRushArenaFirst) return "The run's first boss is fought by its own Fight now; every later boss is summoned in that arena. A: pick it.";
    if (item >= kItRushArenaPick && item < kItRushArenaPick + kMaxRows) {
        const int row = item - kItRushArenaPick;
        if (const char* dlc = DlcLockForRow(row)) return dlc;
        const brush::TripKind k = RushTripKind(row);
        if (k == brush::kTripNoBoss) return "Fight now's 'Train in this arena' trip takes you there with no boss; then each boss of the run is summoned there. A: pick it / Right: favorite / Left: unfavorite / B: back.";
        if (k == brush::kTripTravel) return "The arena trip takes you there (the arena's own boss waits), then the run's summon replaces that boss. A: pick it / Right: favorite / Left: unfavorite / B: back.";
        snprintf(f, sizeof f, "No trip to this arena now: %.150s. Right: favorite / Left: unfavorite / B: back.", RushTrainTripWhy(row));
        return f;
    }
    if (item == kItRushHud) return "The run's own HUD, drawn in the game's frame: run timer, boss k/N and name, the boss's timer, difficulty, the live speed event, 'Next: <boss> in N', the last splits, and an end-of-run card with every split. Saved.";
    if (item == kItRushHudX) return "Where the Boss Rush HUD sits across the screen (its right edge): 0% = left edge, 100% = right edge. 1% steps, as the Style meter's row. A: back to the default place (99 %). Applies at once. Saved ([BossRush] HudX).";
    if (item == kItRushHudY) return "Where the Boss Rush HUD sits down the screen (its top): 0% = top, 100% = bottom. 1% steps, as the Style meter's row. A: back to the default place (20 %). Applies at once. Saved ([BossRush] HudY).";
    if (item == kItRushHudScale) return "Size of the Boss Rush HUD during a run, the Style meter size steps (50 - 200 %). A: 100 %. Applies at once. Saved ([BossRush] HudScale).";
    if (item == kItRushHudPos) return "Where the HUD sits: Left (under the health bars), Right (under the corner note) or Top centre. Never over the game's bottom HUD. Saved.";
    if (item == kItRushEdit) return "Pick your own bosses and their order (up to 96). Saved beside the mod (Nioh3BossRush_lists.txt).";
    if (item == kItRushNow) return "Run timer: from the start of the run. Each boss's time runs from the previous kill (loading included).";
    if (item == kItRushEnd) return "Stops the run here and shows the summary. You stay where you are (a boss already requested still loads).";
    if (item == kItRushArenaBoss) return "Every boss of the run is fought here. A: every arena with a Fight now start point, grouped by region (filter and favorites; Left / Right steps through them A-Z). You are sent there, then each boss is summoned once you are in it. A failed trip or summon is tried once more, then the run ends. Saved.";
    if (item == kItRushKiColors) return "During a Boss Rush fight the boss's Ki bar takes the colour of the speed phase: orange faster, blue slower, crimson overdrive, stock at normal speed (the speed rows below show theirs). A: on / off at once, no restart. Saved (Boss Rush settings; the Combat tool draws the colours).";
    if (item == kItRushMode) return "Which modifiers the run uses (the difficulty sets their values): Mixed = every speed phase and move cancelling; Fast / Slow / Overdrive only = that phase only, no move cancelling; Cancels only = move cancelling only, no speed phases; None = neither. Health and damage stay the difficulty's. Saved.";
    if (item == kItRushDiff) return "Boss health and damage are the base game's, very lightly raised: health 100 / 102 / 104 / 106 %, damage 100 / 102 / 104 / 106 % (Default / Veteran / Demon / Nightmare; Custom health 100 - 150 %, damage 50 - 300 %). The harder tiers mainly add speed phases and move cancelling (see Difficulty values). Saved.";
    if (item == kItRushModsOpen) return "Every Rush modifier value. Changing one makes the difficulty Custom. Only while a Boss Rush runs; stock again when it ends.";
    if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        static const char* const h[brush::kModCount] = {
            "How busy the speed phases are: a higher chance = shorter normal phases between them (6 - 12 s). Boss speed stays 50 - 170 %.",
            "Below 40 % boss HP the chance per check gets this much more.",
            "How often a faster phase (6 - 10 s) is picked, relative to the other weights.",
            "Boss animation speed during a faster phase.",
            "How often a slower phase (6 - 9 s) is picked.",
            "Boss animation speed during a slower phase.",
            "How often overdrive is picked (half this weight): a short 4 - 6 s peak, then no overdrive for 20 s.",
            "Boss animation speed during overdrive.",
            "Not used since test11 (overdrive is 4 - 6 s).",
            "Added to the faster weight (the tempo flip is gone since test11).",
            "The boss's max health: its base-game health (learned in its own mission) x this. Never below 100 %.",
            "The boss's HP damage to you.",
            "Each later boss of the run deals this much more damage (boss 3 = +2 steps).",
            "Each later boss of the run plays this much faster between events.",
            "Sets the boss's decide frame (AttackRecoveryPct) through the Combat tool during the run, then restores it: lower = the boss cancels its recovery sooner. The Combat tool arms its hook (stock until a run sets it); [BossRush] MoveCancel = 1 arms it at game start.",
            "The boss's animation speed between events (momentum adds to it). Event speeds are relative to it; everything stays 50 - 170 %.",
            "Each boss attack rolls this chance to cancel early (the move cancelling value above); otherwise it plays out like stock. 100 = every attack.",
            "After an early cancel that boss plays every attack stock for this long, so cancels never chain. 0 = no wait.",
        };
        return h[item - kItRushMod];
    }
    if (item == kItRushRoot) return "Boss Rush: fight a run of beaten bosses back to back (presets or your own list).";
    if (item == kItRushRecord) return "Your best for this run, difficulty and arena: the best clear time, else the furthest boss beaten. Runs with infinite health or other assists on are kept apart and never replace it. A: every record. Kept on this PC (Nioh3BossRush_records.tsv).";
    if (item >= kItRushRecRow && item < kItRushRecRow + brush::kRecMax) {
        brush::RushRec rec;
        if (!RushRecAt(item - kItRushRecRow, &rec)) return "";
        char a[24];
        if (rec.clears) snprintf(f, sizeof f, "Best clear %s on %s%s. %d clear%s of %d run%s, last run %s.%s", brush::TimeText(rec.bestMs, a, sizeof a), rec.bestDate.c_str(),
                                 rec.bestDeaths ? (", " + std::to_string(rec.bestDeaths) + " deaths").c_str() : "", rec.clears, rec.clears == 1 ? "" : "s", rec.attempts,
                                 rec.attempts == 1 ? "" : "s", rec.lastDate.c_str(), rec.assisted ? " Assisted: kept apart." : "");
        else snprintf(f, sizeof f, "Not cleared yet: furthest %d of %d bosses. %d run%s, last run %s.%s", rec.reach, rec.total, rec.attempts, rec.attempts == 1 ? "" : "s",
                      rec.lastDate.c_str(), rec.assisted ? " Assisted: kept apart." : "");
        return f;
    }
    if (item == kItRushSummary || (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries)) {
        if (g_rush.Active()) return "Each boss: its time from the previous kill (loading included). A death ends the run.";
        snprintf(f, sizeof f, "Last run: %s.", g_rush.why[0] ? g_rush.why : brush::OutcomeText(g_rush.outcome));
        return f;
    }
    if (item == kItRushClear) return "Removes the last run's result from this page.";
    if (item >= kItRushEntry && item < kItRushEntry + brush::kMaxEntries) return "Bosses that are not ready are skipped when the run starts (Start says how many).";
    if (item >= kItRushEdEntry && item < kItRushEdEntry + brush::kMaxEntries) return "Left / Right moves this boss earlier / later. A removes it.";
    if (item == kItRushAddOpen) return "Every boss with a Fight now. A adds it at the end of the custom run, A again removes it.";
    if (item == kItRushCopy) return "Left / Right picks a preset; A replaces the custom run with its bosses (asks first if the list is not empty).";
    if (item == kItRushClearList) return "Removes every boss from the custom run.";
    if (item >= kItRushPick && item < kItRushPick + kMaxRows) return "A: add this boss at the end of the custom run, or remove it. Bosses not ready yet can be added; they are skipped at the start.";
    return "";
}

// ---- menu: actions (UI worker) ----
void RushSetMsgSaved(const char* what) {
    const bool ok = RushSave();
    snprintf(g_msg, sizeof g_msg, ok ? "%s Saved." : "%s (could not save the file; kept for this session)", what);
}
// 0 = not a Boss Rush item, 1 = handled (menu stays), 2 = handled, close the menu
int RushStart(int item) {
    if (g_rush.Active()) { snprintf(g_msg, sizeof g_msg, "A run is already on."); return 1; }
    if (const char* why = RushToolsWhy()) { snprintf(g_msg, sizeof g_msg, "Boss Rush %s.", why); g_confirm = -9; return 1; }
    if (!g_bosses) { snprintf(g_msg, sizeof g_msg, "Boss Rush %s (death detection).", NeedSummon()); g_confirm = -9; return 1; }
    if (!(g_bosses->caps & N3_BOSSES_CAP_PLAYERDIED)) { snprintf(g_msg, sizeof g_msg, "Boss Rush needs death detection, which is unavailable on this game build."); g_confirm = -9; return 1; }
    if (const char* why = Gates(0)) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why); g_confirm = -9; return 1; }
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
    static char needSum[112];
    snprintf(needSum, sizeof needSum, "the run's summon %s", SummonNeedWhy());  // B8 (audit M24)
    const char* arenaWhy = !RushHereSupported() ? needSum
                         : arenaRow < 0 ? (g_rushCfg.arenaBoss.empty() ? "no arena can be reached now (pick one: Run arena > A)" : "the run's arena is not in the boss catalogue")
                         : arenaRow != entries[0].row || CanMatchArena(arenaRow) ? RushArenaPickWhy(arenaRow) : nullptr;  // test11: the first boss's own Fight now only when Boss Matches can start it
    if (arenaWhy) { snprintf(g_msg, sizeof g_msg, "Run arena %.60s: %.150s.", RushArenaPickName(g_rushCfg.arenaBoss), arenaWhy); g_confirm = -9; return 1; }
    if (g_confirm != item) {
        g_confirm = item;
        char skip[200] = "";
        if (skipped) snprintf(skip, sizeof skip, " %d skipped (%.120s%s).", skipped, firstWhy.c_str(), skipped > 1 ? ", ..." : "");
        snprintf(g_msg, sizeof g_msg, "Start %s, %s, all in %.40s's arena: %d boss%s.%s%s A death ends the run. A confirm / B back.", brush::PresetName(g_rushCfg.preset),
                 brush::DiffName(g_rushCfg.difficulty), g_rows[(size_t)arenaRow].name, (int)entries.size(), entries.size() == 1 ? "" : "es", skip,
                 g_rushCfg.difficulty != brush::kDiffDefault && !RushModsSupported() ? RushStockWhy() : "");
        return 1;
    }
    g_confirm = -9;
    if (!brush::Begin(g_rush, entries, brush::PresetName(g_rushCfg.preset), Ms())) { snprintf(g_msg, sizeof g_msg, "The run could not start."); return 1; }
    g_rushEndCard = brush::EndCard{}; g_rushSummaryUntil = 0;  // a new run: the last run's end card is gone
    g_rushWin.Disarm();
    g_rushTitle = rcore::TitleWatch{};
    g_rush.diff = brush::DiffName(g_rushCfg.difficulty);
    g_rushRunArena = arenaRow;
    g_rushArenaAnyMission.store(false);
    g_rushTripKind = brush::kTripNone;
    if (brush::PresetRandom(g_rushCfg.preset)) RushReshuffle();  // this run plays the shown draw; the next start gets a new one
    g_rushSeed = (uint32_t)Ms() * 2654435761u + 1;
    g_rushModsBoss = -1;
    g_rushLastHere = false;
    g_rushTrip.on = false;
    g_rushGate.Reset();
    g_rushArenaFailIdx = -1;
    g_rushArenaFails = 0;
    Log("BossRush: every boss in %s's arena (%s, %s)", g_rows[(size_t)arenaRow].name, g_rows[(size_t)arenaRow].id,
        arenaRow == entries[0].row ? "the first boss's Fight now" : RushTripKind(arenaRow) == brush::kTripNoBoss ? "no-boss trip" : "the Trips tool's travel");
    g_rushDeathSeen = PlayerDeaths();
    ToolsHold(true);  // the tools tick (the Bosses tool's death / boss-mode samples) while the run is on
    g_rushLossSeen = TripsLosses();
    { const int ri = ReturnInfo(); g_rushRetPrev = ri > 0 ? ri : 0; }  // a defeated bit left from an earlier swap is not this run's win
    g_rushWait[0] = 0;
    g_msg[0] = 0;
    for (const auto& w : skipLog) Log("BossRush: skipped %s", w.c_str());
    Log("BossRush: start %s, difficulty %s, modifiers %s (%s), %d bosses (%d skipped%s%s), a death ends the run; player Infinite health %s", g_rush.label.c_str(), g_rush.diff.c_str(), brush::ModeName(g_rushCfg.mode), brush::ModsText(g_rushCfg.mods).c_str(), g_rush.Total(), skipped, skipped ? ": " : "", skipped ? firstWhy.c_str() : "", [] { const int v = CantDieGet(); return v < 0 ? "? (Training off)" : v == 2 ? "CAN'T DIE" : v ? "ON" : "OFF"; }());
    ToastF(cGreen, 6000, "Boss Rush: %s, %d bosses. First: %s", g_rush.label.c_str(), g_rush.Total(), g_rush.e[0].name.c_str());
    return 2;  // the menu closes so the game runs and the first request passes its gates
}
int RushAct(int item) {
    if (!IsRushItem(item)) return 0;
    RushLoad();
    if (item == kItRushStart) return RushStart(item);
    if (item == kItRushPreset) { g_uiPages.Enter(uRushPresets, g_sel); g_sel = g_rushCfg.preset; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushArenaBoss) {
        const int cur = g_rushCfg.arenaBoss == brush::kArenaFirstBoss ? -1 : g_rushCfg.arenaBoss.empty() ? RushDefaultArenaRow() : RushRowById(g_rushCfg.arenaBoss);
        g_uiPages.Enter(uRushArenas, g_sel); g_confirm = -9; g_msg[0] = 0;
        const auto items = RushArenaPickItems(true);  // the page: the list filter, the arenas, "First boss's arena"
        int at = cur < 0 ? 1 + (int)items.size() : 0;  // the current arena filtered out: the filter row
        for (size_t i = 0; i < items.size(); ++i) if (items[i] - kItRushArenaPick == cur) at = 1 + (int)i;
        g_sel = at;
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
        g_rushCfg.arenaBoss = row >= 0 ? std::string(g_rows[(size_t)row].id) : std::string(brush::kArenaFirstBoss);
        if (g_rush.Active()) g_rushRunArena = RushArenaRowFor(g_rushCfg.arenaBoss, g_rush.e[0].id);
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
    if (item == kItRushModsOpen) { g_uiPages.Enter(uRushMods, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushDiff || item == kItRushMode || (item >= kItRushMod && item < kItRushMod + brush::kModCount)) { g_confirm = -9; RushChange(item, item == kItRushDiff || item == kItRushMode ? 1 : 0); return 1; }
    if (item == kItRushRoot) { g_uiPages.Enter(uRush, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
    if (item == kItRushRecord) {
        g_uiPages.Enter(uRushRecords, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0;
        if (!RushRecCount()) snprintf(g_msg, sizeof g_msg, "No records yet: finish a Boss Rush (cleared, or as far as you get).");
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
        g_msg[0] = 0;
        return 1;
    }
    if (item == kItRushClear) { if (!g_rush.Active()) g_rush = brush::Run{}; g_sel = 0; g_msg[0] = 0; return 1; }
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
        ids.push_back(brush::kArenaFirstBoss);
        std::string cur = g_rushCfg.arenaBoss;
        if (cur.empty()) { const int d = RushDefaultArenaRow(); cur = d >= 0 ? std::string(g_rows[(size_t)d].id) : std::string(); }
        size_t at = ids.size() - 1;
        bool found = false;
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == cur) { at = i; found = true; }
        at = found ? (at + (dir < 0 ? ids.size() - 1 : 1)) % ids.size() : 0;
        g_rushCfg.arenaBoss = ids[at];
        if (g_rush.Active()) g_rushRunArena = RushArenaRowFor(g_rushCfg.arenaBoss, g_rush.e[0].id);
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
        if (g_rush.Active()) g_rush.diff = brush::DiffName(g_rushCfg.difficulty);
        snprintf(w, sizeof w, "Difficulty: %s%s.", brush::DiffName(g_rushCfg.difficulty), g_rush.Active() ? " (applies now)" : "");
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushMode) {  // test11 Modifiers (user 02:22)
        g_rushCfg.mode = (g_rushCfg.mode + (dir < 0 ? brush::kModeCount - 1 : 1)) % brush::kModeCount;
        g_confirm = -9;
        char w[96];
        snprintf(w, sizeof w, "Modifiers: %s%s.", brush::ModeName(g_rushCfg.mode), g_rush.Active() ? " (applies now)" : "");
        if (g_rush.Active()) Log("BossRush: modifiers mode -> %s during the run", brush::ModeName(g_rushCfg.mode));
        RushSetMsgSaved(w);
        return true;
    }
    if (item >= kItRushMod && item < kItRushMod + brush::kModCount) {
        const int f = item - kItRushMod;
        if (!dir) return true;
        const brush::ModSpec& m = brush::ModInfo(f);
        g_rushCfg.mods.v[f] = brush::ClampMod(f, g_rushCfg.mods.v[f] + (dir > 0 ? m.step : -m.step));
        g_rushCfg.difficulty = brush::kDiffCustom;
        if (g_rush.Active()) g_rush.diff = brush::DiffName(brush::kDiffCustom);
        char w[96];
        snprintf(w, sizeof w, "%s: %d%s (Custom).", m.label, g_rushCfg.mods.v[f], m.unit);
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushHud) {
        g_rushCfg.hud = dir == 0 ? !g_rushCfg.hud : dir > 0;
        RushSetMsgSaved(g_rushCfg.hud ? "Boss Rush HUD ON." : "Boss Rush HUD OFF.");
        return true;
    }
    if (item == kItRushHudPos) {
        g_rushCfg.hudPos = brush::HudPosStep(g_rushCfg.hudPos, dir == 0 ? 1 : dir);
        char w[64];
        snprintf(w, sizeof w, "Boss Rush HUD: %s.", brush::HudPosName(g_rushCfg.hudPos));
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
        Log("BossRush: HUD place x %d y %d size %d %% (menu)", g_rushPlace.x, g_rushPlace.y, g_rushPlace.scale);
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
