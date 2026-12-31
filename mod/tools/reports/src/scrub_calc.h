// scrub_calc.h - the one scrubber of everything a report sends: the typed report, the crash record, the texts of other modules, the log
// ring. Mod Forge has the same rules (launcher/shrine/ForgeReport.cs ForgeScrub, linux/shrine_report.py), and so has the capture script
// (tools/Nioh3-Emergency-Capture.cmd). tests/scrub_cases.json runs through all of them: a rule changes there first.
//
// One pass from left to right; at each place the first that fits:
//  1. our own placeholders stay, so scrubbing twice changes nothing and an account named "User" or "red" is fine;
//  2. a mail address -> <mail> (mail_scrub_calc.h);
//  3. the game folder -> <game>, a profile outside a users folder -> <user>;
//  4. the name after \Users\, \home\, \run\media\ and a \media\ at the root -> <user>: up to the next character that no folder name has.
//     Not up to an apostrophe: O'Brien. userdata\<number> (a Steam account) -> <steamid>;
//  5. the account names and the PC name, in any case, as whole words: not next to a letter, a digit or "_";
//  6. a 17-digit Steam id -> <steamid>.
// Slashes: either kind, any number (JSON text doubles them). A letter outside ASCII in a name also fits what a log makes of it: "?", the
// replacement character, a lone byte of the PC's code page, "\u00e9".
// Pure, no allocation (crash path).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "mail_scrub_calc.h"

namespace scrub {

inline char Low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
inline bool Word(char c) { return mail_scrub::Alnum(c) || c == '_'; }
inline bool Sep(char c) { return c == '\\' || c == '/'; }
inline bool Digit(char c) { return c >= '0' && c <= '9'; }
inline size_t Seps(const char* s) { size_t n = 0; while (Sep(s[n])) ++n; return n; }
inline bool Starts(const char* s, const char* p) {
    for (; *p; ++s, ++p)
        if (!*s || Low(*s) != Low(*p)) return false;
    return true;
}

// The character at s, 0 = not valid UTF-8 (then n = 1).
inline uint32_t Point(const char* s, size_t* n) {
    const unsigned char* u = (const unsigned char*)s;
    *n = 1;
    if (u[0] < 0x80) return u[0];
    const int len = u[0] >= 0xC2 && u[0] <= 0xDF ? 2 : (u[0] & 0xF0) == 0xE0 ? 3 : u[0] >= 0xF0 && u[0] <= 0xF4 ? 4 : 0;
    if (!len) return 0;
    uint32_t c = u[0] & (0x7F >> len);
    for (int i = 1; i < len; ++i) {
        if ((u[i] & 0xC0) != 0x80) return 0;
        c = c << 6 | (u[i] & 0x3F);
    }
    *n = (size_t)len;
    return c;
}
// Small letters of the scripts that have two cases, as far as account names go: Latin, Greek, Cyrillic.
inline uint32_t LowPoint(uint32_t c) {
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177) || (c >= 0x460 && c <= 0x481) ||
        (c >= 0x48A && c <= 0x4BF) || (c >= 0x1E00 && c <= 0x1EFF)) return c | 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c + (c & 1);
    return c == 0x178 ? 0xFF : c;
}
// What a log can make of one letter outside ASCII: its length, 0 = none.
inline size_t Lost(const char* s) {
    if (*s == '?') return 1;
    if (*s == '\\' && s[1] == 'u' && mail_scrub::Hex(s[2]) && mail_scrub::Hex(s[3]) && mail_scrub::Hex(s[4]) && mail_scrub::Hex(s[5])) return 6;
    size_t n;
    const uint32_t c = Point(s, &n);
    return c == 0xFFFD ? n : !c && (unsigned char)*s >= 0x80 ? 1 : 0;
}

