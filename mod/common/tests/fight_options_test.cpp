// fight_options_test.cpp - the shared page "Fight options" (common/fight_options.h) against a stand-in Bosses tool: which rows, their texts, what a
// press sends, the reset. No game. Build: py -m ziglang c++ -std=c++17 -Wall common/tests/fight_options_test.cpp -o build/fight_options_test.exe
#include <string.h>
#include <windows.h>
#include <string>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../fight_options.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int g_v[64], g_sets, g_refuse = -1;
static uint64_t g_ready;
static int TRule(int r) { return r < N3_BR_OWN || (g_ready & N3_BR_BIT(r)) ? g_v[r] : -1; }
static int TSet(int r, int v, int dir) { ++g_sets; if (r == g_refuse) return -1; return g_v[r] = dir ? g_v[r] + dir * 10 : v; }
static uint64_t TReady() { return g_ready; }
static void THost(const N3BossRulesHost*, uint64_t) {}
static int TCarry(const int*, int) { return 0; }
static void TFix(const char*, int) {}
static int g_gear = 1;
static bool GearSet(int on) { g_gear = on; return true; }
static std::vector<int> Rows(const fightopt::Set& s) { std::vector<int> v; fightopt::Rows(s, [&](int i) { v.push_back(i); }); return v; }
static bool In(const std::vector<int>& v, int item) { for (int i : v) if (i == item) return true; return false; }
static std::string Text(const fightopt::Set& s, int rule, bool* dim) { char b[200] = ""; fightopt::Text(s, fightopt::kItem + rule, ">", b, sizeof b, dim); return b; }

