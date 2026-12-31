// The gate that keeps test runs away from the real report site (send_gate.h). Opens no connection.
#include "../send_gate.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++bad; } } while (0)
int main() {
    using namespace send_gate;
    const wchar_t* site = L"nioh3-mod-feedback.vercel.app";
    const wchar_t* game = L"C:\\Games\\Nioh3\\Nioh3.exe";
    const unsigned long big = 0x567A000;
    for (const wchar_t* h : {L"127.0.0.1", L"127.9.8.7", L"localhost", L"LocalHost", L"::1", L"[::1]"}) CHECK(Loopback(h));
    for (const wchar_t* h : {L"", L"127.0.0.1.example.com", L"127.example.com", L"localhost.example.com", L"1127.0.0.1", L"0.0.0.0", L"127.0.0", L"10.0.0.1"})
        CHECK(!Loopback(h));
    CHECK(Decide(site, game, big, false, false));  // the player's game still sends
    CHECK(Decide(site, L"z:\\home\\deck\\nioh3.EXE", big, false, false));
    CHECK(!Decide(site, L"C:\\t\\reportsend_test.exe", big, false, false));
    CHECK(!Decide(site, game, 0x300000, false, false));  // a fake game under the real name
    CHECK(!Decide(site, game, big, true, false));
    CHECK(!Decide(site, game, big, false, true));
    CHECK(!Decide(L"", game, big, false, false) && !Decide(nullptr, game, big, false, false) && !Decide(site, nullptr, big, false, false));
    CHECK(Decide(L"127.0.0.1", L"C:\\t\\x.exe", 1, true, true));
    // this very process, under its own name and (second run) as Nioh3.exe, without the variable: still a test
    SetEnvironmentVariableW(L"N3_NO_REAL_SEND", nullptr);
    CHECK(!SendAllowed(site) && !SendAllowed(L"") && !SendAllowed(nullptr) && SendAllowed(L"127.0.0.1"));
    std::puts(bad ? "FAILED" : "ALL PASSED: a test run can reach this PC only");
    return bad != 0;
}
