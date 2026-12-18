// site_hooks.h - Common owns two game sites while DarkRealm is still inside Training
// (section 3.5 step 4a, TASK #195642). No DLL. One owner, callbacks in registration order (rule 3).
// 3B3A28: one entry hook. Callbacks run after the original and may replace its result.
// 56529C: one E8 chain. DarkRealm's ticks are callbacks on two slots, called from the Training pump
// at the same places as before. EngineFix's LG8 check stays on the caller 3B3506 (patches_gen.h
// names 0x3B3A28 once). Included once from training.c, after mod_base.h and hookchain.h.
#ifndef N3_SITE_HOOKS_H
#define N3_SITE_HOOKS_H

typedef uint8_t (*N3AorFn)(uint64_t, uint8_t, int32_t);
typedef uint8_t (*N3AorCb)(uint64_t s, uint8_t force, int32_t area, uint8_t r);

enum { N3_AOR_MAX = 4, N3_TICK_XS = 0, N3_TICK_XW = 1, N3_TICK_SLOTS = 2, N3_TICK_MAX = 4 };

static N3AorFn g_n3_aor_orig;
static N3AorCb g_n3_aor_cb[N3_AOR_MAX];
static int g_n3_aor_n;
static void (*g_n3_tick[N3_TICK_SLOTS][N3_TICK_MAX])(void);
static int g_n3_tick_n[N3_TICK_SLOTS];

static int N3AorRegister(N3AorCb fn) {
    int i;
    if (!fn || g_n3_aor_n >= N3_AOR_MAX) return 0;
    for (i = 0; i < g_n3_aor_n; ++i)
        if (g_n3_aor_cb[i] == fn) return 1;
    g_n3_aor_cb[g_n3_aor_n++] = fn;
    return 1;
}

static uint8_t N3AorEntry(uint64_t s, uint8_t force, int32_t area) {
    uint8_t r = g_n3_aor_orig ? g_n3_aor_orig(s, force, area) : 0;
    int i;
    for (i = 0; i < g_n3_aor_n; ++i) r = g_n3_aor_cb[i](s, force, area, r);
    return r;
}

// 1 = the entry hook is installed. 0 = the prologue differs and nothing was written.
static int N3AorInstall(const void* bytes, int nbytes, int ncopy) {
    return HOOK_IF(g_n3_aor_orig, 0x3B3A28, bytes, nbytes, ncopy, N3AorEntry);
}

static int N3TickRegister(int slot, void (*fn)(void)) {
    int i, n;
    if (slot < 0 || slot >= N3_TICK_SLOTS || !fn) return 0;
    n = g_n3_tick_n[slot];
    if (n >= N3_TICK_MAX) return 0;
    for (i = 0; i < n; ++i)
        if (g_n3_tick[slot][i] == fn) return 1;
    g_n3_tick[slot][n] = fn;
    g_n3_tick_n[slot] = n + 1;
    return 1;
}

static void N3TickRun(int slot) {
    int i, n;
    if (slot < 0 || slot >= N3_TICK_SLOTS) return;
    n = g_n3_tick_n[slot];
    for (i = 0; i < n; ++i) g_n3_tick[slot][i]();
}

// Point the E8 at 56529C at a near stub that jumps to detour. publish() stores the previous
// target before the site is live. -1 = not an E8 (nothing written). -2 = no near page.
// Otherwise HcChainCall's code. *stubOut is the stub on every path that allocated one.
static int N3PumpChain(void* detour, HcPublishCall publish, void* ctx, uintptr_t* prev, int* siteByte, uint8_t** stubOut) {
    const uint32_t r = Grva(0x56529C);
    if (r < HOOK_MIN_RVA) { if (siteByte) *siteByte = 0; return -1; }
    uint8_t* site = (uint8_t*)(B + r);
    uint8_t* stub = 0;
    uintptr_t a;
    if (siteByte) *siteByte = site[0];
    if (site[0] != 0xE8) return -1;
    for (a = ((uintptr_t)site - 0x70000000) & ~(uintptr_t)0xFFFF; a < (uintptr_t)site + 0x70000000 && !stub; a += 0x10000)
        stub = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) return -2;
    if (stubOut) *stubOut = stub;
    stub[0] = 0x48; stub[1] = 0xB8; *(uint64_t*)(stub + 2) = (uint64_t)detour; stub[10] = 0xFF; stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 12);
    return HcChainCall(site, (uintptr_t)stub, publish, ctx, prev);
}

#endif
