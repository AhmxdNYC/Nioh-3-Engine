#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// Included in menu.cpp's private namespace. Resolver work stays off Present.
namespace rmb = rematch_menu_bridge;
// The ACTIVE host: the one hosted page on screen draws from it (g_rematchView). It is Boss Rematch's bridge (the legacy route, also
// the home host that may open its own page from the Return object) or one mod's Page Provider (shared/abi/pages_abi.h), switched by
// ActivateHost (page_route_calc.h decides which). Only the render thread switches it, and only while no hosted page is mid-action.
rmb::Api g_rematchApi{};
std::atomic<uint64_t> g_rematchSession{0};
// Boss Rematch's bridge as the resolver attached it (ResolveRematchHost). Home host when no provider page is open.
rmb::Api g_legacyApi{};
std::atomic<uint64_t> g_legacySession{0};
// Host index: -1 = legacy bridge; 0..kSlots-1 = a fixed tab slot's provider (page_route_calc.h); kSlots + i = the provider of
// manifest tab i ("page.<Mod>", opened from that tab's own row: Style Meter > Best scores, Extra Weapons > Weapon slots).
constexpr int kModTabHostMax = 48;  // = kModTabMax (static_assert in items.h)
constexpr int kHostMax = pageroute::kSlots + kModTabHostMax;
int g_activeHost = -1;
// One attached session per provider (attach once, keep it: modules stay loaded for the process lifetime)
struct ProvHost { const N3PageProvider* p; rmb::Api api; uint64_t session; ULONGLONG triedAt; uint32_t snapVer; };  // snapVer: v4/v3/v2 that works
ProvHost g_prov[kHostMax]{};
const char* ModTabSvcName(int tab);  // items.h: "page.<Mod>" of manifest tab tab, or nullptr
uint32_t g_provGotoFlags = 0;  // provider-only flags (EDITING / GOTO) of the last valid provider snapshot
int g_rematchPostResult = 0;  // rmb::Accepted
uint32_t g_rematchRetryAction = 0; ULONGLONG g_rematchRetryUntil = 0;
std::atomic<bool> g_rematchResolverStarted{false};
std::atomic<uint64_t> g_rematchRendererTick{0};
rmb::Snapshot g_rematchView{};
// pages v2 / v3 (shared/abi/pages_abi.h): a provider snapshot's value colors (0 = the row's color) and lines 24..47. Only the
// active provider fills them (RefreshRematchHost); the bridge and v2 providers leave them empty. Read them through HostRow*.
constexpr int kHostRowsMax = (int)N3PAGES_MAX_ROWS_TALL;
constexpr int kHostLinesMax = 256;  // wrapped display lines of one hosted page (48 rows + notes + footer + toast)
uint32_t g_hostValueColor[kHostRowsMax]{};
rmb::Row g_hostMoreRows[kHostRowsMax - rmb::kMaxRows]{};
uint32_t g_hostMoreN = 0;
uint32_t HostRowCount() { return g_rematchView.rowCount + (g_rematchView.rowCount == rmb::kMaxRows ? g_hostMoreN : 0); }
const rmb::Row& HostRow(uint32_t i) { return i < rmb::kMaxRows ? g_rematchView.rows[i] : g_hostMoreRows[i - rmb::kMaxRows]; }
uint32_t HostValueColor(uint32_t i) { return i < (uint32_t)kHostRowsMax ? g_hostValueColor[i] : 0; }
bool g_rematchPage = false, g_rematchAwait = false, g_rematchOpened = false;
bool g_rematchClosePending = false;
bool g_rematchFromAddon = false;  // #13796: the current hosted page was opened by the add-on (Return object), not by the player
uint64_t g_rematchSentGeneration = 0;
uint32_t g_rematchLastAction = rmb::OpenMenu;
ULONGLONG g_rematchFreshAt = 0;
ULONGLONG g_rematchAwaitAt = 0;
ULONGLONG g_rematchNoAutoOpenUntil = 0;  // after the host closes its page, a stale Open snapshot must not reopen it
DWORD WINAPI ResolveRematchHost(void*) {
    const uint64_t host = (uint64_t)&g_legacyApi;
    for (;;) {
        const uint64_t render = g_rematchRendererTick.load();
        if (!render || GetTickCount64() - render >= 1500) { Sleep(1000); continue; }
        HMODULE module = N3ModW(L"Nioh3BossRematch");
        if (module) {
            auto query = reinterpret_cast<rmb::GetApi>(GetProcAddress(module, rmb::kExport));
            rmb::Api api{};
            if (query && query(rmb::kVersion, sizeof(api), &api) == rmb::Accepted && rmb::ValidApi(api)) {
                uint64_t session = 0;
                if (api.Attach(host, &session) == rmb::Accepted && session) {
                    // Provider is an ASI resident for process lifetime. Pin it
                    // before publishing callbacks to the renderer.
                    HMODULE pinned = nullptr;
                    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(module), &pinned)) {
                        g_legacyApi = api;
                        g_legacySession.store(session, std::memory_order_release);
                        return 0;
                    }
                    api.Detach(session);
                }
            }
        }
        Sleep(1000);
    }
}
void StartRematchHostResolver() {
    if (g_rematchResolverStarted.exchange(true)) return;
    if (HANDLE th = CreateThread(nullptr, 0, ResolveRematchHost, nullptr, 0, nullptr)) CloseHandle(th);
    else g_rematchResolverStarted.store(false);
}
// ---- Page Provider hosts (batch D) ----
static_assert(sizeof(N3PageSnapshot) == sizeof(rmb::Snapshot) && offsetof(N3PageSnapshot, rows) == offsetof(rmb::Snapshot, rows) &&
              offsetof(N3PageSnapshot, cover_reason) == offsetof(rmb::Snapshot, coverReason), "provider snapshot = bridge v2 snapshot");
