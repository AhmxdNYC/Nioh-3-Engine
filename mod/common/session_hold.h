// session_hold.h - a mode says that it is on (shared/abi/session_abi.h). Call it as often as you like, from one thread: it speaks once a second
// and when the answer changes. No Trips tool, or an older one: nothing happens. One owner per DLL.
#ifndef N3_SESSION_HOLD_H
#define N3_SESSION_HOLD_H
#include <windows.h>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/session_abi.h"

static __inline void N3SessionHold(const Nioh3CoreApi* core, const char* owner, int on) {
    static ULONGLONG at;
    static int said;
    const ULONGLONG now = GetTickCount64();
    const N3SessionApi* s;
    on = on != 0;
    if (on == said && (!on || now - at < 1000)) return;
    s = (const N3SessionApi*)N3SvcGet(core, N3_SESSION_SVC, 1);
    if (!s || !s->hold) { if (!on) said = 0; return; }
    if (s->hold(owner, on) || !on) { said = on; at = now; }
}
#endif
