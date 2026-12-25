// ct_foe.h - after a mistake the enemies near him go back to where they stood when the try began, too (ct_back.h). Their health stays as it is.
// The move is the one Training's "Reset boss position" uses: the game's own warp for characters that are not the player, the saved rotation, and the end of what they do.
// The game's thread only. Needs common/game_readers.h + boss_spawn.h (the list of characters, their side and health).
#pragma once
#define CT_FOES 8
#define CT_FOE_NEAR 3000.f   // cm
#define CT_FOE_MOVED 30.f    // less than this: he stands where he stood
struct CtFoe { uint64_t a; uint32_t id[2]; float p[3], m[16]; };
static struct { CtFoe f[CT_FOES]; int n; bool can; } g_foes;
#ifndef CT_FOE_PUT
static void CtFoeWarm() { g_foes.can = Grva(0x669AB8) && Grva(0x66C330) && Grva(0x4745348); }
static void CtFoePut(uint64_t a, uint64_t ctrl, const float* p3, const float* m) {
    alignas(16) float p[4] = {p3[0], p3[1], p3[2], 1.f};
    ((void (*)(uint64_t, const float*, int))GrFn(0x669AB8))(a, p, 0);
    memcpy((void*)(a + 0x120), m, 64);
    ((void (*)(uint64_t, int))GrFn(0x66C330))(ctrl, 0);
}
#else
static void CtFoeWarm() { g_foes.can = true; }
#define CtFoePut CT_FOE_PUT
#endif
static __attribute__((noinline)) void CtFoesSee(uint64_t pl) {  // step 1 is done: who is there, and where
    g_foes.n = 0;
    if (!g_foes.can || !pl) return;
    __try {
        uint64_t cur[1024]; const int n = Actors(cur, 1024), side = ActorTeam(pl);
        const float* const p = (const float*)(pl + 0x110);
        for (int i = 0; i < n && g_foes.n < CT_FOES; ++i) {
            uint64_t hp = 0, top = 0;
            if (cur[i] == pl || ActorTeam(cur[i]) == side || !ActorHp(cur[i], &hp, &top) || !hp) continue;
            const float* const e = (const float*)(cur[i] + 0x110); const float x = p[0] - e[0], y = p[1] - e[1], z = p[2] - e[2];
            if (!(x * x + y * y + z * z < CT_FOE_NEAR * CT_FOE_NEAR)) continue;
            CtFoe& f = g_foes.f[g_foes.n];
            f.a = cur[i]; memcpy(f.id, (const void*)f.a, 8); memcpy(f.p, e, 12); memcpy(f.m, (const void*)(f.a + 0x120), 64);
            ++g_foes.n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_foes.n = 0; }
}
static __attribute__((noinline)) void CtFoesBack(uint64_t pl) {
    if (!g_foes.can || !g_foes.n || !pl) return;
    int moved = 0, gone = 0;
    __try {
        uint64_t cur[1024]; const int n = Actors(cur, 1024), side = ActorTeam(pl);
        for (int k = 0; k < g_foes.n; ++k) {
            const CtFoe& f = g_foes.f[k]; uint64_t hp = 0, top = 0, comp = 0, ctrl = 0; bool in = false;
            for (int i = 0; i < n && !in; ++i) in = cur[i] == f.a;
            if (!in || memcmp(f.id, (const void*)f.a, 8) || ActorTeam(f.a) == side || !ActorHp(f.a, &hp, &top) || !hp || !Rd64(f.a + 0x3B0, &comp) || !comp || !Rd64(comp + 8, &ctrl) || !ctrl) { ++gone; continue; }
            CtPose was = {f.p[0], f.p[1], f.p[2], 0}, is = {}; memcpy(&is, (const void*)(f.a + 0x110), 12);
            const float x = was.x - is.x, y = was.y - is.y, z = was.z - is.z;
            if (x * x + y * y + z * z < CT_FOE_MOVED * CT_FOE_MOVED) continue;
            if (CtBackFits(&was, &is)) { ++gone; continue; }  // something else moved him
            CtFoePut(f.a, ctrl, f.p, f.m); ++moved;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_foes.can = false; Log("enemies are not put back any more: it failed (%08lX)", GetExceptionCode()); return; }
    static int lines;
    if (lines++ < 300) Log("enemies: %d were there, %d put back, %d dead, gone or too far", g_foes.n, moved, gone);
}
