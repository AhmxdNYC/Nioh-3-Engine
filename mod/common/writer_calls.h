// writer_calls.h - the save backups the game writes besides the two it makes when a save is loaded (the calls 1FDF2D0 / 1FDF62A). C / C++. Users: the
// Trips tool (tools/trips/trips_scroll_game.h), Boss Matches (bossrush/one/rm_attempt.cpp), the TestKit tour (tools/testkit/tour.cpp).
// 2.02 has none. 3.00.x calls the function that writes a BACKUP.BIN from six more places, in two functions:
//   rolling  right after a character save, on the same thread, if enough time has passed since the last one: deletes the oldest
//            RECENT_BACKUP_<n>\BACKUP.BIN and writes the save's own bytes there, in the save folder and in the backup folder (2 calls). It goes by the
//            answer of the save, so a save that is held and "succeeded" ends in a real backup. Nobody looks at its own answer.
//   restore  the menu "restore a backup": writes a chosen BACKUP.BIN over a slot's SAVEDATA.BIN, in both folders (4 calls), and deletes that
//            SAVEDATA.BIN first. The answer 0 is the game's own "it failed" message, 1 shows success and loads the slot.
// Both delete before they write, so a hold skips the whole function at its calls and not only the write inside.
// Everything is found in the code of the running game, by byte pattern. Another mod may hold the same calls already: then the call leads out of the exe and
// its place alone tells. WcFind refuses if one reference to the writer, or to one of the two functions, is not covered: a game version with one more
// way to write a save gets no trip instead of a trip that saves. Test: common/tests/writer_calls_test.c, also on every dump.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t roll[2], restore;           // the `call` instructions to redirect, 0 = this game version has none
    uint32_t writer, rollFn, restoreFn;  // the functions
    uint32_t at;                         // the place `why` is about
    const char* why;                     // 0 = every way to write a backup is known
} WcCalls;

// the writer: al (folder, name, buf, size). 2.02 and 3.00.x were compiled differently
#define WC_WRITER_2 "48 8B C4 48 89 58 08 48 89 68 18 48 89 70 20 48 89 50 10 57 48 83 EC 30 33 DB 49 8B F1 49 8B E8 48 85 C9 74"
#define WC_WRITER_3 "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 30 33 DB 49 8B F1 49 8B E8 48 85 C9 74"
// rolling: al (?, {folder id*, buf, size}*, u32 n), n <= 3
#define WC_ROLL_FN "48 89 5C 24 08 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D AC 24 ?? ?? FF FF 48 81 EC ?? ?? 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 ?? ?? 00 00 41 8B F0 48 8B FA 41 83 F8 03 0F 87"
// restore: al (menu*)
#define WC_RESTORE_FN "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D A8 ?? ?? FF FF 48 81 EC ?? ?? 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 ?? ?? 00 00 4C 8B F9 E8"
// behind the call: mov [rbp+rbx*8+18h], rdi (this backup's time) ; mov dl, al ; mov [..], rdi
#define WC_ROLL_CALL "E8 ?? ?? ?? ?? 48 89 7C DD 18 8A D0 48 89 3D"
// behind the call: test al, al ; jne ; mov [menu+..], 8 = the message "failed"
#define WC_RESTORE_CALL "E8 ?? ?? ?? ?? 84 C0 75 0F C7 87 ?? ?? ?? ?? 08 00 00 00 E9"

