// placed_object.h - where a placed object of the game stands now. The game places one object per {type, id}: asked again while the first one still
// stands, GadgetCreateFromRecord (7D39E8) does nothing and says nothing. So whoever places one must look where it really is.
// The game keeps a row for each: [[45B9E40]] + 48 -> +18 rows, +20 how many; a row = {type << 4 | 6, id, row pointer}. At +70 the row has what the object
// was made with (type +74, id +78, place +90), written only when one is really made. The same on 2.02 and 3.00.
// Needs game_readers.h (Rd64, GrRd64, Grva). Game thread.
#pragma once
static __attribute__((noinline)) int PlacedAt(uint32_t type, uint32_t id, float pos[4]) {  // 1 = it stands at pos, 0 = there is none, or not known
    uint64_t cm = 0, c0 = 0, m = 0, r = 0, n = 0;
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &m) || !m || !Rd64(m + 0x18, &r) || !r || !Rd64(m + 0x20, &n) || n > 100000) return 0;
    __try {
        for (uint64_t i = 0; i < n; ++i, r += 16) {
            if (*(const volatile uint32_t*)r != (type << 4 | 6u) || *(const volatile uint32_t*)(r + 4) != id) continue;
            const uint64_t w = *(const volatile uint64_t*)(r + 8);
            if (!w || *(const volatile uint32_t*)(w + 0x74) != type || *(const volatile uint32_t*)(w + 0x78) != id) return 0;
            if (!((uint64_t (*)(uint64_t))(*(uint64_t**)w)[0x20 / 8])(w)) return 0;  // the row stays when the object is gone
            for (int k = 0; k < 4; ++k) pos[k] = *(const volatile float*)(w + 0x90 + 4 * k);
            return 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
