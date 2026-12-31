// reports_client.h - a module's side of the Reports tool (service "reports", shared/abi/reports_abi.h), compiled into each module that
// uses it. Reports owns crash capture, the report text, every upload and the Share data setting. Modules hand it facts (log lines,
// state); the menu also gives it the input ring and draws the Report box and the Share data row. Without the tool every call here does
// nothing.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace reports {

enum class State : int { Idle = 0, Sending = 1, Sent = 2, Failed = 3 };  // N3RP_*

// What the Report box says when the tool is not there.
constexpr const char* kMissing = "Needs the Reports tool, which is not installed or did not start.";

bool Ready();

// ---- facts ----
// The menu only, once: its input ring. tail writes the newest maxN steps as JSON objects, oldest first, and returns the bytes. true when
// done; call again until then. It is handed over here because this file is in several DLLs, and only the menu has the ring.
bool RegisterInput(int (*tail)(char* dst, int cap, int maxN));
void NoteLog(const char* mod, const char* line);  // mod = who says it ("EngineFix")
void SetState(const char* key, const char* value);  // key 24, value 96 characters
void SetStateF(const char* key, const char* fmt, ...);
void NoteInput(const char* dev, const char* what);  // a menu step ("pad" / "key", "up" ...); never typed text
size_t GpuRemovedText(char* out, size_t cap);       // why the game's device is gone; 0 and "" = nothing known

// ---- Report box ----
bool Snapshot(char* path, unsigned cap);  // up to 3 s
// anchorMs = how long ago game time last ran (0 = it runs now). false: msg says why.
bool Send(const char* text, const char* via, uint64_t anchorMs, char* msg, size_t cap);
State Status(char* msg, size_t cap);
void ClearStatus();
const char* Url();  // "" without the tool
bool CopyUrl();
void OpenUrl();
void OpenFolder(const char* report);
std::string SentLog();  // one line per report this player sent, newest last

// ---- Share data ----
bool ShareData();  // false without the tool: nothing can be sent then
void SetShareData(bool on);
// The question "Share crash and bug data?", asked once by the game or by Mod Forge.
constexpr const char* kPublicList = "github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/issues";  // = N3_REPORTS_PUBLIC
bool ShareAsked();   // true without the tool: nothing to ask about
bool AskShare();     // as it appears; false = do not show it (the file cannot keep that it was asked)
void OpenReports();  // the public list of reports, in the player's browser

}  // namespace reports
