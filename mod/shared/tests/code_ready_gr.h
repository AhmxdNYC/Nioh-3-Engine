// code_ready_gr.h - like code_ready_body.h, for a mod on common/gamerva.h: its worker's real start (from the first line to GrVerify,
// cut out of its source by _code_ready.py into wait_decrypted.inc). After GrVerify a miss is final. The including test has
// code_ready_image.h, common/gamerva.h and the mod's helpers, and defines kOld (the two addresses older versions waited for) and
// kNeed (the addresses that must be found), v2.02 RVAs.
static void StartMod() {
    void* const p = nullptr;  // the thread's argument
    (void)p;
#include "wait_decrypted.inc"
    ;  // the lines can end with an if
}

static const char* PatternOf(uint32_t rva) {
    const int i = GrIndex(rva);
    if (i >= 0) return k_grdefs[i].pattern;
    std::printf("FAIL: %X is not in the table\n", rva);
    std::exit(1);
}
static int Needed() { return (int)(sizeof kNeed / sizeof kNeed[0]); }
static void PlantNeeds() {  // the order of the real code: first spot, what older versions waited for, the needed ones, last spot
    for (int i = 0; i < 2; ++i) Plant(0x40123 + 0x20000 * i, PatternOf(kOld[i]));
#ifdef PLANTED_OLD
    Plant(0x228123, PatternOf(kNeed[0]));
#else
    for (int i = 0; i < Needed(); ++i) Plant(0x228123 + 0x10000 * i, PatternOf(kNeed[i]));
#endif
}
#ifndef FORGET
#define FORGET ((void)0)  // the mod's own state from the last case
#endif
static void Start() {
    FORGET;
    for (auto& c : g_gr_cache) c = 0;
    for (auto& c : g_gr_miss) c = 0;
    g_gr_settled = 0;
    g_gr_sample_id = 0;
    GrInit(g_base, Log);
    StartMod();
}
static int Found() {
    Advance(5000);  // a miss is final, however much is unpacked later
#ifdef FOUND_BY_MOD  // a mod that never calls GrVerify: what it took from its own lookups
    return FOUND_BY_MOD;
#else
    int have = 0;
    for (uint32_t r : kNeed) have += Grva(r) != 0;
    return have;
#endif
}
static void CheckMod(const char* what, const char* wantWhy) {  // the one line about the wait
    CHECK((g_log.find("code decrypted after ") != std::string::npos) == !wantWhy);
    CHECK(!wantWhy || g_log.find(wantWhy) != std::string::npos);
}
