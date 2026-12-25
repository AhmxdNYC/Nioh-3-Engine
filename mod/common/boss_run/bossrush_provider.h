// bossrush_provider.h - the page of a run of bosses as a Page Provider's callbacks (shared/abi/pages_abi.h); the mod's .cpp publishes them (Boss Rush: "page.BossRush", its
// tab in the slot it always had; Roguelike: one half of its tab, rl_play.h). The same model Boss Rematch's bridge used for this tab (bossrush/one/menu/
// menu_bridge_impl.h): attach / post queue an action; only the Boss Rush worker runs it (ProviderTick) and publishes the next snapshot.
// Every callback is try-only (never blocks the host's thread). No cover (Boss Rush draws none: the Trips tool covers its own trips).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_page_ui.h).
struct PageQueue {
    struct Act { uint64_t session, generation; uint32_t action; };
    Act a[16];
    int head = 0, count = 0;
    bool Push(const Act& x) { if (count >= 16) return false; a[(head + count++) % 16] = x; return true; }
    bool Pop(Act& x) { if (!count) return false; x = a[head]; head = (head + 1) % 16; --count; return true; }
    void Clear() { head = count = 0; }
};
SRWLOCK g_pgLock = SRWLOCK_INIT;
PageQueue g_pgQueue;
N3PageSnapshot g_pgSnap{};
uint64_t g_pgHost = 0, g_pgSession = 0, g_pgNext = 0;
bool g_pgClose = false, g_pgOpen = false;
HANDLE g_pgWake = nullptr;  // auto-reset: a post / attach wakes the worker at once (no 33 ms tab-switch flash)
struct PgTryLock {
    bool held = TryAcquireSRWLockExclusive(&g_pgLock) != FALSE;
    ~PgTryLock() { if (held) ReleaseSRWLockExclusive(&g_pgLock); }
};
bool PgAvailable() { return On() && g_rowsLoaded; }
void PgWake() { if (g_pgWake) SetEvent(g_pgWake); }

int PgAttach(uint64_t host, uint64_t* session) {
    if (!host || !session) return N3PG_BAD_ARG;
    if (!PgAvailable()) return N3PG_UNAVAILABLE;
    PgTryLock lock;
    if (!lock.held) return N3PG_BUSY;
    if (g_pgHost && g_pgHost != host) return N3PG_BUSY;
    if (!g_pgHost) {
        g_pgHost = host;
        g_pgSession = ++g_pgNext;
        g_pgQueue.Clear();
        g_pgClose = true;
        g_pgSnap = {};
        g_pgSnap.size = sizeof g_pgSnap;
        g_pgSnap.version = N3PAGES_SNAPSHOT_VERSION;
        g_pgSnap.session = g_pgSession;
        g_pgSnap.generation = 1;
    }
    *session = g_pgSession;
    PgWake();
    return N3PG_OK;
}
int PgDetach(uint64_t session) {
    PgTryLock lock;
    if (!lock.held) return N3PG_BUSY;
    if (!session || session != g_pgSession) return N3PG_STALE_SESSION;
    g_pgHost = g_pgSession = 0;
    g_pgQueue.Clear();
    g_pgClose = true;
    PgWake();
    return N3PG_OK;
}
int PgPost(uint64_t session, uint64_t generation, uint32_t action) {
    if (action > N3PG_ACTION_LAST) return N3PG_BAD_ARG;
    if (!PgAvailable()) return N3PG_UNAVAILABLE;
    PgTryLock lock;
    if (!lock.held) return N3PG_BUSY;
    if (!session || session != g_pgSession) return N3PG_STALE_SESSION;
    if (action == N3PG_CLOSE) { g_pgClose = true; g_pgQueue.Clear(); PgWake(); return N3PG_OK; }
    const bool open = action == N3PG_OPEN || action == N3PG_RESUME;
    if (g_pgClose) {
        if (!open) return N3PG_BUSY;
        g_pgClose = false;  // a quick tab switch out and back before the close ran: the open supersedes it
        g_pgQueue.Clear();
    }
    if (!(g_pgSnap.flags & N3PG_F_READY)) return N3PG_UNAVAILABLE;
    if (generation != g_pgSnap.generation) return N3PG_STALE_GEN;
    const bool ok = g_pgQueue.Push({session, generation, action});
    if (ok) PgWake();
    return ok ? N3PG_OK : N3PG_BUSY;
}
int PgCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    if (!out || bytes != sizeof *out || out->size != sizeof *out || out->version != N3PAGES_SNAPSHOT_VERSION) return N3PG_BAD_VERSION;
    PgTryLock lock;
    if (!lock.held) return N3PG_BUSY;
    if (!session || session != g_pgSession) return N3PG_STALE_SESSION;
    *out = g_pgSnap;
    return N3PG_OK;
}
// every line of the page (pages v4): the worker fills it, the menu's thread copies. A mod whose table has copy_lines (BR_CARDS: Roguelike) gives its snapshots as a window of it.
N3PageRow g_pgAll[N3PAGES_MAX_LINES];
int g_pgAllN = 0;
int PgLines(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    if (!out || !total || bytes < sizeof(N3PageLine)) return N3PG_BAD_ARG;
    PgTryLock lock;
    if (!lock.held) return N3PG_BUSY;
    if (!session || session != g_pgSession) return N3PG_STALE_SESSION;
    if (generation != g_pgSnap.generation) return N3PG_STALE_GEN;
    const uint32_t n = (uint32_t)g_pgAllN;
    for (uint32_t i = 0; i < count && first + i < n; ++i) {
        N3PageLine l{};
        l.row = g_pgAll[first + i];
        memcpy((char*)out + (size_t)i * bytes, &l, sizeof l);
    }
    *total = n;
    return N3PG_OK;
}

