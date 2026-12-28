// cc_body_outline.h - [Body]: light along the edge of the weapon, of the player and of the boss, in a colour of its own. Off by default.
// The game has this look and we only ask for it (3.00.02): every model (a character, a weapon, a piece of armour) has a glow record at +A0 of its holder
// [object + 20], the one ap_glow_game.h describes: +0 id, +4 time, +8 / +C seconds to come and go, +10 colour now, +20 at the start, +30 when full,
// +40 "comes and goes once". 328AB0 moves it each frame and hands +10 .. +18 to the material as rmScale3 (rim light) and +1C as rmSharp, how narrow the rim is
// (39E540, bound in 39FCD8). An id of 0 = no rim. The game lights items that way, and enemies in some states.
// So: the record of the character gets an id and our colour while it is empty; what the game puts there itself always goes first, and ours comes
// back when that is over. The pieces on the character ask for the id of the character when they have none of their own (6E66E8) and fill their record
// from the game's table, so we write our colour there too. The weapon alone: the field for a glow of its own (object +360, 0 = none) of the
// weapon in hand (3017AC, the way 7C3A20 finds it); one that has a glow of its own keeps it.
// Our id is one the game gives only to things on the ground (717468), so everything with it on a character is ours, and Arts Proficiency has another.
// The boss: whoever has a boss bar now (common/boss_hud_read.h). Read and written every frame on the game thread, nothing hooked. Off,
// another choice, no boss bar any more or mod off: id 0 again, once. Look only: no status, no hit box, no numbers of a character.
// Not found on a game version = no outline. All by pattern. Needs Log, B, Grva, RbCall, g_gl_*, KbCollectHud. Included by ap_fx_game.h.
#ifndef N3_CC_BODY_OUTLINE_H
#define N3_CC_BODY_OUTLINE_H
enum { CCBO_WEAPON = 1, CCBO_YOU = 2, CCBO_BOSS = 4, CCBO_BOSSES = 4 };
static const int k_bo[6] = {0, CCBO_WEAPON, CCBO_YOU, CCBO_BOSS, CCBO_WEAPON | CCBO_BOSS, CCBO_YOU | CCBO_BOSS};  // the choices of the row, saved as numbers
static int g_bo_want, g_bo_was, g_bo_bound; static uint32_t g_bo_color[2]; static float g_bo_sharp = 2.f;  // whom; whom in the last frame; you, the boss
static uint32_t g_bo_id, g_bo_first, g_bo_own;  // the id; +35C, +360 of a weapon
static uint64_t (*g_bo_hand)(uint64_t table, uint32_t which);  // 3017AC
static int g_bo_said; static uint64_t g_bo_boss[CCBO_BOSSES];  // the bosses of the last frame

