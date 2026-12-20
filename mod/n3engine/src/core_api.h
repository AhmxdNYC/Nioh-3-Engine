// Common Core API v3 (rewrite step 1, #162900; module finder appended for TASK #197037; live on/off flags appended in v3).
// Core.dll hands this table to every module.
// Rules (docs/dev/rewrite-shipped-layout.md): mods never call each other; shared things go through this table.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define NIOH3_CORE_API_VERSION 3u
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
};
// v2 table size (what a v2 caller sees)
#define NIOH3_CORE_API_V2_SIZE (offsetof(struct Nioh3CoreApi, mod_flag))
// 1 when the table carries the v3 live-flag fields
#define NIOH3_CORE_HAS_V3(api) ((api) && (api)->version >= 3u && (api)->size >= offsetof(struct Nioh3CoreApi, generation) + sizeof(void*))

// Core.dll export
typedef const Nioh3CoreApi* (*Nioh3Core_GetApi_t)(uint32_t want_version);
// optional module export, called once after load
typedef int (*Nioh3Mod_Init_t)(const Nioh3CoreApi* api);
// optional module export (v3): Core calls it on its watcher thread after the module's [Mods] flag flipped. The module hides its
// overlays, idles its ticks and lets its hooks pass through (never unhooks); 1 = start again.
typedef void (*Nioh3Mod_SetEnabled_t)(int on);
// Core.dll internal export (loader only): the loader hands Core every module it loaded so the watcher can call SetEnabled.
typedef void (*Nioh3Core_RegisterModule_t)(const wchar_t* name, void* module);
