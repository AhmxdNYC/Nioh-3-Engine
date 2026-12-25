// rl_acts_run_test.h - Roguelike: the way from arena to arena in whole runs (rl_acts.h), in the stand-in game of rl_world.h. Part of rl_driver_test.cpp.
#pragma once
int ActsPlan(int room) { return rl::ArenaOf(g_rl.code, room, g_rl.acts.maps); }
void Acts() {
    for (int mine = 0; mine < 2; ++mine) {
        Fresh("a run through the acts"); k.power = 5000; bot.pad = false; Go(41 + mine, mine ? (int)rl::kMine : 0);
        for (int room = 0; room < 18; ++room) {
            CHECK(ToRoom(room)); CHECK(g_rl.acts.here == ActsPlan(room) && !strcmp(g_moveTo.name, room ? rl::ArenaAt(ActsPlan(room)).name : ""));
            if (room) CHECK(g_moves == room && g_moveAhead == (rl::PlaceOf(room).step != 0));  // the first arena of an act cannot be loaded ahead, all others are
            CHECK(g_hold == 3);
        }
        CHECK(g_slowMoves == 3 && strstr(g_moveTo.title, "Act 4: ")); RlAskLeave(); Clean();
    }
    { Fresh("the same code, the same way"); std::vector<int> way[2]; for (int i = 0; i < 2; ++i) { k.power = 5000; bot.pad = false; Go(99); for (int room = 0; room < 7; ++room) { CHECK(ToRoom(room)); way[i].push_back(g_rl.acts.here); } RlAskLeave(); Clean(); } CHECK(way[0] == way[1]); }
    Fresh("the doors are up while it loads"); k.power = 5000; Go(42); CHECK(ToRoom(0)); CHECK(Until([] { return g_rl.state == kRlDoors && g_rl.r.room == 1; })); bot.choose = false; Step(60); CHECK(g_aheadOn && g_now - g_aheadAt < 1200);
    Step(3000); CHECK(g_aheadOn && g_now - g_aheadAt < 1200 && g_rl.state == kRlDoors); bot.choose = true; CHECK(ToRoom(1)); CHECK(g_moveAhead);
    // it begins with the last wave, not before; the switch turns that off; no doubt about which arena
    for (int on = 1; on >= 0; --on) {
        Fresh(on ? "loaded from the last wave on" : "only when the room is won"); RlCfg c; c.early = on; RlCfgSet(c); bot.pad = false; k.power = 5000; Go(47); int early = 0, sooner = 0, wrong = 0;
        CHECK(Until([&] {
            if (g_rl.state == kRlFight && g_aheadOn && g_now - g_aheadAt < 50) { rl::MoreComes(g_rl.f) ? ++sooner : ++early; wrong += strcmp(g_aheadP.name, rl::ArenaAt(ActsPlan(g_rl.r.room + 1)).name) != 0; }
            return g_rl.state == kRlFight && g_rl.r.room == 6;
        }));
        CHECK(!sooner && !wrong && (early > 0) == (on != 0) && g_moveAhead == (rl::PlaceOf(6).step != 0)); RlAskLeave(); Clean();
    }
    RlCfgSet(RlCfg{});
    for (int way = 0; way < 4; ++way) {  // the arena does not come: the run goes on
        Fresh(way == 0 ? "an arena that does not come" : way == 1 ? "a refused change" : way == 2 ? "no such call in the Trips tool" : "the arena is not in the catalogue"); k.power = 5000; bot.pad = false;
        (way == 0 ? k.moveStays : way == 1 ? k.moveRefused : way == 2 ? k.noMove : k.noPlace) = true; if (way == 2) g_tripsT.run_move_state = nullptr;
        Go(43); CHECK(ToRoom(7)); CHECK(g_rl.acts.here == ActsPlan(0) && g_moves == (way == 0 ? 4 : 0) && g_rl.r.bosses == 1);  // twice in each act, then it is left alone
        k.moveStays = k.moveRefused = k.noPlace = false; CHECK(ToRoom(11)); CHECK(way == 2 || g_rl.acts.here == ActsPlan(11)); RlAskLeave(); Clean(); g_tripsT.run_move_state = TrMoveState;
    }
    Fresh("neither there nor back"); k.power = 5000; k.moveLost = true; Go(44); CHECK(Until([] { return g_rl.state == kRlLeaving; })); CHECK(g_rl.r.room == 1 && !g_rl.end.died && strstr(g_rlMsg, "test")); Clean();
    Fresh("a tool that never answers"); k.power = 5000; k.moveNever = true; Go(45); CHECK(Until([] { return g_rl.state == kRlLeaving; })); Clean();
    Fresh("he leaves on the way to another map"); k.power = 5000; bot.pad = false; Go(46); CHECK(Until([] { return g_rl.state == kRlMove && g_rl.r.room == 5 && g_loading; })); { const uint64_t ms = g_rl.runMs; Step(10); CHECK(g_rl.runMs == ms && strstr(RlLook().line, "On the way to ")); } RlAskLeave(); Clean();
}
