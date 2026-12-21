// sentinel_test.cpp - the decrypt-wait sentinels (M3 behaviour change 3, #161490). Not a game test.
// dllmain ignored ParsePattern's result for the first sentinel and dereferenced sentinels[0] unchecked; FindPattern then
// ran with an empty anchor, which "matched" at every byte (2 = ambiguous), so an unknown build could never see its code
// as decrypted. run_sentinel_test.py builds this with src/patcher.cpp (or --source, the pre-fix one: then only the
// FindPattern part is built, NO_SENTINELS).
#include "../src/patcher.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace patcher;

static int g_fail = 0;
#define CHECK(c, what)                                                    \
    do {                                                                  \
        const bool ok_ = (c);                                             \
        printf("%s %s\n", ok_ ? "ok  " : "FAIL", what);                   \
        if (!ok_) ++g_fail;                                               \
    } while (0)

static std::string g_log;
static void Log(const char* fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_log += b;
    g_log += "\n";
}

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
#ifndef NO_SENTINELS
    std::vector<gen::Site> sites(gen::kSites, gen::kSites + gen::kNumSites);
    {
        g_log.clear();
        const Sentinels s = DecryptSentinels(sites.data(), (int)sites.size(), &Log);
        bool all = true;
        for (const gen::Site* p : s.site) all = all && p;
        CHECK(all && s.patOk && g_log.empty(), "real site table: 4 sentinels, pattern parses, nothing logged");
        CHECK(s.site[0] && !strcmp(s.site[0]->id, "W1"), "first sentinel is W1");
    }
    {
        g_log.clear();
        std::vector<gen::Site> b = sites;
        for (auto& x : b)
            if (!strcmp(x.id, "W1")) x.pattern = "33 C9 4G 0F";
        const Sentinels s = DecryptSentinels(b.data(), (int)b.size(), &Log);
        CHECK(!s.patOk && g_log.find("pattern does not parse") != std::string::npos, "bad first pattern: patOk false + logged");
    }
    {
        g_log.clear();
        std::vector<gen::Site> b;
        for (const auto& x : sites)
            if (strcmp(x.id, "W1") && strcmp(x.id, "P1") && strcmp(x.id, "L1") && strcmp(x.id, "P3g")) b.push_back(x);
        const Sentinels s = DecryptSentinels(b.data(), (int)b.size(), &Log);
        CHECK(!s.site[0] && !s.patOk && g_log.find("site missing") != std::string::npos &&
                  g_log.find("only 0 of 4") != std::string::npos,
              "no sentinel in the table: no dereference, patOk false + logged");
    }
#endif
    printf("%s\n", g_fail ? "SENTINEL TEST: FAILED" : "SENTINEL TEST: ALL OK");
    return g_fail ? 1 : 0;
}
