// sc_gamerva.cpp - Grva() pattern lookup for Nioh3SoulCores' C++ side: its own table (sc_rvas_gen.h, from rvas.json) + the shared
// resolver (tools plan S25). The C side (soulcores.cpp, swap / names) keeps common/gamerva.h with Training's table.
#include "sc_rvas_gen.h"
#define GAMERVA_MOD_NAME "SoulCores"  // the "SoulCores game address +X" Report line names this mod
#include "../shared/gamerva_impl.h"
