// What may be refused to a boss (combat_rushhold.h RushPick) on a made-up action file: his reactions always go through, whatever is held; his own new attacks still wait for his last blow, for
// the pause and for the floor of the opening. build.bat runs it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
static uintptr_t B; static int g_said; static void Log(const char* f, ...) { (void)f; ++g_said; }
#include "../../../shared/abi/combat_abi.h"
#define PSkip_Off(a, b, c) ((void)0)
#define Grva(r) ((uintptr_t)0)
#define GrFn(r) ((uintptr_t)0)
#include "../combat_decide.h"
#include "../rush_event.h"
typedef struct GrPat { int n; } GrPat; static int GrParse(const char* s, GrPat* p) { (void)s; p->n = 0; return 0; } static int GrScan(const GrPat* p, const uint8_t** h) { (void)p; (void)h; return 0; }
static int CbClaim(uintptr_t s, uint32_t n, const char* w) { (void)s; (void)n; (void)w; return 0; } static uint8_t* CbNear(void* s) { (void)s; return 0; }
enum { HC_OK = 1 }; static int HcChainCall(void* s, uintptr_t t, void (*p)(void*, uintptr_t), void* c, int f) { (void)s; (void)t; (void)p; (void)c; (void)f; return 0; }
static int N3DlRd(void* o, uint64_t a, size_t n) { if (a < 0x10000) return 0; memcpy(o, (void*)a, n); return 1; }
static int Rd64(uint64_t a, uint64_t* o) { return N3DlRd(o, a, 8); }
static int PlayerPos(float* p) { (void)p; return 0; }
static N3RushBeat g_rush_bt; static volatile LONG g_rush_live = 1; static N3BeatMoves g_rush_moves; static N3BeatBar g_rush_bar; static DWORD g_rush_holdT; static double g_ms = 1000; static double RushMs(void) { return g_ms; }
#include "../combat_rushhold.h"
static int checks, fails;
#define CHECK(x) do { ++checks; if (!(x)) { if (++fails < 25) printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
// the file: id, motion. Yoritomo's and what other bosses have
static const struct { uint16_t id, motion; } kA[] = {{0x4E4E, 1000}, {0x4E53, 1001}, {0x4E64, 1030}, {0x4E30, 42}, {0x4E37, 30004}, {0x4E38, 30005}, {0x4E3A, 30007}, {0x4E3B, 30400}, {0x4E3E, 30101}, {0x4E42, 6910}, {0x4E46, 6900}, {0x4E48, 24465}, {0x4E49, 32001}, {0x4E4C, 30100}, {0x4E7E, 30100}, {0x4E80, 32101}, {0x3FB, 5}, {2, 1}};
enum { NA = sizeof kA / sizeof *kA };
static uint8_t g_row[NA][0x150], g_obj[NA][0x100], g_file[0x100], g_state[0x400], g_hb[0xC0], g_rec[NA][0x80]; static uint64_t g_rows[NA], g_hbs[1], g_recs[NA];
static uint16_t g_answer; static uint32_t Answer(uint64_t s, uint64_t r) { (void)s; (void)r; return g_answer; }
static void P64(void* p, uint64_t v) { memcpy(p, &v, 8); } static void P16(void* p, int v) { const uint16_t x = (uint16_t)v; memcpy(p, &x, 2); }
static int Idx(int id) { for (int i = 0; i < NA; ++i) if (kA[i].id == id) return i; return -1; }
static void Runs(int id, float frame) { P64(g_state + 0xE8, (uint64_t)g_obj[Idx(id)]); memcpy(g_state + 0x78, &frame, 4); }
static int Ask(int id) { g_answer = (uint16_t)id; const int i = Idx(id); return (int)(RushPick(0, (uint64_t)g_state, i >= 0 ? (uint64_t)g_rec[i] : (uint64_t)g_rec) & 0xFFFF); }
static void Free(void) { g_rush_song = 0; g_rush_linkOk = 1; g_rush_ban = -1; g_rush_floor = 0; g_rush_free = 0; g_ms += 500; }
int main(void) {
    for (int i = 0; i < NA; ++i) { P16(g_row[i] + 0x0C, kA[i].id); P16(g_row[i] + 0x20, kA[i].motion); P16(g_row[i] + 0xE0, 0xFFFF); P16(g_row[i] + 0x13C, 0xFFFF); P16(g_row[i] + 0x142, 0xFFFF); P16(g_row[i] + 0xEA, -1); g_rows[i] = (uint64_t)g_row[i]; g_recs[i] = (uint64_t)g_rec[i];
        P64(g_obj[i] + 0x20, (uint64_t)g_row[i]); P64(g_obj[i] + 0x30, (uint64_t)g_file); P64(g_obj[i] + 0x40, (uint64_t)g_hbs); P16(g_obj[i] + 0x4A, 1); P64(g_obj[i] + 0x50, (uint64_t)g_recs); P16(g_obj[i] + 0x5A, NA); }
    P64(g_file + 0x90, (uint64_t)g_rows); P16(g_file + 0x98, NA); g_hbs[0] = (uint64_t)g_hb; P16(g_hb + 8, 50); P16(g_hb + 0xA, 80); P16(g_hb + 0x10, 100);   // every attack: a blow from 50 to 80
    o_rush_pick[0] = Answer; g_rush_holdState = (LONG64)g_state; g_rush_lockOn = 1; g_rush_holdT = GetTickCount();
    // the lists of three moves hold the same records: his mind's
    Runs(0x4E4E, 90); Ask(0x4E53); Runs(0x4E53, 90); Ask(0x4E4E); Runs(0x4E64, 90); Ask(0x4E4E);
    static const int react[] = {0x4E37, 0x4E38, 0x4E3A, 0x4E3B, 0x4E3E, 0x4E42, 0x4E46, 0x4E48, 0x4E49, 0x4E4C, 0x4E7E, 0x4E80, 0x4EFF /* not in his file */};
    for (int r = 0; r < (int)(sizeof react / sizeof *react); ++r) for (int hold = 0; hold < 6; ++hold) for (float fr = 1; fr < 80; fr += 13) {
        g_rush_holdT = GetTickCount(); Free(); Runs(0x4E4E, fr); if (hold == 1) { g_rush_song = 1; g_rush_linkOk = 0; } if (hold == 2) g_rush_ban = react[r]; if (hold == 3) g_rush_floor = g_ms + 900; if (hold == 4) { g_rush_song = 2; g_rush_linkOk = 0; g_rush_floor = g_ms + 900; g_rush_ban = react[r]; } if (hold == 5) { g_rush_holdAsked = 0x4E53; g_rush_holdOn = 1; }
        CHECK(Ask(react[r]) == react[r]); g_rush_holdAsked = -1; g_rush_holdOn = 0;                  // at the first asking
    }
    // his own new attack: not before the last blow, however often the game asks; after it at once
    Free(); for (int i = 0; i < 300; ++i) { g_ms += 9; g_rush_holdT = GetTickCount(); Runs(0x4E4E, 5 + i * .2f); CHECK(Ask(0x4E53) == 0xFFFF); }
    Runs(0x4E4E, 85); CHECK(Ask(0x4E53) == 0x4E53);
    // a plain move of his own: held too, but not for ever
    Free(); Runs(0x4E4E, 20); { int n = 0; while (n < 50 && Ask(0x4E30) == 0xFFFF) { ++n; g_ms += 9; } CHECK(n == N3MO_ASKED - 1); }
    // the ban, the floor, a big reaction
    Free(); Runs(0x4E4E, 85); g_rush_ban = 0x4E53; CHECK(Ask(0x4E53) == 0xFFFF); g_rush_free = 1; CHECK(Ask(0x4E53) == 0x4E53);
    Free(); Runs(2, 90); N3BeatMoveOf(&g_rush_moves, 0, RushMoveId(0, 0x4E53))->hit = 17; g_rush_floor = g_ms + 400; CHECK(Ask(0x4E53) == 0xFFFF); g_ms += 230; CHECK(Ask(0x4E53) == 0x4E53);
    N3BeatMoveOf(&g_rush_moves, 0, RushMoveId(0, 0x4E64))->hit = 79; g_rush_floor = g_ms + 700; CHECK(Ask(0x4E64) == 0x4E64); CHECK(Ask(0x4E4E) == 0xFFFF);   // a slow one lands late enough, one not known waits
    // the opening after his last blow and the cancel after a blow: only in the attack that is let go, only from its frame on
    Free(); g_rush_freeRow = (LONG64)g_row[Idx(0x4E4E)]; g_rush_openAt = 110; Runs(0x4E4E, 100); CHECK(Ask(0x4E53) == 0xFFFF); Runs(0x4E4E, 111); CHECK(Ask(0x4E53) == 0x4E53); g_rush_openAt = 0;
    g_rush_cutHold = 40; g_rush_cutAt = 51; g_rush_cutTo = 60; Runs(0x4E4E, 45); CHECK(Ask(0x4E53) == 0xFFFF); Runs(0x4E4E, 55); CHECK(Ask(0x4E53) == 0x4E53); Runs(0x4E4E, 65); CHECK(Ask(0x4E53) == 0xFFFF); Runs(0x4E64, 55); CHECK(Ask(0x4E53) == 0xFFFF);
    Runs(0x4E4E, 55); CHECK(Ask(0x4E38) == 0x4E38); g_rush_cutHold = g_rush_cutAt = g_rush_cutTo = 0; g_rush_freeRow = 0;
    g_rush_live = 0; CHECK(Ask(0x4E4E) == 0x4E4E); g_rush_live = 1; g_rush_lockOn = 0; Free(); Runs(0x4E4E, 5); CHECK(Ask(0x4E53) == 0x4E53);
    printf("rush_pick_test: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
