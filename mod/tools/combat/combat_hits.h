// combat_hits.h - the hit hooks (moved here from Training: training/training_nofinisher.h HpDmgHookInstall / NfHpDamage's call,
// practice/practice_stats_game.h PstKiHookInstall / PstKiDamage's call; the meters' read-only copy in meterhost.c goes with batch B).
// Included once by combat.c. The users' work (Practice %, can't die, no-finisher floors, meters) stays in the users, as callbacks.
//
// HP damage: the hit apply 327DEC (hit = r13 for the whole function) calls HP damage 787268(hp, edx = cvttss2si xmm15 = the final HP
// damage, r8b = hit+0x28D keepAlive, r9 = 0) at 329890; hp = [[hit+0x1C8]+0x3A0]+0x38 = the VICTIM. The ATTACKER is 325F40(hit):
// [hit+0x198] resolved to its owner character (pure reads). The stub at 329890 passes r13 (the hit) in r9 (the site's own r9 is 0).
// Ki damage: KiDamage 844604(rcx = K = victim st+0x98, xmm1 = amount) at 329E9D in the same hit apply; the stub passes r13 in r8
// (volatile across the call, the site never reads it back).
// NOT reachable: damage over time / script damage (the 7 other 787268 callers carry no hit object).

// ---- attacker getter 325F40: mov rcx,[rcx+198h] | jmp 325F4C (E9 00000000) ----
static void CbAtkCheck(void) {
    const uint32_t r = Grva(0x325F40);
    int ok = 0;
    __try { ok = r && !memcmp((void*)(B + r), "\x48\x8B\x89\x98\x01\x00\x00\xE9\x00\x00\x00\x00", 12); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (ok) InterlockedOr(&g_cb_caps, N3CB_CAP_ATTACKER);
    else { Log("COMBAT attacker getter 325F40: bytes differ, hits carry no attacker (damage %% by side off)"); PSkip_Off("Combat", "attacker getter 325F40", NULL); }
}
static __attribute__((noinline)) uint64_t CbAttacker(uint64_t hit) {
    if (!hit || !(g_cb_caps & N3CB_CAP_ATTACKER)) return 0;
    uint64_t a = 0;
    __try { a = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit); } __except (EXCEPTION_EXECUTE_HANDLER) { a = 0; }
    return a;
}
static uint64_t CbAttackerPub(uint64_t hit) { return CbAttacker(hit); }

// ---- run one stage ----
static void CbRunHp(int stage, N3CbHpHit* h) {
    int o[N3CB_MAX]; const int n = N3CbOrder(&g_cb, N3CB_KIND_HP, stage, o, N3CB_MAX);
    h->stage = (uint32_t)stage;
    for (int i = 0; i < n; ++i) {
        const N3CbUser* u = &g_cb.u[o[i]];
        __try { ((N3CbHpFn)u->fn)(u->ctx, h); } __except (EXCEPTION_EXECUTE_HANDLER) { static volatile LONG k; if (InterlockedIncrement(&k) <= 5) Log("COMBAT HP hit user %s faulted %08lX (stage %d)", u->owner, GetExceptionCode(), stage); }
    }
}
static void CbRunKi(int stage, N3CbKiHit* h) {
    int o[N3CB_MAX]; const int n = N3CbOrder(&g_cb, N3CB_KIND_KI, stage, o, N3CB_MAX);
    h->stage = (uint32_t)stage;
    for (int i = 0; i < n; ++i) {
        const N3CbUser* u = &g_cb.u[o[i]];
        __try { ((N3CbKiFn)u->fn)(u->ctx, h); } __except (EXCEPTION_EXECUTE_HANDLER) { static volatile LONG k; if (InterlockedIncrement(&k) <= 5) Log("COMBAT Ki hit user %s faulted %08lX (stage %d)", u->owner, GetExceptionCode(), stage); }
    }
}
static int CbRushVictim(uint64_t hp);    // combat_rush.h: hp is a Boss Rush boss's HP object
static int CbRushActor(uint64_t a);      // combat_rush.h: a is a Boss Rush boss
static int CbRushHitPcts(int* toBoss, int* byBoss);  // combat_rush.h: 1 while the rush owns its bosses' hits
static void CbRushStruck(uint64_t attacker);  // combat_rush.h: a blow of a rush boss landed on the player
static void CbRushTally(int who, int raw, int out);  // combat_rush.h

