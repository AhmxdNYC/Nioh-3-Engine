// crashredact.h - one redaction table for the crash writers (rewrite M3 step 6, I-F7), two profiles:
//   Report  crashreport's copied settings files: USERNAME / COMPUTERNAME / USERPROFILE, case-sensitive, every hit becomes
//           "<redacted>"; order = table order with the profile path swapped in front of the user name when it is longer.
//   Upload  crashupload's JSON record: the game folder, USERPROFILE, USERNAME, COMPUTERNAME, case-insensitive, each to its
//           own token (<game>, <user>, <pc>), longest first. crashupload's Scrub adds its user-folder and Steam id rules.
// Header-only so the offline test exes need no new source. Filled once at Start; read-only on the crash path.
#pragma once
#include <windows.h>
#include <cstring>
#include <cwchar>
#include <string>

namespace crashredact {

struct Entry { char from[300]; const char* to; size_t len; };
struct Table { Entry e[5]; int n = 0; };

// The private values, in Upload fill order; reportSlot = the Report profile's position before its longest-first swap.
struct Source { const wchar_t* env; const char* uploadTo; int reportSlot; };
inline constexpr Source kSources[] = {
    {L"USERPROFILE", "<user>", 2},
    {L"USERNAME", "<user>", 0},
    {L"COMPUTERNAME", "<pc>", 1},
};
constexpr int kSourceN = sizeof kSources / sizeof kSources[0];

// Report: 3 slots (empty when the variable is missing or 260+ chars); USERPROFILE before USERNAME if longer, else nothing
// would be left to match.
inline void FillReport(Table& t) {
    for (const Source& s : kSources) {
        Entry& d = t.e[s.reportSlot];
        wchar_t v[260] = {};
        DWORD len = GetEnvironmentVariableW(s.env, v, 260);
        d.from[0] = 0;
        d.to = "<redacted>";
        if (len && len < 260) WideCharToMultiByte(CP_UTF8, 0, v, -1, d.from, 260, nullptr, nullptr);
    }
    t.n = kSourceN;
    if (strlen(t.e[2].from) > strlen(t.e[0].from)) { Entry x = t.e[0]; t.e[0] = t.e[2]; t.e[2] = x; }
}
// Every occurrence of each 3+ char entry in l, entries in table order.
inline void ApplyReport(const Table& t, std::string& l) {
    for (int i = 0; i < t.n; ++i) {
        const char* id = t.e[i].from;
        if (!id[0] || strlen(id) < 3) continue;
        for (size_t k; (k = l.find(id)) != std::string::npos;) l.replace(k, strlen(id), t.e[i].to);
    }
}

// Upload: the game folder (trailing slash dropped) always, then each 3+ char variable under 300 chars; longest first.
// toUtf8(wide, out, cap) is the caller's converter.
template <class ToUtf8>
void FillUpload(Table& t, const wchar_t* gameDir, ToUtf8&& toUtf8) {
    t.n = 0;
    wchar_t gd[MAX_PATH * 2];
    wcsncpy_s(gd, gameDir, _TRUNCATE);
    size_t gl = wcslen(gd);
    if (gl && (gd[gl - 1] == L'\\' || gd[gl - 1] == L'/')) gd[gl - 1] = 0;
    toUtf8(gd, t.e[t.n].from, sizeof t.e[0].from);
    t.e[t.n].to = "<game>";
    t.e[t.n].len = strlen(t.e[t.n].from);
    ++t.n;
    for (const Source& s : kSources) {
        wchar_t v[300] = {};
        DWORD l = GetEnvironmentVariableW(s.env, v, 300);
        if (!l || l >= 300) continue;
        toUtf8(v, t.e[t.n].from, sizeof t.e[0].from);
        t.e[t.n].to = s.uploadTo;
        t.e[t.n].len = strlen(t.e[t.n].from);
        if (t.e[t.n].len >= 3) ++t.n;
    }
    for (int i = 0; i < t.n; ++i)  // longest first (the profile path before the bare name)
        for (int k = i + 1; k < t.n; ++k)
            if (t.e[k].len > t.e[i].len) { Entry x = t.e[i]; t.e[i] = t.e[k]; t.e[k] = x; }
}

}  // namespace crashredact
