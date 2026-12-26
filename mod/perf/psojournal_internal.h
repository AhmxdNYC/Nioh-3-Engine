// psojournal_internal.h - what the PJ / PJH / PL units share (rewrite M5 F10 split of psojournal.cpp):
// psojournal.cpp (state, device hooks, boot timing, API), psojournal_ser.cpp (desc serialization),
// psojournal_file.cpp (journal file + writer thread), psojournal_pl.cpp (PL boot pipeline library),
// psojournal_prewarm.cpp (boot gate + title-screen prewarm). Not for other modules; the API is psojournal.h.
#pragma once
#include <windows.h>
#include <d3d12.h>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../common/d3dpso.h"
#include "psojournal_gate_calc.h"

#define LOG(...)                                  \
    do {                                          \
        if (g_log) {                              \
            char _b[600];                         \
            snprintf(_b, sizeof _b, __VA_ARGS__); \
            g_log("PJ: %s", _b);                  \
        }                                         \
    } while (0)

namespace pj {
namespace detail {

// ---- constants -----------------------------------------------------------------------------------------------------------
constexpr int kSlotCreateGraphics = 10;        // ID3D12Device::CreateGraphicsPipelineState
constexpr int kSlotCreateCompute = 11;         // ID3D12Device::CreateComputePipelineState
constexpr int kSlotCreateRootSignature = 16;   // ID3D12Device::CreateRootSignature
constexpr int kSlotCreatePipelineState = 47;   // ID3D12Device2::CreatePipelineState
constexpr int kMaxSets = 4;
constexpr uint32_t kMagic = 0x4A50334E;        // "N3PJ"
constexpr uint32_t kVersion = 2;        // 2 (2026-10-09): runtime PSOs only (after the boot PSO list); v1 files start over
constexpr uint32_t kTagShader = 0x52444853;    // "SHDR"
constexpr uint32_t kTagRootSig = 0x47495352;   // "RSIG"
constexpr uint32_t kTagPso = 0x314F5350;       // "PSO1"
constexpr size_t kHeaderSize = 48;
constexpr size_t kMaxBlob = 16u << 20;         // a shader / root signature larger than this is not journaled
constexpr size_t kMaxRecord = 64u << 10;
constexpr size_t kMaxStream = 64u << 10;
constexpr size_t kMaxQueueBytes = 32u << 20;
constexpr uint32_t kMaxRecords = 32768;  // 2026-12-18: 16384 -> 32768 (runtime PSOs only now; the boot list is migrated out)
constexpr size_t kMaxRsPtrs = 65536;
constexpr size_t kMaxRecKeys = 200000;
constexpr double kSlowCreateMs = 5.0;  // a create in play this long is counted apart
constexpr uint32_t kGameMainPtr = 0x4759910;  // GameMain*

// IIDs + stream subobject layout: d3dpso.h (rewrite M5 F8).
using d3dpso::kIID_Device;
using d3dpso::kIID_Device2;
using d3dpso::kIID_RootSig;
using d3dpso::kIID_Pso;


using CreateGfxFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, REFIID, void**);
using CreateCsFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_COMPUTE_PIPELINE_STATE_DESC*, REFIID, void**);
using CreateRsFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, UINT, const void*, SIZE_T, REFIID, void**);
using CreateStreamFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_PIPELINE_STATE_STREAM_DESC*, REFIID, void**);

// ---- state ---------------------------------------------------------------------------------------------------------------
struct Cfg {
    int mode = 0;
    uint64_t maxBytes = 64ull << 20;
    int quietMs = 3000;
    uintptr_t base = 0;
    bool known = false, wine = false;
    std::wstring folder;
    int handover = 0;           // PJH: 0 off, 1 on, 2 installed + off (live switch)
    uint32_t keepMax = 4096;    // PJ_KeepMax: prewarmed PSOs held for the hand-over
    bool keepOverUpdate = true;  // PJ_KeepOverUpdate: a new game build goes on with the learned journal
    int pl = 0;                 // PL: 0 off, 1 boot pipeline library, 2 installed + off (boot timing line only)
    uint64_t plMaxBytes = 1024ull << 20;  // PL_MaxMB: largest library written
    gate::Cfg gate;             // boot gate (psojournal_gate_calc.h): quietMs mirrors quietMs above
};
extern Cfg g_cfg;
extern volatile uint32_t g_pjhSwitch;  // PJH live switch (menu row): 1 = hand prewarmed PSOs to the engine's creates
extern void (*g_log)(const char*, ...);

