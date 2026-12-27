// hudparts_abi.h - what of ours is on the screen, service "hudparts" v1. C and C++. No code that runs.
// The Menu tool (Mods\Tools\Menu) publishes it. A mod says once where its own HUD part keeps its place, size and on / off state (N3HudPart: a table, no code); the menu's page
// "HUD layout" copies all of them as one code, shows what a pasted one changes, uses it and undoes it. A mod knows nothing of the others: only the tool sees them all.
// Mods whose settings file is read again when it changes give the file and the keys: the tool reads and writes them. Others give get and set.
// PLACES ARE RELATIVE to the screen (1/1000 or %), never pixels: a layout is used on another resolution and aspect ratio.
// A code out there names a part and its values by NUMBER and ORDER: a part's number and fields stay as they are, new fields go last, and a field's lo and def never change.
#ifndef N3_HUDPARTS_ABI_H
#define N3_HUDPARTS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_HUDPARTS_SVC "hudparts"
#define N3_HUDPARTS_VERSION 1
#define N3HUD_FIELDS 12

enum { N3HUD_P_STYLE = 1, N3HUD_P_DPS, N3HUD_P_FRAME, N3HUD_P_ATTACKS, N3HUD_P_FPS, N3HUD_P_PAD, N3HUD_P_INPUT, N3HUD_P_RUSH, N3HUD_P_ROGUE, N3HUD_P_BOSSRUN, N3HUD_P_TRIALS, N3HUD_P_WEAPONS };  // append only
enum { N3HUD_ONOFF = 0, N3HUD_PERCENT, N3HUD_PLACE /* 1/1000 of the screen */, N3HUD_NUMBER, N3HUD_CHOICE, N3HUD_AUTO /* percent, -1 = automatic */ };

typedef struct N3HudField {
    const char* label;        // "Left-right"
    const char* key;          // in the part's section; NULL when the part has get and set
    int32_t kind;             // N3HUD_ONOFF ...
    int32_t lo, hi, def;      // def: what the mod uses without the key
    const char* names;        // N3HUD_CHOICE: "Top left\0Top right\0", the first one is lo
} N3HudField;

typedef struct N3HudPart {    // copied by add(); the field table and its texts stay the mod's (a static table)
    uint32_t size;
    int32_t number;           // N3HUD_P_...
    const char* name;         // "Style Meter"
    const char* ini;          // the full path of the settings file
    const char* section;
    const N3HudField* field;
    int32_t fields;           // at most N3HUD_FIELDS
    int32_t (*get)(int32_t i);                       // instead of the file; any thread
    int32_t (*set)(const int32_t* v, int32_t n);     // all of them at once; 1 = it will be so
} N3HudPart;

typedef struct N3HudPartsApi {
    N3SvcHeader hdr;          // N3_SVC_HDR(N3HudPartsApi, N3_HUDPARTS_VERSION)
    int32_t (*add)(const N3HudPart* part);           // 1 = listed. The same number again replaces it
    // ---- append below, bump N3_HUDPARTS_VERSION ----
} N3HudPartsApi;
N3_SVC_ASSERT_HDR(N3HudPartsApi);

static inline int N3HudPartAdd(const N3HudPartsApi* a, int32_t number, const char* name, const char* ini, const char* section, const N3HudField* f, int32_t n) {
    N3HudPart p;
    p.size = (uint32_t)sizeof p; p.number = number; p.name = name; p.ini = ini; p.section = section; p.field = f; p.fields = n; p.get = 0; p.set = 0;
    return a && a->add ? a->add(&p) : 0;
}
#endif
