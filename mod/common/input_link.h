// input_link.h - the controllers and the shortcuts for any mod (C and C++), from the hidden Input tool (service "input", shared/abi/input_abi.h).
// Declare Uses=Input. This is the pad as the hand holds it, not what the game gets: buttons that the mod menu or a mod hides from the
// game are still there. The tool shares one reading between all mods, so asking costs next to nothing.
// Tool missing: no pad has a button down, and N3InputWhy() says so once, for the caller's log. There is no second reader here.
// A SmPadPoll (pad_poll.h) belongs to one thread; the functions may run on any.
#ifndef N3_INPUT_LINK_H
#define N3_INPUT_LINK_H
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "tool_bind.h"
#include "pad_poll.h"
#include "../shared/abi/input_abi.h"

#ifdef __cplusplus
#define N3IN_FN static inline
#else
#define N3IN_FN static __attribute__((unused))
#endif
#define N3IN_MISSING "the Input tool is missing (Mods\\Tools\\Input): no shortcut and no controller button works in this mod"

static volatile LONG g_n3in_miss;  // 1 = asked for and not there, 2 = said
// The table, or NULL. Looked up at most once a second until it is there.
N3IN_FN const N3InputApi* N3InputGet(void) {
    static const N3InputApi* volatile api;
    static volatile ULONGLONG tried;
    if (!api) {
        const ULONGLONG now = GetTickCount64();
        if (!tried || now - tried >= 1000) {
            tried = now ? now : 1;
            api = (const N3InputApi*)N3ToolGet(N3_INPUT_SVC, 1, NULL);
            if (!api) InterlockedCompareExchange(&g_n3in_miss, 1, 0);
        }
    }
    return api;
}
// Why nothing is read, once; NULL = nothing to say.
N3IN_FN const char* N3InputWhy(void) { return g_n3in_miss == 1 && InterlockedCompareExchange(&g_n3in_miss, 2, 1) == 1 ? N3IN_MISSING : NULL; }

// A shortcut of this mod: static N3Key k; if (N3KeyPressed(&k, "MyMod", "Section", "Key")) ... in every frame or loop. The mod's manifest
// declares it ([Hotkey]). One N3Key belongs to one thread; two threads that want the same shortcut have one each and both see every press.
typedef struct N3Key { int32_t id; uint32_t n; int asked; } N3Key;
// New presses since the last call; 0 without the tool. A press the mod has no use for right now is gone, so ask first and then decide.
N3IN_FN uint32_t N3KeyPressed(N3Key* k, const char* mod, const char* section, const char* key) {
    const N3InputApi* t = N3InputGet();
    uint32_t n, d;
    if (!t) return 0;
    if (!k->asked) { k->asked = 1; k->id = t->bind(mod, section, key); k->n = t->pressed(k->id); }
    n = t->pressed(k->id);
    d = n - k->n;
    k->n = n;
    return d;
}
// state() of it (N3IN_KEY_*, the key's code in bits 8..15); 0 before the first N3KeyPressed and without the tool.
N3IN_FN uint32_t N3KeyState(const N3Key* k) {
    const N3InputApi* t = k->id > 0 ? N3InputGet() : NULL;
    return t && t->hdr.version >= 2 ? t->state(k->id) : 0;
}

// All four slots into p (st, ok). 1 = pads can be read, 0 = not (tool missing, no XInput, Controller features off): all slots empty.
N3IN_FN int N3PadRead(SmPadPoll* p, uint32_t how) {
    const N3InputApi* t = N3InputGet();
    N3InputPads s;
    int i, can;
    memset(&s, 0, sizeof s);
    s.size = sizeof s;
    can = t && t->pad(how, &s) >= 0;
    for (i = 0; i < 4; ++i) {
        p->ok[i] = can && (s.connected >> i & 1);
        memcpy(p->st[i], &s.pad[i], sizeof p->st[i]);
    }
    return can;
}
// The same, once per tick of the caller: everything in one tick sees one state.
N3IN_FN void N3PadTick(SmPadPoll* p, uint32_t tick) {
    if (p->seq == tick) return;
    p->seq = tick;
    N3PadRead(p, N3IN_PAD_SHARED);
}
#endif
