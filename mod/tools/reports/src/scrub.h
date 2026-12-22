// scrub.h - what is private on this PC (scrub_calc.h has the rules). Filled once, before anything is written; read-only after that.
#pragma once
#include <windows.h>
#include "scrub_calc.h"

namespace scrub {

inline Table& Mine() { static Table t; return t; }

inline void Fill(Table& t, const wchar_t* gameDir) {
    auto utf8 = [](const wchar_t* w, char (&out)[1200]) {
        if (!w || WideCharToMultiByte(CP_UTF8, 0, w, -1, out, sizeof out, nullptr, nullptr) <= 0) out[0] = 0;
    };
    char v[1200];
    t.n = 0;
    // The loader passes a mod's folder in its short form ("SPIELE~1") when it has letters the code page lacks, so both forms are ours.
    auto folder = [&](const wchar_t* dir, Kind kind) {
        utf8(dir, v);
        t.Path(v, kind);
        wchar_t w[600];
        for (auto form : {&GetShortPathNameW, &GetLongPathNameW}) {
            const DWORD l = dir && *dir ? form(dir, w, 600) : 0;
            if (!l || l >= 600) continue;
            utf8(w, v);
            t.Path(v, kind);
        }
    };
    folder(gameDir, kGame);
    struct Source { const wchar_t* env; Kind kind; };
    // Under Proton USERNAME is "steamuser"; the others name the Linux account when Wine hands them on.
    for (const Source& s : {Source{L"USERPROFILE", kProfile}, Source{L"HOME", kProfile}, Source{L"USERNAME", kUser}, Source{L"USER", kUser},
                            Source{L"LOGNAME", kUser}, Source{L"WINEUSERNAME", kUser}, Source{L"COMPUTERNAME", kPc}}) {
        wchar_t w[400] = {};
        const DWORD l = GetEnvironmentVariableW(s.env, w, 400);
        if (!l || l >= 400) continue;
        if (s.kind == kProfile) { folder(w, s.kind); continue; }
        utf8(w, v);
        t.Name(v, s.kind);
    }
}
inline void Mine(const char* in, char* out, size_t cap) { if (out && cap) Text(Mine(), in, out, cap); }

}  // namespace scrub
