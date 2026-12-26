// present_abi.h - the Present tool's service (Nioh3Present.dll, mod/tools/present; spec tools/README-tools.md). C and C++.
// One process-wide place for what modules want from the game's DXGI Present call, so no mod calls another for it:
//  - Users (Nioh3FramePacing.dll: [Latency] VrrPresent and the present-mode log) add a FILTER: it sees the outermost Present /
//    Present1 call (never DXGI_PRESENT_TEST) and may rewrite SyncInterval and flags. If the rewritten call fails, the filter that
//    rewrote it gets refused(hr) and the caller presents the original arguments.
//  - The game's present thread id (the thread that calls the game swapchain's Present) for users that need it (render-thread
//    priority, RTP).
//  - The HOOK SITE is this tool itself: it hooks DXGI's Present and the D3D12 queue and attaches as "Present" when it loads, so any other
//    site_attach is refused. The "hook site" functions below are what it calls inside; other modules have no use for them.
// filter_add(order, fn, refused, ctx, gate, owner): lower order first; gate (optional) read each call, 0 = skipped (pass your Core
// mod_flag). Returns a handle > 0, 0 = refused (table full / bad args). wanted(): 1 while any filter is added (a site that hooks
// Present only on demand installs its hook then).
// v2 (Nioh3Diagnostics' DXGI call trace, hitch log, perf snapshot and profiler frame clock; any module may use them):
//  - CALL TRACE: one per process (trace_set). The site wraps every Present / Present1 call in trace_begin .. trace_end on a
//    zeroed N3PrCallBuf of its own (on its stack); the tool passes it on only while the trace's gate is on.
//  - FRAME OBSERVERS (observer_add): fn(ctx, event, a, b) on the presenting thread, lower order first. wants_hook != 0: the site
//    installs its Present hook for this observer even when it needs none itself (hook_wanted()).
// A v2 user checks N3_SVC_HAS / asks svc_get for version 2; a site that finds a v1 table simply reports nothing.
// v3 (Engine Fix's performance code and the overlay as two independent clients):
//  - SUBMIT CLIENTS (submit_add): called for every ID3D12CommandQueue::ExecuteCommandLists. A client wraps the call: it may do
//    work, call submit() with its own lists around the call's lists, and do work after it. Rules: "submit" below.
//  - FRAME CLIENTS (frame_add): stages of a frame (N3PR_ST_*), one after the other on the presenting thread.
//  - frame count, rates, state (hook, presenters, loop breaker, device removal) to read from any thread.
//  - delivered() says which stages are called: a stage that is not in it never comes.
//  - Submit clients run without any lock of this tool. Frame stages other than INSTALLED and PRESENTED run one at a time, so a thread
//    that presents meanwhile goes on without them (the frame-generation presenter waits up to 20 ms). A client that faults is switched off for the session, gets off(ctx, N3PR_OFF_FAULT)
//    once and the others go on. A slow client is named in the log and counted, never switched off (dropping a client that has
//    staged work for the GPU would do more harm than the wait).
// Types only, no code that runs.
#ifndef N3_PRESENT_ABI_H
#define N3_PRESENT_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_PRESENT_SVC "present"
#define N3_PRESENT_VERSION 4  // v2: call trace + frame observers; v3: submit + frame clients, rates, state; v4: paced
// 1 = somebody paces the frames (v4 paced). The tool writes it, so a DLL that starts before it knows any service can ask Core; absent = nobody
#define N3CTX_PRESENT_PACED "present.paced"

// role of the presenting thread: 1 = the FidelityFX frame-generation presenter, 0 = another thread, -1 = not known yet
typedef int32_t (*N3PrFilterFn)(void* ctx, void* swapchain, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role);
typedef void (*N3PrRefusedFn)(void* ctx, void* swapchain, int32_t hr);

// ---- v2 ----
// methods and stages of the call trace (the numbers are also the ones in Diagnostics' DXGI report file)
enum { N3PR_M_PRESENT = 1, N3PR_M_PRESENT1 = 2, N3PR_M_COLORSPACE = 3, N3PR_M_INSTALL = 4, N3PR_M_FACTORY = 5, N3PR_M_DEVICE = 6,
       N3PR_M_QUEUE = 7, N3PR_M_SWAPCHAIN = 8, N3PR_M_HOOK = 9 };
