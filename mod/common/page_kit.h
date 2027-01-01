// page_kit.h - the Page Provider runtime a mod links in to draw its OWN tab (tools plan 3.3; user rules 2, 12, 13). C++17, Windows.
// T-static tool: header-only, included by exactly one translation unit per DLL. It holds the page trail, the cursor, the toast,
// the snapshot / action server (shared/abi/pages_abi.h, the rematch_menu_bridge v2 model) and the UI worker thread, and it
// publishes one "page.<Mod>[.<Tab>]" table per tab through Core v4 (svc_publish). The mod supplies only its pages (PkPages).
// Layout = Boss Rematch's hosted menu (title row, the scrolled list, a pinned Back, "-- group --" headers,
// footer, toast), so a tab looks the same whichever DLL draws it. Pure rules: page_kit_calc.h.
//
// Threads: every page callback runs on this DLL's UI worker (PkWorker) only. The host's attach / post / copy_snapshot calls are
// try-lock and non-blocking, from any thread. No game call happens inside a host callback.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../n3engine/src/core_api.h"  // before n3svc.h
#include "page_kit_calc.h"
#include "../shared/abi/pages_abi.h"
#include "../menu_navigation.h"
#include "reset_client.h"

namespace pk {

constexpr int kMaxRows = (int)N3PAGES_MAX_ROWS;  // lines on screen
constexpr int kMaxItems = 640;                   // rows a page may have; the longest: Training's arena list, up to 512
constexpr int kMaxTabs = 3;  // pages of one mod that stand in the menu by themselves (Training: Training, Player settings, Regular enemies)
constexpr int kReset = N3_RESET_ROW;  // row ids from here on: reset to defaults (ResetRows); the kit draws and runs them itself
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cCyan = 0xFFE08C;

struct Add {  // printf-style row writer (the hosted UiAdd)
    N3PageRow* rows;
    int cap;
    int k;
    void operator()(uint32_t color, bool sel, const char* fmt, ...) {
        if (k >= cap) return;
        va_list a;
        va_start(a, fmt);
        vsnprintf(rows[k].text, sizeof rows[k].text, fmt, a);
        va_end(a);
        rows[k].color = color;
        rows[k].selected = sel ? 1u : 0u;
        ++k;
    }
};

// What a mod supplies. Every function runs on the UI worker. `tab` = index into PkPages.tabs.
struct Pages {
    const char* mod;                    // [Mod] Name, e.g. "Training": the Core mod flag and the service owner
    int tab_count;                      // 1..kMaxTabs
    struct Tab { const char* tab; const char* title; int root_page; } tabs[kMaxTabs];  // tab nullptr = "page.<Mod>", "Player" = "page.<Mod>.Player"
    int back_item;                      // the page's Back row id (pinned below a long list)
    int (*items)(int* out, int cap);    // rows of the current page (pk::Page())
    void (*row)(Add& add, const int* it, int i, bool sel, const char* mk);  // one page row
    void (*title)(char* buf, size_t n); // the cyan first line
    void (*footer)(char* buf, size_t n, const int* it, int n_items);  // optional
    const char* (*group)(int item);     // optional "-- Name --" header above an item, nullptr = none
    void (*change)(int item, int dir);  // Left / Right on a row (dir -1 / +1)
    bool (*act)(int item);              // Accept on a row; true = close the menu
    bool (*back)();                     // optional Back hook before the page trail pops (true = consumed)
    void (*opened)(int tab, bool resume);  // optional, after OPEN / RESUME set the page
    void (*tick)();                     // optional, every worker pass (~33 ms, also while closed)
    void (*save_memo)(int tab, int* memo, int n);   // optional: extra per-tab state for RESUME (boss slot, filters)
    void (*load_memo)(int tab, const int* memo, int n);
};

// ---- state the pages read and write (UI worker only) ----
inline menu_nav::Trail<>& Trail() { static menu_nav::Trail<> t; return t; }
inline int& Sel() { static int s = 0; return s; }
inline int& Confirm() { static int c = -9; return c; }
inline char* Msg() { static char m[256]; return m; }
constexpr size_t kMsgSize = 256;
inline int Page() { return Trail().page; }
inline bool Enter(int page) { const bool ok = Trail().Enter(page, Sel()); Sel() = 0; Msg()[0] = 0; Confirm() = -9; return ok; }
inline bool EnterAt(int page, int sel) { return Trail().Enter(page, sel); }

namespace detail {
struct ToastState { SRWLOCK lock = SRWLOCK_INIT; char text[160] = ""; uint32_t color = cWhite; ULONGLONG until = 0; };
inline ToastState& Toasts() { static ToastState t; return t; }
struct Memo { bool valid = false; menu_nav::Trail<> pages; int sel = 0; int extra[8] = {}; };
struct Server {
    const Pages* pages = nullptr;
    SRWLOCK lock = SRWLOCK_INIT;
    N3PageSnapshot snap{};
    uint64_t host = 0, session = 0, next = 0;
    int queue[32] = {}; uint64_t queueGen[32] = {}; int qHead = 0, qCount = 0;
    bool closeReq = false, open = false;
    char gotoSvc[64] = "", gotoPending[64] = "";
    bool jumpFlag = false;  // cross-tab jump (N3PG_F_GOTO): pending = asked by a row, gotoSvc = published
    int curTab = 0;
    Memo memo[kMaxTabs];
    HANDLE wake = nullptr;
    volatile long* flag = nullptr;  // Core mod flag; null = no v3 Core (always on)
    const Nioh3CoreApi* core = nullptr;
    N3PageProvider tables[kMaxTabs]{};
    char names[kMaxTabs][64]{};
    N3Reset reset{};       // the "reset" service (ResetStart)
    volatile DWORD inPass = 0;  // the thread that holds `lock` for a worker pass
};
inline Server& S() { static Server s; return s; }
struct TryLock {
    bool held = TryAcquireSRWLockExclusive(&S().lock) != FALSE;
    ~TryLock() { if (held) ReleaseSRWLockExclusive(&S().lock); }
};
inline bool ModOn() { return !S().flag || *S().flag != 0; }
inline bool Push(uint64_t gen, uint32_t action) {
    Server& s = S();
    if (s.qCount == 32) return false;
    const int at = (s.qHead + s.qCount) % 32;
    s.queue[at] = (int)action; s.queueGen[at] = gen; ++s.qCount;
    return true;
}
inline bool Pop(uint64_t& gen, uint32_t& action) {
    Server& s = S();
    if (!s.qCount) return false;
    action = (uint32_t)s.queue[s.qHead]; gen = s.queueGen[s.qHead];
    s.qHead = (s.qHead + 1) % 32; --s.qCount;
    return true;
}
inline bool IsOpenAction(uint32_t a) { return a == N3PG_OPEN || a == N3PG_RESUME; }

// One attach / post / copy per tab: the tab index rides on the template so the C table needs no context pointer.
template <int T> int Attach(uint64_t host, uint64_t* session) {
    Server& s = S();
    if (!host || !session) return N3PG_BAD_ARG;
    if (!s.pages || !ModOn()) return N3PG_UNAVAILABLE;
    TryLock l; if (!l.held) return N3PG_BUSY;
    const int k = pk_attach_kind(s.host, host);
    if (k == PK_ATTACH_BUSY) return N3PG_BUSY;
    if (k == PK_ATTACH_NEW) {
        s.host = host; s.session = ++s.next;
        s.qCount = 0; s.closeReq = true;
        s.snap = N3PageSnapshot{};
        s.snap.size = sizeof s.snap; s.snap.version = N3PAGES_SNAPSHOT_VERSION;
        s.snap.session = s.session; s.snap.generation = 1;
    }
    *session = s.session;
    if (s.wake) SetEvent(s.wake);
    return N3PG_OK;
}
template <int T> int Detach(uint64_t session) {
    Server& s = S();
    TryLock l; if (!l.held) return N3PG_BUSY;
    if (!session || session != s.session) return N3PG_STALE_SESSION;
    s.host = s.session = 0; s.qCount = 0; s.closeReq = true;
    if (s.wake) SetEvent(s.wake);
    return N3PG_OK;
}
template <int T> int Post(uint64_t session, uint64_t generation, uint32_t action) {
    Server& s = S();
    if (action > N3PG_ACTION_LAST) return N3PG_BAD_ARG;
    if (!ModOn()) return N3PG_UNAVAILABLE;
    TryLock l; if (!l.held) return N3PG_BUSY;
    if (!session || session != s.session) return N3PG_STALE_SESSION;
    if (action == N3PG_CLOSE) { s.closeReq = true; s.qCount = 0; if (s.wake) SetEvent(s.wake); return N3PG_OK; }
    if (s.closeReq) {
        if (!IsOpenAction(action)) return N3PG_BUSY;
        s.closeReq = false; s.qCount = 0;  // a quick tab switch out and back in supersedes the pending close
    }
    if (!(s.snap.flags & N3PG_F_READY)) return N3PG_UNAVAILABLE;
    if (generation != s.snap.generation) return N3PG_STALE_GEN;
    // OPEN / RESUME carry the tab in the high byte of the queued action (one worker serves every tab of this mod)
    const bool ok = Push(generation, IsOpenAction(action) ? action | ((uint32_t)T << 8) : action);
    if (ok && s.wake) SetEvent(s.wake);
    return ok ? N3PG_OK : N3PG_BUSY;
}
template <int T> int Copy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    Server& s = S();
    if (!out || bytes != sizeof *out || out->size != sizeof *out || out->version != N3PAGES_SNAPSHOT_VERSION) return N3PG_BAD_VERSION;
    TryLock l; if (!l.held) return N3PG_BUSY;
    if (!session || session != s.session) return N3PG_STALE_SESSION;
    *out = s.snap;
    if (s.curTab != T) out->flags &= ~(uint32_t)(N3PG_F_OPEN | N3PG_F_CLOSE_REQ);  // only the open tab reads as open
    return N3PG_OK;
}

template <int T> const char* GotoTab(uint64_t session) {
    Server& s = S();
    TryLock l; if (!l.held) return nullptr;
    if (!session || session != s.session || !s.gotoSvc[0]) return nullptr;
    return s.gotoSvc;  // static storage: stays valid until the next jump
}

inline void Remember() {
    Server& s = S();
    Memo& m = s.memo[s.curTab];
    m.valid = true; m.pages = Trail(); m.sel = Sel();
    if (s.pages->save_memo) s.pages->save_memo(s.curTab, m.extra, 8);
}
inline void OpenTab(int tab, bool resume) {
    Server& s = S();
    if (s.open) Remember();
    s.curTab = tab;
    Trail().Reset();
    Trail().page = s.pages->tabs[tab].root_page;
    Sel() = 0; Confirm() = -9; Msg()[0] = 0;
    if (resume && s.memo[tab].valid) {
        const Memo& m = s.memo[tab];
        Trail() = m.pages; Sel() = m.sel;
        if (s.pages->load_memo) s.pages->load_memo(tab, m.extra, 8);
    }
    s.open = true; s.gotoPending[0] = 0;
    if (s.pages->opened) s.pages->opened(tab, resume);
}
// The current page's rows, in one buffer for all of the worker (the longest page fits, a short one writes only its own rows). Good until the next call.
inline int Items(int*& it) { static int buf[kMaxItems]; it = buf; return S().pages->items(buf, kMaxItems); }
inline bool Accept() {
    int* it;
    const int n = Items(it);
    if (!n) return false;
    if (Sel() >= n) Sel() = n - 1;
    if (it[Sel()] >= kReset) { Confirm() = -9; N3ResetPress(&S().reset, it[Sel()] - kReset, Msg(), (int32_t)kMsgSize); return false; }
    return S().pages->act(it[Sel()]);
}
inline bool BackAct() {
    if (S().pages->back && S().pages->back()) return false;
    if (Confirm() != -9) { Confirm() = -9; Msg()[0] = 0; return false; }
    Msg()[0] = 0;
    return !Trail().Back(Sel());
}
inline void Change(int dir) {
    int* it;
    const int n = Items(it);
    if (!n) return;
    if (Sel() >= n) Sel() = n - 1;
    if (it[Sel()] >= kReset) return;  // A only
    S().pages->change(it[Sel()], dir);
}
inline void Move(int dir) {
    int* it;
    const int n = Items(it);
    Sel() = pk_move(Sel(), dir, n);
    Confirm() = -9;
    Msg()[0] = 0;
}
}  // namespace detail

