// dlc_read.h - DLC ownership and mission-record reads, game memory only (no game-code call, no hook). C and C++.
// One copy for every user: the Bosses tool (summon can()), Training (training_session.h TrMissionRec / TrOwnsDlcBit) and Boss
// Rematch (rematch.cpp FindMissionRecord / OwnsDlcBit). Moved here from those two files, which carried the same scan twice.
//   N3MissionRec(gdata, id): the mission's 0x198-byte record in the live table behind gdata (v2.02 RVA 45B9E30 through Grva, the
//     caller's own resolve): root -> dm -> tab, open-addressing map at dm+0x20 (the game's 377C10 / MissionIdToIndex 377B8C hash).
//     Record fields used: +0x15A type (2 = field), +0x15C level key, +0x160 era (8 = Keian / DLC1, 9 = Shimabara / DLC2).
//   N3OwnsDlcBit(bit): System::HasDLC1 / HasDLC2 share one bitset read (index 8 / 9). Found by its instruction bytes in the image
//     (any build: 0x605300 on v2.02, 0x58129C on DLC2); the bitset and IsTrial's flag are the RIP targets inside them. A trial is
//     not owned. 1 owned, 0 not owned, -1 unreadable (a miss is retried after 2 s: the image may still be packed).
// Which DLC a character or a scroll arena belongs to: common/dlc_own.h. Pure DLC lock rules (which message for which era): common/boss_catalog.h (n3cat::DlcLockMessage / DlcLockCore).
#ifndef N3_DLC_READ_H
#define N3_DLC_READ_H
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "dlc_own.h"

#if defined(__cplusplus)
#define N3DL_FN static inline
#else
#define N3DL_FN static __attribute__((unused))
#endif

#if defined(_MSC_VER) && !defined(__clang__)
#define N3DL_NOINLINE __declspec(noinline)
#else
#define N3DL_NOINLINE __attribute__((noinline))
#endif

