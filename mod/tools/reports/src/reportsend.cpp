// reportsend.cpp - player report upload for the menu Report box. See reportsend.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "reportsend.h"
#include "crashupload.h"
#include "../../../shared/send_gate.h"
#include "../../../shared/pattern_skip.h"  // #159253
#include "../../../common/logprev_calc.h"  // #292: previous session section header
#include "roster.h"  // where each of our mods keeps its log
#include "side_logs_scan.h"  // the modules of this install and the logs of ours
#include "scrub.h"
#ifndef REPORTSEND_NO_CRASHREPORT
#include "crashreport.h"
#endif

namespace reportsend {
namespace {

constexpr size_t kBodyCap = 256 * 1024;  // site cap (api/report.py MAX_BODY)
constexpr size_t kTextCap = 1000;
constexpr int kInputCap = 400;  // of the site
// site/feedback-api/report_api.py MAX_EVENTS / MAX_SNAPSHOT: one over = HTTP 400 "events must be a list of at most 200
// objects" (v1.8.77, d28e4466 added 90 key-line events on top of the 240 tail lines).
constexpr size_t kMaxEvents = 200;
constexpr size_t kSnapshotCap = 220 * 1024 - 64;

void (*g_log)(const char*, ...) = nullptr;
#define RLOG(...)                                 \
    do {                                          \
        if (g_log) g_log("REPORT: " __VA_ARGS__); \
    } while (0)

wchar_t g_dir[MAX_PATH * 2];       // engine root, trailing backslash
wchar_t g_url[512];                // POST target
char g_urlA[512];
wchar_t g_bypass[128];
char g_id[40];
char g_ver[32];
bool g_started = false;

SRWLOCK g_lock = SRWLOCK_INIT;     // status
std::atomic<int> g_state{0};
char g_status[300] = "";

void SetStatus(State s, const char* fmt, ...) {
    AcquireSRWLockExclusive(&g_lock);
    va_list a;
    va_start(a, fmt);
    vsnprintf(g_status, sizeof g_status, fmt, a);
    va_end(a);
    g_state = (int)s;
    ReleaseSRWLockExclusive(&g_lock);
}

std::string Utf8(const wchar_t* w) {
    if (!w || !*w) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const char* u) {
    wchar_t w[MAX_PATH * 2] = {};
    return MultiByteToWideChar(CP_UTF8, 0, u, -1, w, MAX_PATH * 2) > 0 ? w : L"";
}

bool ReadAll(const wchar_t* path, std::string& out, size_t cap) {
    out.clear();
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    if (sz.QuadPart > (LONGLONG)cap) {  // keep the tail
        LARGE_INTEGER off;
        off.QuadPart = sz.QuadPart - (LONGLONG)cap;
        SetFilePointerEx(h, off, nullptr, FILE_BEGIN);
    }
    out.resize((size_t)std::min<LONGLONG>(sz.QuadPart, (LONGLONG)cap));
    DWORD got = 0;
    BOOL ok = out.empty() || ReadFile(h, &out[0], (DWORD)out.size(), &got, nullptr);
    CloseHandle(h);
    out.resize(got);
    return ok != FALSE;
}

// ReadAll keeps the end of a file that is longer than cap. Its first line then has no beginning ("edia\\Jane\\..."), and the scrub needs
// that to know a folder.
void DropCutLine(std::string& s, size_t cap) {
    if (s.size() < cap) return;
    const size_t nl = s.find('\n');
    s.erase(0, nl == std::string::npos ? s.size() : nl + 1);
}

// the Report box attaches the file a module names for reports (ReportFile= in its manifest; the Player Log tool's
// Nioh3PlayerLog.txt), so a hold or slow-motion report carries the PAD / ACT / CLK timeline without the player sending it by hand.
// Newest kPlayerLogCap bytes (whole lines), placed before the settings sections: the 256 KB body trim cuts the snapshot's END (module
// lists) first, so it survives a large snapshot. No file (never switched on) = snapshot unchanged.
constexpr size_t kPlayerLogCap = 64 * 1024, kPlayerLogMin = 8 * 1024;
std::string AttachPlayerLog(const std::string& snapshot, std::string log, bool cutFront, const char* fileTime, const std::string& title,
                            const std::string& file) {
    if (log.empty()) return snapshot;
    if (cutFront) {  // the window starts mid-line: drop that partial line
        const size_t nl = log.find('\n');
        log.erase(0, nl == std::string::npos ? log.size() : nl + 1);
        if (log.empty()) return snapshot;
    }
    std::string sec = "\r\n-- " + title + " (" + file + ", " + (cutFront ? "newest " : "") + std::to_string(log.size()) + " bytes, file written " +
                      (fileTime && fileTime[0] ? fileTime : "?") + ") --\r\n" + log;
    if (sec.back() != '\n') sec += "\r\n";
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
std::string WithPlayerLog(const std::string& snapshot, const std::wstring& path, const std::string& title, size_t cap = kPlayerLogCap) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return snapshot;
    const unsigned long long size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    std::string log;
    if (!ReadAll(path.c_str(), log, cap)) return snapshot;
    char when[40] = {};
    FILETIME lf{};
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lf) && FileTimeToSystemTime(&lf, &st))
        snprintf(when, sizeof when, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return AttachPlayerLog(snapshot, log, size > cap, when, title, Utf8(roster::NameOf(path.c_str())));
}
// How much player log fits beside the rest of the body (raw sizes of the already escaped parts): the site takes 256 KB, and the trim
// would cut the settings off the end of the snapshot first.
size_t PlayerLogRoom(size_t snapshotJson, size_t otherJson) {
    const size_t used = snapshotJson + otherJson + 8 * 1024;
    const size_t room = used < kBodyCap ? (kBodyCap - used) / 16 * 15 : 0;  // 1/16 for escaped line ends
    return room > kPlayerLogCap ? kPlayerLogCap : room < kPlayerLogMin ? kPlayerLogMin : room;
}

}  // namespace

std::string AttachPatternSkips(const std::string& snapshot, const std::string& lines) {
    if (lines.empty()) return snapshot;
    std::string sec = "-- skipped features (pattern not found on this game build) --\r\n" + lines;
    if (sec.back() != '\n') sec += "\r\n";
    return sec + "\r\n" + snapshot;
}

