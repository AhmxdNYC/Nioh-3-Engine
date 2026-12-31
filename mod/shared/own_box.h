// own_box.h - the title of every Windows message box our own modules show. The crash reporter takes a message box in the game's
// process for the game's "Fatal error" box, except one with exactly this title. The game's own boxes are titled "Nioh 3".
#pragma once

namespace n3box {
constexpr wchar_t kTitle[] = L"Nioh 3 mods";
}
// how every "a file of ours is broken" box ends
#define N3BOX_REPAIR                                                                                                    \
    L"\n\nThe game itself and most fixes still work.\n\nTo repair it: close the game and install the mods again with " \
    L"Nioh3-Setup.exe or Mod Forge."
