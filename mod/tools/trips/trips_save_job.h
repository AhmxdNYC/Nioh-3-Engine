// trips_save_job.h - the game's own "a save is under way", read instead of guessed by a fixed time. Pure: code bytes in, places out. The user: trips_writers.h.
// A save (2.02 and 3.00 / 3.01 alike): the autosave calls the save manager on the game's thread. That copies the character into a waiting list (manager +18h
// .. +20h) and starts the save job when none runs: the entry leaves the list, and the job's busy byte is set, both inside that call. The save thread writes the
// file and, from 3.00 on, the rolling backups, in ONE function: the writer's call, then straight on the backups' call. Only when that function has returned is
// the job over, and the game's tick clears the byte. So "nothing in the list and the byte is 0" = the save and every backup of it are done; there is no later one.
// All of that is checked in the code of the running game (the last one too: the backups' call comes behind the writer's in the same function). Anything else than
// expected: not found, and the fixed times stay. Test: tests/trips_save_job_test.c, on every dump.
#pragma once
#include <stdint.h>
#include <string.h>
enum { SJ_LIST = 0x18, SJ_LIST_END = 0x20 };
typedef struct { uint32_t mgr, busy; const char* why; } SjJob;  // mgr: RVA of the manager's pointer. busy: offset of the byte in *manager. why: 0 = found
static inline int SjIs(const uint8_t* p, const char* s) {
    for (; *s; s += s[2] ? 3 : 2, ++p) {
        if (*s == '?') continue;
        const int h = s[0] >= 'A' ? s[0] - 'A' + 10 : s[0] - '0', l = s[1] >= 'A' ? s[1] - 'A' + 10 : s[1] - '0';
        if (*p != (uint8_t)(h << 4 | l)) return 0;
    }
    return 1;
}
static inline uint32_t SjAt(const uint8_t* b, uint32_t from, uint32_t n, const char* s) { for (uint32_t i = 0; i < n; ++i) if (SjIs(b + from + i, s)) return from + i; return 0; }
static inline uint32_t SjTo(const uint8_t* b, uint32_t at, uint32_t size) { int32_t r; memcpy(&r, b + at + 1, 4); const uint32_t t = at + 5 + (uint32_t)r; return b[at] == 0xE8 && t < size - 0x400 ? t : 0; }  // where the call leads
// base: the exe as it lies in memory. autosave, writer (the call of it) and roll (the first call of the backups, 0 = this version has none): RVAs
static inline int SjFind(const uint8_t* b, uint32_t size, uint32_t autosave, uint32_t writer, uint32_t roll, SjJob* o) {
    memset(o, 0, sizeof *o); int32_t rel;
#define SJ_NO(w) return o->why = (w), o->mgr = o->busy = 0, 0
    if (!autosave || !writer || autosave > size - 0x400 || writer > size - 0x400) SJ_NO("no save calls");
    uint32_t p = SjAt(b, autosave, 0x50, "48 8B 0D ?? ?? ?? ?? BA ?? 00 00 00 41 B1 01 44 8D 42 ?? E8");
    if (!p) SJ_NO("the autosave is another one");
    memcpy(&rel, b + p + 3, 4); const uint32_t mgr = p + 7 + (uint32_t)rel;
    const uint32_t req = SjTo(b, p + 19, size);
    if (!req || mgr >= size - 8) SJ_NO("the save request is not there");
    p = SjAt(b, req, 0x60, "83 64 24 28 00 45 33 C9 44 8B ?? 40 88 6C 24 20 8B ?? 48 8B CE E8");
    const uint32_t enq = p ? SjTo(b, p + 21, size) : 0;
    if (!enq || !SjIs(b + enq, "40 53 48 83 EC 70")) SJ_NO("the save request is another one");
    if (!SjAt(b, enq, 0x70, "48 8D 4B 18 48 8B 41 08 48 2B 01 48 C1 F8 03 48 85 C0 74")) SJ_NO("the list of waiting saves is another one");
    uint32_t busy = 0;
    if ((p = SjAt(b, enq, 0x40, "4C 8B 01 41 80 78 ?? 00 0F 85")) != 0) busy = b[p + 6];                                              // 3.00: mov r8, [rcx] ; cmp byte [r8 + busy], 0
    else if ((p = SjAt(b, enq, 0x40, "48 8B 09 0F 94 C0 80 79 ?? 00 0F 85")) != 0) busy = b[p + 8];                                    // 2.02: mov rcx, [rcx] ; sete al ; cmp byte [rcx + busy], 0
    if (!busy || busy > 0x7F) SJ_NO("the save job is another one");
    // whoever starts the job asks the same byte and sets it: cmp [rcx+busy], al ; ... mov byte [rcx+busy], 1
    p = SjAt(b, enq, 0xE0, "48 8B 0B E8 ?? ?? ?? ?? 48 83 C4 70 5B C3"); const uint32_t start = p ? SjTo(b, p + 3, size) : (p = SjAt(b, enq, 0xE0, "E8 ?? ?? ?? ?? 48 83 C4 70 5B C3")) != 0 ? SjTo(b, p, size) : 0;
    uint32_t set = 0; for (uint32_t i = 0; start && i < 0x60 && !set; ++i) if (b[start + i] == 0xC6 && b[start + i + 1] == 0x41 && b[start + i + 2] == busy && b[start + i + 3] == 1) set = 1;
    if (!set) SJ_NO("the start of the save job is another one");
    if (roll) {  // the backups: called behind the writer, in the same function (one return behind both)
        uint32_t hit = 0;
        for (uint32_t i = 5; i < 0x90 && !hit; ++i) if (b[writer + i] == 0xE8) { const uint32_t f = SjTo(b, writer + i, size); if (f && f <= roll && roll - f < 0x180 && SjIs(b + f, "48 89 5C 24 08")) hit = i; }
        if (!hit) SJ_NO("the save backups are written somewhere else");
    }
    o->mgr = mgr; o->busy = busy;
    return 1;
#undef SJ_NO
}
