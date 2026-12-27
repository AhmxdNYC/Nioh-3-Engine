// keepgear.cpp - log every new item that reaches the inventory during a mod arena trip (#65732). Log only: the script guards that keep the
// player's items and gear, and the game's own restore behind them, are the Trips tool's (tools/trips/trips_guard.h), for every mod's trips.
// A trip runs while the Core Fight Context key N3CTX_TRIP_KEEPGEAR says so (N3TripKeepGearOn; written by the Trips tool, shared/abi/trips_abi.h).
#include "common/addon.h"
#include "../../shared/abi/trips_abi.h"  // N3CTX_TRIP_KEEPGEAR
#include "../../n3engine/src/core_api.h"  // the Core Fight Context

#include <atomic>
#include <cstdio>
#include <cstring>

namespace addon {
namespace keepgear {
namespace {

std::atomic<int> g_wasTrip{0};
// every inventory add during a trip (InventoryAddItem, where all script / engine adds end), logged with its id at the trip end
std::atomic<int> g_added{0};
uint16_t g_addedIds[16];
// #66083: ids the player already owns are not new items. Every add seen outside a trip, and every id in a world-load
// inventory re-sync burst (>= kBurst adds within 0.5 s), is marked owned; later adds of an owned id are ignored.
constexpr int kBurst = 8, kPendCap = 256;
uint8_t g_owned[65536 / 8];
uint16_t g_pend[kPendCap];
std::atomic<int> g_pendN{0}, g_resync{0};
std::atomic<DWORD> g_pendLast{0};
bool Owned(uint16_t id) { return (g_owned[id >> 3] >> (id & 7)) & 1; }
void Own(uint16_t id) { g_owned[id >> 3] |= (uint8_t)(1u << (id & 7)); }
void Flush(bool force) {  // game thread (pump): classify the pending adds once they have settled
    const int n = g_pendN.load();
    if (!n || (!force && GetTickCount() - g_pendLast.load() < 500)) return;
    const int m = n < kPendCap ? n : kPendCap;
    if (n >= kBurst) {
        for (int i = 0; i < m; ++i) Own(g_pend[i]);
        g_resync.fetch_add(n);
    } else {
        for (int i = 0; i < m; ++i) {
            const uint16_t id = g_pend[i];
            if (Owned(id)) continue;
            Own(id);
            const int k = g_added.fetch_add(1);
            if (k < 16) g_addedIds[k] = id;
            Log("KeepGear: WARNING a new item (id %u) was added to your inventory during the trip (not a skipped script call)", id);
        }
    }
    g_pendN.store(0);
}
const Nioh3CoreApi* g_core = nullptr;
int g_coreTries = 0;

bool CoreBound() {
    if (!g_core && g_coreTries < 200) {  // Core loads first; a few tries cover an odd load order, then no more lookups
        ++g_coreTries;
        const HMODULE m = GetModuleHandleW(L"Core.dll");
        const auto get = m ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(m, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* c = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        if (NIOH3_CORE_HAS_V4(c) && c->ctx_get) g_core = c;
    }
    return g_core != nullptr;
}
bool Trip() { return CoreBound() && N3TripKeepGearOn(g_core->ctx_get(N3CTX_TRIP_KEEPGEAR, 0)); }
void HkAdd(uint64_t, uint64_t, uint64_t desc, uint64_t, const uint64_t*) {
    uint16_t id = 0;
    if (!Copy(&id, desc, 2)) return;
    if (!Trip()) {  // outside a trip every add is the player's own item
        Own(id);
        return;
    }
    if (Owned(id)) return;  // already owned (#66083: the inventory re-sync on every world load re-adds the same ids)
    const int n = g_pendN.fetch_add(1);
    if (n < kPendCap) g_pend[n] = id;
    g_pendLast.store(GetTickCount());
}

}  // namespace

void Install() {
    const char* why = nullptr;
    if (!InstallEntry("InventoryAddItem", &HkAdd, &why)) Log("KeepGear: item-add watch off - %s", why ? why : "?");
}

// Per frame (shared pump, game thread): trip start/end bookkeeping.
void Tick() {
    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if (now - last < 250) return;
    last = now;
    Flush(false);
    const int trip = Trip() ? 1 : 0;
    if (trip || !g_wasTrip.exchange(trip)) {
        g_wasTrip.store(trip);
        return;
    }
    Flush(true);
    if (const int rs = g_resync.exchange(0)) Log("KeepGear: %d inventory re-sync add(s) of items you already own ignored this trip", rs);
    if (const int a = g_added.exchange(0)) {
        char ids[16 * 7 + 1] = "";
        for (int k = 0, o = 0; k < a && k < 16; ++k) o += snprintf(ids + o, sizeof(ids) - o, "%s%u", k ? "," : "", g_addedIds[k]);
        Log("KeepGear: %d item(s) were added during the trip (ids %s); they stay in the inventory", a, ids);
    }
}

}  // namespace keepgear
}  // namespace addon
