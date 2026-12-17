// extra_weapons_game.h (Nioh3Training, C) - Extra weapon slots on the game thread (EwTick from the pump). Branch extra-weapons, 2026-12-04.
// Logic: extra_weapons.h (tests/extra_weapons_test.c). Menu: Nioh3BossRematch extra_weapons_menu.h (Player > Extra weapon slots).
// [ExtraWeapons] in Nioh3Training.ini: Enabled (default 0 = the game is untouched: no reads, no writes, no calls), SettleMs (default 1000,
// the restore after OFF), Samurai1..3 / Ninja1..3 = the ring (written by the mod), RestoreSamurai / RestoreNinja (restore still pending).
//
// Static RE (Nioh3.exe v2.02 .text decrypted from the on-disk SteamStub, 2026-12-04; not seen live yet). Every address below is checked
// byte for byte at the first use; any difference = the feature stays off for the session with one 'EXTRA WEAPONS: off' log line.
//   215BE10 EquipBySlot(ctx=[4751530], slot, bagIdx, -, set, notify): body of the script native Player::SetEquipmentByBagIndex (native
//           table 2, 23E616C: slot = arg 0, bag = arg 2, set 0, notify 1). Calls 215BB8C(ctx, player, slot, bag, -, set, notify): the item
//           must fit the slot (551364: slots 0..3 need row+0x58 weapon type != 0) and, for slots 0..3, the style (3FBCD4: row+0xB0 bit 11
//           Samurai / bit 12 Ninja); unequips the old item (215F8F4), moves the bag markers (+0xE8 + set*4), writes the slot table (217D91C),
//           refreshes the player (205DD98) and the HUD flag 45C6F2F. The same routine the game's scripts use; nothing else is written.
//   Slot table u32 bag index at inv + 0x23B630 + (set*17 + slot)*4 (55300C); set = style ([inv+0x23B62C], = [pc+0x2470]).
//   Weapon in hand: pc = [player+0x3A0], byte [pc + style*0xF70 + 0x14F8] != 0 = slot 0, else slot 1 (400B14; when [pc+0x188] & 2 the
//           game uses slots 2 / 3 instead: then this feature waits). The game's switch (input 4 -> 846FBC -> 845970) only flips that byte.
//   Player = [[G]+0x11B0], decoded from 723018 (the call at the top of 215BE10). Item rows: F4DBC([[db]+0x68], id) (the call 215BB8C makes),
//           db decoded from 215BB8C. Name: TextGetById(34E3B8(row)) (34E3B8 = the item name id the game's UI uses).
//   How it works (2026-12-06 rework): the game's own weapon switch (RB + LT) is left exactly as it is (no input is read, sent or changed).
//           Once the weapon in hand has stayed the same for EW_FOLLOW_MS after a switch (the swap move is over), the slot you just put away
//           gets the next weapon of the list (EquipBySlot above), so RB + LT cycles weapons 1 -> 2 -> 3.
//   Online: [[pm]+0x34] 1 or 2 (pm decoded from 85930) = co-op / online: nothing is changed then.
// Save safety: weapons only change slot, through the game's own equip routine, and only the slot that is NOT in your hands. No item is
// created, removed or duplicated; no native array grows. A save written while an extra weapon is loaded simply has that weapon equipped.
// The same weapon picked at two ring positions (2026-12-16) is only a second ring entry: the equip routine is never called with a bag
// record that is in your hands or in the other game slot (EwGuard / EwEquip refuse it), so no slot table ever lists one record twice.
#include "extra_weapons.h"

static volatile LONG g_ew_on, g_ew_restore[2];
static volatile LONG g_ew_ctrl;                // [ExtraWeapons] Control: 0 = Cycle (the game's swap 1 -> 2 -> 3), 1 = Direct (R1 / RB + d-pad up = weapon 3)
static int g_ew_settle = 1000;
static EwKey g_ew_key[2][EW_MAXPOS];          // game thread only
static int g_ew_loaded[2][2] = {{-1, -1}, {-1, -1}};
static volatile LONG g_ew_status = 1;          // 1 not checked, 0 ready, -1 off for this session
static char g_ew_ini[MAX_PATH];
static uintptr_t g_ew_fnEquip, g_ew_fnRow, g_ew_fnName;
static uint64_t g_ew_gPlayer, g_ew_gDb, g_ew_gPm; static uint32_t g_ew_plOff;
static volatile LONG g_ew_want;                // GetTickCount of the last menu snapshot request
static volatile LONG g_ew_reqOn, g_ew_reqStyle, g_ew_reqPos, g_ew_reqIdx;  // one menu edit for the game thread
static SRWLOCK g_ew_lock = SRWLOCK_INIT;
static EwSnap g_ew_snap;
static int g_ew_fails;
static uint8_t g_ew_skip[2][EW_MAXPOS];       // ring entry the pre-check refused this session (left out of the cycle until it is edited / ON again)
static const char* const kEwStyleKey[2] = {"Samurai", "Ninja"};

static void EwSaveKey(int s, int p) {
    char k[24], v[64]; snprintf(k, sizeof k, "%s%d", kEwStyleKey[s], p + 1);
    EwKeyFormat(&g_ew_key[s][p], v, sizeof v);
    WritePrivateProfileStringA("ExtraWeapons", k, v, g_ew_ini);
}
static void EwSaveRestore(int s) { WritePrivateProfileStringA("ExtraWeapons", s ? "RestoreNinja" : "RestoreSamurai", g_ew_restore[s] ? "1" : "0", g_ew_ini); }
static void EwLoadIni(const char* ini) {
    snprintf(g_ew_ini, sizeof g_ew_ini, "%s", ini);
    g_ew_on = GetPrivateProfileIntA("ExtraWeapons", "Enabled", 0, ini) ? 1 : 0;
    g_ew_ctrl = GetPrivateProfileIntA("ExtraWeapons", "Control", 0, ini) == 1 ? 1 : 0;
    int st = (int)GetPrivateProfileIntA("ExtraWeapons", "SettleMs", 1000, ini); g_ew_settle = st < 300 ? 300 : st > 10000 ? 10000 : st;
    g_ew_restore[0] = GetPrivateProfileIntA("ExtraWeapons", "RestoreSamurai", 0, ini) ? 1 : 0;
    g_ew_restore[1] = GetPrivateProfileIntA("ExtraWeapons", "RestoreNinja", 0, ini) ? 1 : 0;
    int n[2] = {0, 0};
    for (int s = 0; s < 2; ++s) for (int p = 0; p < EW_MAXPOS; ++p) {
        char k[24], v[64]; snprintf(k, sizeof k, "%s%d", kEwStyleKey[s], p + 1);
        GetPrivateProfileStringA("ExtraWeapons", k, "", v, sizeof v, ini);
        n[s] += EwKeyParse(v, &g_ew_key[s][p]);
    }
    Log("EXTRA WEAPONS: [ExtraWeapons] Control %s", g_ew_ctrl ? "1 = Direct (R1 / RB + d-pad up goes to weapon 3)" : "0 = Cycle (the game's swap: 1 -> 2 -> 3)");
    Log("EXTRA WEAPONS: [ExtraWeapons] Enabled %d, SettleMs %d, ring Samurai %d / Ninja %d weapons, restore pending %d / %d%s", (int)g_ew_on, g_ew_settle,
        n[0], n[1], (int)g_ew_restore[0], (int)g_ew_restore[1], g_ew_on ? "" : " (off: the game is not touched)");
}

