// Observe-only (no writes, no game calls except two getters): PICK line when a regular enemy's behaviour code (brain+0x1AA8) or its
// current action id changes. Gives the data to label the 0x1AA behaviour codes (AI_MAP.md section 14): code, previous code, the action
// the game ran, selector mode, form/phase, distance to the player and the non-zero weights of the move table (brain+0x8EC) at that moment.
// Enemies only (the player and bosses with a boss slot are skipped by the 0xAB84 / player checks of group_ai.h). [Debug] PickLog, default 1.
#pragma once
static int g_cfg_picklog = 1;
#define PK_SLOTS 48
static struct { uint64_t brain; int beh; uint32_t act; int seen; } g_pk[PK_SLOTS];
static int g_pk_next; static volatile LONG g_pk_lines; static DWORD g_pk_last;
static void PickLogTick(void) {
    if (!g_cfg_picklog) return;
    DWORD now = GetTickCount(); if (now - g_pk_last < 33) return; g_pk_last = now;
    if (g_pk_lines > 12000) return;
    uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t list = *(uint64_t*)((uint64_t (*)(void))(B + Grva(0x8C8C00)))();
    if (!list) return;
    int guard = 0;
    for (uint64_t node = *(uint64_t*)list; node != list && guard < 512; node = *(uint64_t*)node, ++guard) {
        uint64_t c = *(uint64_t*)(node + 0x10);
        if (!c || c == pl || *(int32_t*)(c + OFF_ENEMYFLAG) != -1) continue;
        uint64_t comp = 0, brain = 0, ctrl = 0;
        if (!Rd64(c + 0x3B0, &comp) || !comp || !Rd64(comp + 0x50, &brain) || !brain || (brain & 7) || brain < 0x10000) continue;
        if (!Rd64(comp + 8, &ctrl) || !ctrl) continue;
        int beh = *(volatile int*)(brain + OFF_BEH);
        uint32_t act = 0xFFFFFFFF;
        act = ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(ctrl);
        int i = 0; for (; i < PK_SLOTS && g_pk[i].brain != brain; ++i) {}
        if (i == PK_SLOTS) { i = g_pk_next; g_pk_next = (g_pk_next + 1) % PK_SLOTS; g_pk[i].brain = brain; g_pk[i].seen = 0; }
        const int changed = !g_pk[i].seen || g_pk[i].beh != beh || g_pk[i].act != act;
        const int pb = g_pk[i].seen ? g_pk[i].beh : -1; const uint32_t pa = g_pk[i].seen ? g_pk[i].act : 0xFFFFFFFF;
        g_pk[i].beh = beh; g_pk[i].act = act; g_pk[i].seen = 1;
        if (!changed) continue;
        char w[200]; int wn = 0, shown = 0; w[0] = 0;
        for (int k = 0; k < 0x1AA && shown < 8; ++k) {
            int v = *(volatile int*)(brain + OFF_WEIGHTS + (uint64_t)k * 4);
            if (v > 0) { wn += snprintf(w + wn, sizeof w - (size_t)wn, "%s%d:%d", shown ? " " : "", k, v); ++shown; if (wn > (int)sizeof w - 24) break; }
        }
        float d = GaDist2(c, pl); d = d > 0.f ? __builtin_sqrtf(d) : 0.f;
        if (InterlockedIncrement(&g_pk_lines) > 12000) return;
        Log("PICK chr %u %p beh %d<-%d act 0x%X<-0x%X mode %d form %d phase %d d %.0f ps %.0f w[%s]",
            AlActorChr(c, comp), (void*)c, beh, pb, act, pa, *(volatile int*)(brain + OFF_MODE), *(volatile int*)(brain + OFF_FORM), *(volatile int*)(brain + OFF_PHASE), d, PbPlayerSpeed(), w);
    }
}
