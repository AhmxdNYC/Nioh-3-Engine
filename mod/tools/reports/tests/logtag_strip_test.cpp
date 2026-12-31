// Build: py -m ziglang c++ -std=c++17 mod/crash_guards/tests/logtag_strip_test.cpp -o build/logtag_strip_test.exe
#include "../src/logtag_strip.h"
#include <cstdio>
#include <cstring>
static int fails = 0;
static void eq(const char* in, const char* want) {
    char b[256];
    const char* got = StripLogTags(in, b, sizeof b);
    if (strcmp(got, want)) { ++fails; printf("FAIL '%s' -> '%s' (want '%s')\n", in, got, want); }
}
int main() {
    eq("[12:00:00.123] [training][info][rush] FIGHT start", "[12:00:00.123] FIGHT start");
    eq("[12:00:00.123] [loader][warn][update] Loader: X skipped", "[12:00:00.123] Loader: X skipped");
    eq("[12:00:00.123] FIGHT start", "[12:00:00.123] FIGHT start");                   // untagged: unchanged
    eq("[12:00:00.123] [x] one group is text", "[12:00:00.123] [x] one group is text");  // needs 2+ groups
    eq("no stamp [a][b] text", "no stamp [a][b] text");
    eq("", "");
    char tiny[8];
    const char* in = "[12:00:00.123] [a][b][c] long message";
    if (StripLogTags(in, tiny, sizeof tiny) != in) { ++fails; puts("FAIL tiny buffer must return the input"); }
    printf(fails ? "logtag_strip_test: %d FAILED\n" : "logtag_strip_test: all OK\n", fails);
    return fails != 0;
}
