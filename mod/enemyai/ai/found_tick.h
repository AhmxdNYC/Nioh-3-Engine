// found_tick.h - the game side of found_groups.h. Part of elite.h.
#pragma once
// his row of the placement table: [actor+F8], else the game's list of placements. Taken only when it carries his own placement id
static __attribute__((noinline)) int FgRow(uint64_t c, float at[3], int* wave) {
    __try { const uint32_t id = *(uint32_t*)(c + 4); uint64_t r = *(uint64_t*)(c + 0xF8); uint32_t ri = 0; if (!id) return 0;
        if (!r || !RxRd32(r, &ri) || ri != id) { r = 0; const uint64_t c0 = HcMgr(), reg = c0 ? *(uint64_t*)(c0 + 0x48) : 0; if (!reg) return 0; const uint64_t arr = *(uint64_t*)reg, cnt = *(uint64_t*)(reg + 8); if (cnt > 20000) return 0;
            for (uint64_t i = 0; i < cnt && !r; ++i) { const uint64_t w = *(uint64_t*)(arr + i * 16 + 8); uint64_t live = 0, rec = 0; if (w && Rd64(w, &live) && live == c && Rd64(w + 0x18, &rec) && rec && RxRd32(rec, &ri) && ri == id) r = rec; }
            if (!r) return 0; }
        memcpy(at, (void*)(r + 0x40), 12); *wave = *(uint16_t*)(r + 0x1A); return fabsf(at[0]) > 100.0f || fabsf(at[2]) > 100.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void FgTick(const float* pp, uint64_t me, ULONGLONG now) {   // once a second, from ElTick
    static ULONGLONG t; static uint64_t norow[64]; static int nno; if (now - t < 1000) return; t = now; const int world = CurWorld(); if (world <= 0 || g_el_map2 < 0 || g_gh_tab >= 0) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; float p[3], at[3]; int wave = 0; uint32_t k = 0; if (!RxAliveEnemy(c, me)) continue; { const int tm = ActorTeam(c); if (tm == ActorTeam(me) || tm == 2) continue; }
        int ok = RxRd32(c, &k); for (int j = 0; j < 3 && ok; ++j) ok = RxRdF(c + 0x110 + 4 * j, &p[j]); if (!ok || (p[0] - pp[0]) * (p[0] - pp[0]) + (p[2] - pp[2]) * (p[2] - pp[2]) > 11000.0f * 11000.0f) continue;
        if (FgCovered(p[0], p[2], world) || ElNotOriginal(c) || ElNewBoss(c) || ElAmbient(c) || NpcKey(k >> 4) || SpawnDenied(k >> 4)) continue; const int kd = ElChrKind(c); if (kd < 0) continue;
        const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, (DWORD)now) : -1, fk = f >= 0 && f < RX_NFILES; if (ElCountAs(kd, fk ? kRxFileKey[f] : 0u, fk ? (unsigned)kSqFlags[f] : 0u, fk && ElFileHumanExtra(kRxFileKey[f])) < 0) continue;
        if (!FgRow(c, at, &wave)) { int s = 0; while (s < nno && norow[s] != c) ++s; if (s == nno && nno < 64) { norow[nno++] = c; ElLog("FOUND character %u at %.0f %.0f: no group near him and no placement row", k >> 4, p[0], p[2]); } continue; }
        if (wave || FgCovered(at[0], at[2], world) || GvArena(at, 4000.0f, world) >= 0) continue;
        const int q = FgAdd(at[0], at[2], kd == 1, world); if (q < 0) { static int full; if (!full++) ElLog("FOUND: %d new groups are the most", EL_NDYN); return; }
        ElLog("FOUND pocket %d at %.0f %.0f (map %X): the game placed character %u there and no group of the lists reaches him -> a group of its own", q, at[0], at[2], (unsigned)world, k >> 4); }
}
