// menu_host.h - what the overlay needs from the mod menu, as a table of functions the menu's side fills in (osd.h StartupInfo::menu).
// The overlay knows no menu source. Without a table there is no menu: the counter, the popup, the notices and the layers still work.
#pragma once
#include <cstdint>

namespace osd {

// Every function is set. All but disable, enabled and pause_reason are called in the Present tool's stages only (one at a time).
struct MenuHost {
    bool (*enabled)();                  // the player wants the menu: the game is hooked for it
    bool (*is_open)();
    void (*disable)(const char* why);   // it can not be drawn (any more): the player's input goes to the game
    void (*install_input)();            // the game is hooked
    void (*tick)();                     // once per frame of the game: input and switches
    float (*draw)(unsigned w, unsigned h);  // its quads through osd::DrawRect / DrawText; returns their text scale, 0 = nothing drawn
    const char* (*open_hint)();         // "F10 / Start x3"
    int (*pause_reason)();              // fgstate::Status::pauseReason (shared/fg_state_calc.h)
    bool (*hide_overlays)();            // the counter, the controller and the input display hide now: a menu is open and the player wants them gone then
    bool (*hide_layer)(int id);         // the same for a mod's image layer or card (osd/layers.h)
    // The frame that was just drawn, and what became of it when it was presented (result: the HRESULT of the game's Present). Every
    // presented call follows its drawn call; swapchain and generation say which one a cover was on.
    void (*cover_drawn)(uint64_t swapchain, uint64_t generation);
    void (*cover_presented)(uint64_t generation, int32_t result);
};

inline constexpr MenuHost kNoMenu = {
    [] { return false; },
    [] { return false; },
    [](const char*) {},
    [] {},
    [] {},
    [](unsigned, unsigned) { return 0.0f; },
    [] { return ""; },
    [] { return 0; },
    [] { return false; },
    [](int) { return false; },
    [](uint64_t, uint64_t) {},
    [](uint64_t, int32_t) {},
};

}  // namespace osd
