// crashupload.h - automatic crash upload (design notes/auto-report.md "crash" record).
//
// Every crash that crashreport.cpp catches (unhandled exception, abort, terminate, invalid parameter, purecall, engine fatal
// popup) is also written as one JSON record to Nioh3CrashReports\pending\ in the engine root and then posted, with no prompt,
// to [Report] CrashUrl (default https://nioh3-mod-feedback.vercel.app/api/crash). The crash path only builds the record from
// static buffers and writes the file; it then tries one send with a short budget (the process is dying anyway; crashreport's
// 8 s cap still bounds it). Whatever is left in pending\ is sent by a low-priority background thread on the next launch
// (StartDelayMs after start, then every 60 s while records remain). Sent records are deleted; a 4xx answer moves the record
// to Nioh3CrashReports\rejected\ so it is not retried forever. The game thread never waits.
//
// Record (design "crash" event + context): t, mod, ver, event "crash", id, fields {code, module, offset, game_stamp,
// game_size, reason}, stack (module+offset), game (exe name, stamp, image/file size, version), mods (every .asi: name, size,
// sha256 prefix, exported version), loaders (proxy DLLs present), os, uptime_s, test, last (the newest
// 32 timestamped log lines, #23), input (last 150 controller, hotkey, and mod-menu edges), log (the ring + tails of the other mod logs).
// Capped at 64 KB (log tails shrink first). No personal data: install id is 16 random bytes ([Report] InstallId, written once);
// every text goes through the scrub (scrub_calc.h) before the record touches the disk.
//
// Opt-in (1.8.41+): nothing is recorded for upload or sent unless the player turns on [Report] ShareData (menu 'Share data',
// default 0). While it is off, crashes write no record, unsent records are deleted at start, and no install id is created.
// Ini [Report]: ShareData = 0, CrashUpload = 1 (0 = never post even when sharing is on), CrashUrl = (empty = default endpoint),
// CrashBypass = (optional Vercel protection-bypass secret, preview tests only), InstallId = (written once).
// Forced test crash: [Debug] ForceCrashTest = 1 (same as CrashTest = 1, access violation) or CrashTest = 1..6; the record then
// carries "test": <mode>. Network: WinHTTP (works under Wine/Proton); any failure just leaves the record pending.
#pragma once
#include <cstddef>
#include <cstdint>
#include "../../../n3engine/src/core_api.h"  // first: n3svc.h gives N3SvcGet only after it
#include "../../../shared/abi/reports_abi.h"

struct _EXCEPTION_RECORD;
struct _CONTEXT;

namespace crashupload {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    const wchar_t* dir = nullptr;   // engine root (trailing backslash): the records go there
    uintptr_t base = 0;             // Nioh3.exe image base (TimeDateStamp / SizeOfImage)
    bool knownBuild = false;
    const char* modVersion = "";    // of the suite: records are filed under it
    int testMode = 0;               // [Debug] CrashTest value (recorded as "test")
};

// Reads the ini, loads/creates the install id, starts the info + pending sender threads. Never blocks.
void Start(const StartInfo& info);

// Crash path (crashreport's writer thread, own stack). Builds + stores one record, then tries one send within sendBudgetMs
// (0 = store only). logRing = the last-log-lines ring, oldest first. SEH-guarded: never throws or faults out.
struct RingLine { const char* module; const char* text; };
// Short facts for the next record (crash path, before OnCrash; at most 6, scrubbed by the caller): each is one "last" line.
void SetFacts(const char* const* lines, int n);
void OnCrash(const char* reason, const _EXCEPTION_RECORD* er, const _CONTEXT* ctx, const RingLine* logRing, int ringLines,
             unsigned sendBudgetMs);

// Test / harness hooks: send every pending record once now (returns records accepted), number pending, the pending
// folder, the install id, whether the info thread (os / game / mods) has finished.
int SendPendingNow();
int PendingCount();
const wchar_t* PendingDir();
const char* InstallId();
bool InfoReady();
// #97638 performance snapshot (perfsnap::Json): reports.cpp registers it; the crash record then carries "perf" and the player
// report reuses it through PerfJson. Unset (tests, or EngineFix without perfsnap) = no "perf" key. crashPath = static data only.
using PerfJsonFn = size_t (*)(char* out, size_t cap, bool crashPath);
void SetPerfJson(PerfJsonFn fn);
size_t PerfJson(char* out, size_t cap, bool crashPath);  // 0 and "" when unset
// Names, user folders, mail addresses and Steam ids out of any text. Static data only (crash path), after Start.
void ScrubText(const char* in, char* out, size_t cap);
bool TextWord(unsigned long long word);  // a word of a crash that is a piece of text: it is not written anywhere
// The newest input steps (JSON objects, oldest first), from whoever keeps them. InputTail: scrubbed, at most the newest maxN; their
// number, 0 = none or not usable.
void SetInputSource(N3RpWriteFn write, void* ctx);
int InputTail(char* out, size_t cap, int maxN, bool crashPath);
// Player opt-in ([Report] ShareData). SetShareData writes the ini, and on ON starts the sender; on OFF drops unsent records.
bool ShareData();
// A record WITH an exception was stored less than kFollowUpMs ago: a popup/abort report now is the same crash (one record), and
// crashreport must not hand it the game-caught AV either (GH #234 review #192567: that bypassed this follow-up rule).
constexpr unsigned long kFollowUpMs = 120000;
bool ExceptionRecordedRecently();
bool SetShareData(bool on);  // false = it counts now, but could not be written to the ini
// Mod Forge writes the same key while the game runs: takes over a value that changed in the ini. Looks at most every minMs.
void SyncShareData(unsigned minMs);
bool ShareAsked();  // the question was asked or answered before, here or in Mod Forge
bool AskShare();    // notes that it is asked now; false = already asked, or the ini cannot keep it: do not ask
// Shared report/crash identity. Creates [Report] InstallId once; no uploader thread.
const char* EnsureInstallId(const wchar_t* iniPath);

}  // namespace crashupload
