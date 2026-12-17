// custom_weapon.h (Nioh3Training, plain C / C++, no game access) - Custom weapon, milestones M1 + M2a of notes/moveset-10-custom-weapon-design.md
// (branch pc0/custom-weapon, 2026-12-17). Pure logic behind custom_weapon_game.h (game thread) and the Boss Rematch menu rows
// (extra_weapons_menu.h); tests/custom_weapon_test.c.
//
// M1: a NEW weapon item. A free DUMMY katana row of the item table (CW_ITEM_DEFAULT, picked by tools/moveset/dummy_pick.py on the
//     installed DLC2 table: row 89 there, row 84 in v2.02; no other row / table references it) is rewritten in memory with a donor
//     katana's row (all 0x1A0 bytes except the key +0x150..+0x153), its own name / description text ids (served by a hook on the
//     game's TextGetById 5A4B04) and given through the game's own add routine (the Duplicate path). The save keeps only the item id:
//     without the mod it is the vanilla DUMMY katana (a valid katana-class row).
// M2a: the custom item plays from its OWN form pack P = 0x1F0 (key 0x600000000 + P). The pack's 0x1C-byte form row is a clone of the
//     live katana row (form 1909 / pack 184); M2a keeps the katana action file, so the moves are identical: it proves load / install /
//     switch. Hooks: H1 95ED60 (form-row lookup: P -> our row), H2 74C1DC entry wrapper (notes the custom item in hand, clears
//     [ctrl+0xA68] when the pack must change), H3 11793F0 (type -> pack index: P while H2 says so). The pack is held with the game's
//     acquire 3F9C10 (as the boot preload 1C32480 does) and used only once [pack+0x2C8] == 1.
#ifndef N3_CUSTOM_WEAPON_H
#define N3_CUSTOM_WEAPON_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "extra_weapons.h"
#include "moveset_swap.h"

#define CW_ROW 0x1A0u               // item row size (the in-memory row is the file record)
#define CW_ITEM_DEFAULT 0x4585u     // DUMMY katana: DLC2 row 89 / v2.02 row 84 (dummy_pick.py: FREE; model 1A6DDD + sheath 3CA396)
#define CW_DONOR_DEFAULT 0x9F24u    // Mino Uchigatana (row 0 in both builds)
#define CW_KATANA 0x1909u           // weapon type katana (row +0x58)
#define CW_DUMMY_NAME1 17844063u    // "DUMMY" text ids (row +0x68 of the DUMMY rows)
#define CW_DUMMY_NAME2 18269809u
#define CW_TXT_NAME 0x17FFFF0u      // our own text ids: group 5 (weapons), above every group-5 id, in no archive_17 file (dummy_pick.py --text)
#define CW_TXT_DESC 0x17FFFF1u
#define CW_NAME_MAX 64
#define CW_DESC_MAX 256
#define CW_NAME_DEFAULT "Custom Katana"
#define CW_DESC_DEFAULT "A katana of your own, made by the Training mod. It plays from its own moveset pack."
// M2
#define CW_PACK 0x1F0u              // our form pack id (no row in the form table, no pack with this key: both checked live)
#define CW_PACK_KATANA 0x184u
#define CW_ACT_FILE 0x7069u         // katana action file id (LFM): M2a serves the vanilla file
// M2b/M3: our own action file F' (a NEW LFM file id), served by the data-only LFM layer archive_20 (tools/moveset/lfm_archive_build.py:
// lfm_order_20.bin + archive_20.bin + load_inf_20.bin in <game>\archive, with the id table copy that maps F'). Content: the katana file
// edited by tools/moveset/patches/katana_custom.patch.json. The game's own LfmFileIdGetPath (3F5BA0) must name exactly our path,
// else the pack keeps the katana file (layer not installed / other content).
#define CW_ACT_CUSTOM 0x1D5F0u
#define CW_ACT_CUSTOM_PATH "E5/BACBD3E27B01D264C1A78E5C267F1ADFA4E058B871F0CDFDDC87C3BE2E00B7"  // lfm_archive_build.id_path(0x1D5F0)
#define CW_FORM_ROW 0x1Cu           // form-table row: u32 form, eff, act, g2a, g2aPart, kit; u16 pack; s16 flags (0x8000 = preload)

