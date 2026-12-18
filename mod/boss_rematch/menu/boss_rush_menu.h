// Boss Rush v1 (own top tab in the Engine Fix menu: hosted page uRush). Included by rematch.cpp inside its UI namespace, after ItemAdd and
// before ItemsBase. Pure rules: ../boss_rush_core.h (presets, custom list, run state, win / death observers).
//
// Pages: uRush (start / preset / overlay / Rush modifiers = the Boss Matches pre-pick rows / the run's bosses / running splits / last result), uRushEdit (the custom list: Left /
// Right moves a boss, A removes it, add / copy a preset / clear), uRushAdd (every Fight now boss of the catalogue, A adds or removes).
// The driver (RushTickImpl, UI worker ~33 ms) requests each boss with the existing Boss Matches Fight now request (Post kReqFight), only
// when the menu's own gates are clear (Gates(), nothing pending); it never writes game memory. Deaths come from the game-thread observer
// (RushObserveTick, a passive player status read) and always end the run; wins from BossBattleModeEnd (fight::g_ends) or Training's in-place "boss defeated" bit.
// Saved: Nioh3BossRematch_bossrush.txt beside the ini (preset, overlay, custom list; a v1 on_death line is ignored).
#include "../boss_rush_core.h"

constexpr int uRush = 980, uRushEdit = 981, uRushAdd = 982;
constexpr int kItRushStart = 0xF5000, kItRushPreset = 0xF5001, kItRushOverlay = 0xF5003, kItRushEnd = 0xF5004,
              kItRushEdit = 0xF5005, kItRushNow = 0xF5006, kItRushSummary = 0xF5007, kItRushClear = 0xF5008, kItRushAddOpen = 0xF5009,
              kItRushCopy = 0xF500A, kItRushClearList = 0xF500B, kItRushRoot = 0xF500C;  // kItRushRoot: the standalone (F7) menu's first page
constexpr int kItRushEntry = 0xF5100;   // + list index (the run's bosses before a start)
constexpr int kItRushEdEntry = 0xF5200; // + custom list index (editor)
constexpr int kItRushSplit = 0xF5300;   // + run entry index (running / last result)
constexpr int kItRushPick = 0xF5400;    // + catalogue row (add page)
static_assert(kItRushPick + kMaxRows <= 0xF5800, "Boss Rush add rows stay inside their range");
static_assert(brush::kMaxEntries <= 0x100, "Boss Rush list rows stay inside their range");
bool IsRushPage(int p) { return p == uRush || p == uRushEdit || p == uRushAdd; }
bool IsRushItem(int item) { return item >= kItRushStart && item < 0xF5800; }
bool RushChange(int item, int dir);
// Rush modifiers = the Boss Matches page's own pre-pick rows (AddBossFightItems), the same item ids: the same row text, the same
// Left / Right / A handlers and the same saved values (Training's death / no-finisher / tuning config, [Rematch] level sync). They are
// not copies: every rush fight is a Boss Matches Fight now and reads them exactly as a normal Boss Match does.
bool IsRushModifier(int item) {
    if (item == kItLevelSync || item == kItDeathCut || item == kItDeathBlow || item == kItDeathLoot || item == kItNoFin || item == kItFinT || item == kItHp0W)
        return true;  // the rows AddBossFightItems adds (IsFightRule's list; that one is defined later, outside this namespace)
    const int dr = PstDarkRealmItem(), dn = PstDarkNowItem();
    return (dr && item == dr) || (dn && item == dn);
}

brush::Settings g_rushCfg;
bool g_rushCfgLoaded = false;
brush::Run g_rush;
brush::WinWatch g_rushWin;
rcore::TitleWatch g_rushTitle;
int g_rushCopySrc = brush::kStory;
uint32_t g_rushDeathSeen = 0, g_rushRefusals0 = 0, g_rushStarts0 = 0;
long g_rushFights0 = 0;
int g_rushRetPrev = 0;
char g_rushWait[96] = "";  // gate the queued boss is waiting on (shown in the menu and the overlay)
uint64_t g_rushDoneShowUntil = 0;
SRWLOCK g_rushOvLock = SRWLOCK_INIT;
char g_rushOv[2][64] = {};
uint32_t g_rushOvC[2] = {};
int g_rushOvN = 0;

