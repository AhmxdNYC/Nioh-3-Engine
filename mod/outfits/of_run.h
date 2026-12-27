// of_run.h - the mod's worker and its game-thread tick: finds the game's code once somebody needs it, follows the files Mod Forge
// writes, and lets a queued change through on the first safe frame.
//
//   worker (own thread, twice a second or when woken): file changes, the saved record, the search, opening / closing the tick
//   tick   (game thread, Core's tick_add; only while a change is queued): samples every safety signal and runs outfits::GameTick
//
// Partners, all optional: Core v4 (tick, services, context), the GameState tool (is a game menu open), Soul Cores (its context key).
// Without GameState nothing is ever changed: a pick answers with the reason. The only change to the game's code is outfitany.h's.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/loader_ctx.h"
#include "of_game.h"
#include "of_gate_calc.h"
#include "of_pages.h"
#include "outfitany.h"

namespace ofrun {

constexpr const char* kMod = "Outfits";
constexpr int kTickOrder = 410;     // after the GameState tool's sample of the same frame (-200)
constexpr DWORD kPumpMs = 500;
constexpr const char* kNoTool = "Outfits need the GameState tool that comes with the mods: install them again. Nothing changed.";
constexpr const char* kNotHere = "Outfits are not available on this game version";
constexpr const char* kNoTick = "Outfits are not available on this game version (no game-thread hook)";

constexpr const char* kStaleNote = "Some outfit parts are off since the game update. Close the game and open Mod Forge once.";
constexpr DWORD kNoteMs = 15000, kInGameMs = 3000;  // on screen; the character is there this long before it comes

enum Search : LONG { kNone, kLooking, kFound, kMissing };  // kMissing = not on this game version

inline const Nioh3CoreApi* g_core = nullptr;       // null = no Core v4: no page, no tick
inline volatile long* g_flag = nullptr;            // [Mods] Outfits
inline const N3GameStateApi* g_gs = nullptr;
inline volatile LONG g_search = kNone;
inline HANDLE g_event = nullptr;
inline volatile long g_gate = 0;                   // Core runs Tick only while this is 1
inline int g_tick = 0;
inline bool g_held = false;                        // worker: GameState acquired
inline bool g_wasOn = false;
inline uint64_t g_stampSeen = 0, g_stampPrev = 0;  // worker: the files' write times
inline ofgate::Watch g_watch;                      // game thread
inline ULONGLONG g_lastTick = 0;                   // game thread
inline void (*g_log)(const char*, ...) = nullptr;

inline bool On() { return !g_flag || *g_flag != 0; }
inline void Wake() { if (g_event) SetEvent(g_event); }
struct UiLock {
    UiLock() { AcquireSRWLockExclusive(&ofpages::g_ui); }
    ~UiLock() { ReleaseSRWLockExclusive(&ofpages::g_ui); }
};
inline const char* NotReady() {
    const LONG s = g_search;
    if (s == kFound || s == kMissing) return nullptr;  // missing: the pick itself says what was not found
    return g_gs ? "Still getting ready: try again in a moment. Nothing changed." : kNoTool;
}

// ---- game thread ------------------------------------------------------------------------------------------------------------
inline void Tick(void*) {
    if (!outfits::g_pending) return;
    if (!On()) return outfits::Drop("");  // turned off with a change still waiting: it never happens
    const ULONGLONG now = GetTickCount64();
    if (now - g_lastTick > ofgate::kFreshMs) outfits::g_pace.quietSince = 0;  // the look was not watched meanwhile
    g_lastTick = now;
    N3GameState s{};
    s.size = sizeof s;
    const bool have = g_gs && g_gs->get(&s) == 1;
    const ofgate::Menus m = g_watch.Read(have, s, now);
    if (!m.usable) {
        outfits::g_pace.quietSince = 0;
        if (g_watch.since) return;                     // the first samples of this stretch: wait
        outfits::PublishGate(outfits::Gate{}, -1, 0);  // no fresh sample: "the game is paused"
        return outfits::GameTick();
    }
    outfits::Gate g;
    g.sitesOk = g_search == kFound;
    g.gameMenu = m.gameMenu;
    g.controlOff = m.controlOff;
    g.online = ofgame::OnlineNow();
    g.soulCoreForm = N3_SVC_HAS(g_gs, N3GameStateApi, form_on) && g_gs->form_on() == 1;
    outfits::PublishGate(g, ofgame::PlayerNow(), now);
    outfits::GameTick();
    if (outfits::g_saveDirty) Wake();  // the worker writes the record
}

// ---- worker -------------------------------------------------------------------------------------------------------------------
inline bool IsStale() { return outfits::g_stale || outfitbody::g_stale; }
// Once per game start: something the player has on is off because of a game update. Said in the game, where nobody opens the Outfits
// page to find out. Without the menu tool (or with it off) nothing is said; the page still tells.
inline void StaleNote(ULONGLONG now) {
    static bool done = false;
    static ULONGLONG since = 0;  // the character is in the game (0 = not)
    if (done) return;
    if (!IsStale() || (g_search != kFound && g_search != kMissing) || !ofgame::PlayerNow()) {
        since = 0;
        return;
    }
    if (!since) since = now;
    if (now - since < kInGameMs) return;
    const auto* ov = static_cast<const N3OverlayApi*>(N3SvcGet(g_core, N3_OVERLAY_SVC, 1));
    if (!ov || !N3_SVC_HAS(ov, N3OverlayApi, toast) || !ov->toast || !ov->toast(kStaleNote, RGB(0xFF, 0xD2, 0x7A), kNoteMs)) return;
    done = true;
    g_log("OUTFITS: told the player that a game update turned off %s", outfits::g_stale ? "the outfits" : "the body parts of the outfits");
}
inline int BodyApply(char* why, size_t cap) { return outfitbody::ApplyGame(why, cap); }
// Looks for the game's code once there is an outfit or a page was opened. The GameState tool knows when the code is readable.
// Not under the page lock: the page keeps drawing (a pick answers NotReady until g_search says found).
inline void LookUp() {
    if (g_search == kFound || g_search == kMissing) return;
    if (!ofpages::g_opened && !outfits::g_count && !outfitbody::g_planOk && !IsStale()) return;
    if (!g_gs) g_gs = static_cast<const N3GameStateApi*>(N3SvcGet(g_core, N3_GAMESTATE_SVC, 1));
    if (!g_gs) {  // a tool loads before the mods, so once the loader is done it is not coming any more
        static bool said = false;
        if (!said && g_core->ctx_get(N3CTX_LOADER_DONE, 0) == 1) {
            said = true;
            g_log("OUTFITS: the GameState tool is missing (off or not installed): outfits can't be changed");
        }
        return;
    }
    const uint32_t caps = g_gs->caps();
    const ofgate::Found f = ofgate::CapsFound(caps);
    if (f == ofgate::kSearching) {
        InterlockedExchange(&g_search, kLooking);
        return;
    }
    if (f == ofgate::kReady) {
        outfits::g_bodyApply = &BodyApply;
        ofaddr::Resolve(g_log);
    } else {
        g_log("OUTFITS: the game's menu state was not found on this game version (GameState found %X): outfits can't be changed", caps);
    }
    InterlockedExchange(&g_search, f == ofgate::kReady && ofaddr::g.wear.ok ? kFound : kMissing);
}
inline uint64_t Stamp(uint64_t h, const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) d = WIN32_FILE_ATTRIBUTE_DATA{};
    for (uint32_t v : {d.ftLastWriteTime.dwLowDateTime, d.ftLastWriteTime.dwHighDateTime, d.nFileSizeLow}) h = (h ^ v) * 1099511628211ull;
    return h;
}
// The body plan and every outfit's skin.json: Mod Forge writes them while the game runs.
inline uint64_t Stamps() {
    uint64_t h = Stamp(14695981039346656037ull, outfitbody::PlanPath());
    h = Stamp(h, outfits::ShownPath());  // the loader may write it while the mods start
    for (int i = 0; outfitbody::g_planOk && i < outfitbody::g_plan.nSkins; ++i)
        if (outfitbody::SlugOk(outfitbody::g_plan.skin[i].slug)) h = Stamp(h, outfitbody::SkinJsonPath(outfitbody::g_plan.skin[i].slug));
    return h;
}
inline void Files() {  // a change counts once it is there twice in a row (the writer is done)
    const uint64_t h = Stamps();
    if (h != g_stampSeen && h == g_stampPrev) {
        InterlockedExchange(&outfitbody::g_reload, 1);
        g_stampSeen = h;
    }
    g_stampPrev = h;
}
inline void Load() {  // the start, and every time the mod is turned on
    outfits::Refresh();
    outfitbody::Refresh();
    InterlockedExchange(&outfitbody::g_blocked, 0);
    g_stampSeen = g_stampPrev = Stamps();
}
inline void Close() {
    g_gate = 0;
    if (g_held) g_core->svc_release(N3_GAMESTATE_SVC, kMod);
    g_held = false;
}
// A change is queued: open the tick, or say why it can't happen.
inline void Serve() {
    if (!g_gs) return outfits::Drop(kNoTool);
    if (g_search != kFound && g_search != kMissing) return;  // still looking: it waits
    if (g_search == kMissing) return outfits::Drop(kNotHere);
    if (!g_tick) g_tick = g_core->tick_add(kTickOrder, &Tick, nullptr, &g_gate, kMod);
    if (!g_tick || g_core->tick_state() < 0) return outfits::Drop(kNoTick);
    if (!g_held) g_held = g_core->svc_acquire(N3_GAMESTATE_SVC, kMod) > 0;
    g_gate = 1;
}
inline void Pump(ULONGLONG now) {
    outfits::FlushState();
    if (!On()) {
        if (g_wasOn) g_log("turned off: the tabs are gone, nothing is changed any more (what you wear stays as it is)");
        g_wasOn = false;
        if (outfits::g_pending) outfits::Drop("");
        return Close();
    }
    if (!g_wasOn) {
        UiLock ui;
        Load();
    }
    g_wasOn = true;
    LookUp();
    UiLock ui;
    Files();
    outfitbody::Tick(now, g_search == kFound);  // saved / Mod Forge changes and reloaded tables (queues a body step)
    outfitany::Tick(g_search == kFound, g_log);
    StaleNote(now);
    if (outfits::g_pending) Serve();
    if (!outfits::g_pending) Close();
}
inline DWORD WINAPI Worker(void*) {
    for (;;) {
        Pump(GetTickCount64());
        WaitForSingleObject(g_event, kPumpMs);
    }
}

// Core v4 only. Returns the number of pages published.
inline int Start(const Nioh3CoreApi* core, void (*log)(const char*, ...)) {
    g_log = outfits::g_log = outfitbody::g_log = log;
    if (NIOH3_CORE_HAS_V3(core) && core->mod_flag) g_flag = core->mod_flag(kMod);
    if (!NIOH3_CORE_HAS_V4(core)) return 0;
    g_core = core;
    ofaddr::g.base = core->game_base();
    ofpages::g_on = &On;
    ofpages::g_wake = &Wake;
    ofpages::g_notReady = &NotReady;
    ofpages::Init();
    if (!N3ResetStart(&ofpage::g_reset, core, &ofpages::kReset)) log(N3_RESET_NONE);
    outfitany::g_modOn = &On;
    outfitany::Init(reinterpret_cast<void*>(&Tick));
    g_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_event) return 0;
    int n = 0;
    static const char* const kSvc[2] = {"page.Outfits", "page.Outfits.Body"};
    for (int i = 0; i < 2; ++i)
        n += core->svc_publish(kSvc[i], N3PAGES_VERSION, &ofpages::g_provider[i], (uint32_t)sizeof(N3PageProvider), kMod) != 0;
    return n;
}

}  // namespace ofrun
