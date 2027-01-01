// saves_abi.h - what the Saves mod (mod/saves, Nioh3Saves.dll) tells the menu host besides its page ("page.Saves", pages_abi.h).
// Core ctx keys, no table. Absent (Saves off, missing or older) = 0 = no Saves tab.
//   N3CTX_SAVES_PAGE  1 while the Saves tab belongs on the tab strip: always while the mod is on. 0 while it is off. Until 3.0.2 it
//                     was 1 only at the idle title; the page itself says now that the saves are managed there.
// Closing the mod menu before the title reload goes through the page (N3PG_F_CLOSE_REQ in its snapshot), not through a key.
#ifndef N3_SAVES_ABI_H
#define N3_SAVES_ABI_H

#define N3_SAVES_CTX_VERSION 1
#define N3CTX_SAVES_PAGE "saves.page"

#endif
