// The entry loading screen's lines per mode (src: tools/trips/trip_label_calc.h, ABI shared/abi/trips_abi.h). Pure, offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/trip_label_test.c -o build/trip_label_test.exe && build/trip_label_test.exe
// Mode -> lines (Boss Rush first boss / k of N, Boss Match, Training with and without a boss, unknown), unknown names -> generic lines,
// long names cut with "..." inside the limits (prefix and "(k/N)" kept), the label checks (size / version / mode, lease, missions) and
// the merge (the sender's names and mode win, empty ones do not).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../trip_label_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define CHECKS(a, b) do { ++checks; if (strcmp((a), (b))) { ++fails; printf("FAIL line %d: '%s' != '%s'\n", __LINE__, (a), (b)); } } while (0)
static N3TripLabel Mk(int mode, const char* run, const char* boss, const char* arena, int k, int n) {
    N3TripLabel l; memset(&l, 0, sizeof l);
    l.size = sizeof l; l.version = N3TRIPLABEL_VERSION; l.mode = mode; l.index = k; l.total = n;
    l.bossMission = 0x100; l.arenaMission = 0x200;
    if (run) snprintf(l.run, sizeof l.run, "%s", run);
    if (boss) snprintf(l.boss, sizeof l.boss, "%s", boss);
    if (arena) snprintf(l.arena, sizeof l.arena, "%s", arena);
    return l;
}
static char T[64], D[96];
static void Lines(N3TripLabel l) { memset(T, 'x', sizeof T); memset(D, 'x', sizeof D); N3TlLines(&l, T, sizeof T, D, sizeof D); }
static int EndsWith(const char* s, const char* e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcmp(s + a - b, e); }
int main(void) {
    // ---- mode -> lines ----
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", "Tokugawa Kunimatsu", 1, 8));
    CHECKS(T, "Loading Boss Rush: Sengoku"); CHECKS(D, "Arena: Tokugawa Kunimatsu");
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", "Tokugawa Kunimatsu", 0, 0));  // k unknown: the first-boss look
    CHECKS(T, "Loading Boss Rush: Sengoku"); CHECKS(D, "Arena: Tokugawa Kunimatsu");
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", "Tokugawa Kunimatsu", 3, 8));
    CHECKS(T, "Boss Rush: Sengoku (3/8)"); CHECKS(D, "Yamagata Masakage - Arena: Tokugawa Kunimatsu");
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", "Tokugawa Kunimatsu", 9, 8));  // k > N: not counted
    CHECKS(T, "Loading Boss Rush: Sengoku");
    Lines(Mk(N3TRIP_BOSS_MATCH, 0, "Yamagata Masakage", "Escape from Hitokoto Slope", 0, 0));
    CHECKS(T, "One boss: Yamagata Masakage"); CHECKS(D, "Arena: Escape from Hitokoto Slope");
    Lines(Mk(N3TRIP_TRAINING, 0, "Yamagata Masakage", "Escape from Hitokoto Slope", 0, 0));
    CHECKS(T, "Training: Yamagata Masakage"); CHECKS(D, "Arena: Escape from Hitokoto Slope");
    Lines(Mk(N3TRIP_TRAINING, 0, 0, "Tokugawa Kunimatsu", 0, 0));  // Train in this arena: no boss
    CHECKS(T, "Training: Tokugawa Kunimatsu"); CHECKS(D, "Arena: Tokugawa Kunimatsu (no boss)");
    Lines(Mk(N3TRIP_TRAINING, "ignored", "Yamagata Masakage", 0, 2, 5));  // run / k only mean something in a Boss Rush
    CHECKS(T, "Training: Yamagata Masakage"); CHECKS(D, "Entering the arena...");
    // ---- unknown names -> generic lines ----
    Lines(Mk(N3TRIP_BOSS_RUSH, "", "", "", 1, 4));
    CHECKS(T, "Loading Boss Rush"); CHECKS(D, "Entering the arena...");
    Lines(Mk(N3TRIP_BOSS_RUSH, "  ", "?", "-", 2, 4));  // blanks and placeholders are unknown
    CHECKS(T, "Boss Rush (2/4)"); CHECKS(D, "Entering the arena...");
    Lines(Mk(N3TRIP_BOSS_RUSH, 0, "Yamagata Masakage", 0, 2, 4));
    CHECKS(T, "Boss Rush (2/4)"); CHECKS(D, "Yamagata Masakage");
    Lines(Mk(N3TRIP_BOSS_RUSH, 0, 0, "Tokugawa Kunimatsu", 2, 4));
    CHECKS(D, "Arena: Tokugawa Kunimatsu");
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", 0, 1, 4));  // first boss, no arena name: the boss
    CHECKS(D, "Yamagata Masakage");
    Lines(Mk(N3TRIP_BOSS_MATCH, 0, 0, 0, 0, 0));
    CHECKS(T, "Loading the boss fight"); CHECKS(D, "Entering the arena...");
    Lines(Mk(N3TRIP_TRAINING, 0, 0, 0, 0, 0));
    CHECKS(T, "Loading Training"); CHECKS(D, "Entering the arena...");
    Lines(Mk(N3TRIP_UNKNOWN, 0, "Yamagata Masakage", 0, 0, 0));
    CHECKS(T, "Loading the arena"); CHECKS(D, "Yamagata Masakage");
    Lines(Mk(N3TRIP_UNKNOWN, 0, "x", "Tokugawa Kunimatsu", 0, 0));
    CHECKS(T, "Loading the arena"); CHECKS(D, "Arena: Tokugawa Kunimatsu");
    Lines(Mk(77, 0, 0, 0, 0, 0));  // a newer mode this build does not know
    CHECKS(T, "Loading the arena"); CHECKS(D, "Entering the arena...");
    { char t[64] = "x", d[96] = "x"; N3TlLines(0, t, sizeof t, d, sizeof d); CHECKS(t, "Loading the arena"); CHECKS(d, "Entering the arena..."); }
    { char t[64], d[96]; N3TripLabel l = Mk(N3TRIP_BOSS_MATCH, 0, "A\tB\nC", 0, 0, 0); N3TlLines(&l, t, sizeof t, d, sizeof d); CHECKS(t, "One boss: A B C"); }  // control characters
    // ---- the run's own name (version 2) ----
    {   N3TripLabel r = Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", "Arena", 1, 8); strcpy(r.what, "Boss run");
        Lines(r); CHECKS(T, "Loading Boss run: Sengoku");
        r.index = 3; Lines(r); CHECKS(T, "Boss run: Sengoku (3/8)");
        r.run[0] = 0; Lines(r); CHECKS(T, "Boss run (3/8)");
        r.index = 1; Lines(r); CHECKS(T, "Loading Boss run");
        N3TripLabel own = Mk(N3TRIP_TRAINING, 0, "B", "A", 0, 0); N3TlMerge(&own, &r); CHECKS(own.what, "Boss run"); }
    // ---- long names: cut with "...", inside the limits ----
    const char* L47 = "Abcdefghij Klmnopqrst Uvwxyzabcd Efghijklmn Opq";  // 47 characters, the field's most
    CHECK(strlen(L47) == 47);
    Lines(Mk(N3TRIP_BOSS_RUSH, L47, L47, L47, 12, 40));
    CHECK(strlen(T) <= N3TL_TITLE_MAX && strlen(D) <= N3TL_DETAIL_MAX);
    CHECK(!strncmp(T, "Boss Rush: Abcdefghij", 21) && EndsWith(T, "... (12/40)"));  // the prefix and the count stay
    CHECK(!strncmp(D, "Abcdefghij", 10) && strstr(D, "... - Arena: Abcdefghij") && EndsWith(D, "..."));  // both names shortened, both readable
    CHECK(strlen(T) == N3TL_TITLE_MAX && strlen(D) == N3TL_DETAIL_MAX);  // cut to the limit exactly, not shorter
    Lines(Mk(N3TRIP_BOSS_RUSH, L47, 0, L47, 1, 40));
    CHECK(strlen(T) <= N3TL_TITLE_MAX && !strncmp(T, "Loading Boss Rush: Abcdefghij", 29) && EndsWith(T, "..."));
    CHECKS(D, "Arena: Abcdefghij Klmnopqrst Uvwxyzabcd Efghijklmn Opq");  // fits whole
    Lines(Mk(N3TRIP_BOSS_RUSH, "Sengoku", "Yamagata Masakage", L47, 2, 8));  // a short boss keeps its whole name, the arena is cut
    CHECKS(T, "Boss Rush: Sengoku (2/8)");
    CHECK(!strncmp(D, "Yamagata Masakage - Arena: Abcdefghij", 37) && strlen(D) <= N3TL_DETAIL_MAX);
    Lines(Mk(N3TRIP_TRAINING, 0, 0, L47, 0, 0));
    CHECK(strlen(D) <= N3TL_DETAIL_MAX && EndsWith(D, " (no boss)"));
    {   // "x..." not "x ..." at the cut
        char out[64]; N3TlFit(out, sizeof out, 20, "Boss: ", "Abcde fghij klmno", ""); CHECKS(out, "Boss: Abcde fghij...");
        N3TlFit(out, sizeof out, 15, "Boss: ", "Abcde fghij klmno", ""); CHECKS(out, "Boss: Abcde...");  // cut after the space: no dangling space
    }
    {   // a tiny buffer / limit never overflows and stays terminated
        char out[8]; N3TlFit(out, sizeof out, 60, "Loading Boss Rush: ", "Sengoku", ""); CHECK(strlen(out) == 7);
        char t[5], d[5]; N3TripLabel l = Mk(N3TRIP_BOSS_RUSH, L47, L47, L47, 3, 9); N3TlLines(&l, t, sizeof t, d, sizeof d); CHECK(strlen(t) <= 4 && strlen(d) <= 4);
        char o2[64]; N3TlFit2(o2, sizeof o2, 10, "Boss Rush: ", "Sengoku", " - ", "Arena", " (1/2)"); CHECK(strlen(o2) <= 10 && EndsWith(o2, "..."));
    }
    // ---- the label checks ----
    N3TripLabel ok = Mk(N3TRIP_BOSS_RUSH, "Sengoku", "B", "A", 2, 3);
    CHECK(N3TlValid(&ok) && !N3TlValid(0));
    { N3TripLabel b = ok; b.size = N3TRIPLABEL_V1_SIZE - 1; CHECK(!N3TlValid(&b)); }      // an older / broken sender
    { N3TripLabel b = ok; b.size = N3TRIPLABEL_V1_SIZE + 64; CHECK(N3TlValid(&b)); }      // a newer sender: its first part is read
    { N3TripLabel b = ok; b.version = 0; CHECK(!N3TlValid(&b)); }
    { N3TripLabel b = ok; b.mode = N3TRIP_UNKNOWN; CHECK(!N3TlValid(&b)); b.mode = N3TRIP_MODE_COUNT; CHECK(!N3TlValid(&b)); }
    CHECK(N3TlUsable(&ok, 0, 0x100, 0x200, 0x200));
    CHECK(N3TlUsable(&ok, N3TRIPLABEL_LEASE_MS, 0x200, 0x100, 0));                    // either order
    CHECK(!N3TlUsable(&ok, N3TRIPLABEL_LEASE_MS + 1, 0x100, 0x200, 0x200));           // stale
    CHECK(!N3TlUsable(&ok, 0, 0x100, 0x300, 0x300));                                  // another arena
    CHECK(!N3TlUsable(&ok, 0, 0x999, 0x200, 0x200));                                  // another boss
    { N3TripLabel b = ok; b.bossMission = 0; CHECK(N3TlUsable(&b, 0, 0, 0x200, 0x200)); }  // the arena-only trip
    { N3TripLabel b = ok; b.bossMission = b.arenaMission = 0; CHECK(!N3TlUsable(&b, 0, 0, 0, 0)); }  // names no trip
    CHECK(!N3TlUsable(&ok, 0, 0, 0, 0));
    // ---- merge: the sender's mode and names win, empty ones keep Training's ----
    {   N3TripLabel own = Mk(N3TRIP_TRAINING, 0, "Own boss", "Own arena", 0, 0); own.bossMission = 0; own.arenaMission = 0x200;  // Train in this arena
        N3TripLabel sent = Mk(N3TRIP_BOSS_RUSH, "Sengoku", "", "Run arena", 4, 6); sent.bossMission = 0;
        CHECK(N3TlUsable(&sent, 10, own.bossMission, own.arenaMission, 0x200));
        N3TlMerge(&own, &sent);
        CHECK(own.mode == N3TRIP_BOSS_RUSH && own.index == 4 && own.total == 6 && own.arenaMission == 0x200);
        CHECKS(own.run, "Sengoku"); CHECKS(own.boss, "Own boss"); CHECKS(own.arena, "Run arena");
        Lines(own); CHECKS(T, "Boss Rush: Sengoku (4/6)"); CHECKS(D, "Own boss - Arena: Run arena");
    }
    printf("trip_label_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
