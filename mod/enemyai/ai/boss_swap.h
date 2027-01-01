// boss_swap.h - [Spawns] BossSwaps: other bosses at 23 places of the game: 9 in the open field, 6 beside the way of main missions (user 2026-12-28) and 8 rows in the wave fights of A Sinister End (user 2026-12-29). On as shipped; 0 = the game's own.
// The same way as jailer.h: the row of the placement (+4 character, +64 / +68 its start actions) and the man in the list of placements (+28 character) are changed while nobody stands there; the game loads and builds him itself,
// the placement id and all that hangs on it stay. His AI, HP and Ki are his own, nothing is changed there. Put back when the row goes off, the overhaul goes off or somebody else plays with you.
// Who comes: the pick, if this account owns his DLC and the game knows him; else the stand-in; else the game's own boss stays. dlc: 1 = DLC 1, 2 = DLC 2, 0 = base game. It stands here because dlc_chars_gen.h
// does not know Shuten Doji, the Feathered and the Boarhead Demon and Shishido (DLC 2), and calls Yatsu-no-Kami "either". Every start action becomes 0: none of the first 15 is one the new boss uses anywhere in the game, and in a wave he then simply stands there.
// A Sinister End: its script asks for a wave fight and waits until that fight is cleared or the placement is no longer alive, never for a character, so the doors, seals and talks go on with whoever stands there. Left as they are: the gate
// fight with Gozuki and Mezuki (user), Death Veil, Hiruko and Kunimatsu (scenes, phases and the end of the story hang on them).
#pragma once
#include <stdint.h>
// field: 1 = open field, 0 = beside the way of a main mission, BS_WAVE = one of a wave fight: created by it, so no mark on the map and no place of boss_limit.h; in his own wave nobody of ours comes (BsInWave)
#define BS_WAVE 2
typedef struct { uint32_t pid, was, now, alt; uint8_t dlc, field; const char *where, *swas, *snow, *salt; } BsRow;
#define BS_N 23
static const BsRow kBs[BS_N] = {   // sorted by placement
    {48926, 816820, 210803, 83953, 1, 1, "Sengoku part 3", "Kamaitachi", "Giant Toad", "Hino-enma"},
    {52214, 492278, 358668, 392871, 2, 1, "Sengoku part 4", "Mezuki", "Yatsu-no-Kami", "Nuribotoke"},
    {52245, 665148, 747770, 894462, 2, 1, "Sengoku part 4", "Gozuki", "Shuten Doji", "Ibaraki Doji"},
    {74751, 488671, 1668, 451004, 2, 0, "Crucible Manifested", "Enenra", "Boarhead Demon", "Ryomen Sukuna"},
    {155072, 264763, 311642, 947280, 2, 1, "Heian part 2", "Onryoki", "Nue", "Jakotsu-baba"},   // on a bridge: Tatarimokke dived off it (user 2026-12-30), he stands at place 8 of field_boss.h now; the two beside Nue: kBsMate below
    {572806, 947280, 894462, 894462, 0, 2, "A Sinister End, seal of fire", "Jakotsu-baba", "Ibaraki Doji", "Ibaraki Doji"},             // 1st Journey
    {574585, 264763, 14625, 14625, 0, 2, "A Sinister End, white hall", "Onryoki", "Bloodedge Demon", "Bloodedge Demon"},                // 2nd Journey on, together with the next
    {575072, 488671, 765992, 765992, 0, 2, "A Sinister End, white hall", "Enenra", "Demon of Envy", "Demon of Envy"},
    {575149, 947280, 894462, 894462, 0, 2, "A Sinister End, seal of fire", "Jakotsu-baba", "Ibaraki Doji", "Ibaraki Doji"},             // 2nd Journey on
    {576933, 829576, 83953, 83953, 0, 2, "A Sinister End, white hall", "Kasha", "Hino-enma", "Hino-enma"},
    {577003, 816820, 114325, 371449, 2, 2, "A Sinister End, seal of needles", "Kamaitachi", "Tatarimokke", "Otoroshi"},                 // 2nd Journey on
    {577977, 96976, 138854, 0, 2, 2, "A Sinister End, seal of ice", "Joro-gumo", "Tsuchigumo", ""},                                     // 2nd Journey on; the game's six Spiders stay
    {579330, 27230, 765992, 765992, 0, 2, "A Sinister End, white hall", "Nuribotoke", "Demon of Envy", "Demon of Envy"},                // 1st Journey
    {595179, 264763, 953107, 392871, 2, 0, "Dark Roots", "Onryoki", "Feathered Demon", "Nuribotoke"},
    {4013495, 665148, 894462, 894462, 0, 1, "Bakumatsu part 1", "Gozuki", "Ibaraki Doji", "Ibaraki Doji"},
    {4022765, 96976, 1668, 451004, 2, 1, "Bakumatsu part 2", "Joro-gumo", "Boarhead Demon", "Ryomen Sukuna"},
    {4032077, 492278, 953107, 269750, 2, 1, "Bakumatsu part 3", "Mezuki", "Feathered Demon", "Great Tengu"},
    {4043625, 816820, 210803, 451004, 1, 1, "Bakumatsu part 4", "Kamaitachi", "Giant Toad", "Ryomen Sukuna"},
    {4071605, 51699, 344466, 586715, 1, 0, "Kiyomizu Defiled", "Hijikata Toshizo", "Sagebari Kinsaku", "Tomoe Gozen"},
    {4096649, 264763, 358668, 492278, 2, 0, "Scion of the Gods", "Onryoki", "Yatsu-no-Kami", "Mezuki"},
    {8022607, 392871, 747770, 269750, 2, 1, "Edo (Keian) part 2", "Nuribotoke", "Shuten Doji", "Great Tengu"},
    {8058636, 253407, 966721, 512653, 2, 0, "The Hollow Schoolhouse", "Ooka Genzaburo", "Shishido Kagetoshi", "Ito Ittosai"},
    {9088577, 627214, 311748, 0, 2, 0, "A Hell Deeper than the Abyss", "Beatrice", "Tachibana Muneshige", ""},   // a place of DLC 2: no stand-in needed
};
// Those the game itself put beside a swapped boss. Nue on the bridge in Heian: Onryoki's two Dwellers (CH02_WORLD_HEIAN02_01_02 and _03) stand 4 and 5 m from his place, nothing hangs on them; while Nue stands there they are two Oni-bi of thunder and nobody
// else of ours comes (user 2027-01-01: "should only have two adds and easy ones like maybe two thunder oni bs"). 877853 = the Oni-bi of lightning: its codex entry is Thunderstorm Oni-bi (B237) and its element 2, as the DLC's wave "SORANAKI_HARD_THUNDER"
// has it; 939474 is fire, 143228 water, 578081 wind. Flying Bolt (663148) is no Oni-bi at all but a bolt of cloth (CE_ITTANMOMEN). of, as = only while this boss stands there as him
typedef struct { BsRow r; uint32_t of, as; } BsMate;
#define BSM_N 2
static const BsMate kBsMate[BSM_N] = {
    {{152243, 929389, 877853, 0, 0, 1, "Heian part 2, beside Nue", "Dweller", "Thunder Oni-bi", ""}, 155072, 311642},
    {{157416, 929389, 877853, 0, 0, 1, "Heian part 2, beside Nue", "Dweller", "Thunder Oni-bi", ""}, 155072, 311642},
};
typedef struct { uint32_t pid; int fight, wave; } BsWv;   // which wave of which fight (crucible_gen.h)
#define BSW_N 8
static const BsWv kBsW[BSW_N] = {{572806, 63339, 6}, {574585, 32468, 2}, {575072, 32468, 2}, {575149, 63339, 6}, {576933, 32468, 1}, {577003, 16889, 4}, {577977, 24284, 5}, {579330, 32468, 2}};
enum { BS_WHY_PICK, BS_WHY_DLC, BS_WHY_GONE, BS_WHY_NONE, BS_WHY_OFF, BS_WHY_WAIT };
static const char* const kBsWhy[] = {"", ": his DLC is not owned, so the stand-in", ": this game has no such character, so the stand-in", ": neither is there, the game's own stays", ": the game's own again", ""};
static int BsFind(uint32_t pid) { int a = 0, b = BS_N - 1; while (a <= b) { const int m = (a + b) / 2; if (kBs[m].pid == pid) return m; if (kBs[m].pid < pid) a = m + 1; else b = m - 1; } return -1; }
// owned: bit 0 = DLC 1, bit 1 = DLC 2, only what is certain. hasNow / hasAlt: 1 the game knows him, 0 not, -1 cannot tell yet (then nothing is touched)
static uint32_t BsWant(const BsRow* r, int on, uint32_t owned, int hasNow, int hasAlt, int* why) {
    if (!on) { *why = BS_WHY_OFF; return r->was; } if (hasNow < 0 || hasAlt < 0) { *why = BS_WHY_WAIT; return 0; }
    const int may = !r->dlc || (owned & r->dlc); if (may && hasNow) { *why = BS_WHY_PICK; return r->now; }
    if (r->alt && hasAlt) { *why = may ? BS_WHY_GONE : BS_WHY_DLC; return r->alt; } *why = BS_WHY_NONE; return r->was; }
