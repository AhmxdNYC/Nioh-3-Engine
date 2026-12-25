// presentorder_test - perf/presentorder.h (DPW): the frame's first token before the wait for the last Present, and never past it.
#include "../../perf/presentorder.h"
#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); ++fails; } else printf("ok   %s\n", m); } while (0)
static char seq[8];
static int n = 0;
static presentorder::Order o;
static int flip = 0;  // what changes between the two calls
static void GameWait(uint8_t* d) { seq[n++] = 'w'; d[presentorder::kInPresent] = 0; }
static void GameUpdate(void*, uint8_t*) { seq[n++] = 'u'; if (flip) o.enable = 0; }

int main() {
    static uint8_t dev[0x8000];
    static int setting = 0;
    o.wait = GameWait; o.update = GameUpdate;
    const auto frame = [&](bool thread, bool busy) {  // E6A50 up to the read of the back-buffer index
        memset(seq, 0, sizeof seq); n = 0;
        dev[presentorder::kHasThread] = thread; dev[presentorder::kInPresent] = busy;
        if (thread) o.Wait(dev);
        o.Update(nullptr, dev);
        return dev[presentorder::kInPresent] == 0;  // Present has returned before the index is read
    };
    CHECK(frame(true, true) && !strcmp(seq, "wu"), "off: the game's order");
    o.enable = 1; o.fg = 0;
    CHECK(frame(true, true) && !strcmp(seq, "wu"), "the frame generation option is not known: the game's order");
    o.fgSetting = &setting;
    CHECK(frame(true, true) && !strcmp(seq, "uw"), "on: the token first, then the wait");
    CHECK(frame(true, false) && !strcmp(seq, "u"), "on, Present is back already: no wait");
    CHECK(frame(false, false) && !strcmp(seq, "u"), "no Present thread: as the game");
    setting = 2; CHECK(frame(true, true) && !strcmp(seq, "wu"), "the game generates frames: the game's order"); setting = 0;
    o.fg = 1; CHECK(frame(true, true) && !strcmp(seq, "wu"), "another tool generates frames: the game's order"); o.fg = 0;
    flip = 1; CHECK(frame(true, true) && !strcmp(seq, "uw"), "switched off between the two calls: still waits");
    CHECK(o.frames == 2 && o.ahead == 2, "counts");
    printf(fails ? "presentorder_test: %d FAILED\n" : "presentorder_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
