// custom_weapon_game.h (Nioh3Training, C) - Custom weapon M1 + M2a on the game thread (CwTick from the pump, after MsTick). Branch
// pc0/custom-weapon, 2026-12-17. Design: notes/moveset-10-custom-weapon-design.md. Logic: custom_weapon.h (tests/custom_weapon_test.c).
// Menu: Nioh3BossRematch extra_weapons_menu.h (Player > Extra weapon slots: 'Custom weapon', 'Give custom weapon', 'Custom moves').
// Commands: 'cw' (diagnostic), 'cw on|off', 'cw give' / 'cw give again', 'cw moves vanilla|custom', 'cw reset'.
// [CustomWeapon] in Nioh3Training.ini: Enabled (default 0 = nothing is read, hooked or written), Item / Donor (hex item ids), Name / Desc
// (UTF-8), Moves (0 vanilla katana pack, 1 the custom pack), Granted (serial of the last copy given; written by the mod).
//
// Static RE, v2.02 [DLC2 day 1], every site byte-checked at first use on the running build (tools/moveset/cw_sim.py simulates the
// checks on both dumps). Any difference = that part stays off for the session with one 'CUSTOM WEAPON:' log line.
//   5A4B04 [355820] TextGetById(id) = mov r8d,ecx / mov rcx,[textMgr] / mov edx,[rcx+lang] / jmp 63D9C4 [54B6C8]. The lang offset differs
//       (0x1CE4 [0x1D9C]): decoded, not assumed. The entry (12 bytes) is replaced by a jmp to CwTextGet: our two ids -> our text, else
//       exactly what the entry did. No trampoline (rip-relative). Our ids must give "" from the game first (not used by any text file).
//   54CCD0 [34694C] ItemDesc build(desc, id, 1): +0x5C [DataMgr] / +0x71 call F4DBC (item row) / +0x9A = the serial site 54CD6A that
//       Duplicate checks. Then 54D324 add (Duplicate's checked path). Fallback: a donor bag record with the new id (EwDupDesc style).
//   M2a: Start 2944862 [223CE9E] (type-6 pack Start: mov edx,[pack+0x2B8] / mov rcx,[DataMgr] / mov rcx,[rcx+0x190] / call 95ED60):
//       gives H1 = 95ED60 [A15F2C] (13-byte entry, no rip-relative) and DataMgr (must be the item-table global Extra weapons decoded).
//       Boot preload 1C32773 [1E5750C]: call 29667D8 [225D808] (arena ctx = [X+0x3F5D10] [+0x3F96A8]), key 0x600000000 + pack,
//       mov rcx,[ObjMgr], call 3F9C10 [3C1E48] acquire: ctx getter, ObjMgr (= the pack-lookup global MovesetSwap decoded) and acquire.
//       H3 = 11793F0 [1219B80] (decoded from 11793D0: 18-byte entry), H2 = 74C1DC [4F1C2C] (15-byte entry; MovesetSwap's checks).
//       95ED60's only hash helper 95EDB0 has one caller (95ED60 itself): no reader bypasses H1.
//   M2b: LfmFileIdGetPath 3F5BA0 [691D98] (`40 53 48 83 EC 20 48 8B 1D rel32 8B D1 48 8B 0B E8`, returns a TLS buffer or NULL) asked
//       once at pack-hold time for CW_ACT_CUSTOM: our path -> pack row act = 1D5F0 (custom file from archive_20), else act stays
//       7069 (katana) with one log line. Nothing else changes: same hooks, same holding, same routing gates.
#include "custom_weapon.h"

static volatile LONG g_cw_on, g_cw_moves, g_cw_status = 1;   // status 1 not checked, 0 ready, -1 off for this session
static volatile LONG g_cw_m2 = 1;                            // 1 not started, 2 pack requested, 0 held + ready, -1 off for this session
static char g_cw_ini[MAX_PATH];
static uint16_t g_cw_item = CW_ITEM_DEFAULT, g_cw_donor = CW_DONOR_DEFAULT;
static uint16_t g_cw_nameW[CW_NAME_MAX], g_cw_descW[CW_DESC_MAX]; static char g_cw_nameA[CW_NAME_MAX];
static unsigned long long g_cw_granted;
static volatile LONG g_cw_seq, g_cw_lastOk; static char g_cw_msg[160];
static volatile LONG g_cw_req, g_cw_reqArg, g_cw_want;      // menu request: 1 give (arg 1 = another copy), 2 moves (arg 0/1)
static SRWLOCK g_cw_lock = SRWLOCK_INIT; static CwInfo g_cw_info;
// M1
static uint8_t g_cw_orig[CW_ROW], g_cw_ours[CW_ROW]; static uint64_t g_cw_rowAddr; static volatile LONG g_cw_patched;
static uintptr_t g_cw_txtFn, g_cw_txtMgr; static uint32_t g_cw_txtLang;
static volatile LONG g_cw_txt, g_cw_txtOn;                   // txt: 0 not checked, 1 hooked, -1 off (donor names: M1a)
static int g_cw_build = 1; static uintptr_t g_cw_fnBuild;    // 54CCD0: 1 not checked, 0 ok, -1 off (fallback desc)
// M2
static uint8_t g_cw_formRow[32] __attribute__((aligned(16)));
static volatile LONG g_cw_rowServe, g_cw_packReady, g_cw_h2Live, g_cw_route;
static uintptr_t g_cw_f95, g_cw_fnMap, g_cw_fnForm, g_cw_fnAcq, g_cw_fnCtx; static uint64_t g_cw_gDm;
static uint64_t (*o_cw95)(uint64_t, uint32_t); static uint32_t (*o_cwMap)(uint32_t); static uint8_t (*o_cwForm)(uint64_t, uint8_t);
static volatile DWORD g_cw_routeTid;
static uint64_t g_cw_lastCtrl; static volatile LONG g_cw_lastPack, g_cw_installs; static uint32_t g_cw_lastA68;
static uint64_t g_cw_pack; static DWORD g_cw_acqT;
static uint32_t g_cw_act;                                    // action file of our pack row (0 = not decided yet)
static int g_cw_refTries; static DWORD g_cw_refT;

