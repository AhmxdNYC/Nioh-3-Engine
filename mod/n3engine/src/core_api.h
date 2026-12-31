// Common Core API v4 (tools registry appended for the tools plan; v3: rewrite step 1, #162900; module finder appended for TASK #197037; live on/off flags appended in v3).
// Core.dll hands this table to every module.
// Rules (docs/dev/rewrite-shipped-layout.md): mods never call each other; shared things go through this table.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define NIOH3_CORE_API_VERSION 4u
// v4 (tools, rules 12/13): service registry with reference counts, one recorded owner per hooked game site, one per-frame tick,
// fight-context keys. Core hands a v3 table (version 3, v3 size) to a caller that asks for 3 and a v2 table to one that asks for 2.
#define NIOH3_CORE_API_V3 3u
// v3 (live on/off: [Mods] stays the one on/off key, a loaded module idles when its flag is 0): Core still hands a v2 table (version 2, v2 size) to
// callers that ask for 2, so an older loader / module keeps working with a newer Core.dll.
#define NIOH3_CORE_API_V2 2u

enum Nioh3LogLevel { N3_LOG_ERROR = 0, N3_LOG_WARN = 1, N3_LOG_INFO = 2, N3_LOG_DEBUG = 3 };

typedef struct Nioh3CoreApi Nioh3CoreApi;  // C and C++ (the meter DLLs are C)
struct Nioh3CoreApi {
    uint32_t version;   // NIOH3_CORE_API_VERSION
    uint32_t size;      // sizeof(Nioh3CoreApi); new fields only ever appended
    // logging: one Nioh3Engine.log, line prefixed with the module tag
    void (*log)(const char* tag, int level, const char* fmt, ...);
    // ini: reads <module>.ini next to the calling module's dll (path given), falls back to def
    int (*ini_int)(const wchar_t* ini_path, const char* section, const char* key, int def);
    // game image: base address and size of Nioh3.exe
    uintptr_t (*game_base)(void);
    size_t (*game_size)(void);
    // RVA / signature scan core. Pattern "48 8B ?? 05". Results cached per pattern for the session (one scan).
    uintptr_t (*sig_scan)(const char* pattern);
    // hook registry: Common owns a hooked game function, mods add callbacks run in fixed order (lower first)
    int (*hook_register)(uintptr_t target, int order, void* callback, const char* owner);
    int (*hook_callbacks)(uintptr_t target, void** out, int max);  // ordered list, returns count
    // v2: loaded sibling. base is "Nioh3Training" (no extension). .dll first, then the root .asi.
    void* (*module)(const wchar_t* base);
    // ---- v3 (fields only valid when version >= 3 and size covers them) ----
    // Live enable flag owned by Core, one per [Mods] name in Nioh3Engine.ini (absent key = 1). Never null for a non-empty name;
    // the pointer stays valid for the session. Read it lock-free in every detour / tick; 0 = idle, pass-through.
    volatile long* (*mod_flag)(const char* name);
    // The Mods page (or any in-process writer) calls this after writing [Mods]: Core re-reads it at once. Mod Forge's writes are
    // picked up by Core's 500 ms mtime poll of Nioh3Engine.ini.
    void (*mods_changed)(void);
    // Monotonic counter bumped whenever a flag flips.
    uint32_t (*generation)(void);
    // ---- v4 (only valid when NIOH3_CORE_HAS_V4(api)); spec: tools/README-tools.md ----
    // Service registry. A service is a const table that begins with N3SvcHeader {uint32_t size, version} (shared/abi/n3svc.h),
    // published once per process under a name ("combat", "bosses", "summon", "trips", "overlay", ...). Tables are append-only:
    // a new field bumps version; a breaking change takes a new name ("summon.2"). The table must stay valid for the session.
    //   svc_publish: 1 = published (or the same table again), 0 = refused (bad args, size < 8, or another owner already holds the
    //                name: WRN logged, the first owner keeps it). version/size must equal the table's own header.
    //   svc_get:     the table when published with version >= min_version, else NULL. NULL is normal: the caller falls back
    //                ("needs <Tool>"), never crashes. *size_out (optional) = the published size (check a field fits before use).
    int (*svc_publish)(const char* name, uint32_t version, const void* table, uint32_t size, const char* owner);
    const void* (*svc_get)(const char* name, uint32_t min_version, uint32_t* size_out);
    // Reference counts, per (name, user). A user acquires while it needs the capability (a run, a summon, a meter turned on) and
    // releases in Nioh3Mod_SetEnabled(0). Counting works before the provider publishes. acquire returns the new total (>= 1),
    // release the new total (>= 0; releasing what you never acquired is a no-op that returns the current total). -1 = bad args.
    int (*svc_acquire)(const char* name, const char* user);
    int (*svc_release)(const char* name, const char* user);
    int (*svc_refs)(const char* name);  // current total
    // The provider's refs watcher: cb(ctx, refs) runs after every acquire / release that changed the total for this name, on the
    // caller's thread, outside Core's locks; and once at registration with the current total. One watcher per name (the
    // publisher). 1 = set, 0 = refused (another owner's watcher).
    int (*svc_watch)(const char* name, void (*cb)(void* ctx, int refs), void* ctx, const char* owner);
    // Hook ownership ledger: one recorded owner per patched game range [site, site + len). Call before writing the site.
    //   1 = yours (new claim, or the same owner again), 0 = another owner holds an overlapping range (WRN logged with both names:
    //   do NOT patch; use that owner's service instead).
    int (*hook_claim)(uintptr_t site, uint32_t len, const char* owner);
    // Owner name of the claim that covers addr, or NULL. The pointer stays valid for the session.
    const char* (*hook_owner)(uintptr_t addr);
    // One per-frame tick (Core owns the game-thread pump call site once, found by byte pattern on any build; it is hooked on the
    // first tick_add and stays hooked; it passes straight through with no subscriber). fn(ctx) runs on the game thread once
    // per frame, lower order first (ties: owner name, then add order), SEH-guarded (a fault turns that subscriber off and logs
    // ERR). gate (optional) is read lock-free each frame: 0 = skip (pass your Core mod_flag here). Returns a handle > 0, or
    // 0 = refused (bad args or the table is full). tick_remove(handle) stops it (the slot is never reused).
    int (*tick_add)(int order, void (*fn)(void* ctx), void* ctx, volatile long* gate, const char* owner);
    void (*tick_remove)(int handle);
    // Tick status: 1 = the pump is hooked and ticking, 0 = not yet (waiting for the game code), -1 = not on this game version
    // (the pattern is missing or the site holds foreign bytes; logged once). Users show "not on this game version" for -1.
    int (*tick_state)(void);
    // Fight context: small process-wide key/value ints ("session.mode", "fight.token", "rush.result_hold", ...).
    // Keys are <= 47 chars, created on first set. ctx_get returns def for an unknown key. No hooks, no ownership.
    void (*ctx_set)(const char* key, int64_t value);
    int64_t (*ctx_get)(const char* key, int64_t def);
};
// v2 table size (what a v2 caller sees)
#define NIOH3_CORE_API_V2_SIZE (offsetof(struct Nioh3CoreApi, mod_flag))
// 1 when the table carries the v3 live-flag fields
#define NIOH3_CORE_HAS_V3(api) ((api) && (api)->version >= 3u && (api)->size >= offsetof(struct Nioh3CoreApi, generation) + sizeof(void*))

