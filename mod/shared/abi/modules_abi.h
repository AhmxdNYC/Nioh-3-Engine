// modules_abi.h - Core's module table (service "modules"): every module of this install, on or off. C and C++. Types only.
// Row 0 is Core. The rows of all tools and mods (from their manifests, mods in load order) are there before the first tool loads, so
// any module may read the whole list in its Init; plugins\*.dll load before that and get their row just before each one loads. The
// loader sets N3MOD_LOADING before it loads a DLL, so a crash inside a DllMain or Init already finds the module. An older Core has no
// such service: a reader then says "(no module list)".
// Reading never locks and never allocates, on any thread, the crash path included:
//  - The table only grows. count() is raised after an entry is complete; get(i, ...) for i < count() stays valid for the session.
//  - Every text of an entry is fixed when the entry is added. Only state, fault_code and image change later (one aligned write each).
// Each module names its own files here (Core takes them from its manifest), so a report never has a list of mods or file names.
// Privacy: a report may read the log, skip notes, settings and report_file of an entry only when N3MOD_F_OURS is set (N3ModMayRead). Of any
// other module it takes the name and version, nothing else.
#ifndef N3_MODULES_ABI_H
#define N3_MODULES_ABI_H
#include <stdint.h>
#include <wchar.h>
#include "n3svc.h"

#define N3_MODULES_SVC "modules"
#define N3_MODULES_VERSION 1

// N3ModuleInfo.kind
#define N3MOD_KIND_CORE 1         // Common\Core.dll
#define N3MOD_KIND_TOOL 2         // Mods\Tools\<Name>
#define N3MOD_KIND_PERFORMANCE 3  // Performance\<Name>
#define N3MOD_KIND_MOD 4          // Mods\<Name>
#define N3MOD_KIND_PLUGIN 5       // plugins\*.dll

// N3ModuleInfo.state
#define N3MOD_WAITING 0  // listed; the loader has not reached it
#define N3MOD_LOADING 1  // its DllMain or Init runs now
#define N3MOD_LOADED 2
#define N3MOD_OFF 3      // switched off, not loaded
#define N3MOD_MISSING 4  // no DLL
#define N3MOD_FAILED 5   // Windows refused to load it (fault_code = GetLastError), or a plugin said no (fault_code 0)
#define N3MOD_FAULTED 6  // DllMain or Init faulted (fault_code = the exception code); after an Init fault the DLL stays loaded
#define N3MOD_SKIPPED 7  // there, but not loaded: an old root .asi has its place, or its name is taken by another folder

// N3ModuleInfo.flags
#define N3MOD_F_OURS 0x1u      // shipped by us (decided by Core, not by what a manifest says)
#define N3MOD_F_MANIFEST 0x2u  // name and version come from its manifest.ini
#define N3MOD_F_REPORT_INI 0x4u  // it asks for its settings (ini) in the report; without it a report never copies them
#define N3MOD_F_OLD_COPY 0x8u  // an old .asi in the game folder: the ASI loader loads it, not ours (state stays N3MOD_WAITING; image = its handle
                               // if it was already loaded when the list was made)

typedef struct N3ModuleInfo {
    uint32_t size;                 // sizeof(the provider's N3ModuleInfo)
    int32_t kind;                  // N3MOD_KIND_*
    uint32_t flags;                // N3MOD_F_*
    volatile int32_t state;        // N3MOD_LOADING ...
    volatile uint32_t fault_code;  // see state; 0 = none
    uint32_t reserved;
    void* volatile image;          // its HMODULE once loaded, else NULL
    // UTF-8 / UTF-16 text, never NULL ("" = not known), valid for the session
    const char* name;              // "Weather"
    const char* version;           // "1.0"
    const wchar_t* folder;         // with a trailing backslash
    const wchar_t* dll;            // file name
    const wchar_t* ini;            // full path of its settings file, "" = none
    const wchar_t* log;            // full path of its log, "" = none
    const wchar_t* report_file;    // full path of one more text file whose newest part goes in the report (the player log), "" = none
    uint32_t log_lines;            // how many of its newest log lines it asks for in a report, 0 = the usual few. A wish: reports have a size limit
    uint32_t reserved2;
    const char* file;              // where it is, for people: "Mods\Weather\Nioh3Weather.dll", an old root copy "Nioh3Weather.asi"
    uint64_t file_size;            // bytes when the entry was added, 0 = no file
    uint64_t file_time;            // last write time then (FILETIME, UTC), 0 = no file
    // ---- append below, bump N3_MODULES_VERSION ----
} N3ModuleInfo;

typedef struct N3ModulesApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION)
    int32_t (*count)(void);
    // need = the bytes of N3ModuleInfo you read (sizeof yours). NULL = no such entry, or this Core's entries are shorter than that
    const N3ModuleInfo* (*get)(int32_t index, uint32_t need);
    // ---- append below, bump N3_MODULES_VERSION ----
} N3ModulesApi;
N3_SVC_ASSERT_HDR(N3ModulesApi);

// 1 = a report may read this module's log, skip notes and settings; 0 = name and version only (also for NULL)
static inline int N3ModMayRead(const N3ModuleInfo* m) { return m && (m->flags & N3MOD_F_OURS) != 0; }
#endif
