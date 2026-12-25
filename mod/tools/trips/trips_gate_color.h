// trips_gate_color.h - the Return object glows light blue when WE placed it (the user, 12-25). Included by trips_gate.h.
// The object's glow is no colour of its own: its script (G_CLEAR_GADGET, both versions of it) starts effects and names the object as their owner:
// 65950 and 65952 while it stands, 65954 when it is used. The game sets up every new effect in 4CB2D4(record), record +0x08 = owner, +0x60 = id, and
// a placed object begins with {type << 4 | 6, id}. So right after that call the effects of our object, and only those, get our colour. Each effect has a
// copy of its data of its own (common/effect_source.h): nothing shared is written, nothing has to be put back, and the game's own mission clear
// objects keep their look, also where one of ours stood.
// The function itself stays as it is: Combat Colors has its hook there. We redirect the three calls that lead to it (an effect starts, by two ways, and
// a running one starts its parts again). For an effect that is not our object's we jump on and leave no trace on the stack: Combat Colors reads the
// game's stack from there. It colours effects of the player only, so none is wanted by both, and neither needs the other.
// The calls are redirected when the first object is placed; until then the game's code is untouched.
// Setting: Nioh3Trips.ini [Return] ReturnObjectColor = RRGGBB, 0 = the game's own colour. It stays the tool's own, Training does not write it.
#pragma once
#include "../../common/effect_paint.h"

static uint32_t g_tb_c;                                  // the colour word (color_calc.h), 0 = off
static Efx g_tb_fx;                                      // the game's addresses and our painter
static int g_tb_state;                                   // 0 = not looked, 1 = found, 2 = hooked, -1 = not on this game version
__attribute__((used)) volatile LONG g_tb_on;             // 1 = one that we placed stands: the only time an effect start is looked at
static volatile LONG g_tb_id;                            // its id
__attribute__((used)) void* volatile g_tb_next;          // the game's function
static struct { volatile LONG ready; uint32_t id; ApSrc s; } g_tb_seen[8]; static volatile LONG g_tb_nseen; static LONG g_tb_told;  // for the log

