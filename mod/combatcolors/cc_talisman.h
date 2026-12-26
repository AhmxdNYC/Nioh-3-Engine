// cc_talisman.h - [Talisman]: one look for the player's talismans. Three things, all of the player's own:
//   the weapon, while a Fire, Water, Lightning or Wind Talisman is on him: the glow on it (80000 .. 81999, started by the weapon itself) and the slashes in their
//     variant of an element (last digit 2 and up, ApFxSlash). In the effect logs the two come together: 80104 with 10064, 80304 with 10065. The game's plain
//     slashes in between keep their own row. A weapon that has an element without a talisman is left as it is.
//   what a talisman throws, shoots or puts down, and what that starts itself: trail, burst, the flash of a talisman used on oneself, the balls of a familiar.
// Is such a talisman on him: the game's own question (character, status) -> status or 0, asked by the game for these four one after the other; that place is found
// by pattern, once on 2.02, 3.00.01 and 3.00.02. A status is put into his list before its effects start (6F9DE7, then 6F9DF6), so the first glow is known too.
// Which things are a talisman's: the first word of such an object is its row << 4 | kind 4 (2E2FC6), the row one of the game's table of such objects (file
// 82/77B1ED80.., 1655 rows, id at +14). Column +18 there says what made it: 3 ninjutsu, 4 talismans. k_ta_rows = the 89 rows with a 4 and the second form of
// Sloth, Weakness, Lifeseal and Devigorate (rows the items of these names have at +120). A thing made by such a thing (+260) counts too. Whose: the character at
// the end of that chain.
// Not in here: the light a talisman puts on the body by the player himself (Steel, Power, Barrier: which effects those are is in no table we know; the log names
// what he starts within CCTA_CAST_MS of a talisman), marks on an enemy, and the element's own sparks on whoever is hit.
// Order: a talisman's thing first, then Guardian Spirit attack, Martial Art, then the weapon's element, then slash. Reads only. Included by ap_fx_game.h after cc_spirit.h.
#ifndef N3_CC_TALISMAN_H
#define N3_CC_TALISMAN_H
static const uint32_t k_ta_rows[] = {  // sorted
    10242, 15166, 17135, 75638, 82268, 82340, 87756, 97376, 102374, 111690, 118291, 129262, 130960, 148810, 155821, 156369,
    166570, 181395, 186415, 236985, 262168, 271964, 304441, 325525, 333539, 340043, 342856, 350130, 352959, 353519, 369247, 373520,
    379354, 388221, 389294, 401057, 406718, 435062, 442012, 453405, 456196, 472684, 474714, 483672, 487287, 498528, 507907, 511000,
    541997, 542846, 561425, 611291, 620557, 622134, 636836, 638964, 655948, 675579, 678003, 680027, 690507, 696342, 707317, 711971,
    731475, 738174, 740725, 755433, 756482, 764420, 777403, 778536, 782823, 801605, 806218, 815031, 819421, 835231, 839165, 876652,
    917598, 928454, 928579, 934245, 939776, 946379, 956601, 965966, 967942, 974221, 978554, 980214, 996963,
};
static const uint16_t k_ta_status[] = {0x38D3, 0x00AF, 0x4CEB, 0x41AE};  // fire, water, lightning, wind: rows 93 .. 96 of the status table (15/E729BEB1..), 1800 frames each, one ends the other
static const char k_ta_site[] = "48 8B 8E E0 00 00 00 BA D3 38 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? 48 8B 8E E0 00 00 00 BA AF 00 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? "
                                "48 8B 8E E0 00 00 00 BA EB 4C 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? 48 8B 8E E0 00 00 00 BA AE 41 00 00 E8";
enum { CCTA_CAST_MS = 1000, CCTA_SAID = 128 };
enum { CCTA_GLOW = 1, CCTA_SLASH, CCTA_THING, CCTA_LEFT };
static const char* const k_ta_how[] = {"", "the weapon's glow", "a slash with the element", "a talisman's own", "by you as a talisman was used: left as it is"};
static uint64_t (*g_ta_has)(uint64_t c, uint32_t status);
static volatile LONG g_ta_on, g_ta_state, g_ta_at, g_ta_seen;  // the group does something; 0 not tried, 1 found, 2 not on this game version, 3 searching; when a talisman's thing last started an effect
static volatile LONG g_ta_say[CCTA_SAID]; static int g_ta_said;

