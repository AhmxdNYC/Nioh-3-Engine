// sc_ini_migrate_calc.h - pure rules of the one-time Nioh3SoulCores.ini migration (tools plan S25). No I/O; tests/sc_ini_migrate_test.cpp.
// Soul Cores settings lived in Nioh3BossRematch.ini until S25. On the first start with no Nioh3SoulCores.ini, SoulCores copies its own
// sections and keys out of the Boss Rematch ini (left in place there, unused), so a player keeps every soul core value they set.
// With no Boss Rematch ini holding soul core settings, the shipped defaults (Nioh3SoulCores.ini, embedded) are written instead.
#pragma once
#include <wchar.h>

// What to do at startup. 0 = nothing (Nioh3SoulCores.ini exists: the migration ran before or the player made it),
// 1 = copy from the Boss Rematch ini, 2 = write the shipped defaults.
enum { SC_MIG_NONE = 0, SC_MIG_COPY = 1, SC_MIG_DEFAULTS = 2 };
static inline int sc_mig_plan(int scIniExists, int brIniHasSoulCores) {
    if (scIniExists) return SC_MIG_NONE;
    return brIniHasSoulCores ? SC_MIG_COPY : SC_MIG_DEFAULTS;
}

static inline int sc_mig_ieq(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return 0;
    for (; *a && *b; ++a, ++b) {
        wchar_t x = *a, y = *b;
        if (x >= L'A' && x <= L'Z') x = (wchar_t)(x - L'A' + L'a');
        if (y >= L'A' && y <= L'Z') y = (wchar_t)(y - L'A' + L'a');
        if (x != y) return 0;
    }
    return *a == *b;
}
static inline int sc_mig_iprefix(const wchar_t* s, const wchar_t* p) {
    if (!s || !p) return 0;
    for (; *p; ++s, ++p) {
        if (!*s) return 0;
        wchar_t x = *s, y = *p;
        if (x >= L'A' && x <= L'Z') x = (wchar_t)(x - L'A' + L'a');
        if (y >= L'A' && y <= L'Z') y = (wchar_t)(y - L'A' + L'a');
        if (x != y) return 0;
    }
    return 1;
}

// 1 = this whole Boss Rematch ini section belongs to Soul Cores and is copied as is:
// [Spirit] (forms, tuning, FormCoreCalls, hotkeys), [SoulCore] (camera), every [Seal...] table the forms learn
// ([SealHits], [SealDur], [SealLastHit], [SealHits5], [SealHelperSpawns...], ...), and [IniDefaults] (its Rev, so the shipped-default
// table does not run twice over values the Boss Rematch ini already moved).
static inline int sc_mig_section_moves(const wchar_t* sec) {
    return sc_mig_ieq(sec, L"Spirit") || sc_mig_ieq(sec, L"SoulCore") || sc_mig_ieq(sec, L"IniDefaults") || sc_mig_iprefix(sec, L"Seal");
}
// 1 = this one key of a shared section is Soul Cores': [Menu] SoulCoreOverlay and its look keys (SoulCoreOverlaySize, ...CenterX, ...Y,
// ...Opacity, ...Box, ...Colors, ...Font).
static inline int sc_mig_key_moves(const wchar_t* sec, const wchar_t* key) {
    return sc_mig_ieq(sec, L"Menu") && sc_mig_iprefix(key, L"SoulCoreOverlay");
}
// 1 = a Boss Rematch ini holds soul core settings worth copying: its [Spirit] section has at least one key.
static inline int sc_mig_br_has(int spiritKeys) { return spiritKeys > 0; }

// ---- S25 user ruling: the crouch cancel trainer is wholly Soul Cores'. Its settings move once out of Nioh3Training.ini ----
// [CrouchCancel] On / X / Y / TimeoutMs as they are, and the crouch-cancel ids the trainer read from Training's [StyleMeter]
// (TmtmThrowIds / TmtmContinueIds / CrouchIds / TmtmMaxMs) into [CrouchCancel] ThrowIds / ContinueIds / CrouchIds / MaxMs.
// Training's copy stays (the Style Meter still reads its own [StyleMeter] ids). One-time: the marker [IniMigrate] CrouchCancel = 1
// in Nioh3SoulCores.ini (written whether anything was copied or not; the shipped ini does not carry it).
enum { SC_CC_MIG_NONE = 0, SC_CC_MIG_COPY = 1, SC_CC_MIG_MARK = 2 };
static inline int sc_cc_mig_plan(int markerSet, int trainingKeys) {
    if (markerSet) return SC_CC_MIG_NONE;
    return trainingKeys > 0 ? SC_CC_MIG_COPY : SC_CC_MIG_MARK;
}
typedef struct { const wchar_t *fromSec, *fromKey, *toKey; } ScCcMigKey;
static const ScCcMigKey kScCcMigKeys[] = {
    {L"CrouchCancel", L"On", L"On"},
    {L"CrouchCancel", L"X", L"X"},
    {L"CrouchCancel", L"Y", L"Y"},
    {L"CrouchCancel", L"TimeoutMs", L"TimeoutMs"},
    {L"StyleMeter", L"TmtmThrowIds", L"ThrowIds"},
    {L"StyleMeter", L"TmtmContinueIds", L"ContinueIds"},
    {L"StyleMeter", L"CrouchIds", L"CrouchIds"},
    {L"StyleMeter", L"TmtmMaxMs", L"MaxMs"},
};
enum { SC_CC_MIG_N = (int)(sizeof kScCcMigKeys / sizeof kScCcMigKeys[0]) };
#define SC_CC_SEC L"CrouchCancel"
#define SC_CC_MARK_SEC L"IniMigrate"
#define SC_CC_MARK_KEY L"CrouchCancel"
// The [CrouchCancel] key a Training ini (section, key) moves to, or NULL (not a crouch cancel setting).
static inline const wchar_t* sc_cc_mig_key(const wchar_t* sec, const wchar_t* key) {
    for (int i = 0; i < SC_CC_MIG_N; ++i)
        if (sc_mig_ieq(sec, kScCcMigKeys[i].fromSec) && sc_mig_ieq(key, kScCcMigKeys[i].fromKey)) return kScCcMigKeys[i].toKey;
    return 0;
}
