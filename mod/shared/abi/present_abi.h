// present_abi.h - the Present tool's service (Nioh3Present.dll, mod/tools/present; spec tools/README-tools.md). C and C++.
// One process-wide place for what modules want from the game's DXGI Present call, so no mod calls another for it:
//  - Users (Nioh3FramePacing.dll: [Latency] VrrPresent and the present-mode log) add a FILTER: it sees the outermost Present /
//    Present1 call (never DXGI_PRESENT_TEST) and may rewrite SyncInterval and flags. If the rewritten call fails, the filter that
//    rewrote it gets refused(hr) and the caller presents the original arguments.
//  - The game's present thread id (the thread that calls the game swapchain's Present) for users that need it (render-thread
//    priority, RTP).
//  - The HOOK SITE: the module that hooks DXGI Present calls site_attach once, then filter() / refused() on every outermost call and
//    note_tid() when the presenting thread changes. In 2.0.28 that is EngineFix's overlay (it stays the overlay renderer); with no
//    site attached the filters simply never run (users log one line). Moving the DXGI hook itself into this tool is a follow-up.
// filter_add(order, fn, refused, ctx, gate, owner): lower order first; gate (optional) read each call, 0 = skipped (pass your Core
// mod_flag). Returns a handle > 0, 0 = refused (table full / bad args). wanted(): 1 while any filter is added (a site that hooks
// Present only on demand installs its hook then). Types only, no code that runs.
#ifndef N3_PRESENT_ABI_H
#define N3_PRESENT_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_PRESENT_SVC "present"
#define N3_PRESENT_VERSION 1

// role of the presenting thread: 1 = the FidelityFX frame-generation presenter, 0 = another thread, -1 = not known yet
typedef int32_t (*N3PrFilterFn)(void* ctx, void* swapchain, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role);
typedef void (*N3PrRefusedFn)(void* ctx, void* swapchain, int32_t hr);

typedef struct N3PresentApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3PresentApi, N3_PRESENT_VERSION)
    uint32_t caps;    // 0 (reserved)
    uint32_t reserved;
    // ---- users ----
    int32_t (*filter_add)(int32_t order, N3PrFilterFn fn, N3PrRefusedFn refused, void* ctx, volatile long* gate, const char* owner);
    int32_t (*wanted)(void);         // 1 = some filter is added
    uint32_t (*present_tid)(void);   // the game's present thread (0 = not seen yet)
    const char* (*site)(void);       // owner of the attached hook site, or NULL (nobody dispatches: filters never run)
    // ---- the hook site ----
    int32_t (*site_attach)(const char* owner);  // 1 = attached (or the same owner again), 0 = another site already attached
    // every filter in order on the outermost call; returns 1 when one of them rewrote sync / flags
    int32_t (*filter)(void* swapchain, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role);
    void (*refused)(void* swapchain, int32_t hr);  // the rewritten call failed: tells the filter that rewrote it (same thread)
    void (*note_tid)(uint32_t tid);                // the thread that presents the game's frames
} N3PresentApi;
N3_SVC_ASSERT_HDR(N3PresentApi);
#endif
