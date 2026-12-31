// trips_gate_color.h - the Return object glows light blue when WE placed it (the user, 12-25). Included by trips_gate.h.
// The object's glow is no colour of its own: its script (G_CLEAR_GADGET, both versions of it) starts effects and names the object as their owner:
// 65950 and 65952 while it stands, 65954 when it is used. The game sets up every new effect in 4CB2D4(record), record +0x08 = owner, +0x60 = id, and
// a placed object begins with {type << 4 | 6, id}. So right after that call the effects of our object, and only those, get our colour. Each effect has a
// copy of its data of its own (common/effect_source.h): nothing shared is written, nothing has to be put back, and the game's own mission clear
// objects keep their look, also where one of ours stood.
// The function itself stays as it is: Combat Colors has its hook there. We redirect the three calls that lead to it (an effect starts, by two ways, and
// a running one starts its parts again). For an effect that is not our object's we jump on and leave no trace on the stack: Combat Colors reads the
// game's stack from there. It colours effects of the player only, so none is wanted by both, and neither needs the other.
// Our colour is a factor. Two kinds of parts need more (seen by the user 12-27: green blades and dark red wisps in the middle):
//   a picture with a colour of its own: the part gets a grey one of the same effect (TgPics in trips_gate_calc.h). Sample and particle +0x2C, low half =
//   its place in the effect's list of pictures. The part that was green is the rainbow, 0x15.
//   a part that is drawn by subtraction (low half of +0x28 = 3): it takes our colour out of the scene and leaves red. It gets the opposite (TgTakeAway).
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
static uint32_t g_tb_take;                               // our colour for the parts that take light away
static struct { volatile LONG ready; uint32_t id; ApSrc s; int grey, take; } g_tb_seen[8]; static volatile LONG g_tb_nseen; static LONG g_tb_told;  // for the log

