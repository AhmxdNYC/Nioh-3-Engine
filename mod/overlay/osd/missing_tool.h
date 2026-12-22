// missing_tool.h - what the player is told when the Present tool is not there. Without it nothing hooks the game's Present, so no text
// can be drawn into the game: a Windows message box, once per start, at start-up before the game's window opens. Pure.
#pragma once
#include "../../shared/own_box.h"

namespace missing_tool {

struct In {
    bool old = false;        // the tool is there, but too old for this overlay
    bool menu = false, counter = false, popup = false;  // what the player has switched on
};
constexpr const wchar_t* kTitle = n3box::kTitle;  // the crash reporter leaves boxes with this title alone

// The text, or null = say nothing (nothing the player would miss).
inline const wchar_t* Text(const In& in) {
    if (!(in.menu || in.counter || in.popup)) return nullptr;
#define N3_REST                                                                                                              \
    L"\n\nThe game itself and most fixes still work.\n\nTo repair it: close the game and install the mods again with " \
    L"Nioh3-Setup.exe or Mod Forge."
    if (in.old)
        return L"The mod menu and the FPS counter cannot start.\n\nThis file is from an older version:\n"
               L"Mods\\Tools\\Present\\Nioh3Present.dll" N3_REST;
    return L"The mod menu and the FPS counter cannot start.\n\nThis file is missing or could not be loaded:\n"
           L"Mods\\Tools\\Present\\Nioh3Present.dll\n(Antivirus programs sometimes remove it.)" N3_REST;
#undef N3_REST
}

}  // namespace missing_tool
