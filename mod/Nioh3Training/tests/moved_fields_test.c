// moved_fields_test.c - what the game moved from one version to the next, read by Training's own code out of every dump we have (arguments).
// k_sop / k_beh are what the disassembly of each version says, so the numbers of another version fail here.
//   Stone of Penance (3.01.01: + 10h): it lies in data the game saves, so a write goes to these three fields and to nothing else
//   an enemy's behaviour (3.01.01: + 4)
//   his plans (2.02 lies lower): the combo repeat writes their waiting times
// Then the same with one changed offset in the game's code: not proven, nothing is read or written.
#include "../../common/tests/game_image.h"
static int Rd64(uintptr_t a, uint64_t* out) { __try { *out = *(volatile uint64_t*)a; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int GrRd64(uint32_t rva, uint64_t* out) { *out = 0; return rva && Rd64(B + rva, out); }
static int TrIsDlc2(void) { return 1; }
#define N3T_API static
#include "../../common/stone_penance.h"
#include "../../training/stone_penance_game.h"
#include "../../training/ai_offsets.h"

static const SopOff k_sop[GI_N] = {
    [GI_30101] = {0x7398, 0x7399, 0x739C, 0x73A0, 0x73A6, 0x7918}, [GI_30002] = {0x7388, 0x7389, 0x738C, 0x7390, 0x7396, 0x7908},
    [GI_30001] = {0x7388, 0x7389, 0x738C, 0x7390, 0x7396, 0x7908}};  // 2.02: the Stone row is for the DLC2 game
static const uint32_t k_beh[GI_N] = {[GI_30101] = 0x1AEC, [GI_30002] = 0x1AE8, [GI_30001] = 0x1AE8, [GI_202] = 0x1AA8};
static const AiPlanOff k_plan[GI_N] = {[GI_30101] = {0x1436, 0x2080, 0x1520}, [GI_30002] = {0x1436, 0x2080, 0x1520}, [GI_30001] = {0x1436, 0x2080, 0x1520}, [GI_202] = {0x1426, 0x1FF8, 0x14F0}};
enum { ST = 0x8000 };
static uint8_t g_st[ST], g_was[ST]; static uint64_t g_holder;  // [[StoneState]] = g_st

static void Forget(void) { g_sop_o_st = 0; memset(&g_sop_o, 0, sizeof g_sop_o); g_said[0] = 0; }
static void Stone(const SopOff* want, uint32_t slot) {
    Forget(); memset(g_st, 0xAB, ST); g_holder = (uint64_t)(uintptr_t)g_st;
    const uint64_t to = (uint64_t)(uintptr_t)&g_holder;
    if (slot) memcpy((void*)(B + slot), &to, 8);
    SopState s;
    if (!want->on) { CHECK(!SopRead(&s) && !SopWrite((uint64_t)(uintptr_t)g_st, 3)); for (int i = 0; i < ST; ++i) if (g_st[i] != 0xAB) { CHECK(!"written"); break; } return; }
    g_st[want->on] = 1; g_st[want->kind] = 4; *(int*)(g_st + want->cur) = 2; *(uint32_t*)(g_st + want->pen) = 777; g_st[want->made] = 0; *(int*)(g_st + want->record + 16) = 6;
    CHECK(slot && SopRead(&s) && s.on == 1 && s.kind == 4 && s.cur == 2 && s.pen == 777 && s.record == 6);
    CHECK(!memcmp(&g_sop_o, want, sizeof *want));
    memcpy(g_was, g_st, ST);
    CHECK(SopWrite(s.st, 9) && *(int*)(g_st + want->cur) == 9 && !*(uint32_t*)(g_st + want->pen) && g_st[want->made] == 1);
    memcpy(g_was + want->cur, g_st + want->cur, 4); memcpy(g_was + want->pen, g_st + want->pen, 4); g_was[want->made] = 1;
    CHECK(!memcmp(g_was, g_st, ST));  // nothing else
}
static void Ask(int v) {
    uint8_t* const img = (uint8_t*)B; const uint32_t slot = Grva(0x4EB40D0);
    Stone(&k_sop[v], slot);
    CHECK(GameField2(Grva(0x27D2AE), 7, Grva(0x27D448), 9) == k_beh[v]);
    { const AiPlanOff p = AiReadPlans(); CHECK(!memcmp(&p, &k_plan[v], sizeof p)); }
    static const struct { uint32_t rva; int d; } plan[] = {{0x4A0D45, 3}, {0x2760DF, 3}, {0x49FEA0, 7}, {0x49DB18, 4}, {0x49FEA0, 18}, {0x49DB18, 11}};
    for (int i = 0; i < 6; ++i) { uint8_t* q = img + Grva(plan[i].rva) + plan[i].d; *q ^= 4; const AiPlanOff p = AiReadPlans(); CHECK(!(p.plan && p.count && p.wait)); *q ^= 4; }
    // one changed offset in the game's code, each place in turn
    static const struct { uint32_t rva; int d; } sop[] = {{0x241E596, 10}, {0x241E596, 27}, {0x241E645, 2}, {0x241E645, 23}, {0x241EAE5, 13}, {0x241EB33, 12}, {0x241E1CD, 3},
        {0x241E1CD, 20}, {0x241DFC6, 2}, {0x241DFC6, 15}, {0x241D54E, 2}, {0x241D54E, 11}};
    if (k_sop[v].on) {
        for (int i = 0; i < (int)(sizeof sop / sizeof sop[0]); ++i) {
            uint8_t* p = img + Grva(sop[i].rva) + sop[i].d; const SopOff none = {0}; *p ^= 4; Stone(&none, slot); CHECK(strstr(g_said, "Nothing is read or written") != 0); *p ^= 4; }
        CHECK(!GameField2(Grva(0x241E596), 10, 0, 12));
    }
}
int main(int argc, char** argv) { return GiMain(argc, argv, "moved_fields_test", Ask); }
