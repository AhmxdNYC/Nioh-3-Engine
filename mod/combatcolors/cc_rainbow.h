// cc_rainbow.h - [StyleGlow] Rainbow: while the style rank is S or higher, all this mod can colour has the colour Style Meter shows that rank in (its own table, asked each frame), over the
// player's rows and also where a row is off, and the glow of Arts Proficiency is on the weapon. Below S each row is again what the player picked.
// The colour goes through CcNow (ap_fx_game.h), which every painter, the HUD, the shine and the after image ask at each particle, quad or copy, so what
// is on the screen turns with it. Only the parts of an effect that the graphics card moves and the lights are coloured once, as they start:
// they keep the hue of that moment (sparks, flash and light of the pulses, the sign before a pulse, some parts as AP starts and in slashes).
// Looks only: no status (36D8, 3F78, 480D), no gauge, no damage. We start effects, write the glow id of the weapon, and nothing else.
// The look of AP, from the effect log and the motion files: nothing of it runs all the time but the glow. The rest comes with moves:
//   11800, 11802, 11804 on both forearms, elbows and hands (joints 15 .. 20) as the attack that starts AP begins: ours once, when S is reached.
//   11801, 11803, 11805 there again (11805 brings 11815), 11810 (joint 1) and 11890 (joint 100) on the weapon, with each swing during AP: ours
//     with each slash of the player's (ApFxSlash). Joints, places and sizes are those of the motion files. While the real AP runs the game
//     plays them itself and we do not, so nothing is there twice.
//   Not ours: 11850 (its place is another one in each of 59 moves), it turns when the game plays it. 10570, 10061, 100364, 407052 are parts of
//     attacks or the enemy's.
//   All of them through the game's own "start an effect" (660E00: manager, handle out, id, matrix, joint record, owner), as its code does it.
//   They have no end of their own: the game ends them with the move that started them (310C94 calls 57E9F4 with the handle). So we keep the handles
//   and make the same call: when the next flash comes, after RB_FLASH_MS, and at once when the rainbow ends in any way (rank, no fight, row off, mod off,
//   another character). A handle is a number that counts up, one that has ended is not found and nothing happens. No end function = no flashes.
// The glow has two parts, and neither needs AP (read in the game's code, 3.00.01 / 3.00.02; 2.02 does the same, see RbRead):
//   the shine on the blade: 7C3A20(character, on) stores glow id ED39 at +358 of the objects of the weapon in hand; each frame 6E66E8 compares
//     that id with the running glow and starts or ends it, whatever set it. We make that call every frame, so a change of weapon and the end of
//     AP (the game turns it off then) do not matter. With "on" it first asks 7C3AF0, which starts AP when the byte +56 of the gauge is set
//     (AP was asked for): in such a frame we do not call. Off is ours for every weapon in the two tables, not only the one in hand.
//     The game never turns the shine off "because AP ended". Its moves do: motion event 14A calls 7C3A20 with "on" as it starts (3EBF42) and with "off"
//     as it ends (819226), each time for the weapon in hand; the gauge running empty (6FA628) ends only the aura. So what we lit after that
//     "off" stays for good. When S is over while the real AP runs, the shine may be the game's own: we leave it, and keep watching until AP
//     is over or another weapon is in hand (RbEnd). Then all of it goes, whichever came first.
//   the light around it: effect set 184E7 (effect 11820, three parts, all moved by the CPU, so its colour can change while it runs). ADF44C starts it
//     with 31154C(effects, set, 11) and notes that at +44 of the gauge, 6FBAB4 ends it only when that note is set. We start and end the set
//     itself and never write the note. When the game starts its own next to ours, both end and one starts again, which is the game's from then on.
// Both take their colour like for Arts (ap_glow_game.h, ApFxPaint). All places by pattern; not found = no forced glow, the colours still turn. Needs Log, B, Grva, ColorTurn, ApGlowFind, CcMode, g_fx_ap. Included by ap_fx_game.h.
#ifndef N3_CC_RAINBOW_H
#define N3_CC_RAINBOW_H
enum { RB_RANK_S = 4, RB_NONE = 0, RB_OURS = 1, RB_GAMES = 2 };  // rank 0 = D .. 6 = SSS; whose aura runs
static int (*g_rb_rank)(void);          // the style rank now, -1 = no Style Meter or no rank. 0 = nobody asks for it: no rainbow
static uint32_t (*g_rb_rgb)(int rank);   // the colour of a rank, a colour word; 0 = Style Meter cannot say it (an old one): as without it
static int g_rb_bound;                  // 0 not tried, 1 found, 2 not on this game version
static int g_rb_lit, g_rb_aura; static uint64_t g_rb_me; static uint32_t g_rb_key;  // the shine was set by us and may still be on; the aura; for whom; for which weapon
static int g_rb_away;                   // there was no character for a while (loading, a scene)
static struct { uint32_t st, gauge, asked, note, fx, fxStop, index, stride, hand, now, was, set, setArg; } g_rb;  // offsets and numbers from the game's code
static void (*g_rb_shine)(uint64_t chr, int on);                                    // 7C3A20
static void (*g_rb_start)(uint64_t fx, uint32_t set, uint32_t arg);                 // 31154C
static void (*g_rb_stop)(uint64_t fx, uint32_t set, uint32_t all, uint32_t zero);   // 3121EC

