// reports_abi.h - the Reports tool's service (Nioh3Reports.dll, Mods\Tools\Reports). C and C++. Types only.
// It owns crash capture, the report text, the player report and every upload, and the one "Share data" setting. Modules hand it
// facts and draw its state; none of them writes a report or talks to the report site itself. Missing is normal: no crash reports,
// the Report box and the Share data row say "needs Reports", and nothing is ever sent.
// Privacy: nothing leaves the PC while share_get() is 0, whoever asks. What callers pass in (log lines, state, sections, the
// player's text) is scrubbed by Reports before it reaches a file or the network; callers do not scrub.
// Any thread. note_log, state_set and load_fault never block. All text is UTF-8 and copied before the call returns, except the
// strings and callback of N3ReportSection, which must stay valid for the session.
#ifndef N3_REPORTS_ABI_H
#define N3_REPORTS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_REPORTS_SVC "reports"
#define N3_REPORTS_PUBLIC "github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/issues"  // where every report can be read
#define N3_REPORTS_VERSION 3  // v2: source_set, the site and folder actions, sent_log. v3: the Share data question, reports_open

// flags given to N3ReportSection.write
#define N3RP_WRITE_CRASH 0x1u  // the game is dying: static data only, no locks, no allocation, no waiting

// Writes the section's text (CRLF lines) into out, always terminated; returns the characters written, 0 = leave the section out.
// Runs on a thread of Reports, guarded: a callback that faults or takes too long loses its section, never the report.
typedef uint32_t (*N3RpWriteFn)(void* ctx, char* out, uint32_t cap, uint32_t flags);

typedef struct N3ReportSection {
    uint32_t size;      // sizeof(N3ReportSection)
    int32_t order;      // lower first; ties: owner, then add order
    const char* owner;  // module name
    const char* title;  // "loading times"
    N3RpWriteFn write;
    void* ctx;
} N3ReportSection;

// N3ReportFault.phase
#define N3RP_PHASE_DLLMAIN 1
#define N3RP_PHASE_INIT 2

typedef struct N3ReportFault {  // the loader: a module faulted while it was loaded, and the game goes on without it
    uint32_t size;              // sizeof(N3ReportFault)
    int32_t phase;              // N3RP_PHASE_*
    const char* module;         // module name
    uint32_t code;              // exception code
    uint32_t reserved;
    const void* record;         // EXCEPTION_RECORD*, or NULL
    const void* context;        // CONTEXT*, or NULL
} N3ReportFault;

typedef struct N3ReportCrash {  // a module's own abort / terminate / invalid-parameter handler (each DLL has its own C runtime)
    uint32_t size;              // sizeof(N3ReportCrash)
    uint32_t wait_ms;           // how long submit may hold the caller while the report is written (at most 8000 is used)
    const char* module;
    const char* reason;         // "abort()"
    const void* record;         // EXCEPTION_RECORD*, or NULL
    const void* context;        // CONTEXT*, or NULL
} N3ReportCrash;

typedef struct N3ReportMessage {  // a report the player typed
    uint32_t size;                // sizeof(N3ReportMessage)
    int32_t have_anchor;          // 1 = anchor_ms is set
    const char* text;
    const char* via;              // "keyboard", "pad" or "steam"
    uint64_t anchor_ms;           // how long ago game time last ran (0 = it runs now)
} N3ReportMessage;

// source_set(): what a report takes as data, not as text
#define N3RP_SOURCE_INPUT 1  // the newest controller, hotkey and menu steps: JSON objects, oldest first, commas between them, no brackets

// status()
#define N3RP_IDLE 0
#define N3RP_SENDING 1
#define N3RP_SENT 2
#define N3RP_FAILED 3

typedef struct N3ReportsApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ReportsApi, N3_REPORTS_VERSION)
    // ---- facts for the next report ----
    void (*note_log)(const char* module, const char* line);    // last-log-lines ring of the crash text
    void (*state_set)(const char* key, const char* value);     // key 24, value 96 characters; the same key overwrites
    int32_t (*section_add)(const N3ReportSection* s);          // a handle > 0, 0 = refused (full, or bad arguments)
    void (*section_remove)(int32_t handle);                    // returns once the callback no longer runs
    // ---- crashes ----
    int32_t (*load_fault)(const N3ReportFault* f);             // 1 = kept for a report on this PC; never uploaded by itself
    int32_t (*submit)(const N3ReportCrash* c);                 // 1 = written, 0 = off, or the same crash was already reported
    uint32_t (*gpu_removed_text)(void* device, char* out, uint32_t cap);  // ID3D12Device*; characters written, 0 = nothing known
    // ---- the Report box ----
    int32_t (*snapshot)(char* path, uint32_t cap);             // writes the report text to a file; 1 = done. Up to 3 s
    int32_t (*send)(const N3ReportMessage* m, char* msg, uint32_t cap);  // 1 = started; 0 = refused, msg says why (also: Share data off)
    int32_t (*status)(char* msg, uint32_t cap);                // N3RP_IDLE ...
    void (*status_clear)(void);
    // ---- Share data: one owner, one key ([Report] ShareData in Nioh3Reports.ini); a missing value is off ----
    int32_t (*share_get)(void);                                // 1 = on
    int32_t (*share_set)(int32_t on);                          // 1 = saved, 0 = it counts now but could not be written to the file
    // ---- v2 ----
    int32_t (*source_set)(int32_t source, N3RpWriteFn write, void* ctx);  // N3RP_SOURCE_*, one writer each (the last one set); 1 = set
    const char* (*site_url)(void);                             // the report web page; stays valid
    int32_t (*site_copy)(void);                                // the page's address to the clipboard; 1 = done
    void (*site_open)(void);                                   // in the player's browser
    void (*folder_open)(const char* report);                   // Explorer on that file (snapshot's path), or the folder with NULL
    uint32_t (*sent_log)(char* out, uint32_t cap);             // the newest part of reports.log, whole lines: one per report sent
    // ---- v3 ----
    // The question "Share crash and bug data?" is asked once, by the game or by Mod Forge ([Report] ShareAsked in the same file).
    int32_t (*share_asked)(void);                              // 1 = asked or answered before, by either; reads the file
    int32_t (*share_ask)(void);                                // call as the question appears: 1 = noted, ask; 0 = do not ask
    void (*reports_open)(void);                                // the public list of reports, in the player's browser
    // ---- append below, bump N3_REPORTS_VERSION ----
} N3ReportsApi;
N3_SVC_ASSERT_HDR(N3ReportsApi);
#endif
