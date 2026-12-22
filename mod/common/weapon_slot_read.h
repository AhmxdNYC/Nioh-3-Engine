// weapon_slot_read.h - the player's active weapon slot (#127057), read only. Moved unchanged out of style_meter/style_meter_game.h
// (batch F) so the Style Meter and the Player Log each read it themselves (the Player Log used to get it from the Style Meter through
// Training). Static tool header: C, needs B, Log, PSkip_Off (shared/pattern_skip.h). One copy per DLL, resolved once per DLL.
// The includer may set N3_WS_TAG (log prefix) and N3_WS_PSKIP_MOD / N3_WS_PSKIP_KEY (the pattern-skip report line).
#ifndef N3_WEAPON_SLOT_READ_H
#define N3_WEAPON_SLOT_READ_H
#ifndef N3_WS_TAG
#define N3_WS_TAG "STYLE METER"
#endif
#ifndef N3_WS_PSKIP_MOD
#define N3_WS_PSKIP_MOD "Training"
#endif
#ifndef N3_WS_PSKIP_KEY
#define N3_WS_PSKIP_KEY "StyleMeter"
#endif
// #127057 active weapon slot = the game's own getter behind the script native "Player::GetActiveWeaponSlot" (found by name in the native
// table, like BR's sites kNative). That native pushes its result on the script VM stack, so it is not callable from here; its body is
// "fn([G2], [[G1]] + idoff)" and fn is the plain 2-load getter. The wrapper and fn bytes are checked, all addresses decoded from them
// (no fixed RVA). Resolved once on a worker thread (whole-image string scan off the game thread); any mismatch = off, logged.
static volatile LONG g_ws_state;  // 0 not started, 1 resolving, 2 ready, 3 failed
static uint32_t (*g_ws_fn)(uint64_t, uint32_t); static uint64_t g_ws_g1, g_ws_g2; static uint32_t g_ws_idoff;
static int SmHexNib(char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : 0; }
static int SmBytesAt(const uint8_t* p, const char* pat) {  // "48 8B ?? .." ; 1 = match
    for (const char* q = pat; *q;) {
        if (*q == ' ') { ++q; continue; }
        if (q[0] != '?' && *p != (uint8_t)(SmHexNib(q[0]) << 4 | SmHexNib(q[1]))) return 0;
        ++p; q += 2;
    }
    return 1;
}
static __attribute__((noinline)) const char* SmWsResolve(void) {
    static const char key[] = "Player::GetActiveWeaponSlot";
    __try {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)B; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sh0 = IMAGE_FIRST_SECTION(nt); const int ns = nt->FileHeader.NumberOfSections;
        const uint64_t lo = B, hi = B + nt->OptionalHeader.SizeOfImage;
        uint64_t str = 0, ent = 0; int refs = 0;
        for (int k = 0; k < ns && !str; ++k) {
            const IMAGE_SECTION_HEADER* sh = sh0 + k;
            if ((sh->Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sh->Characteristics & IMAGE_SCN_MEM_READ) || sh->Misc.VirtualSize < 64) continue;
            const uint8_t* p = (const uint8_t*)(B + sh->VirtualAddress) + 1; const uint8_t* e = (const uint8_t*)(B + sh->VirtualAddress) + sh->Misc.VirtualSize - sizeof key;
            for (; p < e; ++p) if (*p == 'P' && p[-1] == 0 && !memcmp(p, key, sizeof key)) { str = (uint64_t)p; break; }
        }
        if (!str) return "name string not found";
        for (int k = 0; k < ns && !ent; ++k) {
            const IMAGE_SECTION_HEADER* sh = sh0 + k;
            if ((sh->Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sh->Characteristics & IMAGE_SCN_MEM_READ) || sh->Misc.VirtualSize < 64) continue;
            const uint64_t* p = (const uint64_t*)(B + ((sh->VirtualAddress + 7) & ~7u)); const uint64_t* e = (const uint64_t*)(B + sh->VirtualAddress + sh->Misc.VirtualSize - 16);
            // the name is referenced from more than one table (live 1.0x: a 2nd table points at another function); the native entry is
            // the one whose function is this binding's wrapper shape
            for (; p < e; ++p) if (*p == str && p[1] > lo && p[1] < hi) {
                const uint8_t* w = (const uint8_t*)p[1]; ++refs;
                if (SmBytesAt(w, "40 53 48 81 EC 70 01 00 00") && SmBytesAt(w + 0x28, "48 8B 05 ?? ?? ?? ?? 48 8B 08 8B 91 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 54 24 20 89 44 24 20")) { ent = (uint64_t)p; break; }
            }
        }
        if (!ent) return refs ? "no reference has the wrapper bytes (game patch)" : "native table entry not found";
        const uint8_t* w = (const uint8_t*)((const uint64_t*)ent)[1];
        const uint64_t g1 = (uint64_t)(w + 0x2F) + *(const int32_t*)(w + 0x2B), g2 = (uint64_t)(w + 0x3F) + *(const int32_t*)(w + 0x3B);
        const uint8_t* fn = w + 0x44 + *(const int32_t*)(w + 0x40);
        if (g1 <= lo || g1 >= hi || g2 <= lo || g2 >= hi || (uint64_t)fn <= lo || (uint64_t)fn >= hi) return "decoded address outside the image";
        if (!SmBytesAt(fn, "48 8B 01 85 D2 75 07 8B 80 ?? ?? ?? ?? C3 8B 80 ?? ?? ?? ?? C3")) return "getter bytes differ (game patch)";
        g_ws_g1 = g1; g_ws_g2 = g2; g_ws_idoff = *(const uint32_t*)(w + 0x34); g_ws_fn = (uint32_t (*)(uint64_t, uint32_t))fn;
        Log("%s: weapon slot getter %s -> +%llX (wrapper +%llX, G1 +%llX id +0x%X, G2 +%llX) (#127057)", N3_WS_TAG, key, (unsigned long long)((uint64_t)fn - B),
            (unsigned long long)((uint64_t)w - B), (unsigned long long)(g1 - B), g_ws_idoff, (unsigned long long)(g2 - B));
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while resolving"; }
}
static DWORD WINAPI SmWsThread(LPVOID p) {
    (void)p; const char* why = SmWsResolve();
    if (why) { Log("%s: weapon slot getter off: %s (#127057)", N3_WS_TAG, why); if (strncmp(why, "fault", 5)) PSkip_Off(N3_WS_PSKIP_MOD, N3_WS_TAG " weapon slot getter", N3_WS_PSKIP_KEY); }  /* #163749 */
    InterlockedExchange(&g_ws_state, why ? 3 : 2); return 0;
}
static __attribute__((noinline)) int SmWeaponSlot(void) {  // -1 = unknown
    if (g_ws_state == 0 && InterlockedCompareExchange(&g_ws_state, 1, 0) == 0) { HANDLE t = CreateThread(0, 0, SmWsThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_ws_state, 3); }
    if (g_ws_state != 2) return -1;
    __try {
        const uint64_t a = *(volatile uint64_t*)g_ws_g1; if (!a) return -1;
        const uint64_t b = *(volatile uint64_t*)a; if (!b) return -1;
        const uint32_t id = *(volatile uint32_t*)(b + g_ws_idoff);
        const uint64_t r = *(volatile uint64_t*)g_ws_g2; if (!r || !*(volatile uint64_t*)r) return -1;
        const uint32_t s = g_ws_fn(r, id);
        return s <= 8 ? (int)s : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
#endif
