// probe_abi.h - the Probe tool's service (Nioh3Probe.dll, mod/tools/probe; spec tools/README-tools.md). C and C++. Types only.
// The meeting point of the mod that owns the hooks a profiler rides on (the feed side: EngineFix's command-list, queue and wait
// hooks) and the mod that measures (the sink side: Nioh3Diagnostics.dll). Neither looks up or needs the other:
//   feed  what the hook side already counts anyway: wait counters, back-end waits, particle counters, session info, settings
//         text for reports, one line into its log. Readers ask for it whenever they need it and show "-" without it.
//   sink  the profiler callbacks: GPU profiler, wait notes, report snapshot, sampler windows, live control. The hook side
//         calls them from its own call sites; with no sink a call site is one pointer test.
//   part  what any other mod has to say in a report or a freeze line: its own settings, load counters. As many as there are mods.
// One feed and one sink per process, the first owner keeps the slot. All tables must stay valid for the session. Set the sink in
// Nioh3Mod_Init (what the hook side installs depends on wants_hooks / pso_map); set the feed as early as you can. NULL = that side
// is not there: normal, never an error. In all tables every pointer may be NULL (check it).
#ifndef N3_PROBE_ABI_H
#define N3_PROBE_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_PROBE_SVC "probe"
#define N3_PROBE_VERSION 2  // v2: part_add, part
#define N3_PROBE_FEED_VERSION 2  // v2: kick_limit, frame_stamps; backend_waits, backend_last_frame and last_frame_draws are no longer filled
#define N3_PROBE_PART_VERSION 1
#define N3_PROBE_SINK_VERSION 3  // v2: current_load, load_text, asset_text; v3: frame_stamps

// wait sites of N3ProbeSink.wait_note
enum { N3PB_W3 = 1, N3PB_L1 = 2, N3PB_F1 = 3, N3PB_W6 = 4, N3PB_GF = 5, N3PB_DS = 6 };

typedef struct N3PbCounters {  // calls, and QPC ticks where a site counts them
    volatile long *w3, *l1, *f1, *w6, *gf, *ds;
    volatile long long *w6_ticks, *gf_ticks, *ds_ticks;
} N3PbCounters;
typedef struct N3PbPsoJournal {
    int32_t mode;  // 0 = off
    uint32_t reserved;
    uint64_t seen, hand_miss;
} N3PbPsoJournal;
typedef struct N3PbVfx {
    uint32_t live, disp, nodisp, gpu_grp, gpu_part, reserved;
    uint64_t emit_calls, emit_part;
} N3PbVfx;
typedef struct N3PbSession {  // strings stay valid for the session
    const char* version;
    const char* skipped_names;
    int32_t applied, skipped, vrr;
    uint32_t reserved;
} N3PbSession;

typedef struct N3PbStamps {  // frame steps as the hook side stamps them; the pointers stay valid for the session
    const volatile int64_t* ring;    // `slots` pairs {QPC, id}; id 1 K, 2 C (pad state taken), 3 W (render begin), 4 F, 5 P (present), 6 L (limiter exit)
    const volatile uint64_t* next;   // number of the next pair, never wraps: pair n is at n % slots
    const volatile uint32_t* on;     // 0 = not stamping now (the player's switch)
    uint32_t slots;
    uint32_t reserved;
} N3PbStamps;

