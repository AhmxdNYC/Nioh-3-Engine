// Pure helper, no Windows headers (tests/logtag_strip_test.cpp).
#pragma once
#include <cstring>
#include <cstddef>

// 2.0.28 log tags: "[12:00:00.123] [training][info][rush] FIGHT ..." -> "[12:00:00.123] FIGHT ..." so the 120-char site cap keeps
// the message, not ~30 chars of tags (the report index maps untagged lines by mod + keyword, tools/triage/schema.md).
inline const char* StripLogTags(const char* in, char* out, size_t cap) {
    if (!in || in[0] != '[' || cap < 2) return in ? in : "";
    const char* e = strchr(in, ']');
    if (!e || e[1] != ' ' || e[2] != '[') return in;
    const char* t = e + 2;
    int groups = 0;
    while (*t == '[') {
        const char* c = strchr(t, ']');
        if (!c || c - t > 25) return in;
        t = c + 1;
        ++groups;
    }
    if (groups < 2) return in;  // one "[x]" group is message text, not the tag prefix
    while (*t == ' ') ++t;
    size_t n = (size_t)(e + 2 - in);
    if (n >= cap) return in;
    memcpy(out, in, n);
    size_t m = strlen(t);
    if (n + m >= cap) m = cap - 1 - n;
    memcpy(out + n, t, m);
    out[n + m] = 0;
    return out;
}