// How much of s is this private value; 0 = it is not there. Its end must be the end of a word.
inline size_t Match(const char* s, const char* value) {
    size_t i = 0;
    int plain = 0;  // letters and digits of the value: without some, "???" would be a name
    for (const char* v = value; *v; ++v) plain += mail_scrub::Alnum(*v);
    for (const char* v = value; *v;) {
        if (Sep(*v)) {
            const size_t n = Seps(s + i);
            if (!n) return 0;
            i += n;
            v += Seps(v);
        } else if ((unsigned char)*v < 0x80) {
            if (Low(s[i]) != Low(*v)) return 0;
            ++i, ++v;
        } else {
            size_t same = 0, len = 0, points = 0;  // a run of them: the same letters, or as many lost ones
            bool equal = true;
            for (; (unsigned char)v[len] >= 0x80; ++points) {
                size_t a, b;
                const uint32_t want = Point(v + len, &a);
                if (equal) {
                    const uint32_t got = Point(s + i + same, &b);
                    equal = want && got && LowPoint(got) == LowPoint(want);
                    if (equal) same += b;
                }
                len += a;
            }
            if (!equal) {
                size_t lost = 0;
                same = 0;
                if (plain < 3) return 0;
                for (size_t n; lost < points * 4 && (n = Lost(s + i + same)) != 0; ++lost) same += n;
                if (!lost) return 0;
            }
            i += same;
            v += len;
        }
    }
    return Word(s[i]) ? 0 : i;
}

// Length of the placeholder at s, 0 = none.
inline size_t Placeholder(const char* s) {
    if (*s != '<' && *s != '%' && *s != '$') return 0;
    for (const char* p : {"<user>", "<pc>", "<steamid>", "<mail>", "<game>", "<redacted>", "%USERPROFILE%"})
        if (Starts(s, p)) return strlen(p);
    return Starts(s, "$HOME") && !Word(s[5]) ? 5 : 0;
}

// The character before s[i] is part of a word. In JSON text the "n" of "\n" is not: a name at the start of a line is a whole word.
inline bool WordBefore(const char* s, size_t i) {
    if (!i || !Word(s[i - 1])) return false;
    return mail_scrub::EscapeTail(s, i - 1) != 1 && !(i >= 6 && mail_scrub::EscapeTail(s, i - 5) == 5);
}

// A folder whose next part is private, at s[i]: how much of it stays (0 = none), the private part behind it, and its placeholder.
inline size_t Folder(const char* s, size_t i, size_t* name, const char** to) {
    if (i && Sep(s[i - 1])) return 0;
    const size_t lead = Seps(s + i);
    size_t p = i + lead;
    auto part = [&](const char* word) {
        const size_t n = strlen(word);
        if (!Starts(s + p, word) || !Sep(s[p + n])) return false;
        p += n + Seps(s + p + n);
        return true;
    };
    *to = "<user>";
    bool hit;
    if (!lead) hit = !WordBefore(s, i) && part("run") && part("media");
    else {
        const char before = i ? s[i - 1] : ' ';  // of a folder that contains it: another "media", not the one of the system
        const bool root = !Word(before) && (unsigned char)before < 0x80 && before != '.' && before != '-' && before != ')';
        hit = part("users") || part("home") || (part("run") ? part("media") : root && part("media"));
        if (!hit && part("userdata")) {
            size_t n = 0;
            while (Digit(s[p + n])) ++n;
            *name = n;
            *to = "<steamid>";
            return n >= 5 ? p - i : 0;
        }
    }
    if (!hit) return 0;
    size_t e = p;
    for (; s[e]; ++e) {
        if (s[e] == '\\' && Lost(s + e) == 6) { e += 5; continue; }  // a letter of the name in JSON text
        if (strchr("\\/\"<>|:*\r\n\t", s[e])) break;
    }
    *name = e - p;
    return e > p ? p - i : 0;
}

