// of_addr_test.cpp - the one address lookup (of_addr.h) on the fake game of fake_game.h: everything found gives every part; each site
// that is missing or there twice turns off only the part that needs it, and an unknown session counts as online / player unknown.
// One process per case (the lookup runs once per process). No game.
#define _CRT_SECURE_NO_WARNINGS
#include "../of_game.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fake_game.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static void Log(const char*, ...) {}

struct Case { const char* name; uint32_t wipe; bool wear, body; };  // wipe = the site to remove, 0 = none
static const Case kCases[] = {
    {"all", 0, true, true},                   {"state", game::STATE, false, true}, {"slot", game::SLOT, false, true},
    {"busy", game::BUSY, false, true},        {"refresh", game::REFRESH, false, true}, {"tables", game::TABLES, false, true},
    {"mask", game::MASK, true, false},        {"lookup", game::LOOKUP, true, false},
    {"twice", 0, false, true},                {"otherdir", 0, true, false},
    {"session0", game::RVAS, true, true},     {"session1", game::RVAS + 0x80, true, true}, {"session2", game::RVAS + 0x100, true, true},
};

static void Run(const Case& c) {
    game::Create();
    if (c.wipe) memset(game::img + c.wipe, 0xCC, 0x10);
    if (!strcmp(c.name, "twice")) memcpy(game::img + 0x1F00, game::img + game::BUSY, 0x30);
    if (!strcmp(c.name, "otherdir")) game::Rel(game::MASK + 9, game::MASK + 13, game::G_DIR + 0x40);  // not the tables' directory
    CHECK(ofgame::OnlineNow() && ofgame::PlayerNow() == -1);  // before the lookup: closed
    ofaddr::Resolve(&Log);
    CHECK(!ofaddr::g_done);  // no base yet: may be tried again
    const uintptr_t b = ofaddr::g.base = reinterpret_cast<uintptr_t>(game::img);
    ofaddr::Resolve(&Log);
    const ofaddr::Addresses& g = ofaddr::g;
    CHECK(g.wear.ok == c.wear && g.body.ok == c.body && g.imgLo == b && g.imgHi == b + game::IMG_N);
    CHECK(c.wear == (g.wear.slotIndex != nullptr) && c.wear == (g.wear.refresh != nullptr));
    if (c.wear) {
        CHECK(g.wear.state.global == b + game::G_SAVE && g.wear.state.off == game::kSaveOff && g.wear.state.refresh == b + game::REFRESH);
        CHECK(g.wear.busy.state == game::kLoading && g.wear.busy.pending == game::kPendingOff && g.wear.tables.dir == b + game::G_DIR);
        CHECK(g.wear.look.getPlayer == b + game::PLAYER && g.wear.look.comp == game::kComp);
    }
    if (c.body) CHECK(g.body.mask.dir == b + game::G_DIR && g.body.mask.tableOff == 0x60 && g.body.mask.lookup == b + game::LOOKUP);
    // the session reads: missing net or mode = online, missing player table = unknown
    const int gone = strncmp(c.name, "session", 7) ? -1 : c.name[7] - '0';
    const uint32_t rva = gone < 0 ? 0 : gamerva::rvas::kDefs[gone].rva;
    CHECK(ofgame::OnlineNow() == (rva == 0x45C84F8 || rva == 0x4709B50));
    CHECK(ofgame::PlayerNow() == (rva == 0x4745348 ? -1 : 1));
    if (gone < 0) {
        game::net[outfits::kNetConnectedOff] = 1;
        CHECK(ofgame::OnlineNow());
    }
}

int main(int argc, char** argv) {
    if (argc > 1) {
        for (const Case& c : kCases) if (!strcmp(c.name, argv[1])) return Run(c), g_fail ? 1 : 0;
        return 2;
    }
    static_assert(gamerva::rvas::kCount == 3);
    for (const Case& c : kCases)
        if (system(("\"\"" + std::string(argv[0]) + "\" " + c.name + "\"").c_str())) std::printf("FAIL case %s\n", c.name), ++g_fail;
    std::printf("of_addr_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
