// The rules of Mod Combos (mc_calc.h): master switch, single switch, a partner that is missing or off, this mod not there.
#include "../mc_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static N3ComboInfo C(int m, int p) { N3ComboInfo c = {sizeof c, 1, m, p, "AMod", "BMod", "A Mod", "B Mod", "a bonus"}; return c; }
static const char* Why(int m, int p) { static char w[96]; const N3ComboInfo c = C(m, p); McWhy(&c, w, sizeof w); return w; }
static const char* Row(N3ComboInfo c, int own) { static char r[MC_ROW]; McRowText(&c, own, 1, r); return r; }

int main(void) {
    char a[MC_KEY], b[MC_KEY];
    // this mod on: both switches must be on. Off (or not installed: nobody sets anything) = on
    CHECK(McWant(1, 1, 1) && !McWant(1, 1, 0) && !McWant(1, 0, 1) && !McWant(1, 0, 0));
    CHECK(McWant(0, 1, 1) && McWant(0, 1, 0) && McWant(0, 0, 1) && McWant(0, 0, 0));
    // one key per pair
    McKey("Weather", "BossRush", a); McKey("BossRush", "Weather", b);
    CHECK(!strcmp(a, "BossRush+Weather") && !strcmp(a, b));
    McKey("camki", "CamKi2", a); McKey("CamKi2", "camki", b);
    CHECK(!strcmp(a, "camki+CamKi2") && !strcmp(a, b));
    McKey("01234567890123456789012345678901", "A1234567890123456789012345678901", a);
    CHECK(strlen(a) == 65);
    // why a combo cannot work
    CHECK(!*Why(N3COMBO_ON, N3COMBO_ON));
    CHECK(!strcmp(Why(N3COMBO_ON, N3COMBO_OFF), "Turn on B Mod") && !strcmp(Why(N3COMBO_OFF, N3COMBO_ON), "Turn on A Mod"));
    CHECK(!strcmp(Why(N3COMBO_OFF, N3COMBO_OFF), "Turn on A Mod and B Mod"));
    CHECK(!strcmp(Why(N3COMBO_ON, N3COMBO_MISSING), "B Mod is not installed") && !strcmp(Why(N3COMBO_OFF, N3COMBO_MISSING), "B Mod is not installed"));
    CHECK(!strcmp(Why(N3COMBO_ON, N3COMBO_RESTART), "B Mod starts with the next game start") && !strcmp(Why(N3COMBO_BROKEN, N3COMBO_ON), "A Mod did not start"));
    // the row: the choice stays visible, whatever is missing; a long text never pushes the switch out
    CHECK(!strcmp(Row(C(N3COMBO_ON, N3COMBO_ON), 1), "A Mod + B Mod\ta bonus  [ON]"));
    CHECK(!strcmp(Row(C(N3COMBO_ON, N3COMBO_OFF), 0), "A Mod + B Mod\tTurn on B Mod  [OFF]"));
    { const N3ComboInfo c = C(N3COMBO_ON, N3COMBO_ON), off = C(N3COMBO_ON, N3COMBO_OFF); char r[MC_ROW];  // all of them off: no row looks active
      McRowText(&c, 1, 0, r); CHECK(!strcmp(r, "A Mod + B Mod\tAll combos is off  [ON]"));
      McRowText(&off, 1, 0, r); CHECK(!strcmp(r, "A Mod + B Mod\tTurn on B Mod  [ON]")); }
    { N3ComboInfo c = C(N3COMBO_ON, N3COMBO_ON);
      c.mod_shown = c.partner_shown = "A very long name that never ends, not even here";
      c.text = "sixty-four letters of text are the most that a manifest can have.";
      const char* r = Row(c, 0);
      CHECK(strlen(r) < MC_ROW && !strcmp(r + strlen(r) - 7, "  [OFF]")); }
    // the settings of a combo
    { N3ComboSetting s = {sizeof s, N3COMBO_SET_SLIDER, 40, 0, 200, 15, "A", "B", "Points", "", "S", "K", "", L"x.ini"};
      char t[40];
      CHECK(McSettingStep(&s, 40, 1) == 55 && McSettingStep(&s, 10, -1) == 0 && McSettingStep(&s, 195, 1) == 200 && McSettingStep(&s, 120, 0) == 40);
      McSettingText(&s, 55, t, sizeof t); CHECK(!strcmp(t, "< 55 >"));
      s.kind = N3COMBO_SET_LIST; s.hi = 2; s.def = 1; s.items = "Small,Large,Very large";
      CHECK(McSettingStep(&s, 2, 1) == 0 && McSettingStep(&s, 0, -1) == 2 && McSettingStep(&s, 0, 0) == 1);
      McSettingText(&s, 0, t, sizeof t); CHECK(!strcmp(t, "< Small >"));
      McSettingText(&s, 2, t, sizeof t); CHECK(!strcmp(t, "< Very large >"));
      CHECK(McFit(-3, 0, 1) == 0 && McFit(7, 0, 1) == 1 && McFit(5, 0, 200) == 5); }
    puts(bad ? "mc_calc_test FAILED" : "mc_calc_test: ok");
    return bad != 0;
}
