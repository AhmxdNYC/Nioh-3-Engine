// cc_outline.h - an outline for the effects of the player: the same effect once more, a little bigger, in a colour of its own, tied to the first one.
// Rows per group: Outline (how much bigger, 0 = off), OutlineColor, OutlineStrength, in [KiColor], [KiPulse] (the perfect one too), [Shockwave], [Slash] (both modes), [MartialArts], [HandGlow], [GuardianSpirit], [Talisman] (not the glow on the weapon: three at once for 30 s).
// How (3.00.02): every effect starts in 660E00 (manager, handle out, id, matrix, joint record, owner, callback). An effect can have a second one that
// belongs to it: 660E00 starts it by calling itself (row +24 of the effect table) and keeps its handle at record +9C. Whatever ends, stops or
// hides an effect by its handle (57EA4C, 57E5E8, A40338 ..) does the same to the one at +9C first. So after an effect of the player's is set up we
// start it once more, as the game does it, and put that handle at +9C of the last of the chain: ours ends with it.
// But the update of all effects (2E25C8) takes one that is done out of the list (660508) and leaves the one at +9C alone. An outline that goes on by
// itself then stayed for good, on the hand of the player (seen 12-24). So we also remember each pair (g_ol_tie) and look every frame (CcOlKeep): first effect gone
// or ending, size 0, row or mod off, loading, another character = the outline is ended with the game's own function. No such look-up = no outlines. Its parts are coloured and sized in ApFxSetup like all others (cc_look.h); lights in it are
// black, so nothing is lit twice. The slash does not hit twice: an effect has no hit box (cc_look.h).
// No hook of its own: 660E00 calls the effect setup (660B0C) we are in already, last of all, after the record is in the list; its lock is one the same
// thread can take again. What it was called with is still on the stack above us: the matrix where it put r9 away, joint record and owner where its
// caller put them. How far up is in its first instructions (8 pushes, sub rsp), read and compared at the start; any other caller = no outline.
// The callback is not handed on (the game does not give it to its second effect either).
// Cost: the parts of that effect once more on the graphics card, at most CCOL_MOST at once. Off = one test per started effect.
// The start is found by cc_rainbow.h (RbSpawnFind), the +9C by pattern in 57EA4C (3EE90F). Included by ap_fx_game.h.
#ifndef N3_CC_OUTLINE_H
#define N3_CC_OUTLINE_H
#include <intrin.h>
enum { CCOL_ARTS, CCOL_KI, CCOL_WAVE, CCOL_SLASH, CCOL_MARTIAL, CCOL_HAND, CCOL_SPIRIT, CCOL_TALISMAN, CCOL_N, CCOL_MOST = 12, CCOL_CODE = 0x1000 };  // CODE: 660E00 is EEC bytes long
static const struct { const char *section, *name; } k_ol[CCOL_N] = {{"KiColor", "ARTS PROFICIENCY OUTLINE"}, {"KiPulse", "KI PULSE OUTLINE"}, {"Shockwave", "SHOCKWAVE OUTLINE"}, {"Slash", "SLASH OUTLINE"}, {"MartialArts", "MARTIAL ARTS OUTLINE"}, {"HandGlow", "HAND GLOW OUTLINE"}, {"GuardianSpirit", "GUARDIAN SPIRIT OUTLINE"}, {"Talisman", "TALISMAN OUTLINE"}};
static volatile LONG g_ol_size[CCOL_N], g_ol_color[CCOL_N], g_ol_any, g_ol_seen[CCOL_N];  // percent bigger, 0 = off; colour word; 1 = one was started, 2 = said
static int g_ol_state; static uint32_t g_ol_child;                                      // 0 not tried, 1 found, 2 not on this game version; 9C
static const uint8_t* g_ol_code; static uint32_t g_ol_frame, g_ol_matrix;                 // 660E00; its stack in bytes; where in it the matrix pointer is
static void (*g_rb_spawn)(uint64_t mgr, uint32_t* handle, uint32_t id, const float* matrix, void* joint, uint64_t owner, uint64_t zero);  // 660E00 (cc_rainbow.h)
static uintptr_t g_rb_mgr;
static void RbSpawnFind(void);
static void (*g_rb_endFx)(uint64_t mgr, uint32_t handle);  // 57E9F4 (cc_rainbow.h)
static struct { void (*find)(uint64_t mgr, uint8_t** node, const uint32_t* handle); void (*enter)(void*); void (*leave)(void*); uint32_t rec, lock, section, ending; } g_fxr;  // the list of running effects: 2E3BA4; 30, A0, 10, 76
enum { CCOL_TIES = 64 };
typedef struct { volatile LONG state; uint32_t of, child; int which; } CcOlTie;  // 0 free, 1 being filled, 2 in use
static CcOlTie g_ol_tie[CCOL_TIES]; static volatile LONG g_ol_ties;
static uint32_t g_ol_until[CCOL_MOST]; static volatile LONG g_ol_lock;
// This thread: ours = 1 + which outline, while it is started, with the look and length (percent) it gets; the last effect that was set up and the end of its chain.
static __thread struct { int ours, life; CcLook look; uint32_t handle; uint8_t* tail; uint32_t tailHandle; } t_ol;
typedef struct { uint32_t handle; int which; CcLook look; } CcOlRun;
static CcOlRun g_ol_run[64]; static volatile LONG g_ol_next;  // the last outlines: the game can set one up again later, outside of 660E00 (cc_look.h, CcLookDone)

