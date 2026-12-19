// Included inside ui.cpp's private namespace. Only HostedTick runs Ui* methods.
namespace mb = rematch_menu_bridge;
SRWLOCK g_bridgeLock = SRWLOCK_INIT;
mb::Queue<> g_bridgeQueue;
mb::Snapshot g_bridgeSnapshot{};
uint64_t g_bridgeHost = 0, g_bridgeSession = 0, g_bridgeNext = 0;
bool g_bridgeClose = false, g_bridgeHostMenu = false;
std::atomic<bool> g_bridgeAvailable{false};
HANDLE g_bridgeWake = nullptr;  // auto-reset event signaled on BridgePost/Attach so HostedThread wakes in <1ms (no 33ms tab-switch flash)
inline void WakeBridge() { if (g_bridgeWake) SetEvent(g_bridgeWake); }
struct BridgeTryLock {
    bool held = TryAcquireSRWLockExclusive(&g_bridgeLock) != FALSE;
    ~BridgeTryLock() { if (held) ReleaseSRWLockExclusive(&g_bridgeLock); }
};
bool g_hostedFightTest=false;
struct HostedTestRequest {
    uint64_t serial=0,session=0,deadline=0,token=0;
    int state=0; // 0 none, 1 queued, 2 cover begun, 3 refused (never retry)
    char row[24]{},reason[160]{};
} g_hostedTest;
uint64_t g_hostedTestNext=0;
void RefuseHostedTest(const char* reason){
    if(g_hostedTest.state==1){g_hostedTest.state=3;snprintf(g_hostedTest.reason,sizeof(g_hostedTest.reason),"%s",reason);}
}
void BridgeTestFight(const char* row,char* reply,size_t n) {
    if(!g_hostedFightTest){snprintf(reply,n,"error HostedFightTest disabled");return;}
    BridgeTryLock lock;if(!lock.held){snprintf(reply,n,"error hosted test busy");return;}
    const uint64_t now=GetTickCount64();
    if(g_hostedTest.state==1 && (now>=g_hostedTest.deadline || g_hostedTest.session!=g_bridgeSession))RefuseHostedTest("request expired or host changed");
    if(!row || !*row){
        snprintf(reply,n,"serial=%llu session=%llu state=%d row=%s token=%llu reason=%s",g_hostedTest.serial,g_hostedTest.session,g_hostedTest.state,g_hostedTest.row,g_hostedTest.token,g_hostedTest.reason);return;
    }
    const size_t len=strlen(row);bool valid=len>1&&len<sizeof(g_hostedTest.row);
    for(size_t i=0;i<len;++i)valid=valid&&((row[i]>='A'&&row[i]<='Z')||(row[i]>='0'&&row[i]<='9'));
    if(!valid){snprintf(reply,n,"error exact row ID required");return;}
    if(!g_bridgeAvailable.load() || !g_bridgeSession || g_bridgeClose || !(g_bridgeSnapshot.flags&mb::HostedReady) ||
       !g_bridgeSnapshot.workerTickMs || now<g_bridgeSnapshot.workerTickMs || now-g_bridgeSnapshot.workerTickMs>=1500){snprintf(reply,n,"error hosted worker unavailable");return;}
    if(g_hostedTest.state==1 || g_bridgeQueue.count){snprintf(reply,n,"error another hosted action pending");return;}
    rematch::CoverInfo cover{};
    if(!rematch::CoverSnapshot(cover) || (cover.phase>=1&&cover.phase<=3)){snprintf(reply,n,"error cover busy or unknown");return;}
    g_hostedTest={};g_hostedTest.serial=++g_hostedTestNext;g_hostedTest.session=g_bridgeSession;
    g_hostedTest.deadline=now+5000;g_hostedTest.state=1;
    snprintf(g_hostedTest.row,sizeof(g_hostedTest.row),"%s",row);
    snprintf(g_hostedTest.reason,sizeof(g_hostedTest.reason),"queued UI-worker action only");
    snprintf(reply,n,"queued serial=%llu session=%llu row=%s",g_hostedTest.serial,g_hostedTest.session,g_hostedTest.row);
}
int BridgeAttach(uint64_t host, uint64_t* session) {
    if (!host || !session) return mb::InvalidArgument;
    if (!g_bridgeAvailable.load()) return mb::Unavailable;
    BridgeTryLock lock; if (!lock.held) return mb::Busy;
    if (g_bridgeHost && g_bridgeHost != host) return mb::Busy;
    if (!g_bridgeHost) {
        g_bridgeHost = host; g_bridgeSession = ++g_bridgeNext;
        g_bridgeQueue.Clear(); g_bridgeClose = true;
        g_bridgeSnapshot = {};
        g_bridgeSnapshot.size = sizeof(g_bridgeSnapshot); g_bridgeSnapshot.version = mb::kVersion;
        g_bridgeSnapshot.session = g_bridgeSession; g_bridgeSnapshot.generation = 1;
        g_hostRequested.store(true); // input hook becomes passthrough before HostedReady
    }
    *session = g_bridgeSession;
    WakeBridge();
    return mb::Accepted;
}
int BridgeDetach(uint64_t session) {
    BridgeTryLock lock; if (!lock.held) return mb::Busy;
    if (!session || session != g_bridgeSession) return mb::StaleSession;
    RefuseHostedTest("host detached");
    g_bridgeHost = g_bridgeSession = 0; g_bridgeQueue.Clear(); g_bridgeClose = true;
    WakeBridge();
    return mb::Accepted; // remain passthrough; never resurrect a second input owner
}
int BridgePost(uint64_t session, uint64_t generation, uint32_t action) {
    if (!mb::ValidAction(action)) return mb::InvalidArgument;
    BridgeTryLock lock; if (!lock.held) return mb::Busy;
    if (!session || session != g_bridgeSession) return mb::StaleSession;
    if (action == mb::CloseMenu) { RefuseHostedTest("host closed"); g_bridgeClose = true; g_bridgeQueue.Clear(); WakeBridge(); return mb::Accepted; }
    const bool isOpenAct = action == mb::OpenMenu || action == mb::OpenRematch || action == mb::OpenPractice ||
                           action == mb::ResumeRematch || action == mb::ResumePractice || action == mb::OpenPlayer ||
                           action == mb::ResumePlayer || action == mb::OpenStyle || action == mb::ResumeStyle ||
                           action == mb::OpenSoulCores || action == mb::ResumeSoulCores || action == mb::OpenWeapons ||
                           action == mb::ResumeWeapons || action == mb::OpenBossRush || action == mb::ResumeBossRush;
    if (g_bridgeClose) {
        if (!isOpenAct) return mb::Busy;
        // Rapid RB/LB tab switch out of and back into a hosted tab before the prior CloseMenu ticked: supersede the close cleanly.
        g_bridgeClose = false;
        g_bridgeQueue.Clear();
    }
    if (!(g_bridgeSnapshot.flags & mb::HostedReady)) return mb::Unavailable;
    if (generation != g_bridgeSnapshot.generation) return mb::StaleGeneration;
    const bool ok = g_bridgeQueue.Push({session, generation, action});
    if (ok) WakeBridge();
    return ok ? mb::Accepted : mb::Busy;
}
int BridgeSnapshot(uint64_t session, mb::Snapshot* out, uint32_t bytes) {
    if (!out || bytes != sizeof(*out) || out->size != sizeof(*out) || out->version != mb::kVersion) return mb::BadVersion;
    BridgeTryLock lock; if (!lock.held) return mb::Busy;
    if (!session || session != g_bridgeSession) return mb::StaleSession;
    *out = g_bridgeSnapshot;
    return mb::Accepted;
}
int BridgePresentCover(uint64_t session,uint64_t token) {
    BridgeTryLock lock;if(!lock.held)return mb::Busy;
    if(!session||session!=g_bridgeSession)return mb::StaleSession;
    if(g_bridgeClose || !(g_bridgeSnapshot.flags&mb::CoverActive))return mb::Unavailable;
    if(!token||token!=g_bridgeSnapshot.coverToken)return mb::StaleGeneration;
    rematch::CoverPresented(token);return mb::Accepted;
}
void PublishHostedModel() {
    rematch::UiRow rows[mb::kMaxRows]{};
    mb::Row next[mb::kMaxRows]{};
    char footer[sizeof(g_bridgeSnapshot.footer)]{};
    const uint32_t count = (uint32_t)rematch::UiFill(rows, mb::kMaxRows, footer, sizeof(footer));
    for (uint32_t i = 0; i < count; ++i) {
        memcpy(next[i].text, rows[i].text, sizeof(rows[i].text));
        next[i].color = rows[i].color; next[i].selected = rows[i].sel ? 1u : 0u;
    }
    if (count != g_bridgeSnapshot.rowCount || memcmp(next, g_bridgeSnapshot.rows, sizeof(next)) ||
        memcmp(footer, g_bridgeSnapshot.footer, sizeof(footer))) ++g_bridgeSnapshot.generation;
    g_bridgeSnapshot.rowCount = count;
    memcpy(g_bridgeSnapshot.rows, next, sizeof(next));
    memcpy(g_bridgeSnapshot.footer, footer, sizeof(footer));
    g_bridgeSnapshot.toast[0] = 0;
    rematch::Toast(g_bridgeSnapshot.toast, sizeof(g_bridgeSnapshot.toast), g_bridgeSnapshot.toastColor);
}
void HostedTick() {
    // This is the existing single UI worker. Never execute from the DX12 thread.
    AcquireSRWLockExclusive(&g_bridgeLock);
    const mb::Snapshot published = g_bridgeSnapshot;
    if (g_wnd) ShowWindow(g_wnd, SW_HIDE);
    if (!(g_bridgeSnapshot.flags & mb::HostedReady) || g_bridgeClose) {
        RefuseHostedTest("host closing or unavailable");
        rematch::CoverCancel(g_bridgeSnapshot.coverToken);
        Toggle(false); g_padEdges.store(0); g_toggleOwner.store(-1); g_owner.store(-1);
        g_latchEpoch.fetch_add(1); g_bridgeQueue.Clear(); g_bridgeClose = false;
        ++g_bridgeSnapshot.generation;
    }
    if(g_hostedTest.state==1) {
        const uint64_t now=GetTickCount64();
        if(!g_hostedFightTest || !g_bridgeSession || g_hostedTest.session!=g_bridgeSession || now>=g_hostedTest.deadline ||
           g_bridgeQueue.count || !published.workerTickMs || now<published.workerTickMs || now-published.workerTickMs>=1500)
            RefuseHostedTest("hosted action expired, interrupted or stale");
        else {
            // Consume before any front-end operation; no native retry on failure.
            g_hostedTest.state=3;
            if(rematch::UiTestFight(g_hostedTest.row,g_hostedTest.token,g_hostedTest.reason,sizeof(g_hostedTest.reason))) {
                g_hostedTest.state=2;Toggle(true);
            }
            ++g_bridgeSnapshot.generation;
        }
    }
    // Scans can reorder the boss list without an input. Validate the displayed
    // model before consuming an action, not merely the last action counter.
    if (g_bridgeSession && g_open.load()) PublishHostedModel();
    bool closeRequested = false;
    mb::QueuedAction action{};
    if (g_bridgeQueue.Pop(action) && action.session == g_bridgeSession && action.generation == g_bridgeSnapshot.generation) {
        if (action.action == mb::OpenMenu) { rematch::UiClearHostMenu(); g_bridgeHostMenu = false; Toggle(true); }
        else if (action.action == mb::OpenRematch || action.action == mb::OpenPractice || action.action == mb::OpenPlayer ||
                 action.action == mb::OpenStyle || action.action == mb::OpenSoulCores || action.action == mb::OpenWeapons || action.action == mb::OpenBossRush) {
            const int w = action.action == mb::OpenRematch ? 1 : action.action == mb::OpenPractice ? 2 : action.action == mb::OpenPlayer ? 3
                        : action.action == mb::OpenStyle ? 4 : action.action == mb::OpenSoulCores ? 5 : action.action == mb::OpenWeapons ? 6 : 7;
            rematch::UiClearHostMenu(); g_bridgeHostMenu = false; Toggle(true); rematch::UiOpenAt(w);
        }
        else if (action.action == mb::ResumeRematch || action.action == mb::ResumePractice || action.action == mb::ResumePlayer ||
                 action.action == mb::ResumeStyle || action.action == mb::ResumeSoulCores || action.action == mb::ResumeWeapons || action.action == mb::ResumeBossRush) {
            const int w = action.action == mb::ResumeRematch ? 1 : action.action == mb::ResumePractice ? 2 : action.action == mb::ResumePlayer ? 3
                        : action.action == mb::ResumeStyle ? 4 : action.action == mb::ResumeSoulCores ? 5 : action.action == mb::ResumeWeapons ? 6 : 7;
            rematch::UiClearHostMenu(); g_bridgeHostMenu = false; Toggle(true); rematch::UiOpenAt(w, true);
        }
        else if (g_open.load()) {
            switch (action.action) {
                case mb::Up: rematch::UiMove(-1); break;
                case mb::Down: rematch::UiMove(1); break;
                case mb::Left: rematch::UiChange(-1); break;
                case mb::Right: rematch::UiChange(1); break;
                case mb::PageUp: rematch::UiMove(-10); break;
                case mb::PageDown: rematch::UiMove(10); break;
                case mb::Accept: closeRequested = rematch::UiActHosted(); break;
                case mb::Back: closeRequested = rematch::UiBack(); break;
                default: break;
            }
        }
        if (closeRequested) { if (rematch::UiTakeHostMenu()) g_bridgeHostMenu = true; Toggle(false); }
        ++g_bridgeSnapshot.generation;
    }
    if (g_bridgeSession) {
        g_bridgeSnapshot.flags = mb::HostedReady | (g_open.load() ? mb::Open : 0u) | (closeRequested ? mb::CloseRequested : 0u) | (g_bridgeHostMenu && !g_open.load() ? mb::HostMenu : 0u);
        if (g_open.load() || closeRequested) PublishHostedModel();
        rematch::CoverInfo cover{};
        if(rematch::CoverSnapshot(cover)) {
            if(g_bridgeSnapshot.coverPhase!=cover.phase || g_bridgeSnapshot.coverToken!=cover.token)++g_bridgeSnapshot.generation;
            g_bridgeSnapshot.coverPhase=cover.phase;g_bridgeSnapshot.coverToken=cover.token;g_bridgeSnapshot.coverDeadline=cover.deadline;
            memcpy(g_bridgeSnapshot.coverReason,cover.reason,sizeof(cover.reason));
            if(cover.phase>=1&&cover.phase<=3)g_bridgeSnapshot.flags|=mb::CoverActive;
        }
        else {
            // A failed try-lock is unknown, never a transition to inactive.
            // Retain the last coherent publication and its heartbeat; permanent
            // contention therefore expires the existing host freshness lease.
            // Consumed actions stay consumed and their generation stays invalidated.
            const uint64_t generation = g_bridgeSnapshot.generation;
            g_bridgeSnapshot = published;
            g_bridgeSnapshot.generation = generation;
            ReleaseSRWLockExclusive(&g_bridgeLock);
            return;
        }
        g_bridgeSnapshot.workerTickMs = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&g_bridgeLock);
}
DWORD WINAPI HostedThread(void*) {
    for (;;) {
        GateReqTick();
        SoulPairKeys();
        HostedTick();
        if (g_bridgeWake) WaitForSingleObject(g_bridgeWake, 33);
        else Sleep(33);
    }
}
