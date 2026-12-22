// stage_cells.h - the stage's loaded cells (one copy: Training's field arrive, the Trips tool's area hold, Boss Insert's ready gate).
// Needs StageMgr (game_readers.h), GrFn, Rd64. Game reads only, SEH-guarded; 0 on any fault.
#ifndef N3_STAGE_CELLS_H
#define N3_STAGE_CELLS_H
// the main cell id (stage+0x504), 0 = none
static __attribute__((unused)) uint32_t MainCellId(void) {
    uint64_t s = StageMgr(); int32_t c = -1; if (!s) return 0;
    __try { c = *(int32_t*)(s + 0x504); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return c > 0 ? (uint32_t)c : 0;
}
// 1 = cell id is loaded and has the collision mark '*' (entry+0xE8)
static __attribute__((unused)) int CellStarOf(uint32_t id) {
    uint64_t s = StageMgr(), n = 0; if (!id || !s) return 0;
    __try { n = *(uint64_t*)(s + 0x560); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    // StageLog walks sub+0x40 (stage+0x540). The count StageLog prints is sub+0x60 (stage+0x560).
    for (uint64_t i = 0; i < n && i < 256; ++i) {
        uint64_t e = 0;
        __try { e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
        if (!e || (*(uint32_t*)e >> 4) != id) continue;
        __try { return *(uint8_t*)(e + 0xE8) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }
    return 0;
}
// bridge 6047c: gate G8 = StageAreasObjectsReady 3B3A28(stage, force, area): for every loaded cell A = D3B9C(stage+0x540, i) with o = [A+0x30]:
// ready only if o+0x1F0 != 0, o+0x1EC == 0 and A+0x1C0 == 0. o+0x1EC counts the cell's placeables whose load is in flight (placeable +0x10D = 3:
// incremented in PlaceableCollisionUpdate D8E00 at D97E8/D9EC7 when the load is queued on the loader [475A420] (+0x1D8 list), decremented in 2007E4
// when it finishes). Placeable resources load through the TrySync step pool (3 threads, read-bound on the Ally), no per-frame budget in D8E00.
static __attribute__((noinline, unused)) int N3AreaObjPending(int* blocking, int* pending) {
    uint64_t s = StageMgr(), n = 0; *blocking = *pending = 0; if (!s || !Rd64(s + 0x560, &n)) return 0;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o; if (!a) continue;
            o = *(uint64_t*)(a + 0x30); if (!o) continue;
            int32_t c = *(int32_t*)(o + 0x1EC);
            if (!*(uint8_t*)(o + 0x1F0) || c || *(int32_t*)(a + 0x1C0)) { ++*blocking; if (c > 0) *pending += c; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
#endif
