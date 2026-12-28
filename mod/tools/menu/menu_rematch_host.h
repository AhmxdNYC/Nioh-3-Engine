// Included in menu.cpp's private namespace. Every hosted page is a Page Provider that its own mod publishes through Core ("page.<Mod>",
// shared/abi/pages_abi.h); nothing here looks another mod's DLL up (rule 13; tools/fastrel/tests/test_links.py).
namespace rmb = rematch_menu_bridge;
// The ACTIVE host: the one hosted page on screen draws from it (g_rematchView). It is one mod's Page Provider, switched by ActivateHost.
// With no hosted page on screen it is the HOME host, the page whose manifest says Home=1: that one may open its own page (the
// Return object) and shows the fight transition cover. Only the render thread switches it, only while no hosted page is mid-action.
rmb::Api g_rematchApi{};
std::atomic<uint64_t> g_rematchSession{0};
// Host index: -1 = none (no home page here); 0..kSlots-1 = a page's provider (page_route_calc.h); kSlots + i = the provider of
// manifest tab i ("page.<Mod>", opened from that tab's own row: Style Meter > Best scores, Extra Weapons > Weapon slots).
constexpr int kModTabHostMax = 48;  // = kModTabMax (static_assert in items.h)
constexpr int kHostMax = pageroute::kSlots + kModTabHostMax;
int g_activeHost = -1;
int g_hostWanted = -1;  // the host of the tab just opened while its mod, or the one being left, was busy that moment (WaitForHost)
// One attached session per provider (attach once, keep it: modules stay loaded for the process lifetime)
struct ProvHost { const N3PageProvider* p; rmb::Api api; uint64_t session; ULONGLONG triedAt; uint32_t snapVer; int refused; };  // snapVer: v4/v3/v2 that works
ProvHost g_prov[kHostMax]{};
// The menu is ONE host, whatever page it shows: a mod with two tabs (Training and Player) has one session for both and answers BUSY to
// anyone else (pages_abi.h attach, common/page_kit.h). One token per tab made its second tab impossible to open.
uint64_t HostToken() { return (uint64_t)&g_prov; }
const char* ModTabSvcName(int tab);  // items.h: "page.<Mod>" of manifest tab tab, or nullptr
uint32_t g_provGotoFlags = 0;  // provider-only flags (EDITING / GOTO) of the last valid provider snapshot
int g_rematchPostResult = 0;  // rmb::Accepted
uint32_t g_rematchRetryAction = 0; ULONGLONG g_rematchRetryUntil = 0;
rmb::Snapshot g_rematchView{};
// pages v2 / v3 (shared/abi/pages_abi.h): a provider snapshot's value colors (0 = the row's color) and lines 24..47. Only the
// active provider fills them (RefreshRematchHost); v2 providers leave them empty. Read them through HostRow*.
constexpr int kHostWindowMax = (int)N3PAGES_MAX_ROWS_TALL;  // lines of one snapshot
constexpr int kHostRowsMax = (int)N3PAGES_MAX_LINES;       // lines of one page (copy_lines)
constexpr int kHostLinesMax = kHostRowsMax * 3;  // wrapped display lines of one hosted page (rows + notes + footer + toast)
uint32_t g_hostValueColor[kHostWindowMax]{};
rmb::Row g_hostMoreRows[kHostWindowMax - rmb::kMaxRows]{};
std::vector<N3PageLine> g_hostLines;  // a page longer than its snapshot: all of its lines, of the same generation. Empty = the snapshot has them all
uint32_t g_hostMoreN = 0;
uint32_t HostWindowCount() { return g_rematchView.rowCount + (g_rematchView.rowCount == rmb::kMaxRows ? g_hostMoreN : 0); }
uint32_t HostRowCount() { return g_hostLines.empty() ? HostWindowCount() : (uint32_t)g_hostLines.size(); }
bool HostWindowed() { return g_hostLines.empty() && (HostWindowCount() == rmb::kMaxRows || HostWindowCount() == (uint32_t)kHostWindowMax); }  // it may be a part of a longer page
const rmb::Row& HostRow(uint32_t i) {
    if (!g_hostLines.empty()) return reinterpret_cast<const rmb::Row&>(g_hostLines[i].row);
    return i < rmb::kMaxRows ? g_rematchView.rows[i] : g_hostMoreRows[i - rmb::kMaxRows];
}
uint32_t HostValueColor(uint32_t i) {
    if (!g_hostLines.empty()) return i < g_hostLines.size() ? g_hostLines[i].value_color : 0;
    return i < (uint32_t)kHostWindowMax ? g_hostValueColor[i] : 0;
}
bool g_rematchPage = false, g_rematchAwait = false, g_rematchOpened = false;
bool g_rematchClosePending = false;
bool g_rematchFromAddon = false;  // #13796: the current hosted page was opened by the add-on (Return object), not by the player
uint64_t g_rematchSentGeneration = 0;
uint32_t g_rematchLastAction = rmb::OpenMenu;
ULONGLONG g_rematchFreshAt = 0;
ULONGLONG g_rematchAwaitAt = 0;
ULONGLONG g_rematchNoAutoOpenUntil = 0;  // after the host closes its page, a stale Open snapshot must not reopen it
// ---- Page Provider hosts (batch D) ----
static_assert(sizeof(N3PageSnapshot) == sizeof(rmb::Snapshot) && offsetof(N3PageSnapshot, rows) == offsetof(rmb::Snapshot, rows) &&
              offsetof(N3PageSnapshot, cover_reason) == offsetof(rmb::Snapshot, coverReason), "provider snapshot = bridge v2 snapshot");