void PgPublishModel(bool now = true) {  // under g_pgLock; now = false: the whole list is made at most every 100 ms
    N3PageRow next[N3PAGES_MAX_ROWS]{};
    char footer[sizeof g_pgSnap.footer]{};
#if BR_CARDS
    static uint64_t at = 0;
    static N3PageRow all[N3PAGES_MAX_LINES];
    const uint64_t t = GetTickCount64();
    if (!now && t - at < 100) return;
    at = t;
    memset(all, 0, sizeof all);
    const int n = UiFill(all, (int)N3PAGES_MAX_LINES, footer, sizeof footer), top = (int)N3PAGES_MAX_ROWS;
    if (n != g_pgAllN || memcmp(all, g_pgAll, sizeof all)) { ++g_pgSnap.generation; memcpy(g_pgAll, all, sizeof all); g_pgAllN = n; }
    int sel = 0;
    for (int i = 0; i < n; ++i) if (all[i].selected) sel = i;
    int first = n > top ? sel - top / 2 : 1;  // the title stays, the rest scrolls with the cursor
    first = first > n - top + 1 ? n - top + 1 : first; first = first < 1 ? 1 : first;
    const uint32_t count = (uint32_t)(n < top ? n : top);
    if (n) next[0] = all[0];
    for (int i = 1; i < (int)count; ++i) next[i] = all[first + i - 1];
#else
    (void)now;
    const uint32_t count = (uint32_t)UiFill(next, (int)N3PAGES_MAX_ROWS, footer, sizeof footer);
#endif
    if (count != g_pgSnap.row_count || memcmp(next, g_pgSnap.rows, sizeof next) || memcmp(footer, g_pgSnap.footer, sizeof footer)) ++g_pgSnap.generation;
    g_pgSnap.row_count = count;
    memcpy(g_pgSnap.rows, next, sizeof next);
    memcpy(g_pgSnap.footer, footer, sizeof footer);
}
void PgSetOpen(bool on) {
    if (g_pgOpen && !on) UiRemember();
    g_pgOpen = on;
    g_rushMenuOpen = on;
}
// Boss Rush worker, every pass (~33 ms, or at once after a post)
void ProviderTick() {
    AcquireSRWLockExclusive(&g_pgLock);
    if (!PgAvailable()) {  // turned off: no tab; a host still attached sees UNAVAILABLE
        if (g_pgOpen) PgSetOpen(false);
        g_pgQueue.Clear();
        g_pgSnap.flags = 0;
        ReleaseSRWLockExclusive(&g_pgLock);
        return;
    }
    if (g_pgClose) {
        if (g_pgOpen) PgSetOpen(false);
        g_pgQueue.Clear();
        g_pgClose = false;
        ++g_pgSnap.generation;
    }
    if (g_pgOpen) RushShowReturn();  // the tab was open already when the Return object asked
    if (g_pgSession && g_pgOpen) PgPublishModel(g_pgQueue.count != 0);  // the model may change without input (a run's splits): validate before an action
    bool closeReq = false, acted = false;
    PageQueue::Act act{};
    if (g_pgQueue.Pop(act) && act.session == g_pgSession && act.generation == g_pgSnap.generation) {
        acted = true;
        if (act.action == N3PG_OPEN || act.action == N3PG_RESUME) { UiOpen(act.action == N3PG_RESUME); PgSetOpen(true); }
        else if (g_pgOpen) {
            switch (act.action) {
                case N3PG_UP: UiMove(-1); break;
                case N3PG_DOWN: UiMove(1); break;
                case N3PG_LEFT: UiChange(-1); break;
                case N3PG_RIGHT: UiChange(1); break;
                case N3PG_PAGE_UP: UiMove(-10); break;
                case N3PG_PAGE_DOWN: UiMove(10); break;
                case N3PG_ACCEPT: closeReq = UiAct(); break;
                case N3PG_BACK: closeReq = UiBack(); break;
                default: break;
            }
        }
    }
    if (g_startClose && g_pgOpen) closeReq = true;  // a waiting Start went off (RushStartWaitTick)
    g_startClose = false;
    if (closeReq || acted) {
        if (closeReq) PgSetOpen(false);
        ++g_pgSnap.generation;
    }
    if (g_pgSession) {
        g_pgSnap.flags = N3PG_F_READY | (g_pgOpen ? N3PG_F_OPEN : 0u) | (closeReq ? N3PG_F_CLOSE_REQ : 0u);
        if (g_pgOpen || closeReq) PgPublishModel(acted || closeReq);
        g_pgSnap.toast[0] = 0;
        Toast(g_pgSnap.toast, sizeof g_pgSnap.toast, g_pgSnap.toast_color);
        g_pgSnap.worker_tick_ms = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&g_pgLock);
}