static int BsKnown(const BsRow* r, uint32_t have) { return have && (have == r->was || have == r->now || have == r->alt); }   // somebody else there (another mod, a changed game): not ours to touch
static const char* BsName(const BsRow* r, uint32_t c) { return c == r->was ? r->swas : c == r->now ? r->snow : c == r->alt ? r->salt : "?"; }
#ifndef RX_PURE_ONLY
#include "../../common/chr_present.h"
static int g_bs_on, g_bs_bad, g_bs_wait; typedef struct { uint32_t act, act2, by; } BsSt; static BsSt g_bs[BS_N], g_bsm[BSM_N];   // by: whom we wrote there, 0 = nobody
static uint64_t g_bs_w[BS_N];   // his man in the list of placements, as of the last walk
static uint64_t BsMan(uint32_t pid, uint32_t chr) {   // the body of a swapped boss, 0 = he does not stand there alive as chr
    const int i = BsFind(pid); uint64_t w = i < 0 ? 0 : g_bs_w[i], man = 0, c = 0, m = 0; uint32_t p = 0, k = 0;
    return w && RxRd32(w + 0x20, &p) && p == pid && RxRd32(w + 0x28, &k) && k == chr && Rd64(w, &man) && man && ActorHp(man, &c, &m) && c ? man : 0; }
