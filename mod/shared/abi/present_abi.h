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
#define N3_PRESENT_VERSION 2

// ---- v2: observers (Nioh3Diagnostics' DXGI call trace and frame clock; any module may add) ----
// Call trace: ONE trace per process (trace_set). The site wraps every outermost Present / Present1 in begin .. end on a call buffer
// it owns (on its stack, zeroed); the tool forwards to the trace only while its gate is on. Methods / stages are the numbers below.
enum { N3PR_M_PRESENT = 1, N3PR_M_PRESENT1, N3PR_M_COLORSPACE, N3PR_M_INSTALL, N3PR_M_FACTORY, N3PR_M_DEVICE, N3PR_M_QUEUE,
       N3PR_M_SWAPCHAIN, N3PR_M_HOOK };
enum { N3PR_S_ENTER = 1, N3PR_S_OVERLAY, N3PR_S_FILTER, N3PR_S_ORIGINAL, N3PR_S_RETURNED, N3PR_S_RETRY, N3PR_S_FINISH, N3PR_S_SETUP,
       N3PR_S_FAULT, N3PR_S_REMOVED, N3PR_S_QUEUE };
typedef struct N3PrCallBuf { uint64_t q[16]; } N3PrCallBuf;  // q[0..13] the trace's, q[15] the tool's (1 = forwarded)
typedef struct N3PrTrace {
    void* ctx;
    volatile long* gate;  // optional: 0 = the trace is skipped (pass your Core mod_flag)
    int32_t (*enabled)(void* ctx);      // 1 = tracing this session (the site hooks Present for it)
    int32_t (*passthrough)(void* ctx);  // 1 = the site skips its own overlay / filters (a DXGI diagnosis mode)
    void (*begin)(void* ctx, N3PrCallBuf* call, void* swapchain, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth,
                  const void* target, const void* caller, const void* present_params);
    void (*mark)(void* ctx, N3PrCallBuf* call, uint32_t stage, uint32_t sync, uint32_t flags);
    void (*result)(void* ctx, N3PrCallBuf* call, int32_t hr, void* swapchain);
    void (*end)(void* ctx, N3PrCallBuf* call);
    void (*note)(void* ctx, uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t has_hr,
                 uint64_t extra);
} N3PrTrace;
// Frame observers: fn(ctx, event, a, b) on the presenting thread, lower order first.
//   N3PR_EV_GAME_PRESENT  a = QPC: the game's own frame (outermost, not the FSR presenter; once per frame)
//   N3PR_EV_FRAME         the drawing swapchain's frame (the overlay's frame clock)
//   N3PR_EV_BACKBUFFER    a = width, b = height of the drawing swapchain (when it changes)
//   N3PR_EV_QUEUE         a = swapchain, b = the queue it presents on (sign bit set = a fallback guess)
enum { N3PR_EV_GAME_PRESENT = 1, N3PR_EV_FRAME = 2, N3PR_EV_BACKBUFFER = 3, N3PR_EV_QUEUE = 4 };
typedef void (*N3PrObserverFn)(void* ctx, int32_t event, int64_t a, int64_t b);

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
    // ---- v2 users ----
    int32_t (*trace_set)(const N3PrTrace* trace, const char* owner);  // 1 = yours (copied); 0 = another owner holds it
    int32_t (*observer_add)(int32_t order, N3PrObserverFn fn, void* ctx, volatile long* gate, const char* owner);  // handle > 0
    int64_t (*last_game_present)(void);  // QPC of the newest N3PR_EV_GAME_PRESENT (0 = none yet)
    // ---- v2 hook site ----
    int32_t (*trace_on)(void);           // 1 = a trace is set, its gate is on and it is enabled (hook Present for it)
    int32_t (*trace_passthrough)(void);
    void (*trace_begin)(N3PrCallBuf* call, void* swapchain, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth,
                        const void* target, const void* caller, const void* present_params);
    void (*trace_mark)(N3PrCallBuf* call, uint32_t stage, uint32_t sync, uint32_t flags);
    void (*trace_result)(N3PrCallBuf* call, int32_t hr, void* swapchain);
    void (*trace_end)(N3PrCallBuf* call);
    void (*trace_note)(uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t has_hr,
                       uint64_t extra);
    int32_t (*observers_on)(void);       // 1 = some observer is added (hook Present for it)
    void (*event)(int32_t event, int64_t a, int64_t b);  // every observer in order
} N3PresentApi;
N3_SVC_ASSERT_HDR(N3PresentApi);
#endif