struct Set {
    void** vt = nullptr;
    CreateGfxFn gfx = nullptr;
    CreateCsFn cs = nullptr;
    CreateRsFn rs = nullptr;
    CreateStreamFn stream = nullptr;
};
extern Set g_set[kMaxSets];
extern volatile LONG g_setN;
extern SRWLOCK g_installLock;
extern thread_local int t_depth;  // raised around calls into the runtime (nested proxy hooks) and on the prewarm thread
struct Depth {
    Depth() { ++t_depth; }
    ~Depth() { --t_depth; }
};

extern void* volatile g_gameDev;  // the device the engine creates its PSOs on (first one seen; no reference held)
extern volatile LONG64 g_lastCreate;  // QPC of the engine's last PSO create
extern double g_qpcMs;

struct Key {
    uint64_t a = 0, b = 0;
    bool operator==(const Key& o) const { return a == o.a && b == o.b; }
    bool zero() const { return !a && !b; }
};
struct KeyHash {
    size_t operator()(const Key& k) const { return (size_t)(k.a ^ (k.b * 0x9E3779B97F4A7C15ull)); }
};

// hook-side knowledge (g_lock): what is in the journal or queued, what the engine created in this session
// kCreated: by the engine or the prewarm; kEngine: by the engine; kBoot: by the engine before the boot gate (made in every
// launch: never journaled, never prewarmed, and dropped from the journal when the gate came from the game's own list)
constexpr uint8_t kKnown = 1, kCreated = 2, kEngine = 4, kBoot = 8;
extern SRWLOCK g_lock;
extern std::unordered_set<Key, KeyHash> g_shKnown, g_rsKnown;
extern std::unordered_map<const void*, Key> g_rsPtr;
extern std::unordered_map<Key, uint8_t, KeyHash> g_rec;
extern std::unordered_map<Key, IUnknown*, KeyHash> g_kept;  // PJH: prewarmed PSOs waiting for the engine's create
extern std::unordered_map<Key, IUnknown*, KeyHash> g_rsObj;  // PJH: the engine's root signatures by blob key
constexpr size_t kMaxRsObj = 256;
extern std::atomic<bool> g_bootDone;  // the boot PSO list is done (title idle + quiet): from now on creates are journaled
extern void* volatile g_gameDev2;  // ID3D12Device2 interface of g_gameDev (the stream creates arrive on it)

// writer queue (g_qLock)
struct Item {
    uint32_t tag;
    Key key;
    std::vector<uint8_t> data;
};
extern SRWLOCK g_qLock;
extern std::vector<Item> g_q;
extern size_t g_qBytes;
extern HANDLE g_qEvent, g_loadedEvent;
extern std::atomic<uint64_t> g_enq, g_done;
extern std::atomic<bool> g_full, g_loaded;

// counters
extern std::atomic<uint64_t> g_seen, g_skipped, g_dropped, g_bootCreates;
extern std::atomic<uint64_t> g_playN, g_playTicks, g_playMax, g_playSlow;
extern std::atomic<uint64_t> g_handed, g_handMiss, g_keptN, g_keepRefused;
extern std::atomic<uint32_t> g_fileRecs, g_newRecs, g_shaders, g_rootSigs;
extern std::atomic<uint64_t> g_fileBytes;
extern std::atomic<int> g_pwState;
extern std::atomic<uint32_t> g_pwCand, g_pwAlready, g_pwOk, g_pwFailed, g_pwMissing;
extern double g_pwMs, g_pwMaxMs;
extern uint32_t g_skipWhy[4];  // 0 read fault, 1 unknown root signature, 2 unsupported field, 3 alloc

// writer-owned journal index (only the writer thread writes it after load; the prewarm reads it after g_loadedEvent)
struct Loc {
    uint64_t off = 0;  // payload offset in the file
    uint32_t len = 0;  // payload length
    uint64_t sum = 0;
};
extern std::unordered_map<Key, Loc, KeyHash> g_fileSh, g_fileRs;
extern std::unordered_set<Key, KeyHash> g_fileRecIds;
extern std::vector<std::vector<uint8_t>> g_startRecs;  // records in the journal at start (prewarm list)
extern SRWLOCK g_idxLock;  // g_fileSh / g_fileRs (writer inserts, prewarm looks up)
extern std::wstring g_path;
extern HANDLE g_file;
extern uint64_t g_end;

