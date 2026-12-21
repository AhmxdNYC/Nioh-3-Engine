// Observe-only research logs for the next play session (2026-12-16). Nothing here changes game behaviour.
//   GEST  : any character (player and every enemy) whose gesture slot changes. ctrl+0x9FC = gesture act being performed (0 = none),
//           ctrl+0xA00 = gesture act requested (AI_MAP.md section 19). Each line carries the context needed to see whether enemies taunt
//           when the player runs away: distance to the player, how that distance changed over the last 1.5 s ("away", + = player pulling
//           away), the player's speed (cm/s over 0.5 s), the enemy's behaviour code and current action id.
//   CURSE : per enemy, the game's own effect-kind test 0x78CE2C(chr, kind, &value) for kinds 0..28 as one bit mask, logged on change and
//           for the first 60 enemies seen (baseline). Curse kinds are 7, 8, 0xB, 0xE, 0xF (CURSE.md). Enemy param id and distance included.
//   BUFF  : observe-only hook on ApplyBuff 0x3EFB90 (rcx target chr, dx buff row id, r8 source chr): logs which buff row lands on whom.
//           The row id maps to a status key through the 44-byte buff table (+0x2A), see CURSE.md. Same (target,row) pair is logged once per second.
// ini [Debug]: GestLog, CurseLog, BuffLog (all default 1). Caps: 4000 GEST, 3000 CURSE, 3000 BUFF lines.
#pragma once
static int g_cfg_gestlog = 1, g_cfg_curselog = 1, g_cfg_bufflog = 1;
static volatile LONG g_pb_gest, g_pb_curse, g_pb_buff;

