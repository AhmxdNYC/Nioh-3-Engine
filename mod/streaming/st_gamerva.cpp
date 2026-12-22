// st_gamerva.cpp - Grva() pattern lookup for Nioh3Streaming.dll: its own table (rvas_gen.h, from rvas.json by tools/gen_rvas.py)
// + the shared resolver, and the decrypt check over three of its own addresses (low, middle, high in the code).
#include "rvas_gen.h"
#define GAMERVA_MOD_NAME "Streaming"  // the "Streaming game address +X" Report line names this mod
#include "../shared/gamerva_impl.h"
#include "st_gamerva.h"

namespace stgame {

static bool CodeAt(uint32_t rva) {
    using namespace gamerva;
    const int i = Index(rva);
    if (i < 0) return false;
    if (!g_known) return ResolveOne(i) != 0;  // a scan; the result is not kept, so a miss in packed code costs nothing later
    Pat p;
    return Parse(rvas::kDefs[i].pattern, p) && MatchAt((const uint8_t*)(g_base + Expected(rvas::kDefs[i])), p);
}

int CodeSpots() {  // read_sites.h: the archive layer's read, a device read; readprobe.cpp: the read cache lookup
    int n = 0;
    for (const uint32_t rva : {0x31305Au, 0xBF9647u, 0x2F77A6Cu}) n += CodeAt(rva);
    return n;
}

}  // namespace stgame
