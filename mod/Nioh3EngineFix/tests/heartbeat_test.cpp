// #192866 offline test: freeze heartbeat ring (heartbeat_core.h: slot indexing, fixed line / header size, header round trip,
// oldest-first render across the wrap, torn-slot skip) and the one-time [Debug] Dred 0 -> 1 migration (patch_defaults.h
// MigrateDiagDefaults, real Win32 profile API on a temp ini). No game, no device.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/heartbeat_core.h"
#include "../src/patch_defaults.h"
#include <cstdio>
#include <cstring>
#include <string>

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

using namespace hbcore;

static Sample Make(uint32_t seq) {
    Sample s;
    s.y = 2026, s.mo = 12, s.d = 13, s.h = 1, s.mi = 2, s.s = (unsigned short)(seq % 60), s.ms = 5;
    s.seq = seq;
    s.gapMs = 1000;
    s.cpuPct = 312.4f, s.sysPct = 97.0f, s.cpus = 4, s.nThreads = 141, s.nTop = 3;
    s.top[0].tid = 1234, s.top[0].pct = 99.5f, strcpy_s(s.top[0].name, "GameThread");
    s.top[1].tid = 5678, s.top[1].pct = 80.0f, strcpy_s(s.top[1].name, "Render|Thr\nx");  // '|' and newline must not survive
    s.top[2].tid = 42, s.top[2].pct = 1.0f;                                               // no name -> "-"
    s.privMB = 9123, s.wsMB = 7000, s.availMB = 312, s.totalMB = 16302, s.memLoad = 98, s.commitMB = 30000, s.commitLimitMB = 31000;
    s.frame = true, s.frameMs = 16.7f, s.frameAgeMs = 4100;
    return s;
}

