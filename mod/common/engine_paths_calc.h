/* engine_paths_calc.h - the install layout rules, pure (no Win32, C and C++). Twins: release/engine_layout.py and
   launcher/shrine/EngineLayout.cs; all three are checked against release/tests/engine_layout_vectors.tsv.
     classic  <game>\Common\Core.dll is a file (every install up to 2.0.28 and a zip unpacked into the game folder)
     tidy     else <game>\Nioh3Engine\Common\Core.dll or <game>\Nioh3Engine\Nioh3Engine.ini is a file
              (the ini alone: Core.dll was quarantined; a repair must not fall back to the game folder)
     classic  otherwise (not installed yet)
   engine root = <game>\ (classic) or <game>\Nioh3Engine\ (tidy). mods root = <engine>\Mods\, or in tidy the folder named by
   [Paths] ModsFolder in <engine>\Nioh3Engine.ini when that is usable and there. */
#ifndef N3_ENGINE_PATHS_CALC_H
#define N3_ENGINE_PATHS_CALC_H
#include <stddef.h>
#include <string.h>
#include <wchar.h>

#define N3P_FOLDER L"Nioh3Engine\\"
#define N3P_MODS_MAX 180 /* characters: leaves room for Tools\<Name>\<file>.tmp below MAX_PATH, which the modules' buffers use */

static __inline int N3P_IsTidy(int classicCore, int tidyCore, int tidyIni) { return !classicCore && (tidyCore || tidyIni); }

static __inline int N3P_Hex(wchar_t c) {
    return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
}

/* [Paths] ModsFolder value -> an absolute folder with one trailing backslash. The value is plain text; every character outside
   ASCII (and '%' itself) is written as %XX of its UTF-8 bytes, so the ini reads the same under any Windows language and Wine.
   Returns the length, 0 = not usable (empty, relative, a bare drive, ".." in it, too long): the caller uses <engine>\Mods\. */
static __inline size_t N3P_ModsFolder0(const wchar_t* raw, wchar_t* out, size_t cap) {
    size_t n = 0, i = 0, e;
    if (!raw || !out || !cap) return 0;
    out[0] = 0;
    e = wcslen(raw);
    while (e && (raw[e - 1] == L' ' || raw[e - 1] == L'\t' || raw[e - 1] == L'"')) --e;
    while (i < e && (raw[i] == L' ' || raw[i] == L'\t' || raw[i] == L'"')) ++i;
    while (i < e) {
        unsigned cp = raw[i];
        size_t used = 1;
        if (cp == L'%' && i + 3 <= e && N3P_Hex(raw[i + 1]) >= 0 && N3P_Hex(raw[i + 2]) >= 0) {
            unsigned b = (unsigned)(N3P_Hex(raw[i + 1]) * 16 + N3P_Hex(raw[i + 2]));
            int more = b < 0x80 ? 0 : b >= 0xC2 && b < 0xE0 ? 1 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xF0 && b < 0xF5 ? 3 : -1, k;
            if (more < 0) return 0;
            used = 3;
            cp = more == 0 ? b : more == 1 ? (b & 0x1F) : more == 2 ? (b & 0x0F) : (b & 0x07);
            for (k = 0; k < more; ++k, used += 3) {
                int h, l;
                if (i + used + 3 > e) return 0;
                h = N3P_Hex(raw[i + used + 1]);
                l = N3P_Hex(raw[i + used + 2]);
                if (raw[i + used] != L'%' || h < 0 || l < 0 || ((h * 16 + l) & 0xC0) != 0x80) return 0;
                cp = (cp << 6) | (unsigned)((h * 16 + l) & 0x3F);
            }
        }
        i += used;
        if (n + 4 > cap) return 0;
        if (cp < 0x20 || cp > 0x10FFFF) return 0;
        if (cp == '/') cp = '\\';
        if (cp == '\\' && n > 1 && out[n - 1] == L'\\') continue; /* doubled; the \\server start keeps both */
        if (cp >= 0x10000) {
            out[n++] = (wchar_t)(0xD800 + ((cp - 0x10000) >> 10));
            out[n++] = (wchar_t)(0xDC00 + ((cp - 0x10000) & 0x3FF));
        } else out[n++] = (wchar_t)cp;
    }
    while (n && out[n - 1] == L'\\') --n;
    out[n] = 0;
    if (n < 4 || n > N3P_MODS_MAX) return 0;
    if (!((((out[0] | 32) >= L'a' && (out[0] | 32) <= L'z') && out[1] == L':' && out[2] == L'\\') ||
          (out[0] == L'\\' && out[1] == L'\\' && out[2] != L'\\'))) return 0;
    if (wcsstr(out, L"\\..\\") || (n >= 3 && wcscmp(out + n - 3, L"\\..") == 0)) return 0;
    if (n + 2 > cap) return 0;
    out[n++] = L'\\';
    out[n] = 0;
    return n;
}
static __inline size_t N3P_ModsFolder(const wchar_t* raw, wchar_t* out, size_t cap) {
    const size_t n = N3P_ModsFolder0(raw, out, cap);
    if (!n && out && cap) out[0] = 0;
    return n;
}

/* Where a package path ("Mods\X\X.dll", "Common\Core.dll", "dinput8.dll") belongs. Roots end with a backslash.
   0 = does not fit. The two files the ASI loader needs stay in the game folder; Mods\ goes to the mods root; the rest to the engine root. */
static __inline int N3P_Target(const wchar_t* game, const wchar_t* engine, const wchar_t* mods, const wchar_t* rel, wchar_t* out, size_t cap) {
    const wchar_t* base = engine;
    wchar_t low[16];
    size_t i, a, b;
    for (i = 0; i < 15 && rel[i]; ++i) low[i] = rel[i] >= L'A' && rel[i] <= L'Z' ? (wchar_t)(rel[i] + 32) : rel[i] == L'/' ? L'\\' : rel[i];
    low[i] = 0;
    if (wcsncmp(low, L"mods\\", 5) == 0) { base = mods; rel += 5; }
    else if (wcscmp(low, L"dinput8.dll") == 0 || wcscmp(low, L"nioh3engine.asi") == 0) base = game;
    a = wcslen(base);
    b = wcslen(rel);
    if (a + b + 1 > cap) return 0;
    memcpy(out, base, a * sizeof(wchar_t));
    for (i = 0; i <= b; ++i) out[a + i] = rel[i] == L'/' ? L'\\' : rel[i];
    return 1;
}
#endif
