// boss_curse.h - [Spawns] BossCurse (user 2026-12-31: "all boss adds should be cursed if the difficulty has one, so like Nioh's Journey for instance"): the bosses of field_boss.h carry the curse of the Journey you play, always.
// The game: a placement says who is cursed, bit 0x80 on the Enlightened One's Journey (3), 0x100 on Nioh's (4); none before. 198 of its 320 boss placements are. Ours come through the summon service and have no placement, so the game never asks.
// So its own function is called for them (2307BA4, the one it curses a standing enemy with, exe+EFB070): it finds out itself which curse belongs to the Journey and to a yokai or a human, sets everything that hangs on it (max Life, damage,
// the effects, the icon) from its own numbers and works the Life out anew with the share he had. No number of ours, and nothing is held against the game: a grapple or a burst takes the curse off for its time as everywhere.
// Only the boss: the companions of the game's own cursed bosses are not cursed either (555 of 561). Swapped bosses (boss_swap.h) keep the placement of the one before, but not always his curse (user 2026-12-31: "why isn't he cursed?", Nue on the bridge in Heian): some placements
// have no curse bit, and the game keeps a list of cursed enemies beaten before (6F8A28, asked in EFB070, 6F6487 and 6F8C44) and never curses those again; whoever comes back by FieldBossesReturn is one of them. So BcSwaps looks at every swapped boss who stands there
// and curses him if the game did not. 6F8C44 takes it off while a body is made or dealt anew (a rest), and then he counts as new here too.
// But whoever is on that list also gets a mark on his man in the list of placements (+122), and while it stands the game takes the curse off again with every tick (320A68 / 1B5E5AE): Nue had the Life of a cursed one and nothing else (user 2027-01-01,
// read in his running game: mark 1, curse 0, Life x1.30). So the mark goes first. It lives in memory only and the game sets it anew with the next body; the list of the save is neither read nor written here. A curse that goes while there is no mark
// (a grapple, a burst) is the game's own business and comes back by itself. Giving it twice adds nothing: the function takes the greater of what he has and what the Journey gives.
// What the log says is looked up 2 and 10 seconds later, not at the moment it is given.
// Off: from his next coming on. The switch of the overhaul and co-op take the bosses away anyhow. Pure part: tests/ai/boss_curse_test.c.
#pragma once
#include <stdint.h>
enum { BC_DONE = 0xFF, BC_TRIES = 3, BC_BARS = 20 };
static int BcJourney(int j) { return j == 3 || j == 4; }   // as 6F6964
// one look at him: st 0 = he has just come (one look more, so that the game is through with him), then up to BC_TRIES times until it is on him. journey 0 = not read, ask again. Returns 1 = curse him now
static int BcStep(int on, int journey, int cursed, uint8_t* st) {
    if (*st == BC_DONE) return 0; if (!*st) { *st = 1; return 0; } if (!journey) return 0;
    if (cursed || !on || !BcJourney(journey) || *st > BC_TRIES) { *st = BC_DONE; return 0; }
    ++*st; return 1; }
// the game's mark "not him again" was on him and is off now: may he be asked for once more? bars = how often that was with this body
static int BcAgain(int cursed, uint8_t* st, uint8_t* bars) { if (*bars >= BC_BARS) return 0; ++*bars; if (!cursed && *st == BC_DONE) *st = 1; return 1; }
static int BcDue(uint32_t ms, int told) { return (told == 0 && ms >= 2000) || (told == 1 && ms >= 10000); }   // the two later looks
#ifndef RX_PURE_ONLY   // g_bc_on: ai_master.h
static uint64_t (*g_bc_fn)(uint64_t, uint64_t, uint8_t, uint8_t); static int g_bc_bad; static uint32_t g_bc_bar;   // where the mark stands, 0 = not found
static void BcInstall(void) {
    if (!AI_NEED("BOSS CURSE", AO_CURSE)) return; AiPat P[1]; memset(P, 0, sizeof P);
    P[0].p = "48 85 C9 0F 84 ?? ?? ?? ?? 48 8B C4 48 89 58 08 48 89 68 10 48 89 70 20 44 88 40 18 57 41 54 41 55 41 56 41 57 48 81 EC D0 00 00 00 48 8B B1 A0 03 00 00 45 8A E1"; AiFind(P, 1);
    uint32_t off = 0; if (P[0].hits == 1) memcpy(&off, P[0].at + 0x8E, 4);   // mov byte [status + cursed], 1: the same field secondwind.h reads
    if (P[0].hits != 1 || P[0].at[0x8C] != 0xC6 || P[0].at[0x8D] != 0x86 || off != OFF_CURSE + 0x4A || !Grva(0x47514D0)) { Log("BOSS CURSE: the game's curse was not found on this game version (%d times, field %X): added bosses come without", P[0].hits, off); return; }
    g_bc_fn = (uint64_t (*)(uint64_t, uint64_t, uint8_t, uint8_t))P[0].at;
    AiPat Q[1]; memset(Q, 0, sizeof Q); Q[0].p = "80 B8 ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? 48 8B 83 A0 03 00 00 C6 80 ?? ?? ?? ?? 00"; AiFind(Q, 1); uint32_t fl = 0; if (Q[0].hits == 1) { memcpy(&off, Q[0].at + 2, 4); memcpy(&fl, Q[0].at + 22, 4); }
    if (Q[0].hits == 1 && fl == OFF_CURSE + 0x4A && off > 0x118 && off < 0x160) g_bc_bar = off; else Log("BOSS CURSE: the mark of those beaten before was not found (%d times): a swapped boss who was beaten once may lose the curse", Q[0].hits); }
