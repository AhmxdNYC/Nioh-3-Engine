// Gap-2 game readers (docs/dev/rewrite-feature-deps.md section 3.5 step 1).
// Same bodies as the Training copies. Needs B, Grva, and Rd64 already in scope
// (training.c includes gamerva.h, mod_base.h, and game_read.h first).
#pragma once

static uint64_t PlayerChar(void) {
    uint64_t pt = 0, pl = 0;
    if (!GrRd64(Grva(0x4745348), &pt) || !pt) return 0;   // g:PlayerTab
    const uint32_t off = TrIsDlc2() ? 0x1360u : (0xCDu * 0x18u);
    if (!Rd64(pt + off, &pl)) return 0;
    return pl;
}
static __attribute__((noinline)) int PlayerPos(float o[4]) {
    uint64_t ch = PlayerChar(); if (!ch) return 0;
    __try { memcpy(o, (void*)(ch + 0x110), 16); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// Actor table: every live actor is linked (node = actor+0xE0, next = *node) into 16 hash buckets {head,count} at [[mgr]+0xB98+8].
static __attribute__((noinline)) int Actors(uint64_t* out, int max) {
    int n = 0; uint64_t mgr = 0, bk = 0;
    __try {
        if (!GrRd64(Grva(0x4745348), &mgr) || !mgr || !Rd64(mgr + 0xB98 + 8, &bk) || !bk) return 0;
        for (int i = 0; i < 16; ++i) {
            uint64_t node = *(uint64_t*)(bk + i * 16);
            for (int guard = 0; node && guard < 4096; ++guard, node = *(uint64_t*)node)
                if (n < max) out[n++] = node - 0xE0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return n;
}

// Stage streamer (global stage mgr [45B9E58]; sub = +0x500: byte +0 world, u32 +4 main cell, u8 +0x389 init state 0..5).
static uint64_t StageMgr(void) { uint64_t s = 0; GrRd64(Grva(0x45B9E58), &s); return s; }
static int StageState(void) { uint64_t s = StageMgr(); return s ? *(uint8_t*)(s + 0x500 + 0x389) : -1; }
static int CurWorld(void) { uint64_t s = StageMgr(); return s ? *(uint8_t*)(s + 0x500) : -1; }
static const uint8_t* GameState(void) { uint64_t gm = 0; GrRd64(Grva(0x4759910), &gm); return gm ? (const uint8_t*)(gm + (TrIsDlc2() ? 0x590u : 0x588u)) : 0; }  // [2] loading, [3]/[4] paused
static __attribute__((noinline)) uint32_t SeqState(void) { uint32_t v = 0xFFFFFFFF; const uint32_t r = Grva(0x45BA21C); if (!r) return v; __try { v = *(volatile uint32_t*)(B + r); } __except (EXCEPTION_EXECUTE_HANDLER) { } return v; }
static uint64_t ActorByHandle(uint32_t h) { uint64_t cur[1024]; int n = Actors(cur, 1024); for (int i = 0; i < n; ++i) if (*(uint32_t*)(cur[i] + 4) == h) return cur[i]; return 0; }
