// knownsite_test.cpp - #203880: the known-build fast path (knownsite::Matches, used by Resolve in dllmain.cpp) takes a
// site only when the pattern AND the exact original bytes match. Another mod's rel32 hook inside a wildcard span must
// make it fall through (the full path then logs "original bytes differ ... (skipped)"). No game needed.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/knownsite.h"

static int g_fail = 0;
#define CHECK(c)                                                                     \
    do {                                                                             \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } \
    } while (0)

int main() {
    // pattern: 48 8B CB E8 ?? ?? ?? ?? 84 C0  (call rel32 wildcarded); the site patches the 5-byte call at offset 3
    const uint8_t bytes[] = {0x48, 0x8B, 0xCB, 0xE8, 0, 0, 0, 0, 0x84, 0xC0};
    const uint8_t wild[] = {0, 0, 0, 0, 1, 1, 1, 1, 0, 0};
    const size_t plen = sizeof bytes;
    const uint8_t orig[] = {0xE8, 0x10, 0x20, 0x30, 0x00};  // the game's own call target
    uint8_t image[32] = {};
    const uint8_t stock[] = {0x48, 0x8B, 0xCB, 0xE8, 0x10, 0x20, 0x30, 0x00, 0x84, 0xC0};
    std::memcpy(image + 4, stock, sizeof stock);

    // 1) stock game bytes: fast path takes it
    CHECK(knownsite::Matches(image + 4, bytes, wild, plen, 3, 5, orig));

    // 2) another mod rewrote the call into its own E9 jmp rel32: the opcode byte breaks the pattern -> fall through
    uint8_t hooked[32];
    std::memcpy(hooked, image, sizeof image);
    hooked[4 + 3] = 0xE9;
    CHECK(!knownsite::Matches(hooked + 4, bytes, wild, plen, 3, 5, orig));

    // 3) another mod kept E8 but re-pointed the rel32 (all wildcard bytes): the pattern alone still matches, the
    //    exact original-bytes check must reject it (the #203880 bug: v1.9.31 patched over this hook)
    std::memcpy(hooked, image, sizeof image);
    hooked[4 + 4] = 0xAA; hooked[4 + 5] = 0xBB; hooked[4 + 6] = 0xCC; hooked[4 + 7] = 0x7F;
    bool patternOnly = true;
    for (size_t k = 0; k < plen; ++k)
        if (!wild[k] && hooked[4 + k] != bytes[k]) patternOnly = false;
    CHECK(patternOnly);  // proves this case passes the old pattern-only check
    CHECK(!knownsite::Matches(hooked + 4, bytes, wild, plen, 3, 5, orig));

    // 4) a changed non-wild pattern byte outside the site: rejected
    std::memcpy(hooked, image, sizeof image);
    hooked[4 + 9] = 0xC1;
    CHECK(!knownsite::Matches(hooked + 4, bytes, wild, plen, 3, 5, orig));

    // 5) bad spans never read out of range: offset+len beyond the pattern, null inputs
    CHECK(!knownsite::Matches(image + 4, bytes, wild, plen, 8, 5, orig));
    CHECK(!knownsite::Matches(image + 4, bytes, wild, plen, 11, 0, orig));
    CHECK(!knownsite::Matches(nullptr, bytes, wild, plen, 3, 5, orig));
    CHECK(!knownsite::Matches(image + 4, bytes, wild, plen, 3, 5, nullptr));

    // 6) a site with no wildcards in its span (plain byte patch): stock passes, one changed byte fails
    const uint8_t orig2[] = {0x84, 0xC0};
    CHECK(knownsite::Matches(image + 4, bytes, wild, plen, 8, 2, orig2));
    std::memcpy(hooked, image, sizeof image);
    hooked[4 + 8] = 0x85;
    CHECK(!knownsite::Matches(hooked + 4, bytes, wild, plen, 8, 2, orig2));

    if (g_fail) { std::printf("%d FAILED\n", g_fail); return 1; }
    std::printf("knownsite: ALL OK (6 cases)\n");
    return 0;
}
