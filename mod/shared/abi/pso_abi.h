// pso_abi.h - the Pso tool's service (Nioh3Pso.dll, mod/tools/pso; spec tools/README-tools.md). C and C++. Types only.
// One owner for the D3D12 pipeline-state hooks (audit crossmod #1 / #3, user rules 12 / 13): the D3D12CreateDevice import of
// Nioh3.exe, the device's PSO-creation methods (CreateGraphicsPipelineState, CreateComputePipelineState, CreatePipelineState,
// CreatePipelineLibrary -> the library's LoadGraphicsPipeline / LoadComputePipeline / LoadPipeline) and the command lists' PSO
// binds (SetPipelineState, Reset, ClearState). Nothing in the game's code is patched: the hooked slots are the D3D12 runtime's COM
// vtables and the exe's import slot (found by name / bound address on any game version, no build gates), each claimed in Core's
// hook ledger as "Pso". Users: Nioh3FpsShaders (ShaderSwap / ShaderHot), Nioh3ColorFilters (the look twins), EngineFix (particle
// twins, VRS per-PSO metadata, the PSO journal's device, the GPU profilers' PSO -> shader map). None of them hosts another.
//
// Nothing is hooked until a user registers something (observe / rewrite / track / on_device): a player who uses none of the
// features keeps the stock boot path. Register in Nioh3Mod_Init (or as early as you can): PSOs the engine creates before the
// device hooks exist are not seen. A user also holds svc_acquire("pso") while it needs the tool.
//
// Creation. For every PSO the engine creates or loads (top level only; nested calls pass through), the tool:
//   1. asks the rewriter (one per process) for a desc to create from instead (plan); a planned create the runtime refuses is
//      created again from the game's own desc (done() gets the refusing hr first);
//   2. files the PSO under its shader set when tracking is on (set_id / describe_set, lock-free reads);
//   3. calls every observer (lower order first) with the call, the PSO created and the device it lives on.
// Observers may create twins with create_raw (the runtime's original method: no hook of anyone's sees a twin).
// Binds. bind_add files base PSO -> twin; while a user's route is on (bind_route), the command-list hook binds the twin instead
// of base whenever (*gate != 0) == pol. The tool holds no references: the user keeps base and every twin it ever filed alive for
// the session (a command list may still reference them).
#ifndef N3_PSO_ABI_H
#define N3_PSO_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_PSO_SVC "pso"
#define N3_PSO_VERSION 1

// Core ctx key, 1 = the player allows hooks on command lists another program wraps (ReShade's dxgi.dll and the like). Set by the
// mod that owns the setting (Engine Fix, [GpuOpt] AllowProxyLists); read by the tool. Absent = 0: a wrapped list is left alone.
#define N3CTX_PSO_ALLOW_PROXY_LISTS "pso.allow_proxy_lists"

// Core ctx key, set by the tool: 1 = somebody rewrites PSOs this session (rewrite() took a rewriter). Whoever loads PSOs from a pipeline library reads
// it: a library load would bypass the rewriter. Absent = nobody.
#define N3CTX_PSO_REWRITTEN "pso.rewritten"

// Core ctx key, set by the tool: what became of the command-list hook the twins need. A user that shows a setting built on twins
// reads it, so the player is not told "on" while nothing is drawn. Absent = N3PSO_BINDS_NONE. It can still change to ON (see above).
#define N3CTX_PSO_LIST_BINDS "pso.list_binds"
#define N3PSO_BINDS_NONE 0     // nobody asked yet, or the install is running
#define N3PSO_BINDS_ON 1       // twins are bound
#define N3PSO_BINDS_WRAPPED 2  // another program wraps the command lists: left alone, twins are never bound
#define N3PSO_BINDS_FAILED 3   // the hook could not be installed (the log says why)

// desc kinds
#define N3PSO_GFX 1u     // D3D12_GRAPHICS_PIPELINE_STATE_DESC
#define N3PSO_CS 2u      // D3D12_COMPUTE_PIPELINE_STATE_DESC
#define N3PSO_STREAM 3u  // D3D12_PIPELINE_STATE_STREAM_DESC
// where the PSO came from
#define N3PSO_FROM_DEVICE 0u
#define N3PSO_FROM_LIBRARY 1u
// state()
#define N3PSO_STATE_OFF 0      // nothing registered: nothing hooked
#define N3PSO_STATE_WAITING 1  // the import hook is armed, no device yet
#define N3PSO_STATE_ACTIVE 2   // a device is hooked
#define N3PSO_STATE_FAILED 3   // no device could be hooked (see log); the game is untouched

typedef struct N3PsoCall {
    uint32_t kind;      // N3PSO_GFX / N3PSO_CS / N3PSO_STREAM
    uint32_t from;      // N3PSO_FROM_DEVICE / N3PSO_FROM_LIBRARY
    void* device;       // ID3D12Device* the PSO is created on (borrowed for the call; library loads: the library's device)
    const void* desc;   // the game's desc (read it under __try only)
    void* pso;          // after the create: the new PSO as the engine got it (the riid it asked for); NULL in plan()
    int32_t rewritten;  // after the create: 1 = created from the rewriter's desc
    uint32_t reserved;
} N3PsoCall;

