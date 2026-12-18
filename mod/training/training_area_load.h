// bridge 6047c: gate G8 = StageAreasObjectsReady 3B3A28(stage, force, area): for every loaded cell A = D3B9C(stage+0x540, i) with o = [A+0x30]:
// ready only if o+0x1F0 != 0, o+0x1EC == 0 and A+0x1C0 == 0. o+0x1EC counts the cell's placeables whose load is in flight (placeable +0x10D = 3:
// incremented in PlaceableCollisionUpdate D8E00 at D97E8/D9EC7 when the load is queued on the loader [475A420] (+0x1D8 list), decremented in 2007E4
// when it finishes). Placeable resources load through the TrySync step pool (3 threads, read-bound on the Ally), no per-frame budget in D8E00.
static __attribute__((noinline)) int AreaObjPending(int* blocking, int* pending) {
    uint64_t s = StageMgr(), n = 0; *blocking = *pending = 0; if (!s || !Rd64(s + 0x560, &n)) return 0;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))(B + Grva(0xD3B9C)))(s + 0x540, i), o; if (!a) continue;
            o = *(uint64_t*)(a + 0x30); if (!o) continue;
            int32_t c = *(int32_t*)(o + 0x1EC);
            if (!*(uint8_t*)(o + 0x1F0) || c || *(int32_t*)(a + 0x1C0)) { ++*blocking; if (c > 0) *pending += c; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}

