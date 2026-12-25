// slp_game.h - what the two parts that change the game's code (startskip.cpp, shortdeath.cpp) get at the start.
#pragma once
#include <cstdint>

namespace slpgame {

struct Game {
    void (*log)(const char* fmt, ...) = nullptr;
    uintptr_t base = 0;  // Nioh3.exe
    bool known = false;  // the game version the addresses are written for (gamerva.h)
};

}  // namespace slpgame
