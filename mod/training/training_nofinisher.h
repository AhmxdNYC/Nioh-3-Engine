#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
static uint8_t* NearPage(void* site) {
    uint8_t* s = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !s; a += 0x10000) s = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    return s;
}
static uint8_t* E_mov_rax(uint8_t* p, uint64_t v) { *p++ = 0x48; *p++ = 0xB8; memcpy(p, &v, 8); return p + 8; }
static uint8_t* E_inc(uint8_t* p, volatile LONG* c) { p = E_mov_rax(p, (uint64_t)c); *p++ = 0xF0; *p++ = 0xFF; *p++ = 0x00; return p; }  // lock inc dword [rax]
// cmp <reg>, [rax + 8*i] for the 4 slots, je <label>; reg: 1 = rcx, 2 = rdx. Returns the je displacement bytes to patch.
static uint8_t* E_cmp4(uint8_t* p, int reg, uint8_t** je) {
    for (int i = 0; i < NF_N; ++i) { *p++ = 0x48; *p++ = 0x3B; *p++ = (uint8_t)(0x40 | (reg << 3)); *p++ = (uint8_t)(i * 8); *p++ = 0x74; je[i] = p; *p++ = 0; }
    return p;
}
static void E_bind(uint8_t** je, int n, uint8_t* target) { for (int i = 0; i < n; ++i) *je[i] = (uint8_t)(target - (je[i] + 1)); }
static int NfPatchCall(uint8_t* site, uintptr_t expect, uint8_t* stub, const char* what) {  // retarget an E8 rel32 call
    if (site[0] != 0xE8 || (uintptr_t)(site + 5) + *(int32_t*)(site + 1) != expect) { Log("NOFIN hook %s at %llX: bytes differ, not hooked", what, (unsigned long long)((uintptr_t)site - B)); { char f[64]; snprintf(f, sizeof f, "NOFIN hook %s", what); PSkip_Off("Training", f, strncmp(what, "HP damage", 9) ? "KiBreakNoFinisher" : NULL); }  /* #163749 */ return 0; }
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5)); DWORD old; VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    InterlockedExchange((volatile LONG*)(site + 1), rel); VirtualProtect(site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 5);
    return 1;
}
static __attribute__((noinline)) uint8_t NfLethalCond(uint64_t ai, uint32_t id) {  // 329C9F: 327DEC 'needs death blow' (cond 0x27) on a lethal hit
    uint8_t r = ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, id);
    if (!g_cfg_nofin || !ai) return r;
    for (int i = 0; i < NF_N; ++i) if (g_nf_ai[i] == ai) {
        { static LONG nl; if (++nl <= 60) Log("NOFIN lethal hit on boss slot %d -> survive at HP 1 (hits counted by the hit probe 326E81)", i); }
        // the break: this check runs BEFORE the hit's KiDamage 844604 (327DEC); with the Ki primed to 0.5 the same hit's Ki damage crosses 0 = the native Ki break
        __try { uint64_t a = *(uint64_t*)ai, st = a ? *(uint64_t*)(a + 0x3A0) : 0;
                if (st && !((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) && *(float*)(st + 0xAC) > 0.5f) ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        return 2;  // survive at HP 1 via the native no-death path 329D1A (the asm stub redirects). NOT the death-blow branch: live 03:22 that set
                   // bit 46 -> finisher-down state 2C, the boss was not Ki-broken and later hits never reached this check (window ran out unhit)
    }
    return r;
}
// 2F7045: the player ctrl's per-frame target update (2F6EC8) fills the GRAPPLE target slot ctrl+0xB68 from FindGrappleTarget 867258 (27FA04 nearest-target
// search, range param 0x9A2D, filter 1174A60 = !StateTest 9 && StateTest 0x23 on the candidate). Live trace 03:13 (nofintrace): the LB grapple on a
// Ki-broken boss goes through this filter (vcall at 27FC6C, id 0x23), CanGrapple A5F7F8 is never called. No grapple target = LB grapple never starts.
static volatile LONG g_nf_cnt_tgt;
// user #8894 (Yoritomo play 16:29-16:30): the finisher still came on the staggers. The per-frame target update 2F6EC8 fills five target slots from five
// finders (static RE re/Nioh3.dump.exe): B50 <- 8671D4 (filter 1174A10 = StateTest 9, a DOWNED target), B68 <- 867258 (grapple, StateTest 0x23, hooked
// above), B80 <- 8670D4, B98 <- 867034, BE0 <- 866F24. The finisher on a downed / HP-floor boss (KIFINISHER 35=1 'HP floor' at 16:30:50 while the grapple
// slot was blocked 392 frames) is the B50 'down' target. While a watched boss's Ki bar is gold (stagger or HP-0 window) it is removed from that slot too.
static volatile uint64_t g_nf_goldact[4]; static volatile LONG g_nf_cnt_down;
// user #9135 (play 20:41, Yoritomo): the finisher (KIFINISHER 35=1 at HP 1) still came while the Ki bar was gold, with the grapple-target block at 362
// frames and down target / CanGrapple / grab box all 0, so it did not use any blocked slot (notes/grapple-finisher-paths-9133.md). Two more gates for a
// gold boss (g_nf_goldact: break, HP-0 window, HP floor until dead):
//  (a) grab boxes WITHOUT the Ki-broken flag (+0x4C bit 0 but not bit 7) jump past the 117A9EE hook (117A9AC 'test al,al; jns 117AA2A') and only
//      need the attacker's grab target; the stub at 117A9AC rejects (117C6ED) every grab box whose victim (rbx) is a gold boss.
//  (b) StateTest 0x27 ('needs death blow' = 2A3AC0(ctrl) || ctrl+0xA8 bit 45, the HP-floor death-blow offer) answers false for a gold boss, except to
//      the two native damage functions that use it as their revive test (E43BF2 / 21FAEFA; the other two sites, 329C9F and 787004, are our stubs).
//      Detour on the StateTest default implementation 2E9948 (same hook as the nofintrace aid). [Summon] KiBreakBlockDeathBlow = 1 (default).
static volatile uint64_t g_nf_goldctrl[4]; static volatile LONG g_nf_cnt_grab0, g_nf_cnt_st27; static int g_nf_st27 = 1;
static uint64_t NfDownTarget(uint64_t ctrl, uint8_t flag) {
    uint64_t t = ((uint64_t (*)(uint64_t, uint8_t))GrFn(0x8671D4))(ctrl, flag);
    if (t && g_cfg_nofin) for (int i = 0; i < 4; ++i) if (g_nf_goldact[i] == t) { InterlockedIncrement(&g_nf_cnt_down); return 0; }
    return t;
}
static uint64_t NfGrappleTarget(uint64_t ctrl, uint8_t flag) {
    uint64_t t = ((uint64_t (*)(uint64_t, uint8_t))GrFn(0x867258))(ctrl, flag);
    if (t && g_cfg_nofin) for (int i = 0; i < NF_N; ++i) if (g_nf_act[i] == t) { InterlockedIncrement(&g_nf_cnt_tgt); return 0; }
    return t;
}
// 326E81: hit processing 326C94 tests the VICTIM's StateTest 0x23 once per landed hit (live trace 03:13: n = number of hits, incl. the zero-damage hits at
// HP 1). Used as the HP-0 window's hit counter (the lethal-hit check 329C9F is no longer reached once the boss survives at HP 1, live 03:32).
static uint8_t NfHitProbe(uint64_t ai, uint32_t id) {
    uint8_t r = ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, id);
    if (g_cfg_nofin && ai) for (int i = 0; i < NF_N; ++i) if (g_nf_ai[i] == ai) { g_nf_hitT[i] = GetTickCount(); InterlockedIncrement(&g_nf_hits[i]); break; }
    return r;
}
static __attribute__((noinline)) void NfKiRow(uint64_t w, uint64_t row28, uint64_t snap, uint8_t broken, uint8_t style) {  // 1D220E3: KiRowWidget 235F9A4 (display copy of the Ki)
    if (g_cfg_nofin && row28 && snap) {
        __try { uint32_t id = *(uint32_t*)(row28 - 0x24);
            for (int i = 0; i < NF_N; ++i) if (g_nf_drain[i].on && g_nf_drain[i].id == id) { float mx = *(float*)(snap + 0x18), r = g_nf_drain[i].ratio, w = g_nf_drain[i].w; if (r < 0) r = 0; if (r > 1) r = 1;
                if (w < 1.0f) {  // #9133 blend back after the gold: last gold value -> the native snapshot value (no snap to the refilling Ki), native layout
                    float cur = *(float*)(snap + 0x14); if (w < 0) w = 0; *(float*)(snap + 0x14) = mx * r * w + cur * (1.0f - w); break; }
                *(float*)(snap + 0x14) = mx * r; *(float*)(snap + 0x88) = 0;
                // user #8827 (play 16:09): gold only showed in the last 2 s of the HP-0 window = the only time the boss was NOT natively broken (23=0). While broken
                // the widget draws its broken layout (Ki 0 -> empty fill + pink broken layer, other atlas strips; dump 16:09:11 'kifill 0' on every quad), so no
                // fill quad existed to tint. While gold: draw the row as NOT broken, so the normal Ki fill quad (strip 0.688 / 0.375) is drawn at the snapshot
                // value (full while broken, draining in the HP-0 window) and GoldQuad tints it. Display only (the snapshot is the widget's own copy).
                if (broken && g_nf_kirow_unbreak) { broken = 0; static int nl; if (++nl <= 3) NfLog("NOFIN Ki row %u: native broken layout replaced by the normal fill (gold), style %u", id, style); }
                break; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    ((void (*)(uint64_t, uint64_t, uint64_t, uint8_t, uint8_t))GrFn(0x235F9A4))(w, row28, snap, broken, style);
}
// user #9296/#9297 (play 22:12): at HP 0 the boss must play the normal Ki-break stagger, not the HP-floor / dying pose. Every lethal hit (all hits at HP 1)
// requests motion 0x308 (HP floor / dying) in the hit apply (3F21A4(chr+0x2DC0, id) at 329C86, after 4B50D8(chr+0x2DC0, 0x308) says the boss has it) and
// again in 786C84's revive branch (7870E4). Hook on the motion request 3F21A4 for a watched boss: logs every id it is asked to play (first 300) and learns the
// id requested when its native Ki break starts (NfTick, state 0x23 rising outside the HP-0 window); while KiBreakNoFinisher owns the HP floor a 0x308 request
// is replaced by that Ki-break stagger id ([Summon] KiBreakHp0StaggerId, 0 = learned; until learned the 0x308 request is dropped = normal hit reaction).
typedef uint64_t (*NfMotFn)(uint64_t, uint32_t, uint64_t, uint64_t); static NfMotFn g_mot_orig;
static volatile uint64_t g_nf_chr[4]; static volatile DWORD g_mot_t[4]; static volatile uint32_t g_mot_id[4]; static volatile LONG g_mot_logs, g_mot_swaps;
static int g_cfg_stag_id = 0; static volatile uint32_t g_nf_brk_id;
// user #9648/#9655: good Ki break vs 'death pose' break look identical in the bits (4400200200001000 both, captures/pc/freeze9655). Log the boss's
// current ACTION id at every Ki-break start and 150 / 400 / 1000 ms later: 358528(state) = dword at [state+0xE8] (0xFFFF = no action), state =
// [[actor+0x3B0]+8] (= our ctrl; SetActionID 1C0A41C passes the same object to 66C4A8). Plus the last motion request (3F21A4 hook, NOFIN on) and its age.
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) { uint64_t p = 0; if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu; if (!p) return 0xFFFF; __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; } }
static void MotOf(uint64_t a, uint32_t* id, DWORD* age) {
    *id = 0; *age = 0; DWORD now = GetTickCount();
    for (int i = 0; i < 4; ++i) if (a && g_nf[i].a == a) { *id = g_mot_id[i]; *age = g_mot_t[i] ? now - g_mot_t[i] : 0; return; }
}
static void KbxStart(int s, uint64_t a, uint64_t ai, uint64_t ctrl, int nBreak, float kc, uint64_t hc, uint64_t hm, int s23, int exh, uint64_t w0, uint64_t wA8) {
    (void)ai; uint32_t act = ActIdOf(ctrl), mid = 0; DWORD mage = 0; MotOf(a, &mid, &mage);
    g_kbx[s].a = a; g_kbx[s].t0 = GetTickCount(); g_kbx[s].step = 0; g_kbx[s].n = nBreak; g_kbx[s].act0 = act; g_kbx[s].last = act;
    Log("KIBRK ACT start #%d boss %p: action 0x%X (%u), last motion 0x%X %lu ms ago, Ki %.1f HP %llu/%llu (%.1f %%), 23=%d exh %d, bits1060 %016llX A8 %016llX",
        nBreak, (void*)a, act, act, mid, mage, kc, hc, hm, hm ? 100.0 * (double)hc / (double)hm : 0.0, s23, exh, w0, wA8);
}
static __attribute__((noinline)) void KbxTick(int s, uint64_t a, uint64_t ai, uint64_t ctrl, DWORD now, int broken) {
    static const DWORD at[3] = {150, 400, 1000};
    if (broken && g_kbx[s].a == a && g_kbx[s].t0) {  // #9895: every action change while the break lasts
        uint32_t cur = ActIdOf(ctrl);
        if (cur != g_kbx[s].last) { static int nc; if (++nc <= 300) { uint64_t w0 = 0; float kc = 0; uint64_t st = 0, hc = 0, hm = 0; int s23 = 0;
                __try { w0 = *(volatile uint64_t*)(ctrl + 0x1060); if (Rd64(a + 0x3A0, &st) && st) kc = *(float*)(st + 0xAC); s23 = KbState(ai, 0x23); } __except (EXCEPTION_EXECUTE_HANDLER) { }
                ActorHp(a, &hc, &hm);
                Log("KIBRK ACT change +%lu ms #%d boss %p: action 0x%X -> 0x%X (start 0x%X), Ki %.1f HP %llu/%llu 23=%d, bits1060 %016llX", now - g_kbx[s].t0, g_kbx[s].n, (void*)a, g_kbx[s].last, cur, g_kbx[s].act0, kc, hc, hm, s23, w0); }
            g_kbx[s].last = cur; }
    }
    if (g_kbx[s].a != a || !g_kbx[s].t0 || g_kbx[s].step >= 3 || now - g_kbx[s].t0 < at[g_kbx[s].step]) return;
    uint32_t act = ActIdOf(ctrl), mid = 0; DWORD mage = 0; MotOf(a, &mid, &mage); uint64_t w0 = 0, wA8 = 0; float kc = 0; uint64_t st = 0; int s23 = 0;
    __try { w0 = *(volatile uint64_t*)(ctrl + 0x1060); wA8 = *(volatile uint64_t*)(ctrl + 0xA8); if (Rd64(a + 0x3A0, &st) && st) kc = *(float*)(st + 0xAC); s23 = KbState(ai, 0x23); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    Log("KIBRK ACT +%lu ms #%d boss %p: action 0x%X (start 0x%X%s), last motion 0x%X %lu ms ago, Ki %.1f 23=%d, bits1060 %016llX A8 %016llX%s", now - g_kbx[s].t0, g_kbx[s].n, (void*)a, act, g_kbx[s].act0,
        act == g_kbx[s].act0 ? ", unchanged" : "", mid, mage, kc, s23, w0, wA8, (w0 & (1ull << 0x3A)) && !(w0 & ((1ull << 62) | (1ull << 45) | (1ull << 33))) ? "  <- BARE (no stagger bits)" : "");
    g_kbx[s].step++;
}
static uint64_t NfMotDetour(uint64_t c, uint32_t id, uint64_t r8, uint64_t r9) {
    uint32_t want = id & 0xFFFF;
    if (c && g_cfg_nofin) for (int i = 0; i < 4; ++i) if (g_nf_chr[i] && g_nf_chr[i] + 0x2DC0 == c) {
        void* fr[1] = {0}; RtlCaptureStackBackTrace(1, 1, fr, 0); uint32_t from = fr[0] ? (uint32_t)((uintptr_t)fr[0] - B) : 0;
        if (InterlockedIncrement(&g_mot_logs) <= 300) Log("NOFIN motion request boss slot %d: id 0x%X from %X", i, want, from);
        if (g_nf[i].win == 1 || g_nf[i].broken) { static volatile LONG nw; if (InterlockedIncrement(&nw) <= 150) Log("NOFIN motion while %s boss slot %d: id 0x%X from %X (AI %d)", g_nf[i].win == 1 ? "in the HP-0 window" : "Ki broken", i, want, from, g_nf[i].a ? BhAiOn(g_nf[i].a) : -1); }  // #9542 which moves
        if (want == 0x308 && g_nf_stagger && g_nf_act[i] && g_nf_act[i] != g_kill_act) {  // not during our own kill (g_nf_act cleared then)
            uint32_t sub = g_cfg_stag_id ? (uint32_t)g_cfg_stag_id : g_nf_brk_id; LONG k = InterlockedIncrement(&g_mot_swaps);
            if (k <= 20 || k % 50 == 0) Log("NOFIN HP-floor motion 0x308 on boss slot %d (from %X) -> %s 0x%X (#%ld)", i, from, sub ? "Ki-break stagger" : "dropped, no stagger id learned yet", sub, k);
            if (!sub) return 0;
            id = sub; want = sub;
        }
        g_mot_id[i] = want; g_mot_t[i] = GetTickCount(); break;
    }
    return g_mot_orig(c, id, r8, r9);
}
// user #9133/#9291/#9319 'at HP 0 the boss looks dead (crouched, no reaction to hits)'. Log 22:27:57 (b950cb2): no 0x308 request at all in the HP-0
// window, so the pose is not that motion. Every hit at HP 1 was LETHAL: HP damage 787268(hp = st+0x38, dmg, keepAlive, 0) at 329890 sets the dead flag
// (hp+0x48), the lethal block 329C1D.. (NfLethalCond -> 329D1A SetHP 1) skips the native hit/Ki-break transition, and A4F098 then set a bare runtime bit
// 0x3A (state 0x23 = 'broken', hit reactions off) without the break itself (bits1060 0400.. vs a real break 4400200200001000, ctrl+A8 bit 41 off).
// [Summon] KiBreakHp0NonLethal = 1 (default): for a watched boss the HP damage call at 329890 gets keepAlive = 1 (787268's own 'floor at HP 1' arg, the
// one non-lethal attacks use, hit+0x28D) when the hit would take HP below 1 -> HP 1, dead flag never set, the hit stays a NORMAL hit (native hit reaction,
// KiDamage, native Ki break = the real stagger). The Ki is primed to 0.5 on that hit (and held there in the window while not broken) so every hit at the
// floor re-breaks natively; A4F098 is not called in this mode. Window / gold / kill after KiBreakHp0WindowMs unchanged.
static volatile LONG g_nf_n_nl;
// #9319 live tries 4-8 (pc, Yoritomo R7B35): the first hit that takes the boss to the floor starts the native dying sequence (it stands ~2.25 s, then the
// crouched down action KIFINISHER 35=1 + runtime bit 101 = 'looks dead'), at HP 1 or 2, Ki primed or not, AI on or off; HP set to 2 with no hit never
// starts it (try 8). So no hit may ever be lethal: [Summon] KiBreakHp0Reserve = 1 (default): when a watched boss first drops to <= 20 % max HP its real
// HP gets a hidden reserve of 20 % max (g_nf_off) and its boss HP bar shows real - reserve (hook on the HP row call 1D220B5); the HP-0 window starts when
// the shown HP reaches 0, and in the window every hit is topped up so the real HP never drops below the reserve (normal, non-lethal hits: native hit
// reaction / Ki break). The kill at the end of the window is the native force kill as before.
static int g_nf_reserve = 1; static volatile int64_t g_nf_off[NF_N];
#include "player/dmg_boost.h"  // user 2026-12-25: Shift + J player damage x100 (session only)
#include "../practice/practice_stats.h"  // user #22389: damage multipliers scale the hit HP damage here (PstDmgScale); game glue practice_stats_game.h
static PstCfg g_pst = {{0, 100, 100, 0, 100, 0, 100, 0, 100, 0, 0, 0, 0, 0, 0, 0, 100}};  // PsDefaults; loaded from [Practice] at start
static volatile LONG g_pst_dmg_logs, g_pst_live;  // g_pst_live: PsTick (a Practice session or a Training boss is alive)
static int RushDmgPct(int pct, int atkPlayer, int vicPlayer, int atkSoul, uint64_t atk, uint64_t hp);  // rush_speed_game.h (Boss Rush health / damage)
static int RushDmgOn(void);  // rush_speed_game.h
static int g_rush_hit_who;  // set by RushDmgPct: 1 = a player hit on the rush boss was scaled, 2 = a boss hit on the player, 0 = not a rush hit
static void RushTallyNote(int who, int raw, int out);  // rush_speed_game.h: per-boss damage totals
// user #22389 damage multipliers, by ATTACKER side. The hit apply 327DEC(hit = r13 for the whole function, set at 327E87) calls HP damage
// 787268(hp, edx = cvttss2si xmm15 = the final HP damage, r8b = hit+0x28D keepAlive, r9 = 0) at 329890 (proven on bosses: NOFIN 'HP damage boss slot').
// Static RE (re/Nioh3.dump.exe): hp = [[hit+0x1C8]+0x3A0]+0x38 (328399..328422, kept at rbp-0x10 -> r12 -> rcx) = the VICTIM; 327DEC also compares
// [hit+0x1C8] with GetPlayer [[4745348]+0x1338] (3283D8..3283FB). The ATTACKER is 325F40(hit): [hit+0x198] resolved to its owner character
// (type 0 = the character itself; a projectile / gadget (type 4) -> its owner +0x260 / +0x1E0; 588700 for the rest; pure reads). 327DEC calls it
// right after the HP damage (3298EF) and 35 more times. The stub at 329890 passes r13 (the hit) in r9 (the site's own r9 is a constant 0).
// Attacker == the player -> DamageDealtPct ('Damage I deal'), attacker == a Training boss -> DamageTakenPct ('Damage boss deals'), else x1.
// Ki ('spirit') damage has its own hook (KiDamage 844604 at 329E9D, PstKiDamage in practice_stats_game.h, user #22588); since #23924 it also applies
// Damage I deal (player -> others, x Ki damage I deal) and Damage boss deals (Training boss -> the player) to the hit's Ki damage.
// NOT reachable (#23924): damage over time (poison / burn / status ticks) and script / environment damage. The 7 other callers of the HP damage
// 787268 are not in the hit apply 327DEC, carry no hit object (so no attacker to tell 'mine' from 'the boss's'), and hooking them would need call-site
// RVAs and byte signatures that are not RE'd yet; hooking 787268 itself would also catch heals and our own call. They stay unscaled.
static int PstIsBossActor(uint64_t a);  // practice_stats_game.h
static volatile LONG g_pst_atk_ok;  // 1 = the 325F40 bytes match (HpDmgHookInstall); otherwise no attacker = no scaling
// TASK #136492: Boss Rematch knows which chrs are soul-core yokai (its seal spawn note); 0 when BR is missing or too old.
static int PstSoulActor(uint64_t atk) {
    static int (*f)(uint64_t); static int tried;
    if (!f && tried < 20) { ++tried; HMODULE rm = N3ModA("Nioh3BossRematch"); f = rm ? (int (*)(uint64_t))GetProcAddress(rm, "Nioh3BossRematch_SoulCoreActorIs") : 0; }
    return f && atk ? f(atk) : 0;
}
static __attribute__((noinline)) int PstDmgScale(uint64_t hp, int dmg, uint64_t hit) {
    const int dealt = g_pst.v[PS_DMG_DEALT], boss = g_pst.v[PS_DMG_TAKEN], soul = g_pst.v[PS_SOUL_DMG], soulTf = g_pst.v[PS_SOUL_DMG_TF];  // TASK #148044: summons / transformations
    const int practice = g_pst_live && (dealt != 100 || boss != 100);  // 'Damage I deal' / 'Boss damage' stay Practice-only
    const int rush = RushDmgOn();  // Boss Rush health / damage
    const int dmgx = (int)g_dmgx;  // user 2026-12-25 Shift + J
    if ((!practice && !rush && soul == 100 && soulTf == 100 && dmgx <= 1) || dmg <= 0 || !hp || !hit || !g_pst_atk_ok) return dmg;
    uint64_t me = PlayerChar(), st = 0; if (me) Rd64(me + 0x3A0, &st);
    const uint64_t atk = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit);
    const int atkPlayer = me && atk == me, vicPlayer = st && st + 0x38 == hp;
    const int atkBoss = practice && !atkPlayer && PstIsBossActor(atk);
    int pct = practice ? PstDmgPct(atkPlayer, atkBoss, vicPlayer, dealt, boss) : 100, atkSoul = 0;
    if ((soul != 100 || soulTf != 100) && me && atk && !atkPlayer && !vicPlayer) {  // TASK #136492: a soul-core yokai's hit (live: not the player's own hit)
        const int tm = ActorTeam(me);
        atkSoul = tm != -999 && ActorTeam(atk) == tm ? PstSoulActor(atk) : 0;  // 2 = Soul Transformation form, 1 = summon (TASK #148044)
        if (atkSoul) pct = PstSoulDmgPct(1, vicPlayer, atkSoul == 2 ? soulTf : soul);
        else if (tm != -999 && ActorTeam(atk) == tm && InterlockedIncrement(&g_pst_dmg_logs) <= 30) Log("SOULDMG: ally hit %d by %p is not a soul-core yokai (Boss Rematch list): unscaled", dmg, (void*)atk);
    }
    g_rush_hit_who = 0;
    if (rush) pct = RushDmgPct(pct, atkPlayer, vicPlayer, atkSoul, atk, hp);
    int r = PstScaleDmg(dmg, pct);
    if (dmgx > 1) {  // user 2026-12-25: Your damage xN (player's own hits only)
        const int r2 = DmgxScale(r, dmgx, atkPlayer, vicPlayer);
        static volatile LONG nx; if (r2 != r && InterlockedIncrement(&nx) <= 20) Log("DAMAGE x%d: player hit %d -> %d", dmgx, r, r2);
        r = r2;
    }
    if (g_rush_hit_who) RushTallyNote(g_rush_hit_who - 1, dmg, r);  // per-boss totals (rush_speed_game.h)
    if (r != dmg && InterlockedIncrement(&g_pst_dmg_logs) <= 30) Log("PRACTICE damage x%d.%02d: %s hit %d -> %d (attacker %p)", pct / 100, pct % 100, atkSoul == 2 ? "soul core transformation deals" : atkSoul ? "soul core summon deals" : atkPlayer ? "player deals" : "boss deals", dmg, r, (void*)atk);
    return r;
}
static void FmIfHpLog(uint64_t hp, int raw, int scaled, int applied, uint64_t hit);  // #35391 frame_meter_game.h (IFrameProbe)
static void DpsHpEvent(uint64_t hp, int raw, uint64_t hit);  // human 2026-12-08 dps_meter_game.h: player hits for the DPS meter (read only)
static void SmHpEvent(uint64_t hp, int raw, uint64_t hit);  // #126502 style_meter_game.h: count player hits landed / taken (read only)
static int BvHpDmgFloor(uint64_t hp, int dmg);  // #127382 boss_vitals_game.h: delayed infinite boss health never lets the boss die
static __attribute__((noinline)) uint64_t NfHpDamage(uint64_t hp, int dmg, uint8_t keep, uint64_t hit) {
    const uint8_t p4 = 0;  // 329890 does xor r9d, r9d before the call; the stub puts the hit in r9 instead
    const int rawDmg = dmg;
    if (rawDmg > 0 && hp && g_entryCover.active) { // lesson enemies can hit before any FIGHT line
        uint64_t me = PlayerChar(), pst = 0;
        if (me && Rd64(me + 0x3A0, &pst) && pst && pst + 0x38 == hp) g_entryPlayerHit = 1;
    }
    __try { dmg = PstDmgScale(hp, dmg, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    if (rawDmg > 0 && hp && hit && g_pst_atk_ok) { // a real hit on the player, even when infinite health is off
        uint64_t me = PlayerChar(), pst = 0;
        if (me && Rd64(me + 0x3A0, &pst) && pst && pst + 0x38 == hp) {
            __try { uint64_t atk = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit); if (atk && atk != me) RosterNotePlayerHit(atk); }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
        }
    }
    const int scaledDmg = dmg;  // user #22389 (first: the NOFIN floor below sees the scaled hit)
    const int cdMode = PhMode();  // human 2026-12-18: Can't die is off in online play outside a session
    if (cdMode && dmg > 0 && hp) {  // user #22918: cut player HP damage whenever the toggle is ON, including after Return clears the session
        uint64_t me = PlayerChar(), pst = 0;
        if (me && Rd64(me + 0x3A0, &pst) && pst && pst + 0x38 == hp) {
            static volatile LONG ncut; static DWORD lastHitLog; const int d0 = dmg;
            if (cdMode == PH_CANTDIE) dmg = PhCantDieApply(hp, dmg, "hit apply 329890");  // human 2026-12-20: normal damage, never into the game's low-HP band (player_hp.h)
            else dmg = PhDamageCut(cdMode, 1, 1, dmg);
            const LONG hitNo = InterlockedIncrement(&ncut);
            const DWORD hitAt = GetTickCount();
            if (hitNo <= 20 || hitAt - lastHitLog >= 1000) {
                lastHitLog = hitAt;
                if (dmg != d0) Log("TRAIN %s: hit of %d on the player cut to %d (%s; total=%ld)", cdMode == PH_CANTDIE ? "can't die" : "infinite health", d0, dmg, g_tr.active ? "Practice" : g_bm.active ? "Boss Match" : g_ar.active ? "arena" : "toggle still on", hitNo);
            }
        }
    }
    __try { dmg = BvHpDmgFloor(hp, dmg); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // #127382: before NOFIN, so the floor keeps it out of the HP-0 path
    if (g_cfg_nofin && g_nf_nonlethal && hp && !keep) for (int i = 0; i < NF_N; ++i) if (g_nf_chr[i] && g_nf_chr[i] + 0x38 == hp && g_nf_act[i] && g_nf_act[i] != g_kill_act) {
        __try { int64_t cur = *(int64_t*)(hp + 0x20), off = g_nf_off[i]; uint64_t st = g_nf_chr[i];
            { static LONG nd; if (InterlockedIncrement(&nd) <= 40) Log("NOFIN HP damage boss slot %d: HP %lld (reserve %lld) dmg %d", i, (long long)cur, (long long)off, dmg); }
            if (*(int32_t*)(hp + 0x10) != 1) {
                if (off > 0) {
                    if (g_nf[i].win == 1) { g_nf_hitT[i] = GetTickCount(); InterlockedIncrement(&g_nf_hits[i]); }  // every hit in the window restarts it (the 326E81 probe misses some)
                    if (cur - (int64_t)dmg < off && g_nf_prime && !((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) && !KbState(g_nf_ai[i], 0x23) && *(float*)(st + 0xAC) > 0.5f)
                        *(float*)(st + 0xAC) = 0.5f;  // raw Ki write (not KiSetCur 2F88D0: after it the hit's Ki damage went to -133 with no break, tries 4/5)
                    if (cur - (int64_t)dmg < off) { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(hp, (uint64_t)(off + dmg));
                        LONG k = InterlockedIncrement(&g_nf_n_nl); if (k <= 20 || k % 50 == 0) Log("NOFIN boss slot %d hit at the shown HP 0: real HP topped up to reserve %lld + dmg %d (non-lethal, normal hit) (#%ld)", i, (long long)off, dmg, k); }
                } else if (cur - (int64_t)dmg < 2) {  // no reserve (KiBreakHp0Reserve 0 or not set yet): floor at HP 2
                    int nd = cur > 2 ? (int)(cur - 2) : 0; dmg = nd;
                    if (g_nf_prime && !((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) && !KbState(g_nf_ai[i], 0x23)) { float kc = *(float*)(st + 0xAC); if (kc > 0.5f) ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f); }
                    LONG k = InterlockedIncrement(&g_nf_n_nl); if (k <= 20 || k % 50 == 0) Log("NOFIN boss slot %d hit at HP floor (HP %lld): damage cut to %d (stays at HP 2) (#%ld)", i, (long long)cur, dmg, k);
                }
            } } __except (EXCEPTION_EXECUTE_HANDLER) { }
        break;
    }
    FmIfHpLog(hp, rawDmg, scaledDmg, dmg, hit);
    if (g_dmgx <= 1) SmHpEvent(hp, rawDmg, hit);  // user 2026-12-25: no style scoring while Your damage xN is on
    __try { DpsHpEvent(hp, rawDmg, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // human 2026-12-08 DPS meter (only while on)
    return ((uint64_t (*)(uint64_t, int, uint8_t, uint8_t))GrFn(0x787268))(hp, dmg, keep, p4);
}
// human 2026-12-20 (3rd report: 'got hit, didn't die, downed for too long'). Root cause, from the log and the 3.0.2 code: the hit apply (92F828)
// decides LETHAL before the HP damage call we hook at 329890 (3.0.2 931486): 930C1F..930C3D = victim = 4CFC80([hit+0x1C8]), st = [victim+0x3A0];
// if [st+0x48] != 1 (not dead) and [st+0x58] (current HP) <= (int)xmm15 (the RAW hit damage) -> lethal (dil = 1, cleared only when [st+0x188] bit 2).
// The lethal hit then gets the game's death reaction: base action 0x2760 -> its direction variants 0x2762..0x2767 (10082..10087, mapper 10E95A1;
// the log showed 10083 / 10084 / 10085, ~2.67 s fall) and then 1475 (0x5C3, lying on the ground: 3.8 s until the death reload when you really die,
// 5.4 s and then get-up 2016 when Can't die kept the HP). Every 10084 in the logs (8 of 8) followed a lethal raw hit: 6 real deaths (FIGHT end loss)
// + the Can't die saves; an ordinary hit (save #1, 3265 on 4113 HP) gave the normal stagger 10018. Can't die capped the damage only at 931486,
// after this check, so the HP stayed but the death fall still played. Fix: hook the call 4CFC80 at 930C20 (the victim getter right before the
// check) and, for the player under Can't die, plan the hit there (PhCantDieHit: HP to max first, damage capped to leave 35 %) and lower xmm15 itself,
// so the game's own lethal check, low-HP read and the HP damage all see a non-lethal hit: ordinary hit reaction, no death fall.
static volatile LONG g_cd_pre_n;
static __attribute__((noinline)) float NfCantDiePre(uint64_t vic, uint64_t hit, float dmgf) {
    (void)hit;
    if (!(dmgf > 0.0f) || !vic) return dmgf;
    const int fbr = !PhMode() && g_fbr_live && DmFbrLethal(g_cfg_death_reset);  // 2026-12-25: only with DeathInBossFight 1;  // user 2026-12-23 field boss instant reset: only a lethal hit is planned (fieldboss_hit.h)
    if (!PhMode() && !fbr) return dmgf;  // human 2026-12-20 Infinite health ON (any mode) - a raw-lethal hit must not get the death fall either
    __try {
        uint64_t me = PlayerChar(), pst = 0, vst = 0;
        if (!me || !Rd64(me + 0x3A0, &pst) || !pst || !Rd64(vic + 0x3A0, &vst) || vst != pst) return dmgf;
        const uint64_t hp = pst + 0x38;
        if (*(volatile int32_t*)(hp + 0x10) == 1) return dmgf;  // already dead: leave the game alone
        const int64_t cur = *(volatile int64_t*)(hp + 0x20), mx = *(volatile int64_t*)(hp + 0x18);
        const int d0 = dmgf >= 2147483520.0f ? 2147483520 : (int)dmgf;
        uint64_t pre = 0; int lethal = 0;
        const int d = fbr ? FbrPlan(cur > 0 ? (uint64_t)cur : 0, mx > 0 ? (uint64_t)mx : 0, d0, &pre, &lethal)
                          : PhCantDieHit(cur > 0 ? (uint64_t)cur : 0, mx > 0 ? (uint64_t)mx : 0, d0, &pre);
        if (!pre && d == d0) return dmgf;  // ordinary hit: untouched
        if (fbr) {  // field boss instant reset: no death fall; FbrTick resets the fight
            if (pre) *(volatile int64_t*)(hp + 0x20) = (int64_t)pre;
            InterlockedExchange(&g_fbr_beaten, 1);
            const LONG n = InterlockedIncrement(&g_fbr_saves);
            if (n <= 40 || n % 50 == 0) Log("FIELDBOSS RESET hit #%ld (game lethal check 930C31): raw hit %d on HP %lld / %lld -> HP %lld first, lowered to %d before the game decides the reaction (no death fall); fight reset queued",
                n, d0, (long long)cur, (long long)mx, (long long)(pre ? (int64_t)pre : cur), d);
            return (float)d;
        }
        if (pre) *(volatile int64_t*)(hp + 0x20) = (int64_t)pre;
        g_cd_hit_t = (uint32_t)GetTickCount(); g_cd_hit_saved = 1; g_cd_last_out = d;
        const LONG n = InterlockedIncrement(&g_cd_pre_n);
        if (n <= 40 || n % 50 == 0) Log("CANTDIE PRE #%ld (game lethal check 930C31): raw hit %d on HP %lld / %lld would %s -> HP set to %lld, hit lowered to %d BEFORE the game decides the reaction (no death fall 0x2760 / 10084, no low-HP reaction)",
            n, d0, (long long)cur, (long long)mx, (int64_t)d0 >= cur ? "kill (death reaction)" : "end in the low-HP band", (long long)(pre ? (int64_t)pre : cur), d);
        return (float)d;
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return dmgf;
}
// 3.0.2 930C0F..930C3F (searched backwards from the 329890 HP damage site, unique match required):
//   mov rcx,[r13+1C8h] | test rcx,rcx | je +0A | test byte [rcx],0Fh | jne +05 | call 4CFC80 | mov rdx,[rax+3A0h] | cmp [rdx+48h],esi | je +0E |
//   cvttss2si eax,xmm15 | movsxd rcx,eax | cmp [rdx+58h],rcx | ja
static volatile LONG g_cd_pre_hooked;  // 0 = not tried, 1 = on, 2 = off (bytes differ)
static void CdPreHookInstall(uint8_t* hpSite) {
    if (g_cd_pre_hooked) return;
    g_cd_pre_hooked = 2;
    static const uint8_t pat[] = {0x49,0x8B,0x8D,0xC8,0x01,0x00,0x00, 0x48,0x85,0xC9, 0x74,0x0A, 0xF6,0x01,0x0F, 0x75,0x05, 0xE8,0,0,0,0,
        0x48,0x8B,0x90,0xA0,0x03,0x00,0x00, 0x39,0x72,0x48, 0x74,0x0E, 0xF3,0x41,0x0F,0x2C,0xC7, 0x48,0x63,0xC8, 0x48,0x39,0x4A,0x58, 0x77};
    uint8_t* hit = 0; int n = 0;
    __try {
        for (uint8_t* p = hpSite - 0x1800; p < hpSite; ++p) {
            int ok = 1; for (size_t i = 0; i < sizeof pat; ++i) { if (i >= 18 && i < 22) continue; if (p[i] != pat[i]) { ok = 0; break; } }
            if (ok) { hit = p; ++n; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    if (n != 1) { Log("CANTDIE PRE hook (lethal check before 329890): pattern found %d times, off (Can't die keeps the old damage-call save only)", n); return; }
    uint8_t* site = hit + 17;  // the E8 call 4CFC80
    const uintptr_t orig = (uintptr_t)(site + 5) + *(int32_t*)(site + 1);
    uint8_t* s = NearPage(site); if (!s) { Log("CANTDIE PRE hook: no stub page, off"); return; }
    uint8_t* p = s;
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xEC; *p++ = 0x38;                 // sub rsp,38h
    p = E_mov_rax(p, orig); *p++ = 0xFF; *p++ = 0xD0;                    // call 4CFC80 (rcx = [hit+1C8h], as the game set it)
    *p++ = 0x48; *p++ = 0x89; *p++ = 0x44; *p++ = 0x24; *p++ = 0x20;     // mov [rsp+20h],rax
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xC1;                               // mov rcx,rax   (victim)
    *p++ = 0x4C; *p++ = 0x89; *p++ = 0xEA;                               // mov rdx,r13   (hit)
    *p++ = 0x41; *p++ = 0x0F; *p++ = 0x28; *p++ = 0xD7;                  // movaps xmm2,xmm15 (raw damage)
    p = E_mov_rax(p, (uint64_t)NfCantDiePre); *p++ = 0xFF; *p++ = 0xD0;  // call NfCantDiePre
    *p++ = 0x44; *p++ = 0x0F; *p++ = 0x28; *p++ = 0xF8;                  // movaps xmm15,xmm0
    *p++ = 0x48; *p++ = 0x8B; *p++ = 0x44; *p++ = 0x24; *p++ = 0x20;     // mov rax,[rsp+20h]
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = 0x38; *p++ = 0xC3;     // add rsp,38h | ret
    FlushInstructionCache(GetCurrentProcess(), s, p - s);
    if (NfPatchCall(site, orig, s, "Can't die lethal check")) { g_cd_pre_hooked = 1; Log("CANTDIE PRE hook on at %llX (victim getter before the game's lethal check): Can't die lowers a lethal hit before the reaction is chosen", (unsigned long long)((uintptr_t)site - B)); }
}
static __attribute__((noinline)) void NfHpRow(uint64_t w, uint64_t row, uint64_t snap, float ratio, float x5) {  // 1D220B5: boss HP row widget 235F92C(w, row, HP snapshot copy, ...)
    if (g_cfg_nofin && row && snap) __try { uint32_t id = *(uint32_t*)(row - 0x0C);
        for (int i = 0; i < NF_N; ++i) if (g_nf_off[i] > 0 && g_nf[i].id == id) { int64_t cur = *(int64_t*)(snap + 0x20), d = cur - g_nf_off[i]; if (d < 0) d = 0;
            ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(snap, (uint64_t)d); break; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    ((void (*)(uint64_t, uint64_t, uint64_t, float, float))GrFn(0x235F92C))(w, row, snap, ratio, x5);
}
// #9319 live tries 4-6 (00:00:23, 00:03:29, 00:06:39): even at HP 2 with full Ki the boss entered a down action (KIFINISHER 35=1, bits1060 0x6000,
// runtime bit 101) 2.25 s after the floor hit, AI on or off = the native HP-floor kneel: every kneel writer (script ForceKneelDown 238E1BC, AI 7CF878
// at 1A153FF/1A15450, 2001E34, 2369F08) does ctrl+0x994 = 0x27 (kneel action), 668D74(actor) (AI off) and actor+0x91B = 1. With KiBreakHp0NonLethal a
// watched boss in its HP-0 window: 668D74 from the game is dropped (caller logged), and NfTick undoes 0x994 = 0x27 / 0x91B = 1.
static void (*o_aioff)(uint64_t); static volatile LONG g_nf_n_kneel; static volatile int g_nf_kneelblk[NF_N];
static __attribute__((noinline)) void NfAiOffDetour(uint64_t a) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if (g_cfg_nofin && g_nf_nonlethal && a && ra >= B && ra < B + g_imgSize) for (int i = 0; i < NF_N; ++i) if (g_nf[i].a == a && g_nf[i].win == 1 && g_nf_act[i]) {
        g_nf_kneelblk[i] = 1; LONG k = InterlockedIncrement(&g_nf_n_kneel);
        if (k <= 20) Log("NOFIN boss %p in the HP-0 window: native AI-off/kneel 668D74 from %llX dropped (#%ld)", (void*)a, (unsigned long long)(ra - B), k);
        return;
    }
    // #9542: the native kneel at HP > 0 during a normal Ki break (Ki <= 0 / broken) = the 'death pose' crouch the user saw; same signature (ctrl+0x994 = 0x27)
    if (g_cfg_nofin && a && ra >= B && ra < B + g_imgSize) for (int i = 0; i < NF_N; ++i) if (g_nf[i].a == a && g_nf_act[i] && g_nf[i].win == 0) {
        uint32_t r994 = 0; float kc = 1.0f; __try { if (g_nf_ctrl[i]) r994 = *(volatile uint32_t*)(g_nf_ctrl[i] + 0x994); if (g_nf_chr[i]) kc = *(float*)(g_nf_chr[i] + 0xAC); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        int drop = g_nf_kneelall && r994 == 0x27 && (kc <= 0.0f || g_nf[i].broken);
        static volatile LONG nl; if (InterlockedIncrement(&nl) <= 40) Log("NOFIN boss %p (HP > 0) native AI-off 668D74 from %llX: ctrl+994 0x%X Ki %.1f broken %d -> %s", (void*)a, (unsigned long long)(ra - B), r994, kc, g_nf[i].broken, drop ? "DROPPED (kneel in a normal Ki break, KiBreakKneelBlockAll)" : "passed");
        if (drop) { g_nf_kneelblk[i] = 1; InterlockedIncrement(&g_nf_n_kneel); return; }
        break;
    }
    o_aioff(a);
}
typedef uint8_t (*NfStFn)(uint64_t, uint32_t, uint64_t); static NfStFn g_tr_orig; static uint8_t NfStDetour(uint64_t c, uint32_t id, uint64_t r8);
// HP damage 787268 in the hit apply 329890 (r8b = hit+0x28D keepAlive) -> NfHpDamage. Installed once, by KiBreakNoFinisher or by the #22389 damage
// multipliers (whichever needs it first); NfHpDamage does both jobs. Game thread only. Returns 1 = hooked.
static volatile LONG g_hpdmg_hooked;  // 0 = not tried, 1 = on, 2 = failed (bytes differ)
static int HpDmgHookInstall(const char* who) {
    if (g_hpdmg_hooked) return g_hpdmg_hooked == 1;
    g_hpdmg_hooked = 2;
    uint8_t* site = (uint8_t*)(B + Grva(0x329890)); uint8_t* s = NearPage(site);
    // 325F40 (attacker of a hit, #22389): mov rcx,[rcx+198h] | jmp 325F4C (E9 00000000)
    g_pst_atk_ok = !memcmp((void*)(B + Grva(0x325F40)), "\x48\x8B\x89\x98\x01\x00\x00\xE9\x00\x00\x00\x00", 12);
    if (!g_pst_atk_ok) { Log("hook HP damage 329890: attacker getter 325F40 bytes differ, damage multipliers off"); PSkip_Off("Training", "hook HP damage 329890 attacker getter 325F40", "DamageDealtPct"); }  /* #163749 */
    // site - 22: mov r8b,[r13+28Dh] | xor r9d,r9d | cvttss2si edx,xmm15 | mov rcx,r12 (v2.02) or mov rcx,rsi (DLC2) | movaps xmm11,xmm0 | call 787268
    if (s && Grva(0x329890) && !memcmp(site - 22, "\x45\x8A\x85\x8D\x02\x00\x00\x45\x33\xC9\xF3\x41\x0F\x2C\xD7", 15) &&
        (!memcmp(site - 7, "\x49\x8B\xCC", 3) || !memcmp(site - 7, "\x48\x8B\xCE", 3)) &&
        !memcmp(site - 4, "\x44\x0F\x28\xD8", 4)) {
        uint8_t* p = s; *p++ = 0x4D; *p++ = 0x8B; *p++ = 0xCD;  // mov r9, r13 (the hit) = NfHpDamage's 4th argument
        p = E_mov_rax(p, (uint64_t)NfHpDamage); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
        if (NfPatchCall(site, B + Grva(0x787268), s, "HP damage 329890")) { g_hpdmg_hooked = 1; CdPreHookInstall(site);
            Log("hook HP damage 329890: on for %s (KiBreakHp0NonLethal %d: hits at the HP floor stay normal hits; damage I deal %d %%, boss deals %d %%)", who, g_nf_nonlethal, g_pst.v[PS_DMG_DEALT], g_pst.v[PS_DMG_TAKEN]); } }
    else { Log("hook HP damage 329890: bytes differ, off (%s; HP-floor hits stay lethal, damage multipliers off)", who); if (s) PSkip_Off("Training", "hook HP damage 329890", NULL); }  /* #163749 */
    return g_hpdmg_hooked == 1;
}
static void NfInstallHooks(void) {
    if (g_nf_hooked) return; g_nf_hooked = 1;
    int ok = 0;
    {   // A5F7F8 CanGrapple(rcx self, rdx target) entry: 48 89 5C 24 08 (mov [rsp+8],rbx) | 57 push rdi
        uint8_t* site = (uint8_t*)(B + Grva(0xA5F7F8)); static const uint8_t pro[6] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57};
        uint8_t* s = memcmp(site, pro, 6) ? 0 : NearPage(site);
        if (!s) { Log("NOFIN hook CanGrapple A5F7F8: prologue differs / no stub, grapple selection not blocked"); if (memcmp(site, pro, 6)) PSkip_Off("Training", "NOFIN hook CanGrapple A5F7F8", "KiBreakNoFinisher"); }  /* #163749 */
        else { uint8_t* p = s; uint8_t* je[NF_N];
            p = E_mov_rax(p, (uint64_t)&g_nf_cg_tgt); *p++ = 0x48; *p++ = 0x89; *p++ = 0x10; p = E_inc(p, &g_nf_cnt_cg);  // diag: mov [&g_nf_cg_tgt], rdx; lock inc calls
            p = E_mov_rax(p, (uint64_t)g_nf_act); p = E_cmp4(p, 2, je);
            memcpy(p, pro, 5); p += 5; *p++ = 0xFF; *p++ = 0x25; *(uint32_t*)p = 0; p += 4; *(uint64_t*)p = (uint64_t)(site + 5); p += 8;  // mov [rsp+8],rbx; jmp A5F7FD
            E_bind(je, NF_N, p); p = E_inc(p, &g_nf_cnt_sel); *p++ = 0x31; *p++ = 0xC0; *p++ = 0xC3;  // block: count; xor eax,eax; ret
            FlushInstructionCache(GetCurrentProcess(), s, p - s);
            DWORD old; VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old);
            LONG64 o8 = *(volatile LONG64*)site, n8 = o8; uint8_t* nb = (uint8_t*)&n8; nb[0] = 0xE9; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5));
            InterlockedCompareExchange64((volatile LONG64*)site, n8, o8); VirtualProtect(site, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 8); ok |= 1; }
    }
    // TASK #194914: the grab-box reject target 117C6ED is the je of the null-ctrl test right before the 117A9EE call (117A9D4: test rcx,rcx;
    // je 117C6ED; mov rcx,[rcx+8]; test rcx,rcx; jz +16h; mov rax,[rcx]; mov edx,23h), read from those byte-verified instructions instead of a
    // second rvas.json lookup never compared with the site. Not found = both grab-box hooks (117A9EE, 117A9AC) stay off.
    uintptr_t nfReject = 0;
    {   const uint32_t r = Grva(0x117A9EE); const uint8_t* g = (const uint8_t*)(B + r);
        static const uint8_t pre[5] = {0x48, 0x85, 0xC9, 0x0F, 0x84};
        static const uint8_t mid_v[17] = {0x48, 0x8B, 0x49, 0x08, 0x48, 0x85, 0xC9, 0x74, 0x16, 0x48, 0x8B, 0x01, 0xBA, 0x23, 0x00, 0x00, 0x00};
        static const uint8_t mid_d[17] = {0x48, 0x8B, 0x49, 0x08, 0x48, 0x85, 0xC9, 0x74, 0x12, 0x48, 0x8B, 0x01, 0xBA, 0x23, 0x00, 0x00, 0x00};
        if (r >= 0x1000 && !memcmp(g - 26, pre, 5) && (!memcmp(g - 17, mid_v, 17) || !memcmp(g - 17, mid_d, 17))) nfReject = (uintptr_t)(g - 17) + *(const int32_t*)(g - 21);
        if (!nfReject) { Log("NOFIN grab-box reject jump before 117A9EE: bytes differ, grab box hooks 117A9EE / 117A9AC off"); PSkip_Off("Training", "NOFIN grab-box reject jump 117A9D7", "KiBreakNoFinisher"); }  /* #163749 */
    }
    {   // 117A9EE: mov rax,[rcx]; mov edx,23h; call [rax+0C0h] (rcx = victim ctrl) -> call stub; nop. Watched boss: drop the return address, jmp 117C6ED (reject)
        uint8_t* site = (uint8_t*)(B + Grva(0x117A9EE)); static const uint8_t org[6] = {0xFF, 0x90, 0xC0, 0x00, 0x00, 0x00};
        uint8_t* s = (!nfReject || memcmp(site, org, 6) || memcmp(site - 5, "\xBA\x23\x00\x00\x00", 5)) ? 0 : NearPage(site);
        if (!s) { Log("NOFIN hook grab box 117A9EE: bytes differ / no stub, not hooked"); if (nfReject && (memcmp(site, org, 6) || memcmp(site - 5, "\xBA\x23\x00\x00\x00", 5))) PSkip_Off("Training", "NOFIN hook grab box 117A9EE", "KiBreakNoFinisher"); }  /* #163749 */
        else { uint8_t* p = s; uint8_t* je[NF_N]; p = E_mov_rax(p, (uint64_t)g_nf_ctrl); p = E_cmp4(p, 1, je);
            *p++ = 0x48; *p++ = 0x8B; *p++ = 0x01; *p++ = 0xFF; *p++ = 0xA0; *p++ = 0xC0; *p++ = 0; *p++ = 0; *p++ = 0;  // mov rax,[rcx]; jmp [rax+0C0h]
            E_bind(je, NF_N, p); p = E_inc(p, &g_nf_cnt_grab); *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = 0x08;  // add rsp,8
            p = E_mov_rax(p, nfReject); *p++ = 0xFF; *p++ = 0xE0;  // 117C6ED
            FlushInstructionCache(GetCurrentProcess(), s, p - s);
            DWORD old; VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old);
            LONG64 o8 = *(volatile LONG64*)site, n8 = o8; uint8_t* nb = (uint8_t*)&n8; nb[0] = 0xE8; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5)); nb[5] = 0x90;
            InterlockedCompareExchange64((volatile LONG64*)site, n8, o8); VirtualProtect(site, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 8); ok |= 2; }
    }
    // bit-28 box 117ABF7 (skips Ki-broken victims) is NOT hooked any more: reporting 'not broken' there would make those boxes hit a broken boss = a
    // gameplay change outside the finisher. Only the bit-31 box (hits only Ki-broken victims = finisher-type boxes) is filtered.
    for (int k = 0; k < 1; ++k) {   // 117AC17 (bit 31: hits only Ki-broken): call 4893B8(rcx = victim ai, 0x23) -> 0 for a watched boss
        uint8_t* site = (uint8_t*)(B + (k ? Grva(0x117ABF7) : Grva(0x117AC17))); uint8_t* s = NearPage(site); if (!s) continue;
        uint8_t* p = s; uint8_t* je[NF_N]; uint8_t* jz;
        *p++ = 0x48; *p++ = 0x85; *p++ = 0xC9; *p++ = 0x74; jz = p; *p++ = 0;  // test rcx,rcx; jz orig
        p = E_mov_rax(p, (uint64_t)g_nf_ai); p = E_cmp4(p, 1, je);
        *jz = (uint8_t)(p - (jz + 1)); p = E_mov_rax(p, B + Grva(0x4893B8)); *p++ = 0xFF; *p++ = 0xE0;  // orig: jmp StateTest
        E_bind(je, NF_N, p); p = E_inc(p, k ? &g_nf_cnt_b28 : &g_nf_cnt_b31); *p++ = 0x31; *p++ = 0xC0; *p++ = 0xC3;
        FlushInstructionCache(GetCurrentProcess(), s, p - s);
        if (NfPatchCall(site, B + Grva(0x4893B8), s, k ? "bit-28 box 117ABF7" : "bit-31 box 117AC17")) ok |= k ? 8 : 4;
    }
    {   uint8_t* site = (uint8_t*)(B + Grva(0x329C9F)); uint8_t* s = NearPage(site);
        const uint32_t d1a = Grva(0x329D1A);
        // stub: sub rsp,28h; call NfLethalCond; add rsp,28h; cmp al,2; jne ret; [rsp] = survive-at-HP-1 target (v2.02: 329D1A mov rdx,rsi; mov rcx,r12; call 66C188;
        // DLC2: 931975 = 329D1A-6 mov r12d,1; mov rcx,rdi; mov edx,r12d; call 6F8728); xor eax,eax; ret
        uintptr_t surv = 0;
        if (d1a && !memcmp((void*)(B + d1a), "\x48\x8B\xD6\x49\x8B\xCC\xE8", 7)) surv = B + d1a;
        else if (d1a >= 6 && !memcmp((void*)(B + d1a - 6), "\x41\xBC\x01\x00\x00\x00\x48\x8B\xCF\x41\x8B\xD4\xE8", 13)) surv = B + d1a - 6;
        if (s && Grva(0x329C9F) && !memcmp(site - 12, "\xBA\x27\x00\x00\x00", 5) && surv) { uint8_t* p = s;
            *p++ = 0x48; *p++ = 0x83; *p++ = 0xEC; *p++ = 0x28; p = E_mov_rax(p, (uint64_t)NfLethalCond); *p++ = 0xFF; *p++ = 0xD0; *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = 0x28;
            *p++ = 0x3C; *p++ = 0x02; *p++ = 0x75; uint8_t* jn = p++; p = E_mov_rax(p, surv); *p++ = 0x48; *p++ = 0x89; *p++ = 0x04; *p++ = 0x24; *p++ = 0x31; *p++ = 0xC0;
            *jn = (uint8_t)(p - (jn + 1)); *p++ = 0xC3; FlushInstructionCache(GetCurrentProcess(), s, p - s);
            if (NfPatchCall(site, B + Grva(0x4893B8), s, "lethal-hit cond 0x27 329C9F")) ok |= 16; } else { Log("NOFIN hook 329C9F: bytes differ, HP-0 window off"); if (s) PSkip_Off("Training", "NOFIN hook 329C9F", "KiBreakNoFinisher"); }  /* #163749 */
    }
    {   uint8_t* site = (uint8_t*)(B + Grva(0x1D220E3)); uint8_t* s = NearPage(site);
        if (s) { uint8_t* p = E_mov_rax(s, (uint64_t)NfKiRow); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
            if (NfPatchCall(site, B + Grva(0x235F9A4), s, "Ki row 1D220E3")) ok |= 32; }
    }
    {   uint8_t* site = (uint8_t*)(B + Grva(0x326E81)); uint8_t* s = NearPage(site);
        if (s && Grva(0x326E81) && !memcmp(site - 7, "\x48\x8B\x88\xB0\x03\x00\x00", 7)) { uint8_t* p = E_mov_rax(s, (uint64_t)NfHitProbe); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
            if (NfPatchCall(site, B + Grva(0x4893B8), s, "hit probe 326E81")) ok |= 128; }
        else if (s) PSkip_Off("Training", "NOFIN hook hit probe 326E81", "KiBreakNoFinisher");  /* #163749 */
    }
    HpDmgHookInstall("KiBreakNoFinisher");  // HP damage 329890, shared with the #22389 damage multipliers
    {   uint8_t* site = (uint8_t*)(B + Grva(0x1D220B5)); uint8_t* s2 = NearPage(site);  // HP row (rdx = row, r8 = HP snapshot copy)
        if (s2 && Grva(0x1D220B5) && !memcmp(site - 9, "\x4C\x8D\x44\x24\x30\x48\x8D\x4D\x90", 9)) { uint8_t* p = E_mov_rax(s2, (uint64_t)NfHpRow); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s2, 16);
            if (NfPatchCall(site, B + Grva(0x235F92C), s2, "HP row 1D220B5") && (g_nf_hprow_ok = 1)) Log("NOFIN hook HP row 1D220B5: on (shown HP = real - reserve, KiBreakHp0Reserve %d)", g_nf_reserve); }
        else { Log("NOFIN hook HP row 1D220B5: bytes differ, off"); if (s2) PSkip_Off("Training", "NOFIN hook HP row 1D220B5", "KiBreakHp0Reserve"); }  /* #163749 */
    }
    {   uint8_t* site = (uint8_t*)(B + Grva(0x2F7045)); uint8_t* s = NearPage(site);
        if (s) { uint8_t* p = E_mov_rax(s, (uint64_t)NfGrappleTarget); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
            if (NfPatchCall(site, B + Grva(0x867258), s, "grapple target 2F7045")) ok |= 64; }
    }
    {   uint8_t* site = (uint8_t*)(B + Grva(0x2F7015)); uint8_t* s = NearPage(site);
        if (s) { uint8_t* p = E_mov_rax(s, (uint64_t)NfDownTarget); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
            if (NfPatchCall(site, B + Grva(0x8671D4), s, "down target 2F7015")) { Log("NOFIN hook down target 2F7015 (8671D4, StateTest 9 slot ctrl+B50): on, blocked while the Ki bar is gold (#8894)"); } else Log("NOFIN hook down target 2F7015: OFF (call site differs)"); }
    }
    {   // #9135 (a) 117A9AC: test al,al; jns +7A/74; mov rax,[rsi/rdi+3B0h] (11 bytes) -> jmp stub. Victim actor = rbx (its ctrl is tested at 117A9EE).
        uint8_t* site = (uint8_t*)(B + Grva(0x117A9AC));
        static const uint8_t org_v[11] = {0x84, 0xC0, 0x79, 0x7A, 0x48, 0x8B, 0x86, 0xB0, 0x03, 0x00, 0x00};
        static const uint8_t org_d[11] = {0x84, 0xC0, 0x79, 0x74, 0x48, 0x8B, 0x87, 0xB0, 0x03, 0x00, 0x00};
        const int match_ac = Grva(0x117A9AC) && (!memcmp(site, org_v, 11) || !memcmp(site, org_d, 11));
        uint8_t* s = !nfReject || !match_ac ? 0 : NearPage(site);
        if (!s) { Log("NOFIN hook plain grab box 117A9AC: bytes differ / no stub, not hooked (%02X %02X %02X %02X)", site[0], site[1], site[2], site[3]); if (nfReject && !match_ac) PSkip_Off("Training", "NOFIN hook plain grab box 117A9AC", "KiBreakBlockDeathBlow"); }  /* #163749 */
        else { uint8_t* p = s; uint8_t* je[4]; uint8_t* jz;
            *p++ = 0x48; *p++ = 0x85; *p++ = 0xDB; *p++ = 0x74; jz = p++;  // test rbx,rbx; jz orig
            *p++ = 0x50; p = E_mov_rax(p, (uint64_t)g_nf_goldact); p = E_cmp4(p, 3, je); *p++ = 0x58;  // push rax; cmp rbx,[rax+8i] x4; pop rax
            *jz = (uint8_t)(p - (jz + 1));
            uint8_t* orig = p; *p++ = 0x84; *p++ = 0xC0; *p++ = 0x79; uint8_t* jns = p++;  // test al,al; jns L1
            *p++ = 0x48; *p++ = 0x8B; *p++ = site[6]; *p++ = 0xB0; *p++ = 0x03; *p++ = 0; *p++ = 0;  // mov rax,[rsi/rdi+3B0h]
            *p++ = 0xFF; *p++ = 0x25; *(uint32_t*)p = 0; p += 4; *(uint64_t*)p = (uint64_t)(site + 11); p += 8;  // 117A9B7 = the next instruction (#194914)
            *jns = (uint8_t)(p - (jns + 1)); *p++ = 0xFF; *p++ = 0x25; *(uint32_t*)p = 0; p += 4; *(uint64_t*)p = (uint64_t)(site + 4 + (int8_t)site[3]); p += 8;  // 117AA2A = the verified jns rel8 target
            E_bind(je, 4, p); *p++ = 0x58; p = E_inc(p, &g_nf_cnt_grab0);  // block: pop rax; count; jmp 117C6ED (reject)
            *p++ = 0xFF; *p++ = 0x25; *(uint32_t*)p = 0; p += 4; *(uint64_t*)p = nfReject; p += 8;  // 117C6ED
            (void)orig; FlushInstructionCache(GetCurrentProcess(), s, p - s);
            DWORD old; VirtualProtect(site, 11, PAGE_EXECUTE_READWRITE, &old);
            uint8_t nb[11]; memset(nb, 0x90, sizeof nb); nb[0] = 0xE9; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5));
            memcpy(site + 5, nb + 5, 6); InterlockedExchange((volatile LONG*)(site + 1), *(LONG*)(nb + 1)); site[0] = 0xE9;
            VirtualProtect(site, 11, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 11);
            Log("NOFIN hook plain grab box 117A9AC: on (grab boxes without the Ki-broken flag miss a gold boss, #9135)"); }
    }
    {   static const uint8_t mp[15] = {0x48,0x89,0x5C,0x24,0x08, 0x48,0x89,0x6C,0x24,0x10, 0x48,0x89,0x74,0x24,0x18};
        if (g_mot_orig) { } else if (!HOOK_IF(g_mot_orig, 0x3F21A4, mp, 15, 15, (void*)NfMotDetour)) { Log("NOFIN motion hook 3F21A4: prologue differs, OFF (HP floor keeps the native pose)"); PSkip_Off("Training", "NOFIN motion hook 3F21A4", "KiBreakNoFinisher"); }  /* #163749 */
        else { Log("NOFIN motion hook 3F21A4: on (HP-floor motion 0x308 -> Ki-break stagger id %d (0 = learned), #9297)", g_cfg_stag_id); }
    }
    if (g_nf_nonlethal && !o_aioff) { static const uint8_t pro[13] = {0x40,0x53, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0x99,0xB0,0x03,0x00,0x00};
        if (!HOOK_IF(o_aioff, 0x668D74, pro, 13, 13, (void*)NfAiOffDetour)) { Log("NOFIN kneel block 668D74: prologue differs, OFF"); PSkip_Off("Training", "NOFIN kneel block 668D74", "KiBreakHp0NonLethal"); }  /* #163749 */
        else { Log("NOFIN kneel block 668D74: on (HP-0 window: no native HP-floor kneel / AI off, #9319)"); } }
    if (g_nf_st27) {  // #9135 (b): StateTest default impl 2E9948 detour (shared with the nofintrace aid)
        static const uint8_t pro[15] = {0x48,0x8B,0xC4, 0x48,0x89,0x58,0x08, 0x48,0x89,0x70,0x10, 0x48,0x89,0x78,0x20};
        if (g_tr_orig) Log("NOFIN death-blow test 2E9948: on (detour already in)");
        else if (!HOOK_IF(g_tr_orig, 0x2E9948, pro, 15, 15, (void*)NfStDetour)) { Log("NOFIN death-blow test 2E9948: prologue differs, OFF"); PSkip_Off("Training", "NOFIN death-blow test 2E9948", "KiBreakBlockDeathBlow"); }  /* #163749 */
        else { Log("NOFIN death-blow test 2E9948: on (StateTest 0x27 false for a gold boss, #9135)"); }
    }
    Log("NOFIN hooks (KiBreakNoFinisher %d, window %d ms): CanGrapple %s, grab box %s, bit-31 box %s, bit-28 box %s (off by design), lethal cond %s, Ki row drain %s, grapple target %s, hit probe %s", g_cfg_nofin, g_cfg_nofin_ms,
        ok & 1 ? "on" : "OFF", ok & 2 ? "on" : "OFF", ok & 4 ? "on" : "OFF", ok & 8 ? "on" : "OFF", ok & 16 ? "on" : "OFF", ok & 32 ? "on" : "OFF", ok & 64 ? "on" : "OFF", ok & 128 ? "on" : "OFF");
}
static uint64_t NfFirstBoss(void) { for (int i = 0; i < NF_N; ++i) if (g_nf[i].a) return g_nf[i].a; return g_nsp ? (uint64_t)g_sp_actor[g_nsp - 1] : 0; }
// test aid 'nofintrace [ms]': every StateTest (default impl 2E9948) on the watched boss's ctrl for ms, aggregated by (caller, caller's caller, id):
// count, true count, first / last ms. Used to find the gate the LB grapple really reads (CanGrapple A5F7F8 is never called, live 02:04).
typedef uint8_t (*NfStFn)(uint64_t, uint32_t, uint64_t);
static NfStFn g_tr_orig; static volatile uint64_t g_tr_ctrl; static volatile DWORD g_tr_t0, g_tr_until; static volatile LONG g_tr_on, g_tr_dumped = 1;
#define NF_TRN 512
static struct { volatile LONG64 key; volatile LONG n, nt; volatile DWORD t1, t2; uint32_t f2; } g_ntr[NF_TRN];
static uint8_t NfStDetour(uint64_t c, uint32_t id, uint64_t r8) {
    uint8_t r = g_tr_orig(c, id, r8);
    if (r && id == 0x27 && c && g_nf_st27 && g_cfg_nofin) {  // #9135 (b): no death-blow offer on a gold boss
        for (int i = 0; i < 4; ++i) if (g_nf_goldctrl[i] == c) {
            uint64_t a = g_nf_goldact[i]; if (!a || a == g_kill_act) break;
            void* fr[2] = {0}; USHORT k = RtlCaptureStackBackTrace(1, 2, fr, 0);
            uintptr_t f1 = k >= 1 ? (uintptr_t)fr[0] : 0, site = (f1 - B == Grva(0x4893EB) && k >= 2) ? (uintptr_t)fr[1] : f1;
            if (site < B || site >= B + g_imgSize) break;  // our own stubs (lethal-hit 329C9F, revive 787004) decide themselves
            uint32_t rv = (uint32_t)(site - B); if (rv == Grva(0xE43BF7) || rv == Grva(0x21FAEFF)) break;  // native damage revive tests: keep (no death instead of HP 1)
            LONG n = InterlockedIncrement(&g_nf_cnt_st27); if (n <= 8 || n % 500 == 0) Log("NOFIN death-blow test (StateTest 0x27) on gold boss %p from %X -> false (#%ld)", (void*)a, rv, n);
            return 0;
        }
    }
    if (g_tr_on && c == g_tr_ctrl) {
        void* fr[3] = {0}; USHORT k = RtlCaptureStackBackTrace(1, 2, fr, 0);
        uint32_t f1 = k >= 1 ? (uint32_t)((uintptr_t)fr[0] - B) : 0, f2 = k >= 2 ? (uint32_t)((uintptr_t)fr[1] - B) : 0;
        if (f1 != Grva(0x4893EB)) f2 = 0;  // direct vtable caller: f1 is the site
        LONG64 key = ((LONG64)(f1 == Grva(0x4893EB) ? f2 : f1) << 16) | (id & 0x7FFF) | ((LONG64)(f1 == Grva(0x4893EB)) << 15);
        DWORD now = GetTickCount() - g_tr_t0;
        for (uint32_t i = (uint32_t)(key * 2654435761u) % NF_TRN, j = 0; j < NF_TRN; ++j, i = (i + 1) % NF_TRN) {
            LONG64 cur = g_ntr[i].key;
            if (cur == 0) { if (InterlockedCompareExchange64(&g_ntr[i].key, key, 0) != 0 && g_ntr[i].key != key) continue; g_ntr[i].t1 = now; g_ntr[i].f2 = f2; cur = key; }
            if (cur == key) { InterlockedIncrement(&g_ntr[i].n); if (r) InterlockedIncrement(&g_ntr[i].nt); g_ntr[i].t2 = now; break; }
        }
    }
    return r;
}
static void NfTraceStart(DWORD ms) {
    uint64_t a = NfFirstBoss(), ctrl = 0;
    if (!a || !(ctrl = ActorCtrl(a))) { Log("CMD nofintrace: no boss"); return; }
    if (!g_tr_orig) { static const uint8_t pro[15] = {0x48,0x8B,0xC4, 0x48,0x89,0x58,0x08, 0x48,0x89,0x70,0x10, 0x48,0x89,0x78,0x20};
        if (!HOOK_IF(g_tr_orig, 0x2E9948, pro, 15, 15, (void*)NfStDetour)) { Log("CMD nofintrace: 2E9948 prologue differs"); return; } }
    memset((void*)g_ntr, 0, sizeof g_ntr); g_tr_ctrl = ctrl; g_tr_t0 = GetTickCount(); g_tr_until = g_tr_t0 + ms; g_tr_dumped = 0; g_tr_on = 1;
    Log("CMD nofintrace: boss %p ctrl %p, %lu ms", (void*)a, (void*)ctrl, ms);
}
// test aid 'nofinsnap' / 'nofindiff': dword diff of the watched boss actor (0xC000 B), its ai (0x2000) and ctrl (0x2000) between the snap and now
static uint8_t g_snp[3][0xC000]; static uint64_t g_snpBase[3]; static const uint32_t g_snpLen[3] = {0xC000, 0x2000, 0x2000};
static __attribute__((noinline)) void NfSnap(int diff) {
    uint64_t a = NfFirstBoss(), ai = 0, ctrl = 0; if (!a || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl)) { Log("CMD nofinsnap: no boss"); return; }
    uint64_t base[3] = {a, ai, ctrl}; static const char* nm[3] = {"actor", "ai", "ctrl"}; int nd = 0;
    for (int k = 0; k < 3; ++k) {
        if (!diff) { g_snpBase[k] = base[k]; __try { memcpy(g_snp[k], (void*)base[k], g_snpLen[k]); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("CMD nofinsnap: %s read fault", nm[k]); } continue; }
        if (g_snpBase[k] != base[k]) { Log("CMD nofindiff: %s moved", nm[k]); continue; }
        __try { for (uint32_t o = 0; o < g_snpLen[k]; o += 4) { uint32_t was = *(uint32_t*)(g_snp[k] + o), now = *(uint32_t*)(base[k] + o);
            if (was != now && nd < 300) { nd++; Log("NOFIN diff %s+%04X: %08X -> %08X (%g -> %g)", nm[k], o, was, now, *(float*)&was, *(float*)&now); } } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    Log("CMD nofin%s: actor %p ai %p ctrl %p, %d diffs", diff ? "diff" : "snap", (void*)a, (void*)ai, (void*)ctrl, nd);
}
static void NfTraceTick(void) {
    if (g_tr_dumped || (int)(GetTickCount() - g_tr_until) < 0) return;
    g_tr_on = 0; g_tr_dumped = 1; int m = 0;
    for (int i = 0; i < NF_TRN; ++i) if (g_ntr[i].key) { LONG64 k = g_ntr[i].key; m++;
        Log("NOFIN trace: %s %06llX id %02llX n %ld true %ld t %lu..%lu ms", (k >> 15) & 1 ? "via4893B8 from" : "vcall at", (unsigned long long)(k >> 16), (unsigned long long)(k & 0x7FFF), g_ntr[i].n, g_ntr[i].nt, g_ntr[i].t1, g_ntr[i].t2); }
    Log("NOFIN trace end: %d keys", m);
}
static void NfClear(int s) { g_nf_off[s] = 0; g_nf_goldact[s] = 0; g_nf_goldctrl[s] = 0; g_nf_chr[s] = 0; g_nf_act[s] = 0; g_nf_ai[s] = 0; g_nf_ctrl[s] = 0; g_nf_drain[s].on = 0; g_nf_drain[s].id = 0; g_nf_fbId[s] = 0; memset(&g_nf[s], 0, sizeof g_nf[s]); }
// Live 00:32:11: KiSetCur(K, -max) leaves the boss at Ki -1000 but NOT broken (no exhaustion, it kept attacking): the break is the hit-reaction when a hit's
// Ki damage takes the Ki across 0 (327DEC). So 'break' = prime the Ki to 0.5: the next hit breaks the boss natively (NfLethalCond primes inside the lethal hit).
static __attribute__((noinline)) void NfBreakNow(uint64_t st, const char* why, uint64_t a) {
    __try { if (*(float*)(st + 0xAC) <= 0.5f) return; ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("NOFIN break: exception"); return; }
    float kc = 0; __try { kc = *(float*)(st + 0xAC); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    NfLog("NOFIN Ki primed boss %p (%s): Ki -> %.1f (next hit breaks it)", (void*)a, why, kc);
}
// test aid prime hold (kibreaknow), independent of the toggle so the toggle-off baseline gets the same native break
static uint64_t g_kbt_a; static DWORD g_kbt_until;
static int NfPrimeHold(uint64_t a, DWORD ms) { if (!a) return 0; g_kbt_a = a; g_kbt_until = GetTickCount() + ms; return 1; }
static __attribute__((noinline)) void NfTestPrime(void) {
    if (!g_kbt_a) return;
    uint64_t a = g_kbt_a, st = 0, ai = 0; float kc = 0; int brk = 0;
    if ((int)(g_kbt_until - GetTickCount()) <= 0 || !Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai) { g_kbt_a = 0; return; }
    __try { kc = *(float*)(st + 0xAC); brk = KbState(ai, 0x23) || *(float*)(st + 0x98 + 0x5C) > 0 || *(float*)(st + 0x98 + 0x74) > 0 || *(float*)(st + 0x98 + 0x7C) > 0 || *(uint8_t*)(st + 0x98 + 0x83);
            if (brk) { g_kbt_a = 0; return; } if (kc > 0.5f) ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kbt_a = 0; }
}
static inline __attribute__((always_inline, nodebug)) void NfTickGoldSet(int gold) {
if (gold != g_nf_gold) { g_nf_gold = gold; NfLog("NOFIN gold Ki bar %s", gold ? "ON" : "off"); if (gold && g_nf_dumpN <= 0) g_nf_dumpN = 48; }
}
static __attribute__((noinline)) void NfTick(void) {
    NfTestPrime(); NfTraceTick();
    {   static LONG lastCg; static DWORD tCg; LONG c = g_nf_cnt_cg; DWORD now0 = GetTickCount();
        if (c != lastCg && now0 - tCg > 1000) { tCg = now0; uint64_t t = g_nf_cg_tgt, a = NfFirstBoss(), ai = 0, ctrl = 0; if (a && Rd64(a + 0x3B0, &ai) && ai) Rd64(ai + 8, &ctrl);
            NfLog("NOFIN diag CanGrapple calls %ld (+%ld), last target %p: %s (boss %p ai %p ctrl %p), blocked %ld, toggle %d", c, c - lastCg, (void*)t, t && t == a ? "THE BOSS" : t && (t == ai || t == ctrl) ? "boss ai/ctrl" : "other", (void*)a, (void*)ai, (void*)ctrl, g_nf_cnt_sel, g_cfg_nofin);
            lastCg = c; }
    }
    if (!g_cfg_nofin) { if (g_nf_gold || g_nf_act[0] || g_nf_act[1] || g_nf_act[2] || g_nf_act[3]) { for (int s = 0; s < NF_N; ++s) NfClear(s); g_nf_gold = 0; } g_nf_goldw = 0.0f; return; }
    if (!g_gold_hooked) { HookGoldKi(); HookGoldQuad(); g_gold_hooked = 1; }  // turned on at run time (Boss Rematch menu / 'nofin 1')
    if (!g_nf_hooked) NfInstallHooks();
    DWORD now = GetTickCount();
    uint64_t act[NF_N] = {0}; uint32_t ids[NF_N] = {0}; int n = 0;
    {   uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;  // boss gauge rows (as KbCollect / BossGaugeRowsUpdate) + the boss-mode boss
        if (GrRd64(Grva(0x45C84A8), &root) && root && Rd64(root + TrBossHudOff(), &hud) && hud && Rd64(hud + 0x3C0, &r0) && Rd64(hud + 0x3C8, &r1) && r0 && r1 > r0 && (r1 - r0) / 0x60 <= 8)
            for (uint64_t r = r0; r < r1 && n < NF_N; r += 0x60) {
                uint32_t slot = 0, id = 0; __try { slot = *(uint32_t*)r; id = *(uint32_t*)(r + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
                if (slot >= 3 || !id) continue;
                uint64_t w = FindWrapper(id), a = 0; if (!w || !Rd64(w, &a) || !a) continue;
                int dup = 0; for (int i = 0; i < n; ++i) if (act[i] == a) dup = 1; if (!dup) { ids[n] = id; act[n++] = a; }
            }
        if (g_bm.active && n < NF_N) { uint64_t a = ActorByHandle(g_bm.id); int dup = 0; for (int i = 0; i < n; ++i) if (act[i] == a) dup = 1; if (a && !dup) { ids[n] = 0; act[n++] = a; } }
    }
    static int nf_prev23[NF_N];
    for (int s = 0; s < NF_N; ++s) if (g_nf[s].a) { int here = 0; for (int k = 0; k < n; ++k) if (act[k] == g_nf[s].a && !KbIdChanged(g_nf[s].id, ids[k])) here = 1; if (!here && now - g_nf[s].seen > 3000) NfClear(s); }
    int gold = 0; float fadeW = 0.0f;
    for (int k = 0; k < n; ++k) {
        uint64_t a = act[k], st = 0, ai = 0, ctrl = 0, hc = 0, hm = 0;
        if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl || !ActorHp(a, &hc, &hm) || !hm) continue;
        int s = -1; for (int i = 0; i < NF_N; ++i) if (g_nf[i].a == a) s = i;
        if (s >= 0 && KbIdChanged(g_nf[s].id, ids[k])) { NfClear(s); nf_prev23[s] = 0; s = -1; }
        if (s < 0) { for (int i = 0; i < NF_N; ++i) if (!g_nf[i].a) { s = i; break; } if (s < 0) continue; NfClear(s); nf_prev23[s] = 0; g_nf[s].a = a; g_nf[s].hits0 = g_nf_hits[s];
            NfLog("NOFIN watch boss %p (row id %u) HP %llu/%llu: grapple blocked, gold Ki while broken, HP-0 window %d ms", (void*)a, ids[k], hc, hm, g_cfg_nofin_ms); }
        g_nf[s].seen = now; if (ids[k]) g_nf[s].id = ids[k];
        if (g_nf_nonlethal && g_nf_reserve && g_nf_hprow_ok && !g_nf_off[s] && g_nf[s].win == 0 && hc > 0 && hc <= hm / 5 && g_nf[s].id) {  // #9319 hidden HP reserve
            int dead0 = 0; __try { dead0 = *(int32_t*)(st + 0x48) == 1; } __except (EXCEPTION_EXECUTE_HANDLER) { dead0 = 1; }
            if (!dead0) { int64_t off = (int64_t)(hm / 5); __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, hc + (uint64_t)off); g_nf_off[s] = off; } __except (EXCEPTION_EXECUTE_HANDLER) { }
                NfLog("NOFIN boss %p HP %llu/%llu: hidden reserve %lld added (real HP %llu, HP bar shows real - reserve; no hit can be lethal now)", (void*)a, hc, hm, (long long)off, hc + (uint64_t)off); }
        }
        if (g_nf_off[s] > 0) { uint64_t real = hc; ActorHp(a, &real, &hm); hc = real > (uint64_t)g_nf_off[s] ? real - (uint64_t)g_nf_off[s] : 0; if (hc < 1) hc = 1; }
        { static uint64_t lastHp[NF_N]; static int nHpLog; if (hc != lastHp[s] && hc * 20 < hm && nHpLog < 80) { nHpLog++; NfLog("NOFIN boss %p HP %llu -> %llu (win %d)", (void*)a, lastHp[s], hc, g_nf[s].win); } lastHp[s] = hc; }
        int dead = 0, s23 = 0; float x5c = 0, x74 = 0, x7c = 0, kc = 0; uint8_t x83 = 0;
        __try { dead = *(int32_t*)(st + 0x48) == 1; x5c = *(float*)(st + 0x98 + 0x5C); x74 = *(float*)(st + 0x98 + 0x74); x7c = *(float*)(st + 0x98 + 0x7C); x83 = *(uint8_t*)(st + 0x98 + 0x83); kc = *(float*)(st + 0xAC);
                s23 = KbState(ai, 0x23); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        // user #8894: Yoritomo sat at Ki 0 for 5 s+ (16:30:27-32) with neither state 0x23 nor the exhausted fields set: no gold, no block. Ki <= 0 = stagger too.
        // #9133: an exhausted field alone (0x23 over) no longer holds the gold once the Ki refills (> 0): that kept a full gold bar while the native bar refilled
        int exh = x5c > 0 || x74 > 0 || x7c > 0 || x83, ki0 = kc <= 0.0f && g_nf[s].win != 1, broken = s23 || (exh && kc <= 0.0f) || ki0;
        if (g_nf[s].win >= 2 && !dead && hc > NF_FLOOR) { g_nf[s].win = 0; g_nf[s].tries = 0; g_nf[s].aiHeld = 0; NfLog("NOFIN boss %p alive again (HP %llu, actor reused after despawn/summon): window re-armed", (void*)a, hc); }
        if (dead) { g_nf_off[s] = 0; if (g_nf[s].win == 1) NfLog("NOFIN boss %p died during the HP-0 window", (void*)a); g_nf_act[s] = 0; g_nf_ai[s] = 0; g_nf_ctrl[s] = 0; g_nf_drain[s].on = 0; g_nf_goldact[s] = 0; g_nf_goldctrl[s] = 0; g_nf[s].win = 3; continue; }
        g_nf_act[s] = a; g_nf_ai[s] = ai; g_nf_ctrl[s] = ctrl; g_nf_chr[s] = st;
        {   if (s23 && !nf_prev23[s] && ((g_nf[s].win == 0 && hc > 1) || g_nf[s].win == 1)) {  // #9987: the HP-0 window's break too (death-like crouch FA6/4E3E seen while comboing)  // native Ki break started: learn its stagger motion id (#9297)
                uint32_t mid = g_mot_id[s]; DWORD mt = g_mot_t[s];
                if (mid && mid != 0x308 && now - mt < 400) { if (g_nf_brk_id != mid) NfLog("NOFIN boss %p Ki-break stagger motion learned: 0x%X (requested %lu ms before the break was seen)", (void*)a, mid, now - mt); g_nf_brk_id = mid; }
                else NfLog("NOFIN boss %p Ki break started, no motion request in the last 400 ms (last 0x%X %lu ms ago)", (void*)a, mid, mt ? now - mt : 0);
                g_nf[s].brkAct = ActIdOf(ctrl); g_nf[s].tBrk = now ? now : 1; g_nf[s].tSwap = 0; g_nf[s].tFixLast = 0; g_nf[s].nFix = 0; }  // #9895 break start action (log); #9937 fix state reset
            if (!s23) g_nf[s].tBrk = 0;
            nf_prev23[s] = s23; }
        // #9946/#10014/#10069 learn the boss's good Ki-break action = the action it holds >= 300 ms inside its own REAL Ki-break stagger (state 0x23 with the
        // stagger action's runtime bits 62/45/33 next to the break bit 0x3A; Yoritomo: 0x4E4C, bits 4400200200003000). First one per boss wins (= the stagger
        // start action), never overwritten, saved per boss in Nioh3Training_learned.ini so the next session has it before its first break.
        // #10069 kibreak_fix3: no longer learned from the gold-Ki phase (Ki < 0, 0x23 off): those are hit-react/exhausted moves (0x4E37/0x4E38/0x4E42); forcing
        // one ended the break (03:36:08: 0x4E42 forced, 0x23 off 15 ms later). Bug fix: the old test required bit 0x3A CLEAR, which a real stagger never has.
        if (g_nf_actfix && g_nf[s].win == 0 && hc > NF_FLOOR) {
            static uint32_t lastA[NF_N]; static DWORD tA[NF_N]; uint32_t cur = ActIdOf(ctrl); uint64_t wg = 0;
            __try { wg = *(volatile uint64_t*)(ctrl + 0x1060); } __except (EXCEPTION_EXECUTE_HANDLER) { }
            int stag = s23 && (wg & ((1ull << 62) | (1ull << 45) | (1ull << 33))) != 0;
            if (!stag || cur != lastA[s]) { lastA[s] = cur; tA[s] = now; }
            else if (now - tA[s] >= 300u) { int l = NfLrn(g_tr.active && g_tr.chr ? g_tr.chr : g_nf[s].id ? g_nf[s].id : 0xFFFF);
                if (!g_nf_lrn[l].good && cur < 0xFFFF && !NfActBadFor(l, cur)) { g_nf_lrn[l].good = cur; NfLrnSave(l); NfLog("NOFIN boss %p: learned GOOD Ki-break action 0x%X (real stagger, bits %016llX, stable %lu ms, key %X)", (void*)a, cur, wg, now - tA[s], g_nf_lrn[l].id); } }
        }
        // user #23432/#23436 auto fallback stagger (auto_stagger.h): learn the boss's hit-reaction action from its own action runs outside any Ki break
        // (alive, not broken, Ki > 0, not in the HP-0 window). Runs that start <= 200 ms after a landed hit (hit probe 326E81) count as hit runs.
        if (g_nf_autostag && g_nf_actfix) {
            static AstTrack trk[NF_N]; static uint64_t trkA[NF_N];
            if (trkA[s] != a) { memset(&trk[s], 0, sizeof trk[s]); trkA[s] = a; }
            uint32_t cur = ActIdOf(ctrl), rid = 0, rms = 0; int rhit = 0;
            int learnable = g_nf[s].win == 0 && hc > NF_FLOOR && !broken && !s23 && kc > 0.0f;
            if (cur != 0xFFFFFFFFu && AstStep(&trk[s], cur, now, g_nf_hitT[s], learnable, &rid, &rhit, &rms)) {
                int l = NfLrn(g_tr.active && g_tr.chr ? g_tr.chr : g_nf[s].id ? g_nf[s].id : 0xFFFF); AstAdd(g_nf_lrn[l].st, AST_N, rid, rhit, rms);
                if (rhit) { uint32_t pick = AstPick(g_nf_lrn[l].st, AST_N, NfAstBad, (void*)(intptr_t)l);
                    if (pick && pick != g_nf_lrn[l].autoId) { uint32_t was = g_nf_lrn[l].autoId; g_nf_lrn[l].autoId = pick; NfLrnSave(l);
                        int e = -1; for (int i = 0; i < AST_N; ++i) if (g_nf_lrn[l].st[i].id == pick) e = i;
                        static int nau; if (++nau <= 40 && e >= 0) NfLog("NOFIN boss %p: learned AUTO stagger (hit reaction) 0x%X: %u of %u runs start <= %d ms after a hit, avg %u ms (was 0x%X, real-stagger good 0x%X, key %X)",
                            (void*)a, pick, g_nf_lrn[l].st[e].nHit, g_nf_lrn[l].st[e].n, AST_HIT_MS, g_nf_lrn[l].st[e].ms / (g_nf_lrn[l].st[e].nHit ? g_nf_lrn[l].st[e].nHit : 1), was, g_nf_lrn[l].good, g_nf_lrn[l].id); } } }
        }
        // #9895 Ki-break action swap fix (see g_nf_actfix)
        if (g_nf_actfix && g_nf[s].win == 0 && hc > NF_FLOOR && s23 && g_nf[s].tBrk) {  // #10014: NOT in the HP-0 window - the forced swap to a non-stagger move ended the break after 125 ms and the boss moved away mid-combo
            // #9937: bad action id (KiBreakActBadIds) -> the good one (KiBreakActGoodId); brkAct = the start action, log only
            int l = NfLrn(g_tr.active && g_tr.chr ? g_tr.chr : g_nf[s].id ? g_nf[s].id : 0xFFFF);
            uint32_t cur = ActIdOf(ctrl), b0 = g_nf[s].brkAct, good = g_nf_lrn[l].good ? g_nf_lrn[l].good : g_nf_actgood; DWORD el = now - g_nf[s].tBrk;
            int isAuto = 0; if (!good && g_nf_autostag && g_nf_lrn[l].autoId && !NfActBadFor(l, g_nf_lrn[l].autoId)) { good = g_nf_lrn[l].autoId; isAuto = 1; }  // user #23432: no real stagger learned -> hit reaction
            // #10069 kibreak_fix3: the swap fires ONLY on a BARE break (break bit 0x3A without the stagger bits 62/45/33 = Ki broken but no stagger action: the
            // crouch / 'death stance', starts on 0xFA6 or 0x4E3E). A real stagger is never touched - its own 0x4E4C -> 0x4E3E change is natural (03:06:24: 7 hits,
            // full 3.8 s break) and the old id-based swap cut it short (03:28:43: 0x4E3E -> 0x4E42 forced, break over 11 ms later). Target = the boss's own learned
            // stagger start action, so the bare break gets the genuine stagger. Bad ids are still learned (log / ini) but no longer gate anything.
            uint64_t wb = 0; __try { wb = *(volatile uint64_t*)(ctrl + 0x1060); } __except (EXCEPTION_EXECUTE_HANDLER) { }
            int bare = (wb & (1ull << 0x3A)) && !(wb & ((1ull << 62) | (1ull << 45) | (1ull << 33)));
            int noanim = bare || cur == 0xFFFF;  // user #23432: Ki-broken (0x23) with NO action at all = no animation either
            if (bare && cur != good && !NfActBadFor(l, cur)) { NfLrnBad(l, cur); NfLog("NOFIN boss %p: learned BAD Ki-break action 0x%X (bare crouch bits %016llX, key %X)", (void*)a, cur, wb, g_nf_lrn[l].id); }
            if (noanim && !good) { static int nng; if (++nng <= 10) NfLog("NOFIN boss %p: %s Ki break (action 0x%X, bits %016llX) but no real-stagger action and no AUTO hit reaction learned for key %X yet -> left as is", (void*)a, bare ? "BARE" : "NO-ACTION", cur, wb, g_nf_lrn[l].id); }
            if (!noanim || !good || cur == good || el > (DWORD)g_nf_actfix_win) g_nf[s].tSwap = 0;
            else if (!g_nf[s].tSwap) g_nf[s].tSwap = now ? now : 1;
            else if (now - g_nf[s].tSwap >= (DWORD)g_nf_actfix_ms && g_nf[s].nFix < g_nf_actfix_max && (!g_nf[s].tFixLast || now - g_nf[s].tFixLast >= (DWORD)g_nf_actfix_gap)) {
                uint64_t w0 = 0; int ok = 1;
                __try { w0 = *(volatile uint64_t*)(ctrl + 0x1060);
                    if (g_nf_actfix_mode == 1) *(volatile uint32_t*)(ctrl + 0x2E4) = good;
                    else ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)good, 0, 0.0f);
                } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
                g_nf[s].nFix++; g_nf[s].tSwap = 0; g_nf[s].tFixLast = now ? now : 1; g_nf_fbId[s] = isAuto ? good : 0;
                static int nfx; if (++nfx <= 60) NfLog("NOFIN boss %p HP %llu: bad Ki-break action 0x%X at +%lu ms while broken (start 0x%X, 23=1, bits1060 %016llX%s) -> %s action 0x%X requested (%s)%s, now 0x%X (#%d, KiBreakActFix)",
                    (void*)a, hc, cur, el, b0, w0, (w0 & (1ull << 0x3A)) && !(w0 & ((1ull << 62) | (1ull << 45) | (1ull << 33))) ? " BARE" : "", isAuto ? "AUTO stagger (hit reaction)" : "good", good,
                    g_nf_actfix_mode == 1 ? "pending +2E4" : "forced 66C4A8", ok ? "" : " FAULTED", ActIdOf(ctrl), g_nf[s].nFix);
            }
        }
        {   // #10069: one result line 200 ms after each swap: did the break stay on with the real stagger bits?
            static DWORD tChk[NF_N]; if (g_nf[s].tFixLast && g_nf[s].tFixLast != tChk[s] && now - g_nf[s].tFixLast >= 200) { tChk[s] = g_nf[s].tFixLast;
                uint64_t wr = 0; __try { wr = *(volatile uint64_t*)(ctrl + 0x1060); } __except (EXCEPTION_EXECUTE_HANDLER) { }
                static int nr; if (++nr <= 60) NfLog("NOFIN boss %p KiBreakActFix result +%lu ms: action 0x%X, 23=%d, bits1060 %016llX (%s)", (void*)a, now - g_nf[s].tFixLast, ActIdOf(ctrl), s23, wr,
                    !s23 ? "break ENDED" : (wr & ((1ull << 62) | (1ull << 45) | (1ull << 33))) ? "real stagger" : "still bare"); } }
        // prime hold: the whole HP-0 window keeps the Ki at 0.5 while the boss is not broken, so the next hit's Ki damage breaks it natively
        if (g_nf_prime && !broken && kc > 0.5f && g_nf[s].win == 1) { __try { if (g_nf_off[s] > 0) *(float*)(st + 0xAC) = 0.5f; else ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
        if (broken != g_nf[s].broken) { g_nf[s].broken = broken; if (!broken && g_nf[s].win == 1) g_nf[s].nRebreak++;
            NfLog("NOFIN boss %p Ki %s (23=%d exhausted %d ki0 %d, Ki %.1f, HP %llu/%llu); blocked so far: down target %ld, grapple target %ld, CanGrapple %ld, grab box %ld, plain grab box %ld, death-blow test %ld, bit-31 box %ld, bit-28 box %ld", (void*)a, broken ? "BROKEN -> gold Ki bar" : "recovered", s23, exh, ki0, kc, hc, hm,
                  g_nf_cnt_down, g_nf_cnt_tgt, g_nf_cnt_sel, g_nf_cnt_grab, g_nf_cnt_grab0, g_nf_cnt_st27, g_nf_cnt_b31, g_nf_cnt_b28); }
        // #9542 (user play 00:27-00:35): normal Ki breaks at HP > 0 came in two kinds: Ki <= 0 then state 0x23 (KIBREAK start, 3.8 s stagger, Ki back to
        // 55 %), and Ki <= 0 for 7-8 s with 0x23 / exhausted / 0x35 never set, then Ki straight to 70-88 % (00:29:26, 00:32:52, 00:35:16; no hit motion
        // requests in it) = the suspected crouch. Kneel signature undone like in the HP-0 window (668D74 from the game dropped in NfAiOffDetour) + state dump.
        if (g_nf[s].win == 0 && broken) {
            const uint32_t k91bOff = TrIsDlc2() ? 0x92Bu : 0x91Bu;
            if (g_nf_kneelall) __try { uint8_t* k91b = (uint8_t*)(a + k91bOff); volatile uint32_t* r994 = (volatile uint32_t*)(ctrl + 0x994);
                if (*r994 == 0x27 || g_nf_kneelblk[s]) { int was91b = *k91b; uint32_t was994 = *r994; *k91b = 0; if (*r994 == 0x27) *r994 = 0; g_nf_kneelblk[s] = 0;
                    static int nk; if (++nk <= 30) NfLog("NOFIN boss %p Ki broken at HP %llu: native kneel undone (actor+91B %d, ctrl+994 0x%X, KiBreakKneelBlockAll)", (void*)a, hc, was91b, was994); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
            if (!g_nf[s].tDiag || now - g_nf[s].tDiag >= 1000) { g_nf[s].tDiag = now; static int nd; if (++nd <= 80) __try {
                NfLog("NOFIN break diag boss %p HP %llu: Ki %.1f 23=%d 35=%d 9=%d B0=%d 2C=%d 27=%d exh %d, ctrl+994 0x%X actor+91B %d AI %d, bits1060 %016llX 1068 %016llX, last motion 0x%X %lu ms ago", (void*)a, hc, kc, s23,
                      KbState(ai, 0x35), KbState(ai, 0x9), KbState(ai, 0xB0), KbState(ai, 0x2C), KbState(ai, 0x27), exh, *(uint32_t*)(ctrl + 0x994), *(uint8_t*)(a + k91bOff), BhAiOn(a),
                      *(uint64_t*)(ctrl + 0x1060), *(uint64_t*)(ctrl + 0x1068), g_mot_id[s], g_mot_t[s] ? now - g_mot_t[s] : 0); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
        } else if (g_nf[s].win == 0) g_nf[s].tDiag = 0;
        // #9579 bare Ki break (see g_nf_barefix): cancel it and prime the Ki so the next hit gives the real stagger
        if (g_nf_barefix && g_nf[s].win == 0 && s23 && hc > NF_FLOOR) {
            uint64_t w0 = 0, wA8 = 0; __try { w0 = *(volatile uint64_t*)(ctrl + 0x1060); wA8 = *(volatile uint64_t*)(ctrl + 0xA8); } __except (EXCEPTION_EXECUTE_HANDLER) { }
            const uint64_t stag = (1ull << 62) | (1ull << 45) | (1ull << 33);
            // user #23432: while the AUTO fallback stagger we forced is still playing (<= KiBreakAutoHoldMs after the swap) the cancel waits
            int fbHold = g_nf_fbId[s] && g_nf[s].tFixLast && now - g_nf[s].tFixLast < (DWORD)g_nf_autohold && ActIdOf(ctrl) == g_nf_fbId[s];
            if (!fbHold && (w0 & (1ull << 0x3A)) && !(w0 & stag)) {
                if (!g_nf[s].tBare) g_nf[s].tBare = now ? now : 1;
                else if (now - g_nf[s].tBare >= (DWORD)g_nf_bare_ms) {
                    float k0 = kc; __try {
                        ((void (*)(uint64_t, uint64_t, uint8_t))GrFn(0xFC1A20))(ctrl + 0x1060, 0x3A, 0);
                        InterlockedAnd64((volatile LONG64*)(ctrl + 0xA8), ~(LONG64)(1ull << 41));
                        *(volatile float*)(ctrl + 0x1014) = 0.0f;
                        if (*(float*)(st + 0xAC) < 0.5f) *(volatile float*)(st + 0xAC) = 0.5f;
                    } __except (EXCEPTION_EXECUTE_HANDLER) { }
                    g_nf[s].nBare++; g_nf[s].tBare = 0;
                    int s23b = KbState(ai, 0x23);
                    static int nb; if (++nb <= 40) NfLog("NOFIN boss %p HP %llu: BARE Ki break (bits1060 %016llX A8 %016llX, no stagger bits 62/45/33, action 0x%X, last motion 0x%X) for %d ms -> cancelled + Ki %.1f -> 0.5 (23 now %d, #%d, KiBreakBareFix)", (void*)a, hc, w0, wA8, ActIdOf(ctrl), g_mot_id[s], g_nf_bare_ms, k0, s23b, g_nf[s].nBare);
                }
            } else g_nf[s].tBare = 0;
        } else g_nf[s].tBare = 0;
        if (hc <= NF_FLOOR && g_nf[s].win == 0) {
            g_nf[s].win = 1; g_nf[s].tWin = g_nf[s].tLast = now; g_nf[s].hits0 = g_nf_hits[s]; g_nf[s].nHits = 0; g_nf[s].nRebreak = 0;
            NfLog("NOFIN HP-0 window start boss %p (HP %llu/%llu): Ki broken + gold bar draining %d ms; dies if not hit", (void*)a, hc, hm, g_cfg_nofin_ms);
            if (!exh && g_nf_prime && !g_nf_off[s]) { NfBreakNow(st, "HP 0", a); g_nf[s].tRebreak = now; }
        }
        if (g_nf[s].win == 1 && g_nf_hp0aihold) {  // #9542 boss AI held for the HP-0 window (no Ki-broken moves / dashes; hit reactions stay native)
            if (!g_nf[s].aiHeld) { g_nf[s].aiHeld = 1; g_nf[s].tAi = now; int was = BhAiOn(a); ((void (*)(uint64_t))GrFn(0x668D74))(a);
                NfLog("NOFIN boss %p HP-0 window: boss AI held off (was %d, now %d, KiBreakHp0AiHold)", (void*)a, was, BhAiOn(a)); }
            else if (now - g_nf[s].tAi >= 100) { g_nf[s].tAi = now; if (BhAiOn(a) == 1) { ((void (*)(uint64_t))GrFn(0x668D74))(a); if (++g_nf[s].nAiRe <= 10) NfLog("NOFIN boss %p HP-0 window: AI switched back on by the game, off again (#%d)", (void*)a, g_nf[s].nAiRe); } }
        }
        if (g_nf[s].win == 1) {
            const uint32_t k91bOff = TrIsDlc2() ? 0x92Bu : 0x91Bu, ea0Off = TrIsDlc2() ? 0xEA4u : 0xEA0u;
            // live 03:49 (nofinsnap/nofindiff, lethal vs normal hit): the lethal hit leaves ctrl+0xEA0 = 1 = death-blow pending (786C84's own cond 0x27
            // revive at 787004); while it is set every normal hit whiffs (03:40: 0 hits landed in the window, only the grapple/death blow could). Clear it.
            __try { if (*(volatile uint32_t*)(ctrl + ea0Off)) { *(volatile uint32_t*)(ctrl + ea0Off) = 0; static int nc; if (++nc <= 20) NfLog("NOFIN boss %p: death-blow pending flag ctrl+EA0 cleared (normal hits land again)", (void*)a); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
            // user #8827 'grapple buggy' (play 16:09, and 15:41): at HP 1 the finisher still played (KIFINISHER 35=1 'HP floor (death blow)' 1921 ms, KIBREAK end #2
            // 'grapple yes' = that finisher state seen in the break) although the grapple target hook blocked 746 frames. Both plays had runtime bit 101
            // (ctrl+0x1068 bit 37, 'bits1068 0000002000000000') set from the HP-0 window on; no dev run (boss AI off, no finisher) ever had it -> it is the
            // death-blow-available state the AI/script sets at the HP floor. Clear it every pump frame of the window ([Summon] KiBreakHp0ClearDeathBlow, default 1).
            if (g_nf_nonlethal) __try { uint8_t* k91b = (uint8_t*)(a + k91bOff); volatile uint32_t* r994 = (volatile uint32_t*)(ctrl + 0x994);
                if (*k91b || *r994 == 0x27 || g_nf_kneelblk[s]) { int was91b = *k91b; uint32_t was994 = *r994; *k91b = 0; if (*r994 == 0x27) *r994 = 0; g_nf_kneelblk[s] = 0;
                    static int nk; if (++nk <= 20) NfLog("NOFIN boss %p: HP-floor kneel undone (actor+91B %d, ctrl+994 0x%X)", (void*)a, was91b, was994); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
            if (g_nf_clear101) __try { volatile uint64_t* rb = (volatile uint64_t*)(ctrl + 0x1068); if (*rb & (1ull << 37)) { *rb &= ~(1ull << 37); g_nf_n101++; if (g_nf_n101 <= 10 || g_nf_n101 % 100 == 0) NfLog("NOFIN boss %p: death-blow runtime bit 101 (ctrl+1068 bit 37) cleared (#%ld)", (void*)a, g_nf_n101); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
            // live 03:52: at HP 1 the hits' Ki damage takes the Ki below 0 but the native break never starts (lethal hits skip it), so the HP-0 window sets the
            // break itself: A4F098(ctrl) = the native break-window start (runtime bit 0x3A = state 0x23 + per-character timer ctrl+0x1014), plus, once per window,
            // the native kneel-down action (script Character::ForceKneelDown 238E1BC: ctrl+0x994 = 0x27, 668D74(actor), actor+0x91B = 1) = the stagger.
            if (!g_nf_nonlethal && !s23 && now - g_nf[s].tSet >= 250) {  // #9319: not with KiBreakHp0NonLethal (the bare bit 0x3A = 'broken' without the stagger)
                 g_nf[s].tSet = now; __try { ((void (*)(uint64_t))GrFn(0xA4F098))(ctrl);
                    if (g_nf_kneel && !g_nf[s].kneeled) { g_nf[s].kneeled = 1; *(volatile uint32_t*)(ctrl + 0x994) = 0x27; ((void (*)(uint64_t))GrFn(0x668D74))(a); *(volatile uint8_t*)(a + k91bOff) = 1; }
                } __except (EXCEPTION_EXECUTE_HANDLER) { }
                g_nf[s].nSet++; if (g_nf[s].nSet <= 10) NfLog("NOFIN boss %p at HP 0: Ki break set (A4F098%s), break #%d", (void*)a, g_nf_kneel && g_nf[s].kneeled == 1 ? " + kneel-down" : "", g_nf[s].nSet); if (g_nf[s].kneeled == 1) g_nf[s].kneeled = 2; }
            LONG h = g_nf_hits[s]; if (h != g_nf[s].hits0) { g_nf[s].nHits += (int)(h - g_nf[s].hits0); g_nf[s].hits0 = h; g_nf[s].tLast = now;
                if (g_nf[s].nHits <= 30) NfLog("NOFIN hit at HP 0 boss %p: window restarted (+%lu ms since start, hit %d)", (void*)a, now - g_nf[s].tWin, g_nf[s].nHits); }
            { static DWORD tk; if (now - tk >= 250) { tk = now; NfLog("NOFIN window boss %p: +%lu ms, Ki %.1f, 23=%d exh %d, hits %d, since last hit %lu ms", (void*)a, now - g_nf[s].tWin, kc, s23, exh, g_nf[s].nHits, now - g_nf[s].tLast); } }
            if (hc > NF_FLOOR) { g_nf[s].win = 0; if (g_nf[s].aiHeld) { g_nf[s].aiHeld = 0; ((void (*)(uint64_t))GrFn(0x66982C))(a); } NfLog("NOFIN boss %p HP back to %llu: window off (AI back on)", (void*)a, hc); }
            else if (now - g_nf[s].tLast >= (DWORD)g_cfg_nofin_ms) {
                g_nf[s].win = 2; g_nf[s].tKill = now; g_nf[s].tries = 0;
                NfLog("NOFIN boss %p: no hit for %d ms at HP 0 (window %lu ms, %d hits, break ends %d) -> native kill (BossLoot %d)", (void*)a, g_cfg_nofin_ms, now - g_nf[s].tWin, g_nf[s].nHits, g_nf[s].nRebreak, g_cfg_loot);
                g_nf_drain[s].on = 0; g_nf_act[s] = 0; g_nf_ai[s] = 0; g_nf_ctrl[s] = 0;  // the kill hit must not be revived / filtered
                if (a == g_db_act) g_db_done = 1;
                g_nf_killt = now; g_nf_killact = a;  // #9543: KillFadeNow uses KiBreakHp0FadeDelayMs for this body
                ForceKillActorEx(a, g_cfg_loot, "KiBreakNoFinisher HP-0 window", 1);
                continue;
            }
        }
        if (g_nf[s].win == 2) {  // kill issued, boss still alive: retry (the death-blow gates are cleared from the 1st retry)
            g_nf_goldact[s] = a; g_nf_goldctrl[s] = ctrl; g_nf_act[s] = 0; g_nf_ai[s] = 0; g_nf_ctrl[s] = 0;  // #9133: down-target slot stays blocked until it is dead
            if (hc <= NF_FLOOR && g_nf[s].tries < 6 && now - g_nf[s].tKill >= 500u * (DWORD)(g_nf[s].tries + 1)) { g_nf[s].tries++; NfLog("NOFIN kill retry %d boss %p HP %llu", g_nf[s].tries, (void*)a, hc); g_nf_killt = now; g_nf_killact = a; ForceKillActorEx(a, g_cfg_loot, "KiBreakNoFinisher retry", 1); }
            continue;
        }
        int isGold = broken || g_nf[s].win == 1;
        float want = g_nf[s].win == 1 ? 1.0f - (float)(now - g_nf[s].tLast) / (float)g_cfg_nofin_ms : 1.0f;
        g_nf_drain[s].id = g_nf[s].id;
        if (isGold) { g_nf_drain[s].ratio = want; g_nf_drain[s].w = 1.0f; g_nf_drain[s].on = 1; g_nf[s].tFade = 0; g_nf[s].goldWas = 1; gold = 1; }  // broken: full gold bar (display only)
        else {  // #9133: gold over -> blend back to the native bar over KiBreakGoldFadeMs (tint gold -> native, fill last gold value -> real Ki)
            if (g_nf[s].goldWas) { g_nf[s].goldWas = 0; g_nf[s].tGoldEnd = now ? now : 1; g_nf[s].tFade = g_cfg_nf_fade > 0 ? (now ? now : 1) : 0; g_nf[s].fadeFrom = g_nf_drain[s].ratio; NfLog("NOFIN boss %p gold over (Ki %.1f): blending back to the native bar over %d ms", (void*)a, kc, g_cfg_nf_fade); }
            float w = 0.0f; if (g_nf[s].tFade && now - g_nf[s].tFade < (DWORD)g_cfg_nf_fade) w = 1.0f - (float)(now - g_nf[s].tFade) / (float)g_cfg_nf_fade; else g_nf[s].tFade = 0;
            g_nf_drain[s].ratio = g_nf[s].fadeFrom; g_nf_drain[s].w = w; g_nf_drain[s].on = w > 0.0f;
            if (w > fadeW) fadeW = w;
        }
        // #9133 (4th bug): the finisher slipped through after the 3.9 s break window ended. The downed/HP-floor target slot (2F7015) stays blocked for the
        // whole break, the HP-0 window, any time the boss sits at the HP floor (HP <= 1) until it dies, and 1.5 s after the gold ends.
        g_nf_goldact[s] = (isGold || hc <= NF_FLOOR || (g_nf[s].tGoldEnd && now - g_nf[s].tGoldEnd < 1500)) ? a : 0; g_nf_goldctrl[s] = g_nf_goldact[s] ? ctrl : 0;
    }
    g_nf_goldw = gold ? 1.0f : fadeW;
    NfTickGoldSet(gold);  // auto-dump the wide quads of the first frames (evidence if the strips do not match)
}

// ---- user #9595/#9596/#9658 in-mod debug hotkeys ([Debug] Hotkeys 1 = on; FreezeKey default 0x78 = F9, BugKey default 0x77 = F8; only while the
// game window is in front). F9 toggles a freeze of the whole fight + player: engine stop request #3 (counter G+0x59C, G = [base+4759910]; the latch
// 89B6EC sets stop flag G+0x58B and FrameDtSetup 5AD6C5 then zeroes the game time scale G+0x624 = what the game's own pause uses; the logic and
// render keep running, time does not advance). F9 again releases our request. F8 = 'BUG HERE' marker. Both log the boss state (action id, last
// motion, Ki, HP, state 0x23, break bits, AI) and save a screenshot jpg (GDI+; bmp if GDI+ fails) to [Debug] ShotDir (default [Record] OutRoot\marks).
// Runs on its own thread (the game-thread pump may not tick while time is stopped). Our real-time timers (HP-0 window, bare-break cancel) keep running.
static int g_dbg_on = 1, g_dbg_freeze_vk = 0x78, g_dbg_bug_vk = 0x77; static char g_dbg_dir[MAX_PATH]; static volatile LONG g_dbg_frozen, g_dbg_n;
