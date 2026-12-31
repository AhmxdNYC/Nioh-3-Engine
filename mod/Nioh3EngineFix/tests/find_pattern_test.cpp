// find_pattern_test.cpp - FindPattern with a pattern that did not parse (M3 behaviour change 3, #161490). Not a game test.
// It ran with an empty anchor, which "matched" at every byte (2 = ambiguous).
#include "../src/patcher.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace patcher;

static int g_fail = 0;
#define CHECK(c, what)                                                    \
    do {                                                                  \
        const bool ok_ = (c);                                             \
        printf("%s %s\n", ok_ ? "ok  " : "FAIL", what);                   \
        if (!ok_) ++g_fail;                                               \
    } while (0)

int main() {
    // FindPattern with a pattern whose parse failed ("4G" is not hex): before, every byte matched -> 2
    {
        std::vector<uint8_t> buf(4096, 0x90);
        const uint8_t w1[] = {0x33, 0xC9, 0x41, 0x0F, 0xB6, 0x06};
        memcpy(buf.data() + 100, w1, sizeof w1);
        std::vector<Range> rs{{buf.data(), buf.size()}};
        uint8_t* first = nullptr;
        Pattern bad;
        const bool parsed = ParsePattern("33 C9 4G 0F", bad);
        CHECK(!parsed, "ParsePattern refuses a bad hex pair");
        CHECK(FindPattern(bad, rs, &first) == 0 && !first, "FindPattern: an unparsed pattern matches nothing");
        Pattern good;
        CHECK(ParsePattern("33 C9 41 0F B6 06", good) && FindPattern(good, rs, &first) == 1 && first == buf.data() + 100,
              "FindPattern: a good pattern still finds its one match");
    }
    printf("%s\n", g_fail ? "FIND PATTERN TEST: FAILED" : "FIND PATTERN TEST: ALL OK");
    return g_fail ? 1 : 0;
}
