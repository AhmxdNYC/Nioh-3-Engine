// text_word_calc.h - which 8-byte words of a crash (registers, stack, memory) may be sent: never one that is a piece of text, because
// that text can be a name or a folder and the scrub does not see it. Pure: known(value) = it points into memory of this process.
// Test: tests/text_word_test in reports_core_test.cpp.
#pragma once
#include <cstdint>

namespace text_word {

// A character of a name or a sentence in the scripts people write names in.
inline bool Letter(unsigned c) {
    return (c >= 0x20 && c <= 0x7e) || (c >= 0xa0 && c <= 0x17f) || (c >= 0x370 && c <= 0x6ff) || (c >= 0x900 && c <= 0x11ff) ||
           (c >= 0x1e00 && c <= 0x206f) || (c >= 0x3000 && c <= 0x9fff) || (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xff01 && c <= 0xffdc);
}
// Three printable bytes or more and nothing else, ASCII or UTF-16.
inline bool Ascii(uint64_t q) {
    int printable = 0;
    for (int b = 0; b < 8; ++b) {
        const unsigned c = (unsigned)(q >> (b * 8)) & 0xff;
        if (!c) continue;
        if (c < 0x20 || c > 0x7e) return false;
        ++printable;
    }
    return printable >= 3;
}
// Two UTF-16 letters or more, then nothing but zeros (the end of the text) or up to the end of the word.
inline bool Utf16(uint64_t q) {
    int n = 0;
    for (; n < 4; ++n) {
        const unsigned c = (unsigned)(q >> (n * 16)) & 0xffff;
        if (!c) break;
        if (!Letter(c)) return false;
    }
    return n >= 2 && (n == 4 || !(q >> (n * 16)));
}
// UTF-8 with at least one letter outside ASCII; the word may start or end in the middle of a letter.
inline bool Utf8(uint64_t q) {
    int n = 0, open = 0, high = 0, plain = 0;
    for (; n < 8; ++n) {
        const unsigned c = (unsigned)(q >> (n * 8)) & 0xff;
        if (!c) break;
        if (c >= 0x80 && c < 0xc0) {
            if (open) --open;
            else if (n > 2 || high != n) return false;  // only the end of a letter that began before the word
            ++high;
            continue;
        }
        if (open) return false;
        if (c >= 0xc2 && c <= 0xf4) open = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3, ++high;
        else if (c >= 0x20 && c <= 0x7e) ++plain;
        else return false;
    }
    return high && high + plain >= 4 && (n == 8 || (!open && !(q >> (n * 8))));
}

template <class Known>
bool IsText(uint64_t q, Known&& known) {
    if (Ascii(q)) return true;
    if (!Utf16(q) && !Utf8(q)) return false;
    return q < 0x100000000ull || q >= 0x800000000000ull || !known(q);  // an address of this process can look like letters
}

}  // namespace text_word
