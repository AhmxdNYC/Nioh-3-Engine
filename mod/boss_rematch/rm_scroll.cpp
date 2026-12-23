// rm_scroll.cpp - Picture Scrolls: the scrolls in the bag, a scroll start, its map patch, the walk through the wave positions, the scroll's records.
#include "rm_scroll.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_again.h"
#include "rematch.h"

namespace addon {
namespace rematch {
namespace {
// BAG: the call at 1E0C0BD leaves rcx as the shrine menu. 22D2454 ignores that rcx. When it returns ready and the
// reopen flag is set, count item 1E82 in the bag: the list builds its rows from that item. Count 0 clears the flag
// before the cmp at 1E0C0CA, so the else opens a menu that takes buttons. Any other count leaves the game's list.
// #78739: the 6E43B0 call read a garbage count (2730937083, board #332), so the bag is read directly.
int CountBagItem(uint16_t want);
using ScrollReadyFn = uint8_t (*)(uint64_t);
ScrollReadyFn g_scrollReadyOrig = nullptr;
uint8_t ScrollReturnReadyHook(uint64_t menu) {
    const uint8_t ready = g_scrollReadyOrig ? g_scrollReadyOrig(menu) : 0;
    if (!ready || menu < 0x10000) return ready;
    // chk:ScrollReopenFlag is `cmp byte ptr [rdi + disp32], sil` (40 38 B7 <disp32>: 0x430 on v2.02, 0x434 on DLC2).
    uint32_t flagOff = 0x430;
    if (const uintptr_t chk = Site("chk:ScrollReopenFlag")) {
        uint8_t b[7] = {};
        int32_t d = 0;
        if (Copy(b, chk, sizeof b) && b[0] == 0x40 && b[1] == 0x38 && b[2] == 0xB7) {
            memcpy(&d, b + 3, 4);
            if (d > 0 && d < 0x2000) flagOff = (uint32_t)d;
        }
    }
    uint8_t flag = 0;
    if (!Rd(menu + flagOff, flag) || flag == 0) return ready;
    const int bag = CountBagItem(0x1E82);
    const uint32_t count = bag < 0 ? 0xFFFFFFFFu : (uint32_t)bag;
    if (count == 0xFFFFFFFFu) {
        Log("Scroll return: picture-scroll count unreadable, list stays");
        return ready;
    }
    Log("Scroll return: picture-scroll count %u, %s", count, count == 0 ? "shrine menu" : "list stays");
    if (rcore::CloseScrollListWhenEmpty(count, flag)) {
        const uint8_t zero = 0;
        WrBytes(menu + flagOff, &zero, 1);
    }
    return ready;
}

// ---- Picture Scrolls (game thread) ----
struct Scroll {
    int idx = -1;
    uint16_t itemId = 0;
    uint64_t ref = 0;
    uint8_t key[12] = {};
};
// Picture Scroll inventory items and their scroll kind (request key byte 7)
struct ScrollItem { uint16_t id; uint8_t kind; };
constexpr ScrollItem kScrollItems[] = {{0x1E82, 1}, {0x516D, 2}, {0xE604, 3}, {0xDD82, 4}, {0xD523, 5}};
uint8_t KindOf(uint16_t id) {
    for (const auto& s : kScrollItems) if (s.id == id) return s.kind;
    return 3;
}
bool IsScroll(uint16_t id) {
    for (const auto& s : kScrollItems) if (s.id == id) return true;
    return false;
}
bool FindScroll(Scroll& s) {  // the item-menu path 0 of EmakiItemUse_MenuHandler F1F060
    uint64_t a = 0, inv = 0;
    if (!Rd(at::Inventory(), a) || !a || !Rd(a, inv) || !inv) return false;
    for (int i = 0; i < 4096; ++i) {
        const uint64_t it = inv + 0x224A60 + (uint64_t)i * 0xE8;
        uint16_t id = 0;
        if (!Rd(it, id)) break;
        if (!IsScroll(id)) continue;
        uint32_t k0 = 0;
        uint16_t w12 = 0;
        uint8_t b0f = 0;
        uint64_t ref = 0;
        if (!Rd(it + 0x20, k0) || !k0 || !Rd(it + 0x12, w12) || !Rd(it + 0x0F, b0f) || !Rd(it + 0x28, ref)) continue;
        s.idx = i;
        s.itemId = id;
        s.ref = ref;
        memset(s.key, 0, sizeof(s.key));
        memcpy(s.key, &k0, 4);
        memcpy(s.key + 4, &w12, 2);
        s.key[6] = b0f;
        s.key[7] = KindOf(id);
        s.key[8] = 1;  // use mode (path 0)
        return true;
    }
    return false;
}
int g_q6Count = -1;  // last Picture Scroll item count seen at a chosen-record request; -1 = inventory unreadable
int CountScrollItems() {
    uint64_t a = 0, inv = 0;
    if (!Rd(at::Inventory(), a) || !a || !Rd(a, inv) || !inv) return -1;
    int n = 0;
    for (int i = 0; i < 4096; ++i) {
        const uint64_t it = inv + 0x224A60 + (uint64_t)i * 0xE8;
        uint16_t id = 0;
        if (!Rd(it, id)) break;
        if (IsScroll(id)) ++n;
    }
    return n;
}
int CountBagItem(uint16_t want) {
    uint64_t a = 0, inv = 0;
    if (!Rd(at::Inventory(), a) || !a || !Rd(a, inv) || !inv) return -1;
    int n = 0;
    for (int i = 0; i < 4096; ++i) {
        uint16_t id = 0;
        if (!Rd(inv + 0x224A60 + (uint64_t)i * 0xE8, id)) break;
        if (id == want) ++n;
    }
    return n;
}
struct EmakiTab {
    uint64_t B = 0, M = 0;
    uint32_t count = 0;
    uint8_t emptyKey = 0;
    uint64_t vb = 0;
    int n = 0;
};
bool ReadEmakiTab(EmakiTab& t) {
    uint64_t d = 0, T = 0, vb = 0, ve = 0;
    if (!Rd(at::DataDb(), d) || !d || !Rd(d + EmakiTableOff(), T) || !T || !Rd(T, t.B) || !t.B || !Rd(T + 0x20, t.M) || !t.M) return false;
    if (!Rd(t.B + 4, t.count) || t.count == 0 || t.count > 255) return false;
    if (!Rd(t.M + 4, t.emptyKey) || !Rd(t.M + 8, vb) || !Rd(t.M + 0x10, ve) || ve <= vb || (ve - vb) / 8 > rcore::MapPatch::kMax) return false;
    t.vb = vb;
    t.n = (int)((ve - vb) / 8);
    return true;
}
// Live record startPoint (+0x0C v2.02, +0x08 DLC2). No row list: this is the start the game copies into the queue when the lookup hits.
bool ReadEmakiStart(const EmakiTab& t, uint32_t index, uint32_t& start) {
    start = 0;
    if (index >= t.count || !t.B) return false;
    return Rd(t.B + 8 + (uint64_t)index * EmakiRecStride() + EmakiRecFieldOff(0x0C), start) && start != 0;
}
rcore::MapPatch g_map;
rcore::ETrack g_et;
WavePlace g_wavePlace;
}  // namespace
void ScrollIdle() {
    g_et.st = rcore::kEIdle;
    g_wavePlace = {};
}
bool ScrollLoadStuck(const Snap& s) {
    return StateNow() == kEmaki && g_et.st == rcore::kEArmed && !s.emaki && s.st[2];
}
bool WrGuard(void* dst, const void* src, size_t n) { return WrBytes((uint64_t)dst, src, n); }
namespace {
int g_eRow = -1;
uint8_t g_eByteSeen = 0;

bool MapReadGuard(void* dst, const void* src, size_t n) { return Copy(dst, (uint64_t)src, n); }
}  // namespace
bool MapRestoreNow(const char* why) {
    if (!g_map.active) return true;
    if (g_map.conflict) return false;
    EmakiTab current;
    if (!ReadEmakiTab(current)) return false;  // unreadable is not permission to forget ownership
    if (current.vb != (uint64_t)g_map.entries || current.n != g_map.n) { g_map.conflict = true; return false; }
    const int r = rcore::MapRestore(g_map, &WrGuard, &MapReadGuard);
    Log("Rematch: E1 map recovery (%s): %s", why, r == 0 ? "original bytes verified" : "unresolved; new entries blocked");
    return r == 0;
}
namespace {
// #79069 Training at a Picture Scroll arena. In memory only: set by a Training request, cleared by every ExecEmaki and by ToIdle.
std::atomic<bool> g_scrollNoWaves{false};
}  // namespace
void ScrollNoWavesOff() { g_scrollNoWaves.store(false); }
namespace {
// #75963 DEV control for the Picture Scroll wave. Off unless the pipe command scrollctl sets it; not for release.
std::atomic<int> g_scNoRedirect{0}, g_scLevel{0}, g_scB0f{0};
std::atomic<int> g_scStart0{0};  // #76364 DEV: request the redirected record with start 0, as the game does
std::atomic<int> g_scSeedPick{1};  // #77650 DEV default: E rows seed-pick and skip the map rewrite. noseedpick stores 0.
std::atomic<int> g_scUseItem{0};  // #76364 DEV: a chosen record starts from the held scroll instead of ref -1
std::atomic<bool> g_scGive{false};
std::atomic<uint32_t> g_scGiveId{0x1E82}, g_scGiveSeed{0}, g_scGiveLevel{0}, g_scGiveB0f{0};
// The game's own add path: 54CCD0 builds the 0xE8 record, 54D324 adds it (same calls as Item::AddItemNoNotice 23A0C64).
void ExecScrollGive() {
    alignas(16) uint8_t desc[0x200] = {}, out[0x200] = {};
    uint64_t inv = 0;
    const uint16_t id = (uint16_t)g_scGiveId.load();
    if (!g_img.base || !Rd(at::Inventory(), inv) || !inv) { Log("Rematch: scrollctl give: inventory not ready"); return; }
    const int before = CountScrollItems();
    const uint32_t seed = g_scGiveSeed.load();
    const uint16_t lv = (uint16_t)g_scGiveLevel.load();
    const uint8_t b0f = (uint8_t)g_scGiveB0f.load();
    int rc = 0;
    const uint64_t descFn = GameAt(Grva(0x54CCD0)), addFn = GameAt(Grva(0x54D324));
    if (!descFn || !addFn) { Log("Rematch: scrollctl give: the game's add path (54CCD0 / 54D324) was not found on this build"); return; }  // #anybuild
    __try {
        ((void* (*)(void*, uint32_t, uint32_t))descFn)(desc, id, 1);
        memcpy(desc + 0x20, &seed, 4);
        memcpy(desc + 0x12, &lv, 2);
        desc[0x0F] = b0f;
        ((void* (*)(uint64_t, void*, void*, uint64_t, uint64_t))addFn)(inv, out, desc, 0, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        rc = 1;
    }
    Scroll sc;
    const bool found = FindScroll(sc);
    Log("Rematch: scrollctl give id %04X seed %u level %u b0f %u: rc %d, scroll items %d -> %d, found %d idx %d ref %016llX", id, seed, lv, b0f, rc, before,
        CountScrollItems(), found ? 1 : 0, found ? sc.idx : -1, found ? (unsigned long long)sc.ref : 0ULL);
}
}  // namespace
void ScrollGiveTick() {
    if (g_scGive.exchange(false)) ExecScrollGive();
}
namespace {
// #77374 DEV: the game's own key -> byte draw (10DBED0 calls these two with the key's first dword). No patch involved.
// The draw's arguments, read from its own first bytes (no version check): 4 = (kind, table, seed, tier), it keeps dl, the table;
// 3 = (unused, seed, tier), it keeps r8b, the tier; 0 = neither, so nobody may call it. The game since 3.00.01 has 4: called with 3, the
// seed went in as the table and the tier as the seed, and the player got another scroll than the one picked.
int ScrollDrawArgs(uint64_t byteFn) {
    uint8_t c[40] = {};
    if (!Copy(c, byteFn, sizeof(c))) return 0;
    for (size_t i = 0; i + 4 <= sizeof(c); ++i) {
        if (c[i] == 0x40 && c[i + 1] == 0x8A && c[i + 2] == 0xF2) return 4;                       // mov sil, dl
        if (c[i] == 0x41 && c[i + 1] == 0x0F && c[i + 2] == 0xB6 && c[i + 3] == 0xF8) return 3;  // movzx edi, r8b
    }
    return 0;
}
int ScrollDrawByte(uint32_t seed, uint8_t kind, uint8_t table) {  // kind and table = the key's bytes 7 and 6, as the game's request passes them
    // #158477: both draw functions are pattern-resolved (Grva), so no build-pinned check of F_EMAKIREQ is needed
    const uint64_t tierFn = GameAt(Grva(0x102BB60)), byteFn = GameAt(Grva(0x102B840));
    static bool noted = false;  // #163749: called per seed - one note per process; release line below kept verbatim (test_catalog)
    if ((!at::EmakiRequest() || !tierFn || !byteFn) && !noted) { noted = true; PSkip_Off("BossRematch", "Rematch scroll seed draw (emaki draw patterns)", nullptr); }
    if (!at::EmakiRequest() || !tierFn || !byteFn) return -2;  // a pattern not found on this build: draw nothing
    const int args = ScrollDrawArgs(byteFn);
    if (!args && !noted) { noted = true; PSkip_Off("BossRematch", "Rematch scroll seed draw (its arguments are not known)", nullptr); }
    if (!args) return -2;
    __try {
        const uint8_t tier = ((uint8_t (*)(uint64_t, uint32_t))tierFn)(table, seed);
        if (args == 4) return ((uint8_t (*)(uint64_t, uint64_t, uint32_t, uint32_t))byteFn)(kind, table, seed, tier);
        return ((uint8_t (*)(uint64_t, uint32_t, uint32_t))byteFn)(0, seed, tier);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// first seed for every byte, one scan per process; logged so the reachable records are on record
int32_t g_scSeedOf[256];
bool g_scSeedScanned = false;
int g_scSeedFor = -1;  // the kind and table those seeds were drawn for
void ScrollSeedScan(uint8_t kind, uint8_t table) {
    if (g_scSeedFor != (kind << 8 | table)) { g_scSeedFor = kind << 8 | table; g_scSeedScanned = false; }
    if (g_scSeedScanned) return;
    g_scSeedScanned = true;
    memset(g_scSeedOf, 0xFF, sizeof(g_scSeedOf));
    const ULONGLONG t0 = GetTickCount64();
    int hits = 0, bad = 0;
    for (uint32_t seed = 1; seed <= 20000 && GetTickCount64() - t0 < 1500; ++seed) {
        const int b = ScrollDrawByte(seed, kind, table);
        if (b < 0) { ++bad; break; }
        if (g_scSeedOf[b] < 0) { g_scSeedOf[b] = (int32_t)seed; ++hits; Log("Rematch: seed %u draws byte %02X", seed, b); }
    }
    Log("Rematch: seed scan: %d different bytes, seed 1 -> %d, %d failed, %llu ms", hits, ScrollDrawByte(1, kind, table), bad, GetTickCount64() - t0);
}

// #78735: a scroll row is Boss Rematch's own trip, so it asks the Trips tool for the same loading screen as a boss row.
bool g_scrollCover = false;
ULONGLONG g_scrollCoverAt = 0, g_scrollCoverIn = 0;
void ScrollCoverSet(const char* name, int on) {
    BrTripsScrollCover(name, on);
}
}  // namespace
void ScrollCoverOn(const char* name, ULONGLONG t) {
    g_scrollCover = true; g_scrollCoverAt = t; g_scrollCoverIn = 0;
    ScrollCoverSet(name, 1);
}
namespace {
int g_emakiNoteRow = -1;

// ExecEmaki helpers (split #164023)
static __forceinline void EmakiNoItemKey(Scroll& sc) {
    // No inventory item. Ref -1 is the game's own no-item path: MissionLoadStep 223B180 then keeps the key itself (+0x344 = 1), and
    // the unique-enemy flag readers E537A0 / E5D8E0 skip the inventory. Any other ref is treated as an item: 107B060 inserts an
    // unknown ref into the inventory's ref map with index 0, so ref 0 tied the scroll to whatever sits in inventory slot 0.
    memset(sc.key, 0, sizeof(sc.key));
    sc.idx = -1;
    sc.itemId = 0;
    sc.ref = ~0ULL;
    sc.key[0] = 1;
    sc.key[7] = 1;
    sc.key[8] = 0;
    const uint16_t ctlLevel = (uint16_t)g_scLevel.load();
    memcpy(sc.key + 4, &ctlLevel, 2);
    sc.key[6] = (uint8_t)g_scB0f.load();
    g_q6Count = CountScrollItems();
    Log("Rematch: Q6 scroll-item count %d at request (mode 0, no item index)", g_q6Count);
}
}  // namespace
void ExecEmaki(int row, ULONGLONG t, bool noWaves) {
    g_scrollNoWaves.store(false);  // every request decides for itself; only the Training one sets it, below
    if (noWaves && !WaveVetoOk()) return Refuse("Training at a Picture Scroll needs the wave guard, it did not install");
    if (!SpawnRestore("before scroll request")) return Refuse("spawn recovery unresolved; no new scroll admitted");
    if (!MapRestoreNow("before scroll request")) return Refuse("scroll-map recovery unresolved; no new entry admitted");
    if (const char* why = AttemptStartGate()) return Refuse(why);
    if (!EmakiOk()) return Refuse(EmakiWhy());
    // A chosen record must not touch the save. The clear guard vetoes SetMissionClearFlag of the
    // mission that is running. That veto takes no mission id.
    if (row >= 0 && !ClearGuardOk()) return Refuse("Picture Scroll needs the clear guard so the save cannot change");
    const uint32_t scrollMission = rcore::ScrollMission(Rows(), row);
    if (!scrollMission) return Refuse("scroll catalogue has no story mission");
    Scroll sc;
    if (row < 0 || g_scUseItem.load()) {
        if (!FindScroll(sc)) return Refuse("no Picture Scroll in the inventory (the carrier item)");
    } else {
        EmakiNoItemKey(sc);
    }
    EmakiTab tab;
    if (!ReadEmakiTab(tab)) return Refuse("Picture Scroll table not readable");
    const size_t qSz = QueueSlotSize(), qBytes = 3 * qSz;
    uint8_t before[3 * kMaxQueueSlotSize] = {};
    if (!Copy(before, at::MissionQueue(), qBytes)) return Refuse("mission queue not readable");
    int freeSlot = -1;
    for (int i = 0; i < 3 && freeSlot < 0; ++i) {
        uint32_t mission = 0;
        memcpy(&mission, before + (size_t)i * qSz + 4, 4);
        if (!mission && !before[(size_t)i * qSz + 8]) freeSlot = i;
    }
    if (freeSlot < 0) return Refuse("mission queue full");
    const Snap current = ReadSnap();
    if (const char* why = NativeGate(current)) return Refuse(why);
    uint32_t start = 0;
    const bool seedPick = row >= 0 && g_scSeedPick.load() != 0;
    if (seedPick) {
        ScrollSeedScan(sc.key[7], sc.key[6]);
        const uint32_t want = (uint32_t)Rows()[(size_t)row].emakiIndex;
        int key = -1;
        for (int i = 0; i < tab.n && key < 0; ++i) {
            uint8_t e[8] = {};
            if (Copy(e, tab.vb + (uint64_t)i * 8, 8) && e[0] != tab.emptyKey) {
                uint32_t idx = 0;
                memcpy(&idx, e + 4, 4);
                if (idx == want) key = e[0];
            }
        }
        if (key < 0 || g_scSeedOf[key] < 0) {
            Log("Rematch: seed pick %s: record %u key %d has no seed", Rows()[(size_t)row].id, want, key);
            return Refuse("no key seed reaches this scroll record");
        }
        memcpy(sc.key, &g_scSeedOf[key], 4);
        Log("Rematch: seed pick %s: record %u key %02X seed %d", Rows()[(size_t)row].id, want, key, g_scSeedOf[key]);
    }
    if (row >= 0 && !seedPick && !g_scNoRedirect.load()) {
        const Row& r = Rows()[(size_t)row];
        if ((uint32_t)r.emakiIndex >= tab.count) return Refuse("record index out of range");
        if (!ReadEmakiStart(tab, (uint32_t)r.emakiIndex, start)) return Refuse("this scroll record has no start point");
        if (!rcore::MapRedirect(g_map, (uint8_t*)tab.vb, tab.n, tab.emptyKey, (uint32_t)r.emakiIndex, tab.count, &WrGuard, &MapReadGuard))
            return Refuse("could not redirect the scroll map");
        Log("Rematch: E1 %s: %d map entries -> record %d start %u (snapshot CRC %08X)", r.id, tab.n, r.emakiIndex, start,
            rcore::Crc32(g_map.snap, (size_t)tab.n * 8));
    }
    if (g_scStart0.load()) start = 0;
    char kb[40];
    Hex(kb, sizeof(kb), (uint64_t)sc.key, 12);
    AttemptBegin(scrollMission, start, 0, row, freeSlot, t, current, before, true);
    g_emakiNoteRow = row;
    const int rc = CallEmakiRequest(sc.ref, sc.key, start);
    g_emakiNoteRow = -1;
    uint8_t after[3 * kMaxQueueSlotSize] = {};
    const bool readable = rc == 0 && Copy(after, at::MissionQueue(), qBytes);
    const bool matched = AttemptMatch(after, readable, rc == 0, sc.ref, sc.key);
    if (!matched) {
        MapRestoreNow("uncertain scroll request");
        return Refuse("native scroll request outcome uncertain; restart game");
    }
    const uint8_t queuedRegion = after[(size_t)freeSlot * qSz + 8];
    uint32_t queuedStart = 0;
    memcpy(&queuedStart, after + (size_t)freeSlot * qSz + 0xC, 4);
    Log("Rematch: E queue slot %d: region %02X start %u%s", freeSlot, queuedRegion, queuedStart,
        queuedRegion ? "" : " - WARNING: region 00 means the record lookup missed");
    if (row >= 0) UnbeatenArm((uint16_t)scrollMission, Rows()[(size_t)row].id);
    FightScrollStarted(row);
    g_eRow = row;
    g_eByteSeen = 0;
    g_et.st = rcore::kEArmed;
    g_et.armedAt = t;
    g_wavePlace = {};
    g_scrollNoWaves.store(noWaves && row >= 0);
    if (row >= 0) ScrollCoverOn(Rows()[(size_t)row].name, t);
    Log("Rematch: E %s: EmakiMissionRequest(ref %016llX, key %s [item %04X idx %d], start %u, params) queued 0x%X",
        row >= 0 ? Rows()[(size_t)row].id : "(game's pick)", (unsigned long long)sc.ref, kb, sc.itemId, sc.idx, start, scrollMission);
    Result("started %s (%s)", row >= 0 ? Rows()[(size_t)row].id : "game's pick", g_scrollNoWaves.load() ? "training, no waves" : "waves");
    ToastF(cGreen, 8000, "%s", row >= 0 ? Rows()[(size_t)row].name : "Picture Scroll: the game's pick");
}
namespace {
// One " eid:name* pN wWdD" piece of a LogEmakiRecords line (split from it, #161419).
static void EmakiRecPiece(uint32_t place, uint32_t eid, uint64_t mb, uint32_t members, char* piece, size_t pieceSize) {
    const char* name = nullptr;
    bool boss = false;
    for (size_t r = 0; r < Rows().size(); ++r) {
        if (!Rows()[r].placement || Rows()[r].placement != eid) continue;
        boss = true;
        if (Rows()[r].name[0]) name = Rows()[r].name;
        break;
    }
    int woke = -1, dead = -1;
    const uint32_t mCap = members > 16 ? 16u : members;
    for (uint32_t m = 0; m < mCap; ++m) {
        uint32_t mid = 0;
        uint8_t w = 0, d = 0;
        if (!Rd(mb + (uint64_t)m * 0xC, mid) || mid != place) continue;
        Rd(mb + (uint64_t)m * 0xC + 9, w);
        Rd(mb + (uint64_t)m * 0xC + 10, d);
        woke = w;
        dead = d;
        break;
    }
    char nm[9] = "";
    if (name) {
        size_t k = 0;
        for (; name[k] && k < 8; ++k) nm[k] = (name[k] >= 0x20 && name[k] < 0x7F && name[k] != '%') ? name[k] : '?';
        nm[k] = 0;
    }
    if (nm[0] && woke >= 0) snprintf(piece, pieceSize, " %u:%s%s p%u w%dd%d", eid, nm, boss ? "*" : "", place, woke, dead);
    else if (nm[0]) snprintf(piece, pieceSize, " %u:%s%s p%u", eid, nm, boss ? "*" : "", place);
    else if (woke >= 0) snprintf(piece, pieceSize, " %u p%u w%dd%d", eid, place, woke, dead);
    else snprintf(piece, pieceSize, " %u p%u", eid, place);
}

// #77250: one line per record at charMgr+0x2BD0. Word 0 of each 0x14 slot is a generated placement
// (3900 and up), the key the wave manager uses for woke/dead. The enemy id is slot+4. The catalogue
// star and name match that id. Kind byte +0x1A stays off this line: DataDb+0xA88 is the emaki table,
// and this log does not walk an uncounted 0x1C def array. The line stays under 120 characters.
static void LogEmakiRecords(uint64_t vb, uint32_t waves, uint64_t mb, uint64_t me) {
    if (!vb || !waves) return;
    const uint32_t nRec = waves > 8 ? 8u : waves;
    const uint32_t members = (me >= mb && mb) ? (uint32_t)((me - mb) / 0xC) : 0;
    for (uint32_t i = 0; i < nRec; ++i) {
        uint64_t eb = 0, ee = 0;
        int32_t d20 = 0;
        char line[120];
        if (!Rd(vb + (uint64_t)i * 0x28, eb) || !Rd(vb + (uint64_t)i * 0x28 + 8, ee) || ee < eb) {
            Log("Rematch: rec %u unreadable", i);
            continue;
        }
        const uint32_t nEn = (uint32_t)((ee - eb) / 0x14);
        int n = snprintf(line, sizeof(line), "Rematch: rec %u n=%u", i, nEn);
        if (n < 0) continue;
        if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;
        if (Rd(vb + (uint64_t)i * 0x28 + 0x20, d20)) {
            char bit[24];
            snprintf(bit, sizeof(bit), " d20=%d", d20);
            if (n + (int)strlen(bit) < (int)sizeof(line) - 1) n += snprintf(line + n, sizeof(line) - (size_t)n, "%s", bit);
        }
        uint32_t shown = 0;
        const uint32_t cap = nEn > 12 ? 12u : nEn;
        for (uint32_t q = 0; q < cap; ++q) {
            uint32_t place = 0, eid = 0;
            if (!Rd(eb + (uint64_t)q * 0x14, place) || !Rd(eb + (uint64_t)q * 0x14 + 4, eid)) break;
            char piece[48];
            EmakiRecPiece(place, eid, mb, members, piece, sizeof(piece));
            if (n + (int)strlen(piece) >= (int)sizeof(line) - 8) break;
            n += snprintf(line + n, sizeof(line) - (size_t)n, "%s", piece);
            ++shown;
        }
        const uint32_t left = nEn > shown ? nEn - shown : 0;
        if (left && n < (int)sizeof(line) - 6) n += snprintf(line + n, sizeof(line) - (size_t)n, " +%u", left);
        if (waves > nRec && i + 1 == nRec && n < (int)sizeof(line) - 6)
            snprintf(line + n, sizeof(line) - (size_t)n, " +rec");
        Log("%s", line);
    }
}

// Diagnostic for the Picture Scroll wave (#75727). Logs only when a value changes. The wave manager global 45BAC40 has no site of its own,
// so it is taken relative to the mission queue, same image. Word 0 is the active wave id (90EABC), 0xFFFF = the scroll's wave.
uintptr_t WaveMgrSlot() {
    if (at::WaveMgr()) return at::WaveMgr();
    return !IsDlc2() && at::MissionQueue() ? at::MissionQueue() - 0x17E0 : 0;
}
}  // namespace
void LogEmakiWave() {
    uint64_t a = 0, ch = 0, vb = 0, ve = 0, mgr = 0, ref = 0;
    if (!Rd(at::CharMgr(), a) || !a || !Rd(a, ch) || !ch) return;
    Rd(ch + ChEmakiOff(0x2BD0), vb);
    Rd(ch + ChEmakiOff(0x2BD8), ve);
    Rd(ch + ChPreEmakiOff(0x2AA8), ref);
    uint8_t tier = 0, byte = 0, mode = 0, noItem = 0;
    Rd(ch + ChEmakiOff(0x2BEE), tier);
    Rd(ch + ChEmakiOff(0x2BEF), byte);
    Rd(ch + ChEmakiOff(0x2BF4), mode);
    Rd(ch + ChPreEmakiOff(0x2BA4), noItem);
    uint16_t active = 0;
    const uintptr_t wm = WaveMgrSlot();
    const bool mgrOk = wm && Rd(wm, mgr) && mgr && Rd(mgr, active);
    const uint32_t waves = ve >= vb ? (uint32_t)((ve - vb) / 0x28) : 0;
    uint32_t enemies = 0;
    for (uint32_t i = 0; i < waves && i < 8; ++i) {
        uint64_t eb = 0, ee = 0;
        if (Rd(vb + i * 0x28, eb) && Rd(vb + i * 0x28 + 8, ee) && ee >= eb) enemies += (uint32_t)((ee - eb) / 0x14);
    }
    // #75963: why the listed enemies do not appear. Manager: +2 wave no, +0x10 state (1 wait, 2 wake, 3 fight), +0x14 timer, +0x28 pause, members +0x38 (12 B: id, delay, wave, woken, dead).
    {
        static ULONGLONG lastFull = 0;
        static uint64_t lastSig = 0;
        const ULONGLONG now = GetTickCount64();
        uint8_t waveNo = 0, pause = 0, ready = 0;
        int32_t st = 0;
        float timer = 0;
        uint64_t mb = 0, me = 0, etab = 0, arr = 0, cnt = 0;
        if (mgrOk) { Rd(mgr + 2, waveNo); Rd(mgr + 0x10, st); Rd(mgr + 0x14, timer); Rd(mgr + 0x28, pause); Rd(mgr + 0x38, mb); Rd(mgr + 0x40, me); }
        Rd(ch + ChPreEmakiOff(0x2679), ready);
        Rd(ch + 0x48, etab);
        if (etab) { Rd(etab, arr); Rd(etab + 8, cnt); }
        const uint32_t members = me >= mb && mb ? (uint32_t)((me - mb) / 0xC) : 0;
        uint64_t sig = ((uint64_t)st << 40) ^ ((uint64_t)waveNo << 32) ^ ((uint64_t)pause << 24) ^ ((uint64_t)members << 8) ^ ready ^ ((uint64_t)active << 48);
        char ents[8][200] = {};
        for (uint32_t i = 0; i < members && i < 8; ++i) {
            uint32_t id = 0, delay = 0;
            uint8_t wn = 0, woke = 0, dead = 0;
            const uint64_t m = mb + i * 0xC;
            Rd(m, id); Rd(m + 4, delay); Rd(m + 8, wn); Rd(m + 9, woke); Rd(m + 10, dead);
            uint64_t e = 0;
            for (uint64_t k = 0; arr && k < cnt && k < 4096; ++k) {
                uint32_t kid = 0;
                if (Rd(arr + k * 0x10, kid) && kid == id) { Rd(arr + k * 0x10 + 8, e); break; }
            }
            int32_t eSt = 0, eMis = 0, e80 = 0, e88 = 0;
            uint8_t da = 0, db = 0, e0 = 0, ee = 0, f0 = 0, f4 = 0, f8 = 0;
            uint64_t actor = 0, d18 = 0, d70 = 0;
            if (e) { Rd(e, actor); Rd(e + 0x18, d18); Rd(e + 0x24, eMis); Rd(e + 0x50, eSt); Rd(e + 0x70, d70); Rd(e + 0x80, e80); Rd(e + 0x88, e88); Rd(e + EnemyEntryHiOff(0xDA), da); Rd(e + EnemyEntryHiOff(0xDB), db); Rd(e + EnemyEntryHiOff(0xE0), e0); Rd(e + EnemyEntryHiOff(0xEE), ee); Rd(e + EnemyEntryHiOff(0xF0), f0); Rd(e + EnemyEntryHiOff(0xF4), f4); Rd(e + EnemyEntryHiOff(0xF8), f8); }
            sig ^= ((uint64_t)eSt << (i * 3)) ^ ((uint64_t)woke << (i + 16)) ^ ((uint64_t)(actor != 0) << (i + 24)) ^ ((uint64_t)da << (i + 32)) ^ ((uint64_t)dead << (i + 40));
            snprintf(ents[i], sizeof(ents[i]), "id %u delay %u wave %u woke %u dead %u entry %d actor %d st %d mis %X e80 %d e88 %d da %u db %u e0 %u ee %u f0 %u f4 %u f8 %u d18 %d d70 %d", id, delay, wn, woke, dead, e ? 1 : 0, actor ? 1 : 0, eSt, eMis, e80, e88, da, db, e0, ee, f0, f4, f8, d18 ? 1 : 0, d70 ? 1 : 0);
        }
        if (sig != lastSig || now - lastFull > 10000) {
            lastSig = sig;
            lastFull = now;
            uint32_t lvA = 0, lvB = 0;
            uint64_t ms = 0;
            int32_t curm[3] = {};
            Rd(ch + ChEmakiOff(0x2BF8), lvA); Rd(ch + ChEmakiOff(0x2BFC), lvB);
            if (Rd(GameAt(Grva(kClearDbGlobal)) + 8, ms) && ms) { Rd(ms, curm[0]); Rd(ms + 4, curm[1]); Rd(ms + 8, curm[2]); }
            Log("Rematch: wave probe: state %d wave %u timer %.1f pause %u ready %u members %u, level %u/%u, current %X %X %X", st, waveNo, timer, pause, ready, members, lvA, lvB, curm[0], curm[1], curm[2]);
            for (uint32_t i = 0; i < members && i < 8; ++i) Log("Rematch: wave member %u: %s", i, ents[i]);
            static uint32_t listSig = 0;
            if (listSig != (uint32_t)(vb ^ waves)) {
                listSig = (uint32_t)(vb ^ waves);
                {
                    EmakiTab et;
                    int rec = -1;
                    if (ReadEmakiTab(et)) for (int k = 0; k < et.n; ++k) {
                        uint8_t kb = 0; uint32_t ki = 0;
                        if (Rd(et.vb + (uint64_t)k * 8, kb) && kb == byte && Rd(et.vb + (uint64_t)k * 8 + 4, ki)) { rec = (int)ki; break; }
                    }
                    if (rec >= 0 && (uint32_t)rec < et.count) {
                        const uint64_t R = et.B + 8 + (uint64_t)rec * EmakiRecStride();
                        uint32_t st0 = 0, gad = 0, box = 0; float wp[4] = {};
                        Rd(R + EmakiRecFieldOff(0x0C), st0); Rd(R + EmakiRecFieldOff(0x10), gad); Rd(R + EmakiRecFieldOff(0x14), box); Copy(wp, R + EmakiRecFieldOff(0x1C), sizeof(wp));
                        Log("Rematch: wave record %d (byte %02X): start %u gadget %u box %u warp %.0f %.0f %.0f", rec, byte, st0, gad, box, wp[0], wp[1], wp[2]);
                    }
                }
                LogEmakiRecords(vb, waves, mb, me);
            }
        }
    }
    static uint64_t last = 0;
    const uint64_t cur = ((uint64_t)waves << 48) ^ ((uint64_t)enemies << 32) ^ ((uint64_t)active << 16) ^ ((uint64_t)noItem << 8) ^ (mgrOk ? 1 : 0);
    if (cur == last) return;
    last = cur;
    Log("Rematch: scroll wave: list %u waves %u enemies, active wave %04X (manager %s), tier %02X byte %02X, mode %u, no-item %u, ref %016llX",
        waves, enemies, active, mgrOk ? "ok" : "none", tier, byte, mode, noItem, (unsigned long long)ref);
}
namespace {
bool WaveManagerState(int32_t* st) {
    uint64_t mgr = 0;
    const uintptr_t wm = WaveMgrSlot();
    if (!wm || !st || !Rd(wm, mgr) || !mgr) return false;
    return Rd(mgr + 0x10, *st);
}
bool WaveRunIsOver(int32_t st) {
    uint64_t mgr = 0, mb = 0, me = 0;
    uint8_t waveNo = 0;
    const uintptr_t wm = WaveMgrSlot();
    if (!wm || !Rd(wm, mgr) || !mgr) return false;
    if (!Rd(mgr + 2, waveNo) || !Rd(mgr + 0x38, mb) || !Rd(mgr + 0x40, me)) return false;
    const uint32_t members = me >= mb && mb ? (uint32_t)((me - mb) / 0xC) : 0;
    return rcore::WaveRunOver(st, waveNo, members);
}
bool LiveRecordWarp(float wp[4]) {
    uint64_t a = 0, ch = 0;
    if (!Rd(at::CharMgr(), a) || !a || !Rd(a, ch) || !ch) return false;
    uint8_t byte = 0;
    if (!Rd(ch + ChEmakiOff(0x2BEF), byte)) return false;
    EmakiTab et;
    if (!ReadEmakiTab(et)) return false;
    int rec = -1;
    for (int k = 0; k < et.n; ++k) {
        uint8_t kb = 0;
        uint32_t ki = 0;
        if (Rd(et.vb + (uint64_t)k * 8, kb) && kb == byte && Rd(et.vb + (uint64_t)k * 8 + 4, ki)) { rec = (int)ki; break; }
    }
    if (rec < 0 || (uint32_t)rec >= et.count) return false;
    return Copy(wp, et.B + 8 + (uint64_t)rec * EmakiRecStride() + EmakiRecFieldOff(0x1C), 16);
}
// After the scroll mission is in: warp to the live record point, then the shared offsets, until wave state is 3.
// A later return to state 1 is the clear. This does not arm BossBattleMode or a boss bar.
void WavePlaceTick(const Snap& s, ULONGLONG t) {
    if (s.st[2] || !s.player || g_wavePlace.cleared) return;
    int32_t st = 0;
    const bool ok = WaveManagerState(&st);
    const char* id = g_eRow >= 0 ? Rows()[(size_t)g_eRow].id : "waves";
    if (g_wavePlace.seenFight) {
        if (ok && WaveRunIsOver(st)) {
            g_wavePlace.cleared = 1;
            Log("Rematch: waves clear %s: state back to 1, fight ended (no boss bar)", id);
            Result("waves clear %s (state 1)", id);
        }
        return;
    }
    if (ok && st == 3) {
        g_wavePlace.seenFight = 1;
        Log("Rematch: waves fight %s: state 3 at step %d (no boss bar)", id, g_wavePlace.offset);
        Result("waves fighting %s (state 3, step %d)", id, g_wavePlace.offset);
        return;
    }
    // #78985: under the loading screen the known offset goes first and the walk is quick; a menu row never moves the player once the screen is gone.
    const int wakeStep = g_eRow >= 0 ? rcore::WaveWakeStep(Rows()[(size_t)g_eRow]) : 0;
    const uint64_t dwellMs = g_eRow >= 0 ? rcore::kWaveDwellCoverMs : rcore::kWaveDwellMs;
    const bool dwell = g_wavePlace.step >= 0 && t >= g_wavePlace.at && t - g_wavePlace.at >= dwellMs;
    const bool training = g_scrollNoWaves.load();
    const int dec = rcore::WaveNudgeDecide(g_wavePlace.step, ok ? st : 0, dwell, rcore::WaveTryCount(training, wakeStep));
    if (dec == 0 || dec == 2) return;
    if (dec == 1 && g_eRow >= 0 && !g_scrollCover && g_wavePlace.step >= 0) {
        if (!g_wavePlace.loggedStop) {
            g_wavePlace.loggedStop = 1;
            Log("Rematch: waves %s: loading screen is gone with no wave, walk stopped at try %d, the player keeps control", id, g_wavePlace.step);
        }
        return;
    }
    if (dec == 3) {
        if (!g_wavePlace.exhausted) {
            g_wavePlace.exhausted = 1;
            if (training) {
                Log("Rematch: scroll Training %s: in the arena, no waves (state %d)", id, ok ? st : -1);
                Result("training no waves %s (state %d)", id, ok ? st : -1);
            } else {
                Log("Rematch: waves %s: state stayed %d after the shared offsets", id, ok ? st : -1);
                Result("waves not started %s (state %d)", id, ok ? st : -1);
            }
        }
        return;
    }
    if (!g_wavePlace.have) {
        float live[4] = {};
        if (LiveRecordWarp(live)) {
            memcpy(g_wavePlace.base, live, sizeof live);
            g_wavePlace.have = true;
            Log("Rematch: waves %s: record warp %.0f %.0f %.0f", id, live[0], live[1], live[2]);
        } else if (g_eRow >= 0 && (Rows()[(size_t)g_eRow].warp[0] != 0.f || Rows()[(size_t)g_eRow].warp[2] != 0.f)) {
            memcpy(g_wavePlace.base, Rows()[(size_t)g_eRow].warp, sizeof g_wavePlace.base);
            g_wavePlace.have = true;
            Log("Rematch: waves %s: catalogue warp %.0f %.0f %.0f", id, g_wavePlace.base[0], g_wavePlace.base[1], g_wavePlace.base[2]);
        } else {
            if (!g_wavePlace.loggedWait) {
                g_wavePlace.loggedWait = 1;
                Log("Rematch: waves %s: record warp not readable yet", id);
            }
            return;
        }
    }
    const int next = g_wavePlace.step + 1;
    const int offset = rcore::WaveTryOffset(training, wakeStep, next);
    const rcore::WaveNudge n = rcore::WaveNudgeAt(offset);
    const float x = g_wavePlace.base[0] + n.dx;
    const float y = g_wavePlace.base[1] + n.dy;
    const float z = g_wavePlace.base[2] + n.dz;
    const int rc = CallWarp(x, y, z, g_wavePlace.base[3]);
    g_wavePlace.step = next;
    g_wavePlace.offset = offset;
    g_wavePlace.at = t;
    Log("Rematch: waves %s: warp step %d -> %.0f %.0f %.0f (%s, try %d, known step %d)", id, offset, x, y, z, rc == 0 ? "ok" : rc == 1 ? "no player" : "exception", next, wakeStep);
}

// TrackEmaki helpers (split #162669)
static __forceinline void TrackEmakiOnlineWarn(const Snap& s, ULONGLONG t) {
    if (s.online && g_map.active) {
        static ULONGLONG warned = 0;
        if (t - warned > 30000) {
            warned = t;
            Log("Rematch: WARNING online session during a redirected Picture Scroll (peers load their own map)");
            ToastF(cRed, 8000, "Boss Matches: online session during a patched Picture Scroll");
        }
    }
}
}  // namespace
// The scroll the game opened (g_eByteSeen) against the one the player picked. It is too late to stop it here, so say it.
static void ScrollTellIfOther() {
    EmakiTab tab;
    if (g_eRow < 0 || g_scB0f.load() == 2 || !ReadEmakiTab(tab)) return;  // table 2 is not the one ReadEmakiTab reads
    int got = -1;
    for (int i = 0; i < tab.n && got < 0; ++i) {
        uint8_t e[8] = {};
        if (Copy(e, tab.vb + (uint64_t)i * 8, 8) && e[0] != tab.emptyKey && e[0] == g_eByteSeen) memcpy(&got, e + 4, 4);
    }
    const Row& want = Rows()[(size_t)g_eRow];
    if (got < 0 || got == want.emakiIndex) return;  // not readable: the line above has the byte, no guess
    const char* name = "one that is not in the list";
    for (const Row& r : Rows())
        if (r.route == rcore::kE && r.emakiIndex == got) name = r.name;
    Log("Rematch: WARNING: wrong scroll: the game opened record %d (byte %02X, %s), asked for %s record %d", got, g_eByteSeen, name, want.id, want.emakiIndex);
    Result("wrong scroll: %s opened instead of %s", name, want.id);
    ToastF(cRed, 20000, "The game opened a different scroll: %s. You picked %s.", name, want.name);
}
void TrackEmaki(const Snap& s, ULONGLONG t) {
    if (StateNow() != kEmaki) return;
    if (!s.gm || !s.msOk || !s.emakiOk || s.st[3] || s.st[4]) { g_et.zeroSince = 0; return; }
    TrackEmakiOnlineWarn(s, t);
    const int ev = rcore::ETick(g_et, t, s.emaki, s.st[2] != 0);
    if (ev == 1) {
        uint64_t a = 0, ch = 0;
        if (Rd(at::CharMgr(), a) && a && Rd(a, ch) && ch) Rd(ch + ChEmakiOff(0x2BEF), g_eByteSeen);
        Log("Rematch: IN Picture Scroll mission (emaki byte %02X)%s", g_eByteSeen, g_map.active ? " - redirect live until the mission ends" : "");
        Result("in mission %s (emaki byte %02X)", g_eRow >= 0 ? Rows()[(size_t)g_eRow].id : "game's pick", g_eByteSeen);
        ScrollTellIfOther();
    } else if (ev == 2) {
        if (g_eRow >= 0) {
            const int after = CountScrollItems();
            Log("Rematch: Q6 scroll-item count %d after exit (was %d at request)", after, g_q6Count);
        }
        Log("Rematch: Picture Scroll mission ended");
        Result("exited %s", g_eRow >= 0 ? Rows()[(size_t)g_eRow].id : "game's pick");
        ToIdle("picture scroll exit", true);
    } else if (ev == 3) {
        const bool leave = s.st[2] && s.ms28 && PhaseNow() != aQuarantined && PhaseNow() != aReturning;
        Log("Rematch: the Picture Scroll never loaded in time%s", leave ? " - return queued, the game reads it only after the load ends" : " - restored");
        if (leave) {
            AttemptReturning(s);
            const int rc = CallReturn();
            AttemptReturned(rc == 0);
            Log("Rematch: exit: MissionRequestReturn during a stuck scroll load (mission 0x%X, retry %u) -> %s", s.ms28, s.ms14,
                rc ? "EXCEPTION" : "requested");
            ToIdle(rc ? "armed timeout return failed" : "armed timeout", rc == 0);
        } else {
            ToIdle("armed timeout");
        }
        Refuse("the Picture Scroll did not start (timeout, restored). If the loading screen stays, restart the game");
    }
    if (StateNow() == kEmaki && g_et.st == rcore::kEIn) WavePlaceTick(s, t);
}
void ScrollCoverTick(const Snap& s, ULONGLONG t) {
    if (!g_scrollCover) return;
    // Fight again (pc2 #78852): the screen stays up for the trip home, then ExecEmaki restarts it for the trip back.
    if (NativeAgainRow() >= 0 || RequestWord()) { g_scrollCoverIn = 0; return; }
    const bool in = g_et.st == rcore::kEIn && !s.st[2] && s.player;
    if (!in) g_scrollCoverIn = 0;
    else if (!g_scrollCoverIn) g_scrollCoverIn = t;
    const int done = rcore::ScrollCoverDone(StateNow() == kEmaki, in, g_wavePlace.seenFight != 0, g_wavePlace.exhausted != 0, g_scrollCoverIn ? t - g_scrollCoverIn : 0);
    if (!done) return;
    g_scrollCover = false;
    ScrollCoverSet(nullptr, 0);
    Log("Rematch: scroll cover off (+%llu ms, %s)", (unsigned long long)(t - g_scrollCoverAt),
        done == 1 ? "trip ended" : done == 2 ? "waves running" : done == 3 ? "walk found no wave" : "safety timeout, no wave");
}

uint32_t RematchScrollMission() { return rcore::ScrollMission(Rows(), g_emakiNoteRow); }
void PrepareScrollBag() {
    {
        const char* bagWhy = nullptr;
        if (!GroupOk("BAG", &bagWhy)) {
            Log("Scroll return: empty-bag unlock OFF - %s", bagWhy ? bagWhy : "?");
        } else {
            if (!InstallCallRetarget("call:ScrollReturnReady", (void*)&ScrollReturnReadyHook, (void**)&g_scrollReadyOrig, &bagWhy))
                Log("Scroll return: empty-bag unlock OFF - %s", bagWhy ? bagWhy : "?");
        }
    }
}
// ---- pipe command bodies (M12 #159652: split out of Command, same text) ----
// #75963 DEV: scrollctl give <hexid> <seed> <level> <b0f> | item | level <n> | b0f <n> | redirect <0|1> | state
void CmdScrollCtl(const char* line, char* reply, size_t n) {
    char a[32] = {};
    unsigned v1 = 0, v2 = 0, v3 = 0, v4 = 0;
    const char* rest = strstr(line, "scrollctl") + 9;  // the whole line: arg holds only the first word
    const int na = sscanf(rest, "%31s %x %u %u %u", a, &v1, &v2, &v3, &v4);
    if (na >= 1 && !strcmp(a, "give")) {
        if (na >= 2) g_scGiveId.store(v1);
        g_scGiveSeed.store(na >= 3 ? v2 : 1);
        g_scGiveLevel.store(na >= 4 ? v3 : 0);
        g_scGiveB0f.store(na >= 5 ? v4 : 0);
        g_scGive.store(true);
    } else if (na >= 1 && !strcmp(a, "item")) Post(kReqScroll, -1, "scrollctl");
    else if (na >= 1 && !strcmp(a, "useitem")) g_scUseItem.store(1);
    else if (na >= 1 && !strcmp(a, "noitem")) g_scUseItem.store(0);
    else if (na >= 1 && !strcmp(a, "start0")) g_scStart0.store(1);
    else if (na >= 1 && !strcmp(a, "startrow")) g_scStart0.store(0);
    else if (na >= 1 && !strcmp(a, "seedpick")) g_scSeedPick.store(1);
    else if (na >= 1 && !strcmp(a, "noseedpick")) g_scSeedPick.store(0);
    else if (na >= 2 && !strcmp(a, "keybyte")) {  // #77334 DEV: write the record's real key to charMgr +0x2BEF, redirect stays on
        uint64_t kbA = 0, kbC = 0;
        uint8_t kbOld = 0, kbNew = (uint8_t)v1;
        const bool kbOk = Rd(at::CharMgr(), kbA) && kbA && Rd(kbA, kbC) && kbC && Rd(kbC + ChEmakiOff(0x2BEF), kbOld) && WrBytes(kbC + ChEmakiOff(0x2BEF), &kbNew, 1);
        Log("Rematch: scrollctl keybyte %02X -> %02X: %s", kbOld, kbNew, kbOk ? "written" : "FAILED");
    }
    else if (na >= 1 && (!strcmp(a, "level") || !strcmp(a, "b0f") || !strcmp(a, "redirect"))) {
        unsigned d = 0;
        sscanf(rest, "%*s %u", &d);
        if (!strcmp(a, "level")) g_scLevel.store((int)d);
        else if (!strcmp(a, "b0f")) g_scB0f.store((int)d);
        else g_scNoRedirect.store(d ? 0 : 1);
    }
    snprintf(reply, n, "scrollctl level %d b0f %d redirect %d items %d", g_scLevel.load(), g_scB0f.load(), g_scNoRedirect.load() ? 0 : 1, CountScrollItems());
    return;
}

// ---- what other files may read ----
const rcore::MapPatch& EmakiMap() { return g_map; }
const rcore::ETrack& EmakiTrack() { return g_et; }
const WavePlace& WavePlaceNow() { return g_wavePlace; }
int EmakiRow() { return g_eRow; }
bool ScrollNoWaves() { return g_scrollNoWaves.load(); }
}  // namespace rematch
}  // namespace addon
