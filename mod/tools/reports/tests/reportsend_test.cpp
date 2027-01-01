// reportsend_test.cpp - offline test of the Report box sender (#64882): scrubber, JSON escaping, 256 KB cap, and (when
// REPORT_TEST_URL is set) one real POST to a local api/report server. Build: tests/run_reportsend_test.py.
#define _CRT_SECURE_NO_WARNINGS
#define REPORTSEND_NO_CRASHREPORT
#include "../src/reportsend.cpp"
#include "fake_modules.h"
#include <cstdio>
#include <cstdlib>
// crashupload.cpp reads module versions from the report ctx keys through crashreport::ReportCtxVersion (2.0.28 layers audit);
// crashreport.cpp is not linked here: no fresh ctx value = an empty version, as with no Core ctx publisher.
namespace crashreport {
bool ReportCtxVersion(const char*, bool, char* out, size_t cap) { if (out && cap) out[0] = 0; return false; }
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}

static std::string g_sent;  // the log line of the last send
static void Note(const char* fmt, ...) {
    char b[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_sent = b;
}

// reportsend_test game <game folder> <ini> <dll>...: one player report out of a whole install (run_reportsend_test.py builds the folder,
// runs the fake site and checks what arrived). Paths are below the game folder.
static int GameReport(int argc, wchar_t** argv) {
    using namespace reportsend;
    const std::wstring game = argv[2];
    for (int i = 4; i < argc; ++i) {
        CHECK(LoadLibraryW((game + argv[i]).c_str()) != nullptr);
    }
    fake_modules::AddFromEnv(game);
    wcscpy_s(g_sideRoot, game.c_str());
    for (const std::wstring& d : side_logs::Folders(g_sideRoot, true))  // the notes of "this" game process
        side_logs::ForEachFile(d + L"*.skipped.txt", false, [&](const WIN32_FIND_DATAW& fd) {
            std::string t;
            ReadAll((d + fd.cFileName).c_str(), t, 1 << 16);
            t.replace(0, t.find('\n'), "pid=" + std::to_string(GetCurrentProcessId()));
            WriteAll((d + fd.cFileName).c_str(), t, false);
        });
    crashupload::StartInfo cu;
    cu.iniPath = argv[3];
    cu.dir = game.c_str();
    crashupload::Start(cu);
    StartInfo si;
    si.log = &Note;
    si.iniPath = argv[3];
    si.dir = game.c_str();
    si.modVersion = "9.8.7";
    Start(si);
    if (GetEnvironmentVariableW(L"N3_TEST_NAMES", nullptr, 0)) SetScrubNamesForTest("User", "red", "C:\\Users\\User");
    else SetScrubNamesForTest("Jane Doe", "JANES-PC", "C:\\Users\\Jane Doe");
    char msg[300] = "";
    const bool sent = Send("it broke, write to jane.doe@example.com", "keyboard", false, 0, msg, sizeof msg);
    CHECK(sent == crashupload::ShareData());
    for (int i = 0; i < 300 && Status(nullptr, 0) == State::Sending; ++i) Sleep(100);
    Status(msg, sizeof msg);
    // N3_TEST_BLOCKED: the ini names an address that is not this PC, so the sender must refuse it
    if (sent) CHECK(Status(nullptr, 0) == (GetEnvironmentVariableW(L"N3_TEST_BLOCKED", nullptr, 0) ? State::Failed : State::Sent));
    crashupload::SetShareData(false);  // off between the press and the connection: nothing goes out
    std::string reply;
    CHECK(Post("{}", reply) == -4);
    printf("GAME sent=%d: %s\n", sent ? 1 : 0, msg);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    using namespace reportsend;
    if (argc > 4 && !wcscmp(argv[1], L"game")) return GameReport(argc, argv);
    CHECK(argc == 2);  // argv[1] = an empty DLL to stand in for the mods
    const wchar_t* const stub = argv[1];
    SetScrubNamesForTest("Jane Doe", "JANES-PC", "C:\\Users\\Jane Doe");
    std::string s = Scrub("path C:\\Users\\Jane Doe\\AppData\\x.txt and c:/users/Jane Doe/y, /home/deck/.steam, Z:\\home\\deck\\g");
    CHECK(s.find("Jane") == std::string::npos && s.find("deck") == std::string::npos);
    CHECK(s.find("C:\\Users\\<user>\\AppData") != std::string::npos && s.find("/home/<user>/.steam") != std::string::npos);
    s = Scrub("user jane doe on janes-pc, steam 76561198012345678 and 1234567890123456789");
    CHECK(s.find("<user>") != std::string::npos && s.find("<pc>") != std::string::npos && s.find("<steamid>") != std::string::npos);
    CHECK(s.find("1234567890123456789") != std::string::npos);  // not a Steam id shape: kept
    CHECK(Scrub(s) == s && Scrub("Jane Doering on JANES-PC2") == "Jane Doering on JANES-PC2");
    SetScrubNamesForTest("User", "red", "C:\\Users\\User");
    s = Scrub("C:\\Users\\User\\x by USER on Red, a userdata folder is required");
    CHECK(s == "C:\\Users\\<user>\\x by <user> on <pc>, a userdata folder is required" && Scrub(s) == s);
    SetScrubNamesForTest("Jane Doe", "JANES-PC", "C:\\Users\\Jane Doe");
    CHECK(JsonString("a\"b\\c\nd\x01\xc3\xa9") == "\"a\\\"b\\\\c\\nd\\u0001??\"");
    // cap: a 300 KB snapshot is cut so the body fits 256 KB
    std::string big(300 * 1024, 'x');
    std::string body = BuildBody("0123456789abcdef0123456789abcdef", "1.8.5", "pad", "hello", big, "", 0, "", 0, 256 * 1024);
    CHECK(!body.empty() && body.size() <= 256 * 1024 && body.find("cut to fit") != std::string::npos);
    body = BuildBody("0123456789abcdef0123456789abcdef", "1.8.5", "pad", std::string(1500, 'a'), "snap", "", 0, "", 0, 256 * 1024);
    CHECK(body.find(std::string(1000, 'a')) != std::string::npos && body.find(std::string(1001, 'a')) == std::string::npos);
    // Actual crash writer + typed-report reader share one persistent ini identity.
    wchar_t temp[MAX_PATH], identityIni[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    GetTempFileNameW(temp, L"n3r", 0, identityIni);
    const char* shared = crashupload::EnsureInstallId(identityIni);
    CHECK(strlen(shared) == 32);
    LoadInstallId(identityIni);
    CHECK(!strcmp(g_id, shared));
    wchar_t stored[64] = {};
    GetPrivateProfileStringW(L"Report", L"InstallId", L"", stored, 64, identityIni);
    CHECK(Utf8(stored) == g_id);
    LoadInstallId(identityIni);
    CHECK(!strcmp(g_id, shared));
    DeleteFileW(identityIni);
    // the Player log rides in the snapshot, before the settings sections, whole lines only
    {
        const std::string snap = "head\r\n-- last log lines --\r\n  x\r\n\r\n-- mod settings (Nioh3EngineFix.ini), comments removed --\r\n  A=1\r\n";
        std::string r = AttachPlayerLog(snap, "", false, "t", "player log", "Nioh3PlayerLog.txt");
        CHECK(r == snap);
        r = AttachPlayerLog(snap, "12:00:00.000  +0  CLK  ratio 0.80\n", false, "2026-11-21 23:45:00", "player log", "Nioh3PlayerLog.txt");
        CHECK(r.find("-- player log (Nioh3PlayerLog.txt, 34 bytes") != std::string::npos);
        CHECK(r.find("CLK  ratio 0.80") < r.find("-- mod settings ("));
        CHECK(r.find("head") == 0 && r.find("A=1") != std::string::npos);
        r = AttachPlayerLog(snap, "tial line\nPAD down Y\n", true, "t", "player log", "Nioh3PlayerLog.txt");
        CHECK(r.find("tial") == std::string::npos && r.find("newest 11 bytes") != std::string::npos && r.find("PAD down Y") != std::string::npos);
        r = AttachPlayerLog("no settings", "ACT 0x1\n", false, "t", "player log", "Nioh3PlayerLog.txt");
        CHECK(r.find("no settings") == 0 && r.find("ACT 0x1") > r.find("-- player log"));
        // file path: a 100 KB log keeps only the newest 64 KB, whole lines
        wchar_t dir[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        std::wstring d = std::wstring(dir) + L"n3plog128257\\";
        CreateDirectoryW(d.c_str(), nullptr);
        std::string plog;
        for (int i = 0; plog.size() < 100 * 1024; ++i) plog += "12:00:00.000  +" + std::to_string(i) + "  CLK  ratio 1.00\n";
        CHECK(WriteAll((d + L"Nioh3PlayerLog.txt").c_str(), plog, false));
        CHECK(WithPlayerLog(snap, L"Z:\\not there\\x.txt", "player log") == snap);
        r = WithPlayerLog(snap, d + L"Nioh3PlayerLog.txt", "player log");
        const size_t at = r.find("-- player log (Nioh3PlayerLog.txt, newest ");
        CHECK(at != std::string::npos && r.find("+0  CLK") == std::string::npos && r.find(plog.substr(plog.size() - 40)) != std::string::npos);
        const size_t lb = r.find("--\r\n", at) + 4;
        CHECK(r.compare(lb, 13, "12:00:00.000 ") == 0);  // starts on a whole line
        CHECK(r.find("-- mod settings (") - lb <= kPlayerLogCap + 2);
        DeleteFileW((d + L"Nioh3PlayerLog.txt").c_str());
        CHECK(WithPlayerLog(snap, d + L"Nioh3PlayerLog.txt", "player log") == snap);  // Player log never on: unchanged
        RemoveDirectoryW(d.c_str());
        printf("player log attach checks passed (#128257)\n");
    }
    // GH #228: AILOG lines from the window before the mod menu opened, not the menu-time ones
    {
        CHECK(StampMs("[20:32:29.956] AILOG beat") == ((20 * 60LL + 32) * 60 + 29) * 1000 + 956);
        CHECK(StampMs("20:32:29 x") == -1 && StampMs("[2a:32:29.956] x") == -1 && StampMs("[24:00:00.000] x") == -1);
        CHECK(IsAiLine("[20:32:29.956] AILOG beat chr 1") && IsAiLine("[20:32:29.956] AILOG chg chr 1"));
        CHECK(!IsAiLine("[20:32:29.956] AILOG: on - x") && !IsAiLine("[20:32:29.956] stats/s TG: x") && !IsAiLine("AILOG beat"));
        // 2.0.28 log tags: "[mod][level][area] " between the stamp and the message
        CHECK(IsAiLine("[20:32:29.956] [enginefix][info][fps] AILOG beat chr 1") &&
              !IsAiLine("[20:32:29.956] [enginefix][info][fps] AILOG: on - x"));
        // menu opened 20:27:28 (300 s before the send at 20:32:28); fight lines 20:25:00-20:27:28, menu lines after
        const long long now = ((20 * 60LL + 32) * 60 + 28) * 1000, menu = 300 * 1000;
        std::string log = "partial AILOG line\n[20:20:00.000] AILOG beat old\n";
        for (int k = 0; k < 150; ++k) {  // 20:25:00 .. 20:27:29, two lines a second
            char b[120];
            snprintf(b, sizeof b, "[20:%02d:%02d.100] AILOG chg fight %d\n[20:%02d:%02d.600] stats/s spam\n[20:%02d:%02d.700] AILOG beat fight %d\n",
                     25 + (k / 60), k % 60, k, 25 + (k / 60), k % 60, 25 + (k / 60), k % 60, k);
            log += b;
        }
        log += "[20:28:00.000] AILOG beat menu 1\r\n[20:32:27.000] AILOG beat menu 2\n";
        AiPick p = AiLinesOf(log, true, now, menu);
        CHECK(p.after == 4 && p.before == 1 && p.thinned == 298 - kAiLines && p.lines.size() == kAiLines);  // 298 in the window, cap 220
        CHECK(p.lines.back() == "[20:27:28.700] AILOG beat fight 148");  // menu open + 1 s grace; 20:27:29.x is menu time
        CHECK(p.lines.front() == "[20:25:00.100] AILOG chg fight 0");  // the spread reaches the window start
        // the newest kAiRecent are contiguous (lines 178..297 of 298 = fight 89 .. 148), the older 100 are spread and in order
        CHECK(p.lines[kAiLines - kAiRecent] == "[20:26:29.100] AILOG chg fight 89");
        for (size_t i = 1; i < p.lines.size(); ++i) CHECK(StampMs(p.lines[i - 1]) <= StampMs(p.lines[i]));
        for (const std::string& ln : p.lines) CHECK(ln.find("menu") == std::string::npos && ln.find("spam") == std::string::npos);
        // no menu window: newest lines up to now (menu ones included)
        p = AiLinesOf(log, false, now, 0);
        CHECK(p.after == 0 && p.lines.back() == "[20:32:27.000] AILOG beat menu 2");
        // midnight: stamped 23:59:59, sent 00:00:30 with the menu open 10 s
        p = AiLinesOf("[23:59:59.000] AILOG beat a\n[00:00:25.000] AILOG beat b\n", false, 30 * 1000, 10 * 1000);
        CHECK(p.lines.size() == 1 && p.lines[0].find("beat a") != std::string::npos && p.after == 1);
        // long line cut
        p = AiLinesOf("[20:32:00.000] AILOG beat " + std::string(500, 'z') + "\n", false, now, 0);
        CHECK(p.lines.size() == 1 && p.lines[0].size() == kAiLineChars);
        // GH #244 (#193358): a real-length line with the tmr tail (+ #193496 condition fields) stays whole
        {
            const std::string tl = "[20:32:00.000] AILOG beat chr 1F2A3B4C5D0 act 0x1234 req 12 plan 3 cls 0x2A Ranged atk 583 dist 12.3 "
                "dd +0.25 flips 2 | step 0.017 (60 steps min 0.016 max 0.034 mean 0.017) | fps 118 TG ticks 60/rendered 118 cap 120 "
                "st 2 (+12 lines dropped) | tmr mode 2 mul 0 f25f 1 f3b5 1 eq 583 roll 583+0 fire 600 c1a 1 c1b 0 v 1/0 prev 1/0";
            p = AiLinesOf(tl + "\n", false, now, 0);
            CHECK(p.lines.size() == 1 && p.lines[0] == tl && tl.size() > 300 && tl.size() < kAiLineChars);
        }
        // section placement + header
        const std::string snap = "head\r\n-- last log lines --\r\n  x\r\n\r\n-- mod settings (Nioh3EngineFix.ini), comments removed --\r\n  A=1\r\n";
        p = AiLinesOf(log, true, now, menu);
        std::string r = AttachAiLines(snap, p, menu);
        CHECK(r.find("-- AI decision lines (AILOG, the 180 s before the menu stopped the game or the Report box opened, 300 s ago") != std::string::npos);
        CHECK(r.find("(4 AILOG lines after that, 78 in the window and 1 older ones left out)") != std::string::npos);
        CHECK(r.find("AILOG beat fight 148") < r.find("-- mod settings (") && r.find("A=1") != std::string::npos);
        CHECK(AttachAiLines(snap, AiPick{}, menu) == snap);  // AiLog off / no AI lines: unchanged
        CHECK(MenuOpenMs("{\"window\":\"before_menu_open\",\"menu_open_s\":301.0,\"x\":1}") == 301000);
        CHECK(MenuOpenMs("{\"avg_fps\":71.0}") == 0);
        // under FG perfsnap never froze (no menu_open_s); the menu clock decides, perf is only the fallback
        CHECK(PickMenuMs(true, 99000, "{\"avg_fps\":71.0}") == 99000);
        CHECK(PickMenuMs(true, 99000, "{\"menu_open_s\":5.0}") == 99000);
        CHECK(PickMenuMs(false, 0, "{\"menu_open_s\":5.0}") == 5000 && PickMenuMs(false, 0, "{}") == 0);
        // GH #238: game time ran in the menu until the press (clock 0): the window ends now; a stale perf freeze never wins
        CHECK(PickMenuMs(true, 0, "{\"menu_open_s\":438.2}") == 0);
        // GH #238 report shape: menu opened 438 s before the send, game ran, box opened 20 s before the send: the fight
        // lines stamped in the minutes before the box are kept, none counted as "after"
        {
            std::string g;
            const long long sendMs = (1 * 3600 + 5 * 60 + 11) * 1000LL;  // 01:05:11
            for (int i = 0; i < 400; ++i) {  // one line per second from 00:58:31 (menu already open) to 01:05:10
                const long long ms = sendMs - 400000 + i * 1000;
                char b[96];
                snprintf(b, sizeof b, "[%02lld:%02lld:%02lld.000] AILOG beat chr %d\n", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, i);
                g += b;
            }
            AiPick q = AiLinesOf(g, false, sendMs, PickMenuMs(true, 20000, "{\"menu_open_s\":438.2}"));
            CHECK(q.lines.size() == 182 && q.after == 18 && q.before == 200 && q.lines.back().find("chr 381") != std::string::npos);
            AiPick old = AiLinesOf(g, false, sendMs, 438200);  // v1.9.9: dated from the menu open -> nothing
            CHECK(old.lines.empty() && old.after == 400);
        }
        // a report that is too long loses AI lines first, oldest first, and nothing else
        {
            const std::string cut = DropAiLines(r, 1000);
            CHECK(cut.size() <= r.size() - 1000 && cut.size() > r.size() - 1200);
            CHECK(cut.find("older ones left out, the report was too long") != std::string::npos && cut.find("AILOG chg fight 0\r\n") == std::string::npos);
            CHECK(cut.find("AILOG beat fight 148\r\n\r\n-- mod settings (") != std::string::npos && cut.find("A=1") != std::string::npos && cut.compare(0, 30, r, 0, 30) == 0);
            const std::string none = DropAiLines(r, 10 * 1024 * 1024);
            CHECK(none.find("AILOG beat fight") == std::string::npos && none.find("\r\n-- mod settings (") != std::string::npos && none.find("A=1") != std::string::npos);
            CHECK(DropAiLines(r, 0) == r && DropAiLines(snap, 500) == snap);
            std::vector<std::string> ev{"{}"};
            int drop = 0;
            const std::string sent = BuildCapped(Job{"x", "test"}, r + std::string(kSnapshotCap - r.size() + 2000, 'y') + "END", ev, "", 0, "", drop);
            CHECK(!sent.empty() && sent.size() <= kBodyCap && sent.find("yEND") != std::string::npos && sent.find("cut to fit") == std::string::npos && !drop);
        }
        printf("AI decision lines checks passed (GH #228)\n");
        // the 200 event lines: every mod gets its part, the ones with the most give way
        {
            std::vector<std::vector<std::string>> mods;
            for (int n : {6, 6, 6, 6, 6, 25, 30, 30, 40, 45, 70}) {
                auto& m = mods.emplace_back();
                for (int i = 0; i < n; ++i) m.push_back(std::to_string(mods.size()) + "/" + std::to_string(n - 1 - i));
            }
            const auto got = ShareLines(mods, kMaxEvents);
            CHECK(got.size() <= kMaxEvents && got.size() > kMaxEvents - mods.size());
            for (size_t m = 1; m <= mods.size(); ++m) CHECK(std::find(got.begin(), got.end(), std::to_string(m) + "/0") != got.end());  // its newest line
            CHECK(std::count_if(got.begin(), got.end(), [](const std::string& s) { return s.rfind("11/", 0) == 0; }) == 29);
            CHECK(ShareLines({{"a", "b"}, {"c"}}, 200) == (std::vector<std::string>{"a", "b", "c"}) && ShareLines({}, 200).empty());
            printf("event line shares passed\n");
        }
    }
    printf("unit checks passed (shared ini install id verified)\n");

    // Optional live POST (local server.py-style api/report). Writes Nioh3Reports\ beside this exe.
    if (const char* url = getenv("REPORT_TEST_URL")) {
        wchar_t ini[MAX_PATH];
        GetFullPathNameW(L"reportsend_test.ini", MAX_PATH, ini, nullptr);
        wchar_t wurl[512];
        MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 512);
        WritePrivateProfileStringW(L"Report", L"ReportUrl", wurl, ini);
        StartInfo si;
        si.log = &Log;
        si.iniPath = ini;
        si.modVersion = "test";
        Start(si);
        crashupload::SetShareData(true);  // Send() needs the player's opt-in (memory only: crashupload has no ini here)
        char msg[300];
        CHECK(!Send("   ", "keyboard", false, 0, msg, sizeof msg) && strstr(msg, "Type"));
        CHECK(Send(getenv("REPORT_TEST_TEXT") ? getenv("REPORT_TEST_TEXT") : "unit test report from C:\\Users\\Jane Doe\\x", "keyboard", true, 60000, msg, sizeof msg));
        State st = State::Sending;
        for (int i = 0; i < 300 && (st = Status(msg, sizeof msg)) == State::Sending; ++i) Sleep(100);
        printf("live: %s\n", msg);
        CHECK(st == State::Sent);
    }
    {   // report #199: key lines (Dark Realm, Ki break, 120-cap install lines) survive a spam-filled log
        CHECK(IsKeyLine("[01:04:42.827] TOKOYAMI enter boss=Yasha in 1 realm 2") && IsKeyLine("KIBRK boss x") &&
              IsKeyLine("[0] FULLRATE120: installed") && !IsKeyLine("[0] ACTLOG boss 1") && !IsKeyLine("[0] FIGHTER x") &&
              !IsKeyLine("[0] HOLDPRESS #7 TOKOYAMI"));
        // GH #293: Boss Rematch soul core form lines (each use, the player hide / restore, the menu switch) are key lines
        CHECK(IsKeyLine("[19:39:05.120] SoulCoreUse #3 press dir=L core 92E03 runs T | overlay") &&
              IsKeyLine("[0] FormHide=4 begin player=1 seal=2 root=3 t=4.0") && IsKeyLine("[0] FormHide=4 restore owner=1 ok=1") &&
              IsKeyLine("[0] FormHide A550E8(player 1, 1) ok=1") && IsKeyLine("[0] FormHideUntilEnd begin player=1") &&
              IsKeyLine("[0] SoulCoreForms=1 (FormKey=1)") && IsKeyLine("[0] SoulCoreForms: OFF - game's own") &&
              !IsKeyLine("[0] FormHideDelayMsX 1") && !IsKeyLine("[0] SoulCoreUseless x"));
        // 2.0.28 log tags: the key tag is the first word after "[stamp] [mod][level][area] "
        CHECK(IsKeyLine("[01:04:42.827] [training][info][training] TOKOYAMI enter boss=Yasha") &&
              IsKeyLine("[01:04:42.827] [enginefix][warn][load] STALL: #1 no game frame for 30 s") &&
              IsStallLine("[01:04:42.827] [enginefix][warn][load] STALL: #1 x") &&
              IsFileLingerLine("[01:04:42.827] [enginefix][info][stream] FileLinger: open 12 / cap 64") &&
              IsPjLine("[01:04:42.827] [enginefix][info][load] PJ: library loaded") &&
              IsAiInstallLine("[01:04:42.827] [enginefix][info][fps] AICLOCK120: installed") &&
              IsKeyLine("[19:39:05.120] [bossrematch][info][rush] SoulCoreUse #3 press dir=L") &&
              !IsKeyLine("[01:04:42.827] [training][info][menu] HOLDPRESS #7 TOKOYAMI"));
        CHECK(TagAt("[01:04:42.827] [a][b][c] X") == 25 && TagAt("[01:04:42.827] [log] 3 lines dropped") == 15 &&
              TagAt("[01:04:42.827] [a][b] X") == 22 && TagAt("[01:04:42.827] [a][b]X") == 15 && TagAt("[0] PJ: x") == 4);
        wchar_t dir[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        wcscat_s(dir, L"n3keylines\\");
        CreateDirectoryW(dir, nullptr);
        wchar_t saved[MAX_PATH * 2];
        wcscpy_s(saved, g_dir);
        wcscpy_s(g_dir, dir);
        // Core's table: Training and Engine Fix ask for more lines than the usual few
        constexpr uint32_t kOurs = N3MOD_F_OURS | N3MOD_F_MANIFEST;
        const auto mod = [&](const wchar_t* path, const char* name, int lines, int32_t state = N3MOD_LOADED) -> N3ModuleInfo& {
            const std::wstring p = std::wstring(dir) + path, stem = p.substr(p.find_last_of(L'\\') + 1);
            N3ModuleInfo& m = fake_modules::AddMod(p, kOurs, name, L"", (stem.substr(0, stem.size() - 4) + L".log").c_str(), state);
            m.log_lines = (uint32_t)lines;
            return m;
        };
        mod(L"Nioh3Training.dll", "Training", 30);
        mod(L"Nioh3EngineFix.dll", "EngineFix", 70);
        roster::Seed();
        std::string klog = "[00:00:01.000] FULLRATE120: installed C:/Users/Jane Doe/x\n[00:00:01.001] AISTEPREAL: installed\n";
        while (klog.size() < 6 * 1024 * 1024) klog += "[00:01:00.000] ACTLOG boss 000001AF840D9BC0 chr 42450: action 0x4E37 spam spam spam\n";
        klog += "[00:02:00.000] TOKOYAMI enter boss=Yasha in 1 realm 2\n";
        for (int i = 0; i < 2000; ++i) klog += "[00:02:01.000] HOLDPRESS #8 in6 other b2 113ms\n";
        klog += "[00:02:05.000] KIBRK boss Yasha broken 3900 ms\n";
        for (int i = 0; i < 200; ++i) klog += "[00:02:06.000] InvLog #74: add item\n";
        HANDLE f = CreateFileW((std::wstring(dir) + L"Nioh3Training.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD w = 0;
        WriteFile(f, klog.data(), (DWORD)klog.size(), &w, nullptr);
        CloseHandle(f);
        std::vector<std::string> ev;
        TailLinesAt(std::wstring(dir) + L"Nioh3Training.log", "Training", 40, ev);
        bool tailHas = false;
        for (auto& e : ev) tailHas = tailHas || e.find("TOKOYAMI") != std::string::npos;
        CHECK(!tailHas);  // the bug: the plain tail alone loses the Dark Realm line
        std::string kt;
        KeyLinesAt(std::wstring(dir) + L"Nioh3Training.log", "Training", 60, kt);
        const size_t p0 = kt.find("FULLRATE120: installed"), p1 = kt.find("AISTEPREAL"), p2 = kt.find("TOKOYAMI enter boss=Yasha"),
                     p3 = kt.find("KIBRK boss Yasha");
        CHECK(p0 != std::string::npos && p0 < p1 && p1 < p2 && p2 < p3 && p3 != std::string::npos);
        CHECK(kt.find("ACTLOG") == std::string::npos && kt.find("HOLDPRESS") == std::string::npos);
        // v1.9.18 CPU/GPU tags: boot install/probe lines survive periodic DXB/GPUUP stats
        {
            std::string glog = "[00:00:01.000] POOLOPT: HybridPin active (P-cores=8, E-cores=12)\n"
                               "[00:00:01.010] GPUUP: ACTIVE (D3D12_HEAP_TYPE_GPU_UPLOAD (5)) on 'RTX 4060'\n"
                               "[00:00:01.020] DXB: active mask 0x1F\n"
                               "[00:00:20.000] RB: RTX 4060, GPUUploadHeapSupported YES\n";
            for (int i = 0; i < 80; ++i)
                glog += "[00:01:00.000] DXB stats (mask=0x1F): TotalBarriersSaved=" + std::to_string(i * 1000) + "\n";
            HANDLE gf = CreateFileW((std::wstring(dir) + L"Nioh3EngineFix.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(gf, glog.data(), (DWORD)glog.size(), &w, nullptr);
            CloseHandle(gf);
            std::string ekt;
            KeyLinesAt(std::wstring(dir) + L"Nioh3EngineFix.log", "EngineFix", 45, ekt);
            CHECK(ekt.find("POOLOPT: HybridPin active") != std::string::npos);
            CHECK(ekt.find("GPUUP: ACTIVE") != std::string::npos);
            CHECK(ekt.find("DXB: active mask 0x1F") != std::string::npos);
            CHECK(ekt.find("RB: RTX 4060") != std::string::npos);
            CHECK(ekt.find("TotalBarriersSaved=79000") != std::string::npos);
        }
        // v2.0.16: PJ / PL boot lines (library loaded / rejected and why, size, boot-list timing) sit between the install
        // lines and the periodic stats; the head/tail cut used to drop all of them. They have their own budget now.
        {
            CHECK(IsKeyLine("[0] PJ: PL: library C:\\x\\pl_a.bin: 17000 boot pipelines, 812.5 MB") && IsPjLine("[0] PJ: boot PSO list: 1") &&
                  !IsPjLine("[0] POOLOPT: x") && !IsPjLine("[0] PJX: y"));
            std::string glog;
            for (int i = 0; i < 20; ++i) glog += "[00:00:01.000] POOLOPT: hook installed Site" + std::to_string(i) + "\n";
            glog += "[00:00:02.000] PJ: PJ = 1 (journal + title-screen prewarm), journal folder C:\\Users\\Jane Doe\\g\n"
                    "[00:00:02.001] PJ: PL = 1 (boot pipeline library), folder C:\\g, max 1024 MB\n";
            for (int i = 0; i < 20; ++i) glog += "[00:00:03.000] TSQ: applied site " + std::to_string(i) + "\n";
            glog += "[00:00:04.000] PJ: PL: new library (driver version changed); boot pipelines are stored and written at the title\n"
                    "[00:00:09.000] PJ: boot PSO list: 17000 engine creates on 8 thread(s), first +5.33 s, last +12.10 s\n"
                    "[00:00:09.001] PJ: PL = 1: 0 loaded from the library (avg 0.000 ms), 17000 not in it, 17000 stored\n"
                    "[00:00:11.000] PJ: PL: library written: 17000 boot pipelines, 812.5 MB in 900 ms -> C:\\g\\pl_a.bin\n";
            for (int i = 0; i < 30; ++i) glog += "[00:00:12.000] PJ: PL: storing a boot PSO failed (hr 8007000E) #" + std::to_string(i) + "\n";
            for (int i = 0; i < 80; ++i) glog += "[00:01:00.000] DXB stats (mask=0x1F): TotalBarriersSaved=" + std::to_string(i * 1000) + "\n";
            HANDLE gf = CreateFileW((std::wstring(dir) + L"Nioh3EngineFix.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(gf, glog.data(), (DWORD)glog.size(), &w, nullptr);
            CloseHandle(gf);
            std::string ekt;
            KeyLinesAt(std::wstring(dir) + L"Nioh3EngineFix.log", "EngineFix", 45, ekt);
            const size_t q0 = ekt.find("POOLOPT: hook installed Site0\r"), q1 = ekt.find("PJ: PL = 1 (boot pipeline library)"),
                         q2 = ekt.find("PL: new library (driver version changed)"), q3 = ekt.find("PJ: boot PSO list: 17000"),
                         q4 = ekt.find("PJ: PL = 1: 0 loaded"), q5 = ekt.find("PL: library written: 17000"),
                         q6 = ekt.find("storing a boot PSO failed (hr 8007000E) #29"), q7 = ekt.find("TotalBarriersSaved=79000");
            CHECK(q0 < q1 && q1 < q2 && q2 < q3 && q3 < q4 && q4 < q5 && q5 < q6 && q6 < q7 && q7 != std::string::npos);
            CHECK(ekt.find("#20\r") == std::string::npos);                              // PJ budget: first 14 + newest 4
            CHECK(ekt.find("TotalBarriersSaved=49000\r") == std::string::npos);         // the other lines keep their head/tail cut
            size_t n = 0;
            for (size_t at = 0; (at = ekt.find("\r\n", at)) != std::string::npos; at += 2) ++n;
            CHECK(n == 45 + kPjHead + kPjTail);
        }
        // GH #290 (v2.0.20): the 120-cap AI install lines sit between the POOLOPT boot lines and the DXB / VFX stats; report #290
        // kept only the newest AICLOCK120 minute lines. They (and STALL lines) have their own budget now.
        {
            CHECK(IsKeyLine("[0] AILOG: on - x") && IsAiInstallLine("[0] AISTEPREAL: step time on") && IsAiInstallLine("[0] AILOG: on") &&
                  !IsAiInstallLine("[0] AILOG chg chr 1") && !IsAiInstallLine("[0] PJ: x") && IsStallLine("[0] STALL: no frame") &&
                  ReservedClass("[0] PJ: a") == 1 && ReservedClass("[0] AITIMER120: a") == 2 && ReservedClass("[0] STALL: a") == 3 &&
                  ReservedClass("[0] DXB stats x") == 0);
            std::string glog;
            for (int i = 0; i < 20; ++i) glog += "[00:00:01.000] POOLOPT: hook installed Site" + std::to_string(i) + "\n";
            glog += "[00:00:02.000] PJ: PL = 1 (boot pipeline library)\n";
            glog += "[00:00:03.000] AITIMER120: installed - [General] AiTimer120 = 1, 6/6 AI timer sites\n"
                    "[00:00:03.001] AISTEPREAL: approach rate +273EBE installed\n"
                    "[00:00:03.002] AISTEPREAL: step time on - [General] AiStepTime = 1\n"
                    "[00:00:03.003] AISTEPREAL: class site +5F41DD found by pattern\n"
                    "[00:00:03.004] AISTEPREAL: installed - [General] AiStepReal = 1, 3/3\n"
                    "[00:00:03.005] AICLOCK120: installed - [General] AiClock120 = 1\n"
                    "[00:00:03.006] AILOG: on - [Report] AiLog = 1\n";
            for (int i = 0; i < 20; ++i) glog += "[00:00:04.000] TSQ: applied site " + std::to_string(i) + "\n";
            glog += "[00:00:30.000] STALL: no game frame for 30 s - boot\n";
            for (int i = 0; i < 9; ++i) glog += "[00:00:31.000] STALL: still no frame #" + std::to_string(i) + "\n";
            for (int i = 0; i < 40; ++i) {
                glog += "[00:01:00.000] DXB stats (mask=0x1F): TotalBarriersSaved=" + std::to_string(i * 1000) + "\n";
                glog += "[00:01:00.500] AICLOCK120: 60 s: " + std::to_string(i) + " half-rate AI steps\n";
            }
            HANDLE gf = CreateFileW((std::wstring(dir) + L"Nioh3EngineFix.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(gf, glog.data(), (DWORD)glog.size(), &w, nullptr);
            CloseHandle(gf);
            std::string ekt;
            KeyLinesAt(std::wstring(dir) + L"Nioh3EngineFix.log", "EngineFix", 45, ekt);
            const size_t a0 = ekt.find("AITIMER120: installed"), a1 = ekt.find("AISTEPREAL: step time on"),
                         a2 = ekt.find("AISTEPREAL: installed"), a3 = ekt.find("AICLOCK120: installed"), a4 = ekt.find("AILOG: on"),
                         a5 = ekt.find("AICLOCK120: 60 s: 39 half"), a6 = ekt.find("STALL: no game frame for 30 s"),
                         a7 = ekt.find("STALL: still no frame #8"), a8 = ekt.find("TotalBarriersSaved=39000");
            CHECK(a0 < a1 && a1 < a2 && a2 < a3 && a3 < a4 && a4 < a6 && a6 < a7 && a7 < a5 && a5 < a8 + 200 && a8 != std::string::npos &&
                  a5 != std::string::npos);
            CHECK(ekt.find("AICLOCK120: 60 s: 30 half") == std::string::npos);  // AI budget: first 12 + newest 4
            CHECK(ekt.find("AICLOCK120: 60 s: 36 half") != std::string::npos);
            CHECK(ekt.find("STALL: still no frame #4\r") != std::string::npos);  // 10 STALL lines fit 6 + 6
            CHECK(ekt.find("POOLOPT: hook installed Site0\r") != std::string::npos);
            size_t n = 0;
            for (size_t at = 0; (at = ekt.find("\r\n", at)) != std::string::npos; at += 2) ++n;
            CHECK(n == 45 + 1 + kAiInstHead + kAiInstTail + 10);
        }
        // #299: FileLinger: lines (install + a counter line every 30 s) keep the first 2 and newest 2: the open count / peak at
        // the end of the session is in the report even when the other periodic lines fill the shared budget.
        {
            CHECK(IsFileLingerLine("[0] FileLinger: on (x)") && ReservedClass("[0] FileLinger: kept 1") == 4 &&
                  !IsFileLingerLine("[0] FileLingerMax = 32") && IsKeyLine("[0] FileLinger: kept 1"));
            std::string glog = "[00:00:01.000] FileLinger: on (keep up to 32 released archive handles)\n";
            for (int i = 0; i < 60; ++i) {
                glog += "[00:01:00.000] DXB stats (mask=0x1F): TotalBarriersSaved=" + std::to_string(i * 1000) + "\n";
                if (i % 6 == 0) glog += "[00:01:00.500] FileLinger: kept " + std::to_string(i) + " | open 20/64, peak 41\n";
            }
            HANDLE gf = CreateFileW((std::wstring(dir) + L"Nioh3EngineFix.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(gf, glog.data(), (DWORD)glog.size(), &w, nullptr);
            CloseHandle(gf);
            std::string ekt;
            KeyLinesAt(std::wstring(dir) + L"Nioh3EngineFix.log", "EngineFix", 30, ekt);
            CHECK(ekt.find("FileLinger: on (keep up to 32") != std::string::npos);
            CHECK(ekt.find("FileLinger: kept 0 |") != std::string::npos);    // first 2: install + first counters
            CHECK(ekt.find("FileLinger: kept 6 |") == std::string::npos);
            CHECK(ekt.find("FileLinger: kept 48 |") != std::string::npos);   // newest 2
            CHECK(ekt.find("FileLinger: kept 54 |") != std::string::npos);
            size_t n = 0;
            for (size_t at = 0; (at = ekt.find("\r\n", at)) != std::string::npos; at += 2) ++n;
            CHECK(n == 30 + kFlHead + kFlTail);
        }
        std::string kt2;
        KeyLinesAt(std::wstring(dir) + L"missing.log", "X", 60, kt2);
        CHECK(kt2.empty());
        // #174910: the key lines ride in the report text (before the settings), the events stay within the site's 200
        // #292: the previous session's STALL / key lines (Nioh3EngineFix-prev.log) get their own section, after this session's
        {
            std::string plog = "[18:01:00.000] Nioh3EngineFix 2.0.20 - native port\n";
            for (int i = 0; i < 50; ++i) plog += "[18:02:00.000] HOLDPRESS spam " + std::to_string(i) + "\n";
            plog += "[18:40:00.000] STALL: #1 no game frame for 30 s (gameplay) | KIDSTaskScheduler0 99%\n"
                    "[18:40:00.001] STALL: #1 KIDSTaskScheduler0 ip Nioh3+1A2B3C x3\n"
                    "[18:40:30.000] STALL: #2 still no frame for 60 s\n";
            HANDLE pf = CreateFileW((std::wstring(dir) + L"Nioh3EngineFix-prev.log").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(pf, plog.data(), (DWORD)plog.size(), &w, nullptr);
            CloseHandle(pf);
            const std::string ps = WithKeyLines("head\r\n-- mod settings (x) --\r\nA=1\r\n");
            const size_t pk = ps.find("-- key log lines"), pp = ps.find("-- previous session key log lines (Nioh3EngineFix-prev.log, last written "),
                         pm = ps.find("-- mod settings (");
            CHECK(pk != std::string::npos && pp != std::string::npos && pk < pp && pp < pm);
            CHECK(ps.find("[EngineFix-prev] [18:40:00.001] STALL: #1 KIDSTaskScheduler0 ip Nioh3+1A2B3C x3") > pp);
            CHECK(ps.find("STALL: #2 still no frame") != std::string::npos);
            // plus its last 8 lines, whatever they are (3 are the STALL lines above, not repeated), and nothing older
            CHECK(ps.find("HOLDPRESS spam 49") != std::string::npos && ps.find("HOLDPRESS spam 45") != std::string::npos && ps.find("HOLDPRESS spam 44") == std::string::npos);
            CHECK(ps.find("STALL: #2 still no frame") == ps.rfind("STALL: #2 still no frame"));
            CHECK(AttachPrevKeyLines("a\r\n-- mod settings (y) --\r\n", "", "t") == "a\r\n-- mod settings (y) --\r\n");
            DeleteFileW((std::wstring(dir) + L"Nioh3EngineFix-prev.log").c_str());
            CHECK(WithKeyLines("x").find("previous session") == std::string::npos);  // no -prev file: no section
        }
        const std::string snap = Scrub(WithKeyLines("head\r\n-- mod settings (x) --\r\nA=1\r\n"));
        CHECK(snap.find("-- key log lines") != std::string::npos && snap.find("-- key log lines") < snap.find("-- mod settings ("));
        CHECK(snap.find("TOKOYAMI enter boss=Yasha") != std::string::npos && snap.find("Jane") == std::string::npos);
        {  // GH #293: the log of one of our mods is read where Core's table says it is; not when the mod is off, or is not one of ours
            const std::wstring at = std::wstring(g_dir) + L"Mods\\BossRush\\", log = at + L"Nioh3BossRush.log";
            CreateDirectoryW((std::wstring(g_dir) + L"Mods").c_str(), nullptr);
            CreateDirectoryW(at.c_str(), nullptr);
            CHECK(WriteAll(log.c_str(), "[00:00:01.000] FIGHT start\n", false));
            const auto listed = [&] {
                int n = 0;
                for (const side_logs::OurLog& l : side_logs::OurLogs(g_dir)) n += l.path == log && l.mod == "BossRush" && l.asked == 0;
                return n;
            };
            CHECK(listed() == 0);
            N3ModuleInfo& row = mod(L"Mods\\BossRush\\Nioh3BossRush.dll", "BossRush", 0);
            CHECK(listed() == 1 && WithKeyLines("x").find("  [BossRush] [00:00:01.000] FIGHT start") != std::string::npos);
            row.state = N3MOD_OFF;
            CHECK(listed() == 0);
            row.state = N3MOD_LOADED;
            row.flags = N3MOD_F_MANIFEST;  // somebody else's
            CHECK(listed() == 0);
            DeleteFileW(log.c_str());
            RemoveDirectoryW(at.c_str());
        }
        mod(L"Nioh3BossRush.dll", "BossRush", 36);
        mod(L"Nioh3CamKiProbe.dll", "CamKiProbe", 40);
        // every log present and long: the v1.8.77 body had 330 events -> HTTP 400
        const wchar_t* logs[] = {L"Nioh3BossRush.log", L"Nioh3CamKiProbe.log", L"Nioh3EngineFix.log"};
        for (const wchar_t* n : logs) {
            std::string t;
            for (int i = 0; i < 500; ++i) t += "[00:03:00.000] FIGHT line " + std::to_string(i) + "\n";
            HANDLE g = CreateFileW((std::wstring(dir) + n).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(g, t.data(), (DWORD)t.size(), &w, nullptr);
            CloseHandle(g);
        }
        // 2.0.28: the loaded modules' own logs (Nioh3<Mod>.log) beside their DLL or in the game root, tools included: the newest 5, 6 lines
        // each, newest log first, before the mods that ask for more. Six real ones + decoys that never count: .old.log, roster Training,
        // -prev, somebody else's mod (loaded, newest log of all) and a mod of ours that is not loaded.
        struct SideFix { const wchar_t* sub; const wchar_t* name; const char* mod; int age; };  // age: minutes older than now
        const SideFix side[] = {{L"Mods\\StyleMeter\\", L"Nioh3StyleMeter.log", "StyleMeter", 1},       {L"Mods\\Weather\\", L"Nioh3Weather.log", "Weather", 2},
                                {L"Mods\\Jumpscare\\", L"Nioh3Jumpscare.log", "Jumpscare", 3}, {L"Mods\\Tools\\Combat\\", L"Nioh3Combat.log", "Combat", 4},
                                {L"Performance\\Streaming\\", L"Nioh3Streaming.log", "Streaming", 5}, {L"Mods\\DpsMeter\\", L"Nioh3DpsMeter.log", "DpsMeter", 6},
                                {L"Mods\\Weather\\", L"Nioh3Weather.old.log", "decoy", 0},  {L"Mods\\Training\\", L"Nioh3Training.log", "decoy", 0},
                                {L"", L"Nioh3StyleMeter-prev.log", "decoy", 0}, {L"Mods\\FancyHud\\", L"Nioh3FancyHud.log", "decoy", 0},
                                {L"Mods\\EnemyAI\\", L"Nioh3EnemyAI.log", "decoy", 0}};
        const wchar_t* sideDirs[] = {L"Mods\\", L"Mods\\Weather\\", L"Mods\\Jumpscare\\", L"Mods\\Training\\", L"Mods\\StyleMeter\\", L"Mods\\DpsMeter\\",
                                     L"Mods\\FancyHud\\", L"Mods\\EnemyAI\\", L"Mods\\Tools\\", L"Mods\\Tools\\Combat\\", L"Performance\\", L"Performance\\Streaming\\"};
        const wchar_t* sideDlls[] = {L"Mods\\Weather\\Nioh3Weather.dll", L"Mods\\Jumpscare\\Nioh3Jumpscare.dll", L"Mods\\StyleMeter\\Nioh3StyleMeter.dll",
                                     L"Mods\\DpsMeter\\Nioh3DpsMeter.dll", L"Mods\\FancyHud\\Nioh3FancyHud.dll", L"Mods\\Tools\\Combat\\Nioh3Combat.dll",
                                     L"Performance\\Streaming\\Nioh3Streaming.dll"};
        for (const wchar_t* d : sideDirs) CreateDirectoryW((std::wstring(dir) + d).c_str(), nullptr);
        std::vector<HMODULE> loadedDlls;
        for (const wchar_t* d : sideDlls) {
            CHECK(CopyFileW(stub, (std::wstring(dir) + d).c_str(), FALSE));
            const std::wstring stem = std::wstring(wcsrchr(d, L'\\') + 1);
            std::string name;
            for (wchar_t c : stem.substr(5, stem.size() - 9)) name += (char)c;
            N3ModuleInfo& m = mod(d, name.c_str(), 0);
            if (name == "FancyHud") m.flags = N3MOD_F_MANIFEST;
            loadedDlls.push_back(LoadLibraryW((std::wstring(dir) + d).c_str()));
            CHECK(loadedDlls.back() != nullptr);
        }
        FILETIME nowFt;
        GetSystemTimeAsFileTime(&nowFt);
        const unsigned long long now64 = ((unsigned long long)nowFt.dwHighDateTime << 32) | nowFt.dwLowDateTime;
        for (const SideFix& sf : side) {
            std::string t;
            for (int i = 0; i < 20; ++i) t += std::string("[00:04:00.000] SIDE ") + sf.mod + " line " + std::to_string(i) + "\n";
            HANDLE g = CreateFileW((std::wstring(dir) + sf.sub + sf.name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            WriteFile(g, t.data(), (DWORD)t.size(), &w, nullptr);
            const unsigned long long t64 = now64 - (unsigned long long)sf.age * 60ULL * 10000000ULL;  // decoys: newest of all
            FILETIME ft{(DWORD)t64, (DWORD)(t64 >> 32)};
            SetFileTime(g, nullptr, nullptr, &ft);
            CloseHandle(g);
        }
        wcscpy_s(g_sideRoot, dir);
        std::vector<std::string> all = CollectEvents();
        // 5x6 side + 30 Training + 36 BossRush + 40 CamKiProbe (#123844 camera lines) + 70 EngineFix = 206 -> EngineFix, which asks for the most, gives 6
        CHECK(all.size() == 200);
        CHECK(all.size() == 200 && all.front().find("\"mod\":\"StyleMeter\"") != std::string::npos && all.front().find("SIDE StyleMeter line 14") != std::string::npos);
        int efN = 0, sideN = 0, decoyN = 0, oldestN = 0;
        for (const std::string& e : all) {
            efN += e.find("\"mod\":\"EngineFix\"") != std::string::npos;
            sideN += e.find("SIDE ") != std::string::npos;
            decoyN += e.find("SIDE decoy") != std::string::npos;
            oldestN += e.find("DpsMeter") != std::string::npos;
        }
        CHECK(efN == 64 && sideN == 30 && decoyN == 0 && oldestN == 0);
        CHECK(all.size() == 200 && all.back().find("\"mod\":\"EngineFix\"") != std::string::npos && all.back().find("FIGHT line 499") != std::string::npos);
        if (all.size() == 200) {  // the side block comes first, newest log first, each log's last 6 lines in order
            const char* order[] = {"StyleMeter", "Weather", "Jumpscare", "Combat", "Streaming"};
            for (int k = 0; k < 5; ++k)
                for (int i = 0; i < 6; ++i) {
                    const std::string& e = all[k * 6 + i];
                    CHECK(e.find(std::string("\"mod\":\"") + order[k] + "\"") != std::string::npos &&
                          e.find(std::string("SIDE ") + order[k] + " line " + std::to_string(14 + i)) != std::string::npos);
                }
            CHECK(all[200 - 64 - 1].find("\"mod\":\"CamKiProbe\"") != std::string::npos);
        }
        g_sideRoot[0] = 0;
        for (HMODULE h : loadedDlls) FreeLibrary(h);
        for (const wchar_t* d : sideDlls) DeleteFileW((std::wstring(dir) + d).c_str());
        for (const SideFix& sf : side) DeleteFileW((std::wstring(dir) + sf.sub + sf.name).c_str());
        for (int i = (int)(sizeof sideDirs / sizeof sideDirs[0]) - 1; i >= 0; --i) RemoveDirectoryW((std::wstring(dir) + sideDirs[i]).c_str());
        std::string evAll;
        for (size_t i = 0; i < all.size(); ++i) evAll += (i ? "," : "") + all[i];
        std::string snapBig = WithKeyLines(std::string(230 * 1024, 's') + "\r\n-- mod settings (x) --\r\n");
        const std::string kbody = BuildBody("0123456789abcdef0123456789abcdef", "1.8.78", "keyboard", "ki report", Scrub(snapBig), evAll,
                                           (int)all.size(), "", 0, 256 * 1024, "");
        CHECK(!kbody.empty() && kbody.size() <= 256 * 1024);
        HANDLE b = CreateFileW(L"report_body_174910.json", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);  // run_*.py validates it
        WriteFile(b, kbody.data(), (DWORD)kbody.size(), &w, nullptr);
        CloseHandle(b);
        // The 120-cap install lines and AILOG come from the log of whichever module writes them, however many newer side logs there are.
        {
            const std::wstring perf = std::wstring(dir) + L"Performance\\", fpd = perf + L"FramePacing\\";
            CreateDirectoryW(perf.c_str(), nullptr);
            CreateDirectoryW(fpd.c_str(), nullptr);
            CHECK(CopyFileW(stub, (fpd + L"Nioh3FramePacing.dll").c_str(), FALSE));
            mod(L"Performance\\FramePacing\\Nioh3FramePacing.dll", "FramePacing", 0);
            HMODULE fpDll = LoadLibraryW((fpd + L"Nioh3FramePacing.dll").c_str());
            CHECK(fpDll != nullptr);
            auto put = [&](const std::wstring& p, const std::string& t, int ageMin) {
                HANDLE g = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
                WriteFile(g, t.data(), (DWORD)t.size(), &w, nullptr);
                const unsigned long long t64 = now64 - (unsigned long long)ageMin * 60ULL * 10000000ULL;
                const FILETIME ft{(DWORD)t64, (DWORD)(t64 >> 32)};
                SetFileTime(g, nullptr, nullptr, &ft);
                CloseHandle(g);
            };
            put(fpd + L"Nioh3FramePacing.log", "[00:00:03.000] [framepacing][info][fps] AITIMER120: installed\n"
                                               "[20:32:00.000] [framepacing][info][fps] AILOG beat chr 7\n", 60);
            put(std::wstring(dir) + L"Nioh3EngineFix.log", "[20:32:00.000] AIOTHER beat engine copy\n", 0);
            for (int i = 0; i < 10; ++i) {
                put(std::wstring(dir) + L"Nioh3Newer" + std::to_wstring(i) + L".log", "[0] x\n", 1);
                mod((L"Nioh3Newer" + std::to_wstring(i) + L".dll").c_str(), "Newer", 0);
            }
            wcscpy_s(g_sideRoot, dir);
            SYSTEMTIME at{};
            at.wHour = 20; at.wMinute = 32; at.wSecond = 30;
            const std::string r = WithAiLines(WithKeyLines("head\r\n-- mod settings (x) --\r\n"), at, 0);
            CHECK(r.find("  [FramePacing] [00:00:03.000] [framepacing][info][fps] AITIMER120: installed") != std::string::npos);
            CHECK(r.find("-- AI decision lines (AILOG") != std::string::npos && r.find("AILOG beat chr 7") != std::string::npos);
            CHECK(r.find("engine copy") == std::string::npos);
            DeleteFileW((fpd + L"Nioh3FramePacing.log").c_str());  // Frame Pacing off: no AI section, nothing else changes
            CHECK(WithAiLines("head", at, 0) == "head");
            g_sideRoot[0] = 0;
            for (int i = 0; i < 10; ++i) DeleteFileW((std::wstring(dir) + L"Nioh3Newer" + std::to_wstring(i) + L".log").c_str());
            FreeLibrary(fpDll);
            DeleteFileW((fpd + L"Nioh3FramePacing.dll").c_str());
            RemoveDirectoryW(fpd.c_str());
            RemoveDirectoryW(perf.c_str());
        }
        for (const wchar_t* n : logs) DeleteFileW((std::wstring(dir) + n).c_str());
        DeleteFileW((std::wstring(dir) + L"Nioh3Training.log").c_str());
        RemoveDirectoryW(dir);
        wcscpy_s(g_dir, saved);
    }
    {   // the player log takes the room that is left, so the settings at the end of the snapshot are not cut off
        CHECK(PlayerLogRoom(60 * 1024, 60 * 1024) == kPlayerLogCap && PlayerLogRoom(250 * 1024, 90 * 1024) == kPlayerLogMin);
        const size_t room = PlayerLogRoom(120 * 1024, 90 * 1024);
        CHECK(room > kPlayerLogMin && room < 38 * 1024);
        std::string co, ver;  // the version resource of a loaded module
        side_logs::VersionResource(GetModuleHandleW(L"kernel32.dll"), co, ver);
        CHECK(co == "Microsoft Corporation" && ver.size() > 6);
        // half of a private word at the 300-character cut is not left behind
        SetScrubNamesForTest("Jane Doe", "JANES-PC", "C:\\Users\\Jane Doe");
        CHECK(ScrubAndCut(std::string(290, 'x') + " jane.doe@example.com", 300).find("jane") == std::string::npos);
    }
    printf("ALL PASSED: reportsend\n");
    return 0;
}