static_assert(N3PG_OPEN == rmb::OpenMenu && N3PG_CLOSE == rmb::CloseMenu && N3PG_UP == rmb::Up && N3PG_BACK == rmb::Back &&
              N3PG_PAGE_DOWN == rmb::PageDown && N3PG_ACCEPT == rmb::Accept, "provider nav actions = bridge nav actions");
static_assert(N3PG_F_READY == rmb::HostedReady && N3PG_F_OPEN == rmb::Open && N3PG_F_CLOSE_REQ == rmb::CloseRequested &&
              N3PG_F_COVER == rmb::CoverActive && N3PG_F_HOST_MENU == rmb::HostMenu && N3PG_F_EDITING == rmb::Editing &&
              N3PG_F_GOTO == pageroute::kFlagGoto, "provider flags = bridge flags");
static_assert(pageroute::kSlotTable[pageroute::kSlotRematch].openAct == rmb::OpenRematch &&
              pageroute::kSlotTable[pageroute::kSlotRematch].resumeAct == rmb::ResumeRematch &&
              pageroute::kSlotTable[pageroute::kSlotTraining].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotPlayer].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotSoulCores].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotBossRush].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotFrameMeter].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotCamKi].legacy == pageroute::kNoLegacy &&
              pageroute::kSlotTable[pageroute::kSlotColorFilters].legacy == pageroute::kNoLegacy, "slot table bridge actions");
