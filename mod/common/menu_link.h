// menu_link.h - what a module without a menu needs from the menu side, through Core's services only (C++17, header only).
//   "menustate" (abi/menustate_abi.h)  is the mod menu open, does a game menu hold the pad, the right stick of the last pad read (v3),
//                                      menu items by key (v4), window keys, key times, report times (v5)
//   "overlay"   (abi/overlay_abi.h)    the notice box on the game view (v2)
//   "gamestate" (abi/gamestate_abi.h)  why the game stands still: a menu, a pause, a loading screen (the GameState tool)
// Any of them may be missing, older than a field, or there only later. Each reader below says what it returns then.
//
// Start() runs one small thread that looks the services up; nothing else here does. The readers only load a pointer and call the
// table: no lookup, no lock of ours, no memory, no log line, so the frame-generation path may call them every frame, also inside its
// own locks. Never call Start() from DllMain.
// Core has no "withdraw": a table is valid for the session. The DLL it lives in is pinned when it is found, so an unload cannot pull
// the code away under a reader. A publisher that merely stops working is seen by the age of its data (the stick's time).
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "../n3engine/src/core_api.h"
#include "game_menu.h"  // N3GmReason
#include "../shared/abi/n3svc.h"
#include "../shared/abi/gamestate_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/overlay_abi.h"

namespace menulink {

using LogFn = void (*)(const char* fmt, ...);
constexpr const char* kUser = "EngineFix";
constexpr DWORD kSoonMs = 500, kLaterMs = 5000, kMissingMs = 120000;  // looked up often for 2 min, then "missing" is said once

struct Links {
    std::atomic<const N3MenuStateApi*> menu{nullptr};
    std::atomic<const N3OverlayApi*> overlay{nullptr};
    std::atomic<const N3GameStateApi*> game{nullptr};
    std::atomic<const Nioh3CoreApi*> core{nullptr};
    std::atomic<LogFn> log{nullptr};
    std::atomic<bool> started{false};
    bool saidMissing = false;  // the lookup thread only
};
inline Links g_links;

// ---- the lookup (its own thread, or a test) --------------------------------------------------------------------------------
template <class T>
bool Bind(const Nioh3CoreApi* core, const char* name, std::atomic<const T*>& slot) {  // true = found just now
    if (slot.load(std::memory_order_relaxed)) return false;
    const T* t = static_cast<const T*>(N3SvcGet(core, name, 1));  // any version: newer fields are checked one by one
    if (!t) return false;
    HMODULE keep = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(t), &keep);
    slot.store(t, std::memory_order_release);
    return true;
}
inline bool HasStick(const N3MenuStateApi* m) { return N3_SVC_HAS(m, N3MenuStateApi, last_right_stick) && m->last_right_stick; }
inline bool HasInput(const N3MenuStateApi* m) {  // the v5 block, all of it or none
    return N3_SVC_HAS(m, N3MenuStateApi, input_tail) && m->swallow_message && m->report_held && m->report_anchor_ms && m->tip_skip_allowed &&
           m->last_release && m->any_down && m->input_tail;
}
inline bool HasNotice(const N3OverlayApi* o) {
    return N3_SVC_HAS(o, N3OverlayApi, notice_done) && o->notice_show && o->notice_done;
}
// One round. waitedMs = how long we have been looking. true = everything is there, no more rounds needed.
inline bool Poll(const Nioh3CoreApi* core, ULONGLONG waitedMs) {
    Links& l = g_links;
    const LogFn log = l.log.load(std::memory_order_acquire);
    if (core) l.core.store(core, std::memory_order_release);
    if (Bind(core, N3_MENUSTATE_SVC, l.menu) && log) {
        const N3MenuStateApi* m = l.menu.load();
        if (!HasStick(m) || !HasInput(m))
            log("MENULINK: menustate v%u is too old:%s%s", m->hdr.version,
                HasStick(m) ? "" : " it does not give the right stick (frame warp runs without stick prediction)",
                HasInput(m) ? "" : " it does not give the menu's key times (HoldKeyGap adds no stall time)");
        else if (l.saidMissing) log("MENULINK: menustate v%u found late", m->hdr.version);
    }
    if (Bind(core, N3_OVERLAY_SVC, l.overlay) && log && l.saidMissing) log("MENULINK: overlay v%u found late", l.overlay.load()->hdr.version);
    if (Bind(core, N3_GAMESTATE_SVC, l.game)) {
        core->svc_acquire(N3_GAMESTATE_SVC, kUser);  // from now on the tool samples once per game frame
        if (log && l.saidMissing) log("MENULINK: gamestate v%u found late", l.game.load()->hdr.version);
    }
    const bool menu = l.menu.load() != nullptr, overlay = l.overlay.load() != nullptr, game = l.game.load() != nullptr;
    if (menu && overlay && game) return true;
    if (waitedMs >= kMissingMs && !l.saidMissing) {
        l.saidMissing = true;
        if (log)
            log("MENULINK: missing after 2 min:%s%s%s - %s", menu ? "" : " menustate", overlay ? "" : " overlay", game ? "" : " gamestate",
                menu || game ? "what needs them stays off, the rest runs"
                             : "nothing says whether a menu is open, so frame warp passes every frame on unchanged");
    }
    return false;
}
inline const Nioh3CoreApi* FindCore() {  // asked again until it is there: Core.dll can come up after us
    HMODULE m = GetModuleHandleW(L"Core.dll");
    const auto get = m ? reinterpret_cast<Nioh3Core_GetApi_t>(reinterpret_cast<void*>(GetProcAddress(m, "Nioh3Core_GetApi"))) : nullptr;
    const Nioh3CoreApi* c = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    return NIOH3_CORE_HAS_V4(c) ? c : nullptr;
}
inline DWORD WINAPI LookupThread(void*) {
    const ULONGLONG t0 = GetTickCount64();
    const Nioh3CoreApi* core = nullptr;
    for (;;) {
        if (!core) core = FindCore();
        const ULONGLONG waited = GetTickCount64() - t0;
        if (Poll(core, waited)) return 0;
        Sleep(waited < kMissingMs ? kSoonMs : kLaterMs);
    }
}
// Every feature that reads something calls this from its own Start; the first call starts the thread.
inline void Start(LogFn log) {
    if (g_links.started.exchange(true)) return;
    g_links.log.store(log, std::memory_order_release);
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, LookupThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) {
        SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(h);
    } else if (log) {
        log("MENULINK: lookup thread failed (%lu): the menu's services are not used this session", GetLastError());
    }
}

