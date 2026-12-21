// pages_provider_impl.h - "page.BossRematch" (shared/abi/pages_abi.h v1): Boss Matches' tab as a Page Provider (tools batch D).
// Included inside ui.cpp's private namespace right after menu_bridge_impl.h. A thin adapter over the SAME bridge session:
// EngineFix attaches the old bridge (rematch_menu_bridge.h) for the pages Boss Rematch still hosts (TOOLS-F: Soul Cores) and this
// provider for Boss Matches; both get the one session (one input owner), so nothing runs twice. The adapter adds what the bridge
// cannot say: the cross-tab jump (N3PG_F_GOTO + goto_tab) the Return gate's Training rows ask for (rematch::UiTakeGoto, F-tr).
static_assert(sizeof(N3PageSnapshot) == sizeof(mb::Snapshot), "page snapshot = bridge v2 snapshot");
static_assert(N3PAGES_SNAPSHOT_VERSION == mb::kVersion, "page snapshot version = bridge version");
static_assert(N3PG_OK == mb::Accepted && N3PG_BUSY == mb::Busy && N3PG_UNAVAILABLE == mb::Unavailable && N3PG_BAD_VERSION == mb::BadVersion &&
              N3PG_STALE_SESSION == mb::StaleSession && N3PG_STALE_GEN == mb::StaleGeneration && N3PG_BAD_ARG == mb::InvalidArgument, "results");
static_assert(N3PG_CLOSE == mb::CloseMenu && N3PG_UP == mb::Up && N3PG_BACK == mb::Back && N3PG_F_HOST_MENU == mb::HostMenu &&
              N3PG_F_CLOSE_REQ == mb::CloseRequested && N3PG_F_COVER == mb::CoverActive, "actions / flags");
std::atomic<const char*> g_bridgeGoto{nullptr};  // the service the last close asked the host to open (taken by PvGoto)
void GotoTaken(const char* svc) { if (svc) g_bridgeGoto.store(svc); }
int PvAttach(uint64_t host, uint64_t* session) {
    uint64_t cur = 0;
    { BridgeTryLock lock; if (!lock.held) return mb::Busy; cur = g_bridgeHost; }
    return BridgeAttach(cur ? cur : host, session);  // one bridge owner: the host's bridge attach and this provider share it
}
int PvDetach(uint64_t session) { (void)session; return mb::Accepted; }  // shared session: the bridge attach owns its lifetime
int PvPost(uint64_t session, uint64_t generation, uint32_t action) {
    if (action == N3PG_OPEN || action == N3PG_RESUME) g_bridgeGoto.store(nullptr);
    const uint32_t a = action == N3PG_OPEN ? (uint32_t)mb::OpenRematch : action == N3PG_RESUME ? (uint32_t)mb::ResumeRematch
                     : action <= N3PG_BACK ? action : 0xFFFFFFFFu;
    return a == 0xFFFFFFFFu ? (int)mb::InvalidArgument : BridgePost(session, generation, a);
}
int PvCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    const int r = BridgeSnapshot(session, reinterpret_cast<mb::Snapshot*>(out), bytes);
    if (r == mb::Accepted && (out->flags & N3PG_F_CLOSE_REQ) && g_bridgeGoto.load()) out->flags |= N3PG_F_GOTO;
    return r;
}
const char* PvGoto(uint64_t session) {
    { BridgeTryLock lock; if (!lock.held || !session || session != g_bridgeSession) return nullptr; }
    return g_bridgeGoto.exchange(nullptr);
}
const N3PageProvider kRematchPages = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRematch", "Boss Matches",
                                      N3PAGES_REQUIRED_CAPS | N3PG_CAP_COVER, 0, &PvAttach, &PvDetach, &PvPost, &PvCopy, &BridgePresentCover, &PvGoto};
// Publish once Core v4 is there (it loads before every mod; an older Core = no provider, EngineFix keeps the bridge route).
void PublishRematchPages() {
    const HMODULE core = GetModuleHandleW(L"Core.dll");
    const auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
    const Nioh3CoreApi* api = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) { Log("Menu: page.BossRematch not published (Core older than v4): EngineFix uses the bridge"); return; }
    const int ok = api->svc_publish("page.BossRematch", N3PAGES_VERSION,
                                    &kRematchPages, (uint32_t)sizeof kRematchPages, "BossRematch");
    Log("Menu: page.BossRematch %s (Boss Matches tab; Return gate jumps to Training's tab)", ok ? "published" : "NOT published (name taken)");
}