static int BsInWave(int fight, int wave) { if (g_bs_on) for (int i = 0; i < BSW_N; ++i) if (kBsW[i].fight == fight && kBsW[i].wave == wave && g_bs[BsFind(kBsW[i].pid)].by) return 1; return 0; }   // a swapped boss is in this wave
static int BsHas(uint32_t chr) { return !chr ? 0 : !Grva(0x45B9E30) ? -1 : N3ChrPresent((uintptr_t)(B + Grva(0x45B9E30)), chr); }
static int (*g_bs_has)(uint32_t) = BsHas;   // the test puts its own here
static __attribute__((noinline)) int BsPut(uint64_t w, const BsRow* r, BsSt* st, int on, uint32_t owned) {   // 1 = changed, 2 = later
    __try { const uint64_t row = *(volatile uint64_t*)(w + 0x18); if (!row || *(volatile uint32_t*)row != r->pid || *(volatile uint32_t*)(w + 0x20) != r->pid) return 0;
        const uint32_t have = *(volatile uint32_t*)(row + 4); int why; if (!BsKnown(r, have) || *(volatile uint32_t*)(w + 0x28) != have) return 0;
        if (!on && have == r->was) { st->by = 0; return 0; }   // off costs one comparison
        const uint32_t to = BsWant(r, on, owned, on ? g_bs_has(r->now) : 0, on ? g_bs_has(r->alt) : 0, &why); if (!to) return 2; if (to == have) return 0;
        if (have != r->was && st->by != have) return 0;   // not written by us: its start actions are not known
        if (*(volatile uint64_t*)w) return 2;
        if (*(volatile uint8_t*)(w + 0x118)) { if (!Grva(0x1C1DF80)) return 2; ((void (*)(uint32_t, uint32_t))GrFn(0x1C1DF80))(have, r->pid); *(volatile uint8_t*)(w + 0x118) = 0; *(volatile uint8_t*)(w + 0x12B) = 0; }   // jailer.h: his files go back
        if (have == r->was) { st->act = *(volatile uint32_t*)(row + 0x64); st->act2 = *(volatile uint32_t*)(row + 0x68); }
        const int back = to == r->was; *(volatile uint32_t*)(row + 0x64) = back ? st->act : 0; *(volatile uint32_t*)(row + 0x68) = back ? st->act2 : 0;
        *(volatile uint32_t*)(row + 4) = to; *(volatile uint32_t*)(w + 0x28) = to; st->by = back ? 0 : to;
        Log("BOSS SWAP: placement %u (%s, %s): %s %u -> %s %u%s", r->pid, r->where, r->field == 1 ? "open field" : "main mission", BsName(r, have), have, BsName(r, to), to, kBsWhy[why]); return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ++g_bs_bad; return 0; } }
