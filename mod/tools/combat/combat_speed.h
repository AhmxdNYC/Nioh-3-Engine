// combat_speed.h - ComputeMotionSpeed 134E68(ctrl, dl layer, r8b flag) -> xmm0 (moved here from practice/practice_stats_game.h
// PstSpdDetour / PstSpdHookInstall; notes/boss-speed-lever-22389.md). [ctrl+0xE0] is the actor. A Boss Rush boss while the rush is
// live takes the rush speed; else the users' answer (Training: Practice boss / player speed); 100 % passes through. Takes effect at
// the actor's next motion start / layer refresh. Entry hook, chain-correct (HookChainIf: another mod's entry hook is chained to).
// Soul Cores retargets the calls to this function (soulcores/speed_site.h) and leaves the head to us; either may come first.
typedef float (*CbSpdFn)(uint64_t, uint8_t, uint8_t);
static CbSpdFn o_cb_spd;
static volatile LONG g_cb_spd_state, g_cb_spd_logs;
static int CbRushSpeedFor(uint64_t a);  // combat_rush.h: the rush speed % of a rush boss now, 0 = not a rush boss / not live
static float CbSpdDetour(uint64_t ctrl, uint8_t layer, uint8_t flag) {
    const float r = o_cb_spd(ctrl, layer, flag);
    if (!CbActive()) return r;
    uint64_t a = 0;
    if (!Rd64(ctrl + 0xE0, &a) || !a) return r;
    const uint64_t me = PlayerChar();
    const int rush = a == me ? 0 : CbRushSpeedFor(a);
    int ans[N3CB_MAX], n = 0;
    if (!rush) {
        int o[N3CB_MAX]; const int k = N3CbOrder(&g_cb, N3CB_KIND_SPEED, 0, o, N3CB_MAX);
        for (int i = 0; i < k; ++i) {
            const N3CbUser* u = &g_cb.u[o[i]]; int v = 100;
            __try { v = ((N3CbSpeedFn)u->fn)(u->ctx, a, a == me); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 100; }
            ans[n++] = v;
            if (v != 100) break;
        }
    }
    const int pct = N3CbSpeedPick(rush, rush > 0, ans, n);
    if (pct == 100) return r;
    const float o = N3CbSpeedScale(pct, r);
    if (o != r && InterlockedIncrement(&g_cb_spd_logs) <= 20)
        Log("COMBAT %s speed %d %%%s: actor %p layer %d play rate %.3f -> %.3f", a == me ? "player" : "boss", pct, rush ? " (Boss Rush)" : "", (void*)a, layer, r, o);
    return o;
}
static int CbSpdInstall(const char* why) {
    if (g_cb_spd_state) return g_cb_spd_state == 1;
    if (InterlockedCompareExchange(&g_cb_spd_state, 2, 0) != 0) return g_cb_spd_state == 1;
    // 134E68: mov rax,rsp | mov [rax+8],rbx | mov [rax+10h],rbp | mov [rax+18h],rsi | mov [rax+20h],rdi (19 bytes, no rip-relative operand)
    static const uint8_t stock[19] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20};
    const uint32_t rva = Grva(0x134E68);
    int ok = 0;
    __try { ok = rva >= HOOK_MIN_RVA && (!memcmp((void*)(B + rva), stock, 19) || (HcForeignJump((uint8_t*)(B + rva), (uint8_t*)(B + rva), &(uintptr_t){0}) && !memcmp((void*)(B + rva + 7), stock + 7, 12))); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT ComputeMotionSpeed 134E68: bytes differ, not on this game version (%s: speed off)", why ? why : "?"); PSkip_Off("Combat", "hook ComputeMotionSpeed 134E68", NULL); return 0; }
    if (!CbClaim(B + rva, 7, "ComputeMotionSpeed 134E68")) return 0;
    int chained = 0, rc = 0;
    if (!HookChainIf((void**)&o_cb_spd, 0x134E68, stock, 19, 7, (void*)CbSpdDetour, &chained, &rc)) { Log("COMBAT ComputeMotionSpeed 134E68: not hooked (hookchain %d)", rc); return 0; }
    g_cb_spd_state = 1; InterlockedOr(&g_cb_caps, N3CB_CAP_SPEED);
    Log("COMBAT ComputeMotionSpeed 134E68: on for %s%s", why ? why : "?", chained ? " (chained onto another module's entry hook)" : "");
    return 1;
}
