// Offline harness (GitHub #94): actual repeat code, synthetic actor identity and native calls, real Nuribotoke action files.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG // Zig -O2 defines it; harness assertions must execute, including API calls.
#include <assert.h>
#define N3T_API
static uintptr_t B;
static uintptr_t Grva(uintptr_t rva) { return rva; }  // AOB build: identity in the fixture
static char g_dir[MAX_PATH];
static struct { int active, practice; uint32_t chr; } g_tr;
static struct { int active; uint32_t id; uint64_t actor; } g_bm;
// bridge 12666 summon slots (none in this fixture) and the pump-side natives move_toggle.h now uses
static int g_nsp; static uint64_t g_sp_actor[2]; static uint32_t g_sp_chr[2];
static uint32_t Nioh3Training_SlotChr(int slot) { (void)slot; return 0; }
static uint32_t cur_act = 0xFFFFFFFFu, forced_id, forced_n;  // user #14423: the boss's live action and the forced-transition stand-in
static uint32_t ActIdOf(uint64_t st) { (void)st; return cur_act; }
static DWORD fake_now = 1;
#define GetTickCount() (fake_now)
#define MV_FORCE(st, id) (forced_id = (uint32_t)(id), ++forced_n, cur_act = (uint32_t)(id))
static int standing;  // drill.h MvRepStanding stand-in

static int read_ok = 1, hook_calls;
static uint64_t player = 0x4000, actor = 0x1000;
static uint64_t ActorByHandle(uint32_t id) { return id == 7 ? actor : 0; }
static uint64_t PlayerChar(void) { return player; }
static int Rd64(uintptr_t address, uint64_t* out) {
    if (!read_ok) return 0;
    if (address == 0x13B0) { *out = 0x2000; return 1; }
    if (address == 0x2008) { *out = 0x3000; return 1; }
    return 0;
}
static void Log(const char* fmt, ...) { (void)fmt; }
static uint32_t selected[10], selection_calls, committed;
static uint32_t Select(uint64_t st, uint64_t tr) {
    (void)st; (void)tr;
    return selected[selection_calls++ % 10];
}
static uint64_t Commit(uint64_t st, uint32_t id, uint64_t tbl, int layer, uint64_t slot) {
    (void)st; (void)tbl; (void)layer; (void)slot;
    committed = id; return id != 0xFFFF;
}
static void* Hook(uintptr_t rva, int ncopy, void* detour) {
    (void)ncopy; (void)detour; ++hook_calls;
    return rva == 0x35EF04 ? (void*)Select : (void*)Commit;
}
static uint32_t IhSelect(uint64_t st, uint32_t id) { (void)st; return id; }
#define HOOK_SET(dst,rva,n,detour) (dst = (void*)Hook(rva,n,detour))
#define N3T_SLOTS 2
static uint64_t g_slot_act[2]; static uint32_t g_slot_native[2], g_slot_chr[2];
static int native_live;
static int SlotAlive(int s) { return native_live && s == 0; }
static int NativeSlotsActive(void) { return native_live; }
#include "../../training/moves/auto_moves_cmp.h"
#include "../../move_catalog.h"
static int held_ai;  // user 2026-12-25: training_gate.h MvCmbAiHeld stand-in (slot hold keeps the AI off)
static inline int MvCmbAiHeld(uint32_t chr) { (void)chr; return held_ai; }
static inline int MvCmbLiftHold(uint32_t chr) { (void)chr; return 0; }  // training_gate.h stand-ins (no slot hold here)
static inline void MvCmbRestoreHold(int s1) { (void)s1; }
static inline int TrIsDlc2(void) { return 0; }  // user 2026-12-25 16:2x: move_combo.h plan hold (AiDecRead layout)
#include "../../training/moves/move_toggle.h"
int Nioh3Training_MoveBossState(uint32_t c) { (void)c; return -1; }  // user 2026-12-25 16:2x: move_states_game.h stand-ins (no live boss)
int Nioh3Training_MoveStateMatch(uint32_t c, int st) { (void)c; (void)st; return 0; }
static inline int MvRepStanding(uint32_t chr) { (void)chr; return standing; }

