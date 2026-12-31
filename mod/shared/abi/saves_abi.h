// saves_abi.h - what the Saves mod (mod/saves, Nioh3Saves.dll) tells the menu host besides its page ("page.Saves", pages_abi.h).
// Core ctx keys, no table. Absent (Saves off, missing or older) = 0 = no Saves tab.
//   N3CTX_SAVES_PAGE  1 while the Saves tab belongs on the tab strip: the game is at its idle title, or a save operation runs. 0
//                     otherwise. pages_abi.h cannot say "published, but not now", so the host reads this next to the provider table.
// Closing the mod menu before the title reload goes through the page (N3PG_F_CLOSE_REQ in its snapshot), not through a key.
#ifndef N3_SAVES_ABI_H
#define N3_SAVES_ABI_H

#define N3_SAVES_CTX_VERSION 1
#define N3CTX_SAVES_PAGE "saves.page"

#endif
