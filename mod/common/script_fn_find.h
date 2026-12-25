// script_fn_find.h - the game's own script functions by NAME: its tables hold pairs (name, function). For each wanted name the one place inside the function
// that matches the bytes given is returned, so no game address is needed. Any thread, one pass over the image, meant to run once. Needs mod_base.h (B).
#ifndef N3_SCRIPT_FN_FIND_H
#define N3_SCRIPT_FN_FIND_H
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "player_style_calc.h"  // N3PsPlace, N3ScriptFn
#define N3SF_MAX 8
// at[n]: the places, 0 = not on this game version. All names start with "Player::".
static __attribute__((noinline)) void N3ScriptFns(const N3ScriptFn* f, int n, const uint8_t** at) {
    __try {
        const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
        const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
        const uint64_t lo = B, hi = B + nt->OptionalHeader.SizeOfImage;
        uint64_t str[N3SF_MAX] = {0};
        if (n > N3SF_MAX) return;
        for (int pass = 0; pass < 2; ++pass)  // the names, then who points at them
            for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
                if ((sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sh[k].Characteristics & IMAGE_SCN_MEM_READ) || sh[k].Misc.VirtualSize < 64) continue;
                const uint8_t *p = (const uint8_t*)(B + sh[k].VirtualAddress), *e = p + sh[k].Misc.VirtualSize - 40;
                if (!pass) {
                    for (++p; p < e; ++p) {
                        if (*p != 'P' || p[-1] || memcmp(p, "Player::", 8)) continue;
                        for (int i = 0; i < n; ++i) if (!str[i] && !strcmp((const char*)p, f[i].name)) str[i] = (uint64_t)p;
                    }
                } else {
                    for (const uint64_t* q = (const uint64_t*)(((uintptr_t)p + 7) & ~(uintptr_t)7); (const uint8_t*)q < e; ++q) {
                        if (*q <= lo || *q >= hi) continue;
                        for (int i = 0; i < n; ++i)
                            if (*q == str[i] && !at[i] && q[1] > lo && q[1] < hi - N3PS_LOOK) at[i] = N3PsPlace((const uint8_t*)q[1], N3PS_LOOK, f[i].pat);
                    }
                }
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) { memset(at, 0, (size_t)n * sizeof *at); }
}
#endif
