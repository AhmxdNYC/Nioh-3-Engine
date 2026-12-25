// run_sliders_test.c - the three [BossAI] settings and a run that switches the overhaul on while "Smarter enemies" is off: they are at stock in the run and back after it.
// The real enemyai.c with its real hooks on a stand-in of the game's attack countdown (2757A8) that [BossAI] hooked at game start and the overhaul hooks behind it.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#include "../../enemyai.c"
#undef Grva
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uintptr_t TestRva(uintptr_t rva) { return rva == 0x2757A8 || rva == 0x9BACFC ? rva : 0; }
static uint8_t C[0x2000];
static int Step(void* site) { *(int*)(C + 0xF9C) = 100; ((void (*)(uint64_t, float))site)((uint64_t)C, 4.0f); return 100 - *(int*)(C + 0xF9C); }
static void Now(int want, int asked, int on, int state, int tier) {   // what EaCoreTick does when it changes
    g_am_want = want; g_ai_asked = asked; g_ai_mind.on = on; g_am_state = state; g_ai_tier = tier; g_ea_over = AiOverSliders(g_am_ready, g_am_state, AiWanted(), g_ai_tier); EaApplyLive(); }
int main(void) {
    static const uint8_t body[] = {0x8B,0x81,0x9C,0x0F,0,0, 0x85,0xC0,0x7F,0x0E, 0x8B,0x81,0x4C,1,0,0, 0x89,0x81,0x9C,0x0F,0,0, 0xEB,0x0C, 0xF3,0x0F,0x2C,0xD1,0x29,0xD0, 0x89,0x81,0x9C,0x0F,0,0,
        0x48,0x83,0xC4,0x20,0x5F, 0x48,0x8B,0x5C,0x24,8, 0x48,0x8B,0x74,0x24,0x10, 0xC3};
    InitializeCriticalSection(&g_logcs);
    uint8_t* img = (uint8_t*)VirtualAlloc(0, 0xA00000, MEM_RESERVE, PAGE_NOACCESS); CK(img != 0); B = (uintptr_t)img;
    uint8_t* s = (uint8_t*)VirtualAlloc(img + 0x275000, 0x2000, MEM_COMMIT, PAGE_EXECUTE_READWRITE) + 0x7A8; memset(s - 0x7A8, 0xCC, 0x2000); memcpy(s, kAtkPrologue, 15); memcpy(s + 15, body, sizeof body);
    uint8_t* q = (uint8_t*)VirtualAlloc(img + 0x9BA000, 0x2000, MEM_COMMIT, PAGE_EXECUTE_READWRITE) + 0xCFC; memset(q - 0xCFC, 0xCC, 0x2000); memcpy(q, kAcdPrologue, 13); q[0x83] = 0xC3;
    // game start: the player set 50 %, for all enemies; then the overhaul hooks the same place, switched off
    g_ea_cfg.cd = 50; g_ea_cfg.scope = ACD_SCOPE_ALL; CK(AcdInstall(50, ACD_SCOPE_ALL) == 1 && AtkInstall(50) == 1 && Step(s) == 8);
    static const uint8_t head[15] = {0x48,0x89,0x5C,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20};
    CK(AI_HOOK(o_ga_tick, s, head, 5, h_ga_tick, "test") == 1 && o_ga_tick && Step(s) == 8);
    g_am_ready = 1;
    Now(0, 0, 0, 0, 0); CK(!g_ea_over && Step(s) == 8);     // all off: his value
    Now(0, 1, 1, 1, 0); CK(g_ea_over && Step(s) == 4);      // a run with smarter enemies, the switch is off: stock
    Now(0, 1, 1, 0, 1); CK(g_ea_over && Step(s) == 4);      // its boss with a difficulty: the overhaul keeps out, the settings too
    Now(0, 1, 1, 1, 0); CK(g_ea_over && Step(s) == 4);
    Now(0, 0, 0, 0, 0); CK(!g_ea_over && Step(s) == 8);     // the run is over: his value again
    Now(1, 0, 0, 1, 0); CK(g_ea_over && Step(s) == 4);      // the switch itself, as before
    Now(1, 1, 0, 0, 0); CK(!g_ea_over && Step(s) == 8);     // a run that wants stock minds although the switch is on
    Now(1, 0, 0, 1, 0); CK(g_ea_over && Step(s) == 4);
    printf(fails ? "run_sliders_test: %d FAILED\n" : "run_sliders_test: OK\n", fails); return fails != 0;
}
