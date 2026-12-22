// ef_patch.h - Engine Fix's patch engine: finds the sites of patches.json, builds their new bytes and writes a group of them while
// the game's other threads are stopped. What a group does and when it is wanted is not decided here (ef_features.h, patches.json).
#pragma once
#include <cstdint>
#include <vector>

#include "patcher.h"
#include "patches_gen.h"

namespace efpatch {

// The running game, before anything else here. known = the build patches.json was made on (its addresses are used as they are).
void SetImage(uint8_t* base, size_t size, bool known);
bool Known();
bool InModule(uintptr_t a);
std::vector<patcher::Range> ExecRanges();

// #anybuild: a boot-time patches.json site (P12 / WC / AS0) on another DLC2 build, found by its pattern in the executable
// sections, scanned directly (never through the gamerva cache: the code may still be encrypted). 0 = not there yet (still
// encrypted: try again), 1 = found (*at = the site), 2 = not unique, -1 = no pattern. The caller still compares the original
// bytes before writing.
int BootSiteFind(const gen::Site* s, uint8_t** at);

bool Resolve(const gen::Site& s, const std::vector<patcher::Range>& ranges, bool known, patcher::Item& it);
bool DepsOk(const char* group);
// #194914: an address an experimental prep stores for its cave (jump / call / data slot). On a build other than v2.02 Grva() is 0
// when the rvas.json pattern is missing or not unique, and base + 0 is the PE header: the cave would jump into or read it.
// Not found -> log + Report line, the group stays off (prep returns false). On v2.02 out = base + rva, as before.
bool GameAddr(uint32_t rva, uint64_t& out, const char* group, const char* iniName = nullptr);

// The page within 2 GB of Nioh3.exe: ef::NearData at its start, then one jump per cave. nullptr = none (only in-place patches work).
uint8_t* MakeNearPage();

// Writes all sites of a group or none; logs either way.
bool ApplyGroup(const char* name, std::vector<patcher::Item*>& items);

}  // namespace efpatch
