// moveset_swap_game.h (Nioh3Training, C) - Weapon moveset swap on the game thread (MsTick from the pump). Branch pc0/moveset-swap,
// 2026-12-16. Logic + RE summary: moveset_swap.h (tests/moveset_swap_test.c). Menu: Nioh3BossRematch extra_weapons_menu.h (Player >
// Extra weapon slots, rows 'Moveset swap' / 'Moveset of the weapon in hand'). Commands: 'ew moves' (diagnostic), 'ew moves <bag> <type>',
// 'ew moves reset', 'ew moves on' / 'ew moves off'.
// [MovesetSwap] in Nioh3Training.ini: Enabled (default 0 = nothing is read, written or called), Swap1..8 = "item,type" (hex; written by
// the mod): reapplied after a load (memory only: the save keeps only the item id).
// Every address is checked byte for byte at the first use (both v2.02 and DLC2 day 1 have these bytes); any difference = this feature
// stays off for the session with one 'MOVESET SWAP: off' log line. Game thread only; every call and row write is SEH-guarded.
//   205DD7C refresh(chr): 48 8B 81 B0 03 00 00 / 48 8B 48 08 / 48 85 C9 / 74 07 / B2 01 / E9 -> 74C1DC (must be Grva(0x74C1DC)).
//   74C1DC: +0x3D force clears [ctrl+0x1D8] / [ctrl+0xA68]; +0x55 weapon in hand (pc+0x590, +0x1EE0 style, 0xF70, +0xF68); +0xA3 row
//           lookup = the F4DBC Extra weapons uses, then mov edi,[rax+0x58]; +0xDC call SetForm 74C2FC (-> +0x38 jmp 74C608).
//   74C608: +0x23 A68 early return; +0x90 call 11793D0 (pack key); +0xA6 mov rcx,[G] / call 133440 (pack lookup) / [rax+0x2C8] loaded;
//           +0x1CF [ctrl+0xA68] = type. 11793D0 = 0x600000000 + map[type]: called once per type at the check and compared with
//           kMsTypes (any difference = off). 133440(G, key) = the game's locked map lookup (no reference taken).
//   11793D0 and 133440 come from their own patterns (rvas.json), never from the call: another mod may retarget these calls
//   (BossRematch [Spirit] FormKey = 1 points 74C698 = 74C608 +0x90 at its key-override thunk, its item-def probe points 74C27F =
//   74C1DC +0xA3 at its hook). A call that lands outside the game image is such a hook and is accepted; one that lands elsewhere
//   in the image is not the expected code (= off).
#include "moveset_swap.h"
static int CwOwnsItem(uint16_t id);                // custom_weapon_game.h (2026-12-17): the Custom weapon is never swapped here

static volatile LONG g_ms_on, g_ms_status = 1;     // status 1 not checked, 0 ready, -1 off for this session
static char g_ms_ini[MAX_PATH];
static MsTable g_ms_tbl;                           // game thread only (the menu reads g_ms_info)
static uint64_t g_ms_row[MS_MAX];                  // row address of each applied entry (for the unload restore: no game call there)
static uint8_t g_ms_gaveup[MS_MAX];                // the game did not install this entry: do not write the target again until a new request
static uintptr_t g_ms_fnRefresh, g_ms_fnLookup; static uint64_t g_ms_gPacks;
static volatile LONG g_ms_req, g_ms_reqBag, g_ms_reqType;  // one menu request: 1 = set bag's moveset to type (type 0 = its own again)
static volatile LONG g_ms_want;                    // GetTickCount of the last menu info request
static SRWLOCK g_ms_lock = SRWLOCK_INIT;
static MsInfo g_ms_info;
static volatile LONG g_ms_seq, g_ms_lastOk; static char g_ms_msg[160];
static int g_ms_reinstall;                         // the weapon in hand was changed back while busy: refresh when possible
static uint16_t g_ms_pendItem; static uint32_t g_ms_pendType; static int g_ms_pendTries; static DWORD g_ms_pendT;  // refresh retries

static void MsDone(int ok, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_ms_msg, sizeof g_ms_msg, fmt, ap); va_end(ap);
    Log("MOVESET SWAP: %s", g_ms_msg);
    InterlockedExchange(&g_ms_lastOk, ok); InterlockedIncrement(&g_ms_seq);
}
static void MsSaveIni(void) {
    if (!g_ms_ini[0]) return;
    for (int i = 0; i < MS_MAX; ++i) {
        char k[16], v[32]; snprintf(k, sizeof k, "Swap%d", i + 1); MsFormat(&g_ms_tbl.e[i], v, sizeof v);
        WritePrivateProfileStringA("MovesetSwap", k, v, g_ms_ini);
    }
}
static void MsLoadIni(const char* ini) {
    snprintf(g_ms_ini, sizeof g_ms_ini, "%s", ini);
    g_ms_on = GetPrivateProfileIntA("MovesetSwap", "Enabled", 0, ini) ? 1 : 0;
    int n = 0;
    for (int i = 0; i < MS_MAX; ++i) {
        char k[16], v[64]; uint16_t it = 0; uint32_t ty = 0; snprintf(k, sizeof k, "Swap%d", i + 1);
        GetPrivateProfileStringA("MovesetSwap", k, "", v, sizeof v, ini);
        if (MsParse(v, &it, &ty) && MsFind(&g_ms_tbl, it) < 0 && MsSet(&g_ms_tbl, it, ty) >= 0) ++n;
        else if (v[0]) Log("MOVESET SWAP: [MovesetSwap] %s = '%s' ignored (not 'item,type' with a known weapon type)", k, v);
    }
    Log("MOVESET SWAP: [MovesetSwap] Enabled %d, %d weapon(s) with a swapped moveset%s", (int)g_ms_on, n, g_ms_on ? "" : " (off: the game is not touched)");
}