static inline int CwIsDummyName(uint32_t id) { return id == CW_DUMMY_NAME1 || id == CW_DUMMY_NAME2; }
static inline uint32_t CwU32(const uint8_t* p, unsigned o) { uint32_t v; memcpy(&v, p + o, 4); return v; }
static inline uint16_t CwU16(const uint8_t* p, unsigned o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
static inline void CwPut32(uint8_t* p, unsigned o, uint32_t v) { memcpy(p + o, &v, 4); }
static inline void CwPut16(uint8_t* p, unsigned o, uint16_t v) { memcpy(p + o, &v, 2); }

// ---- M1 row patch --------------------------------------------------------------------------------------------------------------------
// van = the live row of the item (vanilla DUMMY), donor = the donor's live row; ownText = our name / description ids (else the donor's).
// out = the row to write. 0 = go, else why not (nothing may be written then).
static inline const char* CwRowPlan(const uint8_t* van, const uint8_t* donor, uint16_t item, int ownText, uint8_t* out) {
    if (!van || !donor || !out) return "row not readable";
    if (!item || item == 0xFFFF || CwU16(van, 0x152) != item) return "the item row has another id (+0x152)";
    if (CwU32(van, 0x58) != CW_KATANA || van[0x182] != 1) return "the item row is not a katana-class weapon row (+0x58 / +0x182)";
    if (!CwIsDummyName(CwU32(van, 0x68))) return "the item row is not a DUMMY row (name id +0x68)";
    if (CwU16(donor, 0x152) == item) return "the donor is the item itself";
    if (CwU32(donor, 0x58) != CW_KATANA || donor[0x182] != 1) return "the donor is not a katana (+0x58 / +0x182)";
    if (!(CwU32(donor, 0x84) & 0x380u)) return "the donor is not a real weapon (+0x84 flags)";
    if (CwIsDummyName(CwU32(donor, 0x68))) return "the donor is a DUMMY row";
    if (!CwU32(donor, 0xBC)) return "the donor has no model (+0xBC)";
    memcpy(out, donor, CW_ROW);
    memcpy(out + 0x150, van + 0x150, 4);  // the key (u32 id << 16) stays: the table's hash map points at it
    if (ownText) { CwPut32(out, 0x68, CW_TXT_NAME); CwPut32(out, 0x6C, CW_TXT_DESC); CwPut32(out, 0x74, 0); }
    return 0;
}
enum { CW_ROW_OTHER = 0, CW_ROW_OURS = 1, CW_ROW_ORIG = 2 };
// what the row holds now: our image, the original we saved, or something else (the table was reloaded / changed by someone else)
static inline int CwRowState(const uint8_t* cur, const uint8_t* ours, const uint8_t* orig) {
    if (!memcmp(cur, ours, CW_ROW)) return CW_ROW_OURS;
    if (!memcmp(cur, orig, CW_ROW)) return CW_ROW_ORIG;
    return CW_ROW_OTHER;
}
// put-back: only while the row still holds exactly what we wrote (1 = write orig)
static inline int CwRestorePlan(const uint8_t* cur, const uint8_t* ours, int patched) { return patched && cur && !memcmp(cur, ours, CW_ROW); }

// ---- text --------------------------------------------------------------------------------------------------------------------------
// our text for a text id (NULL = not ours: the game's own lookup)
static inline const uint16_t* CwTextFor(uint32_t id, int on, const uint16_t* name, const uint16_t* desc) {
    if (!on) return 0;
    return id == CW_TXT_NAME ? name : id == CW_TXT_DESC ? desc : 0;
}
// UTF-8 -> UTF-16 (bad bytes = '?'), always 0-terminated; returns the length in units
static inline int CwUtf8ToU16(const char* s, uint16_t* out, int cap) {
    int o = 0;
    if (!out || cap < 1) return 0;
    for (const unsigned char* p = (const unsigned char*)(s ? s : ""); *p && o < cap - 1;) {
        uint32_t c = *p; int n = 0;
        if (c < 0x80) n = 0; else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; } else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; } else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; } else { out[o++] = '?'; ++p; continue; }
        ++p;
        int bad = 0;
        for (int k = 0; k < n; ++k) { if ((*p & 0xC0) != 0x80) { bad = 1; break; } c = c << 6 | (*p++ & 0x3F); }
        if (bad || (n && c < (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u)) || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) { out[o++] = '?'; continue; }
        if (c >= 0x10000) { if (o + 2 > cap - 1) break; c -= 0x10000; out[o++] = (uint16_t)(0xD800 | (c >> 10)); out[o++] = (uint16_t)(0xDC00 | (c & 0x3FF)); }
        else out[o++] = (uint16_t)c;
    }
    out[o] = 0;
    return o;
}
// printable ASCII copy for the log / the menu (non-ASCII = '?')
static inline void CwU16ToAscii(const uint16_t* w, char* out, int cap) {
    int o = 0;
    for (int i = 0; w && w[i] && o < cap - 1; ++i) { if (w[i] >= 0xDC00 && w[i] < 0xE000) continue; out[o++] = w[i] >= 32 && w[i] < 127 ? (char)w[i] : '?'; }
    if (cap > 0) out[o] = 0;
}