static_assert(N3PG_OPEN == rmb::OpenMenu && N3PG_CLOSE == rmb::CloseMenu && N3PG_UP == rmb::Up && N3PG_BACK == rmb::Back &&
              N3PG_PAGE_DOWN == rmb::PageDown && N3PG_ACCEPT == rmb::Accept, "provider nav actions = bridge nav actions");
static_assert(N3PG_F_READY == rmb::HostedReady && N3PG_F_OPEN == rmb::Open && N3PG_F_CLOSE_REQ == rmb::CloseRequested &&
              N3PG_F_COVER == rmb::CoverActive && N3PG_F_HOST_MENU == rmb::HostMenu && N3PG_F_EDITING == rmb::Editing &&
              N3PG_F_GOTO == pageroute::kFlagGoto, "provider flags = bridge flags");
bool ValidHostSnapshot(const rmb::Snapshot& s, uint64_t session) {
    rmb::Snapshot t = s;  // the v2 validator does not know EDITING / GOTO
    t.flags &= ~pageroute::kProviderOnlyFlags;
    return rmb::ValidSnapshot(t, session);
}
const char* HostSvcName(int host) {
    if (host >= 0 && host < pageroute::kSlots) return host < pageroute::g_slotN ? pageroute::g_pageSlot[host].svc.c_str() : nullptr;
    if (host >= pageroute::kSlots && host < kHostMax) return ModTabSvcName(host - pageroute::kSlots);
    return nullptr;
}
// The host's provider table: svc_get, size / version / caps checked. NULL = not published (normal).
const N3PageProvider* ProviderTable(int host) {
    const char* svc = HostSvcName(host);
    const Nioh3CoreApi* c = CoreApi();
    if (!svc || !NIOH3_CORE_HAS_V4(c)) return nullptr;
    const auto* p = static_cast<const N3PageProvider*>(N3SvcGet(c, svc, N3PAGES_TABLE_MIN));  // any pages version: the table is v1
    if (!p || !N3PAGES_HAS(p, present_cover) || (p->caps & N3PAGES_REQUIRED_CAPS) != N3PAGES_REQUIRED_CAPS || p->reserved ||
        !p->attach || !p->detach || !p->post || !p->copy_snapshot)
        return nullptr;
    return p;
}
int CoreFlag(const char* mod) {
    const Nioh3CoreApi* c = CoreApi();
    if (!NIOH3_CORE_HAS_V3(c) || !c->mod_flag) return -1;
    volatile long* f = c->mod_flag(mod);
    return f ? (*f ? 1 : 0) : -1;
}
// Whether a slot has a page now (page_route_calc.h). Cheap enough for the per-frame tab lists (svc_get is a short locked lookup).
pageroute::Route SlotRoute(int slot) {
    if (slot < 0 || slot >= pageroute::g_slotN) return pageroute::kNone;
    const pageroute::Slot& s = pageroute::g_pageSlot[slot];
    return pageroute::Pick({ProviderTable(slot) != nullptr, CoreFlag(s.mod.c_str()), s.when.empty() || CoreCtxGet(s.when.c_str()) == 1});
}
// busy: its mod could not answer just now, nothing is decided. Otherwise false = it has no page here.
bool ProviderAttach(int host, bool* busy) {
    if (host < 0 || host >= kHostMax) return false;
    ProvHost& h = g_prov[host];
    const N3PageProvider* p = ProviderTable(host);
    if (!p) return false;
    if (h.p == p && h.session) return true;
    const ULONGLONG now = GetTickCount64();
    if (h.triedAt && now - h.triedAt < 1000) return false;
    h.triedAt = now;
    uint64_t session = 0;
    const int answer = p->attach(HostToken(), &session);
    if (answer != N3PG_OK || !session) {
        if (answer == N3PG_BUSY) { h.triedAt = 0; *busy = true; return false; }  // its worker holds the lock this moment: again next frame
        if (g_log && h.refused != answer + 1) g_log("MENU: page provider %s did not attach (answer %d): its tab cannot open", HostSvcName(host), answer);
        h.refused = answer + 1;  // each answer once
        return false;
    }
    h.refused = 0;
    rmb::Api a{};
    a.size = sizeof a; a.version = rmb::kVersion; a.capabilities = rmb::kRequiredCapabilities;
    a.Attach = p->attach; a.Detach = p->detach; a.Post = p->post;
    a.CopySnapshot = reinterpret_cast<int (*)(uint64_t, rmb::Snapshot*, uint32_t)>(p->copy_snapshot);
    a.PresentCover = p->present_cover;
    h.p = p; h.api = a; h.session = session;
    h.snapVer = (p->caps & N3PG_CAP_TALL) ? N3PAGES_SNAPSHOT_VERSION_TALL : (p->caps & N3PG_CAP_VALUE_COLOR) ? N3PAGES_SNAPSHOT_VERSION_VC
                                                                                                       : N3PAGES_SNAPSHOT_VERSION;
    if (g_log) g_log("MENU: page provider %s attached (%s, tab '%s')", HostSvcName(host), p->mod ? p->mod : "?", p->title ? p->title : "?");
    return true;
}
void ResetHostView() {
    g_rematchView = rmb::Snapshot{}; g_rematchFreshAt = 0; g_rematchAwait = false; g_rematchOpened = false;
    g_rematchSentGeneration = 0; g_rematchRetryAction = 0; g_provGotoFlags = 0;
    memset(g_hostValueColor, 0, sizeof g_hostValueColor); g_hostMoreN = 0; g_hostLines.clear();
}
// The page being left must hear its close first (else its mod would still think the page is open and reopen it later).
bool LeaveHost() {
    if (!g_rematchClosePending) return true;
    const uint64_t cur = g_rematchSession.load(std::memory_order_acquire);
    if (cur && g_rematchApi.Post(cur, 0, rmb::CloseMenu) != rmb::Accepted) return false;
    g_rematchClosePending = false;
    return true;
}
void UseHost(int host) {  // an attached host, or -1 = none
    g_hostWanted = -1;
    ResetHostView();
    if (host >= 0) g_rematchApi = g_prov[host].api;
    g_rematchSession.store(host >= 0 ? g_prov[host].session : 0, std::memory_order_release); g_activeHost = host;
}
// A page's mod draws on its own thread and answers "busy" for that long; a tab must not be skipped for it. The tab is open, empty, and
// RefreshRematchHost asks again every frame (present.h gives up after 1.5 s, like for a first snapshot).
void WaitForHost(int host) { ResetHostView(); g_hostWanted = host; }
// Make host (a fixed slot, or a manifest tab's page) the active one, now or as soon as its mod answers (g_hostWanted).
// false = it has no page now: not published, its mod is off, or it refused this menu.
bool ActivateHost(int host) {
    if (host < 0 || (host < pageroute::kSlots && SlotRoute(host) != pageroute::kProvider)) return false;
    bool busy = false;
    if (!ProviderAttach(host, &busy)) { if (busy) WaitForHost(host); return busy; }
    if (host == g_activeHost && g_rematchSession.load(std::memory_order_acquire)) { g_hostWanted = -1; return true; }
    if (LeaveHost()) UseHost(host); else WaitForHost(host);
    return true;
}
// No hosted page on screen: back to the home host. Its session is held also while Boss Rematch is switched off on the Mods page (only
// its tab hides, SlotRoute): letting go of it would lose the end gate's page and the messages of One boss.
void ActivateHome() {
    if (g_activeHost == pageroute::g_home && g_rematchSession.load(std::memory_order_acquire)) return;
    bool busy = false;
    const bool there = ProviderAttach(pageroute::g_home, &busy);
    if ((there || g_activeHost >= 0) && LeaveHost()) UseHost(there ? pageroute::g_home : -1);
}
// A v3 / v4 copy (pages v2 / v3) from a provider that offers it. Older providers answer BAD_VERSION: step down to v3, then v2, for
// good (snapVer). fresh = the v2 part with the v2 size / version (so the v2 validator applies); moreN = valid lines past 24.
static_assert(sizeof(rmb::Row) == sizeof(N3PageRow) && offsetof(N3PageSnapshotV4, v3) == 0, "v4 starts with the v2 snapshot");
bool HostSnapshotWide(ProvHost& h, uint64_t session, N3PageSnapshotV4& w, rmb::Snapshot& fresh, uint32_t& moreN) {
    moreN = 0;
    for (;;) {
        const uint32_t ver = h.snapVer;
        if (ver <= N3PAGES_SNAPSHOT_VERSION) return h.api.CopySnapshot(session, &fresh, sizeof(fresh)) == rmb::Accepted;
        const uint32_t bytes = ver == N3PAGES_SNAPSHOT_VERSION_TALL ? (uint32_t)sizeof(N3PageSnapshotV4) : (uint32_t)sizeof(N3PageSnapshotV3);
        memset(&w, 0, sizeof w);
        w.v3.v2.size = bytes; w.v3.v2.version = ver;
        const int r = h.p->copy_snapshot(session, &w.v3.v2, bytes);
        if (r == N3PG_BAD_VERSION) {
            h.snapVer = ver == N3PAGES_SNAPSHOT_VERSION_TALL ? N3PAGES_SNAPSHOT_VERSION_VC : N3PAGES_SNAPSHOT_VERSION;
            if (g_log) g_log("MENU: page provider %s: snapshot v%u refused, using v%u", h.p->mod ? h.p->mod : "?", ver, h.snapVer);
            continue;
        }
        if (r != N3PG_OK) return false;
        memcpy(&fresh, &w.v3.v2, sizeof fresh);
        fresh.size = sizeof(fresh); fresh.version = rmb::kVersion;
        if (ver == N3PAGES_SNAPSHOT_VERSION_TALL) {
            // lines past 24 only with a full v2 part; each one terminated and selected 0 / 1, else the whole copy is refused
            if (w.row_count > N3PAGES_MAX_ROWS_TALL || w.row_count < fresh.rowCount || (w.row_count > rmb::kMaxRows && fresh.rowCount != rmb::kMaxRows))
                return false;
            moreN = w.row_count > rmb::kMaxRows ? w.row_count - rmb::kMaxRows : 0;
            for (uint32_t i = 0; i < moreN; ++i)
                if (!memchr(w.more_rows[i].text, 0, sizeof w.more_rows[i].text) || w.more_rows[i].selected > 1) return false;
        }
        return true;
    }
}
// The whole page when the snapshot is a window of a longer one. The snapshot and its lines belong together, so a refused read refuses
// the snapshot too and both are asked for again next frame; after a few refusals the window alone is shown.
bool HostLines(const N3PageProvider* p, uint64_t session, uint64_t generation, uint32_t windowRows) {
    static const N3PageProvider* was = nullptr;
    static uint64_t gen = 0, ses = 0;
    static ULONGLONG at = 0;
    static int refused = 0;
    if ((windowRows != rmb::kMaxRows && windowRows != (uint32_t)kHostWindowMax) || !pagelines::Has(p)) { g_hostLines.clear(); refused = 0; return true; }
    const ULONGLONG now = GetTickCount64();
    if (!g_hostLines.empty() && was == p && ses == session && gen == generation && now - at < 100) return true;  // values that change by themselves: ten times a second
    if (!pagelines::Read(p, session, generation, g_hostLines, N3PAGES_MAX_LINES)) {
        if (++refused < 10) return false;
        g_hostLines.clear();
        return true;
    }
    was = p; ses = session; gen = generation; at = now; refused = 0;
    return true;
}
// Where the list ends on a page that keeps notes under it (N3PG_CAP_NOTES); HostRowCount() = no notes.
uint32_t HostListEnd() {
    const N3PageProvider* p = g_activeHost >= 0 ? g_prov[g_activeHost].p : nullptr;
    return pagelines::NotesAt(p, HostRowCount(), [](uint32_t i) { return HostRow(i).text; });
}
// Lines a mod wants on every page of the menu while something of its runs (pages v5 menu_notes: a save being switched).
template <class F>
void ForMenuNotes(F line) {
    for (int i = 0; i < pageroute::g_slotN; ++i) {
        const N3PageProvider* p = ProviderTable(i);
        if (!N3PAGES_HAS(p, menu_notes) || !p->menu_notes || CoreFlag(p->mod) == 0) continue;
        N3PageLine l[N3PAGES_MAX_NOTES]{};
        uint32_t n = 0;
        if (p->menu_notes(l, N3PAGES_MAX_NOTES, (uint32_t)sizeof l[0], &n) != N3PG_OK || n > N3PAGES_MAX_NOTES) continue;
        for (uint32_t k = 0; k < n; ++k)
            if (l[k].row.text[0] && memchr(l[k].row.text, 0, sizeof l[k].row.text)) line(l[k]);
    }
}
bool RefreshRematchHost(ULONGLONG) {
    if (g_hostWanted >= 0 && (!ActivateHost(g_hostWanted) || g_hostWanted >= 0)) return false;
    const uint64_t session = g_rematchSession.load(std::memory_order_acquire);
    if (!session || g_activeHost < 0) return false;
    if (g_rematchClosePending && g_rematchApi.Post(session, 0, rmb::CloseMenu) == rmb::Accepted) g_rematchClosePending = false;
    rmb::Snapshot fresh{}; fresh.size = sizeof(fresh); fresh.version = rmb::kVersion;
    ProvHost& h = g_prov[g_activeHost];
    const bool wideSnap = h.snapVer > N3PAGES_SNAPSHOT_VERSION;
    static N3PageSnapshotV4 wide;  // render thread only
    uint32_t moreN = 0;
    const bool got = wideSnap ? HostSnapshotWide(h, session, wide, fresh, moreN)
                              : g_rematchApi.CopySnapshot(session, &fresh, sizeof(fresh)) == rmb::Accepted;
    if (got && ValidHostSnapshot(fresh, session) && HostLines(h.p, session, fresh.generation, fresh.rowCount + moreN)) {
        g_rematchView = fresh; g_rematchFreshAt = fresh.workerTickMs;
        if (wideSnap && h.snapVer > N3PAGES_SNAPSHOT_VERSION) {
            memcpy(g_hostValueColor, wide.v3.value_color, sizeof wide.v3.value_color);
            memset(g_hostValueColor + rmb::kMaxRows, 0, sizeof g_hostValueColor - sizeof wide.v3.value_color);
            g_hostMoreN = moreN;
            for (uint32_t i = 0; i < moreN; ++i) { memcpy(&g_hostMoreRows[i], &wide.more_rows[i], sizeof g_hostMoreRows[i]); g_hostValueColor[rmb::kMaxRows + i] = wide.more_value_color[i]; }
        } else { memset(g_hostValueColor, 0, sizeof g_hostValueColor); g_hostMoreN = 0; }
        g_provGotoFlags = fresh.flags & pageroute::kProviderOnlyFlags;
        if (g_rematchAwait && fresh.generation != g_rematchSentGeneration) g_rematchAwait = false;
        if (fresh.flags & rmb::Open) g_rematchOpened = true;
    }
    const ULONGLONG now=GetTickCount64(); // clock after the worker snapshot, not before CopySnapshot
    return g_rematchFreshAt && now >= g_rematchFreshAt && now - g_rematchFreshAt < 1500 &&
        (!g_rematchAwait || now - g_rematchAwaitAt < 1500) && (g_rematchView.flags & rmb::HostedReady);
}
// Post result of the last call (rmb::Accepted etc). The worker holds the bridge lock for a whole tick, so Post can answer Busy (or StaleGeneration when
// the page rows changed since the last snapshot copy) while the player's press is already consumed; PostRematchNav keeps such a press and sends it again.
bool PostRematchAction(uint32_t action) {
    const uint64_t session = g_rematchSession.load(std::memory_order_acquire);
    if (!session) return false;
    if (action != rmb::CloseMenu && (g_rematchClosePending || g_rematchAwait || !(g_rematchView.flags & rmb::HostedReady))) return false;
    const int result = g_rematchApi.Post(session, g_rematchView.generation, action);
    g_rematchPostResult = result;
    if (result != rmb::Accepted) return false;
    g_rematchLastAction = action; g_rematchSentGeneration = g_rematchView.generation;
    g_rematchAwait = true;
    g_rematchAwaitAt = GetTickCount64();
    g_rematchRetryAction = 0;
    return true;
}
// Player input on the hosted page: a press the worker refused as Busy/StaleGeneration (or one that came while the previous action was still awaited)
// is kept for 400 ms and sent again with the fresh generation on later frames, instead of being lost. Newest press wins.
bool PostRematchNav(uint32_t action) {
    if (PostRematchAction(action)) return true;
    if (g_rematchAwait || g_rematchPostResult == rmb::Busy || g_rematchPostResult == rmb::StaleGeneration) { g_rematchRetryAction = action; g_rematchRetryUntil = GetTickCount64() + 400; }
    return false;
}
void RetryRematchNav() {
    if (!g_rematchRetryAction) return;
    if (GetTickCount64() >= g_rematchRetryUntil) { g_rematchRetryAction = 0; return; }
    if (g_rematchAwait) return;
    const uint32_t action = g_rematchRetryAction;
    PostRematchAction(action);
}
void CloseRematchHostPage() {
    g_rematchNoAutoOpenUntil = GetTickCount64() + 1500;
    if (g_rematchPage) g_rematchClosePending = !PostRematchAction(rmb::CloseMenu);
    g_hostWanted = -1;
    g_rematchPage = g_rematchAwait = g_rematchOpened = g_rematchFromAddon = false;
}