enum { N3PR_S_ENTER = 1, N3PR_S_OVERLAY = 2, N3PR_S_FILTER = 3, N3PR_S_ORIGINAL = 4, N3PR_S_RETURNED = 5, N3PR_S_RETRY = 6,
       N3PR_S_FINISH = 7, N3PR_S_SETUP = 8, N3PR_S_FAULT = 9, N3PR_S_REMOVED = 10, N3PR_S_QUEUE = 11 };
typedef struct N3PrCallBuf { uint64_t q[16]; } N3PrCallBuf;  // q[0..14] belong to the trace, q[15] to the tool (1 = traced)
typedef struct N3PrTrace {
    void* ctx;
    volatile long* gate;  // optional: 0 = the trace is skipped (pass your Core mod_flag)
    int32_t passthrough;  // 1 = the site skips its own overlay and the filters while this trace is on (a diagnosis mode)
    uint32_t reserved;
    void (*begin)(void* ctx, N3PrCallBuf* call, void* swapchain, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth,
                  const void* target, const void* caller, const void* present_params);
    void (*mark)(void* ctx, N3PrCallBuf* call, uint32_t stage, uint32_t sync, uint32_t flags);
    void (*result)(void* ctx, N3PrCallBuf* call, int32_t hr, void* swapchain);
    void (*end)(void* ctx, N3PrCallBuf* call);
    // a call or event outside Present (the hook install, SetColorSpace1, the drawing queue, a fault)
    void (*note)(void* ctx, uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t has_hr,
                 uint64_t extra);
} N3PrTrace;
// events
//   GAME_PRESENT  a = QPC: a Present of the game's own frame (never the frame-generation presenter's, never a nested one)
//   GAME_FRAME    a = QPC: the same with frames that reach the site twice (frame-generation proxy + bottom chain) fed once
//   FRAME         a frame of the swapchain the overlay draws on (once per frame, under the overlay's lock)
//   BACKBUFFER    a = width, b = height of that swapchain, every frame
enum { N3PR_EV_GAME_PRESENT = 1, N3PR_EV_GAME_FRAME = 2, N3PR_EV_FRAME = 3, N3PR_EV_BACKBUFFER = 4 };
typedef void (*N3PrObserverFn)(void* ctx, int32_t event, int64_t a, int64_t b);

// ---- v3: submit ----
// One ExecuteCommandLists call as it reaches this client (an outer client may have added lists of its own). Lower order = outer:
// it runs first and its "after" part last. Game code submits on several threads: a client can run on two threads at once.
//  - Put the call's lists on the GPU with submit(queue, count, lists) from inside the callback, on the same queue and thread, in
//    the call's order; own lists may go before, between and after them, in one submit() or in several. submit() hands them to the
//    next client and at the end to D3D12. It has the signature of ExecuteCommandLists, so it can be passed on as the "original".
//  - What the client did not submit when it returns (nothing, or only the first lists) the tool submits. So a client that only
//    looks just returns, and a client that faults or refuses costs no submission.
//  - Each of the call's lists goes to D3D12 exactly once: a submit() that repeats one, skips ahead or moves it to another queue is
//    dropped as a whole and counted (N3PrState.bad_submits).
//  - submit() with none of the call's lists (own work, on any queue) goes straight to D3D12. (A call can have no lists at all:
//    then any submit() on its queue stands for it.)
//  - ExecuteCommandLists called through the queue inside a callback comes back as a call of its own, flagged N3PR_SF_NESTED, to
//    the clients that asked for it with N3PR_CF_NESTED.
//  - Do not keep a lock over submit() unless this client has the highest order (else other modules run under that lock).
enum { N3PR_SF_GAME = 1,    // the game made this call (not a frame-generation library, an overlay or a mod)
       N3PR_SF_NESTED = 2 };
