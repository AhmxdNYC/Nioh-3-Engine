// trips_gate_press.h - one press at the Return object, no holding (the user, 12-25). Included by trips_gate.h; trips_gate_box.h hooks the function.
// The hold is the game's own. Every object to interact with has a "hold input type" (its script sets it: Interaction::SetHoldInputType), and 2251A78 turns
// it into 60ths of a second: type 0 = 15 (things on the ground), 1 = 120, 2 = 75 (the mission clear gadget, so our object). The ring on the button picture
// fills in that time, and when it is full the object's script runs. There is no type for a plain press. So at our object, and nowhere else, that function
// answers 1. The type itself stays: with 1 and 2 only a button that goes down there starts it, one still held from the fight does not (type 0 takes that too).
// While a press must do nothing (our page is up or opening, a load or a way home has begun, an enemy came) it answers "never", and it does until the button
// was up once: a hold that began in that time counts for nothing afterwards.
#pragma once
#include <stdint.h>

enum { TG_PRESS_GAME = 0, TG_PRESS_ONE = 1, TG_PRESS_NEVER = 0x10000000 };  // what the game's function answers; 0 = its own time
#define TG_PRESS_UP 3  // game ticks nobody asked for the time: the button is up (the game asks in every frame of a hold)
typedef struct {
    int stands, gone;       // our object stands here / it has to go
    int held, fight;        // a mod holds it / while its fight runs
    int home;               // nobody holds it: there is a way home it can take the player
    int mission;            // the end of the running mission is a mod's, so any clear gadget opens that mod's page
    int busy, page;         // a load, a trip or a way home / a page is up or was just asked for
    int off;                // the settings leave the game's box alone
} TgPressIn;
typedef struct { int ready, up; uint32_t asked; } TgPressState;

static int TgPressStep(TgPressState* s, const TgPressIn* in, uint32_t asked) {
    const int quiet = asked == s->asked;
    s->asked = asked;
    if (in->off || (!in->stands && !in->mission) || (!in->mission && !in->held && !in->home && !in->gone)) { s->ready = s->up = 0; return TG_PRESS_GAME; }
    if (in->busy || in->page || (in->stands && (in->gone || (in->held && in->fight)))) { s->ready = s->up = 0; return TG_PRESS_NEVER; }
    if (!s->ready) {
        s->up = quiet ? s->up + 1 : 0;
        if (s->up < TG_PRESS_UP) return TG_PRESS_NEVER;
        s->ready = 1;
    }
    return TG_PRESS_ONE;
}

// The function's caller keeps values in xmm0, xmm2 and xmm3 across the call, for the function touches only eax and edx. So does this one, hence assembler.
// rcx = the interaction: its first field is the object it belongs to, which begins with {type << 4 | 6, id}.
__attribute__((used)) volatile uint32_t g_tg_press[4];  // {what it answers, 0 = the game's; the id; 0 = any id, ~0 = that one; how often it was asked}
__attribute__((used)) void* volatile g_tg_pressNext;    // the game's function
__attribute__((naked, used)) static void TgPressAsk(void) {
    __asm__ volatile(
        "cmpl $0, g_tg_press(%rip)\n\t"
        "je 1f\n\t"
        "movq (%rcx), %rax\n\t"
        "testq %rax, %rax\n\t"
        "je 1f\n\t"
        "cmpl $0x3536, (%rax)\n\t"
        "jne 1f\n\t"
        "movl 4(%rax), %edx\n\t"
        "xorl g_tg_press+4(%rip), %edx\n\t"
        "testl g_tg_press+8(%rip), %edx\n\t"
        "jne 1f\n\t"
        "movl g_tg_press(%rip), %eax\n\t"
        "testl %eax, %eax\n\t"
        "je 1f\n\t"
        "incl g_tg_press+12(%rip)\n\t"
        "ret\n"
        "1:\tjmpq *g_tg_pressNext(%rip)\n\t");
}
static void TgPressSet(int frames, uint32_t id, int any) { g_tg_press[1] = id; g_tg_press[2] = any ? 0 : ~0u; g_tg_press[0] = (uint32_t)frames; }
