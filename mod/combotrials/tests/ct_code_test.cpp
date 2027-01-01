// ct_code_test.cpp - a trial as a code (ct_code_calc.h): there and back, how long codes get, what chat programs do to them, and everything that must be refused.
// Built and run by ../build.bat. With a folder as argument it also tells how long the codes of the trials in it are (reads only).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
static void Log(const char*, ...) {}
#include "../ct_files.h"
#include "../ct_code_calc.h"
#include "../../common/tests/codes_fake.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static CtCode g_w, g_w2;
enum { CC_WEAPON = -5, CC_TEXT = N3CODE_TEXT, CC_DISCORD = N3CODE_MESSAGE, CC_PASTE = N3CODE_PASTE };
static CcBook& g_book = codesvc::g_book;
static const CcKind* Kind() { return CcKindAt(&g_book, CcAdd(&g_book, &kCtCode)); }
static uint32_t g_seed = 1;
static uint32_t Rnd(uint32_t n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed % n; }
static std::string Code(const CtTrial& t) { static char b[CC_TEXT]; static const CcKind* k = Kind(); (void)k; g_w.t = t; const int n = CcWrite(&g_book, 1, CtCodeWalk, &g_w, b, sizeof b); if (!n) return ""; CHECK(n == (int)strlen(b)); return b; }
static int Read(const std::wstring& s, CtTrial* t) {
    static const CcKind* k = Kind();
    char why[200];
    const int r = CcRead(&g_book, k, s.c_str(), CtCodeWalk, &g_w2);
    if (r != CC_OK) { if (g_w2.unknown) g_w2.unknown = 0; return r; }
    if (!CtCodeDone(&g_w2, why, sizeof why)) { CHECK(strlen(why) > 20 && strlen(why) < 100); return g_w2.unknown ? CC_WEAPON : CC_BROKEN; }
    *t = g_w2.t;
    return r;
}
static int Read(const std::string& s, CtTrial* t) { return Read(std::wstring(s.begin(), s.end()), t); }
static std::string File(const CtTrial& t) { static char b[CT_FILE_MAX + 1]; const int n = CtWrite(&t, b, sizeof b); return std::string(b, (size_t)n); }
static bool Same(const CtTrial& a, const CtTrial& b) {
    if (strcmp(a.title, b.title) || strcmp(a.by, b.by) || a.weapon != b.weapon || a.n != b.n) return false;
    for (int i = 0; i < a.n; ++i) if (!CcSame(&a.s[i], &b.s[i]) || a.s[i].wait != b.s[i].wait || a.s[i].delay != b.s[i].delay || a.s[i].hold != b.s[i].hold) return false;
    return true;
}
static CtTrial Parsed(const std::string& s) { static CtTrial t; CtErr e = {}; const int ok = CtParse(s.data(), s.size(), &t, &e); if (!ok) printf("  %d %s\n", e.line, e.why); CHECK(ok); return t; }
// Two trials recorded on 12-23, one after the other; the code below must stay readable for ever.
static const char k_real[] = "format = 1\ntitle = Sword trial 4\nweapon = Sword\n"
    "[step]\nname = Low Quick 1\nbutton = light\ninput = 0\nwait = 0\ndelay = 9\nhold = 64\nstance = low\nmove = 0x6248\n"
    "[step]\nname = Night Rain\nbutton = heavy\ninput = 1\nwait = 222\ndelay = 183\nhold = 1347\nstance = low\nmove = 0x629D\nskill = 0xF647\nalso = 0x6310\n"
    "[step]\nname = Heaven Flash: Lightning\nbutton = light\ninput = 0 209\nwith = 5\nwait = 1526\ndelay = 10\nhold = 120\nstance = low\nmove = 0x63D9\nskill = 0xEF5C\n"
    "[step]\nname = Perfect Ki Pulse (Low)\nbutton = ki-pulse\ninput = 3 23\nwait = 730\ndelay = 0\nhold = 93\nstance = low\nmove = 0x62BA\n"
    "[step]\nname = Mid Quick 1\nbutton = light\ninput = 0\nwait = 0\ndelay = 8\nhold = 110\nstance = mid\nmove = 0x61CC\n"
    "[step]\nname = Swallow's Wing: Water\ninput = 1\nwait = 211\ndelay = 187\nhold = 195\nstance = mid\nmove = 0x630E\nskill = 0x0EC1\n";
