// iframe_tick.h - the game side of iframe.h: reads whether you can be hit right now. Called once per frame before the attack slots.
#pragma once
static uint32_t g_if_a, g_if_c, g_if_d; static uint8_t (*g_if_fn)(uint64_t);
static void IfInstall(void) {   // every offset out of the game's code: the contact handler (nothing hits him) and "cannot be damaged" name the same field
    static AiPat P[2] = {{"44 38 83 ?? ?? ?? ?? 0F 85 ?? ?? ?? ?? 48 8B 83 ?? ?? ?? ?? 48 8B 48 08 44 38 81 ?? ?? ?? ?? 0F 85"},
        {"80 B9 ?? ?? ?? ?? 00 75 10 48 8B 89 ?? ?? ?? ?? 48 8B 49 08 E9 ?? ?? ?? ?? B0 01 C3 48 89 5C 24 08 57 48 83 EC 20 48 8B F9 E8"}};
    if (!g_if_on) { Log("IFRAME off ([GroupAI] RespectIFrames 0)"); return; }
    AiFind(P, 2);
    if (P[0].hits == 1) { memcpy(&g_if_a, P[0].at + 3, 4); memcpy(&g_if_c, P[0].at + 27, 4); }
    if (P[1].hits == 1) { memcpy(&g_if_d, P[1].at + 2, 4); g_if_fn = (uint8_t (*)(uint64_t))P[1].at; }
    if (g_if_a > 0x20000u || g_if_c > 0x20000u || g_if_d > 0x20000u) g_if_a = g_if_c = g_if_d = 0;
    if (!g_if_a && !g_if_d) { g_if_on = 0; Log("IFRAME off: the game's hit tests were found %d / %d times", P[0].hits, P[1].hits); return; }
    Log("IFRAME: nobody starts an attack on you while you could not be hit for %d ms (hit handler +%X / +%X, no damage +%X, test exe+%llX)", g_if_min, g_if_a, g_if_c, g_if_d, g_if_fn ? (unsigned long long)((uint64_t)g_if_fn - B) : 0ull);
}
// your damage collisions in the collision pool: none left, or only kinds the hit handler never hits = nothing can touch you. base = how many you normally have
static __attribute__((noinline)) int IfHurtOff(uint64_t me) {
    static uint64_t who; static int base; if (who != me) { who = me; base = 0; }
    uint64_t pool = 0; const uint32_t g = Grva(0x45C6F38); int n = 0, off = 0; if (!g || !GrRd64(g, &pool) || !pool) return 0;
    __try {
        for (int i = 0; i < 0xFA0; ++i) { const uint64_t o = *(volatile uint64_t*)(pool + 0x20 + (uint64_t)i * 8); if (!o || *(volatile uint64_t*)(o + 8) != me) continue;
            const uint64_t sh = *(volatile uint64_t*)o; if (!sh || !(*(volatile uint32_t*)(sh + 0x10) & 0x3FFFC0u)) continue;
            const uint64_t def = *(volatile uint64_t*)(o + 0xB0); const int t = def ? *(volatile int32_t*)(def + 0x14) : -1; ++n; off += t == 0x17 || t == 0x19; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (n > base && !off) base = n;
    return base > 0 && (n == 0 || off == n);
}
static __attribute__((noinline)) uint32_t IfRaw(uint64_t me, int fight) {
    uint32_t r = 0; const uint64_t ct = RxCtrl(me);
    __try { if (g_if_a && *(volatile uint8_t*)(me + g_if_a)) r |= IF_ACTOR; if (g_if_c && ct && *(volatile uint8_t*)(ct + g_if_c)) r |= IF_CTRL; if (g_if_d && *(volatile uint8_t*)(me + g_if_d)) r |= IF_NODMG;
        if (g_if_fn && ct && g_if_fn(me)) r |= IF_FN; } __except (EXCEPTION_EXECUTE_HANDLER) { g_if_fn = 0; }
    if (fight && IfHurtOff(me)) r |= IF_HURT;
    return r;
}
static int SuTick(ULONGLONG now) {   // stun.h: in a run, may somebody start an attack at you?
    static SuState s; static int was, mo; static LONG n0; static ULONGLONG t0; const uint64_t me = g_ai_run && g_ga_enable ? PlayerChar() : 0, row = me ? RxRow(RxCtrl(me)) : 0; uint16_t m = 0;
    const int on = SuStep(&s, row && RxRd16(row + 0x20, &m), m, now);
    if (on && !was) { mo = m; n0 = g_su_n + g_if_n; t0 = now; }
    if (was && !on) { static int nl; if (nl < 400) { ++nl; Log("STUN you were stunned for %llu ms (motion %d): %ld attack starts held back", now - t0, mo, g_su_n + g_if_n - n0); } }
    was = on; InterlockedExchange(&g_su_on, on); return on;
}
static void IfTick(void) {
    static IfState s; static int was, held; static uint32_t act; static LONG n0; static ULONGLONG last;
    const ULONGLONG now = GetTickCount64(); if (now == last) return; last = now; const int stun = SuTick(now);
    if (!g_if_on || !g_ga_enable) { g_if_safe = stun; g_if_hold = 0; g_if_ms = 0; return; }
    const uint64_t me = PlayerChar(); if (!me) { g_if_safe = g_if_hold = 0; g_if_ms = 0; s.since = 0; return; }
    const uint64_t bits0 = s.bits; const uint32_t a = ActIdOf(RxCtrl(me)); const int ms = IfStep(&s, me, IfRaw(me, g_ga_tab.live > 0), now), h = IfHolds(ms, IfMin(a, g_if_min));
    if (h && !held) { act = a; n0 = g_if_n; } held = h;
    if (!ms && was >= g_if_min) { static int nl; if (nl < 400) { ++nl; Log("IFRAME you could not be hit for %d ms (act 0x%X, tests 0x%X)%s: %ld attack starts held back", was, act, (unsigned)bits0, was >= IF_CAP_MS ? ", too long to be true, ignored after 8 s" : "", g_if_n - n0); } }
    was = ms; g_if_safe = h || stun; g_if_hold = h; g_if_ms = ms < IF_CAP_MS ? ms : 0;
}
