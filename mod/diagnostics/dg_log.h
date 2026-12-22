// dg_log.h - where Diagnostics' lines go. With EngineFix running: its log, as always (player reports carry that file). On its own:
// Nioh3Diagnostics.log next to this DLL. Lines written before it is clear which one it is are kept and written then. dg_log.cpp.
#pragma once

namespace dg {

void LogInit(const wchar_t* ownLogPath);  // Nioh3Mod_Init, first
void Log(const char* fmt, ...);           // any thread
void LogMissing(const char* line);        // a Tool is not there: the line above, and the same in Nioh3Engine.log under this mod's name
void LogFlush();                          // polled at start: writes the kept lines once someone feeds, without waiting for the next Log
void LogAlone();                          // nobody feeds: from now on the own file

}  // namespace dg
