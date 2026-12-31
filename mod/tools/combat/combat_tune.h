// combat_tune.h - the numbers of the grooves (rush_event.h, N3EvKnobs) from a text file, for tuning in a running fight. Included once by combat_rush.h.
// Nioh3Combat_tune.txt next to the DLL, "key = value" in lines, # begins a remark. It is not shipped: without it the numbers are the ones built in. The mod's log thread looks at it once a second and
// reads it when it changed; the tick takes the whole set over between two openings, so nothing of a fight starts again.
#include "../../common/ini_watch.h"
static SRWLOCK g_tune_lock = SRWLOCK_INIT; static N3EvKnobs g_tune_new = N3EV_KNOBS; static volatile LONG g_tune_wait;
static void CbTuneName(int slot, char* out, size_t n) {
    static const char* const tier[2] = {"demon", "nightmare"}, * const groove[4] = {"flow", "slow", "fast", "super"}; out[0] = 0;
    for (int i = 0; i < (int)(sizeof kN3EvKeys / sizeof *kN3EvKeys); ++i) { const N3EvKey* q = &kN3EvKeys[i]; const int d = slot - q->at;
        if (d < 0 || d >= (q->per == 2 ? 8 : q->per == 1 ? 2 : 1)) continue;
        if (q->per == 2) snprintf(out, n, "%s.%s.%s", tier[d / 4], groove[d % 4], q->name); else if (q->per == 1) snprintf(out, n, "%s.%s", tier[d], q->name); else snprintf(out, n, "%s", q->name); return; }
}
static void CbTuneRead(const char* path) {   // the log thread
    N3EvKnobs k = kN3EvKnobs; FILE* f = fopen(path, "rb"); char line[200]; int no = 0, bad = 0;
    if (f) { while (fgets(line, sizeof line, f) && ++no <= 400) {
        char* p = line; if (no == 1 && !strncmp(p, "\xEF\xBB\xBF", 3)) p += 3; { char* const r = strchr(p, '#'); if (r) *r = 0; } while (*p == ' ' || *p == '\t') ++p; char* e = p + strlen(p); while (e > p && (unsigned char)e[-1] <= ' ') *--e = 0; if (!*p) continue;
        char* const q = strchr(p, '='); char* v = q; int slot = 0, r = 0;
        if (q) { *q = 0; char* z = q; while (z > p && (unsigned char)z[-1] <= ' ') *--z = 0; ++v; while (*v == ' ' || *v == '\t') ++v; r = N3EvKnobSet(&k, p, v, &slot); }
        if (r != 1 && ++bad <= 40) Log("COMBAT tuning, line %d: \"%s\" %s", no, p, r == 2 ? "is outside its range, the nearest allowed value counts" : r == 0 ? "is not known, left out" : "has no whole number behind it, left out"); }
        fclose(f); }
    N3EvKnobsFit(&k); AcquireSRWLockExclusive(&g_tune_lock); const int same = !memcmp(&k, &g_tune_new, sizeof k); g_tune_new = k; ReleaseSRWLockExclusive(&g_tune_lock); if (!same) InterlockedExchange(&g_tune_wait, 1);
}
static IniWatch g_tune_ini = {.read = CbTuneRead, .every = 1000};
static void CbTuneWork(void) { IniWatchPoll(&g_tune_ini); }
// The tick, between two openings: 1 = new numbers are in.
static int CbTuneTake(void) {
    if (!g_tune_wait || !TryAcquireSRWLockExclusive(&g_tune_lock)) return 0;
    const N3EvKnobs k = g_tune_new; InterlockedExchange(&g_tune_wait, 0); ReleaseSRWLockExclusive(&g_tune_lock);
    char what[700]; size_t n = 0; what[0] = 0; const int* const a = (const int*)&g_n3evK, * const b = (const int*)&k;
    for (int i = 0; i < (int)(sizeof k / sizeof(int)); ++i) if (a[i] != b[i] && n < sizeof what - 60) { char name[48]; CbTuneName(i, name, sizeof name); n += (size_t)snprintf(what + n, sizeof what - n, "%s%s %d -> %d", n ? ", " : "", name, a[i], b[i]); }
    g_n3evK = k; Log("COMBAT tuning: %s", what[0] ? what : "nothing changed"); return 1;
}
