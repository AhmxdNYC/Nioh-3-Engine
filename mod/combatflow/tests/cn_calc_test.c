// cn_calc_test.c - Cancel's rules without the game: which actions count, the unchanged places, the state and its texts.
#include <stdio.h>
#include <windows.h>
#include "../cn_calc.h"
#include "../cf_defaults.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static void Key(uint8_t* k, int in, int in2, int c0, int c1, unsigned skill) {
    memset(k, 0xFF, CN_KEY_SIZE); k[0x2A] = 0;
    *(uint16_t*)(k + 0x10) = (uint16_t)in; *(uint16_t*)(k + 0x12) = (uint16_t)in2; *(uint16_t*)(k + 0x20) = (uint16_t)c0; *(uint16_t*)(k + 0x22) = (uint16_t)c1; *(uint32_t*)(k + 0x3C) = skill;
}
static void Keys(void) {
    static const int own[] = {0xFFFF, 0x05, 0x10, 0x1F, 0x20, 0x21, 0x22, 0x23}, others[] = {0x00, 0x01, 0x02, 0x17, 0x18, 0x3E, 0xA8, 0xAA, 0xD1, 0xD2};
    uint8_t k[CN_KEY_SIZE];
    for (int i = 0; i < 8; ++i) { Key(k, own[i], 0xFFFF, 0, 0, ~0u); CHECK(CnOwnKey(k)); Key(k, own[i], 0xFFFF, 0, 0, 0x86B3); CHECK(!CnOwnKey(k)); Key(k, own[i], 0xAF, 0, 0, ~0u); CHECK(!CnOwnKey(k)); }
    for (int i = 0; i < 10; ++i) { Key(k, others[i], 0xFFFF, 0, 0, ~0u); CHECK(!CnOwnKey(k)); }
    Key(k, 5, 0xFFFF, 0x47, 0x7D, ~0u); CHECK(CnLiftTime(k) == 2 && *(uint32_t*)(k + 0x20) == ~0u);
    Key(k, 5, 0xFFFF, 0x2EF, 0x43, ~0u); CHECK(CnLiftTime(k) == 1 && *(uint16_t*)(k + 0x20) == 0x2EF);  // the Ki to win back stays asked
    Key(k, 5, 0xFFFF, 0x48, 0x4CF, ~0u); k[0x2A] = 1; CHECK(!CnLiftTime(k) && *(uint16_t*)(k + 0x20) == 0x48);  // turned round: not a "not yet"
}
// Mist's Ki window: only in an attack, with Ki left; "on the ground" is asked instead
static void Window(void) {
    uint8_t k[CN_KEY_SIZE], was[CN_KEY_SIZE];
    Key(k, 0x17, 0xFFFF, 0x43, 0x2EF, ~0u); CHECK(CnLiftTime(k) == 1 && CnLiftWindow(k) == 1 && *(uint32_t*)(k + 0x20) == 0x0000FFFF && !CnLiftWindow(k));
    Key(k, 0x17, 0xFFFF, 0x4CF, 0x4CE, ~0u); memcpy(was, k, sizeof k); CHECK(!CnLiftWindow(k) && !memcmp(k, was, sizeof k));  // the effect that gives Mist at any time stays asked
    Key(k, 0x17, 0xFFFF, 0x2EF, 0x43, ~0u); k[0x2A] = 1; CHECK(!CnLiftWindow(k));  // turned round
    CHECK(CnAttack(65, 900.f) && CnAttack(1, .1f) && !CnAttack(0, 900.f) && !CnAttack(65, 0.f) && !CnAttack(65, -5.f));
    union { uint32_t u; float f; } nan = {0x7FC00000}; CHECK(!CnAttack(65, nan.f));
}
// an ini from 3.0.1 goes off once; whoever turns one on afterwards keeps it; other values, and a new install, stay
static void Defaults(void) {
    char p[MAX_PATH], d[MAX_PATH];
    GetTempPathA(sizeof d, d); snprintf(p, sizeof p, "%scn_calc_test_%lu.ini", d, GetCurrentProcessId());
#define PUT(s, k, v) WritePrivateProfileStringA(s, k, v, p)
#define GET(s, k) ((int)GetPrivateProfileIntA(s, k, -1, p))
    DeleteFileA(p); CHECK(CfDefaults(p, 0) == -1 && GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES);
    PUT("Cancel", "Dodge", "1"); PUT("Cancel", "Mist", "1"); PUT("Cancel", "Block", "1"); PUT("Cancel", "Hotkey", "F5"); PUT("ExtraWeapons", "Enabled", "1");
    CHECK(CfDefaults(p, 0) == 2 && GET("Cancel", "Dodge") == 0 && GET("Cancel", "Mist") == 0 && GET("Cancel", "Block") == 1 && GET("ExtraWeapons", "Enabled") == 1 && GET("IniDefaults", "Rev") == CF_DEFAULTS_REV);
    PUT("Cancel", "Mist", "1"); CHECK(CfDefaults(p, 0) == 0 && GET("Cancel", "Mist") == 1 && GET("Cancel", "Dodge") == 0);
    DeleteFileA(p); PUT("Cancel", "Dodge", "0"); PUT("Cancel", "Mist", "1"); CHECK(CfDefaults(p, 0) == 1 && GET("Cancel", "Dodge") == 0 && GET("Cancel", "Mist") == 0);
    DeleteFileA(p); PUT("IniDefaults", "Rev", "30002"); PUT("Cancel", "Dodge", "1"); CHECK(CfDefaults(p, 0) == 0 && GET("Cancel", "Dodge") == 1);  // new install, switched on before the first start
    DeleteFileA(p);
}
int main(void) {
    Keys();
    Window();
    Defaults();
    int n = 0;
    for (unsigned a = 0; a < 65536; ++a) n += (CnKind(a, 0) >= 0) + 100 * (CnKind(a, 1) >= 0);
    CHECK(n == 402);
    for (unsigned m = 0; m < 8; ++m) {
        CHECK(CnMask(m & 1, m >> 1 & 1, m >> 2) == m);
        const int dodge = m & 1, mist = m >> 1 & 1, block = m >> 2;
        CHECK(CnWants(CN_ACT_DODGE, 0, m) == dodge && CnWants(CN_ACT_GUARD, 0, m) == block && !CnWants(CN_ACT_PULSE, 0, m) && !CnWants(CN_ACT_HOLD, 0, m) && !CnWants(1051, 0, m));  // Samurai
        CHECK(CnWants(CN_ACT_DODGE, 1, m) == dodge && CnWants(CN_ACT_GUARD, 1, m) == block && CnWants(CN_ACT_PULSE, 1, m) == mist && CnWants(CN_ACT_HOLD, 1, m) == block && !CnWants(1051, 1, m));  // Ninja
    }
    uint8_t b[CN_GATES] = {0};
    CHECK(!CnStock(b));
    memcpy(b, "\xFF\x90\x28\x01\0\0\x84\xC0\x0F\x84", 10);
    CHECK(!CnStock(b));
    memcpy(b + CN_GATE2, "\x80\x7D\x19\x02\x75\x16\x48\x8B\x06\x45\x8A\xC6\x48\x8B\xD5\x48\x8B\xCE\xFF\x90\xF0\0\0\0\x85\xC0\x74", 27);
    CHECK(CnStock(b));
    b[0] = 0xE9; CHECK(!CnStock(b)); b[0] = 0xFF;
    b[CN_GATE2] = 0xE9; CHECK(!CnStock(b));
    // the other Cancel mod wins over everything, then a missing place, then the switches
    CnIn i = {3, 0, 1, 0, 1, 1};
    CHECK(CnState(&i) == CNS_ON);
    i.player = 0; CHECK(CnState(&i) == CNS_NOPLAYER); i.player = 1;
    i.paused = 1; CHECK(CnState(&i) == CNS_PAUSED);
    i.mask = 0; CHECK(CnState(&i) == CNS_NONE); i.mask = 3; i.paused = 0;
    i.hook = 0; CHECK(CnState(&i) == CNS_WAIT); i.hook = -1; CHECK(CnState(&i) == CNS_REFUSED);
    i.places = 0; i.hook = 0; CHECK(CnState(&i) == CNS_WAIT); i.places = -1; CHECK(CnState(&i) == CNS_NOPLACE);
    i.other = 1; CHECK(CnState(&i) == CNS_OTHER);
    for (int s = 0; s < CNS_N; ++s) CHECK(!strncmp(CnTitle(s), "Status: ", 8) && strlen(CnTitle(s)) < 48 && CnWhy(s, 0)[0] && strlen(CnWhy(s, 0)) < 64 && strlen(CnWhy(s, 1)) < 64);
    CHECK(CnWhy(99, 0)[0] == 0 && CnWhy(0, 2)[0] == 0 && CnTitle(-1)[0]);
    printf("cn_calc_test: %s\n", bad ? "FAILED" : "PASS");
    return bad != 0;
}
