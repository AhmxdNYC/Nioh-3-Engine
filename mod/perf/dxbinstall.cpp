// dxbinstall.cpp - see ../shared/ef/dxbinstall.h. dllmain reads the settings (dxb::Init) before the game code is decrypted.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/ef/dxbinstall.h"
#include "../shared/gamerva.h"
#include "dxb_pack.h"

namespace dxbinstall {
namespace {

// #anybuild: DXB on the known build and on another DLC2 build whose dxb_pack.cpp addresses are all found by pattern (every
// hook site is still signature-checked by dxb_pack before it is written)
void Install(const ef::InstallCtx& c) {
    uint32_t miss = 0;
    int nMiss = 0;
    if (gamerva::SitesOk(c.known, "dxb_pack.cpp", &miss, &nMiss)) {
        if (!c.known) c.log("DXB: other game build - game addresses found by pattern");
        dxb::Apply(c.base, 0);
    } else {
        c.log("DXB: not installed on this game build - %s", gamerva::SitesWhy(c.known, miss, nMiss));
    }
}
void Tick(unsigned sec) {
    if (sec % 30 == 0) dxb::LogStats();
}

}  // namespace

const ef::Feature kDXB = {"DXB", nullptr, &Install, &Tick};

}  // namespace dxbinstall
