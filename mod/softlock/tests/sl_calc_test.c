// sl_calc_test.c - the rules of the soft lock without a game: who a swing goes to, the turn, the pull, forward + button, and a whole fight step by step.
#include <stdio.h>
#include "../sl_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static SlFoe At(uint64_t c, float deg, float cm) { const SlFoe f = {c, (uint32_t)(c + 100), sinf(deg / SL_DEG) * cm, 0.f, cosf(deg / SL_DEG) * cm, 0, 0}; return f; }
static const SlCfg kCfg = {700.f, 80.f, 6, 1, 0, 0, 0};
#define FREE 6.2831853f
static int Who(const SlFoe* f, int n, float face, float stick, uint64_t keep) {  // degrees; the enemy's number, 0 = nobody
    static const float me[3] = {0, 0, 0};
    const int i = SlPick(f, n, me, face / SL_DEG, stick == FREE ? FREE : SlWrap(stick / SL_DEG), keep, (uint32_t)(keep + 100), &kCfg);
    return i < 0 ? 0 : (int)f[i].c;
}
int main(void) {
    SlFoe f[SL_FOES] = {At(1, 0, 220), At(2, -90, 240), At(3, 140, 200), At(4, 40, 600)};
    // the stick is pushed: whoever it points at
    CHECK(Who(f, 4, 0, 0, 0) == 1 && Who(f, 4, 0, -90, 0) == 2 && Who(f, 4, 0, -60, 0) == 2 && Who(f, 4, 0, 140, 0) == 3 && Who(f, 4, 0, -175, 0) == 3);
    CHECK(Who(f, 4, 0, 80, 0) == 0);                                    // nobody there: no target, he swings where he points
    CHECK(Who(f, 4, 0, 20, 0) == 1 && Who(f, 4, 0, 42, 0) == 4);        // the far one behind him only when it points past the close one
    CHECK(Who(f, 4, 0, -90, 1) == 2 && Who(f, 4, 0, 140, 1) == 3);      // a flick between two hits: the next one goes to somebody else
    { SlFoe g[2] = {At(1, -20, 220), At(2, 20, 220)}; CHECK(Who(g, 2, 0, 3, 1) == 1 && Who(g, 2, 0, 3, 2) == 2 && Who(g, 2, 0, 15, 1) == 2); }  // between two: the one he is on
    // the stick is let go
    CHECK(Who(f, 4, 0, FREE, 0) == 1 && Who(f, 4, 0, FREE, 2) == 2);    // a new string: the closest, sooner the one in front; else the one the string is on
    { SlFoe g[2] = {At(1, 0, 300), At(2, 0, 120)}; CHECK(Who(g, 2, 0, FREE, 1) == 1); }  // somebody who steps closer does not take the string over
    { SlFoe g[1] = {At(1, 180, 200)}; CHECK(Who(g, 1, 0, FREE, 0) == 1); }  // the only one, behind him
    { SlFoe g[2] = {At(1, 180, 150), At(2, 10, 300)}; CHECK(Who(g, 2, 0, FREE, 0) == 2); }
    { SlFoe g[1] = {At(1, 0, 500)}; CHECK(Who(g, 1, 0, FREE, 0) == 0 && Who(g, 1, 0, FREE, 1) == 1 && Who(g, 1, 0, 0, 0) == 1); g[0] = At(1, 0, 640); CHECK(Who(g, 1, 0, FREE, 1) == 0); }
    { SlFoe g[1] = {At(1, 0, 710)}; CHECK(Who(g, 1, 0, 0, 0) == 0); g[0] = At(1, 0, 200); g[0].y = 300; CHECK(Who(g, 1, 0, 0, 0) == 0 && Who(g, 1, 0, FREE, 1) == 0); }
    // in the air (user 2026-12-30): a weapon up to 4.5 m, thrown and cast up to 9 m and to a ledge; who stands on a ledge is still not a weapon's
    { const float me[3] = {0, 0, 0}; SlCfg b = kCfg; b.blade = 1; SlCfg c = kCfg; c.cast = 1; SlFoe g[2] = {At(1, 0, 200), At(2, 20, 210)}; const uint64_t N = 0;
      g[0].y = 400; CHECK(SlPick(g, 1, me, 0, 0, N, 0, &b) == -1 && SlPick(g, 1, me, 0, 0, N, 0, &c) == 0); g[0].air = 1; CHECK(SlPick(g, 1, me, 0, 0, N, 0, &b) == 0 && SlPick(g, 1, me, 0, FREE, 1, 101, &b) == 0 && SlPick(g, 1, me, 0, 0, N, 0, &c) == 0);
      g[0].y = 460; CHECK(SlPick(g, 1, me, 0, 0, N, 0, &b) == -1 && SlPick(g, 1, me, 0, 0, N, 0, &c) == 0); g[0].y = 890; CHECK(SlPick(g, 1, me, 0, 0, N, 0, &c) == 0); g[0].y = 910; CHECK(SlPick(g, 1, me, 0, 0, N, 0, &c) == -1);
      g[0].y = 400; CHECK(SlPick(g, 2, me, 0, 0, N, 0, &b) == 1 && SlPick(g, 2, me, 0, 0, N, 0, &c) == 0);   // one 4 m overhead, one on the ground beside him: the blade takes the one it reaches, the kunai the one he points at
      g[1] = At(2, 90, 200); CHECK(SlPick(g, 2, me, 0, 0, N, 0, &b) == 0);   // clearly pointed at: him
      g[0].y = 150; g[1] = At(2, 20, 210); CHECK(SlPick(g, 2, me, 0, 0, N, 0, &b) == 0);   // hovering a little: like on the ground
      CHECK(SlPull(250, 200, 1, 0, 0, 0, 1, &kCfg) > 0.f && SlPull(250, 200, 0, 0, 0, 0, 1, &kCfg) == 0.f && SlPull(250, 270, 1, 0, 0, 0, 1, &kCfg) == 0.f && SlPull(250, -90, 1, 0, 0, 0, 1, &kCfg) == 0.f);
      CHECK(SlKind(0x6248) == 2 && SlKind(0x853C) == 1 && SlKind(0x28B6) == 1 && SlKind(0x429D) == 3); }
    { SlFoe g[2] = {At(1, 0, 200), At(1, 0, 200)}; g[0].id = 7; CHECK(SlHas(g, 2, 1, 101) == 1 && SlHas(g, 1, 1, 101) < 0 && SlHas(g, 2, 0, 0) < 0); }  // same address, somebody new
    { SlFoe g[1] = {{1, 101, NAN, 0, 0, 0, 0}}; CHECK(Who(g, 1, 0, 0, 0) == 0 && Who(g, 1, 0, FREE, 0) == 0); g[0] = At(1, 0, 0); CHECK(Who(g, 1, 0, 0, 0) == 0); }
    CHECK(Who(f, 0, 0, 0, 0) == 0 && Who(f, 0, 0, FREE, 5) == 0);
    // from every side and with the stick up to 25 degrees off: always him, and never an enemy more than 50 degrees off the stick
    for (int a = -180; a < 180; a += 5) for (int off = -25; off <= 25; off += 5) { SlFoe g[1] = {At(1, (float)a, 250)}; CHECK(Who(g, 1, 77, (float)(a + off), 0) == 1); }
    for (int s = -180; s < 180; s += 3) { const int w = Who(f, 4, 0, (float)s, 0); if (w) { const float me[3] = {0, 0, 0}; CHECK(SlOff((float)s / SL_DEG, SlDir(&f[w - 1], me)) * SL_DEG <= 50.1f); } }
    CHECK(SlCone(100, 700) == 50.f && fabsf(SlCone(700, 700) - 25.f) < .01f && SlCone(5000, 700) >= 24.9f && SlCone(300, 150) == 50.f);

    // the turn: there after exactly so many steps from any side, never slower than the game, at 60 and at 120 pictures
    for (int fps = 60; fps <= 120; fps += 60) for (int a = 0; a <= 180; a += 15) {
        const float dt = 60.f / (float)fps; float left = (float)a / SL_DEG;
        for (float t = 0.f; t < 6.f; t += dt) { const float by = SlTurn(.14f, left, t, 6, dt) * dt; CHECK(by <= SL_TURN_MOST * dt + .001f); left -= by > left ? left : by; }
        CHECK(left < .01f);
    }
    CHECK(SlTurn(.3f, .1f, 0, 6, 1.f) == .3f && SlTurn(.1f, 3.f, 6, 6, 1.f) == .1f && SlTurn(0.f, 3.f, 9, 6, 1.f) == 0.f && SlTurn(.1f, 3.f, 0, 6, 0.f) == .1f && SlTurn(0.f, 9.f, 5, 6, 1.f) == SL_TURN_MOST);
    CHECK(SlTurn(.1f, 1.f, 0, 0, 1.f) == .1f);
    CHECK(SlFrames(2, 0.f) == 2 && SlFrames(2, 1.9f) == 2 && SlFrames(2, 2.f) == 3 && SlFrames(1, 1.f) == 3 && SlFrames(3, 5.f) == 3 && SlFrames(6, 4.f) == 6 && SlFrames(0, 1.f) == 0);
    for (int set = 1; set < 4; ++set) for (float dt = .25f; dt <= 1.f; dt *= 2.f) { float left = SL_PI, t = 0.f; for (; t < 5.f; t += dt) { const float by = SlTurn(0.f, left, t, SlFrames(set, t), dt) * dt; left -= by > left ? left : by; } CHECK(left < .02f); }   // right behind him, a move that does not turn by itself: there in three

    // the pull: just out of reach only; it ends in front of him, never past the setting, a pause (dt 0) moves nobody
    for (int fps = 60; fps <= 120; fps += 60) for (float d0 = 60.f; d0 < 600.f; d0 += 7.f) {
        const float dt = 60.f / (float)fps; float d = d0, sum = 0.f;
        for (int i = 0; i < 40; ++i) { const float w = SlPull(d, 0, 0, 0, sum, i, dt, &kCfg); CHECK(w >= 0.f && w <= SL_PULL_SPEED * dt + .001f); d -= w; sum += w; }
        CHECK(sum <= kCfg.pull + .01f && (d0 <= SL_REACH + 4.f ? sum == 0.f : d >= SL_REACH - .01f));
        if (d0 > SL_REACH + kCfg.pull * 2.f) CHECK(sum == 0.f);
        if (fps == 60 && d0 > 215.f && d0 < 255.f) CHECK(d < SL_REACH + 8.f);
    }
    // the same swing at 30, 60, 120 and 240 steps a second: turned and carried the same
    for (float dt = 2.f; dt > .2f; dt *= .5f) {
        float left = 2.5f, t = 0.f; while (t < 6.f) { const float by = SlTurn(.14f, left, t, 6, dt) * dt; left -= by > left ? left : by; t += dt; } CHECK(left < .02f && t < 7.f);
        float d = 250.f, sum = 0.f; for (t = 0.f; t < 30.f; t += dt) { const float w = SlPull(d, 0, 0, 0, sum, t, dt, &kCfg); d -= w; sum += w; } CHECK(sum > 58.f && sum < 65.1f);
    }
    CHECK(SlOwn(1, 0.f) && SlOwn(1, 1e9f) && SlOwn(0, 1e9f) && SlOwn(0, 80.f) && !SlOwn(0, 8.f));
    CHECK(SlPull(250, 0, 0, .8f, 0, 0, 1, &kCfg) == 0.f && SlPull(250, 90, 0, 0, 0, 0, 1, &kCfg) == 0.f && SlPull(250, -90, 0, 0, 0, 0, 1, &kCfg) == 0.f && SlPull(250, 0, 0, 0, 0, 0, 0, &kCfg) == 0.f);
    { SlCfg off = kCfg; off.pull = 0; CHECK(SlPull(250, 0, 0, 0, 0, 0, 1, &off) == 0.f); }

    // forward + button: only a direction together with an attack button; a dodge or a run with a direction stays the game's
    { const uint16_t a[3] = {0x1F, 1, 0xFFFF}, b[3] = {0x1F, 2, 0xFFFF}, c[3] = {1, 0xFFFF, 0x1F}, d[3] = {0x23, 0, 0xFFFF}, e[3] = {0, 0x20, 0xFFFF}, g[3] = {0xD1, 0x29, 0xFFFF}, h[3] = {0x1F, 0xFFFF, 1}, k[3] = {0xFFFF, 0xFFFF, 0xFFFF};
      CHECK(SlAsks(a) && !SlAsks(b) && !SlAsks(c) && !SlAsks(d) && SlAsks(e) && SlAsks(g) && !SlAsks(h) && !SlAsks(k));
      CHECK(SlByButton(a) && SlByButton(e) && !SlByButton(h) && !SlByButton(k)); }
    CHECK(SlAttack(1ull << 40, 0x700) && SlAttack(1ull << 41, 0x700) && !SlAttack(1ull << 51, 0x700) && !SlAttack(0, 0x700) && !SlAttack(1, 0x700));
    CHECK(!SlAttack(1ull << 41, 0x1600) && !SlAttack(1ull << 41, 0x19FF) && SlAttack(1ull << 41, 0x15FF) && SlAttack(1ull << 41, 0x1A00));
    CHECK(SlPushed(0) && SlPushed(-3.1f) && !SlPushed(6.2831853f) && !SlPushed(NAN) && SlWrap(NAN) == 0.f && fabsf(SlWrap(7.f) - .7168147f) < 1e-4f);
    CHECK(SlClamp(5, 0, 3) == 3 && SlClamp(-5, 0, 3) == 0 && SlClamp(2, 0, 3) == 2);

    { SlFoe g[2] = {At(1, 0, 200), At(2, 30, 320)}; g[0].wall = 1; CHECK(Who(g, 2, 0, 0, 1) == 2 && Who(g, 2, 0, FREE, 1) == 2); g[1].wall = 1; CHECK(Who(g, 2, 0, 0, 0) == 0 && Who(g, 2, 0, FREE, 2) == 0); }  // behind a wall
    CHECK(SlWall(100, 300, 0) && !SlWall(100, 300, 1) && !SlWall(20, 300, 0) && !SlWall(260, 300, 0));

    // out of reach (Reach 80: 265 cm): the close one he points at roughly, unless the stick is clearly on the far one; the one at arm's length is not left for somebody 2 m off without a clear flick; a throw or a spell goes where it is pointed
    { const float me[3] = {0, 0, 0}; SlCfg b = kCfg; b.blade = 1; SlCfg t = kCfg; SlFoe g[3] = {At(1, 0, 180), At(2, 60, 480), At(3, -120, 160)};
      #define PICK(n, s, k, c) SlPick(g, n, me, 0, (s) / SL_DEG, (uint64_t)(k), (uint32_t)((k) + 100), &(c))
      CHECK(PICK(2, 40.f, 0, b) == 0 && PICK(2, 40.f, 0, t) == 1); CHECK(PICK(2, 58.f, 0, b) == 1 && PICK(2, 58.f, 1, b) == 1); CHECK(PICK(3, 78.f, 0, b) == 1);   // 78 degrees beside the close one: the stick means the other side
      CHECK(PICK(2, 25.f, 0, b) == 0); g[1] = At(2, 25, 480); CHECK(PICK(2, 25.f, 0, b) == 0);   // both in the same direction: the close one is in the way anyway
      g[0] = At(1, 0, 83); g[1] = At(2, 95, 247); CHECK(PICK(2, 70.f, 1, b) == 0 && PICK(2, 70.f, 0, b) == 1 && PICK(2, 90.f, 1, b) == 1 && PICK(2, 82.f, 1, b) == 1);
      g[1] = At(2, 60, 150); CHECK(PICK(2, 40.f, 0, b) == 1); g[0].wall = 1; g[1] = At(2, 60, 480); CHECK(PICK(2, 40.f, 0, b) == 1); g[0].wall = 0; g[0].y = 300; CHECK(PICK(2, 40.f, 0, b) == 1);
      for (int s = -180; s < 180; ++s) { SlFoe h[1] = {At(1, 0, 500)}; CHECK(SlPick(h, 1, me, 0, (float)s / SL_DEG, 0, 0, &b) == SlPick(h, 1, me, 0, (float)s / SL_DEG, 0, 0, &t)); } }

    // the one he is on stays his with the thumb far beside him, while he is close and nobody else is there
    { SlFoe g[2] = {At(1, 0, 120), At(2, 110, 200)};
      CHECK(Who(g, 1, 0, 60, 0) == 0 && Who(g, 1, 0, 60, 1) == 1 && Who(g, 1, 0, 74, 1) == 1 && Who(g, 1, 0, 80, 1) == 0 && Who(g, 1, 0, -74, 1) == 1);
      CHECK(Who(g, 2, 0, 70, 1) == 2 && Who(g, 2, 0, 58, 1) == 1); g[0] = At(1, 0, 260); CHECK(Who(g, 1, 0, 60, 1) == 0);
      g[0] = At(1, 0, 120); SlCfg in = kCfg; in.hold = 0; const float me[3] = {0, 0, 0}; CHECK(SlPick(g, 1, me, 0, 60.f / SL_DEG, g[0].c, g[0].id, &in) == -1); }  // an input: the plain cone
    CHECK(SlStays(0x42B7) && SlStays(0x436F) && SlStays(0x28B6) && SlStays(0x28FD) && SlStays(0x2718) && SlStays(0x84D0) && SlStays(0x854F));
    CHECK(!SlStays(0x6248) && !SlStays(0x468) && !SlStays(0x25FF) && !SlStays(0x2A00) && !SlStays(0x83FF) && !SlStays(0x8600) && !SlStays(0x63A9));
    CHECK(!SlAttack(1ull << 40, 0x6D61) && !SlAttack(1ull << 40, 0x6D8E) && !SlAttack(1ull << 40, 0x1F36) && !SlAttack(1ull << 40, 0x1F38));  // bow, rifle, cannon
    CHECK(SlAttack(1ull << 40, 0x6CFF) && SlAttack(1ull << 40, 0x6E00) && SlAttack(1ull << 40, 0x1F35) && SlAttack(1ull << 41, 0x28B6) && SlAttack(1ull << 40, 0x84D0));

    // the stick held as it was when he chose (user 2026-12-28 20:28): two in a line, side by side or one behind the other, and he stays on the one he has, near or far one
    { SlFoe g[2] = {At(1, 4, 320), At(2, -6, 130)}; const float me[3] = {0, 0, 0}; SlCfg st = kCfg; st.still = 1;
      CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 0 && SlPick(g, 2, me, 0, 0, 2, 102, &st) == 1 && SlPick(g, 2, me, 0, 0, 0, 0, &st) == 1);
      g[0] = At(1, 90, 200); CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 0); g[0] = At(1, 110, 200); CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 1);   // he went round him: his up to 100 degrees beside the stick
      g[0] = At(1, 0, 690); CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 1); g[0] = At(1, 0, 300); g[0].wall = 1; CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 1); g[0].wall = 0; st.hold = 0; g[0] = At(1, 90, 200); CHECK(SlPick(g, 2, me, 0, 0, 1, 101, &st) == 1); }   // too far, behind a wall, an input: by the plain rules
    CHECK(SlStill(0.f, .4f, 100.f) && !SlStill(0.f, .5f, 100.f) && SlStill(3.1f, -3.1f, 0.f) && !SlStill(7.f, 0.f, 0.f) && !SlStill(0.f, 6.2831853f, 0.f) && !SlStill(0.f, 0.f, 800.f));
    // a flick of the thumb between two who stand 30 degrees apart does not change him, one that means the other does
    { SlFoe g[2] = {At(1, 0, 200), At(2, 30, 200)}; CHECK(Who(g, 2, 0, 20, 1) == 1 && Who(g, 2, 0, 27, 1) == 1 && Who(g, 2, 0, 40, 1) == 2 && Who(g, 2, 0, 27, 0) == 2); }
    // what the game does not turn: ninjutsu and items of the mark, not a Guardian Spirit skill, not an attack
    // his weapon's own rows (3.01.01): the dash and the leaps, not the ones without the mark, not steps, changes of stance or style, shots, other files
    CHECK(SlAimed(0x20020000000200ull, 0x6334, 5513, SL_NOSKILL) && SlAimed(0x20020000000000ull, 0x6309, 5110, SL_NOSKILL) && SlAimed(0x200A0000000000ull, 0x6216, 3720, SL_NOSKILL) && SlAimed(0x20090000000000ull, 0x6254, 4720, SL_NOSKILL) && SlAimed(0x20020000040200ull, 0x6306, 5031, SL_NOSKILL));
    CHECK(!SlAimed(0x20000000000ull, 0x6334, 5513, SL_NOSKILL) && !SlAimed(0x20000000000000ull, 0x6334, 5513, SL_NOSKILL) && !SlAimed(0x20020000000000ull, 0x62A7, 1080, SL_NOSKILL) && !SlAimed(0x20021000008400ull, 0x62A7, 1101, SL_NOSKILL) && !SlAimed(0x20021008000400ull, 0x6468, 1100, SL_NOSKILL));
    CHECK(!SlAimed(0x20020000000000ull, 0x6D61, 5000, SL_NOSKILL) && !SlAimed(0x20010000000000ull, 0x4E4B, 1040, SL_NOSKILL) && !SlAimed(0x20020000000000ull, 0x853B, 5000, SL_NOSKILL) && !SlAimed(0x20010000200100ull, 0x6205, 2051, SL_NOSKILL));
    CHECK(SlAimed(0x20020000000000ull, 0x62A7, 1080, 0xAC88) && SlAimed(0x20020000000000ull, 0x62A8, 5071, 0xAC88) && SlAimed(0x20021100000500ull, 0x6279, 5910, 0x1234) && !SlAimed(0x20000000000ull, 0x6251, 4502, 0x6CE4) && !SlAimed(0x20020000000000ull, 0x853B, 5000, 0x2B3E));   // Heaven Flash, Falcon Kick; not Haze II (no mark), no ninjutsu
    CHECK(SlOwnWay(0x20020000000200ull) && !SlOwnWay(0x20000000000ull) && SlAnswer(0x6CE4) && SlAnswer(0x0CE7) && !SlAnswer(0xAC06));
    { float d = 560.f, p = 0.f; for (int t = 0; t < 30; ++t) { const float w = SlAnswerWay(d, 0, 0, p, (float)t, 1.f); CHECK(w <= SL_ANSWER_SPEED && (t < SL_ANSWER_FRAMES || w == 0.f)); d -= w; p += w; } CHECK(d < SL_REACH && p <= SL_ANSWER_PULL); CHECK(SlAnswerWay(800, 0, 0, 0, 0, 1) == 0.f && SlAnswerWay(400, 0, 1.5f, 0, 0, 1) == 0.f && SlAnswerWay(150, 0, 0, 0, 0, 1) == 0.f); }   // he stands right before him when the blow comes; not across the yard
    CHECK(SlCast(SL_NOTURN_BIT | 1ull << 40, 0x853B) && SlCast(SL_NOTURN_BIT, 0x28FB) && !SlCast(1ull << 40, 0x853B) && !SlCast(SL_NOTURN_BIT, 0x42B7) && !SlCast(SL_NOTURN_BIT, 0x6248));

    // a fight: three around him, let go of the stick, then a flick to each; every third hit lands on the one he pointed at
    { SlFoe g[3] = {At(1, 10, 230), At(2, 130, 210), At(3, -115, 260)}; float face = 0; uint64_t on = 0; const float to[6] = {FREE, FREE, 120, FREE, -110, FREE}; const int want[6] = {1, 1, 2, 2, 3, 3};
      for (int i = 0; i < 6; ++i) { on = (uint64_t)Who(g, 3, face, to[i], on); CHECK((int)on == want[i]); if (on) { const float me[3] = {0, 0, 0}; face = SlDir(&g[on - 1], me) * SL_DEG; } } }
    puts(bad ? "FAILED" : "soft lock rules: ok");
    return bad != 0;
}
