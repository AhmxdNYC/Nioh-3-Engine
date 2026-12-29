// advanced_page_calc.h - the Advanced page of the Enemy AI tab: which row is what, the codes from the clipboard, the slider steps. Pure: tests/ai/advanced_page_test.c.
#pragma once
#include <string.h>
enum { ADV_SAME = 1, ADV_RANDOM, ADV_KEEP, ADV_NEW, ADV_MASTER, ADV_PASTE, ADV_COPY, ADV_COOL, ADV_FOLLOW, ADV_GROUP, ADV_TRAVEL };
#define ADV_PAGE_TRAVEL 2   // the bosses to travel to; their rows are ADV_BOSS + number
#define ADV_BOSS 1000
#define ADV_CODES 256
// The codes in a pasted text: letters, digits and dashes stay, everything else is a space between two codes. 0 = no code in it (one starts with W or E and has a dash)
static int AdvCodes(const wchar_t* in, char* out, int cap) {
    int n = 0, start = 0, good = 0; out[0] = 0;
    for (;; ++in) {
        wchar_t c = *in; if (c >= 'a' && c <= 'z') c = (wchar_t)(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') { if (n + 2 >= cap) return 0; out[n++] = (char)c; out[n] = 0; continue; }
        if (n > start) { if ((out[start] == 'W' || out[start] == 'E') && strchr(out + start, '-')) { good = 1; out[n++] = ' '; } else n = start; out[n] = 0; start = n; }   // a word that is no code is left out
        if (!*in) break;
    }
    while (n && out[n - 1] == ' ') out[--n] = 0;
    return good ? n : 0;
}
static int AdvPct(int v, int dir) { v = dir ? v + 10 * dir : 100; return v < 10 ? 10 : v > 400 ? 400 : v; }   // dir 0 = A: the default
