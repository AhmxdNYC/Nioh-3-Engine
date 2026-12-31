// trips_carnage.h - the one start into the Battlefield of Carnage, for every mod (trips_abi.h version 20 carnage_start; moved from mod/carnage/carnage_game.h
// ExecCarnage, original work Zack7214). Users: Carnage Select, One boss (the bosses that only stand there as Floor Bosses).
// The whole Battlefield (Depths too) is one mission, started by the game's CarnageRequest(block*, u8 slot, u32 startOverride, params*). The game's own callers:
// the Shrine floor menu (mode 1), the Commander gate (mode 2), the Floor Boss gate (mode 3). On load the game builds the whole run from (seed, floor), so a
// Commander or the Floor Boss can be started directly. Nothing is written to the save or to progress here: the fight is the game's own, and so is what a win
// gives (it can raise the reached floor). The saves are not held. Not on a game version without DLC2's code.
#pragma once
#include "trips_carnage_calc.h"
#include "../../common/dlc_read.h"
#define TCA_REQ "48 8B C4 48 89 58 08 4C 89 48 20 88 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0 00 00 00 8A 51 04 48 8B F1 8B 09 41 8B F8"
#define TCA_TPL "48 89 5C 24 08 48 89 74 24 10 44 88 44 24 18 55 57 41 56 48 8B EC 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 8B F1 40 8A FA 48 8B 98 00 0B 00 00 48 8B 4B 20 E8 ?? ?? ?? ?? 8B D0 48 8B CB E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 80 78 2A 02"
static uintptr_t g_tca_req, g_tca_tpl;
static uintptr_t TcaScan(const char* pat) { GrPat p; const uint8_t* hit = 0; return GrParse(pat, &p) && GrScan(&p, &hit) == 1 ? (uintptr_t)hit : 0; }
static void TcaFind(void) {  // the tool's worker, once the game's code is there
    g_tca_tpl = TcaScan(TCA_TPL); g_tca_req = g_tca_tpl ? TcaScan(TCA_REQ) : 0;
    Log("CARNAGE: request +%llX, layout +%llX%s", g_tca_req ? (unsigned long long)(g_tca_req - B) : 0ull, g_tca_tpl ? (unsigned long long)(g_tca_tpl - B) : 0ull, g_tca_req ? "" : ": no start on this game version");
    if (g_tca_req) N3OwnsDlcBit(9);  // its one look through the game's code: not on a game thread
}
static int TcaReady(void) { return g_tca_req && g_tca_tpl && Grva(0x45BC420) && Grva(0x47514D0); }
static __attribute__((noinline)) int TcaTemplate(uint32_t seed, int floor) {  // game thread; -1 = fault
    __try { return ((uint8_t (*)(uint32_t, uint8_t, uint8_t))g_tca_tpl)(seed, (uint8_t)floor, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static uint32_t TcaNextSeed(void) { static uint64_t x; LARGE_INTEGER q; QueryPerformanceCounter(&q); return TcaSeed(&x, (uint64_t)q.QuadPart); }
static int TcaReached(void) {  // the highest floor of the game's own floor menu (mission state +0x58), -1 unreadable
    uint64_t mm = 0, ms = 0; uint8_t v = 0;
    return GrRd64(Grva(0x47514D0), &mm) && mm && GameRead(mm + 8, &ms, 8) && ms && GameRead(ms + 0x58, &v, 1) ? (int)v : -1;
}
static int TcaNo(const char* why) { g_tp_state = TPS_REFUSED; TpRefuse(why); return 0; }
static __attribute__((noinline)) int TcaCall(uint8_t* blk) {  // 1 = the queue holds it, 0 = it does not, -1 = the game's code faulted, -2 = the queue is full or not readable
    const size_t qSz = TrIsDlc2() ? 0x68u : 0x58u; const uint64_t queue = B + Grva(0x45BC420);
    uint8_t q[3 * 0x68]; uint32_t id = 0;
    __attribute__((aligned(16))) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};
    const int fs = GameRead(queue, q, 3 * qSz) ? TpQueueFree(q, qSz) : -1;
    if (fs < 0) return -2;
    __try { ((void (*)(uint8_t*, uint8_t, uint32_t, const uint32_t*))g_tca_req)(blk, 0, 0, p); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    if (GameRead(queue + (size_t)fs * qSz + 4, &id, 4)) Log("CARNAGE: queued mission 0x%04X in slot %d", id & 0xFFFF, fs);
    return id != 0;
}
static int TpSvcCarnage(N3CarnageReq* r) {
    char why[160] = "";
    if (!r || r->size < sizeof *r) return TcaNo("carnage_start: bad request");
    r->owner[sizeof r->owner - 1] = 0; r->seed = 0; r->shown = 0;
    if (!TcaPickOk(r->floor, r->layout, r->target)) return TcaNo("there is no such floor");
    if (!TcaReady()) return TcaNo("the Battlefield of Carnage is not in this game version");
    const char* const dlc = N3CarnageDlcWhy(r->floor, N3OwnsDlcBit(8), N3OwnsDlcBit(9));
    if (dlc) return TcaNo(dlc);
    if (N3OnlineRead() > 0) return TcaNo("online play");
    if (TpHeld()) return 0;
    if (!TpCanStart(0, why, sizeof why)) return TcaNo(why);
    const TcaSeedPick sp = TcaPickSeed(r->floor, r->layout, TcaNextSeed, TcaTemplate, 4000);
    if (sp.fault) return TcaNo("the game's layout pick faulted; nothing started");
    if (!sp.found) return TcaNo("no seed found for that Depths layout");
    __attribute__((aligned(16))) uint8_t blk[16]; const int reached = TcaReached();
    TcaBlock(blk, sp.seed, r->floor, r->target, reached);
    Log("CARNAGE from %s: CarnageRequest({seed %07X, floor %d, mode %u, slot %u, 0, reached-flag %u}), layout of floor %d after %d tries, reached floor %d", r->owner, sp.seed, r->floor, blk[5], blk[6], blk[8], sp.tpl, sp.tries, reached);
    const int rc = TcaCall(blk);
    if (rc == -2) return TcaNo("the game has other missions waiting");
    if (rc < 0) return TcaNo("the game's request faulted; restart the game before trying again");
    if (!rc) return TcaNo("the game did not queue the mission (nothing started)");
    r->seed = sp.seed; r->shown = sp.tpl; g_tp_state = TPS_IDLE;
    return 1;
}
