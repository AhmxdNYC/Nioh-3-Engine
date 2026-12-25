// clip_text.h - the Windows clipboard as text, for a page that copies or pastes a code (Enemy AI's Advanced page, Combo Trials). C and C++. Never waits: another program
// holding the clipboard is an ordinary "try again". The same calls work under Wine / Proton. The text is whatever the player copied last: treat it as untrusted.
#ifndef N3_CLIP_TEXT_H
#define N3_CLIP_TEXT_H
#include <windows.h>
#include <string.h>
static inline int n3clip_get(wchar_t* out, int cap) {  // at most cap - 1 characters, always ends with 0; 1 = there is text
    int n = 0;
    out[0] = 0;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(0)) return 0;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const int have = (int)(GlobalSize(h) / sizeof(wchar_t));
        const wchar_t* p = (const wchar_t*)GlobalLock(h);
        if (p) { while (n < have && n < cap - 1 && p[n]) { out[n] = p[n]; ++n; } GlobalUnlock(h); }
    }
    out[n] = 0;
    CloseClipboard();
    return n > 0;
}
static inline int n3clip_put(const char* s) {  // ASCII; 1 = copied
    const size_t n = strlen(s) + 1;
    int ok = 0;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    if (!h) return 0;
    wchar_t* p = (wchar_t*)GlobalLock(h);
    if (p) { for (size_t i = 0; i < n; ++i) p[i] = (unsigned char)s[i]; GlobalUnlock(h); }
    if (p && OpenClipboard(0)) { EmptyClipboard(); ok = SetClipboardData(CF_UNICODETEXT, h) != 0; CloseClipboard(); }
    if (!ok) GlobalFree(h);
    return ok;
}
#endif
