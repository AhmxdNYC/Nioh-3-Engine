// combo_bind.h - use another mod's service for a mod combo (a Combo= line in manifest.ini). Guide: docs/engineer/MOD-COMBOS.md.
//     static N3ComboSlot slot;
//     const PartnerSvc* p = (const PartnerSvc*)N3ComboBind(&slot, core, "MyMod", "Partner", PARTNER_SVC, 1, GetTickCount64());
//     if (p) ... the bonus ...
// NULL = no bonus now: the partner did not start (yet), or the player switched this combo off. A partner that is switched off while the
// game runs stays loaded: its service says so (e.g. no rank, no form). Ask every time and
// never keep the pointer: that is how a switch turns the bonus off in the middle of a fight.
// Write both names as text, as in the manifests: tests/test_mod_combos.py (n3engine) compares them with the Combo= lines.
// Cheap enough for a per-frame call: a found table is returned as is (it stays valid for the session), a missing one is looked up at
// most once a second. One N3ComboSlot per service and thread that asks. C and C++; nothing here hooks or runs at load.
#ifndef N3_COMBO_BIND_H
#define N3_COMBO_BIND_H
#include <windows.h>
#include <stdint.h>
#include "tool_bind.h"
#include "../shared/abi/combos_abi.h"

typedef struct N3ComboSlot { const void* table; ULONGLONG next; const volatile long* on; } N3ComboSlot;

// The switch of a combo, or NULL (a Core without the service): always on.
N3TB_FN const volatile long* N3ComboSwitch(const Nioh3CoreApi* core, const char* mod, const char* partner) {
    const N3CombosApi* c = (const N3CombosApi*)N3SvcGet(core, N3_COMBOS_SVC, 1);
    return c && c->flag ? c->flag(mod, partner) : NULL;
}
// The partner's service without asking the switch: only for what must go on when the bonus is off (e.g. two cards that must not cover each other).
N3TB_FN const void* N3SlotBind(N3ComboSlot* s, const Nioh3CoreApi* core, const char* name, uint32_t min_version, ULONGLONG now) {
    if (!s->table && now >= s->next) {
        s->next = now + 1000;
        s->table = N3SvcGet(core, name, min_version);
    }
    return s->table;
}
N3TB_FN const void* N3ComboBind(N3ComboSlot* s, const Nioh3CoreApi* core, const char* mod, const char* partner, const char* name, uint32_t min_version, ULONGLONG now) {
    const int had = s->table != NULL;
    if (N3SlotBind(s, core, name, min_version, now) && !had) s->on = N3ComboSwitch(core, mod, partner);
    return s->on && !*s->on ? NULL : s->table;
}
// Only the switch, for a mod that already has the partner's service: 1 = the player wants the bonus. A slot of its own.
N3TB_FN int N3ComboIsOn(N3ComboSlot* s, const Nioh3CoreApi* core, const char* mod, const char* partner, ULONGLONG now) {
    if (!s->on && now >= s->next) {
        s->next = now + 1000;
        s->on = N3ComboSwitch(core, mod, partner);
    }
    return !s->on || *s->on;
}
#endif
