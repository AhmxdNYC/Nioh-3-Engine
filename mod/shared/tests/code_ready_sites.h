// code_ready_sites.h - like code_ready_body.h, for a mod with a site table (its sites.cpp, compiled into the test) that is looked up
// once: its start code up to and with ResolveAll, cut out of its source by _code_ready.py into wait_decrypted.inc. The including test
// has code_ready_image.h, the mod's sites.cpp and helpers, and defines kOld (the three sites older versions waited for) and kNeed
// (the sites that must be found), by name.
#include "../gamerva.h"

namespace addon {
static void StartMod() {
#include "wait_decrypted.inc"
}
}  // namespace addon

static const sites::Def& DefOf(const char* name) {
    const int i = addon::SiteIndex(name);
    if (i >= 0) return sites::kDefs[i];
    std::printf("FAIL: no site %s\n", name);
    std::exit(1);
}
static int Needed() { return (int)(sizeof kNeed / sizeof kNeed[0]); }
static void PlantNeeds() {  // the order of the real code: first spot, what older versions waited for, the needed ones, last spot
    for (int i = 0; i < 3; ++i) Plant(0x40123 + 0x20000 * i, DefOf(kOld[i]).pattern);
    for (int i = 0; i < Needed(); ++i) Plant(0x228123 + 0x10000 * i, DefOf(kNeed[i]).pattern);
}
static void Start() {
    addon::g_exec.clear();
    for (auto& r : addon::g_res) r = {};
    addon::g_img.base = g_base;
    addon::g_img.end = g_base + kImg;
    addon::g_img.knownBuild = false;
    gamerva::g_missWhy = nullptr;
    addon::StartMod();
}
static int Found() {
    Advance(5000);  // a miss is final, however much is unpacked later
    int have = 0;
    for (const char* n : kNeed) have += addon::Site(n) != 0;
    return have;
}
static void CheckMod(const char* what, const char* wantWhy) {
    // one line about the wait; a site that is missing gives the same reason, or its own when the code was unpacked
    CHECK((g_log.find("code ready ") != std::string::npos) == !wantWhy);
    CHECK(!wantWhy || g_log.find(std::string("check spots found: ") + wantWhy) != std::string::npos);
    const char* why = nullptr;
    const bool all = addon::GroupOk(kGoneGroup, &why);  // a group the made-up image does not have
    CHECK(!all && why && !strncmp(why, "pattern not found: ", 19) && (wantWhy ? strstr(why, wantWhy) != nullptr : !strchr(why + 19, ' ')));
}
