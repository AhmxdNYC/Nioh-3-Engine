// gate_start_test.cpp - 'Start before the boss gate' (one/gate_start_calc.h). Every gate point of the shipped catalogue is outside the
// boss's trigger box (3 m or the start point itself), not farther than 60 m from the start point, facing the arena; rows that start in the
// boss area or have no box keep the shrine. Prints the per-boss table.
#include "../one/gate_start_calc.h"
#include <cstdio>
#include <fstream>
#include <sstream>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "Nioh3BossRematch_bosses.tsv";
    const bool table = argc > 2;
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::vector<rcore::Row> rows;
    CHECK(rcore::ParseCatalogue(ss.str(), rows, 512) > 0);
    int ok = 0, none = 0, atStart = 0;
    for (const rcore::Row& r : rows) {
        const rcore::GatePoint g = rcore::GatePointOf(r);
        if ((r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) || !r.fightStart) { CHECK(!g.ok); continue; }
        if (table) printf("%s\t%s\t%s\t%s\t%s\t%s\n", r.id, r.name, g.ok ? "yes" : "no", g.ok ? (g.fromStart == 0 ? "start point (shrine at the gate)" : "computed from trigger box") : g.why,
                          r.gateKind[0] ? r.gateKind : "-", r.fightKind);
        if (!g.ok) { ++none; CHECK(g.why && g.why[0]); continue; }
        ++ok;
        CHECK(r.boxOk);
        CHECK(!rcore::GateInBox2D(r.box, g.at[0], g.at[2], 100.0f) || g.fromStart == 0);  // outside the box (InTriggerBox margin)
        CHECK(!rcore::InTriggerBox(r, g.at));
        CHECK(g.fromStart <= 60.0f);
        if (g.fromStart == 0) { ++atStart; CHECK(g.at[0] == r.warp[0] && g.at[2] == r.warp[2]); }
        // faces the arena: the yaw points from the gate point toward the box centre side
        const float a = g.at[3] * 0.01745329252f, fx = sinf(a), fz = cosf(a);
        const float tx = r.box[0] - g.at[0], tz = r.box[2] - g.at[2];
        CHECK(fx * tx + fz * tz > 0);
    }
    printf("gate points: %d rows with one (%d at the start point), %d keep the shrine\n", ok, atStart, none);
    CHECK(ok >= 12);
    // Rodrigo's shrine already stands at the portal: the gate point is that start point
    for (const rcore::Row& r : rows) if (!strcmp(r.id, "R4A21")) { const rcore::GatePoint g = rcore::GatePointOf(r); CHECK(g.ok); CHECK(g.fromStart == 0); }
    // a synthetic row: start 20 m south of a 10 x 10 m box -> point 3 m outside its south face, facing north
    rcore::Row t;
    t.boxOk = true; t.fightStart = 1;
    const float box[7] = {0, 0, 0, 0, 1000, 500, 1000};
    memcpy(t.box, box, sizeof box);
    t.warp[0] = 0; t.warp[1] = 0; t.warp[2] = -2500;
    t.arenaOk = true;  // arena point at the box centre, ground height 0
    rcore::GatePoint g = rcore::GatePointOf(t);
    CHECK(g.ok);
    CHECK(fabsf(g.at[2] + 800.0f) < 2.0f && fabsf(g.at[0]) < 1.0f && fabsf(g.at[3]) < 1.0f);
    t.warp[2] = -300;  // start inside the box
    CHECK(!rcore::GatePointOf(t).ok);
    t.warp[2] = -2500; t.warp[1] = 900;  // a 9 m climb
    CHECK(!rcore::GatePointOf(t).ok);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