static __attribute__((noinline)) int PrRdI(uint64_t a, int* o) { __try { *o = *(volatile int*)a; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int PrRdPos(uint64_t c, float* x, float* z) { __try { *x = *(volatile float*)(c + 0x110); *z = *(volatile float*)(c + 0x118); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }

// ---- player speed (cm/s over the last ~0.5 s), sampled every 100 ms
static struct { DWORD t; float x, z; } g_pb_ph[24]; static int g_pb_pn; static DWORD g_pb_plast; static float g_pb_speed;
static float PbPlayerSpeed(void) { return g_pb_speed; }
static void PrSpeedTick(uint64_t pl) {
    DWORD now = GetTickCount(); if (now - g_pb_plast < 100) return; g_pb_plast = now;
    float x, z; if (!PrRdPos(pl, &x, &z)) return;
    g_pb_ph[g_pb_pn % 24].t = now; g_pb_ph[g_pb_pn % 24].x = x; g_pb_ph[g_pb_pn % 24].z = z; ++g_pb_pn;
    int back = -1;
    for (int k = 1; k < 24 && k < g_pb_pn; ++k) { int i = (g_pb_pn - 1 - k) % 24; if (now - g_pb_ph[i].t >= 450) { back = i; break; } }
    if (back < 0) { g_pb_speed = 0.f; return; }
    float dx = x - g_pb_ph[back].x, dz = z - g_pb_ph[back].z, dt = (float)(now - g_pb_ph[back].t) / 1000.f;
    g_pb_speed = dt > 0.f ? __builtin_sqrtf(dx * dx + dz * dz) / dt : 0.f;
}

// ---- GEST + CURSE share the character walk
#define PB_SLOTS 64
static struct { uint64_t chr; int g, r, seen; float dh[16]; int dn; DWORD dlast; uint32_t mask; int cseen; DWORD clast; } g_pbs[PB_SLOTS];
static int g_pb_next, g_pb_cfirst; static DWORD g_pb_glast;
typedef uint8_t (*PrEffFn)(uint64_t, uint32_t, void*);
static __attribute__((noinline)) uint32_t PrEffMask(uint64_t c, uint32_t vals[29]) {
    uint32_t m = 0; PrEffFn f = (PrEffFn)(B + Grva(0x78CE2C));
    __try {
        for (uint32_t k = 0; k < 29; ++k) { uint64_t v[4] = {0, 0, 0, 0}; if (f(c, k, v)) { m |= 1u << k; vals[k] = (uint32_t)v[0]; } else vals[k] = 0; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; }
    return m;
}

// Self-check for the ported build: every 5 s one line with what the reads see, so a wrong offset shows up at once (player pointer, position,
// character list size, regular enemies with param id / behaviour code / distance). Observe only.
static __attribute__((noinline)) void PbPortCheck(void) {
    static DWORD last; static LONG lastMiss; DWORD now = GetTickCount(); if (now - last < 5000) return; last = now;
    char buf[900]; int n = 0; uint64_t pl = PlayerChar(); float px = 0, pz = 0; if (pl) PrRdPos(pl, &px, &pz);
    int nodes = 0, en = 0, oth = 0, shown = 0;
    __try {
        uint64_t list = *(uint64_t*)((uint64_t (*)(void))(B + Grva(0x8C8C00)))();
        if (list) for (uint64_t node = *(uint64_t*)list; node != list && nodes < 512; node = *(uint64_t*)node, ++nodes) {
            uint64_t c = *(uint64_t*)(node + 0x10); if (!c || c == pl) continue;
            int fl = 0; PrRdI(c + OFF_ENEMYFLAG, &fl);
            if (fl == -1) ++en; else ++oth;
            if (shown < 6) {   // raw values for the first characters whatever the flag says: the offsets are checked from this
                int prm = 0, beh = -1; uint64_t comp = 0, brain = 0; PrRdI(c + OFF_PARAM, &prm); ++shown;
                int f59 = -1; if (Rd64(c + 0x3B0, &comp) && comp && Rd64(comp + 0x50, &brain) && brain > 0x10000 && !(brain & 7)) { PrRdI(brain + OFF_BEH, &beh); f59 = *(volatile uint8_t*)(brain + 0x1F59); }
                float d = GaDist2(c, pl); d = d > 0.f ? __builtin_sqrtf(d) : 0.f;
                uint64_t hc = 0, hm = 0; ActorHp(c, &hc, &hm);
                n += snprintf(buf + n, sizeof buf - (size_t)n, " [%p flag %d param %d beh %d brain1F59 %d d %.0f hp %llu/%llu]", (void*)c, fl, prm, beh, f59, d, hc, hm);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { n += snprintf(buf + n, sizeof buf - (size_t)n, " (list walk faulted)"); }
    if (!n) buf[0] = 0;
    Log("PORTCHECK player %p pos %.0f,%.0f list %d flag==-1 %d other %d%s", (void*)pl, px, pz, nodes, en, oth, buf);
    if (g_gr_nmiss != lastMiss) { lastMiss = g_gr_nmiss; char m[1200]; int k = 0; for (LONG i = 0; i < g_gr_nmiss && i < 128 && k < 1100; ++i) k += snprintf(m + k, sizeof m - (size_t)k, " %X", g_gr_miss[i]);
        Log("PORTMISS %ld untranslated v2.02 addresses were used (they ran as no-ops):%s", (long)g_gr_nmiss, m); }
}


// (d154: the EnemyTaunt feature - a running-away player gets taunted by gestures - was removed by the user 2026-12-21; GEST lines stay.)

static void ProbeLogTick(void) {
    PbPortCheck();
    if (!g_cfg_gestlog && !g_cfg_curselog) return;
    uint64_t pl = PlayerChar(); if (!pl) return;
    PrSpeedTick(pl);
    DWORD now = GetTickCount(); if (now - g_pb_glast < 33) return; g_pb_glast = now;
    uint64_t list = *(uint64_t*)((uint64_t (*)(void))(B + Grva(0x8C8C00)))();
    if (!list) return;
    int guard = 0;
    for (uint64_t node = *(uint64_t*)list; node != list && guard < 512; node = *(uint64_t*)node, ++guard) {
        uint64_t c = *(uint64_t*)(node + 0x10); if (!c) continue;
        const int isP = (c == pl);
        if (!isP && *(int32_t*)(c + OFF_ENEMYFLAG) != -1) continue;
        uint64_t comp = 0, ctrl = 0, brain = 0;
        if (!Rd64(c + 0x3B0, &comp) || !comp || !Rd64(comp + 8, &ctrl) || !ctrl) continue;
        if (!isP) { Rd64(comp + 0x50, &brain); if (brain & 7 || brain < 0x10000) brain = 0; }
        int i = 0; for (; i < PB_SLOTS && g_pbs[i].chr != c; ++i) {}
        if (i == PB_SLOTS) { i = g_pb_next; g_pb_next = (g_pb_next + 1) % PB_SLOTS; memset(&g_pbs[i], 0, sizeof g_pbs[i]); g_pbs[i].chr = c; }
        float d = 0.f; if (!isP) { d = GaDist2(c, pl); d = d > 0.f ? __builtin_sqrtf(d) : 0.f; }
        if (now - g_pbs[i].dlast >= 100) { g_pbs[i].dlast = now; g_pbs[i].dh[g_pbs[i].dn % 16] = d; ++g_pbs[i].dn; }
        if (g_cfg_gestlog) {
            int g = 0, r = 0; if (!PrRdI(ctrl + 0x9FC, &g) || !PrRdI(ctrl + 0xA00, &r)) continue;
            const int changed = (g_pbs[i].seen ? (g != g_pbs[i].g || r != g_pbs[i].r) : (g || r));
            const int pg = g_pbs[i].g, pr = g_pbs[i].r; g_pbs[i].g = g; g_pbs[i].r = r; g_pbs[i].seen = 1;
            if (changed && g_pb_gest < 4000) {
                InterlockedIncrement(&g_pb_gest);
                uint32_t act = ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(ctrl);
                float old = d; if (g_pbs[i].dn > 15) old = g_pbs[i].dh[(g_pbs[i].dn - 16) % 16];
                uint32_t param = 0; { int pv = 0; if (PrRdI(c + OFF_PARAM, &pv)) param = (uint32_t)pv; }
                int beh = -1; if (brain) PrRdI(brain + OFF_BEH, &beh);
                Log("GEST %c chr %u %p param %u gesture 0x%X<-0x%X req 0x%X<-0x%X act 0x%X beh %d d %.0f away %.0f ps %.0f",
                    isP ? 'P' : 'E', AlActorChr(c, comp), (void*)c, param, g, pg, r, pr, act, beh, d, isP ? 0.f : d - old, PbPlayerSpeed());
            }
        }
        if (g_cfg_curselog && !isP && now - g_pbs[i].clast >= 200) {
            g_pbs[i].clast = now;
            uint32_t vals[29]; uint32_t m = PrEffMask(c, vals);
            if (m == 0xFFFFFFFFu) { g_cfg_curselog = 0; Log("CURSE: effect-kind test faulted, CurseLog off"); continue; }
            const int first = !g_pbs[i].cseen; const uint32_t pm = g_pbs[i].mask; g_pbs[i].mask = m;
            const int baseline = first && g_pb_cfirst < 60;
            if (first) { g_pbs[i].cseen = 1; if (baseline) ++g_pb_cfirst; }
            if ((m != pm && (!first || m)) || baseline) {
                if (g_pb_curse < 3000) {
                    InterlockedIncrement(&g_pb_curse);
                    uint32_t param = 0; { int pv = 0; if (PrRdI(c + OFF_PARAM, &pv)) param = (uint32_t)pv; }
                    Log("CURSE %s chr %u %p param %u mask 0x%08X<-0x%08X k7=%X k8=%X kB=%X kE=%X kF=%X d %.0f",
                        first ? "seen" : "chg", AlActorChr(c, comp), (void*)c, param, m, first ? 0u : pm, vals[7], vals[8], vals[0xB], vals[0xE], vals[0xF], d);
                }
            }
        }
    }
}

// ---- BUFF: observe-only hook on ApplyBuff (AI_MAP / CURSE.md). Prologue: mov rax,rsp | mov [rax+18h],rbx | mov [rax+10h],dx | push rbp (12 bytes).
typedef uint64_t (*PrBuffFn)(uint64_t, uint32_t, uint64_t, uint64_t);
static PrBuffFn o_pr_buff; static struct { uint64_t key; DWORD t; } g_pb_bk[64]; static volatile LONG g_pb_bskip;
static uint64_t h_pr_buff(uint64_t chr, uint32_t id, uint64_t src, uint64_t p4) {
    uint64_t r = o_pr_buff(chr, id, src, p4);
    if (g_cfg_bufflog && g_pb_buff < 3000) {
        const uint16_t row = (uint16_t)id; const uint64_t key = chr * 31u + row; const DWORD now = GetTickCount();
        const int slot = (int)(key % 64);
        if (g_pb_bk[slot].key == key && now - g_pb_bk[slot].t < 1000) { InterlockedIncrement(&g_pb_bskip); return r; }
        g_pb_bk[slot].key = key; g_pb_bk[slot].t = now;
        InterlockedIncrement(&g_pb_buff);
        uint64_t pl = PlayerChar(); uint64_t comp = 0; uint32_t cid = 0, sid = 0; int param = 0, sparam = 0;
        if (chr && Rd64(chr + 0x3B0, &comp) && comp) cid = AlActorChr(chr, comp);
        if (src && Rd64(src + 0x3B0, &comp) && comp) sid = AlActorChr(src, comp);
        if (chr) PrRdI(chr + OFF_PARAM, &param);
        if (src) PrRdI(src + OFF_PARAM, &sparam);
        Log("BUFF tgt %c chr %u %p param %u row %u src %u %p param %u ret %llu (same pair suppressed for 1 s: %ld skipped so far)",
            chr == pl ? 'P' : 'E', cid, (void*)chr, (unsigned)param, (unsigned)row, sid, (void*)src, (unsigned)sparam, (unsigned long long)(r & 0xFF), g_pb_bskip);
    }
    return r;
}
static int g_pb_hooked;
static void ProbeInstall(void) {
    if (g_pb_hooked || !g_cfg_bufflog) return;
    static const uint8_t pro[12] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x18,0x66,0x89,0x50,0x10,0x55};
    const uintptr_t rva = Grva(0x3EFB90); if (!rva || !Grva(0x78CE2C)) { Log("PROBE: ApplyBuff 3EFB90 / effect test 78CE2C not found on this build, BuffLog + CurseLog off"); g_pb_hooked = -1; g_cfg_bufflog = 0; g_cfg_curselog = 0; return; }
    const uint8_t* site = (const uint8_t*)(B + rva);
    if (memcmp(site, pro, 12)) { Log("PROBE: ApplyBuff 3EFB90 prologue differs (hooked by something else?), BuffLog off"); g_pb_hooked = -1; g_cfg_bufflog = 0; return; }
    HOOK_SET(o_pr_buff, rva, 12, h_pr_buff);
    g_pb_hooked = 1; Log("PROBE: BuffLog hook installed on ApplyBuff 3EFB90 (observe only)");
}
