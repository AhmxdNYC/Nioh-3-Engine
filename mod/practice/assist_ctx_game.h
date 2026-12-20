// assist_ctx_game.h - Training publishes the player's assists as Core ctx keys (shared/assist_ctx.h), so no other mod looks Training up
// (rules 3 / 13). Every N3_ASSIST_REFRESH_MS from PstTick. No Core (an old Core.dll) = nothing published = readers see no assist.
// Included once from training_field.h after practice_freeze_game.h (Nioh3Training_PracticeFreeze, Nioh3Training_GetPlayerCantDie, g_pst).
#include "../n3engine/src/core_api.h"
#include "../shared/assist_ctx.h"
static const Nioh3CoreApi* AcCore(void) {
    static const Nioh3CoreApi* core;
    if (!core) {
        HMODULE m = GetModuleHandleW(L"Core.dll");
        Nioh3Core_GetApi_t get = m ? (Nioh3Core_GetApi_t)(void*)GetProcAddress(m, "Nioh3Core_GetApi") : NULL;
        const Nioh3CoreApi* c = get ? get(4) : NULL;
        if (NIOH3_CORE_HAS_V4(c)) core = c;
    }
    return core;
}
static void AssistCtxTick(void) {
    static ULONGLONG last;
    const ULONGLONG now = GetTickCount64();
    if (last && now - last < N3_ASSIST_REFRESH_MS) return;
    last = now;
    const Nioh3CoreApi* c = AcCore();
    if (!c) return;
    static const int ids[] = N3_ASSIST_PS_IDS;
    char key[48];
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
        snprintf(key, sizeof key, N3_ASSIST_PS_FMT, ids[i]);
        c->ctx_set(key, Nioh3Training_PracticeStatGet(ids[i]));
    }
    c->ctx_set(N3_ASSIST_SOULCORE_DMG, Nioh3Training_PracticeStatGet(PS_SOUL_DMG));  // S25: Soul Cores reads it (no Training lookup)
    c->ctx_set(N3_ASSIST_CANT_DIE, Nioh3Training_GetPlayerCantDie());
    c->ctx_set(N3_ASSIST_FREEZE, Nioh3Training_PracticeFreeze(3));
    c->ctx_set(N3_ASSIST_BEAT, (int64_t)now);  // last: a reader that sees this beat sees the values above
}