std::string ReadPatternSkips(const std::vector<std::wstring>& dirs, unsigned long pid) {
    std::vector<std::pair<std::wstring, std::wstring>> files;  // name, path: sorted by name, one folder listed twice reads once
    for (const std::wstring& dir : dirs) {
        WIN32_FIND_DATAW fd{};
        HANDLE f = FindFirstFileW((dir + L"*.skipped.txt").c_str(), &fd);
        if (f == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && module_table::OurSkipFile(fd.cFileName)) files.emplace_back(fd.cFileName, dir + fd.cFileName);
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end(),
                            [](const auto& a, const auto& b) { return _wcsicmp(a.second.c_str(), b.second.c_str()) == 0; }),
                files.end());
    // #159466: every mod's named feature lines first, then the unnamed game-address lines, so a full buffer drops addresses only
    static char buf[32 * 1024];
    buf[0] = 0;
    std::vector<std::string> texts;
    for (const auto& n : files) {
        std::string text;
        if (ReadAll(n.second.c_str(), text, 32 * 1024)) texts.push_back(std::move(text));
    }
    for (int kind : {PSKIP_NAMED, PSKIP_ADDR})
        for (const std::string& text : texts) PSkip_TakeLines(text.c_str(), pid, buf, sizeof buf, kind);
    return buf;
}

namespace {

bool WriteAll(const wchar_t* path, const std::string& data, bool append) {
    HANDLE h = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, nullptr, append ? OPEN_ALWAYS : CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    BOOL ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &put, nullptr);
    CloseHandle(h);
    return ok && put == data.size();
}

// Crash and typed reports share the same ini-backed identity, including a
// read-only ini's in-memory fallback. Never generate a second ID/file here.
void LoadInstallId(const wchar_t* ini) {
    snprintf(g_id, sizeof g_id, "%s", crashupload::EnsureInstallId(ini));
}

std::string Lower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// ---- tails of the mod logs ------------------------------------------------------------------------------------------------
// GH #293: the log of each of our mods is read where that mod writes it, as Core's table says (its own folder, or the engine root).
wchar_t g_sideRoot[MAX_PATH * 2];  // tests only: this folder instead of the game folder
// Scrub first: half of a name, a mail address or a Steam id at the cut would not be recognised any more.
std::string ScrubAndCut(const std::string& ln, size_t n) {
    std::string s = Scrub(ln);
    if (s.size() > n) s.resize(n);
    return s;
}
// The newest maxLines lines of a log, oldest first, each cut to 300 characters.
size_t TagAt(const std::string& ln);
// tag: only the lines "[time] [mod][level][area] <tag>: text" (a log that several modules write), null = all.
std::vector<std::string> LastLines(const std::wstring& path, int maxLines, const char* tag = nullptr) {
    std::string data;
    std::vector<std::string> lines;
    const size_t cap = tag ? 1024 * 1024 : 64 * 1024;
    if (!ReadAll(path.c_str(), data, cap)) return lines;
    DropCutLine(data, cap);
    const std::string want = tag ? std::string(tag) + ":" : std::string();
    size_t start = 0;
    while (start < data.size()) {
        size_t e = data.find('\n', start);
        if (e == std::string::npos) e = data.size();
        std::string ln = data.substr(start, e - start);
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        const size_t at = tag ? TagAt(ln) : 0;
        if (!ln.empty() && (!tag || (at != std::string::npos && ln.compare(at, want.size(), want) == 0))) lines.push_back(std::move(ln));
        start = e + 1;
    }
    if (lines.size() > (size_t)maxLines) lines.erase(lines.begin(), lines.end() - maxLines);
    for (std::string& ln : lines) ln = ScrubAndCut(ln, 300);
    return lines;
}
void TailLinesAt(const std::wstring& path, const char* mod, int maxLines, std::vector<std::string>& out) {
    for (const std::string& ln : LastLines(path, maxLines))
        out.push_back(std::string("{\"mod\":") + JsonString(mod) + ",\"event\":\"log\",\"fields\":{\"line\":" + JsonString(ln) + "}}");
}

// report #199: the 40/80-line tails above are all spam (ACTLOG / HOLDPRESS / InvLog), so a Ki or Dark Realm
// report carried no TOKOYAMI / KIBREAK line and no FULLRATE120 / AISTEPREAL install line. Key lines: the lines whose tag
// (first word after the "[time] " stamp) is a boss-Ki / Dark Realm / 120-cap timer tag, from the log's first 256 KB
// (install lines, max 16) and its newest 4 MB (newest maxLines). They go in the snapshot text as one "-- key log lines --"
// section (before the settings sections, like the player log), not as events: events are capped at 200 by the site (#174910).
const char* const kKeyTags[] = {"TOKOYAMI", "KIBREAK", "KIBRK", "KISTART", "KIFINISHER", "FIGHT", "FULLRATE120:", "AISTEPREAL:",
                                "AITIMER120:", "AICLOCK120:", "AILOG:", "PJ:", "GROUPTHINK120:", "GROUPTIMER120:", "TokoyamiLog",
                                "POOLOPT:", "DXB:", "DXB", "GPUUP:", "RB:", "WF:", "J2:", "NS:", "PFG:",
                                "MLM:", "TSQ:", "TSM:", "UTM:", "SFA:", "SFB:", "LRL:", "OPF:", "OBJN:", "VFX:", "STALL:",
                                // GH #293: Boss Rematch soul core forms - each use, the player hide / restore, the menu switch
                                "SoulCoreUse", "SoulCoreForms:", "SoulCoreForms=0", "SoulCoreForms=1", "FormHide", "FormHide=3",
                                "FormHide=4", "FormHideUntilEnd",
                                // GH #298: the incomplete-install check (old-updater root .asi install)
                                "INSTALL:",
                                // #299: FileLinger open-file slot counters (open / cap / peak, closes, valve)
                                "FileLinger:"};