static void CwDone(int ok, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_cw_msg, sizeof g_cw_msg, fmt, ap); va_end(ap);
    Log("CUSTOM WEAPON: %s", g_cw_msg);
    InterlockedExchange(&g_cw_lastOk, ok); InterlockedIncrement(&g_cw_seq);
}
static void CwIniSet(const char* k, const char* v) { if (g_cw_ini[0]) WritePrivateProfileStringA("CustomWeapon", k, v, g_cw_ini); }
static void CwLoadIni(const char* ini) {
    snprintf(g_cw_ini, sizeof g_cw_ini, "%s", ini);
    g_cw_on = GetPrivateProfileIntA("CustomWeapon", "Enabled", 0, ini) ? 1 : 0;
    g_cw_moves = GetPrivateProfileIntA("CustomWeapon", "Moves", 0, ini) ? 1 : 0;
    char v[512];
    GetPrivateProfileStringA("CustomWeapon", "Item", "", v, sizeof v, ini); if (v[0] && !CwParseId(v)) Log("CUSTOM WEAPON: Item = '%s' ignored (hex item id)", v);
    g_cw_item = CwParseId(v) ? CwParseId(v) : CW_ITEM_DEFAULT;
    GetPrivateProfileStringA("CustomWeapon", "Donor", "", v, sizeof v, ini); if (v[0] && !CwParseId(v)) Log("CUSTOM WEAPON: Donor = '%s' ignored (hex item id)", v);
    g_cw_donor = CwParseId(v) ? CwParseId(v) : CW_DONOR_DEFAULT;
    GetPrivateProfileStringA("CustomWeapon", "Name", "", v, sizeof v, ini); CwUtf8ToU16(v[0] ? v : CW_NAME_DEFAULT, g_cw_nameW, CW_NAME_MAX);
    if (!g_cw_nameW[0]) CwUtf8ToU16(CW_NAME_DEFAULT, g_cw_nameW, CW_NAME_MAX);
    GetPrivateProfileStringA("CustomWeapon", "Desc", "", v, sizeof v, ini); CwUtf8ToU16(v[0] ? v : CW_DESC_DEFAULT, g_cw_descW, CW_DESC_MAX);
    CwU16ToAscii(g_cw_nameW, g_cw_nameA, sizeof g_cw_nameA);
    GetPrivateProfileStringA("CustomWeapon", "Granted", "", v, sizeof v, ini); g_cw_granted = strtoull(v, 0, 16);
    Log("CUSTOM WEAPON: [CustomWeapon] Enabled %d, Item %X, Donor %X, Name '%s', Moves %d%s", (int)g_cw_on, g_cw_item, g_cw_donor, g_cw_nameA, (int)g_cw_moves,
        g_cw_on ? "" : " (off: the game is not touched)");
}
// MovesetSwap refuses the custom item (its moves come from 'Custom moves')
static int CwOwnsItem(uint16_t id) { return id && id == g_cw_item && (g_cw_on || g_cw_patched); }

