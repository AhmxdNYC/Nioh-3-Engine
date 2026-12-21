// supported_test.cpp - report #300: the "supported:" word follows the pattern checks, not the build table (crash_guards/supported_calc.h).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../../crash_guards/supported_calc.h"

int main() {
    char b[128];
    supported::Format(true, false, 0, 0, b, sizeof b);  // report #300: 3.00.01, not the table's build, no skipped line
    assert(strcmp(b, "yes (patterns found)") == 0);
    supported::Format(true, true, 0, 0, b, sizeof b);  // the patch table's own build
    assert(strcmp(b, "yes") == 0);
    supported::Format(true, false, 2, 0, b, sizeof b);
    assert(strcmp(b, "partly (2 features off: pattern not found - see the 'skipped' lines)") == 0);
    supported::Format(true, true, 1, 3, b, sizeof b);  // a feature off counts even on the table's build
    assert(strcmp(b, "partly (1 feature off: pattern not found - see the 'skipped' lines)") == 0);
    supported::Format(true, false, 0, 1, b, sizeof b);
    assert(strcmp(b, "yes (patterns found; 1 game address not found - see the 'skipped' lines)") == 0);
    supported::Format(true, false, -1, -5, b, sizeof b);  // bad counts read as none
    assert(strcmp(b, "yes (patterns found)") == 0);
    supported::Format(false, true, 0, 0, b, sizeof b);
    assert(strcmp(b, "unknown (no PE header)") == 0);
    for (int f = 0; f < 3; ++f)  // the old "NO" never comes back
        for (int a = 0; a < 3; ++a) {
            supported::Format(true, false, f, a, b, sizeof b);
            assert(strstr(b, "NO") == nullptr);
        }
    char s[8];
    supported::Format(true, false, 0, 0, s, sizeof s);  // truncates, stays terminated
    assert(strlen(s) == 7);
    assert(supported::Format(true, false, 0, 0, nullptr, 4) == 0);
    printf("supported_test: ALL PASSED\n");
    return 0;
}
