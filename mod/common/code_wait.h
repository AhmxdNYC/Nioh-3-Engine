// code_wait.h - the wait for unpacked game code of the mods on common/gamerva.h (shared/code_ready.h has the rule and the loop).
// GrInit first (it also sets the log), GrVerify after it: from then on a miss is final. Blocks for up to a minute: on a thread of the
// mod's own only, never on the game's or in a service call.
#pragma once
#include "gamerva.h"
#include "../shared/code_ready.h"

static int GrCwFind(void* ctx, const char* pattern) {
    GrPat p;
    const uint8_t* hit = 0;
    (void)ctx;
    return GrParse(pattern, &p) && GrScan(&p, &hit) == 1;
}
static uint32_t GrCwNow(void* ctx) { (void)ctx; return (uint32_t)GetTickCount(); }
static void GrCwPause(void* ctx, uint32_t ms) { (void)ctx; Sleep(ms); }
// Logs one line for the mod `who`. Returns why an address may still be missing; null = the code is unpacked.
static const char* GrWaitCode(const char* who) {
    const DWORD t0 = GetTickCount();
    const int found = N3CrWait(GrCwFind, GrCwNow, GrCwPause, 0, N3CR_GIVE_UP_MS);
    const unsigned long ms = GetTickCount() - t0;
    const char* why = N3CrWhy(found);
    if (g_gr_log && !why) g_gr_log("%s: code decrypted after %lu ms", who, ms);
    if (g_gr_log && why)
        g_gr_log("%s: code did not reach the expected state within %lu ms (%d of %d check spots found: %s) - starting anyway", who, ms, found, N3CR_SPOTS, why);
    return why;
}
