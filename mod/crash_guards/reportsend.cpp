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
#include "../input/inputlog.h"
#include "../shared/pattern_skip.h"  // #159253
#include "../common/logprev_calc.h"  // #292: previous session section header
#include "roster_dirs.h"  // GH #293: where a roster mod keeps its log in layout 2
#include "side_logs_scan.h"  // 2.0.28: every side mod's own Nioh3<Mod>.log
#ifndef REPORTSEND_NO_CRASHREPORT
#include "crashreport.h"
#endif

namespace reportsend {
namespace {

constexpr size_t kBodyCap = 256 * 1024;  // site cap (api/report.py MAX_BODY)
constexpr size_t kTextCap = 1000;
constexpr int kInputCap = 400;
// site/feedback-api/report_api.py MAX_EVENTS / MAX_SNAPSHOT: one over = HTTP 400 "events must be a list of at most 200
// objects" (v1.8.77, human #174910: d28e4466 added 90 key-line events on top of the 240 tail lines).
constexpr size_t kMaxEvents = 200;
constexpr size_t kSnapshotCap = 220 * 1024 - 64;

void (*g_log)(const char*, ...) = nullptr;
#define RLOG(...)                                 \
    do {                                          \
        if (g_log) g_log("REPORT: " __VA_ARGS__); \
    } while (0)

wchar_t g_dir[MAX_PATH * 2];       // folder of the .asi, trailing backslash
wchar_t g_url[512];                // POST target
char g_urlA[512];
wchar_t g_bypass[128];
char g_id[40];
char g_ver[32];
unsigned long long (*g_menuOpenMs)() = nullptr;  // GH #228/#238: menu::ReportAnchorMs
bool g_steamWanted = true;
bool g_started = false;

std::string g_user, g_pc, g_profile;  // scrub names (UTF-8)

SRWLOCK g_lock = SRWLOCK_INIT;     // status + input ring
std::atomic<int> g_state{0};
char g_status[300] = "";

struct InputEv { ULONGLONG t; SYSTEMTIME st; char dev[4]; char what[12]; };
InputEv g_in[kInputCap];
int g_inHead = 0, g_inCount = 0;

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

// human #128257: the Report box attaches the Player log (Training [Record] PlayerLog / PlayerClock, menu row #128100) so a hold or
// slow-motion report carries the PAD / ACT / CLK timeline without the player sending Nioh3PlayerLog.txt by hand. Newest
// kPlayerLogCap bytes (whole lines), placed before the settings sections: the 256 KB body trim cuts the snapshot's END (module
// lists) first, so the log survives a large snapshot. No file (Player log never on) = snapshot unchanged.
constexpr size_t kPlayerLogCap = 64 * 1024;
std::string AttachPlayerLog(const std::string& snapshot, std::string log, bool cutFront, const char* fileTime) {
    if (log.empty()) return snapshot;
    if (cutFront) {  // the window starts mid-line: drop that partial line
        const size_t nl = log.find('\n');
        log.erase(0, nl == std::string::npos ? log.size() : nl + 1);
        if (log.empty()) return snapshot;
    }
    char head[200];
    snprintf(head, sizeof head, "\r\n-- player log (Nioh3PlayerLog.txt, %s%zu bytes, file written %s) --\r\n", cutFront ? "newest " : "",
             log.size(), fileTime && fileTime[0] ? fileTime : "?");
    std::string sec = head + log;
    if (sec.back() != '\n') sec += "\r\n";
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
std::string WithPlayerLog(const std::string& snapshot, const std::wstring& dir) {
    const std::wstring path = dir + L"Nioh3PlayerLog.txt";
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return snapshot;
    const unsigned long long size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    std::string log;
    if (!ReadAll(path.c_str(), log, kPlayerLogCap)) return snapshot;
    char when[40] = {};
    FILETIME lf{};
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lf) && FileTimeToSystemTime(&lf, &st))
        snprintf(when, sizeof when, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return AttachPlayerLog(snapshot, log, size > kPlayerLogCap, when);
}

}  // namespace

std::string AttachPatternSkips(const std::string& snapshot, const std::string& lines) {
    if (lines.empty()) return snapshot;
    std::string sec = "-- skipped features (pattern not found on this game build) --\r\n" + lines;
    if (sec.back() != '\n') sec += "\r\n";
    return sec + "\r\n" + snapshot;
}

std::string ReadPatternSkips(const std::wstring& dir, unsigned long pid) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd{};
    HANDLE f = FindFirstFileW((dir + L"*.skipped.txt").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return {};
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.push_back(fd.cFileName);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    std::sort(names.begin(), names.end());
    // #159466: every mod's named feature lines first, then the unnamed game-address lines, so a full buffer drops addresses only
    static char buf[32 * 1024];
    buf[0] = 0;
    std::vector<std::string> texts;
    for (const std::wstring& n : names) {
        std::string text;
        if (ReadAll((dir + n).c_str(), text, 32 * 1024)) texts.push_back(std::move(text));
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

void ReplaceAllCI(std::string& s, const std::string& what, const char* with) {
    if (what.size() < 2) return;
    const std::string lw = Lower(what);
    std::string ls = Lower(s);
    size_t pos = 0;
    const size_t wl = strlen(with);
    while ((pos = ls.find(lw, pos)) != std::string::npos) {
        s.replace(pos, what.size(), with);
        ls.replace(pos, what.size(), with);
        pos += wl;
    }
}

// ---- tails of the mod logs ------------------------------------------------------------------------------------------------
// GH #293: a roster mod's log is read where that mod writes it (layout 2: beside Mods\<Name>\<base>.dll; layout 1: the game root),
// not from EngineFix's own folder - report #293 (soul core form hid the player) carried no Boss Rematch / Training line at all.
// Any other file (EngineFix's own log, Nioh3ModEvents.jsonl) stays in g_dir.
std::wstring LogPath(const wchar_t* name) {
    for (const mod_roster::Mod& m : mod_roster::kMods) {
        if (!m.log || _wcsicmp(m.log, name) != 0) continue;
        roster_dirs::Seed();  // Report box only (never the crash path)
        wchar_t p[MAX_PATH * 2];
        if (roster_dirs::FilePath(m, name, g_dir, p, MAX_PATH * 2)) return p;
        break;
    }
    return std::wstring(g_dir) + name;
}
wchar_t g_sideRoot[MAX_PATH * 2];  // tests only: scan this folder for side logs instead of the game folder
std::vector<side_logs::Found> SideLogs(size_t maxN) { return side_logs::Scan(maxN, g_sideRoot); }  // 2.0.28, side_logs_scan.h
void TailLinesAt(const std::wstring& path, const char* mod, int maxLines, std::vector<std::string>& out);
void TailLines(const wchar_t* name, const char* mod, int maxLines, std::vector<std::string>& out) {
    TailLinesAt(LogPath(name), mod, maxLines, out);
}
void TailLinesAt(const std::wstring& path, const char* mod, int maxLines, std::vector<std::string>& out) {
    std::string data;
    if (!ReadAll(path.c_str(), data, 64 * 1024)) return;
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < data.size()) {
        size_t e = data.find('\n', start);
        if (e == std::string::npos) e = data.size();
        std::string ln = data.substr(start, e - start);
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        if (!ln.empty()) lines.push_back(ln.size() > 300 ? ln.substr(0, 300) : ln);
        start = e + 1;
    }
    const size_t from = lines.size() > (size_t)maxLines ? lines.size() - (size_t)maxLines : 0;
    for (size_t i = from; i < lines.size(); ++i)
        out.push_back(std::string("{\"mod\":") + JsonString(mod) + ",\"event\":\"log\",\"fields\":{\"line\":" + JsonString(Scrub(lines[i])) + "}}");
}

// human #174843 (report #199): the 40/80-line tails above are all spam (ACTLOG / HOLDPRESS / InvLog), so a Ki or Dark Realm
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
            all.push_back(ln.size() > 300 ? ln.substr(0, 300) : ln);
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
        if (keep) lines.push_back(std::move(all[i]));
    }
}
void KeyLinesAt(const std::wstring& path, const char* mod, int maxLines, std::string& out);
void KeyLines(const wchar_t* name, const char* mod, int maxLines, std::string& out) {
    KeyLinesAt(LogPath(name), mod, maxLines, out);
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
// #292: the previous session's key + STALL lines (Nioh3EngineFix-prev.log, kept at start by dllmain). A hang ended with Alt+F4
// is reported from the NEXT session, and its STALL lines live only in that file. Own section, before the settings sections.
std::string AttachPrevKeyLines(const std::string& snapshot, const std::string& prevText, const std::string& fileTime) {
    if (prevText.empty()) return snapshot;
    const std::string sec = logprev::SectionHeader(fileTime) + prevText;
    const size_t at = snapshot.find("\r\n-- mod settings (");
    if (at == std::string::npos) return snapshot + sec;
    return snapshot.substr(0, at) + sec + snapshot.substr(at);
}
std::string FileTimeText(const wchar_t* name) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW((std::wstring(g_dir) + name).c_str(), GetFileExInfoStandard, &fa)) return "";
    FILETIME lft;
    SYSTEMTIME st;
    if (!FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lft) || !FileTimeToSystemTime(&lft, &st)) return "";
    char b[32];
    snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}