// ---- ini ---------------------------------------------------------------------------------------------------------------------------
// hex item id ("4585" / "0x4585"); 0 = not one (empty, 0, 0xFFFF, junk)
static inline uint16_t CwParseId(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') ++s;
    char* e = 0; const unsigned long v = strtoul(s, &e, 16);
    if (e == s) return 0;
    while (*e == ' ' || *e == '\t' || *e == '\r' || *e == '\n') ++e;
    return *e || !v || v >= 0xFFFF ? 0 : (uint16_t)v;
}
static inline void CwFormatId(uint16_t id, char* b, size_t n) { snprintf(b, n, "%X", (unsigned)id); }

// ---- grant (M1) ----------------------------------------------------------------------------------------------------------------------
// pre-check of one 'give' (0 = go): busy = why the player is not in a plain state; owned = copies already in the bag; again = 'give
// another' confirmed
static inline const char* CwGiveWhy(int online, const char* busy, int patched, uint32_t used, uint32_t freeIdx, int owned, int again) {
    if (online) return "online / co-op: nothing is added";
    if (busy) return busy;
    if (!patched) return "the custom weapon is not set up (turn Custom weapon ON and wait for the 'row patched' line)";
    if (used >= EW_DUP_CAP) return "inventory full (2000 items)";
    if (freeIdx == EW_NONE) return "no free bag record";
    if (owned > 0 && !again) return "you already have it - give again to add another copy";
    return 0;
}
// fallback desc (b): a donor bag record with the custom item id and a new serial (the game's add copies desc bytes 0..0xE3)
static inline void CwDescFromDonor(uint8_t* desc, const uint8_t* donorRec, uint16_t item, uint8_t row184, uint64_t serial) {
    EwDupDesc(desc, donorRec, serial);
    CwPut16(desc, 0, item); CwPut16(desc, 2, item);       // as 54CCD0 writes them: +0 id, +2 base id
    if (row184 != 0x0A) desc[0x30] = row184;              // 54CCD0: +0x30 = row +0x184 unless 0x0A
}
// result of the add: 0 = a new record of the custom item with that serial
static inline const char* CwGiveResultWhy(int idx, const uint8_t* rec, uint16_t item, uint64_t serial) {
    uint64_t ser = 0; uint32_t m0 = 0, m1 = 0;
    if (idx < 0) return "the game refused the add (bag index -1)";
    if ((uint32_t)idx >= EW_MAXBAG) return "bag index out of range";
    if (!rec) return "record unreadable";
    memcpy(&ser, rec + 0x28, 8); memcpy(&m0, rec + 0xE8, 4); memcpy(&m1, rec + 0xEC, 4);
    if (CwU16(rec, 0) != item) return "the new record has another item id";
    if (ser != serial) return "the new record has another serial";
    if (m0 != EW_DUP_FREE_MARK || m1 != EW_DUP_FREE_MARK) return "the new record is marked equipped";
    return 0;
}

