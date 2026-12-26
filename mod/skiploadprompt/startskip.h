// startskip.h - [General] SkipStartLogos: the company logos and notices at the game's start (docs/loading-ideas.md).
// The game plays a list of pictures, about 9.8 s, and loads nothing meanwhile. The list is emptied right after the game filled it, so
// the screen closes by the game's own "list is empty" path. If it is not closed 5 s later, it gets its list back and the call is
// put back too: the start goes on as without us. The shader screen after it is left alone (startskip_calc.h says why).
#pragma once
#include "slp_game.h"

namespace startskip {
void Start(const slpgame::Game& g);  // the switch is on; after gamerva::Verify and before the first logo
}
