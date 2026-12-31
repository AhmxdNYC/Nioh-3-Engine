// ap_hud_game.h - the ki colour on the parts of the stance display (bottom right) that light up for Arts Proficiency: stance icons and core.
// Proven in the dumps (3.00.01 / 3.00.02; 2.02 has the same widget, group, animations and layouts, 1D1290C is its 7C3E60):
//  - UI manager [45C84A8] holds the widgets by id, 8 bytes each: +50 = id 10, the stance widget; widget + 140 (read from 72A29F) = its layout;
//    layout+1C8 = the list of its groups {map +8, map size +10, first +18, count +20}; group +138 = id, +80 / +88 = its animations by number.
//  - the game itself starts these animations of group 8: 15 17 18 1F 21 when the gauge is full (gauge update 34B094), 19 20 when AP begins
//    (7C3E80, only from the start of the AP status). They are what makes the display glow.
//  - and while the gauge fills (34B094, each frame): 10 is set to gauge / maximum (the fill; during AP the time left), 11 repeats while it is
//    neither empty nor full, 13 / 14 play at each large / small gain, 16 when it is no longer full (also as AP ends).
//  - an animation (update 2A6420) has a time range +3C .. +40 and a list of parts +50 (array +80); a part has a list of UI nodes +48 (array +78);
//    a UI node has its channels +50 (array +80, 10 bytes each: curve, index, +C = what it changes: 2A6EE4). Curve: keys +10 (array +40, 24 bytes:
//    time, +14 the value that starts there, +18 the value that arrives there, +1C = 1 hold until the next key, 2 straight, 3 curved: 2A68C4). So the lit parts are the nodes whose colour, alpha or visibility changes in such a range.
//  - each quad has a writer in its draw list entry (+18). FOUR kinds of writer know their node (see ApHudKind); node +D0 = its parent.
// The first version knew two of the four kinds and took the group's named elements (+B0) for its roots: it matched nothing in the game.
// A quad is ours when its node or a parent is a lit part. In 10 a part may also grow or move with the gauge, in all of them its picture may run:
// those are ours too, but only the part itself, not what lies below it. What only moves in the other animations (the frame's bounce) is not.
// Tinted from the first gain until a moment after the gauge is empty (AP fades out then); the game rebuilds its quads for each frame, so its
// own look is back in the next one. The rainbow of the style rank (cc_rainbow.h) has nothing to do with the gauge: while it runs the parts are tinted
// with an empty gauge too, or the stance icon alone goes back to white in the middle of rank S. The WHITE icon of the stance in use is none of those
// parts: they lie over it and are not drawn while the gauge is empty (run144: of the lit parts only the gauge's own picture was left). The game picks it in
// 34B70C, each frame: stance = character +85C, kept at widget +3C0 (read from 72A87F); when it changes it starts animation
// 1 / 3 / 5 of group 8 for stance 0 / 1 / 2; when only the character's byte +870 changes, the same (byte set) or 2 / 4 / 6 (byte clear). Each icon is
// two parts with pictures of their own, a bright and a dimmed one, and each animation shows one of the two (run148: 3 bright, 3 dimmed). Their colours are
// the same white, so what tells them apart is WHEN they are to be seen: a dimmed one in both other stances, the bright one in its own stance only. How much a part
// is to be seen = shown (channel 36, node +104 bit 40: 359094) x its alpha (A, its colour's byte 6, times the parent's: 14874C) x its light colour's alpha (13).
// It is tinted only while the rainbow runs. NOT known: how far the glow's colour is baked into its texture or material; the log tells it.
// Needs Log, B, Grva, MtSvc / g_mt_core / MtModOn (mod_tick.h), combat_abi.h, FxC / g_fx_log / g_fx_ap (ap_fx_game.h).
#ifndef N3_AP_HUD_GAME_H
#define N3_AP_HUD_GAME_H
enum { APHUD_WIDGET = 10, APHUD_GROUP = 8, APHUD_SLOTS = 1024, APHUD_NODES = 512, APHUD_UP = 24, APHUD_SEEN = 200, APHUD_VT = 32, APHUD_FAULTS = 200 };
enum { APHUD_FILL = 0x10, APHUD_FULL_N = 7, APHUD_AFTER = 1500 };  // the first 7 = full and AP; ms the colour stays after the gauge is empty
static const uint8_t APHUD_ANIM[] = {0x15, 0x17, 0x18, 0x19, 0x1F, 0x20, 0x21, 0x10, 0x11, 0x13, 0x14, 0x16};
typedef struct { int n, all, anims; uint64_t sum, slot[APHUD_SLOTS]; } ApHudSet;  // sum: for the log only, two sets can share one; n lit nodes (a hash set) of all nodes of those animations; bit 0 of a slot = without its children
static ApHudSet g_hud_set[2]; static volatile LONG g_hud_cur;   // written by the game thread, read by the UI thread: only compared
static volatile LONG g_hud_gate, g_hud_state, g_hud_painted, g_hud_faults, g_hud_quads, g_hud_known, g_hud_hits;  // state: 0 empty, 1 full, 2 AP, 3 filling, 4 just emptied, 5 empty during the rainbow
static const N3CombatApi* g_hud_cb; static int g_hud_bound;     // 0 not tried, 1 painter added, 2 not possible
static int32_t g_hud_layout, g_hud_stanceAt;                    // g_hud_stanceAt: where the widget keeps the stance, 0 = not found: no icon
static volatile LONG g_hud_stance = -1, g_hud_stanceMs;         // log: the stance of the display and since when
static volatile uint64_t g_hud_top;                             // log: the node above all of the stance display
#define APHUD_Q(a) (*(const uint64_t*)(uintptr_t)(a))
#define APHUD_F(a) (*(const float*)(uintptr_t)(a))
static uint32_t ApHudSlot(uint64_t p) { return (uint32_t)((p >> 4) * 2654435761u) >> 22; }
static int ApHudHas(const ApHudSet* s, uint64_t p) {
    for (uint32_t i = ApHudSlot(p), k = 0; k < APHUD_SLOTS && s->slot[i]; i = (i + 1) & (APHUD_SLOTS - 1), ++k) if ((s->slot[i] & ~1ull) == p) return s->slot[i] & 1 ? 2 : 1;
    return 0;  // 2 = the part, but nothing below it
}
static int ApHudPut(ApHudSet* s, uint64_t p, int alone) {  // 1 = new
    if (s->n >= APHUD_NODES || ApHudHas(s, p)) return 0;
    uint32_t i = ApHudSlot(p); while (s->slot[i]) i = (i + 1) & (APHUD_SLOTS - 1);
    p |= alone != 0; s->slot[i] = p; s->sum += p * p * 0x9E3779B97F4A7C15ull; ++s->n; return 1;
}

