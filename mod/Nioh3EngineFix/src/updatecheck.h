#pragma once
#include <cstddef>
#include <string>
#include "updatecheck_core.h"
namespace updatecheck {
// Call once on the stats worker before its first Tick; configuration is immutable thereafter.
void Configure(const wchar_t* iniPath);
// Launch Nioh3ModForge.exe --check-update-prompt once at game boot when [Update] LaunchModForge=1 (default ON).
void LaunchModForgeOnce();
// Tick is called by the existing stats worker; it schedules at most one background request.
void Tick(const char* installedVersion);
// Menu reads a small immutable snapshot; no network, allocations or waits on HTTP here.
void OpenPage(); // fixed website + module-folder updater selection, asynchronous shell launches
void OpenV3ReleasePage(); // v2.0.31 bridge: opens GitHub releases/latest via clean-env shellopen (Wine: in-game URL/folder notice)
bool RunningUnderWine();
bool CopyFolderNotice(char* dst, size_t capacity, bool focused);
bool CopyNotice(char* dst, size_t capacity);
// #330: the game exe is not the build the fixes target (older or newer Nioh 3). Shown in the menu corner note when no
// mod update is pending. stamp = the exe's TimeDateStamp; known = the newest build the fixes target.
void SetGameBuild(unsigned long stamp, unsigned long known, bool isKnownBuild);
const char* GameBuildNotice(unsigned long stamp, unsigned long known, bool isKnownBuild);
// #330: the same note once the features started: names only what still can't run (missing = comma list, "" = nothing)
std::string GameBuildNoticeMissing(unsigned long stamp, unsigned long known, bool isKnownBuild, const char* missing);
void SetGameBuildMissing(unsigned long stamp, unsigned long known, bool isKnownBuild, const char* missing);
}