static uint32_t CcOlC(int k) { return g_ol_color[k] ? CcNow(&g_ol_color[k]) : 0; }  // an outline too has the rank colour from style rank S on
static int CcOlOf(int part) { return part == KPC_NORMAL || part == KPC_PERFECT ? CCOL_KI : part == KPC_WAVE ? CCOL_WAVE : part == KPC_SLASH || part == KPC_SLASH_NINJA ? CCOL_SLASH : part == KPC_MARTIAL ? CCOL_MARTIAL : part == KPC_HAND ? CCOL_HAND : part == KPC_SPIRIT ? CCOL_SPIRIT : part == KPC_TALISMAN ? CCOL_TALISMAN : part == CCLK_ARTS ? CCOL_ARTS : -1; }
static void CcOlPaint(int k, uint8_t* group, uint8_t* particle) { ApFxFade(group, particle); ApFxTintBy(CcOlC(k), group, particle); }
static void CcOlPaint0(uint8_t* g, uint8_t* p) { CcOlPaint(0, g, p); }
static void CcOlPaint1(uint8_t* g, uint8_t* p) { CcOlPaint(1, g, p); }
static void CcOlPaint2(uint8_t* g, uint8_t* p) { CcOlPaint(2, g, p); }
static void CcOlPaint3(uint8_t* g, uint8_t* p) { CcOlPaint(3, g, p); }
static void CcOlPaint4(uint8_t* g, uint8_t* p) { CcOlPaint(4, g, p); }
static void CcOlPaint5(uint8_t* g, uint8_t* p) { CcOlPaint(5, g, p); }
static void CcOlPaint6(uint8_t* g, uint8_t* p) { CcOlPaint(6, g, p); }
static void CcOlPaint7(uint8_t* g, uint8_t* p) { CcOlPaint(7, g, p); }
static void (*const k_olPaint[CCOL_N])(uint8_t*, uint8_t*) = {CcOlPaint0, CcOlPaint1, CcOlPaint2, CcOlPaint3, CcOlPaint4, CcOlPaint5, CcOlPaint6, CcOlPaint7};
static int CcOlIs(const void* paint) { for (int k = 0; k < CCOL_N; ++k) if (paint == (const void*)k_olPaint[k]) return k + 1; return 0; }