// 2.0.28 log tags: "[mod][level][area] " after the stamp (mod/common/n3logtag.h) - two or more adjacent "[..]" groups (no
// space inside, <= 24 chars each) and a space; a single "[x] " group is message text and stays. Returns where the message
// starts (a when there are no tag groups).
size_t SkipLogTags(const std::string& ln, size_t a) {
    size_t p = a;
    int groups = 0;
    while (p < ln.size() && ln[p] == '[') {
        size_t q = p + 1;
        while (q < ln.size() && q - p <= 25 && ln[q] != ']' && ln[q] != ' ' && ln[q] != '[') ++q;
        if (q >= ln.size() || ln[q] != ']' || q == p + 1) break;
        p = q + 1;
        ++groups;
    }
    if (groups < 2 || p >= ln.size() || ln[p] != ' ') return a;
    return p + 1;
}
// "[time] " stamp (and the "[mod][level][area] " tags after it) skipped: where the tag starts, npos = no stamp end
size_t TagAt(const std::string& ln) {
    if (ln.empty() || ln[0] != '[') return 0;
    const size_t a = ln.find("] ");
    return a == std::string::npos ? std::string::npos : SkipLogTags(ln, a + 2);
}
bool IsKeyLine(const std::string& ln) {
    const size_t a = TagAt(ln);
    if (a == std::string::npos) return false;
    for (const char* t : kKeyTags) {
        const size_t n = strlen(t);
        if (ln.compare(a, n, t) == 0 && (a + n == ln.size() || ln[a + n] == ' ' || t[n - 1] == ':')) return true;
    }
    return false;
}
// v2.0.16: PJ: lines (pipeline journal, and its PL boot pipeline library: library built / loaded / rejected and why, size,
// the boot-list timing line, prewarm) come once per launch at boot, in the middle of the POOLOPT / GPUUP / TSQ install lines, so
// the head/tail split below dropped them (a real 92-key-line log kept the first 15 + last 30; "boot PSO list" and every PL line
// fell between). They get their own budget, outside maxLines: the first kPjHead + newest kPjTail of them, in log order.
// GH #290 (v2.0.20): the same for the 120-cap AI lines (AITIMER120: / AISTEPREAL: / AICLOCK120: / AILOG:). Their install lines
// sit between the POOLOPT boot lines and the DXB / VFX stats, and report #290 lost all of them except the newest AICLOCK120
// minute lines: the first kAiInstHead (installs, step-time / class-site lines, first AILOG observation) + newest kAiInstTail.
constexpr size_t kPjHead = 14, kPjTail = 4;
constexpr size_t kAiInstHead = 12, kAiInstTail = 4;
// GH #291 (v2.0.20): STALL: lines (heartbeat.cpp, no game frame for 30 s+: thread states + load state) - a long boot stall is
// at the log head among the install lines, a later one among the stats: first kStallHead + newest kStallTail.
constexpr size_t kStallHead = 6, kStallTail = 6;
// #299: FileLinger: lines (install line, then a counter line every 30 s while they change): first 2 + newest 2, so the
// install result and the session's last open count / peak are in every report without pushing other lines out.
constexpr size_t kFlHead = 2, kFlTail = 2;
bool IsFileLingerLine(const std::string& ln) {
    const size_t a = TagAt(ln);
    return a != std::string::npos && ln.compare(a, 11, "FileLinger:") == 0;
}
bool IsPjLine(const std::string& ln) {
    const size_t a = TagAt(ln);
    return a != std::string::npos && ln.compare(a, 3, "PJ:") == 0;
}
bool IsAiInstallLine(const std::string& ln) {
    const size_t a = TagAt(ln);
    if (a == std::string::npos) return false;
    for (const char* t : {"AITIMER120:", "AISTEPREAL:", "AICLOCK120:", "AILOG:"})
        if (ln.compare(a, strlen(t), t) == 0) return true;
    return false;
}
bool IsStallLine(const std::string& ln) {
    const size_t a = TagAt(ln);
    return a != std::string::npos && ln.compare(a, 6, "STALL:") == 0;
}
// 0 = the shared head/tail budget, 1 = PJ, 2 = 120-cap AI, 3 = STALL, 4 = FileLinger
int ReservedClass(const std::string& ln) {
    return IsPjLine(ln) ? 1 : IsAiInstallLine(ln) ? 2 : IsStallLine(ln) ? 3 : IsFileLingerLine(ln) ? 4 : 0;
}
void KeyLinesOf(const std::string& data, bool dropFirst, size_t maxLines, std::vector<std::string>& lines) {
    std::vector<std::string> all;
    std::vector<int> cls;
    size_t start = 0;
    if (dropFirst) {  // a tail read starts mid-line
        const size_t e = data.find('\n');
        start = e == std::string::npos ? data.size() : e + 1;
    }
    while (start < data.size()) {
        size_t e = data.find('\n', start);
        if (e == std::string::npos) e = data.size();
        std::string ln = data.substr(start, e - start);
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        if (IsKeyLine(ln)) {
            cls.push_back(ReservedClass(ln));
            all.push_back(std::move(ln));
        }
        start = e + 1;
    }
    // per class: which of its lines stay. Reserved classes: first head + newest tail. Class 0: the usual head/tail cut
    // (boot install lines at the head so periodic stats never evict them; a tail read keeps only the newest).
    size_t count[5] = {0, 0, 0, 0, 0};
    for (int c : cls) ++count[c];
    const size_t head[5] = {0, kPjHead, kAiInstHead, kStallHead, kFlHead}, tail[5] = {0, kPjTail, kAiInstTail, kStallTail, kFlTail};
    size_t h0 = count[0], t0 = 0;  // class 0: keep index < h0 or >= count - t0
    if (count[0] > maxLines) {
        if (!dropFirst && maxLines >= 12) {
            h0 = maxLines / 3;
            t0 = maxLines - h0;
        } else {
            h0 = 0;
            t0 = maxLines;
        }
    }
    size_t seen[5] = {0, 0, 0, 0, 0};
    for (size_t i = 0; i < all.size(); ++i) {
        const int c = cls[i];
        const size_t k = seen[c]++;
        bool keep;
        if (c == 0) keep = k < h0 || k >= count[0] - t0;
        else keep = count[c] <= head[c] + tail[c] || k < head[c] || k >= count[c] - tail[c];
        if (keep) lines.push_back(ScrubAndCut(all[i], 300));
    }
}
void KeyLinesAt(const std::wstring& path, const char* mod, int maxLines, std::string& out) {
    constexpr size_t kKeyHeadBytes = 256 * 1024, kKeyTailBytes = 4 * 1024 * 1024;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    std::vector<std::string> lines;
    if (sz.QuadPart > (LONGLONG)kKeyTailBytes) {  // big log: install lines from the head, the rest from the newest kKeyTailBytes bytes
        std::string head(kKeyHeadBytes, 0);
        DWORD got = 0;
        if (ReadFile(h, &head[0], (DWORD)head.size(), &got, nullptr)) {
            head.resize(got);
            const size_t cut = head.rfind('\n');
            head.resize(cut == std::string::npos ? 0 : cut + 1);
            KeyLinesOf(head, false, 16, lines);
        }
    }
    CloseHandle(h);
    std::string tail;
    if (!ReadAll(path.c_str(), tail, kKeyTailBytes)) return;
    KeyLinesOf(tail, sz.QuadPart > (LONGLONG)kKeyTailBytes, (size_t)maxLines, lines);
    for (const std::string& ln : lines) out += std::string("  [") + mod + "] " + ln + "\r\n";
}
// The key-line section into the report text, before the settings sections (the body trim cuts the END first).
std::string AttachKeyLines(const std::string& snapshot, const std::string& keyText) {
    if (keyText.empty()) return snapshot;
    const std::string sec = "\r\n-- key log lines (Dark Realm, Ki break, fights, 120-cap timer installs; #174843) --\r\n" + keyText;
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
// #292: the previous session's key + STALL lines (<log>-prev.log, kept at start by the mods whose log explains a hang). A hang ended with Alt+F4
// is reported from the NEXT session, and its STALL lines live only in that file. Own section, before the settings sections.
std::string AttachPrevKeyLines(const std::string& snapshot, const std::string& prevText, const std::string& files) {
    if (prevText.empty()) return snapshot;
    const std::string sec = logprev::SectionHeader(files) + prevText;
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
std::string FileTimeText(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return "";
    FILETIME lft;
    SYSTEMTIME st;
    if (!FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lft) || !FileTimeToSystemTime(&lft, &st)) return "";
    char b[32];
    snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}
// Every running module of ours, tools included. One that asks for more log lines in its manifest (ReportLogLines) gets more key lines too.
// Of the previous session also its last lines, key lines or not: they say what each mod did when the game hung.
constexpr int kKeyLinesAsked = 60, kKeyLines = 20, kPrevKeyLines = 30, kPrevLastLines = 8;
constexpr size_t kPrevCap = 32 * 1024;
std::string WithKeyLines(const std::string& snapshot) {
    std::string keyText, prevText, prevFiles;
    for (const side_logs::OurLog& l : side_logs::OurLogs(g_dir)) {
        KeyLinesAt(l.path, l.mod.c_str(), l.asked ? kKeyLinesAsked : kKeyLines, keyText);
        const std::wstring prev = logprev::PrevPath(l.path);
        const size_t had = prevText.size();
        KeyLinesAt(prev, (l.mod + "-prev").c_str(), kPrevKeyLines, prevText);
        if (prevText.size() < kPrevCap)
            for (const std::string& ln : LastLines(prev, kPrevLastLines))
                if (!IsKeyLine(ln)) prevText += "  [" + l.mod + "-prev] " + ln + "\r\n";
        if (prevText.size() == had) continue;
        const std::string when = FileTimeText(prev);
        prevFiles += (prevFiles.empty() ? "" : ", ") + Utf8(roster::NameOf(prev.c_str())) + (when.empty() ? "" : ", last written " + when);
    }
    return AttachPrevKeyLines(AttachKeyLines(snapshot, keyText), prevText, prevFiles);
}

// GH #228: enemy AI decision lines (AILOG, written by the Frame Pacing module) from the minutes BEFORE the mod menu opened.
// Players open the menu, then type for minutes; the 80-line log tail above then holds only menu-time lines (report #228:
// 5 s of AILOG, 300 s after the menu opened, enemies 21-29 m away), never the fight the report is about. This section keeps
// kAiLines AILOG lines stamped inside [menu open - kAiWindowS, menu open]: the newest kAiRecent in full, the rest spread evenly
// over the older part of the window (220 newest lines covered only the last 21 s of a 3 min fight; AILOG writes up to
// 600 lines/min). Lines after the menu opened are counted, not copied. No menu window (crash report, or no frozen perf window) = the newest lines up to now.
// kAiLineChars: GH #244 (regression #193358) appends a ' | tmr ...' tail (~62 chars) to lines of 226-238, so 260 cut it off in
// every report; 340 kept it whole. #193496 adds ' c1a .. prev a/b' (~36 chars): 380. GH #290 (v2.0.20) adds the ' | rate v ..
// thr .. len .. raw .. est ..' segment (~100 chars) right after the step, before fps: 460 keeps it and the tmr head. Lines are cut, not padded: real lines (~300) make the section ~67 KB (was ~52 KB). A
// worst-case snapshot (full 64 KB player log) can pass kSnapshotCap; the cut trims the END (loaded modules), not these lines.
constexpr size_t kAiLines = 220, kAiRecent = 120, kAiLineChars = 460;
constexpr int kAiWindowS = 180;
constexpr size_t kAiTailBytes = 8 * 1024 * 1024;  // AILOG writes <= 600 lines/min (ailog_calc.h): 3 min ~ 0.5 MB, spam aside
// "[hh:mm:ss.mmm] ..." -> ms of the day, -1 = no stamp.
long long StampMs(const std::string& ln) {
    if (ln.size() < 14 || ln[0] != '[' || ln[3] != ':' || ln[6] != ':' || ln[9] != '.' || ln[13] != ']') return -1;
    const char* p = ln.c_str();
    for (int i : {1, 2, 4, 5, 7, 8, 10, 11, 12})
        if (p[i] < '0' || p[i] > '9') return -1;
    const int h = (p[1] - '0') * 10 + (p[2] - '0'), m = (p[4] - '0') * 10 + (p[5] - '0'), s = (p[7] - '0') * 10 + (p[8] - '0');
    const int ms = (p[10] - '0') * 100 + (p[11] - '0') * 10 + (p[12] - '0');
    if (h > 23 || m > 59 || s > 59) return -1;
    return ((h * 60LL + m) * 60 + s) * 1000 + ms;
}
bool IsAiLine(const std::string& ln) {
    if (ln.size() <= 21 || ln[0] != '[') return false;
    const size_t a = SkipLogTags(ln, 15);  // 2.0.28: "[hh:mm:ss.mmm] [mod][level][area] AILOG ..."
    return ln.compare(a, 6, "AILOG ") == 0;
}
struct AiPick {
    std::vector<std::string> lines;
    size_t after = 0;   // AILOG lines stamped after the menu opened (left out)
    size_t before = 0;  // AILOG lines older than the window (left out)
    size_t thinned = 0; // in the window but left out to spread kAiLines over all of it
};
// nowMs = local ms of the day at send time, menuMs = ms since the window's end (game time last ran before the Report box,
// GH #238; 0 = the window ends now).
AiPick AiLinesOf(const std::string& data, bool dropFirst, long long nowMs, long long menuMs) {
    AiPick r;
    size_t start = 0;
    if (dropFirst) {  // a tail read starts mid-line
        const size_t e = data.find('\n');
        start = e == std::string::npos ? data.size() : e + 1;
    }
    const long long hi = -menuMs + 1000, lo = -menuMs - kAiWindowS * 1000LL;  // relative to now
    while (start < data.size()) {
        size_t e = data.find('\n', start);
        if (e == std::string::npos) e = data.size();
        std::string ln = data.substr(start, e - start);
        start = e + 1;
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        if (!IsAiLine(ln)) continue;
        long long rel = StampMs(ln) - nowMs;
        if (rel > 60000) rel -= 86400000LL;  // stamped before midnight, sent after
        if (rel > hi) { ++r.after; continue; }
        if (rel < lo) { ++r.before; continue; }
        r.lines.push_back(ln.size() > kAiLineChars ? ln.substr(0, kAiLineChars) : ln);
    }
    if (r.lines.size() > kAiLines) {  // newest kAiRecent kept whole; kAiLines - kAiRecent picked evenly from the older ones
        const size_t n = r.lines.size(), old = n - kAiRecent, pick = kAiLines - kAiRecent;
        std::vector<std::string> kept;
        kept.reserve(kAiLines);
        for (size_t k = 0; k < pick; ++k) kept.push_back(std::move(r.lines[k * old / pick]));  // k*old/pick: strictly rising, < old
        for (size_t i = old; i < n; ++i) kept.push_back(std::move(r.lines[i]));
        r.thinned = n - kAiLines;
        r.lines.swap(kept);
    }
    return r;
}
std::string AttachAiLines(const std::string& snapshot, const AiPick& p, long long menuMs) {
    if (p.lines.empty() && !p.after) return snapshot;
    char head[320];
    if (menuMs > 0)
        snprintf(head, sizeof head, "\r\n-- AI decision lines (AILOG, the %d s before the menu stopped the game or the Report box opened, %.0f s ago, "
                 "%zu of them: the newest %zu whole, the rest spread over the window; GH #228/#238) --\r\n  (%zu AILOG lines after that, %zu in the window and "
                 "%zu older ones left out)\r\n", kAiWindowS, (double)menuMs / 1000.0, kAiLines, kAiRecent, p.after, p.thinned, p.before);
    else
        snprintf(head, sizeof head, "\r\n-- AI decision lines (AILOG, the last %d s, %zu of them: the newest %zu whole, the rest spread; GH "
                 "#228) --\r\n  (%zu in the window and %zu older AILOG lines left out)\r\n", kAiWindowS, kAiLines, kAiRecent, p.thinned,
                 p.before);
    std::string sec = head;
    if (p.lines.empty()) sec += "  (no AILOG line in that window)\r\n";
    for (const std::string& ln : p.lines) sec += "  " + ln + "\r\n";
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
// A report that is too long: at least this many bytes less, from the AI decision lines, oldest first. They are the biggest part and say
// the least one by one; the cut at the end of the text would take the settings and the module lists.
std::string DropAiLines(const std::string& snapshot, size_t bytes) {
    size_t at = snapshot.find("\r\n-- AI decision lines (");
    if (!bytes || at == std::string::npos) return snapshot;
    size_t end = snapshot.find("\r\n-- ", at + 2);
    if (end == std::string::npos) end = snapshot.size(); else end += 2;
    at = snapshot.find("\r\n  [", at);  // the first line with a time stamp
    if (at == std::string::npos || at + 2 >= end) return snapshot;
    at += 2;
    size_t to = at;
    const std::string note = "  (older ones left out, the report was too long)\r\n";
    while (to < end && to - at < bytes + note.size()) {
        const size_t nl = snapshot.find('\n', to);
        to = nl == std::string::npos || nl + 1 > end ? end : nl + 1;
    }
    return snapshot.substr(0, at) + note + snapshot.substr(to);
}
// menu_open_s from the perf JSON (perfsnap.cpp, only when the window froze at the menu open); 0 = none.
long long MenuOpenMs(const std::string& perfJson) {
    const size_t at = perfJson.find("\"menu_open_s\":");
    if (at == std::string::npos) return 0;
    const double s = atof(perfJson.c_str() + at + 14);
    return s > 0.0 && s < 86400.0 ? (long long)(s * 1000.0) : 0;
}
// GH #228 / GH #238: the menu's own clock decides (ms since game time last ran before the Report box; 0 = it ran
// until the send, so the window ends now). perfsnap's menu_open_s only when there is no menu clock at all (older host).
long long PickMenuMs(bool haveClock, unsigned long long menuClockMs, const std::string& perfJson) {
    if (haveClock) return menuClockMs < 86400000ULL ? (long long)menuClockMs : 0;
    return MenuOpenMs(perfJson);
}
std::string WithAiLines(const std::string& snapshot, const SYSTEMTIME& now, long long menuMs) {
    const long long nowMs = ((now.wHour * 60LL + now.wMinute) * 60 + now.wSecond) * 1000 + now.wMilliseconds;
    AiPick best;
    for (const side_logs::OurLog& l : side_logs::OurLogs(g_dir)) {  // whichever module writes them
        std::string tail;
        if (!ReadAll(l.path.c_str(), tail, kAiTailBytes)) continue;
        AiPick p = AiLinesOf(tail, tail.size() >= kAiTailBytes, nowMs, menuMs);
        if (p.lines.size() + p.after + p.before > best.lines.size() + best.after + best.before) best = std::move(p);
    }
    return AttachAiLines(snapshot, best, menuMs);
}
// 2.0.28 (audit finding 2): every loaded module with its name and version, and the newest log lines of each of ours, tools included.
// Two sections in front of the settings. Somebody else's mod: name and version, never its files.
constexpr int kModuleLines = 8;
constexpr size_t kModuleLogCap = 32 * 1024, kModuleLineChars = 240;
std::string VersionOf(const side_logs::Module& m) {
    if (!m.ours) return m.version;
#ifndef REPORTSEND_NO_CRASHREPORT
    char v[32];
    const roster::CtxVersion* c = roster::CtxVersionOf(m.file.c_str());
    if (c && crashreport::ReportCtxVersion(c->ctx, c->dotted, v, sizeof v)) return v;
#endif
    return m.version;
}
std::string WithModules(const std::string& snapshot, const std::vector<side_logs::Module>& mods, const side_logs::Roots& roots) {
    std::string list, off, tails;
    std::vector<std::pair<std::string, std::vector<std::string>>> logs;
    std::vector<std::vector<size_t>> sizes;
    std::vector<std::wstring> read;
    int n = 0;
    for (const side_logs::Module& m : mods) {
        if (!m.loaded) {
            off += (off.empty() ? "" : ", ") + m.name;
            continue;
        }
        ++n;
        const std::string v = VersionOf(m), file = Utf8(m.file.c_str());
        list += "  " + m.name + " " + (v.empty() ? "(no version)" : v) + (m.name == file ? "" : " (" + file + ")") +
                (!m.ours ? " - not one of ours: name and version only" : m.tool ? " - tool" : "") + "\r\n";
        const side_logs::Found f = side_logs::LogOf(m, roots);
        if (f.path.empty() || (!f.shared && std::find(read.begin(), read.end(), f.path) != read.end())) continue;  // Core and the loader share one
        if (!f.shared) read.push_back(f.path);
        std::vector<std::string> lines = LastLines(f.path, kModuleLines, f.shared ? f.mod.c_str() : nullptr);
        std::vector<size_t> size;
        for (std::string& ln : lines) {
            if (ln.size() > kModuleLineChars) ln.resize(kModuleLineChars);
            size.insert(size.begin(), ln.size() + m.name.size() + 7);  // newest first
        }
        logs.emplace_back(m.name, std::move(lines));
        sizes.push_back(std::move(size));
    }
    if (!n) return snapshot;
    const int each = module_logs::LinesEach(sizes, kModuleLines, kModuleLogCap);
    for (const auto& l : logs)
        for (size_t i = l.second.size() > (size_t)each ? l.second.size() - (size_t)each : 0; i < l.second.size(); ++i)
            tails += "  [" + l.first + "] " + l.second[i] + "\r\n";
    std::string sec = "\r\n-- loaded mods and tools (" + std::to_string(n) + ") --\r\n" + list;
    if (!off.empty()) sec += "  installed, not loaded: " + off + "\r\n";
    if (!tails.empty()) sec += "\r\n-- newest log lines of each (up to " + std::to_string(each) + ") --\r\n" + tails;
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
// At most max lines of all mods together: as many newest lines each as fit, so no mod is left out because others ask for more.
std::vector<std::string> ShareLines(const std::vector<std::vector<std::string>>& mods, size_t max) {
    std::vector<std::vector<size_t>> one;
    size_t most = 0;
    for (const auto& m : mods) { one.emplace_back(m.size(), 1); most = std::max(most, m.size()); }
    const size_t each = (size_t)module_logs::LinesEach(one, (int)most, max);
    std::vector<std::string> out;
    for (const auto& m : mods) out.insert(out.end(), m.end() - (std::ptrdiff_t)std::min(each, m.size()), m.end());
    return out;
}
// Mod log tails as events: the 5 newest logs of mods that ask for nothing (6 lines each), then what each mod asks for (ReportLogLines in
// its manifest), the longest last. Over the site's limit the mods with the most lines give way first.
std::vector<std::string> CollectEvents() {
    std::vector<std::vector<std::string>> mods;
    for (const side_logs::Found& f : side_logs::Scan(5, g_dir)) TailLinesAt(f.path, f.mod.c_str(), 6, mods.emplace_back());
    std::vector<side_logs::OurLog> asked = side_logs::OurLogs(g_dir);
    std::stable_sort(asked.begin(), asked.end(), [](const side_logs::OurLog& a, const side_logs::OurLog& b) { return a.asked < b.asked; });
    for (const side_logs::OurLog& l : asked)
        if (l.asked) TailLinesAt(l.path, l.mod.c_str(), l.asked, mods.emplace_back());
    return ShareLines(mods, kMaxEvents);
}

// ---- HTTP -----------------------------------------------------------------------------------------------------------------
struct HInt {
    HINTERNET h;
    explicit HInt(HINTERNET v) : h(v) {}
    ~HInt() { if (h) WinHttpCloseHandle(h); }
};

int Post(const std::string& body, std::string& reply) {
    reply.clear();
    if (!crashupload::ShareData()) return -4;  // switched off since Send was pressed
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof(u);
    wchar_t host[256] = {}, path[1024] = {};
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = path;
    u.dwUrlPathLength = 1024;
    if (!g_url[0] || !WinHttpCrackUrl(g_url, 0, 0, &u)) return -2;
    if (!send_gate::SendAllowed(host)) return -5;  // a test run, and the address is not this PC
    HInt s(WinHttpOpen(L"Nioh3EngineFix/report", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!s.h) return -1;
    WinHttpSetTimeouts(s.h, 10000, 10000, 20000, 20000);
    HInt c(WinHttpConnect(s.h, host, u.nPort, 0));
    if (!c.h) return -1;
    HInt r(WinHttpOpenRequest(c.h, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                              u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
    if (!r.h) return -1;
    wchar_t hdr[512];
    swprintf(hdr, 512, L"Content-Type: application/json\r\nX-Nioh3-Install: %hs\r\n%s%s%s", g_id, g_bypass[0] ? L"x-vercel-protection-bypass: " : L"",
             g_bypass, g_bypass[0] ? L"\r\n" : L"");
    if (!WinHttpSendRequest(r.h, hdr, (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) ||
        !WinHttpReceiveResponse(r.h, nullptr))
        return -1;
    DWORD status = 0, len = sizeof(status);
    if (!WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len,
                             WINHTTP_NO_HEADER_INDEX))
        return -1;
    char sink[1024];
    DWORD got = 0;
    for (int i = 0; i < 8 && WinHttpReadData(r.h, sink, sizeof sink, &got) && got; ++i)
        if (reply.size() < 4096) reply.append(sink, got);
    return (int)status;
}

// tiny reader for {"key":"value"} / {"key":123} in the site's reply
std::string JsonField(const std::string& j, const char* key) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return {};
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return {};
    ++p;
    while (p < j.size() && j[p] == ' ') ++p;
    std::string v;
    if (p < j.size() && j[p] == '"') {
        for (++p; p < j.size() && j[p] != '"' && v.size() < 160; ++p) {
            if (j[p] == '\\' && p + 1 < j.size()) ++p;
            v += j[p];
        }
    } else {
        while (p < j.size() && j[p] != ',' && j[p] != '}' && v.size() < 40) v += j[p++];
    }
    return v;
}

// ---- the send job ---------------------------------------------------------------------------------------------------------
struct Job {
    std::string text, via;
    bool haveClock = false;          // GH #238: the menu clock was read when Send was pressed
    unsigned long long anchorMs = 0;  // its value then (ms since game time last ran; 0 = until the press)
    ULONGLONG takenAt = 0;            // GetTickCount64 of that read
};

std::string Stamp(const SYSTEMTIME& st, bool file) {
    char b[40];
    if (file) snprintf(b, sizeof b, "%04u%02u%02u-%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    else snprintf(b, sizeof b, "%04u-%02u-%02uT%02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}

// 1. the existing report text (same writer as the old Report row and the crash report) + what each loaded module left behind
std::string ReadSnapshot() {
    std::string snapshot;
#ifndef REPORTSEND_NO_CRASHREPORT
    char snapPath[MAX_PATH * 6] = {};
    if (crashreport::Snapshot(snapPath, sizeof snapPath) && ReadAll(Wide(snapPath).c_str(), snapshot, 200 * 1024)) DropCutLine(snapshot, 200 * 1024);
#endif
    if (snapshot.empty()) snapshot = "(no snapshot: [Debug] CrashReport is off or the writer failed)";
    const side_logs::Roots roots = side_logs::RootsOf(g_sideRoot);
    std::vector<std::wstring> dirs = side_logs::Folders(roots, true);  // every module writes its own <Module>.skipped.txt
    dirs.push_back(g_dir);
    snapshot = AttachPatternSkips(snapshot, ReadPatternSkips(dirs, GetCurrentProcessId()));  // #159253
    snapshot = WithKeyLines(snapshot);  // a text section, not events (#174910)
    return WithModules(snapshot, side_logs::Modules(roots), roots);
}
// + the player log, last: it takes the room that is left
std::string AddPlayerLog(const std::string& snapshot, size_t otherJson) {
    std::string out = snapshot;
    for (int32_t i = 0, n = roster::Count(); i < n; ++i) {
        const roster::Entry e = roster::At(i);
        wchar_t p[MAX_PATH * 2];
        if (!e.m || !roster::Find(e.files->report_file, g_dir, p, MAX_PATH * 2)) continue;
        out = WithPlayerLog(out, p, roster::PlainName(*e.m), PlayerLogRoom(JsonString(Scrub(out)).size(), otherJson));
    }
    return out;
}

// 2. recent event log: CollectEvents() above (mod log tails, newest last, capped at the site's kMaxEvents; #174910)

std::string JoinComma(const std::vector<std::string>& items) {
    std::string all;
    for (size_t i = 0; i < items.size(); ++i) all += (i ? "," : "") + items[i];
    return all;
}

// #97638: performance snapshot (last ~10 s fps / 1 % low / CPU-GPU bound / hardware / settings), fresh on this thread
std::string PerfSnapshot() {
    std::string perf;
    static char pj[8192];
    const size_t pn = crashupload::PerfJson(pj, sizeof pj, false);
    if (pn > 1 && pn + 1 < sizeof pj) perf = Scrub(std::string(pj, pn));
    return perf;
}

// Too long: the AI decision lines go first, then BuildBody trims the end of the snapshot; still over the cap with an empty snapshot: drop the oldest events (a quarter at a time)
std::string BuildCapped(const Job& job, const std::string& snapshot, std::vector<std::string>& events, const std::string& inAll,
                        int inN, const std::string& perf, int& drop) {
    std::string text = Scrub(snapshot);
    if (text.size() > kSnapshotCap) text = DropAiLines(text, text.size() - kSnapshotCap);
    const size_t whole = BuildBody(g_id, g_ver, job.via, Scrub(job.text), text, JoinComma(events), (int)events.size(), inAll, inN, 0, perf).size();
    if (whole > kBodyCap) text = DropAiLines(text, whole - kBodyCap);
    std::string full = BuildBody(g_id, g_ver, job.via, Scrub(job.text), text, JoinComma(events), (int)events.size(), inAll, inN, kBodyCap, perf);
    drop = 0;
    while (full.empty() && !events.empty()) {
        const size_t n = std::max<size_t>(1, events.size() / 4);
        events.erase(events.begin(), events.begin() + (std::ptrdiff_t)n);
        drop += (int)n;
        full = BuildBody(g_id, g_ver, job.via, Scrub(job.text), "", JoinComma(events), (int)events.size(), inAll, inN, kBodyCap, perf);
    }
    return full;
}

// the status line the menu shows after a send
void ShowOutcome(int code, const std::string& ref, const std::string& err, bool saved, const std::string& name) {
    if (code >= 200 && code < 300) {
        SetStatus(State::Sent, "Sent. Thank you!%s%s%s", ref.empty() ? "" : " Reference ", ref.c_str(), saved ? "" : " (local copy failed)");
        return;
    }
    const char* why = code == -1 ? "no connection to the report site" : code == -2 ? "bad [Report] ReportUrl" : code == -3 ? "report too large"
                      : code == -4 ? "'Share data' is off"
                      : code == -5 ? "this is a test run, it may only reach this PC"
                      : code == 429 ? "too many reports, try again in a few minutes" : nullptr;
    char tmp[200];
    if (!why) { snprintf(tmp, sizeof tmp, "site answered %d%s%s", code, err.empty() ? "" : ": ", err.c_str()); why = tmp; }
    SetStatus(State::Failed, "Not sent: %s. %s %s", why, saved ? "Saved a copy:" : "Copy not saved", saved ? name.c_str() : "");
}

DWORD WINAPI SendThread(LPVOID p) {
    Job* job = static_cast<Job*>(p);
    SYSTEMTIME st;
    GetLocalTime(&st);
    std::string snapshot = ReadSnapshot();
    const std::string perf = PerfSnapshot();
    // GH #228/#238: AI lines from before game time last ran in the menu, read on the menu thread at the press (the menu may close
    // while this thread builds the snapshot); a window ending at the press moves back by the time since it
    unsigned long long anchor = job->anchorMs;
    if (job->haveClock) { const ULONGLONG nowT = GetTickCount64(); if (nowT > job->takenAt) anchor += nowT - job->takenAt; }
    snapshot = WithAiLines(snapshot, st, PickMenuMs(job->haveClock, anchor, perf));
    std::vector<std::string> events = CollectEvents();
    static char input[96 * 1024];  // one send at a time
    const int inN = crashupload::InputTail(input, sizeof input, kInputCap, false);
    const std::string inAll = inN ? input : "";
    snapshot = AddPlayerLog(snapshot, JoinComma(events).size() + inAll.size() + perf.size() + job->text.size());
    int drop = 0;
    const std::string full = BuildCapped(*job, snapshot, events, inAll, inN, perf, drop);
    // 3. local copy (every report, sent or not)
    std::wstring dir = std::wstring(g_dir) + L"Nioh3Reports\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::string stamp = Stamp(st, true);
    std::wstring wname = L"report-" + std::wstring(stamp.begin(), stamp.end()) + L".json";
    const bool saved = WriteAll((dir + wname).c_str(), full, false);
    const std::string name = "Nioh3Reports\\report-" + stamp + ".json";
    // 4. send
    std::string reply;
    const int code = full.empty() ? -3 : Post(full, reply);
    std::string ref = JsonField(reply, "ref"), err = JsonField(reply, "error");
    ShowOutcome(code, ref, err, saved, name);
    char line[512];
    snprintf(line, sizeof line, "%s %s via=%s bytes=%zu http=%d ref=%s err=%s dropped=%d\r\n", Stamp(st, false).c_str(), name.c_str(),
             job->via.c_str(), full.size(), code, ref.c_str(), err.c_str(), drop);
    WriteAll((dir + L"reports.log").c_str(), line, true);
    RLOG("%s", line);
    delete job;
    return 0;
}

}  // namespace

// ---- public -------------------------------------------------------------------------------------------------------------
void SetScrubNamesForTest(const char* user, const char* pc, const char* profile, const char* game) {
    scrub::Table& t = scrub::Mine();
    t.n = 0;
    t.Path(game, scrub::kGame);
    t.Path(profile, scrub::kProfile);
    t.Name(user, scrub::kUser);
    t.Name(pc, scrub::kPc);
}

std::string Scrub(const std::string& in) {  // the rules: scrub_calc.h
    std::string s;
    s.reserve(in.size() + in.size() / 16);
    for (size_t at = 0;; ++at) {
        scrub::Text(scrub::Mine(), in.c_str() + at, [&](const char* t, size_t n) { s.append(t, n); return true; });
        if ((at = in.find('\0', at)) == std::string::npos) return s;
        s += '\0';
    }
}

std::string JsonString(const std::string& s) {
    std::string o = "\"";
    o.reserve(s.size() + 2);
    for (unsigned char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else if (c >= 0x80) o += '?';
        else o += (char)c;
    }
    return o + "\"";
}

std::string BuildBody(const std::string& id, const std::string& ver, const std::string& via, const std::string& text,
                      const std::string& snapshot, const std::string& eventsJson, int eventCount, const std::string& inputJson,
                      int inputCount, size_t cap, const std::string& perfJson) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    const std::string t = text.size() > kTextCap ? text.substr(0, kTextCap) : text;
    auto make = [&](const std::string& snap) {
        return std::string("{\"kind\":\"player\",\"id\":") + JsonString(id) + ",\"ver\":" + JsonString(ver) + ",\"via\":" + JsonString(via) +
               ",\"t\":" + JsonString(Stamp(st, false)) + ",\"player_text\":" + JsonString(t) + ",\"snapshot\":" + JsonString(snap) +
               (perfJson.size() > 1 && perfJson.front() == '{' && perfJson.back() == '}' ? ",\"perf\":" + perfJson : std::string()) +
               ",\"event_count\":" + std::to_string(eventCount) + ",\"events\":[" + eventsJson + "],\"input_count\":" +
               std::to_string(inputCount) + ",\"input\":[" + inputJson + "]}";
    };
    if (snapshot.size() > kSnapshotCap)  // site MAX_SNAPSHOT (220 KB) is its own 400, apart from the body cap
        return BuildBody(id, ver, via, text, snapshot.substr(0, kSnapshotCap - 64) + "\n...(cut to fit 220 KB)", eventsJson, eventCount,
                         inputJson, inputCount, cap, perfJson);
    std::string body = make(snapshot);
    if (!cap || body.size() <= cap) return body;
    const size_t over = body.size() - cap;  // the escaped snapshot shrinks about 1:1 with its raw size
    if (snapshot.size() > over + 64) {
        body = make(snapshot.substr(0, snapshot.size() - over - 64) + "\n...(cut to fit 256 KB)");
        if (body.size() <= cap) return body;
    }
    body = make("(snapshot dropped to fit 256 KB)");
    return body.size() <= cap ? body : std::string();
}

void Start(const StartInfo& info) {
    g_log = info.log;
    snprintf(g_ver, sizeof g_ver, "%s", info.modVersion ? info.modVersion : "");
    if (info.dir) wcsncpy_s(g_dir, info.dir, _TRUNCATE);
    roster::Seed();
    wchar_t url[512] = {}, base[300] = {};
    if (info.iniPath) {
        GetPrivateProfileStringW(L"Report", L"ReportUrl", L"", url, 512, info.iniPath);
        GetPrivateProfileStringW(L"Report", L"Url", L"https://nioh3-mod-feedback.vercel.app", base, 300, info.iniPath);
        GetPrivateProfileStringW(L"Report", L"ReportBypass", L"", g_bypass, 128, info.iniPath);
        if (!g_bypass[0]) GetPrivateProfileStringW(L"Report", L"CrashBypass", L"", g_bypass, 128, info.iniPath);
    } else {
        wcscpy_s(base, L"https://nioh3-mod-feedback.vercel.app");
    }
    for (wchar_t* p = g_bypass; *p; ++p)
        if (*p < 32 || *p == L':') { g_bypass[0] = 0; break; }  // header injection guard
    if (url[0]) wcscpy_s(g_url, url);
    else {
        size_t bl = wcslen(base);
        while (bl && base[bl - 1] == L'/') base[--bl] = 0;
        swprintf(g_url, 512, L"%s/api/report", base);
    }
    snprintf(g_urlA, sizeof g_urlA, "%s", Utf8(g_url).c_str());
    if (!scrub::Mine().n) scrub::Fill(scrub::Mine(), g_dir);
    if (crashupload::ShareData()) LoadInstallId(info.iniPath);  // opt-in: no install id until the player shares data
    g_started = true;
    RLOG("ready: endpoint %s, install id %.8s..., bypass %s", g_urlA, g_id, g_bypass[0] ? "set" : "none");
}

bool Send(const char* playerText, const char* via, bool haveAnchor, unsigned long long anchorMs, char* msg, size_t cap) {
    if (msg && cap) msg[0] = 0;
    std::string t = playerText ? playerText : "";
    while (!t.empty() && (t.back() == ' ' || t.back() == '\n')) t.pop_back();
    if (t.empty()) { if (msg) snprintf(msg, cap, "Type what went wrong first."); return false; }
    if (!g_started) { if (msg) snprintf(msg, cap, "Report sender is not running."); return false; }
    if (!crashupload::ShareData()) { if (msg) snprintf(msg, cap, "Not sent: turn on 'Share data' at the top of the mod menu first."); return false; }
    if (!g_id[0]) LoadInstallId(nullptr);
    int idle = (int)State::Sending;
    for (;;) {  // one send at a time
        int cur = g_state.load();
        if (cur == (int)State::Sending) { if (msg) snprintf(msg, cap, "Still sending the last report."); return false; }
        if (g_state.compare_exchange_weak(cur, idle)) break;
    }
    SetStatus(State::Sending, "Sending report...");
    Job* job = new Job{t, via ? via : "keyboard"};
    if (haveAnchor) { job->haveClock = true; job->anchorMs = anchorMs; job->takenAt = GetTickCount64(); }  // GH #238
    HANDLE h = CreateThread(nullptr, 256 * 1024, &SendThread, job, 0, nullptr);
    if (!h) {
        delete job;
        SetStatus(State::Failed, "Not sent: could not start the send thread.");
        return false;
    }
    CloseHandle(h);
    return true;
}

State Status(char* msg, size_t cap) {
    AcquireSRWLockShared(&g_lock);
    if (msg && cap) snprintf(msg, cap, "%s", g_status);
    const State s = (State)g_state.load();
    ReleaseSRWLockShared(&g_lock);
    return s;
}

void ClearStatus() {
    if (g_state.load() == (int)State::Sending) return;
    SetStatus(State::Idle, "");
}

const char* Endpoint() { return g_urlA; }

std::string ReadOwnLog() {
    std::string log;
    if (g_dir[0]) ReadAll((std::wstring(g_dir) + L"Nioh3Reports\\reports.log").c_str(), log, 1u << 20);
    return log;
}

}  // namespace reportsend