// Toast for the snapshot (any thread).
inline void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...) {
    detail::ToastState& t = detail::Toasts();
    char b[160];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    AcquireSRWLockExclusive(&t.lock);
    memcpy(t.text, b, sizeof b); t.color = color; t.until = GetTickCount64() + ms;
    ReleaseSRWLockExclusive(&t.lock);
}
inline bool MenuOpen() { return detail::S().open; }
// A row that opens another provider's tab (the Training tab's 'Boss Matches' row): call from Pages.act and return true (close).
// The host opens svc's tab, or ignores the jump when svc is absent. Show such a row only while ServicePresent(svc).
inline void GotoTab(const char* svc) { snprintf(detail::S().gotoPending, sizeof detail::S().gotoPending, "%s", svc ? svc : ""); }
inline bool ServicePresent(const char* svc) {
    const Nioh3CoreApi* c = detail::S().core;
    uint32_t sz = 0;
    return c && c->svc_get && svc && c->svc_get(svc, 1, &sz) != nullptr;
}
inline int CurrentTab() { return detail::S().curTab; }
// "Reset to defaults" (shared/abi/reset_abi.h). After Start: the mod's owner. Then ResetRows(add, page) puts "Reset this page" before a page's Back row, page 0 =
// "Reset this mod", for the first page. Nothing without the service or when the page has nothing to reset.
inline void ResetStart(const N3ResetOwner* o, void (*log)(const char*, ...)) {
    detail::Server& s = detail::S();
    if (s.pages && !N3ResetStart(&s.reset, s.core, o) && log) log("%s", N3_RESET_NONE);
}
inline const N3Reset* ResetOf() { return &detail::S().reset; }
template <class AddItem> void ResetRows(AddItem&& add, int page) { if (N3ResetHas(&detail::S().reset, page)) add(kReset + page); }
// An owner's differ() / reset() may be called by the menu's thread: hold this there, so that the worker is not in a page at the same time. Free on the worker itself.
struct Quiet {
    const bool mine = detail::S().inPass != GetCurrentThreadId();
    Quiet() { if (mine) AcquireSRWLockExclusive(&detail::S().lock); }
    ~Quiet() { if (mine) ReleaseSRWLockExclusive(&detail::S().lock); }
    Quiet(const Quiet&) = delete;
    Quiet& operator=(const Quiet&) = delete;
};

