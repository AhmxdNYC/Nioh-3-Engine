// help_wrap_test.cpp - offline proof for the mod menu help word-wrap (TASK #193290).
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/help_wrap.h"

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

using helpwrap::kLineCap;
using helpwrap::Wrap;
constexpr size_t kCols = 58;

static std::string Rep(char c, size_t n) { return std::string(n, c); }

// every line fits the column limit; joining the lines with spaces gives the words back (minus a trailing '..')
static void CheckFits(char (*l)[kLineCap], int n, size_t cols, const char* what) {
    for (int i = 0; i < n; ++i) CHECK(strlen(l[i]) <= cols, "%s: line %d is %zu > %zu", what, i, strlen(l[i]), cols);
}

int main() {
    char l[8][kLineCap];
    // empty / null / all spaces
    CHECK(Wrap("", kCols, 4, l) == 0, "empty");
    CHECK(Wrap(nullptr, kCols, 4, l) == 0, "null");
    CHECK(Wrap("     ", kCols, 4, l) == 0, "spaces");
    CHECK(Wrap("abc", kCols, 0, l) == 0, "cap 0");
    // 57 / 58 chars: one line, unchanged
    for (size_t n : {57u, 58u}) {
        std::string s = Rep('a', 20) + " " + Rep('b', n - 21);
        CHECK(Wrap(s.c_str(), kCols, 4, l) == 1 && s == l[0], "%zu chars must stay one line, got '%s'", n, l[0]);
    }
    // 58 chars plus trailing spaces: still one line, no '..'
    {
        std::string s = Rep('a', 58) + "   ";
        CHECK(Wrap(s.c_str(), kCols, 1, l) == 1 && Rep('a', 58) == l[0], "trailing spaces");
    }
    // 59 chars with a space: breaks at the space, nothing lost
    {
        std::string s = Rep('a', 30) + " " + Rep('b', 28);  // 59
        int n = Wrap(s.c_str(), kCols, 4, l);
        CHECK(n == 2 && Rep('a', 30) == l[0] && Rep('b', 28) == l[1], "59 chars: n=%d '%s' / '%s'", n, l[0], l[1]);
    }
    // a space exactly at column 58 (index 58): first line is the full 58 chars
    {
        std::string s = Rep('a', 58) + " tail";
        int n = Wrap(s.c_str(), kCols, 4, l);
        CHECK(n == 2 && Rep('a', 58) == l[0] && std::string("tail") == l[1], "space at col 58: '%s' / '%s'", l[0], l[1]);
    }
    // one word longer than a line: hard split, no characters lost
    {
        std::string s = Rep('x', 130);
        int n = Wrap(s.c_str(), kCols, 4, l);
        CHECK(n == 3, "long word lines %d", n);
        CheckFits(l, n, kCols, "long word");
        CHECK(std::string(l[0]) + l[1] + l[2] == s, "long word lost chars");
    }
    // real help text: words survive, every line fits
    {
        const char* s = "Pauses only during a living boss fight: open-world bosses and Training addon fights stop the game while the mod "
                        "menu is open, so nothing hits you while you change settings.";
        int n = Wrap(s, kCols, 4, l);
        CheckFits(l, n, kCols, "help");
        std::string j;
        for (int i = 0; i < n; ++i) j += (i ? " " : "") + std::string(l[i]);
        CHECK(j == s, "help rejoin differs:\n'%s'", j.c_str());
        CHECK(!strstr(l[n - 1], ".."), "no '..' when it all fits");
    }
    // cap reached with text left: last line ends with '..' and still fits
    {
        std::string s;
        for (int i = 0; i < 60; ++i) s += "word ";
        int n = Wrap(s.c_str(), kCols, 3, l);
        CHECK(n == 3, "cap lines %d", n);
        CheckFits(l, n, kCols, "cap");
        size_t k = strlen(l[2]);
        CHECK(k >= 2 && !strcmp(l[2] + k - 2, ".."), "cap: last line '%s' must end with '..'", l[2]);
        CHECK(!strstr(l[0], "..") && !strstr(l[1], ".."), "only the last line gets '..'");
    }
    // cap reached exactly (text ends on the last line): no '..'
    {
        std::string s = Rep('a', 50) + " " + Rep('b', 58);
        int n = Wrap(s.c_str(), kCols, 2, l);
        CHECK(n == 2 && Rep('b', 58) == l[1], "exact cap: '%s'", l[1]);
    }
    // cap 1 with a long unbroken word: hard split + '..' in 58 columns
    {
        std::string s = Rep('z', 100);
        int n = Wrap(s.c_str(), kCols, 1, l);
        CHECK(n == 1 && strlen(l[0]) == kCols && Rep('z', 56) + ".." == l[0], "cap1 long word '%s'", l[0]);
    }
    // multiple spaces between words do not produce empty lines
    {
        int n = Wrap("alpha      beta", 8, 4, l);
        CHECK(n == 2 && !strcmp(l[0], "alpha") && !strcmp(l[1], "beta"), "multi-space n=%d '%s' '%s'", n, l[0], l[1]);
    }
    printf(g_fail ? "help_wrap_test: %d FAILED\n" : "help_wrap_test: ALL PASSED\n", g_fail);
    return g_fail ? 1 : 0;
}