std::wstring RushPath() { return DataPath(L"Nioh3BossRematch_bossrush.txt"); }
void RushLoad() {
    if (g_rushCfgLoaded) return;
    g_rushCfgLoaded = true;
    std::string text;
    if (ReadText(RushPath(), text)) brush::LoadText(text, g_rushCfg);
    if (g_rushCfg.preset < 0 || g_rushCfg.preset >= brush::kPresetCount) g_rushCfg.preset = brush::kStory;
    Log("BossRush: settings loaded (preset %s, %d custom)", brush::PresetKey(g_rushCfg.preset), (int)g_rushCfg.custom.size());
}
bool RushSave() {  // the complete file or the old one: a temp file, then an atomic replace (as the favorites file)
    const std::string text = brush::SaveText(g_rushCfg);
    const std::wstring path = RushPath(), tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log("BossRush: settings NOT saved (%lu)", GetLastError()); return false; }
    DWORD wrote = 0;
    const bool ok = WriteFile(h, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size();
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        Log("BossRush: settings NOT saved");
        return false;
    }
    return true;
}
int RushRowById(const std::string& id) {
    for (size_t i = 0; i < g_rows.size(); ++i) if (id == g_rows[i].id) return (int)i;
    return -1;
}
const char* RushNameOf(const std::string& id) { const int r = RushRowById(id); return r >= 0 ? g_rows[(size_t)r].name : id.c_str(); }
// the ids of the selected run (preset from the live catalogue, or the custom list)
std::vector<std::string> RushListIds(int preset) {
    return preset == brush::kCustom ? g_rushCfg.custom : brush::PresetIds(preset, g_rows);
}
// nullptr = this boss can be requested now (the same checks as Boss Matches' arena Fight now), else the reason
const char* RushRowWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (r.route == rcore::kE) return "a Picture Scroll has no boss arena";
    if ((r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) || !r.missionId) return "no Fight now route";
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    const uint8_t st = g_status[(size_t)row].load();
    if (st == 0) return "progress not read yet (open Boss Matches once)";
    if (st != 2) return "not beaten yet on this save";
    return CanArena(row);  // Boss Matches' arena Fight now checks (CanMatchArena without its progress fallback: beaten bosses only)
}
const char* RushIdWhy(const std::string& id) { return brush::ValidId(id) ? RushRowWhy(RushRowById(id)) : "bad boss id"; }

