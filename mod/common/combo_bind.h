// combo_bind.h - bind another mod's optional service (a rule-4 combo) through Core, and keep looking while it is not there.
// The other mod may load after us, be off, or not be installed: NULL is the normal answer and the caller shows no bonus.
// Cheap enough for a per-frame call: a found table is returned as is (it stays valid for the session), a missing one is looked up at
// most once a second. One N3ComboSlot per service and thread that asks. C and C++; nothing here hooks or runs at load.
#ifndef N3_COMBO_BIND_H
#define N3_COMBO_BIND_H
#include <windows.h>
#include <stdint.h>
#include "tool_bind.h"

typedef struct N3ComboSlot { const void* table; ULONGLONG next; } N3ComboSlot;

N3TB_FN const void* N3ComboBind(N3ComboSlot* s, const Nioh3CoreApi* core, const char* name, uint32_t min_version, ULONGLONG now) {
    if (!s->table && now >= s->next) {
        s->next = now + 1000;
        s->table = N3SvcGet(core, name, min_version);
    }
    return s->table;
}
#endif
