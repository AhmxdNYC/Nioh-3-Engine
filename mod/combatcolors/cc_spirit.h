// cc_spirit.h - [GuardianSpirit]: one look for the effects of the player's Guardian Spirit attack, the skill that uses the Spirit gauge, Samurai and Ninja. By the
// move, as cc_martial.h does it (same place, same reads), not by a list of effects. Not the spirit's body, not its glow at other times, not the burst counter.
// Which moves: the game's table of Guardian Spirits (file 62/686411EA.., 58 rows of 0x100) has the two attacks of each spirit at +40 and +44 as skill words, 56
// different ones; in the player's action table every action of such an attack has that word, the later ones of an attack too (17027, 17028 .. 17263).
// Whose effects:
//   the player's own, while such a move runs and CCMA_LATE_MS after it (no slash or shockwave then: those are the next attack's);
//   a thing the attack sends out (no weapon, kind 3): first seen in the move or CCMA_THING_MS after it, then for CCSP_KEEP_MS, also while the player attacks again;
//   the spirit itself: many of these attacks send it out, and its hits come from a character of its own on the player's team (Style Meter saw that). It is told
//     from a companion by this: it was not there when the attack began, and no other skill (a summoned yokai) began since. For CCSP_OUT_MS after the move.
// Seen in effect logs of real play: only the first kind (Eight-Handed Blade, 17 times: ApFxSpirit). The log says for each effect which kind it was, and what
// a companion or a move without the word started meanwhile, so that one try in the game shows what is missing.
// Reads only. Included by ap_fx_game.h after cc_martial.h.
#ifndef N3_CC_SPIRIT_H
#define N3_CC_SPIRIT_H
static const uint16_t k_sp_words[] = {  // sorted
    0x04C6, 0x096F, 0x0BE1, 0x0CB8, 0x1051, 0x1CFA, 0x1D35, 0x233F, 0x286B, 0x2DE3, 0x3488, 0x3A09, 0x3A12, 0x4346,
    0x4625, 0x496C, 0x4DA8, 0x4F42, 0x6498, 0x64F5, 0x6C60, 0x6FD1, 0x743E, 0x76AC, 0x7F21, 0x801A, 0x8252, 0x8460,
    0x86BA, 0x885E, 0x88CB, 0x8973, 0x8A52, 0x948B, 0x96DE, 0x9A7C, 0xA76C, 0xA9E9, 0xB05D, 0xB522, 0xBC3B, 0xBE8E,
    0xC144, 0xC227, 0xC247, 0xC5D0, 0xC8F0, 0xCA3D, 0xD59D, 0xDD21, 0xDDDE, 0xE615, 0xEC6F, 0xF531, 0xFC53, 0xFE45,
};
enum { CCSP_OUT_MS = 8000, CCSP_KEEP_MS = 15000, CCSP_SAID = 256, CCSP_THINGS = 16, CCSP_WAS = 64 };
enum { CCSP_YOU, CCSP_WEAPON, CCSP_THING, CCSP_ITSELF, CCSP_NOT_NEW, CCSP_NOT_MOVE };  // from CCSP_NOT_NEW on: left as it is
static const char* const k_sp_how[] = {"by you", "by your weapon", "by a thing the attack sent out", "by the spirit itself", "by a companion who was there before: left as it is", "by you outside of such an attack: left as it is"};
static volatile LONG g_sp_on, g_sp_at, g_sp_seen, g_sp_other, g_sp_word;  // the group does something; when the last attack ran, one ever ran, another skill began since, its word
static struct { uint32_t handle; } g_sp_run[64]; static volatile LONG g_sp_next;        // its last effects, as g_ma_run
static struct { uint64_t obj; uint32_t id; DWORD at; } g_sp_out[CCSP_THINGS]; static volatile LONG g_sp_outN;  // what the attack sent out, the spirit too
static uint64_t g_sp_was[CCSP_WAS]; static volatile LONG g_sp_wasN = -1;                // companions as the attack began, -1 = not known
static struct { volatile LONG key; uint32_t word; } g_sp_say[CCSP_SAID]; static int g_sp_said, g_sp_running;