typedef struct N3PsoRewriter {
    void* ctx;
    // Before the create. 1 = create from *out (same kind; valid until done() returns), 0 = from the game's desc.
    int (*plan)(void* ctx, const N3PsoCall* call, const void** out);
    // After a planned create: hr of that create (failed = the tool creates again from the game's desc). Same thread as plan().
    void (*done)(void* ctx, const N3PsoCall* call, int32_t hr);
} N3PsoRewriter;

typedef void (*N3PsoObserverFn)(void* ctx, const N3PsoCall* call);
typedef void (*N3PsoDeviceFn)(void* ctx, void* device);

typedef struct N3PsoApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3PsoApi, N3_PSO_VERSION)
    uint32_t caps;    // 0 (reserved)
    uint32_t reserved;
    // after every successful top-level create / load: fn(ctx, call). Returns a handle > 0, 0 = refused (table full / bad args).
    int (*observe)(int order, N3PsoObserverFn fn, void* ctx, const char* owner);
    // the one rewriter (copied). 1 = yours, 0 = another owner holds it.
    int (*rewrite)(const N3PsoRewriter* rw, const char* owner);
    // the PSO -> shader set map (GPU profilers, frame capture, SkipFx). Asking turns it on for the rest of the session.
    void (*track)(const char* owner);
    int (*tracking)(void);                                         // 1 = on
    uint32_t (*set_id)(const void* pso);                          // lock-free; 0 = unknown PSO
    int (*describe_set)(uint32_t id, char* buf, size_t n);        // "vs=<32 hex> ps=<32 hex>"; returns the length
    // every device the engine creates: fn(ctx, device). A device that already exists is reported at once. After a late install the
    // engine's device is the one of its next PSO create; the tool's own temporary devices are never reported. Handle > 0, 0 = refused.
    int (*on_device)(N3PsoDeviceFn fn, void* ctx, const char* owner);
    // a PSO from desc on the runtime's original method of device (no hook sees it): HRESULT; *out = ID3D12PipelineState*
    int32_t (*create_raw)(uint32_t kind, void* device, const void* desc, void** out);
    // bind map: base -> alt while (*gate != 0) == pol (gate: the user's own memory, read lock-free per bind). counter (optional)
    // counts the alt binds. Returns a handle > 0 (the same handle when base is filed already), 0 = full / bad args.
    int (*bind_add)(void* base, void* alt, volatile long* gate, int32_t pol, volatile int64_t* counter);
    // a new twin for a filed base (alt NULL = bind base again). 1 = ok.
    int (*bind_alt)(int handle, void* alt);
    // this user's binds may be on (1) / are all off (0). The command-list hook goes in on the first on (a worker thread);
    // while every route is off the hook passes straight through. A list table outside the D3D12 runtime is not hooked (twins are
    // never bound) unless N3CTX_PSO_ALLOW_PROXY_LISTS is 1.
    void (*bind_route)(const char* owner, int on);
    // late path: when no device is hooked yet (the import hook missed it), hook the runtime's device methods now (found on a
    // temporary device). 1 = hooked. With device observers only, 0 while the import hook is in place: it will see the device.
    int (*install_now)(void);
    int (*state)(void);                                    // N3PSO_STATE_*
    const char* (*status)(char* buf, size_t n);            // one line for a stats log
    // command-list chain: if fn is one of the tool's command-list hooks, the function it calls on; else NULL (another hook
    // that watches its own vtable slots asks this before it calls the slot "replaced").
    void* (*forwards_to)(void* fn);
} N3PsoApi;
N3_SVC_ASSERT_HDR(N3PsoApi);

// ---- service "psoswitch", of the same tool: shader sets that can be switched while the game runs (a test aid). Any thread.
// Whoever has twins for a set adds it by name; whoever has a switch for testing sets it. Neither knows the other.
#define N3_PSOSWITCH_SVC "psoswitch"
#define N3_PSOSWITCH_VERSION 1
#define N3PSOSWITCH_NAME_MAX 31  // longer names are cut. Letters count as lower case; a blank or a character outside ASCII counts as '_'
typedef struct N3PsoSwitchApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3PsoSwitchApi, N3_PSOSWITCH_VERSION)
    int32_t (*add)(const char* name, int32_t on, const char* owner);  // 1 = there with this state, 0 = no name, there already, or no room
    int32_t (*set)(const char* name, int32_t on);                     // 1 = set, 0 = no such set
    int32_t (*get)(const char* name);                                 // 1 / 0, -1 = no such set
} N3PsoSwitchApi;
N3_SVC_ASSERT_HDR(N3PsoSwitchApi);
#endif