// ---- hooks: install / put back (bookkeeping in extra_weapons_game.h g_cw_hk, so the other byte checks see the original bytes) -------
static int CwHookNote(uintptr_t site, int n) {
    for (int k = 0; k < CW_NHOOK; ++k) if (!g_cw_hk[k].site) { memcpy(g_cw_hk[k].orig, (const void*)site, (size_t)n); g_cw_hk[k].n = n; g_cw_hk[k].site = site; return k; }
    return -1;
}
static void CwHookDrop(uintptr_t site) { for (int k = 0; k < CW_NHOOK; ++k) if (g_cw_hk[k].site == site) { g_cw_hk[k].site = 0; g_cw_hk[k].n = 0; } }
// put the original bytes back while the site still holds our 12-byte jmp to `detour` (DLL unload)
static void CwUnhook(uintptr_t site, void* detour) {
    for (int k = 0; k < CW_NHOOK; ++k) {
        if (g_cw_hk[k].site != site || !site) continue;
        uint8_t p[12]; p[0] = 0x48; p[1] = 0xB8; *(uint64_t*)(p + 2) = (uint64_t)detour; p[10] = 0xFF; p[11] = 0xE0;
        __try {
            if (!memcmp((const void*)site, p, 12)) {
                DWORD old; VirtualProtect((void*)site, (SIZE_T)g_cw_hk[k].n, PAGE_EXECUTE_READWRITE, &old);
                memcpy((void*)site, g_cw_hk[k].orig, (size_t)g_cw_hk[k].n);
                VirtualProtect((void*)site, (SIZE_T)g_cw_hk[k].n, old, &old);
                FlushInstructionCache(GetCurrentProcess(), (void*)site, (SIZE_T)g_cw_hk[k].n);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_cw_hk[k].site = 0;
    }
}

// ---- text: TextGetById 5A4B04 -> our name / description for our two ids -----------------------------------------------------------
static uintptr_t g_cw_txtSite;
static const uint16_t* CwTextGet(uint32_t id) {
    const uint16_t* w = CwTextFor(id, g_cw_txtOn != 0, g_cw_nameW, g_cw_descW);
    if (w) return w;
    const uint64_t mgr = *(volatile uint64_t*)g_cw_txtMgr;   // exactly the original entry: mov rcx,[textMgr] / mov edx,[rcx+lang] / jmp fn
    return ((const uint16_t* (*)(uint64_t, uint32_t, uint32_t))g_cw_txtFn)(mgr, *(volatile uint32_t*)(uintptr_t)(mgr + g_cw_txtLang), id);
}
static __attribute__((noinline)) const char* CwTextWhy(void) {
    const uintptr_t s = Grva(0x5A4B04) ? B + Grva(0x5A4B04) : 0;
    if (!EwBytes(s, "44 8B C1 48 8B 0D ?? ?? ?? ?? 8B 91 ?? ?? 00 00 E9 ?? ?? ?? ??")) return "TextGetById 5A4B04 bytes differ";
    __try {
        const uintptr_t mg = EwRel(s + 3, 3, 7), fn = EwRel(s + 16, 1, 5); uint32_t off = 0; memcpy(&off, (const void*)(s + 12), 4);
        if (!EwInImage(mg) || !EwInImage(fn) || off < 0x100 || off > 0x10000) return "TextGetById 5A4B04: text manager / lookup not in the game image";
        uint64_t m = 0; uint32_t lang = 0;
        if (!Rd64(mg, &m) || !m || !EwRd(m + off, &lang, 4)) return "text manager not up";
        const uint32_t ids[2] = {CW_TXT_NAME, CW_TXT_DESC};
        for (int i = 0; i < 2; ++i) {
            const uint16_t* w = ((const uint16_t* (*)(uint64_t, uint32_t, uint32_t))fn)(m, lang, ids[i]);
            if (!w) return "the game's text lookup returned nothing (language?)";
            if (w[0]) { static char b[80]; snprintf(b, sizeof b, "text id %X is used by the game", ids[i]); return b; }
        }
        g_cw_txtMgr = mg; g_cw_txtFn = fn; g_cw_txtLang = off;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while decoding"; }
    g_cw_txtSite = s;
    return 0;
}
static void CwTextInstall(void) {
    if (g_cw_txt) return;
    const char* why = CwTextWhy();
    if (why) { InterlockedExchange(&g_cw_txt, -1); Log("CUSTOM WEAPON: own name text off: %s - the donor's name is shown", why); return; }
    if (CwHookNote(g_cw_txtSite, 12) < 0 || !HookPatchAt(g_cw_txtSite - B, 12, (void*)CwTextGet)) { CwHookDrop(g_cw_txtSite); InterlockedExchange(&g_cw_txt, -1); Log("CUSTOM WEAPON: own name text off: hook refused"); return; }
    InterlockedExchange(&g_cw_txt, 1);
    Log("CUSTOM WEAPON: name text hook on TextGetById +%llX (text manager [+%llX] lang +0x%X, lookup +%llX); ids %X / %X are free",
        (unsigned long long)(g_cw_txtSite - B), (unsigned long long)(g_cw_txtMgr - B), g_cw_txtLang, (unsigned long long)(g_cw_txtFn - B), CW_TXT_NAME, CW_TXT_DESC);
}

// ---- checks (once, game thread) ------------------------------------------------------------------------------------------------------
static int CwReady(void) {
    if (g_cw_status == 1) {
        const char* why = EwReady() ? 0 : "the Extra weapon slots code check failed (item rows / player / online)";
        if (why) { Log("CUSTOM WEAPON: off for this session: %s (game patch?) - nothing was changed", why); PSkip_Off("Training", "CUSTOM WEAPON", "CustomWeapon Enabled"); }
        else Log("CUSTOM WEAPON: code checked: item rows +%llX (db [+%llX]), item %X, donor %X", (unsigned long long)(g_ew_fnRow - B), (unsigned long long)(g_ew_gDb - B), g_cw_item, g_cw_donor);
        InterlockedExchange(&g_cw_status, why ? -1 : 0);
    }
    return g_cw_status == 0;
}
static int CwBuildReady(void) {  // 54CCD0 the game's ItemDesc build (else the donor-record desc)
    if (g_cw_build == 1) {
        const uintptr_t b = Grva(0x54CCD0) ? B + Grva(0x54CCD0) : 0;
        const char* why = 0;
        if (!EwBytes(b, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 ED C7 41 0E 00 40 00 00 48 89 29 48 8B F9")) why = "prologue differs";
        else if (!EwBytes(b + 0x5C, "48 8B 0D ?? ?? ?? ?? 0F B7 D3 66 89 1F 66 89 5F 02 48 8B 49 68 E8")) why = "item row read differs";
        else if (EwRel(b + 0x5C, 3, 7) != g_ew_gDb || !MsCallOk(b + 0x71, g_ew_fnRow)) why = "uses another item table";
        else if (!Grva(0x54CD6A) || b + 0x9A != B + Grva(0x54CD6A)) why = "serial site 54CD6A is not at +0x9A";
        g_cw_build = why ? -1 : 0; g_cw_fnBuild = why ? 0 : b;
        if (why) Log("CUSTOM WEAPON: item build 54CCD0 off: %s - give uses a donor record from your bag instead", why);
        else Log("CUSTOM WEAPON: item build 54CCD0 checked (+%llX)", (unsigned long long)(b - B));
    }
    return g_cw_build == 0;
}

// ---- M1: the row ----------------------------------------------------------------------------------------------------------------------
static __attribute__((noinline)) int CwRowWrite(uint64_t row, const uint8_t* img) {
    __try { memcpy((void*)(uintptr_t)row, img, CW_ROW); return !memcmp((const void*)(uintptr_t)row, img, CW_ROW); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void CwForgetItem(void) {  // Extra weapons caches (kind bits, name) of the item: looked up again
    g_ew_kind[g_cw_item] = 0;
    const LONG n = g_ew_nnames;
    for (LONG i = 0; i < n; ++i) if (g_ew_names[i].id == g_cw_item) g_ew_names[i].id = 0;
}
static __attribute__((noinline)) int CwRowApply(const char** whyOut) {
    uint8_t van[CW_ROW], don[CW_ROW], out[CW_ROW];
    const uint64_t row = EwRow(g_cw_item), dr = EwRow(g_cw_donor);
    *whyOut = 0;
    if (!row || !dr || !EwRd(row, van, CW_ROW) || !EwRd(dr, don, CW_ROW)) { *whyOut = "item / donor row not found (item table not loaded yet?)"; return 0; }
    const char* w = CwRowPlan(van, don, g_cw_item, g_cw_txt == 1, out);
    if (w) { *whyOut = w; return 0; }
    memcpy(g_cw_orig, van, CW_ROW); memcpy(g_cw_ours, out, CW_ROW); g_cw_rowAddr = row;
    if (g_cw_txt == 1) InterlockedExchange(&g_cw_txtOn, 1);   // our ids resolve before the row names them
    if (!CwRowWrite(row, out)) {
        CwRowWrite(row, van); InterlockedExchange(&g_cw_txtOn, 0);
        *whyOut = "row write failed (put back)"; return 0;
    }
    InterlockedExchange(&g_cw_patched, 1);
    CwForgetItem();
    uint32_t bc = 0; memcpy(&bc, out + 0xBC, 4);
    Log("CUSTOM WEAPON: code checked, row %X patched (donor %X): type +0x58 %X, model +0xBC %X, name %s, row +%llX", g_cw_item, g_cw_donor, CwU32(out, 0x58), bc,
        g_cw_txt == 1 ? g_cw_nameA : "the donor's (own text off)", (unsigned long long)row);
    return 1;
}
// put the vanilla row back (only while it still holds our image). 1 = the row is not ours any more
static __attribute__((noinline)) int CwRowRestore(const char* reason) {
    if (!g_cw_patched) return 1;
    uint8_t cur[CW_ROW];
    if (!g_cw_rowAddr || !EwRd(g_cw_rowAddr, cur, CW_ROW)) { Log("CUSTOM WEAPON: row %X not readable - %s", g_cw_item, reason); return 0; }
    if (CwRestorePlan(cur, g_cw_ours, 1)) {
        if (!CwRowWrite(g_cw_rowAddr, g_cw_orig)) { Log("CUSTOM WEAPON: row %X put-back failed - %s (kept)", g_cw_item, reason); return 0; }
        Log("CUSTOM WEAPON: row %X is the vanilla DUMMY katana again - %s", g_cw_item, reason);
    } else Log("CUSTOM WEAPON: row %X no longer holds our bytes (reloaded) - nothing put back (%s)", g_cw_item, reason);
    InterlockedExchange(&g_cw_patched, 0); InterlockedExchange(&g_cw_txtOn, 0);
    CwForgetItem();
    return 1;
}

// ---- M1: give it (the Duplicate add path) -------------------------------------------------------------------------------------------
static const char* CwBusyGive(void) {
    const uint8_t* gs = GameState();
    if (!gs || gs[2]) return "loading";
    if (gs[3] || gs[4] || GateMenuOpen()) return "game paused or a menu open";
    if (Nioh3Training_KeepGear()) return "mod arena trip (KeepGear)";
    return 0;
}
static int CwOwned(void) { int c = 0; for (uint32_t i = 0; i < g_ew_n; ++i) c += g_ew_ids[i] == g_cw_item; return c; }
static __attribute__((noinline)) int CwGiveRun(int again, const char* src) {
    if (!CwReady()) { CwDone(0, "give: not available (game code differs, see the log)"); return 0; }
    if (!EwDupReady()) { CwDone(0, "give: not available (the add routine check failed, see the Duplicate line)"); return 0; }
    uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx);
    if (!inv || !EwReadBag(inv)) { CwDone(0, "give: load a save first"); return 0; }
    uint32_t used = EwBagUsed(g_ew_ids, g_ew_n); int32_t gameUsed = -1;
    __try { gameUsed = ((int32_t (*)(uint64_t))g_ew_fnCount)(ctx); } __except (EXCEPTION_EXECUTE_HANDLER) { gameUsed = -1; }
    if (gameUsed < 0) { CwDone(0, "give: item count failed"); return 0; }
    if ((uint32_t)gameUsed > used) used = (uint32_t)gameUsed;
    const int owned = CwOwned();
    const char* why = CwGiveWhy(EwOnline(), CwBusyGive(), g_cw_patched != 0, used, EwBagFree(g_ew_ids, g_ew_n), owned, again);
    if (why) { CwDone(0, "give refused: %s", why); return 0; }
    uint8_t desc[0x200] __attribute__((aligned(16))), out[0x200] __attribute__((aligned(16)));
    memset(desc, 0, sizeof desc); memset(out, 0, sizeof out);
    uint64_t serial = 0; int idx = -1, fault = 0, how = 0;
    if (CwBuildReady()) {
        __try { ((void* (*)(void*, uint32_t, uint32_t))g_cw_fnBuild)(desc, g_cw_item, 1); memcpy(&serial, desc + 0x28, 8); how = 1; }
        __except (EXCEPTION_EXECUTE_HANDLER) { fault = (int)GetExceptionCode(); }
        if (!fault && CwU16(desc, 0) != g_cw_item) { CwDone(0, "give: the game's item build made id %X, not %X - nothing added", CwU16(desc, 0), g_cw_item); return 0; }
    } else {  // (b): a donor record from the bag with our id and a new serial
        uint32_t d = EW_NONE; for (uint32_t i = 0; i < g_ew_n && d == EW_NONE; ++i) if (g_ew_ids[i] == g_cw_donor) d = i;
        uint8_t rec[EW_REC]; uint8_t r184 = 0x0A; EwRd(g_cw_rowAddr + 0x184, &r184, 1);
        if (d == EW_NONE || !EwRd(EwRec(inv, d), rec, EW_REC)) { CwDone(0, "give: the item build check failed and there is no donor weapon (%X) in your bag for the fallback", g_cw_donor); return 0; }
        __try { serial = (*(volatile uint64_t*)(uintptr_t)(inv + 8))++; CwDescFromDonor(desc, rec, g_cw_item, r184, serial); how = 2; }
        __except (EXCEPTION_EXECUTE_HANDLER) { fault = (int)GetExceptionCode(); }
    }
    if (!fault) {
        __try { ((void* (*)(uint64_t, void*, void*, int*, uint8_t))g_ew_fnAdd)(ctx, out, desc, &idx, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { fault = (int)GetExceptionCode(); }
    }
    if (fault) { InterlockedExchange(&g_ew_dupStatus, -1); CwDone(0, "give: fault %08X - the add path is off for this session", (unsigned)fault); return 0; }
    uint8_t rec[EW_REC]; const int rd = idx >= 0 && idx < (int)EW_MAXBAG && EwRd(EwRec(inv, (uint32_t)idx), rec, EW_REC);
    const char* bad = CwGiveResultWhy(idx, rd ? rec : 0, g_cw_item, serial);
    EwReadBag(inv);
    if (bad) { CwDone(0, "give: %s (bag index %d, serial %llX)", bad, idx, (unsigned long long)serial); return 0; }
    g_cw_granted = serial; { char v[24]; snprintf(v, sizeof v, "%llX", (unsigned long long)serial); CwIniSet("Granted", v); }
    CwDone(1, "%s given: bag %d, serial %llX (%s desc, %d owned before) - %s", g_cw_nameA, idx, (unsigned long long)serial, how == 1 ? "game-built" : "donor-record", owned, src);
    return 1;
}

// ---- M2a: hooks ------------------------------------------------------------------------------------------------------------------------
static uint64_t CwH1(uint64_t tbl, uint32_t id) {  // 95ED60 form-row lookup
    if (id == CW_PACK && g_cw_rowServe) return (uint64_t)(uintptr_t)g_cw_formRow;
    return o_cw95(tbl, id);
}
static uint32_t CwH3(uint32_t type) {  // 11793F0 type -> pack index
    if (type == CW_KATANA && g_cw_routeTid && g_cw_routeTid == GetCurrentThreadId() && g_cw_packReady) return CW_PACK;
    return o_cwMap(type);
}
static __attribute__((noinline)) int CwH2Pre(uint64_t ctrl, uint32_t* typeOut, uint16_t* wantOut) {
    __try {
        if (!ctrl || ctrl != EwPlayerCtrl()) return 0;
        const uint16_t it = MsInHand(EwPc(), 0); uint32_t type = 0, a68 = 0;
        if (!it || !MsRowType(it, 0, &type) || !EwRd(ctrl + 0xA68, &a68, 4)) return 0;
        const int custom = it == g_cw_item && g_cw_route && !EwOnline();
        const uint16_t want = CwPickPack(custom, type);
        if (ctrl != g_cw_lastCtrl) { g_cw_lastCtrl = ctrl; g_cw_lastPack = 0; }
        if (CwA68Clear(want, (uint16_t)g_cw_lastPack, a68, type)) *(volatile uint32_t*)(uintptr_t)(ctrl + 0xA68) = 0;
        g_cw_routeTid = custom ? GetCurrentThreadId() : 0;
        *typeOut = type; *wantOut = want;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_cw_routeTid = 0; return 0; }
}
static __attribute__((noinline)) void CwH2Post(uint64_t ctrl, uint32_t type, uint16_t want) {
    g_cw_routeTid = 0;
    uint32_t a68 = 0;
    if (!EwRd(ctrl + 0xA68, &a68, 4)) { g_cw_lastPack = 0; return; }
    const uint16_t now = CwLastPackAfter(a68, type, want);
    if (now == CW_PACK && g_cw_lastPack != CW_PACK) InterlockedIncrement(&g_cw_installs);
    g_cw_lastPack = now; g_cw_lastA68 = a68;
}
static uint8_t CwH2(uint64_t ctrl, uint8_t force) {  // 74C1DC weapon-form refresh (entry wrapper)
    uint32_t type = 0; uint16_t want = 0;
    const int mine = g_cw_h2Live && CwH2Pre(ctrl, &type, &want);
    const uint8_t r = o_cwForm(ctrl, force);
    if (mine) CwH2Post(ctrl, type, want);
    return r;
}
static uint64_t g_cw_lookupKey;
// the path the game maps CW_ACT_CUSTOM to (copied out of its TLS buffer), NULL = unknown id / check failed. Game thread.
static __attribute__((noinline)) const char* CwActPath(void) {
    static char path[128];
    const uintptr_t f = Grva(0x3F5BA0) ? B + Grva(0x3F5BA0) : 0;
    if (!EwBytes(f, "40 53 48 83 EC 20 48 8B 1D ?? ?? ?? ?? 8B D1 48 8B 0B E8 79 00 00 00 83 F8 FF 74 2F")) {
        Log("CUSTOM WEAPON: LfmFileIdGetPath 3F5BA0 bytes differ - custom action file not checked");
        return 0;
    }
    __try {
        const char* p = ((const char* (*)(uint32_t))f)(CW_ACT_CUSTOM);
        if (!p) return 0;
        size_t n = 0; while (n < sizeof path - 1 && p[n]) { path[n] = p[n]; ++n; }
        path[n] = 0;
        return path;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) const char* CwM2VerifyWhy(void) {
    if (!MsReady()) return "the MovesetSwap code check failed (74C1DC / 74C608 / 11793D0 / 133440)";
    const uintptr_t st = Grva(0x2944862) ? B + Grva(0x2944862) : 0, pl = Grva(0x1C32773) ? B + Grva(0x1C32773) : 0;
    if (!EwBytes(st, "8B 91 B8 02 00 00 48 8B 0D ?? ?? ?? ?? 48 8B 89 90 01 00 00 E8 ?? ?? ?? ?? 45 33 F6 48 8B D8 48 85 C0 0F 84")) return "pack Start 2944862 bytes differ";
    if (!EwBytes(pl, "66 39 30 7D 2C E8 ?? ?? ?? ?? 41 0F B7 10 48 B9 00 00 00 00 06 00 00 00 48 03 D1 4C 8B C0 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B 0D ?? ?? ?? ?? 49 8B 81 90 01 00 00"))
        return "pack preload 1C32773 bytes differ";
    __try {
        g_cw_gDm = EwRel(st + 6, 3, 7); g_cw_f95 = EwRel(st + 0x14, 1, 5);
        if (g_cw_gDm != g_ew_gDb) return "pack Start reads another DataMgr than the item rows";
        if (!EwInImage(g_cw_f95) || !EwBytes(g_cw_f95, "40 53 48 83 EC 20 48 8B D9 48 8B 49 20 E8 ?? ?? ?? ?? 48 8B 13 3B 42 04 73 13 8B C0 48 6B C8 1C 48 8D 42 08 48 03 C1 48 83 C4 20 5B C3"))
            return "form-row lookup 95ED60 differs";
        g_cw_fnCtx = EwRel(pl + 5, 1, 5); g_cw_fnAcq = EwRel(pl + 0x25, 1, 5);
        if (EwRel(pl + 0x1E, 3, 7) != g_ms_gPacks || EwRel(pl + 0x2A, 3, 7) != g_cw_gDm) return "pack preload uses another object manager / DataMgr";
        if (!EwInImage(g_cw_fnCtx) || !EwBytes(g_cw_fnCtx, "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 48 8B 80 ?? ?? ?? ?? C3 C3")) return "arena ctx getter 29667D8 differs";
        if (!EwInImage(g_cw_fnAcq) || !EwBytes(g_cw_fnAcq, "48 89 5C 24 18 48 89 54 24 10 56 57 41 56 48 83 EC 30 48 8B F1 49 8B D8")) return "pack acquire 3F9C10 differs";
        const uintptr_t key = B + Grva(0x11793D0);
        g_cw_fnMap = EwRel(key + 4, 1, 5);
        if (!EwInImage(g_cw_fnMap) || !EwBytes(g_cw_fnMap, "40 55 41 54 41 56 48 8D 6C 24 D0 48 81 EC 30 01 00 00 48 8B 05")) return "pack map 11793F0 entry differs (hooked by someone else?)";
        g_cw_fnForm = B + Grva(0x74C1DC);
        if (!EwBytes(g_cw_fnForm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57")) return "weapon form 74C1DC entry differs (hooked by someone else?)";
        // live data: the katana's form row, our pack id unused (no row, no pack object)
        uint64_t dm = 0, tbl = 0; Rd64(g_cw_gDm, &dm); if (dm) Rd64(dm + 0x190, &tbl);
        if (!tbl) return "form table not loaded";
        const uint64_t kat = ((uint64_t (*)(uint64_t, uint32_t))g_cw_f95)(tbl, CW_PACK_KATANA);
        uint8_t kr[CW_FORM_ROW];
        if (!kat || !EwRd(kat, kr, CW_FORM_ROW)) return "katana form row (pack 184) not found";
        const char* whyAct = 0;
        const uint32_t act = CwPickAct(g_cw_moves != 0, CwActPath(), &whyAct);
        const char* w = CwRowClone(kr, act, g_cw_formRow);
        if (w) return w;
        if (CwU32(kr, 8) != CW_ACT_FILE) Log("CUSTOM WEAPON: note: the katana action file is %X here", CwU32(kr, 8));
        if (!CwRowCloneOk(g_cw_formRow, kr, act)) return "form row clone check failed";
        g_cw_act = CwU32(g_cw_formRow, 8);
        if (act) Log("CUSTOM WEAPON: custom action file %X found (%s) - pack 1F0 plays the custom moveset", act, CW_ACT_CUSTOM_PATH);
        else Log("CUSTOM WEAPON: custom action file not used: %s - pack 1F0 uses the katana file %X", whyAct, g_cw_act);
        if (((uint64_t (*)(uint64_t, uint32_t))g_cw_f95)(tbl, CW_PACK)) return "pack id 1F0 already has a form row";
        uint64_t g = 0, pk = 0; Rd64(g_ms_gPacks, &g);
        if (!g) return "object manager not up";
        g_cw_lookupKey = MS_KEY_BASE + CW_PACK;
        pk = ((uint64_t (*)(uint64_t, uint64_t))g_ms_fnLookup)(g, g_cw_lookupKey);
        if (pk) return "a pack with key 6000001F0 already exists";
        if (!((uint64_t (*)(void))g_cw_fnCtx)()) return "arena ctx is null";
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while decoding"; }
    return 0;
}
// verify, hooks in (trampolines first), then acquire the pack. Game thread; once per session.
static __attribute__((noinline)) void CwM2Start(void) {
    const char* why = CwM2VerifyWhy();
    if (why) { InterlockedExchange(&g_cw_m2, -1); CwDone(0, "custom moves off for this session: %s - the vanilla katana moves are used", why); return; }
    CwHookNote(g_cw_f95, 13); HOOK_SET(o_cw95, (uintptr_t)(g_cw_f95 - B), 13, CwH1);
    if (!o_cw95) { CwHookDrop(g_cw_f95); InterlockedExchange(&g_cw_m2, -1); CwDone(0, "custom moves off: hook H1 95ED60 refused"); return; }
    InterlockedExchange(&g_cw_rowServe, 1);   // from now on for good: the pack object may ask for its row at any time
    CwHookNote(g_cw_fnMap, 18); HOOK_SET(o_cwMap, (uintptr_t)(g_cw_fnMap - B), 18, CwH3);
    if (!o_cwMap) { CwHookDrop(g_cw_fnMap); InterlockedExchange(&g_cw_m2, -1); CwDone(0, "custom moves off: hook H3 11793F0 refused"); return; }
    CwHookNote(g_cw_fnForm, 15); HOOK_SET(o_cwForm, (uintptr_t)(g_cw_fnForm - B), 15, CwH2);
    if (!o_cwForm) { CwHookDrop(g_cw_fnForm); InterlockedExchange(&g_cw_m2, -1); CwDone(0, "custom moves off: hook H2 74C1DC refused"); return; }
    InterlockedExchange(&g_cw_h2Live, 1);
    uint64_t g = 0, pk = 0, ctx = 0; int fault = 0;
    Rd64(g_ms_gPacks, &g);
    __try { ctx = ((uint64_t (*)(void))g_cw_fnCtx)(); pk = ((uint64_t (*)(uint64_t, uint64_t, uint64_t))g_cw_fnAcq)(g, MS_KEY_BASE + CW_PACK, ctx); }
    __except (EXCEPTION_EXECUTE_HANDLER) { fault = (int)GetExceptionCode(); }
    if (fault || !pk) { InterlockedExchange(&g_cw_m2, -1); CwDone(0, "custom moves off: pack 1F0 acquire %s - vanilla katana moves", fault ? "faulted" : "returned null (Start failed)"); return; }
    g_cw_pack = pk; g_cw_acqT = GetTickCount();
    InterlockedExchange(&g_cw_m2, 2);
    Log("CUSTOM WEAPON: hooks H1 95ED60 +%llX, H2 74C1DC +%llX, H3 11793F0 +%llX; pack key 6000001F0 acquired (%llX, ctx %llX), form row: eff %X act %X g2a %X kit %08X",
        (unsigned long long)(g_cw_f95 - B), (unsigned long long)(g_cw_fnForm - B), (unsigned long long)(g_cw_fnMap - B), (unsigned long long)pk, (unsigned long long)ctx,
        CwU32(g_cw_formRow, 4), CwU32(g_cw_formRow, 8), CwU32(g_cw_formRow, 0xC), CwU32(g_cw_formRow, 0x14));
}
static int CwPackLoaded(void) {  // 1 loaded, 0 not, -1 unknown
    uint64_t g = 0, pk = 0; uint8_t ld = 0;
    if (!g_ms_fnLookup || !Rd64(g_ms_gPacks, &g) || !g) return -1;
    __try { pk = ((uint64_t (*)(uint64_t, uint64_t))g_ms_fnLookup)(g, MS_KEY_BASE + CW_PACK); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return pk && EwRd(pk + 0x2C8, &ld, 1) ? ld != 0 : 0;
}

// ---- the tick ------------------------------------------------------------------------------------------------------------------------
static void CwBuildInfo(void) {
    static CwInfo s; memset(&s, 0, sizeof s);
    s.size = sizeof s; s.on = g_cw_on; s.moves = g_cw_moves; s.status = g_cw_status; s.m2 = g_cw_m2; s.patched = g_cw_patched; s.textOn = g_cw_txtOn;
    s.item = g_cw_item; s.donor = g_cw_donor; s.owned = -1;
    if (g_cw_status == 0) {
        uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx);
        if (inv && EwReadBag(inv)) s.owned = CwOwned();
        s.inHand = inv && MsInHand(EwPc(), 0) == g_cw_item;
        s.routed = s.inHand && g_cw_lastPack == CW_PACK;
    }
    snprintf(s.name, sizeof s.name, "%s", g_cw_nameA);
    s.seq = (int)g_cw_seq; s.lastOk = (int)g_cw_lastOk; snprintf(s.msg, sizeof s.msg, "%s", g_cw_seq ? g_cw_msg : "");
    AcquireSRWLockExclusive(&g_cw_lock); g_cw_info = s; ReleaseSRWLockExclusive(&g_cw_lock);
}
static void CwTick(void) {
    static DWORD last, tRow, tInfo; static int wasOn = -1, wasOnline = -1, whyHash;
    const DWORD now = GetTickCount();
    if (now - last < 100) return;
    last = now;
    const int on = g_cw_on != 0, menu = g_cw_want && now - (DWORD)g_cw_want < 3000;
    if (wasOn < 0) wasOn = on;
    const int turnedOff = wasOn && !on, turnedOn = !wasOn && on;
    wasOn = on;
    if (!on && !g_cw_patched && !g_cw_req && !menu && !turnedOff && g_cw_lastPack != CW_PACK && !g_cw_route) return;  // OFF: nothing is read or called
    if (!CwReady()) {
        if (g_cw_req) { InterlockedExchange(&g_cw_req, 0); CwDone(0, "not available (game code differs, see the log)"); }
        if (menu && now - tInfo >= 300) { tInfo = now; CwBuildInfo(); }
        return;
    }
    if (turnedOn) { Log("CUSTOM WEAPON: turned ON"); whyHash = 0; }
    const uint8_t* gs = GameState();
    const int loading = !gs || gs[2], online = EwOnline();
    if (online != wasOnline) { if (wasOnline >= 0) Log("CUSTOM WEAPON: %s", online ? "online / co-op: vanilla row and moves until you are solo again" : "solo again"); wasOnline = online; }
    // M1 row: patch / watch / put back, once a second (also at the title screen: only the item table is needed)
    if (turnedOff) CwRowRestore("Custom weapon turned OFF");
    else if (!loading && now - tRow >= 1000) {
        tRow = now;
        if (!on || online) { if (g_cw_patched) CwRowRestore(online ? "online / co-op" : "OFF"); }
        else {
            uint8_t cur[CW_ROW];
            if (g_cw_patched && (!EwRd(g_cw_rowAddr, cur, CW_ROW) || CwRowState(cur, g_cw_ours, g_cw_orig) != CW_ROW_OURS)) {
                Log("CUSTOM WEAPON: row %X no longer holds our bytes (table reloaded?) - patching again", g_cw_item);
                InterlockedExchange(&g_cw_patched, 0); InterlockedExchange(&g_cw_txtOn, 0);
            }
            if (!g_cw_patched) {
                if (!g_cw_txt) CwTextInstall();   // hook first, then the row names our ids
                const char* why = 0;
                if (!CwRowApply(&why)) {
                    int h = 0; for (const char* q = why ? why : ""; *q; ++q) h = h * 31 + (uint8_t)*q;
                    if (h != whyHash) Log("CUSTOM WEAPON: row %X not patched: %s", g_cw_item, why ? why : "?");
                    whyHash = h;
                } else whyHash = 0;
            }
        }
    }
    // requests (menu)
    if (g_cw_req) {
        const LONG r = g_cw_req, a = g_cw_reqArg; InterlockedExchange(&g_cw_req, 0);
        if (r == 1) CwGiveRun(a != 0, "mod menu");
    }
    // M2a: route the custom item in hand to our pack
    if (on && g_cw_moves && g_cw_patched && !online && !loading && g_cw_m2 == 1) CwM2Start();
    if (g_cw_m2 == 2) {
        const int ld = CwPackLoaded();
        if (ld == 1) { InterlockedExchange(&g_cw_packReady, 1); InterlockedExchange(&g_cw_m2, 0); CwDone(1, "pack 1F0 held and loaded (+0x2C8 = 1) after %lu ms", (unsigned long)(now - g_cw_acqT)); }
        else if (now - g_cw_acqT > 30000) { InterlockedExchange(&g_cw_m2, -1); CwDone(0, "pack 1F0 not loaded after 30 s (+0x2C8 still 0) - custom moves off, vanilla katana moves"); }
    }
    if (g_cw_m2 == 0 && g_cw_packReady && CwPackLoaded() == 0) { InterlockedExchange(&g_cw_packReady, 0); InterlockedExchange(&g_cw_m2, -1); CwDone(0, "pack 1F0 is no longer loaded - vanilla katana moves"); }
    const LONG route = CwRouteOn(on, g_cw_moves != 0, g_cw_patched != 0, g_cw_packReady != 0, online);
    if (route != g_cw_route) {
        InterlockedExchange(&g_cw_route, route); g_cw_refTries = 0;
        if (route) g_cw_refT = 0; // routing just turned on: do not wait out a refresh that ran before the pack was ready
        Log("CUSTOM WEAPON: custom moves routing %s", route ? "ON" : "off");
    }
    if (g_cw_h2Live && !loading && now - g_cw_refT >= 400) {  // the weapon in hand sits on the wrong pack: the game's own refresh
        const uint64_t pc = EwPc(); const uint16_t it = pc ? MsInHand(pc, 0) : 0; uint32_t type = 0;
        const int isCustom = it && it == g_cw_item, onOurs = g_cw_lastPack == CW_PACK;
        if (isCustom && !CwRefreshReady(g_cw_moves != 0, (int)route, (int)g_cw_m2)) {
            // pack 1F0 still loading. Leave refT so the routing-on tick (it zeros refT) refreshes onto 1F0.
        } else {
            g_cw_refT = now;
            const uint16_t want = isCustom && MsRowType(it, 0, &type) ? CwPickPack(route, type) : 0;
            uint64_t ctrl = 0; const char* busy = (isCustom && want != (uint16_t)g_cw_lastPack) || (!isCustom && onOurs) ? MsBusy(&ctrl) : 0;
            const int plan = isCustom ? CwRefreshPlan(1, (uint16_t)g_cw_lastPack, want, busy != 0, g_cw_refTries) : onOurs ? (busy ? 2 : g_cw_refTries >= 3 ? 3 : 1) : 0;
            if (plan == 1) {
                uint32_t a68 = 0; uint64_t p = 0;
                if (MsRefresh(ctrl, &a68, &p)) {
                    ++g_cw_refTries;
                    Log("CUSTOM WEAPON: weapon in hand refreshed (try %d): [ctrl+0xA68] %X, pack %s, [ctrl+0x1D8] %llX", g_cw_refTries, a68, g_cw_lastPack == CW_PACK ? "1F0 (custom)" : "vanilla", (unsigned long long)p);
                }
            } else if (plan == 3 && g_cw_refTries == 3) { ++g_cw_refTries; Log("CUSTOM WEAPON: the game did not take the %s pack after 3 refreshes - left as it is until the next weapon switch", want == CW_PACK ? "custom" : "vanilla"); }
            else if (plan == 0) g_cw_refTries = 0;
        }
    }
    if (menu && now - tInfo >= 300) { tInfo = now; CwBuildInfo(); }
}
static void CwUnloadRestore(void) {  // DLL unload: row and hook bytes back (no game call)
    if (g_cw_patched && g_cw_rowAddr) { uint8_t cur[CW_ROW]; if (EwRd(g_cw_rowAddr, cur, CW_ROW) && CwRestorePlan(cur, g_cw_ours, 1)) CwRowWrite(g_cw_rowAddr, g_cw_orig); }
    g_cw_txtOn = 0; g_cw_h2Live = 0; g_cw_route = 0;
    CwUnhook(g_cw_fnForm, (void*)CwH2); CwUnhook(g_cw_fnMap, (void*)CwH3); CwUnhook(g_cw_f95, (void*)CwH1); CwUnhook(g_cw_txtSite, (void*)CwTextGet);
}

// ---- 'cw' (Nioh3Training.cmd, game thread) -------------------------------------------------------------------------------------------
static void CwSetOn(int v) { InterlockedExchange(&g_cw_on, v ? 1 : 0); CwIniSet("Enabled", v ? "1" : "0"); }
static void CwSetMoves(int v) { InterlockedExchange(&g_cw_moves, v ? 1 : 0); CwIniSet("Moves", v ? "1" : "0"); }
static void CwDiag(void) {
    uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx), ctrl = EwPlayerCtrl(); const uint16_t it = MsInHand(EwPc(), 0);
    uint32_t a68 = 0; uint64_t p1d8 = 0; if (ctrl) { EwRd(ctrl + 0xA68, &a68, 4); Rd64(ctrl + 0x1D8, &p1d8); }
    uint8_t row[CW_ROW]; const uint64_t ra = EwRow(g_cw_item); const int rr = ra && EwRd(ra, row, CW_ROW);
    const uint16_t* nm = rr && g_cw_txt == 1 ? CwTextGet(CwU32(row, 0x74) ? CwU32(row, 0x74) : CwU32(row, 0x68)) : 0;
    char nma[CW_NAME_MAX] = "-"; if (nm) CwU16ToAscii(nm, nma, sizeof nma);
    Log("CMD cw: Enabled %d Moves %d status %d m2 %d, item %X donor %X, row +%llX patched %d (+0x58 %X +0xBC %X +0x68 %X name '%s'), text %d/%d, owned %d, granted %llX",
        (int)g_cw_on, (int)g_cw_moves, (int)g_cw_status, (int)g_cw_m2, g_cw_item, g_cw_donor, (unsigned long long)ra, (int)g_cw_patched, rr ? CwU32(row, 0x58) : 0,
        rr ? CwU32(row, 0xBC) : 0, rr ? CwU32(row, 0x68) : 0, nma, (int)g_cw_txt, (int)g_cw_txtOn, inv && EwReadBag(inv) ? CwOwned() : -1, g_cw_granted);
    Log("CMD cw: pack 1F0 obj %llX (action file %X) loaded %d ready %d, routing %d, in hand %X%s, [ctrl+0xA68] %X [ctrl+0x1D8] %llX, last pack %X, custom installs %ld, online %d",
        (unsigned long long)g_cw_pack, g_cw_act, CwPackLoaded(), (int)g_cw_packReady, (int)g_cw_route, it, it && it == g_cw_item ? " (custom)" : "", a68, (unsigned long long)p1d8,
        (unsigned)g_cw_lastPack, (long)g_cw_installs, EwOnline());
}
static void CwReset(void) {
    CwSetOn(0); CwSetMoves(0);
    CwIniSet("Item", ""); CwIniSet("Donor", ""); CwIniSet("Name", ""); CwIniSet("Desc", "");
    Log("CMD cw reset: Custom weapon OFF, Moves vanilla, Item / Donor / Name / Desc back to the defaults (used at the next start); the row goes back on the next tick");
}
static void CwCmd(const char* rest) {
    while (*rest == ' ') ++rest;
    if (!*rest) { if (CwReady()) CwDiag(); else Log("CMD cw: code check failed (see the CUSTOM WEAPON line)"); return; }
    if (!strncmp(rest, "on", 2) || !strncmp(rest, "off", 3)) { CwSetOn(rest[1] == 'n'); Log("CMD cw: Enabled %d (applied on the next tick)", (int)g_cw_on); return; }
    if (!strncmp(rest, "give", 4)) { CwGiveRun(strstr(rest, "again") != 0, "'cw give' command"); return; }
    if (!strncmp(rest, "moves", 5)) {
        const char* a = rest + 5; while (*a == ' ') ++a;
        if (!strncmp(a, "custom", 6)) CwSetMoves(1); else if (!strncmp(a, "vanilla", 7)) CwSetMoves(0);
        else { Log("CMD cw: usage 'cw moves vanilla|custom'"); return; }
        Log("CMD cw: Moves %s%s", g_cw_moves ? "custom (pack 1F0)" : "vanilla", g_cw_moves && g_cw_m2 < 0 ? " - but the custom pack is off for this session (see the log)" : "");
        return;
    }
    if (!strncmp(rest, "reset", 5)) { CwReset(); return; }
    Log("CMD cw: usage 'cw' | 'cw on|off' | 'cw give [again]' | 'cw moves vanilla|custom' | 'cw reset'");
}

// ---- exports for the Boss Rematch menu (menu thread) --------------------------------------------------------------------------------
N3T_API int Nioh3Training_CwGet(int what) {  // 0 Enabled, 1 Moves, 2 status, 3 m2, 4 item id, 5 patched
    return what == 0 ? (int)g_cw_on : what == 1 ? (int)g_cw_moves : what == 2 ? (int)g_cw_status : what == 3 ? (int)g_cw_m2 : what == 4 ? (int)g_cw_item : what == 5 ? (int)g_cw_patched : -1;
}
N3T_API int Nioh3Training_CwSet(int what, int v) {
    if (what == 0) { CwSetOn(v); Log("CUSTOM WEAPON: %s (mod menu)", v ? "ON" : "OFF"); return (int)g_cw_on; }
    if (what == 1) { CwSetMoves(v); Log("CUSTOM WEAPON: Moves %s (mod menu)", v ? "custom" : "vanilla"); return (int)g_cw_moves; }
    return -1;
}
// what 1 = give (arg 1 = also when you already have one). 1 = queued for the game thread, 0 = busy / off
N3T_API int Nioh3Training_CwRequest(int what, int arg) {
    if (what != 1 || g_cw_req || g_cw_status < 0) return 0;
    g_cw_reqArg = arg;
    InterlockedExchange(&g_cw_want, (LONG)(GetTickCount() | 1));
    InterlockedExchange(&g_cw_req, what);
    Log("CUSTOM WEAPON: give requested%s (mod menu)", arg ? " (another copy)" : "");
    return 1;
}
N3T_API int Nioh3Training_CwInfo(CwInfo* out, int size) {  // 1 = copied (call it while the rows are shown: it keeps the info fresh)
    InterlockedExchange(&g_cw_want, (LONG)(GetTickCount() | 1));
    if (!out || size != (int)sizeof(CwInfo)) return -1;
    AcquireSRWLockShared(&g_cw_lock);
    const int ok = g_cw_info.size == sizeof(CwInfo);
    if (ok) *out = g_cw_info;
    ReleaseSRWLockShared(&g_cw_lock);
    return ok;
}