int main() {
    N3BossesApi t{};
    t.hdr.size = sizeof t; t.hdr.version = N3_BOSSES_VERSION;
    t.rule = TRule; t.rule_set = TSet; t.rules_ready = TReady; t.rules_host = THost; t.rules_carry = TCarry; t.rules_fix = TFix;
    const auto defaults = [] { for (const auto& r : fightopt::kRows) g_v[r.rule] = r.def; };
    defaults();
    g_ready = ~(uint64_t)0 & ~N3_BR_BIT(N3_BR_INSTANT_RESET) & ~N3_BR_BIT(N3_BR_NORMAL_DEATH);  // an older Training: neither row
    fightopt::Set rush{&t, 1, &GearSet, true, false}, practice{&t, 1, &GearSet, false, true};
    bool dim; char msg[200];
    const int I = fightopt::kItem;

    // the rows: the four rules first, no times while what they belong to is off, the speed only in practice, the gear row last of "You"
    auto v = Rows(rush);
    CHECK(v.size() == 12 && v[9] == I + N3_BR_BOSS_INF && v[0] == I + N3_BR_FINAL_BLOW && v[1] == I + N3_BR_NO_GRAPPLE && v[2] == I + N3_BR_LOOT && v[3] == I + N3_BR_DEATH_ANIM && v[4] == I + N3_BR_INF_HEALTH);
    CHECK(v[8] == fightopt::kItGear && !In(v, I + N3_BR_BOSS_SPEED) && In(Rows(practice), I + N3_BR_BOSS_SPEED));
    g_v[N3_BR_LOOT] = 1; CHECK(In(Rows(rush), I + N3_BR_FINAL_BLOW_MS) && !In(Rows(rush), I + N3_BR_COMBO_MS));
    g_v[N3_BR_NO_GRAPPLE] = 1; CHECK(!In(Rows(rush), I + N3_BR_FINAL_BLOW_MS) && In(Rows(rush), I + N3_BR_COMBO_MS));
    CHECK(Text(rush, N3_BR_FINAL_BLOW, &dim) == "> Require final blow: ON   (No grapple is on)" && dim);
    CHECK(Text(rush, N3_BR_COMBO_MS, &dim) == "> No-Grapple Finish Delay: < 1.0 s >" && !dim);
    defaults(); g_v[N3_BR_FINAL_BLOW] = 0; CHECK(Text(rush, N3_BR_DEATH_ANIM, &dim) == "> Boss death animation: OFF   (final blow is off)" && dim);
    defaults(); g_ready |= N3_BR_BIT(N3_BR_INSTANT_RESET); CHECK(In(Rows(rush), I + N3_BR_INSTANT_RESET)); g_ready &= ~N3_BR_BIT(N3_BR_INSTANT_RESET);
    CHECK(!In(Rows(rush), I + N3_BR_NORMAL_DEATH)); g_ready |= N3_BR_BIT(N3_BR_NORMAL_DEATH); CHECK(Rows(rush).back() == I + N3_BR_NORMAL_DEATH && Text(rush, N3_BR_NORMAL_DEATH, &dim) == "> Normal death in boss fights: OFF" && !dim); g_ready &= ~N3_BR_BIT(N3_BR_NORMAL_DEATH);
    { fightopt::Set s = rush; s.gear = -1; CHECK(!In(Rows(s), fightopt::kItGear)); }
    // the run says what its records do with it, on the "You" rows only
    CHECK(strstr(fightopt::Group(rush, I + N3_BR_DAMAGE), "assisted") && !strcmp(fightopt::Group(practice, I + N3_BR_DAMAGE), "You") && !strcmp(fightopt::Group(rush, I + N3_BR_LOOT), "Rules"));

    // a press: A flips a switch, Left / Right steps, A puts a number back
    CHECK(fightopt::Change(rush, I + N3_BR_LOOT, 0, msg, sizeof msg) && g_v[N3_BR_LOOT] == 1 && !msg[0]);
    CHECK(fightopt::Change(rush, I + N3_BR_DAMAGE, 1, msg, sizeof msg) && g_v[N3_BR_DAMAGE] == 110 && Text(rush, N3_BR_DAMAGE, &dim) == "> Your damage: < 110% >");
    fightopt::Change(rush, I + N3_BR_DAMAGE, 0, msg, sizeof msg); CHECK(g_v[N3_BR_DAMAGE] == 100);
    fightopt::Change(rush, fightopt::kItGear, 0, msg, sizeof msg); CHECK(g_gear == 0);
    CHECK(!fightopt::Change(rush, 12345, 0, msg, sizeof msg));

    // nobody carries them out: dim, the row says what to do, a press changes nothing
    const uint64_t all = g_ready; g_ready = 0; g_sets = 0;
    CHECK(Text(rush, N3_BR_LOOT, &dim).find("(turn on Training)") != std::string::npos && dim);
    fightopt::Change(rush, I + N3_BR_LOOT, 0, msg, sizeof msg); CHECK(!g_sets && strstr(msg, "turn on Training"));
    CHECK(Rows(rush).size() == Rows(practice).size() && In(Rows(rush), I + N3_BR_BOSS_INF) && !In(Rows(practice), I + N3_BR_BOSS_INF));
    fightopt::Set none{nullptr, -1, nullptr, true, false};
    CHECK(Rows(none).size() == 11 && Text(none, N3_BR_LOOT, &dim) == "> Boss loot: OFF   (needs the Bosses tool)" && dim && fightopt::Differ(none) == -1 && !fightopt::Reset(none));
    fightopt::Change(none, I + N3_BR_LOOT, 0, msg, sizeof msg); CHECK(strstr(msg, "Bosses tool"));

    // the boss's infinite health: a row of a run, not of a Training that does not know it
    g_ready = all & ~N3_BR_BIT(N3_BR_BOSS_INF); CHECK(!In(Rows(rush), I + N3_BR_BOSS_INF)); g_ready = all; g_v[N3_BR_BOSS_INF] = 0;
    CHECK(Text(rush, N3_BR_BOSS_INF, &dim) == "> Boss infinite health: OFF" && !dim && fightopt::Change(rush, I + N3_BR_BOSS_INF, 0, msg, sizeof msg) && g_v[N3_BR_BOSS_INF] == 1);
    // reset: every rule of the page, the speed only where it is on the page
    g_ready = all; for (int& x : g_v) x = 777;
    CHECK(fightopt::Differ(rush) == fightopt::kRowN - 1 - !(all & N3_BR_BIT(N3_BR_INSTANT_RESET)) - !(all & N3_BR_BIT(N3_BR_NORMAL_DEATH)) && !fightopt::Reset(rush) && g_v[N3_BR_LOOT] == 0 && g_v[N3_BR_FINAL_BLOW] == 1 && g_v[N3_BR_FINAL_BLOW_MS] == 6000 && g_v[N3_BR_BOSS_DAMAGE] == 100 && g_v[N3_BR_BOSS_SPEED] == 777);
    CHECK(fightopt::Differ(rush) == 0 && fightopt::Differ(practice) == 1 && !fightopt::Reset(practice) && g_v[N3_BR_BOSS_SPEED] == 100);
    { fightopt::Set s = rush; s.gear = 0; g_gear = 0; CHECK(fightopt::Differ(s) == 1 && !fightopt::Reset(s) && g_gear == 1); }  // the gear row too
    g_refuse = N3_BR_LOOT; g_v[N3_BR_LOOT] = 1; CHECK(fightopt::Reset(rush) == 1);
    fightopt::Change(rush, I + N3_BR_LOOT, 0, msg, sizeof msg); CHECK(strstr(msg, "cannot be changed"));
    for (const auto& r : fightopt::kRows) CHECK(strlen(r.help) > 10 && strlen(r.help) < 240);
    CHECK(strlen(fightopt::kOpenHelp) < 250);
    printf("fight_options_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