static void TbIni(const char* ini) {
    char b[32]; GetPrivateProfileStringA("Return", "ReturnObjectColor", TG_BLUE, b, sizeof b, ini);
    g_tb_c = TgColorWord(b);
}
static void TbPaint(uint8_t* group, uint8_t* particle) {  // the game's step first; a group outside of a list has no record there and no fade
    if (*(void**)(group + 0x188)) ((void (*)(uint8_t*, uint8_t*))g_tb_fx.fade)(group, particle);
    if (particle) EfxTint(g_tb_fx.types, g_tb_fx.c, group, particle);
}
__attribute__((used, noinline)) static int TbOurs(const uint8_t* rec) {
    __try {
        const uint32_t* const o = rec ? *(const uint32_t* const*)(rec + 8) : 0;
        return o && o[0] == (0x353u << 4 | 6u) && o[1] == (uint32_t)g_tb_id;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
__attribute__((used, noinline)) static void TbSetup(uint8_t* rec) {  // an effect of our object starts; any game thread
    float had[2] = {0, 0}; int lent = 0;
    __try {  // without a fade the game does nothing here: it gets one for this call, so that it sets its step for each particle (as in ap_fx_game.h)
        memcpy(had, rec + 0x88, 8);
        if (!(had[0] > 0.f) && !(had[1] > 0.f)) { *(float*)(rec + 0x8C) = 1.f; lent = 1; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    ((void (*)(uint8_t*))g_tb_next)(rec);
    ApSrc s; uint32_t id = 0; memset(&s, 0, sizeof s);
    __try { if (lent) memcpy(rec + 0x88, had, 8); id = *(const uint32_t*)(rec + 0x60); EfxWalk(&g_tb_fx, rec, &s); } __except (EXCEPTION_EXECUTE_HANDLER) { s.missTypes |= 0x80000000u; }
    const LONG i = InterlockedIncrement(&g_tb_nseen) - 1;
    if (i < 8) { g_tb_seen[i].id = id; g_tb_seen[i].s = s; InterlockedExchange(&g_tb_seen[i].ready, 1); }
}
__attribute__((naked, used)) static void TbAsk(void) {  // rcx = the record, its only argument
    __asm__ volatile(
        "cmpl $0, g_tb_on(%rip)\n\t"
        "je 1f\n\t"
        "pushq %rcx\n\t"
        "subq $32, %rsp\n\t"
        "callq *g_tb_ours(%rip)\n\t"
        "addq $32, %rsp\n\t"
        "popq %rcx\n\t"
        "testl %eax, %eax\n\t"
        "je 1f\n\t"
        "jmpq *g_tb_setup(%rip)\n"
        "1:\tjmpq *g_tb_next(%rip)\n\t");
}
__attribute__((used)) int (*volatile g_tb_ours)(const uint8_t*) = TbOurs;
__attribute__((used)) void (*volatile g_tb_setup)(uint8_t*) = TbSetup;

static void TbFind(void) {  // the tool's worker: only looks
    if (!g_tb_c || g_tb_state) return;
    const uint32_t setup = Grva(0x4CB2D4), fade = Grva(0xD14A0), types = Grva(0x3BE3CD8);  // the calls are looked up here too, on the worker
    if (!setup || !fade || !types || !Grva(0x4CF427) || !Grva(0x60E9C6) || !Grva(0x1004578)) { g_tb_state = -1; Log("GATE colour: not found on this game version (%X %X %X): the Return object keeps the game's own colour", setup, fade, types); return; }
    g_tb_fx.fade = (void*)(B + fade); g_tb_fx.types = (const uint8_t*)(B + types); g_tb_fx.paint = (void*)TbPaint; g_tb_fx.c = g_tb_c; g_tb_next = (void*)(B + setup); g_tb_state = 1;
}
static void TbPublish(void* ctx, uintptr_t prev) { (void)ctx; (void)prev; }  // TbSite looked where it leads
static int TbSite(uint32_t r, const uint8_t* stub) {
    uint8_t* const at = (uint8_t*)(B + r); int32_t d = 0; uintptr_t prev = 0;
    if (!r || *at != 0xE8 || (memcpy(&d, at + 1, 4), at + 5 + d != (const uint8_t*)g_tb_next)) return 0;  // not the call we know
    return HcChainCall(at, (uintptr_t)stub, TbPublish, 0, &prev) == HC_OK;
}
static int TbHook(void) {
    if (g_tb_state != 1) return g_tb_state == 2;
    void* const to = (void*)TbAsk; uint8_t* const stub = HcNearPage((const uint8_t*)g_tb_next, 0x1000); int start = 0, more = 0;
    if (stub) {
        stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &to, 8);  // jmp [rip+0]
        FlushInstructionCache(GetCurrentProcess(), stub, 14);
        start = TbSite(Grva(0x4CF427), stub); if (start) more = TbSite(Grva(0x60E9C6), stub) + TbSite(Grva(0x1004578), stub);
    }
    if (!start) { g_tb_state = -1; Log("GATE colour: the game starts effects in another way here: the Return object keeps the game's own colour"); return 0; }
    g_tb_state = 2; Log("GATE colour: ready (%d of 3 places)", 1 + more);
    return 1;
}
// Game thread. Before one is placed: its script may start the effects at once. stands: that id stands already. Then the game makes no new one, and what
// stands keeps the look it has: ours if it was ours, the game's if it is the game's.
static void TbPlace(uint32_t id, int stands) {
    if (stands || !TbHook()) return;
    InterlockedExchange(&g_tb_id, (LONG)id); InterlockedExchange(&g_tb_nseen, 0); g_tb_told = 0;
    for (int i = 0; i < 8; ++i) g_tb_seen[i].ready = 0;
    InterlockedExchange(&g_tb_on, 1);
}
static void TbGone(void) { InterlockedExchange(&g_tb_on, 0); }
static void TbTick(void) {
    for (; g_tb_told < 8 && g_tb_seen[g_tb_told].ready; ++g_tb_told) {
        const ApSrc* s = &g_tb_seen[g_tb_told].s;
        Log("GATE colour: effect %u of the Return object: %u of %u parts in our colour (%u particle, %u card, %u light), the game's was %06X%s", g_tb_seen[g_tb_told].id, s->each + s->card + s->light, s->groups,
            s->each, s->card, s->light, s->was, s->missed || s->missTypes ? "" : ", none left out");
        if (s->missed || s->missTypes) Log("GATE colour: %u parts keep the game's colour (types %X)", s->missed, s->missTypes);
    }
}
