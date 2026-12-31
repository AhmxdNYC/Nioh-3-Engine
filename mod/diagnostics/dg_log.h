// dg_log.h - where Diagnostics' lines go. Nioh3Diagnostics.log next to this DLL always has the start line and each missing Tool. What it
// measures goes into EngineFix's log while that runs, as always (player reports carry that file), else into its own too. Lines written
// before it is clear which one it is are kept and written then. dg_log.cpp.
#pragma once

namespace dg {

void LogInit(const wchar_t* ownLogPath);  // Nioh3Mod_Init, first
void LogOwn(const char* fmt, ...);        // its own file only, at once: the start line
void Log(const char* fmt, ...);           // any thread
void LogMissing(const char* line);        // a Tool is not there: as Log, and at once in its own file and in Nioh3Engine.log under this mod's name
void LogFlush();                          // polled at start: writes the kept lines once someone feeds, without waiting for the next Log
void LogAlone();                          // nobody feeds: from now on the own file

}  // namespace dg
