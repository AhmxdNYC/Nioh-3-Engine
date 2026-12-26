// combos_abi.h - Core's service "combos": the mod combos of this install and their on / off switches. C and C++. Types only.
// A mod combo is an optional bonus two mods give together: one Combo=Partner|text line in a manifest.ini (docs/engineer/MOD-COMBOS.md).
// The loader fills the list from the manifests; nobody has a list of combos in code. The switches are here, in Core, so a mod asks only
// Core and never looks for the mod that sets them. Every switch starts on: nobody there to change it = every combo works.
// What else belongs to a combo (the manifest's rows with ForCombo=) is listed here too: only the Mod Combos page shows it. Its value is in the
// ini of the mod that declares the row; that mod reads it, whoever writes it.
// A mod does not use this header by itself: N3ComboBind (common/combo_bind.h) asks the switch for it.
// Any thread. flag() pointers stay valid for the session: read them without a lock.
#ifndef N3_COMBOS_ABI_H
#define N3_COMBOS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_COMBOS_SVC "combos"
#define N3_COMBOS_VERSION 2

// N3ComboInfo.mod_state / partner_state
#define N3COMBO_MISSING 0  // not installed
#define N3COMBO_OFF 1      // its switch on the Mods page is off
#define N3COMBO_RESTART 2  // switched on, starts with the next start of the game
#define N3COMBO_BROKEN 3   // switched on, but it did not start
#define N3COMBO_ON 4

typedef struct N3ComboInfo {
    uint32_t size;          // in: sizeof yours
    int32_t on;             // the combo's switch
    int32_t mod_state;      // N3COMBO_*
    int32_t partner_state;
    // valid for the session, never NULL
    const char* mod;            // Name= of the mod that declares it
    const char* partner;        // the other one
    const char* mod_shown;      // the names people see
    const char* partner_shown;
    const char* text;           // what the two do together
    // ---- append below, bump N3_COMBOS_VERSION ----
} N3ComboInfo;

// N3ComboSetting.kind
#define N3COMBO_SET_SWITCH 0  // the combo's own on / off (0 / 1), at most one per combo
#define N3COMBO_SET_SLIDER 1  // lo .. hi in steps of step
#define N3COMBO_SET_LIST 2    // 0 .. hi, one word of items each

typedef struct N3ComboSetting {
    uint32_t size;       // in: sizeof yours
    int32_t kind;        // N3COMBO_SET_*
    int32_t def, lo, hi, step;
    // valid for the session, never NULL
    const char* mod;      // the combo's two mods, as in N3ComboInfo
    const char* partner;
    const char* label;
    const char* help;
    const char* section;  // where the value is
    const char* key;
    const char* items;    // list: "Small,Large", else ""
    const wchar_t* ini;   // full path
    // ---- append below, bump N3_COMBOS_VERSION ----
} N3ComboSetting;

typedef struct N3CombosApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION)
    int32_t (*count)(void);                            // complete before the first mod loads
    int32_t (*get)(int32_t index, N3ComboInfo* out);   // 1 = filled, 0 = no such row, or out->size is too short
    const volatile long* (*flag)(const char* mod, const char* partner);  // 0 = switched off. Either order. NULL = no such names
    int32_t (*set)(const char* mod, const char* partner, int32_t on);    // 1 = done. Live at once
    // version 2
    int32_t (*setting_count)(void);                              // complete before the first mod loads
    int32_t (*setting)(int32_t index, N3ComboSetting* out);      // 1 = filled. The manifests' order
    // ---- append below, bump N3_COMBOS_VERSION ----
} N3CombosApi;
N3_SVC_ASSERT_HDR(N3CombosApi);
#endif
