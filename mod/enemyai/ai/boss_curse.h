// boss_curse.h - [Spawns] BossCurse (user 2026-12-31: "all boss adds should be cursed if the difficulty has one, so like Nioh's Journey for instance"): the bosses of field_boss.h carry the curse of the Journey you play, always.
// The game: a placement says who is cursed, bit 0x80 on the Enlightened One's Journey (3), 0x100 on Nioh's (4); none before. 198 of its 320 boss placements are. Ours come through the summon service and have no placement, so the game never asks.
// So its own function is called for them (2307BA4, the one it curses a standing enemy with, exe+EFB070): it finds out itself which curse belongs to the Journey and to a yokai or a human, sets everything that hangs on it (max Life, damage,
// the effects, the icon) from its own numbers and works the Life out anew with the share he had. No number of ours, and nothing is held against the game: a grapple or a burst takes the curse off for its time as everywhere.
// Only the boss: the companions of the game's own cursed bosses are not cursed either (555 of 561). Swapped bosses (boss_swap.h) keep the placement of the one before, but not always his curse (user 2026-12-31: "why isn't he cursed?", Nue on the bridge in Heian): some placements
// have no curse bit, and the game keeps a list of cursed enemies beaten before (6F8A28, asked in EFB070, 6F6487 and 6F8C44) and never curses those again; whoever comes back by FieldBossesReturn is one of them. So BcSwaps looks at every swapped boss who stands there
// and curses him if the game did not. 6F8C44 takes it off only while a body is made or dealt anew (a rest), and then he counts as new here too.
// Off: from his next coming on. The switch of the overhaul and co-op take the bosses away anyhow. Pure part: tests/ai/boss_curse_test.c.
#pragma once
#include <stdint.h>
enum { BC_DONE = 0xFF, BC_TRIES = 3 };
static int BcJourney(int j) { return j == 3 || j == 4; }   // as 6F6964
// one look at him: st 0 = he has just come (one look more, so that the game is through with him), then up to BC_TRIES times until it is on him. journey 0 = not read, ask again. Returns 1 = curse him now
static int BcStep(int on, int journey, int cursed, uint8_t* st) {
    if (*st == BC_DONE) return 0; if (!*st) { *st = 1; return 0; } if (!journey) return 0;
    if (cursed || !on || !BcJourney(journey) || *st > BC_TRIES) { *st = BC_DONE; return 0; }
    ++*st; return 1; }
#ifndef RX_PURE_ONLY   // g_bc_on: ai_master.h
static uint64_t (*g_bc_fn)(uint64_t, uint64_t, uint8_t, uint8_t); static int g_bc_bad;
static void BcInstall(void) {
    if (!AI_NEED("BOSS CURSE", AO_CURSE)) return; AiPat P[1]; memset(P, 0, sizeof P);
    P[0].p = "48 85 C9 0F 84 ?? ?? ?? ?? 48 8B C4 48 89 58 08 48 89 68 10 48 89 70 20 44 88 40 18 57 41 54 41 55 41 56 41 57 48 81 EC D0 00 00 00 48 8B B1 A0 03 00 00 45 8A E1"; AiFind(P, 1);
    uint32_t off = 0; if (P[0].hits == 1) memcpy(&off, P[0].at + 0x8E, 4);   // mov byte [status + cursed], 1: the same field secondwind.h reads
    if (P[0].hits != 1 || P[0].at[0x8C] != 0xC6 || P[0].at[0x8D] != 0x86 || off != OFF_CURSE + 0x4A || !Grva(0x47514D0)) { Log("BOSS CURSE: the game's curse was not found on this game version (%d times, field %X): added bosses come without", P[0].hits, off); return; }
    g_bc_fn = (uint64_t (*)(uint64_t, uint64_t, uint8_t, uint8_t))P[0].at; }
static __attribute__((noinline)) int BcWorld(void) { uint64_t mm = 0, ms = 0; __try { return GrRd64(Grva(0x47514D0), &mm) && mm && Rd64(mm + 8, &ms) && ms ? *(volatile uint8_t*)(ms + 0x10) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int BcCursed(uint64_t a) { uint64_t st = 0; __try { return Rd64(a + 0x3A0, &st) && st ? *(volatile uint8_t*)(st + OFF_CURSE + 0x4A) != 0 : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
static __attribute__((noinline)) int BcCall(uint64_t a) { __try { g_bc_fn(a, 0, 1, 0); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }   // the 1: work his Life out anew, which the game leaves to a placement otherwise. Nothing else asks for it
static void BcSee(uint8_t* st, uint64_t a, const char* kind, int no, const char* name) {
    if (!g_bc_fn || g_bc_bad > 2 || *st == BC_DONE) return; const int cu = BcCursed(a), j = BcWorld(); if (cu < 0 || !BcStep(g_bc_on, j, cu, st)) return;
    uint64_t c0 = 0, m0 = 0, c1 = 0, m1 = 0; ActorHp(a, &c0, &m0); const int ok = BcCall(a); if (!ok) { ++g_bc_bad; *st = BC_DONE; } ActorHp(a, &c1, &m1);
    Log("BOSS CURSE: %s BOSS %d %s %s (Journey %d): Life %llu of %llu -> %llu of %llu", kind, no, name, !ok ? "FAULT, left alone" : BcCursed(a) == 1 ? "is cursed" : "did not take it", j, (unsigned long long)c0, (unsigned long long)m0, (unsigned long long)c1, (unsigned long long)m1); }
// the swapped ones: only while ours stands there; not with the overhaul off, not in co-op
static struct { uint64_t a; uint8_t st; } g_bc_sw[BS_N];
static __attribute__((noinline)) void BcSwaps(void) {
    static ULONGLONG t; static int rest; const ULONGLONG now = GetTickCount64(); if (RestNew(&rest) || AiLoading()) { memset(g_bc_sw, 0, sizeof g_bc_sw); t = now; return; }
    if (now - t < 250) return; t = now; if (!g_bs_on || !g_am_state || AiSession()) return;
    for (int i = 0; i < BS_N; ++i) { const uint32_t by = g_bs[i].by; const uint64_t a = by ? BsMan(kBs[i].pid, by) : 0; if (a != g_bc_sw[i].a) { g_bc_sw[i].a = a; g_bc_sw[i].st = 0; } if (a) BcSee(&g_bc_sw[i].st, a, "SWAPPED", (int)kBs[i].pid, BsName(&kBs[i], by)); } }
#endif
