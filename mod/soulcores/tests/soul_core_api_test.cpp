#include <limits>
#include <cmath>
// Offline test for mod/shared/soul_core_api.h (TASK #136197). No asserts (NDEBUG-safe): counts failures, exit 1 on any.
#include "../../shared/soul_core_api.h"
#include <wchar.h>
#include <string.h>
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
int main() {
    CHECK(SC_CALL_N == 4);  // TASK #136502: + Fast summon
    CHECK(sc_call_name(SC_CALL_GAME) && sc_call_name(SC_CALL_TRANSFORM) && sc_call_name(SC_CALL_TRANSFORM_MOVE) && sc_call_name(SC_CALL_FAST_SUMMON));
    for (int c = 0; c < SC_CALL_N; ++c) CHECK(!strstr(sc_call_name(c), "moveable"));  // TASK #136987
    CHECK(sc_call_name(4) == 0 && sc_call_name(-1) == 0);
    // menu step wraps both ways
    CHECK(sc_call_step(SC_CALL_GAME, 1) == SC_CALL_TRANSFORM);
    CHECK(sc_call_step(SC_CALL_TRANSFORM, 1) == SC_CALL_FAST_SUMMON);  // TASK #136987: no Transform moveable stop
    CHECK(sc_call_step(SC_CALL_TRANSFORM_MOVE, 1) == SC_CALL_FAST_SUMMON);  // retired 2 steps like Transform
    CHECK(sc_call_step(SC_CALL_FAST_SUMMON, -1) == SC_CALL_TRANSFORM && sc_call_step(SC_CALL_TRANSFORM, -1) == SC_CALL_GAME);
    for (int c = 0; c < SC_CALL_N; ++c) for (int d = -1; d <= 1; ++d) CHECK(sc_call_step(c, d) != SC_CALL_TRANSFORM_MOVE);
    CHECK(sc_call_norm(SC_CALL_TRANSFORM_MOVE) == SC_CALL_TRANSFORM && sc_call_norm(SC_CALL_FAST_SUMMON) == SC_CALL_FAST_SUMMON);
    CHECK(sc_call_step(SC_CALL_FAST_SUMMON, 1) == SC_CALL_GAME);
    CHECK(sc_call_step(SC_CALL_GAME, -1) == SC_CALL_FAST_SUMMON);
    CHECK(sc_call_step(SC_CALL_TRANSFORM, 0) == SC_CALL_FAST_SUMMON);  // A = next
    // TASK #136987: every Transform use may steer (detection decides); the global switch no longer gates it
    CHECK(sc_call_moveable(SC_CALL_TRANSFORM_MOVE, false));
    CHECK(sc_call_moveable(SC_CALL_TRANSFORM, false) && sc_call_moveable(SC_CALL_TRANSFORM, true));
    CHECK(!sc_call_moveable(SC_CALL_GAME, true));
    CHECK(!sc_call_moveable(SC_CALL_FAST_SUMMON, true));  // TASK #136502: the game's own summon never steers
    CHECK(sc_call_game_path(SC_CALL_FAST_SUMMON) && sc_call_game_path(SC_CALL_GAME) && !sc_call_game_path(SC_CALL_TRANSFORM) && !sc_call_forms(SC_CALL_FAST_SUMMON));
    CHECK(sc_call_moveable(-1, true) && sc_call_moveable(-1, false));
    // table: same path for any id
    ScCallTable t; sc_table_clear(&t);
    CHECK(sc_table_get(&t, 0x5129B) == -1);
    CHECK(!sc_table_set(&t, 0, 1));
    CHECK(sc_table_set(&t, 0x5129B, SC_CALL_TRANSFORM_MOVE));
    CHECK(sc_table_set(&t, 0x5216E, SC_CALL_TRANSFORM));
    CHECK(!sc_table_set(&t, 0x1, 7));
    CHECK(sc_table_get(&t, 0x5129B) == 1 && sc_table_get(&t, 0x5216E) == 1 && t.n == 2);  // TASK #136987: 2 stores as 1
    CHECK(sc_table_set(&t, 0x5129B, SC_CALL_TRANSFORM) && sc_table_get(&t, 0x5129B) == 1 && t.n == 2);
    wchar_t b[256];
    sc_table_format(&t, b, 256);
    CHECK(wcscmp(b, L"5129B:1,5216E:1") == 0);
    CHECK(sc_table_set(&t, 0x5129B, -1) && t.n == 1 && sc_table_get(&t, 0x5129B) == -1);
    // round trip + junk + future call values skipped
    ScCallTable u;
    CHECK(sc_table_parse(&u, L"5129B:2, 5216E:1,zz,ABC:9,0:1,DEAD:0,,77:,80D5F:3") == 4);
    CHECK(sc_table_get(&u, 0x80D5F) == SC_CALL_FAST_SUMMON);
    CHECK(sc_table_get(&u, 0x5129B) == 1 && sc_table_get(&u, 0x5216E) == 1 && sc_table_get(&u, 0xDEAD) == 0 && sc_table_get(&u, 0xABC) == -1);
    sc_table_format(&u, b, 256);
    ScCallTable w; sc_table_parse(&w, b);
    CHECK(w.n == u.n);
    for (int i = 0; i < u.n; ++i) CHECK(sc_table_get(&w, u.id[i]) == u.call[i]);
    // capacity + small buffer never overflows
    sc_table_clear(&t);
    for (uint32_t i = 1; i <= SC_TABLE_MAX; ++i) CHECK(sc_table_set(&t, i, 1));
    CHECK(!sc_table_set(&t, 0xFFFF, 1));
    wchar_t s[12]; s[11] = L'Q';
    sc_table_format(&t, s, 11);
    CHECK(s[11] == L'Q' && wcslen(s) < 11);
    // TASK #136492: one move sensitivity for every moveable core, x1..x8, menu default x5
    CHECK(SC_API_VERSION >= 2 && SC_MOVE_SENS_DEFAULT == 5);
    CHECK(sc_move_sens_clamp(0) == 1 && sc_move_sens_clamp(-7) == 1 && sc_move_sens_clamp(1) == 1);
    CHECK(sc_move_sens_clamp(5) == 5 && sc_move_sens_clamp(8) == 8 && sc_move_sens_clamp(99) == 8);
    // TASK #136502: Fast summon speed x10; 0 = the Transform speed (SealSpeed), else x1.0..x3.0
    CHECK(SC_API_VERSION == 5 && SC_FAST_SPEED_DEFAULT == 0);  // 5 (S25): menu fields gone
    CHECK(sc_fast_speed_clamp(0) == 0 && sc_fast_speed_clamp(-3) == 0 && sc_fast_speed_clamp(5) == 10 && sc_fast_speed_clamp(16) == 16 && sc_fast_speed_clamp(99) == 30);
    CHECK(fabsf(sc_fast_speed_mul(0, 1.6f) - 1.44f) < 1e-4f && sc_fast_speed_mul(0, 1.05f) == 1.f && sc_fast_speed_mul(0, 0.f) == 1.f && sc_fast_speed_mul(0, 0.8f) == 1.f && sc_fast_speed_mul(20, 1.6f) == 2.f);
    // TASK #137323: Fast summon startup / end pose phases (pure logic; every core the same)
    CHECK(sc_fast_phase_mul(SC_FAST_PH_START, 1.44f, 6.f, 6.f) == 6.f && sc_fast_phase_mul(SC_FAST_PH_ATTACK, 1.44f, 6.f, 6.f) == 1.44f);
    CHECK(sc_fast_phase_mul(SC_FAST_PH_END, 1.44f, 6.f, 4.f) == 4.f);
    CHECK(sc_fast_phase_mul(SC_FAST_PH_START, 1.44f, 1.f, 6.f) == 1.44f && sc_fast_phase_mul(SC_FAST_PH_END, 1.44f, 6.f, 0.f) == 1.44f);  // <= 1 = off
    CHECK(sc_fast_edge_clamp(0.f) == 1.f && sc_fast_edge_clamp(-2.f) == 1.f && sc_fast_edge_clamp(6.f) == 6.f && sc_fast_edge_clamp(99.f) == SC_FAST_EDGE_MAX);
    CHECK(SC_FAST_EDGE_DEFAULT == 6.f && !strcmp(sc_fast_phase_name(SC_FAST_PH_START), "start") && !strcmp(sc_fast_phase_name(SC_FAST_PH_END), "end"));
    // first hit: chain 1 at f20, lead 4 frames
    CHECK(!sc_fast_at_first(0, 1, 99.f, 20, 4));    // still in the appear action
    CHECK(!sc_fast_at_first(1, 1, 15.f, 20, 4) && sc_fast_at_first(1, 1, 16.f, 20, 4) && sc_fast_at_first(2, 1, 0.f, 20, 4));
    CHECK(!sc_fast_at_first(-1, 1, 99.f, 20, 4) && !sc_fast_at_first(-2, 1, 99.f, 20, 4) && !sc_fast_at_first(1, -1, 99.f, 20, 4));
    // last hit: chain 2 ends f45
    CHECK(!sc_fast_past_last(1, 2, 99.f, 45) && !sc_fast_past_last(2, 2, 45.f, 45) && sc_fast_past_last(2, 2, 46.f, 45));
    CHECK(sc_fast_past_last(3, 2, 0.f, 45) && sc_fast_past_last(-1, 2, 0.f, 45) && !sc_fast_past_last(-2, 2, 99.f, 45) && !sc_fast_past_last(0, -1, 99.f, 45));
    // per chr end state
    // TASK #137616: per-chr phase by its own action ids (3B1AB trace: C53 spawn no-hit -> C56/C54 hit -> 1 no-hit end pose)
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, true, false, true, 300, 200, 4000, 6.f, 6.f) == SC_FAST_PH_START);   // C53, its appearance collider ignored
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, true, false, false, 100, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);  // spawn frames untouched
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, true, false, false, 4000, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK); // startup cap
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, false, false, false, 900, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK); // a no-hit action before any attack, not the spawn one
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_HIT, false, true, false, 900, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);    // C54: attack speed
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, false, true, false, 9000, 200, 4000, 6.f, 6.f) == SC_FAST_PH_END);    // action 1 after the hits
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, false, true, true, 9000, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);  // a collider still open
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_UNKNOWN, false, true, false, 9000, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);
    // TASK #138557: live 14:18, end pose had started, then act FFFF frame -1. Hold it. A later hit action or an open collider leaves it.
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_UNKNOWN, false, true, false, 9000, 200, 4000, 6.f, 6.f, true) == SC_FAST_PH_END);
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_HIT, false, true, false, 9000, 200, 4000, 6.f, 6.f, true) == SC_FAST_PH_ATTACK);
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, false, true, true, 9000, 200, 4000, 6.f, 6.f, true) == SC_FAST_PH_ATTACK);
    CHECK(sc_fast_chr_phase(false, SC_FAST_ACT_NOHIT, true, false, false, 300, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);  // data unreadable
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, true, false, false, 300, 200, 4000, 1.f, 6.f) == SC_FAST_PH_ATTACK);   // start off
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, false, true, false, 9000, 200, 4000, 6.f, 1.f) == SC_FAST_PH_ATTACK);  // end off
    // TASK #137872: 3B1AB live: counter f1.4 for the 2.1-2.6 s attach hold -> not moving -> attack rate, no x6
    CHECK(!sc_fast_spawn_moving(0.f, 1.4f, -1, 2.f, 100));                     // never advanced past the first step
    CHECK(!sc_fast_spawn_moving(0.f, 1.4f, 2000, 2.f, 100));                   // attach hold (the frozen case)
    CHECK(sc_fast_spawn_moving(0.f, 2.9f, 0, 2.f, 100));                       // pose runs
    CHECK(sc_fast_spawn_moving(0.f, 4.3f, 16, 2.f, 100));                      // a tick between two counter steps: still moving (no flip)
    CHECK(!sc_fast_spawn_moving(0.f, 1.9f, 0, 2.f, 100));                      // under the 2-frame lead
    CHECK(!sc_fast_spawn_moving(0.f, 46.1f, 150, 2.f, 100));                   // last frame, waiting for the game's next action
    { const float nan = std::numeric_limits<float>::quiet_NaN(); CHECK(!sc_fast_spawn_moving(0.f, nan, 0, 2.f, 100) && !sc_fast_spawn_moving(nan, 5.f, 0, 2.f, 100)); }
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, sc_fast_spawn_moving(0.f, 1.4f, 2000, 2.f, 100), false, true, 2000, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, sc_fast_spawn_moving(0.f, 13.f, 16, 2.f, 100), false, true, 2400, 200, 4000, 6.f, 6.f) == SC_FAST_PH_START);
    CHECK(sc_fast_chr_phase(true, SC_FAST_ACT_NOHIT, sc_fast_spawn_moving(0.f, 46.1f, 150, 2.f, 100), false, true, 2700, 200, 4000, 6.f, 6.f) == SC_FAST_PH_ATTACK);
    // TASK #138533: hit-action recovery tail (3B1AB C54: data last hit ends f116, action runs to f143)
    CHECK(sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 116, 130.f, false));             // tail
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 116, 117.5f, false));           // inside the margin
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 116, 60.f, false));             // before / during the hits
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 116, 130.f, true));             // a collider still open
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, SC_FAST_NO_END, 130.f, false)); // untimed / spawn rows: not certain
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 0, 130.f, false));
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_NOHIT, true, 116, 130.f, false));          // no-hit actions use sc_fast_chr_phase
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_UNKNOWN, true, 116, 130.f, false));
    CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, false, 116, 130.f, false));
    { const float nan = std::numeric_limits<float>::quiet_NaN(); CHECK(!sc_fast_hit_tail(SC_FAST_ACT_HIT, true, 116, nan, false)); }
    CHECK(sc_fast_chr_end(true, 2, 0, 0, false, true, 2, false, true) == SC_FAST_CHR_DONE);
    CHECK(sc_fast_chr_end(true, 2, 0, 0, false, true, 1, false, true) == SC_FAST_CHR_BLOCK);   // second hit not seen yet
    CHECK(sc_fast_chr_end(true, 2, 0, 0, false, true, 2, true, true) == SC_FAST_CHR_BLOCK);    // a hit still open
    CHECK(sc_fast_chr_end(true, 2, 0, 0, false, true, 3, false, false) == SC_FAST_CHR_BLOCK);  // live over-count, data says not past the last
    CHECK(sc_fast_chr_end(true, 2, 0, 1, false, true, 2, false, true) == SC_FAST_CHR_BLOCK);   // spawn event: not certain, end left alone
    CHECK(sc_fast_chr_end(true, 2, 1, 0, false, true, 2, false, true) == SC_FAST_CHR_BLOCK);   // untimed row
    CHECK(sc_fast_chr_end(true, 2, 0, 0, true, true, 2, false, true) == SC_FAST_CHR_BLOCK);    // chain cut at the max
    CHECK(sc_fast_chr_end(false, 0, 0, 0, false, false, 0, false, false) == SC_FAST_CHR_BLOCK);  // unread
    CHECK(sc_fast_chr_end(true, 0, 0, 0, false, false, 0, false, false) == SC_FAST_CHR_INERT);   // body part, no hit rows
    CHECK(sc_fast_chr_end(true, 0, 0, 0, false, true, 1, false, true) == SC_FAST_CHR_BLOCK);     // 'inert' part that hit: unknown
    CHECK(sc_fast_chr_end(true, 1, 0, 0, false, false, 0, false, false) == SC_FAST_CHR_BLOCK);   // hitter that has not hit yet
    // press phase
    CHECK(sc_fast_group_phase(true, 100, 2000, 0, 0, false, 1 << 30, 150) == SC_FAST_PH_START);
    CHECK(sc_fast_group_phase(true, 2000, 2000, 0, 0, false, 1 << 30, 150) == SC_FAST_PH_ATTACK);  // startup cap
    CHECK(sc_fast_group_phase(false, 500, 2000, 0, 1, true, 1 << 30, 150) == SC_FAST_PH_ATTACK);
    CHECK(sc_fast_group_phase(false, 900, 2000, 1, 0, false, 100, 150) == SC_FAST_PH_ATTACK);        // grace
    CHECK(sc_fast_group_phase(false, 900, 2000, 1, 0, false, 150, 150) == SC_FAST_PH_END);
    CHECK(sc_fast_group_phase(false, 900, 2000, 1, 1, false, 500, 150) == SC_FAST_PH_ATTACK);        // a helper still may hit
    CHECK(sc_fast_group_phase(false, 900, 2000, 1, 0, true, 500, 150) == SC_FAST_PH_ATTACK);         // something open
    CHECK(sc_fast_group_phase(false, 900, 2000, 0, 0, false, 500, 150) == SC_FAST_PH_ATTACK);        // only inert chrs: no end skip
    CHECK(sc_fast_group_phase(false, 0, 2000, 0, 0, false, 1 << 30, 150) == SC_FAST_PH_ATTACK);  // not armed: attack speed from the spawn frame
    // arm: certain data only, before the first hit, old enough, speed on (live 3B1AB: C53:0 > 1:0, not certain -> never armed)
    CHECK(!sc_fast_start_arm(false, 0, -1, 0.f, 0, 4, 500, 200, 6.f));      // 3B1AB-like data: no timed hit, not certain
    CHECK(!sc_fast_start_arm(true, 0, 1, 0.f, 20, 4, 0, 200, 6.f));         // spawn frame: never
    CHECK(!sc_fast_start_arm(true, 0, 1, 0.f, 20, 4, 199, 200, 6.f) && sc_fast_start_arm(true, 0, 1, 0.f, 20, 4, 200, 200, 6.f));
    CHECK(!sc_fast_start_arm(true, 0, 1, 0.f, 20, 4, 500, 200, 1.f));       // FastSummonStartSpeed off
    CHECK(!sc_fast_start_arm(true, 1, 1, 17.f, 20, 4, 500, 200, 6.f) && sc_fast_start_arm(true, 1, 1, 15.f, 20, 4, 500, 200, 6.f));  // at first hit - lead: no
    CHECK(!sc_fast_start_arm(true, -1, 1, 0.f, 20, 4, 500, 200, 6.f) && !sc_fast_start_arm(true, -2, 1, 0.f, 20, 4, 500, 200, 6.f) && !sc_fast_start_arm(true, 2, 1, 0.f, 20, 4, 500, 200, 6.f));
    // appearance collider (before the data's first hit) is not a hit; no usable data -> counted
    CHECK(!sc_fast_hit_counts(true, 0, 1, 5.f, 20, 4) && sc_fast_hit_counts(true, 1, 1, 18.f, 20, 4) && sc_fast_hit_counts(true, -1, 1, 0.f, 20, 4) && sc_fast_hit_counts(false, 0, -1, 0.f, 0, 4));
    // keys 1/1 (off): every phase gives the 645efbf5 rate
    for (int p = 0; p < 3; ++p) CHECK(sc_fast_phase_mul(p, 1.44f, 1.f, 1.f) == 1.44f);
    {  // human #141372 / #141378: per-core value tables
        ScValTable t{};
        CHECK(sc_vtab_parse(&t, L"8D402:13,5216E:40,ZZ,0:12,B18D3:4,3B1AB:30", SC_CORE_SPEED_MIN, SC_CORE_SPEED_MAX) == 2);  // 40, 4, id 0 skipped
        CHECK(sc_vtab_get(&t, 0x8D402, 0) == 13 && sc_vtab_get(&t, 0x3B1AB, 0) == 30 && sc_vtab_get(&t, 0x5216E, 0) == 0);
        CHECK(sc_core_speed(sc_vtab_get(&t, 0x8D402, 0), 1.6f) == 1.3f && sc_core_speed(0, 1.6f) == 1.6f);  // Enenra halfway; others universal
        wchar_t b[256]; sc_vtab_format(&t, b, 256);
        CHECK(wcscmp(b, L"8D402:13,3B1AB:30") == 0);
        CHECK(sc_vtab_set(&t, 0x8D402, 0, SC_CORE_SPEED_MIN, SC_CORE_SPEED_MAX) && sc_vtab_get(&t, 0x8D402, -1) == -1 && t.n == 1);  // out of range = removed
        ScValTable m{};
        CHECK(sc_vtab_parse(&m, L"8D402:1,5129B:0,1361D:2", 0, 1) == 2 && sc_vtab_get(&m, 0x8D402, 0) == 1 && sc_vtab_get(&m, 0x5129B, 7) == 0);
    }
    // TASK #142414: Fast summon pose hold
    CHECK(sc_fast_pose_ms_clamp(-5) == 0 && sc_fast_pose_ms_clamp(0) == 0 && sc_fast_pose_ms_clamp(500) == 500 && sc_fast_pose_ms_clamp(99999) == SC_FAST_POSE_MS_MAX);
    CHECK(sc_fast_pose_mul(0, 240.0) == 1.f && sc_fast_pose_mul(500, 0.0) == 1.f);  // off / not learned yet = game's own
    CHECK(std::fabs(sc_fast_pose_mul(120, 240.0) - 2.f) < 1e-4f);   // shorter hold = faster pose
    CHECK(std::fabs(sc_fast_pose_mul(480, 240.0) - 0.5f) < 1e-4f);  // longer hold = slower pose
    CHECK(sc_fast_pose_mul(1, 240.0) == SC_FAST_POSE_MUL_MAX && sc_fast_pose_mul(3000, 10.0) == SC_FAST_POSE_MUL_MIN);
    CHECK(sc_fast_pose_learn(0.0, 236.0, 1.f) == 236.0 && sc_fast_pose_learn(236.0, 57.0, 1.f) == 236.0);  // a stick cut never shrinks it
    CHECK(std::fabs(sc_fast_pose_learn(236.0, 480.0, 0.5f) - 240.0) < 1e-9);  // slowed pose: time x rate
    // TASK #142704: the toss freezes in its last quarter for FastSummonPoseMs; before the tail / off / unlearned = normal
    CHECK(sc_fast_pose_tail_rate(0, 640.0, 600.0) == 0.f && sc_fast_pose_tail_rate(2000, 0.0, 600.0) == 0.f);
    CHECK(sc_fast_pose_tail_rate(2000, 640.0, 400.0) == 0.f);
    CHECK(sc_fast_pose_tail_rate(2000, 640.0, 480.0) == SC_FAST_POSE_FREEZE);          // in the last quarter: frozen
    CHECK(sc_fast_pose_tail_rate(400, 640.0, 700.0, 100.0) == SC_FAST_POSE_FREEZE);     // past its learned end, still frozen until the hold time
    CHECK(sc_fast_pose_tail_rate(400, 640.0, 630.0, 400.0) == 0.f);  // hold time reached: normal speed again
    printf(g_fail ? "soul_core_api_test: %d FAIL\n" : "soul_core_api_test: PASS%.0d\n", g_fail);
    return g_fail ? 1 : 0;
}