static void TbIni(const char* ini) {
    char b[32]; GetPrivateProfileStringA("Return", "ReturnObjectColor", TG_BLUE, b, sizeof b, ini);
    g_tb_c = TgColorWord(b);
}
static int TbLow(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
static int TbTakes(const uint8_t* sample) { return TbLow(sample + 0x28) == 3; }
static uint8_t* TbSample(uint8_t* g) { const int32_t d = ApSrcI(g + 0x14), t = ApSrcI(g + 4); return d && t != 10 && t != 11 ? g + 0x14 + d : 0; }
static void TbPaint(uint8_t* group, uint8_t* particle) {  // the game's step first; a group outside of a list has no record there and no fade
    if (*(void**)(group + 0x188)) ((void (*)(uint8_t*, uint8_t*))g_tb_fx.fade)(group, particle);
    if (!particle) return;
    const uint8_t* const s = TbSample(group);
    if (s && TbLow(particle + 0x2C) != TbLow(s + 0x2C) && TgGrey(TbLow(particle + 0x2C)) == TbLow(s + 0x2C)) memcpy(particle + 0x2C, s + 0x2C, 2);  // one that was made before its sample got the grey picture
    EfxTint(g_tb_fx.types, s && TbTakes(s) ? g_tb_take : g_tb_fx.c, group, particle);
}
// ---- the pictures
typedef struct { uint8_t* s[64]; int n, bad, take; uint64_t uses; } TbParts;
static void TbPart(const ApSrcBlock* b, uint8_t* g, int depth, TbParts* t) {
    if (!ApSrcAt(b, g, 0x240)) { t->bad = 1; return; }
    const int type = ApSrcI(g + 4);
    if (EfxIsList(g)) {
        const uint32_t n = (uint32_t)ApSrcI(g + 0x220); if (n > 256 || depth > 8 || !ApSrcRel(b, g + 0x230, 4 * n)) { t->bad = 1; return; }
        for (uint32_t i = 0; i < n; ++i) TbPart(b, ApSrcRel(b, ApSrcRel(b, g + 0x230, 4 * n) + 4 * i, 0x240), depth + 1, t);
        return;
    }
    if (type == 10 || type == 11) return;  // a light has no picture
    uint8_t* const s = ApSrcRel(b, g + 0x14, 0x40);
    if (!s || TbLow(s + 0x2C) > 63 || t->n == 64) { t->bad = 1; return; }
    t->s[t->n++] = s; t->uses |= 1ull << TbLow(s + 0x2C); t->take += TbTakes(s);
}
static int TbPictures(const uint8_t* rec, uint32_t id, int* take) {  // how many parts got a grey picture, -1 = this effect is built in another way: left alone. The walk of EfxWalk.
    TbParts t; memset(&t, 0, sizeof t);
    const uint8_t* p = *(uint8_t* const*)rec; if (!p || !(p = *(uint8_t* const*)(p + 0x28)) || !(p = *(uint8_t* const*)(p + 0xA0))) return 0;
    for (uint32_t i = 0, parts = *(const uint32_t*)(p + 0xC8); i < parts && i < 64; ++i) {
        uint8_t* const* items = *(uint8_t** const*)(p + 0x148 + 0xF0u * i); const uint32_t n = *(const uint32_t*)(p + 0x150 + 0xF0u * i);
        for (uint32_t j = 0; j < n && j < 256; ++j) {
            if (*(const int32_t*)(items[j] + 0x80) != 1) continue;
            uint8_t* const set = *(uint8_t**)(items[j] + 0x90); const uint32_t m = *(const uint32_t*)(set + 0x10); const ApSrcBlock b = {set, set + *(const uint32_t*)set};
            for (uint32_t k = 0; k < m && k < 256; ++k) TbPart(&b, ApSrcRel(&b, ApSrcRel(&b, set + 0x20, 4 * m) + 4 * k, 0x240), 0, &t);
        }
    }
    *take = t.take;
    if (id != k_tgPics.id) return 0;
    if (t.bad || t.uses != k_tgPics.uses) return -1;
    int n = 0;
    for (int i = 0; i < t.n; ++i) { const int to = TgGrey(TbLow(t.s[i] + 0x2C)); if (to >= 0) { const uint16_t v = (uint16_t)to; memcpy(t.s[i] + 0x2C, &v, 2); ++n; } }
    return n;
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
    ApSrc s; uint32_t id = 0; int grey = 0, take = 0; memset(&s, 0, sizeof s);
    __try { if (lent) memcpy(rec + 0x88, had, 8); id = *(const uint32_t*)(rec + 0x60); EfxWalk(&g_tb_fx, rec, &s); grey = TbPictures(rec, id, &take); } __except (EXCEPTION_EXECUTE_HANDLER) { s.missTypes |= 0x80000000u; }
    const LONG i = InterlockedIncrement(&g_tb_nseen) - 1;
    if (i < 8) { g_tb_seen[i].id = id; g_tb_seen[i].s = s; g_tb_seen[i].grey = grey; g_tb_seen[i].take = take; InterlockedExchange(&g_tb_seen[i].ready, 1); }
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
    g_tb_fx.fade = (void*)(B + fade); g_tb_fx.types = (const uint8_t*)(B + types); g_tb_fx.paint = (void*)TbPaint; g_tb_fx.c = g_tb_c; g_tb_take = TgTakeAway(g_tb_c); g_tb_next = (void*)(B + setup); g_tb_state = 1;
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
        if (g_tb_seen[g_tb_told].grey > 0 || g_tb_seen[g_tb_told].take) Log("GATE colour: %d parts with a coloured picture have a grey one now, %d parts take light away", g_tb_seen[g_tb_told].grey, g_tb_seen[g_tb_told].take);
        if (g_tb_seen[g_tb_told].grey < 0) Log("GATE colour: this effect is built in another way here, its pictures stay");
        if (s->missed || s->missTypes) Log("GATE colour: %u parts keep the game's colour (types %X)", s->missed, s->missTypes);
    }
}
