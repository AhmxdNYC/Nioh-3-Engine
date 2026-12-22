// savelock_calc.h - is the owner of a library's operation.lock really gone? Pure; tests/saves_calc_test.cpp.
// The file holds "<process id> <its start time>". Engine Fix and the Python helpers wrote the process id alone.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace savelock {

struct Owner { uint32_t pid = 0; uint64_t start = 0; };  // start: FILETIME ticks, 0 = the file does not say
struct Seen {                                            // the process with that id, now
    bool none = false;                                   // Windows says there is none
    bool ended = false;                                  // it is over, only its id is still kept
    uint64_t start = 0;                                  // 0 = could not be read
};
constexpr uint64_t kSecond = 10000000;

inline std::string Text(const Owner& o) {
    char b[48];
    snprintf(b, sizeof b, "%u %llu", o.pid, (unsigned long long)o.start);
    return b;
}
// "123" or "123 456", digits only; anything else = false
inline bool Read(const std::string& s, Owner& o) {
    uint64_t v[2] = {0, 0};
    int n = 0;
    size_t i = 0;
    for (; n < 2 && i < s.size(); ++n) {
        const size_t from = i;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
            if (i - from >= 19) return false;
            v[n] = v[n] * 10 + (uint64_t)(s[i] - '0');
        }
        if (i == from) return false;
        if (n == 0 && i < s.size()) { if (s[i] != ' ' || ++i == s.size()) return false; }
    }
    if (i != s.size() || !v[0] || v[0] > 0xFFFFFFFFu) return false;
    o.pid = (uint32_t)v[0];
    o.start = v[1];
    return true;
}
// true only when it is certain. written = the lock file's own time, for a lock that does not say when its owner started: a process that
// started after the lock was made did not make it.
inline bool Gone(const Owner& o, const Seen& p, uint64_t written) {
    if (p.none || p.ended) return true;
    if (!p.start) return false;
    if (o.start) return p.start != o.start;
    return written && p.start > written + 2 * kSecond;
}

}  // namespace savelock