static void Pick(uint32_t id) {
    selection_calls = 0;
    for (int i = 0; i < 10; ++i) selected[i] = id;
}
// GitHub #126 (live #119387): Giant Toad 210803 attacks with low ids (0xC61..) and rests in 0xBB8, not 0x2 (its 0x2 row is another action).
// Repeat last move armed 4 times live and forced 0 repeats: the select hook let every low-id pick through and waited for action 0x2.
// This runs the real repeat code on the Toad's REAL merged catalogue (AmParse + N3CatMerge of the extracted action file).
static uint8_t* ReadAll(const char* rel, uint32_t* n) {
    static const char* roots[] = {"../../data/extract", "../../../nioh3-engine/data/extract", "../../../../nioh3-engine/data/extract", "data/extract"};
    char p[512]; const char* env = getenv("N3_EXTRACT");
    for (int i = -1; i < (int)(sizeof roots / sizeof roots[0]); ++i) {
        if (i < 0 && !env) continue;
        snprintf(p, sizeof p, "%s/lfm/archive_01/%s", i < 0 ? env : roots[i], rel);
        FILE* f = fopen(p, "rb"); if (!f) continue;
        fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t* d = (uint8_t*)malloc((size_t)L); *n = (uint32_t)fread(d, 1, (size_t)L, f); fclose(f);
        return d;
    }
    return 0;
}
static AmTable g_p1, g_dark;
static uint32_t Sel(uint32_t act, uint32_t pick) { cur_act = act; Pick(pick); return h_mvsel(0x3000, 0); }
int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    const uint32_t C = 392871u;  // Nuribotoke: CE_NURIBOTOKE_00, then (dark realm, same chr) CE_NURIBOTOKE_01
    uint32_t n0 = 0, n1 = 0;
    uint8_t* a = ReadAll("36/56DBE82BB2A681263A9AC57990DB62F28B7EBB564B682F6B7E918F2CAF7143", &n0);
    uint8_t* b = ReadAll("E7/0F7276EE16FE635423F6009E25615EAE39CFEA2AEBF1D5708BA5FB1CF11917", &n1);
    if (!a || !b) { puts("SKIP Nuribotoke form repeat: action files not extracted"); return 0; }
    N3CatInit(1);
    assert(AmParse(a, n0, &g_p1) > 0 && AmParse(b, n1, &g_dark) > 0);
    // regression #119899: only a real new form re-merges. The dark file is one (new id 0x3FD, 0x4E45 M->A); the same file, a reordered copy
    // (a human union in another file order) and a subset (the largest single file once g_ami is full) are not
    assert(AmNewForm(&g_p1, &g_dark) && !AmNewForm(&g_p1, &g_p1) && !AmNewForm(&g_dark, &g_dark));
    { static AmTable r; r = g_p1; for (int i = 0; i < r.n / 2; ++i) { const AmMove x = r.m[i]; r.m[i] = r.m[r.n - 1 - i]; r.m[r.n - 1 - i] = x; }
      assert(!AmNewForm(&g_p1, &r)); r.n = r.n / 3; assert(!AmNewForm(&g_p1, &r)); r.m[0].motion += 7; r.m[0].hits += 1; assert(!AmNewForm(&g_p1, &r));
      r.m[0].kind = r.m[0].kind == 'A' ? 'M' : 'A'; assert(AmNewForm(&g_p1, &r)); }
    N3CatMerge(C, g_p1.m, g_p1.n, "Nuribotoke");
    // first form: 0x4E45 is a move, 0x3FD is not in its file
    assert(N3MoveFind(C, 0x3FD) < 0 && kN3Moves[N3MoveFind(C, 0x4E45)].kind == 'M' && MvIdleId(C) == 2);
    assert(N3CatMerge(C, g_dark.m, g_dark.n, "Nuribotoke") == 0);  // a plain second merge is refused (as before)
    const long gen = g_n3cat_gen;
    // live #119705: the dark form's own file (same chr) replaces the rows
    assert(N3CatMergeEx(C, g_dark.m, g_dark.n, "Nuribotoke", 1) > 0 && g_n3cat_gen == gen + 1);
    assert(N3MoveFind(C, 0x3FD) >= 0 && kN3Moves[N3MoveFind(C, 0x3FD)].kind == 'M' && MvMotion(C, 0x3FD) == 83);
    assert(kN3Moves[N3MoveFind(C, 0x4E45)].kind == 'A' && kN3Moves[N3MoveFind(C, 0x4E62)].kind == 'A' && MvMotion(C, 0x4E6A) == 83);
    assert(MvIdleId(C) == 2 && !MvDataRest(C) && !MvCalm(C, 0x3FD));
    // a fight with it, AI controller 0x3000
    g_tr.active = g_tr.practice = g_bm.active = 1; g_tr.chr = C; g_nsp = 1; g_sp_actor[0] = actor; g_sp_chr[0] = C;
    assert(MvBossChr(0x3000) == C);
    B = (uintptr_t)calloc(1, 0x360000); assert(B);
    const uint8_t selp[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x30};
    const uint8_t comp[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    memcpy((void*)(B+0x35EF04), selp, sizeof selp); memcpy((void*)(B+0x35BC68), comp, sizeof comp);
    g_mv_hooked = 0; MvInstall(); assert(g_mv_hooked == 1);
    memset(g_ml, 0, sizeof g_ml); g_ml[0].chr = C; g_ml[0].ids[0] = 0x4E4B; g_ml[0].n = 1; g_ml[0].t = 1;
    fake_now = 100000;
    assert(Nioh3Training_SetRepeatLast(C, 1) == 1 && MvRepeatId(C) == 0x4E4B);
    const int ri = MvRepFind(C); assert(ri >= 0);
    // live order after the arm (02:01:11): 0x4E4D > 0x3FD (picks 0x4E48) > 0x4E48 > 0x4E6A (picks 0x4E46) > ... never 0x2.
    // Within MV_REST_STARVE_MS of the arm a walk is not a boundary yet (a resting boss gets its rest first)
    fake_now += 900; assert(Sel(0x3FD, 0x4E48) == 0x4E48 && g_rep_count[ri] == 0);
    fake_now += 5000; assert(Sel(0x4E48, 0x4E6A) == 0x4E6A && g_rep_count[ri] == 0);  // an attack plays: never a boundary
    // 7.6 s without rest: the walk 0x4E6A picks 0x4E46 -> the repeat (was: 0 picks in 23 s)
    fake_now += 1700; assert(Sel(0x4E6A, 0x4E46) == 0x4E4B && g_rep_count[ri] == 1);
    // the next round from the other walk 0x3FD
    fake_now += 6000; g_rep_end[ri] = fake_now - 5000; g_rep_last[ri] = 0; g_rep_seen[ri] = 0;
    assert(Sel(0x3FD, 0x4E45) == 0x4E4B && g_rep_count[ri] == 2);
    // a reaction (motion 30100) or an attack running is no boundary even when rest-starved
    fake_now += 6000; g_rep_end[ri] = fake_now - 5000; g_rep_last[ri] = 0; g_rep_seen[ri] = 0;
    assert(Sel(0xFA6, 0x4E45) == 0x4E45 && Sel(0x4E45, 0x4E49) == 0x4E49 && g_rep_count[ri] == 2);
    // the boss rests in 0x2: that is the boundary as before, and for the next 5 s a walk is not (0x2 bosses keep rest-only, #69187)
    assert(Sel(0x2, 0x4E48) == 0x4E4B && g_rep_count[ri] == 3);
    fake_now += 1000; g_rep_end[ri] = fake_now - 5000; g_rep_last[ri] = 0; g_rep_seen[ri] = 0;
    assert(Sel(0x3FD, 0x4E48) == 0x4E48 && g_rep_count[ri] == 3);
    fake_now += 5000; assert(Sel(0x3FD, 0x4E48) == 0x4E4B && g_rep_count[ri] == 4);
    Nioh3Training_SetRepeatLast(C, 0); assert(MvRepeatId(C) == 0);
    puts("PASS: Nuribotoke dark form: its own action file replaces the move list, a walk is a Repeat-last boundary once it stops resting (GitHub #94, live #119705)");
    free(a); free(b);
    return 0;
}