// boot PSO list timing (psojournal.cpp BootNote; psojournal_pl.cpp LogBoot)
extern std::atomic<uint64_t> g_bN, g_bTicks, g_bMax;
extern std::atomic<int64_t> g_bFirst, g_bLast;
extern std::atomic<uint32_t> g_bThreads;
extern int64_t g_qpcStart;  // QPC at process creation (log times are "+s after process start")
extern std::atomic<int64_t> g_devQpc;  // QPC when the first device was reported

// ---- helpers (psojournal.cpp) --------------------------------------------------------------------------------------------
bool SafeCopy(void* dst, const void* src, size_t n);
int SafeStr(char* dst, const char* src, int cap);  // NUL-terminated, at most cap-1 chars; -1 on fault or when longer
Key Hash128(const void* p, size_t n);
int64_t Qpc();
size_t Round8(size_t n);

template <class T>
void Put(std::vector<uint8_t>& v, const T& x) {
    const size_t o = v.size();
    v.resize(o + sizeof(T));
    memcpy(v.data() + o, &x, sizeof(T));
}
template <class T>
bool Get(const uint8_t* p, size_t n, size_t& pos, T& x) {
    if (pos + sizeof(T) > n) return false;
    memcpy(&x, p + pos, sizeof(T));
    pos += sizeof(T);
    return true;
}

// ---- serialization (engine thread, inside the hook after the create succeeded) ---------------------------------------------
struct ShRef {
    uint32_t off, len;
    Key key;
    const void* ptr;
};
struct IlElem {
    D3D12_INPUT_ELEMENT_DESC e;
    char name[64];
};
struct Ser {
    uint8_t kind = 0;
    std::vector<uint8_t> fixed;
    Key rs;
    uint32_t rsOff = ~0u;
    ShRef sh[8];
    int nSh = 0;
    uint32_t ilOff = ~0u;
    std::vector<IlElem> il;
    int why = 0;  // failure reason (g_skipWhy index)
};

// psojournal_ser.cpp
bool SerGfx(const D3D12_GRAPHICS_PIPELINE_STATE_DESC* p, Ser& s);
bool SerCs(const D3D12_COMPUTE_PIPELINE_STATE_DESC* p, Ser& s);
bool SerStream(const D3D12_PIPELINE_STATE_STREAM_DESC* p, Ser& s);
std::vector<uint8_t> Encode(const Ser& s);

// psojournal.cpp (device hooks)
const Set* SetOf(void* obj);

// ---- journal file (psojournal_file.cpp) ----------------------------------------------------------------------------------
struct Header {
    uint32_t magic, version, exeStamp, exeSize;
    char devClass[32];
};
static_assert(sizeof(Header) == kHeaderSize, "header");
bool ReadAt(HANDLE h, uint64_t off, void* buf, uint32_t n);
bool WriteAll(HANDLE h, uint64_t off, const void* buf, size_t n);
// low I/O priority for one handle (#160246): below the game's normal reads, but never starved like very-low (background mode)
void LowIo(HANDLE h);
Header MakeHeader(const char* devClass);
void DevClass(ID3D12Device* d, char* out, size_t n);
DWORD WINAPI WriterMain(LPVOID);

