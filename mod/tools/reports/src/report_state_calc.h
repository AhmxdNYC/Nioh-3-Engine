// report_state_calc.h - the crash / snapshot report's "Training session / summoned bosses" section from the Core ctx keys of
// shared/report_ctx.h (2.0.28 layers audit: crashreport.cpp calls no mod's exports). Pure: no Windows, no Core.
// The report keeps a copy of the keys (crashreport.cpp ReportCtxThread, once a second), so the crash path takes no Core lock.
// Tests: tools/reports/tests/report_state_calc_test.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../../shared/report_ctx.h"

namespace report_state {

enum : int {
    kTrBeat, kTrVersion, kTrMode, kTrActive, kTrSlots,
    kTrSlot0,  // + slot * kSlotFields + field
    kSlotFields = 7,
    kBrBeat = kTrSlot0 + N3_REPORT_TR_SLOT_MAX * kSlotFields, kBrInMatch, kBrVersion,
    kCount
};
enum : int { kChr, kLive, kHp, kHpMax, kKi, kKiMax, kCfg };
inline const char* SlotField(int f) {
    static const char* const n[kSlotFields] = {"chr", "live", "hp", "hpmax", "ki", "kimax", "cfg"};
    return f >= 0 && f < kSlotFields ? n[f] : "";
}
// The ctx key of index i into buf (cap >= 48). False past kCount.
inline bool KeyOf(int i, char* buf, size_t cap) {
    if (!buf || cap < 48 || i < 0 || i >= kCount) return false;
    const char* fixed = i == kTrBeat ? N3_REPORT_TR_BEAT : i == kTrVersion ? N3_REPORT_TR_VERSION : i == kTrMode ? N3_REPORT_TR_MODE
                      : i == kTrActive ? N3_REPORT_TR_ACTIVE : i == kTrSlots ? N3_REPORT_TR_SLOTS : i == kBrBeat ? N3_REPORT_BR_BEAT
                      : i == kBrInMatch ? N3_REPORT_BR_INMATCH : i == kBrVersion ? N3_REPORT_BR_VERSION : nullptr;
    if (fixed) { snprintf(buf, cap, "%s", fixed); return true; }
    const int s = (i - kTrSlot0) / kSlotFields, f = (i - kTrSlot0) % kSlotFields;
    snprintf(buf, cap, N3_REPORT_TR_SLOT_FMT, s, SlotField(f));
    return true;
}
// index of a fixed key (not a slot key), -1 = not one of ours
inline int IndexOf(const char* key) {
    char k[48];
    if (!key) return -1;
    for (int i = 0; i < kCount; ++i)
        if (KeyOf(i, k, sizeof k) && !strcmp(k, key)) return i;
    return -1;
}
// the beat that vouches for index i (Training's or Boss Rematch's)
inline int BeatOf(int i) { return i >= kBrBeat ? kBrBeat : kTrBeat; }
// "a.b.c" from a * 10000 + b * 100 + c (dotted), else the plain number; "" for 0 / negative
inline void VersionText(int64_t v, bool dotted, char* out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (v <= 0) return;
    if (dotted) snprintf(out, cap, "%d.%d.%d", (int)(v / 10000), (int)(v / 100 % 100), (int)(v % 100));
    else snprintf(out, cap, "%lld", (long long)v);
}
inline bool Fresh(int64_t beat, uint64_t now) { return beat > 0 && (uint64_t)beat <= now + 1000 && now - (uint64_t)beat <= N3_REPORT_FRESH_MS; }

// v: kCount values (0 for a key never set), haveCore: a Core v4 was found, now: GetTickCount64. Writes the section's lines.
inline void Format(const int64_t* v, bool haveCore, uint64_t now, char* out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    size_t used = 0;
    auto add = [&](const char* fmt, auto... args) {
        if (used + 1 >= cap) return;
        const int n = snprintf(out + used, cap - used, fmt, args...);
        if (n > 0) used += (size_t)n < cap - used ? (size_t)n : cap - used - 1;
    };
    if (!haveCore || !v) {
        add("  Nioh3Training: not loaded (no Core v4 report keys)\r\n");
        add("  Nioh3BossRush: not loaded (no Core v4 report keys)\r\n");
        return;
    }
    if (!Fresh(v[kTrBeat], now)) {
        add("  Nioh3Training: not loaded (no report beat)\r\n");
    } else {
        const int64_t m = v[kTrMode];
        add("  Training version %lld, session %s, active bits %lld (1 session, 2 summoned boss alive)\r\n", (long long)v[kTrVersion],
            m == 1 ? "boss fight" : m == 2 ? "Practice" : m == 0 ? "none" : "?", (long long)v[kTrActive]);
        const int64_t n = v[kTrSlots];
        int alive = 0;
        for (int s = 0; s < n && s < N3_REPORT_TR_SLOT_MAX; ++s) {
            const int64_t* p = v + kTrSlot0 + s * kSlotFields;
            if (!p[kChr]) continue;
            ++alive;
            const int64_t c = p[kCfg];
            add("  summoned boss %c: chr 0x%08X HP %lld/%lld Ki %lld/%lld live %lld, infHP %d infKi %d HP%% %d Ki%% %d\r\n", 'A' + s,
                (unsigned)(uint32_t)p[kChr], (long long)p[kHp], (long long)p[kHpMax], (long long)p[kKi], (long long)p[kKiMax],
                (long long)p[kLive], (int)(c & 1), (int)((c >> 1) & 1), (int)((c >> 8) & 0xFFF), (int)((c >> 20) & 0xFFF));
        }
        if (!alive) add("  summoned bosses: none (%lld slots)\r\n", (long long)n);
        add("  fight list: the FIGHT lines in Nioh3Training.log (its tail is in the report upload)\r\n");
    }
    if (!Fresh(v[kBrBeat], now)) add("  Nioh3BossRush: not loaded (no report beat)\r\n");
    else {
        char ver[24];
        VersionText(v[kBrVersion], true, ver, sizeof ver);
        add("  Boss Rush version %s, in a fight of One boss %lld\r\n", ver[0] ? ver : "?", (long long)v[kBrInMatch]);
    }
}

}  // namespace report_state