typedef struct N3PrSubmit {
    void* queue;         // ID3D12CommandQueue*
    void* const* lists;  // ID3D12CommandList* const*
    uint32_t count;
    uint32_t flags;      // N3PR_SF_*
    const void* caller;  // return address of the ExecuteCommandLists call
} N3PrSubmit;
typedef void (*N3PrSubmitFn)(void* ctx, const N3PrSubmit* call);
typedef void (*N3PrEclFn)(void* queue, uint32_t count, void* const* lists);  // ExecuteCommandLists
enum { N3PR_OFF_FAULT = 1 };
typedef void (*N3PrOffFn)(void* ctx, int32_t why);  // the tool stopped calling this client: put back what waits for a next call
// client flags
enum { N3PR_CF_HOOK = 1,       // the site installs its hooks for this client (while its gate is on)
       N3PR_CF_NESTED = 2,     // submit: also calls made inside a submit callback
       N3PR_CF_GAME_ONLY = 4 };// submit: only calls with N3PR_SF_GAME
typedef struct N3PrSubmitClient {
    uint32_t size;  // sizeof(N3PrSubmitClient)
    int32_t order;  // Engine Fix: 1000 (innermost; it submits under its own lock)
    N3PrSubmitFn fn;
    N3PrOffFn off;  // optional
    void* ctx;
    volatile long* gate;  // optional: 0 = skipped (read once per call)
    uint32_t flags;       // N3PR_CF_*
    uint32_t reserved;
} N3PrSubmitClient;

// ---- v3: frames ----
// Stages. INSTALLED: once per client, on the site's install thread (or at once in frame_add when the hooks are in already). A client that
// is busy or gated off just then gets it on a presenting thread, next to its next stage.
// The others come on a presenting thread. Per frame of the game: FRAME, (RATES), TICK, BEFORE_DRAW, DRAW, the Present itself,
// PRESENTED. While frame generation runs, FRAME .. BEFORE_DRAW come once per real frame and DRAW once per displayed frame, on the
// frame-generation presenter's thread and context (N3PR_FF_FG_CONTEXT).
// A client is never in two stages at once. When it is still busy on another thread the stage is left out for it, except that
// the presenter's DRAW waits up to 20 ms and CONTEXT_LOST up to 1500 ms. A context's change is never lost: a client that missed it, or was
// added later, gets CONTEXT before its next stage with that context, and before it CONTEXT_LOST of the old one (then device, queue and
// swapchain are NULL: they are gone).
enum { N3PR_ST_INSTALLED = 1,      // the hooks are in (result 1) or could not be installed (result 0)
       N3PR_ST_CONTEXT = 2,        // a new drawing context: device, queue, swapchain
       N3PR_ST_CONTEXT_LOST = 4,   // that context goes away after this call: finish and release what was made with it
       N3PR_ST_FRAME = 8,          // a frame of the game, first
       N3PR_ST_RATES = 16,         // a new rates window (about every 0.5 s)
       N3PR_ST_TICK = 32,          // menu input and switches
       N3PR_ST_BEFORE_DRAW = 64,   // after TICK, before anything is drawn over the frame
       N3PR_ST_DRAW = 128,         // draw into back_buffer (PRESENT state in and out). Return 1 = something was submitted
       N3PR_ST_PRESENTED = 256,    // the Present call came back with result (HRESULT); same `call` as its other stages,
                                    // swapchain = the one Present was called on
       N3PR_ST_SUBMIT = 0x10000 }; // delivered() only: submit clients are called
enum { N3PR_FF_PROXY = 1,          // inside the Present of a frame-generation proxy swapchain (the game's thread, a real frame)
       N3PR_FF_FSR = 2,            // this thread is FidelityFX's frame-generation presenter
       N3PR_FF_FOREIGN = 4,        // this thread presents but runs no game code (DLSS-G pacer and the like)
       N3PR_FF_FG_CONTEXT = 8,     // the presenter's own context, not the game's
       N3PR_FF_QUEUE_CAPTURED = 16,// queue was taken from the game's submissions: the swapchain did not name it
       N3PR_FF_TICKS = 32,         // ticks is valid
       N3PR_FF_DRAWN = 64 };       // PRESENTED: a DRAW of this call returned 1