static void ApHudTint(uint32_t c, uint8_t* q) {  // four vertices of 2C bytes, RGBA at +24
    for (int v = 0; v < 4; ++v) {
        uint8_t* p = q + v * 0x2C + 0x24; uint8_t b[4] = {p[2], p[1], p[0], p[3]};
        ApFxBytes(c, b); p[0] = b[2]; p[1] = b[1]; p[2] = b[0];
    }
}
// Where a writer keeps its node, told by its own code (first function): it tests "values copied" at its data + 10.
// F6 46 38 01: node at +28 (one picture). F6 46 78 01: +68 (a picture cut in parts). With the clearing of 12 pairs (BF 0C 00 00 00) before it:
// F6 46 18 01: +8 = a picture object, its node at +78; 41 F6 45 18 01: +8 = the node itself. Without that clearing the last one is another
// writer that has no node. 0 = not one of ours.
enum { APHUD_AT28 = 1, APHUD_AT68, APHUD_PICTURE, APHUD_DIRECT };
static int ApHudKind(uint64_t vt) {
    static struct { uint64_t vt; int kind; } seen[APHUD_VT]; static int n;  // UI thread only
    for (int i = 0; i < n; ++i) if (seen[i].vt == vt) return seen[i].kind;
    const uint8_t* f = (const uint8_t*)(uintptr_t)APHUD_Q(vt); int kind = 0, clears = 0;
    for (int i = 0; i < 0x120 && !kind; ++i) {
        if (f[i] == 0xBF && f[i + 1] == 0x0C && !f[i + 2] && !f[i + 3] && !f[i + 4]) clears = 1;
        if (f[i] != 0xF6 || f[i + 3] != 1) continue;
        if (f[i + 1] == 0x46) kind = f[i + 2] == 0x38 ? APHUD_AT28 : f[i + 2] == 0x78 ? APHUD_AT68 : f[i + 2] == 0x18 && clears ? APHUD_PICTURE : 0;
        else if (i && f[i - 1] == 0x41 && f[i + 1] == 0x45 && f[i + 2] == 0x18 && clears) kind = APHUD_DIRECT;
    }
    if (n < APHUD_VT) {
        seen[n].vt = vt; seen[n++].kind = kind;
        if (g_fx_log) Log("AP HUD LOG: writer class %llX: %s", (unsigned long long)(vt - B), kind ? "knows its node" : "not known");
    }
    return kind;
}
static uint64_t ApHudNode(uint64_t entry, const ApHudSet* s, int* depth, uint64_t* drawn) {  // the node of a draw list entry when it is ours, else 0; drawn = whose ever it is
    if (g_hud_faults >= APHUD_FAULTS) return 0;
    __try {
        const uint64_t w = APHUD_Q(entry + 0x18), vt = w ? APHUD_Q(w) : 0; const int kind = vt ? ApHudKind(vt) : 0;
        if (!kind) return 0;
        uint64_t node = APHUD_Q(w + (kind == APHUD_AT28 ? 0x28 : kind == APHUD_AT68 ? 0x68 : 8));
        if (node && kind == APHUD_PICTURE) node = APHUD_Q(node + 0x78);
        if (!node) return 0;
        *drawn = node;
        if (g_fx_log) InterlockedIncrement(&g_hud_known);
        uint64_t p = node;
        for (int k = 0; k < APHUD_UP && p >= 0x10000 && !(p & 7); ++k, p = APHUD_Q(p + 0xD0)) { const int has = ApHudHas(s, p); if (has == 1 || (has && !k)) { *depth = k; return node; } }
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_hud_faults); }
    return 0;
}
static const char* ApHudState(void) { static const char* const k[] = {"empty", "full", "AP", "filling", "just emptied", "empty, rainbow"}; return k[g_hud_state >= 0 && g_hud_state <= 5 ? g_hud_state : 0]; }
static void ApHudSay(uint64_t node, int depth, const uint8_t* q) {  // UI thread: each node once per state
    static struct { uint64_t node; LONG state; } seen[APHUD_SEEN]; static int n;
    for (int k = 0; k < n; ++k) if (seen[k].node == node && seen[k].state == g_hud_state) return;
    if (n == APHUD_SEEN) return;
    seen[n].node = node; seen[n++].state = g_hud_state;
    const float* f = (const float*)q; const uint32_t c = *(const uint32_t*)(q + 0x24);
    Log("AP HUD LOG: %s: part %p (%d below a lit part) game colour %u %u %u %u, from %.1f %.1f to %.1f %.1f, texture %.3f %.3f to %.3f %.3f", ApHudState(), (void*)(uintptr_t)node, depth,
        c & 255, c >> 8 & 255, c >> 16 & 255, c >> 24, f[0], f[1], f[33], f[34], f[3], f[4], f[36], f[37]);
}
static void ApHudSayDrawn(uint64_t node, const uint8_t* q, int painted) {  // UI thread: all that the stance display draws, each node once per stance, rank and colour
    static struct { uint64_t node; int key; } seen[300]; static int n;
    const LONG st = g_hud_stance; const int s = g_rb_color != 0, key = (int)st * 4 + s * 2 + painted;
    if (n == 300 || st < 0 || (LONG)GetTickCount() - g_hud_stanceMs < 700) return;  // the icons still change
    for (int k = 0; k < n; ++k) if (seen[k].node == node && seen[k].key == key) return;
    __try {
        uint64_t top = node; int up = 0;
        for (uint64_t p = node; up < APHUD_UP && p >= 0x10000 && !(p & 7); ++up, p = APHUD_Q(p + 0xD0)) top = p;
        if (top != g_hud_top) return;
        seen[n].node = node; seen[n++].key = key;
        const uint64_t vt = APHUD_Q(node), at = APHUD_Q(node + 0xE8);
        const uint32_t* c = ((const uint32_t* (*)(uint64_t, int))(uintptr_t)APHUD_Q(vt + 0x68))(node, 0); const uint8_t* a = ((const uint8_t* (*)(uint64_t, int))(uintptr_t)APHUD_Q(vt + 0x78))(node, 0);
        const float* f = (const float*)q; const uint32_t v = *(const uint32_t*)(q + 0x24);  // painted: already our colour
        Log("AP HUD LOG: %s, rank %s, stance %d, %s: part %p in %p, place %.1f %.1f, size %.1f %.1f, texture %.3f %.3f to %.3f %.3f, colour %u %u %u %u, material dark %08X light %08X, alpha %d, with its parents' %d, shown %d",
            ApHudState(), s ? "S" : "below S", (int)st, painted ? "COLOURED" : "NOT coloured", (void*)(uintptr_t)node, (void*)(uintptr_t)APHUD_Q(node + 0xD0), at ? APHUD_F(at + 0x30) : 0.f, at ? APHUD_F(at + 0x34) : 0.f,
            f[33] - f[0], f[1] - f[34], f[3], f[4], f[36], f[37], v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24, c ? c[0] : 0, c ? c[1] : 0, a ? a[6] : -1, *(const uint8_t*)(uintptr_t)(node + 0x113), !(*(const uint8_t*)(uintptr_t)(node + 0x104) & 0x40));
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_hud_faults); }
}
static uint32_t ApHudWant(void* ctx) {  // UI thread, before each walk
    (void)ctx;
    return g_hud_gate && MtModOn() && g_hud_set[g_hud_cur].n && (g_fx_log || (FxC() && g_hud_state)) ? N3CB_WALK_HUD : 0;
}
static int ApHudQuad(void* ctx, uint8_t* q, uint64_t entry, uint32_t flags) {  // UI thread; 1 = painted
    (void)ctx; (void)flags;
    const ApHudSet* s = &g_hud_set[g_hud_cur]; int depth = 0;
    if (!q || !entry || !s->n) return 0;
    uint64_t drawn = 0; const uint64_t node = ApHudNode(entry, s, &depth, &drawn);
    if (g_fx_log) {
        InterlockedIncrement(&g_hud_quads);
        if (node) { InterlockedIncrement(&g_hud_hits); ApHudSay(node, depth, q); }
    }
    const uint32_t c = FxC(); const int ours = node && c && g_hud_state;
    if (ours) ApHudTint(c, q);
    if (g_fx_log && drawn) ApHudSayDrawn(drawn, q, ours);
    if (!ours) return 0;
    if (!g_hud_painted) InterlockedCompareExchange(&g_hud_painted, 1, 0);
    return 1;
}
static uint32_t ApHudCount(uint64_t list) {  // the game's own getter of the list's length
    const uint32_t n = ((uint32_t (*)(uint64_t))(uintptr_t)APHUD_Q(APHUD_Q(list) + 0x18))(list);
    return n <= 4096 ? n : 0;
}
// Does this node's light change between two times? Channels A..23 = its colours and alphas, 36 = shown or not, 39 and up = the extra colours
// and values of the special pictures; below A = place and size, 24..35 and 37, 38 = texture: those do not light anything.
// Result: 1 = its light, 2 = its picture's texture, 4 = its place or size.
static int ApHudLit(uint64_t node, float from, float to) {
    int got = 0; const uint32_t n = ApHudCount(node + 0x50); const uint64_t a = APHUD_Q(node + 0x80);
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t c = APHUD_Q(a + 16ull * i); const int what = *(const int16_t*)(uintptr_t)(a + 16ull * i + 12);
        const int is = (what >= 0xA && what <= 0x23) || what == 0x36 || what >= 0x39 ? 1 : what >= 0x24 ? 2 : 4;
        if (!c || got & is) continue;
        const uint32_t k = ApHudCount(c + 0x10); const uint64_t keys = APHUD_Q(c + 0x40); float lo = 0, hi = 0; int any = 0;
        for (uint32_t j = 0; j < k; ++j) {
            const uint64_t e = keys + 0x24ull * j; const float t = APHUD_F(e);
            if (!(t >= from && t <= to)) continue;
            for (int side = t > from ? 0 : 1; side <= (t < to); ++side) {  // the value before the first and after the last key is another animation's
                const float v = APHUD_F(e + 0x14 + 4 * (uint64_t)side);
                if (!any || v < lo) lo = v;
                if (!any || v > hi) hi = v;
                any = 1;
            }
        }
        if (hi - lo > 0.004f) got |= is;  // one step of 255
    }
    return got;
}
// The icon of the stance in use: see the top of this file. A curve holds the keys of all animations on one time line, each animation is a range of it.
static float ApHudAt(uint64_t c, float t) {  // the value a curve has when an animation ends at t, as the game reads it (2A7131..2A7223); curved = straight here
    const uint32_t k = ApHudCount(c + 0x10); const uint64_t keys = APHUD_Q(c + 0x40);
    for (uint32_t j = 0; j < k; ++j) {
        const uint64_t e = keys + 0x24ull * j, was = e - 0x24; const float at = APHUD_F(e);
        if (!(at > t)) continue;
        if (!j) return APHUD_F(e + 0x14);
        const float v = APHUD_F(was + 0x14), from = APHUD_F(was);
        return *(const uint8_t*)(uintptr_t)(was + 0x1C) == 1 ? v : v + (APHUD_F(e + 0x18) - v) * (t - from) / (at - from);  // hold: the next key's value belongs to another animation
    }
    return k ? APHUD_F(keys + 0x24ull * (k - 1) + 0x18) : 0;
}
static uint64_t ApHudAnim(uint64_t g, int number) {
    const uint64_t a = APHUD_Q(g + 0x80), at = a + 8ull * (uint64_t)number;
    return a && at + 8 <= APHUD_Q(g + 0x88) ? APHUD_Q(at) : 0;
}
static uint64_t ApHudIn(uint64_t an, uint64_t node, uint32_t* at) {  // the at-th node of an animation (node = 0) or this node if it is one of them, else 0
    const uint32_t np = ApHudCount(an + 0x50); uint32_t i = 0;
    for (uint32_t p = 0; p < np; ++p) {
        const uint64_t part = APHUD_Q(APHUD_Q(an + 0x80) + 8ull * p); const uint32_t nn = part ? ApHudCount(part + 0x48) : 0;
        for (uint32_t k = 0; k < nn; ++k, ++i) { const uint64_t x = APHUD_Q(APHUD_Q(part + 0x78) + 8ull * k); if (node ? x == node : i == *at) return x ? x : 1; }
    }
    return 0;
}
static float ApHudSeen(uint64_t node, float t) {  // how much of a part is to be seen when an animation ends at t: 0 = nothing
    const uint32_t n = ApHudCount(node + 0x50); const uint64_t a = APHUD_Q(node + 0x80); float seen = 1;
    for (uint32_t k = 0; k < n; ++k) {
        const uint64_t c = APHUD_Q(a + 16ull * k); const int what = *(const int16_t*)(uintptr_t)(a + 16ull * k + 12);
        if (!c || !(what == 0xA || what == 0x13 || what == 0x36) || !ApHudCount(c + 0x10)) continue;
        const float v = ApHudAt(c, t); seen *= what == 0x36 ? (v > 0.9999f ? 1.f : 0.f) : v < 0 ? 0.f : v > 1 ? 1.f : v;
    }
    return seen;
}
static int ApHudBright(uint64_t g, int stance, int even, uint64_t node, float seen[3]) {  // is it the bright icon of this stance: clearly more to be seen at its end than in EVERY other one
    int others = 0, less = 0;
    for (int s = 0; s < 3; ++s) {
        const uint64_t b = ApHudAnim(g, 2 * s + even); seen[s] = -1;
        if (b && ApHudIn(b, node, 0)) seen[s] = ApHudSeen(node, APHUD_F(b + 0x40));
    }
    for (int s = 0; s < 3; ++s) if (s != stance && seen[s] >= 0) { ++others; less += seen[stance] > seen[s] + 0.1f; }
    if (!others) return seen[stance] > ApHudSeen(node, APHUD_F(ApHudAnim(g, 2 * stance + even) + 0x3C)) + 0.1f;  // only this stance touches it: it has to come on
    return less == others;
}
static int ApHudStance(uint64_t g, int stance, ApHudSet* o) {  // adds the icon in use, only the part itself; the number of parts
    int got = 0; float seen[3];
    if (stance < 0 || stance > 2) return 0;
    for (int even = 1; even <= 2; ++even) {
        const uint64_t an = ApHudAnim(g, 2 * stance + even); uint64_t node;
        if (!an) continue;
        for (uint32_t i = 0; i < APHUD_NODES && (node = ApHudIn(an, 0, &i)) != 0; ++i)
            if (node != 1 && APHUD_Q(node + 0xD0) && ApHudBright(g, stance, even, node, seen)) got += ApHudPut(o, node, 1);
    }
    return got;
}
static void ApHudSayStances(uint64_t g) {  // log, once: what each stance's animation leaves behind on each part that is not the same in all three
    static uint64_t said;
    if (said == g) return;
    said = g;
    for (int stance = 0; stance < 3; ++stance) for (int even = 1; even <= 2; ++even) {
        const uint64_t an = ApHudAnim(g, 2 * stance + even); uint64_t node; int got = 0, lines = 0; float seen[3], v[3];
        if (!an) continue;
        for (uint32_t i = 0; i < APHUD_NODES && (node = ApHudIn(an, 0, &i)) != 0; ++i) {
            if (node == 1 || !APHUD_Q(node + 0xD0)) continue;
            const int icon = ApHudBright(g, stance, even, node, seen); got += icon;
            char text[400]; int at = 0, differs = icon; text[0] = 0;
            const uint32_t n = ApHudCount(node + 0x50); const uint64_t a = APHUD_Q(node + 0x80);
            for (uint32_t k = 0; k < n && at < 340; ++k) {
                const uint64_t c = APHUD_Q(a + 16ull * k); if (!c) continue;
                for (int s = 0; s < 3; ++s) { const uint64_t b = ApHudAnim(g, 2 * s + even); v[s] = b ? ApHudAt(c, APHUD_F(b + 0x40)) : -1; }
                if (v[0] == v[1] && v[1] == v[2]) continue;
                differs = 1; at += snprintf(text + at, sizeof text - (size_t)at, ", %X = %.3f %.3f %.3f", *(const int16_t*)(uintptr_t)(a + 16ull * k + 12), v[0], v[1], v[2]);
            }
            if (differs && lines++ < 40) Log("AP HUD LOG: stance %d (animation %X): %s %p, to be seen in stance 0 1 2: %.2f %.2f %.2f; channels%s", stance, 2 * stance + even, icon ? "icon part" : "other part", (void*)(uintptr_t)node, seen[0], seen[1], seen[2], text);
        }
        Log("AP HUD LOG: stance %d (animation %X): %d icon parts", stance, 2 * stance + even, got);
    }
}
static int g_hud_kinds[sizeof APHUD_ANIM][5];  // log: per animation its parts, and how many change light / texture / place / nothing
enum { APHUD_LIGHT, APHUD_ALL, APHUD_REST };  // the parts that light up; all parts of the full / AP animations; the ones that run or grow
static int ApHudParts(uint64_t g, ApHudSet* o, int pass) {
    const uint64_t a = APHUD_Q(g + 0x80), z = APHUD_Q(g + 0x88);
    o->all = o->anims = 0; memset(g_hud_kinds, 0, sizeof g_hud_kinds);
    for (int i = 0; i < (pass == APHUD_ALL ? APHUD_FULL_N : (int)sizeof APHUD_ANIM); ++i) {
        const uint64_t at = a + 8ull * APHUD_ANIM[i], an = a && at + 8 <= z ? APHUD_Q(at) : 0;
        if (!an) continue;
        ++o->anims;
        const uint32_t np = ApHudCount(an + 0x50);
        for (uint32_t p = 0; p < np; ++p) {
            const uint64_t part = APHUD_Q(APHUD_Q(an + 0x80) + 8ull * p); const uint32_t nn = part ? ApHudCount(part + 0x48) : 0;
            for (uint32_t k = 0; k < nn; ++k) {
                const uint64_t node = APHUD_Q(APHUD_Q(part + 0x78) + 8ull * k);
                if (!node || !APHUD_Q(node + 0xD0)) continue;  // no parent = the whole display
                ++o->all;
                const int lit = ApHudLit(node, APHUD_F(an + 0x3C), APHUD_F(an + 0x40)); int* kinds = g_hud_kinds[i];
                ++kinds[0]; ++kinds[lit & 1 ? 1 : lit & 2 ? 2 : lit ? 3 : 4];
                if (pass == APHUD_REST ? lit & 2 || (lit && APHUD_ANIM[i] == APHUD_FILL) : pass == APHUD_ALL || lit & 1) ApHudPut(o, node, pass == APHUD_REST);
            }
        }
    }
    return o->n;
}
static int ApHudLookup(uint64_t widget, int32_t layout, ApHudSet* o) {  // the lit parts of the stance display; inside the caller's __try
    const uint64_t list = widget + (uint64_t)layout + 0x1C8, n = APHUD_Q(list + 0x20);
    memset(o, 0, sizeof *o);
    for (uint64_t i = 0; i < n && i < 256; ++i) {
        const uint64_t e = APHUD_Q(APHUD_Q(list + 8) + 8 * ((APHUD_Q(list + 0x18) + i) & (APHUD_Q(list + 0x10) - 1))), g = e ? APHUD_Q(e) : 0;
        if (!g || *(const int32_t*)(uintptr_t)(g + 0x138) != APHUD_GROUP) continue;
        if (!ApHudParts(g, o, APHUD_LIGHT)) ApHudParts(g, o, APHUD_ALL);  // no light change found: every part the full / AP animations move
        ApHudParts(g, o, APHUD_REST);
        if (g_hud_stanceAt) {
            const int32_t stance = *(const int32_t*)(uintptr_t)(widget + (uint64_t)g_hud_stanceAt);
            if (g_rb_color) ApHudStance(g, stance, o);
            if (g_fx_log) { ApHudSayStances(g); if (g_hud_stance != stance) { g_hud_stanceMs = (LONG)GetTickCount(); g_hud_stance = stance; } }
        }
        if (g_fx_log) for (int k = 0; k < APHUD_SLOTS; ++k) if (o->slot[k]) { uint64_t p = o->slot[k] & ~1ull; for (int up = 0; up < APHUD_UP && APHUD_Q(p + 0xD0); ++up) p = APHUD_Q(p + 0xD0); g_hud_top = p; break; }
        break;
    }
    return o->n;
}
// The log also names each lit part's own material colours (dark and light end): a glow whose colour sits there or in the texture shows our
// colour only through it. Game thread, inside the caller's __try.
static void ApHudSayParts(const ApHudSet* s) {
    static uint64_t sum; int said = 0;
    if (s->sum == sum) return;
    sum = s->sum;
    for (int i = 0; i < (int)sizeof APHUD_ANIM; ++i)
        Log("AP HUD LOG: animation %X: %d parts, %d change their light, %d only their texture, %d only their place, %d nothing", APHUD_ANIM[i], g_hud_kinds[i][0], g_hud_kinds[i][1], g_hud_kinds[i][2], g_hud_kinds[i][3], g_hud_kinds[i][4]);
    for (int i = 0; i < APHUD_SLOTS && said < 100; ++i) {
        const uint64_t p = s->slot[i] & ~1ull; if (!p) continue;
        const uint32_t* c = ((const uint32_t* (*)(uint64_t, int))(uintptr_t)APHUD_Q(APHUD_Q(p) + 0x68))(p, 0);
        ++said; Log("AP HUD LOG: lit part %p, class %llX, kind %d, material dark %08X light %08X", (void*)(uintptr_t)p, (unsigned long long)(APHUD_Q(p) - B),
                    *(const uint8_t*)(uintptr_t)(p + 0x112), c ? c[0] : 0, c ? c[1] : 0);
    }
}
static int ApHudBind(void) {  // game thread; asks the Combat tool only when there is something to colour or to log
    if (g_hud_bound) return g_hud_bound == 1;
    const uint32_t r = Grva(0x72A29F); g_hud_bound = 2;
    if (r) memcpy(&g_hud_layout, (const void*)(B + r + 3), 4);
    if (!r || !Grva(0x45C84A8) || g_hud_layout <= 0 || g_hud_layout > 0x4000) { Log("ARTS PROFICIENCY KI COLOUR: the HUD gauge is not found on this game version: it keeps the game's colour"); return 0; }
    const uint32_t st = Grva(0x72A87F);
    if (st) memcpy(&g_hud_stanceAt, (const void*)(B + st + 15), 4);
    if (g_hud_stanceAt <= 0 || g_hud_stanceAt > 0x4000) { g_hud_stanceAt = 0; Log("RAINBOW: the stance is not found on this game version: with an empty gauge the stance icon keeps the game's colour"); }
    g_hud_cb = (const N3CombatApi*)MtSvc(N3_COMBAT_SVC, N3_COMBAT_VERSION);
    if (!g_hud_cb) { Log("ARTS PROFICIENCY KI COLOUR: no Combat tool: the HUD gauge keeps the game's colour"); return 0; }
    const uint32_t caps = g_hud_cb->hooks_want(N3CB_CAP_KIBAR, "the Arts Proficiency gauge");
    if (caps & N3CB_CAP_PENDING) { g_hud_bound = 0; return 0; }
    if (!(caps & N3CB_CAP_HUDWALK)) { Log("ARTS PROFICIENCY KI COLOUR: the Combat tool cannot colour the HUD here (caps %X): the gauge keeps the game's colour", caps); return 0; }
    if (g_mt_core && g_mt_core->svc_acquire) g_mt_core->svc_acquire(N3_COMBAT_SVC, "CombatColors");
    if (g_hud_cb->kibar_add(400, ApHudWant, ApHudQuad, 0, &g_hud_gate, "CombatColors") <= 0) { Log("ARTS PROFICIENCY KI COLOUR: the Combat tool refused the HUD painter"); return 0; }
    g_hud_bound = 1; Log("ARTS PROFICIENCY KI COLOUR: HUD painter ready (stance widget %d, group %d)", APHUD_WIDGET, APHUD_GROUP);
    return 1;
}
static void ApHudTick(uint64_t me, int full, int filled, DWORD now) {  // game thread, every frame while the mod is on; filled = the gauge is not empty
    static int faults, after; static LONG was = -1; static DWORD last;
    const int log = g_fx_log != 0, on = (log || FxC()) && me && faults < 20 && ApHudBind();
    ApHudSet* o = &g_hud_set[!g_hud_cur]; memset(o, 0, sizeof *o);
    if (on && (g_fx_ap || full || filled)) { after = 1; last = now; }
    else if (!on || now - last >= APHUD_AFTER) after = 0;
    InterlockedExchange(&g_hud_state, !on ? 0 : g_fx_ap ? 2 : full ? 1 : filled ? 3 : after ? 4 : g_rb_color ? 5 : 0);
    if (on) {
        __try {
            const uint64_t mgr = APHUD_Q(B + Grva(0x45C84A8)), w = mgr ? APHUD_Q(mgr + 8 * APHUD_WIDGET) : 0;
            if (w) ApHudLookup(w, g_hud_layout, o);
            if (log && o->n) ApHudSayParts(o);
        } __except (EXCEPTION_EXECUTE_HANDLER) { memset(o, 0, sizeof *o); if (++faults == 20) Log("ARTS PROFICIENCY KI COLOUR: the HUD could not be read 20 times: the gauge keeps the game's colour"); }
        if (log && g_hud_state != was) {
            was = g_hud_state;
            Log("AP HUD LOG: gauge now %s, %d lit parts of %d in %d animations; since the last change %ld quads, %ld with a known node, %ld of the lit parts, %ld faults", ApHudState(), o->n, o->all, o->anims,
                InterlockedExchange(&g_hud_quads, 0), InterlockedExchange(&g_hud_known, 0), InterlockedExchange(&g_hud_hits, 0), g_hud_faults);
        }
    }
    if (memcmp(o, &g_hud_set[g_hud_cur], sizeof *o)) InterlockedExchange(&g_hud_cur, !g_hud_cur);  // the same set stays: nobody reads what we write. Compared as a whole: in run148 the icons of two stances had the same sum of addresses, and mid kept the set of high
    InterlockedExchange(&g_hud_gate, on && o->n);
    if (g_hud_painted == 1) { g_hud_painted = 2; Log("ARTS PROFICIENCY KI COLOUR: first HUD part with our colour"); }
}
#undef APHUD_Q
#undef APHUD_F
#endif