// ---- code checks (once, game thread) ------------------------------------------------------------------------------------------------
static int EwNib(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0; }
static __attribute__((noinline)) int EwBytes(uintptr_t a, const char* pat) {  // "48 8B ?? .."; 1 = match
    if (!a) return 0;
    __try {
        const uint8_t* p = (const uint8_t*)a;
        for (const char* q = pat; *q;) {
            if (*q == ' ') { ++q; continue; }
            if (q[0] != '?' && *p != (uint8_t)(EwNib(q[0]) << 4 | EwNib(q[1]))) return 0;
            ++p; q += 2;
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Custom weapon (custom_weapon_game.h, 2026-12-17) may hold entry hooks on 74C1DC / 11793F0 / 95ED60 / 5A4B04: their original first bytes
// are kept here, so the byte checks that run after them (MovesetSwap, the Direct swap) still see the game's code. EwBytesH = EwBytes on
// that view (the saved bytes, then the live ones).
#define CW_NHOOK 4
static struct { uintptr_t site; int n; uint8_t orig[24]; } g_cw_hk[CW_NHOOK];
static __attribute__((noinline)) int EwBytesH(uintptr_t a, const char* pat) {
    int k = 0; while (k < CW_NHOOK && !(a && g_cw_hk[k].site == a)) ++k;
    if (k == CW_NHOOK) return EwBytes(a, pat);
    __try {
        int i = 0;
        for (const char* q = pat; *q;) {
            if (*q == ' ') { ++q; continue; }
            const uint8_t b = i < g_cw_hk[k].n ? g_cw_hk[k].orig[i] : *(const uint8_t*)(a + i);
            if (q[0] != '?' && b != (uint8_t)(EwNib(q[0]) << 4 | EwNib(q[1]))) return 0;
            ++i; q += 2;
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uintptr_t EwRel(uintptr_t insn, int dispAt, int len) { int32_t d; memcpy(&d, (const void*)(insn + dispAt), 4); return insn + len + (intptr_t)d; }
static int EwInImage(uintptr_t a) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
    return a > B + 0x1000 && a < B + nt->OptionalHeader.SizeOfImage;
}
static __attribute__((noinline)) const char* EwVerifyWhy(void) {
    const uintptr_t eq = Grva(0x215BE10) ? B + Grva(0x215BE10) : 0;
    if (!EwBytes(eq, "48 89 5C 24 08 57 48 83 EC 40 E8 ?? ?? ?? ?? 44 8A 4C 24 78 48 8B D8 8B 7C 24 70 44 88 4C 24 30 45 8B C8 44 8B C2 89 7C 24 28 48 8B D0 E8"))
        return "EquipBySlot 215BE10 bytes differ";
    __try {
        const uintptr_t pl = EwRel(eq + 10, 1, 5), core = EwRel(eq + 0x2D, 1, 5);
        if (!EwInImage(pl) || !EwBytes(pl, "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 48 8B 80 ?? ?? ?? ?? C3")) return "player getter 723018 bytes differ";
        g_ew_gPlayer = EwRel(pl, 3, 7); memcpy(&g_ew_plOff, (const void*)(pl + 15), 4);
        if (!EwInImage(core) || !EwBytes(core, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 20 48 63 7C 24 78 41 8D 40 F1"))
            return "equip core 215BB8C bytes differ";
        if (!EwBytes(core + 0x63, "48 8B 0D ?? ?? ?? ?? 48 8B 49 68 E8") || !EwBytes(core + 0xD9, "C7 84 B8 E8 00 00 00 11 00 00 00 44 8B CF 41 89 9C BE E8 00 00 00"))
            return "equip core 215BB8C body differs (item table / slot markers)";
        g_ew_gDb = EwRel(core + 0x63, 3, 7);
        g_ew_fnRow = EwRel(core + 0x6E, 1, 5);
        if (!EwInImage(g_ew_fnRow) || !EwBytes(g_ew_fnRow, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B 59 20")) return "item row lookup F4DBC bytes differ";
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while decoding"; }
    if (!Grva(0x55300C) || !EwBytes(B + Grva(0x55300C), "48 8B 09 49 63 C0 4C 6B C0 44 49 03 C8 85 D2 78 11 48 63 C2 48 83 F8 11 73 08 8B 84 81 30 B6 23 00 C3"))
        return "slot table getter 55300C differs (inv+0x23B630, 17 slots per set)";
    if (!Grva(0x400B14) || (!EwBytes(B + Grva(0x400B14), "48 8B 01 44 0F B7 D2 33 D2 4C 8B 88 A0 03 00 00 4D 85 C9 74 37 49 63 81 70 24 00 00 4C 69 C0 70 0F 00 00 43 8A 84 08 F8 14 00 00 84 C0 0F 94 C2 41 F6 81 88 01 00 00 02") &&
                            !EwBytes(B + Grva(0x400B14), "48 89 5C 24 08 57 48 83 EC 20 4C 8B 11 0F B7 FA 48 8B D9 4D 8B 8A A0 03 00 00 4D 85 C9 74 64 49 63 81 70 24 00 00 49 8B CA 4C 69 C0 70 0F 00 00 47 8A 9C 08 F8 14 00 00 45 33 C9 45 84 DB 41 0F 94 C1 E8")))
        return "weapon-in-hand reader 400B14 differs (pc+0x2470 / 0xF70 / 0x14F8 / 0x188)";
    if (!Grva(0x551364) || !EwBytes(B + Grva(0x551364), "48 83 EC 28 44 8B C2 83 FA 03 76 39") || !EwBytes(B + Grva(0x551364) + 0x45, "83 79 58 00 0F 95 C0"))
        return "slot fit check 551364 differs (row+0x58)";
    if (!Grva(0x3FBCD4) || !EwBytes(B + Grva(0x3FBCD4), "85 D2 74 13 83 FA 01 74 03 32 C0 C3 8B 81 B0 00 00 00 C1 E8 0C EB 09 8B 81 B0 00 00 00 C1 E8 0B 24 01 C3"))
        return "style check 3FBCD4 differs (row+0xB0 bits 11 / 12)";
    if (!Grva(0x85930) || !EwBytes(B + Grva(0x85930), "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 83 78 34 01 0F 94 C0 C3")) return "online check 85930 differs";
    g_ew_gPm = EwRel(B + Grva(0x85930), 3, 7);
    if (!Grva(0x4751530) || !Grva(0x5A4B04)) return "inventory / text address not found";
    g_ew_fnName = Grva(0x34E3B8) && EwBytes(B + Grva(0x34E3B8), "48 83 EC 28 44 8B 49 74 4C 8B C1 45 85 C9 0F 85 ?? ?? ?? ?? 41 8B 40 68 48 83 C4 28 C3") ? B + Grva(0x34E3B8) : 0;
    g_ew_fnEquip = eq;
    return 0;
}
static int EwReady(void) {
    if (g_ew_status == 1) {
        const char* why = EwVerifyWhy();
        if (why) { Log("EXTRA WEAPONS: off for this session: %s (game patch?) - nothing was changed", why); PSkip_Off("Training", "EXTRA WEAPONS", "ExtraWeapons Enabled"); }
        else Log("EXTRA WEAPONS: game code checked: equip +%llX, player [+%llX]+0x%X, item rows +%llX (db +%llX), names %s, online [+%llX]+0x34",
                 (unsigned long long)(g_ew_fnEquip - B), (unsigned long long)(g_ew_gPlayer - B), g_ew_plOff, (unsigned long long)(g_ew_fnRow - B),
                 (unsigned long long)(g_ew_gDb - B), g_ew_fnName ? "on" : "off (bytes differ: ids shown)", (unsigned long long)(g_ew_gPm - B));
        InterlockedExchange(&g_ew_status, why ? -1 : 0);
    }
    return g_ew_status == 0;
}

// ---- reads (game thread; every one SEH-guarded) -------------------------------------------------------------------------------------
static __attribute__((noinline)) int EwRd(uint64_t a, void* o, unsigned n) {
    if (a < 0x10000ull) return 0;
    __try { memcpy(o, (const void*)(uintptr_t)a, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uint64_t EwInv(uint64_t* ctxOut) {
    uint64_t ctx = 0, inv = 0;
    if (!GrRd64(Grva(0x4751530), &ctx) || ctx < 0x10000ull || !Rd64(ctx, &inv) || inv < 0x10000ull) return 0;
    if (ctxOut) *ctxOut = ctx;
    return inv;
}
static uint64_t EwPc(void) {
    uint64_t t = 0, pl = 0, pc = 0;
    if (!Rd64(g_ew_gPlayer, &t) || !t || !Rd64(t + g_ew_plOff, &pl) || !pl || !Rd64(pl + 0x3A0, &pc) || pc < 0x10000ull) return 0;
    return pc;
}
static int EwOnline(void) {
    uint64_t pm = 0; int32_t m = 0;
    if (!Rd64(g_ew_gPm, &pm) || !pm) return 0;
    return EwRd(pm + 0x34, &m, 4) && (m == 1 || m == 2);
}
static uint32_t EwNat(uint64_t inv, int set, int slot) {
    uint32_t v = EW_NONE;
    if (!EwRd(inv + 0x23B630 + (uint64_t)(set * 17 + slot) * 4, &v, 4) || v >= EW_MAXBAG) return EW_NONE;
    return v;
}
static int EwBagCount(uint64_t inv, uint32_t* n) {
    uint64_t c = 0;
    if (!EwRd(inv + 0x927D0, &c, 8) || c > EW_MAXBAG) return 0;
    *n = (uint32_t)c; return 1;
}
static uint64_t EwRec(uint64_t inv, uint32_t i) { return inv + 0x10 + (uint64_t)i * 0xF0; }
// item master: 0 = unknown id, else bit 0 Samurai weapon, bit 1 Ninja weapon, bit 7 = looked up (cache per id, game data does not change)
static uint8_t g_ew_kind[65536];
static __attribute__((noinline)) uint64_t EwRow(uint16_t id) {
    uint64_t db = 0, t = 0;
    if (!id || id == 0xFFFF || !Rd64(g_ew_gDb, &db) || !db || !Rd64(db + 0x68, &t) || !t) return 0;
    __try { return ((uint64_t (*)(uint64_t, uint32_t))g_ew_fnRow)(t, id); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uint8_t EwKind(uint16_t id) {
    if (g_ew_kind[id]) return g_ew_kind[id];
    const uint64_t row = EwRow(id);
    uint32_t wt = 0, fl = 0; uint8_t k = 0x80;
    if (row && EwRd(row + 0x58, &wt, 4) && EwRd(row + 0xB0, &fl, 4) && wt) k |= (uint8_t)(((fl >> 11) & 1) | (((fl >> 12) & 1) << 1));
    if (row) g_ew_kind[id] = k;  // a failed lookup (tables not ready) is tried again later
    return k;
}
static int EwIsWeapon(uint16_t id, int set) { return (EwKind(id) >> set) & 1; }
// names (game thread fills, menu reads)
#define EW_NAMES 512
static struct { uint16_t id; char name[EW_NAME]; } g_ew_names[EW_NAMES];
static volatile LONG g_ew_nnames;
static __attribute__((noinline)) int EwNameGame(uint16_t id, char* out, int cap) {
    if (!g_ew_fnName || cap < 2) return 0;
    const uint64_t row = EwRow(id); if (!row) return 0;
    __try {
        const uint32_t nid = ((uint32_t (*)(uint64_t))g_ew_fnName)(row);
        const uint16_t* w = nid ? (const uint16_t*)((const wchar_t* (*)(uint32_t))(B + Grva(0x5A4B04)))(nid) : 0;
        if (!w) return 0;
        int o = 0;
        for (int i = 0; w[i] && o < cap - 1 && i < 200; ++i) { const uint16_t c = w[i]; out[o++] = c >= 32 && c < 127 ? (char)c : c == 0x2019 ? '\'' : '?'; }
        out[o] = 0; return o > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static const char* EwNameCached(uint16_t id) {
    const LONG n = g_ew_nnames;
    for (LONG i = 0; i < n; ++i) if (g_ew_names[i].id == id) return g_ew_names[i].name;
    return 0;
}
static void EwNameEnsure(uint16_t id, int* budget) {  // game thread
    if (!id || EwNameCached(id) || *budget <= 0 || g_ew_nnames >= EW_NAMES) return;
    --*budget;
    const LONG n = g_ew_nnames;
    g_ew_names[n].id = id;
    if (!EwNameGame(id, g_ew_names[n].name, EW_NAME)) snprintf(g_ew_names[n].name, EW_NAME, "Weapon %X", id);
    InterlockedExchange(&g_ew_nnames, n + 1);  // published after the text is complete
}
static const char* EwLogName(uint16_t id) { const char* s = EwNameCached(id); return s ? s : "?"; }

// ---- bag view of one tick -----------------------------------------------------------------------------------------------------------
static uint16_t g_ew_ids[EW_MAXBAG]; static uint64_t g_ew_ser[EW_MAXBAG]; static uint32_t g_ew_n;
static int EwReadBag(uint64_t inv) {
    uint32_t n = 0;
    if (!EwBagCount(inv, &n)) return 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t r = EwRec(inv, i);
        if (!EwRd(r, &g_ew_ids[i], 2) || !EwRd(r + 0x28, &g_ew_ser[i], 8)) return 0;
    }
    g_ew_n = n;
    return 1;
}
// ring of style s as bag indexes (EW_NONE = empty / not owned / not a weapon of s). Matches that are not exact refresh the stored key.
// Two copies of one weapon (same item id) are two keys and never resolve to one record (EwResolveRing); the same weapon picked at two
// positions has identical keys, kept identical: any match that is not exact refreshes the key (index / serial), at every position alike.
static void EwRing(int s, uint32_t ring[EW_MAXPOS], uint8_t* state) {
    uint32_t res[EW_MAXPOS]; int wk[EW_MAXPOS];
    EwResolveRing(g_ew_key[s], g_ew_ids, g_ew_ser, g_ew_n, res, wk);
    for (int p = 0; p < EW_MAXPOS; ++p) {
        uint32_t i = res[p];
        uint8_t st = EwKeyEmpty(&g_ew_key[s][p]) ? EW_ST_EMPTY : i == EW_NONE ? EW_ST_MISSING : EW_ST_OK;
        if (i != EW_NONE && !EwIsWeapon(g_ew_ids[i], s)) { i = EW_NONE; st = EW_ST_BAD; }
        if (i != EW_NONE && (g_ew_key[s][p].idx != i || g_ew_key[s][p].serial != g_ew_ser[i])) {
            Log("EXTRA WEAPONS: %s weapon %d (%s) found at bag %u (was %u, serial %llX -> %llX%s): key refreshed", kEwStyleKey[s], p + 1, EwLogName(g_ew_ids[i]),
                i, g_ew_key[s][p].idx, (unsigned long long)g_ew_key[s][p].serial, (unsigned long long)g_ew_ser[i], wk[p] ? ", weak match" : "");
            g_ew_key[s][p].idx = i; g_ew_key[s][p].serial = g_ew_ser[i]; EwSaveKey(s, p);
        }
        if (i != EW_NONE && g_ew_skip[s][p]) { i = EW_NONE; st = EW_ST_SKIP; }
        ring[p] = i;
        if (state) state[p] = st;
    }
}
static void EwSetKey(int s, int p, uint32_t i, const char* why) {
    EwKey k = {0, 0, EW_NONE};
    if (i != EW_NONE && i < g_ew_n) { k.id = g_ew_ids[i]; k.serial = g_ew_ser[i]; k.idx = i; }
    g_ew_key[s][p] = k; EwSaveKey(s, p); g_ew_skip[s][p] = 0;
    for (int j = 0; j < 2; ++j) if (g_ew_loaded[s][j] == p) g_ew_loaded[s][j] = -2 - p;  // that game slot no longer holds position p's weapon
    if (k.id) Log("EXTRA WEAPONS: %s weapon %d = %s (item %X, bag %u, serial %llX) - %s", kEwStyleKey[s], p + 1, EwLogName(k.id), k.id, i, (unsigned long long)k.serial, why);
    else Log("EXTRA WEAPONS: %s weapon %d cleared - %s", kEwStyleKey[s], p + 1, why);
}
static void EwDiag(void) {  // once: is +0x28 a usable per-record serial? (decides how reliably ring entries survive bag changes)
    static int done; if (done || !g_ew_n) return; done = 1;
    int w = 0, zero = 0, dup = 0;
    for (uint32_t i = 0; i < g_ew_n; ++i) {
        if (!(EwKind(g_ew_ids[i]) & 3)) continue;
        ++w; if (!g_ew_ser[i]) ++zero;
        for (uint32_t j = 0; j < i; ++j) if (g_ew_ser[j] == g_ew_ser[i] && g_ew_ids[j] == g_ew_ids[i]) { ++dup; break; }
    }
    Log("EXTRA WEAPONS: bag %u records, %d weapons; record +0x28: %d zero, %d duplicate (id, value) pairs (0 / 0 = a per-weapon serial, ring keys are exact)", g_ew_n, w, zero, dup);
}

// ---- menu snapshot ------------------------------------------------------------------------------------------------------------------
static void EwBuildSnap(uint64_t inv, int style, int active) {
    static EwSnap s; int budget = 24;
    memset(&s, 0, sizeof s);
    s.size = sizeof s; s.ok = 1; s.style = style; s.active = active; s.on = g_ew_on; s.restore[0] = g_ew_restore[0]; s.restore[1] = g_ew_restore[1];
    s.status = g_ew_status;
    for (int set = 0; set < 2; ++set) {
        for (int j = 0; j < 2; ++j) s.nat[set][j] = EwNat(inv, set, j);
        EwRing(set, s.ringIdx[set], s.ringState[set]);
        for (int p = 0; p < EW_MAXPOS; ++p) { s.ringId[set][p] = g_ew_key[set][p].id; EwNameEnsure(g_ew_key[set][p].id, &budget); }
        for (uint32_t i = 0; i < g_ew_n && s.nown[set] < EW_MAXOWN; ++i)
            if (EwIsWeapon(g_ew_ids[i], set)) { s.own[set][s.nown[set]] = i; s.ownId[set][s.nown[set]] = g_ew_ids[i]; ++s.nown[set]; EwNameEnsure(g_ew_ids[i], &budget); }
    }
    AcquireSRWLockExclusive(&g_ew_lock); g_ew_snap = s; ReleaseSRWLockExclusive(&g_ew_lock);
}
static void EwSnapNotReady(int status) {
    AcquireSRWLockExclusive(&g_ew_lock);
    memset(&g_ew_snap, 0, sizeof g_ew_snap); g_ew_snap.size = sizeof g_ew_snap; g_ew_snap.status = status; g_ew_snap.on = g_ew_on;
    g_ew_snap.style = g_ew_snap.active = -1;
    ReleaseSRWLockExclusive(&g_ew_lock);
}

// ---- the tick -----------------------------------------------------------------------------------------------------------------------
static __attribute__((noinline)) int EwEquip(uint64_t ctx, uint64_t inv, int set, int slot, int inHand, uint32_t idx, int pos, const char* why) {
    const uint32_t other = EwNat(inv, set, 1 - slot), before = EwNat(inv, set, slot);
    uint32_t mark = 0; uint16_t id = idx < g_ew_n ? g_ew_ids[idx] : 0;
    if (idx >= g_ew_n || idx == other || !EwIsWeapon(id, set) || !EwRd(EwRec(inv, idx) + 0xE8 + (uint64_t)set * 4, &mark, 4) || mark != 0x11) {
        Log("EXTRA WEAPONS: %s weapon %d (bag %u item %X) not put in slot %d: %s", kEwStyleKey[set], pos + 1, idx, id, slot + 1,
            idx == other ? "it is in the other slot" : mark != 0x11 ? "the game has it equipped elsewhere" : "not a weapon of this style now");
        return -1;
    }
    int ok = 0;
    __try {
        ((void (*)(uint64_t, int, int, uint64_t, int, int))g_ew_fnEquip)(ctx, slot, (int)idx, 0, set, 1);
        ok = EwNat(inv, set, slot) == idx && EwNat(inv, set, 1 - slot) == other;
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("EXTRA WEAPONS: equip fault %08lX", GetExceptionCode()); ok = 0; }
    int b2 = 8; EwNameEnsure(id, &b2);
    Log("EXTRA WEAPONS: %s slot %d (%s): %s -> weapon %d %s (bag %u item %X) - %s%s", kEwStyleKey[set], slot + 1, inHand ? "in your hands" : "put away",
        before == EW_NONE ? "empty" : before < g_ew_n ? EwLogName(g_ew_ids[before]) : "?", pos + 1, EwLogName(id), idx, id, why, ok ? "" : " - FAILED (slot did not change as expected)");
    return ok;
}
// ---- Duplicate weapon (2026-12-16): a real second copy of a bag weapon through the game's own add routine ----------------------------
// See extra_weapons.h (EwDupWhy / EwDupDesc / EwDupResultWhy). Game thread only. Checked once, at the first request (independent of the
// rest of this feature: a mismatch only turns Duplicate off, with one log line):
//   54D324 InventoryAddItem(ctx = [4751530], out, desc, int* bagIdx, u8 noCap): prologue (from +5: [Debug] InvLog may hook the first 5
//          bytes), its weapon path (F464C record base, [pm]+0x30 / F5454 >= 2000 cap, the 2500-record scan for id 0), the *bagIdx store at
//          the end ([rsp+X] = where the prologue saved r9). F464C and F5454 are decoded from that weapon path and byte-checked too.
//   54CD6A (inside the ItemDesc builder 54CCD0) the serial: rcx = [G]; desc+0x28 = ([[G]]+8)++ with G = 4751530 (decoded and compared).
static volatile LONG g_ew_dupStatus = 1;      // 1 not checked, 0 ready, -1 off for this session
static uintptr_t g_ew_fnAdd, g_ew_fnCount;
static volatile LONG g_ew_reqDup, g_ew_reqDupIdx; // one Duplicate request for the game thread (bag index)
static volatile LONG g_ew_dupSeq, g_ew_dupOk;     // finished requests, result of the last one (1 added, 0 not)
static char g_ew_dupMsg[160];                     // text of the last result (written before g_ew_dupSeq is bumped)
static uintptr_t EwScan(uintptr_t lo, uintptr_t len, const char* pat, int* count) {  // first match in [lo, lo + len), *count = matches (max 2)
    uintptr_t hit = 0; int n = 0;
    for (uintptr_t a = lo; a < lo + len && n < 2; ++a) if (EwBytes(a, pat)) { if (!n) hit = a; ++n; }
    if (count) *count = n;
    return hit;
}
static __attribute__((noinline)) const char* EwDupVerifyWhy(void) {
    if (!EwReady()) return "the Extra weapon slots code check failed";
    const uintptr_t add = Grva(0x54D324) ? B + Grva(0x54D324) : 0, ser = Grva(0x54CD6A) ? B + Grva(0x54CD6A) : 0;
    if (!add || !EwBytes(add + 5, "41 54 41 55 41 56 41 57 48 8D AC 24 ?? FE FF FF 48 81 EC ?? 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 ?? ?? 00 00 4C 8B E9"))
        return "add routine 54D324 prologue differs";
    __try {
        int c = 0;
        const uintptr_t w = EwScan(add + 0x40, 0x1000, "48 83 C1 10 E8 ?? ?? ?? ?? 41 83 CF FF 4C 8B E0 38 9D ?? ?? 00 00 75 ?? E8 ?? ?? ?? ?? 3B C6 75 ?? 49 8B CD E8 ?? ?? ?? ?? 3D D0 07 00 00 0F 8D", &c);
        if (!w || c != 1) return "add routine 54D324 weapon path not found (record base / 2000 cap)";
        if (!EwScan(w + 0x30, 0x40, "48 81 C1 F0 00 00 00 48 3D C4 09 00 00 7C", &c) || c != 1) return "add routine 54D324 bag scan (2500 records of 0xF0) differs";
        const uintptr_t rec = EwRel(w + 4, 1, 5), cnt = EwRel(w + 36, 1, 5);
        if (!EwInImage(rec) || !EwBytes(rec, "8B C2 48 3B 81 C0 27 09 00 73 0B 48 69 C0 F0 00 00 00 48 03 C1 C3")) return "bag record getter F464C differs";
        if (!EwInImage(cnt) || !EwBytes(cnt, "48 83 EC 28 48 8B 09 45 33 C9 48 83 C1 10 33 D2 45 8B C1 E8 ?? ?? ?? ?? BA C4 09 00 00")) return "item count F5454 differs";
        if (EwRel(cnt + 19, 1, 5) != rec) return "item count F5454 does not use F464C";
        const uintptr_t sv = EwScan(add + 0x2C, 0x20, "4C 89 4C 24 ??", &c);
        if (!sv || c != 1) return "add routine 54D324: bagIdx (r9) save not found";
        const uintptr_t st = EwScan(w, 0x800, "48 8B 44 24 ?? 48 85 C0 74 03 44 89 38", &c);
        if (!st || c != 1 || *(const uint8_t*)(st + 4) != *(const uint8_t*)(sv + 4)) return "add routine 54D324: bagIdx store differs";
        if (!ser || !EwBytes(ser, "48 8B 0D ?? ?? ?? ?? 48 8B 5C 24 30 48 8B 6C 24 38 48 8B 74 24 40 48 8B 11 48 8B 4A 08 48 8D 41 01 48 89 42 08 48 8B C7 48 89 4F 28"))
            return "serial counter 54CD6A differs";
        if (!Grva(0x4751530) || EwRel(ser, 3, 7) != B + Grva(0x4751530)) return "serial counter 54CD6A uses another global";
        g_ew_fnCount = cnt;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while decoding"; }
    g_ew_fnAdd = add;
    return 0;
}
static int EwDupReady(void) {
    if (g_ew_dupStatus == 1) {
        const char* why = EwDupVerifyWhy();
        if (why) Log("EXTRA WEAPONS: Duplicate off for this session: %s (game patch?) - nothing was changed", why);
        else Log("EXTRA WEAPONS: Duplicate code checked: add +%llX, item count +%llX, serial counter [[+%llX]]+8",
                 (unsigned long long)(g_ew_fnAdd - B), (unsigned long long)(g_ew_fnCount - B), (unsigned long long)Grva(0x4751530));
        InterlockedExchange(&g_ew_dupStatus, why ? -1 : 0);
    }
    return g_ew_dupStatus == 0;
}
static void EwDupDone(int ok, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_ew_dupMsg, sizeof g_ew_dupMsg, fmt, ap); va_end(ap);
    Log("EXTRA WEAPONS: Duplicate: %s", g_ew_dupMsg);
    InterlockedExchange(&g_ew_dupOk, ok); InterlockedIncrement(&g_ew_dupSeq);
}
// one Duplicate request (game thread, a save loaded): 1 = a second copy is in the bag
static __attribute__((noinline)) int EwDupRun(uint64_t ctx, uint64_t inv, uint32_t src) {
    if (!EwDupReady()) { EwDupDone(0, "not available (game code differs, see the log)"); return 0; }
    if (!EwReadBag(inv)) { EwDupDone(0, "inventory not readable"); return 0; }
    const uint16_t id = src < g_ew_n ? g_ew_ids[src] : 0;
    uint32_t used = EwBagUsed(g_ew_ids, g_ew_n); int32_t gameUsed = -1;
    __try { gameUsed = ((int32_t (*)(uint64_t))g_ew_fnCount)(ctx); } __except (EXCEPTION_EXECUTE_HANDLER) { gameUsed = -1; }
    if (gameUsed < 0) { EwDupDone(0, "item count failed"); return 0; }
    if ((uint32_t)gameUsed > used) used = (uint32_t)gameUsed;
    const uint32_t freeIdx = EwBagFree(g_ew_ids, g_ew_n);
    int bud = 4; if (id) EwNameEnsure(id, &bud);
    const char* why = EwDupWhy(EwOnline(), used, freeIdx, src, g_ew_n, id, id ? (EwKind(id) & 3) != 0 : 0);
    if (why) { EwDupDone(0, "bag %u (%s) not duplicated: %s", src, id ? EwLogName(id) : "-", why); return 0; }
    uint8_t srcRec[EW_REC], rec[EW_REC]; uint64_t ctr = 0;
    if (!EwRd(EwRec(inv, src), srcRec, EW_REC) || !EwRd(inv + 8, &ctr, 8)) { EwDupDone(0, "bag %u not readable", src); return 0; }
    uint8_t desc[EW_DUP_DESC] __attribute__((aligned(16))), out[EW_DUP_DESC] __attribute__((aligned(16)));
    uint64_t oldSer; memcpy(&oldSer, srcRec + 0x28, 8);
    int idx = -1, fault = 0;
    __try {
        const uint64_t serial = (*(volatile uint64_t*)(uintptr_t)(inv + 8))++;  // the game's serial counter, exactly as 54CCD0 (54CD6A) takes one
        EwDupDesc(desc, srcRec, serial); memset(out, 0, sizeof out);
        ((void* (*)(uint64_t, void*, void*, int*, uint8_t))g_ew_fnAdd)(ctx, out, desc, &idx, 0);
        ctr = serial;
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = (int)GetExceptionCode(); }
    if (fault) { InterlockedExchange(&g_ew_dupStatus, -1); EwDupDone(0, "bag %u: the add routine faulted %08X - Duplicate off for this session", src, (unsigned)fault); return 0; }
    const int rd = idx >= 0 && idx < (int)EW_MAXBAG && EwRd(EwRec(inv, (uint32_t)idx), rec, EW_REC);
    uint8_t srcNow[EW_REC]; const int rs = EwRd(EwRec(inv, src), srcNow, EW_REC);
    const char* bad = EwDupResultWhy(idx, src, rd ? rec : 0, rs ? srcNow : 0, id, ctr);
    EwReadBag(inv);
    if (bad) { EwDupDone(0, "%s (bag %u item %X serial %llX): %s (new bag index %d, serial %llX, free record was %u)", EwLogName(id), src, id,
                         (unsigned long long)oldSer, bad, idx, (unsigned long long)ctr, freeIdx); return 0; }
    EwDupDone(1, "%s duplicated: bag %u (serial %llX) -> new bag %d (serial %llX); %u items before", EwLogName(id), src, (unsigned long long)oldSer, idx,
              (unsigned long long)ctr, used);
    return 1;
}

// ---- Control Direct: R1 / RB + d-pad up goes straight to weapon 3 (human 2026-12-06) ------------------------------------------------
// The pad is only READ (xinput snapshot, nothing masked, changed or sent). Weapon 3 is loaded into the put-away slot with the game's equip
// routine, then the game's own weapon-swap move is started on the player (SetActionID forced transition 66C4A8, the routine the mod uses for
// boss moves). The start of a swap move runs the game's swap code itself (8457D0: swap flag bit 9 -> 846FBC request -> 845970 at the swap
// frame), so weapon 3 comes into your hands with the game's animation. Swap moves seen in the log: Samurai 1104 (1102 a variant), Ninja
// 1570 (short) - a press that did not swap moves on to the next candidate and says so in the log.
static const uint32_t kEwSwapAct[2][2] = {{1104, 1102}, {25001, 1570}};  // Ninja: 25001 = the RB-held stance the RB + d-pad down swap runs in (human 2026-12-06: 1570 is the guard swap and crouches)
static int g_ew_swCand[2];
static int EwPadButtons(void) {
    static SmXgsFn xgs; static int tried;
    if (!xgs && !tried) { tried = 1; HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll"); xgs = x ? (SmXgsFn)(ControllerFeaturesOn() ? (void*)GetProcAddress(x, "XInputGetState") : 0) : 0; }
    return xgs ? GatePadSnapButtons(xgs) : 0;
}
static uint64_t EwPlayerCtrl(void) {  // [[actor+0x3B0]+8], whose +0xE0 is the actor
    uint64_t t = 0, pl = 0, ai = 0, ctrl = 0, back = 0;
    if (!Rd64(g_ew_gPlayer, &t) || !t || !Rd64(t + g_ew_plOff, &pl) || !pl || !Rd64(pl + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) return 0;
    return Rd64(ctrl + 0xE0, &back) && back == pl ? ctrl : 0;
}
static int EwHitAct(uint32_t a) { return (a >= 1470 && a <= 1480) || (a >= 4000 && a < 4200) || (a >= 10000 && a < 10200) || a == 6328; }  // hit reactions, downs, grabs
// The swap move alone does not swap (test 2026-12-06: 1104 played 1.2 s, weapon unchanged): RB + LT also posts the game's swap request
// 846FBC(ctrl, target slot, 1.0f, 0) -> [ctrl+0xA40] = 1, [+0xA44] = slot; the game carries it out at a swap move's start (8457D0) or at
// its swap frame (2F956C, frame flag bit 20 -> 845970). The mod posts that same request (it refuses by itself once the slot is in hand).
static int EwSwapRequest(uint64_t ctrl, int slot) {
    if (!EwBytes(B + Grva(0x846FBC), "83 FA 03 77 4C 48 8B 81 E0 00 00 00 4C 8B 90 A0 03 00 00")) return -1;
    int r = 0; __try { r = ((uint8_t (*)(uint64_t, int, float, uint8_t))(B + Grva(0x846FBC)))(ctrl, slot, 1.0f, 0) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { r = -1; }
    return r;
}
// Test 3 (2026-12-06): the request posted every frame was cleared every frame without a swap (60-80 re-posts per press). So the mod
// now does what the game does when a swap move STARTS with a request pending (the tail of 8457D0): bit 27 of [ctrl+0xA8], the swap
// routine 845970(ctrl, 0) (it flips the weapon in hand to [ctrl+0xA44]), then 74C1DC(ctrl, 0) and, if that says so, 4F3B20(ctrl, 0).
// Run once, on the first frame our swap move is the current move. 1 = weapon in hand changed, 0 = not, -1 = game code differs / fault.
static int EwSwapNow(uint64_t ctrl, int slot) {
    if (!EwBytes(B + Grva(0x845970), "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 55 41 54 41 55 41 56 41 57 48 8D 68 98 48 81 EC 40 01 00 00 45 33 ED") ||
        !EwBytesH(B + Grva(0x74C1DC), "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 81 E0") ||
        !EwBytes(B + Grva(0x4F3B20), "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 83 EC 20 48 8B 81 E0 00 00 00"))
        return -1;
    if (EwSwapRequest(ctrl, slot) <= 0) return 0;
    const uint64_t pc = EwPc(); int32_t st = -1; uint8_t b0 = 0, b1 = 0;
    const int rd = pc && EwRd(pc + 0x2470, &st, 4) && (st == 0 || st == 1) && EwRd(pc + (uint64_t)st * 0xF70 + 0x14F8, &b0, 1);
    __try {
        *(volatile uint64_t*)(ctrl + 0xA8) |= 1ull << 27;
        ((void (*)(uint64_t, uint8_t))(B + Grva(0x845970)))(ctrl, 0);
        if (((uint8_t (*)(uint64_t, uint8_t))(B + Grva(0x74C1DC)))(ctrl, 0)) ((void (*)(uint64_t, uint8_t))(B + Grva(0x4F3B20)))(ctrl, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return rd && EwRd(pc + (uint64_t)st * 0xF70 + 0x14F8, &b1, 1) && b1 != b0;
}
// start the game's swap move; 0 = started, else why not (text)
static const char* EwStartSwap(int style, int slot, uint64_t* ctrlOut, uint32_t* curOut, uint32_t* idOut) {
    // Boss Rematch hooks the first 10 bytes (ScProbe_MotionReq) and Training calls it through that hook too: check the bytes after it.
    if (!EwBytes(B + Grva(0x66C4A8) + 15, "48 8B 01 41 8B D8 0F 29 74 24 30 8B FA")) return "game code differs (move start 66C4A8)";
    if (!EwBytes(B + Grva(0x8458EC), "48 8B 81 E8 00 00 00 48 85 C0 74 16")) return "game code differs (swap check 8458EC)";
    const uint64_t ctrl = EwPlayerCtrl();
    if (!ctrl) return "no player";
    uint32_t cur = 0; __try { cur = IhReadAction(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { return "move read failed"; }
    *ctrlOut = ctrl; *curOut = cur;
    for (int s = 0; s < 2; ++s) for (int c = 0; c < 2; ++c) if (cur == kEwSwapAct[s][c]) return "a swap is already running";
    if (EwHitAct(cur)) return "you are being hit / knocked down";
    uint32_t f1068 = 0; if (!EwRd(ctrl + 0x1068, &f1068, 4)) return "flags unreadable";
    if (f1068 & (1u << 12)) return "the game blocks weapon swaps now";
    int can = 0; __try { can = ((uint8_t (*)(uint64_t))(B + Grva(0x8458EC)))(ctrl) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { can = 0; }
    if (!can) return "the game's swap check says no right now";
    const uint32_t id = kEwSwapAct[style & 1][g_ew_swCand[style & 1] & 1];
    *idOut = id;
    if (EwSwapRequest(ctrl, slot) < 0) return "game code differs (swap request 846FBC)";
    __try { DrForceNative(ctrl, id); } __except (EXCEPTION_EXECUTE_HANDLER) { return "move start faulted"; }
    return 0;
}
// human 2026-12-06: with RB held, each d-pad down swaps again inside the same swap move (1104) every 0.3-0.37 s, so the old 400 ms
// "unchanged" wait never came and only the two game slots cycled. The put-away slot is free as soon as the weapon in hand has changed.
#define EW_FOLLOW_MS 120  // the weapon in hand unchanged this long after the game's switch: refill the put-away slot
#define EW_FOLLOW_GAP 150 // and at least this long after our previous equip
static void EwTick(void) {
    static DWORD last, tChange, tEquip, tSnap; static uint64_t sig; static int wasOn = -1;
    static DWORD tPress, tSw; static int swPend, swActive, swStyle, swSlot, swReq; static uint16_t padPrev; static uint32_t swFrom, swId; static uint64_t swCtrl;
    const DWORD now = GetTickCount();
    const int on = g_ew_on != 0, direct = on && g_ew_ctrl == 1;
    if (direct && g_ew_status == 0) {  // R1 / RB + d-pad up, read every pump tick (a quick tap is shorter than the 50 ms tick below); read only
        const uint16_t pb = (uint16_t)EwPadButtons();
        const int combo = (pb & 0x0200) && (pb & 0x0001), was = (padPrev & 0x0200) && (padPrev & 0x0001);  // RB + d-pad up (human 2026-12-06: up, not right)
        if (combo && !was) tPress = now | 1;
        padPrev = pb;
    } else { padPrev = 0; tPress = 0; }
    if (swPend == 2 && !swReq && now - tSw < 1500 && swCtrl && EwPlayerCtrl() == swCtrl) {  // first frame our swap move is current: swap as its start does
        uint32_t cur = 0; __try { cur = IhReadAction(swCtrl); } __except (EXCEPTION_EXECUTE_HANDLER) { cur = 0; }
        if (cur == swId) { const int r = EwSwapNow(swCtrl, swSlot); swReq = 1;
            Log("EXTRA WEAPONS: R1 + up: swap move %u is playing - the game's swap routine run: %s", swId, r > 0 ? "weapon in hand changed" : r < 0 ? "game code differs / fault" : "weapon in hand unchanged"); }
    }
    if (now - last < 50) return;
    last = now;
    if (wasOn < 0) wasOn = on;
    if (wasOn && !on) {  // turned OFF: bring the two game-slot weapons back (through the put-away slot only)
        for (int s = 0; s < 2; ++s) { int ex = 0; for (int p = 2; p < EW_MAXPOS; ++p) ex |= !EwKeyEmpty(&g_ew_key[s][p]); if (ex) { g_ew_restore[s] = 1; EwSaveRestore(s); } }
        Log("EXTRA WEAPONS: turned OFF - restore of weapons 1 / 2 pending: Samurai %d, Ninja %d", (int)g_ew_restore[0], (int)g_ew_restore[1]);
    }
    if (!wasOn && on) { Log("EXTRA WEAPONS: turned ON"); memset(g_ew_skip, 0, sizeof g_ew_skip); for (int s = 0; s < 2; ++s) if (g_ew_restore[s]) { g_ew_restore[s] = 0; EwSaveRestore(s); } }
    wasOn = on;
    const int menu = g_ew_want && now - (DWORD)g_ew_want < 3000;
    if (!on && !g_ew_restore[0] && !g_ew_restore[1] && !menu && !g_ew_reqOn && !g_ew_reqDup) return;  // OFF: nothing is read or called
    if (!EwReady()) { if (menu) EwSnapNotReady(-1); if (g_ew_reqDup) { InterlockedExchange(&g_ew_reqDup, 0); EwDupDone(0, "not available (game code differs, see the log)"); } return; }
    const uint8_t* gs = GameState();
    const int loading = !gs || gs[2], paused = gs && (gs[3] || gs[4]);
    uint64_t ctx = 0; const uint64_t inv = loading ? 0 : EwInv(&ctx);
    if (!inv) { if (menu) EwSnapNotReady(0); tChange = now; if (g_ew_reqDup) { InterlockedExchange(&g_ew_reqDup, 0); EwDupDone(0, "load a save first (or wait for the loading to end)"); } return; }
    if (g_ew_reqDup) {  // Duplicate weapon (menu / 'ew dup'): run here, on the game thread, once
        const uint32_t src = (uint32_t)g_ew_reqDupIdx; InterlockedExchange(&g_ew_reqDup, 0);
        EwDupRun(ctx, inv, src); tSnap = 0;  // the menu snapshot shows the new copy at once
    }
    const uint64_t pc = EwPc();
    int32_t style = -1, invStyle = -1; uint8_t alt = 0, b = 0;
    const int pcOk = pc && EwRd(pc + 0x2470, &style, 4) && (style == 0 || style == 1) && EwRd(inv + 0x23B62C, &invStyle, 4) && invStyle == style &&
                     EwRd(pc + 0x188, &alt, 1) && EwRd(pc + (uint64_t)style * 0xF70 + 0x14F8, &b, 1);
    const int active = pcOk ? (b ? 0 : 1) : -1;
    // act only in plain solo play with a known weapon in hand, after SettleMs without any change
    const int acting = on || g_ew_restore[0] || g_ew_restore[1];
    const uint32_t n0 = pcOk ? EwNat(inv, style, 0) : EW_NONE, n1 = pcOk ? EwNat(inv, style, 1) : EW_NONE;
    if (acting && pcOk) {  // one line per weapon switch / style change seen (checks the in-hand reading live)
        static int ls = -1, la = -1;
        if (style != ls || active != la) {
            Log("EXTRA WEAPONS: now %s, game slot %d in hand (slot 1 bag %d, slot 2 bag %d)%s", kEwStyleKey[style], active + 1,
                n0 == EW_NONE ? -1 : (int)n0, n1 == EW_NONE ? -1 : (int)n1, ls == style ? " - weapon switch seen" : "");
            ls = style; la = active;
        }
    }
    int why = 0;
    if (acting) {
        const uint64_t sg = ((uint64_t)(style & 3) << 62) ^ ((uint64_t)(active & 3) << 60) ^ ((uint64_t)n0 << 30) ^ n1 ^ ((uint64_t)(paused != 0) << 59) ^ ((uint64_t)(alt & 2) << 57);
        if (sg != sig) { sig = sg; tChange = now; }
        static int whyLast = -1;
        if (!pcOk) why = 1; else if (paused || GateMenuOpen()) why = 2; else if (alt & 2) why = 3; else if (EwOnline()) why = 4; else if (Nioh3Training_KeepGear()) why = 5;
        if (why != whyLast) {
            static const char* const kWhy[] = {"active", "no player / style changing", "game paused or a menu open", "the game uses weapon slots 3 / 4 now", "online / co-op", "mod arena trip (KeepGear)"};
            if (whyLast >= 0) Log("EXTRA WEAPONS: %s%s", why ? "waiting: " : "", kWhy[why]);
            whyLast = why;
        }
    }
    if (tPress && (why || !pcOk)) { Log("EXTRA WEAPONS: R1 + up ignored (%s)", !pcOk ? "no player / style changing" : "paused, menu, online, slots 3 / 4 or arena trip"); tPress = 0; }
    if (swPend == 2 && ((pcOk && (active != swActive || style != swStyle)) || now - tSw >= 1500)) {  // result of our swap-move start
        const int took = pcOk && style == swStyle && active != swActive;
        uint64_t ad = 0, fl = 0; if (swCtrl && Rd64(swCtrl + 0x260, &ad) && ad) Rd64(ad + 0x48, &fl);
        Log("EXTRA WEAPONS: R1 + up: %s (swap move %u from move %u, %u ms; swap routine run %d; current move flags %llX)", took ? "SWAPPED" : "the game did not swap",
            swId, swFrom, (unsigned)(now - tSw), swReq, (unsigned long long)fl);
        if (!took && swStyle >= 0) { g_ew_swCand[swStyle] ^= 1; Log("EXTRA WEAPONS: R1 + up: next press tries %s swap move %u", kEwStyleKey[swStyle], kEwSwapAct[swStyle][g_ew_swCand[swStyle]]); }
        swPend = 0; tChange = now;
    }
    if (swPend == 1 && now - tSw >= 1000) { Log("EXTRA WEAPONS: R1 + up: weapon 3 loaded, but no swap started (gave up)"); swPend = 0; tChange = now; }
    const int pressNow = direct && tPress && !why && pcOk && !swPend && now - tEquip >= EW_FOLLOW_GAP;
    const int actNow = !swPend && acting && !why && now - tChange >= (DWORD)(on ? EW_FOLLOW_MS : g_ew_settle) && now - tEquip >= (DWORD)(on ? EW_FOLLOW_GAP : 400);
    const int snapDue = menu && now - tSnap >= 300;
    if (!actNow && !snapDue && !g_ew_reqOn && !pressNow && swPend != 1) return;  // the bag (2500 records) is read only when it is needed
    if (!EwReadBag(inv)) { if (menu) EwSnapNotReady(0); tChange = now; return; }
    EwDiag();
    int edited = 0;
    if (g_ew_reqOn) {  // a menu edit: validated and stored on this thread (the bag view is current)
        const int s = g_ew_reqStyle & 1, p = g_ew_reqPos; const uint32_t i = (uint32_t)g_ew_reqIdx;
        InterlockedExchange(&g_ew_reqOn, 0); edited = 1;
        uint32_t ring[EW_MAXPOS]; EwRing(s, ring, 0);  // refreshes stale keys first, so a weapon picked twice gets the same key twice
        int at = -1;  // a weapon already in the list may be picked again: one more ring entry for the same weapon (not a copy)
        for (int q = 0; q < EW_MAXPOS; ++q) if (q != p && i != EW_NONE && ring[q] == i) { at = q; break; }
        if (p >= 0 && p < EW_MAXPOS && (i == EW_NONE || (i < g_ew_n && EwIsWeapon(g_ew_ids[i], s))))
            EwSetKey(s, p, i, at >= 0 ? (at == 0 ? "picked in the mod menu (the same weapon as weapon 1)" : at == 1 ? "picked in the mod menu (the same weapon as weapon 2)" : "picked in the mod menu (the same weapon as another position)") : "picked in the mod menu");
        else Log("EXTRA WEAPONS: menu pick refused (%s weapon %d, bag %u: not a weapon of this style)", kEwStyleKey[s], p + 1, i);
    }
    if (menu && (snapDue || edited)) { tSnap = now; EwBuildSnap(inv, pcOk ? style : -1, active); }
    if (!actNow && !pressNow && swPend != 1) return;
    EwState st; memset(&st, 0, sizeof st);
    EwRing(style, st.ring, 0);
    st.nat[0] = n0; st.nat[1] = n1; st.active = active; st.loaded[0] = g_ew_loaded[style][0]; st.loaded[1] = g_ew_loaded[style][1];
    EwSync(&st);
    g_ew_loaded[style][0] = st.loaded[0]; g_ew_loaded[style][1] = st.loaded[1];
    if (swPend == 1 || pressNow) {  // Control Direct: R1 + up
        EwPlan dp = EwDirectPress(&st);
        if (pressNow) tPress = 0;
        if (swPend == 1 && dp.op != EW_OP_SWAP) { if (why || !pcOk || now - tSw < 1000) return; }  // weapon 3 not in the put-away slot yet
        if (dp.op == EW_OP_NONE) { Log("EXTRA WEAPONS: R1 + up: no %s weapon 3 picked (Player > Extra weapon slots)", kEwStyleKey[style]); swPend = 0; return; }
        if (dp.op == EW_OP_HELD) { Log("EXTRA WEAPONS: R1 + up: %s weapon 3 (%s) is the weapon already in your hands - nothing to do", kEwStyleKey[style], dp.idx < g_ew_n ? EwLogName(g_ew_ids[dp.idx]) : "?"); swPend = 0; return; }
        if (dp.op == EW_OP_EQUIP) {
            tEquip = now; tChange = now;
            if (EwEquip(ctx, inv, style, dp.slot, 0, dp.idx, dp.pos, "R1 + up: weapon 3 first, the game's swap follows") > 0) {
                g_ew_loaded[style][dp.slot] = 2; swPend = 1; tSw = now;
            }
            return;
        }
        uint64_t c = 0; uint32_t cur = 0, id = 0;
        const char* no = EwStartSwap(style, dp.slot, &c, &cur, &id);
        if (no) { Log("EXTRA WEAPONS: R1 + up: no swap - %s (move %u)", no, cur); swPend = 0; tChange = now; return; }
        uint64_t ad = 0, fl = 0; if (c && Rd64(c + 0x260, &ad) && ad) Rd64(ad + 0x48, &fl);
        Log("EXTRA WEAPONS: R1 + up: %s swap move %u started from move %u (started move flags %llX, swap flag %d)", kEwStyleKey[style], id, cur,
            (unsigned long long)fl, (int)((fl >> 9) & 1));
        if (dp.pos == 2) g_ew_loaded[style][dp.slot] = 2;  // going TO weapon 3 (its record may also be weapon 1 / 2): in hand it counts as weapon 3, so R1 + up again goes back
        swPend = 2; tSw = now; swCtrl = c; swFrom = cur; swId = id; swStyle = style; swActive = active; swSlot = dp.slot; swReq = 0;
        return;
    }
    EwPlan pl = EwPlanTickMode(&st, on, g_ew_restore[style], direct);
    if (pl.op == EW_OP_CAPTURE) {
        int bud = 4; EwNameEnsure(g_ew_ids[pl.idx], &bud);
        EwSetKey(style, pl.pos, pl.idx, pl.pos < 2 && g_ew_loaded[style][pl.slot] < 0 ? "the weapon in that game slot" : "changed in the game's equipment menu");
        g_ew_loaded[style][pl.slot] = pl.pos;
    } else if (pl.op == EW_OP_LOADED) {  // the same weapon at two positions: the slot already holds it, the cycle goes on without an equip
        g_ew_loaded[style][pl.slot] = pl.pos;
        Log("EXTRA WEAPONS: %s slot %d already holds weapon %d (%s, bag %u) - no equip", kEwStyleKey[style], pl.slot + 1, pl.pos + 1,
            pl.idx < g_ew_n ? EwLogName(g_ew_ids[pl.idx]) : "?", pl.idx);
    } else if (pl.op == EW_OP_RESTORED) {
        g_ew_restore[style] = 0; EwSaveRestore(style);
        Log("EXTRA WEAPONS: %s weapons 1 and 2 are back in the game's two slots", kEwStyleKey[style]);
    } else if (pl.op == EW_OP_EQUIP) {
        tEquip = now;
        const int r = EwEquip(ctx, inv, style, pl.slot, pl.slot == active, pl.idx, pl.pos, on ? "next weapon after the game's switch" : "restore after OFF");
        if (r > 0) { g_ew_loaded[style][pl.slot] = pl.pos; g_ew_fails = 0; }
        else if (r < 0) { if (pl.pos >= 0 && pl.pos < EW_MAXPOS) g_ew_skip[style][pl.pos] = 1; Log("EXTRA WEAPONS: %s weapon %d left out until it is picked again", kEwStyleKey[style], pl.pos + 1); }
        else if (++g_ew_fails >= 5) {
            InterlockedExchange(&g_ew_status, -1);
            Log("EXTRA WEAPONS: 5 equips in a row did not work - off for this session (nothing more is changed)");
        }
        tChange = now;  // settle again after our own change
    }
}

// ---- exports for the Boss Rematch menu (menu thread) ---------------------------------------------------------------------------------
N3T_API int Nioh3Training_EwGet(int what) {  // 0 = Enabled, 1 = SettleMs, 2 = status (0 ready, 1 not checked yet, -1 off), 3 = Control
    return what == 0 ? (int)g_ew_on : what == 1 ? g_ew_settle : what == 2 ? (int)g_ew_status : what == 3 ? (int)g_ew_ctrl : -1;
}
N3T_API int Nioh3Training_EwSet(int what, int v) {
    if (what == 0) {
        InterlockedExchange(&g_ew_on, v ? 1 : 0);
        if (g_ew_ini[0]) WritePrivateProfileStringA("ExtraWeapons", "Enabled", v ? "1" : "0", g_ew_ini);
        return (int)g_ew_on;
    }
    if (what == 3) {  // Control: 0 Cycle, 1 Direct
        InterlockedExchange(&g_ew_ctrl, v == 1 ? 1 : 0);
        if (g_ew_ini[0]) WritePrivateProfileStringA("ExtraWeapons", "Control", g_ew_ctrl ? "1" : "0", g_ew_ini);
        Log("EXTRA WEAPONS: Control %s (mod menu)", g_ew_ctrl ? "Direct: the game's swap 1 <-> 2, R1 / RB + d-pad up = weapon 3" : "Cycle: the game's swap 1 -> 2 -> 3");
        return (int)g_ew_ctrl;
    }
    if (what == 1) {
        g_ew_settle = v < 300 ? 300 : v > 10000 ? 10000 : v;
        char t[16]; snprintf(t, sizeof t, "%d", g_ew_settle);
        if (g_ew_ini[0]) WritePrivateProfileStringA("ExtraWeapons", "SettleMs", t, g_ew_ini);
        return g_ew_settle;
    }
    return -1;
}
N3T_API int Nioh3Training_EwSnapshot(EwSnap* out, int size) {  // 1 = copied (call it while the page is open: it keeps the snapshot fresh)
    InterlockedExchange(&g_ew_want, (LONG)(GetTickCount() | 1));
    if (!out || size != (int)sizeof(EwSnap)) return -1;
    AcquireSRWLockShared(&g_ew_lock);
    const int ok = g_ew_snap.size == sizeof(EwSnap);
    if (ok) *out = g_ew_snap;
    ReleaseSRWLockShared(&g_ew_lock);
    return ok;
}
N3T_API int Nioh3Training_EwSetRing(int style, int pos, int bagIdx) {  // bagIdx -1 = clear; 1 = queued for the game thread, 0 = busy
    if ((style & ~1) || pos < 0 || pos >= EW_MAXPOS || g_ew_reqOn) return 0;
    g_ew_reqStyle = style; g_ew_reqPos = pos; g_ew_reqIdx = bagIdx < 0 ? (LONG)EW_NONE : bagIdx;
    InterlockedExchange(&g_ew_want, (LONG)(GetTickCount() | 1));
    InterlockedExchange(&g_ew_reqOn, 1);
    return 1;
}
N3T_API int Nioh3Training_EwDuplicate(int bagIdx) {  // Duplicate weapon: 1 = queued for the game thread, 0 = busy / bad index
    if (bagIdx < 0 || bagIdx >= (int)EW_MAXBAG || g_ew_reqDup || g_ew_dupStatus < 0) return 0;
    g_ew_reqDupIdx = bagIdx;
    InterlockedExchange(&g_ew_want, (LONG)(GetTickCount() | 1));
    InterlockedExchange(&g_ew_reqDup, 1);
    Log("EXTRA WEAPONS: Duplicate bag %d requested (mod menu)", bagIdx);
    return 1;
}
// Duplicate state for the menu: returns the number of finished requests (the menu compares it), *ok = 1 if the last one added a copy,
// *pending = 1 while a request waits for the game thread, *avail = -1 when Duplicate is off for the session; text = the last result.
N3T_API int Nioh3Training_EwDupState(int* ok, int* pending, int* avail, char* text, int cap) {
    const LONG seq = g_ew_dupSeq;
    if (ok) *ok = (int)g_ew_dupOk;
    if (pending) *pending = g_ew_reqDup ? 1 : 0;
    if (avail) *avail = (int)g_ew_dupStatus;
    if (text && cap > 1) snprintf(text, (size_t)cap, "%s", seq ? g_ew_dupMsg : "");
    return (int)seq;
}
N3T_API int Nioh3Training_EwName(int itemId, char* out, int cap) {  // 1 = name copied (cached by the game thread)
    const char* s = itemId > 0 && itemId < 0xFFFF ? EwNameCached((uint16_t)itemId) : 0;
    if (!s || !out || cap < 2) return 0;
    snprintf(out, (size_t)cap, "%s", s); return 1;
}

// ---- Nioh3Training.cmd probe (game thread): 'ew' = log everything this feature reads (read only, works with Enabled 0);
// 'ew 2 <bag>' = put that bag weapon into the slot you are NOT holding (current style), with every check of the automatic path.
// 'ew 3 <bag>' = Duplicate that bag weapon: a second copy in the bag through the game's add routine (2026-12-16).
static void EwCmd(int mode, long long arg) {
    if (!EwReady()) { Log("CMD ew: feature code check failed (see the EXTRA WEAPONS line above)"); return; }
    uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx), pc = EwPc();
    if (!inv || !EwReadBag(inv)) { Log("CMD ew: no save loaded (inventory not readable)"); return; }
    EwDiag();
    int32_t style = -1, invStyle = -1, pcStyle2c = -1; uint8_t alt = 0, by[2] = {0, 0};
    if (pc) { EwRd(pc + 0x2470, &style, 4); EwRd(pc + 0x2C, &pcStyle2c, 4); EwRd(pc + 0x188, &alt, 1); EwRd(pc + 0x14F8, &by[0], 1); EwRd(pc + 0xF70 + 0x14F8, &by[1], 1); }
    EwRd(inv + 0x23B62C, &invStyle, 4);
    Log("CMD ew: pc %llX style [pc+2470]=%d [pc+2C]=%d [inv+23B62C]=%d, [pc+188]=%02X (bit 2 = slots 3/4), in-hand bytes Samurai %u Ninja %u, online %d, KeepGear %d",
        (unsigned long long)pc, style, pcStyle2c, invStyle, alt, by[0], by[1], EwOnline(), Nioh3Training_KeepGear());
    int bud = 64;
    for (int set = 0; set < 2; ++set) {
        for (int j = 0; j < 4; ++j) {
            const uint32_t i = EwNat(inv, set, j); uint32_t mk[2] = {0, 0}; uint16_t id = i < g_ew_n ? g_ew_ids[i] : 0;
            if (i < g_ew_n) { EwRd(EwRec(inv, i) + 0xE8, mk, 8); EwNameEnsure(id, &bud); }
            Log("CMD ew: %s game slot %d: bag %d item %X %s serial %llX markers %X/%X kind %02X", kEwStyleKey[set], j + 1, i == EW_NONE ? -1 : (int)i, id,
                id ? EwLogName(id) : "-", i < g_ew_n ? (unsigned long long)g_ew_ser[i] : 0ull, mk[0], mk[1], id ? EwKind(id) : 0);
        }
        uint32_t ring[EW_MAXPOS]; uint8_t st[EW_MAXPOS]; EwRing(set, ring, st);
        for (int p = 0; p < EW_MAXPOS; ++p) if (st[p] != EW_ST_EMPTY)
            Log("CMD ew: %s weapon %d: item %X %s -> bag %d (state %d)", kEwStyleKey[set], p + 1, g_ew_key[set][p].id, EwLogName(g_ew_key[set][p].id), ring[p] == EW_NONE ? -1 : (int)ring[p], st[p]);
        int w = 0; for (uint32_t i = 0; i < g_ew_n; ++i) w += EwIsWeapon(g_ew_ids[i], set);
        Log("CMD ew: %s: %d weapons in the bag", kEwStyleKey[set], w);
    }
    if (mode == 3) {  // 'ew 3 <bag>' = Duplicate that bag weapon (a second copy, the same path as the menu)
        if (g_ew_reqDup) { Log("CMD ew 3: a Duplicate request is pending"); return; }
        EwDupRun(ctx, inv, (uint32_t)arg);
        return;
    }
    if (mode != 2) return;
    if (!pc || (style != 0 && style != 1) || invStyle != style || (alt & 2) || EwOnline()) { Log("CMD ew 2: not now (no player, style changing, slots 3/4 in use or online)"); return; }
    const int active = by[style] ? 0 : 1;
    EwEquip(ctx, inv, style, 1 - active, 0, (uint32_t)arg, -1, "manual 'ew 2' command");
}