N3DL_FN N3DL_NOINLINE int N3DlRd(void* dst, uintptr_t src, size_t n) {
    if (src < 0x10000ull) return 0;
    __try { memcpy(dst, (const void*)src, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
N3DL_FN int N3DlRd64(uintptr_t a, uint64_t* o) { *o = 0; return N3DlRd(o, a, 8); }

// gdata = the absolute address of the data-manager root pointer (B + Grva(0x45B9E30)); 0 = not found
typedef struct { uint64_t tab, begin, cap; uint32_t count, empty; } N3MissionMap;
N3DL_FN int N3MissionMapRead(uintptr_t gdata, N3MissionMap* m) {
    uint64_t root = 0, dm = 0, tab = 0, map = 0, begin = 0, end = 0, bytes, cap;
    uint32_t count = 0, empty = 0;
    if (!gdata) return 0;
    if (!N3DlRd64(gdata, &root) || !root || !N3DlRd64((uintptr_t)root, &dm) || !dm || !N3DlRd64((uintptr_t)dm, &tab) || !tab) return 0;
    if (!N3DlRd(&count, (uintptr_t)(tab + 4), 4) || count == 0 || count > 4096) return 0;
    if (!N3DlRd64((uintptr_t)(dm + 0x20), &map) || !map || !N3DlRd(&empty, (uintptr_t)(map + 4), 4) || !N3DlRd64((uintptr_t)(map + 8), &begin) ||
        !N3DlRd64((uintptr_t)(map + 0x10), &end) || end <= begin) return 0;
    bytes = end - begin;
    if (bytes < 8 || (bytes & 7)) return 0;
    cap = bytes >> 3;
    if (!cap || cap > 200000) return 0;
    m->tab = tab; m->begin = begin; m->cap = cap; m->count = count; m->empty = empty;
    return 1;
}
// 1 = *rec is the record, 0 = the map has no such id, -1 = unreadable
N3DL_FN int N3MissionLookup(const N3MissionMap* m, uint32_t id, uint64_t* rec) {
    uint64_t slot, step;
    uint32_t h, c, hash;
    *rec = 0;
    if (!id || id > 0xFFFFu || id == m->empty) return -1;
    h = (id * 9u) & 0x7FFFFFFFu;
    c = h ^ (h >> 11);
    hash = ((c << 15) + c + (id >> 16)) & 0x7FFFFFFFu;
    slot = hash % m->cap;
    for (step = 0; step < m->cap; ++step) {
        uint32_t pair[2] = {0, 0};
        if (!N3DlRd(pair, (uintptr_t)(m->begin + slot * 8), 8)) return -1;
        if (pair[0] == id) {
            if (pair[1] >= m->count) return -1;
            *rec = m->tab + 8 + (uint64_t)pair[1] * 0x198;
            return 1;
        }
        if (pair[0] == m->empty) return 0;
        if (++slot >= m->cap) slot = 0;
    }
    return 0;
}
N3DL_FN uint64_t N3MissionRec(uintptr_t gdata, uint32_t id) {
    N3MissionMap m; uint64_t rec = 0;
    return N3MissionMapRead(gdata, &m) && N3MissionLookup(&m, id, &rec) == 1 ? rec : 0;
}
// "Not there" may only be believed when this code reads the running game's map right: every id the map holds is found again by its hash,
// and the map is filled (at least half as many ids as the table has rows). Anything else (another layout, a table still loading) = 0.
// A good map is checked once; a changed one again.
N3DL_FN int N3MissionMapSound(const N3MissionMap* m) {
    static N3MissionMap good;
    uint64_t i, rec; uint32_t used = 0;
    if (good.cap && !memcmp(&good, m, sizeof good)) return 1;
    for (i = 0; i < m->cap; ++i) {
        uint32_t pair[2] = {0, 0};
        if (!N3DlRd(pair, (uintptr_t)(m->begin + i * 8), 8)) return 0;
        if (pair[0] == m->empty) continue;
        if (N3MissionLookup(m, pair[0], &rec) != 1) return 0;
        ++used;
    }
    if (used < 8 || used * 2 < m->count) return 0;
    good = *m;
    return 1;
}
// era byte (+0x160), N3_ERA_MISSING = this game has no such mission, -1 = unreadable
N3DL_FN int N3MissionEra(uintptr_t gdata, uint32_t id) {
    N3MissionMap m; uint64_t rec = 0; uint8_t era = 0; int r;
    memset(&m, 0, sizeof m);
    if (!N3MissionMapRead(gdata, &m)) return -1;
    r = N3MissionLookup(&m, id, &rec);
    if (r == 1) return N3DlRd(&era, (uintptr_t)(rec + 0x160), 1) ? (int)era : -1;
    return r == 0 && N3MissionMapSound(&m) ? N3_ERA_MISSING : -1;
}

// HasDLC prologue: 48 83 EC 28 4C 8B 05 <bitset disp32> 4D 85 C0 74 ?? E8 <IsTrial rel32> 84 C0. Three other prologues share the head
// but call a different function; HasDLC is the one whose call target starts mov rax, [rip+disp] (IsTrial). One match only, else -1.
N3DL_FN int N3DlcGateLocal(const uint8_t* b, int32_t* bitDisp, int32_t* trialRel) {
    static const uint8_t head[7] = {0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0x05};
    if (memcmp(b, head, 7) != 0 || b[11] != 0x4D || b[12] != 0x85 || b[13] != 0xC0 || b[14] != 0x74 || b[16] != 0xE8 || b[21] != 0x84 || b[22] != 0xC0) return 0;
    memcpy(bitDisp, b + 7, 4); memcpy(trialRel, b + 17, 4);
    return 1;
}
// Scan the game image once. hits = matches found (1 = resolved). 1 = *bitset / *trialFlag set.
N3DL_FN int N3DlcGateResolve(uint64_t* bitset, uint64_t* trialFlag, int* hitsOut) {
    const uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
    uint32_t pe = 0, sz = 0, off;
    int hits = 0; int32_t bitDisp = 0; uint64_t at = 0, flag = 0;
    uint8_t* chunk;
    *hitsOut = 0;
    if (!base || !N3DlRd(&pe, base + 0x3C, 4) || pe < 0x40 || pe > 0x1000 || !N3DlRd(&sz, base + pe + 0x50, 4) || sz < 0x100000 || sz > 0x8000000) return 0;
    chunk = (uint8_t*)malloc(0x10000 + 32);
    if (!chunk) return 0;
    for (off = 0x1000; off + 24 < sz && hits <= 1; off += 0x10000) {
        const uint32_t n = (sz - off) < (0x10000u + 32u) ? (sz - off) : (0x10000u + 32u);
        uint32_t lim, i;
        if (n < 24 || !N3DlRd(chunk, base + off, n)) continue;
        lim = (n - 24) < 0x10000u ? (n - 24) : 0x10000u;
        for (i = 0; i < lim; ++i) {
            int32_t bd = 0, tr = 0, td = 0; uint8_t th[8] = {0}; uint64_t fn, tf;
            if (!N3DlcGateLocal(chunk + i, &bd, &tr)) continue;
            fn = base + off + i + 21 + (int64_t)tr;
            if (!N3DlRd(th, (uintptr_t)fn, 7) || th[0] != 0x48 || th[1] != 0x8B || th[2] != 0x05) continue;
            memcpy(&td, th + 3, 4);
            tf = fn + 7 + (int64_t)td;
            if (tf <= 0x10000) continue;
            at = base + off + i; bitDisp = bd; flag = tf;
            if (++hits > 1) break;
        }
    }
    free(chunk);
    *hitsOut = hits;
    if (hits != 1) return 0;
    *bitset = at + 11 + (int64_t)bitDisp;
    *trialFlag = flag;
    return *bitset > 0x10000;
}
// onResolve(hits) is called after each scan attempt (the caller logs / writes its Report line); NULL = silent.
N3DL_FN int N3OwnsDlcBitEx(int bit, void (*onResolve)(int hits, uint64_t bitset, uint64_t trialFlag)) {
    static uint64_t bitset = 0, trialFlag = 0;
    static int ready = 0;
    static ULONGLONG retryAt = 0;
    uint64_t tobj = 0, obj = 0, q = 0; uint8_t tflag = 0;
    if (bit < 0 || bit > 127) return -1;
    if (!ready) {
        const ULONGLONG now = GetTickCount64();
        uint64_t b = 0, t = 0; int hits = 0, ok;
        if (retryAt && now < retryAt) return -1;
        ok = N3DlcGateResolve(&b, &t, &hits);
        if (onResolve) onResolve(hits, b, t);
        if (!ok) { retryAt = now + 2000; return -1; }
        bitset = b; trialFlag = t; ready = 1;
    }
    if (N3DlRd64((uintptr_t)trialFlag, &tobj) && tobj && N3DlRd(&tflag, (uintptr_t)(tobj + 0x3C), 1) && tflag) return 0;
    if (!N3DlRd64((uintptr_t)bitset, &obj) || !obj) return 0;
    if (!N3DlRd64((uintptr_t)(obj + (uint64_t)(bit >> 6) * 8 + 8), &q)) return -1;
    return (int)((q >> (unsigned)(bit & 63)) & 1);
}
N3DL_FN int N3OwnsDlcBit(int bit) { return N3OwnsDlcBitEx(bit, NULL); }
// N3_BLOCK_*: a mission is locked when its era is 8 / 9 and that DLC is confirmed not owned, or when this game has no such mission
// (unreadable never locks). `mission` must be a mission id: a character id is not in the table either.
N3DL_FN int N3DlcBlockMission(uintptr_t gdata, uint32_t mission) {
    const int era = N3MissionEra(gdata, mission);
    if (era == 8) return N3OwnsDlcBit(8) == 0;
    if (era == 9) return N3OwnsDlcBit(9) == 0;
    return era == N3_ERA_MISSING ? N3_BLOCK_NOT_IN_GAME : N3_BLOCK_NONE;
}
// A character by its arena missions: not owned when every one is blocked and one of them by that. Missing missions alone say nothing about
// the character (some stand in a newer DLC's missions only here, but are in the older game too): chr_present.h N3BlockChr looks him up.
N3DL_FN int N3BlockAll(const int* block, int n) {
    int i, r = N3_BLOCK_NONE;
    for (i = 0; i < n; ++i) { if (!block[i]) return N3_BLOCK_NONE; if (block[i] == N3_BLOCK_NOT_OWNED) r = N3_BLOCK_NOT_OWNED; }
    return r;
}
// The DLCs that are confirmed not owned, as bits of dlc_own.h. Asked anew once a second. Unreadable = not in it.
N3DL_FN uint32_t N3DlcShutBits(void) {
    static volatile LONG bits; static volatile LONG64 at;
    const LONG64 now = (LONG64)GetTickCount64();
    if (!at || now - at >= 1000) { bits = (LONG)N3DlcShutOf(N3OwnsDlcBit(8), N3OwnsDlcBit(9)); at = now; }
    return (uint32_t)bits;
}
// N3_BLOCK_*: a character / a Picture Scroll arena that only a DLC the player does not own has
N3DL_FN int N3ChrDlcBlock(uint32_t chr) { return N3DlcMaskShut(N3ChrDlcMask(chr), N3DlcShutBits()) ? N3_BLOCK_NOT_OWNED : N3_BLOCK_NONE; }
N3DL_FN int N3ScrollDlcBlock(int record) { return N3DlcMaskShut(N3ScrollDlcMask(record), N3DlcShutBits()) ? N3_BLOCK_NOT_OWNED : N3_BLOCK_NONE; }

#endif
