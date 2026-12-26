// reset_abi.h - "reset to defaults" for every mod, service "reset" v1. C and C++. No code that runs.
// The Menu tool (Mods\Tools\Menu) publishes it: the same rows, words, question and refusal in every mod's menu. "Reset this page" does it at once, "Reset this mod"
// asks first and says how many settings differ, "Reset all mods" is the menu's own row (Mod Menu page).
// The rows of a manifest.ini need nothing: the tool knows their defaults and writes them. A mod with settings of its own adds an owner once: it counts what is not at
// its default and sets it back, in its own ini, with its own setters. No service (tool missing or older): no such rows, and the mod says so once in its log
// (common/reset_client.h).
// SETTINGS ONLY. An owner never touches saves, best scores, recorded trials and ghosts, share codes, lists the player made, installed outfits, which mods are on, the
// save protection, or hotkeys (those are on the Hotkeys page).
// Any thread, no lock of the tool is held while it calls an owner. differ() and reset() can come from the menu's thread while the mod's own page is drawn elsewhere.
#ifndef N3_RESET_ABI_H
#define N3_RESET_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_RESET_SVC "reset"
#define N3_RESET_VERSION 1

enum { N3RESET_F_HARMLESS = 1 };  // these settings cannot change a run or a fight (a HUD, a camera look): they may be reset during one

typedef struct N3ResetOwner {     // copied by add(); the texts and functions stay the mod's
    uint32_t size;
    uint32_t flags;               // N3RESET_F_*
    const char* mod;              // [Mod] Name of the manifest; settings several mods share have a name of their own ("FightOptions"), added by each of them, counted once
    const char* name;             // what the player reads: "Soul Cores"
    const char* keeps;            // one sentence about what stays ("Your scores stay."), NULL = nothing to say
    int32_t (*differ)(int32_t page);  // how many settings are not at their default, -1 = this page has none to reset. page: the mod's own number, 0 = all of them
    int32_t (*reset)(int32_t page);   // sets them back; how many could not be
    const char* (*busy)(void);    // one sentence why not now, NULL = it may. The function may be NULL
} N3ResetOwner;

enum { N3RESET_PAGE = 0, N3RESET_MOD = 1, N3RESET_ALL = 2 };                                  // text(): of which row
enum { N3RESET_LABEL = 0, N3RESET_VALUE = 1, N3RESET_HELP = 2 };                              // text(): which one
enum { N3RESET_DONE = 1, N3RESET_SAME = 2, N3RESET_ASK = 3, N3RESET_REFUSED = 4, N3RESET_PART = 5 };  // press(): PART = done, but some could not be saved

typedef struct N3ResetApi {
    N3SvcHeader hdr;              // N3_SVC_HDR(N3ResetApi, N3_RESET_VERSION)
    int32_t (*add)(const N3ResetOwner* owner);  // its number (> 0), 0 = refused. The same mod again: replaces it
    // The player pressed A. page > 0: that page, at once. page 0: the whole mod with its manifest rows, the first press only asks. say = what to tell the player.
    int32_t (*press)(int32_t id, int32_t page, char* say, int32_t sayN);
    const char* (*text)(int32_t row, int32_t part);
    // ---- append below, bump N3_RESET_VERSION ----
} N3ResetApi;
N3_SVC_ASSERT_HDR(N3ResetApi);

#endif
