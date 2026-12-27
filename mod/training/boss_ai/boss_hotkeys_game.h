// human 2026-12-03: keyboard shortcuts for the boss actions of the Boss X pages. Included by training.c after practice_freeze_game.h.
// Keys ([Practice], virtual-key codes; 0 = off; defaults the top-row number keys 1..5, human 2026-12-04: no number pad on their keyboard):
//   BossKeyRepeat  50 2      repeat the boss's last move on / off      (Nioh3Training_SetRepeatLast n 1 / 0, the Boss X page 'Repeat last move')
//   BossKeyStill   49 1      Stand still / Fight normally               (Nioh3Training_SetSlotStance)
//   BossKeyKiBreak 52 4      Ki break: the boss's Ki is held at 0.5 for up to 10 s, so your next hit breaks it the natural way (kibreaknow)
//   BossKeyInfHp   53 5      infinite health on / off                    (Nioh3Training_BossVitalsSet BV_INF_HP)
//   BossKeyInfKi   54 6      infinite Ki (stamina) on / off              (Nioh3Training_BossVitalsSet BV_INF_KI)
//   BossKeyThirdHp 51 3     boss HP to 1/3 of max, once (Nioh3Training_BossVitalsSet BV_HP_PCT 33, = Set boss HP %; also the infinite-health
//                            level, human 2026-12-04)
//   BossKeyDarkNow  55 7    Enter Dark Realm now (Nioh3Training_DarkRealmEnterNow, the Boss page row), human 2026-12-04
//   BossKeyDarkKeep 56 8    'Dark Realm whole fight' on / off ([Practice] DarkRealm, saved like the menu row), human 2026-12-04
//   PlayerKeyCantDie 57 9   the player's "Can't die" on / off (hits take HP, never the last 1; Nioh3Training_SetPlayerCantDie 2, saved like the
//                            Player page row; off goes back to the mode it had before), human 2026-12-05. Works with no boss summoned.
//                            human 2026-12-18: [Practice] CantDieEverywhere 1 (default) = also outside a session (missions, field,
//                            Carnage / Depths), refused in online play (player_hp.h PhCantDieKeyOk). 0 = session only (old).
//   BossKeyKill     48 0    kill every live Training boss now (human 2026-12-06): the native EnemyForceKill 786C84 through ForceKillActorEx, the
//                            same call the KiBreakNoFinisher HP-0 window and the 'kill' pipe command use, so the game runs its own death (animation,
//                            boss mode / BGM end, drop per [Summon] BossLoot, win respawn, result card). The death-blow revive (cond 0x27) and the
//                            infinite-health floor let it through (g_kill_act). Boss AI / Ki untouched.
//   BossKeyOneHp   189 -   (human 2026-12-17) every live Training boss to 1 HP, once, so the next hit kills it. Same HP write as
//                            BossKeyThirdHp (BvWriteHp: native HP set, NOFIN reserve kept). Turns that boss's infinite health OFF first (it
//                            would refill the bar). Skipped in the KiBreakNoFinisher HP-0 window. Default Shift + Minus (VK_OEM_MINUS 189).
//   KeyBossNumbers 187 =    (human 2026-12-18) 'Boss HP / Ki numbers' on / off ([Practice] BossNumbers, saved like the Practice
//                            page row, which shows the same value). Works anywhere (no session needed): the numbers also show for the
//                            game's own HUD boss bars in missions / Carnage (boss_numbers_game.h, read only). Default Shift + Equals (187).
// human 2026-12-10: [Practice] BossHotkeysShift 1 (default): a shortcut fires only while Shift is held (Shift + 1, Shift + 2, ...). The game binds
// keyboard 2 / 4 to soul core use, and a plain press of the mod's keys also threw a seal; 0 = the old plain keys.
// [Practice] BossHotkeys 1/0 (default 1) turns all of them off. Keys work only while a Practice session (Training / Boss Match) is live, the game
// window is in front and the mod menu is closed. They apply to every live Training boss (Boss A, B, ..); a toggle sets all of them to the
// opposite of the first live boss. Key thread: edge detection only; the actions run on the game thread (BhkTick from PstTick).
// A short line confirms each press at the top of the screen (click-through layered GDI window, like the boss numbers).
enum { BHK_REPEAT = 0, BHK_STILL = 1, BHK_KIBREAK = 2, BHK_INFHP = 3, BHK_INFKI = 4, BHK_THIRD = 5, BHK_DARKNOW = 6, BHK_DARKKEEP = 7, BHK_CANTDIE = 8, BHK_KILL = 9, BHK_ONEHP = 10, BHK_NUMBERS = 11, BHK_AONAMES = 12, BHK_FBRESET = 13, BHK_MLIST = 14, BHK_MLSTATE = 15, BHK_MLUP = 16, BHK_MLDOWN = 17, BHK_DMGX = 18, BHK_N = 19 };  // BHK_DMGX: user 2026-12-25 Shift + J Your damage x100  // BHK_ML*: user 2026-12-23 move list panel (Shift + M; [Practice] MoveListPanel, default 0 = keys not read)  // BHK_FBRESET: user 2026-12-23 , field boss instant reset on / off  // BHK_AONAMES: human 2026-12-20 , Attack names overlay key
static const char* const kBhkIni[BHK_N] = {"BossKeyRepeat", "BossKeyStill", "BossKeyKiBreak", "BossKeyInfHp", "BossKeyInfKi", "BossKeyThirdHp", "BossKeyDarkNow", "BossKeyDarkKeep", "PlayerKeyCantDie", "BossKeyKill", "BossKeyOneHp", "KeyBossNumbers", "KeyAttackNames", "KeyFieldBossReset", "KeyMoveList", "KeyMoveListState", "KeyMoveListUp", "KeyMoveListDown", "KeyDamageBoost"};
static const int kBhkDef[BHK_N] = {'2', '1', '4', '5', '6', '3', '7', '8', '9', '0', 0xBD, 0xBB, 'O', 'P', 'M', VK_HOME, VK_PRIOR, VK_NEXT, 'J'};  // 'M' / Home / PgUp / PgDn = Shift + M panel, next state page, scroll (user 2026-12-23)  // 'P' = Shift + P, Field boss instant reset (user 2026-12-23)  // 'O' = Shift + O, Attack names (human 2026-12-20 ; [AttackOverlay] Hotkey overrides)  // 0xBB = VK_OEM_PLUS, the = key (human 2026-12-18)  // 0xBD = VK_OEM_MINUS (human 2026-12-17)  // human 2026-12-06: boss HP 1/3 on 3, the others after it
static int g_bhk_on = 1, g_bhk_shift = 1, g_bhk_vk[BHK_N];
static volatile LONG g_bhk_req;  // bit per BHK_* (key thread -> game thread)
static char g_bhk_msg[160]; static volatile LONG g_bhk_msg_t, g_bhk_msg_ver; static SRWLOCK g_bhk_lock = SRWLOCK_INIT;
static DWORD WINAPI BhkKeyThread(LPVOID p);
N3T_API int Nioh3Training_DarkRealmEnterNow(void); N3T_API int Nioh3Training_BossHasRealm(void);  // darkrealm_game.h (included later)
static DWORD WINAPI BhkToastThread(LPVOID p);
static const char* BhkKeyName(int vk, char* b, size_t n) {
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) snprintf(b, n, "Num %d", vk - VK_NUMPAD0);
    else if (vk >= VK_F1 && vk <= VK_F24) snprintf(b, n, "F%d", vk - VK_F1 + 1);
    else if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) snprintf(b, n, "%c", vk);
    else if (vk == VK_HOME) snprintf(b, n, "Home"); else if (vk == VK_PRIOR) snprintf(b, n, "PgUp"); else if (vk == VK_NEXT) snprintf(b, n, "PgDn");
    else if (vk == 0xBD) snprintf(b, n, "Minus"); else if (vk == 0xBB) snprintf(b, n, "Equals");
    else if (vk) snprintf(b, n, "key %d", vk); else snprintf(b, n, "off");
    return b;
}
static void BhkLoadIni(const char* ini) {
    g_bhk_on = (int)GetPrivateProfileIntA("Practice", "BossHotkeys", 1, ini) != 0;
    g_bhk_shift = (int)GetPrivateProfileIntA("Practice", "BossHotkeysShift", 1, ini) != 0;  // human 2026-12-10
    g_cfg_cd_all = (int)GetPrivateProfileIntA("Practice", "CantDieEverywhere", 1, ini) != 0;  // human 2026-12-18
    g_mv_say = BhkSay;  // user 2026-12-25 v2: combo repeat check line (move_combo.h)
    char line[384]; size_t o = 0; line[0] = 0;
    for (int k = 0; k < BHK_N; ++k) {
        int vk = (int)GetPrivateProfileIntA("Practice", kBhkIni[k], kBhkDef[k], ini); if (vk < 0 || vk > 0xFE) vk = kBhkDef[k];
        if (k == BHK_AONAMES) {  // human 2026-12-20 the Attack names key lives in its own section, [AttackOverlay] Hotkey (VK code, 0 = off)
            vk = (int)GetPrivateProfileIntA("AttackOverlay", "Hotkey", kBhkDef[k], ini); if (vk < 0 || vk > 0xFE) vk = kBhkDef[k];
        }
        if (k >= BHK_MLIST && k <= BHK_MLDOWN && !GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini)) vk = 0;  // user 2026-12-23: panel off = keys not read
        g_bhk_vk[k] = vk; char nm[16];
        o += (size_t)snprintf(line + o, o < sizeof line ? sizeof line - o : 0, " %s %s", kBhkIni[k], BhkKeyName(vk, nm, sizeof nm));
        if (o >= sizeof line) o = sizeof line - 1;
    }
    Log("BOSS HOTKEYS: [Practice] BossHotkeys %d, Shift %s,%s (Practice live, game in front, menu closed); CantDieEverywhere %d", g_bhk_on, g_bhk_shift ? "needed" : "not needed", line, g_cfg_cd_all);
    if (g_bhk_on) { HANDLE t = CreateThread(0, 0, BhkKeyThread, 0, 0, 0); if (t) CloseHandle(t); else Log("BOSS HOTKEYS: key thread failed (%lu)", GetLastError()); }
}
static void BhkSay(const char* fmt, ...) {
    char m[160]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap);
    AcquireSRWLockExclusive(&g_bhk_lock); memcpy(g_bhk_msg, m, sizeof m); ReleaseSRWLockExclusive(&g_bhk_lock);
    InterlockedExchange(&g_bhk_msg_t, (LONG)(GetTickCount() | 1)); InterlockedIncrement(&g_bhk_msg_ver);
    Log("BOSS HOTKEYS: %s", m);
    static volatile LONG started; if (InterlockedExchange(&started, 1) == 0) { HANDLE t = CreateThread(0, 0, BhkToastThread, 0, 0, 0); if (t) CloseHandle(t); }
}
static DWORD WINAPI BhkKeyThread(LPVOID p) {
    (void)p; int was[BHK_N]; for (int k = 0; k < BHK_N; ++k) was[k] = 1;  // a key already down at start does not fire
    for (;;) {
        Sleep(20);
        HWND w = GetForegroundWindow(); DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid);
        const int fgSh = pid == GetCurrentProcessId() && (!g_bhk_shift || (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
        const int base = fgSh && !GateMenuOpen();  // human 2026-12-10: Shift + key
        const int ok = base && g_pst_live;
        const int okCd = base && (g_pst_live || g_cfg_cd_all);  // human 2026-12-18: Can't die key anywhere; BhkTick checks player / online
        for (int k = 0; k < BHK_N; ++k) {
            const int d = (k == BHK_CANTDIE ? okCd : k == BHK_MLIST ? fgSh : (k == BHK_NUMBERS || k == BHK_AONAMES || k == BHK_DMGX || k == BHK_FBRESET || k == BHK_STILL || (k >= BHK_MLIST && k <= BHK_MLDOWN)) ? base : ok) && g_bhk_vk[k] && (GetAsyncKeyState(g_bhk_vk[k]) & 0x8000) != 0;
            if (d && !was[k]) InterlockedOr(&g_bhk_req, 1 << k);
            was[k] = d;
        }
    }
    return 0;
}
static int FbrToggleKey(void);  // fieldboss_reset_game.h (included later)
static LONG MlpKey(LONG rq, LONG bitToggle, LONG bitState, LONG bitUp, LONG bitDown); static void MlpTick(void);  // move_list_panel_game.h (included later)
static int BhkFirstSlot(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) return s; return -1; }
static int BhkSlotsTxt(char* b, size_t n) {  // "Boss A" / "Bosses A, B"
    int c = 0; size_t o = 0; b[0] = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) { o += (size_t)snprintf(b + o, o < n ? n - o : 0, "%s%c", c ? ", " : "", 'A' + s); ++c; if (o >= n) o = n - 1; }
    char t[48]; snprintf(t, sizeof t, "%s %s", c > 1 ? "Bosses" : "Boss", b); snprintf(b, n, "%s", t);
    return c;
}
// game thread (PstTick)
static void BhkTick(int live) {
    __try { MlpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // user 2026-12-23 move list panel snapshot (off: returns)
    LONG rq0 = InterlockedExchange(&g_bhk_req, 0);
    if (rq0 & ((1 << BHK_MLIST) | (1 << BHK_MLSTATE) | (1 << BHK_MLUP) | (1 << BHK_MLDOWN))) rq0 = MlpKey(rq0, 1 << BHK_MLIST, 1 << BHK_MLSTATE, 1 << BHK_MLUP, 1 << BHK_MLDOWN);  // anywhere
    const LONG rq = rq0;
    if (!rq) return;
    if (rq & (1 << BHK_CANTDIE)) {  // human 2026-12-05: the player's Can't die, no boss needed
        // human 2026-12-18: [Practice] CantDieEverywhere 1 = also outside a session (missions, field, Carnage); never in online play
        const int online = live ? 0 : CdOnlineRead();
        if (!Nioh3Training_GetPlayerCantDie() && !PhCantDieKeyOk(live, g_cfg_cd_all, PlayerChar() != 0, online))  // turning OFF is always allowed
            BhkSay("Infinite health: %s", !g_cfg_cd_all ? "only in a Training / Boss Match session (CantDieEverywhere 0)" : online ? "not in online / co-op play" : "no character to protect right now");
        else {
            // human 2026-12-20 plain two-state toggle, Infinite health OFF <-> ON (was: Can't die 2 <-> the previous mode, so OFF went back to 1 and never off)
            const char* where = live ? "" : " (everywhere)";
            const int want = Nioh3Training_GetPlayerCantDie() ? 0 : 1;
            if (want) InterlockedExchange(&g_cd_online, online);
            const int now = Nioh3Training_SetPlayerCantDie(want, 1);
            BhkSay("Infinite health %s%s", now ? "ON" : "OFF", where);
        }
        if (rq == (1 << BHK_CANTDIE)) return;
    }
    if (rq & (1 << BHK_DMGX)) {  // user 2026-12-25: Your damage x100 on / off anywhere, session only (never saved), offline only
        if (g_dmgx > 1) { InterlockedExchange(&g_dmgx, 1); BhkSay("Your damage x100: OFF"); }
        else if (!PlayerChar()) BhkSay("Your damage x100: no character right now");
        else if (CdOnlineRead() == 1) BhkSay("Your damage x100: not in online / co-op play");
        else { InterlockedExchange(&g_dmgx, 100); BhkSay("Your damage x100: ON (your hits only, HP and Ki; style meter paused; off at game restart)"); }
        if (!(rq & ~(1 << BHK_DMGX))) return;
    }
    if (rq & (1 << BHK_NUMBERS)) {  // human 2026-12-18: boss HP / Ki numbers on / off anywhere, same toggle and save as the Practice page row
        const int v = Nioh3Training_PracticeStatSet(PS_BOSS_NUMBERS, -1, 1);
        BhkSay("Boss HP / Ki numbers %s", v ? "ON" : "OFF");
        if (!(rq & ~((1 << BHK_NUMBERS) | (1 << BHK_CANTDIE)))) return;
    }
    if (rq & (1 << BHK_AONAMES)) {  // human 2026-12-20 Attack names overlay on / off anywhere, same switch and save as the Player Training Tools row
        const int v = Nioh3Training_AoSet(!Nioh3Training_AoGet());
        BhkSay("Attack names %s", v ? "ON" : "OFF");
        if (!(rq & ~((1 << BHK_NUMBERS) | (1 << BHK_CANTDIE) | (1 << BHK_AONAMES)))) return;
    }
    if (rq & (1 << BHK_FBRESET)) {  // user 2026-12-23 field boss instant reset on / off anywhere, saved to [Summon] FieldBossReset
        FbrToggleKey();
        if (!(rq & ~((1 << BHK_NUMBERS) | (1 << BHK_CANTDIE) | (1 << BHK_AONAMES) | (1 << BHK_FBRESET)))) return;
    }
    if (!live) {  // user 2026-12-25: Shift + 1 used to do nothing at all outside a session; say why
        if (rq & (1 << BHK_STILL)) BhkSay("Stand still works in a Boss Match or Training (Boss tab > Fight now), not in the game's own boss fights");
        return;
    }
    int s0 = BhkFirstSlot(); char who[48];
    if (s0 < 0 && OrphanTrack("boss key")) s0 = BhkFirstSlot();  // user 2026-12-25: Rodrigo round boss missed by the spawn watch
    if (s0 < 0 || !BhkSlotsTxt(who, sizeof who)) { BhkSay("No Training boss: summon one first"); return; }
    if (rq & (1 << BHK_REPEAT)) {
        // user 2026-12-25 (Rodrigo live 17:39): Shift + 2 arms the boss's whole last chain (move_chain_hist.h) and says which;
        // Shift + 2 again within 2 s = the chain before that (and the one before ...), later = repeat OFF.
        static DWORD rep_t; static int rep_back;
        const DWORD now = GetTickCount();
        const int armed = Nioh3Training_GetRepeatLast(g_slot_chr[s0]) != 0, step = armed && rep_t && now - rep_t < 2000;
        if (armed && !step) {
            for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s] && g_slot_chr[s]) Nioh3Training_SetRepeatLast(g_slot_chr[s], 0);
            rep_t = 0; rep_back = 0;
            BhkSay("%s: repeat last move OFF", who);
        } else {
            const int back = step ? rep_back + 1 : 0; int ok = 0; char d[96]; DWORD ago = 0; d[0] = 0;
            for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s] && g_slot_chr[s])
                ok += Nioh3Training_SetRepeatChain(g_slot_chr[s], back, s == s0 ? d : 0, sizeof d, s == s0 ? &ago : 0) > 0;
            if (ok) {
                rep_t = now; rep_back = back;
                BhkSay("%s: repeat %s: %s, %lu.%lu s ago. Shift + 2 again now = the one before", who, back ? "the one before" : "ON", d, ago / 1000, ago % 1000 / 100);
            } else if (step) { rep_t = 0; BhkSay("%s: no earlier move recorded, still repeating the one before", who); }
            else BhkSay("%s: no attack seen yet, let the boss attack first", who);
        }
    }
    if (rq & (1 << BHK_STILL)) {
        const int still = Nioh3Training_GetSlotStance(s0) < 1;  // fighting -> stand still; standing / getting ready / repeating -> fight
        for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) Nioh3Training_SetSlotStance(s, still);
        BhkSay("%s: %s", who, still ? "Stand still" : "Fight normally");
    }
    if (rq & (1 << BHK_KIBREAK)) {
        const uint64_t a = g_slot_act[s0]; uint64_t st = 0;
        if (a && Rd64(a + 0x3A0, &st) && st && NfPrimeHold(a, 10000)) {
            NfBreakNow(st, "hotkey, held 10 s", a);
            BhkSay("Boss %c: Ki emptied, your next hit Ki breaks it (10 s)%s", 'A' + s0, g_bv[s0].infKi ? ". Infinite Ki is ON and may refill it" : "");
        } else BhkSay("Boss %c: Ki break not possible right now", 'A' + s0);
    }
    if (rq & (1 << BHK_THIRD)) {  // human 2026-12-04
        for (int s = 0; s < N3T_SLOTS && s < BV_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) Nioh3Training_BossVitalsSet(s, BV_HP_PCT, 33);
        BhkSay("%s: HP set to 1/3%s", who, g_bv[s0].infHp ? " (infinite health now holds it there)" : "");
    }
    if (rq & (1 << BHK_ONEHP)) {  // human 2026-12-17: boss to 1 HP, infinite health off first so it stays there
        BvInit(); int infWas = 0;
        for (int s = 0; s < N3T_SLOTS && s < BV_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) {
            if (g_bv[s].infHp) { infWas = 1; Nioh3Training_BossVitalsSet(s, BV_INF_HP, 0); }
            InterlockedOr(&g_bv_req[s], BV_REQ_HP1);
        }
        BhkSay("%s: HP set to 1, next hit kills%s", who, infWas ? " (infinite health turned OFF)" : "");
    }
    if (rq & (1 << BHK_DARKNOW)) {  // human 2026-12-04
        const int r = Nioh3Training_DarkRealmEnterNow();
        BhkSay(r == 1 ? "Dark Realm: entering now" : r == 0 ? "This boss has no Dark Realm" : "Dark Realm: no live boss");
    }
    if (rq & (1 << BHK_DARKKEEP)) {  // human 2026-12-04: same toggle and save as the Boss page row
        if (Nioh3Training_BossHasRealm() == 0) BhkSay("This boss has no Dark Realm");
        else { const int v = Nioh3Training_PracticeStatSet(PS_DARK_REALM, -1, 1); BhkSay("Dark Realm whole fight %s", v ? "ON" : "OFF"); }
    }
    for (int w = BHK_INFHP; w <= BHK_INFKI; ++w) {
        if (!(rq & (1 << w))) continue;
        BvInit();
        const int what = w == BHK_INFHP ? BV_INF_HP : BV_INF_KI, on = !(what == BV_INF_HP ? g_bv[s0].infHp : g_bv[s0].infKi);
        for (int s = 0; s < N3T_SLOTS && s < BV_SLOTS; ++s) if (SlotAlive(s) && g_slot_act[s]) Nioh3Training_BossVitalsSet(s, what, on);
        BhkSay("%s: infinite %s %s", who, what == BV_INF_HP ? "health" : "Ki", on ? "ON" : "OFF");
    }
    if (rq & (1 << BHK_KILL)) {  // human 2026-12-06: kill every live Training boss (native force kill, drop per BossLoot)
        int tried = 0, dead = 0;
        for (int s = 0; s < N3T_SLOTS; ++s) {
            const uint64_t a = g_slot_act[s]; if (!SlotAlive(s) || !a) continue;
            int dd = 0; uint64_t c = 1, m = 0;
            if (ActorDeadNow(a, &dd, &c, &m)) continue;  // already dying
            ++tried; ForceKillActorEx(a, g_cfg_loot, "hotkey BossKeyKill", 1);
            dead += ActorDeadNow(a, &dd, &c, &m) != 0;
        }
        if (!tried) BhkSay("%s: already dead", who);
        else if (dead == tried) BhkSay("%s killed", who);
        else BhkSay("%s: kill not possible right now (%d of %d)", who, dead, tried);
    }
}
// ---- confirmation line (1.6 s, top centre of the 16:9 picture)
static HWND g_bhk_wnd;
static void BhkPaint(HDC dc, int w, int h) {
    char m[160]; AcquireSRWLockShared(&g_bhk_lock); memcpy(m, g_bhk_msg, sizeof m); ReleaseSRWLockShared(&g_bhk_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(RGB(255, 0, 255)); FillRect(dc, &r, b); DeleteObject(b); }
    const int px = h - 6 > 16 ? h - 6 : 16, adv = N3StrokeWidth(px), len = (int)strlen(m), tw = adv * len;
    SetTextColor(dc, RGB(245, 235, 200)); N3StrokeText(dc, (w - tw) / 2 > 0 ? (w - tw) / 2 : 0, 2, m, len, px, adv);
}
static LRESULT CALLBACK BhkProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, BhkPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI BhkToastThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = BhkProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingBossHotkeys";
    RegisterClassExW(&wc);
    g_bhk_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_bhk_wnd) { Log("BOSS HOTKEYS: message window failed (%lu)", GetLastError()); return 0; }
    int shown = 0; LONG lastVer = -1;
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        HWND g = GetForegroundWindow(); DWORD pid = 0; if (g) GetWindowThreadProcessId(g, &pid);
        const DWORD t = (DWORD)g_bhk_msg_t;
        const int want = t && GetTickCount() - t < 1600 && pid == GetCurrentProcessId() && g != g_bhk_wnd && !IsIconic(g);
        if (!want) { if (shown) { ShowWindow(g_bhk_wnd, SW_HIDE); shown = 0; } continue; }
        const LONG v = g_bhk_msg_ver;
        if (!shown || v != lastVer) {
            RECT cr; GetClientRect(g, &cr); POINT o = {0, 0}; ClientToScreen(g, &o);
            const BnGeo q = BnGeom(cr.right, cr.bottom, 0, 150);  // top of the window at 15 % of the picture
            const int hh = q.fontPx + 8;
            SetWindowPos(g_bhk_wnd, HWND_TOPMOST, o.x, o.y + q.top, cr.right, hh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            shown = 1; lastVer = v; InvalidateRect(g_bhk_wnd, 0, FALSE);
        }
    }
}
