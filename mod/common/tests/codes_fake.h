// codes_fake.h - the Menu tool's share codes for a mod's test, with a clipboard of the test's own (g_clip): never the one of whoever builds it. C++.
#pragma once
#include <windows.h>
#include "../../n3engine/src/core_api.h"  // before n3svc.h
namespace fakeclip {
inline wchar_t g_clip[16384];
inline volatile int g_busy;  // so many tries fail
inline bool HasText() { return g_clip[0] != 0; }
inline bool GetRaw(wchar_t* out, int cap) { if (g_busy > 0) { --g_busy; return false; } int n = 0; for (; n < cap - 1 && g_clip[n]; ++n) out[n] = g_clip[n]; out[n] = 0; return n > 0; }
inline bool Put(const char* s) { if (g_busy > 0) { --g_busy; return false; } int n = 0; for (; s[n] && n < 16383; ++n) g_clip[n] = (wchar_t)(unsigned char)s[n]; g_clip[n] = 0; return true; }
inline void Set(const wchar_t* s) { int n = 0; for (; s[n] && n < 16383; ++n) g_clip[n] = s[n]; g_clip[n] = 0; }
inline const wchar_t* Code() { const wchar_t* p = wcsrchr(g_clip, L'\n'); return p ? p + 1 : g_clip; }  // the last line of a copied message
}  // namespace fakeclip
#define N3CODES_CLIP fakeclip
#include "../../shared/codes_svc.h"
