// latelog.h - [Profiler] LateLog: the lines that say why models come late ("Pages:", "OpenFiles:", "PropOrder:",
// "PropPlaces:", "PropSteps:").
// 1 (shipped) = a line only for 30 s in which something came late, 2 = every 30 s, 0 = none. A key of its own: installs from before it
// have OpenFileLog = 0 and PropLog = 0 in their file, which nobody chose, so those two stay "always this line" switches.
#pragma once
#include <windows.h>
#include "ioctx.h"
#include "../shared/gamerva.h"

namespace latelog {
inline int g_mode = -1;
inline int Mode(const ioctx::Ctx& io) {
    if (g_mode < 0) g_mode = io.iniPath ? (int)GetPrivateProfileIntW(L"Profiler", L"LateLog", 1, io.iniPath) : 0;
    return g_mode;
}
inline bool On(const ioctx::Ctx& io) { return Mode(io) != 0; }
inline bool Full() { return g_mode == 2; }
// Game before 3.00.01 (2.02): PageLoad, NearFirst, PropPlaces, OpenFileLimit and these lines know only the newer game. streaming.cpp says it once for all.
inline bool OldGame(const ioctx::Ctx& io) { return !io.knownBuild && !gamerva::IsDlc2(); }
}  // namespace latelog