// ---- M2: the custom form pack --------------------------------------------------------------------------------------------------------
// our form row from the live katana row (kat, 0x1C bytes); act = the action file id (0 = the katana's own). 0 = go.
static inline const char* CwRowClone(const uint8_t* kat, uint32_t act, uint8_t* out) {
    if (!kat || !out) return "katana form row not readable";
    if (CwU32(kat, 0) != CW_KATANA || CwU16(kat, 0x18) != CW_PACK_KATANA) return "the katana form row has another form / pack";
    if (!CwU32(kat, 4) || !CwU32(kat, 8) || !CwU32(kat, 0xC) || !CwU32(kat, 0x14)) return "the katana form row has an empty file / kit";
    memcpy(out, kat, CW_FORM_ROW);
    if (act) CwPut32(out, 8, act);
    CwPut16(out, 0x18, (uint16_t)CW_PACK);
    CwPut16(out, 0x1A, 0);                                 // no preload flag: the mod holds the pack itself
    return 0;
}
// install-time static test: our row == the live katana row except act / pack / flags
static inline int CwRowCloneOk(const uint8_t* ours, const uint8_t* kat, uint32_t act) {
    uint8_t t[CW_FORM_ROW];
    return !CwRowClone(kat, act, t) && !memcmp(t, ours, CW_FORM_ROW);
}
// M2b: the action file for our pack row. moves = Custom moves on; path = what the game's LfmFileIdGetPath(CW_ACT_CUSTOM) returned
// (NULL = unknown id: archive_20 not installed). 0 = the katana's own file (*why says why), else CW_ACT_CUSTOM.
static inline uint32_t CwPickAct(int moves, const char* path, const char** why) {
    const char* w = 0;
    if (!moves) w = "Custom moves off";
    else if (!path) w = "file 1D5F0 unknown to the game (archive_20 layer not installed)";
    else if (strcmp(path, CW_ACT_CUSTOM_PATH)) w = "file 1D5F0 maps to another path (another layer / other content)";
    if (why) *why = w;
    return w ? 0 : CW_ACT_CUSTOM;
}
// the pack index the weapon in hand must use (H2): custom = the custom item in hand and routing on
static inline uint16_t CwPickPack(int custom, uint32_t type) {
    if (custom && type == CW_KATANA) return (uint16_t)CW_PACK;
    const uint64_t k = MsPackKey(type);
    return k ? (uint16_t)(k - MS_KEY_BASE) : 0;
}
// H2: clear [ctrl+0xA68] before the game's refresh, so SetForm does not return early on the same type with another pack due
static inline int CwA68Clear(uint16_t want, uint16_t lastPack, uint32_t a68, uint32_t type) { return type && want && want != lastPack && a68 == type; }
// H2 after the call: the pack now installed (0 = not known: another form, or nothing installed)
static inline uint16_t CwLastPackAfter(uint32_t a68, uint32_t type, uint16_t want) { return type && a68 == type ? want : 0; }
// routing to our pack allowed now
static inline int CwRouteOn(int on, int moves, int patched, int packReady, int online) { return on && moves && patched && packReady && !online; }
// tick: the weapon in hand is installed on the wrong pack -> refresh plan. 0 nothing, 1 refresh now, 2 wait (busy), 3 give up
static inline int CwRefreshPlan(int inHandCustom, uint16_t lastPack, uint16_t want, int busy, int tries) {
    if (!inHandCustom || lastPack == want) return 0;
    if (tries >= 3) return 3;
    return busy ? 2 : 1;
}
// 0 while Custom moves are on and pack 1F0 is still loading (m2 == 2, routing off). A refresh then installs the
// vanilla katana pack. Log 07:55:05.067 was that call, 104 ms before routing ON, and the 400 ms gate hid the next tick.
static inline int CwRefreshReady(int moves, int route, int m2) {
    return !(moves && !route && m2 == 2);
}

// ---- menu snapshot (Nioh3Training_CwInfo) -----------------------------------------------------------------------------------------
typedef struct {
    int size, on, moves, status;         // status 1 not checked, 0 ready, -1 off for this session
    int m2;                              // custom pack: 1 not started, 2 loading, 0 held and ready, -1 off for this session
    int patched, textOn, routed;         // the row holds the custom weapon; our name text served; the weapon in hand plays from our pack
    uint16_t item, donor;
    int owned;                           // copies in the bag (-1 = unknown, no save)
    int inHand;                          // the custom weapon is in your hands
    int seq, lastOk; char msg[160];      // last result
    char name[CW_NAME_MAX];              // ASCII copy of the name
} CwInfo;
#endif