// ---- readers (any thread, any time) ----------------------------------------------------------------------------------------
// The mod menu: 1 open, 0 closed, -1 nobody publishes it.
inline int MenuOpen() {
    const N3MenuStateApi* m = g_links.menu.load(std::memory_order_acquire);
    return N3_SVC_HAS(m, N3MenuStateApi, menu_open) && m->menu_open ? (m->menu_open() ? 1 : 0) : -1;
}
// A level load runs: read live, no lock. 1 / 0, -1 unknown.
inline int LoadingNow() {
    const N3GameStateApi* g = g_links.game.load(std::memory_order_acquire);
    const int f = N3_SVC_HAS(g, N3GameStateApi, stop_flags) && g->stop_flags ? g->stop_flags() : -1;
    return f < 0 ? -1 : (f & N3GS_STOP_LOADING) ? 1 : 0;
}
inline bool GameSample(N3GameState* s) {
    *s = {};
    s->size = sizeof *s;
    s->reason = N3GS_REASON_UNKNOWN;
    const N3GameStateApi* g = g_links.game.load(std::memory_order_acquire);
    return N3_SVC_HAS(g, N3GameStateApi, get) && g->get && g->get(s) != 0;
}
// Why the game stands still: 0 it runs, 1 a game menu, 2 time stopped, 3 loading, -1 unknown. Keeps the last answer while frames stop.
inline int PauseReason() {
    const int load = LoadingNow();  // live: the sample is a frame old, and a freeze is often the first frame of a load
    N3GameState s;
    const int have = GameSample(&s);
    return N3GmReason(&s, have, load < 0 ? -1 : load ? N3GS_STOP_LOADING : 0);
}
// Frame warp must leave the picture alone: the mod menu, a game menu, a pause, a cutscene (control off) or a loading screen is up.
// With menustate: the same signals as before the menu was split off, and no lock. Without it there is no mod menu, and the GameState
// tool answers for the game's own menus. Neither = true: an unchanged frame is always right, a turned menu or cutscene is not.
inline bool WarpOff() {
    if (LoadingNow() == 1) return true;
    const N3MenuStateApi* m = g_links.menu.load(std::memory_order_acquire);
    if (N3_SVC_HAS(m, N3MenuStateApi, game_menu_gate) && m->game_menu_gate) return m->game_menu_gate() != 0;
    N3GameState s;
    if (!GameSample(&s)) return true;
    if (s.on & (N3GS_MENU | N3GS_PAUSED | N3GS_LOADING | N3GS_CONTROL_OFF)) return true;
    return s.reason != N3GS_REASON_NONE;  // nothing is on, but a signal could not be read
}
// Raw right stick (-32768..32767) and when the pad was read (GetTickCount64 ms). Nobody gives it: 0, 0 and time 0 = "never read",
// which callers already treat as no stick. A publisher that stopped leaves an old time, and callers drop that by age.
inline void LastRightStick(int* rx, int* ry, uint64_t* atMs) {
    *rx = *ry = 0;
    *atMs = 0;
    const N3MenuStateApi* m = g_links.menu.load(std::memory_order_acquire);
    if (HasStick(m)) m->last_right_stick(rx, ry, atMs);
}
// ---- menustate v5: each says what the direct call to a closed menu said when nobody (or an older menu) answers ----
inline const N3MenuStateApi* Input() {
    const N3MenuStateApi* m = g_links.menu.load(std::memory_order_acquire);
    return HasInput(m) ? m : nullptr;
}
inline bool ReportHeld() {
    const N3MenuStateApi* m = Input();
    return m && m->report_held() != 0;
}
inline bool TipSkipAllowed() {
    const N3MenuStateApi* m = Input();
    return m && m->tip_skip_allowed() != 0;
}
inline bool LastRelease(long long* ageMs, long long* heldMs) {
    const N3MenuStateApi* m = Input();
    int64_t age = 0, held = 0;
    if (!m || !m->last_release(&age, &held)) return false;
    if (ageMs) *ageMs = age;
    if (heldMs) *heldMs = held;
    return true;
}
// Nobody sees the keys = nothing is down, like a pad the hooks cannot see: HoldKeyGap then never lengthens a tap into a hold.
inline bool AnyDown() {
    const N3MenuStateApi* m = Input();
    return m && m->any_down() != 0;
}
// The newest maxN input edges as JSON objects, oldest first; bytes written, 0 = none or no menu.
inline int InputTail(char* out, int cap, int maxN) {
    if (out && cap > 0) out[0] = 0;
    const N3MenuStateApi* m = Input();
    return m ? m->input_tail(out, cap, maxN, nullptr) : 0;
}
// menustate v4: a menu item by its key, as a menu press does it. Waits up to timeoutMs for the next frame. 0 = done, < 0 = not done,
// reply says why. A write holds the menu's write lease for its own length: only for what a tester switched on.
inline int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs) {
    if (!key || !reply || !n) return -1;
    const N3MenuStateApi* m = g_links.menu.load(std::memory_order_acquire);
    const Nioh3CoreApi* core = g_links.core.load(std::memory_order_acquire);
    if (!core || !N3_SVC_HAS(m, N3MenuStateApi, remote_set) || !m->remote_get || !m->remote_set) {
        snprintf(reply, n, m ? "the mod menu is too old for this" : "mod menu not available");
        return -1;
    }
    if (!set) return m->remote_get(key, reply, (uint32_t)n, timeoutMs);
    core->svc_acquire(N3_MENUSTATE_WRITE, kUser);
    const int r = m->remote_set(key, value, nullptr, reply, (uint32_t)n, timeoutMs);
    core->svc_release(N3_MENUSTATE_WRITE, kUser);
    return r;
}
// The overlay when it can show a notice. *tooOld = it is there, but cannot (waiting does not help).
inline const N3OverlayApi* NoticeBox(bool* tooOld) {
    const N3OverlayApi* o = g_links.overlay.load(std::memory_order_acquire);
    *tooOld = o && !HasNotice(o);
    return HasNotice(o) ? o : nullptr;
}

}  // namespace menulink
