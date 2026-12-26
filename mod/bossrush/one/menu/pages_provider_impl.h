// pages_provider_impl.h - "page.BossRush.Match" (shared/abi/pages_abi.h v1): One boss's page as a Page Provider (tools batch D).
// Included inside ui.cpp's private namespace right after menu_bridge_impl.h. A thin adapter over that session (one input owner), and
// the only way a menu reaches it: the old Nioh3RematchMenuGetApi export is gone.
// No row here jumps to another mod's tab, so goto_tab always answers nullptr.
static_assert(sizeof(N3PageSnapshot) == sizeof(mb::Snapshot), "page snapshot = bridge v2 snapshot");
static_assert(N3PAGES_SNAPSHOT_VERSION == mb::kVersion, "page snapshot version = bridge version");
static_assert(N3PG_OK == mb::Accepted && N3PG_BUSY == mb::Busy && N3PG_UNAVAILABLE == mb::Unavailable && N3PG_BAD_VERSION == mb::BadVersion &&
              N3PG_STALE_SESSION == mb::StaleSession && N3PG_STALE_GEN == mb::StaleGeneration && N3PG_BAD_ARG == mb::InvalidArgument, "results");
static_assert(N3PG_CLOSE == mb::CloseMenu && N3PG_UP == mb::Up && N3PG_BACK == mb::Back && N3PG_F_HOST_MENU == mb::HostMenu &&
              N3PG_F_CLOSE_REQ == mb::CloseRequested && N3PG_F_COVER == mb::CoverActive, "actions / flags");
int PvPost(uint64_t session, uint64_t generation, uint32_t action) {
    const uint32_t a = action == N3PG_OPEN ? (uint32_t)mb::OpenRematch : action == N3PG_RESUME ? (uint32_t)mb::ResumeRematch
                     : action <= N3PG_BACK ? action : 0xFFFFFFFFu;
    return a == 0xFFFFFFFFu ? (int)mb::InvalidArgument : BridgePost(session, generation, a);
}
int PvCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    return BridgeSnapshot(session, reinterpret_cast<mb::Snapshot*>(out), bytes);
}
const char* PvGoto(uint64_t) { return nullptr; }
const N3PageProvider kRematchPages = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRush", "One boss",
                                      N3PAGES_REQUIRED_CAPS | N3PG_CAP_COVER, 0, &BridgeAttach, &BridgeDetach, &PvPost, &PvCopy, &BridgePresentCover, &PvGoto};
// Publish once Core v4 is there (it loads before every mod; an older Core = no provider, no pages).
void PublishRematchPages() {
    const HMODULE core = GetModuleHandleW(L"Core.dll");
    const auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
    const Nioh3CoreApi* api = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) { Log("Menu: page.BossRush.Match not published (Core older than v4): no pages"); return; }
    const int ok = api->svc_publish("page.BossRush.Match", N3PAGES_VERSION,
                                    &kRematchPages, (uint32_t)sizeof kRematchPages, "BossRush");
    Log("Menu: page.BossRush.Match %s (One boss)", ok ? "published" : "NOT published (name taken)");
}
