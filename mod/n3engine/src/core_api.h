// Common Core API v2 (rewrite step 1, #162900; module finder appended for TASK #197037).
// Core.dll hands this table to every module.
// Rules (docs/dev/rewrite-shipped-layout.md): mods never call each other; shared things go through this table.
#pragma once
#include <stdint.h>

#define NIOH3_CORE_API_VERSION 2u

enum Nioh3LogLevel { N3_LOG_ERROR = 0, N3_LOG_WARN = 1, N3_LOG_INFO = 2, N3_LOG_DEBUG = 3 };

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
};

// Core.dll export
typedef const Nioh3CoreApi* (*Nioh3Core_GetApi_t)(uint32_t want_version);
// optional module export, called once after load
typedef int (*Nioh3Mod_Init_t)(const Nioh3CoreApi* api);