std::string WithKeyLines(const std::string& snapshot) {
    std::string keyText;
    KeyLines(L"Nioh3Training.log", "Training", 60, keyText);
    KeyLines(L"Nioh3EngineFix.log", "EngineFix", 45, keyText);
    KeyLines(L"Nioh3BossRematch.log", "BossRematch", 30, keyText);  // GH #293: soul core form / player hide lines
    for (const side_logs::Found& f : SideLogs(8)) KeyLinesAt(f.path, side_logs::SideLogMod(f.name.c_str()).c_str(), 12, keyText);  // 2.0.28
    std::string prevText;
    KeyLines(L"Nioh3EngineFix-prev.log", "EngineFix-prev", 30, prevText);
    return AttachPrevKeyLines(AttachKeyLines(snapshot, keyText), prevText, FileTimeText(L"Nioh3EngineFix-prev.log"));
}

// GH #228: enemy AI decision lines (AILOG, [Report] AiLog, aitimer120.cpp) from the minutes BEFORE the mod menu opened.
// Players open the menu, then type for minutes; the 80-line log tail above then holds only menu-time lines (report #228:
// 5 s of AILOG, 300 s after the menu opened, enemies 21-29 m away), never the fight the report is about. This section keeps
// kAiLines AILOG lines stamped inside [menu open - kAiWindowS, menu open]: the newest kAiRecent in full, the rest spread evenly
// over the older part of the window (pc #192157: 220 newest lines covered only the last 21 s of a 3 min fight; AILOG writes up to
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
// menu_open_s from the perf JSON (perfsnap.cpp, only when the window froze at the menu open); 0 = none.
long long MenuOpenMs(const std::string& perfJson) {
    const size_t at = perfJson.find("\"menu_open_s\":");
    if (at == std::string::npos) return 0;
    const double s = atof(perfJson.c_str() + at + 14);
    return s > 0.0 && s < 86400.0 ? (long long)(s * 1000.0) : 0;
}
// GH #228 / pc #192103 / GH #238: the menu's own clock decides (ms since game time last ran before the Report box; 0 = it ran
// until the send, so the window ends now). perfsnap's menu_open_s only when there is no menu clock at all (older host).
long long PickMenuMs(bool haveClock, unsigned long long menuClockMs, const std::string& perfJson) {
    if (haveClock) return menuClockMs < 86400000ULL ? (long long)menuClockMs : 0;
    return MenuOpenMs(perfJson);
}
std::string WithAiLines(const std::string& snapshot, const SYSTEMTIME& now, long long menuMs) {
    const std::wstring path = std::wstring(g_dir) + L"Nioh3EngineFix.log";
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return snapshot;
    const unsigned long long size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    std::string tail;
    if (!ReadAll(path.c_str(), tail, kAiTailBytes)) return snapshot;
    const long long nowMs = ((now.wHour * 60LL + now.wMinute) * 60 + now.wSecond) * 1000 + now.wMilliseconds;
    return AttachAiLines(snapshot, AiLinesOf(tail, size > kAiTailBytes, nowMs, menuMs), menuMs);
}
// Mod log tails as events, newest last. 2.0.28: 40+30+25+40+5x6 side logs+70 = 235 (was 40+40+30+10+80; the old 60/40/40/20/80 was 240
// when every log existed); the final cap keeps the site limit whatever the sizes become (oldest = front go first).
std::vector<std::string> CollectEvents() {
    std::vector<std::string> events;
    TailLines(L"Nioh3ModEvents.jsonl", "Events", 40, events);
    TailLines(L"Nioh3Training.log", "Training", 30, events);
    TailLines(L"Nioh3BossRematch.log", "BossRematch", 25, events);
    // #123844: CamKi writes its camera history (one "CAM -0s ..." line a second) into its own log, so 40 lines = ~30 s of
    // camera plus its 10 s heartbeat lines. EF no longer asks CamKi's DLL for it (no Nioh3CamKiProbeCamLog lookup).
    TailLines(L"Nioh3CamKiProbe.log", "CamKiProbe", 40, events);
    // 2.0.28: the side mods' own logs (they wrote into Nioh3Training.log before): the newest 5 logs, 6 lines each
    for (const side_logs::Found& f : SideLogs(5)) TailLinesAt(f.path, side_logs::SideLogMod(f.name.c_str()).c_str(), 6, events);
    TailLines(L"Nioh3EngineFix.log", "EngineFix", 70, events);
    if (events.size() > kMaxEvents) events.erase(events.begin(), events.begin() + (std::ptrdiff_t)(events.size() - kMaxEvents));
    return events;
}