#define GOLDEN "N3CT1-2D2yOWXidBrovCVoZwOe6TeWApI5byeHpou3SYw0kIZhGWBP7y2Z18eRBCpft0iMHoBT5nFPFbum3mn62a1rXuEq5C3YtsL821aHrICMB8oJeWfJILK6tOmoCNRA087S8c9zn20ONK3"

#define GOLDEN_BY "N3CT1-2ILRMUTyLnGwj9Ig0PaRZY0c9HWHqtguuAcDvdXTzav0SyHw2DRuWjZkPAQGxyEhmfXC5e1za3MNj5PDnl5IGv6vIRELSJow3oLEgFiQsCvlgFvPDCn8Gc91WIY81xf9RRnHiL0At8i8DI45"  // the same one with "Kai" as its author, by 3.0.0

static CtStep Any(int weapon) {  // a real move of that weapon with likely times; ids that belong to it beside it
    CtStep s = {};
    const AoWeapon* w = &k_ao_weapons[weapon];
    const int skill = Rnd(3) == 0, k = (int)Rnd((uint32_t)w->n);
    s.weapon = weapon; s.act = w->lab[k].id; snprintf(s.name, sizeof s.name, "%s", w->lab[k].name);
    if (skill) { const AoSkillName* a = &k_ao_skills[Rnd((uint32_t)AO_SKILLS_N)]; if (a->id) { s.skill = a->id; snprintf(s.name, sizeof s.name, "%s", a->name); } }
    s.press.word = skill ? 0 : 1 + (int)Rnd(2); s.press.in[0] = (uint8_t)(s.press.word ? s.press.word - 1 : Rnd(2)); s.press.nin = 1;
    if (!Rnd(4)) { s.press.in[1] = 209; s.press.nin = 2; }
    if (!Rnd(4)) { s.press.held[0] = 5; s.press.nheld = 1; }
    s.press.dir = Rnd(3) ? 0 : 1 + (int)Rnd(4);
    s.wait = 150 + (int)Rnd(1200); s.delay = (int)Rnd(200); s.hold = 50 + (int)Rnd(200); s.stance = weapon >= 8 ? CT_ST_NINJA : (int)Rnd(3);
    for (int i = (int)Rnd(4); i > 0; --i) s.also[s.nalso++] = (uint16_t)(w->lab[(k + i) % w->n].id);
    return s;
}
static CtTrial Made(int steps, int loop) {  // loop: so many different moves, over and over with other times
    CtTrial t = {};
    t.weapon = (int)Rnd((uint32_t)AO_WEAPONS_N); t.n = steps; snprintf(t.title, sizeof t.title, "%s trial %d", AoWeaponName(t.weapon), 1 + (int)Rnd(30));
    for (int i = 0; i < steps; ++i) { t.s[i] = Any(t.weapon); if (i >= loop) { const CtStep n = t.s[i]; t.s[i] = t.s[i - loop]; t.s[i].wait = n.wait; t.s[i].delay = n.delay; t.s[i].hold = n.hold; } }
    t.s[0].wait = 0;
    return t;
}
static void Back() {
    static CtTrial r;
    CtTrial t = Parsed(k_real);
    const std::string c = Code(t);
    printf("two recorded trials together, %d steps: %d characters (file: %d)\n%s\n", t.n, (int)c.size(), (int)File(t).size(), c.c_str());
    CHECK(Read(c, &r) == CC_OK && Same(t, r) && r.got && File(t).find("; by") == std::string::npos && File(r).find("; by =") != std::string::npos);
    CHECK(c == GOLDEN);                                                        // another code for the same trial = codes that are out there cannot be read any more
    CHECK(Read(std::string(GOLDEN), &r) == CC_OK && Same(t, r));
    CtAuthor("  Hana <3 \x01\n and a very long name", t.by); CHECK(!strcmp(t.by, "Hana <3  and a very lon"));
    CHECK(Read(Code(t), &r) == CC_OK && Same(t, r)); CtTrial f = Parsed(File(r)); CHECK(Same(f, t) && f.got);  // the author stays in the file ...
    CHECK(Code(f) == Code(t));                                                 // ... and in the next code of it
    // a golden code with an author: written and read as ever. The message around a code names the trial, not who made it
    CtAuthor("Kai", t.by); CHECK(Code(t) == GOLDEN_BY && Read(std::string(GOLDEN_BY), &r) == CC_OK && Same(t, r) && !strcmp(r.by, "Kai"));
    for (const char* by : {"Kai", ""}) {
        static CtCode w; char say[100]; CtAuthor(by, t.by); w.t = t; const std::string code = Code(t); CHECK(codesvc::kCodes.copy(1, CtCodeWalk, &w, say, sizeof say)); const std::wstring m = fakeclip::g_clip; printf("%ls\n", m.c_str());
        CHECK(m == L"Nioh 3 Combo Trials: \"Sword trial 4\"\r\nTo use it, copy this whole message, then in the game's mod menu open Combo Trials > Play a trial and choose Paste.\r\n\r\n" + std::wstring(code.begin(), code.end()) && Read(m, &r) == CC_OK && Same(t, r));
    }
    CtAuthor(" \t ", t.by); CHECK(!t.by[0]);
    CHECK(Parsed(std::string("; by = ") + std::string(60, 'x') + "\n" + k_real).by[0] == 0);  // a comment of somebody else's
    CHECK(!strcmp(CtStyle(&t), "Samurai") && !strcmp(CtSkillOf(&t, 0), "Night Rain") && !strcmp(CtSkillOf(&t, 2), "Swallow's Wing: Water") && !CtSkillOf(&t, 3));
    t.s[1].stance = CT_ST_NINJA; CHECK(!strcmp(CtStyle(&t), "Samurai and Ninja"));
    t.s[1].weapon = CtWeapon("Tonfa"); CHECK(Read(Code(t), &r) == CC_OK && Same(t, r));
    // the most and the least a file can hold
    CtTrial big = {}; big.weapon = 7; big.n = CT_STEPS; memset(big.title, '~', CT_TITLE - 1);
    for (int i = 0; i < CT_STEPS; ++i) { CtStep* s = &big.s[i]; *s = Any(7); for (int a = 0; a < CT_IDS; ++a) { s->press.in[a] = (uint8_t)(255 - a); s->press.held[a] = (uint8_t)a; } s->press.nin = s->press.nheld = CT_IDS; s->press.word = 0;
        s->act = 0xFFFE; s->skill = 1; s->wait = s->delay = s->hold = CT_MS_MAX; s->nalso = CT_ALSO; for (auto& a : s->also) a = (uint16_t)(1 + Rnd(0xFFFE)); s->weapon = (int)Rnd((uint32_t)AO_WEAPONS_N); }
    const std::string bc = Code(big); if (File(big).size()) CHECK(bc.empty() || (Read(bc, &r) == CC_OK && Same(big, r)));
    for (int i = 0; i < CT_STEPS; ++i) for (int a = 0; a < AO_NAME - 1; ++a) big.s[i].name[a] = (char)(0x21 + Rnd(94));
    CHECK(Code(big).empty());                                                  // longer than any code: said, not cut
}
static void Lengths() {
    static CtTrial r;
    for (int loop : {4, 64}) for (int steps : {3, 5, 10, 15, 20, 30, 40, 64}) {
        size_t sum = 0, most = 0;
        for (int i = 0; i < 40; ++i) { const CtTrial t = Made(steps, loop); const std::string c = Code(t); CHECK(!c.empty() && Read(c, &r) == CC_OK && Same(t, r)); sum += c.size(); if (c.size() > most) most = c.size(); }
        printf("%2d steps, %s: %4d characters on average, %4d at most\n", steps, loop == 4 ? "4 moves over and over" : "all different      ", (int)(sum / 40), (int)most);
        CHECK(most < CC_DISCORD || (steps == 64 && loop == 64));
    }
}
static void Chat() {
    static CtTrial r;
    const CtTrial t = Parsed(k_real);
    const std::string c = Code(t);
    auto ok = [&](const std::wstring& s) { return Read(s, &r) == CC_OK && Same(t, r); };
    const std::wstring w(c.begin(), c.end());
    CHECK(ok(L"  " + w + L"\r\n") && ok(L"```" + w + L"```") && ok(L"`" + w + L"`") && ok(L"```txt\n" + w + L"\n```") && ok(L"> " + w) && ok(L"Try this one, 6 steps: " + w + L" have fun!") && ok(w + w) && ok(L"N3 N3C " + w) && ok(L"\xFEFF\x200B**" + w + L"**"));
    std::wstring s; for (size_t i = 0; i < w.size(); ++i) { s += w[i]; if (i > 6 && i % 40 == 0) s += L"\r\n> "; } CHECK(ok(s));                 // broken into lines, and quoted
    s = w; s[5] = 0x2013; CHECK(s[5] != w[5] && ok(s)); s = w; s.insert(6, L" "); CHECK(ok(s));                                             // the dash made long
    s.clear(); for (wchar_t x : w) { s += x; s += L'\x200B'; } CHECK(ok(s));
    CHECK(Read(std::string(""), &r) == CC_NOCODE && Read(std::string("hello"), &r) == CC_NOCODE && Read(std::string("W-AB12-CD34"), &r) == CC_NOCODE && Read(std::string("N3CT"), &r) == CC_NOCODE && Read(std::wstring(CC_PASTE - 1, L'x'), &r) == CC_NOCODE);
    CHECK(Read("N3CT2-" + c.substr(6), &r) == CC_NEWER && Read(std::string("N3CT99999999999999999999-ab"), &r) == CC_NEWER && Read("N3CT0-" + c.substr(6), &r) == CC_BROKEN && Read("N3CT1" + c.substr(6), &r) != CC_OK);
    for (size_t i = 4; i < c.size(); ++i) { const int e = Read(c.substr(0, i), &r); CHECK(e == (i == 4 ? CC_NOCODE : CC_CUT)); }              // cut anywhere: that is what it says
    for (size_t i = 6; i < c.size(); ++i) for (char x : {'0', 'z', 'Q'}) if (c[i] != x) { std::string b = c; b[i] = x; const int e = Read(b, &r); CHECK(e == CC_BROKEN || (i < 8 && e == CC_CUT)); }
    for (size_t i = 8; i + 1 < c.size(); ++i) { if (c[i] != c[i + 1]) { std::string b = c; std::swap(b[i], b[i + 1]); CHECK(Read(b, &r) == CC_BROKEN); } CHECK(Read(c.substr(0, i) + c.substr(i + 1), &r) == CC_CUT); }
    char say[200]; for (int i = CC_NEWER; i <= CC_NOCODE; ++i) { CcSay(&g_book, Kind(), i, L"x", say, sizeof say); CHECK(strlen(say) > 20 && strlen(say) < 100); }
}
static std::string Forge(uint8_t* d, int n) {  // d[4..n) as a code with a right checksum: what somebody who knows the format can send
    static char b[CC_TEXT];
    const uint32_t c = CcCrc(d + 4, n - 4);
    for (int i = 0; i < 4; ++i) d[i] = (uint8_t)(c >> (8 * i));
    const int k = CcChars(n), at = snprintf(b, sizeof b, "N3CT1-%c%c", k_cc_abc[k / 62], k_cc_abc[k % 62]);
    CcLetters(d, n, b + at);
    return b;
}
static void Fuzz(int rounds) {
    static CtTrial r;
    static uint8_t d[CC_DATA + 8];
    int got[6] = {};
    auto look = [&](const std::string& s) {
        memset(&r, 0xAA, sizeof r);
        const int e = Read(s, &r);
        CHECK(e == CC_OK || (e < 0 && e >= CC_WEAPON)); ++got[e == CC_OK ? 0 : -e];
        if (e != CC_OK) return;
        // whatever a code says, it is a trial the file reader takes, and nothing but plain signs is in it
        const CtTrial back = Parsed(File(r));
        CHECK(Same(back, r) && r.n >= 1 && r.n <= CT_STEPS && r.weapon >= 0 && r.weapon < AO_WEAPONS_N && CtPlainText(r.title) && CtPlainText(r.by) && strlen(r.title) < CT_TITLE);
        const std::string c = Code(r); static CtTrial two; CHECK(c.empty() || (Read(c, &two) == CC_OK && Same(two, r)));
    };
    for (int i = 0; i < rounds; ++i) {
        const int how = (int)Rnd(4);
        if (how == 0) { const int n = 5 + (int)Rnd(i % 10 ? 60 : CC_DATA - 5); for (int k = 0; k < n; ++k) d[k] = (uint8_t)Rnd(256); look(Forge(d, n)); continue; }  // noise with a right checksum
        const CtTrial t = Made(1 + (int)Rnd(i % 20 ? 6 : 64), 64);
        const std::string c = Code(t); if (c.empty()) continue;
        if (how == 3) {  // the text changed
            std::string b = c; for (int k = 1 + (int)Rnd(4); k > 0; --k) { const size_t at = Rnd((uint32_t)b.size()); switch (Rnd(3)) { case 0: b[at] = (char)(1 + Rnd(255)); break; case 1: b.erase(at, 1 + Rnd(9)); break; default: b.insert(at, 1, (char)(32 + Rnd(95))); } if (b.empty()) b = "x"; }
            look(b); continue;
        }
        int n = CcBytes(c.c_str() + 8, (int)c.size() - 8, d, sizeof d); CHECK(n > 4); if (n < 6) continue;
        if (how == 1) d[4 + Rnd((uint32_t)n - 4)] ^= (uint8_t)(1 << Rnd(8)); else n = 5 + (int)Rnd((uint32_t)n - 5);  // a bit changed, or cut, and the checksum made right again
        look(Forge(d, n));
    }
    printf("fuzz: %d codes: %d trials, %d no code, %d cut, %d broken, %d newer, %d unknown weapon\n", rounds, got[0], got[1], got[2], got[3], got[4], got[5]);
    CHECK(got[0] && got[-CC_BROKEN] && got[-CC_CUT]);
}
static void Evil() {  // packed by hand with what a file could not have
    static CtTrial r;
    auto pack = [&](CtTrial t) { return Read(Code(t), &r); };
    const CtTrial t = Parsed(k_real);
    CtTrial q = t; CHECK(pack(q) == CC_OK);
    q = t; q.title[0] = 0; CHECK(pack(q) == CC_BROKEN); q = t; strcpy(q.title, "   "); CHECK(pack(q) == CC_BROKEN);
    q = t; q.s[0].press.nin = 0; CHECK(pack(q) == CC_BROKEN); q = t; q.s[1].act = 0; CHECK(pack(q) == CC_BROKEN); q = t; q.s[1].act = 0xFFFF; CHECK(pack(q) == CC_BROKEN);
    q = t; q.s[1].wait = 60001; CHECK(pack(q) == CC_BROKEN); q = t; q.s[2].press.in[1] = 0; CHECK(pack(q) == CC_BROKEN); q = t; q.s[1].press.word = 15; CHECK(pack(q) == CC_BROKEN);
    q = t; q.s[1].stance = 6; CHECK(pack(q) == CC_BROKEN); q = t; q.n = 0; CHECK(pack(q) == CC_BROKEN); q = t; q.s[0].press.word = CTW_HEAVY; CHECK(pack(q) == CC_BROKEN);
    q = t; strcpy(q.title, "a\nweapon = Odachi"); CHECK(Code(q).empty()); q = t; strcpy(q.s[0].name, "caf\xE9"); CHECK(Code(q).empty());
    q = t; q.weapon = -1; CHECK(pack(q) == CC_WEAPON);                                                    // a name this version does not have
    q = t; strcpy(q.title, "..\\..\\evil"); CHECK(pack(q) == CC_OK && !strcmp(r.title, "..\\..\\evil"));  // just a title: see Saving
}
static void Saving() {
    char dir[MAX_PATH], f[CT_FILE_NAME], why[200], p[MAX_PATH + 100]; GetTempPathA(sizeof dir - 40, dir); snprintf(dir + strlen(dir), 40, "ct_code_test_%lu", GetCurrentProcessId());
    static CtList l; static CtTrial back; CtErr e = {}; std::vector<std::string> made;
    auto save = [&](const char* title) { CtTrial t = Parsed(k_real); snprintf(t.title, sizeof t.title, "%s", title); CtReadList(dir, &l); const int ok = CtSaveNew(dir, &l, &t, f, why, sizeof why); CHECK(ok && CtLoad(dir, f, &back, &e) && !strcmp(back.title, t.title)); made.push_back(f); return std::string(t.title); };
    CHECK(save("Moon") == "Moon" && !strcmp(f, "Moon.txt")); CHECK(save("Moon") == "Moon (2)" && !strcmp(f, "Moon (2).txt")); CHECK(save("MOON") == "MOON (3)");
    CtReadList(dir, &l); CHECK(l.n == 3);
    CHECK(save("..\\..\\evil") == "..\\..\\evil" && !strcmp(f, "Pasted 1.txt")); CHECK(save("C:\\x") == "C:\\x" && !strcmp(f, "Pasted 2.txt")); CHECK(save("What? 1/2") == "What? 1/2" && !strcmp(f, "Pasted 3.txt")); CHECK(save("What? 1/2") == "What? 1/2 (2)");
    for (const char* d : {"CON", "nul", "Com1", "LPT9", "aux.x"}) { CHECK(save(d) == d && !strncmp(f, "Pasted ", 7)); }
    CHECK(save("Constant") == "Constant" && !strcmp(f, "Constant.txt"));
    const std::string longest(CT_TITLE - 1, 'x'); CHECK(save(longest.c_str()) == longest); CHECK(save(longest.c_str()) == longest.substr(0, CT_TITLE - 5) + " (2)");
    for (const std::string& m : made) { CtPath(p, dir, m.c_str()); CHECK(DeleteFileA(p)); }
    CHECK(RemoveDirectoryA(dir));                                               // nothing else was written there
}
int main(int argc, char** argv) {
    Back(); Lengths(); Chat(); Evil(); Saving(); Fuzz(argc > 2 ? atoi(argv[2]) : 6000);
    if (argc > 1 && argv[1][0] != '-') {
        static CtList l; static CtTrial t, r; CtErr e = {};
        CtReadList(argv[1], &l);
        for (int i = 0; i < l.n; ++i) if (CtLoad(argv[1], l.it[i].file, &t, &e)) { const std::string c = Code(t); CHECK(Read(c, &r) == CC_OK && Same(t, r)); printf("%s: %d steps, file %d bytes, code %d characters\n", l.it[i].file, t.n, (int)File(t).size(), (int)c.size()); }
    }
    LARGE_INTEGER q, a, b; QueryPerformanceFrequency(&q); const std::string c = Code(Made(64, 64)); static CtTrial r; QueryPerformanceCounter(&a); Read(c, &r); QueryPerformanceCounter(&b);
    printf("reading a code with 64 steps: %.2f ms\nct_code_test: %d checks, %d failed\n", (double)(b.QuadPart - a.QuadPart) * 1000 / (double)q.QuadPart, g_checks, g_fail);
    return g_fail != 0;
}
