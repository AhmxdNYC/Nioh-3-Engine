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
    for (int how = 1; how <= 3; ++how) {  // the map of the act does not come: its rooms are in arenas on the map he is on, and the act after it goes to its own again
        Fresh("another map that does not come"); k.power = 5000; bot.pad = false; Go(41); CHECK(ToRoom(4)); const int map = g_rl.acts.map; CHECK(rl::ArenaAt(ActsPlan(5)).map != map); k.mapFails = how;
        for (int room = 5; room < 10; ++room) { CHECK(ToRoom(room)); const int here = g_rl.acts.here; CHECK(here == rl::ArenaOf(g_rl.code, room, g_rl.acts.maps, {}, map) && rl::ArenaAt(here).map == map && g_rl.acts.map == map && g_rl.acts.stay && !strcmp(g_moveTo.name, rl::ArenaAt(here).name) && g_hold == 3); }
        CHECK(!g_slowMoves); k.mapFails = 0; CHECK(ToRoom(rl::LoopStart(2))); CHECK(g_rl.acts.here == ActsPlan(rl::LoopStart(2)) && !g_rl.acts.stay); RlAskLeave(); Clean();
        // New run right after a death, and its first arena is on another map
        Fresh("New run, another map that does not come"); k.power = 5000; bot.pad = false; Go(41); CHECK(ToRoom(2)); CHECK(Fall()); const int was = g_rl.acts.map; int code = 42; while (rl::MapOf(code, 0, g_rl.acts.maps) == was) ++code;
        k.mapFails = how; RlAskAgain(true, code, 0, 0, 0, 0); CHECK(Until([&] { return g_rl.code == code && g_rl.state == kRlFight && g_rl.r.room == 0; }, 60000));
        CHECK(g_rl.acts.here == rl::ArenaOf(code, 0, g_rl.acts.maps, {}, was) && g_rl.acts.map == was && g_rl.acts.stay && g_hold == 3); CHECK(ToRoom(2)); CHECK(rl::ArenaAt(g_rl.acts.here).map == was);
        CHECK(Fall()); k.mapFails = 0; RlAskAgain(true, code, 0, 0, 0, 0); CHECK(Until([&] { return g_rl.state == kRlFight && g_rl.r.room == 0; }, 60000)); CHECK(g_rl.acts.here == ActsPlan(0) && g_rl.acts.map != was); RlAskLeave(); Clean();
    }
    {   // nobody comes, and nothing hurts him, before he has seen the arena for two seconds: the first rooms, the next act on another map, New run after a death
        Fresh("time to look around"); k.power = 5000; bot.pad = false; Go(41); int cases = 0; const auto room = [&](int n) {
            if (n) { CHECK(Until([&] { return g_rl.state == kRlMove && g_rl.r.room == n - 1 + (g_rl.r.phase != rl::kPhDoors ? 0 : 1); }, 60000)); Step(2); Foe hit{}; hit.used = false; const uint64_t hp = Hp(); CHECK(Strike(&hit, false, 90000) == 0 && Hp() == hp && !g_dieGot); }
            CHECK(Until([&] { return g_rl.state == kRlFight && g_rl.r.room == n; }, 60000)); const uint64_t seen = g_now; const int asked = g_asked + g_bossAsked;
            CHECK(Until([&] { return g_asked + g_bossAsked != asked; }, 20000)); CHECK(g_now - seen >= 1900 && g_now - seen < 4000); ++cases; };
        for (int n = 0; n < 7; ++n) room(n);
        CHECK(g_slowMoves == 1); CHECK(ToRoom(6)); CHECK(Fall()); RlAskAgain(true, 62, 0, 0, 0, 0); CHECK(Until([&] { return g_rl.code == 62 && g_rl.state == kRlMove; }, 60000)); room(0); room(1); CHECK(cases == 9); RlAskLeave(); Clean();
    }
    Fresh("neither there nor back"); k.power = 5000; k.moveLost = true; Go(44); CHECK(Until([] { return g_rl.state == kRlLeaving; })); CHECK(g_rl.r.room == 1 && !g_rl.end.died && strstr(g_rlMsg, "test")); Clean();
    Fresh("a tool that never answers"); k.power = 5000; k.moveNever = true; Go(45); CHECK(Until([] { return g_rl.state == kRlLeaving; })); Clean();
    Fresh("he leaves on the way to another map"); k.power = 5000; bot.pad = false; Go(46); CHECK(Until([] { return g_rl.state == kRlMove && g_rl.r.room == 5 && g_loading; })); { const uint64_t ms = g_rl.runMs; Step(10); CHECK(g_rl.runMs == ms && strstr(RlLook().line, "On the way to ")); } RlAskLeave(); Clean();
}
