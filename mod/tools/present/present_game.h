// present_game.h - what the hook site reads from the game (part of present.c), found by byte pattern only: the engine's frame counter
// (when to install, ticks of a frame) and the swapchain the engine presents (a frame-generation proxy while FSR runs). Every ?? is a
// displacement; each pattern matches exactly once in the executable sections (tests/present_patterns_test.py on the game dumps).
#pragma once

enum { PGS_GAME, PGS_FRAMES, PGS_GFX, PGS_CHAIN, PGS_N };
typedef struct { const char* name; const char* pat; const char* what; } PrSiteDef;
static const PrSiteDef kPrSites[PGS_N] = {
    // mov rdx,[GameMain]; xor eax,eax; test rdx,rdx; je; mov eax,[rdx+disp32]
    {"game", "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 06 8B 82 ?? ?? 00 00", "frame counter"},
    // the game update: add [G+frames],r12d, then its epilogue
    {"frames", "44 01 A7 ?? ?? 00 00 48 8B 5C 24 48 48 8B 6C 24 50 48 8B 74 24 58 48 83 C4 20 41 5E 41 5C 5F C3", "frame counter"},
    // mov rcx,[GfxDevice]; mov r8d,r13d; mov rdx,rbx; call
    {"gfx", "48 8B 0D ?? ?? ?? ?? 45 8B C5 48 8B D3 E8 ?? ??", "frame-generation proxy"},
    // the present thread: mov rcx,[dev+chain]; mov r8d,[dev+..]; mov edx,[dev+..]; mov rax,[rcx]; call [rax+40h] (Present)
    {"chain", "48 8B 8B ?? ?? 00 00 44 8B 83 ?? ?? 00 00 8B 93 ?? ?? 00 00 48 8B 01 FF 50 40", "frame-generation proxy"},
};
static const uint8_t* g_at[PGS_N];  // the matches, NULL = not found (yet)
static uint8_t* const* volatile g_gamePtr;  // -> GameMain*, NULL until both of its sites are found
static uint8_t* const* volatile g_gfxPtr;   // -> graphics device*, the same
static uint32_t g_framesOff, g_chainOff;    // written before their pointer: the hooks may be in already when it is found

typedef struct { uint8_t b[64], m[64]; int32_t n; } PrPat;
static void PatParse(const char* s, PrPat* p) {
    memset(p, 0, sizeof *p);
    for (; *s && p->n < 64; ++s) {
        if (*s == ' ') continue;
        if (*s != '?') {
            p->b[p->n] = (uint8_t)strtoul((char[3]){s[0], s[1], 0}, NULL, 16);
            p->m[p->n] = 1;
        }
        ++p->n;
        ++s;
    }
}
// The one match in the module's executable sections, NULL = none or more than one.
static const uint8_t* PatFind(const uint8_t* base, const char* pattern) {
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    const uint8_t* hit = NULL;
    PrPat p;
    PatParse(pattern, &p);
    __try {
        for (int32_t k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
            const uint8_t *at = base + s[k].VirtualAddress, *end;
            if (!(s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) || s[k].Misc.VirtualSize < (DWORD)p.n) continue;
            end = at + s[k].Misc.VirtualSize - p.n + 1;
            while (at < end && (at = memchr(at, p.b[0], (size_t)(end - at))) != NULL) {
                int32_t i = 1;
                while (i < p.n && (!p.m[i] || at[i] == p.b[i])) ++i;
                if (i == p.n) {
                    if (hit) return NULL;
                    hit = at;
                }
                ++at;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return NULL; }
    return hit;
}
static uint32_t PatU32(const uint8_t* at, int32_t off) {
    uint32_t v;
    memcpy(&v, at + off, 4);
    return v;
}
static uint8_t* const* PatRip(const uint8_t* at) { return (uint8_t* const*)(at + 7 + (int32_t)PatU32(at, 3)); }  // 48 8B xx disp32

static N3CodeSample CodeSample(const uint8_t* base) {  // of the largest executable section
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt), *code = NULL;
    for (int32_t k = 0; k < nt->FileHeader.NumberOfSections; ++k)
        if ((s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) && (!code || s[k].Misc.VirtualSize > code->Misc.VirtualSize)) code = &s[k];
    return n3cs_sample(code ? base + code->VirtualAddress : NULL, code ? code->Misc.VirtualSize : 0);
}
static int32_t g_searches;
// Looks for what is still missing; the game's code is unpacked some time after the start. 1 = the frame counter is known.
static int32_t GameFind(uint32_t ms) {
    static PrSearch when;
    const uint8_t* const base = (const uint8_t*)GetModuleHandleW(NULL);
    N3CodeSample s;
    if (g_gamePtr && g_gfxPtr) return 1;
    s = CodeSample(base);  // before the search: what is unpacked meanwhile counts as a change
    if (!PrSearchDue(&when, s.id, s.encrypted, ms)) return g_gamePtr != NULL;
    ++g_searches;
    for (int32_t i = 0; i < PGS_N; ++i)
        if (!g_at[i]) g_at[i] = PatFind(base, kPrSites[i].pat);
    if (g_at[PGS_GFX] && g_at[PGS_CHAIN] && !g_gfxPtr) {
        g_chainOff = PatU32(g_at[PGS_CHAIN], 3);
        g_gfxPtr = PatRip(g_at[PGS_GFX]);
    }
    if (g_at[PGS_GAME] && g_at[PGS_FRAMES] && !g_gamePtr) {
        g_framesOff = PatU32(g_at[PGS_FRAMES], 3);
        g_gamePtr = PatRip(g_at[PGS_GAME]);
    }
    return g_gamePtr != NULL;
}
// The code can be unpacked after the hooks went in (10 s after d3d12.dll and dxgi.dll when nothing was found): what is still missing is
// looked for a minute longer. What is found then is used from the next frame on.
static void GameFindLate(uint32_t t0) {
    const int32_t missing = !g_gamePtr || !g_gfxPtr;
    for (int32_t i = 0; i < 60 && !(g_gamePtr && g_gfxPtr); ++i) {
        Sleep(1000);
        GameFind(GetTickCount() - t0);
    }
    if (missing) SLOG("PRESENT: after the hooks went in: frame counter %s, engine's swapchain %s", g_gamePtr ? "found" : "not found", g_gfxPtr ? "found" : "not found");
}
static void GameReport(void) {  // once, when the search is over
    if (!g_gamePtr) {
        SLOG("PRESENT: the engine's frame counter was not found on this game version: no game updates/s, hooks go in after a fixed time");
        PSkip_Off("Present", "frame counter", NULL);
    }
    if (!g_gfxPtr) {
        SLOG("PRESENT: the engine's swapchain was not found on this game version: real frames under FSR frame generation are not told apart");
        PSkip_Off("Present", "frame-generation proxy", NULL);
    }
}

static int32_t ReadPtr(const void* at, void** out) {
    __try { *out = *(void* const volatile*)at; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return (uintptr_t)*out >= 0x10000;
}
static int32_t GameTicks(uint32_t* ticks) {
    uint8_t* const* const at = g_gamePtr;
    void* g;
    if (!at || !ReadPtr(at, &g)) return 0;
    __try { *ticks = *(const volatile uint32_t*)((const uint8_t*)g + g_framesOff); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void* GameChain(void) {  // the swapchain the engine calls Present on
    uint8_t* const* const at = g_gfxPtr;
    void *dev, *sc;
    return at && ReadPtr(at, &dev) && ReadPtr((const uint8_t*)dev + g_chainOff, &sc) ? sc : NULL;
}
