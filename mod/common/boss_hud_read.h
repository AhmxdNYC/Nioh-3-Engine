// boss_hud_read.h - read-only boss HUD / mission readers shared by Training (and once the meter host, deleted in tools batch B;
// no Training loaded). Moved out of training_boss_mode.h (CharMgr, FindWrapper), training_crossworld.h (MsRead),
// training_native_entry.h (NativeEntryActor) and training_ki_break.h (the HUD part of KbCollect) unchanged.
// Needs B, Grva / GrFn / GrRd64, Rd64, PlayerChar, ActorByHandle, TrBossHudOff, and InSp (Training's own spawns; the host has none).
#ifndef N3_BOSS_HUD_READ_H
#define N3_BOSS_HUD_READ_H
static int InSp(uint64_t a);
static uint64_t CharMgr(void) { uint64_t cm = 0; GrRd64(Grva(0x45B9E40), &cm); return cm; }
static uint64_t FindWrapper(uint32_t id) { uint64_t cm = CharMgr(); return cm ? ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x135B78))(cm, id) : 0; }
static __attribute__((noinline)) int MsRead(uint32_t* mission, uint8_t* journey, uint32_t* mode) {  // mission state: +10 journey, +24 mode (XwStart), +28 running mission id (Boss Rematch Snap.ms28)
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    __try { *journey = *(uint8_t*)(ms + 0x10); *mode = *(uint32_t*)(ms + 0x24); *mission = *(uint32_t*)(ms + 0x28); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// Resolve only game-data roster placements in this mission, with exact wrapper identity.
// A catalogue's first placement need not be the branch the native script creates.
static __attribute__((noinline)) uint64_t NativeEntryActor(uint32_t placement, uint32_t chr) {
    uint64_t w = FindWrapper(placement), a = 0, rec = 0;
    __try {
        if (!w || !Rd64(w, &a) || !a || a == PlayerChar() || InSp(a) ||
            !Rd64(w + 0x18, &rec) || !rec || *(uint32_t*)rec != placement ||
            *(uint32_t*)(rec + 4) != chr || ActorByHandle(placement) != a) return 0;
        return a;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// 2026-12-19: the character id of a boss with no spawn record, from the actor itself. The game's own behaviour-tree setup
// (v3.00.02 0x156E00..0x156E1F, the caller of the 'purpose' function boss_tree.h hooks at 71F1B0) passes chr = [actor+0] (u32) >> 4,
// the id its resource lookup 21D2D4 takes; [actor+4] is the handle. Same id space as the spawn record's chr (rec+4) and the arena / roster
// chr (Nue 311642). Checked against the record on every recorded boss admit (log 'actor chr .. record ..'). 0 = unreadable / implausible.
static uint32_t NativeSlotActorChr(uint64_t actor) {
    uint32_t v = 0;
    if (!actor) return 0;
    __try { v = *(volatile uint32_t*)actor; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    v >>= 4;
    return v && v < 0x1000000u ? v : 0;
}
// Actors with a boss HP / Ki bar: gauge rows hud+0x3C0 (0x60 B each, +4 id -> FindWrapper), as BossGaugeRowsUpdate 1D21EF8 does.
static __attribute__((noinline)) int KbCollectHud(uint64_t* out, int max, uint32_t* who) {
    int n = 0; uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;
    if (GrRd64(Grva(0x45C84A8), &root) && root && Rd64(root + TrBossHudOff(), &hud) && hud && Rd64(hud + 0x3C0, &r0) && Rd64(hud + 0x3C8, &r1) && r0 && r1 > r0 && (r1 - r0) / 0x60 <= 8) {
        for (uint64_t r = r0; r < r1 && n < max; r += 0x60) {
            uint32_t slot = 0, id = 0; __try { slot = *(uint32_t*)r; id = *(uint32_t*)(r + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
            if (slot >= 3 || !id) continue;
            uint64_t w = FindWrapper(id), a = 0; if (!w || !Rd64(w, &a) || !a) continue;
            int dup = 0; for (int i = 0; i < n; ++i) if (out[i] == a) dup = 1; if (!dup) { if (who) who[n] = id; out[n++] = a; }
        }
    }
    return n;
}
#endif
