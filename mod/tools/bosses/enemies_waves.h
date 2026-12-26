// enemies_waves.h - summon v3 wave_repeat: a Picture Scroll's own waves once more after they are won. A scroll's script calls
// Emaki::RequestWaveBattle once and then waits on Emaki::IsClearWaveBattle. The second one is hooked, only once a repeat was asked for: after a
// win the script is told "not yet", the gap goes by, and the script's own machine calls the first one again. That call (3.00.02 261CF48, 2.02
// 239A630) builds the list of the scroll's enemies anew from the character manager with nobody woken and nobody dead, takes the "won" mark
// back, puts the player on the scroll's start and starts. A human saw a mission's wave asked for twice bring its boss twice (bossrush/one/rm_waves.cpp).
// The placements keep their own "its character died" mark (a byte, asked while the placement has no character). A woken enemy stands a few frames
// later, so with the old mark it counted as dead at once and a round was won with everybody alive (seen in the game 12-24): the marks of the
// scroll's enemies are taken back with the request, and the request waits until their last bodies are gone.
// Both functions are found by name in the game's script table, the hooked one and the wave manager by pattern too: any game version. Rules: enemies_waves_calc.h.
#include "enemies_waves_calc.h"
static WvState g_wv; static SRWLOCK g_wvLock = SRWLOCK_INIT;
static struct { uintptr_t ask, won; uint32_t mgr, died; uint64_t (*orig)(uint64_t, uint64_t, uint64_t, uint64_t); } g_wvG;
static volatile LONG g_wvUp;   // 0 not looked for, 1 being looked for, 2 hooked, -1 not on this game version

