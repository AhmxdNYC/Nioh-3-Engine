// present_site.h - EngineFix's overlay is the hook site of the Present tool (shared/abi/present_abi.h, mod/tools/present).
// 2.0.28 (audit crossmod #1/#3): the present-mode log and [Latency] VrrPresent moved into Nioh3FramePacing.dll, which adds a
// filter to the tool; this overlay attaches as the site once and hands every outermost Present / Present1 call to the tool
// (filter -> refused on a failed rewrite) plus the game's present thread (note_tid). EngineFix never calls FramePacing.
// No tool (old Core, tool missing) = no filter runs and Present is passed unchanged.
#pragma once
#include "../../shared/abi/present_abi.h"
#include "../../Nioh3EngineFix/src/menu/coremod.h"
#include <dxgi.h>

namespace presite {

inline const N3PresentApi* g_api = nullptr;
inline volatile LONG g_attach = -1;  // -1 no tool yet, 0 another module is the site, 1 attached (osd logs it)

// The tool's table, attached once as "EngineFix". Null until Core v4 and the tool are up (looked up again until found).
inline const N3PresentApi* Api() {
    if (const N3PresentApi* a = g_api) return a;
    const auto* t = static_cast<const N3PresentApi*>(N3SvcGet(CoreApi(), N3_PRESENT_SVC, N3_PRESENT_VERSION));
    if (!t || !t->site_attach || !t->filter || !t->refused || !t->note_tid || !t->wanted) return nullptr;
    const int32_t ok = t->site_attach("EngineFix");
    InterlockedExchange(&g_attach, ok ? 1 : 0);
    if (!ok) return nullptr;
    g_api = t;
    return t;
}
// A filter is added (FramePacing's present-mode log / VrrPresent): the Present hook is needed even with the overlay off.
inline bool Wanted() {
    const N3PresentApi* a = Api();
    return a && a->wanted() != 0;
}
inline bool Filter(IDXGISwapChain* sc, UINT& sync, UINT& flags, const void* caller, int role) {
    const N3PresentApi* a = g_api;
    if (!a || !a->wanted()) return false;
    uint32_t s = sync, f = flags;
    const bool rw = a->filter(sc, &s, &f, caller, role) != 0;
    if (rw) {
        sync = s;
        flags = f;
    }
    return rw;
}
inline void Refused(IDXGISwapChain* sc, int32_t hr) {
    if (const N3PresentApi* a = g_api) a->refused(sc, hr);
}
inline void NoteTid(DWORD tid) {
    static volatile DWORD last = 0;
    const N3PresentApi* a = g_api;
    if (!a || tid == last) return;
    last = tid;
    a->note_tid(tid);
}

}  // namespace presite
