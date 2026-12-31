// assist_ctx_game.h - Training publishes the player's assists through the Bosses tool (v8, shared/abi/bosses_abi.h; Tool=1), so no
// mod looks another mod up or shares raw ctx keys (rules 3 / 13). Every N3_ASSIST_REFRESH_MS from PstTick.
// Included once from training_field.h after practice_freeze_game.h (Nioh3Training_PracticeFreeze, Nioh3Training_GetPlayerCantDie, g_pst).
#include "../n3engine/src/core_api.h"
#include "../shared/assist_ctx.h"
#include "../shared/abi/bosses_abi.h"
#include "../common/tool_bind.h"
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
    const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 8, N3_BOSSES_DLL);
    if (!b || !N3_SVC_HAS(b, N3BossesApi, assist_set) || !b->assist_set) return;
    N3BossAssist a;
    a.size = sizeof a;
    a.cant_die = Nioh3Training_GetPlayerCantDie();
    a.freeze = Nioh3Training_PracticeFreeze(3);
    for (int i = 0; i < N3_BOSSES_ASSIST_PS_MAX; ++i) a.ps[i] = -1;
    static const int ids[] = N3_ASSIST_PS_IDS;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; ++i)
        if (ids[i] >= 0 && ids[i] < N3_BOSSES_ASSIST_PS_MAX) a.ps[ids[i]] = Nioh3Training_PracticeStatGet(ids[i]);
    if (g_dmgx > 1) a.ps[PS_DMG_DEALT] = 100 * (int)g_dmgx;  // player/dmg_boost.h: records see it
    b->assist_set(&a);
}
