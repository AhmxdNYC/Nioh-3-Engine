// text_clip.h - the Windows clipboard as plain text, for the menu's input box and its copy rows. Never waits: another program holding the
// clipboard is an ordinary "try again".
#pragma once
#include <windows.h>
#include <cstring>
#include <string>

namespace textclip {
// printable ASCII only (the menu font); line breaks and tabs become spaces
inline std::string Clean(const wchar_t* s, size_t max) {
    std::string o;
    for (; *s && o.size() < max; ++s) {
        const wchar_t c = *s;
        if (c == L'\r') continue;
        if (c == L'\n' || c == L'\t' || c == 0xA0) o += ' ';
        else if (c == 0x2010 || c == 0x2011 || c == 0x2012 || c == 0x2013 || c == 0x2014) o += '-';  // chat programs like to change dashes
        else if (c >= 32 && c < 127) o += (char)c;
    }
    size_t a = 0, b = o.size();
    while (a < b && o[a] == ' ') ++a;
    while (b > a && o[b - 1] == ' ') --b;
    return o.substr(a, b - a);
}
inline bool Get(std::string& out, size_t max) {  // false = no text there, or in use
    out.clear();
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(nullptr)) return false;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        const size_t cap = GlobalSize(h) / sizeof(wchar_t);
        if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) {
            size_t n = 0;
            while (n < cap && n < 8192 && p[n]) ++n;
            out = Clean(std::wstring(p, n).c_str(), max);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return !out.empty();
}
inline bool Put(const char* s) {  // ASCII
    const size_t n = strlen(s) + 1;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    if (!h) return false;
    if (wchar_t* p = (wchar_t*)GlobalLock(h)) {
        for (size_t i = 0; i < n; ++i) p[i] = (unsigned char)s[i];
        GlobalUnlock(h);
    }
    bool ok = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
        CloseClipboard();
    }
    if (!ok) GlobalFree(h);
    return ok;
}
}  // namespace textclip
