// dump_file.h - a game dump that a test reads (path = the file, never only its folder). Not there: one line that every test prints alike.
// Somebody who set NIOH3_DUMPS wants these tests to run, so a dump that is missing there ends the test with 1.
#pragma once
#include <stdio.h>
#include <stdlib.h>
static FILE* DumpOpen(const char* path) {
    FILE* f = path ? fopen(path, "rb") : 0;
    if (f) return f;
    const char* set = getenv("NIOH3_DUMPS");
    printf(set && *set ? "FAILED: NIOH3_DUMPS is set, but %s not found\n" : "SKIPPED: %s not found\n", path ? path : "the dump (no path given)");
    fflush(stdout);
    if (set && *set) exit(1);
    return 0;
}
