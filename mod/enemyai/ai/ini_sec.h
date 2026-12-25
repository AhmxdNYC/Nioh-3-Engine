// ini_sec.h - reads values from a section of an ini that is already in memory (GetPrivateProfileSectionA: "key=value" lines, a 0 after each, two at the end). Every GetPrivateProfileString call opens
// and reads the whole file again; the live settings are read some twelve at a time, so that is done once, on a thread of its own (ai_master.h). Pure: tests/ai/ini_sec_test.c.
#pragma once
#include <string.h>
#include <stdlib.h>
static int IsGet(const char* sec, const char* key, char* out, size_t cap) {   // length; 0 = empty or not there
    const size_t kl = strlen(key); out[0] = 0;
    for (const char* l = sec; *l; l += strlen(l) + 1) { const char* s = l; while (*s == ' ' || *s == '\t') ++s; if (_strnicmp(s, key, kl)) continue; s += kl; while (*s == ' ' || *s == '\t') ++s; if (*s != '=') continue;
        ++s; while (*s == ' ' || *s == '\t') ++s; size_t n = strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) --n; if (n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1] == s[0]) { ++s; n -= 2; }
        if (n >= cap) n = cap - 1; memcpy(out, s, n); out[n] = 0; return (int)n; }
    return 0; }
static int IsInt(const char* sec, const char* key, int def) { char b[32]; return IsGet(sec, key, b, sizeof b) ? atoi(b) : def; }