// ---- what is private on this PC ---------------------------------------------------------------------------------------------
enum Kind { kGame, kProfile, kUser, kPc };
struct Entry { char from[620]; Kind kind; };
struct Table {
    Entry e[24];
    int n = 0;
    void Add(const char* value, size_t len, Kind kind) {
        while (len && Sep(value[len - 1])) --len;
        if (len < 3 || len >= sizeof e[0].from || n >= (int)(sizeof e / sizeof e[0])) return;
        char v[sizeof e[0].from];
        memcpy(v, value, len);
        v[len] = 0;
        for (int i = 0; i < n; ++i)
            if (!strcmp(e[i].from, v)) return;
        int at = n++;  // longest first: the folder before the name in it
        for (; at && strlen(e[at - 1].from) < len; --at) e[at] = e[at - 1];
        memcpy(e[at].from, v, len + 1);
        e[at].kind = kind;
    }
    // An account or PC name.
    void Name(const char* value, Kind kind) { if (value) Add(value, strlen(value), kind); }
    // The game folder or the profile. Its owner may have another name than the account (Proton: "steamuser"), so that is a name too.
    void Path(const char* value, Kind kind) {
        if (!value) return;
        bool owned = false;
        for (size_t i = 0; value[i]; ++i) {
            size_t name = 0;
            const char* to;
            const size_t keep = Folder(value, i, &name, &to);
            if (!keep || to[1] != 'u') continue;
            owned = true;
            if (!(name == 6 && Starts(value + i + keep, "public"))) Add(value + i + keep, name, kUser);
            i += keep + name - 1;
        }
        if (kind == kProfile && owned) return;  // "C:\Users\<user>" says more than "<user>"
        if (!strpbrk(value, "\\/") || strlen(value) < 4) return;
        Add(value, strlen(value), kind);
        if ((value[0] | 32) == 'z' && value[1] == ':' && Sep(value[2])) Add(value + 2, strlen(value + 2), kind);  // Proton's drive for "/"
    }
};

// put(text, length) = false: no more room.
template <class Put>
void Text(const Table& t, const char* in, Put&& put) {
    for (size_t i = 0; in && in[i];) {
        if (const size_t own = Placeholder(in + i)) {
            if (!put(in + i, own)) return;
            i += own;
            continue;
        }
        size_t keep = 0, gone = mail_scrub::At(in, i, &keep);
        const char* to = "<mail>";
        for (int k = 0; k < t.n && !gone; ++k) {
            const Entry& e = t.e[k];
            if (e.kind != kGame && e.kind != kProfile) continue;
            gone = Match(in + i, e.from);
            if (gone && Sep(e.from[0]) && i && (Word(in[i - 1]) || Sep(in[i - 1]))) gone = 0;  // the middle of another path
            to = e.kind == kGame ? "<game>" : "<user>";
        }
        if (!gone && (keep = Folder(in, i, &gone, &to)) == 0) gone = 0;
        for (int k = 0; k < t.n && !gone; ++k) {
            const Entry& e = t.e[k];
            if (e.kind != kUser && e.kind != kPc) continue;
            to = e.kind == kUser ? "<user>" : "<pc>";
            if ((gone = Match(in + i, e.from)) != 0 && WordBefore(in, i)) gone = 0;
        }
        if (!gone && in[i] == '7' && (!i || !Digit(in[i - 1])) && Starts(in + i, "7656119")) {
            size_t n = 0;
            while (Digit(in[i + n])) ++n;
            if (n == 17) gone = n, to = "<steamid>";
        }
        if (!gone) keep = 1;
        if (!put(in + i, keep) || (gone && !put(to, strlen(to)))) return;
        i += keep + gone;
    }
}

// Into a buffer (cap incl. NUL): cut behind the scrub, never before it.
inline void Text(const Table& t, const char* in, char* out, size_t cap) {
    size_t o = 0;
    Text(t, in, [&](const char* s, size_t n) {
        while (n && o + 1 < cap) out[o++] = *s++, --n;
        return n == 0;
    });
    if (cap) out[o] = 0;
}

}  // namespace scrub