// The rows the host shows, built exactly like the hosted menu (rematch.cpp UiFill). UI worker only.
inline int Fill(N3PageRow* rows, int cap, char* footer, size_t nf) {
    const Pages& p = *detail::S().pages;
    Add add{rows, cap, 0};
    int& k = add.k;
    char title[112] = "";
    p.title(title, sizeof title);
    add(cCyan, false, "%s", title);
    int* it;
    const int n = detail::Items(it);
    Sel() = pk_clamp_sel(Sel(), n);
    const int sel = Sel();
    const auto group = [&p](int item) { return item >= kReset ? "Defaults" : p.group(item); };
    const bool grouped = p.group && n > 0 && (group(it[0]) != nullptr || (n > 1 && group(it[1]) != nullptr));
    const PkWindow w = pk_window(n, sel, cap, grouped ? 1 : 0, n > 0 && it[n - 1] == p.back_item, p.group ? pk_headers(it, n, group) : 0);
    const char* lastGroup = nullptr;
    for (int i = w.first; i < w.n_list && k < cap - 1 - w.pin_back; ++i) {
        const bool s = i == sel;
        if (p.group) {
            if (const char* grp = group(it[i])) {
                if (grp != lastGroup && k < cap - 2) add(cCyan, false, "-- %s --", grp);
                lastGroup = grp;
            }
        }
        if (it[i] >= kReset) add(s ? cWhite : cGray, s, "%s %s   %s", s ? ">" : " ", N3ResetLabel(&detail::S().reset, it[i] - kReset), N3ResetValue(&detail::S().reset, it[i] - kReset));
        else p.row(add, it, i, s, s ? ">" : " ");
    }
    if (w.pin_back && k < cap) add(sel == n - 1 ? cWhite : cGray, sel == n - 1, "%s Back   B / Esc / Backspace", sel == n - 1 ? ">" : " ");
    if (footer && nf) {
        footer[0] = 0;
        if (sel >= 0 && sel < n && it[sel] >= kReset) snprintf(footer, nf, "%s", Msg()[0] ? Msg() : N3ResetHelp(&detail::S().reset, it[sel] - kReset));
        else if (p.footer) p.footer(footer, nf, it, n);
    }
    return k;
}

