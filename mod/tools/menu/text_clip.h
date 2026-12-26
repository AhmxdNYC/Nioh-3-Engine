// text_clip.h - the Windows clipboard as plain text, for the menu's input box and its copy rows. Never waits: another program holding the
// clipboard is an ordinary "try again".
#pragma once
#include <windows.h>
#include <cstring>
#include <string>

namespace textclip {
inline bool HasText() { return IsClipboardFormatAvailable(CF_UNICODETEXT) != 0; }
inline bool GetRaw(wchar_t* out, int cap) {  // as it is, at most cap - 1 characters, always ends with 0; false = no text there, or in use
    int n = 0;
    out[0] = 0;
    if (!HasText() || !OpenClipboard(nullptr)) return false;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        const int have = (int)(GlobalSize(h) / sizeof(wchar_t));
        if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) {
            while (n < have && n < cap - 1 && p[n]) { out[n] = p[n]; ++n; }
            GlobalUnlock(h);
        }
    }
    out[n] = 0;
    CloseClipboard();
    return n > 0;
}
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
    std::wstring w(8192, 0);
    out = GetRaw(w.data(), (int)w.size()) ? Clean(w.c_str(), max) : std::string();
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