// ---- HTTP -----------------------------------------------------------------------------------------------------------------
struct HInt {
    HINTERNET h;
    explicit HInt(HINTERNET v) : h(v) {}
    ~HInt() { if (h) WinHttpCloseHandle(h); }
};

int Post(const std::string& body, std::string& reply) {
    reply.clear();
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof(u);
    wchar_t host[256] = {}, path[1024] = {};
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = path;
    u.dwUrlPathLength = 1024;
    if (!g_url[0] || !WinHttpCrackUrl(g_url, 0, 0, &u)) return -2;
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

// 1. the existing report text (same writer as the old Report row and the crash report) + the player log (human #128257)
std::string ReadSnapshot() {
    std::string snapshot;
#ifndef REPORTSEND_NO_CRASHREPORT
    char snapPath[MAX_PATH * 2] = {};
    if (crashreport::Snapshot(snapPath, sizeof snapPath))
        ReadAll((std::wstring(g_dir) + L"Nioh3EngineFix-report-latest.txt").c_str(), snapshot, 200 * 1024);
#endif
    if (snapshot.empty()) snapshot = "(no snapshot: [Debug] CrashReport is off or the writer failed)";
    snapshot = WithPlayerLog(snapshot, g_dir);  // human #128257
    snapshot = AttachPatternSkips(snapshot, ReadPatternSkips(g_dir, GetCurrentProcessId()));  // #159253
    snapshot = WithKeyLines(snapshot);  // human #174843; a text section, not events (#174910)
    return snapshot;
}

// 2. recent event log: CollectEvents() above (mod log tails, newest last, capped at the site's kMaxEvents; #174910)

// the menu input ring (oldest first), one JSON event per entry
void CollectMenuInput(std::vector<std::string>& input) {
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i < g_inCount; ++i) {
        const InputEv& e = g_in[(g_inHead - g_inCount + i + kInputCap) % kInputCap];
        input.push_back(std::string("{\"t\":\"") + Stamp(e.st, false) + "\",\"event\":\"menu\",\"fields\":{\"dev\":\"" + e.dev +
                        "\",\"what\":\"" + e.what + "\",\"edge\":\"down\"}}");
    }
    ReleaseSRWLockShared(&g_lock);
}