// ---- PL: boot pipeline library (psojournal_pl.cpp) -------------------------------------------------------------------
struct PlHeader {
    uint32_t magic, version, exeStamp, exeSize;
    char devClass[32];
    uint32_t vendor, device, subsys, revision;  // DXGI adapter ids
    uint64_t umd;                               // user-mode driver version (IDXGIAdapter::CheckInterfaceSupport)
    uint64_t blobSize;                          // D3D12 blob bytes after the header
    uint64_t sumA, sumB;                        // Hash128 of the blob
    uint32_t entries, flags;
    uint64_t reserved[3];
};
static_assert(sizeof(PlHeader) == 128, "PL header");
struct PlState {
    ID3D12PipelineLibrary* lib = nullptr;
    ID3D12PipelineLibrary1* lib1 = nullptr;  // stream (mesh-shader) PSOs
    void* dev = nullptr;                     // the device the library belongs to (no reference) and its Device2 pointer
    void* dev2 = nullptr;
    void* libOwner = nullptr;  // #296: the library's own GetDevice (no reference): boot PSOs are stored only when theirs equals it
    std::atomic<bool> loadsOk{false};  // #296: library owner == the device owning the game's PSOs (psojournal_pldev_calc.h)
    bool fromFile = false;  // holds a previous session's pipelines: boot creates are looked up first
    bool rebuilt = false;   // a file existed but was refused: the new library is written at the gate
    uint32_t fileEntries = 0;
    HANDLE file = INVALID_HANDLE_VALUE, map = nullptr;  // kept for the whole session (the blob must outlive the library)
    const uint8_t* view = nullptr;
    std::wstring path;
    PlHeader want{};
};
extern PlState g_pl;
extern SRWLOCK g_plLock;  // shared: one load / store; exclusive: close
extern SRWLOCK g_plStripe[64];  // per name: loads of the same PSO must not run concurrently (D3D12 docs)
extern std::atomic<uint64_t> g_plLoaded, g_plLoadTicks, g_plMiss, g_plLoadErr, g_plStored, g_plStoreErr;
extern std::atomic<bool> g_plInit, g_plBroken;
extern std::atomic<int> g_plDone;  // 1 = closed (and saved when needed)
extern std::atomic<int> g_plPhase;  // 0 not ready, 1 open (boot creates are loaded / stored), 2 closed, -1 off
extern std::atomic<uint64_t> g_plEarly;  // boot creates before the library was ready (not looked up, not stored)
bool PlTryLoad(int kind, ID3D12Device* self, const void* d, const Key& id, REFIID riid, void** pp);
void PlStore(int kind, ID3D12Device* self, const Key& id, IUnknown* obj);
// GH #291: boot creates the library passed over, by reason (psojournal_plskip_calc.h); counted in psojournal.cpp / _pl.cpp
extern std::atomic<uint64_t> g_plSkipPrep, g_plSkipHr, g_plSkipPhase, g_plSkipLib1, g_plSkipQi, g_plSkipOwner, g_plSkipNewLib,
    g_plSkipDev, g_plSkipNoLoad;
DWORD WINAPI PlInitMain(LPVOID p);
void LogBoot();
void OnBootDone();

// ---- boot gate + prewarm (psojournal_prewarm.cpp) --------------------------------------------------------------------
DWORD WINAPI GateMain(LPVOID);
DWORD WINAPI PrewarmMain(LPVOID);
extern std::atomic<int> g_gateReason;     // gate::Reason once the gate opened (0 before)
extern std::atomic<int64_t> g_gateQpc;    // QPC of the gate
extern std::atomic<uint32_t> g_pwBoot;    // prewarm: journal records the engine made before the gate (skipped)

// ---- the game's boot-list request: the real end of the boot list (psojournal_bootlist.cpp) ---------------------------
extern std::atomic<int> g_blPhase;        // 0 not seen (or not hooked), 1 Execute running, 2 returned with the done byte set
extern std::atomic<bool> g_blHooked;      // Execute's vtable slot is hooked
extern std::atomic<int64_t> g_blStartQpc, g_blEndQpc;
extern std::atomic<uint64_t> g_blCreates;  // engine PSO creates while Execute ran
struct BootListCounts {
    bool ok = false;                       // read at Execute's return
    uint32_t gfx = 0, cs = 0, gfxDone = 0, csDone = 0;
};
extern BootListCounts g_blCounts;          // written once before g_blPhase = 2
extern char g_blWhy[160];                  // install result (log / status)
void BootListInstall();                    // OnDevice, first device, synchronously (before the game queues the request)
bool BootListInstallAt(void** slot);       // tests: hook this slot instead of the game's

// ---- journal migration at the gate (psojournal_file.cpp, writer thread) ---------------------------------------------
extern std::atomic<int> g_migState;       // 0 none, 1 requested, 2 done (or nothing to do / failed)
extern HANDLE g_migDoneEvent;              // set when g_migState = 2 (the prewarm waits for it)
extern std::atomic<uint32_t> g_migRecs, g_migShaders;  // records / shader blobs removed
void RequestMigration();                   // the gate thread, gate from the game's list

}  // namespace detail
}  // namespace pj
