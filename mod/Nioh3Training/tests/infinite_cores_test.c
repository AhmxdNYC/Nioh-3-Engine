// infinite_cores_test.c - Infinite soul cores (common/soul_use_game.h PstPlayerSoul) on a made-up inventory and item table: a use is put back
// whoever started it, with no other mod asked; other items keep going down. No game.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
static uint64_t B;
static uint8_t* g_inv; static uint8_t* g_table; static uint64_t g_ctx[1], g_invp[1], g_db[0x20], g_t0[1];
static uint64_t g_glob[8]; static int g_haveTable = 1; static uint32_t g_act = 0xFFFF; static DWORD g_now = 100000; static int g_logs;
static uint32_t Grva(uint32_t rva) { return rva == 0x4751530 ? 8 : rva == 0x45B9E30 && g_haveTable ? 16 : 0; }  // offsets into g_glob
static int Rd64(uint64_t a, uint64_t* o) { *o = *(uint64_t*)(uintptr_t)a; return 1; }
static void Log(const char* f, ...) { (void)f; ++g_logs; }
#define PstLog Log
static void PSkip_Off(const char* a, const char* b, const char* c) { (void)a; (void)b; (void)c; }
static const char* ScnLogName(unsigned id) { (void)id; return ""; }
static uint64_t PlayerChar(void) { return 1; } static uint64_t ActorCtrl(uint64_t a) { return a; } static uint32_t ActIdOf(uint64_t c) { (void)c; return g_act; }
static DWORD Clock(void) { return g_now; }
#define GetTickCount Clock
#include "../../common/soul_use_game.h"
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
enum { ROWS = 9000, STRIDE = 0x1A0 };
static uint32_t* Cnt(int i) { return (uint32_t*)(g_inv + 0x1E0AD0 + (size_t)i * 0xE8 + 4); }
static void Item(int i, uint16_t id, uint32_t n) { uint8_t* r = (uint8_t*)Cnt(i) - 4; memcpy(r, &id, 2); memcpy(r + 2, &id, 2); *Cnt(i) = n; }
static void Row(int i, uint16_t id, uint32_t cat, uint8_t kind, uint32_t chr) { uint8_t* r = g_table + 8 + (size_t)i * STRIDE; memcpy(r + 0x152, &id, 2); memcpy(r + 0x64, &cat, 4); r[0x182] = kind; memcpy(r + 0x54, &chr, 4); }
static void Tick(int n) { while (n--) { g_now += 50; PstPlayerSoul(); } }
static void Reset(void) {
    memset(g_soul_have, 0, sizeof g_soul_have); memset(g_soul_id, 0, sizeof g_soul_id); memset(g_soul_drop, 0, sizeof g_soul_drop);
    g_soul_nknown = 0; g_soul_until = 0; g_soul_sealDone = g_soul_nseal = 0; g_soul_sealRow = 0; g_act = 0xFFFF; g_now += 60000;
    Item(0, 0x1111, 3); Item(1, 0x2222, 1); Item(2, 0x3333, 10); Item(3, 0, 0);
}
int main(void) {
    B = (uint64_t)(uintptr_t)g_glob; g_inv = calloc(1, 0x1E0AD0 + 1200 * 0xE8); g_table = calloc(1, 8 + (size_t)ROWS * STRIDE);
    g_glob[1] = (uint64_t)(uintptr_t)g_ctx; g_ctx[0] = (uint64_t)(uintptr_t)g_inv; (void)g_invp;
    g_glob[2] = (uint64_t)(uintptr_t)g_db; g_db[0x68 / 8] = (uint64_t)(uintptr_t)g_t0; g_t0[0] = (uint64_t)(uintptr_t)g_table; ((uint32_t*)g_table)[1] = ROWS;
    Row(10, 0x1111, 700000000, 7, 0x5B402); Row(8999, 0x2222, 700000000, 7, 0x8D402);  // two Summoning Seals, one in the last row
    Row(20, 0x3333, 700000000, 3, 0x5B402); Row(21, 0x4444, 700000000, 7, 0); Row(22, 0x5555, 900000000, 9, 0x5B402);  // an elixir, a seal with no yokai, the core itself
    // any path starts the yokai (no seal throw action at all): the use is put back; an elixir is not
    Reset(); Tick(5); CHECK(g_soul_sealDone && g_soul_nseal == 2);
    for (int k = 0; k < 20; ++k) { --*Cnt(0); Tick(1); CHECK(*Cnt(0) == 3); }
    *Cnt(1) = 0; Tick(1); CHECK(*Cnt(1) == 1);  // the last one
    --*Cnt(2); Tick(3); CHECK(*Cnt(2) == 9);
    // refilled at a shrine or lowered by more than one use: taken as it is
    *Cnt(0) = 5; Tick(2); CHECK(*Cnt(0) == 5); *Cnt(0) = 2; Tick(2); CHECK(*Cnt(0) == 2);
    // another core in the same place, one lower: no use
    Item(0, 0x2222, 1); Tick(1); CHECK(*Cnt(0) == 1); Item(0, 0x1111, 0); Tick(1); CHECK(*Cnt(0) == 0); Item(0, 0, 0); Tick(1); Item(0, 0x1111, 3); Tick(1); --*Cnt(0); Tick(1); CHECK(*Cnt(0) == 3);
    // the item table not there on a game version: the throw still tells, and what it told once stays known
    g_haveTable = 0; Reset(); Tick(5); CHECK(!g_soul_nseal); --*Cnt(0); Tick(1); CHECK(*Cnt(0) == 2);
    g_now += 5000; Tick(1); g_act = 0x28FD; Tick(1); g_act = 0x82A; --*Cnt(0); Tick(1); CHECK(*Cnt(0) == 2);
    g_now += 5000; Tick(1); --*Cnt(0); Tick(1); CHECK(*Cnt(0) == 2);
    printf("%s infinite_cores_test: %d checks, %d failed\n", g_bad ? "FAIL" : "PASS", g_n, g_bad);
    return g_bad != 0;
}