std::atomic<uint64_t> g_coverToken{0},g_coverSession{0},g_coverWorker{0},g_coverPresented{0},g_coverDeadline{0},g_coverArmedAt{0},g_coverTombstone{0},g_coverTombstoneSession{0},g_coverCancelUntil{0};
std::atomic<bool> g_coverCancel{false},g_coverEnabled{false};
uint64_t g_coverDrawnToken=0;
bool CoverCaptures(uint64_t) {
    if(!menu::Enabled())return false;
    cover_present::InputLease lease{g_coverToken.load(),g_coverSession.load(),g_coverWorker.load(),g_coverPresented.load(),g_coverDeadline.load(),g_coverEnabled.load(),g_coverCancel.load()};
    const uint64_t armed=g_coverArmedAt.load();
    const uint64_t now=GetTickCount64(); // copied heartbeat/lease may be newer than caller's input timestamp
    if(!lease.presentedMs) {
        return lease.enabled&&!lease.cancelled&&lease.token&&lease.session&&armed&&now>=armed&&now-armed<5000&&
            now<lease.deadlineMs&&cover_present::Fresh(lease.workerMs,now,1500);
    }
    return cover_present::Captures(lease,now);
}
void CancelCoverInput(){g_coverCancel.store(true);g_coverCancelUntil=GetTickCount64()+150;}

char g_coverNotice[160]{};uint64_t g_coverNoticeUntil=0;
uint32_t g_coverNoticeColor=0;  // 0 = white; set by SetCoverNoticeEx (overlay service toast), cleared by every other notice

// Published only by a successful covered Present. Native tip checks never wait
// on the renderer, read its mutable view, or extend this finite permission.
SRWLOCK g_coverTipLock=SRWLOCK_INIT;
cover_present::InputLease g_coverTipLease{};
void PublishCoverTip(uint64_t now) {
    if(!TryAcquireSRWLockExclusive(&g_coverTipLock))return;
    g_coverTipLease={};
    if(g_rematchView.coverPhase==3 && (g_rematchView.flags&rmb::CoverActive) &&
       g_rematchView.coverToken==g_coverToken.load() && g_rematchView.session==g_coverSession.load() &&
       CoverCaptures(now)) {
        g_coverTipLease={g_coverToken.load(),g_coverSession.load(),g_coverWorker.load(),g_coverPresented.load(),g_coverDeadline.load(),true,false};
    }
    ReleaseSRWLockExclusive(&g_coverTipLock);
}