typedef struct N3PrRates {
    double rendered, displayed;  // frames/s: the game's own, and those that reach the screen
    double ratio;                // displayed / rendered
    double ticks;                // game updates/s (0 = not known)
    double game_thread, presenter, proxy;  // Present calls/s: game thread, FidelityFX presenter, frame-generation proxy
    int32_t active;              // 1 = generated frames reach the screen
    int32_t chains;              // swapchains that presented
    int32_t presenter_recent;    // the FidelityFX presenter presented in the last second
    uint32_t window;             // number of this window (0 = none yet)
} N3PrRates;
// Pointers are borrowed: valid during the callback, device / queue / swapchain also until CONTEXT_LOST of the same context.
typedef struct N3PrFrame {
    uint32_t size;
    uint32_t stage;       // N3PR_ST_*
    uint32_t flags;       // N3PR_FF_*
    int32_t result;       // INSTALLED, PRESENTED
    uint64_t call;        // number of the Present call
    uint64_t context;     // id of the drawing context, never reused: rebuild what you made when it changes
    uint64_t generation;  // counts every context torn down (both kinds): equal in DRAW and PRESENTED = nothing was replaced
    int64_t qpc;
    void* swapchain;      // IDXGISwapChain3*
    void* device;         // ID3D12Device*
    void* queue;          // DIRECT ID3D12CommandQueue*, ordered with this Present
    void* proxy_queue;    // inside a proxy's Present: the queue the proxy waits on, or NULL. Submit there when it is set.
    void* back_buffer;    // DRAW: ID3D12Resource*, else NULL
    uint32_t buffer_index, width, height, format;  // DRAW: of back_buffer
    int32_t color_space;  // DXGI_COLOR_SPACE_TYPE
    uint32_t ticks;       // the engine's frame counter
    const N3PrRates* rates;  // newest window, never NULL
} N3PrFrame;
typedef int32_t (*N3PrFrameFn)(void* ctx, const N3PrFrame* frame);  // DRAW: 1 = drawn. Else return 0
typedef struct N3PrFrameClient {
    uint32_t size;    // sizeof(N3PrFrameClient)
    int32_t order;    // v2 observers of N3PR_EV_FRAME run in the same order as FRAME clients
    N3PrFrameFn fn;
    N3PrOffFn off;    // optional
    void* ctx;
    volatile long* gate;
    uint32_t stages;  // N3PR_ST_* wanted
    uint32_t flags;   // N3PR_CF_HOOK
} N3PrFrameClient;
typedef struct N3PrState {
    int32_t hook;            // 0 not installed yet, 1 installed, -1 failed
    uint32_t delivered;      // N3PR_ST_* bits the site calls
    int32_t removed_hr;      // 0, or why the D3D12 device was removed
    uint32_t presenters;     // N3PR_FF_FSR | N3PR_FF_FOREIGN seen this session
    int64_t removed_qpc;     // when it was first seen
    int64_t frames;          // as frames()
    int64_t last_present;    // QPC, any swapchain
    uint32_t loops_direct;   // Present / SetColorSpace1 loops cut with a direct DXGI call
    uint32_t loops_dropped;  // calls dropped below that one
    uint32_t bad_submits;    // submit() calls dropped, see above
    uint32_t faults;         // clients switched off
    uint32_t slow_calls;     // submit callbacks over 4 ms, frame stages over 8 ms (without what they submit)
    uint32_t busy_skips;     // stages left out for a client that was busy on another thread
} N3PrState;
// ---- v3: the hook site ----
enum { N3PR_SRC_BOTTOM = 0,        // outermost Present of the DXGI swapchain, not inside a proxy's Present on this thread
       N3PR_SRC_BOTTOM_NESTED = 1, // ... inside one
       N3PR_SRC_PROXY = 2,         // Present of a frame-generation proxy swapchain
       N3PR_SRC_PROXY_AGAIN = 3 }; // ... re-entered, or inside a bottom Present
