// countdown_dump_test.c - where an enemy's AI keeps his attack role (3.01.01 moved it by 4), countdown and "wants to attack", read by
// boss_ai_cd.h out of every dump we have (arguments). "Group turns together" writes the role: into this field and into nothing else. k_off is
// what the disassembly of each version says. Then with one changed byte in the game's countdown: the option is off and nothing is written.
#include "../../common/tests/game_image.h"
#include "../boss_ai_cd.h"

static const AiCountdownOff k_off[GI_N] = {[GI_30101] = {0x1AE8, 0xFB4, 0x3BA}, [GI_30002] = {0x1AE4, 0xFB4, 0x3BA}, [GI_30001] = {0x1AE4, 0xFB4, 0x3BA}, [GI_202] = {0x1AA4, 0xF9C, 0x3B5}};
static void Forget(void) { memset(&g_ai_off, 0, sizeof g_ai_off); g_said[0] = 0; }
static void Role(const AiCountdownOff* want) {
    static uint8_t brain[0x3000]; Forget(); memset(brain, 0xAB, sizeof brain);
    CHECK(AcdOffsets() && !memcmp(&g_ai_off, want, sizeof *want));
    *(int*)(brain + want->role) = 3; const LONG n = g_gt_promoted;
    GtPromote((uint64_t)(uintptr_t)brain);
    CHECK(g_gt_promoted == n + 1 && *(int*)(brain + want->role) == 1); *(int*)(brain + want->role) = (int)0xABABABABu;
    for (unsigned i = 0; i < sizeof brain; ++i) if (brain[i] != 0xAB) { CHECK(!"another field written"); break; }
}
static void Ask(int v) {
    uint8_t* const img = (uint8_t*)B;
    Role(&k_off[v]);
    static const int cd[] = {0x0F, 0x11, 0x42, 0x44, 0x48, 0x6E, 0x70, 0x74, 0x7D, 0xB5, 0xB7, 0xBB, 0xDE, 0xE0};
    for (int i = 0; i < (int)(sizeof cd / sizeof cd[0]); ++i) {
        uint8_t* p = img + Grva(0x2757A8) + cd[i]; *p ^= 4; Forget(); g_gt_all_state = 0; GtSetAll(1);
        CHECK(!AcdOffsets() && !g_ai_off.role && !GtAllInstall() && !g_gt_all && strstr(g_said, "nothing is written")); *p ^= 4; }
    Role(&k_off[v]);
}
int main(int argc, char** argv) { return GiMain(argc, argv, "countdown_dump_test", Ask); }