// v3 table size (what a v3 caller sees)
#define NIOH3_CORE_API_V3_SIZE (offsetof(struct Nioh3CoreApi, svc_publish))
// 1 when the table carries the v4 tool fields
#define NIOH3_CORE_HAS_V4(api) ((api) && (api)->version >= 4u && (api)->size >= offsetof(struct Nioh3CoreApi, ctx_get) + sizeof(void*))

// Core.dll export
typedef const Nioh3CoreApi* (*Nioh3Core_GetApi_t)(uint32_t want_version);
// optional module export, called once after load
typedef int (*Nioh3Mod_Init_t)(const Nioh3CoreApi* api);
// optional module export (v3): Core calls it on its watcher thread after the module's [Mods] flag flipped. The module hides its
// overlays, idles its ticks and lets its hooks pass through (never unhooks); 1 = start again.
typedef void (*Nioh3Mod_SetEnabled_t)(int on);
// Core.dll internal export (loader only): the loader hands Core every module it loaded so the watcher can call SetEnabled.
typedef void (*Nioh3Core_RegisterModule_t)(const wchar_t* name, void* module);
// Core.dll internal exports (loader only): the state the loader gave a mod's switch, before the mod loads; and a module whose Init
// faulted, whose services and ticks Core takes back.
typedef void (*Nioh3Core_NoteSwitch_t)(const char* name, int on);
typedef void (*Nioh3Core_DropModule_t)(const char* name, void* module);
// Core.dll internal exports (loader only): fill Core's "modules" service (shared/abi/modules_abi.h). Add copies the entry and returns
// its index (-1 = refused); State changes an entry's state, fault code and image.
struct N3ModuleInfo;
typedef int (*Nioh3Core_ModuleAdd_t)(const struct N3ModuleInfo* entry);
typedef void (*Nioh3Core_ModuleState_t)(int index, int state, uint32_t code, void* image);
// Core.dll internal export (loader only): one mod combo of the manifests, for Core's "combos" service (shared/abi/combos_abi.h). 1 = listed.
typedef int (*Nioh3Core_ComboAdd_t)(const char* mod, const char* partner, const char* modShown, const char* partnerShown, const char* text);
// The same for one setting of a combo that is listed (the manifests' ForCombo= rows). 1 = listed.
struct N3ComboSetting;
typedef int (*Nioh3Core_ComboSettingAdd_t)(const struct N3ComboSetting* s);
// Core.dll internal export (loader only): the report area (ReportArea=, lower case) of a module, for the lines it logs through Core.
typedef void (*Nioh3Core_NoteArea_t)(const char* name, const char* area);