static void CcBoFind(void) {  // game thread, once
    const uint32_t ground = Grva(0x70FC22), own = Grva(0x6E675C), shine = Grva(0x7C3A4F); g_bo_bound = 2;
    if (!g_gl_bound) ApGlowFind();
    if (ground && g_gl_bound == 1) {
        memcpy(&g_bo_id, (const void*)(B + ground + 6), 4);
        const uint8_t* const w = (const uint8_t*)(B + own); const uint8_t* const s = (const uint8_t*)(B + shine);  // both found: g_gl_bound
        if (w[-20] == 0x8B && w[-19] == 0x93 && w[-10] == 0x8B && w[-9] == 0x93) { memcpy(&g_bo_first, w - 18, 4); memcpy(&g_bo_own, w - 8, 4); }  // mov edx, [rbx + 35C] .. [rbx + 360]
        if (g_bo_first >= 0x1000 || g_bo_own >= 0x1000) g_bo_own = 0;
        if (s[13] == 0x81 && s[14] == 0xE3) g_bo_hand = (uint64_t (*)(uint64_t, uint32_t))RbCall(s + 19);
        if (g_bo_id && g_bo_id < 0x10000 && g_bo_id != g_gl_id) g_bo_bound = 1;
    }
    Log("BODY OUTLINE: %s (glow %X, weapon +%X)", g_bo_bound != 1 ? "not found on this game version" : g_bo_own && g_bo_hand ? "ready" : "ready, but not for the weapon alone", g_bo_id, g_bo_own);
}
static void CcBoColor(uint32_t c, float* v) {  // 100 percent = twice the full colour, about as bright as the game's own glow of a weapon
    const float top = 2.f * (float)(c >> 24 & 127) / 100.f;
    for (int i = 0; i < 3; ++i) v[i] = top * (float)(c >> (16 - 8 * i) & 255) / 255.f;
    v[3] = g_bo_sharp;
}
static void CcBoFill(uint8_t* rec, const float* v) { memcpy(rec + 0x10, v, 16); memcpy(rec + 0x20, v, 16); memcpy(rec + 0x30, v, 16); }
static uint8_t* CcBoRec(uint64_t object) { const uint64_t x = object ? *(const uint64_t*)(uintptr_t)(object + 0x20) : 0; return x ? (uint8_t*)(uintptr_t)(x + g_gl_rec) : 0; }
static void CcBoOne(uint64_t me, int body, int weapon, const float* v) {  // one character in this frame; body = weapon = 0: all of ours goes
    uint8_t* const rec = CcBoRec(me); uint64_t hand[2] = {0, 0};
    if (rec && body && (!*(const uint32_t*)rec || *(const uint32_t*)rec == g_bo_id)) {
        const float slow = 1e9f; const uint32_t end = 1;  // +4 .. +F: it has only just begun, and that for ever; +40: once, +41: it does not go
        *(uint32_t*)(rec + 4) = 0; memcpy(rec + 8, &slow, 4); *(float*)(rec + 0xC) = 1.f; CcBoFill(rec, v); *(uint16_t*)(rec + 0x40) = (uint16_t)end; *(volatile uint32_t*)rec = g_bo_id;
    } else if (rec && !body && *(const uint32_t*)rec == g_bo_id) *(volatile uint32_t*)rec = 0;
    if (weapon && !body && g_bo_own && g_bo_hand) for (uint32_t i = 0; i < 2; ++i) hand[i] = g_bo_hand(me + g_gl_table, i);
    const uint8_t* const t = (const uint8_t*)(uintptr_t)(me + g_gl_table); const uint8_t* const tables[2] = {t + 0x20, *(const uint32_t*)(t + 0x9F6C) ? *(const uint8_t* const*)(t + 0x9F60) : 0};
    for (int k = 0; k < 2; ++k) for (int s = 0; tables[k] && s < APGL_SLOTS; ++s) {
        const uint64_t o = *(const uint64_t*)(tables[k] + 0x340u * (uint32_t)s + 0x10); if (!o) continue;
        uint8_t* const r = CcBoRec(o);
        if (g_bo_own) {
            uint32_t* const own = (uint32_t*)(uintptr_t)(o + g_bo_own); const int in = o == hand[0] || o == hand[1];
            if (in && !*own && !*(const uint32_t*)(uintptr_t)(o + g_bo_first)) *own = g_bo_id;
            else if (!in && *own == g_bo_id) *own = 0;
        }
        if (r && (body || weapon) && *(const uint32_t*)r == g_bo_id) CcBoFill(r, v);
    }
}
static void CcBoBosses(uint64_t me, int body, const float* v) {
    uint64_t now[CCBO_BOSSES] = {0}, old[CCBO_BOSSES]; const int n = KbCollectHud(now, CCBO_BOSSES, 0); memcpy(old, g_bo_boss, sizeof old); memcpy(g_bo_boss, now, sizeof now);
    for (int i = 0; i < n; ++i) if (now[i] != me) CcBoOne(now[i], body, 0, v);
    for (int i = 0; i < CCBO_BOSSES; ++i) { int here = 0; for (int k = 0; k < n; ++k) here |= now[k] == old[i]; if (old[i] && old[i] != me && !here) CcBoOne(old[i], 0, 0, v); }  // its bar is gone
}
static void CcBoTick(uint64_t me, int on) {  // game thread, every frame; on = 0: the mod is off
    const int want = on ? g_bo_want : 0; float v[2][4]; if (!want && !g_bo_was) return;
    if (!g_bo_bound) CcBoFind();
    if (g_bo_bound != 1) { g_bo_was = 0; return; }
    const uint32_t ms = GetTickCount(); CcBoColor(CcNow((volatile LONG*)&g_bo_color[0]), v[0]); CcBoColor(ColorNow(g_bo_color[1], ms), v[1]);
    __try {
        if (me && (want | g_bo_was) & (CCBO_WEAPON | CCBO_YOU)) CcBoOne(me, (want & CCBO_YOU) != 0, (want & CCBO_WEAPON) != 0, v[0]);
        if ((want | g_bo_was) & CCBO_BOSS) CcBoBosses(me, (want & CCBO_BOSS) != 0, v[1]);
        if (me || !(g_bo_was & (CCBO_WEAPON | CCBO_YOU))) g_bo_was = want;
        if (want && me && !g_bo_said) { g_bo_said = 1; Log("BODY OUTLINE: first time on"); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}  // between two areas: again in the next frame
}
static void CcBoLoad(const char* f) {
    static const ColorSlot s[2] = {COLOR_SLOT("Body", "YourColor", 1, 0), COLOR_SLOT("Body", "BossColor", 1, 0)}; static int was = -1;
    const int pick = (int)GetPrivateProfileIntA("Body", "Outline", 0, f); int wide = (int)GetPrivateProfileIntA("Body", "Thickness", 50, f);
    for (int i = 0; i < 2; ++i) { const uint32_t c = ColorRead(&s[i], f); g_bo_color[i] = c ? c : ColorPack(0, 0, 100); }  // the first choice is white
    wide = wide < 10 ? 10 : wide > 100 ? 100 : wide; g_bo_sharp = 100.f / (float)wide;  // rmSharp: 1 = a wide soft rim, 10 = a line
    g_bo_want = pick > 0 && pick < 6 ? k_bo[pick] : 0;
    if (g_bo_want != was && (g_bo_want || was > 0)) Log("BODY OUTLINE: %s%s%s%s", g_bo_want ? "on" : "off", g_bo_want & CCBO_WEAPON ? ", the weapon" : "", g_bo_want & CCBO_YOU ? ", the player" : "", g_bo_want & CCBO_BOSS ? ", the boss" : "");
    was = g_bo_want;
}
#endif
