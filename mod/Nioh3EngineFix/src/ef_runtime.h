// ef_runtime.h - what Engine Fix needs before any fix runs: where its own files are, its log, and the one-copy check.
#pragma once
#include <windows.h>

#include <string>

namespace efrt {

void SetSelf(HMODULE self);  // DllMain, before anything else here
HMODULE Self();              // null until then

// This DLL's path with another extension: L".ini" and L".log" sit next to it.
std::wstring SelfPathWithExt(const wchar_t* ext);

// One line to the log file (once it is open), the Reports tool and a listening debugger.
// Tags, 2.0.28: "[HH:MM:SS.mmm] [enginefix][level][area] msg" (common/n3logtag.h; the area comes from the line's TAG word,
// default core; a call site can pin it with N3L_AREA / N3L_TAG in the format string).
void Log(const char* fmt, ...);
void SkipDebugString(bool skip);  // 1.7.45 [Debug] SkipDebugString: no OutputDebugStringA unless a debugger listens

// Opens Nioh3EngineFix.log and keeps the previous session's as -prev. Returns a line for the log when that needed a detour, else "".
std::string OpenLog();

// false = another copy of Engine Fix already runs in this process (e.g. both an ASI loader and Nioh3ModLoader present)
bool ClaimInstance();
bool AnyCopyRuns();  // some copy in this process has claimed it

}  // namespace efrt
