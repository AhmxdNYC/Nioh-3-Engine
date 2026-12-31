// second_press_glow.h - the light around the yokai while the window of the second press is open (soulcores.cpp only, forms_second_press.inc asks).
// The game's own rim light. Every model (a character, each piece it wears) has a glow record at +A0 of its holder [object + 20]: +0 id (0 = no light),
// +4 time, +8 / +C seconds to come and go, +10 colour now, +20 at the start, +30 when full, +40 "comes and goes once". The game moves it each frame
// and hands the colour to the material as rim light. So it sits on the edge of the body, whatever its size, and hides nothing.
// We give the yokai's empty record an id the game uses for things on the ground, with our colour, every tick; id 0 again ends it at once.
// A record that already has a light of the game's own keeps its id: only its colours are ours for that time, and go back after it.
// Combat Colors ([Body]) uses the same record of the player, his weapon and the enemies with a boss bar: never of this yokai. No link between the two.
// Nothing is hooked. Both places by pattern (common/gamerva.h); not found = no light, the window works without it.
static struct { int bound; uint32_t id, rec, table; uint64_t chr, holder; int foreign; uint32_t was; float game[12]; } g_spg;

static int SpgFind(void) {
    if (g_spg.bound) return g_spg.bound == 1;
    const uint32_t ground = Grva(0x70FC22), rec = Grva(0x6E675C), on = Grva(0x7C3A4F); g_spg.bound = 2;
    if (ground && rec && on) {
        memcpy(&g_spg.id, (const void*)(B + ground + 6), 4); memcpy(&g_spg.rec, (const void*)(B + rec + 3), 4); memcpy(&g_spg.table, (const void*)(B + on + 5), 4);
        if (g_spg.id && g_spg.id < 0x10000 && g_spg.rec < 0x1000 && g_spg.table < 0x10000) g_spg.bound = 1;
    }
    ScFileLog("SECONDPRESS: the light around the yokai is %s (id %X, record +%X)", g_spg.bound == 1 ? "ready" : "not found on this game version", g_spg.id, g_spg.rec);
    return g_spg.bound == 1;
}
static uint8_t* SpgRec(uint64_t object, uint64_t* holder) {
    const uint64_t x = object ? *(const uint64_t*)(uintptr_t)(object + 0x20) : 0; if (holder) *holder = x;
    return x ? (uint8_t*)(uintptr_t)(x + g_spg.rec) : 0;
}
static void SpgFill(uint8_t* r, const float* v) { memcpy(r + 0x10, v, 16); memcpy(r + 0x20, v, 16); memcpy(r + 0x30, v, 16); }
static __attribute__((noinline)) int SpgPut(uint64_t chr, const float* v) {
    int done = 0;
    __try {
        uint64_t holder = 0; uint8_t* const r = SpgRec(chr, &holder);
        if (r) {
            const uint32_t now = *(const uint32_t*)r;
            if (g_spg.chr != chr || g_spg.holder != holder) {
                g_spg.chr = chr; g_spg.holder = holder; g_spg.foreign = now && now != g_spg.id; g_spg.was = now; memcpy(g_spg.game, r + 0x10, sizeof g_spg.game);
            }
            if (g_spg.foreign && now == g_spg.was) { SpgFill(r, v); done = 2; }
            else if (!now || now == g_spg.id) {
                const float slow = 1e9f; g_spg.foreign = 0;  // it has only just begun, and that for ever; +40 once, +41 it does not go
                *(uint32_t*)(r + 4) = 0; memcpy(r + 8, &slow, 4); *(float*)(r + 0xC) = 1.f; SpgFill(r, v); *(uint16_t*)(r + 0x40) = 1; *(volatile uint32_t*)r = g_spg.id;
                done = 1;
                // what it wears or holds takes over the id of the character with the game's colours: ours there too
                const uint8_t* const t = (const uint8_t*)(uintptr_t)(chr + g_spg.table); const uint8_t* const tables[2] = {t + 0x20, *(const uint32_t*)(t + 0x9F6C) ? *(const uint8_t* const*)(t + 0x9F60) : 0};
                for (int k = 0; k < 2; ++k) for (uint32_t s = 0; tables[k] && s < 0x31; ++s) {
                    uint8_t* const p = SpgRec(*(const uint64_t*)(tables[k] + 0x340u * s + 0x10), 0);
                    if (p && *(const uint32_t*)p == g_spg.id) SpgFill(p, v);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return done;
}
static __attribute__((noinline)) void SpgOff(void) {
    __try {
        uint64_t holder = 0; uint8_t* const r = SpgRec(g_spg.chr, &holder);
        if (r && holder == g_spg.holder) {
            const uint32_t now = *(const uint32_t*)r;
            if (g_spg.foreign) { if (now == g_spg.was) memcpy(r + 0x10, g_spg.game, sizeof g_spg.game); }
            else if (now == g_spg.id) *(volatile uint32_t*)r = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
int ScGlowPut(uint64_t chr, const float* v) { return chr && SpgFind() ? SpgPut(chr, v) : 0; }  // game thread
void ScGlowOff(int present) {
    if (!g_spg.chr) return;
    if (present) SpgOff();
    g_spg.chr = 0; g_spg.holder = 0;
}
