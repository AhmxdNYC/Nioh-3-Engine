// build_name_test.cpp - GH #293: the report's "exe base:" line names the game build (crash_guards/build_name_calc.h).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../../crash_guards/build_name_calc.h"
#include "../src/patches_gen.h"

static_assert(gen::kBuildTimestamp == N3KB_STAMP, "known_build.h N3KB_STAMP must be the build EngineFix's patch table was made for");

int main() {
    char b[64];
    build_name::Format(true, 0x6B223E95u, N3KB_SIZE_STEAM, b, sizeof b);
    assert(strcmp(b, "3.00.02 (Steam)") == 0);  // report #293's exe (TimeDateStamp 6B223E95, SizeOfImage 0x567B000)
    build_name::Format(true, N3KB_STAMP, N3KB_SIZE_STRIPPED, b, sizeof b);
    assert(strcmp(b, "3.00.02 (no Steam wrapper)") == 0);
    build_name::Format(true, N3KB_STAMP, 0x1234000u, b, sizeof b);
    assert(strcmp(b, "3.00.02 (other size)") == 0);
    build_name::Format(true, 0x6B1FC343u, 0x5670000u, b, sizeof b);
    assert(strcmp(b, "3.00.01") == 0);
    build_name::Format(true, 0x6AA7C106u, 0x52FB000u, b, sizeof b);
    assert(strcmp(b, "2.02") == 0);
    build_name::Format(true, 0x6C000001u, 0x5700000u, b, sizeof b);
    assert(strcmp(b, "unknown build, stamp 6C000001") == 0);
    build_name::Format(false, 0, 0, b, sizeof b);
    assert(strcmp(b, "unknown build (no PE header)") == 0);
    char s[8];
    build_name::Format(true, N3KB_STAMP, N3KB_SIZE_STEAM, s, sizeof s);  // truncates, stays terminated
    assert(strlen(s) == 7);
    printf("build_name_test: ALL PASSED\n");
    return 0;
}
