// cc_codes_test.cpp - looks of Combat Colors as codes (cc_codes_calc.h) and the page (cc_codes_page.h): there and back, how long, a code that must stay readable for ever, forged
// codes, the ini, the file of looks. The clipboard is a stand-in; files are in a folder of its own under %TEMP%. ../build.bat runs it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include "../../common/tests/codes_fake.h"
static char g_cc_ini[MAX_PATH];
static void Log(const char*, ...) {}
#include "../cc_codes_page.h"
static int g_bad, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t Rnd(uint32_t n) { static uint32_t s = 5; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s % n; }
static std::string Code(const CcsLook& l) { char b[N3CODE_TEXT]; return CcsCode(&l, b, sizeof b) ? b : ""; }
static bool Read(const std::string& s, CcsLook& l) { char why[200]; const std::wstring w(s.begin(), s.end()); return codesvc::kCodes.read(g_ccs_codes.kind, w.c_str(), CcsWalk, &l, why, sizeof why) == 1; }
static void Row(CcsLook& l, int i) {
    if (k_ccs[i].kind == CCS_COLOR) { l.v[i] = (int16_t)Rnd((uint32_t)(k_ccs[i].front + COLOR_COUNT)); if (Rnd(2)) l.v[i] = (int16_t)ColorOwnPick(k_ccs[i].front); if (CcsOwn(i, l.v[i])) { l.hue[i] = (int16_t)Rnd(361); l.sat[i] = (int16_t)Rnd(101); l.bri[i] = (int16_t)Rnd(101); } }
    else l.v[i] = (int16_t)(k_ccs[i].lo + (int)Rnd((uint32_t)((k_ccs[i].hi - k_ccs[i].lo) / k_ccs[i].step + 1)) * k_ccs[i].step);
}
static int At(const char* sec, const char* key) { for (int i = 0; i < CCS_N; ++i) if (!strcmp(k_ccs[i].section, sec) && !strcmp(k_ccs[i].key, key)) return i; CHECK(!"no such row"); return 0; }
static CcsLook Sample() {
    CcsLook l; CcsPlain(&l); strcpy(l.name, "Red and gold");
    l.v[At("KiColor", "Preset")] = 1; l.v[At("KiPulse", "Preset")] = 3; l.v[At("KiPulse", "Lasts")] = 150; l.v[At("SlashSamurai", "Preset")] = 1; l.v[At("SlashNinja", "Preset")] = 1;
    const int m = At("MartialArts", "Preset"); l.v[m] = (int16_t)ColorOwnPick(1); l.hue[m] = 30; l.sat[m] = 90; l.bri[m] = 100; l.v[At("Slash", "Outline")] = 20; l.v[At("Body", "Outline")] = 2;
    return l;
}
#define GOLDEN "N3CC1-0X5M22k5WCEVzKu76BVnGcrC1FzFTHSgzo2"
#define GOLDEN_69 "N3CC1-0XERu6wqlXTdQ2ucIhu7RXkO5RL0XnOmV1n"  // the same look from before the 7 rows of the talismans
#define GOLDEN_60 "N3CC1-0XBpT8a2IJghpD7FMTGrwavsI9jODgqKQjt"  // the same look from before the 8 rows of the Guardian Spirit attack: copied and saved ones are like this
static N3Pk* const K = &g_ccs_kit;
static N3PkLine g_line[N3PK_MAXROWS]; static N3PkSink g_s = {g_line, 0, N3PK_MAXROWS};
static bool Shows(const char* t) { g_s.n = 0; CcsRows(K, n3pk_page(K), &g_s); for (int i = 0; i < g_s.n; ++i) if (strstr(g_line[i].text, t)) return true; return false; }
static void Do(int id, uint32_t a = N3PG_ACCEPT) { AcquireSRWLockExclusive(&K->lock); g_s.n = 0; CcsRows(K, n3pk_page(K), &g_s); int there = 0; for (int i = 0; i < g_s.n; ++i) there |= g_line[i].id == id; CHECK(there); CcsAct(K, n3pk_page(K), id, a); ReleaseSRWLockExclusive(&K->lock); }
static void Settle() { for (int i = 0; i < 300; ++i) { Sleep(10); AcquireSRWLockExclusive(&g_ccs_file); const bool ok = g_ccs_done == g_ccs_seq; ReleaseSRWLockExclusive(&g_ccs_file); if (ok && i > 5) return; } CHECK(!"the file was not written"); }
static int Ini(const char* s, const char* k) { return (int)GetPrivateProfileIntA(s, k, -7, g_cc_ini); }
static void Page() {
    char dir[MAX_PATH], file[MAX_PATH + 16]; GetTempPathA(sizeof dir - 40, dir); snprintf(dir + strlen(dir), 40, "cc_codes_test_%lu", GetCurrentProcessId()); CreateDirectoryA(dir, 0);
    snprintf(g_cc_ini, sizeof g_cc_ini, "%s\\Nioh3CombatColors.ini", dir); CcsPath(file, sizeof file); CHECK(strstr(file, "Nioh3CombatColors_looks.txt"));
    n3pk_init(K, &kCcsDef); K->open = 1; K->depth = 1; K->page[0] = CCSP_ROOT;
    // no ini yet, a file with a line of a newer version
    CHECK(CcsPut(file, (Code(Sample()) + "\r\nN3CC9-00 newer\n; note\nrubbish\n").c_str())); CHECK(Shows("Loading saved looks...")); Do(CCSI_KEEP); CHECK(strstr(K->toast, "Still loading"));
    CcsLoadThread(0); CHECK(g_ccs_n == 1 && !strcmp(g_ccs[0].name, "Red and gold") && Shows("Red and gold") && strstr(g_ccs_rest, "N3CC9-00 newer\nrubbish\n"));
    CcsLook now; CcsRead(g_cc_ini, &now); CcsLook plain; CcsPlain(&plain); CHECK(!CcsDiff(&now, &plain));
    // used: nothing to lose yet; other keys and the switch of the combo stay, the row for all is off
    WritePrivateProfileStringA("All", "Preset", "4", g_cc_ini); WritePrivateProfileStringA("StyleGlow", "Rainbow", "1", g_cc_ini); WritePrivateProfileStringA("KiColor", "Log", "1", g_cc_ini);
    Do(CCSI_LOOK); CHECK(n3pk_page(K) == CCSP_ONE && Shows("Ki Pulse Duration\t100% > 150%") && Shows("Arts Color\tOff (game's own) > Red") && Shows("> Custom 30 / 90 / 100") && Shows("Rim Light Target\tOff > You and your weapon"));
    Do(CCSI_USE); Settle(); CHECK(g_ccs_n == 1 && Ini("KiColor", "Preset") == 1 && Ini("MartialArts", "Hue") == 30 && Ini("KiPulse", "Lasts") == 150 && Ini("StyleGlow", "Rainbow") == 1 && Ini("KiColor", "Log") == 1 && Ini("All", "Preset") == 0 && Ini("KiColor", "Size") == -7);
    CcsRead(g_cc_ini, &now); const CcsLook s = Sample(); CHECK(!CcsDiff(&now, &s)); CHECK(Shows("No changes: this matches your current look.")); Do(CCSI_USE); CHECK(strstr(K->toast, "already"));
    // the look is changed by hand and not saved: using another one keeps it
    WritePrivateProfileStringA("Shockwave", "Preset", "6", g_cc_ini); WritePrivateProfileStringA("KiPulse", "Preset", "5000", g_cc_ini); WritePrivateProfileStringA("KiPulse", "Lasts", "9999", g_cc_ini);
    Do(CCSI_USE); Settle(); CHECK(g_ccs_n == 2 && !strcmp(g_ccs[1].name, "My look") && g_ccs[1].v[At("Shockwave", "Preset")] == 6 && g_ccs[1].v[At("KiPulse", "Preset")] == 0 && g_ccs[1].v[At("KiPulse", "Lasts")] == 300 && strstr(K->toast, "saved as My look") && Ini("Shockwave", "Preset") == 0);
    // copied, of another kind, pasted, cancelled, saved, saved and used
    Do(CCSI_COPY); CHECK(strstr(K->toast, "Copied. Paste it to a friend.") && wcsstr(fakeclip::g_clip, L"Nioh 3 Combat Colors: \"Red and gold\"\r\nTo use it, copy this whole message, then in the game's mod menu open Combat Colors > Saved Looks & Share Codes and choose Paste.\r\n\r\nN3CC1-") == fakeclip::g_clip); n3pk_pop(K); const std::wstring c = fakeclip::g_clip; printf("%ls\n", c.c_str());
    const N3CodeKind br = {(uint32_t)sizeof br, 1, "BR", "Boss Rush", "Bosses > Boss Rush", NULL, NULL}; codesvc::Add(&br);
    fakeclip::Set(L"N3BR1-00ab"); Do(CCSI_PASTE); CHECK(n3pk_page(K) == CCSP_ROOT && !strcmp(K->toast, "This is a Boss Rush code. Paste it under Bosses > Boss Rush."));
    fakeclip::Set(c.c_str()); Do(CCSI_PASTE); CHECK(n3pk_page(K) == CCSP_NEW && Shows("Pasted Look: Red and gold") && Shows("numbered copy")); Do(CCSI_CANCEL); CHECK(g_ccs_n == 2 && n3pk_page(K) == CCSP_ROOT);
    Do(CCSI_PASTE); Do(CCSI_SAVE); CHECK(g_ccs_n == 3 && !strcmp(g_ccs[2].name, "Red and gold (2)"));
    { CcsLook q = Sample(); strcpy(q.name, "Blue"); q.v[At("KiColor", "Preset")] = 6; char say[99]; CHECK(codesvc::kCodes.copy(g_ccs_codes.kind, CcsWalk, &q, say, sizeof say)); }
    Do(CCSI_PASTE); CHECK(Shows("Arts Color\tRed > Blue")); Do(CCSI_SAVEUSE); Settle(); CHECK(g_ccs_n == 4 && n3pk_page(K) == CCSP_ROOT && Ini("KiColor", "Preset") == 6 && !strcmp(K->toast, "Applied Blue."));
    Do(CCSI_COPYNOW); CHECK(strstr(K->toast, "Copied.")); Do(CCSI_KEEP); CHECK(g_ccs_n == 5 && !strcmp(g_ccs[4].name, "My look (2)"));
    // renamed, deleted, read again
    Do(CCSI_LOOK + 1); Do(CCSI_RENAME); Do(CCSI_LETTER, N3PG_RIGHT); Do(CCSI_LETTER); Do(CCSI_NAMED); CHECK(!strcmp(g_ccs[1].name, "My lookb") && n3pk_page(K) == CCSP_ONE); Do(CCSI_DELETE); CHECK(g_ccs_n == 5 && Shows("Confirm Delete?")); Do(CCSI_DELETE); CHECK(g_ccs_n == 4 && n3pk_page(K) == CCSP_ROOT); Settle();
    const CcsLook two = g_ccs[2]; memset(g_ccs, 0, sizeof g_ccs); g_ccs_n = 0; memset(g_ccs_rest, 0, sizeof g_ccs_rest); CcsLoadThread(0); CHECK(g_ccs_n == 4 && !strcmp(g_ccs[2].name, "Blue") && !CcsDiff(&g_ccs[2], &two) && !strcmp(g_ccs_rest, "N3CC9-00 newer\nrubbish\n"));
    for (int i = g_ccs_n; i < CCS_LOOKS; ++i) Do(CCSI_KEEP);
    CHECK(g_ccs_n == CCS_LOOKS); Do(CCSI_KEEP); CHECK(g_ccs_n == CCS_LOOKS && strstr(K->toast, "Delete one first")); Do(CCSI_PASTE); Do(CCSI_SAVEUSE); CHECK(g_ccs_n == CCS_LOOKS && strstr(K->toast, "Delete one first")); Settle();
    for (int id = CCSI_KEEP; id <= CCSI_NAMED; ++id) CHECK(strlen(CcsHelp(K, 0, id)) > 10 && strlen(CcsHelp(K, 0, id)) < 170);
    // the folder cannot be written to: said
    CHECK(DeleteFileA(g_cc_ini) && DeleteFileA(file)); CHECK(RemoveDirectoryA(dir)); while (n3pk_page(K) != CCSP_ROOT) n3pk_pop(K); Do(CCSI_LOOK); g_ccs_it.v[0] = 0; Do(CCSI_USE); Sleep(200); CHECK(strstr(K->toast, "Not saved"));
}
int main() {
    g_ccs_codes.api = &codesvc::kCodes; g_ccs_codes.kind = codesvc::Add(&kCcsKind); CHECK(g_ccs_codes.kind > 0);
    CcsLook r; const CcsLook s = Sample(); const std::string c = Code(s);
    printf("a look with 8 changes: %d characters\n%s\n", (int)c.size(), c.c_str());
    CHECK(Read(c, r) && !CcsDiff(&s, &r) && !strcmp(r.name, s.name));
    CHECK(c == GOLDEN);  // another code for the same look = codes that are out there cannot be read any more
    CHECK(Read(GOLDEN, r) && !CcsDiff(&s, &r));
    CHECK(Read(GOLDEN_60, r) && !CcsDiff(&s, &r) && !r.unknown && r.v[At("GuardianSpirit", "Use")] == 1 && r.v[At("GuardianSpirit", "Preset")] == 0 && r.v[At("GuardianSpirit", "Lasts")] == 100);  // the new rows: as the game has them
    CHECK(Read(GOLDEN_69, r) && !CcsDiff(&s, &r) && !r.unknown && r.v[At("Talisman", "Use")] == 1 && r.v[At("Talisman", "Preset")] == 0 && r.v[At("Talisman", "Size")] == 100 && r.v[At("Talisman", "Outline")] == 0);
    for (int most : {0, 5, 15, 30, CCS_N}) {
        size_t sum = 0, top = 0;
        for (int i = 0; i < 40; ++i) { CcsLook l; CcsPlain(&l); snprintf(l.name, sizeof l.name, "Look %u", Rnd(99)); for (int j = 0; j < most; ++j) Row(l, most == CCS_N ? j : (int)Rnd((uint32_t)CCS_N)); const std::string k = Code(l); CHECK(!k.empty() && Read(k, r) && !CcsDiff(&l, &r) && !strcmp(l.name, r.name)); sum += k.size(); if (k.size() > top) top = k.size(); }
        printf("%2d rows changed: %3d characters on average, %3d at most\n", most, (int)(sum / 40), (int)top); CHECK(top < 1000);
    }
    { CcsLook q = s; q.v[1] = 1 + COLOR_COUNT; CHECK(Read(Code(q), r) && r.unknown == 1 && r.v[1] == 0); q = s; q.v[2] = 210; CHECK(!Read(Code(q), r)); q = s; const int m = At("MartialArts", "Preset"); q.hue[m] = 361; CHECK(!Read(Code(q), r)); q = s; q.name[0] = '\n'; CHECK(Code(q).empty()); }  // a ready colour of a newer version; values nobody can set
    int good = 0;
    for (int i = 0; i < 20000; ++i) {
        static uint8_t d[CC_DATA + 8]; static char b[N3CODE_TEXT]; int n = 5 + (int)Rnd(80);
        for (int j = 4; j < n; ++j) d[j] = (uint8_t)Rnd(256);
        if (i & 1) { CcsLook l; CcsPlain(&l); for (int j = 0; j < 9; ++j) Row(l, (int)Rnd((uint32_t)CCS_N)); const std::string k = Code(l); n = CcBytes(k.c_str() + 8, (int)k.size() - 8, d, sizeof d); d[4 + Rnd((uint32_t)n - 4)] ^= (uint8_t)(1 << Rnd(8)); }
        const uint32_t crc = CcCrc(d + 4, n - 4); for (int j = 0; j < 4; ++j) d[j] = (uint8_t)(crc >> (8 * j));
        CcMake(CcKindAt(&codesvc::g_book, g_ccs_codes.kind), 1, d, n, b, sizeof b);
        if (!Read(b, r)) continue;
        ++good; CHECK(strlen(r.name) < CCS_NAME); for (int j = 0; j < CCS_N; ++j) CHECK(CcsOk(&r, j));
    }
    CHECK(good > 100);
    { CcsLook a[3]; memset(a, 0, sizeof a); char o[CCS_NAME]; strcpy(a[0].name, "My look"); strcpy(a[1].name, "xxxxxxxxxxxxxxxxxxxxxxxx"); CcsName(a, 2, -1, "", o); CHECK(!strcmp(o, "My look (2)")); CcsName(a, 2, -1, "xxxxxxxxxxxxxxxxxxxxxxxx", o); CHECK(!strcmp(o, "xxxxxxxxxxxxxxxxxxxx (2)")); CcsName(a, 2, 0, "MY LOOK  ", o); CHECK(!strcmp(o, "MY LOOK")); }
    Page();
    printf("cc_codes_test: %d checks, %d failed (noise: %d were looks)\n", g_checks, g_bad, good);
    return g_bad != 0;
}