typedef struct { uint8_t b[72], m[72]; uint32_t n; } WcPat;
static inline void WcParse(const char* s, WcPat* p) {
    p->n = 0;
    for (; s[0] && p->n < sizeof p->b; s += s[2] ? 3 : 2) {
        uint8_t v = 0;
        for (int i = 0; i < 2 && s[0] != '?'; ++i) v = (uint8_t)(v << 4 | (s[i] >= 'A' ? s[i] - 'A' + 10 : s[i] - '0'));
        p->b[p->n] = v; p->m[p->n++] = s[0] != '?';
    }
}
static inline int WcIs(const uint8_t* q, const uint8_t* end, const WcPat* p) {
    if ((size_t)(end - q) < p->n) return 0;
    for (uint32_t i = 0; i < p->n; ++i) if (p->m[i] && q[i] != p->b[i]) return 0;
    return 1;
}
// start of the function an address is in (the exception directory lists every function), 0 = none
static inline uint32_t WcFunction(uintptr_t base, const IMAGE_NT_HEADERS64* nt, uint32_t rva) {
    const IMAGE_DATA_DIRECTORY* d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    const uint32_t* f = (const uint32_t*)(base + d->VirtualAddress);  // begin, end, unwind
    for (uint32_t i = 0; d->VirtualAddress && i < d->Size / 12; ++i, f += 3) if (rva >= f[0] && rva < f[1]) return f[0];
    return 0;
}
static inline int WcNo(WcCalls* o, const char* why, uint32_t at) { o->why = why; o->at = at; return 0; }
static inline int WcScan(uintptr_t base, uint32_t load1, uint32_t load2, WcCalls* o) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + (uintptr_t)((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    const uint32_t size = nt->OptionalHeader.SizeOfImage;
    WcPat head[4], call[2]; int nRoll = 0, nRestore = 0;
    WcParse(WC_WRITER_2, &head[0]); WcParse(WC_WRITER_3, &head[1]); WcParse(WC_ROLL_FN, &head[2]); WcParse(WC_RESTORE_FN, &head[3]);
    WcParse(WC_ROLL_CALL, &call[0]); WcParse(WC_RESTORE_CALL, &call[1]);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {  // the functions
        if (!(s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t *lo = (const uint8_t*)(base + s[k].VirtualAddress), *end = lo + s[k].Misc.VirtualSize;
        for (const uint8_t* p = lo; p + 8 <= end && (p = (const uint8_t*)memchr(p, 0x48, (size_t)(end - p))) != 0; ++p) {
            if (p + 8 > end) break;
            if (p[1] != 0x89 && p[1] != 0x8B) continue;
            for (int i = 0; i < 4; ++i) {
                uint32_t* const fn = i < 2 ? &o->writer : i == 2 ? &o->rollFn : &o->restoreFn;
                if (!WcIs(p, end, &head[i])) continue;
                if (*fn) return WcNo(o, "a function that writes save backups is there twice", (uint32_t)((uintptr_t)p - base));
                *fn = (uint32_t)((uintptr_t)p - base);
            }
        }
    }
    if (!o->writer) return WcNo(o, "the function that writes save backups is not found", 0);
    for (int i = 0; i < 2; ++i) {  // the two calls the caller knows: this writer, or another mod's hook
        const uint32_t a = i ? load2 : load1; int32_t rel = 0;
        if (!a || *(const uint8_t*)(base + a) != 0xE8) return WcNo(o, "a call that writes a save backup is not found", a);
        memcpy(&rel, (const void*)(base + a + 1), 4);
        const uint32_t to = a + 5 + (uint32_t)rel;
        if (to < size && to != o->writer) return WcNo(o, "a call that writes a save backup leads somewhere else", a);
    }
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {  // every call, jump and address load that leads to one of them
        if (!(s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t *lo = (const uint8_t*)(base + s[k].VirtualAddress), *end = lo + s[k].Misc.VirtualSize;
        for (const uint8_t* p = lo; p + 6 <= end; ++p) {
            const uint32_t n = (*p & 0xFE) == 0xE8 ? 1u : (*p == 0x0F && (p[1] & 0xF0) == 0x80) || (*p == 0x8D && (p[1] & 0xC7) == 0x05) ? 2u : 0u;
            if (!n) continue;
            int32_t rel = 0; memcpy(&rel, p + n, 4);
            const uint32_t a = (uint32_t)((uintptr_t)p - base), to = a + n + 4 + (uint32_t)rel;
            const int out = *p == 0xE8 && to >= size;  // another mod's hook
            const int roll = *p == 0xE8 && (out || (o->rollFn && to == o->rollFn)) && WcIs(p, end, &call[0]);
            const int rest = *p == 0xE8 && (out || (o->restoreFn && to == o->restoreFn)) && WcIs(p, end, &call[1]);
            if (roll && nRoll < 2) { o->roll[nRoll++] = a; continue; }
            if (rest && !nRestore) { o->restore = a; ++nRestore; continue; }
            if (to == o->writer) {
                if (*p == 0xE8 && (a == load1 || a == load2)) continue;
                const uint32_t f = WcFunction(base, nt, a);
                if (f && (f == o->rollFn || f == o->restoreFn)) continue;
            } else if (!roll && !rest && (!to || (to != o->rollFn && to != o->restoreFn))) continue;
            return WcNo(o, "the game writes save backups in a way that is not known", a);
        }
    }
    if (nRoll != (o->rollFn ? 2 : 0)) return WcNo(o, "the calls of the rolling save backup are not found", o->rollFn);
    if (nRestore != (o->restoreFn ? 1 : 0)) return WcNo(o, "the call that restores a save backup is not found", o->restoreFn);
    return 1;
}
// base: the exe. load1, load2: the RVAs of the two backup calls the caller holds itself. 1 = these, out->roll and out->restore are all there is; 0 = why
static inline int WcFind(uintptr_t base, uint32_t load1, uint32_t load2, WcCalls* out) {
    memset(out, 0, sizeof *out);
    __try { return WcScan(base, load1, load2, out); } __except (EXCEPTION_EXECUTE_HANDLER) { return WcNo(out, "the game's code is not readable", 0); }
}