bool ValidHostSnapshot(const rmb::Snapshot& s, uint64_t session, bool provider) {
    if (!provider) return rmb::ValidSnapshot(s, session);
    rmb::Snapshot t = s;  // the bridge validator does not know EDITING / GOTO
    t.flags &= ~pageroute::kProviderOnlyFlags;
    return rmb::ValidSnapshot(t, session);
}
const char* HostSvcName(int host) {
    if (host >= 0 && host < pageroute::kSlots) return pageroute::kSlotTable[host].svc;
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
// Which route draws a slot now (page_route_calc.h). Cheap enough for the per-frame tab lists (svc_get is a short locked lookup).
pageroute::Route SlotRoute(int slot) {
    if (slot < 0 || slot >= pageroute::kSlots) return pageroute::kNone;
    const pageroute::Slot& s = pageroute::kSlotTable[slot];
    pageroute::Facts f{};
    f.provider = ProviderTable(slot) != nullptr;
    f.modFlag = CoreFlag(s.mod);
    wchar_t w[32] = L"Nioh3";
    for (int i = 0; s.mod[i] && i < 25; ++i) { w[5 + i] = (wchar_t)s.mod[i]; w[6 + i] = 0; }
    f.modLoaded = !s.needsModule || CoreModule(w) != nullptr;
    // the bridge: as the resolver attached it, or already the active host (the offline menu tests set g_rematchApi / g_rematchSession)
    f.bridge = g_legacySession.load(std::memory_order_acquire) != 0 || (g_activeHost < 0 && g_rematchSession.load(std::memory_order_acquire) != 0);
    f.brFlag = CoreFlag("BossRematch");
    return pageroute::Pick(s, f);
}
bool ProviderAttach(int host) {
    if (host < 0 || host >= kHostMax) return false;
    ProvHost& h = g_prov[host];
    const N3PageProvider* p = ProviderTable(host);
    if (!p) return false;
    if (h.p == p && h.session) return true;
    const ULONGLONG now = GetTickCount64();
    if (h.triedAt && now - h.triedAt < 1000) return false;
    h.triedAt = now;
    uint64_t session = 0;
    if (p->attach((uint64_t)&h, &session) != N3PG_OK || !session) return false;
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
    memset(g_hostValueColor, 0, sizeof g_hostValueColor); g_hostMoreN = 0;
}
// Make host the active one. -1 = home (the legacy bridge). A fixed slot whose route is not its provider uses the legacy bridge.
// Returns false when that host is not available.
bool ActivateHost(int slot) {
    if (slot >= 0 && slot < pageroute::kSlots && SlotRoute(slot) != pageroute::kProvider) slot = -1;  // legacy route: Boss Rematch's bridge
    if (slot >= 0 && !ProviderAttach(slot)) return false;
    if (slot == g_activeHost && g_rematchSession.load(std::memory_order_acquire)) return true;
    // the page being left must hear its close first (else Boss Rematch would still think its page is open and reopen it later)
    if (g_rematchClosePending) {
        const uint64_t cur = g_rematchSession.load(std::memory_order_acquire);
        if (cur && g_rematchApi.Post(cur, 0, rmb::CloseMenu) != rmb::Accepted) return false;
        g_rematchClosePending = false;
    }
    if (slot < 0) {
        const uint64_t ls = g_legacySession.load(std::memory_order_acquire);
        if (!ls) { if (g_activeHost >= 0) { ResetHostView(); g_rematchSession.store(0); g_activeHost = -1; } return false; }
        ResetHostView(); g_rematchApi = g_legacyApi; g_rematchSession.store(ls, std::memory_order_release); g_activeHost = -1;
        return true;
    }
    // leaving the bridge for a provider: keep the bridge as the legacy host (the resolver normally set it already; the offline
    // menu tests attach it straight into g_rematchApi / g_rematchSession)
    if (g_activeHost < 0 && !g_legacySession.load(std::memory_order_acquire)) {
        const uint64_t cur = g_rematchSession.load(std::memory_order_acquire);
        if (cur) { g_legacyApi = g_rematchApi; g_legacySession.store(cur, std::memory_order_release); }
    }
    ResetHostView(); g_rematchApi = g_prov[slot].api; g_rematchSession.store(g_prov[slot].session, std::memory_order_release); g_activeHost = slot;
    return true;
}
// A v3 / v4 copy (pages v2 / v3) from a provider that offers it. Older providers answer BAD_VERSION: step down to v3, then v2, for
// good (snapVer). fresh = the v2 part with the v2 size / version (so the bridge validator applies); moreN = valid lines past 24.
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
bool RefreshRematchHost(ULONGLONG) {
    const uint64_t session = g_rematchSession.load(std::memory_order_acquire);
    if (!session) return false;
    if (g_rematchClosePending && g_rematchApi.Post(session, 0, rmb::CloseMenu) == rmb::Accepted) g_rematchClosePending = false;
    rmb::Snapshot fresh{}; fresh.size = sizeof(fresh); fresh.version = rmb::kVersion;
    const bool prov = g_activeHost >= 0;
    static N3PageSnapshotV4 wide;  // render thread only
    uint32_t moreN = 0;
    bool got = false;
    if (prov && g_activeHost < kHostMax && g_prov[g_activeHost].snapVer > N3PAGES_SNAPSHOT_VERSION) {
        ProvHost& h = g_prov[g_activeHost];
        if (HostSnapshotWide(h, session, wide, fresh, moreN)) got = true;
    } else got = g_rematchApi.CopySnapshot(session, &fresh, sizeof(fresh)) == rmb::Accepted;
    if (got && ValidHostSnapshot(fresh, session, prov)) {
        g_rematchView = fresh; g_rematchFreshAt = fresh.workerTickMs;
        if (prov && g_activeHost < kHostMax && g_prov[g_activeHost].snapVer > N3PAGES_SNAPSHOT_VERSION) {
            memcpy(g_hostValueColor, wide.v3.value_color, sizeof wide.v3.value_color);
            memset(g_hostValueColor + rmb::kMaxRows, 0, sizeof g_hostValueColor - sizeof wide.v3.value_color);
            g_hostMoreN = moreN;
            for (uint32_t i = 0; i < moreN; ++i) { memcpy(&g_hostMoreRows[i], &wide.more_rows[i], sizeof g_hostMoreRows[i]); g_hostValueColor[rmb::kMaxRows + i] = wide.more_value_color[i]; }
        } else { memset(g_hostValueColor, 0, sizeof g_hostValueColor); g_hostMoreN = 0; }
        g_provGotoFlags = prov ? fresh.flags & pageroute::kProviderOnlyFlags : 0;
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