int main() {
    // ---- indexing ----
    CHECK(kFileBytes == kHdr + kSlots * kRec);
    CHECK(SlotOf(0) == 0 && SlotOf(63) == 63 && SlotOf(64) == 0 && SlotOf(130) == 2);
    CHECK(SlotOffset(0) == kHdr && SlotOffset(65) == kHdr + kRec);
    CHECK(Count(0) == 0 && Count(5) == 5 && Count(64) == 64 && Count(1000) == 64);
    CHECK(OldestSlot(5, 0) == 0 && OldestSlot(5, 4) == 4);
    CHECK(OldestSlot(70, 0) == 6 && OldestSlot(70, 63) == 5);  // 70 written: oldest = line 6 (slot 6), newest = line 69 (slot 5)
    CHECK(OldestSlot(0xFFFFFFFFu, 63) == SlotOf(0xFFFFFFFEu));  // counter near wrap stays consistent

    // ---- record format: exactly kRec bytes, CRLF last, no inner CR/LF, fields present ----
    char r[kRec + 1];
    CHECK(FormatRecord(Make(7), r) == kRec);
    CHECK(strlen(r) == (size_t)kRec && r[kRec - 2] == '\r' && r[kRec - 1] == '\n');
    CHECK(memchr(r, '\n', kRec - 1) == nullptr && memchr(r, '\r', kRec - 2) == nullptr);
    { const char* want = "2026-12-13 01:02:07.005 #000007 gap 1000 | cpu 312%/4 sys 97% | thr 141: 1234 GameThread 100%"; CHECK(strncmp(r, want, strlen(want)) == 0); }
    CHECK(strstr(r, "5678 Render_Thr_x 80%") != nullptr);
    CHECK(strstr(r, " 42 - 1%") != nullptr);
    CHECK(strstr(r, "priv 9123M ws 7000M") && strstr(r, "ram 312/16302M load 98% commit 30000/31000M"));
    CHECK(strstr(r, "frame 16.7ms age 4100") != nullptr);
    printf("record: %.*s\n", kRec - 2, r);
    Sample nf = Make(1);
    nf.frame = false, nf.sysPct = -1, nf.nTop = 0;
    FormatRecord(nf, r);
    CHECK(strstr(r, "frame -") && !strstr(r, " sys ") && strlen(r) == (size_t)kRec);
    Sample big = Make(2);  // overlong content is cut, never overruns the record
    big.privMB = big.wsMB = big.availMB = big.totalMB = big.commitMB = big.commitLimitMB = 18446744073709551615ull;
    big.cpuPct = 1e30f;
    char guard[kRec + 16];
    memset(guard, 'Z', sizeof guard);
    FormatRecord(big, guard);
    CHECK(guard[kRec - 2] == '\r' && guard[kRec - 1] == '\n' && guard[kRec] == 0 && guard[kRec + 1] == 'Z');

    // ---- header round trip ----
    char h[kHdr + 1];
    CHECK(FormatHeader(1234567, 4242, "2026-12-13 01:00:00", false, h) == kHdr && strlen(h) == (size_t)kHdr);
    uint32_t w = 0;
    bool ex = true;
    CHECK(ParseHeader(h, kHdr, w, ex) && w == 1234567 && !ex);
    FormatHeader(9, 1, "x", true, h);
    CHECK(ParseHeader(h, kHdr, w, ex) && w == 9 && ex);
    CHECK(!ParseHeader("NIOH3HB v2 written=1", 20, w, ex));
    char junk[kHdr] = {};
    CHECK(!ParseHeader(junk, kHdr, w, ex));

    // ---- ring render: oldest first, across the wrap; live skips the slot about to be overwritten ----
    static char body[kSlots][kRec];
    for (int i = 0; i < kSlots; ++i) { memset(body[i], ' ', kRec); body[i][kRec - 2] = '\r'; body[i][kRec - 1] = '\n'; }
    static char out[kSlots * (kRec + 4) + 16];
    CHECK(Render(&body[0][0], 0, kSlots, true, out, sizeof out) == 0 && out[0] == 0);
    uint32_t written = 0;
    for (; written < 3; ++written) FormatRecord(Make(written), r), memcpy(body[SlotOf(written)], r, kRec);
    size_t n = Render(&body[0][0], written, kSlots, true, out, sizeof out);
    CHECK(n > 0 && strncmp(out, "  2026-12-13 01:02:00.005 #000000", 33) == 0 && strstr(out, "#000002") && !strstr(out, "#000003"));
    CHECK(out[n - 2] == '\r' && out[n - 1] == '\n' && out[n - 3] != ' ');  // trailing pad cut
    for (; written < 70; ++written) FormatRecord(Make(written), r), memcpy(body[SlotOf(written)], r, kRec);
    n = Render(&body[0][0], written, kSlots, false, out, sizeof out);
    int lines = 0;
    for (size_t i = 0; i < n; ++i) lines += out[i] == '\n';
    CHECK(lines == 64 && strstr(out, "#000006") == out + 26 && strstr(out, "#000005") == nullptr);
    const char* last = strstr(out, "#000069");
    CHECK(last && strchr(last, '\n') == out + n - 1);
    n = Render(&body[0][0], written, kSlots, true, out, sizeof out);
    lines = 0;
    for (size_t i = 0; i < n; ++i) lines += out[i] == '\n';
    CHECK(lines == 63 && strstr(out, "#000006") == nullptr && strstr(out, "#000007") == out + 26);
    n = Render(&body[0][0], written, 2, true, out, sizeof out);
    CHECK(strstr(out, "#000068") == out + 26 && strstr(out, "#000069") && !strstr(out, "#000067"));
    char small[300];  // cap too small for all lines: whole lines only, NUL-terminated
    n = Render(&body[0][0], written, kSlots, false, small, sizeof small);
    CHECK(n < sizeof small && small[n] == 0 && (n == 0 || small[n - 1] == '\n'));

    // ---- [Debug] Dred one-time migration (temp ini) ----
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    wchar_t ini[MAX_PATH];
    swprintf(ini, MAX_PATH, L"%sheartbeat_test_%lu.ini", tmp, GetCurrentProcessId());  // per-process name: parallel builds
    auto Dred = [&]() { return (int)GetPrivateProfileIntW(L"Debug", L"Dred", -99, ini); };
    auto Stamp = [&]() { return (int)GetPrivateProfileIntW(L"Debug", L"DredDefaultV", 0, ini); };
    DeleteFileW(ini);
    WritePrivateProfileStringW(L"Debug", L"Dred", L"0", ini);  // upgraded install: old shipped 0
    std::string note = patchdef::MigrateDiagDefaults(ini);
    CHECK(Dred() == 1 && Stamp() == 1 && note.find("Dred 0->1") != std::string::npos);
    WritePrivateProfileStringW(L"Debug", L"Dred", L"0", ini);  // later manual 0 sticks
    CHECK(patchdef::MigrateDiagDefaults(ini).empty() && Dred() == 0);
    DeleteFileW(ini);
    WritePrivateProfileStringW(L"Debug", L"Dred", L"2", ini);  // explicit 2 untouched
    CHECK(patchdef::MigrateDiagDefaults(ini).empty() && Dred() == 2 && Stamp() == 1);
    DeleteFileW(ini);
    WritePrivateProfileStringW(L"Debug", L"CrashReport", L"1", ini);  // missing key: no write (reads as the shipped 1)
    CHECK(patchdef::MigrateDiagDefaults(ini).empty() && Dred() == -99 && Stamp() == 1);
    DeleteFileW(ini);
    CHECK(strcmp(shipped_defaults::Get("Debug", "Dred", "?"), "1") == 0);       // packaged ini ships 1
    CHECK(strcmp(shipped_defaults::Get("Debug", "Heartbeat", "?"), "1") == 0);  // and Heartbeat on

    printf("heartbeat test: %d/%d checks passed\n", g_pass, g_pass + g_fail);
    printf(g_fail ? "heartbeat test FAIL\n" : "heartbeat test PASS\n");
    return g_fail ? 1 : 0;
}