// ---- HP damage 329890 ----
typedef uint64_t (*CbHpFn)(uint64_t, int, uint8_t, uint8_t);
static volatile CbHpFn o_cb_hp;
static volatile LONG g_cb_hp_state;  // 0 not tried, 1 on, 2 failed
static volatile LONG g_cb_dmg_logs;
static void CbHpPublish(void* c, uintptr_t prev) { (void)c; o_cb_hp = (CbHpFn)prev; }
static __attribute__((noinline)) uint64_t CbHpDamage(uint64_t hp, int dmg, uint8_t keep, uint64_t hit) {
    if (!CbActive()) return o_cb_hp(hp, dmg, keep, 0);
    N3CbHpHit h;
    memset(&h, 0, sizeof h);
    h.size = sizeof h; h.hp = hp; h.hit = hit; h.raw = h.scaled = h.dmg = dmg; h.pct = 100; h.keep = keep;
    h.player = PlayerChar();
    { uint64_t st = 0; if (h.player && Rd64(h.player + 0x3A0, &st) && st && st + 0x38 == hp) h.flags |= N3CB_HIT_VIC_PLAYER; }
    const int scalable = dmg > 0 && hp && hit && (g_cb_caps & N3CB_CAP_ATTACKER);
    if (scalable) { h.attacker = CbAttacker(hit); if (h.player && h.attacker == h.player) h.flags |= N3CB_HIT_ATK_PLAYER; }
    CbRunHp(N3CB_PRE, &h);
    CbRunHp(N3CB_SCALE, &h);
    if (scalable) {
        int toBoss = 100, byBoss = 100; uint32_t rf = 0;
        const int live = CbRushHitPcts(&toBoss, &byBoss);
        const int pct = N3CbRushHit(live, h.pct, h.flags, live && CbRushVictim(hp), live && CbRushActor(h.attacker), toBoss, byBoss, &rf);
        h.flags |= rf; h.pct = pct;
        h.scaled = h.dmg = N3CbScaleDmg(dmg, pct);
        if (rf == N3CB_HIT_RUSH_BY_BOSS) CbRushStruck(h.attacker);
        if (rf) CbRushTally(rf == N3CB_HIT_RUSH_TO_BOSS ? 0 : 1, dmg, h.dmg);
        if (h.dmg != dmg && InterlockedIncrement(&g_cb_dmg_logs) <= 30)
            Log("COMBAT damage x%d.%02d: %s hit %d -> %d (attacker %p%s)", pct / 100, pct % 100,
                (h.flags & N3CB_HIT_SOUL_FORM) ? "soul core transformation deals" : (h.flags & N3CB_HIT_SOUL_SUMMON) ? "soul core summon deals" : (h.flags & N3CB_HIT_ATK_PLAYER) ? "player deals" : "boss deals",
                dmg, h.dmg, (void*)h.attacker, rf ? ", Boss Rush" : "");
    }
    CbRunHp(N3CB_ADJUST, &h);
    CbRunHp(N3CB_OBSERVE, &h);
    return o_cb_hp(hp, h.dmg, keep, 0);  // 329890 does xor r9d, r9d before the call; the stub put the hit in r9
}
static int CbHpInstall(const char* why) {
    if (g_cb_hp_state) {
        if (g_cb_hp_state == 1 && why) { static volatile LONG n; if (InterlockedIncrement(&n) <= 20) Log("COMBAT HP damage 329890: already on (also for %s)", why); }
        return g_cb_hp_state == 1;
    }
    if (InterlockedCompareExchange(&g_cb_hp_state, 2, 0) != 0) return g_cb_hp_state == 1;
    const uint32_t rva = Grva(0x329890);
    uint8_t* site = (uint8_t*)(B + rva);
    int ok = 0;
    // site - 22: mov r8b,[r13+28Dh] | xor r9d,r9d | cvttss2si edx,xmm15 | mov rcx,r12 (v2.02) or mov rcx,rsi (DLC2) | movaps xmm11,xmm0 | call 787268
    __try {
        ok = rva && !memcmp(site - 22, "\x45\x8A\x85\x8D\x02\x00\x00\x45\x33\xC9\xF3\x41\x0F\x2C\xD7", 15) &&
             (!memcmp(site - 7, "\x49\x8B\xCC", 3) || !memcmp(site - 7, "\x48\x8B\xCE", 3)) && !memcmp(site - 4, "\x44\x0F\x28\xD8", 4) && site[0] == 0xE8;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT HP damage 329890: bytes differ, not on this game version (%s: hit users and damage %% off)", why ? why : "?"); PSkip_Off("Combat", "hook HP damage 329890", NULL); return 0; }
    if (!CbClaim((uintptr_t)site, 5, "HP damage 329890")) return 0;
    uint8_t* s = CbHitStub(site, 0xCD, (void*)CbHpDamage);  // mov r9, r13 (the hit)
    uintptr_t prev = 0; const int r = s ? HcChainCall(site, (uintptr_t)s, CbHpPublish, 0, &prev) : HC_RANGE;
    if (r != HC_OK) { Log("COMBAT HP damage 329890: not hooked (hookchain %d)", r); return 0; }
    g_cb_hp_state = 1; InterlockedOr(&g_cb_caps, N3CB_CAP_HP);
    Log("COMBAT HP damage 329890: on for %s (previous target %p; %d HP hit users)", why ? why : "?", (void*)prev, N3CbCount(&g_cb, N3CB_KIND_HP));
    return 1;
}

// ---- the lethal decision before the HP damage (N3CB_JUDGE, combat_judge_calc.h) ----
typedef uint64_t (*CbVicFn)(uint64_t);
static volatile CbVicFn o_cb_judge;
static volatile LONG g_cb_judge_state;  // 0 not tried, 1 on, 2 failed
static void CbJudgePublish(void* c, uintptr_t prev) { (void)c; o_cb_judge = (CbVicFn)prev; }
static __attribute__((noinline)) float CbJudge(uint64_t vic, uint64_t hit, float raw) {
    if (!CbActive() || !vic || !(raw > 0.0f)) return raw;
    N3CbHpHit h;
    memset(&h, 0, sizeof h);
    { uint64_t st = 0; if (!Rd64(vic + 0x3A0, &st) || !st) return raw; h.hp = st + 0x38; }
    h.size = sizeof h; h.hit = hit; h.raw = h.scaled = h.dmg = N3CbJudgeInt(raw); h.pct = 100;
    h.player = PlayerChar();
    { uint64_t st = 0; if (h.player && Rd64(h.player + 0x3A0, &st) && st && st + 0x38 == h.hp) h.flags |= N3CB_HIT_VIC_PLAYER; }
    h.attacker = CbAttacker(hit); if (h.player && h.attacker == h.player) h.flags |= N3CB_HIT_ATK_PLAYER;
    CbRunHp(N3CB_JUDGE, &h);
    const float out = h.dmg == h.raw ? raw : h.dmg > 0 ? (float)h.dmg : 0.0f;  // untouched: the game's own value, to the bit
    if (h.dmg != h.raw && hit) {
        // Sync clamped damage back into the hit record fields stored before N3CB_JUDGE (+0x218, +0x254)
        // so downstream lethal-reaction checks (cond 0x0033 -> 0x6995C8) never read the unclamped raw hit
        // and force an INFHP-protected player into the 8.1s corpse-collapse (0x2764 -> 0x05C3).
        __try {
            if (*(volatile float*)(uintptr_t)(hit + 0x218u) == raw) *(volatile float*)(uintptr_t)(hit + 0x218u) = out;
            if (*(volatile float*)(uintptr_t)(hit + 0x254u) == raw) *(volatile float*)(uintptr_t)(hit + 0x254u) = out;
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return out;
}
static int CbJudgeInstall(const char* why) {
    if (g_cb_judge_state) return g_cb_judge_state == 1;
    if (InterlockedCompareExchange(&g_cb_judge_state, 2, 0) != 0) return g_cb_judge_state == 1;
    const uint32_t rva = Grva(0x329890);
    const uint8_t* const code = (const uint8_t*)(B + rva) - N3CB_JUDGE_BACK;
    int at = -1, found = 0;
    __try { if (rva > N3CB_JUDGE_BACK) at = N3CbJudgeFind(code, N3CB_JUDGE_BACK, &found); } __except (EXCEPTION_EXECUTE_HANDLER) { at = -1; }
    if (at < 0) { Log("COMBAT lethal decision: found %d times before the HP damage, not on this game version (%s)", found, why ? why : "?"); PSkip_Off("Combat", "hook lethal decision", NULL); return 0; }
    uint8_t* const site = (uint8_t*)code + at;
    if (!CbClaim((uintptr_t)site, 5, "lethal decision")) return 0;
    uint8_t* const s = CbNear(site);
    if (s) FlushInstructionCache(GetCurrentProcess(), s, (SIZE_T)N3CbJudgeStub(s, (const void*)&o_cb_judge, (const void*)CbJudge));
    uintptr_t prev = 0; const int r = s ? HcChainCall(site, (uintptr_t)s, CbJudgePublish, 0, &prev) : HC_RANGE;
    if (r != HC_OK) { Log("COMBAT lethal decision: not hooked (hookchain %d)", r); return 0; }
    g_cb_judge_state = 1; InterlockedOr(&g_cb_caps, N3CB_CAP_JUDGE);
    Log("COMBAT lethal decision: on for %s (+%llX, previous target %p)", why ? why : "?", (unsigned long long)((uintptr_t)site - B), (void*)prev);
    return 1;
}

// ---- Ki damage 329E9D ----
typedef uint8_t (*CbKiFn)(uint64_t, float);
static volatile CbKiFn o_cb_ki;
static volatile LONG g_cb_ki_state;
static void CbKiPublish(void* c, uintptr_t prev) { (void)c; o_cb_ki = (CbKiFn)prev; }
static float CbRushKiAmt(uint64_t K, float amt);  // combat_rush.h: a rush boss's Ki pool counts as larger
static __attribute__((noinline)) uint8_t CbKiDamage(uint64_t K, float amt, uint64_t hit) {
    if (!CbActive()) return o_cb_ki(K, amt);
    N3CbKiHit h;
    memset(&h, 0, sizeof h);
    h.size = sizeof h; h.K = K; h.hit = hit; h.raw = h.amt = amt;
    h.player = PlayerChar();
    { uint64_t st = 0; if (h.player && Rd64(h.player + 0x3A0, &st) && st && st + 0x98 == K) h.flags |= N3CB_HIT_VIC_PLAYER; }
    if (K && hit) { h.attacker = CbAttacker(hit); if (h.player && h.attacker == h.player) h.flags |= N3CB_HIT_ATK_PLAYER; }
    CbRunKi(N3CB_PRE, &h);
    CbRunKi(N3CB_SCALE, &h);
    h.amt = CbRushKiAmt(K, h.amt);
    CbRunKi(N3CB_ADJUST, &h);
    __try { h.before = *(volatile float*)(K + 0x14); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    const uint8_t r = o_cb_ki(K, h.amt);
    __try { h.after = *(volatile float*)(K + 0x14); } __except (EXCEPTION_EXECUTE_HANDLER) { h.after = h.before; }
    h.result = r;
    if (h.after != h.before) h.flags |= N3CB_HIT_KI_TAKEN;
    CbRunKi(N3CB_OBSERVE, &h);
    return r;
}
static int CbKiInstall(const char* why) {
    if (g_cb_ki_state) return g_cb_ki_state == 1;
    if (InterlockedCompareExchange(&g_cb_ki_state, 2, 0) != 0) return g_cb_ki_state == 1;
    const uint32_t rva = Grva(0x329E9D); uint8_t* site = (uint8_t*)(B + rva);
    int ok = 0;
    // site - 20 (v2.02): mov r14d,98h | movaps xmm1,xmm13 | mov rcx,[rax+3A0h] | add rcx,r14 (then call 844604)
    // site - 19 (DLC2):  mov edi,98h  | movaps xmm1,xmm13 | mov rcx,[rax+3A0h] | add rcx,rdi (then call 844604)
    __try {
        ok = rva && site[0] == 0xE8 && (!memcmp(site - 20, "\x41\xBE\x98\x00\x00\x00\x41\x0F\x28\xCD\x48\x8B\x88\xA0\x03\x00\x00\x49\x03\xCE", 20) ||
                                        !memcmp(site - 19, "\xBF\x98\x00\x00\x00\x41\x0F\x28\xCD\x48\x8B\x88\xA0\x03\x00\x00\x48\x03\xCF", 19));
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT Ki damage 329E9D: bytes differ, not on this game version (%s: Ki hit users off)", why ? why : "?"); PSkip_Off("Combat", "hook Ki damage 329E9D", NULL); return 0; }
    if (!CbClaim((uintptr_t)site, 5, "Ki damage 329E9D")) return 0;
    uint8_t* s = CbHitStub(site, 0xC5, (void*)CbKiDamage);  // mov r8, r13 (the hit)
    uintptr_t prev = 0; const int r = s ? HcChainCall(site, (uintptr_t)s, CbKiPublish, 0, &prev) : HC_RANGE;
    if (r != HC_OK) { Log("COMBAT Ki damage 329E9D: not hooked (hookchain %d)", r); return 0; }
    g_cb_ki_state = 1; InterlockedOr(&g_cb_caps, N3CB_CAP_KI);
    Log("COMBAT Ki damage 329E9D: on for %s (previous target %p; attacker getter %s)", why ? why : "?", (void*)prev, (g_cb_caps & N3CB_CAP_ATTACKER) ? "on" : "missing");
    return 1;
}
