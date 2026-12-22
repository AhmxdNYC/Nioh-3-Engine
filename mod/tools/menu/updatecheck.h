#pragma once
#include <cstddef>
#include <string>
#include "updatecheck_core.h"
// The update notice of the menu, the website / updater row and the Mod Forge start. It needs nothing from the DLL it is built into but
// what is handed in: the ini with [Update], the installed version, how a request is made, and the note about the game's version.
namespace updatecheck {
inline constexpr wchar_t kDefaultUrl[] = L"https://nioh3-mod-feedback.vercel.app/version.json";  // [Update] Url
// One GET: url -> body (capacity bytes with the end 0, *length without it). false = no answer; nothing is shown then. Runs on the
// check's own thread.
using Transport = bool (*)(const wchar_t* url, char* body, size_t capacity, size_t* length);
// updatecheck_https.cpp: WinHTTP, https addresses only, no redirects, cookies or identifiers. The only code here that can reach a network.
bool HttpsGet(const wchar_t* url, char* body, size_t capacity, size_t* length);
// Call once on the stats worker before its first Tick; configuration is immutable thereafter.
void Configure(const wchar_t* iniPath);
// Launch Nioh3ModForge.exe --check-update-prompt once at game boot when [Update] LaunchModForge=1 (default ON).
void LaunchModForgeOnce();
// Tick is called by the existing stats worker; it schedules at most one background request.
void Tick(const char* installedVersion, Transport get);  // get null = no request
// Menu reads a small immutable snapshot; no network, allocations or waits on HTTP here.
void OpenPage(); // fixed website + module-folder updater selection, asynchronous shell launches
bool RunningUnderWine();
bool CopyFolderNotice(char* dst, size_t capacity, bool focused);
bool CopyNotice(char* dst, size_t capacity);
// The note about the game's version, shown in the menu corner while no mod update is pending. "" or null = none. Any thread; copied.
void SetGameNote(const char* text);
}
