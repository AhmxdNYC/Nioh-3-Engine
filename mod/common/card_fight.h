// card_fight.h - a result card's pad: hides A and the D-pad from the game while the card is up (menustate mask_buttons_as) and gives them back
// when a fight begins (shared/card_pad_calc.h). What a fight is comes from the tools, nothing is hooked here: Bosses (fights begun, bosses that
// stand), Combat (hits), Frames (the player's move). Without Bosses or Combat the card could not see a fight, so it hides nothing; without
// Frames an attack counts from its first hit. Needs Uses=Bosses,Combat,Frames,Input,Menu; mod_base.h; one card per DLL, one thread.
#pragma once
#include <string.h>
#include "card_confirm.h"
#include "dodge_row.h"
#include "frame_probe.h"
#include "../shared/card_pad_calc.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/frames_abi.h"

static volatile LONG g_n3cf_hits;
static volatile long g_n3cf_gate;  // 1 = a card is open, hits are counted

static __attribute__((noinline)) int N3CfAlive(uint64_t status) {  // status = [actor+0x3A0]; +0x48 == 1: death applied, +0x58 HP
    uint64_t hp = 0, dead = 0;
    return status && Rd64(status + 0x48, &dead) && (int32_t)dead != 1 && Rd64(status + 0x58, &hp) && hp != 0;
}
// Game thread. A late hit of the old fight has a dead attacker (or none: poison) or a dead victim, and does not count.
static void N3CfHit(void* ctx, N3CbHpHit* h) {
    uint64_t st = 0;
    (void)ctx;
    if (h->raw <= 0 || !h->hp) return;
    if (!N3CfAlive(h->hp - 0x38)) return;
    if (h->flags & N3CB_HIT_VIC_PLAYER) {
        if (!h->attacker || h->attacker == h->player || !Rd64(h->attacker + 0x3A0, &st) || !N3CfAlive(st)) return;
    } else if (!(h->flags & N3CB_HIT_ATK_PLAYER)) return;
    InterlockedIncrement(&g_n3cf_hits);
}
static void N3CfRead(const char* who, N3CardFightNow* s) {
    static int added;
    static DWORD askedAt;
    const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, NULL);
    const N3CombatApi* c = (const N3CombatApi*)N3ToolGet(N3_COMBAT_SVC, 1, NULL);
    const N3FramesApi* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, 1, NULL);
    int hitsOk = 0;
    memset(s, 0, sizeof *s);
    if (b) {
        N3BossInfo r[32];
        int i, n;
        for (i = 0; i < 32; ++i) { memset(&r[i], 0, sizeof r[i]); r[i].size = (uint32_t)sizeof r[i]; }
        n = b->slots(r, 32);
        for (i = 0; i < n && i < 32; ++i) if (r[i].state == N3_BS_ALIVE) { ++s->boss; if (r[i].kind == N3_BK_NATIVE) ++s->hud; }
        if (b->caps & N3_BOSSES_CAP_BOSSMODE) s->starts = b->counter(N3_BEV_BOSSMODE_START);
    }
    if (c) {
        const uint32_t need = N3CB_CAP_HP | N3CB_CAP_ATTACKER;
        if (!added) added = c->hp_add(N3CB_OBSERVE, 120, N3CfHit, NULL, &g_n3cf_gate, who) > 0;
        hitsOk = (c->caps_now() & need) == need;
        if (!hitsOk && GetTickCount() - askedAt >= 1000) {
            askedAt = GetTickCount();
            hitsOk = (c->hooks_want(need, "result card") & (need | N3CB_CAP_PENDING)) == need;
        }
        hitsOk = hitsOk && added;
    }
    s->hits = (uint32_t)g_n3cf_hits;
    s->known = b && hitsOk;
    if (f && f->fp_stride == sizeof(FmSlot) && (f->caps_now() & N3FR_CAP_PROBE) && f->lock()) {
        const FmSlot* p = (const FmSlot*)f->fp + N3FR_PLAYER;
        const uint64_t ctrl = p->ctrl;
        const uint32_t act = p->run.act;
        int evade;
        s->attack = p->a && p->run.hits > 0;
        f->unlock();
        s->dodge = SmDodgeRow(ctrl, act, &evade);
    }
}
// The whole pad of one card. who = the mod's name.
typedef struct N3CardPads { N3CardPad p; int need, held, said; } N3CardPads;
static void N3CardPadsNew(N3CardPads* c) { N3CardPadOpen(&c->p); c->said = 0; }
// Every tick of the card. open = there is a card that is not closed; up = it is on screen and the game takes input; own = the caller knows that a
// new fight is on; t0 = when it came up. Returns the buttons the card may use. The lease on the game's buttons ends by itself when nobody asks.
static uint16_t N3CardPadsTick(N3CardPads* c, const char* who, double now, double t0, int open, int up, int own) {
    N3CardFightNow s;
    SmPadPoll pads;
    uint16_t b; uint8_t lt, rt;
    int can, hide;
    if (open != c->need) {  // the Frames tool follows the player while the card is open
        const N3FramesApi* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, 1, NULL);
        c->need = open;
        g_n3cf_gate = open;
#ifndef N3_CARD_FRAMES_ALREADY  // the caller has its own need under the same name
        if (f) f->need(who, open ? N3FR_NEED_PLAYER : 0);
#else
        (void)f;
#endif
    }
    if (!open) {
        if (!c->held) return 0;
        can = 0; b = 0; memset(&s, 0, sizeof s);
    } else {
        can = N3PadRead(&pads, N3IN_PAD_SHARED);
        SmPadOr(&pads, &b, &lt, &rt);
        N3CfRead(who, &s);
        s.own = own;
        s.held = b || lt > 30 || rt > 30;
        N3CardPadStep(&c->p, &s, now, t0);
    }
    hide = open && can && N3CardPadHides(&c->p, &s, up);  // not without a pad reading: the card could not see the A that closes it
    if (hide || c->held) {
        const N3MenuStateApi* m = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 6, NULL);
        if (m) m->mask_buttons_as(who, hide ? N3CARD_PAD_MINE : 0, hide ? 300 : 0);  // a button that is down stays hidden until it is let go
        c->held = hide && m;
    }
    return open ? N3CardPadFor(&c->p, b) : 0;
}
// Once per card, for the log: why the game has its buttons back.
static const char* N3CardPadsSay(N3CardPads* c) {
    if (c->said || !c->p.why) return NULL;
    c->said = 1;
    return N3CardPadWhy(&c->p);
}