typedef struct N3ProbeFeed {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)
    N3PbCounters counters;
    // the engine's own back-end waits in ms; 1 = filled. NULL since v2: the measuring side reads them from the engine itself
    int32_t (*backend_waits)(double out[4]);       // totals: list ring, list fence, cache upload, drain spin
    int32_t (*backend_last_frame)(double out[6]);  // the last finished frame
    int32_t (*last_frame_draws)(uint32_t* draws);
    int32_t (*pso_journal)(N3PbPsoJournal* out);
    int32_t (*vfx)(N3PbVfx* out, int32_t reset_peaks);  // the hook-side counts; live / disp / nodisp may be 0 (the reader's own)
    uint64_t (*vfx_emit_calls)(void);
    int32_t (*game_pause)(void);          // 0 running, 1 game menu, 2 time stopped, 3 loading
    int32_t (*report_window_held)(void);  // 1 = keep the last seconds before the menu / Report box as they are
    int32_t (*session)(N3PbSession* out);  // 0 = not known yet
    // the feed side's settings section as "Key=Value\0...\0\0" (characters written, 0 = none)
    uint32_t (*settings)(const wchar_t* section, wchar_t* out, uint32_t cap);
    // live control ([Debug] LiveCtl): a menu row, a tuning value, a shader hot set
    int32_t (*live_menu)(const char* key, int32_t set, int32_t value, char* reply, uint32_t cap, uint32_t timeout_ms);  // 0 = ok
    int32_t (*live_tuning)(const char* key, const char* value, char* reply, uint32_t cap);                              // 1 = known key
    int32_t (*live_hot_set)(const char* name, int32_t on, char* reply, uint32_t cap);                                   // 1 = ok
    int32_t (*live_hot_get)(const char* name);
    void (*log)(const char* line);  // one line into the feed side's log (what player reports carry)
    // inside a CreateConstantBufferView / CreateShaderResourceView call the feed side redirected to a copy: 1 = yes, *va = the GPU
    // address the game asked for (calling thread only)
    int32_t (*view_source)(uint64_t* va);
    // ---- v2 (check N3_SVC_HAS) ----
    // [Tuning] KL_Div: the engine's own draws per command-stream segment (-1 = not read) and the divisor in force (0 = none); 1 = filled
    int32_t (*kick_limit)(int32_t* stock, int32_t* divisor);
    // the frame stamps (EngineFix's TS probes); 0 = not installed. Known once session() is. See N3ProbeSink.frame_stamps
    int32_t (*frame_stamps)(N3PbStamps* out);
    // ---- append new fields below, bump N3_PROBE_FEED_VERSION ----
} N3ProbeFeed;
N3_SVC_ASSERT_HDR(N3ProbeFeed);

typedef struct N3PbHooks {  // the command-list hooks, once installed (all pointers valid for the session)
    volatile uint8_t* mask;  // the profiler's own slot mask (1 = on_list_call for this slot)
    int32_t slots;
    int32_t reserved;
    void* const* orig0;      // original methods, DIRECT list class
    void* const* orig1;      // COMPUTE list class, or NULL when both share a vtable
    void* volatile* hold;
    int32_t (*batching)(void);  // 1 = the hook side holds barriers back now (a check that inserts its own stops then)
} N3PbHooks;

