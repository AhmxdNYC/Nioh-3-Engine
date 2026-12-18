#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// Included in menu.cpp's private namespace. Resolver work stays off Present.
namespace rmb = rematch_menu_bridge;
rmb::Api g_rematchApi{};
std::atomic<uint64_t> g_rematchSession{0};
std::atomic<bool> g_rematchResolverStarted{false};
std::atomic<uint64_t> g_rematchRendererTick{0};
rmb::Snapshot g_rematchView{};
bool g_rematchPage = false, g_rematchAwait = false, g_rematchOpened = false;
bool g_rematchClosePending = false;
bool g_rematchFromAddon = false;  // #13796: the current hosted page was opened by the add-on (Return object), not by the player
uint64_t g_rematchSentGeneration = 0;
uint32_t g_rematchLastAction = rmb::OpenMenu;
ULONGLONG g_rematchFreshAt = 0;
ULONGLONG g_rematchAwaitAt = 0;
ULONGLONG g_rematchNoAutoOpenUntil = 0;  // after the host closes its page, a stale Open snapshot must not reopen it
DWORD WINAPI ResolveRematchHost(void*) {
    const uint64_t host = (uint64_t)&g_rematchApi;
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
                        g_rematchApi = api;
                        g_rematchSession.store(session, std::memory_order_release);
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
bool RefreshRematchHost(ULONGLONG) {
    const uint64_t session = g_rematchSession.load(std::memory_order_acquire);
    if (!session) return false;
    if (g_rematchClosePending && g_rematchApi.Post(session, 0, rmb::CloseMenu) == rmb::Accepted) g_rematchClosePending = false;
    rmb::Snapshot fresh{}; fresh.size = sizeof(fresh); fresh.version = rmb::kVersion;
    if (g_rematchApi.CopySnapshot(session, &fresh, sizeof(fresh)) == rmb::Accepted && rmb::ValidSnapshot(fresh, session)) {
        g_rematchView = fresh; g_rematchFreshAt = fresh.workerTickMs;
        if (g_rematchAwait && fresh.generation != g_rematchSentGeneration) g_rematchAwait = false;
        if (fresh.flags & rmb::Open) g_rematchOpened = true;
    }
    const ULONGLONG now=GetTickCount64(); // clock after the worker snapshot, not before CopySnapshot
    return g_rematchFreshAt && now >= g_rematchFreshAt && now - g_rematchFreshAt < 1500 &&
        (!g_rematchAwait || now - g_rematchAwaitAt < 1500) && (g_rematchView.flags & rmb::HostedReady);
}
// Post result of the last call (rmb::Accepted etc). The worker holds the bridge lock for a whole tick, so Post can answer Busy (or StaleGeneration when
// the page rows changed since the last snapshot copy) while the player's press is already consumed; PostRematchNav keeps such a press and sends it again.
int g_rematchPostResult = rmb::Accepted;
uint32_t g_rematchRetryAction = 0; ULONGLONG g_rematchRetryUntil = 0;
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