namespace detail {
inline void Publish() {
    Server& s = S();
    N3PageRow next[kMaxRows]{};
    char footer[sizeof s.snap.footer]{};
    const uint32_t count = (uint32_t)Fill(next, kMaxRows, footer, sizeof footer);
    const bool changed = count != s.snap.row_count || memcmp(next, s.snap.rows, sizeof next) || memcmp(footer, s.snap.footer, sizeof footer);
    s.snap.generation = pk_next_gen(s.snap.generation, changed ? 1 : 0);
    s.snap.row_count = count;
    memcpy(s.snap.rows, next, sizeof next);
    memcpy(s.snap.footer, footer, sizeof footer);
    s.snap.toast[0] = 0;
    ToastState& t = Toasts();
    AcquireSRWLockShared(&t.lock);
    if (t.text[0] && GetTickCount64() < t.until) { memcpy(s.snap.toast, t.text, sizeof s.snap.toast); s.snap.toast_color = t.color; }
    ReleaseSRWLockShared(&t.lock);
}
inline void WorkerPass() {
    Server& s = S();
    if (s.pages->tick) s.pages->tick();
    AcquireSRWLockExclusive(&s.lock);
    s.inPass = GetCurrentThreadId();
    if (!ModOn() && s.open) s.closeReq = true;  // turned off on the Mods page: the tab goes away, the menu closes cleanly
    if (!(s.snap.flags & N3PG_F_READY) || s.closeReq) {
        if (s.open) Remember();
        s.open = false; s.qCount = 0; s.closeReq = false;
        ++s.snap.generation;
    }
    if (s.session && s.open) Publish();
    bool closeRequested = false;
    uint64_t gen = 0; uint32_t action = 0;
    if (Pop(gen, action) && gen == s.snap.generation) {
        const uint32_t base = action & 0xFF;
        if (base == N3PG_OPEN || base == N3PG_RESUME) { OpenTab((int)(action >> 8) % (s.pages->tab_count > 0 ? s.pages->tab_count : 1), base == N3PG_RESUME); }
        else if (s.open) {
            switch (base) {
                case N3PG_UP: Move(-1); break;
                case N3PG_DOWN: Move(1); break;
                case N3PG_PAGE_UP: Move(-10); break;
                case N3PG_PAGE_DOWN: Move(10); break;
                case N3PG_LEFT: Change(-1); break;
                case N3PG_RIGHT: Change(1); break;
                case N3PG_ACCEPT: closeRequested = Accept(); break;
                case N3PG_BACK: closeRequested = BackAct(); break;
                default: break;
            }
        }
        bool jump = false;
        if (closeRequested) {
            if (s.gotoPending[0]) { memcpy(s.gotoSvc, s.gotoPending, sizeof s.gotoSvc); s.gotoPending[0] = 0; jump = true; }
            Remember(); s.open = false;
        }
        s.jumpFlag = jump;
        ++s.snap.generation;
    }
    if (s.session) {
        s.snap.flags = N3PG_F_READY | (s.open ? N3PG_F_OPEN : 0u) | (closeRequested ? N3PG_F_CLOSE_REQ : 0u) |
                       (closeRequested && s.jumpFlag ? N3PG_F_GOTO : 0u);
        if (s.open || closeRequested) Publish();
        s.snap.worker_tick_ms = GetTickCount64();
    }
    s.inPass = 0;
    ReleaseSRWLockExclusive(&s.lock);
}
inline DWORD WINAPI Worker(void*) {
    for (;;) {
        WorkerPass();
        WaitForSingleObject(S().wake, 33);
    }
}
inline const Nioh3CoreApi* CoreTable() {
    const HMODULE core = GetModuleHandleW(L"Core.dll");
    const auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    return NIOH3_CORE_HAS_V4(t) ? t : nullptr;
}
template <int T> void FillTable(N3PageProvider& t, const Pages& p) {
    t.hdr.size = sizeof t; t.hdr.version = N3PAGES_VERSION;
    t.mod = p.mod; t.title = p.tabs[T].title;
    t.caps = N3PAGES_REQUIRED_CAPS; t.reserved = 0;
    t.attach = Attach<T>; t.detach = Detach<T>; t.post = Post<T>; t.copy_snapshot = Copy<T>; t.present_cover = nullptr;
    t.goto_tab = GotoTab<T>;
}
}  // namespace detail

