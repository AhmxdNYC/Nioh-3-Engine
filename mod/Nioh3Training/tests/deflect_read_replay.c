// deflect_read_replay.c - feed REAL player move sequences (from Nioh3Training.log "PRESSURE trace: PLAYER" lines) through the exact
// deflect read + answer filter of deflect_ai.h / deflect_read.h, offline. Input on stdin: "<ms> <act hex> <motion>" per line.
// Assumes a boss is always watching (upper bound on reads). Prints every read with its evidence and whether it would be answered.
#include <stdio.h>
#include <stdint.h>
#define RX_PURE_ONLY
#include "../src/deflect_ai.h"
int main(int argc, char** argv) {
    const DrCfg c = { argc > 1 ? atoi(argv[1]) : 3, 7000, 10000, 5 };
    DrHist h; DrClear(&h); unsigned ms, act, mo; int atks = 0, reads = 0, rep = 0, rot = 0, answered = 0, blocked = 0; unsigned lastDeflect = 0;
    while (scanf("%u %x %u", &ms, &act, &mo) == 3) {
        const int fh = DaFirstHitM(0xC36664C0u, act, mo); if (fh < 0) continue;   // not an attack (motion must match too)
        ++atks; const DrRead r = DrCheck(&h, act, ms, &c); DrPush(&h, act, ms);
        if (!r.kind) continue;
        ++reads; if (r.kind == DR_REPEAT) ++rep; else ++rot;
        const int ok = DaPlayerMoveAllowed(mo, 2000, 4999), cd = lastDeflect && ms - lastDeflect < 2500;
        printf("%8u ms act 0x%04X motion %5u: %s", ms, act, mo, DrKindName(r.kind));
        if (r.kind == DR_REPEAT) printf(" (%d times in %.1f s)", r.count, r.spanMs / 1000.0); else { printf(" of %d [", r.cycle); for (int i = 0; i < r.cycle; ++i) printf(i ? " 0x%X" : "0x%X", r.acts[i]); printf("] in %.1f s", r.spanMs / 1000.0); }
        if (!ok) { ++blocked; printf(" -> NOT answered (motion %u is not a plain stance attack)\n", mo); continue; }
        if (cd) { printf(" -> cooldown\n"); continue; }
        printf(" -> DEFLECT (evidence cleared)\n"); ++answered; lastDeflect = ms; DrClear(&h);
    }
    printf("attacks %d, reads %d (repeat %d, rotation %d), answered %d, not answered (martial art / other) %d\n", atks, reads, rep, rot, answered, blocked);
    return 0;
}
