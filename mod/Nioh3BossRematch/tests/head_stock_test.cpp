// TASK #163312 (regression FAIL #163306): every kHook row must install over its own stock head.
// Builds each row's site pattern on a private page, points Site() at match + d.offset (as sites.cpp does) and runs the real
// InstallSlot. The stock bytes InstallSlot compares must be pattern bytes [offset, offset+head); bbb3847e read them from
// byte 0, so the offset-8 rows (MissionUnlockedGet, ScProbe_23CBF9C) came back HC_FOREIGN and never installed.
// Build: cl /EHsc /std:c++17 /W4 /O2 [/DBR_SOULCORE=1] tests\head_stock_test.cpp  (run both: SC rows only with BR_SOULCORE=1)
#include "../../boss_rematch/common/addon.h"
#include "../../boss_rematch/common/sites_gen.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
// ---- stubs for hooks.cpp (same set as hook_patch_harness.cpp) ----
namespace addon {
Image g_img;
static uintptr_t g_fakeSite[sites::kCount];
void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}
bool Copy(void* d, uint64_t s, size_t n) {
    memcpy(d, (const void*)s, n);
    return true;
}
unsigned SiteHead(int i, const char** pattern, unsigned* offset) {
    *pattern = sites::kDefs[i].pattern;
    *offset = sites::kDefs[i].offset;
    return sites::kDefs[i].head;
}
int SiteIndex(const char* name) {
    for (int i = 0; i < sites::kCount; ++i)
        if (!strcmp(sites::kDefs[i].name, name)) return i;
    return -1;
}
uintptr_t Site(const char* name) {
    const int i = SiteIndex(name);
    return i < 0 ? 0 : g_fakeSite[i];
}
bool SiteHookedByOther(int) { return false; }
bool GroupOk(const char*, const char**) { return true; }
}  // namespace addon
#include "../../boss_rematch/hooks.cpp"

// independent pattern parse: whitespace-separated hex bytes, "??" wildcard
static int ParsePat(const char* s, uint8_t* b, bool* wild, int cap) {
    int n = 0;
    while (*s) {
        while (*s == ' ') ++s;
        if (!*s) break;
        if (n >= cap) return -1;
        unsigned v = 0;
        wild[n] = s[0] == '?';
        if (!wild[n] && sscanf_s(s, "%2x", &v) != 1) return -1;
        b[n++] = (uint8_t)v;
        while (*s && *s != ' ') ++s;
    }
    return n;
}

int main() {
    // arena = fake image; InstallSlot puts its thunk page within rel32 reach of it
    const size_t kArena = 1 << 20;
    auto* img = (uint8_t*)VirtualAlloc(nullptr, kArena, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img) return 2;
    addon::g_img.base = (uintptr_t)img;
    addon::g_img.end = (uintptr_t)img + kArena;
    static addon::Slot slots[sites::kCount];
    int rows = 0, bad = 0, offsetRows = 0;
    for (int i = 0; i < sites::kCount; ++i) {
        const sites::Def& d = sites::kDefs[i];
        if (d.kind != sites::kHook) continue;
        ++rows;
        uint8_t pat[256];
        bool wild[256];
        const int n = ParsePat(d.pattern, pat, wild, 256);
        if (n < 0 || d.offset + d.head > n) {
            printf("FAIL %-32s pattern %d bytes < offset %u + head %u\n", d.name, n, d.offset, d.head);
            ++bad;
            continue;
        }
        bool headWild = false;
        for (unsigned k = 0; k < d.head; ++k) headWild |= wild[d.offset + k];
        if (headWild) {
            printf("FAIL %-32s wildcard in the head bytes\n", d.name);
            ++bad;
            continue;
        }
        // one 512-byte cell per row; the site keeps the real rva's offset inside a 16-byte line (straddle cases stay real)
        uint8_t* cell = img + 512 * (size_t)i;
        memset(cell, 0xCC, 512);
        uint8_t* site = cell + 128 + (d.rva & 15);
        uint8_t* match = site - d.offset;
        for (int k = 0; k < n; ++k) match[k] = wild[k] ? 0x00 : pat[k];
        addon::g_fakeSite[i] = (uintptr_t)site;
        if (d.offset) ++offsetRows;
        slots[i].site = i;
        const char* r = addon::InstallSlot(slots[i]);
        int32_t rel = 0;
        memcpy(&rel, site + 1, 4);
        const uint8_t* to = site + 5 + rel;
        // the thunk must hand back the relocated stock head: stub exit = pattern bytes [offset, offset+head)
        if (r || site[0] != 0xE9 || !slots[i].installed) {
            printf("FAIL %-32s offset %u head %u: %s\n", d.name, d.offset, d.head, r ? r : "no E9 written");
            ++bad;
        } else {
            bool found = false;  // the relocated head lives in the thunk: search the thunk for pattern[offset..offset+head)
            for (int k = 0; k + (int)d.head <= (int)addon::kThunk && !found; ++k) found = !memcmp(to + k, pat + d.offset, d.head);
            if (!found) {
                printf("FAIL %-32s thunk has no relocated stock head\n", d.name);
                ++bad;
            } else {
                printf("PASS %-32s offset %u head %u\n", d.name, d.offset, d.head);
            }
        }
    }
    printf("head_stock_test: %d kHook rows (%d with offset), %d failed (BR_SOULCORE=%d)\n", rows, offsetRows, bad, BR_SOULCORE);
    return bad ? 1 : 0;
}
