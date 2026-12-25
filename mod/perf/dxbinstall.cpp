// dxbinstall.cpp - see ../shared/ef/dxbinstall.h. dllmain reads the settings (dxb::Init) before the game code is decrypted.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/ef/dxbinstall.h"
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"
#include "dxb_pack.h"

namespace dxbinstall {
namespace {

// #anybuild: DXB on the known build and on another one whose dxb_pack.cpp addresses are all found by pattern (every hook site is
// still signature-checked by dxb_pack before it is written). Game 2.02 has the same functions with the same distances.
const char* const kAnyBuildDxb[] = {"dxb_pack.cpp", nullptr};
void Install(const ef::InstallCtx& c) {
    const char* why = nullptr;
    if (gamerva::LayoutOk((uintptr_t)c.base, c.known, kAnyBuildDxb, nullptr, 0, &why)) {
        if (!c.known) c.log("DXB: other game build - game addresses found by pattern");
        dxb::Apply(c.base, 0);
    } else {
        c.log("DXB: not installed on this game build - %s", why);
    }
}
void Tick(unsigned sec) {
    if (sec % 30 == 0) dxb::LogStats();
}

}  // namespace

const ef::Feature kDXB = {"DXB", nullptr, &Install, &Tick};

}  // namespace dxbinstall
