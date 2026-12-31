// crashreport.h - crash report writer ([Debug] CrashReport, 1.7.x).
// When the game dies (unhandled exception, abort/terminate/invalid-parameter/purecall, or the engine's modal "Fatal error"
// dialog) a small text report is written in the engine root (never in a save folder; nothing in this file reads or writes save
// data): Nioh3EngineFix-crash-<date>-<time>.txt + Nioh3EngineFix-crash-latest.txt. It holds the exception code/address, the
// module+offset of every stack frame, registers, the build shas of the Nioh3*.asi files, the loaded module list, the mod's
// last published state (SetState) and the last log lines, so a player can send us one file.
//
// Safety: the unhandled-exception filter only signals a helper thread (own stack, so stack overflow works) and waits up to 8 s
// for it; the report is then written by that thread and the filter returns EXCEPTION_CONTINUE_SEARCH (stock crash behaviour is
// unchanged: Windows/Steam crash handling still runs). No vectored handler: first-chance (handled) faults never make a report.
//
// Ini ([Debug]): CrashReport = 1 (default; 0 = off, nothing installed), CrashDump = 0 (1 = also write a MiniDump .dmp beside the
// report), CrashTest = 0 (forced-crash hook for pc: 1 access violation, 2 stack overflow, 3 abort(), 4 fatal-error popup,
// 5 terminate (unhandled C++ exception), 6 invalid CRT parameter), CrashTestDelaySec = 30 (seconds after Start).
// ForceCrashTest = 1 is the same as CrashTest = 1. Every crash is also uploaded as JSON (crashupload.h, #64881).
#pragma once
#include <cstddef>
#include <cstdint>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/reports_abi.h"

namespace crashreport {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    const wchar_t* dir = nullptr;  // engine root (trailing backslash): the reports are written there
    const Nioh3CoreApi* core = nullptr;
    uintptr_t base = 0;          // Nioh3.exe image base
    bool knownBuild = false;
    const char* modVersion = "";  // of the suite (crash upload record)
};

void Start(const StartInfo& info);

// Mod state published for the report ("last mod state"). Cheap, lock-free, safe from any thread; key/value are truncated
// (key 24, value 96 chars); the same key overwrites its slot (max 32 keys).
void SetState(const char* key, const char* value);
void SetStateF(const char* key, const char* fmt, ...);

// The Report box (#38437): writes the same report as a crash, without a crash, to Nioh3EngineFix-report-<date>-<time>.txt
// + Nioh3EngineFix-report-latest.txt in the engine root. Blocks up to 3 s (not for a hot path). pathOut is UTF-8. False (path empty)
// when crash reports are off or the write failed.
bool Snapshot(char* pathOut, unsigned cap);
// A module that faulted while it was loaded: kept at once, written to Nioh3EngineFix-loadfault-<date>-<time>.txt by a thread of ours,
// listed in every report of this session. Never uploaded by itself.
bool LoadFault(const N3ReportFault* f);
// Another module's abort / terminate / invalid-parameter handler. False: off, or a crash is already being reported.
bool SubmitCrash(const N3ReportCrash* c);
const char* ReportUrl();
bool CopyReportUrl();      // URL to the clipboard (text)
void OpenReportUrl();      // ShellExecute "open"
void OpenReports();        // the public list of all reports
void OpenReportFolder(const char* path);  // Explorer selects the snapshot, or opens the report folder

// #192866: "-- heartbeat --" section (heartbeat::Text). previous = false: this session's ring (static data, crash-safe);
// true: the previous session's last lines (menu Report only).
void SetHeartbeatText(size_t (*fn)(char* out, size_t cap, bool previous));

// #171640: one or two report lines for a C++ throw (0xE06D7363): thrown type + bases, owning module, std::exception what().
// er = EXCEPTION_RECORD*. False when er is not a C++ throw. Exposed for crashreport_report_test.
bool CxxExceptionText(const void* er, char* out, size_t cap);

// GH #214: popup watcher test. hwnd = HWND. True (out = "title | first static text", UTF-8) only for a message box: a #32770
// dialog with at least one Button and no child other than Static/Button; line breaks become spaces. Folder/file pickers and other dialogs return false.
bool PopupLine(void* hwnd, char* out, size_t cap);
// The next message box of this process that is not in `seen` yet, and adds it. Every visible one is looked at, so a second box behind a
// reported one (or behind one of ours, shared/own_box.h) is found. The same text counts once.
struct PopupsSeen {
    static constexpr int kMax = 8;
    char line[kMax][400] = {};
    int next = 0;
};
bool NextPopup(PopupsSeen& seen, char* line, size_t cap);

// GH #234: the upload of a popup report carries the access violation the game caught in its own code (module+offset, registers,
// stack) when it is at most kPopupAvMaxAgeMs old at the time of the report. seq = AV captures stored (0 = none). Exposed for the test.
constexpr unsigned long kPopupAvMaxAgeMs = 15000;
bool PopupUsesGameAv(unsigned long nowTick, unsigned long avTick, long seq);

// 2.0.28 layers audit: a mod's version for the upload's module list from its report ctx key (shared/report_ctx.h, e.g.
// "report.tr.version"), from the copy ReportCtxThread keeps (no Core lock, no mod export). dotted: a * 10000 + b * 100 + c -> "a.b.c".
// False (out "") when the key is not one of ours or its owner's beat is stale.
bool ReportCtxVersion(const char* key, bool dotted, char* out, size_t cap);

// Feeds the last-log-lines ring. module = whose line it is.
void NoteLog(const char* module, const char* line);

}  // namespace crashreport
