// aggmeter_test.c - pure part of src/aggmeter.h: gcc -O0 -w -Isrc tests/aggmeter_test.c -o /tmp/am -lm
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/aggmeter.h"
int main(void) {
    AqAcc a; memset(&a, 0, sizeof a), a.inMs = 10000; a.anyMs = 6000; a.eMs = 20000; a.busyMs = 4000; a.tailMs = 2000; a.stillMs = 8000; a.moveMs = 6000; a.starts = 10; a.gapSum = 4000; a.gapN = 4; a.gapMax = 1800; a.nSum = 20; a.nSamp = 10;
    char b[600]; AqFmt(b, sizeof b, &a); puts(b);
    int ok = strstr(b, "coverage 60%") && strstr(b, "gap mean 1.00 s max 1.80 s (n 4)") && strstr(b, "starts 10 = 30.0 per enemy-minute") && strstr(b, "avg 2.0 enemies") && strstr(b, "attacking 20%");
    AqAcc t; memset(&t, 0, sizeof t); AqAdd(&t, &a); AqAdd(&t, &a); ok = ok && t.starts == 20 && t.gapMax == 1800 && t.gapN == 8;
    AqAcc z; memset(&z, 0, sizeof z); AqFmt(b, sizeof b, &z); ok = ok && strstr(b, "no enemy");
    puts(ok ? "aggmeter_test: all ok" : "aggmeter_test: FAILED"); return !ok;
}
