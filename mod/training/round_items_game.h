// round_items_game.h (Nioh3Training) - user 2026-12-23 on a round reset the items are back to the fight start ([Summon] RoundItems,
// default 1; only runs inside FreshRound = 1 Training rounds and the field boss instant reset, both opt-in). Pure rules: round_items.h.
//   - snapshot at the fight start (Training session start, field boss fight start): every non-gear record of the two 0xE8 item lists of
//     inv = [[g:Inventory]] (Grva 0x4751530): inv+0x927D8 (used count u64 at inv+0xE7738, max 1500: consumables / materials) and
//     inv+0x1E0AD0 (used count u64 at inv+0x1EC010, max 200: the soul core list, soul_use_game.h). Count = MatRecCount (inv_record.h).
//   - restore on the reset: a record whose count went down since the snapshot is written back to the snapshot count (MatRecSet: the same
//     write the infinite soul cores option uses). A record that vanished (last one used, if the game removes it) is NOT recreated.
// user 2026-12-23 also: the Yokai Realm pools a boss leaves. RESEARCH ONLY here (no removal call proven yet): the realm manager
// [Grva 0x45BC1A8] (v3.0.2 RVA 48EEC28) keeps two std::maps (head, size): +0x38 (gadget / shot realms, SetGadgetTokoyami path 24B0DB0) and
// +0x48 (character realms keyed by character id, SetCharacterTokoyami 9BB02C -> 24B0C88). RealmProbeLog logs both sizes and keys at the
// fight start and at each reset, read only, so the next fight shows which entries the pools are.
#include "inv_record.h"  // MatRecCount / MatRecCap / MatRecSet
#include "round_items.h"
static int DrInRealm(void);  // darkrealm_game.h
static int g_cfg_round_items = 1, g_cfg_realm_probe = 0;
static RiSnap g_ri;
static void RiLoadIni(const char* ini) {
    g_cfg_round_items = GetPrivateProfileIntA("Summon", "RoundItems", 1, ini) != 0;
    g_cfg_realm_probe = GetPrivateProfileIntA("Summon", "RealmProbe", 0, ini) != 0;
    Log("round reset: RoundItems %d (items + soul cores back to the fight start), RealmProbe %d (log realm entries, read only)", g_cfg_round_items, g_cfg_realm_probe);
}
static const struct { uint32_t off, cnt, cap; } k_ri_lists[2] = {{0x927D8u, 0xE7738u, 1500u}, {0x1E0AD0u, 0x1EC010u, 200u}};
static __attribute__((noinline)) uint64_t RiInv(void) {
    uint64_t a = 0, inv = 0;
    if (!Grva(0x4751530) || !GrRd64(Grva(0x4751530), &a) || a < 0x10000ull || !Rd64((uintptr_t)a, &inv) || inv < 0x10000ull) return 0;
    return inv;
}
static __attribute__((noinline)) uint64_t RiListN(uint64_t inv, int l) {
    uint64_t n = 0; if (!Rd64(inv + k_ri_lists[l].cnt, &n)) return 0;
    return n > k_ri_lists[l].cap ? k_ri_lists[l].cap : n;
}
// read-only: the realm manager's two maps (size + up to 12 keys each)
static __attribute__((noinline)) void RealmProbeLog(const char* why) {
    if (!g_cfg_realm_probe) return;
    uint64_t mgr = 0; char buf[2][200]; uint64_t sz[2] = {0, 0};
    buf[0][0] = buf[1][0] = 0;
    __try {
        mgr = *(volatile uint64_t*)(B + Grva(0x45BC1A8));
        if (!mgr) { Log("REALM PROBE (%s): no realm manager", why); return; }
        for (int m = 0; m < 2; ++m) {
            const uint64_t at = mgr + (m ? 0x48 : 0x38);
            uint64_t head = 0; if (!Rd64(at, &head) || !head || !Rd64(at + 8, &sz[m]) || sz[m] > 4096) { snprintf(buf[m], sizeof buf[m], "unreadable"); continue; }
            // in-order walk of the MSVC tree (node: left +0, parent +8, right +0x10, isnil +0x19, key u32 +0x20), at most 12 keys
            int k = 0, pos = 0; uint64_t node = 0, root = 0; Rd64(head + 8, &root);
            uint64_t stack[48]; int sp = 0; node = root;
            while ((sp || (node && node != head && !*(volatile uint8_t*)(node + 0x19))) && k < 12 && pos < (int)sizeof buf[m] - 24) {
                while (node && node != head && !*(volatile uint8_t*)(node + 0x19) && sp < 48) { stack[sp++] = node; node = *(volatile uint64_t*)node; }
                if (!sp) break;
                node = stack[--sp];
                pos += snprintf(buf[m] + pos, sizeof buf[m] - pos, "%s%X", k ? "," : "", *(volatile uint32_t*)(node + 0x20)); ++k;
                node = *(volatile uint64_t*)(node + 0x10);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("REALM PROBE (%s): read faulted", why); return; }
    Log("REALM PROBE (%s): mgr %p, gadget/shot realms +38 size %llu [%s], character realms +48 size %llu [%s], player in a realm %d",
        why, (void*)mgr, (unsigned long long)sz[0], buf[0], (unsigned long long)sz[1], buf[1], DrInRealm());
}
static __attribute__((noinline)) void RoundItemsSnapshot(const char* why) {
    RealmProbeLog(why);
    if (!g_cfg_round_items) return;
    g_ri.n = 0; g_ri.valid = 0; ++g_ri.serial;
    const uint64_t inv = RiInv(); if (!inv) { Log("ROUND ITEMS snapshot (%s): inventory not readable, no restore this fight", why); return; }
    int nSoul = 0;
    __try {
        for (int l = 0; l < 2; ++l) {
            const uint64_t n = RiListN(inv, l);
            const uint8_t* base = (const uint8_t*)(uintptr_t)(inv + k_ri_lists[l].off);
            for (uint64_t i = 0; i < n && g_ri.n < RI_MAX; ++i) {
                const uint8_t* r = base + i * MAT_REC; uint32_t f; memcpy(&f, r + 0x18, 4);
                const uint16_t id = *(const volatile uint16_t*)r, b = *(const volatile uint16_t*)(r + 2);
                if (!id || id == 0xFFFF || (f & MAT_F_GEAR)) continue;
                const uint32_t c = MatRecCount(r); if (!c) continue;
                RiEnt* e = &g_ri.e[g_ri.n++]; e->id = id; e->base = b; e->idx = (uint16_t)i; e->list = (uint8_t)l; e->count = c;
                if (l == 1) ++nSoul;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_ri.n = 0; Log("ROUND ITEMS snapshot (%s): read faulted, no restore this fight", why); return; }
    g_ri.valid = 1;
    Log("ROUND ITEMS snapshot (%s): %d item records (%d in the soul core list)", why, g_ri.n, nSoul);
}
static __attribute__((noinline)) void RoundItemsRestore(const char* why) {
    RealmProbeLog(why);
    if (!g_cfg_round_items || !g_ri.valid) return;
    const uint64_t inv = RiInv(); if (!inv) { Log("ROUND ITEMS restore (%s): inventory not readable", why); return; }
    static uint8_t used[RI_MAX]; memset(used, 0, sizeof used);
    int nUp = 0, nLines = 0;
    __try {
        for (int l = 0; l < 2; ++l) {
            const uint64_t n = RiListN(inv, l);
            uint8_t* base = (uint8_t*)(uintptr_t)(inv + k_ri_lists[l].off);
            for (uint64_t i = 0; i < n; ++i) {
                uint8_t* r = base + i * MAT_REC; uint32_t f; memcpy(&f, r + 0x18, 4);
                const uint16_t id = *(const volatile uint16_t*)r, b = *(const volatile uint16_t*)(r + 2);
                if (!id || id == 0xFFFF || (f & MAT_F_GEAR)) continue;
                const int k = RiMatch(&g_ri, (uint8_t)l, (uint16_t)i, id, b, used); if (k < 0) continue;
                used[k] = 1;
                const uint32_t cur = MatRecCount(r), want = RiTarget(g_ri.e[k].count, cur, MatRecCap(r, g_ri.e[k].count));
                if (!want || !MatRecSet(r, want)) continue;
                ++nUp;
                if (++nLines <= 24) Log("ROUND ITEMS (%s): %s item 0x%X%s%s count %u -> %u (fight start)", why, l ? "soul core" : "item", id, l ? " " : "", l ? ScnLogName(id) : "", cur, MatRecCount(r));
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROUND ITEMS restore (%s): write faulted after %d records", why, nUp); return; }
    int gone = 0; for (int k = 0; k < g_ri.n; ++k) if (!used[k]) {
        if (++gone <= 8) Log("ROUND ITEMS (%s): %s item 0x%X (had %u) has no record any more (all used up?): not recreated", why, g_ri.e[k].list ? "soul core" : "item", g_ri.e[k].id, g_ri.e[k].count); }
    Log("ROUND ITEMS restore (%s): %d record(s) back to the fight start count, %d snapshot item(s) without a record", why, nUp, gone);
}
