// saves_calc_test.cpp - poll_source_calc.h: exactly one thread drives the title watch, and it goes on without Engine Fix;
// savelock_calc.h: a lock is only taken over when its owner is certainly gone.
#include <cstdio>
#include "../poll_source_calc.h"
#include "../savelock_calc.h"
static int bad = 0;
#define CHECK(x) do { if (!(x)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main() {
    using namespace pollsrc;
    CHECK(OfPresent(1) == kFgPresent && OfPresent(0) == kGamePresent && OfPresent(-1) == kGamePresent);
    {   // Engine Fix off or missing: nobody presents to us, the game tick drives from its first call
        Picker p;
        for (uint64_t t = 0; t < 5000; t += 16) CHECK(p.Drives(kTick, t));
    }
    {   // both run: only the present thread drives
        Picker p;
        CHECK(p.Drives(kGamePresent, 1000));
        for (uint64_t t = 1000; t < 4000; t += 16) { CHECK(!p.Drives(kTick, t)); CHECK(p.Drives(kGamePresent, t + 8)); }
        // the presents stop: the tick takes over after kSilentMs, not before
        CHECK(!p.Drives(kTick, 4200));
        CHECK(p.Drives(kTick, 4000 + kSilentMs + 100));
        CHECK(p.Drives(kGamePresent, 6000) && !p.Drives(kTick, 6001));  // and gives it back
    }
    {   // frame generation: its presenter and the game's thread both call; one drives
        Picker p;
        p.Drives(kFgPresent, 100); p.Drives(kGamePresent, 101);
        for (uint64_t t = 110; t < 900; t += 8) CHECK((int)p.Drives(kFgPresent, t) + (int)p.Drives(kGamePresent, t) + (int)p.Drives(kTick, t) == 1);
    }
    {   // whose lock is it
        using namespace savelock;
        Owner o;
        CHECK(Read("4242 133800000000000000", o) && o.pid == 4242 && o.start == 133800000000000000ull && Text(o) == "4242 133800000000000000");
        CHECK(Read("77", o) && o.pid == 77 && o.start == 0);  // Engine Fix's and the Python helpers' locks
        for (const char* t : {"", " ", "0", "x", "12x", "12 ", "12  3", "12 3 4", "-5", "4294967296", "99999999999999999999", "12\r\n"}) CHECK(!Read(t, o));
        const uint64_t t = 133800000000000000ull;
        Seen none, over, there, hidden;
        none.none = true; over.ended = true; over.start = t; there.start = t;
        CHECK(Gone({5, t}, none, t) && Gone({5, 0}, none, 0) && Gone({5, t}, over, t));
        CHECK(!Gone({5, t}, there, t) && Gone({5, t + 1}, there, t));             // the same process / its id given to another one
        CHECK(!Gone({5, t}, hidden, t) && !Gone({5, 0}, hidden, t));              // cannot be looked at: kept
        CHECK(!Gone({5, 0}, there, t + 9 * kSecond) && !Gone({5, 0}, there, t));  // no start time in the lock: made while this process ran
        CHECK(Gone({5, 0}, there, t - 9 * kSecond) && !Gone({5, 0}, there, 0));   // made before this process started
    }
    printf(bad ? "FAILED: %d\n" : "ALL PASSED: title watch driver, lock owner\n", bad);
    return bad ? 1 : 0;
}
