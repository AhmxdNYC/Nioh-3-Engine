// screen.h - "a game screen is open" signal: a game menu, the equipment appearance screen, photo mode or the shrine (Pray)
// menu. While it holds, the camera hooks leave the game's own camera alone (camera.cpp).
#pragma once
#include <stdint.h>

void PollScreen(uint64_t base);  // worker tick; resolves the signal once the game code is readable
int ScreenHold(void);            // 1 = release the camera settings (debounced: on after 120 ms open, off after 150 ms closed)
