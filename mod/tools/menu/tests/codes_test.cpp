// codes_test.cpp - the service "codes" (codes_svc.h) with kinds made up here: there and back, a code of another kind, what is refused, limits, noise. The clipboard is a stand-in.
// A real kind's own code is in its mod's test (combotrials/tests/ct_code_test.cpp has a code that must stay readable for ever).
#include <windows.h>
#include <cstdio>
#include <string>
#include "../../../common/tests/codes_fake.h"
static int g_bad, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_bad; std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)
struct Thing { char name[24]; int n, v[40]; uint32_t w; };
static int32_t Walk(N3Coder* c, void* d) {
    auto* t = static_cast<Thing*>(d);
    c->text(c, t->name, sizeof t->name);
    if (c->version > 1) t->w = c->word(c, 3, t->w, 0, 0);
    t->n = c->num(c, 1, t->n, 6, 0, 0);
    if (t->n > 40) return 0;
    for (int i = 0; i < t->n && !c->bad; ++i) t->v[i] = c->num(c, 2, t->v[i], 9, i ? (uint32_t)t->v[i - 1] : 0, 0);
    return t->name[0] != 0;
}
static int32_t Never(N3Coder*, void*) { return 0; }
static int32_t Wide(N3Coder* c, void*) { c->num(c, 1, 0, 17, 0, 0); return 1; }
static int32_t Own(const wchar_t* s) { return wcsstr(s, L"W1RJ-") != nullptr; }
static uint32_t Rnd(uint32_t n) { static uint32_t s = 7; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s % n; }
static Thing Any() { Thing t{}; std::snprintf(t.name, sizeof t.name, "Thing %u", Rnd(1000)); t.n = (int)Rnd(41); for (int i = 0; i < t.n; ++i) t.v[i] = (int)Rnd(512); t.w = Rnd(65536); return t; }
static bool Same(const Thing& a, const Thing& b, bool w) { return !strcmp(a.name, b.name) && a.n == b.n && !memcmp(a.v, b.v, sizeof(int) * (size_t)a.n) && (!w || a.w == b.w); }
int main() {
    const N3CodesApi& a = codesvc::kCodes;
    N3CodeKind k{sizeof k, 1, "AA", "Alpha", "Alpha > Codes", "Thing 100\0Thing 200\0", nullptr}, b{sizeof b, 1, "BR", "Boss Rush", "Bosses > Boss Rush", nullptr, nullptr}, own{sizeof own, 1, "EA", "Enemy AI", "Enemy AI > Advanced", nullptr, Own};
    const int one = a.add(&k), two = a.add(&b), ea = a.add(&own);
    CHECK(one > 0 && two > 0 && ea > 0 && one != two && a.add(&k) == one);
    char out[N3CODE_TEXT], why[200];
    // there and back, over the clipboard, with every version that is out there
    Thing t = Any(), r{};
    const int n = a.copy(one, Walk, &t, why, sizeof why);
    CHECK(n > 0 && !strcmp(why, "Copied. Paste it to a friend.") && !wcsncmp(fakeclip::g_clip, L"Nioh 3 Alpha: \"Thing ", 21) && wcsstr(fakeclip::g_clip, L".\r\n\r\nN3AA1-"));
    CHECK(a.paste(one, Walk, &r, why, sizeof why) == 1 && Same(t, r, false));
    const std::wstring old = wcsstr(fakeclip::g_clip, L"N3AA1-"); CHECK((int)old.size() == n);  // the code itself is as it always was, and the last of it
    CHECK(a.write(one, Walk, &t, out, sizeof out) == n && a.write(one, Walk, &t, out, n) == 0 && a.write(one, Walk, &t, out, n + 1) == n);
    k.version = 2; CHECK(a.add(&k) == one); r = {}; CHECK(a.read(one, old.c_str(), Walk, &r, why, sizeof why) == 1 && Same(t, r, false) && !r.w);
    CHECK(a.write(one, Walk, &t, out, sizeof out) && !strncmp(out, "N3AA2-", 6));
    const std::wstring now(out, out + strlen(out)); r = {}; CHECK(a.read(one, now.c_str(), Walk, &r, why, sizeof why) == 1 && Same(t, r, true));
    k.version = 1; a.add(&k); CHECK(!a.read(one, now.c_str(), Walk, &r, why, sizeof why) && strstr(why, "newer version of Alpha")); k.version = 2; a.add(&k);
    // out there: must stay readable for ever, and Mod Forge's own reader (launcher/forge-core/ShareCode.cs) has the same one in its test
    { static const char* const golden = "N3AA2-0H198f09BCcAI01TWTf"; Thing g{}; strcpy(g.name, "Thing 7"); g.n = 3; g.v[0] = 3; g.v[1] = 500; g.w = 0xBEEF; r = {};
      a.write(one, Walk, &g, out, sizeof out); if (strcmp(out, golden)) std::printf("  golden: %s\n", out);
      CHECK(!strcmp(out, golden) && a.read(one, std::wstring(golden, golden + strlen(golden)).c_str(), Walk, &r, why, sizeof why) == 1 && Same(g, r, true)); }
    // the message around a code. Mod Forge makes the same ones, sign by sign: the same lines are in launcher/forge-core-tests/OutfitCodeTests.cs
    {
        static const char code[] = "N3AA2-0H198f09BCcAI01TWTf"; char m[CC_MESSAGE]; CcBook& book = codesvc::g_book; CcKind q = *CcKindAt(&book, one);
        auto made = [&](const char* name, const char* where, const char* item, const std::string& c) { snprintf(q.name, sizeof q.name, "%s", name); snprintf(q.where, sizeof q.where, "%s", where); const int got = CcMessage(&book, &q, item, c.c_str(), m, sizeof m); CHECK(got == (int)strlen(m)); return std::string(m); };
        auto is = [&](const std::string& a1, const char* b1) { if (a1 != b1) std::printf("  \"%s\"\n", a1.c_str()); return a1 == b1; };
        const char* const use = "To use it, copy this whole message, then in the game's mod menu open Alpha > Codes and choose Paste.\n";
        CHECK(is(made("Alpha", "Alpha > Codes", "Thing 7", code), "Nioh 3 Alpha: \"Thing 7\"\nTo use it, copy this whole message, then in the game's mod menu open Alpha > Codes and choose Paste.\n\nN3AA2-0H198f09BCcAI01TWTf"));
        CHECK(is(made("Alpha", "Alpha > Codes", "", code), (std::string("Nioh 3 Alpha\n") + use + "\n" + code).c_str()));
        CHECK(is(made("Alpha", "", "Thing 7", code), (std::string("Nioh 3 Alpha: \"Thing 7\"\n\n") + code).c_str()));
        CHECK(is(made("Beta", "Mod Forge > Mods > Beta", "Thing 7", code), "Nioh 3 Beta: \"Thing 7\". To use it, copy this whole message, then in Mod Forge open Mods > Beta. N3AA2-0H198f09BCcAI01TWTf"));
        // names of strangers
        CHECK(is(made("Alpha", "", "@everyone\n> see http://x.gg/y, **\"now\"** <@12>", code), (std::string("Nioh 3 Alpha: \"everyone see http x gg y, now 12\"\n\n") + code).c_str()));
        CHECK(is(made("Alpha", "", "a name that goes on and on and on and on and on", code), (std::string("Nioh 3 Alpha: \"a name that goes on and on and on and on\"\n\n") + code).c_str()));
        CHECK(is(made("Alpha", "", " ... \xE9 -- ", code), (std::string("Nioh 3 Alpha\n\n") + code).c_str()));
        for (const char* evil : {"N3AA1-0abc", "N-3 A(A)2", "x N 3 C T 1", "N3ZZ9", "W1RJ-HS34"}) { CHECK(is(made("Alpha", "Alpha > Codes", evil, code), (std::string("Nioh 3 Alpha\n") + use + "\n" + code).c_str())); }
        CHECK(is(made("N3BR1", "", "", code), code));
        // within one chat message as long as the code allows it
        for (int len = 1700; len < 2100; ++len) {
            const std::string c = "N3AA2-" + std::string((size_t)len - 6, 'x'), t2 = made("Alpha", "Alpha > Codes", "Thing 7", c);
            CHECK(t2.size() >= c.size() && !t2.compare(t2.size() - c.size(), c.size(), c) && (len > N3CODE_MESSAGE || CcLong(t2.c_str()) <= N3CODE_MESSAGE) && (len > 1950 || t2.find("Thing 7") != t2.npos) && (len <= N3CODE_MESSAGE || t2.find("To use it") != t2.npos));
        }
    }
    // the whole message as chat programs and people change it
    {
        r = {}; Thing g = Any(); g.w = 0; CHECK(a.copy(one, Walk, &g, why, sizeof why)); const std::wstring m = fakeclip::g_clip, c = m.substr(m.find(L"N3AA2-"));
        auto reads = [&](const std::wstring& s) { r = {}; why[0] = 0; const int ok = a.read(one, s.c_str(), Walk, &r, why, sizeof why) == 1 && Same(g, r, true); if (!ok) std::printf("  not read (%s): %ls\n", why, s.c_str()); return ok; };
        std::wstring lf, quoted = L"> "; for (wchar_t x : m) { if (x == L'\r') continue; lf += x; quoted += x; if (x == L'\n') quoted += L"> "; }
        CHECK(reads(m) && reads(lf) && reads(quoted) && reads(c) && reads(L"```\n" + lf + L"\n```") && reads(L"```" + m + L"```") && reads(L"Kai - Today at 5:31 PM\r\nhey, try this N3 mod thing:\r\n" + m + L"\r\nhave fun! 3 of 3") && reads(L">>> " + lf) && reads(m + L"\n\n" + m));
        Thing h = Any(); CHECK(a.copy(two, Walk, &h, why, sizeof why)); const std::wstring rush = fakeclip::g_clip;
        CHECK(reads(rush + L"\r\n\r\n" + m) && reads(m + L"\r\n" + rush));  // two kinds in one text
        CHECK(a.read(two, (m + L"\n" + rush).c_str(), Walk, &r, why, sizeof why) == 1 && Same(h, r, false));
        why[0] = 0; CHECK(!a.read(two, m.c_str(), Walk, &r, why, sizeof why) && !strcmp(why, "This is an Alpha code. Paste it under Alpha > Codes."));
    }
    // a kind with a format of its own: the same words, and no work for its mod. Other texts stay as they are
    CHECK(a.clip_put("W1RJ-HS34-6ADR") == 1 && !wcscmp(fakeclip::g_clip, L"Nioh 3 Enemy AI\r\nTo use it, copy this whole message, then in the game's mod menu open Enemy AI > Advanced and choose Paste.\r\n\r\nW1RJ-HS34-6ADR"));
    for (const char* s : {"hello", "my world: W1RJ-HS34-6ADR", "N3BR1-0abc", ""}) { CHECK(a.clip_put(s) == 1 && !wcscmp(fakeclip::g_clip, std::wstring(s, s + strlen(s)).c_str())); }
    CHECK(!a.clip_put(nullptr));
    // of another kind: what it is and where to paste it
    auto says = [&](int kind, const wchar_t* s, const char* what) { fakeclip::Set(s); why[0] = 0; const int ok = a.paste(kind, Walk, &r, why, sizeof why); if (!strstr(why, what)) std::printf("  \"%s\"\n", why); return !ok && strstr(why, what) != nullptr; };
    CHECK(says(two, now.c_str(), "This is an Alpha code. Paste it under Alpha > Codes."));
    CHECK(says(one, (L"try `N3BR1-0abc` " + std::wstring(L"now")).c_str(), "This is a Boss Rush code. Paste it under Bosses > Boss Rush."));
    CHECK(says(one, L"my world: W1RJ-HS34-6ADR", "This is an Enemy AI code. Paste it under Enemy AI > Advanced."));
    CHECK(says(one, L"N3ZZ1-0abc", "a mod you do not have") && says(one, L"", "There is no code for Alpha") && says(one, L"hello N3 there, DN3BR1-x N3BR 12", "There is no code for Alpha"));
    CHECK(says(one, L"N3AA2-", "cut off") && says(one, now.substr(0, now.size() - 1).c_str(), "cut off") && says(one, L"N3AA2-02ab", "damaged"));
    { const std::wstring both = L"N3BR1-0abc and " + now; r = {}; CHECK(a.read(one, both.c_str(), Walk, &r, why, sizeof why) == 1 && Same(t, r, true)); }  // its own one is found behind another
    CHECK(a.explain(ea, L"N3BR1-0abc", why, sizeof why) == 1 && strstr(why, "Boss Rush") && a.explain(ea, L"W1RJ-HS34-6ADR", why, sizeof why) == 0 && !why[0] && a.explain(ea, L"hi", why, sizeof why) == 0 && strstr(why, "no code for Enemy AI"));
    // the clipboard is taken for a moment, or for longer
    fakeclip::g_busy = 3; CHECK(a.copy(one, Walk, &t, why, sizeof why) > 0); fakeclip::g_busy = 1000; CHECK(!a.copy(one, Walk, &t, why, sizeof why) && strstr(why, "in use")); fakeclip::g_busy = 2; CHECK(a.paste(one, Walk, &r, why, sizeof why) == 1);
    // refused: values, walks, kinds
    { Thing q = t; q.n = 41; CHECK(!a.write(one, Walk, &q, out, sizeof out) && !out[0]); q = t; q.name[0] = 0; CHECK(!a.write(one, Walk, &q, out, sizeof out)); q = t; q.v[0] = 512; q.n = 1; CHECK(!a.write(one, Walk, &q, out, sizeof out)); q.v[0] = -1; CHECK(!a.write(one, Walk, &q, out, sizeof out)); q = t; q.w = 65536; CHECK(!a.write(one, Walk, &q, out, sizeof out)); q = t; q.name[1] = (char)0xE9; CHECK(!a.write(one, Walk, &q, out, sizeof out)); }
    CHECK(!a.write(one, Never, &t, out, sizeof out) && !a.write(one, Wide, &t, out, sizeof out) && !a.write(0, Walk, &t, out, sizeof out) && !a.write(99, Walk, &t, out, sizeof out) && !a.write(one, nullptr, &t, out, sizeof out) && !a.write(one, Walk, &t, nullptr, 9));
    CHECK(!a.read(99, now.c_str(), Walk, &r, why, sizeof why) && !a.read(one, nullptr, Walk, &r, why, sizeof why) && !a.read(one, L"", Walk, &r, nullptr, 0) && !a.read(one, now.c_str(), Never, &r, why, sizeof why));
    { N3CodeKind q = b; q.id = "br"; CHECK(!a.add(&q)); q.id = "BRR"; CHECK(!a.add(&q)); q = b; q.version = 0; CHECK(!a.add(&q)); q = b; q.name = nullptr; CHECK(!a.add(&q)); q = b; q.size = 8; CHECK(!a.add(&q)); CHECK(!a.add(nullptr));
      char id[3] = "X?"; int full = 0; for (int i = 0; i < 40; ++i) { id[0] = (char)('J' + i / 26); id[1] = (char)('A' + i % 26); q = b; q.id = id; full += !a.add(&q); } CHECK(full == 40 - (CC_KINDS - 3)); }
    // noise with a right checksum, changed and cut codes: never more than a walk allows
    int good = 0, bad = 0;
    for (int i = 0; i < 4000; ++i) {
        static uint8_t d[CC_DATA + 8];
        std::wstring s;
        if (i & 1) {
            const int len = 5 + (int)Rnd(i % 9 ? 50 : CC_DATA - 5); for (int j = 4; j < len; ++j) d[j] = (uint8_t)Rnd(256);
            const uint32_t c = CcCrc(d + 4, len - 4); for (int j = 0; j < 4; ++j) d[j] = (uint8_t)(c >> (8 * j));
            if (!CcMake(CcKindAt(&codesvc::g_book, one), 2, d, len, out, sizeof out)) { CHECK(CcChars(len) > CC_BODY); continue; }
            s.assign(out, out + strlen(out));
        } else { Thing q = Any(); CHECK(a.write(one, Walk, &q, out, sizeof out)); s.assign(out, out + strlen(out)); if (i & 2) s[Rnd((uint32_t)s.size())] = (wchar_t)Rnd(0x3000); else s.erase(Rnd((uint32_t)s.size()), 1 + Rnd(5)); }
        memset(&r, 0xAA, sizeof r); why[0] = 0;
        if (a.read(one, s.c_str(), Walk, &r, why, sizeof why)) { ++good; CHECK(strlen(r.name) < sizeof r.name && r.n >= 0 && r.n <= 40); for (int j = 0; j < r.n; ++j) CHECK(r.v[j] >= 0 && r.v[j] < 512); } else { ++bad; CHECK(why[0]); }
    }
    CHECK(good && bad);
    std::printf("codes_test: %d checks, %d failed (noise: %d read, %d refused)\n", g_checks, g_bad, good, bad);
    return g_bad != 0;
}
