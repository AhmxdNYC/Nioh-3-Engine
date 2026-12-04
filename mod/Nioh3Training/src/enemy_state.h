// enemy_state.h - which enemies are in a special STATE (pure data + logic, no game calls; tests/enemy_state_test.c).
// Source: placements/yokai_variants.tsv (variants are separate character ids, FINDINGS 17e4) and FINDINGS 19.4 (Biwa plays = action 0xC53..0xC55).
// Used by rules 46 (protect the vulnerable), 47 (re-role on state change) and 50 (survive until transformed). The live char id is the u32 at chr+0x2B8
// (FINDINGS 20.2). Whether a state change (Gaki growth, Imp -> One-eyed Oni, Mikoshi shrink) swaps the char id live or only the scale is NOT known offline:
// observe mode logs "OBS char change ... -> ..." the first time it happens (T53).
#pragma once
#include <stdint.h>
enum {
    ES_VULN = 1,          // rule 46: vulnerable right now (shrunk Mikoshi, un-transformed Imp, Biwa playing)
    ES_GROWN = 2,         // rule 47: the grown / big form of a yokai that can change (Gaki, Thorned Gaki)
    ES_UNTRANSFORMED = 4, // rule 50: One-eyed Imp that has not become the One-eyed Oni yet
    ES_SHRUNK = 8,        // Mikoshi Nyudo small stages (scale 0.714 / 0.357)
    ES_BIWA = 16,         // Biwa Boku-boku (vulnerable only while its play actions run)
    ES_BIGVAR = 32,       // other big variants (Dweller 1.5, Akaname 1.6): re-role candidates, no vulnerability
    ES_ONI = 64           // One-eyed Oni (the transformed form)
};
typedef struct { uint32_t id; uint8_t flags; } EsRow;
static const EsRow kEsRows[] = {
    {26296, ES_VULN | ES_SHRUNK}, {26343, ES_VULN | ES_SHRUNK}, {26374, ES_VULN | ES_SHRUNK},                       // Mikoshi Nyudo small
    {30272, ES_VULN | ES_UNTRANSFORMED}, {30295, ES_VULN | ES_UNTRANSFORMED}, {30336, ES_VULN | ES_UNTRANSFORMED}, {30383, ES_VULN | ES_UNTRANSFORMED},  // One-eyed Imp
    {30408, ES_ONI}, {30462, ES_ONI},                                                                                // One-eyed Oni
    {26815, ES_GROWN}, {27037, ES_GROWN},                                                                            // grown Gaki / big Thorned Gaki (scale 1.6)
    {29305, ES_BIGVAR}, {29321, ES_BIGVAR}, {29341, ES_BIGVAR},                                                      // big Dweller / Akaname
    {48390, ES_BIWA}, {48404, ES_BIWA}, {48447, ES_BIWA}, {48490, ES_BIWA}, {48533, ES_BIWA},                        // Biwa Boku-boku
};
enum { ES_NROWS = (int)(sizeof kEsRows / sizeof kEsRows[0]), ES_BIWA_FIRST = 0xC53, ES_BIWA_LAST = 0xC55 };
static uint8_t EsBase(uint32_t charId) {
    for (int i = 0; i < ES_NROWS; ++i) if (kEsRows[i].id == charId) return kEsRows[i].flags;
    return 0;
}
// Flags for a live enemy: its char id's static flags, plus Biwa "playing" (action id 0xC53..0xC55 -> vulnerable).
static uint8_t EsFlags(uint32_t charId, uint32_t actionId) {
    uint8_t f = EsBase(charId);
    if ((f & ES_BIWA) && actionId >= ES_BIWA_FIRST && actionId <= ES_BIWA_LAST) f |= ES_VULN;
    return f;
}
static const char* EsName(uint8_t f) {
    return (f & ES_ONI) ? "one-eyed oni" : (f & ES_UNTRANSFORMED) ? "one-eyed imp (untransformed)" : (f & ES_SHRUNK) ? "mikoshi (shrunk)" : (f & ES_GROWN) ? "grown gaki"
         : (f & ES_BIWA) ? ((f & ES_VULN) ? "biwa (playing)" : "biwa") : (f & ES_BIGVAR) ? "big variant" : "-";
}