static void (*g_rb_spawn)(uint64_t mgr, uint32_t* handle, uint32_t id, const float* matrix, void* joint, uint64_t owner, uint64_t zero);  // 660E00
static void (*g_rb_joint)(void* joint);                                             // 30E464: fills the record with "at the joint, as it is"
static uintptr_t g_rb_mgr;                                                          // 48EC648
static volatile LONG g_rb_swing; static int g_rb_burst; static DWORD g_rb_swingAt;  // a slash of the player's started; the burst was shown for this S
enum { RB_SWING_MS = 200, RB_FLASH_MS = 1000, RB_FLASH_MAX = 96 };  // a move with several slashes at once gets one flash; a move of the game takes 0.4 .. 1.1 s
// g_rb_endFx (cc_outline.h) = 57E9F4: no new particles, those in the air run out
static uint32_t g_rb_flash[RB_FLASH_MAX]; static int g_rb_flashes; static DWORD g_rb_flashAt;  // the effects of ours that run, and since when

static uint32_t Rb32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uintptr_t RbCall(const uint8_t* e8) { int32_t d; memcpy(&d, e8 + 1, 4); return *e8 == 0xE8 ? (uintptr_t)(e8 + 5) + (intptr_t)d : 0; }
// The offsets and numbers out of the game's own instructions; 1 = all there and they agree. Game 2.02 has two of the places in another form:
//   as  "is AP asked for": cmp [rbx+56],bpl = 40 38 6B 56, on 2.02 cmp byte [rbx+56],0 = 80 7B 56 00
//   z   the end of the aura: the je after the test is short (74), on 2.02 long (0F 84), so all behind it is 4 bytes later
static int RbRead(const uint8_t* sh, const uint8_t* se, const uint8_t* as, const uint8_t* a, const uint8_t* z) {
    const int r = as[0] == 0x40 && as[1] == 0x38 ? 3 : as[0] == 0x80 && as[1] == 0x7B ? 2 : 0, w = z[7] == 0x74 ? 0 : z[7] == 0x0F && z[8] == 0x84 ? 4 : -1;
    if (!r || w < 0) return 0;
    g_rb.st = Rb32(sh + 22); g_rb.gauge = Rb32(sh + 34); g_rb.now = Rb32(se + 2); g_rb.was = Rb32(se + 12); g_rb.asked = as[r];
    g_rb.fx = a[3]; g_rb.set = Rb32(a + 10); g_rb.setArg = Rb32(a + 16); g_rb.note = a[31];
    g_rb.index = Rb32(a + 53); g_rb.stride = Rb32(a + 60); g_rb.hand = Rb32(a + 67); g_rb.fxStop = Rb32(z + w + 12);
    const uintptr_t start = RbCall(a + 20), stop = RbCall(z + w + 28);
    g_rb_shine = (void (*)(uint64_t, int))(uintptr_t)sh; g_rb_start = (void (*)(uint64_t, uint32_t, uint32_t))start; g_rb_stop = (void (*)(uint64_t, uint32_t, uint32_t, uint32_t))stop;
    return start && stop && g_rb.st == Rb32(a + 41) && g_rb.fx == z[3] && g_rb.set == Rb32(z + w + 24) && g_rb.st < 0x10000 && g_rb.gauge < 0x10000 && g_rb.now < 0x1000 && g_rb.was < 0x1000
        && g_rb.fxStop < 0x1000 && g_rb.index < 0x10000 && g_rb.stride < 0x10000 && g_rb.hand < 0x10000;
}
static void RbSpawnFind(void) {  // the start and the end of an effect; the outlines (cc_outline.h) need the start too
    const uint32_t rJoint = Grva(0x30E464), rSpawn = Grva(0x24F7AC), rEnd = Grva(0x310E8C);
    if (rJoint && rSpawn && rEnd) {
        const uint8_t *c = (const uint8_t*)(B + rSpawn), *e = (const uint8_t*)(B + rEnd); int32_t d, de; memcpy(&d, c + 3, 4); memcpy(&de, e + 10, 4); const uintptr_t f = RbCall(c + 24), end = RbCall(e + 22);
        if (f && end && (uintptr_t)(c + 7) + (intptr_t)d == (uintptr_t)(e + 14) + (intptr_t)de) {  // both with the same manager
            g_rb_endFx = (void (*)(uint64_t, uint32_t))end; g_rb_mgr = (uintptr_t)(c + 7) + (intptr_t)d; g_rb_joint = (void (*)(void*))(B + rJoint); g_rb_spawn = (void (*)(uint64_t, uint32_t*, uint32_t, const float*, void*, uint64_t, uint64_t))f; }
    }
    Log("RAINBOW: the flashes of Arts Proficiency are %s (%X %X %X)", g_rb_spawn ? "ready" : "not found on this game version", rJoint, rSpawn, rEnd);
}
static void RbFind(void) {  // game thread, once
    const uint32_t rShine = Grva(0x7C3A20), rSet = Grva(0x7C3AD8), rAsked = Grva(0x7C3B36), rStart = Grva(0xADF476), rStop = Grva(0x6FBAD2);
    g_rb_bound = 2;
    if (!g_gl_bound) ApGlowFind();
    CcModeFind();
    if (rShine && rSet && rAsked && rStart && rStop && g_gl_bound == 1
        && RbRead((const uint8_t*)(B + rShine), (const uint8_t*)(B + rSet), (const uint8_t*)(B + rAsked), (const uint8_t*)(B + rStart), (const uint8_t*)(B + rStop))) g_rb_bound = 1;
    if (!g_rb_spawn) RbSpawnFind();
    Log("RAINBOW: the weapon glow is %s (%X %X %X %X %X)", g_rb_bound == 1 ? "ready" : "not found on this game version, it comes only with Arts Proficiency", rShine, rSet, rAsked, rStart, rStop);
}
static void RbStart(uint64_t me) { const uint64_t fx = *(const uint64_t*)(uintptr_t)(me + g_rb.fx); if (fx) g_rb_start(fx, g_rb.set, g_rb.setArg); }
static void RbStop(uint64_t me) {
    const uint64_t fx = *(const uint64_t*)(uintptr_t)(me + g_rb.fx), l = fx ? *(const uint64_t*)(uintptr_t)(fx + g_rb.fxStop) : 0;
    if (l) g_rb_stop(l, g_rb.set, 0xFFFFFFFFu, 0);
}
static void RbDark(const uint8_t* slots) {  // the shine off, as 7C3AD8 does it
    for (int s = 0; s < APGL_SLOTS; ++s) {
        uint8_t* o = *(uint8_t* const*)(slots + 0x340u * (uint32_t)s + 0x10);
        if (o && *(uint32_t*)(o + g_rb.now) == g_gl_id) { *(uint32_t*)(o + g_rb.was) = g_gl_id; *(uint32_t*)(o + g_rb.now) = 0; }
    }
}
static void RbDarkAll(uint64_t me) {
    const uint8_t* t = (const uint8_t*)(uintptr_t)(me + g_gl_table); const uint8_t* other = *(const uint8_t* const*)(t + 0x9F60);
    RbDark(t + 0x20); if (other) RbDark(other);
}
static int RbKey(uint64_t me, uint32_t* key) {  // which weapon is in hand, and samurai or ninja; 0 = cannot tell now
    const uint64_t st = *(const uint64_t*)(uintptr_t)(me + g_rb.st); if (!st) return 0;
    const int32_t i = *(const int32_t*)(uintptr_t)(st + g_rb.index); if (i < 0 || i > 1) return 0;
    *key = (uint32_t)(CcMode(me) + 1) << 8 | *(const uint8_t*)(uintptr_t)(st + (uint32_t)i * g_rb.stride + g_rb.hand) | (uint32_t)i << 16;
    return 1;
}
static void RbAuraEnd(uint64_t me) {  // ours goes. The stop ends the game's as well: when its note says that one runs, it starts again
    const int aura = g_rb_aura; g_rb_aura = RB_NONE;
    if (aura != RB_OURS) return;
    const uint64_t st = *(const uint64_t*)(uintptr_t)(me + g_rb.st);
    RbStop(me); if (st && *(const uint8_t*)(uintptr_t)(st + g_rb.gauge + g_rb.note)) RbStart(me);
}
static void RbEnd(uint64_t me) {  // every frame without the rainbow until nothing of ours is left: back to what the game wants
    uint32_t key;
    RbAuraEnd(me);
    if (!g_rb_lit || ((uint64_t)g_fx_ap == me && RbKey(me, &key) && key == g_rb_key)) return;  // the real AP is on: look again in the next frame
    g_rb_lit = 0; RbDarkAll(me);
}
static uint32_t RbSpawnOne(uint64_t owner, uint32_t id, int joint) {  // starts an effect at a joint, 0 = it did not start
    static const float same[16] __attribute__((aligned(16))) = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    uint8_t j[0x60] __attribute__((aligned(16))) = {0}; uint32_t handle[4] = {0}; const uint64_t mgr = *(const uint64_t*)g_rb_mgr;
    if (!mgr) return 0;
    g_rb_joint(j); memcpy(j, &joint, 4); g_rb_spawn(mgr, handle, id, same, j, owner, 0);
    return handle[0];
}
static void RbSpawn(uint64_t owner, uint32_t id, int joint) {  // a flash
    const uint32_t first = g_rb_flashes < RB_FLASH_MAX ? RbSpawnOne(owner, id, joint) : 0; const uint64_t mgr = *(const uint64_t*)g_rb_mgr; if (!first) return;
    g_rb_flash[g_rb_flashes++] = first;
    // What it brought along (11805 -> 11815, an outline) by its own handle too: when the game takes the first one out by itself, nothing leads to the others.
    if (!g_fxr.find || !g_ol_child) return;
    CcFxLock(mgr, 1);
    __try { const uint8_t* r = CcFxRec(mgr, first); for (int i = 0; i < 4 && r && g_rb_flashes < RB_FLASH_MAX; ++i) { const uint32_t n = *(const uint32_t*)(r + g_ol_child); if (!n) break; g_rb_flash[g_rb_flashes++] = n; r = CcFxRec(mgr, n); } }
    __finally { CcFxLock(mgr, 0); }
}
static void RbFlashEnd(void) {  // all of ours that run
    const int n = g_rb_flashes; const uint64_t mgr = n ? *(const uint64_t*)g_rb_mgr : 0; g_rb_flashes = 0;
    for (int i = 0; mgr && i < n; ++i) g_rb_endFx(mgr, g_rb_flash[i]);
}
static void RbFlash(uint64_t me, int first, DWORD now) {  // first: the burst, else what comes with a swing
    RbFlashEnd(); g_rb_flashAt = now;
    for (int k = 0; k < 6; ++k) RbSpawn(me, 11801u - (first ? 1u : 0u) + (uint32_t)(k & ~1), 15 + k);  // 11800 / 11801 at 15 and 16, + 2 at 17 and 18, + 4 at 19 and 20
    if (first) return;
    const uint8_t* t = (const uint8_t*)(uintptr_t)(me + g_gl_table); const uint8_t* a = *(const uint8_t* const*)(t + 0x9F60);
    if (!a || !*(const uint32_t*)(t + 0x9F6C)) a = t + 0x20;
    for (int s = 0; s < APGL_SLOTS; ++s) {  // the weapon in hand: the ones we lit
        const uint64_t o = *(const uint64_t*)(a + 0x340u * (uint32_t)s + 0x10);
        if (o && *(const uint32_t*)(uintptr_t)(o + g_rb.now) == g_gl_id) { RbSpawn(o, 11810, 1); RbSpawn(o, 11890, 100); }
    }
}
static void RbFlashes(uint64_t me, DWORD now) {
    const LONG swing = InterlockedExchange(&g_rb_swing, 0); const int ap = (uint64_t)g_fx_ap == me;
    if (!g_rb_spawn || !g_rb_endFx) return;
    if (g_rb_flashes && now - g_rb_flashAt >= RB_FLASH_MS) RbFlashEnd();
    if (!g_rb_burst) { g_rb_burst = 1; g_rb_swingAt = now; if (!ap) RbFlash(me, 1, now); }
    else if (swing && !ap && now - g_rb_swingAt >= RB_SWING_MS) { g_rb_swingAt = now; RbFlash(me, 0, now); }
}
static void RbKeep(uint64_t me) {
    const uint64_t st = *(const uint64_t*)(uintptr_t)(me + g_rb.st); if (!st) return;
    const uint8_t* ap = (const uint8_t*)(uintptr_t)(st + g_rb.gauge); uint32_t key;
    if (!RbKey(me, &key)) return;
    if (g_rb_lit && key != g_rb_key) RbDarkAll(me);  // only the weapon in hand glows
    if (!ap[g_rb.asked]) { g_rb_shine(me, 1); g_rb_lit = 1; }
    if (ap[g_rb.note]) {
        if (g_rb_aura == RB_OURS) { RbStop(me); RbStart(me); }
        g_rb_aura = RB_GAMES;
    } else if (g_rb_aura != RB_OURS || key != g_rb_key) {  // the effect sits on the weapon it was started with
        if (g_rb_aura == RB_OURS) RbStop(me);
        RbStart(me); g_rb_aura = RB_OURS;
    }
    g_rb_key = key;
}
// Every frame on the game thread. Returns the colour of the glow now, 0 = no rainbow, and has it in g_rb_color before it starts an effect: that asks for it.
static uint32_t RbTick(uint64_t me, int on, DWORD now) {
    static int said; int gone = 0;
    if (!me) { g_rb_away = 1; g_rb_burst = 0; gone = 1; }  // the same one can come back, with the shine still on: nothing is forgotten
    else if (me != g_rb_me) { g_rb_me = me; g_rb_lit = 0; g_rb_aura = RB_NONE; g_rb_burst = 0; g_rb_away = 0; gone = 1; }  // another character object: the old one took its aura and shine along
    const int rank = on && me && g_rb_rank ? g_rb_rank() : -1; const uint32_t hue = rank >= RB_RANK_S && g_rb_rgb ? g_rb_rgb(rank) : 0; const int want = hue != 0;
    InterlockedExchange(&g_rb_color, (LONG)hue);
    if (!want) g_rb_burst = 0;
    if (g_rb_flashes && (!want || gone)) __try { RbFlashEnd(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rb_spawn = 0; Log("RAINBOW: a flash could not be ended (%08lX), no more of them until the game starts again", GetExceptionCode()); }
    if (want && !g_rb_bound) RbFind();
    if (g_rb_bound == 1) __try {
        if (me && g_rb_away) { g_rb_away = 0; RbAuraEnd(me); }  // whether ours still runs is not known: anew
        if (want) { RbKeep(me); RbFlashes(me, now); } else if (me && (g_rb_lit || g_rb_aura)) RbEnd(me);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_rb_bound = 2; g_rb_lit = 0; g_rb_aura = RB_NONE; Log("RAINBOW: the weapon glow failed (%08lX), it is not forced again until the game starts again", GetExceptionCode());
    }
    if (want && !said) { said = 1; Log("RAINBOW: first time on (style rank S or more)"); }
    return hue;
}
#endif
