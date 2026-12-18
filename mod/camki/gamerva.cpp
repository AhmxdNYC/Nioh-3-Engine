// gamerva.cpp - Grva() pattern lookup for this mod: its own table (rvas_gen.h, from rvas.json) + the shared resolver.
// CamKiProbe yields after each pattern scan (#77, kept from its former own copy).
#define GAMERVA_YIELD_PER_SCAN
#define GAMERVA_MOD_NAME "CamKiProbe"  // #159253: Verify()'s Report line names this mod
#include "rvas_gen.h"
#include "../shared/gamerva_impl.h"