typedef struct N3ProbeSink {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)
    int32_t wants_hooks;  // 1 = the command-list hooks are needed (fixed before sink_set)
    int32_t pso_map;      // 1 = it reads the Pso tool's PSO -> shader map (a PSO library would hide creates)
    int32_t live_control; // 1 = live control is on
    int32_t forced_upload; // != 0: an A/B run forces where upload memory sits ([Profiler] VSForceSysUpload with MemStats = 2)
    // ---- GPU profiler: tested in the hooks before the calls below ----
    volatile long* list_heads;      // != 0: on_list_head + on_ecl
    volatile long* barriers;        // != 0: on_barrier
    volatile long* capture_lists;   // != 0: capture_list_call + on_barrier
    volatile long* capture_queues;  // != 0: on_ecl
    void (*hooks_ready)(const N3PbHooks* h);
    void (*on_list_call)(void* list, int32_t set, int32_t slot, uintptr_t a1, uintptr_t a2, uintptr_t a3);  // before the original
    void (*on_list_head)(void* list, int32_t set);
    void (*on_ecl)(void* queue, uint32_t n, void* const* lists, void* ret_addr, int32_t game_caller);  // before the original
    void (*on_ecl_done)(void);
    void (*on_barrier)(void* list, int32_t set, uint32_t n, const void* barriers, int32_t post, void* ret_addr);
    void (*capture_list_call)(void* list, int32_t set, int32_t slot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs);
    const char* (*gpu_status)(char* buf, size_t n);  // one line, "" = off
    int32_t (*slot_forwards)(const void* slot_value, const void* want);  // 1 = the profiler's thunk that calls `want`
    // ---- freezes and reports ----
    volatile long* waits_on;  // != 0: wait_note
    void (*wait_note)(int32_t site, int64_t t0, int64_t t1);  // QPC
    int32_t (*last_frame)(float* ms, int32_t* age_ms);        // 0 = no frame seen yet
    size_t (*perf_json)(char* out, size_t cap, int32_t crash_path);
    size_t (*perf_text)(char* out, size_t cap, int32_t crash_path);
    // ---- measuring windows of a benchmark run (Tour) ----
    void (*window_mode)(int32_t on);
    void (*window_begin)(void);
    void (*window_end)(const char* tag);  // the sampler's report of the window
    void (*window_log)(const char* tag);  // a worker thread: the GPU profiler's table since the last call; NULL = discard it
    int32_t (*vram)(double* local_used, double* local_budget, double* nonlocal_used, double* nonlocal_budget);  // MB
    // a "Tuning.<key>" value of live control the profilers own: 1 = theirs
    int32_t (*tuning)(const char* key, const char* value, char* reply, size_t n);
    // ---- v2 (check N3_SVC_HAS): level loads and the asset log ----
    int32_t (*current_load)(uint32_t* number, uint32_t* age_ms);  // number 0 = no load running; returns 0 = not known
    size_t (*load_text)(char* out, size_t cap, int32_t crash_path);   // report section "loading times"
    size_t (*asset_text)(char* out, size_t cap, int32_t crash_path);  // report section "asset loading"
    // ---- v3 (check N3_SVC_HAS) ----
    int32_t frame_stamps;  // 1 = install the frame stamps though the player has them off (fixed before sink_set)
    uint32_t reserved3;
    // ---- append new fields below, bump N3_PROBE_SINK_VERSION ----
} N3ProbeSink;
N3_SVC_ASSERT_HDR(N3ProbeSink);

typedef struct N3ProbePart {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ProbePart, N3_PROBE_PART_VERSION)
    // one section of its own ini as saved now, "Key=Value\0...\0\0"; characters written, 0 = none. Reads the file: not on the crash path
    uint32_t (*settings)(const wchar_t* section, wchar_t* out, uint32_t cap);
    // the game's two loader queues, active and pending jobs now; 0 = not counted. Lock-free
    int32_t (*loader_queues)(int32_t act[2], int32_t pend[2]);
    int32_t (*inflates_now)(void);  // zlib chunks being unpacked now, all threads; -1 = not measured. Lock-free
    // ---- append new fields below, bump N3_PROBE_PART_VERSION ----
} N3ProbePart;
N3_SVC_ASSERT_HDR(N3ProbePart);
#define N3_PROBE_PARTS 16  // more are refused

typedef struct N3ProbeApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION)
    uint32_t caps;    // 0 (reserved)
    uint32_t reserved;
    int32_t (*feed_set)(const N3ProbeFeed* feed, const char* owner);  // 1 = yours (or the same table again), 0 = refused
    int32_t (*sink_set)(const N3ProbeSink* sink, const char* owner);
    const N3ProbeFeed* (*feed)(void);  // lock-free, any thread; NULL = nobody feeds
    const N3ProbeSink* (*sink)(void);
    // v2 (check N3_SVC_HAS)
    int32_t (*part_add)(const N3ProbePart* part, const char* owner);  // in Nioh3Mod_Init; 1 = added (or there already), 0 = refused
    const N3ProbePart* (*part)(int32_t index);  // in the order they came (the mods' load order); NULL = no more. Lock-free, any thread
    // ---- append new fields below, bump N3_PROBE_VERSION ----
} N3ProbeApi;
N3_SVC_ASSERT_HDR(N3ProbeApi);
#endif