// The pushed answer: script = [vm+8], values [script+18], count [[script+20]], 8 bytes each (seen in the game: rm_waves.cpp)
typedef struct { uint64_t values, countAt, count, inner; uint16_t base; } WvStack;
static __attribute__((noinline)) int WvStackRead(uint64_t vm, WvStack* k) {
    uint64_t s = 0;
    if (!Rd64(vm + 8, &s) || s < 0x10000 || !Rd64(s + 0x18, &k->values) || !Rd64(s + 0x20, &k->countAt) || !Rd64(s + 8, &k->inner)) return 0;
    if (k->values < 0x10000 || k->countAt < 0x10000 || k->inner < 0x10000 || !Rd64(k->countAt, &k->count) || k->count > 100000) return 0;
    __try { k->base = *(volatile uint16_t*)(k->inner + 0xA6); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int WvTop(uint64_t vm, int set) {  // the answer on top; set >= 0 writes it. -1 = not readable
    WvStack k;
    if (!WvStackRead(vm, &k) || !k.count) return -1;
    __try { volatile uint8_t* b = (volatile uint8_t*)(k.values + (k.count - 1) * 8); if (set >= 0) *b = (uint8_t)set; return *b != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// ---- the running battle: [mgr] active id (0xFFFF = a scroll), +10 state, +38 / +40 members {id, delay, wave, woken, dead}
typedef struct { uint32_t id, delay; uint8_t wave, woken, dead, pad; } WvMember;
static __attribute__((noinline)) int WvRead(WvMember* m, int cap, int* state) {  // members, -1 = no scroll's waves run
    uint64_t g = 0, a = 0, e = 0;
    if (!g_wvG.mgr || !GrRd64(g_wvG.mgr, &g) || !g) return -1;
    __try {
        if (*(volatile uint16_t*)g != 0xFFFF) return -1;
        *state = *(volatile int32_t*)(g + 0x10); a = *(volatile uint64_t*)(g + 0x38); e = *(volatile uint64_t*)(g + 0x40);
        if (a < 0x10000 || e < a || e - a > 4096 * sizeof *m || *state <= 0) return -1;
        const int n = (int)((e - a) / sizeof *m);
        memcpy(m, (const void*)a, (size_t)(n < cap ? n : cap) * sizeof *m);
        return n < cap ? n : cap;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static uint32_t g_wvIds[256]; static int g_wvIdN;  // the last battle's placements (g_wvLock)
// The placements of the ids: how many have a character (alive or a body); take = the died mark of those without one goes. Returns -1 = not readable.
static __attribute__((noinline)) int WvPlaces(const uint32_t* id, int n, int take, int* taken) {
    uint64_t cm = 0, c0 = 0, reg = 0, arr = 0, cnt = 0; int used = 0;
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &reg) || !reg || !Rd64(reg, &arr) || !Rd64(reg + 8, &cnt) || !arr) return -1;
    __try {
        for (uint64_t i = 0; i < cnt && i < 65536; ++i) {
            const uint32_t r = *(volatile uint32_t*)(arr + i * 16); int k = 0;
            while (k < n && id[k] != r) ++k;
            const uint64_t w = k < n ? *(volatile uint64_t*)(arr + i * 16 + 8) : 0;
            if (!w) continue;
            if (*(volatile uint64_t*)w) ++used;
            else if (take && *(volatile uint8_t*)(w + g_wvG.died)) { *(volatile uint8_t*)(w + g_wvG.died) = 0; ++*taken; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return used;
}
static void WvFresh(void) {  // right after the request, before the first enemy is woken
    static WvMember m[256]; uint32_t id[256]; int st = 0, taken = 0; const int n = WvRead(m, 256, &st);
    for (int i = 0; i < n; ++i) id[i] = m[i].id;
    const int used = n > 0 ? WvPlaces(id, n, 1, &taken) : 0;
    Log("BOSSES waves: %d enemies anew, %d died marks taken back, %d placements still have a character", n, taken, used);
}
static __attribute__((noinline)) int WvStart(uint64_t vm) {  // the scroll's own request, with the script's stack as it was
    WvStack k;
    if (!WvStackRead(vm, &k)) return 0;
    __try {
        ((uint64_t (*)(uint64_t))g_wvG.ask)(vm);
        *(volatile uint16_t*)(k.inner + 0xA6) = k.base; *(volatile uint64_t*)k.countAt = k.count;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uint64_t h_wv_won(uint64_t vm, uint64_t b, uint64_t c, uint64_t d) {  // the script's thread
    AcquireSRWLockExclusive(&g_wvLock);
    const uint64_t now = GetTickCount64();
    const int ask = (!WvLook(&g_wv, now) || WvPlaces(g_wvIds, g_wvIdN, 0, 0) <= 0) && WvAsk(&g_wv, now), round = g_wv.rounds;
    ReleaseSRWLockExclusive(&g_wvLock);
    if (ask) { const int ok = WvStart(vm); Log("BOSSES waves: round %d asked for: %s", round + 1, ok ? "called" : "the call FAILED"); if (ok) WvFresh(); }
    const uint64_t r = g_wvG.orig(vm, b, c, d);
    const int won = WvTop(vm, -1);
    if (won < 0) return r;
    AcquireSRWLockExclusive(&g_wvLock);
    const int was = g_wv.state, say = WvAnswer(&g_wv, won, GetTickCount64()), is = g_wv.state, rounds = g_wv.rounds, left = g_wv.left;
    ReleaseSRWLockExclusive(&g_wvLock);
    if (say != won) WvTop(vm, say);
    if (was != is && (won || is == N3_WV_READY || is == N3_WV_LAST))
        Log(is == N3_WV_REFUSED ? "BOSSES waves: REFUSED, the game still says won (round %d, %d left): the script goes on" :
            is == N3_WV_GAP && was == N3_WV_READY ? "BOSSES waves: round %d WON, %d more to come" : is == N3_WV_OFF ? "BOSSES waves: round %d WON, the last one (%d left): the script goes on" :
            is == N3_WV_GAP ? "BOSSES waves: still won right after the request (round %d, %d left), asked again shortly" : "BOSSES waves: the game took it back, round %d + 1 runs (%d left)", rounds, left);
    return r;
}

// ---- finding them (own thread, once)
static __attribute__((noinline)) uintptr_t WvFindIn(const uint8_t* lo, const uint8_t* hi, const void* nb, size_t n, size_t align) {
    __try {
        for (const uint8_t* f = lo; f + n <= hi && (f = (const uint8_t*)memchr(f, *(const uint8_t*)nb, (size_t)(hi - f) - n + 1)) != 0; ++f)
            if ((uintptr_t)f % align == 0 && !memcmp(f, nb, n)) return (uintptr_t)f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
static uintptr_t WvFind(uintptr_t from, uintptr_t end, const void* nb, size_t n, size_t align) {
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t a = from, next; a < end && VirtualQuery((void*)a, &m, sizeof m); a = next) {
        next = (uintptr_t)m.BaseAddress + m.RegionSize;
        if (next <= a) break;
        if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) continue;
        const uintptr_t f = WvFindIn((const uint8_t*)a, (const uint8_t*)(next < end ? next : end), nb, n, align);
        if (f) return f;
    }
    return 0;
}
static __attribute__((noinline)) uintptr_t WvEntry(uintptr_t row, uintptr_t end, const char* name) {  // {char* name, fn*}
    uint64_t nm = 0, fn = 0;
    if (!Rd64(row, &nm) || !Rd64(row + 8, &fn) || nm <= B || nm >= end || fn <= B || fn >= end) return 0;
    __try { return strncmp((const char*)nm, name, 64) ? 0 : (uintptr_t)fn; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static const char* WvSetUp(void) {  // 0 = done
    static const char kAsk[] = "Emaki::RequestWaveBattle", kWon[] = "Emaki::IsClearWaveBattle";
    const uintptr_t end = B + GrNt()->OptionalHeader.SizeOfImage;
    for (uintptr_t s = B; !g_wvG.won && (s = WvFind(s, end, kAsk, sizeof kAsk, 1)) != 0; ++s) {
        const uint64_t va = s;
        for (uintptr_t row = B; !g_wvG.won && (row = WvFind(row, end, &va, 8, 8)) != 0; row += 8) {
            g_wvG.ask = WvEntry(row, end, kAsk);
            for (int i = -64; g_wvG.ask && !g_wvG.won && i <= 64; ++i) g_wvG.won = WvEntry(row + (intptr_t)i * 16, end, kWon);
        }
    }
    if (!g_wvG.won) return "the scroll's script calls are not in the game's script table";
    {   // the wave manager: mov rax,[mgr]; test; jz; cmp cx,[rax] ..
        GrPat p; const uint8_t* m = 0; int32_t d;
        if (GrParse("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 07 66 3B 08 0F 94 C0 C3 C3 66 3B 11 0F 94 C0 C3", &p) && GrScan(&p, &m) == 1) { memcpy(&d, m + 3, 4); g_wvG.mgr = (uint32_t)((uintptr_t)m + 7 + d - B); }
        else Log("BOSSES waves: the wave manager is not found: no counts in the log");  // the repeat itself does not need it
    }
    {   // is the placement's character dead: rax = [rcx]; none -> al = [rcx+died]
        GrPat p; const uint8_t* m = 0;
        if (!GrParse("48 8B 01 48 85 C0 75 07 8A 81 ?? ?? 00 00 C3 48 8B C8 E9", &p) || GrScan(&p, &m) != 1) return "the placements' died mark is not found";
        memcpy(&g_wvG.died, m + 10, 4);
    }
    static const uint8_t head[12] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x70, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x05};  // push rbx; sub rsp,170; mov rax,[..
    int chained = 0, rc = 0;
    if (B + Grva(0x239A5B0) != g_wvG.won) return "the script call's name and its code do not agree";
    if (!HookChainIf((void**)&g_wvG.orig, 0x239A5B0, head, 12, 9, (void*)h_wv_won, &chained, &rc)) return "the script call could not be hooked";
    Log("BOSSES waves: ready (request +%llX, won +%llX%s, manager +%X)", (unsigned long long)(g_wvG.ask - B), (unsigned long long)(g_wvG.won - B), chained ? " chained" : "", g_wvG.mgr);
    return 0;
}
static DWORD WINAPI WvWorker(LPVOID p) {
    (void)p;
    while (!g_ready) Sleep(100);  // the game's code is unpacked from there on
    const char* why = WvSetUp();
    if (why) { Log("BOSSES waves: off, %s", why); BsWhySet("%s", why); PSkip_Off("Bosses", "repeating a Picture Scroll's waves", NULL); }
    InterlockedExchange(&g_wvUp, why ? -1 : 2);
    return 0;
}

static int WvRepeat(int times, uint32_t gap) {
    if (times < 0 || times > 1000 || gap > 60000) { BsWhySet("bad wave request"); return 0; }
    if (g_wvUp < 0) { BsWhySet("the scroll's waves are not available on this game version"); return 0; }
    if (times && !InterlockedCompareExchange(&g_wvUp, 1, 0)) { HANDLE t = CreateThread(0, 0, WvWorker, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_wvUp, 0); }
    AcquireSRWLockExclusive(&g_wvLock); WvArm(&g_wv, times, gap); ReleaseSRWLockExclusive(&g_wvLock);
    Log("BOSSES waves: %s (%d more rounds, %u ms between)", times ? "a repeat is asked for" : "no repeat", times, gap ? gap : WV_GAP_MS);
    return 1;
}
static int WvInfo(N3WaveInfo* out) {
    WvMember m[256]; N3WaveInfo v; int st = 0, n;
    if (!out) return 0;
    const uint32_t sz = out->size && out->size < sizeof v ? out->size : (uint32_t)sizeof v;
    memset(&v, 0, sizeof v); v.size = sz;
    AcquireSRWLockShared(&g_wvLock); v.state = g_wvUp < 0 ? N3_WV_NONE : g_wv.state; v.left = g_wv.left; v.rounds = g_wv.rounds; ReleaseSRWLockShared(&g_wvLock);
    n = WvRead(m, 256, &st); v.running = n >= 0; v.members = n > 0 ? n : 0;
    for (int i = 0; i < n; ++i) { v.woken += m[i].woken != 0; v.dead += m[i].dead != 0; }
    memcpy(out, &v, sz);
    return 1;
}
static void WvTick(uint64_t now, int loading) {
    static int was = -1, dead = -1, woken = -1, wasLoading; static WvMember m[256]; int st = 0;
    (void)now;
    if (loading && !wasLoading) { AcquireSRWLockExclusive(&g_wvLock); const int off = WvLoad(&g_wv); ReleaseSRWLockExclusive(&g_wvLock); if (off) Log("BOSSES waves: the repeat is over, a loading screen"); }
    wasLoading = loading;
    if (g_wvUp != 2) return;
    const int n = loading ? -1 : WvRead(m, 256, &st); int d = 0, w = 0;
    for (int i = 0; i < n; ++i) { d += m[i].dead != 0; w += m[i].woken != 0; }
    if (n != was) {
        if (n >= 0) {
            AcquireSRWLockExclusive(&g_wvLock); for (int i = 0; i < n; ++i) g_wvIds[i] = m[i].id; g_wvIdN = n; ReleaseSRWLockExclusive(&g_wvLock);
            Log("BOSSES waves: a scroll's battle runs, %d enemies", n);
            for (int i = 0; i < n && i < 40; ++i) Log("BOSSES waves:   placement %u, wave %u, after %u", m[i].id, m[i].wave, m[i].delay);
        } else Log("BOSSES waves: no scroll's battle runs");
    } else if (n >= 0 && (d != dead || w != woken)) Log("BOSSES waves: %d of %d woken, %d dead (state %d)", w, n, d, st);
    was = n; dead = d; woken = w;
}
