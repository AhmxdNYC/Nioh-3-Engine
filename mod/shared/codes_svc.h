// codes_svc.h - the service "codes" (shared/abi/codes_abi.h): share codes of every mod. The format is in codes_calc.h; here are the kinds that were added, the lock and the
// clipboard. Only the Menu tool includes it (tool_services.h), and the tests through common/tests/codes_fake.h: whoever does says whose clipboard it is (N3CODES_CLIP), so
// that no test touches the one of whoever builds.
#pragma once
#include <windows.h>
#include "codes_calc.h"

namespace codesvc {
inline CcBook g_book;
inline SRWLOCK g_lock = SRWLOCK_INIT;
inline wchar_t g_pasted[N3CODE_PASTE];  // under g_lock
struct Hold { Hold() { AcquireSRWLockExclusive(&g_lock); } ~Hold() { ReleaseSRWLockExclusive(&g_lock); } };
inline int32_t Fail(char* say, int32_t n, const char* t) { if (say && n > 0) snprintf(say, (size_t)n, "%s", t); return 0; }
inline int32_t Add(const N3CodeKind* k) { Hold h; return CcAdd(&g_book, k); }
inline int32_t Write(int32_t kind, N3CodeWalk w, void* d, char* out, int32_t cap) { Hold h; return CcWrite(&g_book, kind, w, d, out, cap); }
inline int32_t ReadIn(int32_t kind, const wchar_t* t, N3CodeWalk w, void* d, char* why, int32_t n) {  // g_lock is held
    const CcKind* k = CcKindAt(&g_book, kind);
    if (!k || !w || !t) return Fail(why, n, "Codes do not work right now.");
    const int r = CcRead(&g_book, k, t, w, d);
    if (r != CC_OK && why && n > 0) CcSay(&g_book, k, r, t, why, (size_t)n);
    return r == CC_OK;
}
inline int32_t Read(int32_t kind, const wchar_t* t, N3CodeWalk w, void* d, char* why, int32_t n) { Hold h; return ReadIn(kind, t, w, d, why, n); }
inline int32_t ClipGet(wchar_t* out, int32_t cap) { if (!out || cap < 1) return 0; for (int i = 0; i < 5; ++i, Sleep(5)) { if (N3CODES_CLIP::GetRaw(out, cap)) return 1; if (!N3CODES_CLIP::HasText()) break; } return 0; }
inline int32_t ClipRaw(const char* s) { if (!s) return 0; for (int i = 0; i < 10; ++i, Sleep(5)) if (N3CODES_CLIP::Put(s)) return 1; return 0; }  // another program has it for a moment
inline int32_t ClipLines(const char* m) {  // with the line breaks of Windows
    char t[CC_MESSAGE + 16]; int n = 0;
    for (; *m && n < CC_MESSAGE + 14; ++m) { if (*m == '\n') t[n++] = '\r'; t[n++] = *m; }
    t[n] = 0;
    return ClipRaw(t);
}
inline bool Own(const CcKind& k, const char* s) { wchar_t w[CC_MESSAGE]; int n = 0; for (; s[n] && n < CC_MESSAGE - 1; ++n) w[n] = (wchar_t)(unsigned char)s[n]; w[n] = 0; return k.own && k.own(w); }
inline int32_t ClipPut(const char* s) {  // a code of a kind with a format of its own gets the words too; any other text stays as it is
    if (!s) return 0;
    char m[CC_MESSAGE] = "";
    if (!s[strcspn(s, " \r\n\t")] && strlen(s) < N3CODE_TEXT) {
        Hold h;
        for (int i = 0; i < g_book.n && !m[0]; ++i) if (Own(g_book.k[i], s)) { CcMessage(&g_book, &g_book.k[i], "", s, m, sizeof m); if (!Own(g_book.k[i], m)) m[0] = 0; }
    }
    return m[0] ? ClipLines(m) : ClipRaw(s);
}
inline int32_t Copy(int32_t kind, N3CodeWalk w, void* d, char* say, int32_t n) {
    char code[N3CODE_TEXT], m[CC_MESSAGE]; int len;
    {
        Hold h;
        len = CcWrite(&g_book, kind, w, d, code, sizeof code);
        if (len) CcMessage(&g_book, CcKindAt(&g_book, kind), g_book.x.first, code, m, sizeof m);
    }
    if (!len) return Fail(say, n, "This is too long for a code.");
    if (!ClipLines(m)) return Fail(say, n, "The clipboard is in use by another program. Try again.");
    Fail(say, n, CcLong(m) > N3CODE_MESSAGE ? "Copied, but it is too long for one Discord message." : "Copied. Paste it to a friend.");
    return len;
}
inline int32_t Paste(int32_t kind, N3CodeWalk w, void* d, char* say, int32_t n) { Hold h; if (!ClipGet(g_pasted, N3CODE_PASTE)) g_pasted[0] = 0; return ReadIn(kind, g_pasted, w, d, say, n); }
inline int32_t Explain(int32_t kind, const wchar_t* t, char* why, int32_t n) {
    Hold h;
    const CcKind* k = CcKindAt(&g_book, kind);
    if (k && k->own && t && k->own(t)) return Fail(why, n, "");  // it is one
    return k && t && why && n > 0 ? CcSay(&g_book, k, CC_NOCODE, t, why, (size_t)n) : Fail(why, n, "Codes do not work right now.");
}
inline const N3CodesApi kCodes = {N3_SVC_HDR(N3CodesApi, N3_CODES_VERSION), Add, Write, Read, Copy, Paste, ClipGet, ClipPut, Explain};
}  // namespace codesvc
