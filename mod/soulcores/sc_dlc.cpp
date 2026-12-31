// sc_dlc.cpp - "Buy DLC" locks on the soul core lists (Equip core list, F2 pairs). Tools plan S25: was Boss Rematch's
// DlcLockCoreItem (rematch.cpp). Boss Rematch keeps its own copies of the mission / HasDLC readers for its roster rows; these are
// this DLL's (BR's files are not compiled here). HasDLC is found by its instruction bytes (rule 5); pure rules: sc_dlc_calc.h.
#include "sc_addon.h"
#include "sc_dlc_calc.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace addon {
namespace {
uint64_t DataDb() { static uint64_t g = 0; if (!g) g = Site("g:DataDb"); return g; }
#define G_DATA DataDb()
// System::HasDLC1 / HasDLC2 call one bitset read (index in CL). Index 8 is DLC1 (Hell Rising).
// Index 9 is DLC2. A null bitset, or IsTrial's flag byte, is not owned. The function is found by its
// instruction bytes; the bitset and the trial flag are the RIP targets inside those instructions.
bool DlcGateLocal(const uint8_t* b, int32_t* bitDisp, int32_t* trialRel) {
    const uint8_t head[] = {0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0x05};
    for (int i = 0; i < 7; ++i) if (b[i] != head[i]) return false;
    if (b[11] != 0x4D || b[12] != 0x85 || b[13] != 0xC0 || b[14] != 0x74 || b[16] != 0xE8) return false;
    if (b[21] != 0x84 || b[22] != 0xC0) return false;
    memcpy(bitDisp, b + 7, 4);
    memcpy(trialRel, b + 17, 4);
    return true;
}
bool ResolveDlcGate(uint64_t& bitset, uint64_t& trialFlag) {
    const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
    if (!base) return false;
    uint32_t pe = 0, sz = 0;
    if (!Rd(base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !Rd(base + pe + 0x50, sz) || sz < 0x100000 || sz > 0x8000000) return false;
    int hits = 0;
    int32_t bitDisp = 0;
    uint64_t at = 0, trialFn = 0, flag = 0;
    uint8_t* chunk = (uint8_t*)malloc(0x10000 + 32);
    if (!chunk) return false;
    for (uint32_t off = 0x1000; off + 24 < sz; off += 0x10000) {
        const uint32_t n = (uint32_t)(std::min)((uint64_t)0x10000 + 32, (uint64_t)sz - off);
        if (n < 24 || !Copy(chunk, base + off, n)) continue;
        const uint32_t lim = n - 24 < 0x10000 ? n - 24 : 0x10000;
        for (uint32_t i = 0; i < lim; ++i) {
            int32_t bd = 0, tr = 0;
            if (!DlcGateLocal(chunk + i, &bd, &tr)) continue;
            // Three other prologues call a different function. HasDLC is the one whose call target is IsTrial
            // (mov rax, [rip+disp]). Count that one only, or a second copy would leave every row selectable.
            const uint64_t fn = base + off + i + 21 + (int64_t)tr;
            uint8_t th[8] = {};
            if (!Copy(th, fn, 7) || th[0] != 0x48 || th[1] != 0x8B || th[2] != 0x05) continue;
            int32_t tdisp = 0;
            memcpy(&tdisp, th + 3, 4);
            const uint64_t tf = fn + 7 + (int64_t)tdisp;
            if (tf <= 0x10000) continue;
            at = base + off + i;
            bitDisp = bd;
            trialFn = fn;
            flag = tf;
            if (++hits > 1) break;
        }
        if (hits > 1) break;
    }
    free(chunk);
    if (hits != 1) {
        static int logged = 0;
        if (!logged) {
            logged = 1;
            Log("SoulCores: HasDLC bitset pattern matched %d times; DLC rows stay selectable", hits);
            PSkip_Off("SoulCores", "HasDLC bitset", "DlcLock");
        }
        return false;
    }
    bitset = at + 11 + (int64_t)bitDisp;
    trialFlag = flag;
    (void)trialFn;
    return bitset > 0x10000;
}
int OwnsDlcBit(int index) {
    if (index < 0 || index > 127) return -1;
    static uint64_t bitset = 0, trialFlag = 0;
    static int ready = 0;
    static ULONGLONG retryAt = 0;
    if (ready != 1) {
        // A miss is not cached: the image can still be packed on the first call. Do not rescan every menu frame.
        const ULONGLONG now = GetTickCount64();
        if (retryAt && now < retryAt) return -1;
        uint64_t b = 0, t = 0;
        if (!ResolveDlcGate(b, t)) {
            retryAt = now + 2000;
            return -1;
        }
        bitset = b;
        trialFlag = t;
        ready = 1;
        Log("SoulCores: HasDLC bitset %llX trial flag %llX", (unsigned long long)bitset, (unsigned long long)trialFlag);
    }
    uint64_t tobj = 0;
    uint8_t tflag = 0;
    if (Rd(trialFlag, tobj) && tobj && Rd(tobj + 0x3C, tflag) && tflag) return 0;
    uint64_t obj = 0;
    if (!Rd(bitset, obj) || !obj) return 0;
    uint64_t q = 0;
    if (!Rd(obj + (uint64_t)(index >> 6) * 8 + 8, q)) return -1;
    return (int)((q >> (index & 63)) & 1);
}
}  // namespace

// Direct game-data DLC1/DLC2 flags from the live Item Master ([[[G_DATA]+0x68]], stride 0x1A0, item id u16 at +0x152,
// IsDLC1 byte at +0x186 -> HasDLC1 bit 8, IsDLC2 byte at +0x187 -> HasDLC2 bit 9; verified in Nioh3.exe 0x551190 / 0x313204).
// Cached once into two 65536-bit tables so menu rendering does O(1) bit tests with zero per-frame game memory reads.
// Returns bitmask: bit 0 = IsDLC1, bit 1 = IsDLC2.
uint8_t ItemDlcFlags(uint16_t itemId) {
    static uint64_t bits1[1024] = {};
    static uint64_t bits2[1024] = {};
    static int ready = 0;
    static ULONGLONG retryAt = 0;
    if (!ready) {
        const ULONGLONG now = GetTickCount64();
        if (retryAt && now < retryAt) return 0;
        uint64_t db = 0, t0 = 0, T = 0;
        uint32_t n = 0;
        if (!Rd(G_DATA, db) || !db || !Rd(db + 0x68, t0) || !t0 || !Rd(t0, T) || !T || !Rd(T + 4, n) || n == 0 || n > 200000) {
            retryAt = now + 2000;
            return 0;
        }
        uint64_t tmp1[1024] = {};
        uint64_t tmp2[1024] = {};
        int flagged1 = 0, flagged2 = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const uint64_t row = T + 8 + (uint64_t)i * 0x1A0;
            uint8_t dlc1 = 0, dlc2 = 0;
            uint16_t id = 0;
            if (!Rd(row + 0x186, dlc1) || !Rd(row + 0x187, dlc2) || !Rd(row + 0x152, id)) {
                retryAt = now + 2000;
                return 0;
            }
            if (id && id != 0xFFFF) {
                if (dlc1) { tmp1[id >> 6] |= (1ull << (id & 63)); ++flagged1; }
                if (dlc2) { tmp2[id >> 6] |= (1ull << (id & 63)); ++flagged2; }
            }
        }
        memcpy(bits1, tmp1, sizeof(bits1));
        memcpy(bits2, tmp2, sizeof(bits2));
        ready = 1;
        Log("SoulCores: ItemMaster DLC (+0x186/+0x187) indexed %u rows (%d DLC1, %d DLC2 items)", n, flagged1, flagged2);
    }
    const uint8_t d1 = (uint8_t)((bits1[itemId >> 6] >> (itemId & 63)) & 1u);
    const uint8_t d2 = (uint8_t)((bits2[itemId >> 6] >> (itemId & 63)) & 1u);
    return (uint8_t)(d1 | (d2 << 1));
}
// Soul-core item id -> the direct ItemMaster +0x186 IsDLC1 / +0x187 IsDLC2 flags (all 6 DLC1 + 12 DLC2 cores carry them in game
// data). S25: the old fallback (seal spawn character -> its arena missions, through a Training export) is gone; Soul Cores reads
// only its own byte-pattern sites. An unflagged item = no lock shown.
const char* DlcLockCoreItem(int itemId) {
    if (itemId <= 0 || itemId > 0xFFFF) return nullptr;
    const uint8_t df = ItemDlcFlags((uint16_t)itemId);
    if (!df) return nullptr;
    return sc_dlc_lock_item((df & 1u) != 0, OwnsDlcBit(8), (df & 2u) != 0, OwnsDlcBit(9));
}
#undef G_DATA
}  // namespace addon
