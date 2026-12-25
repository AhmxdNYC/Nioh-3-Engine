// player_read.h - read-only game readers of the player's i-frames, Ki window / Ki pulse and the RB button, and of a Ki pool.
// T-static tool (no hooks, no globals that must be unique): each meter that needs them compiles its own copy, so the Style Meter
// reads the player itself and never needs the Frame Meter loaded (user rules 3 / 13). Moved verbatim out of frame_meter_game.h and
// negki_meter_game.h. Pure rules: common/player_read_calc.h, common/player_iframe_calc.h.
// Needs (from the includer): B, Grva, GrRd64, Rd64, Log, TrIsDlc2, ActorCtrl, ControllerFeaturesOn(), N3XInputRaw (common/xinput_raw.h).
#ifndef N3_PLAYER_READ_H
#define N3_PLAYER_READ_H
#include "player_read_calc.h"
#include "player_iframe_calc.h"
// Player KiTick K+0x74 (status = [actor+0x3A0], K = status+0x98). Read only. 1 while the 30-tick window is counting down.
static __attribute__((noinline)) int FmPlayerKiOpen(uint64_t actor) {
    uint64_t st = 0; float kt = -1.f;
    if (!actor || !Rd64((uintptr_t)actor + 0x3A0, &st) || !st) return 0;
    __try { kt = *(volatile float*)(st + 0x98 + 0x74); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return FmKiWindowOpen(kt);
}
static __attribute__((noinline)) int FmKpCtrl(uint64_t actor, uint64_t ctrl, uint64_t* x1060, int* same) {
    uint64_t a = 0;
    *x1060 = 0; *same = 0;
    if (!ctrl) return 0;
    __try { *x1060 = *(volatile uint64_t*)(ctrl + 0x1060); a = *(volatile uint64_t*)(ctrl + 0xE0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    *same = a == actor;
    return 1;
}
static int g_fm_ki_quiet;  // style meter #126502: 1 while it calls FmPlayerKiLanded with no player row (no KI PULSE log lines)
// KiTick +0x5C and current Ki. Read only. 1 on the tick a pulse lands (see FmKiPulseStep).
// v2: window K+0x74, pool K+0x5C, Ki status+0xAC (see FmKiPulseStep2).
static __attribute__((noinline)) int FmPlayerKiLanded(uint64_t actor, float* ktOut, float* kiOut, float* t74Out) {
    static uint64_t who = 0;
    static FmPulseWatch w;
    static float pt7c = -1.f, pstored = 0.f;
    uint64_t st = 0;
    float kt = 0.f, ki = 0.f, t74 = -1.f, t7c = -1.f, stored = 0.f, pt74, ppool, pki;
    int landed = 0;
    if (!actor || actor != who) { who = actor; memset(&w, 0, sizeof w); pt7c = -1.f; }
    if (ktOut) *ktOut = 0.f;
    if (kiOut) *kiOut = 0.f;
    if (t74Out) *t74Out = -1.f;
    if (!actor || !Rd64((uintptr_t)actor + 0x3A0, &st) || !st) { memset(&w, 0, sizeof w); return 0; }
    __try {
        kt = *(volatile float*)(st + 0x98 + 0x5C);
        t74 = *(volatile float*)(st + 0x98 + 0x74);
        ki = *(volatile float*)(st + 0xAC);
        t7c = *(volatile float*)(st + 0x98 + 0x7C);
        stored = *(volatile float*)(st + 0x98 + 0x58);
    } __except (EXCEPTION_EXECUTE_HANDLER) { memset(&w, 0, sizeof w); return 0; }
    if (ktOut) *ktOut = kt;
    if (kiOut) *kiOut = ki;
    if (t74Out) *t74Out = t74;
    pt74 = w.t74; ppool = w.pool; pki = w.ki;
    landed = FmKiPulseStep2(&w, t74, kt, ki);
    {
        const int grade = FmKiPulseGrade(pt74, t74, pki, ki, 1.f, pt7c);
        if (grade && !g_fm_ki_quiet) {
            uint64_t ctrl = 0, x1060 = 0; int same = 0, cok = 0;
            if ((ctrl = ActorCtrl((uintptr_t)actor))) cok = FmKpCtrl(actor, ctrl, &x1060, &same);
            Log("KI PULSE grade %s: window %.2f -> %.2f, after-time %.2f -> %.2f, stored %.1f -> %.1f, Ki %.1f -> %.1f (+%.1f), pool %.1f, x1060 %016llX bit19 %d (%s)",
                grade == 2 ? "perfect" : "full", pt74, t74, pt7c, t7c, pstored, stored, pki, ki, ki - pki, ppool,
                (unsigned long long)x1060, (int)((x1060 >> 0x19) & 1), !cok ? "ctrl unread" : same ? "ctrl ok" : "ctrl+0xE0 != actor");
        }
    }
    pt7c = t7c; pstored = stored;
    if (landed && !g_fm_ki_quiet) Log("KI PULSE land: window %.1f -> %.1f, pool %.1f -> %.1f, Ki %.1f -> %.1f", pt74, t74, ppool, kt, pki, ki);
    return landed;
}
// #35176 i-frames (notes/iframes.md). Read only. 1 while a flag the game's own hit / damage gates test is set:
//   actor+0xABC0 (contact handler 117A6D0 returns: no hit), ctrl+0xEB1 (Character::SetNoHitInvincible, 117A7B6: no hit),
//   ctrl+0xEB0 (Character::SetNoDamageInvincible) and actor+0xADB1 (NoDamageMode) read by IsNoDamage 2A343C: no damage.
// ctrl = [[actor+0x3B0]+8]. Dodge i-frames are probably hurtbox-based and NOT covered by these flags (unproven; the probe below is for that).
static __attribute__((noinline)) int FmPlayerNoDmg(uint64_t actor, uint64_t ctrl) {
    int r = 0;
    if (!actor || !ctrl) return 0;
    const uint32_t ad = TrIsDlc2() ? 0x10u : 0u, cd = TrIsDlc2() ? 4u : 0u;
    __try {
        r = *(volatile uint8_t*)(actor + 0xABC0u + ad) || *(volatile uint8_t*)(actor + 0xADB1u + ad) || *(volatile uint8_t*)(ctrl + 0xEB0u + cd) || *(volatile uint8_t*)(ctrl + 0xEB1u + cd);
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}
// human #37361: bits for the I-FR row from the probe bytes (ctrl+0xEAA = COND4 / outside reverser byte, ctrl+0xEA5 = guard, ctrl+0xEA7). Read only.
static __attribute__((noinline)) int FmPlayerFlagBits(uint64_t ctrl) {
    int r = 0;
    if (!ctrl) return 0;
    const uint32_t cd = TrIsDlc2() ? 4u : 0u;
    __try {
        if (*(volatile uint8_t*)(ctrl + 0xEAAu + cd)) r |= FMF_EAA;
        if (*(volatile uint8_t*)(ctrl + 0xEA5u + cd)) r |= FMF_GUARD;
        if (*(volatile uint8_t*)(ctrl + 0xEA7u + cd)) r |= FMF_EA7;
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}
// #35176 hurtbox side. The collision pool [45C6F38]+0x20+i*8 (0xFA0 slots) holds attack and damage (hurtbox) collision objects:
// obj+0 = shape (shape+0x10 = category mask, damage = 0x3FFFC0, attack = 0x440003F), obj+8 = owner actor, obj+0xD4 flags, obj+0xD8 part,
// obj+0xB0 = def (def+0x14 = type). The contact handler 117A6D0 never hits a damage collision whose def type is 0x17 or 0x19, and an object
// that is not in the pool cannot be touched at all. Read only. Fills a summary of the player's damage collisions; returns their count (-1 = no pool).
typedef struct { int n, off; uint32_t d4or, d4and, types; uint64_t m18or; char sig[480]; } FmHurt;
static __attribute__((noinline)) int FmHurtScan(uint64_t actor, FmHurt* h) {
    uint64_t pool = 0; int o = 0;
    memset(h, 0, sizeof *h); h->d4and = 0xFFFFFFFFu;
    if (!actor || !GrRd64(Grva(0x45C6F38), &pool) || !pool) return -1;
    __try {
        for (int i = 0; i < 0xFA0; ++i) {
            const uint64_t obj = *(volatile uint64_t*)(pool + 0x20 + (uint64_t)i * 8);
            if (!obj || *(volatile uint64_t*)(obj + 8) != actor) continue;
            const uint64_t shape = *(volatile uint64_t*)obj;
            if (!shape) continue;
            const uint32_t m10 = *(volatile uint32_t*)(shape + 0x10);
            if (!(m10 & 0x3FFFC0u)) continue;
            const uint64_t m18 = *(volatile uint64_t*)(shape + 0x18);  // collides-with mask (0xB9B38 / 0xA11340)
            h->m18or |= m18;
            const uint32_t d4 = *(volatile uint32_t*)(obj + 0xD4), d8 = *(volatile uint32_t*)(obj + 0xD8);
            const uint64_t def = *(volatile uint64_t*)(obj + 0xB0);
            const int type = def ? *(volatile int32_t*)(def + 0x14) : -1;
            h->n++; h->d4or |= d4; h->d4and &= d4;
            if (type == 0x17 || type == 0x19) h->off++;
            if (type >= 0 && type < 32) h->types |= 1u << type;
            if (o < (int)sizeof h->sig - 64) o += snprintf(h->sig + o, sizeof h->sig - o, " %d:%X/%X/%X/%llX/t%d", i, d4, d8, m10, (unsigned long long)m18, type);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    if (!h->n) h->d4and = 0;
    return h->n;
}
// Candidate i-frame from the hurtbox (UNPROVEN as the dodge mechanism, see notes/iframes.md): the player owns hurtbox objects normally,
// so "none left" or "every one has a no-hit def type" means attacks cannot connect. `base` = the count seen while idle (>0).
// m18seen = the hurtboxes of this actor were seen colliding with attack categories before (so a mask without them is a change, not the norm).
static int FmHurtOff(const FmHurt* h, int n, int base, int m18seen) { return n >= 0 && base > 0 && (n == 0 || h->off == n || (m18seen && n > 0 && !(h->m18or & 0x440003Full))); }

// #35411 empty-area probe (notes/iframes.md "Empty-area probe"). FmiEval runs every player tick while the player meter is on (also without
// IFrameProbe, because the stripe uses it): the defender-side "no damage" predicates of the hit / damage pipeline, evaluated on the player
// with no enemy and no hit. Game functions called (all checked in the disassembly: loads, compares and calls to each other only, no store
// except their own stack frame): 2A3264 (cannot be damaged, hit type in edx), 481290, 866490, 876130 (condition 4), 2A3764. Everything else
// is re-implemented from the decompile with plain loads. NOT evaluated: the buff vcall of IsNoDamage (ctrl vtbl +0x138 -> F6878 -> +0x208 =
// F68D8, 2.6 KB frame, not proven pure) and the rest of the defence state 2A34F8 (vcalls). The probe logs the vtable slots once instead.
// Entry bytes of the called functions (from re/Nioh3.dump.exe). If one differs (another game version), no game function is called.
static int FmiCodeOk(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    static const uint8_t k264[11] = {0x48, 0x83, 0xEC, 0x28, 0x44, 0x8B, 0xDA, 0x4C, 0x8B, 0xD1, 0xE8};
    static const uint8_t k290[14] = {0x48, 0x8B, 0x81, 0xE8, 0x00, 0x00, 0x00, 0x45, 0x33, 0xC0, 0x48, 0x85, 0xC0, 0x74};
    static const uint8_t k490[10] = {0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xA8, 0x00, 0x00, 0x00};
    static const uint8_t k130[13] = {0x48, 0x8B, 0x81, 0xE0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x90, 0xA0, 0x03, 0x00};
    static const uint8_t k764[13] = {0x48, 0x8B, 0x81, 0xE0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x90, 0xA0, 0x03, 0x00};
    __try {
        ok = !memcmp((void*)(B + Grva(0x2A3264)), k264, sizeof k264) && !memcmp((void*)(B + Grva(0x481290)), k290, sizeof k290) && !memcmp((void*)(B + Grva(0x866490)), k490, sizeof k490)
            && !memcmp((void*)(B + Grva(0x876130)), k130, sizeof k130) && !memcmp((void*)(B + Grva(0x2A3764)), k764, sizeof k764);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    Log("IFRAMEPR predicate functions 2A3264/481290/866490/876130/2A3764: %s", ok ? "bytes match, called read-only" : "bytes differ, only the re-implemented bits are used");
    return ok;
}
typedef uint64_t (*FmiFn1)(uint64_t);
typedef uint64_t (*FmiFn2)(uint64_t, int);
typedef struct { uint32_t mask, r18, s48; uint64_t a8, ae0, ea0, eb0, s2dc8, rec, q0; uint16_t next, recAct; uint8_t abc0, adb1; int ok, called; } FmiState;
static __attribute__((noinline)) void FmiEval(uint64_t actor, uint64_t ctrl, int hurtOff, FmiState* s) {
    uint64_t st = 0, stat = 0, x15 = 0, e0 = 0; uint8_t x15b = 0;
    memset(s, 0, sizeof *s);
    if (!actor || !ctrl) return;
    __try {
        e0 = *(volatile uint64_t*)(ctrl + 0xE0);
        stat = *(volatile uint64_t*)(actor + 0x3A0);
        st = *(volatile uint64_t*)(ctrl + 0xE8);
        if (st) s->rec = *(volatile uint64_t*)(st + 0x20);
        if (s->rec) { s->q0 = *(volatile uint64_t*)s->rec; s->r18 = *(volatile uint32_t*)(s->rec + 0x18); s->recAct = *(volatile uint16_t*)(s->rec + 0x0C); s->next = *(volatile uint16_t*)(s->rec + 0xE0); }
        if (stat) { s->s48 = *(volatile uint32_t*)(stat + 0x48); s->s2dc8 = *(volatile uint64_t*)(stat + 0x2DC8); }
        const uint32_t ad = TrIsDlc2() ? 0x10u : 0u, cd = TrIsDlc2() ? 4u : 0u;
        s->a8 = *(volatile uint64_t*)(ctrl + 0xA8); s->ae0 = *(volatile uint64_t*)(ctrl + 0xAE0);
        s->ea0 = *(volatile uint64_t*)(ctrl + 0xEA0u + cd); s->eb0 = *(volatile uint64_t*)(ctrl + 0xEB0u + cd);
        x15 = *(volatile uint64_t*)(ctrl + 0x15D8); if (x15) x15b = *(volatile uint8_t*)(x15 + 2);
        s->abc0 = *(volatile uint8_t*)(actor + 0xABC0u + ad); s->adb1 = *(volatile uint8_t*)(actor + 0xADB1u + ad);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    s->ok = 1;
    const uint8_t* ea = (const uint8_t*)&s->ea0; const uint8_t* eb = (const uint8_t*)&s->eb0;  // ea[k] = ctrl+0xEA0+k, eb[k] = ctrl+0xEB0+k
    uint32_t m = 0;
    if (s->q0 >> 35 & 1) m |= FMI_NODMGACT;
    if (s->s48 == 1) m |= FMI_S48;
    if (s->s2dc8 >> 31 & 1) m |= FMI_S2DC8;
    if (ea[0]) m |= FMI_EA0;
    if (ea[1]) m |= FMI_EA1;
    if (ea[0xE]) m |= FMI_EAE;
    if (x15b) m |= FMI_X15D8;
    if (s->adb1 || eb[0]) m |= FMI_ISNODMG;
    if (s->abc0 || eb[1]) m |= FMI_NOHIT;
    if ((s->s2dc8 >> 11 & 1) || (s->s2dc8 >> 48 & 1) || ea[5]) m |= FMI_GUARDX;
    if (hurtOff) m |= FMI_HURTOFF;
    (void)e0; (void)stat; (void)st;
    { static int once; if (!once) { once = 1; FmiCodeOk(); Log("IFRAMEPR: game functions are not called from the pump"); } }
    s->called = 0;
    s->mask = m;
}

// R1 through the game's XInput slot, so a VirtualPad tap is visible. Bit 0x0200.
// No pad in slot 0: asked again after 2 s, not on every tick (Windows searches all devices for an empty slot and this thread waits).
static int FmPadRB(void) {
    static DWORD emptyT;
    if (emptyT && GetTickCount() - emptyT < 2000u) return 0;
    typedef unsigned long (__stdcall *Fn)(unsigned long, void*);
    Fn fn = 0; uint64_t slot = 0;
    if (ControllerFeaturesOn() && GrRd64(Grva(0x38E2C50), &slot) && slot > 0x10000ull) fn = (Fn)slot;
    if (!fn) fn = N3XInputRaw();
    if (!fn) return 0;
    uint8_t st[32]; memset(st, 0, sizeof st);
    __try { if (fn(0, st) != 0) { emptyT = GetTickCount() | 1u; return 0; } emptyT = 0; return (*(unsigned short*)(st + 4) & 0x0200) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// Player i-frame bits for this tick (FMF_NODMG | the special-move flags), from the no-damage flags, the hurtbox scan and the #35411 predicates.
// Keeps per-actor state, so call it at most once per pump tick (per module: the Frame Meter's player row, the Style Meter's own read).
static int FmPlayerIfrBits(uint64_t pa, uint64_t pctrl, FmiState* fmiS) {
    static uint64_t hbActor, hbActor2; static int hbBase, hbM18;  // hurtbox count seen outside i-frames for this actor (max seen); attack bits seen in its masks
    FmHurt h; const int hn = FmHurtScan(pa, &h);
    if (pa != hbActor) { hbActor = pa; hbBase = 0; hbM18 = 0; }
    if (hn > hbBase && !h.off) hbBase = hn;
    if (hn > 0 && (h.m18or & 0x440003Full)) hbM18 = 1;
    const int hoff = FmHurtOff(&h, hn, hbBase, hbM18);
    static uint32_t seenOff;  // #35411 predicate bits seen OFF for this actor (FmiStripe)
    if (pa != hbActor2) { hbActor2 = pa; seenOff = 0; }
    FmiEval(pa, pctrl, hoff, fmiS);
    const int pred = fmiS->ok && FmiStripe(fmiS->mask, &seenOff);
    return ((FmPlayerNoDmg(pa, pctrl) || hoff || pred) ? FMF_NODMG : 0) | FmPlayerFlagBits(pctrl);
}
// Boss / player Ki pool, read only (negki_meter_game.h, the Frame Meter's Ki lane, the Style Meter's Ki-break timing).
static __attribute__((noinline)) int NkmRead(uint64_t a, float* cur, float* mx, float* k60, int* dead) {
    uint64_t st = 0;
    if (!a || !Rd64(a + 0x3A0, &st) || !st) return 0;
    __try {
        *dead = *(volatile int32_t*)(st + 0x48) == 1 || !*(volatile uint64_t*)(st + 0x50);
        *cur = *(volatile float*)(st + 0x98 + 0x14); *mx = *(volatile float*)(st + 0x98 + 0x18); *k60 = *(volatile float*)(st + 0x98 + 0x60);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
#endif
