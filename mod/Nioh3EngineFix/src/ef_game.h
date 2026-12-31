// ef_game.h - which Nioh 3 this is, and what the menu's corner and the log say about its version.
#pragma once
#include <cstdint>

namespace efgame {

struct Game {
    uint8_t* base = nullptr;  // Nioh3.exe
    bool known = false;       // the known build
};
Game Identify();           // sets up the patch writer and the game addresses (gamerva) for it
void NoteWhatIsMissing();  // #330, another build: the note names only what still can't run (again later: some features start late)

}  // namespace efgame
