// gate_start_test.cpp - user 2026-12-24: 'Boss start: before the gate'. Every gate point of the shipped catalogue is outside the
// boss's trigger box (3 m or the start point itself), not farther than 60 m from the start point, facing the arena; rows that start in the
// boss area or have no box keep the shrine. Prints the per-boss table.
#include "../../boss_rematch/rematch_core.h"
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
        if (r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) { CHECK(!r.gatePtOk); continue; }
        if (!r.fightStart) { CHECK(!r.gatePtOk); continue; }
        if (table) printf("%s\t%s\t%s\t%s\t%s\t%s\n", r.id, r.name, r.gatePtOk ? "yes" : "no", r.gatePtOk ? (r.gateFromStart == 0 ? "start point (shrine at the gate)" : "computed from trigger box") : r.gateWhy,
                          r.gateKind[0] ? r.gateKind : "-", r.fightKind);
        if (!r.gatePtOk) { ++none; CHECK(r.gateWhy && r.gateWhy[0]); continue; }
        ++ok;
        CHECK(r.boxOk);
        CHECK(!rcore::GateInBox2D(r.box, r.gatePt[0], r.gatePt[2], 100.0f) || r.gateFromStart == 0);  // outside the box (InTriggerBox margin)
        CHECK(!rcore::InTriggerBox(r, r.gatePt));
        CHECK(r.gateFromStart <= 60.0f);
        if (r.gateFromStart == 0) { ++atStart; CHECK(r.gatePt[0] == r.warp[0] && r.gatePt[2] == r.warp[2]); }
        // faces the arena: the yaw points from the gate point toward the box centre side
        const float a = r.gatePt[3] * 0.01745329252f, fx = sinf(a), fz = cosf(a);
        const float tx = r.box[0] - r.gatePt[0], tz = r.box[2] - r.gatePt[2];
        CHECK(fx * tx + fz * tz > 0);
    }
    printf("gate points: %d rows with one (%d at the start point), %d keep the shrine\n", ok, atStart, none);
    CHECK(ok >= 12);
    // Rodrigo's shrine already stands at the portal: the gate point is that start point
    for (const rcore::Row& r : rows) if (!strcmp(r.id, "R4A21")) { CHECK(r.gatePtOk); CHECK(r.gateFromStart == 0); }
    // a synthetic row: start 20 m south of a 10 x 10 m box -> point 3 m outside its south face, facing north
    rcore::Row t;
    t.boxOk = true; t.fightStart = 1;
    const float box[7] = {0, 0, 0, 0, 1000, 500, 1000};
    memcpy(t.box, box, sizeof box);
    t.warp[0] = 0; t.warp[1] = 0; t.warp[2] = -2500;
    t.arenaOk = true;  // arena point at the box centre, ground height 0
    CHECK(rcore::GatePointCalc(t));
    CHECK(fabsf(t.gatePt[2] + 800.0f) < 2.0f && fabsf(t.gatePt[0]) < 1.0f && fabsf(t.gatePt[3]) < 1.0f);
    t.warp[2] = -300;  // start inside the box
    CHECK(!rcore::GatePointCalc(t));
    t.warp[2] = -2500; t.warp[1] = 900;  // a 9 m climb
    CHECK(!rcore::GatePointCalc(t));
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