// Start the worker and publish one table per tab. core = the v4 Core table (Nioh3Mod_Init's argument), or nullptr to look it up.
// worker = false only in tests (they call detail::WorkerPass themselves).
// Returns the number of tabs published (0 = no v4 Core: the mod still runs, it just has no tab of its own on this install).
inline int Start(const Pages* pages, const Nioh3CoreApi* core, void (*log)(const char*, ...), bool worker = true) {
    detail::Server& s = detail::S();
    if (s.pages || !pages || pages->tab_count < 1 || pages->tab_count > kMaxTabs) return 0;
    s.pages = pages;
    if (!core) core = detail::CoreTable();
    if (!NIOH3_CORE_HAS_V4(core)) { if (log) log("pages: no Core v4, %s draws no tab of its own this session", pages->mod); return 0; }
    s.core = core;
    if (core->mod_flag) s.flag = core->mod_flag(pages->mod);
    s.wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    detail::FillTable<0>(s.tables[0], *pages);
    static_assert(kMaxTabs == 3, "one FillTable per tab");
    detail::FillTable<1>(s.tables[1], *pages);
    detail::FillTable<2>(s.tables[2], *pages);
    int published = 0;
    for (int i = 0; i < pages->tab_count; ++i) {
        const char* tab = pages->tabs[i].tab;
        if (!(tab ? N3PagesSvcNameTab(pages->mod, tab, s.names[i], sizeof s.names[i]) : N3PagesSvcName(pages->mod, s.names[i], sizeof s.names[i]))) continue;
        const int ok = core->svc_publish(s.names[i], N3PAGES_VERSION, &s.tables[i], (uint32_t)sizeof s.tables[i], pages->mod);
        if (log) log("pages: %s tab '%s' %s", s.names[i], pages->tabs[i].title, ok ? "published" : "REFUSED (another owner holds the name)");
        published += ok ? 1 : 0;
    }
    s.snap.size = sizeof s.snap; s.snap.version = N3PAGES_SNAPSHOT_VERSION; s.snap.generation = 1;
    if (worker)
        if (HANDLE t = CreateThread(nullptr, 0, detail::Worker, nullptr, 0, nullptr)) CloseHandle(t);
    return published;
}

}  // namespace pk
