// tk_services.h - what TestKit takes from other modules, all through tool services (shared/abi). Each one may be missing: every call
// here then says "unknown" or does nothing. Looked up at each use, because a provider may publish after TestKit has started.
#pragma once
#include <windows.h>
#include <cstdint>

#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "../../shared/abi/probe_abi.h"

namespace tk {

inline const Nioh3CoreApi* g_core = nullptr;  // v4 table, set once by Nioh3Mod_Init (tests: null = no service at all)

// ---- GameState: menu, pause, loading ----
inline const N3GameStateApi* GameState() {
    return static_cast<const N3GameStateApi*>(N3SvcGet(g_core, N3_GAMESTATE_SVC, N3_GAMESTATE_VERSION));
}
inline bool HaveGameState() { return GameState() != nullptr; }
// from now on the tool samples once per frame. Counts before the tool publishes too.
inline void UseGameState() {
    if (g_core) g_core->svc_acquire(N3_GAMESTATE_SVC, "TestKit");
}
inline int PauseReason() {  // N3GS_REASON_*
    const auto* g = GameState();
    N3GameState s = {};
    s.size = sizeof s;
    return g && g->get(&s) ? s.reason : N3GS_REASON_UNKNOWN;
}

// ---- the mod menu (menustate v4): menu items, scripted keys ----
inline const N3MenuStateApi* Menu() {
    const auto* m = static_cast<const N3MenuStateApi*>(N3SvcGet(g_core, N3_MENUSTATE_SVC, 4));
    return N3_SVC_HAS(m, N3MenuStateApi, virtual_input) && m->remote_get && m->remote_set && m->virtual_input ? m : nullptr;
}
inline int MenuRemote(const char* key, int set, int value, const char* text, char* reply, size_t n, unsigned ms) {
    const auto* m = Menu();
    if (!m) {
        snprintf(reply, n, "mod menu not available");
        return -1;
    }
    return set ? m->remote_set(key, value, text, reply, (uint32_t)n, ms) : m->remote_get(key, reply, (uint32_t)n, ms);
}
inline int MenuRepeatGate() {
    const auto* m = Menu();
    return m && m->repeat_gate ? m->repeat_gate() : -1;
}

// ---- Probe: the profiler's measuring windows (sink) and the log that player reports carry (feed) ----
inline const N3ProbeApi* Probe() { return static_cast<const N3ProbeApi*>(N3SvcGet(g_core, N3_PROBE_SVC, N3_PROBE_VERSION)); }
inline const N3ProbeSink* Sink() {
    const auto* p = Probe();
    return p && p->sink ? p->sink() : nullptr;
}
inline void WindowMode(bool on) {
    if (const auto* s = Sink(); s && s->window_mode) s->window_mode(on);
}
inline void WindowBegin() {
    if (const auto* s = Sink(); s && s->window_begin) s->window_begin();
}
inline void WindowEnd(const char* tag) {
    if (const auto* s = Sink(); s && s->window_end) s->window_end(tag);
}
inline void WindowLog(const char* tag) {  // worker thread; nullptr: drop what was gathered between two windows
    if (const auto* s = Sink(); s && s->window_log) s->window_log(tag);
}
inline bool Vram(double* localUsed, double* localBudget, double* nonLocalUsed, double* nonLocalBudget) {
    const auto* s = Sink();
    return s && s->vram && s->vram(localUsed, localBudget, nonLocalUsed, nonLocalBudget) != 0;
}
inline bool FeedLog(const char* line) {
    const auto* p = Probe();
    const N3ProbeFeed* f = p && p->feed ? p->feed() : nullptr;
    if (!f || !f->log) return false;
    f->log(line);
    return true;
}

}  // namespace tk