static __attribute__((noinline)) int BcWorld(void) { uint64_t mm = 0, ms = 0; __try { return GrRd64(Grva(0x47514D0), &mm) && mm && Rd64(mm + 8, &ms) && ms ? *(volatile uint8_t*)(ms + 0x10) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int BcCursed(uint64_t a) { uint64_t st = 0; __try { return Rd64(a + 0x3A0, &st) && st ? *(volatile uint8_t*)(st + OFF_CURSE + 0x4A) != 0 : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
static __attribute__((noinline)) int BcCall(uint64_t a) { __try { g_bc_fn(a, 0, 1, 0); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }   // the 1: work his Life out anew, which the game leaves to a placement otherwise. Nothing else asks for it
static __attribute__((noinline)) int BcUnbar(uint64_t w, uint32_t pid) {   // 1 = the mark was there and is off
    if (!g_bc_bar) return 0; __try { if (*(volatile uint32_t*)(w + 0x20) != pid || !*(volatile uint8_t*)(w + g_bc_bar)) return 0; *(volatile uint8_t*)(w + g_bc_bar) = 0; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
// everybody who was to be cursed, looked at again later: this is what the log has to say about him
static struct { uint64_t a; uint32_t h; ULONGLONG t; uint8_t told, had, lines; int no; const char *kind, *name; } g_bc_fu[12];
static void BcNote(uint64_t a, const char* kind, int no, const char* name) {
    int k = -1; for (int i = 0; i < 12; ++i) { if (g_bc_fu[i].a == a && g_bc_fu[i].no == no) return; if (k < 0 && !g_bc_fu[i].a) k = i; } uint32_t h = 0; if (k < 0 || !RxRd32(a + 4, &h)) return;
    memset(&g_bc_fu[k], 0, sizeof g_bc_fu[k]); g_bc_fu[k].a = a; g_bc_fu[k].h = h; g_bc_fu[k].t = GetTickCount64(); g_bc_fu[k].had = 1; g_bc_fu[k].no = no; g_bc_fu[k].kind = kind; g_bc_fu[k].name = name; }
static void BcLater(ULONGLONG now) {
    for (int i = 0; i < 12; ++i) { __typeof__(g_bc_fu[0])* f = &g_bc_fu[i]; if (!f->a) continue; uint32_t h = 0; uint64_t c = 0, m = 0; if (!RxRd32(f->a + 4, &h) || h != f->h || !ActorHp(f->a, &c, &m) || !c) { f->a = 0; continue; }
        const int cu = BcCursed(f->a) == 1, due = BcDue((uint32_t)(now - f->t), f->told); if (!due && (f->told < 2 || cu == f->had || f->lines >= 6)) continue;
        Log("BOSS CURSE: %s BOSS %d %s after %.1f s: %s, Life %llu of %llu", f->kind, f->no, f->name, (double)(now - f->t) / 1000.0, cu ? due ? "still cursed" : "cursed again" : "has LOST the curse", (unsigned long long)c, (unsigned long long)m); f->had = (uint8_t)cu; if (due) ++f->told; else ++f->lines; } }
static void BcSee(uint8_t* st, uint64_t a, const char* kind, int no, const char* name) {
    if (!g_bc_fn || g_bc_bad > 2 || *st == BC_DONE) return; const int cu = BcCursed(a), j = BcWorld(); if (cu < 0) return; if (!BcStep(g_bc_on, j, cu, st)) { if (cu && *st == BC_DONE) BcNote(a, kind, no, name); return; }
    uint64_t c0 = 0, m0 = 0, c1 = 0, m1 = 0; ActorHp(a, &c0, &m0); const int ok = BcCall(a); if (!ok) { ++g_bc_bad; *st = BC_DONE; } ActorHp(a, &c1, &m1);
    Log("BOSS CURSE: %s BOSS %d %s %s (Journey %d): Life %llu of %llu -> %llu of %llu", kind, no, name, !ok ? "FAULT, left alone" : BcCursed(a) == 1 ? "is given the curse" : "did not take it", j, (unsigned long long)c0, (unsigned long long)m0, (unsigned long long)c1, (unsigned long long)m1); if (ok) BcNote(a, kind, no, name); }
// the swapped ones: only while ours stands there; not with the overhaul off, not in co-op
static struct { uint64_t a; uint8_t st, bars; } g_bc_sw[BS_N];
static __attribute__((noinline)) void BcSwaps(void) {
    static ULONGLONG t; static int rest; const ULONGLONG now = GetTickCount64(); if (RestNew(&rest) || AiLoading()) { memset(g_bc_sw, 0, sizeof g_bc_sw); memset(g_bc_fu, 0, sizeof g_bc_fu); t = now; return; }
    if (now - t < 250) return; t = now; BcLater(now); if (!g_bs_on || !g_am_state || AiSession()) return; const int may = g_bc_fn && g_bc_bad <= 2 && g_bc_on && BcJourney(BcWorld());
    for (int i = 0; i < BS_N; ++i) { const uint32_t by = g_bs[i].by; const uint64_t a = by ? BsMan(kBs[i].pid, by) : 0; if (a != g_bc_sw[i].a) { memset(&g_bc_sw[i], 0, sizeof g_bc_sw[i]); g_bc_sw[i].a = a; } if (!a) continue;
        if (may && g_bc_sw[i].bars < BC_BARS && BcUnbar(g_bs_w[i], kBs[i].pid) && BcAgain(BcCursed(a) != 0, &g_bc_sw[i].st, &g_bc_sw[i].bars)) Log("BOSS CURSE: SWAPPED BOSS %u %s was beaten cursed before, the game would take it off him: its mark is off", kBs[i].pid, BsName(&kBs[i], by));
        BcSee(&g_bc_sw[i].st, a, "SWAPPED", (int)kBs[i].pid, BsName(&kBs[i], by)); } }
#endif