static int CcSpIs(uint32_t word) {
    int lo = 0, hi = (int)(sizeof k_sp_words / sizeof k_sp_words[0]) - 1; if (word >> 31) return 0;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (k_sp_words[m] == (uint16_t)word) return 1; if (k_sp_words[m] < (uint16_t)word) lo = m + 1; else hi = m - 1; }
    return 0;
}
static int CcSpBody(uint32_t id) { return id / 1000 == 170; }  // the light on the body: ten at once, they would take the outlines of the blows (CCOL_MOST)
static void CcSpNote(uint32_t word, DWORD now) {
    if (CcSpIs(word)) { InterlockedExchange(&g_sp_word, (LONG)word); InterlockedExchange(&g_sp_at, (LONG)now); InterlockedExchange(&g_sp_other, 0); InterlockedExchange(&g_sp_seen, 1); } else if (!(word >> 31)) InterlockedExchange(&g_sp_other, 1);
}
static int CcSpTeam(uint64_t actor) { uint64_t c = 0; int32_t t = -1; __try { c = *(const volatile uint64_t*)(uintptr_t)(actor + 0xB0); if (c > 0x10000) t = *(const volatile int32_t*)(uintptr_t)(c + 0x10); } __except (EXCEPTION_EXECUTE_HANDLER) { t = -1; } return t; }  // as common/boss_spawn.h TeamPtr
static uint32_t CcSpId(uint64_t obj) { __try { return *(const volatile uint32_t*)(uintptr_t)(obj + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int CcSpKnown(uint64_t obj, DWORD now, DWORD keep) {
    const uint32_t id = CcSpId(obj); for (int i = 0; i < CCSP_THINGS; ++i) if (g_sp_out[i].obj == obj && g_sp_out[i].id == id && now - g_sp_out[i].at <= keep) return 1;
    return 0;
}
static void CcSpKeep(uint64_t obj, DWORD now) { const uint32_t i = (uint32_t)InterlockedIncrement(&g_sp_outN) % CCSP_THINGS; g_sp_out[i].obj = 0; g_sp_out[i].id = CcSpId(obj); g_sp_out[i].at = now; g_sp_out[i].obj = obj; }
static int CcSpWasThere(uint64_t c) { for (int i = 0; i < g_sp_wasN; ++i) if (g_sp_was[i] == c) return 1; return g_sp_wasN < 0; }
static void CcSpSay(uint32_t id, int how) {
    const LONG key = (LONG)(id * 8u + (uint32_t)how + 1u); for (int i = 0; i < CCSP_SAID; ++i) { if (g_sp_say[i].key == key) return; if (!g_sp_say[i].key) { g_sp_say[i].word = (uint32_t)g_sp_word; if (!InterlockedCompareExchange(&g_sp_say[i].key, key, 0)) return; } }
}
static int CcSpWhose(uint32_t id, uint64_t me, uint64_t owner, int kind, uint64_t master, int mine, DWORD now) {  // CCSP_ + 1, 0 = not of the attack
    uint32_t word; if (!CcMaWord(me, &word)) return 0;
    CcSpNote(word, now); const int runs = CcSpIs(word); const DWORD ago = now - (DWORD)g_sp_at;
    if (mine) {
        const int body = owner == me; if (!ApFxSpirit(id, 0)) return 0;
        if (!body && kind != 3 && g_sp_seen && CcSpKnown(owner, now, CCSP_KEEP_MS)) return CCSP_THING + 1;
        if (runs || (g_sp_seen && (word >> 31) && !g_sp_other && !ApFxSlash(id) && !KpcIsWave(id) && ago <= (DWORD)(body || kind == 3 ? CCMA_LATE_MS : CCMA_THING_MS))) {
            if (!body && kind != 3) CcSpKeep(owner, now);
            return (body ? CCSP_YOU : kind == 3 ? CCSP_WEAPON : CCSP_THING) + 1;
        }
        if (CcSpBody(id)) CcSpSay(id, CCSP_NOT_MOVE);
        return 0;
    }
    const uint64_t c = kind == 0 ? owner : master; if (!c || c == me || !g_sp_seen || ago > CCSP_OUT_MS || !ApFxSpirit(id, 1) || CcSpTeam(c) < 0 || CcSpTeam(c) != CcSpTeam(me)) return 0;
    if (CcSpKnown(c, now, 0xFFFFFFFFu)) return CCSP_ITSELF + 1;
    if (CcSpWasThere(c)) { CcSpSay(id, CCSP_NOT_NEW); return 0; }
    if (g_sp_other) return 0;
    CcSpKeep(c, now); return CCSP_ITSELF + 1;
}
// Is this effect one of the player's Guardian Spirit attack? Any game thread, inside the caller's __try.
static int CcSpOf(uint32_t id, uint32_t handle, uint64_t me, uint64_t owner, int kind, uint64_t master, int mine, DWORD now) {
    if (!g_sp_on || !owner || !me || !ApFxSpirit(id, 1)) return 0;
    for (int i = 0; i < 64 && handle; ++i) if (g_sp_run[i].handle == handle) return 1;
    const int how = CcSpWhose(id, me, owner, kind, master, mine, now); if (!how) return 0;
    if (handle) g_sp_run[(uint32_t)InterlockedIncrement(&g_sp_next) % 64].handle = handle;
    CcSpSay(id, how - 1); return 1;
}
static void CcSpCompanions(uint64_t me) {  // the attack begins: who is on the player's side already. The spirit of the attack before may still be there, it stays known
    uint64_t all[1024]; const int n = Actors(all, 1024), team = CcSpTeam(me); int k = 0; InterlockedExchange(&g_sp_wasN, -1); if (n <= 0 || team < 0) return;
    for (int i = 0; i < n; ++i) if (all[i] != me && CcSpTeam(all[i]) == team) { if (k == CCSP_WAS) return; g_sp_was[k++] = all[i]; }
    InterlockedExchange(&g_sp_wasN, k);
}
static void CcSpTick(uint64_t me, DWORD now) {  // game thread, every frame
    uint32_t word; if (!g_sp_on) return;
    if (!me) { g_sp_seen = 0; g_sp_running = 0; g_sp_wasN = -1; memset(g_sp_out, 0, sizeof g_sp_out); return; }
    if (CcMaWord(me, &word)) { CcSpNote(word, now); const int runs = CcSpIs(word); if (runs && !g_sp_running) CcSpCompanions(me); g_sp_running = runs; }
    for (; g_sp_said < CCSP_SAID && g_sp_say[g_sp_said].key; ++g_sp_said) {
        const uint32_t key = (uint32_t)g_sp_say[g_sp_said].key - 1u; const AoSkillName* const s = AoSkill(g_sp_say[g_sp_said].word);
        Log("GUARDIAN SPIRIT: effect %u, %s, first with %s", key / 8u, k_sp_how[key % 8u], s ? s->name : "none yet");
    }
}
#endif
