// reportsend.h - player report from the menu Report box (bridge #64882, human #64860 / #64870; design notes/auto-report.md).
//
// The menu's Report row opens a text box (menu_reportbox.h). Send hands the typed note to this module, which on its own thread:
//   1. writes the existing report text (crashreport::Snapshot -> Nioh3EngineFix-report-latest.txt) and reads it back,
//   2. adds the newest log lines of our mods (where each keeps its log, and how many it asks for: Core's module table), what each one
//      could not find, the player log and the newest input steps (no typed characters),
//   3. scrubs every string (scrub_calc.h: account and PC name, the game folder, the name in any users, home or run/media folder, mail
//      addresses, Steam ids),
//   4. keeps a local copy in Nioh3Reports\report-<date>-<time>.json in the engine root (every report, sent or not),
//   5. POSTs it as JSON to [Report] ReportUrl (default <[Report] Url>/api/report) with WinHTTP (works under Wine/Proton).
// The game thread never waits. Body cap 256 KB (the snapshot and the log tails shrink first).
//
// Ini [Report]: ReportUrl = (empty = Url + /api/report), ReportBypass = (optional Vercel protection-bypass token, preview tests
// only; falls back to CrashBypass), InstallId = (shared with crashupload).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace reportsend {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    const wchar_t* dir = nullptr;  // engine root (trailing backslash): the reports and Nioh3Reports\ are there
    const char* modVersion = "";
};
void Start(const StartInfo& info);  // reads the ini and the install id; never blocks, starts nothing

enum class State : int { Idle = 0, Sending = 1, Sent = 2, Failed = 3 };
// Starts one send on a background thread. via = "keyboard" / "pad" / "steam". false when a send is already running or the
// text is empty (msg says why). The text is copied. anchorMs (with haveAnchor, GH #228/#238): how long ago game time last ran, 0 = it runs.
bool Send(const char* playerText, const char* via, bool haveAnchor, unsigned long long anchorMs, char* msg, size_t cap);
State Status(char* msg, size_t cap);  // last result line for the box ("Sent ...", "Not sent: ...")
void ClearStatus();
const char* Endpoint();

// Read-only text of this player's Nioh3Reports\reports.log (step 4 above appends to it), last 1 MiB (newest refs); empty when missing or
// before Start. The menu Patch notes tab uses it to mark releases that answer one of their reports (#150388).
std::string ReadOwnLog();

// ---- pure helpers (tests) ----
// #159253: the "skipped, pattern not found: <feature> (<ini key>)" lines (mod/shared/pattern_skip.h) as one section at the TOP of the
// report text (the 256 KB trim cuts the end first). Empty lines = snapshot unchanged.
std::string AttachPatternSkips(const std::string& snapshot, const std::string& lines);
// Lines of every *.skipped.txt in dirs written by this game process (pid header), in file-name order. Each module writes its own
// beside its DLL, so the Report box passes every module folder (side_logs_scan.h Folders); a folder listed twice counts once.
std::string ReadPatternSkips(const std::vector<std::wstring>& dirs, unsigned long pid);
std::string Scrub(const std::string& s);
void SetScrubNamesForTest(const char* user, const char* pc, const char* profile, const char* game = nullptr);
std::string JsonString(const std::string& s);  // quoted, escaped, ASCII only
std::string BuildBody(const std::string& id, const std::string& ver, const std::string& via, const std::string& text,
                      const std::string& snapshot, const std::string& eventsJson, int eventCount, const std::string& inputJson,
                      int inputCount, size_t cap, const std::string& perfJson = std::string());  // perf: perfsnap JSON or empty

}  // namespace reportsend
