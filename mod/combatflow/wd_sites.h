// wd_sites.h - the places of the game's weapon display as byte patterns (no game address anywhere in this mod). Each must match exactly once.
// The ?? are branch targets and distances. Checked on the game dumps by tests/wd_patterns_test.py.
//
// The display is a widget with a layout of its own (widget + 140). Its function table: +8 makes the layout (group 7), +28 is its step for each
// frame: read the slot in hand, start the animations, ask +148 for the layer, then let the layout move and draw. Our part runs inside +148.
#ifndef WD_SITES_H
#define WD_SITES_H
// the function at +8: it makes group 7 by calling "add a group" (layout, number) and frees nothing itself: the layout frees every group it has
#define WD_SETUP "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8D 9F 40 01 00 00 BA 07 00 00 00 48 8B CB E8 ?? ?? ?? ?? 48 8D 8F D8 03 00 00 41 B9 0F 00 00 00 48 8B 41 08 45 33 C0 48 89 41 10 48 89 19 41 8D 51 F8 C6 41 20 00 E8 ?? ?? ?? ?? 48 8B 07 48 8B D3 48 8B CF FF 90 30 03 00 00 B0 01"
#define WD_SETUP_ADD 37      // in it: the call of "add a group"
// in the function at +28, up to its end
#define WD_STEP "74 ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B 17 48 8B CF 8A D8 FF 92 48 01 00 00 48 8D 8F 40 01 00 00 44 8A CB 44 8B C0 48 8B D6 E8 ?? ?? ?? ?? 48 8D 8F D8 03 00 00 E8 ?? ?? ?? ??"
#define WD_STEP_MAX 0x80     // the function begins at most this far before it
// where the slot in hand changes: animation 9 or A of the group, played to its end at once by the function it calls
#define WD_LIGHT "48 C7 44 24 30 09 00 00 00 45 84 D2 75 ?? 48 C7 44 24 30 0A 00 00 00 E8 ?? ?? ?? ??"
#define WD_LIGHT_CALL 23
#define WD_PLAY_END "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 40 48 8B FA 48 8B F1 4C 8B C1 48 8D 54 24 60 48 8B CF E8 ?? ?? ?? ?? 48 8B 5C 24 60 48 85 DB 74 ?? FF 43 08 48 8D 54 24 60 48 8D 4C 24 20 48 89 5C 24 60 E8 ?? ?? ?? ?? 48 8B D0 48 8B CE E8 ?? ?? ?? ?? FF 43 08"
#define WD_SLOT_SETUP 0x8    // in the function table
#define WD_SLOT_STEP 0x28
#define WD_SLOT_LAYER 0x148
#endif
