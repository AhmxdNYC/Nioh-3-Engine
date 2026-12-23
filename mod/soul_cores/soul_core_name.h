// soul_core_name.h (Nioh3Training, C) - TASK #137305 (human #137303): the yokai name of a soul core item, from the game's own tables.
// Pure logic (no game access; tests/soul_core_name_test.c). Chain (pc2 #81523 core_chain.py for steps 1-3, static check 11-26 for 4):
//   1. core item row (item table [GameData+0x68], stride 0x1A0): u16 +0x180 = soul-core key   (soul cores have no name text of their own)
//   2. soul-core table [GameData+0x118], stride 0x54: u32 +0x0C = key, u32 +0x18 = Yang item = its Summoning Seal item
//   3. seal item row (item table): u32 +0x54 = the seal's spawn character id (the desc[0] BR logs at a seal press)
//   4. character param table (file archive_03 C4/E1CBAE08.., 1022 rows, stride 0x398): u32 +0x64 = spawn id, u32 +0xA0 = name text id
//      (text group 1 = names, id >> 22 == 1). The game itself shows "Summoning Seal: {}" filled with that name.
// The character table's GameData slot is not a fixed offset here: ScnFindChr tries each GameData slot and keeps the one whose rows hold the
// chain's own spawn id with a group-1 name. Every value comes from the running game; nothing is per core.
#ifndef N3_SOUL_CORE_NAME_H
#define N3_SOUL_CORE_NAME_H
#include <stdint.h>
#include "../common/chr_names.h"  // the param table reader, the character table (step 4) and the text -> ASCII step

#define SCN_ITEM_STRIDE 0x1A0u
#define SCN_SC_STRIDE 0x54u
static inline int ScnItemRow(ScnRead rd, void* c, const ScnTable* it, uint16_t id, uint64_t* row) {
    for (uint32_t i = 0; i < it->n; ++i) {
        uint16_t v; const uint64_t r = it->rows + (uint64_t)i * SCN_ITEM_STRIDE;
        if (!ScnRd16(rd, c, r + 0x152, &v)) return 0;
        if (v == id) { *row = r; return 1; }
    }
    return 0;
}
// steps 1-3: core item id -> seal spawn character id (0 = not a mapped core)
static inline uint32_t ScnSpawnId(ScnRead rd, void* c, const ScnTable* it, const ScnTable* sc, uint16_t core) {
    uint64_t r = 0, sr = 0; uint16_t key = 0; uint32_t cat = 0, yang = 0, spawn = 0;
    if (!ScnItemRow(rd, c, it, core, &r) || !ScnRd32(rd, c, r + 0x64, &cat) || cat != 900000000u || !ScnRd16(rd, c, r + 0x180, &key)) return 0;
    for (uint32_t i = 0; i < sc->n; ++i) {
        const uint64_t s = sc->rows + (uint64_t)i * SCN_SC_STRIDE; uint32_t k = 0;
        if (!ScnRd32(rd, c, s + 0x0C, &k)) return 0;
        if (k == key) { if (!ScnRd32(rd, c, s + 0x18, &yang)) return 0; break; }
    }
    if (!yang || yang > 0xFFFFu || !ScnItemRow(rd, c, it, (uint16_t)yang, &sr) || !ScnRd32(rd, c, sr + 0x54, &spawn)) return 0;
    return spawn;
}
#endif