std::string JoinComma(const std::vector<std::string>& items) {
    std::string all;
    for (size_t i = 0; i < items.size(); ++i) all += (i ? "," : "") + items[i];
    return all;
}

// #64888: prefer the full input ring (pad edges, hotkeys, menu choices); last 400, oldest first
void PreferInputRing(std::string& inAll, int& inN) {
    static char ring[160 * 1024];
    const int bytes = inputlog::WriteTail(ring, (int)sizeof ring, 400);
    const int n = inputlog::Count() < 400 ? inputlog::Count() : 400;
    if (bytes > 0 && n > 0) { inAll = ring; inN = n; }
}

// #97638: performance snapshot (last ~10 s fps / 1 % low / CPU-GPU bound / hardware / settings), fresh on this thread
std::string PerfSnapshot() {
    std::string perf;
    static char pj[8192];
    const size_t pn = crashupload::PerfJson(pj, sizeof pj, false);
    if (pn > 1 && pn + 1 < sizeof pj) perf = Scrub(std::string(pj, pn));
    return perf;
}

// BuildBody trims the snapshot first; still over the cap with an empty snapshot: drop the oldest events (a quarter at a time)
std::string BuildCapped(const Job& job, const std::string& snapshot, std::vector<std::string>& events, const std::string& inAll,
                        int inN, const std::string& perf, int& drop) {
    std::string full = BuildBody(g_id, g_ver, job.via, Scrub(job.text), Scrub(snapshot), JoinComma(events), (int)events.size(), inAll,
                                 inN, kBodyCap, perf);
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
    std::vector<std::string> events = CollectEvents(), input;
    CollectMenuInput(input);
    std::string inAll = JoinComma(input);
    int inN = (int)input.size();
    PreferInputRing(inAll, inN);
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

// ---- Steam gamepad text input (flat API exports of the steam_api64.dll the game already loaded) --------------------------
using SteamUtilsFn = void* (*)();
using ShowFn = bool (*)(void*, int, int, const char*, uint32_t, const char*);
using LenFn = uint32_t (*)(void*);
using GetFn = bool (*)(void*, char*, uint32_t);
class SteamCb;
using RegFn = void (*)(SteamCb*, int);

struct DismissedMsg { bool submitted; uint32_t length; uint32_t app; };
std::atomic<int> g_steamResult{0};  // 0 waiting, 1 submitted, 2 dismissed
std::atomic<uint32_t> g_steamLen{0};

// Same declaration order as Steam's CCallbackBase, so MSVC lays the vtable out the way steam_api64.dll calls it.
class SteamCb {
public:
    virtual void Run(void* p) {
        const DismissedMsg* m = static_cast<const DismissedMsg*>(p);
        g_steamLen = m ? m->length : 0;
        g_steamResult = m && m->submitted ? 1 : 2;
    }
    virtual void Run(void* p, bool, uint64_t) { Run(p); }
    virtual int GetCallbackSizeBytes() { return (int)sizeof(DismissedMsg); }
    uint8_t flags = 0;
    int id = 714;  // k_iSteamUtilsCallbacks + 14 = GamepadTextInputDismissed_t
};
SteamCb g_steamCb;
bool g_steamLooked = false, g_steamRegistered = false;
void* g_utils = nullptr;
ShowFn g_show = nullptr;
LenFn g_len = nullptr;
GetFn g_get = nullptr;

void LookSteam() {
    if (g_steamLooked) return;
    g_steamLooked = true;
    HMODULE m = GetModuleHandleW(L"steam_api64.dll");
    if (!m) { RLOG("steam_api64.dll is not loaded: built-in key grid only"); return; }
    static const char* kUtils[] = {"SteamAPI_SteamUtils_v010", "SteamAPI_SteamUtils_v009", "SteamAPI_SteamUtils_v008", "SteamUtils"};
    const char* used = "";
    for (const char* n : kUtils)
        if (auto f = reinterpret_cast<SteamUtilsFn>(GetProcAddress(m, n))) {
            __try { g_utils = f(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_utils = nullptr; }
            if (g_utils) { used = n; break; }
        }
    g_show = reinterpret_cast<ShowFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_ShowGamepadTextInput"));
    g_len = reinterpret_cast<LenFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextLength"));
    g_get = reinterpret_cast<GetFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextInput"));
    auto reg = reinterpret_cast<RegFn>(GetProcAddress(m, "SteamAPI_RegisterCallback"));
    if (g_utils && g_show && g_get && reg) {
        __try { reg(&g_steamCb, 714); g_steamRegistered = true; } __except (EXCEPTION_EXECUTE_HANDLER) { g_steamRegistered = false; }
    }
    RLOG("steam: utils %s %p, show %p, get %p, callback %s", used[0] ? used : "(none)", g_utils, (void*)g_show, (void*)g_get,
         g_steamRegistered ? "registered" : "not registered");
}

}  // namespace

// ---- public -------------------------------------------------------------------------------------------------------------
void SetScrubNamesForTest(const char* user, const char* pc, const char* profile) {
    g_user = user ? user : "";
    g_pc = pc ? pc : "";
    g_profile = profile ? profile : "";
}

std::string Scrub(const std::string& in) {
    std::string s = in;
    // path parts first: <drive>:\Users\<name>\..., \home\<name>, /home/<name>, /Users/<name>
    static const char* kMarks[] = {"\\users\\", "/users/", "/home/", "\\home\\"};
    std::string ls = Lower(s);
    for (const char* mk : kMarks) {
        const size_t ml = strlen(mk);
        size_t pos = 0;
        while ((pos = ls.find(mk, pos)) != std::string::npos) {
            const size_t a = pos + ml;
            size_t e = a;
            while (e < s.size() && !strchr("\\/\"'<>|\r\n\t", s[e])) ++e;
            if (e > a && s.compare(a, e - a, "<user>") != 0) {
                s.replace(a, e - a, "<user>");
                ls.replace(a, e - a, "<user>");
            }
            pos = a + 1;
        }
    }
    if (!g_profile.empty()) ReplaceAllCI(s, g_profile, "<user>");
    if (g_user.size() >= 3) ReplaceAllCI(s, g_user, "<user>");
    if (g_pc.size() >= 3) ReplaceAllCI(s, g_pc, "<pc>");
    // 17-digit Steam ids (7656119...)
    for (size_t i = 0; i + 17 <= s.size(); ++i) {
        if (s.compare(i, 7, "7656119") != 0 || (i && isdigit((unsigned char)s[i - 1]))) continue;
        size_t e = i;
        while (e < s.size() && isdigit((unsigned char)s[e])) ++e;
        if (e - i == 17) s.replace(i, 17, "<steamid>");
    }
    return s;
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
    g_menuOpenMs = info.menuOpenMs;
    snprintf(g_ver, sizeof g_ver, "%s", info.modVersion ? info.modVersion : "");
    DWORD n = GetModuleFileNameW(static_cast<HMODULE>(info.selfModule), g_dir, (DWORD)(sizeof(g_dir) / sizeof(g_dir[0])));
    while (n && g_dir[n - 1] != L'\\' && g_dir[n - 1] != L'/') --n;
    g_dir[n] = 0;
    wchar_t url[512] = {}, base[300] = {};
    if (info.iniPath) {
        GetPrivateProfileStringW(L"Report", L"ReportUrl", L"", url, 512, info.iniPath);
        GetPrivateProfileStringW(L"Report", L"Url", L"https://nioh3-mod-feedback.vercel.app", base, 300, info.iniPath);
        GetPrivateProfileStringW(L"Report", L"ReportBypass", L"", g_bypass, 128, info.iniPath);
        if (!g_bypass[0]) GetPrivateProfileStringW(L"Report", L"CrashBypass", L"", g_bypass, 128, info.iniPath);
        g_steamWanted = GetPrivateProfileIntW(L"Report", L"SteamKeyboard", 1, info.iniPath) != 0;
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
    wchar_t v[MAX_PATH * 2];
    if (GetEnvironmentVariableW(L"USERNAME", v, MAX_PATH * 2)) g_user = Utf8(v);
    if (GetEnvironmentVariableW(L"COMPUTERNAME", v, MAX_PATH * 2)) g_pc = Utf8(v);
    if (GetEnvironmentVariableW(L"USERPROFILE", v, MAX_PATH * 2)) g_profile = Utf8(v);
    if (crashupload::ShareData()) LoadInstallId(info.iniPath);  // opt-in: no install id until the player shares data
    g_started = true;
    RLOG("ready: endpoint %s, install id %.8s..., bypass %s, steam keyboard %d", g_urlA, g_id, g_bypass[0] ? "set" : "none",
         g_steamWanted ? 1 : 0);
}

bool Send(const char* playerText, const char* via, char* msg, size_t cap) {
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
    if (g_menuOpenMs) { job->haveClock = true; job->anchorMs = g_menuOpenMs(); job->takenAt = GetTickCount64(); }  // GH #238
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

void NoteInput(const char* dev, const char* what) {
    AcquireSRWLockExclusive(&g_lock);
    InputEv& e = g_in[g_inHead];
    e.t = GetTickCount64();
    GetLocalTime(&e.st);
    snprintf(e.dev, sizeof e.dev, "%s", dev ? dev : "");
    snprintf(e.what, sizeof e.what, "%s", what ? what : "");
    g_inHead = (g_inHead + 1) % kInputCap;
    if (g_inCount < kInputCap) ++g_inCount;
    ReleaseSRWLockExclusive(&g_lock);
}

bool SteamEnabled() {
    if (!g_steamWanted) return false;
    LookSteam();
    return g_utils && g_show && g_get;
}

bool SteamShow(const char* existing, unsigned maxChars) {
    if (!SteamEnabled()) return false;
    g_steamResult = 0;
    bool ok = false;
    __try {
        ok = g_show(g_utils, 0 /*normal*/, 1 /*multiple lines*/, "What just went wrong?", maxChars, existing ? existing : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
        g_steamWanted = false;
    }
    RLOG("steam ShowGamepadTextInput -> %d (callback %s)", ok ? 1 : 0, g_steamRegistered ? "registered" : "missing");
    return ok;
}

int SteamPoll(char* out, size_t cap) {
    const int r = g_steamResult.load();
    if (r == 0) return 0;
    g_steamResult = 0;
    if (r == 1 && out && cap) {
        out[0] = 0;
        bool ok = false;
        __try { ok = g_get(g_utils, out, (uint32_t)cap); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
        if (!ok) out[0] = 0;
        out[cap - 1] = 0;
        RLOG("steam keyboard submitted %u chars", (unsigned)strlen(out));
        return 1;
    }
    RLOG("steam keyboard dismissed");
    return 2;
}

std::string ReadOwnLog() {
    std::string log;
    if (g_dir[0]) ReadAll((std::wstring(g_dir) + L"Nioh3Reports\\reports.log").c_str(), log, 1u << 20);
    return log;
}

}  // namespace reportsend