enum { N3PR_LOOP_PRESENT = 0, N3PR_LOOP_COLORSPACE = 1 };
enum { N3PR_LOOP_GO = 0,       // call the hooked original
       N3PR_LOOP_DIRECT = 1,   // another overlay loops through this hook: call DXGI's own function
       N3PR_LOOP_DROP = 2 };   // that one loops too: return S_OK without a call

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
    int32_t (*trace_set)(const N3PrTrace* trace, const char* owner);  // 1 = yours (copied), 0 = another trace is set / bad args
    int32_t (*observer_add)(int32_t order, N3PrObserverFn fn, void* ctx, volatile long* gate, int32_t wants_hook, const char* owner);
    int64_t (*last_present)(void);        // QPC of the newest Present the site saw on any swapchain (0 = none yet)
    // ---- v2 hook site ----
    int32_t (*hook_wanted)(void);         // 1 = a filter, a trace or an observer with wants_hook is there: hook Present
    int32_t (*trace_on)(void);            // 1 = a trace is set and its gate is on
    int32_t (*trace_passthrough)(void);   // 1 = ... and it asks for passthrough
    void (*trace_begin)(N3PrCallBuf* call, void* swapchain, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth,
                        const void* target, const void* caller, const void* present_params);
    void (*trace_mark)(N3PrCallBuf* call, uint32_t stage, uint32_t sync, uint32_t flags);
    void (*trace_result)(N3PrCallBuf* call, int32_t hr, void* swapchain);
    void (*trace_end)(N3PrCallBuf* call);
    void (*trace_note)(uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t has_hr,
                       uint64_t extra);
    void (*note_present)(int64_t qpc);                   // every Present the site sees (last_present)
    void (*event)(int32_t event, int64_t a, int64_t b);  // N3PR_EV_*: every observer in order
    // ---- v3 users (any thread) ----
    int32_t (*submit_add)(const N3PrSubmitClient* client, const char* owner);  // handle > 0 (copied), 0 = refused
    void (*submit)(void* queue, uint32_t count, void* const* lists);           // see "submit"; outside a callback: a plain call
    int32_t (*frame_add)(const N3PrFrameClient* client, const char* owner);    // handle > 0 (copied), 0 = refused
    uint32_t (*delivered)(void);          // N3PR_ST_* bits the attached site calls (0 = no site, or an older one)
    // Present calls of every thread but the FidelityFX presenter: the game's frames. (DLSS-G's pacer counts here too, as before v3.)
    int64_t (*frames)(void);
    int32_t (*rates)(N3PrRates* out, uint32_t size);  // newest window; 0 = none yet
    void (*state)(N3PrState* out, uint32_t size);
    void* (*device)(void);                // borrowed ID3D12Device* for a crash report (guard every use), or NULL
    int32_t (*removed)(void);             // asks that device: 0 = not removed / no device, else the HRESULT. Crash-safe, no locks
    // ---- v3 hook site ----
    void (*site_delivers)(uint32_t stages);  // after site_attach: the N3PR_ST_* bits this site calls
    // the whole ExecuteCommandLists hook: runs the clients and the original. flags: N3PR_SF_GAME
    void (*queue_submit)(void* queue, uint32_t count, void* const* lists, const void* caller, uint32_t flags, N3PrEclFn original);
    // runs one stage on f (stage, rates and size are filled in). FRAME also runs the v2 N3PR_EV_FRAME observers and, when a rates
    // window ends, RATES; DRAW also sends N3PR_EV_BACKBUFFER first. Returns 1 when a DRAW client drew.
    int32_t (*stage)(N3PrFrame* f, uint32_t stage);
    void (*installed)(int32_t ok);        // INSTALLED for every client, now or when it registers
    // counts a Present (never a TEST one), finds out what kind of thread this is (N3PR_FF_FSR / FOREIGN), keeps last_present and
    // present_tid, sends GAME_PRESENT / GAME_FRAME. Instead of note_present, note_tid and those two events.
    uint32_t (*note_call)(void* swapchain, int64_t qpc, uint32_t source);
    int32_t (*loop_enter)(int32_t kind);  // N3PR_LOOP_*: first thing in the hook, on every call
    void (*loop_leave)(int32_t kind);     // last thing, also after DIRECT / DROP
    void (*note_device)(void* device);    // the presenting queue's device
    void (*forget_device)(void* device);  // before it is released
    void (*note_result)(int32_t hr);      // of every Present: keeps the first device-removed code
    // ---- v4 users (any thread; check N3_SVC_HAS(api, N3PresentApi, paced)) ----
    // "I pace the frames": the variable frame timing needs that and stays off without it. Say it in your start: it is asked once.
    void (*paced)(const char* owner);
} N3PresentApi;
N3_SVC_ASSERT_HDR(N3PresentApi);
#endif
