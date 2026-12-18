// foreignjump_test.cpp - TASK #197728: our entry hooks chain onto a third-party hook that got the function head first.
// A fake game function (10-byte head like 0x66C4A8: two 5-byte instructions, then the body) is hooked first by a "foreign"
// module in each jump form hook libraries use (MinHook E9 + stock tail kept, FF 25 abs64, mov rax/jmp rax, mov r11/jmp r11,
// push/mov/ret), then by us with HcChainHead. The site is CALLED: PASS = foreign detour + our detour + the game body all run,
// ours outermost, and the bytes past our 5-byte E9 are left as the foreign module wrote them. Plus: stock head = no chain,
// unknown bytes = HC_FOREIGN, HcForeignJump finds nothing in a stock head.
// Build: cl /nologo /EHsc /std:c++17 /W4 /O2 foreignjump_test.cpp
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "../hookchain.h"

static int g_fail = 0;
static std::string g_rec;
static void Check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_fail;
}

// game: mov eax,1 ; mov ecx,2 ; add eax,ecx ; ret  -> 3. Head = the first 10 bytes (two whole instructions).
static const uint8_t kGame[] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xB9, 0x02, 0x00, 0x00, 0x00, 0x01, 0xC8, 0xC3};
typedef int (*Fn)();
static Fn g_foreignTramp, g_ourTramp;
static int ForeignDetour() { g_rec += 'F'; return g_foreignTramp(); }
static int OurDetour() { g_rec += 'O'; return g_ourTramp(); }

struct Back { uint8_t* tramp; uint8_t* site; unsigned head; };
static void OurBack(void* ctx, const uint8_t* head, int chained, uintptr_t prev) {  // the same exit BossRematch's thunk writes
    Back& b = *(Back*)ctx;
    uint8_t* o = b.tramp;
    uint64_t to = chained ? (uint64_t)prev : (uint64_t)(b.site + b.head);
    if (!chained) { memcpy(o, head, b.head); o += b.head; }
    o[0] = 0xFF; o[1] = 0x25; memset(o + 2, 0, 4); memcpy(o + 6, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), b.tramp, 64);
}

static void AbsJmp(uint8_t* o, uint64_t to) { o[0] = 0xFF; o[1] = 0x25; memset(o + 2, 0, 4); memcpy(o + 6, &to, 8); }

// form: 0 none, 1 E9 (MinHook: relay near the site, stock tail kept), 2 FF25 abs, 3 mov rax, 4 mov r11, 5 push/ret
static void Case(int form, const char* name) {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    uint8_t* site = page + 0x100;
    memcpy(site, kGame, sizeof kGame);
    memset(site + sizeof kGame, 0xCC, 16);
    // foreign trampoline: its relocated head (it covered 5 bytes for E9, else the 10-byte head... a 14-byte form covers the
    // whole fake function, so it relocates all of it) then back to the site.
    uint8_t* ft = page + 0x400;
    const unsigned fcover = form == 1 ? 5 : form ? (unsigned)sizeof kGame : 0;
    if (form) {
        memcpy(ft, site, fcover);
        if (fcover < sizeof kGame) AbsJmp(ft + fcover, (uint64_t)(site + fcover));
        g_foreignTramp = (Fn)ft;
        const uint64_t det = (uint64_t)&ForeignDetour;
        uint8_t w[16];
        memset(w, 0x90, 16);
        if (form == 1) {
            uint8_t* relay = page + 0x600;
            AbsJmp(relay, det);
            HcRel32(site, (uintptr_t)relay, 0xE9, w);
            memcpy(site, w, 5);  // MinHook: only the 5 bytes; the stock tail (B9 02 00 00 00) stays
        } else if (form == 2) {
            AbsJmp(site, det);
        } else if (form == 3) {
            site[0] = 0x48; site[1] = 0xB8; memcpy(site + 2, &det, 8); site[10] = 0xFF; site[11] = 0xE0;
        } else if (form == 4) {
            site[0] = 0x49; site[1] = 0xBB; memcpy(site + 2, &det, 8); site[10] = 0x41; site[11] = 0xFF; site[12] = 0xE3;
        } else {
            const uint32_t lo = (uint32_t)det, hi = (uint32_t)(det >> 32);
            site[0] = 0x68; memcpy(site + 1, &lo, 4); site[5] = 0xC7; site[6] = 0x44; site[7] = 0x24; site[8] = 0x04; memcpy(site + 9, &hi, 4); site[13] = 0xC3;
        }
    }
    uint8_t after[16];
    memcpy(after, site, 16);
    // ours: stub (near) -> OurDetour; its trampoline = exit written by OurBack
    uint8_t* stub = page + 0x800;
    AbsJmp(stub, (uint64_t)&OurDetour);
    Back b = {page + 0xA00, site, 10};
    g_ourTramp = (Fn)b.tramp;
    int chained = -1;
    uintptr_t prev = 0;
    FlushInstructionCache(GetCurrentProcess(), page, 0x10000);
    const int r = HcChainHead(site, kGame, 10, (uintptr_t)stub, OurBack, &b, &chained, &prev);
    g_rec.clear();
    const int v = r == HC_OK ? ((Fn)site)() : -1;
    char line[256];
    const bool wantChain = form != 0;
    const bool ok = r == HC_OK && chained == (int)wantChain && v == 3 && g_rec == (wantChain ? "OF" : "O") &&
                    (!wantChain || !memcmp(site + 5, after + 5, 11));
    snprintf(line, sizeof line, "%-28s rc=%d chained=%d result=%d ran=%s tail kept=%s", name, r, chained, v, g_rec.c_str(),
             !wantChain ? "n/a" : !memcmp(site + 5, after + 5, 11) ? "yes" : "NO");
    Check(ok, line);
    VirtualFree(page, 0, MEM_RELEASE);
}

int main() {
    uintptr_t d = 0;
    Check(HcForeignJump(kGame, kGame, &d) == 0, "stock head is no foreign jump");
    Case(0, "stock head (no foreign hook)");
    Case(1, "MinHook E9 + stock tail");
    Case(2, "FF 25 abs64");
    Case(3, "mov rax; jmp rax");
    Case(4, "mov r11; jmp r11");
    Case(5, "push; mov [rsp+4]; ret");
    {  // unknown bytes over the head: refuse (never overwrite what we cannot chain to)
        uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        memset(page, 0xCC, 0x1000);
        Back b = {page + 0x200, page, 10};
        int ch = 0;
        uintptr_t pv = 0;
        const int r = HcChainHead(page, kGame, 10, (uintptr_t)(page + 0x100), OurBack, &b, &ch, &pv);
        Check(r == HC_FOREIGN && page[0] == 0xCC, "unknown head bytes -> HC_FOREIGN, site untouched");
        VirtualFree(page, 0, MEM_RELEASE);
    }
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