static int BsOne(uint64_t w, int i, int on, uint32_t owned) { return BsPut(w, &kBs[i], &g_bs[i], on, owned); }
static int BsMateOf(uint32_t pid) { for (int i = 0; i < BSM_N; ++i) if (kBsMate[i].r.pid == pid) return i; return -1; }
static int BsMateOn(int m, int on, uint32_t owned) { const BsRow* b = &kBs[BsFind(kBsMate[m].of)]; int why; return on && BsWant(b, 1, owned, g_bs_has(b->now), g_bs_has(b->alt), &why) == kBsMate[m].as; }   // comes this boss as him?
static __attribute__((noinline)) uint64_t BsList(uint64_t* cnt) {   // the list of placements (id, man), as jailer.h reads it
    uint64_t reg = 0, arr = 0; const uint64_t c0 = HcMgr(); if (!c0 || !Rd64(c0 + 0x48, &reg) || !reg || !Rd64(reg, &arr) || !Rd64(reg + 8, cnt) || *cnt > 20000) return 0; return arr; }
static __attribute__((noinline)) void BsTick(void) {   // the list is walked at a load, when it changes, and once a second
    static uint64_t a1, n1; static ULONGLONG t; static int used; const ULONGLONG now = GetTickCount64(); if (g_bs_bad > 3) return; const int on = g_bs_on && g_am_state && !AiSession(); if (on) used = 1; if (!used) return;
    uint64_t cnt = 0; const uint64_t arr = BsList(&cnt); if (!arr || (arr == a1 && cnt == n1 && now - t < (AiLoading() || g_bs_wait ? 50u : 1000u))) return; a1 = arr; n1 = cnt; t = now;
    const uint32_t owned = (N3OwnsDlcBit(8) == 1 ? 1u : 0u) | (N3OwnsDlcBit(9) == 1 ? 2u : 0u); int wait = 0; memset(g_bs_w, 0, sizeof g_bs_w);
    for (uint64_t k = 0; k < cnt; ++k) { uint32_t id = 0; uint64_t w = 0; if (!RxRd32(arr + k * 16, &id)) return; const int i = id ? BsFind(id) : -1, m = id && i < 0 ? BsMateOf(id) : -1; if ((i < 0 && m < 0) || !Rd64(arr + k * 16 + 8, &w) || !w) continue; if (m >= 0) { wait += BsPut(w, &kBsMate[m].r, &g_bsm[m], BsMateOn(m, on, owned), owned) == 2; continue; } g_bs_w[i] = w; wait += BsOne(w, i, on, owned) == 2; }
    if (wait && wait != g_bs_wait) Log("BOSS SWAP: %d of them stand there already and change with the next rest", wait); g_bs_wait = wait;
    if (g_bs_bad > 3) Log("BOSS SWAP: the list of placements is not as known: left alone"); }
#endif
