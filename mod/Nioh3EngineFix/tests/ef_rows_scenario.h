// ef_rows_scenario.h - one fixed run over the rows of a page: every state, every press, the resets and what a save writes, as text.
// ef_rows_test.cpp runs it on the provider (src/ef_rows.cpp) and compares with tests/golden/ef_rows_<page>.txt, which was written by
// the same run over the menu's own rows before they moved (2026-12-21). D = who holds the rows:
//   std::string Show(id)  std::string Help(id)  bool Press(id, dir)  void Reset(id)  void Remote(id, v)  std::string Saved()  Machine& M()
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

// The game side of the rows, set by the scenario.
struct Machine {
    uint32_t vrr = 1, vrrUser = 1, hitStop = 1;
    long online = 0;
    int latWant = 0, latGame = 0, latState = 0;  // maxlatency::Status
    bool warpFailed = false, warpFg = false;
};

template <class D>
std::string GamePage(D& d) {
    std::string out;
    static const char* const kIds[] = {"VRR", "HitStopFix", "Latency", "FrameWarp", "WorkerCap", "P12"};
    auto say = [&](const std::string& s) { out += s + "\n"; };
    auto all = [&](const char* when) { say(std::string("== ") + when); for (const char* id : kIds) say(d.Show(id)); };
    all("start");
    say("== help");
    for (const char* id : kIds) say(d.Help(id));
    for (const char* id : kIds) {
        say(std::string("== press ") + id);
        for (int dir : {0, 0, 1, 1, 1, 1, -1, -1, -1, -1, -1, 0}) {
            d.Press(id, dir);
            say(std::to_string(dir) + ": " + d.Show(id));
        }
    }
    say("== saved\n" + d.Saved());
    say("== remote");
    for (const char* id : kIds)
        for (int v : {0, 1, 2, 5, 12, 40, -1}) {
            d.Remote(id, v);
            say(std::to_string(v) + ": " + d.Show(id));
        }
    say("== saved\n" + d.Saved());
    Machine& m = d.M();
    d.Remote("VRR", 1);
    m.online = 1;
    m.vrr = 0;
    all("online");
    d.Press("VRR", 0);
    d.Press("VRR", 0);
    say(d.Show("VRR") + " active " + std::to_string(m.vrr));
    m.online = 0;
    for (int state : {0, 1, 2})
        for (int want : {0, 2}) {
            m.latWant = want;
            m.latGame = state ? 1 : 0;
            m.latState = state;
            say(d.Show("Latency"));
        }
    for (int mode : {0, 1, 2})
        for (int k = 0; k < 4; ++k) {
            d.Remote("FrameWarp", mode);
            m.warpFailed = (k & 1) != 0;
            m.warpFg = (k & 2) != 0;
            say(d.Show("FrameWarp"));
        }
    m = Machine{};
    for (const char* id : kIds) d.Reset(id);
    all("reset");
    say("== saved\n" + d.Saved());
    return out;
}
