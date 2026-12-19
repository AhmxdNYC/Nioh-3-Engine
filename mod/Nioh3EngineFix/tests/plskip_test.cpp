// plskip_test.cpp - PL boot-library skip reasons (perf/psojournal_plskip_calc.h, GH #291): line text + verdict (no D3D).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../../perf/psojournal_plskip_calc.h"

int main() {
    using namespace pj::plskip;
    char t[400];
    Counts c;
    assert(Text(t, sizeof t, c) == 0 && t[0] == 0);  // nothing passed over: no line
    assert(Verdict(17286, 0, c) && strstr(Verdict(17286, 0, c), "mixed"));
    assert(!Verdict(17286, 17000, c) && !Verdict(0, 0, c));
    // report #291 shape: every boot create's PSO owned by another device (a wrapper), the library new
    c.owner = 17286;
    c.newlib = 17286;
    assert(Text(t, sizeof t, c) > 0);
    assert(strcmp(t, "PL: boot creates passed over: 17286 PSO of another device than the library's (owner check), 17286 lookup "
                     "skipped: new library") == 0);
    assert(strstr(Verdict(17286, 0, c), "device wrapper"));
    // other single causes
    Counts p;
    p.prep = 9000;
    assert(strstr(Verdict(17286, 0, p), "serialized"));
    Counts q;
    q.phase = 17000;
    assert(strstr(Verdict(17286, 0, q), "closed"));
    // every reason named, in order, and the text never overruns a small buffer
    Counts all;
    all.prep = 1, all.hr = 2, all.phase = 3, all.lib1 = 4, all.qi = 5, all.owner = 6, all.newlib = 7, all.dev = 8, all.noload = 9;
    assert(Text(t, sizeof t, all) > 0);
    assert(strstr(t, "6 PSO of another device") < strstr(t, "8 lookup from another device") &&
           strstr(t, "8 lookup from another device") < strstr(t, "1 desc not serialized") && strstr(t, "2 engine create failed") &&
           strstr(t, "4 stream desc without PipelineLibrary1") && strstr(t, "3 library already closed") &&
           strstr(t, "5 not a pipeline state") && strstr(t, "7 lookup skipped: new library") &&
           strstr(t, "9 lookup skipped: library not on the PSO owner device"));
    char small[24];
    Text(small, sizeof small, all);
    assert(strlen(small) < sizeof small);
    printf("plskip_test: PASS\n");
    return 0;
}
