#pragma once
// help_wrap.h - word-wrap for the mod menu's help lines (TASK #193290: help was cut at 57 chars with '..').
// Pure, no allocation, no Windows headers: tests/help_wrap_test.cpp covers it offline.
#include <cstddef>
#include <cstring>

namespace helpwrap {

constexpr size_t kLineCap = 128;  // bytes per output line (cols must be < kLineCap; fits wide panels up to 104 cols)

// Wrap text into at most maxLines lines of at most cols characters. Breaks at spaces; a word longer than a line is split hard.
// When text is still left after the last allowed line, that line ends with '..' (still within cols). Returns the line count
// (0 for empty / all-space text).
inline int Wrap(const char* s, size_t cols, int maxLines, char (*out)[kLineCap]) {
    if (!s || !out || maxLines <= 0) return 0;
    if (cols >= kLineCap) cols = kLineCap - 1;
    if (cols < 3) cols = 3;
    size_t pos = 0;
    size_t len = strlen(s);
    while (len && s[len - 1] == ' ') --len;  // trailing spaces never force a '..'
    int n = 0;
    while (n < maxLines) {
        while (pos < len && s[pos] == ' ') ++pos;
        if (pos >= len) break;
        size_t rest = len - pos;
        const bool last = n == maxLines - 1;
        if (rest <= cols) {  // the remainder fits on this line
            memcpy(out[n], s + pos, rest);
            out[n][rest] = 0;
            ++n;
            pos = len;
            break;
        }
        // more text than fits: on the last allowed line leave room for '..'
        const size_t room = last ? cols - 2 : cols;
        size_t end = 0;  // exclusive end of this line's text
        size_t next = 0;
        // a space at pos+room means the first 'room' chars end on a word boundary
        for (size_t i = pos + room; i > pos; --i)
            if (s[i] == ' ') { end = i; next = i + 1; break; }
        if (!end) { end = pos + room; next = end; }  // one word longer than the line: hard split
        while (end > pos && s[end - 1] == ' ') --end;
        size_t k = end - pos;
        memcpy(out[n], s + pos, k);
        if (last) { memcpy(out[n] + k, "..", 2); k += 2; }
        out[n][k] = 0;
        ++n;
        pos = next;
        if (last) break;
    }
    return n;
}

}  // namespace helpwrap
