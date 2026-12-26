// cc_martial.h - [MartialArts]: one look for the effects of the player's martial arts, every weapon, Samurai and Ninja. By the move, not by a list of effects:
// a move of the game's action tables has a word that says which skill it is (common/move_names, as Attack Names and Combo Trials read it), and an effect
// the player starts while a move with a martial art's word runs belongs to it. The word is read anew for each effect, so the second and third action of
// one martial art count too (Severing Spin: 6334 gathers, 63DA cuts, both AC06). Kinds 1 and 2 of the name table (a martial art, and its variants); not a
// kick or a grapple, not kind 3 (deflect, flux, final blow, ninjutsu, soul cores), not a word without a name, no word: those keep what they had.
// Late ones: what the player starts within CCMA_LATE_MS after the move, and what a thing of the player's (a thrown weapon) starts within CCMA_THING_MS, as long as
// no other skill began. Slashes and shockwaves of the next, normal attack are never late ones.
// Order, while the row is on: a martial art goes before slash, shockwave, Arts colour and style glow, with colour, length, size and outline. What always
// stays with its own row or the game: ApFxMartial (ap_fx_calc.h). The place of the move is found by pattern (an_sites.h); not found = nothing is a martial art.
// Reads only. Included by ap_fx_game.h after ap_kp_color.h. Needs ActorCtrl (common/game_read.h).
#ifndef N3_CC_MARTIAL_H
#define N3_CC_MARTIAL_H
#include "../common/move_names/an_read.h"
#include "../common/move_names/an_name_calc.h"
enum { CCMA_LATE_MS = 400, CCMA_THING_MS = 3000, CCMA_SAID = 192 };
static AoOffs g_ma_offs; static volatile LONG g_ma_state, g_ma_on;  // 0 not tried, 1 found, 2 not on this game version, 3 searching; the group does something
static volatile LONG g_ma_at, g_ma_seen, g_ma_other;               // when the last martial art ran, one ever ran, another skill began since
static struct { uint32_t handle; } g_ma_run[64]; static volatile LONG g_ma_next;  // its last effects: the game can set one up again later (cc_look.h, CcLookDone)
static struct { volatile LONG id; const AoSkillName* s; } g_ma_say[CCMA_SAID]; static int g_ma_said;

static DWORD WINAPI CcMaSearch(void* p) {
    int n[ANS_N]; AoOffs o; (void)p; const int ok = AoFindOffsets(&o, n); if (ok) g_ma_offs = o;
    InterlockedExchange(&g_ma_state, ok ? 1 : 2); Log("MARTIAL ARTS, GUARDIAN SPIRIT: %s (%d %d)", ok ? "ready" : "the place of the move was not found on this game version, their effects stay as they are", n[ANS_SKILL], n[ANS_ROWID]);
    return 0;
}
static void CcMaFind(void) {  // once, not on the game's thread
    if (InterlockedCompareExchange(&g_ma_state, 3, 0)) return;
    HANDLE t = CreateThread(0, 0, CcMaSearch, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_ma_state, 2);
}
static const AoSkillName* CcMaIs(uint32_t word) {
    const AoSkillName* s = AoSkill(word); return s && (s->kind == AO_K_MA || s->kind == AO_K_TA) && strcmp(s->name, "Kick") && strcmp(s->name, "Grapple") ? s : 0;
}
static int CcMaWord(uint64_t me, uint32_t* word) {  // the skill word of the move that runs now; 0 = not readable
    const uint64_t ctrl = me && g_ma_state == 1 ? ActorCtrl((uintptr_t)me) : 0; *word = AO_ACT_NONE; if (!ctrl) return 0;
    __try {
        const uint8_t* p = *(uint8_t* volatile*)(uintptr_t)(ctrl + g_ma_offs.act); if ((uintptr_t)p < 0x10000) return 0;
        const uint8_t* r = *(uint8_t* volatile*)(p + g_ma_offs.row); if ((uintptr_t)r < 0x10000) return 0;
        *word = *(const volatile uint32_t*)(r + g_ma_offs.skill); return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void CcMaNote(uint32_t word, DWORD now) {
    if (CcMaIs(word)) { InterlockedExchange(&g_ma_at, (LONG)now); InterlockedExchange(&g_ma_other, 0); InterlockedExchange(&g_ma_seen, 1); } else if (!(word >> 31)) InterlockedExchange(&g_ma_other, 1);
}
// Is this effect of the player's (thing: started by an object of the player's) one of a martial art? Any game thread.
static int CcMaOf(uint32_t id, uint32_t handle, uint64_t me, int thing, DWORD now) {
    uint32_t word; if (!g_ma_on || !ApFxMartial(id)) return 0;
    for (int i = 0; i < 64 && handle; ++i) if (g_ma_run[i].handle == handle) return 1;
    if (!CcMaWord(me, &word)) return 0;
    const AoSkillName* const s = CcMaIs(word); CcMaNote(word, now);
    if (!s && (!(word >> 31) || !g_ma_seen || g_ma_other || ApFxSlash(id) || KpcIsWave(id) || now - (DWORD)g_ma_at > (DWORD)(thing ? CCMA_THING_MS : CCMA_LATE_MS))) return 0;
    if (handle) g_ma_run[(uint32_t)InterlockedIncrement(&g_ma_next) % 64].handle = handle;
    for (int i = 0; i < CCMA_SAID; ++i) { if (g_ma_say[i].id == (LONG)id) break; if (!InterlockedCompareExchange(&g_ma_say[i].id, (LONG)id, 0)) { g_ma_say[i].s = s; break; } }
    return 1;
}
static void CcMaTick(uint64_t me, DWORD now) {  // game thread, every frame: a move without an effect counts too
    uint32_t word; if (!g_ma_on) return;
    if (!me) { g_ma_seen = 0; return; }
    if (CcMaWord(me, &word)) CcMaNote(word, now);
    for (; g_ma_said < CCMA_SAID && g_ma_say[g_ma_said].id; ++g_ma_said) { const AoSkillName* const s = g_ma_say[g_ma_said].s; Log("MARTIAL ARTS: effect %ld, first with %s", g_ma_say[g_ma_said].id, s ? s->name : "the end of one"); }
}
#endif