static DWORD WINAPI CcTaSearch(void* p) {
    GrPat q; const uint8_t* at = 0; (void)p; const int n = GrParse(k_ta_site, &q) ? GrScan(&q, &at) : -1;
    if (n == 1 && at) { int32_t d; memcpy(&d, at + 13, 4); g_ta_has = (uint64_t (*)(uint64_t, uint32_t))(uintptr_t)(at + 17 + d); }
    InterlockedExchange(&g_ta_state, g_ta_has ? 1 : 2);
    Log("TALISMAN: %s (%d)", g_ta_has ? "ready" : "the talisman on the weapon was not found on this game version, the weapon stays as it is. Thrown and shot ones take the colour", n);
    return 0;
}
static void CcTaFind(void) {  // once, not on the game's thread
    if (InterlockedCompareExchange(&g_ta_state, 3, 0)) return;
    HANDLE t = CreateThread(0, 0, CcTaSearch, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_ta_state, 2);
}
static int CcTaRow(uint32_t row) {
    int lo = 0, hi = (int)(sizeof k_ta_rows / sizeof k_ta_rows[0]) - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (k_ta_rows[m] == row) return 1; if (k_ta_rows[m] < row) lo = m + 1; else hi = m - 1; }
    return 0;
}
static int CcTaThing(uint64_t o, uint64_t me) {  // inside the caller's __try
    int is = 0; for (int i = 0; i < 4 && o; ++i) {
        const uint32_t w = *(const uint32_t*)(uintptr_t)o, k = w & 15;
        if (k == 3) o = *(const uint64_t*)(uintptr_t)(o + 0x1E0); else if (k != 4) return is && !k && o == me; else { is |= CcTaRow(w >> 4); o = *(const uint64_t*)(uintptr_t)(o + 0x260); }
    }
    return is && o == me;
}
static int CcTaElement(uint64_t me) {  // 1 .. 4 = the element talisman on the player now, 0 = none
    if (g_ta_state != 1 || !me) return 0;
    __try { for (int i = 0; i < 4; ++i) if (g_ta_has(me, k_ta_status[i])) return i + 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
static int CcTaGlow(uint32_t id) { return id >= 80000 && id < 82000; }
static int CcTaSlash(uint32_t id) { return id >= 10060 && id <= 10427 && id % 10 >= 2; }
static void CcTaSay(uint32_t id, int how) {
    const LONG key = (LONG)(id * 8u + (uint32_t)how); for (int i = 0; i < CCTA_SAID; ++i) { if (g_ta_say[i] == key) return; if (!g_ta_say[i] && !InterlockedCompareExchange(&g_ta_say[i], key, 0)) return; }
}
// Is this effect one of the player's talismans? A thing's (thing 1) is asked for before Martial Arts, the weapon's after. CCTA_ or 0. Any game thread, inside the caller's __try.
static int CcTaOf(uint32_t id, uint64_t me, uint64_t owner, int kind, int thing, DWORD now) {
    int how = 0; if (!g_ta_on || !me || !owner) return 0;
    if (thing) { if (kind == 4 && CcTaThing(owner, me)) { how = CCTA_THING; InterlockedExchange(&g_ta_at, (LONG)now); InterlockedExchange(&g_ta_seen, 1); } }
    else if (kind == 3 && CcTaGlow(id)) how = CcTaElement(me) ? CCTA_GLOW : 0;
    else if (CcTaSlash(id) && !(g_fx_ap && FxC())) how = CcTaElement(me) ? CCTA_SLASH : 0;  // Arts Proficiency keeps its colour on the slash, as with the slash's own row
    else if (!kind && g_ta_seen && now - (DWORD)g_ta_at <= CCTA_CAST_MS) CcTaSay(id, CCTA_LEFT);
    if (how) CcTaSay(id, how);
    return how;
}
static void CcTaTick(uint64_t me) {  // game thread, every frame: the log only
    static int was; if (!g_ta_on) return;
    if (!me) g_ta_seen = 0;
    const int e = CcTaElement(me); if (e != was) { static const char* const k[] = {"none", "fire", "water", "lightning", "wind"}; was = e; Log("TALISMAN: on the weapon now: %s", k[e]); }
    for (; g_ta_said < CCTA_SAID && g_ta_say[g_ta_said]; ++g_ta_said) Log("TALISMAN: effect %u, %s", (uint32_t)g_ta_say[g_ta_said] / 8u, k_ta_how[g_ta_say[g_ta_said] % 8]);
}
#endif
