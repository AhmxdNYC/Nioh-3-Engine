// Offline check of the automatic crash upload (crashupload.cpp). No game.
// usage: crashupload_test <ini> record   -> fake access violation -> one pending record, scrubbed, printed path
//        crashupload_test <ini> send     -> SendPendingNow; prints "sent N pending M"
//        crashupload_test <ini> game <dll>... -> loads the DLLs (below this program's folder, Engine Fix's first) and records one crash
// The ini must set [Report] ShareData = 1 (opt-in; 0 = no record, no send). The ini should point [Report] CrashUrl at a local `py api/crash.py 8792` and set CrashSendDelayMs = 600000.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/crashupload.h"
#include "fake_modules.h"
#include "../src/roster.h"
#include "../src/sections.h"
#include "../src/scrub.h"
// crashupload.cpp reads module versions from the report ctx keys through crashreport::ReportCtxVersion (2.0.28 layers audit);
// crashreport.cpp is not linked here: no fresh ctx value = an empty version, as with no Core ctx publisher.
namespace crashreport {
bool ReportCtxVersion(const char*, bool, char* out, size_t cap) { if (out && cap) out[0] = 0; return false; }
}

static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; fprintf(stderr, "FAIL: %s\n", #x); } } while (0)

// The account name as a whole word: an account called "User" is in every "Users" and "<user>".
static bool HasName(const std::string& t, const char* name) {
    const size_t n = strlen(name);
    auto part = [](char c) { return c == '_' || (unsigned char)c >= 0x80 || isalnum((unsigned char)c); };
    for (size_t p = t.find(name); p != std::string::npos; p = t.find(name, p + 1)) {
        const char a = p ? t[p - 1] : ' ', b = p + n < t.size() ? t[p + n] : ' ';
        const bool esc = p > 1 && t[p - 2] == '\\' && strchr("rnt", a);  // a JSON line end is no letter of a name
        if ((part(a) && !esc) || part(b) || (a == '<' && b == '>')) continue;
        fprintf(stderr, "name at %zu: %s\n", p, t.substr(p > 60 ? p - 60 : 0, 160).c_str());
        return true;
    }
    return false;
}

static EXCEPTION_RECORD g_er;
static CONTEXT g_ctx;
static int Capture(EXCEPTION_POINTERS* ep) {
    g_er = *ep->ExceptionRecord;
    g_ctx = *ep->ContextRecord;
    return EXCEPTION_EXECUTE_HANDLER;
}
static void __declspec(noinline) Fault() {
    __try {
        *(volatile int*)nullptr = 1;
    } __except (Capture(GetExceptionInformation())) {
    }
}

static void Dummy(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

// #97638: a fixed perfsnap-shaped snapshot; the record must carry it as "perf" and the site must accept it
static size_t FakePerf(char* out, size_t cap, bool crashPath) {
    const char* j = crashPath ? "{\"window_s\":10.0,\"frames\":601,\"avg_fps\":60.0,\"low1_fps\":55.2,\"bound\":\"gpu\",\"bound_why\":\"test\","
                                "\"gpu\":\"Test GPU\",\"vram_mb\":{\"total\":16304,\"used\":9120,\"budget\":15480},\"parts\":[{\"name\":\"GPU fence wait (GF)\",\"ms\":6.67}]}"
                              : "{}";
    return (size_t)snprintf(out, cap, "%s", j);
}

// #97734: a real-size perf block (~4 KB: 5 threads, parts, settings) inside the 64 KB record, with the training log at its cap
static bool g_bigPerf = false;
static size_t BigPerf(char* out, size_t cap, bool crashPath) {
    if (!crashPath) return (size_t)snprintf(out, cap, "{}");
    std::string j = "{\"window_s\":10.0,\"frames\":601,\"avg_fps\":60.0,\"low1_fps\":55.2,\"bound\":\"cpu\",\"bound_why\":\"game thread 14.2 ms per frame\","
                    "\"gpu\":\"AMD Radeon RX 9070\",\"cpu\":\"AMD Ryzen 7 7800X3D 8-Core Processor\",\"vram_mb\":{\"total\":16304,\"used\":9120,\"budget\":15480},"
                    "\"threads_window_s\":30.0,\"thread_count\":148,\"busiest_thread\":{\"name\":\"Nioh3.exe+0x1a2b30 / present\",\"tid\":4242,\"core_pct\":91.3},\"threads\":[";
    for (int i = 0; i < 5; ++i) {
        char b[160];
        snprintf(b, sizeof b, "%s{\"name\":\"amdxc64.dll+0x%x00 worker thread name padding\",\"tid\":%d,\"core_pct\":%.1f}", i ? "," : "", 0x1a2b + i, 4242 + i, 91.3 - i * 11.1);
        j += b;
    }
    j += "],\"game_settings\":{";
    for (int i = 0; i < 40; ++i) { char b[96]; snprintf(b, sizeof b, "%s\"REN_%02d\":\"%d\"", i ? "," : "", i, i * 7); j += b; }
    j += "},\"parts\":[";
    for (int i = 0; i < 20; ++i) { char b[120]; snprintf(b, sizeof b, "%s{\"name\":\"engine part number %d with a long descriptive name\",\"ms\":%.2f}", i ? "," : "", i, 0.5 + i); j += b; }
    j += "]}";
    return (size_t)snprintf(out, cap, "%s", j.c_str());
}

// Input steps from another module: 200 of them, with a private name in one; the site takes 150.
static uint32_t FakeInput(void* ctx, char* out, uint32_t cap, uint32_t flags) {
    std::string s;
    for (int i = 0; i < 200; ++i) s += (i ? "," : "") + std::string("{\"event\":\"input\",\"fields\":{\"what\":\"b") + std::to_string(i) + (i == 199 ? " 76561198012345678" : "") + "\"}}";
    if (ctx) s = static_cast<const char*>(ctx);
    if (flags != N3RP_WRITE_CRASH) return 0;
    return (uint32_t)snprintf(out, cap, "%s", s.c_str());
}
static void InputSource() {
    static char t[20 * 1024];
    crashupload::SetInputSource(nullptr, nullptr);
    CHECK(crashupload::InputTail(t, sizeof t, 150, true) == 0 && !t[0]);
    crashupload::SetInputSource(&FakeInput, nullptr);
    CHECK(crashupload::InputTail(t, sizeof t, 150, true) == 150 && strstr(t, "\"b50\"") && !strstr(t, "\"b49\"") && strstr(t, "b199 <steamid>"));
    CHECK(crashupload::InputTail(t, 2000, 150, true) > 10 && t[0] == '{' && strstr(t, "b199"));  // too long: the newest whole ones
    CHECK(crashupload::InputTail(t, sizeof t, 150, false) == 0);
    for (const char* bad : {"{\"a\":1}],\"x\":[{", "{\"a\":1},", "{\"a\":1}{}", "text", "{\"a\":\"open", ",{}"}) {
        crashupload::SetInputSource(&FakeInput, const_cast<char*>(bad));
        CHECK(crashupload::InputTail(t, sizeof t, 150, true) == 0 && !t[0]);
    }
    crashupload::SetInputSource([](void*, char*, uint32_t, uint32_t) -> uint32_t { return *(volatile int*)nullptr; }, nullptr);
    CHECK(crashupload::InputTail(t, sizeof t, 150, true) == 0);
    crashupload::SetInputSource(&FakeInput, nullptr);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) { fprintf(stderr, "usage: crashupload_test <ini> record|send\n"); return 2; }
    crashupload::StartInfo si;
    si.log = &Dummy;
    si.iniPath = argv[1];
    static wchar_t ownDir[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, ownDir, MAX_PATH * 2);
    wcsrchr(ownDir, L'\\')[1] = 0;
    si.dir = ownDir;
    sections::Start();
    si.base = (uintptr_t)GetModuleHandleW(nullptr);
    si.modVersion = "test";
    si.testMode = 1;
    if (wcscmp(argv[2], L"game") == 0) {
        for (int i = 3; i < argc; ++i) {
            wchar_t p[MAX_PATH * 2];
            GetModuleFileNameW(nullptr, p, MAX_PATH * 2);
            wcscpy_s(wcsrchr(p, L'\\') + 1, MAX_PATH, argv[i]);
            HMODULE h = LoadLibraryW(p);
            CHECK(h != nullptr);
        }
        fake_modules::AddFromEnv(ownDir);
        crashupload::Start(si);
        for (int w = 0; w < 1000 && !crashupload::InfoReady(); ++w) Sleep(10);
        CHECK(crashupload::InfoReady());
        Fault();
        crashupload::OnCrash("test", &g_er, &g_ctx, nullptr, 0, 0);
        CHECK(crashupload::PendingCount() == 1);
        printf("%s\n", fails ? "FAILED" : "ALL PASSED");
        return fails ? 1 : 0;
    }
    // Fixtures live beside this isolated test executable, never in the game directory.
    wchar_t root[MAX_PATH]; GetModuleFileNameW(nullptr, root, MAX_PATH);
    wchar_t* slash = wcsrchr(root, L'\\'); if (slash) slash[1] = 0;
    auto fixture = [&](const wchar_t* name, const std::string& data) {
        std::wstring path = std::wstring(root) + name;
        FILE* out = _wfopen(path.c_str(), L"wb"); CHECK(out != nullptr);
        if (out) { fwrite(data.data(), 1, data.size(), out); fclose(out); }
    };
    fixture(L"Nioh3Training.ini", "[Summon]\nKiBreakLog=1\nKiBreakNoFinisher=0\nKiBreakActFix=1\nMoveBlock=0x123,0x456\nPrivateName=DO_NOT_UPLOAD\n[Moves.1234]\n0xABCD=0\nRepeatGapMs=500\n[Training]\nBossAggro=1\n");
    fixture(L"Nioh3SoulCores.ini", "[Spirit]\nSoulCoreForms=1\nUserName=DO_NOT_UPLOAD\n");
    fixture(L"Nioh3BossRush.ini", "[Spirit]\nSoulCoreForms=0\n");  // left over from before the split: nobody reads it
    g_bigPerf = wcscmp(argv[2], L"bigperf") == 0;
    const bool stress = wcscmp(argv[2], L"stress") == 0 || g_bigPerf;
    const bool utf16 = wcscmp(argv[2], L"utf16") == 0;
    if (utf16) {
        std::string encoded("\xff\xfe", 2);
        for (char c : std::string("[Spirit]\nSoulCoreForms=1\n")) { encoded += c; encoded += '\0'; }
        fixture(L"Nioh3SoulCores.ini", encoded);
    }
    std::string training;
    for (int i=0; i<25; ++i) training += "[12:00:10.000] EVENT" + std::to_string(i) + " " + std::string(stress ? 1900 : 600, stress ? '\t' : 'z') + " HP=125176/194938 END_EVENT\n";
    fixture(L"Nioh3Training.log", training);
    fixture(L"Nioh3BossRush.log", "[12:00:11.000] RUSH_LINE\n");
    fixture(L"Nioh3CamKiProbe.log", "[12:00:12.000] OLD_CAMKI_LINE\n");
    // a mod our code never names, that shares settings and a log: the site takes neither in the record, so neither may be in it
    fixture(L"Nioh3NewThing.ini", "[Training]\nRepeatGapMs=5\n[Spirit]\nSoulCoreForms=1\n");
    fixture(L"Nioh3NewThing.log", "[12:00:13.000] NEW_LINE\n");
    const bool noTable = wcscmp(argv[2], L"notable") == 0;  // no Core: a record all the same, without our other mods' files
    if (!noTable) {
        constexpr uint32_t kOurs = N3MOD_F_OURS | N3MOD_F_MANIFEST, kIni = kOurs | N3MOD_F_REPORT_INI;
        const std::wstring d = root;
        fake_modules::AddMod(d + L"Nioh3BossRush.dll", kIni, "BossRush", L"Nioh3BossRush.ini", L"Nioh3BossRush.log").log_lines = 25;
        fake_modules::AddMod(d + L"Nioh3SoulCores.dll", kIni, "SoulCores", L"Nioh3SoulCores.ini", L"");
        fake_modules::AddMod(d + L"Nioh3Training.dll", kIni, "Training", L"Nioh3Training.ini", L"Nioh3Training.log").log_lines = 30;
        fake_modules::AddMod(d + L"Nioh3CamKiProbe.dll", kOurs, "CamKi", L"Nioh3CamKiProbe.ini", L"Nioh3CamKiProbe.log", N3MOD_OFF);
        fake_modules::AddMod(d + L"Nioh3NewThing.dll", kIni, "NewThing", L"Nioh3NewThing.ini", L"Nioh3NewThing.log");
    }
    roster::Seed();  // crashreport::Start does this before it starts the uploader
    crashupload::Start(si);
    crashupload::SetPerfJson(g_bigPerf ? &BigPerf : &FakePerf);
    if (wcscmp(argv[2], L"send") == 0) {  // also the opt-out check (no ShareData: nothing sent, no id)
        const int sent = crashupload::SendPendingNow();
        printf("sent %d pending %d\n", sent, crashupload::PendingCount());
        return 0;
    }
    if (wcscmp(argv[2], L"busy") == 0) {  // a crash while an old record is on its way: one sender at a time, both arrive whole
        HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD { return (DWORD)crashupload::SendPendingNow(); }, nullptr, 0, nullptr);
        const std::wstring inside = std::wstring(root) + L"inside";  // the test's server is reading the old one
        for (int w = 0; w < 1000 && GetFileAttributesW(inside.c_str()) == INVALID_FILE_ATTRIBUTES; ++w) Sleep(10);
        CHECK(GetFileAttributesW(inside.c_str()) != INVALID_FILE_ATTRIBUTES);
        Fault();
        crashupload::OnCrash("test", &g_er, &g_ctx, nullptr, 0, 5000);
        WaitForSingleObject(t, 30000);
        crashupload::SendPendingNow();
        CHECK(crashupload::PendingCount() == 0);
        printf("%s\n", fails ? "FAILED" : "ALL PASSED");
        return fails ? 1 : 0;
    }
    CHECK(strlen(crashupload::InstallId()) == 32);
    InputSource();
    for (int w = 0; w < 1000 && !crashupload::InfoReady(); ++w) Sleep(10);  // info thread (os / game / mods)
    CHECK(crashupload::InfoReady());
    CHECK(LoadLibraryW(L"gameoverlayrenderer64.dll") != nullptr);
    CHECK(LoadLibraryW(L"System32\\excluded-system.dll") != nullptr);
    CHECK(LoadLibraryW(L"WinSxS\\excluded-sxs.dll") != nullptr);
    // DLLs loaded after the info snapshot must appear; enough to exercise truncation.
    for (int i = 0; i < 70; ++i) {
        wchar_t dll[64];
        swprintf(dll, 64, L"inventory-%02d.dll", i);
        CHECK(LoadLibraryW(dll) != nullptr);
    }
    char prof[300] = {}, user[100] = {}, pc[100] = {};
    GetEnvironmentVariableA("USERPROFILE", prof, sizeof prof);
    GetEnvironmentVariableA("USERNAME", user, sizeof user);
    GetEnvironmentVariableA("COMPUTERNAME", pc, sizeof pc);
    char l1[600], l2[200], l3[200], l4[200], l5[400];
    snprintf(l1, sizeof l1, "[12:00:00.000] loaded %s\\AppData\\Local\\KoeiTecmo\\NIOH3\\save", prof);
    snprintf(l2, sizeof l2, "[12:00:20.000] user %s on %s steam 76561198012345678", user, pc);
    snprintf(l3, sizeof l3, "[12:00:20.500] other path D:\\Users\\Someone Else\\x.txt and /home/deck/.steam");
    snprintf(l4, sizeof l4, "[12:00:21.000] quote \" backslash \\ tab \t bad utf8 \xff\xfe end");
    snprintf(l5, sizeof l5, "[12:00:21.500] a library on another drive Z:\\run\\media\\kimlee\\SSD\\x %s /run/media/kimlee/SSD/%s", std::string(125, 'x').c_str(), std::string(100, 'y').c_str());
    const crashupload::RingLine ring[6] = {{"A", ""}, {"EngineFix", l1}, {"Reports", l2}, {nullptr, l3}, {"EngineFix", l4}, {"EngineFix", l5}};
    const bool nameLeft = wcscmp(argv[2], L"nameleft") == 0;  // the scrubber forgets the account name: the check below must see that
    if (nameLeft) {
        scrub::Table& mine = scrub::Mine();
        int kept = 0;
        for (int i = 0; i < mine.n; ++i)
            if (mine.e[i].kind != scrub::kUser) mine.e[kept++] = mine.e[i];
        CHECK(kept && kept < mine.n);
        mine.n = kept;
    }
    const int before = crashupload::PendingCount();
    Fault();
    CHECK(g_er.ExceptionCode == 0xC0000005);
    g_ctx.Rdx = 0x123456789abcdef0ull;
    static unsigned long long known[12] = {0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0xc0ffee, 0x8888,
        0x73726573555c3a43ull /* "C:\Users" */, 0x0065006d0061004eull /* UTF-16 "Name" */, 0xbbbb, 0xcccc};  // #98728: text -> txt
    g_ctx.Rbx = (DWORD64)(uintptr_t)known;  // #72: readable pointer register -> "MEM rbx" line with its 12 qwords
    g_ctx.Rsi = 0x10;                       // not a pointer: skipped
    const bool nullContext = wcscmp(argv[2], L"null") == 0;
    const bool badStack = wcscmp(argv[2], L"badstack") == 0;
    if (badStack) { g_ctx.Rip = 0; g_ctx.Rsp = 1; }
    // text on the stack and in a register: names and folders in ASCII, UTF-8 and UTF-16 (made up), then a number and an address
    alignas(16) static char text[128];
    if (utf16) {
        memcpy(text, "C:\\Users\\Kim Lee", 16);
        memcpy(text + 16, "\xd0\x98\xd0\xb2\xd0\xb0\xd0\xbd", 8);
        memcpy(text + 24, L"\x0418\x0432\x0430\x043d \x041f\x0435", 16);
        const unsigned long long rest[2] = {0x2a, (unsigned long long)(uintptr_t)&g_ctx};
        memcpy(text + 40, rest, 16);
        g_ctx.Rsp = (DWORD64)(uintptr_t)text;
        memcpy(&g_ctx.Rcx, text, 8);
    }
    const char* const facts[] = {"start_step: step 6 of 9 failed", "alloc_fail: CreateHeap 700.0 MB"};
    crashupload::SetFacts(facts, 2);
    crashupload::OnCrash("unhandled exception 0xC0000005 ACCESS_VIOLATION", &g_er, nullContext ? nullptr : &g_ctx, ring, 6, 0);
    CHECK(crashupload::PendingCount() == before + 1);
    // newest record
    wchar_t pat[MAX_PATH * 2];
    swprintf(pat, MAX_PATH * 2, L"%scrash-*.json", crashupload::PendingDir());
    WIN32_FIND_DATAW fd;
    std::wstring newest;
    FILETIME best{};
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { if (CompareFileTime(&fd.ftLastWriteTime, &best) >= 0) { best = fd.ftLastWriteTime; newest = fd.cFileName; } } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::wstring full = std::wstring(crashupload::PendingDir()) + newest;
    FILE* f = _wfopen(full.c_str(), L"rb");
    std::string t;
    if (f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n); fclose(f); }
    printf("record %ls (%zu bytes)\n", full.c_str(), t.size());
    if (nameLeft) {
        CHECK(DeleteFileW(full.c_str()));
        CHECK(strlen(user) < 3 || HasName(t, user));
        printf("%s\n", fails ? "FAILED" : "ALL PASSED");
        return fails ? 1 : 0;
    }
    for (const char* need : {"\"event\":\"crash\"", "\"code\":\"0xC0000005\"", "\"module\":\"crashupload_test.exe\"", "ACCESS_VIOLATION",
                             "\"access\":\"write 0x0\"", "\"mods\":[", "\"os\":\"", "\"test\":1", "Users\\\\<user>\\\\AppData", "<steamid>", "<pc>",
                             "other path D:\\\\Users\\\\<user>\\\\x.txt", "and /home/<user>/.steam", "Z:\\\\run\\\\media\\\\<user>\\\\SSD", "\\\"", "\\u0009","bad utf8 ?? end"})
        if (!stress && t.find(need) == std::string::npos) { ++fails; fprintf(stderr, "missing: %s\n", need); }
    CHECK(t.find("/home/deck") == std::string::npos);
    CHECK(t.find("kimlee") == std::string::npos);
    CHECK(t.find("Someone Else") == std::string::npos);
    CHECK(t.find("76561198012345678") == std::string::npos);
    if (strlen(user) >= 3) CHECK(!HasName(t, user));
    if (strlen(pc) >= 3) CHECK(t.find(pc) == std::string::npos);
    CHECK(t.find("DO_NOT_UPLOAD") == std::string::npos);
    CHECK((t.find("HP=125176/194938 END_EVENT") != std::string::npos) == !noTable);
    CHECK(t.find("OLD_CAMKI_LINE") == std::string::npos);  // switched off: its log is from another day

    if (!stress) CHECK((t.find("EVENT5 ") != std::string::npos) == !noTable);
    CHECK((t.find("SoulCoreForms") != std::string::npos) == !noTable);
    CHECK((t.find("MoveBlock") != std::string::npos) == !noTable);
    CHECK((t.find("0xABCD") != std::string::npos) == !noTable);
    CHECK(t.find("start_step: step 6 of 9 failed") != std::string::npos && t.find("alloc_fail: CreateHeap 700.0 MB") != std::string::npos);
    CHECK(t.find("MEM fault 0x0: free") != std::string::npos);  // #72: fault region state
    if (!nullContext && !stress) CHECK(t.find("MEM rbx+30: c0ffee 8888 txt txt bbbb cccc") != std::string::npos);
    CHECK(t.find("MEM rsi") == std::string::npos);
    if (nullContext) CHECK(t.find("\"registers\":null") != std::string::npos);
    else CHECK(t.find("0x123456789abcdef0") != std::string::npos);
    if (badStack) CHECK(t.find("\"stack_top\":[null,null") != std::string::npos);
    CHECK(t.size() <= 64 * 1024);
    printf("%s\n", fails ? "FAILED" : "ALL PASSED");
    return fails ? 1 : 0;
}
