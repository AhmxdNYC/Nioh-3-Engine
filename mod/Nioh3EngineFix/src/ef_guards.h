// ef_guards.h - the crash guards and input fixes that are complete on their own, started in order after the patches are in.
#pragma once
#include "ef_start.h"

namespace efguards {
// The two guards for the pad maps. The game reads and rebuilds these maps while it is still starting, so these guards go in as soon as the
// game's code is readable, before the wait for the plugins and before the patches (GitHub #377: the game closed 15 s into a slow start).
void StartPads(const efstart::Ctx& c);
void Start(const efstart::Ctx& c);  // all the others
}