static CcLook CcOlLook(CcLook k, int bigger) { k.size = k.size * (100 + bigger) / 100; k.thick = k.thick * (100 + bigger) / 100; return k; }
static int CcOlRoom(uint32_t now, int life) {
    int ok = 0; if (InterlockedCompareExchange(&g_ol_lock, 1, 0)) return 0;
    for (int i = 0; i < CCOL_MOST && !ok; ++i) if (!g_ol_until[i] || (int32_t)(now - g_ol_until[i]) >= 0) { g_ol_until[i] = (now + (uint32_t)(CCLK_LONG_MS * (life > 100 ? life : 100) / 100)) | 1u; ok = 1; }
    InterlockedExchange(&g_ol_lock, 0); return ok;
}
// Is the effect that is set up now an outline? 1 + which one, and its look.
static int CcOlMine(uint32_t handle, CcLook* look) {
    if (t_ol.ours) {
        CcOlRun* const r = &g_ol_run[(uint32_t)InterlockedIncrement(&g_ol_next) % 64];
        *look = CcOlLook(t_ol.look, (int)g_ol_size[t_ol.ours - 1]); look->life = t_ol.life; r->which = t_ol.ours; r->look = *look; r->handle = handle; return t_ol.ours;
    }
    for (int i = 0; i < 64 && handle; ++i) if (g_ol_run[i].handle == handle) { *look = g_ol_run[i].look; return g_ol_run[i].which; }
    return 0;
}
// What 660E00 was called with, from the return address of the setup call upwards. 0 = the setup was not called by it, or for the game's own second effect.
typedef struct { const float* matrix; void* joint; uint64_t owner; } CcOlArgs;
static int CcOlRead(const uint8_t* at, CcOlArgs* a) {
    const uint8_t *in = *(const uint8_t* const*)at, *const top = at + 8 + g_ol_frame, *up;
    if (in < g_ol_code || in >= g_ol_code + CCOL_CODE) return 0;
    up = *(const uint8_t* const*)top; if (up >= g_ol_code && up < g_ol_code + CCOL_CODE) return 0;
    a->matrix = *(const float* const*)(at + 8 + g_ol_matrix); a->joint = *(void* const*)(top + 0x28); a->owner = *(const uint64_t*)(top + 0x30);
    return a->matrix != 0;
}
// From ApFxSetup, at the end, for each effect that is no outline. at = where the return address is. Inside the caller's __try.
static void CcOlStart(uint8_t* rec, const uint8_t* at, int part, CcLook look) {
    const uint32_t handle = *(const uint32_t*)(rec + 0x64), next = *(const uint32_t*)(rec + g_ol_child); const int k = CcOlOf(part); CcOlArgs a; uint32_t ours[4] = {0};
    if (!next) { t_ol.tail = rec; t_ol.tailHandle = handle; }     // the end of the chain; else it is that of the one set up before, when that one is the next
    else if (next != t_ol.handle) t_ol.tail = 0;
    t_ol.handle = handle;
    if (k < 0 || !g_ol_size[k] || !handle || !t_ol.tail || !CcOlRead(at, &a)) return;
    uint32_t* const slot = (uint32_t*)(t_ol.tail + g_ol_child); const uint64_t mgr = *(const uint64_t*)g_rb_mgr;
    if (!mgr || *(const uint32_t*)(t_ol.tail + 0x64) != t_ol.tailHandle || *slot || !CcOlRoom(GetTickCount(), look.life)) return;
    CcOlTie* t = 0; for (int i = 0; i < CCOL_TIES && !t; ++i) if (!InterlockedCompareExchange(&g_ol_tie[i].state, 1, 0)) t = &g_ol_tie[i];
    if (!t) return;
    t_ol.look = look; t_ol.life = look.life; t_ol.ours = 1 + k;
    __try { g_rb_spawn(mgr, ours, *(const uint32_t*)(rec + 0x60), a.matrix, a.joint, a.owner, 0); } __finally { t_ol.ours = 0; if (AbnormalTermination()) InterlockedExchange(&t->state, 0); }
    if (ours[0]) { t->of = handle; t->child = ours[0]; t->which = k; InterlockedIncrement(&g_ol_ties); InterlockedExchange(&t->state, 2); } else InterlockedExchange(&t->state, 0);
    if (ours[0]) { *(volatile uint32_t*)slot = ours[0]; if (!g_ol_seen[k]) InterlockedCompareExchange(&g_ol_seen[k], 1, 0); }
}
static uint8_t* CcFxRec(uint64_t mgr, uint32_t handle) {  // the record of an effect in the list, 0 = it is gone. Under the lock of the manager
    uint8_t* n = 0; if (!handle) return 0;
    g_fxr.find(mgr, &n, &handle); return n && n != *(uint8_t* const*)(uintptr_t)mgr ? n + g_fxr.rec : 0;
}
static void CcFxLock(uint64_t mgr, int on) {
    void* const s = (void*)(*(const uintptr_t*)(uintptr_t)(mgr + g_fxr.lock) + g_fxr.section);
    if (on ? g_fxr.enter != 0 : g_fxr.leave != 0) (on ? g_fxr.enter : g_fxr.leave)(s);
}
static int CcFxRead(const uint8_t* e, const uint8_t* f) {  // e: "lea rdi, [rbx + 30]" in 57EA4C; f: 57E9F4, from byte 14 on. 1 = all is there
    if (e[-19] != 0xE8 || e[0] != 0x48 || e[1] != 0x8D || e[2] != 0x7B || memcmp(e + 0xE5, "\xC6\x47", 2) || e[0xE8] != 1) return 0;
    if (memcmp(f + 0x14, "\x48\x8B\xB9", 3) || memcmp(f + 0x20, "\x48\x8D\x4F", 3) || memcmp(f + 0x24, "\xFF\x15", 2) || memcmp(f + 0x39, "\x48\x8D\x4F", 3) || memcmp(f + 0x3D, "\xFF\x15", 2) || f[0x23] != f[0x3C]) return 0;
    int32_t d, in, out; memcpy(&d, e - 18, 4); memcpy(&in, f + 0x26, 4); memcpy(&out, f + 0x3F, 4); memcpy(&g_fxr.lock, f + 0x17, 4);
    g_fxr.find = (void (*)(uint64_t, uint8_t**, const uint32_t*))((uintptr_t)(e - 14) + (intptr_t)d); g_fxr.rec = e[3]; g_fxr.ending = e[0xE7]; g_fxr.section = f[0x23];
    g_fxr.enter = *(void (* const*)(void*))((uintptr_t)(f + 0x2A) + (intptr_t)in); g_fxr.leave = *(void (* const*)(void*))((uintptr_t)(f + 0x43) + (intptr_t)out);
    return g_fxr.enter && g_fxr.leave && g_fxr.lock < 0x1000;
}
static void CcOlKeep(uint64_t me, int off) {  // game thread, every frame: no outline without its effect. off = the mod goes off
    static uint64_t whose; const int all = off || !me || (whose && whose != me); whose = me;
    if (!g_ol_ties) return;
    const uint64_t mgr = g_rb_mgr ? *(const uint64_t*)g_rb_mgr : 0; int locked = 0, ended = 0;
    __try {
        if (mgr) { CcFxLock(mgr, 1); locked = 1; }
        for (int i = 0; i < CCOL_TIES; ++i) {
            CcOlTie* const t = &g_ol_tie[i]; if (t->state != 2) continue;
            const uint8_t *kid = mgr ? CcFxRec(mgr, t->child) : 0, *of = kid ? CcFxRec(mgr, t->of) : 0;
            if (kid && !all && g_ol_size[t->which] && of && (!of[g_fxr.ending] || kid[g_fxr.ending])) continue;
            if (kid && !kid[g_fxr.ending]) { g_rb_endFx(mgr, t->child); ++ended; }
            InterlockedDecrement(&g_ol_ties); InterlockedExchange(&t->state, 0);
        }
        if (locked) { locked = 0; CcFxLock(mgr, 0); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (locked) __try { CcFxLock(mgr, 0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_ol_state = 2; memset((void*)g_ol_size, 0, sizeof g_ol_size); InterlockedExchange(&g_ol_ties, 0); Log("OUTLINE: the look at the running effects failed (%08lX), no outlines until the game starts again", GetExceptionCode());
    }
    static int said; if (ended && !all && said < 5) { ++said; Log("OUTLINE: %d ended by us, the effect they belong to was gone", ended); }
}
static int CcOlFrame(const uint8_t* p, uint32_t* frame, uint32_t* matrix) {  // from byte 5 on: the first five can be another mod's jump
    static const uint8_t push[13] = {0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8}, save[4] = {0x4C, 0x89, 0x4C, 0x24};
    if (memcmp(p + 5, push, sizeof push) || p[22] != 0x48 || p[23] != 0x81 || p[24] != 0xEC) return 0;
    uint32_t size; memcpy(&size, p + 25, 4); if (size >= 0x2000 || size & 7) return 0;
    for (int i = 29; i < 0x100; ++i) if (!memcmp(p + i, save, 4)) { *matrix = p[i + 4]; *frame = size + 64; return *matrix < size; }  // mov [rsp + 50], r9
    return 0;
}
static void CcOlFind(void) {  // game thread, once
    const uint32_t end = Grva(0x3EE90F); uint32_t a = 0, b = 0;
    g_ol_state = 2; if (!g_rb_spawn) RbSpawnFind();
    if (end) { memcpy(&a, (const void*)(B + end + 6), 4); memcpy(&b, (const void*)(B + end + 15), 4); }  // cmp [rdi + 9C], 0 / je / mov edx, [rdi + 9C]
    if (g_rb_spawn && a && a == b && a < 0x240 && CcOlFrame((const uint8_t*)(uintptr_t)g_rb_spawn, &g_ol_frame, &g_ol_matrix) && g_rb_endFx && CcFxRead((const uint8_t*)(B + end), (const uint8_t*)(uintptr_t)g_rb_endFx)) { g_ol_child = a; g_ol_code = (const uint8_t*)(uintptr_t)g_rb_spawn; g_ol_state = 1; }
    Log("OUTLINE: %s (second effect at +%X, stack %X, matrix %X)", g_ol_state == 1 ? "ready" : "not found on this game version, no outlines", a, g_ol_frame, g_ol_matrix);
}
static int CcOlSize(const char* f, int k) { const int v = CcUse(f, k_ol[k].section) ? (int)GetPrivateProfileIntA(k_ol[k].section, "Outline", 0, f) : 0; return v < 0 ? 0 : v > 100 ? 100 : v; }
static int CcOlWant(const char* f) { for (int k = 0; k < CCOL_N; ++k) if (CcOlSize(f, k)) return 1; return 0; }
static uint32_t CcOlColor(const char* f, int k) {  // the first choice is white
    const ColorSlot s = COLOR_SLOT(k_ol[k].section, "OutlineColor", 1, 0); uint32_t c = ColorRead(&s, f); if (!c) c = ColorPack(0, 0, 100);
    int p = (int)GetPrivateProfileIntA(k_ol[k].section, "OutlineStrength", 100, f); p = p < 10 ? 10 : p > 100 ? 100 : p;
    if (ColorIsTurn(c)) return ColorTurnWord(p, 1);
    const uint32_t bri = (c >> 24 & 127) * (uint32_t)p / 100u; return (c & 0x80FFFFFFu) | (bri ? bri : 1u) << 24;
}
static int CcOlLoad(const char* f, int first) {  // from ApFxLoad; 1 = the outline of the weapon glow, which runs on, changed
    static int was[CCOL_N]; static uint32_t shade[CCOL_N]; LONG any = 0; int glow = 0;
    if (CcOlWant(f) && !g_ol_state && g_fx_state == 1) CcOlFind();
    for (int k = 0; k < CCOL_N; ++k) {
        const int v = g_ol_state == 1 ? CcOlSize(f, k) : 0; const uint32_t c = CcOlColor(f, k); any |= v != 0;
        InterlockedExchange(&g_ol_color[k], (LONG)c); InterlockedExchange(&g_ol_size[k], v);
        if (v != was[k]) { Log("%s: %d %%%s", k_ol[k].name, v, v ? "" : " (off)"); if (k == CCOL_ARTS) glow = 1; }
        if (!first && v && !ColorIsTurn(c) && c != shade[k]) ApFxPreviewShow(c);
        was[k] = v; shade[k] = c;
    }
    InterlockedExchange(&g_ol_any, any); return glow;
}
static void CcOlTick(void) { for (int k = 0; k < CCOL_N; ++k) if (g_ol_seen[k] == 1) { g_ol_seen[k] = 2; Log("%s: the first one was started", k_ol[k].name); } }
#endif