// ---- the driver (UI worker) ----
void RushPublish(uint64_t now) {
    char l[2][64] = {};
    uint32_t c[2] = {};
    int n = 0;
    char a[24], b[24];
    const brush::Run& r = g_rush;
    if (g_rushCfg.overlay && r.Active()) {
        const brush::Entry* e = r.Current();
        snprintf(l[0], 64, "Boss Rush %d/%d | %s", r.cur + 1, r.Total(), brush::TimeText(r.Elapsed(now), a, sizeof a));
        c[0] = cCyan;
        const int secs = brush::NextInSecs(r, now);
        if (r.phase == brush::kQueued && secs > 0) snprintf(l[1], 64, "Next: %.40s in %d", e ? e->name.c_str() : "?", secs);
        else if (r.phase == brush::kQueued) snprintf(l[1], 64, "Next: %.36s | %s", e ? e->name.c_str() : "?", g_rushWait[0] ? "waiting" : "now");
        else if (r.phase == brush::kStarting) snprintf(l[1], 64, "%.36s | starting", e ? e->name.c_str() : "?");
        else snprintf(l[1], 64, "%.36s | %s", e ? e->name.c_str() : "?", brush::TimeText(r.Segment(now), b, sizeof b));
        c[1] = r.phase == brush::kFighting ? cWhite : cGray;
        n = 2;
    } else if (g_rushCfg.overlay && r.phase == brush::kDone && now < g_rushDoneShowUntil) {
        snprintf(l[0], 64, "Boss Rush %s | %s", brush::OutcomeText(r.outcome), brush::TimeText(r.Elapsed(now), a, sizeof a));
        if (r.outcome == brush::kDiedEnd) snprintf(l[1], 64, "%.63s", r.why);
        else snprintf(l[1], 64, "%d/%d bosses", r.Cleared(), r.Total());
        c[0] = r.outcome == brush::kCleared ? cGreen : cOrange;
        c[1] = cWhite;
        n = 2;
    }
    AcquireSRWLockExclusive(&g_rushOvLock);
    memcpy(g_rushOv, l, sizeof l); memcpy(g_rushOvC, c, sizeof c); g_rushOvN = n;
    ReleaseSRWLockExclusive(&g_rushOvLock);
}
void RushEnd(brush::Outcome o, const char* why) {
    const uint64_t now = Ms();
    brush::Finish(g_rush, o, now, why);
    g_rushWin.Disarm();
    g_rushWatch.store(false);
    g_rushWait[0] = 0;
    g_rushDoneShowUntil = now + 15000;
    char a[24];
    Log("BossRush: %s - %s after %s, %d/%d bosses", brush::OutcomeText(o), why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a),
        g_rush.Cleared(), g_rush.Total());
    for (int i = 0; i < g_rush.Total(); ++i) {
        const brush::Entry& e = g_rush.e[(size_t)i];
        Log("BossRush:   %2d. %-40s %s%s", i + 1, e.name.c_str(), e.cleared ? brush::TimeText(e.splitMs, a, sizeof a) : "-", e.cleared ? "" : e.deaths ? " (died)" : " (not cleared)");
    }
    if (o == brush::kDiedEnd) ToastF(cOrange, 10000, "Boss Rush: %s after %s", why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a));
    else ToastF(o == brush::kCleared ? cGreen : cOrange, 10000, "Boss Rush %s: %d/%d in %s (%s)", brush::OutcomeText(o), g_rush.Cleared(), g_rush.Total(),
           brush::TimeText(g_rush.Elapsed(now), a, sizeof a), why ? why : "");
}
// Post the current boss with the menu's arena Fight now request. false + why = the run cannot go on.
bool RushPostCurrent(char* why, size_t n) {
    brush::Entry& e = g_rush.e[(size_t)g_rush.cur];
    const int row = RushRowById(e.id);  // the catalogue is fixed for the session; the id is re-checked all the same
    if (const char* w = RushRowWhy(row)) { snprintf(why, n, "%s: %s", e.name.c_str(), w); return false; }
    e.row = row;
    SetPracticeNext(0);
    g_arenaOnlyRow.store(-1);
    g_rushRefusals0 = g_refusals.load();
    g_rushStarts0 = g_fightStarts.load();
    g_rushFights0 = fight::g_fights;
    if (!Post(kReqFight, row, "Boss Rush")) { snprintf(why, n, "%s: request refused", e.name.c_str()); return false; }
    g_rushWin.Arm(fight::g_ends);
    return true;
}
void RushTickImpl() {
    const uint64_t now = Ms();
    RushLoad();
    brush::Run& r = g_rush;
    if (!r.Active()) { g_rushWatch.store(false); RushPublish(now); return; }
    const int ri = ReturnInfo();  // Nioh3Training in-place swap: bit 2 = the swapped-in boss is dead
    const bool retWon = ri > 0 && (ri & 2) && !(g_rushRetPrev & 2);
    g_rushRetPrev = ri > 0 ? ri : 0;
    const Snap s = ReadSnap();
    if (!g_live.load()) { RushEnd(brush::kFailed, "Boss Matches stopped"); RushPublish(now); return; }
    if (g_rushTitle.StepSnap(true, s.player, s.gm != 0, s.st[2] != 0, now)) { RushEnd(brush::kAborted, "returned to the title"); RushPublish(now); return; }
    // a death always ends the run, before anything else this tick (a win settling at the same time does not count). The run is
    // finished from here on, so the game's retry / Training's auto-retry that follows is just a fight outside the run.
    if (const uint32_t d = g_rushDeathCount.load(); g_rushDeathSeen != d) {
        g_rushDeathSeen = d;
        if (brush::Died(r, now)) { g_rushWatch.store(false); RushEnd(brush::kDiedEnd, r.why); RushPublish(now); return; }
    }
    if (r.phase == brush::kQueued) {
        if (brush::WantPost(r, now)) {
            const char* gate = g_req.load() ? "a request is pending" : Gates(s, false);
            if (gate) snprintf(g_rushWait, sizeof g_rushWait, "%s", gate);
            else {
                char why[160];
                g_rushWait[0] = 0;
                if (!RushPostCurrent(why, sizeof why)) { RushEnd(brush::kFailed, why); RushPublish(now); return; }
                brush::Posted(r, now);
                Log("BossRush: %d/%d %s requested (Fight now)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
            }
        }
    } else if (r.phase == brush::kStarting) {
        if (g_refusals.load() != g_rushRefusals0) {
            char why[200];
            AcquireSRWLockShared(&g_lock);
            snprintf(why, sizeof why, "%s: %s", r.e[(size_t)r.cur].name.c_str(), g_last);
            ReleaseSRWLockShared(&g_lock);
            RushEnd(brush::kFailed, why);
            RushPublish(now);
            return;
        }
        if (g_fightStarts.load() != g_rushStarts0 || fight::g_fights != g_rushFights0) { brush::Started(r); Log("BossRush: %s started", r.e[(size_t)r.cur].name.c_str()); }
        else if (brush::StartTimedOut(r, now)) { RushEnd(brush::kFailed, "the boss did not start within 2 minutes"); RushPublish(now); return; }
    }
    if (r.phase == brush::kFighting) {
        const bool hold = RosterStillPending();  // Training still owns a multi-boss roster: an intermediate end is not the win
        if (g_rushWin.Step(fight::g_ends, fight::g_fights, fight::g_active != 0, now, brush::kWinSettleMs, hold) || retWon) {
            char a[24];
            const std::string name = r.e[(size_t)r.cur].name;
            g_rushWin.Disarm();
            brush::Won(r, now);
            Log("BossRush: %s defeated (%s, split %s)", name.c_str(), retWon ? "Training: boss defeated" : "boss mode end", brush::TimeText(r.e[(size_t)(r.phase == brush::kDone ? r.cur : r.cur - 1)].splitMs, a, sizeof a));
            if (r.phase == brush::kDone) { RushEnd(brush::kCleared, "every boss defeated"); RushPublish(now); return; }
            ToastF(cGreen, 5000, "Boss Rush %d/%d: %s defeated. Next: %s", r.cur, r.Total(), name.c_str(), r.e[(size_t)r.cur].name.c_str());
        }
    }
    g_rushWatch.store(r.phase == brush::kStarting || r.phase == brush::kFighting);
    RushPublish(now);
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
            add(kItRushOverlay);
            AddBossFightItems(add);  // Rush modifiers (the Boss Matches rows): change between bosses, the next boss loads with them
            for (int i = 0; i < g_rush.Total(); ++i) add(kItRushSplit + i);
        } else {
            add(kItRushStart);
            add(kItRushPreset);
            add(kItRushOverlay);
            add(kItRushEdit);
            AddBossFightItems(add);  // Rush modifiers (the Boss Matches rows)
            const auto ids = RushListIds(g_rushCfg.preset);
            for (int i = 0; i < (int)ids.size() && i < brush::kMaxEntries; ++i) add(kItRushEntry + i);
            if (g_rush.phase == brush::kDone) {
                add(kItRushSummary);
                for (int i = 0; i < g_rush.Total(); ++i) add(kItRushSplit + i);
                add(kItRushClear);
            }
        }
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
    return p == uRush ? "Boss Rush" : p == uRushEdit ? "Boss Rush - Custom run" : p == uRushAdd ? "Boss Rush - Add a boss" : nullptr;
}
const char* RushGroup(int item) {
    const int p = g_uiPages.page;
    if (p == uRush && IsRushModifier(item)) return "Rush modifiers (the Boss Matches settings, shared with them)";
    if (p == uRush) {
        if (item == kItRushNow || item == kItRushEnd || item == kItRushStart) return g_rush.Active() ? "Run in progress" : "Run";
        if (item == kItRushPreset || item == kItRushOverlay || item == kItRushEdit) return "Settings";
        if (item >= kItRushEntry && item < kItRushEntry + brush::kMaxEntries) return "Bosses in this run";
        if (item == kItRushSummary || item == kItRushClear || (item >= kItRushSplit && item < kItRushSplit + brush::kMaxEntries))
            return g_rush.Active() ? "Bosses" : "Last run";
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
    } else if (item == kItRushPreset) snprintf(out, n, "%s Run: < %s >", mk, brush::PresetName(g_rushCfg.preset));
    else if (item == kItRushRoot) snprintf(out, n, "%s Boss Rush%s   A: open", mk, g_rush.Active() ? " (running)" : "");
    else if (item == kItRushOverlay) snprintf(out, n, "%s Progress overlay: %s", mk, g_rushCfg.overlay ? "ON" : "OFF");
    else if (item == kItRushEdit) snprintf(out, n, "%s Edit custom run (%d boss%s)   A: open", mk, (int)g_rushCfg.custom.size(), g_rushCfg.custom.size() == 1 ? "" : "es");
    else if (item == kItRushNow) {
        const brush::Entry* e = r.Current();
        snprintf(out, n, "%s %s %d/%d  %s  %.40s", mk, r.label.c_str(), r.cur + 1, r.Total(), brush::TimeText(r.Elapsed(now), a, sizeof a), e ? e->name.c_str() : "");
        c = sel ? cWhite : cCyan;
    } else if (item == kItRushEnd) { snprintf(out, n, "%s End run   A: end (asks first)", mk); c = sel ? cWhite : cOrange; }
    else if (item == kItRushSummary) {
        if (r.outcome == brush::kDiedEnd)
            snprintf(out, n, "%s %s: %.100s  %s", mk, r.label.c_str(), r.why, brush::TimeText(r.Elapsed(now), a, sizeof a));
        else
            snprintf(out, n, "%s %s: %s  %d/%d bosses  %s", mk, r.label.c_str(), brush::OutcomeText(r.outcome), r.Cleared(), r.Total(),
                     brush::TimeText(r.Elapsed(now), a, sizeof a));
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
    if (!IsRushItem(item)) return nullptr;
    if (g_msg[0]) return g_msg;
    static char f[240];
    if (item == kItRushStart) return "Fights every boss of the run in order, each with Boss Matches' Fight now. A kill moves on to the next boss after 4 s; a death ends the run. Solo, beaten bosses only.";
    if (item == kItRushPreset) return "Left / Right: Main story (prologue + story bosses), DLC bosses, Gauntlet (one per era), or your Custom run. Saved.";
    if (item == kItRushOverlay) return "Shows k/N, the run timer and the current boss's time under the left item HUD while a run is on. Saved.";
    if (item == kItRushEdit) return "Pick your own bosses and their order (up to 32). Saved beside the mod (Nioh3BossRematch_bossrush.txt).";
    if (item == kItRushNow) return "Run timer: from the start of the run. Each boss's time runs from the previous kill (loading included).";
    if (item == kItRushEnd) return "Stops the run here and shows the summary. You stay where you are (a boss already requested still loads).";
    if (item == kItRushRoot) return "Boss Rush: fight a run of beaten bosses back to back (presets or your own list).";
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
    if (!g_live.load()) { snprintf(g_msg, sizeof g_msg, "Boss Matches are unavailable this session; Boss Rush needs them."); g_confirm = -9; return 1; }
    if (!g_coverReadOk) { snprintf(g_msg, sizeof g_msg, "Boss Rush needs death detection, which is unavailable on this game build."); g_confirm = -9; return 1; }
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why); g_confirm = -9; return 1; }
    const auto ids = RushListIds(g_rushCfg.preset);
    if (ids.empty()) {
        snprintf(g_msg, sizeof g_msg, g_rushCfg.preset == brush::kCustom ? "The custom run is empty: Edit custom run > Add a boss." : "This preset has no bosses in the catalogue.");
        g_confirm = -9;
        return 1;
    }
    std::vector<brush::Entry> entries;
    int skipped = 0;
    std::string firstWhy;
    for (const auto& id : ids) {
        const int row = brush::ValidId(id) ? RushRowById(id) : -1;
        if (const char* why = RushRowWhy(row)) {
            if (!skipped++) firstWhy = std::string(RushNameOf(id)) + ": " + why;
            continue;
        }
        brush::Entry e;
        e.id = id; e.name = g_rows[(size_t)row].name; e.row = row;
        entries.push_back(e);
    }
    if (entries.empty()) { snprintf(g_msg, sizeof g_msg, "None of the %d bosses can start now (%.150s).", (int)ids.size(), firstWhy.c_str()); g_confirm = -9; return 1; }
    if (g_confirm != item) {
        g_confirm = item;
        char skip[200] = "";
        if (skipped) snprintf(skip, sizeof skip, " %d skipped (%.120s%s).", skipped, firstWhy.c_str(), skipped > 1 ? ", ..." : "");
        snprintf(g_msg, sizeof g_msg, "Start %s: %d boss%s.%s A death ends the run. A confirm / B back. Solo only.", brush::PresetName(g_rushCfg.preset),
                 (int)entries.size(), entries.size() == 1 ? "" : "es", skip);
        return 1;
    }
    g_confirm = -9;
    if (!brush::Begin(g_rush, entries, brush::PresetName(g_rushCfg.preset), Ms())) { snprintf(g_msg, sizeof g_msg, "The run could not start."); return 1; }
    g_rushWin.Disarm();
    g_rushTitle = rcore::TitleWatch{};
    g_rushDeathSeen = g_rushDeathCount.load();
    { const int ri = ReturnInfo(); g_rushRetPrev = ri > 0 ? ri : 0; }  // a defeated bit left from an earlier swap is not this run's win
    g_rushWait[0] = 0;
    g_msg[0] = 0;
    Log("BossRush: start %s, %d bosses (%d skipped%s%s), a death ends the run", g_rush.label.c_str(), g_rush.Total(), skipped, skipped ? ": " : "", skipped ? firstWhy.c_str() : "");
    ToastF(cGreen, 6000, "Boss Rush: %s, %d bosses. First: %s", g_rush.label.c_str(), g_rush.Total(), g_rush.e[0].name.c_str());
    return 2;  // the menu closes so the game runs and the first request passes its gates
}
int RushAct(int item) {
    if (!IsRushItem(item)) return 0;
    RushLoad();
    if (item == kItRushStart) return RushStart(item);
    if (item == kItRushPreset || item == kItRushOverlay || item == kItRushCopy) {
        if (item != kItRushCopy) { g_confirm = -9; RushChange(item, 0); return 1; }
        const auto src = brush::PresetIds(g_rushCopySrc, g_rows);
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
    if (item == kItRushRoot) { g_uiPages.Enter(uRush, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; return 1; }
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
        g_rushCfg.preset = (g_rushCfg.preset + (dir < 0 ? brush::kPresetCount - 1 : 1)) % brush::kPresetCount;
        g_confirm = -9;
        char w[64];
        snprintf(w, sizeof w, g_rush.Active() ? "Next run: %s (the running run keeps its bosses)." : "Run: %s.", brush::PresetName(g_rushCfg.preset));
        RushSetMsgSaved(w);
        return true;
    }
    if (item == kItRushOverlay) {
        g_rushCfg.overlay = dir == 0 ? !g_rushCfg.overlay : dir > 0;
        RushSetMsgSaved(g_rushCfg.overlay ? "Progress overlay ON." : "Progress overlay OFF.");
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
