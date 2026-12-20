// fp_gamerva.cpp - Grva() pattern lookup for Nioh3FramePacing.dll: its own table (rvas_gen.h, from rvas.json by
// tools/gen_rvas.py) + the shared resolver (2.0.28: no EngineFix host table any more).
#include "rvas_gen.h"
#define GAMERVA_MOD_NAME "FramePacing"  // the "FramePacing game address +X" Report line names this mod
#include "../shared/gamerva_impl.h"
