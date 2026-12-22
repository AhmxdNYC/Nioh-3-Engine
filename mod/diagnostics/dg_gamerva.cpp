// dg_gamerva.cpp - Grva() pattern lookup for Nioh3Diagnostics.dll: its own table (rvas_gen.h, from rvas.json by
// tools/gen_rvas.py) + the shared resolver.
#include "rvas_gen.h"
#define GAMERVA_MOD_NAME "Diagnostics"  // the "Diagnostics game address +X" Report line names this mod
#include "../shared/gamerva_impl.h"