// ---- code checks (once, game thread) ------------------------------------------------------------------------------------------------
static int g_ms_hooked;                            // checked calls another mod retargeted (outside the image)
// 1 = the call at `call` goes to `own`, or to a thunk outside the game image (another mod's call-site hook; it falls back to `own`)
static int MsCallOk(uintptr_t call, uintptr_t own) {
    if (!own || !EwBytes(call, "E8")) return 0;
    const uintptr_t t = EwRel(call, 1, 5);
    if (t == own) return 1;
    if (EwInImage(t)) return 0;
    ++g_ms_hooked; return 1;
}
static __attribute__((noinline)) const char* MsVerifyWhy(void) {
    g_ms_hooked = 0;
    if (!EwReady()) return "the Extra weapon slots code check failed (player / item rows / online)";
    const uintptr_t rf = Grva(0x205DD7C) ? B + Grva(0x205DD7C) : 0, fm = Grva(0x74C1DC) ? B + Grva(0x74C1DC) : 0;
    if (!EwBytes(rf, "48 8B 81 B0 03 00 00 48 8B 48 08 48 85 C9 74 07 B2 01 E9 ?? ?? ?? ?? 32 C0 C3")) return "refresh 205DD7C bytes differ";
    __try {
        if (EwRel(rf + 0x12, 1, 5) != fm) return "refresh 205DD7C does not jump to 74C1DC";
        if (!EwBytesH(fm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 81 E0 00 00 00 33 ED 48 8B D9")) return "weapon form 74C1DC prologue differs";
        if (!EwBytes(fm + 0x3D, "48 89 A9 D8 01 00 00 89 A9 68 0A 00 00")) return "weapon form 74C1DC force clear differs (ctrl+0x1D8 / +0xA68)";
        if (!EwBytes(fm + 0x55, "4C 8D 88 90 05 00 00 49 63 81 E0 1E 00 00 48 69 D0 70 0F 00 00 46 8A 94 0A 68 0F 00 00")) return "weapon form 74C1DC in-hand read differs";
        if (!EwBytes(fm + 0x98, "48 8B 0D ?? ?? ?? ?? 48 8B 49 68 E8 ?? ?? ?? ?? 48 85 C0 74 2A 8B 78 58")) return "weapon form 74C1DC row type read differs (row+0x58)";
        if (!MsCallOk(fm + 0xA3, g_ew_fnRow) || EwRel(fm + 0x98, 3, 7) != g_ew_gDb) return "weapon form 74C1DC uses another item table";
        if (!EwBytes(fm + 0xDC, "E8 ?? ?? ?? ?? 40 8A F0")) return "weapon form 74C1DC SetForm call differs";
        const uintptr_t sf = EwRel(fm + 0xDC, 1, 5);
        if (!EwInImage(sf) || !EwBytes(sf, "48 8B 81 E0 00 00 00 45 33 C0 48 85 C0 74 2E") || !EwBytes(sf + 0x38, "E9")) return "SetForm 74C2FC differs";
        const uintptr_t pl = EwRel(sf + 0x38, 1, 5);
        if (!EwInImage(pl) || !EwBytes(pl, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 60") ||
            !EwBytes(pl + 0x23, "8B EA 48 8B F9 85 D2 74 0F 3B 91 68 0A 00 00 75 07 32 C0"))
            return "SetForm player 74C608 prologue differs";
        if (!EwBytes(pl + 0x90, "E8 ?? ?? ?? ?? 4C 8B F0") ||
            !EwBytes(pl + 0xA6, "48 8B 0D ?? ?? ?? ?? 49 8B D6 E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 80 B8 C8 02 00 00 00 0F 84"))
            return "SetForm player 74C608 pack lookup differs (pack+0x2C8)";
        if (!EwBytes(pl + 0x1CF, "89 AF 68 0A 00 00 B0 01")) return "SetForm player 74C608 A68 store differs";
        const uintptr_t key = Grva(0x11793D0) ? B + Grva(0x11793D0) : 0, lk = Grva(0x133440) ? B + Grva(0x133440) : 0;
        if (!EwBytes(key, "48 83 EC 28 E8 ?? ?? ?? ?? 8B C0 48 B9 00 00 00 00 06 00 00 00 48 03 C1 48 83 C4 28 C3") ||
            !EwInImage(EwRel(key + 4, 1, 5)) || !EwBytesH(EwRel(key + 4, 1, 5), "40 55 41 54 41 56 48 8D 6C 24 D0 48 81 EC 30 01 00 00"))
            return "pack key 11793D0 (pattern) differs";
        if (!MsCallOk(pl + 0x90, key)) return "SetForm player 74C608 does not call the pack key 11793D0";
        if (!EwBytes(lk, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8D 59 20 48 8B EA 48 8B F1")) return "pack lookup 133440 differs";
        if (!MsCallOk(pl + 0xB0, lk)) return "SetForm player 74C608 does not call the pack lookup 133440";
        g_ms_gPacks = EwRel(pl + 0xA6, 3, 7);
        for (int i = 0; i < MS_NTYPES; ++i) {  // the game's own key for each type must be ours
            const uint64_t k = ((uint64_t (*)(uint32_t))key)(kMsTypes[i].type);
            if (k != MsPackKey(kMsTypes[i].type)) { static char b[96]; snprintf(b, sizeof b, "pack key of type %X is %llX, expected %llX", kMsTypes[i].type, (unsigned long long)k, (unsigned long long)MsPackKey(kMsTypes[i].type)); return b; }
        }
        g_ms_fnLookup = lk;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while decoding"; }
    g_ms_fnRefresh = rf;
    return 0;
}
static int MsReady(void) {
    if (g_ms_status == 1) {
        const char* why = MsVerifyWhy();
        if (why) Log("MOVESET SWAP: off for this session: %s (game patch?) - nothing was changed", why);
        else Log("MOVESET SWAP: game code checked: refresh +%llX, pack lookup +%llX ([+%llX]), %d pack keys match, %d call(s) hooked by another mod",
                 (unsigned long long)(g_ms_fnRefresh - B), (unsigned long long)(g_ms_fnLookup - B), (unsigned long long)(g_ms_gPacks - B), MS_NTYPES, g_ms_hooked);
        InterlockedExchange(&g_ms_status, why ? -1 : 0);
    }
    return g_ms_status == 0;
}

// ---- reads (game thread) ------------------------------------------------------------------------------------------------------------
static uint64_t MsPlayer(void) { uint64_t t = 0, pl = 0; return Rd64(g_ew_gPlayer, &t) && t && Rd64(t + g_ew_plOff, &pl) && pl >= 0x10000ull ? pl : 0; }
// pack of a type: 1 loaded, 0 not (no pack or pack+0x2C8 == 0), -1 unknown; *packOut = the pack object
static __attribute__((noinline)) int MsPackLoaded(uint32_t type, uint64_t* packOut) {
    const uint64_t key = MsPackKey(type); uint64_t g = 0, pk = 0; uint8_t ld = 0;
    if (packOut) *packOut = 0;
    if (!key || !g_ms_fnLookup || !Rd64(g_ms_gPacks, &g) || !g) return -1;
    __try { pk = ((uint64_t (*)(uint64_t, uint64_t))g_ms_fnLookup)(g, key); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    if (packOut) *packOut = pk;
    if (!pk) return 0;
    return EwRd(pk + 0x2C8, &ld, 1) ? ld != 0 : -1;
}
static uint32_t MsLoadedMask(void) { uint32_t m = 0; for (int i = 0; i < MS_NTYPES; ++i) if (MsPackLoaded(kMsTypes[i].type, 0) == 1) m |= 1u << i; return m; }
// the weapon in hand exactly as 74C1DC reads it: item id at pc + 0x590 + style * 0xF70 + slot * 0xE8 (slot 1 when the byte is 0)
static uint16_t MsInHand(uint64_t pc, int* styleOut) {
    int32_t st = -1; uint8_t b = 0; uint16_t id = 0;
    if (styleOut) *styleOut = -1;
    if (!pc || !EwRd(pc + 0x2470, &st, 4) || (st != 0 && st != 1) || !EwRd(pc + (uint64_t)st * 0xF70 + 0x14F8, &b, 1)) return 0;
    if (!EwRd(pc + 0x590 + (uint64_t)st * 0xF70 + (b ? 0 : 1) * 0xE8, &id, 2)) return 0;
    if (styleOut) *styleOut = st;
    return id == 0xFFFF ? 0 : id;
}
static int MsRowType(uint16_t item, uint64_t* rowOut, uint32_t* t) { const uint64_t r = EwRow(item); if (rowOut) *rowOut = r; return r && EwRd(r + 0x58, t, 4); }
static __attribute__((noinline)) int MsRowWrite(uint64_t row, uint32_t v) {
    uint32_t back = 0;
    __try { *(volatile uint32_t*)(uintptr_t)(row + 0x58) = v; back = *(volatile uint32_t*)(uintptr_t)(row + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return back == v;
}
// 0 = the player is in a plain state (solo checked separately), else why not
static const char* MsBusy(uint64_t* ctrlOut) {
    *ctrlOut = 0;
    const uint8_t* gs = GameState();
    if (!gs || gs[2]) return "loading";
    if (gs[3] || gs[4] || GateMenuOpen()) return "game paused or a menu open";
    if (Nioh3Training_KeepGear()) return "mod arena trip (KeepGear)";
    const uint64_t pc = EwPc(); uint8_t alt = 0;
    if (!pc || !EwRd(pc + 0x188, &alt, 1)) return "no player";
    if (alt & 2) return "the game uses weapon slots 3 / 4 now";
    const uint64_t ctrl = EwPlayerCtrl();
    if (!ctrl || !MsPlayer()) return "no player";
    uint32_t cur = 0; __try { cur = IhReadAction(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { return "move read failed"; }
    for (int s = 0; s < 2; ++s) for (int c = 0; c < 2; ++c) if (cur == kEwSwapAct[s][c]) return "a weapon swap is running";
    if (EwHitAct(cur)) return "you are being hit / knocked down";
    uint32_t f1068 = 0; if (!EwRd(ctrl + 0x1068, &f1068, 4)) return "flags unreadable";
    if (f1068 & (1u << 12)) return "the game blocks weapon changes now";
    if (!EwBytes(B + Grva(0x8458EC), "48 8B 81 E8 00 00 00 48 85 C0 74 16")) return "game code differs (swap check 8458EC)";
    int can = 0; __try { can = ((uint8_t (*)(uint64_t))(B + Grva(0x8458EC)))(ctrl) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { can = 0; }
    if (!can) return "attacking / busy (the game would not allow a weapon swap now)";
    *ctrlOut = ctrl;
    return 0;
}
// the game's own refresh of the weapon form (205DD7C(player) = 74C1DC(ctrl, 1)); 1 = called; *a68 = [ctrl+0xA68] after
static __attribute__((noinline)) int MsRefresh(uint64_t ctrl, uint32_t* a68, uint64_t* p1d8) {
    const uint64_t pl = MsPlayer();
    *a68 = 0; *p1d8 = 0;
    if (!pl || !ctrl || !g_ms_fnRefresh) return 0;
    __try { ((uint8_t (*)(uint64_t))g_ms_fnRefresh)(pl); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("MOVESET SWAP: refresh fault %08lX - off for this session", GetExceptionCode()); InterlockedExchange(&g_ms_status, -1); return 0; }
    EwRd(ctrl + 0xA68, a68, 4); Rd64(ctrl + 0x1D8, p1d8);
    return 1;
}

// ---- apply / restore -------------------------------------------------------------------------------------------------------------
// apply entry i (row write; the game's refresh when the weapon is in your hands). 1 = applied, 0 = nothing to do, -1 = refused / failed
static int MsApply(int i, uint16_t inHand, const char** whyOut) {
    MsEntry* e = &g_ms_tbl.e[i]; uint64_t row = 0; uint32_t cur = 0;
    *whyOut = 0;
    if (CwOwnsItem(e->item)) { *whyOut = "that is the Custom weapon (its moves are set by 'Custom moves')"; return -1; }
    if (!MsRowType(e->item, &row, &cur)) { *whyOut = "item row not readable"; return -1; }
    const uint32_t w = MsPlanApply(e, cur);
    if (!w) { if (!MsTypeAllowed(cur)) { *whyOut = "that item is not a weapon of a known type"; return -1; } return 0; }
    uint64_t ctrl = 0; const char* busy = MsBusy(&ctrl);
    const char* why = MsWhy(EwOnline(), busy, cur, w, busy ? 1 : MsPackLoaded(w, 0));
    if (why) { *whyOut = why; return -1; }
    if (!MsRowWrite(row, w)) { *whyOut = "row write failed"; return -1; }
    MsNoteApplied(e, cur); g_ms_row[i] = row;
    if (e->item == inHand) {
        uint32_t a68 = 0; uint64_t p = 0;
        if (!MsRefresh(ctrl, &a68, &p)) {
            const int wrote = MsRowWrite(row, cur);
            MsFinishRestore(e, wrote);
            *whyOut = wrote ? "refresh failed (row put back)" : "refresh failed (put-back failed, own type kept)";
            return -1;
        }
        Log("MOVESET SWAP: item %X (%s) in your hands: row +0x58 %X -> %X, refresh: [ctrl+0xA68] %X, [ctrl+0x1D8] %llX%s", e->item, EwLogName(e->item), cur, w, a68,
            (unsigned long long)p, a68 == w ? "" : " - not installed yet (retried)");
        if (a68 != w) { g_ms_pendItem = e->item; g_ms_pendType = w; g_ms_pendTries = 0; g_ms_pendT = GetTickCount(); }
    } else Log("MOVESET SWAP: item %X (%s): row +0x58 %X -> %X (not in your hands: the game installs it when you switch to it)", e->item, EwLogName(e->item), cur, w);
    return 1;
}
// write back every applied entry (all = 1) or one item; refresh when the weapon in hand changed back and refresh allowed (game thread)
static int MsRestore(int only, uint16_t item, int mayCall, const char* reason) {
    int n = 0, hand = 0; uint64_t pc = mayCall ? EwPc() : 0; const uint16_t inHand = pc ? MsInHand(pc, 0) : 0;
    for (int i = 0; i < MS_MAX; ++i) {
        MsEntry* e = &g_ms_tbl.e[i];
        if (!e->item || (only && e->item != item)) continue;
        uint64_t row = 0; uint32_t cur = 0;
        if (!MsRowType(e->item, &row, &cur)) continue;
        const uint32_t w = MsPlanRestore(e, cur);
        int wrote = 1;
        if (w) {
            wrote = MsRowWrite(row, w);
            if (wrote) { ++n; hand |= e->item == inHand; Log("MOVESET SWAP: item %X (%s): row +0x58 %X -> %X (its own type) - %s", e->item, EwLogName(e->item), cur, w, reason); }
            else Log("MOVESET SWAP: item %X (%s): put-back failed, row still %X, own type %X kept - %s", e->item, EwLogName(e->item), cur, e->orig, reason);
        }
        MsFinishRestore(e, wrote);
    }
    if (hand) {
        uint64_t ctrl = 0; const char* busy = MsBusy(&ctrl); uint32_t a68 = 0; uint64_t p = 0;
        if (busy) { g_ms_reinstall = 1; Log("MOVESET SWAP: the weapon in your hands gets its own moveset back once you are free (%s)", busy); }
        else if (MsRefresh(ctrl, &a68, &p)) Log("MOVESET SWAP: weapon in hand refreshed: [ctrl+0xA68] %X", a68);
    }
    if (g_ms_pendItem && (!only || g_ms_pendItem == item)) g_ms_pendItem = 0;
    return n;
}
static void MsUnloadRestore(void) {  // DLL unload: rows only, from the addresses kept at apply time (no game call at all here)
    for (int i = 0; i < MS_MAX; ++i) {
        MsEntry* e = &g_ms_tbl.e[i]; const uint64_t row = e->applied ? g_ms_row[i] : 0; uint32_t cur = 0;
        if (row && EwRd(row + 0x58, &cur, 4)) { const uint32_t w = MsPlanRestore(e, cur); MsFinishRestore(e, !w || MsRowWrite(row, w)); }
    }
}

// one request (menu / command): bag index (-1 = the weapon in your hands), type (0 = its own moveset again)
static __attribute__((noinline)) int MsRequestRun(int bag, uint32_t type, const char* src) {
    if (!MsReady()) { MsDone(0, "not available (game code differs, see the log)"); return 0; }
    uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx), pc = EwPc();
    if (!inv || !EwReadBag(inv)) { MsDone(0, "load a save first"); return 0; }
    int st = -1; const uint16_t inHand = MsInHand(pc, &st);
    uint16_t item = 0;
    if (bag < 0) item = inHand;
    else if ((uint32_t)bag < g_ew_n) item = g_ew_ids[bag];
    if (!item) { MsDone(0, bag < 0 ? "no weapon in your hands" : "bag %d is empty", bag); return 0; }
    int bud = 4; EwNameEnsure(item, &bud);
    if (!(EwKind(item) & 3)) { MsDone(0, "%s (item %X) is not a weapon", EwLogName(item), item); return 0; }
    if (type && CwOwnsItem(item)) { MsDone(0, "%s is the Custom weapon: its moves are set by 'Custom moves' (cw moves)", EwLogName(item)); return 0; }
    if (!type) {  // own moveset again
        const int k = MsFind(&g_ms_tbl, item);
        if (k < 0) { MsDone(1, "%s already has its own moveset", EwLogName(item)); return 1; }
        g_ms_gaveup[k] = 0;
        MsRestore(1, item, 1, src);
        if (g_ms_tbl.e[k].applied) { MsDone(0, "%s: put-back failed, its own type is kept", EwLogName(item)); return 0; }
        MsClear(&g_ms_tbl.e[k]); MsSaveIni();
        MsDone(1, "%s: its own moveset again", EwLogName(item));
        return 1;
    }
    if (!g_ms_on) { MsDone(0, "Moveset swap is OFF: turn it ON first"); return 0; }
    {   // checked before anything is changed: solo, the target moves loaded; busy (menu open, attacking...) = kept and applied once free
        uint64_t c = 0; uint32_t rt = 0; MsRowType(item, 0, &rt);
        const int k1 = MsFind(&g_ms_tbl, item);
        const uint32_t own = k1 >= 0 && g_ms_tbl.e[k1].applied ? g_ms_tbl.e[k1].orig : rt;
        const char* w = MsWhy(EwOnline(), 0, own, type, MsPackLoaded(type, 0));
        if (!w && own == type) w = "that is its own moveset ('own' to undo a swap)";
        if (w) { MsDone(0, "%s -> %s moves refused: %s", EwLogName(item), MsTypeName(type), w); return 0; }
        const char* b = MsBusy(&c);
        if (b && (k1 < 0 || !g_ms_tbl.e[k1].applied)) {
            const int kb = MsSet(&g_ms_tbl, item, type);
            if (kb < 0) { MsDone(0, "already %d weapons swapped (reset one first)", MS_MAX); return 0; }
            g_ms_gaveup[kb] = 0;
            MsSaveIni();
            MsDone(1, "%s -> %s moves: saved, applied as soon as you are free (%s)", EwLogName(item), MsTypeName(type), b);
            return 1;
        }
        if (b) { MsDone(0, "%s -> %s moves: not now (%s) - try again when you are free", EwLogName(item), MsTypeName(type), b); return 0; }
    }
    const int existed = MsFind(&g_ms_tbl, item) >= 0;
    MsEntry keep; memset(&keep, 0, sizeof keep); const int k0 = MsFind(&g_ms_tbl, item); if (k0 >= 0) keep = g_ms_tbl.e[k0];
    const int k = MsSet(&g_ms_tbl, item, type);
    if (k < 0) { MsDone(0, MsTypeAllowed(type) ? "already %d weapons swapped (reset one first)" : "type %X is not a weapon type", MsTypeAllowed(type) ? MS_MAX : (int)type); return 0; }
    g_ms_gaveup[k] = 0;
    // a different target for an applied entry: put the own type back first, then apply the new one
    if (existed && keep.applied && keep.target != type) {
        g_ms_tbl.e[k].target = keep.target; MsRestore(1, item, 0, "new target");
        if (g_ms_tbl.e[k].applied) { g_ms_tbl.e[k] = keep; MsDone(0, "%s: could not put its own type back, so %s moves were not applied", EwLogName(item), MsTypeName(type)); return 0; }
        g_ms_tbl.e[k].target = type;
    }
    const char* why = 0; const int r = MsApply(k, inHand, &why);
    if (r < 0) {
        if (!existed) { if (!g_ms_tbl.e[k].applied) MsClear(&g_ms_tbl.e[k]); }
        else if (keep.applied && keep.target != type && !g_ms_tbl.e[k].applied) { g_ms_tbl.e[k] = keep; g_ms_tbl.e[k].applied = 0; const char* w2; MsApply(k, inHand, &w2); }
        MsDone(0, "%s -> %s moves refused: %s", EwLogName(item), MsTypeName(type), why ? why : "?");
        return 0;
    }
    MsSaveIni();
    uint32_t own = g_ms_tbl.e[k].orig;
    MsDone(1, "%s (%s) now plays %s moves%s%s", EwLogName(item), own ? MsTypeName(own) : "?", MsTypeName(type), item == inHand ? "" : " (when you switch to it)",
           r == 0 ? " (already)" : "");
    (void)st;
    return 1;
}

// ---- the tick ---------------------------------------------------------------------------------------------------------------------
static void MsBuildInfo(void) {
    static MsInfo s; memset(&s, 0, sizeof s);
    s.size = sizeof s; s.on = g_ms_on; s.status = g_ms_status; s.style = -1; s.bag = -1; s.nswaps = MsCount(&g_ms_tbl);
    if (g_ms_status == 0) {
        uint64_t ctx = 0; const uint64_t inv = EwInv(&ctx), pc = EwPc();
        int st = -1; const uint16_t it = inv ? MsInHand(pc, &st) : 0;
        if (it) {
            s.ok = 1; s.style = st; s.item = it;
            uint8_t b = 0; if (EwRd(pc + (uint64_t)st * 0xF70 + 0x14F8, &b, 1)) { const uint32_t n = EwNat(inv, st, b ? 0 : 1); s.bag = n == EW_NONE ? -1 : (int)n; }
            MsRowType(it, 0, &s.rowType);
            const int k = MsFind(&g_ms_tbl, it);
            s.target = k >= 0 ? g_ms_tbl.e[k].target : 0;
            s.origType = k >= 0 && g_ms_tbl.e[k].applied ? g_ms_tbl.e[k].orig : s.rowType;
            s.loadedMask = MsLoadedMask();
            int bud = 2; EwNameEnsure(it, &bud);
        }
    }
    s.seq = (int)g_ms_seq; s.lastOk = (int)g_ms_lastOk; snprintf(s.msg, sizeof s.msg, "%s", g_ms_seq ? g_ms_msg : "");
    AcquireSRWLockExclusive(&g_ms_lock); g_ms_info = s; ReleaseSRWLockExclusive(&g_ms_lock);
}
static void MsTick(void) {
    static DWORD last, tApply, tInfo; static int wasOn = -1; static uint32_t whyHash[MS_MAX];
    const DWORD now = GetTickCount();
    if (now - last < 100) return;
    last = now;
    const int on = g_ms_on != 0, menu = g_ms_want && now - (DWORD)g_ms_want < 3000;
    if (wasOn < 0) wasOn = on;
    const int turnedOff = wasOn && !on, turnedOn = !wasOn && on;
    wasOn = on;
    int anyApplied = 0; for (int i = 0; i < MS_MAX; ++i) anyApplied |= g_ms_tbl.e[i].applied;
    if (!on && !anyApplied && !g_ms_req && !menu && !g_ms_reinstall && !turnedOff) return;  // OFF: nothing is read or called
    if (!MsReady()) {
        if (g_ms_req) { InterlockedExchange(&g_ms_req, 0); MsDone(0, "not available (game code differs, see the log)"); }
        if (menu && now - tInfo >= 300) { tInfo = now; MsBuildInfo(); }
        return;
    }
    if (turnedOff) { const int n = MsRestore(0, 0, 1, "Moveset swap turned OFF"); Log("MOVESET SWAP: turned OFF - %d weapon(s) have their own moveset again", n); }
    else if (!on && anyApplied && now - tApply >= 1000) { tApply = now; MsRestore(0, 0, 1, "OFF put-back retry"); }
    if (turnedOn) { Log("MOVESET SWAP: turned ON"); memset(whyHash, 0, sizeof whyHash); memset(g_ms_gaveup, 0, sizeof g_ms_gaveup); }
    const uint8_t* gs = GameState();
    const int loading = !gs || gs[2];
    if (!loading && g_ms_req) {
        const int bag = (int)g_ms_reqBag; const uint32_t ty = (uint32_t)g_ms_reqType; InterlockedExchange(&g_ms_req, 0);
        MsRequestRun(bag, ty, "mod menu"); tInfo = 0;
    } else if (loading && g_ms_req) { InterlockedExchange(&g_ms_req, 0); MsDone(0, "load a save first (or wait for the loading to end)"); }
    if (!loading && g_ms_reinstall) {
        uint64_t ctrl = 0; uint32_t a68 = 0; uint64_t p = 0;
        if (!MsBusy(&ctrl) && MsRefresh(ctrl, &a68, &p)) { g_ms_reinstall = 0; Log("MOVESET SWAP: weapon in hand refreshed (own moveset back): [ctrl+0xA68] %X", a68); }
    }
    if (!loading && g_ms_pendItem && now - g_ms_pendT >= 400) {  // the refresh did not install the target yet (busy move): retry a few times
        g_ms_pendT = now;
        uint64_t ctrl = 0; uint32_t a68 = 0; uint64_t p = 0; const uint64_t pc = EwPc();
        const int k = MsFind(&g_ms_tbl, g_ms_pendItem);
        if (k < 0 || MsInHand(pc, 0) != g_ms_pendItem) g_ms_pendItem = 0;
        else if (!MsBusy(&ctrl) && MsPackLoaded(g_ms_pendType, 0) == 1 && MsRefresh(ctrl, &a68, &p)) {
            if (a68 == g_ms_pendType) { Log("MOVESET SWAP: item %X: %s moves installed on retry %d ([ctrl+0x1D8] %llX)", g_ms_pendItem, MsTypeName(a68), g_ms_pendTries + 1, (unsigned long long)p); g_ms_pendItem = 0; }
            else if (++g_ms_pendTries >= 3) {
                const uint16_t it = g_ms_pendItem; g_ms_pendItem = 0;
                MsRestore(1, it, 1, "the game did not install the moveset");
                if (k >= 0) g_ms_gaveup[k] = 1;   // the row is back; the next second must not write the target again
                MsDone(0, "%s: the game did not install the %s moves (A68 %X) - put back", EwLogName(it), MsTypeName(g_ms_pendType), a68);
            }
        }
    }
    // reapply (after a load / a new session) and watch the weapon in hand; once per second, only while ON with entries
    if (!loading && on && MsCount(&g_ms_tbl) && now - tApply >= 1000) {
        tApply = now;
        const uint64_t pc = EwPc(); const uint16_t inHand = MsInHand(pc, 0); const int online = EwOnline();
        for (int i = 0; i < MS_MAX; ++i) {
            MsEntry* e = &g_ms_tbl.e[i]; if (!e->item) continue;
            uint32_t cur = 0; const int have = MsRowType(e->item, 0, &cur); const int curIsTarget = have && cur == e->target;
            if (!online && e->applied && e->item == inHand && curIsTarget && MsPackLoaded(e->target, 0) == 0) {
                MsRestore(1, e->item, 1, "its moveset pack is no longer loaded");  // never leave a weapon in hand on a pack the game does not hold
                MsDone(0, "%s: the %s moves are no longer loaded - own moveset back (the swap is kept and reapplied once they are)", EwLogName(e->item), MsTypeName(e->target));
                continue;
            }
            const int plan = MsTickPlan(online, g_ms_gaveup[i], e->applied, curIsTarget);
            if (plan == 2) { MsRestore(1, e->item, 1, "online / co-op"); continue; }
            if (plan == 1) continue;
            const char* why = 0; const int r = MsApply(i, inHand, &why);
            uint32_t h = 0; for (const char* q = why ? why : ""; *q; ++q) h = h * 31 + (uint8_t)*q;
            if (r < 0 && h != whyHash[i]) Log("MOVESET SWAP: item %X (%s) -> %s moves waiting: %s", e->item, EwLogName(e->item), MsTypeName(e->target), why ? why : "?");
            if (r > 0) Log("MOVESET SWAP: item %X (%s) -> %s moves (re)applied", e->item, EwLogName(e->item), MsTypeName(e->target));
            whyHash[i] = r < 0 ? h : 0;
        }
    }
    if (menu && now - tInfo >= 300) { tInfo = now; MsBuildInfo(); }
}

// ---- 'ew moves' (Nioh3Training.cmd, game thread) ----------------------------------------------------------------------------------
static void MsDiag(void) {
    const uint64_t pc = EwPc(), ctrl = EwPlayerCtrl(), pl = MsPlayer();
    int st = -1; const uint16_t it = MsInHand(pc, &st); uint32_t rt = 0; uint64_t row = 0;
    if (it) MsRowType(it, &row, &rt);
    uint32_t a68 = 0; uint64_t p1d8 = 0; uint8_t f16a7 = 0;
    if (ctrl) { EwRd(ctrl + 0xA68, &a68, 4); Rd64(ctrl + 0x1D8, &p1d8); EwRd(ctrl + 0x16A7, &f16a7, 1); }
    int bud = 4; if (it) EwNameEnsure(it, &bud);
    Log("CMD ew moves: Enabled %d status %d, player %llX ctrl %llX pc %llX style %d, in hand item %X (%s) row %llX type +0x58 = %X (%s); [ctrl+0xA68] %X (%s) [ctrl+0x1D8] %llX [ctrl+0x16A7] %u, online %d",
        (int)g_ms_on, (int)g_ms_status, (unsigned long long)pl, (unsigned long long)ctrl, (unsigned long long)pc, st, it, it ? EwLogName(it) : "-", (unsigned long long)row, rt, MsTypeName(rt),
        a68, MsTypeName(a68), (unsigned long long)p1d8, f16a7, EwOnline());
    uint64_t g = 0; Rd64(g_ms_gPacks, &g);
    for (int i = 0; i < MS_NTYPES; ++i) {
        uint64_t pk = 0; const int ld = MsPackLoaded(kMsTypes[i].type, &pk); uint8_t raw = 0; if (pk) EwRd(pk + 0x2C8, &raw, 1);
        Log("CMD ew moves: type %04X %-13s pack key %llX -> pack %llX loaded byte +0x2C8 = %u (%s)%s%s", kMsTypes[i].type, kMsTypes[i].name, (unsigned long long)MsPackKey(kMsTypes[i].type),
            (unsigned long long)pk, raw, ld == 1 ? "loaded" : ld == 0 ? "not loaded" : "unknown", kMsTypes[i].type == rt ? "  <- in hand (row)" : "", kMsTypes[i].type == a68 ? "  <- [ctrl+0xA68]" : "");
    }
    Log("CMD ew moves: pack map [+%llX] = %llX", (unsigned long long)(g_ms_gPacks ? g_ms_gPacks - B : 0), (unsigned long long)g);
    for (int i = 0; i < MS_MAX; ++i) {
        const MsEntry* e = &g_ms_tbl.e[i]; if (!e->item) continue;
        uint32_t cur = 0; MsRowType(e->item, 0, &cur);
        Log("CMD ew moves: swap %d: item %X (%s) -> %X %s, own %X, applied %d, row now %X", i + 1, e->item, EwLogName(e->item), e->target, MsTypeName(e->target), e->orig, e->applied, cur);
    }
}
static void MsCmd(const char* rest) {  // rest = text after 'ew moves'
    while (*rest == ' ') ++rest;
    if (!MsReady()) { Log("CMD ew moves: feature code check failed (see the MOVESET SWAP line above)"); return; }
    if (!*rest) { MsDiag(); return; }
    if (!strncmp(rest, "reset", 5)) {
        const int n = MsRestore(0, 0, 1, "'ew moves reset'");
        memset(g_ms_gaveup, 0, sizeof g_ms_gaveup);
        int left = 0;
        for (int i = 0; i < MS_MAX; ++i) { if (g_ms_tbl.e[i].applied) { ++left; continue; } MsClear(&g_ms_tbl.e[i]); }
        MsSaveIni();
        if (left) MsDone(0, "reset: %d put back, %d still swapped (put-back failed, own type kept)", n, left);
        else MsDone(1, "reset: %d weapon(s) have their own moveset again, list cleared", n);
        return;
    }
    if (!strncmp(rest, "on", 2) || !strncmp(rest, "off", 3)) {
        const int v = rest[1] == 'n';
        InterlockedExchange(&g_ms_on, v); if (g_ms_ini[0]) WritePrivateProfileStringA("MovesetSwap", "Enabled", v ? "1" : "0", g_ms_ini);
        Log("CMD ew moves: Enabled %d (applied on the next tick)", v);
        return;
    }
    long long bag = 0; char tt[48] = {0};
    if (sscanf(rest, "%lli %47s", &bag, tt) != 2) { Log("CMD ew moves: usage 'ew moves' | 'ew moves <bag|-1 = in hand> <type hex or name | own>' | 'ew moves reset' | 'ew moves on|off'"); return; }
    const uint32_t ty = !strcmp(tt, "own") || !strcmp(tt, "0") ? 0 : MsTypeFromText(tt);
    if (!ty && strcmp(tt, "own") && strcmp(tt, "0")) { Log("CMD ew moves: '%s' is not a weapon type (hex id or name: katana, odachi, spear, dualkatana, ...)", tt); return; }
    if (ty && !g_ms_on) { InterlockedExchange(&g_ms_on, 1); if (g_ms_ini[0]) WritePrivateProfileStringA("MovesetSwap", "Enabled", "1", g_ms_ini); Log("CMD ew moves: Moveset swap turned ON"); }
    MsRequestRun((int)bag, ty, "'ew moves' command");
}

// ---- exports for the Boss Rematch menu (menu thread) --------------------------------------------------------------------------------
N3T_API int Nioh3Training_MsGet(int what) { return what == 0 ? (int)g_ms_on : what == 2 ? (int)g_ms_status : -1; }  // 0 Enabled, 2 status
N3T_API int Nioh3Training_MsSet(int what, int v) {
    if (what != 0) return -1;
    InterlockedExchange(&g_ms_on, v ? 1 : 0);
    if (g_ms_ini[0]) WritePrivateProfileStringA("MovesetSwap", "Enabled", v ? "1" : "0", g_ms_ini);
    return (int)g_ms_on;
}
// bagIdx -1 = the weapon in your hands; type 0 = its own moveset again. 1 = queued for the game thread, 0 = busy / off
N3T_API int Nioh3Training_MsRequest(int bagIdx, int type) {
    if (g_ms_req || g_ms_status < 0 || bagIdx < -1 || bagIdx >= (int)EW_MAXBAG || (type && !MsTypeAllowed((uint32_t)type))) return 0;
    g_ms_reqBag = bagIdx; g_ms_reqType = type;
    InterlockedExchange(&g_ms_want, (LONG)(GetTickCount() | 1));
    InterlockedExchange(&g_ms_req, 1);
    Log("MOVESET SWAP: request bag %d -> type %X (mod menu)", bagIdx, (unsigned)type);
    return 1;
}
N3T_API int Nioh3Training_MsInfo(MsInfo* out, int size) {  // 1 = copied (call it while the row is shown: it keeps the info fresh)
    InterlockedExchange(&g_ms_want, (LONG)(GetTickCount() | 1));
    if (!out || size != (int)sizeof(MsInfo)) return -1;
    AcquireSRWLockShared(&g_ms_lock);
    const int ok = g_ms_info.size == sizeof(MsInfo);
    if (ok) *out = g_ms_info;
    ReleaseSRWLockShared(&g_ms_lock);
    return ok;
}
