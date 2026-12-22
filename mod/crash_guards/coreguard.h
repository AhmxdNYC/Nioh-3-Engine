// coreguard.h - CoreGuard (GitHub #307 / #308): a soul core item that has no row in the game's soul core table.
//
// The game finds a soul core's data in two steps (3.00.01 +316B1C): item id -> item row, then the item row's +180h key -> soul
// core row. The result is null when the soul core table has no such key, and most callers test for that. The shrine's soul core
// list (+2053FB0) does not: it reads [null+0Ch] at +20540A4 as soon as the inventory holds such a core. #307 was item 6DB5, a
// placeholder core the game marks as a dummy. How that core got into the save is NOT proven.
//
// Four unchecked reads sit next to a branch the game already takes for "not a soul core" / "no item". A null row now takes that
// same branch, whose target is decoded from the matched game bytes:
//   list    +20540A4  the list skips the item, exactly like an item that is not a soul core (the crash)
//   confirm +1FF6E8F  the selected core on the enhance confirm: the game's own "no item" sound and return
//   level   +2077CDC  the selected core's level panel: the game's own "no item" return
//   detail  +205EFBC  the selected core's detail panel: the game's own "no item" ending
// A core that has a row runs the original instructions. Nothing in the save or the inventory is changed
// or deleted.
//
// Every site is found by byte pattern on any build. A pattern that is missing or not unique leaves that site alone and logs it.
#pragma once
#include <cstdint>

namespace coreguard {

using LogFn = void (*)(const char* fmt, ...);

enum { kList = 0, kConfirm, kLevel, kDetail, kNumSites };

struct SiteInfo {
    uint8_t* at = nullptr;    // the read of the row, replaced by a jump (null = not installed)
    uint8_t* cont = nullptr;  // the instruction after the replaced ones
    uint8_t* skip = nullptr;  // the game's own branch target
};

// base: the image base; call once the game code is decrypted. Returns the number of sites installed.
int Start(uintptr_t base, LogFn log);
const SiteInfo& Site(int i);  // tests
long Skipped();               // null rows skipped since start

}  // namespace coreguard
