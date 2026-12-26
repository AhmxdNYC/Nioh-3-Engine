// shortdeath.h - [General] ShortDeath: the fixed 2.0 s wait of the player's own defeat screen becomes 0.5 s. Off by default, not online.
#pragma once
#include "slp_game.h"

extern "C" {
void caveDeathWait();              // shortdeath.asm: in place of the game's compare with 120.0
extern float (*death_fn)(float);
}

namespace shortdeath {

void Start(const slpgame::Game& g);  // the switch is on; after gamerva::Verify
void Live(bool on);                  // the mod's own switch on the Mods page: off = the game's 2.0 s again
void Tick();                         // the log line of the last wait; not on the game's thread

}  // namespace shortdeath
